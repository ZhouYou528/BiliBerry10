#include "Updater.h"
#include <bb/system/InvokeRequest>
#include <bb/system/InvokeTargetReply>
#include <bb/system/SystemDialog>
#include <bb/system/SystemUiButton>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QDateTime>
#include <openssl/sha.h>

using namespace bb::system;
static QString cn(const char *s){return QString::fromUtf8(s);}
static const char base[]="https://raw.githubusercontent.com/ZhouYou528/BiliBerry10/ota/";
Updater::Updater():step(Idle),reply(0),shared(false){
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(timeout()));
}
Updater::~Updater(){release();}
void Updater::release(){
    timer.stop();
    if(reply){
        reply->disconnect(this);
        if(!reply->isFinished())reply->abort();
        reply->deleteLater();reply=0;
    }
}
void Updater::check(){
    if(step!=Idle)return;
    emit status(cn("正在检查更新"));
    request(Check,"latest.txt?t="+QString::number(QDateTime::currentDateTime().toTime_t()));
}
void Updater::request(Step stage,const QString &path){
    step=stage;bytes.clear();
    QNetworkRequest r(QUrl(QString::fromLatin1(base)+path));
    r.setRawHeader("Accept-Encoding","identity");
    r.setRawHeader("Cache-Control","no-cache");
    r.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::AlwaysNetwork);
    reply=net.get(r);
    reply->setReadBufferSize(65536);
    connect(reply,SIGNAL(readyRead()),this,SLOT(read()));
    connect(reply,SIGNAL(finished()),this,SLOT(complete()));
    timer.start(stage==Check?15000:90000);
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
    int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(code==404&&step==Check){show(cn("尚未收到 BB10 更新清单，请稍后再试。"));return;}
    if(code!=200||reply->error()!=QNetworkReply::NoError){
        show(reply->error()==QNetworkReply::SslHandshakeFailedError?
            cn("GitHub 安全连接失败，请检查系统时间和证书。"):
            cn("更新请求失败，HTTP %1，网络码 %2。").arg(code).arg(int(reply->error())));return;
    }
    read();
    if(!reply)return;
    release();
    if(step==Check){
        ota::Version current;
        if(!current.parse(APP_VERSION)||!update.parse(bytes.constData(),bytes.size())){
            show(cn("更新清单格式或应用标识不匹配。"));return;
        }
        QString note=QString::fromUtf8(update.note);
        if(note.length()>48||note.toUtf8()!=QByteArray(update.note)){show(cn("更新说明无效。"));return;}
        int cmp=update.next.compare(current);
        if(cmp<=0){show(cmp==0?cn("已是最新测试版。"):cn("本机版本更新，无需降级。"));return;}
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
    step=ask?Ask:Info;
    SystemDialog *box=new SystemDialog(this);
    box->setTitle(cn("软件更新    ·    当前 ") + APP_VERSION);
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
