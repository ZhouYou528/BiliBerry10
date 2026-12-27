#include "Channel.h"
#include "Updater.h"
#include <bb/system/InvokeRequest>
#include <bb/system/InvokeTargetReply>
#include <bb/system/SystemDialog>
#include <bb/system/SystemUiButton>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QDateTime>
#include <QSslConfiguration>
#include <QSslCertificate>
#include <openssl/sha.h>

using namespace bb::system;
static QString cn(const char *s){return QString::fromUtf8(s);}
static bool nativeReady=false;
bool Updater::initNetwork(){
    nativeReady=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
    return nativeReady;
}
void Updater::cleanupNetwork(){if(nativeReady)curl_global_cleanup();}
void UpdateFetch::run(){
    result=runGet(url.constData(),ca.constData(),maximum);
}
void UpdateFetch::append(const char *data,int count){
    body.append(data,count);
    int percent=int(100LL*received/maximum);
    if(maximum>512&&percent!=last){last=percent;emit progressChanged(percent);}
}
bool UpdateFetch::cancelled(){return stopFlag.fetchAndAddAcquire(0)!=0;}
Updater::Updater():step(Idle),reply(0),job(0),shared(false),beta(true),quiet(false){
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(timeout()));
}
Updater::~Updater(){release();}
void Updater::release(){
    timer.stop();
    if(job){
        job->disconnect(this);job->stopFlag.fetchAndStoreRelease(1);
        job->wait();delete job;job=0;
    }
    if(reply){
        reply->disconnect(this);
        if(!reply->isFinished())reply->abort();
        reply->deleteLater();reply=0;
    }
}
void Updater::check(bool testing,bool silent){
    if(step==Check&&!silent&&beta==testing){quiet=false;emit status(cn("正在检查更新"));return;}
    if(step!=Idle)return;
    beta=testing;quiet=silent;
    if(!silent)emit status(cn("正在检查更新"));
    request(Check,QString::fromLatin1(channel::manifest(beta))+"?t="+QString::number(QDateTime::currentDateTime().toTime_t()));
}
void Updater::request(Step stage,const QString &target){
    step=stage;bytes.clear();path=target;
    tlsProblem.clear();nativeReason.clear();
    if(!nativeReady){qtRequest();return;}
    job=new UpdateFetch(this);
    job->url=QByteArray(ota::origin)+path.toAscii();
    job->ca=QFile::encodeName(QDir::current().absoluteFilePath("app/native/assets/isrg-root-x1.crt"));
    job->maximum=step==Check?512:update.bytes;
    connect(job,SIGNAL(progressChanged(int)),this,SLOT(nativeProgress(int)),Qt::QueuedConnection);
    connect(job,SIGNAL(finished()),this,SLOT(nativeDone()),Qt::QueuedConnection);
    job->start();
}
void Updater::nativeProgress(int value){
    if(job&&sender()==job&&step==Download)emit status(cn("正在下载 %1%").arg(value));
}
void Updater::nativeDone(){
    if(!job||sender()!=job)return;
    UpdateFetch *done=job;job=0;
    done->wait();done->deleteLater();
    emit audit(step==Download,int(done->http?done->http:-int(done->result)));
    if(done->http==404&&step==Check&&!beta&&!done->verify){show(cn("尚未发布 BB10 正式版。"));return;}
    if(done->overflow){show(cn("更新响应过大，已停止。"));return;}
    CURLcode result=done->result;
    if(result==CURLE_OK&&done->http==200&&done->verify==0){
        bytes.swap(done->body);process();return;
    }
    nativeReason=QString("curl %1 / HTTP %2 / X509 %3").arg(int(result)).arg(done->http).arg(done->verify);
    if(done->verify||result==CURLE_PEER_FAILED_VERIFICATION||result==CURLE_SSL_CACERT||
       result==CURLE_SSL_CACERT_BADFILE){
        show(cn("GitHub 证书校验失败，已停止。\n")+nativeReason);return;
    }
    // A second verified transport is only for initial connection problems.
    // Never retry a certificate error, an HTTP response or a partial BAR.
    if(!done->http&&!done->received&&(result==CURLE_SSL_CONNECT_ERROR||result==CURLE_SSL_CIPHER||
       result==CURLE_COULDNT_CONNECT||result==CURLE_FAILED_INIT||result==CURLE_UNKNOWN_OPTION)){
        if(!quiet)emit status(cn("尝试备用安全连接"));qtRequest();return;
    }
    show(cn("GitHub 更新连接失败。\n")+nativeReason);
}
void Updater::qtRequest(){
    QNetworkRequest r(QUrl(QString::fromLatin1(ota::origin)+path));
    // Extend only this fixed HTTPS endpoint's trust store. Keep peer and
    // hostname checks on for both the version check and the BAR transfer.
    QFile file("app/native/assets/isrg-root-x1.crt");
    if(!file.open(QIODevice::ReadOnly)){show(cn("未找到更新证书资源。"));return;}
    QSslCertificate root(file.readAll(),QSsl::Pem);
    if(root.isNull()){show(cn("无法读取更新证书。"));return;}
    QSslConfiguration ssl=QSslConfiguration::defaultConfiguration();
    QList<QSslCertificate> authorities=ssl.caCertificates();
    if(!authorities.contains(root))authorities.append(root);
    ssl.setCaCertificates(authorities);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    ssl.setProtocol(QSsl::SecureProtocols);
    ssl.setSslOption(QSsl::SslOptionDisableServerNameIndication,false);
    r.setSslConfiguration(ssl);
    r.setRawHeader("Accept-Encoding","identity");
    r.setRawHeader("Cache-Control","no-cache");
    r.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::AlwaysNetwork);
    reply=net.get(r);
    reply->setReadBufferSize(65536);
    connect(reply,SIGNAL(sslErrors(QList<QSslError>)),this,SLOT(tlsErrors(QList<QSslError>)));
    connect(reply,SIGNAL(readyRead()),this,SLOT(read()));
    connect(reply,SIGNAL(finished()),this,SLOT(complete()));
    timer.start(step==Check?15000:90000);
}
void Updater::tlsErrors(const QList<QSslError> &errors){
    if(!reply||sender()!=reply||errors.isEmpty())return;
    QString reason=cn("证书验证失败");
    QStringList codes;
    for(int i=0;i<errors.size();++i){
        QSslError::SslError e=errors[i].error();
        codes<<QString::number(int(e));
        if(e==QSslError::CertificateExpired||e==QSslError::CertificateNotYetValid)
            reason=cn("证书有效期异常，请核对手机日期");
        else if(e==QSslError::HostNameMismatch)reason=cn("更新域名与证书不匹配");
        else if(i==0&&(e==QSslError::UnableToGetLocalIssuerCertificate||
                e==QSslError::UnableToGetIssuerCertificate||e==QSslError::UnableToVerifyFirstCertificate||
                e==QSslError::CertificateUntrusted))reason=cn("无法验证更新证书链");
    }
    tlsProblem=reason+" (TLS "+codes.join(",")+")";
}
void Updater::read(){
    if(!reply)return;
    int cap=step==Check?512:update.bytes;
    if(reply->bytesAvailable()>cap-bytes.size()){show(cn("响应超出大小限制，已停止。"));return;}
    bytes+=reply->readAll();
    if(step==Download)emit status(cn("正在下载 %1%").arg(bytes.size()*100/update.bytes));
}
void Updater::complete(){
    if(!reply||sender()!=reply)return;
    if(!tlsProblem.isEmpty()){show(tlsProblem);return;}
    int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    emit audit(step==Download,code);
    if(code==404&&step==Check){show(cn(beta?"尚未收到 BB10 更新清单，请稍后再试。":"尚未发布 BB10 正式版。"));return;}
    if(code!=200||reply->error()!=QNetworkReply::NoError){
        show(reply->error()==QNetworkReply::SslHandshakeFailedError?
            cn("GitHub TLS 握手失败。\n")+nativeReason+" / Qt "+QString::number(int(reply->error())):
            cn("更新请求失败，HTTP %1，网络码 %2。").arg(code).arg(int(reply->error())));return;
    }
    read();
    if(!reply)return;
    release();
    process();
}
void Updater::process(){
    if(step==Check){
        ota::Version current;
        if(!current.parse(APP_VERSION)||!update.parse(bytes.constData(),bytes.size())){
            show(cn("更新清单格式或应用标识不匹配。"));return;
        }
        QString note=QString::fromUtf8(update.note);
        if(note.length()>48||note.toUtf8()!=QByteArray(update.note)){show(cn("更新说明无效。"));return;}
        int cmp=update.next.compare(current);
        if(cmp<=0){show((cmp==0?cn("当前已是最新版本。"):cn("本机版本更新，无需降级。"))+"\n"+update.version+"  "+note);return;}
        fileName="BiliBerry10-"+QString::fromLatin1(update.version)+".bar";
        show(cn("新版本 %1    ·    %2 KiB\n\n%3\n\n校验后将打开 BAR Installer。")
             .arg(update.version).arg((update.bytes+1023)/1024).arg(note),true);
    }else{
        if(!verified(bytes)){show(cn("安装包大小或 SHA-256 校验失败，未打开安装器。"));return;}
        install();
    }
}
void Updater::timeout(){
    if(step==Handoff){unavailable();return;}
    show(cn("连接 GitHub 超时，请稍后重试。"));
}
void Updater::show(const QString &text,bool ask){
    release();bytes=QByteArray();
    if(quiet&&!ask){step=Idle;quiet=false;return;}
    quiet=false;step=ask?Ask:Info;
    SystemDialog *box=new SystemDialog(this);
    box->setTitle(cn(beta?"测试通道 · 当前 ":"正式通道 · 当前 ") + APP_VERSION);
    box->setBody(text);
    box->confirmButton()->setLabel(ask?cn("下载并安装"):cn("知道了"));
    box->cancelButton()->setLabel(ask?cn("取消"):QString());
    connect(box,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(respond()));
    box->show();
    emit status(QString());
}
void Updater::respond(){
    SystemDialog *box=static_cast<SystemDialog*>(sender());
    box->deleteLater();
    if(step==Ask&&box->result()==SystemUiResult::ConfirmButtonSelection){
        emit status(cn("开始下载"));
        request(Download,QString("v%1/").arg(update.version)+fileName);
    }else step=Idle;
}
bool Updater::verified(const QByteArray &file)const{
    if(file.size()!=update.bytes||!file.startsWith("PK\003\004"))return false;
    unsigned char digest[SHA256_DIGEST_LENGTH];
    return SHA256(reinterpret_cast<const unsigned char*>(file.constData()),file.size(),digest)&&
           QByteArray(reinterpret_cast<const char*>(digest),sizeof(digest)).toHex()==update.hash;
}
bool Updater::store(const QString &directory){
    QDir dir(directory);
    if(!dir.exists())return false;
    QString path=dir.filePath(fileName);
    if(!QFile::exists(path)){
        QTemporaryFile tmp(dir.filePath("BiliBerry10-XXXXXX.part"));
        if(!tmp.open()||tmp.write(bytes)!=bytes.size()||!tmp.flush())return false;
        tmp.close();
        if(!tmp.rename(path))return false;
        tmp.setAutoRemove(false);
    }
    QFile f(path);
    if(!QFileInfo(path).isFile()||QFileInfo(path).isSymLink()||!f.open(QIODevice::ReadOnly)||f.size()!=update.bytes)return false;
    return verified(f.read(update.bytes+1));
}
void Updater::install(){
    QString directory=QDir("shared/downloads").canonicalPath();
    shared=!directory.isEmpty()&&store(directory);
    if(!shared){
        directory=QDir::homePath();
        if(!store(directory)){show(cn("不能保存已校验的安装包，请检查空间和文件权限。"));return;}
    }
    bytes=QByteArray();step=Handoff;
    emit installing();
    InvokeRequest req;
    req.setTarget("com.tbbx.barinstaller.pps.openbar");
    req.setAction("bb.action.OPEN");
    req.setMimeType("application/vnd.blackberry.bar");
    req.setUri(QUrl::fromLocalFile(QDir(directory).filePath(fileName)));
    req.setFileTransferMode(shared?FileTransferMode::Preserve:FileTransferMode::CopyReadOnly);
    InvokeTargetReply *job=invoker.invoke(req);
    if(!job){unavailable();return;}
    connect(job,SIGNAL(finished()),this,SLOT(invoked()));
    timer.start(20000);
}
void Updater::invoked(){
    InvokeTargetReply *job=static_cast<InvokeTargetReply*>(sender());
    job->deleteLater();
    if(step!=Handoff)return;
    timer.stop();
    if(job->error()!=InvokeReplyError::None){unavailable();return;}
    step=Idle;
    emit status(cn("已交给安装器"));
}
void Updater::unavailable(){
    show(cn("无法调起 BAR Installer 2.0。")+
         (shared?cn("安装包已保存到下载目录。\n")+fileName:cn("请安装兼容的安装器后重试。")));
}
