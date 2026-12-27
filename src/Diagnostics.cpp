#include "Diagnostics.h"
#include "Channel.h"
#include "Stream.h"
#include "UpdateInfo.h"
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QDateTime>
#include <QSslSocket>
#include <bb/data/JsonDataAccess>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemDialog>
#include <bb/system/SystemPrompt>
#include <bb/system/SystemUiButton>
#include <bb/system/SystemUiInputField>
#include <openssl/sha.h>
using namespace bb::system;
static QString cn(const char *s){return QString::fromUtf8(s);}
static const bool development=BB10_TEST_FEED!=0;
static const char *names[]={"START","SELF","API","ONLINE","OFFLINE","CLOCK","BUFFER","ERROR","ENGINE","OTA","BAR","STOP"};
Diagnostics::Diagnostics(QSettings *p,QObject *owner):QObject(owner),prefs(p),job(0),shown(false){
    timer.setSingleShot(true);connect(&timer,SIGNAL(timeout()),this,SLOT(timeout()));
    QStringList stored=p->value("diagnostic/events").toStringList().mid(0,100);
    QRegExp valid("[0-9: -]{19} [A-Z]{3,8} -?[0-9]{1,11} -?[0-9]{1,11}");
    foreach(QString s,stored)if(valid.exactMatch(s))lines<<s;
    log(Launch);
}
void Diagnostics::log(Event id,int a,int b){
    lines.prepend(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss")+" "+names[id]+" "+QString::number(a)+" "+QString::number(b));
    while(lines.size()>100)lines.removeLast();
    prefs->setValue("diagnostic/events",lines);
}
void Diagnostics::otaEvent(int code,int value){log(code?Package:Manifest,value);}
bool Diagnostics::testFeed()const{
    return channel::testing(development,prefs->value("ota/admin").toBool(),prefs->value("ota/beta",development).toBool());
}
void Diagnostics::show(){
    if(shown)return;
    shown=true;
    SystemListDialog *p=new SystemListDialog(this);
    p->setTitle(cn("诊断 · " APP_VERSION)+cn(testFeed()?" · 测试":" · 正式"));
    p->appendItem(cn("离线自检"));p->appendItem(cn("测试 B 站 API 连接"));p->appendItem(cn("最近 12 条记录"));
    p->appendItem(cn("导出日志到下载目录"));p->appendItem(cn("清除日志"));p->appendItem(cn("检查更新"));
    bool admin=prefs->value("ota/admin").toBool();
    p->appendItem(cn(admin?"关闭本机管理员入口":"激活管理员入口"));
    if(development||admin)p->appendItem(cn(testFeed()?"切换到正式通道":"切换到测试通道"));
    p->confirmButton()->setLabel(cn("打开"));p->cancelButton()->setLabel(cn("返回"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(chosen()));p->show();
}
void Diagnostics::report(QString s){
    SystemDialog *d=new SystemDialog(this);d->setTitle(cn("诊断 · " APP_VERSION));d->setBody(s);
    d->confirmButton()->setLabel(cn("知道了"));d->cancelButton()->setLabel(QString());
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),d,SLOT(deleteLater()));d->show();
}
void Diagnostics::chosen(){
    SystemListDialog *d=static_cast<SystemListDialog*>(sender());d->deleteLater();shown=false;
    if(d->result()!=SystemUiResult::ConfirmButtonSelection)return;
    switch(d->selectedIndices().value(0,-1)){
    case 0:{
        ota::Version v;int first=0,last=0;
        bool parsers=v.parse(APP_VERSION)&&wire::range("bytes=1-9",10,first,last)&&first==1&&last==9;
        QTemporaryFile f(QDir::homePath()+"/check-XXXXXX");
        bool disk=f.open()&&f.write("check",5)==5&&f.flush()&&f.seek(0)&&f.readAll()=="check";
        bool tls=QSslSocket::supportsSsl();
        bool cert=QFileInfo("app/native/assets/isrg-root-x1.crt").size()>300;
        bool media=QFileInfo("app/native/assets/beat.mp4").size()>1024;
        log(SelfTest,(parsers?1:0)+(disk?2:0)+(tls?4:0)+(cert?8:0)+(media?16:0));
        report(cn("版本与 Range %1\n私有区读写 %2\nQt SSL %3\n更新证书文件 %4\n本地样片文件 %5\n实际解码请用本地音画测试。")
            .arg(parsers?"OK":"FAIL").arg(disk?"OK":"FAIL").arg(tls?"OK":"FAIL").arg(cert?"OK":"FAIL").arg(media?"OK":"FAIL"));break;
    }
    case 1:{
        if(job)return;
        job=net.get(guest(QUrl("https://api.bilibili.com/x/web-interface/nav"),""));
        job->setReadBufferSize(131073);connect(job,SIGNAL(finished()),this,SLOT(received()));timer.start(12000);break;
    }
    case 2:report(QStringList(lines.mid(0,12)).join("\n"));break;
    case 3:{
        QString dir=QDir("shared/downloads").canonicalPath();
        if(dir.isEmpty()){report(cn("下载目录不可用"));return;}
        QTemporaryFile out(dir+"/BiliBerry10-XXXXXX.txt");
        QByteArray data=("BiliBerry10 " APP_VERSION "\n"+lines.join("\n")+"\n").toUtf8();
        if(out.open()&&out.write(data)==data.size()&&out.flush()){
            out.setAutoRemove(false);report(cn("已保存到下载目录\n")+QFileInfo(out.fileName()).fileName());
        }else report(cn("无法保存，请检查权限"));break;
    }
    case 4:{
        SystemDialog *q=new SystemDialog(this);q->setTitle(cn("清空本机日志？"));q->confirmButton()->setLabel(cn("清除"));
        q->cancelButton()->setLabel(cn("取消"));connect(q,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(clearLog()));q->show();break;
    }
    case 5:emit check();break;
    case 6:{
        if(prefs->value("ota/admin").toBool()){
            prefs->remove("ota/admin");prefs->remove("ota/beta");prefs->sync();show();return;
        }
        SystemPrompt *q=new SystemPrompt(this);q->setTitle(cn("本机管理员激活码"));
        q->inputField()->setInputMode(SystemUiInputMode::Password);q->inputField()->setMaximumLength(32);
        q->confirmButton()->setLabel(cn("激活"));q->cancelButton()->setLabel(cn("取消"));
        connect(q,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(entered()));q->show();break;
    }
    case 7:
        if(development||prefs->value("ota/admin").toBool()){
            prefs->setValue("ota/beta",!testFeed());prefs->sync();show();
        }
    }
}
void Diagnostics::entered(){
    SystemPrompt *p=static_cast<SystemPrompt*>(sender());p->deleteLater();
    if(p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    QByteArray key=p->inputFieldTextEntry().toLatin1().trimmed().toLower();
    unsigned char sum[SHA256_DIGEST_LENGTH];
    bool valid=key.size()==32&&SHA256(reinterpret_cast<const unsigned char*>(key.constData()),key.size(),sum)&&
        QByteArray(reinterpret_cast<const char*>(sum),sizeof(sum)).toHex()=="f8c8b7365748d984bb2d7226edc0f2af3fc30698efa6ef3adb7807b1e3cf0880";
    key.fill(0);
    if(!valid){report(cn("激活码无效"));return;}
    prefs->setValue("ota/admin",true);prefs->setValue("ota/beta",true);prefs->sync();show();
}
void Diagnostics::clearLog(){
    SystemDialog *d=static_cast<SystemDialog*>(sender());d->deleteLater();
    if(d->result()==SystemUiResult::ConfirmButtonSelection){lines.clear();prefs->remove("diagnostic/events");prefs->sync();}
}
void Diagnostics::received(){
    timer.stop();QNetworkReply *r=job;job=0;r->deleteLater();
    int http=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bb::data::JsonDataAccess json;
    QVariantMap data=json.loadFromBuffer(r->readAll()).toMap();
    bool ok=!r->error()&&http==200&&!json.hasError()&&data.contains("code");
    log(Network,http,r->error());
    report(cn(ok?"B 站访客接口可达":"未能确认接口可达")+QString("\nHTTP %1 / Qt %2").arg(http).arg(int(r->error())));
}
void Diagnostics::timeout(){if(job)job->abort();}
