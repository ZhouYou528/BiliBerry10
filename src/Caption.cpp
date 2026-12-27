#include "Caption.h"
#include <bb/data/JsonDataAccess>
Caption::Caption(QNetworkAccessManager *m,QObject *parent):QObject(parent),network(m),reply(0){
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(failed()));
}
void Caption::stop(){
    timer.stop();
    if(!reply)return;
    reply->disconnect(this);
    if(!reply->isFinished())reply->abort();
    reply->deleteLater();reply=0;
}
void Caption::clear(){stop();track.lines.clear();}
void Caption::load(const QString &id,const QString &cid){
    clear();bv=id;
    get(QUrl("https://api.bilibili.com/x/player/v2?bvid="+id+"&cid="+cid),true);
}
void Caption::get(const QUrl &url,bool list){
    listing=list;cap=list?131072:524288;
    QNetworkRequest r=guest(url,bv);
    r.setPriority(QNetworkRequest::LowPriority);
    reply=network->get(r);reply->setReadBufferSize(cap+1);
    connect(reply,SIGNAL(readyRead()),this,SLOT(limit()));
    connect(reply,SIGNAL(finished()),this,SLOT(finish()));
    timer.start(12000);
}
void Caption::limit(){
    if(reply&&sender()==reply&&reply->bytesAvailable()>cap)failed();
}
void Caption::failed(){
    stop();emit status(QString::fromUtf8("字幕加载失败"));
}
void Caption::finish(){
    if(!reply||sender()!=reply)return;
    if(reply->error()!=QNetworkReply::NoError||reply->bytesAvailable()>cap||
       reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200){failed();return;}
    QByteArray bytes=reply->readAll();stop();
    bb::data::JsonDataAccess parser;
    QVariantMap data=parser.loadFromBuffer(bytes).toMap();
    if(parser.hasError()){failed();return;}
    if(listing){
        if(data.value("code",-1).toInt()!=0){failed();return;}
        QString link=caption::select(data.value("data").toMap().value("subtitle").toMap().value("subtitles").toList());
        QUrl url=QUrl::fromEncoded(link.toAscii(),QUrl::StrictMode);
        if(url.isValid()&&url.host()=="aisubtitle.hdslb.com"&&url.path().size()>1){get(url,false);return;}
    }else track.read(data.value("body").toList());
    emit status(QString::fromUtf8(track.lines.isEmpty()?"没有可用字幕":"字幕已加载"));
}
