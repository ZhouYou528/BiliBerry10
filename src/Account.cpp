#include "Account.h"
#include "Vault.h"
#include <QNetworkCookieJar>
#include <QNetworkCookie>
#include <QCryptographicHash>
#include <bb/data/JsonDataAccess>
#include <bb/system/SystemPrompt>
#include <bb/system/SystemUiInputField>
#include <bb/system/SystemUiButton>
using namespace bb::system;
static QString cn(const char *s){return QString::fromUtf8(s);}
static qint64 now(){return QDateTime::currentDateTimeUtc().toTime_t();}
static bool valid(const QByteArray &s){
    if(s.isEmpty()||s.size()>1024)return false;
    for(int i=0;i<s.size();++i)if(s[i]<'!'||s[i]>'~'||s[i]==';')return false;
    return true;
}
static QString stem(QString path){return path.section('/',-1).section('.',0,0);}
Account::Account(QSettings *p,QObject *parent):QObject(parent),prefs(p),job(0),expiry(0){
    QTimer *check=new QTimer(this);connect(check,SIGNAL(timeout()),this,SLOT(expireLogin()));check->start(30000);
    retry.setSingleShot(true);guard.setSingleShot(true);
    connect(&retry,SIGNAL(timeout()),this,SLOT(poll()));
    connect(&guard,SIGNAL(timeout()),this,SLOT(timeout()));
}
void Account::stop(){
    retry.stop();guard.stop();
    if(job){job->disconnect(this);job->abort();job->deleteLater();job=0;}
}
void Account::abort(){
    stop();qr.clear();key.clear();password.fill(0);password.clear();
    net.setCookieJar(new QNetworkCookieJar(&net));
    if(!logged()){session.clear();csrf.clear();expiry=0;}
}
bool Account::logged()const{return !mid.isEmpty()&&expiry>now()&&expiry<=now()+2592000&&valid(session);}
void Account::expireLogin(){
    if(!mid.isEmpty()&&!logged()&&!job){
        forget();message=cn("登录已过期，请重新扫码");emit status();
    }
}
void Account::forget(){
    mid.clear();profile.clear();mix.clear();visitor.clear();abort();
    foreach(QNetworkReply *r,apiNet.findChildren<QNetworkReply*>())if(r->isRunning())r->abort();
    prefs->remove("sealed");prefs->sync();message.clear();emit changed();
}
void Account::error(QString s){abort();message=s;emit status();}
void Account::timeout(){error(cn("连接超时，请重试"));}
void Account::limit(){if(job&&job->bytesAvailable()>262144)error(cn("响应过大"));}
void Account::ask(bool save){
    SystemPrompt *p=new SystemPrompt(this);p->setProperty("save",save);
    p->setTitle(save?cn("设置本机解锁口令"):cn("解锁已保存的登录"));
    p->setBody(cn("至少 8 个字符，仅用于本机加密。请勿输入 B 站密码。"));
    p->inputField()->setInputMode(SystemUiInputMode::Password);
    p->inputField()->setMaximumLength(80);
    p->confirmButton()->setLabel(cn("继续"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(entered()));p->show();
}
void Account::begin(bool remember){
    if(logged())return;
    if(!mid.isEmpty())forget();
    abort();message.clear();
    if(remember)ask(true);else read(Generate);
}
void Account::unlock(){if(!logged()){abort();ask(false);}}
void Account::entered(){
    SystemPrompt *p=static_cast<SystemPrompt*>(sender());p->deleteLater();
    if(logged()||p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    if(p->inputFieldTextEntry().size()<8){error(cn("口令过短"));return;}
    password=p->inputFieldTextEntry().toUtf8();
    if(p->property("save").toBool()){read(Generate);return;}
    QByteArray raw=vault::transform(false,prefs->value("sealed").toByteArray(),password);
    password.fill(0);password.clear();
    QList<QByteArray> fields=raw.split('\n');
    if(fields.size()!=3||!valid(fields[1])){error(cn("无法解锁，请检查口令"));return;}
    expiry=fields[0].toLongLong();session=fields[1];csrf=fields[2];
    if(expiry<=now()||expiry>now()+2592000){error(cn("登录过期，请重新扫码"));return;}
    read(Verify);
}
bool Account::authorize(QNetworkRequest &r)const{
    if(!logged()||r.url().scheme()!="https"||r.url().host()!="api.bilibili.com"||
       r.url().port()!=-1||!r.url().userInfo().isEmpty())return false;
    r.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    r.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    r.setRawHeader("Cookie","SESSDATA="+session+(valid(csrf)?"; bili_jct="+csrf:QByteArray())+(valid(visitor)?"; buvid3="+visitor:QByteArray()));
    return true;
}
void Account::read(Step s){
    stop();step=s;
    QString path=s==Verify?"https://api.bilibili.com/x/web-interface/nav":
        "https://passport.bilibili.com/x/passport-login/web/qrcode/"+(s==Generate?QString("generate"):QString("poll?qrcode_key=")+key);
    QNetworkRequest r=guest(QUrl(path),"");
    if(s==Verify){
        if(!valid(session)){error(cn("未取得登录状态"));return;}
        r.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
        r.setRawHeader("Cookie","SESSDATA="+session);
    }
    job=net.get(r);job->setReadBufferSize(262145);guard.start(12000);
    connect(job,SIGNAL(finished()),this,SLOT(finished()));connect(job,SIGNAL(readyRead()),this,SLOT(limit()));
    if(s!=Poll){message=cn(s==Generate?"生成二维码…":"验证登录…");emit status();}
}
void Account::poll(){if(issued.elapsed()>180000)error(cn("二维码过期，请重新扫码"));else read(Poll);}
void Account::finished(){
    if(!job||sender()!=job)return;
    if(job->error()!=QNetworkReply::NoError||job->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200||
       job->bytesAvailable()>262144){error(cn("连接失败，请重试"));return;}
    bb::data::JsonDataAccess json;
    QVariantMap obj=json.loadFromBuffer(job->readAll()).toMap();
    QList<QNetworkCookie> cookies=net.cookieJar()->cookiesForUrl(QUrl("https://api.bilibili.com/x/"));
    foreach(const QNetworkReply::RawHeaderPair &pair,job->rawHeaderPairs())
        if(pair.first.toLower()=="set-cookie")cookies+=QNetworkCookie::parseCookies(pair.second);
    stop();
    if(json.hasError()||obj.value("code",-1).toInt()!=0){error(cn("未通过验证，请重试"));return;}
    QVariantMap d=obj.value("data").toMap();
    if(step==Generate){
        qr=d.value("url").toString();key=d.value("qrcode_key").toString();
        if(!qr.startsWith("https://account.bilibili.com/h5/account-h5/auth/scan-web?")||qr.size()>1024||
           !QRegExp("[a-zA-Z0-9_-]{8,128}").exactMatch(key)){error(cn("无效二维码"));return;}
        issued.start();message=cn("请用哔哩哔哩 App 扫码");retry.start(2200);emit status();return;
    }
    if(step==Poll){
        int code=d.value("code",-1).toInt();
        if(code==86101||code==86090){
            message=cn(code==86090?"已扫码，请在手机确认":"等待扫码");retry.start(2200);emit status();return;
        }
        if(code!=0){error(cn("二维码失效，请重试"));return;}
        foreach(const QNetworkCookie &cookie,cookies){
            if(cookie.name()=="SESSDATA")session=cookie.value();
            if(cookie.name()=="bili_jct")csrf=cookie.value();
        }
        QUrl callback=QUrl::fromEncoded(d.value("url").toString().toLatin1());
        if(callback.scheme()=="https"&&(callback.host()=="passport.bilibili.com"||callback.host()=="www.bilibili.com")){
            if(session.isEmpty())session=callback.encodedQueryItemValue("SESSDATA");
            if(csrf.isEmpty())csrf=callback.encodedQueryItemValue("bili_jct");
        }
        expiry=now()+2592000;qr.clear();read(Verify);return;
    }
    QString id=QString::number(d.value("mid").toLongLong());
    if(!d.value("isLogin").toBool()||id.toLongLong()<=0){error(cn("验证失败，请重新扫码"));return;}
    mid=id;profile=d;
    QVariantMap w=d.value("wbi_img").toMap();
    QString names=stem(w.value("img_url").toString())+stem(w.value("sub_url").toString());
    const int order[]={46,47,18,2,53,8,23,32,15,50,10,31,58,3,45,35,27,43,5,49,33,9,42,19,29,28,14,39,12,38,41,13};
    mix.clear();if(names.size()==64)for(int i=0;i<32;++i)mix+=names[order[i]];
    message.clear();
    if(!password.isEmpty()){
        QByteArray blob=vault::transform(true,QByteArray::number(expiry)+"\n"+session+"\n"+csrf,password);
        if(!blob.isEmpty()){prefs->setValue("sealed",blob);prefs->sync();}
        if(blob.isEmpty()||prefs->status()!=QSettings::NoError)message=cn("保存失败，仅本次登录");
    }
    apiNet.setCookieJar(new QNetworkCookieJar(&apiNet));
    abort();emit changed();
}
QString Account::recommended(int n)const{
    if(!logged()||mix.size()!=32)return "";
    QString q=QString("fresh_idx=%1&fresh_type=4&ps=10&wts=%2").arg(n).arg(now());
    return "web-interface/wbi/index/top/feed/rcmd?"+q+"&w_rid="+
        QString::fromLatin1(QCryptographicHash::hash((q+mix).toUtf8(),QCryptographicHash::Md5).toHex());
}

QNetworkReply *Account::submit(const QString &path,const QByteArray &form,const QString &aid,bool spend){
    if(!QRegExp("[a-z0-9/-]+").exactMatch(path)||!QRegExp("[a-fA-F0-9]{32}").exactMatch(QString::fromLatin1(csrf)))return 0;
    if(spend&&(aid.toLongLong()<1||visitor.isEmpty()))return 0;
    QNetworkRequest r=guest(QUrl("https://api.bilibili.com/x/"+path),"");
    if(!authorize(r))return 0;
    r.setRawHeader("Origin","https://www.bilibili.com");
    r.setRawHeader("Referer",spend?"https://www.bilibili.com/video/av"+aid.toAscii()+"/":QByteArray("https://www.bilibili.com/"));
    r.setRawHeader("Content-Type","application/x-www-form-urlencoded");
    QNetworkReply *reply=apiNet.post(r,form+"&csrf="+csrf);
    reply->setReadBufferSize(131073);
    QTimer *alarm=new QTimer(reply);alarm->setSingleShot(true);
    connect(alarm,SIGNAL(timeout()),this,SLOT(expireJob()));alarm->start(14000);
    return reply;
}
void Account::report(const QString &aid,const QString &cid,int progress){
    if(aid.toLongLong()<=0||cid.toLongLong()<=0||progress< -1||progress>86400)return;
    QNetworkReply *r=submit("v2/history/report","aid="+aid.toAscii()+"&cid="+cid.toAscii()+"&progress="+QByteArray::number(progress));
    if(r)connect(r,SIGNAL(finished()),r,SLOT(deleteLater()));
}

void Account::expireJob(){
    QNetworkReply *r=qobject_cast<QNetworkReply*>(sender()->parent());
    if(r&&r->isRunning())r->abort();
}

bool Account::setVisitor(QByteArray id){
    if(!QRegExp("[A-Za-z0-9_.-]{1,128}").exactMatch(QString::fromLatin1(id)))return false;
    visitor=id;return true;
}
