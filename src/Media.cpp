#include "Probe.h"
#include <bb/cascades/WindowProperty>
#include <bb/data/JsonDataAccess>
#include <QDir>
#include <QFileInfo>
#include <QNetworkRequest>
#include <QSslSocket>
#include <QUrl>
using namespace bb::cascades;
using namespace bb::multimedia;
static const unsigned FG=0xfff8f8ff, SOFT=0xffb9bfd2, PINK=0xffff89af, MINT=0xff79e3c1;
static const char sampleId[]="BV1ZDgD6iEyF";

void Probe::mediaPage(){
    finished=expired=hadWindow=failed=started=false;
    showComment=true;
    preview=-1;lastPosition=stage=0;reply=0;network=0;
    Container *frame=box(root,160,173,1120,630,0xff07070e);
    frame->setClipContentToBounds(true);
    video=new ForeignWindowControl;
    video->setWindowId("BiliBerry10Sample");
    // Keep the decoder's source size when scaling the 640x360 clip.
    video->setUpdatedProperties(WindowProperty::Position | WindowProperty::Size | WindowProperty::Visible);
    place(frame,video,0,0,1120,630);
    comment=box(frame,0,42,566,84,0xcf12121a);
    line(comment,0,8,566,46,tr8("BiliBerry    滚动弹幕测试"),FG,true,1);
    comment->setVisible(false);
    Container *track=box(root,64,809,1312,102,0xff12121a);
    box(track,0,46,1312,12,0xff414258);
    progress=box(track,0,46,1,12,PINK);
    progress->setMaxWidth(1312*scale);
    connect(track,SIGNAL(touch(bb::cascades::TouchEvent*)),this,SLOT(drag(bb::cascades::TouchEvent*)));
    clockLabel=line(root,64,915,434,43,"0.0 / 10.0 s",FG,true);
    clipState=line(root,496,915,880,42,tr8("准备播放本地样片"),MINT,true,2);
    message=line(root,64,1006,1312,42,tr8("A 包偏好    ")+previous+tr8("      ·      数字 1 至 4 各响一声"),SOFT);
    net=line(root,64,1094,1312,41,tr8("按 N 单独检查 B 站接口和视频 CDN"),SOFT);
    button(64,1209,475,tr8("空格   播放 / 暂停"),SLOT(tap()),true);
    button(559,1209,330,tr8("L   跳转"),SLOT(seek()));
    button(909,1209,467,tr8("N   检查网络"),SLOT(testNetwork()));
    line(root,64,1367,1312,36,tr8("拖动进度条跳转     ·     R  重播     ·     D  弹幕"),SOFT,false,1);
    player=new MediaPlayer(this);
    connect(player,SIGNAL(playbackCompleted()),this,SLOT(ended()));
    connect(player,SIGNAL(error(bb::multimedia::MediaError::Type,uint)),
            this,SLOT(playbackError(bb::multimedia::MediaError::Type,uint)));
    connect(player,SIGNAL(mediaStateChanged(bb::multimedia::MediaState::Type)),this,SLOT(status()));
    deadline.setSingleShot(true);
    connect(&deadline,SIGNAL(timeout()),this,SLOT(timeout()));
    QTimer *timer=new QTimer(this);
    connect(timer,SIGNAL(timeout()),this,SLOT(tick()));
    timer->start(50);
    QTimer::singleShot(700,this,SLOT(start()));
}
Probe::~Probe(){
    deadline.stop();
    if(reply){reply->disconnect(this);reply->abort();}
    player->disconnect(this);
    player->stop();
    player->reset();
}
void Probe::start(){
    started=true;
    if(player->mediaState()!=MediaState::Unprepared){player->stop();player->reset();}
    preview=-1;lastPosition=0;finished=failed=hadWindow=false;
    QString path=QDir::current().absoluteFilePath("app/native/assets/beat.mp4");
    if(!QFileInfo(path).exists()){failed=true;clipState->setText(tr8("样片路径不可用"));return;}
    player->setWindowId(video->windowId());
    if(!video->windowGroup().isEmpty())player->setWindowGroupId(video->windowGroup());
    MediaError::Type err=player->setVideoOutput(VideoOutput::PrimaryDisplay);
    if(err==MediaError::None)err=player->setSourceUrl(QUrl::fromLocalFile(path));
    if(err==MediaError::None)err=player->play();
    if(err!=MediaError::None)playbackError(err,0);
    else status();
}
void Probe::status(){
    if(failed)return;
    QString s=finished?tr8("已播完"):player->mediaState()==MediaState::Started?tr8("播放中"):
              player->mediaState()==MediaState::Paused?tr8("已暂停"):tr8("载入样片");
    clipState->setText(s+(hadWindow?tr8("   ·   视频窗口已连接"):tr8("   ·   未检测到视频窗口")));
}
void Probe::playbackError(MediaError::Type e,unsigned int pos) {
    if(e==MediaError::None)return;
    failed=true;
    clipState->setText(tr8("播放器错误 %1   ·   %2 ms").arg(int(e)).arg(pos));
    comment->setVisible(false);
}
void Probe::ended(){finished=true;lastPosition=10000;preview=-1;status();tick();}
void Probe::tick(){
    if(failed)return;
    if(!finished && player->mediaState()==MediaState::Started)lastPosition=qMin(10000u,player->position());
    if(!hadWindow && video->isBoundToWindow()){hadWindow=true;status();}
    int t=preview>=0?preview:lastPosition;
    progress->setPreferredWidth(qMax(1.f,1312.f*scale*t/10000.f));
    QString clock=QString::number(t/1000.0,'f',1)+" / 10.0 s";
    if(clockLabel->text()!=clock){clockLabel->setText(clock);status();}
    comment->setVisible(showComment && !finished && lastPosition>0);
    if(!finished)comment->setTranslationX(scale*(1120.f-1686.f*(lastPosition%5000)/5000.f));
}
void Probe::tap(){
    if(!started)return;
    if(failed||finished||player->mediaState()==MediaState::Stopped){start();return;}
    MediaError::Type err=player->mediaState()==MediaState::Started?player->pause():player->play();
    if(err!=MediaError::None)playbackError(err,lastPosition);
    else status();
    focus();
}
void Probe::jump(int t){
    if(failed||finished||!player->isSeekable()){clipState->setText(tr8("请先按 R 重播后再跳转"));return;}
    MediaError::Type err=player->seekTime(qBound(0,t,9900));
    if(err==MediaError::None)lastPosition=qBound(0,t,9900);
    else clipState->setText(tr8("跳转错误 %1").arg(int(err)));
}
void Probe::seek(){jump((lastPosition+2000)%10000);focus();}
void Probe::drag(TouchEvent *e){
    if(e->isCancel()){preview=-1;return;}
    if(e->isDown()||e->isMove()||e->isUp()){
        preview=qBound(0,int(10000.f*e->localX()/(scale*1312)),9900);
        if(e->isUp()){jump(preview);preview=-1;focus();}
    }
}
void Probe::press(KeyEvent *e){
    QString k=e->unicode().toLower();
    if(k==" "||e->key()==32)tap();
    else if(k=="l")seek();
    else if(k=="r"&&started)start();
    else if(k=="d")showComment=!showComment;
    else if(k=="n")testNetwork();
}

// Read-only guest probe. No login cookies, arbitrary redirects or saved CDN URLs.
void Probe::testNetwork(){
    if(reply)return;
    focus();
    if(!QSslSocket::supportsSsl()){net->setText(tr8("系统 Qt 未提供 SSL 接口"));return;}
    if(!network)network=new QNetworkAccessManager(this);
    request(1,QUrl(QString("https://api.bilibili.com/x/web-interface/view?bvid=")+sampleId));
}
void Probe::request(int step,const QUrl &url){
    stage=step;expired=false;
    net->setText(step==1?tr8("1 / 3    检查视频详情"):step==2?tr8("2 / 3    获取公开播放地址"):tr8("3 / 3    检查 CDN 前 64 字节"));
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent","BiliBerry/1.8.1");
    req.setRawHeader("Referer",QByteArray("https://www.bilibili.com/video/")+sampleId+"/");
    req.setRawHeader("Accept-Encoding","identity");
    if(stage==3)req.setRawHeader("Range","bytes=0-63");
    reply=network->get(req);
    reply->setReadBufferSize(step==3?4096:262145);
    connect(reply,SIGNAL(readyRead()),this,SLOT(netReady()));
    connect(reply,SIGNAL(finished()),this,SLOT(netDone()));
    deadline.start(12000);
}
void Probe::timeout(){if(reply){expired=true;reply->abort();}}
void Probe::netReady(){
    if(!reply||sender()!=reply)return;
    if(stage<3 && reply->bytesAvailable()>262144){reply->abort();return;}
    if(stage==3 && reply->bytesAvailable()>=64){
        QNetworkReply *r=reply;reply=0;deadline.stop();r->disconnect(this);
        int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        bool ok=r->peek(64).mid(4,4)=="ftyp" && r->rawHeader("Content-Range").startsWith("bytes 0-63/");
        net->setText(code==206 && ok?tr8("接口正常    ·    CDN 206    ·    MP4 文件头正常"):
                     tr8("接口正常    ·    CDN %1    ·    未确认分段读取").arg(code));
        r->abort();r->deleteLater();
    }
}
void Probe::netDone(){
    if(!reply||sender()!=reply)return;
    QNetworkReply *r=reply;reply=0;deadline.stop();r->deleteLater();
    QString prefix=stage==1?tr8("详情接口   "):stage==2?tr8("播放接口   "):"CDN   ";
    int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(expired){net->setText(prefix+tr8("超时 12 秒"));return;}
    if(r->error()==QNetworkReply::SslHandshakeFailedError){net->setText(prefix+tr8("TLS 握手或证书校验失败"));return;}
    if(r->error()!=QNetworkReply::NoError || code!=200 || stage==3){
        net->setText(prefix+tr8("HTTP %1    网络码 %2").arg(code).arg(int(r->error())));return;
    }
    bb::data::JsonDataAccess data;
    QVariantMap rootMap=data.loadFromBuffer(r->read(262144)).toMap();
    if(data.hasError()||!rootMap.contains("code")){net->setText(prefix+tr8("响应格式异常"));return;}
    if(rootMap.value("code").toInt()!=0){net->setText(prefix+"API "+rootMap.value("code").toString());return;}
    QVariantMap payload=rootMap.value("data").toMap();
    if(stage==1){
        qlonglong cid=payload.value("cid").toLongLong();
        if(cid<1){net->setText(tr8("未获取分 P 编号"));return;}
        request(2,QUrl(QString("https://api.bilibili.com/x/player/playurl?bvid=")+sampleId+
                       "&cid="+QString::number(cid)+"&qn=16&fnval=1&fnver=0&fourk=0"));
    }else{
        QUrl u=QUrl::fromEncoded(payload.value("durl").toList().value(0).toMap().value("url").toString().toUtf8());
        if(!u.isValid()||!u.userInfo().isEmpty()||!u.host().startsWith("upos-")||
           !u.host().endsWith(".bilivideo.com")||u.port()!=-1||(u.scheme()!="http"&&u.scheme()!="https")){
            net->setText(tr8("接口正常    ·    没有适用的公开 CDN"));return;
        }
        u.setScheme("https");
        request(3,u);
    }
}
