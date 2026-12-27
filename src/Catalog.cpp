#include "Catalog.h"
#include "Inflate.h"
#include <bb/data/JsonDataAccess>
#include <QSslSocket>

static QString cn(const char *s){return QString::fromUtf8(s);}
static QString clean(const QString &s){
    return s.simplified().left(128);
}
Catalog::Catalog(QNetworkAccessManager *manager,QObject *parent):
    QObject(parent),part(0),network(manager),reply(0),step(View),segment(-1),loaded(-1),prior(-1),limitBytes(0){
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(timeout()));
}
void Catalog::stop(){
    timer.stop();
    if(reply){
        reply->disconnect(this);
        if(!reply->isFinished())reply->abort();
        reply->deleteLater();reply=0;
    }
}
void Catalog::cancel(){
    stop();cues.clear();dmInfo.clear();segment=loaded=prior=-1;
}
void Catalog::invalidateSource(){
    sourceAge.invalidate();cachedUrls.clear();cachedCid.clear();
}
void Catalog::load(const QString &id,int index){
    cancel();
    if(!QSslSocket::supportsSsl()){emit failed(cn("系统 SSL 不可用"));return;}
    part=index;
    if(bv==id&&!pages.isEmpty()){playUrl();return;}
    invalidateSource();
    pages.clear();title.clear();owner.clear();bv=id;
    request(View,"web-interface/view?bvid="+bv);
}
void Catalog::request(Step action,const QString &path){
    step=action;
    limitBytes=step==View?2097152:step==Play?262144:1048576;
    QNetworkRequest r=guest(QUrl("https://api.bilibili.com/x/"+path),bv);
    if(step==Danmaku)r.setPriority(QNetworkRequest::LowPriority);
    else r.setRawHeader("Accept-Encoding","gzip");
    reply=network->get(r);
    reply->setReadBufferSize(limitBytes+1);
    connect(reply,SIGNAL(readyRead()),this,SLOT(limit()));
    connect(reply,SIGNAL(finished()),this,SLOT(complete()));
    timer.start(15000);
}
void Catalog::error(QString reason){
    stop();
    if(step==Danmaku){dmInfo=cn("弹幕")+reason;return;}
    emit failed((step==View?cn("详情 "):cn("播放地址 "))+reason);
}
void Catalog::limit(){
    if(reply&&sender()==reply&&reply->bytesAvailable()>limitBytes)error(cn("响应过大"));
}
void Catalog::timeout(){if(reply)error(cn("超时"));}
void Catalog::complete(){
    if(!reply||sender()!=reply)return;
    int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(reply->error()!=QNetworkReply::NoError||code!=200){
        error(reply->error()==QNetworkReply::SslHandshakeFailedError?cn("TLS 失败"):
              QString("HTTP %1 / %2").arg(code).arg(int(reply->error())));return;
    }
    if(reply->bytesAvailable()>limitBytes){error(cn("响应过大"));return;}
    QByteArray encoding=reply->rawHeader("Content-Encoding").trimmed().toLower();
    QByteArray body=reply->readAll();
    stop();
    if(step==Danmaku){parseDm(body);return;}
    if(encoding=="gzip"){
        QByteArray json;
        json.resize(limitBytes+1);
        int size=wire::inflateJson(body.constData(),body.size(),json.data(),json.size());
        if(size<=0||size>limitBytes){error(cn("压缩数据无效"));return;}
        json.truncate(size);body.swap(json);
    }
    bb::data::JsonDataAccess json;
    QVariantMap envelope=json.loadFromBuffer(body).toMap();
    if(json.hasError()||!envelope.contains("code")){error(cn("格式异常"));return;}
    if(envelope["code"].toInt()!=0){error("API "+envelope["code"].toString());return;}
    QVariantMap data=envelope["data"].toMap();
    if(step==View)parseView(data);else parsePlay(data);
}
void Catalog::parseView(const QVariantMap &data){
    if(data.value("bvid").toString()!=bv){error(cn("BV 不匹配"));return;}
    title=clean(data.value("title").toString());
    owner=clean(data.value("owner").toMap().value("name").toString());
    QVariantList list=data.value("pages").toList();
    if(list.isEmpty())list.append(data);
    QList<VideoPart> parsed;
    for(int i=0;i<list.size()&&i<1024;++i){
        QVariantMap row=list[i].toMap();
        // JsonDataAccess may represent a numeric CID as double on BB10.
        qlonglong cid=row.value("cid").toLongLong();
        if(cid<=0){error(cn("分 P 编号无效"));return;}
        VideoPart p;
        p.cid=QString::number(cid);
        p.name=clean(row.value("part").toString());
        p.duration=qBound(0,row.value("duration").toInt(),86400)*1000;
        QVariantMap dim=row.value("dimension",data.value("dimension")).toMap();
        p.dimensions=QSize(dim.value("width").toInt(),dim.value("height").toInt());
        if(dim.value("rotate").toInt()==1)p.dimensions.transpose();
        parsed.append(p);
    }
    pages=parsed;viewData=data;
    playUrl();
}
void Catalog::playUrl(){
    if(!requestedCid.isEmpty()){
        for(int i=0;i<pages.size();++i)if(requestedCid==pages[i].cid){part=i;break;}
    }
    if(part<0||part>=pages.size())part=0;
    emit details();
    if(sourceAge.isValid()&&sourceAge.elapsed()<60000&&cachedCid==pages[part].cid){
        emit ready(cachedUrls,cachedBytes,cachedDuration);return;
    }
    invalidateSource();
    request(Play,"player/playurl?bvid="+bv+"&cid="+pages[part].cid+"&qn=16&fnval=1&fnver=0&fourk=0");
}
void Catalog::parsePlay(const QVariantMap &data){
    QVariantList files=data.value("durl").toList();
    if(data.value("is_preview").toBool()){error(cn("仅提供试看"));return;}
    if(data.value("format").toString()!="mp4"||data.value("video_codecid").toInt()!=7||
       files.size()!=1||data.value("quality").toInt()!=16){error(cn("无可用 360p MP4"));return;}
    QVariantMap file=files.first().toMap();
    qlonglong size=file.value("size").toLongLong();
    if(size<32||size>512*1024*1024){error(cn("大小超限"));return;}
    QVariantList candidates=file.value("backup_url").toList();
    candidates.prepend(file.value("url"));
    QList<QUrl> sources;
    for(int i=0;i<candidates.size()&&sources.size()<2;++i){
        QUrl u=allowedMedia(candidates[i].toString());
        if(!u.isEmpty()&&!sources.contains(u))sources.append(u);
    }
    if(sources.isEmpty()){error(cn("无可用 CDN"));return;}
    int ms=data.value("timelength").toInt();
    if(ms<1||ms>86400000)ms=pages[part].duration;
    cachedUrls=sources;cachedCid=pages[part].cid;
    cachedBytes=int(size);cachedDuration=ms;sourceAge.start();
    emit ready(sources,int(size),ms);
}
void Catalog::sync(int ms){
    if(pages.isEmpty()||(reply&&step!=Danmaku))return;
    int want=ms/wire::Span;
    if(want==loaded&&(ms%wire::Span)>wire::Span-15000&&pages[part].duration>(want+1)*wire::Span)++want;
    if(want==segment||want==loaded||want==prior)return;
    stop();
    segment=want;
    dmInfo=cn("加载弹幕");
    request(Danmaku,"v2/dm/web/seg.so?type=1&oid="+pages[part].cid+"&segment_index="+QString::number(want+1));
}
void Catalog::parseDm(const QByteArray &bytes){
    wire::Cue items[wire::Count];
    if(!wire::comments(bytes.constData(),bytes.size(),segment*wire::Span,items)){
        error(cn("格式异常"));return;
    }
    prior=segment==loaded+1?loaded:-1;
    if(prior<0)cues.clear();
    loaded=segment;
    while(!cues.isEmpty()&&cues.begin().key()<(loaded-1)*wire::Span)cues.erase(cues.begin());
    int count=0;
    for(int i=0;i<wire::Count;++i){
        const wire::Cue &cue=items[i];
        if(!cue.len)continue;
        QString text=QString::fromUtf8(cue.text,cue.len).simplified();
        if(text.isEmpty())continue;
        Note note;note.text=text.left(80);note.mode=cue.mode;note.color=cue.color;
        cues[cue.ms]=note;++count;
    }
    dmInfo=count?cn("弹幕 %1 条").arg(count):cn("本段无弹幕");
}
