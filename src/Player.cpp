#include "Player.h"
#include <bb/cascades/Application>
#include <bb/cascades/Page>
#include <bb/cascades/ImageView>
#include <bb/cascades/AbsoluteLayout>
#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/LayoutUpdateHandler>
#include <bb/cascades/OrientationSupport>
#include <bb/cascades/SupportedDisplayOrientation>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TapHandler>
#include <bb/cascades/KeyListener>
#include <bb/cascades/WindowProperty>
#include <bb/cascades/StockCurve>
#include <bb/device/DisplayInfo>
#include <bb/system/SystemPrompt>
#include <bb/system/SystemDialog>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemUiInputField>
#include <bb/system/SystemUiButton>
#include <QDir>
#include <QRegExp>
#include <sys/keycodes.h>

using namespace bb::cascades;
using namespace bb::system;
using namespace layout;
static const unsigned bg=0xff11121b,panel=0xff262839,soft=0xffbabed5,fg=0xfff8f8ff,
                      rose=0xffff92b5,ink=0xff35112b,mint=0xff84e4c0;
static QString cn(const char *s){return Preferences::label(s);}
static QString stamp(int ms){
    int sec=ms/1000;
    QString s=QString("%1:%2").arg((sec/60)%60,2,10,QChar('0')).arg(sec%60,2,10,QChar('0'));
    return sec<3600?s:QString::number(sec/3600)+":"+s;
}
static void attach(Container *parent,Control *control){
    control->setLayoutProperties(new AbsoluteLayoutProperties);
    parent->add(control);
}
static void place(Control *c,Box r){
    AbsoluteLayoutProperties *p=static_cast<AbsoluteLayoutProperties*>(c->layoutProperties());
    p->setPositionX(r.x);p->setPositionY(r.y);
    c->setMaxWidth(r.w);c->setMaxHeight(r.h);
    c->setPreferredSize(r.w,r.h);
}
Container *Player::box(Container *parent,unsigned color){
    Container *c=new Container;
    c->setLayout(new AbsoluteLayout);
    c->setBackground(Color::fromARGB(color));
    attach(parent,c);
    return c;
}
Label *Player::label(Container *parent,const QString &s,unsigned rgb,bool bold,int align){
    Label *l=new Label;
    l->setTextFormat(TextFormat::Plain);
    l->setText(s);
    TextStyleDefinition *t=l->textStyle();
    t->setFontSize(FontSize::PointValue);
    t->setColor(Color::fromARGB(rgb));
    if(bold)t->setFontWeight(FontWeight::Bold);
    t->setTextAlign(align==1?TextAlign::Center:align==2?TextAlign::Right:TextAlign::Left);
    attach(parent,l);return l;
}
void Player::text(Label *l,Box r,int px){
    l->textStyle()->setFontSizeValue(px*72.f/dpi);
    int dy=qMax(0,(r.h-px*15/10)/2);
    place(l,Box(r.x,r.y+dy,r.w,r.h-dy));
}
void Player::hit(Container *c,int action){
    TapHandler *tap=new TapHandler;
    tap->setProperty("choice",action);
    connect(tap,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(clicked()));
    c->addGestureHandler(tap);
}
Player::Player():scene(new Container),root(new Container),full(false),autoNext(false),background(false),listen(false),browsing(true),dpi(0),prefs(QDir::homePath()+"/passport.ini",QSettings::IniFormat),
    engine(new Engine),catalog(&network,this),subtitle(&network,this),stream(&network,this),generation(0),position(0),
    duration(0),volume(playback::volume(prefs.value("volume",100).toInt(),!prefs.contains("channelV2"))),preview(-1),index(0),
    pendingResume(0),firstFrame(-1),phase(Idle),local(false),dm(prefs.value("dm",true).toBool()),dialog(false),buffering(false){
    subtitles=false;
    connect(&subtitle,SIGNAL(status(QString)),this,SLOT(tell(QString)));
    autoNext=prefs.value("autoplay",false).toBool();
    bv=prefs.value("lastBV","BV1b7411N7P2").toString();
    if(!wire::bv(bv.toAscii().constData()))bv="BV1b7411N7P2";
    index=qBound(0,prefs.value("part",0).toInt(),1023);
    pendingResume=qBound(0,prefs.value("ms",0).toInt(),86400000);
    bb::device::DisplayInfo display;
    QSize screen=display.pixelSize();
    dpi=display.resolution().width()*.0254f;
    if(dpi<100||dpi>800)dpi=qMax(220.f,qMin(screen.width(),screen.height())/3.18f);
    scene->setLayout(new AbsoluteLayout);
    scene->setBackground(Color::fromARGB(bg));
    attach(scene,root);root->setVisible(false);
    cloudPosition=-1;
    account=new Account(&prefs,this);
    diagnostics=new Diagnostics(&prefs,this);
    options=new Preferences(&prefs,account,this);
    browser=new Browser(&prefs,dpi,this,account);
    attach(scene,browser->root);
    connect(browser,SIGNAL(play(QString,int)),this,SLOT(playFromBrowser(QString,int)));
    connect(browser,SIGNAL(cloudVideo(QString,QString,int,int)),this,SLOT(fromCloud(QString,QString,int,int)));
    downloads=new Downloads(&prefs,this);offlineMs=0;
    connect(browser,SIGNAL(offlineMenu()),downloads,SLOT(show()));
    connect(downloads,SIGNAL(play(QString,QString,int,int)),this,SLOT(playFile(QString,QString,int,int)));
    connect(downloads,SIGNAL(notify(QString)),this,SLOT(tell(QString)));
    connect(downloads,SIGNAL(notify(QString)),browser,SLOT(notice(QString)));
    connect(browser,SIGNAL(update()),this,SLOT(checkUpdate()));
    connect(&updater,SIGNAL(status(QString)),browser,SLOT(status(QString)));
    root->setLayout(new AbsoluteLayout);
    info=new Browser(&prefs,dpi,this,account,true);
    attach(root,info->root);
    info->root->setVisible(false);
    connect(info,SIGNAL(play(QString,int)),this,SLOT(playFromBrowser(QString,int)));
    root->setBackground(Color::fromARGB(bg));
    root->setFocusPolicy(FocusPolicy::KeyAndTouch);
    KeyListener *listener=new KeyListener;
    connect(listener,SIGNAL(keyPressed(bb::cascades::KeyEvent*)),this,SLOT(press(bb::cascades::KeyEvent*)));
    root->addKeyListener(listener);
    frame=box(root,0xff080912);
    fade.setSingleShot(true);
    connect(&fade,SIGNAL(timeout()),this,SLOT(chrome()));
    ImageView *image=new ImageView;
    image->setImageSource(QUrl("asset:///icon.png"));
    logo=image;attach(root,logo);
    brand=label(root,cn("‹  返回"),rose,true);
    TapHandler *back=new TapHandler;
    connect(back,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(browse()));
    brand->addGestureHandler(back);
    frame->setClipContentToBounds(true);
    video=new ForeignWindowControl;
    video->setWindowId("BiliBerryM1");
    video->setUpdatedProperties(WindowProperty::Position|WindowProperty::Size|WindowProperty::Visible);
    attach(frame,video);
    poster=label(frame,cn("点按播放"),fg,true,1);
    hint=label(frame,cn("访客模式    ·    360p"),rose,false,1);
    hit(frame,Actions);
    comment=new Container;
    comment->setLayout(new AbsoluteLayout);
    attach(frame,comment);
    shadow=label(comment,"",0xc0000000,true,1);
    cue=label(comment,"",0xffffffff,true,1);
    scroll=new TranslateTransition;
    scroll->setTarget(comment);
    scroll->setEasingCurve(StockCurve::Linear);
    comment->addAnimation(scroll);
    comment->setVisible(false);
    subShadow=label(frame,"",0xe0000000,true,1);
    subText=label(frame,"",0xffffffff,true,1);
    subShadow->setMultiline(true);subText->setMultiline(true);
    track=box(root,bg);
    rail=box(track,0xff414359);
    fill=box(track,rose);
    dot=box(track,rose);
    connect(track,SIGNAL(touch(bb::cascades::TouchEvent*)),this,SLOT(drag(bb::cascades::TouchEvent*)));
    clockText=label(root,"",soft,true);
    status=label(root,cn("就绪"),mint,false,2);
    ticker=label(root,"",fg,true);
    ticker->setVisible(false);readStyles();
    TapHandler *stats=new TapHandler;
    connect(stats,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(timing()));
    status->addGestureHandler(stats);
    const char *actions[Actions]={"更多","连播","−10 秒","播放","+10 秒","弹幕","全屏"};
    for(int i=0;i<Actions;++i){
        keys[i]=box(root,i==Play?rose:i==AutoPlay?0xff412638:panel);
        captions[i]=label(keys[i],cn(actions[i]),i==Play?ink:i==AutoPlay?rose:fg,true,1);
        hit(keys[i],i);
    }
    connect(account,SIGNAL(changed()),this,SLOT(accountChanged()));
    connect(browser,SIGNAL(diagnostics()),diagnostics,SLOT(show()));
    connect(diagnostics,SIGNAL(check()),this,SLOT(checkUpdate()));
    connect(&updater,SIGNAL(audit(int,int)),diagnostics,SLOT(otaEvent(int,int)));
    QTimer::singleShot(6000,this,SLOT(autoCheck()));
    connect(browser,SIGNAL(options()),options,SLOT(show()));
    connect(options,SIGNAL(changed()),browser,SLOT(theme()));
    connect(options,SIGNAL(changed()),info,SLOT(theme()));
    connect(options,SIGNAL(changed()),this,SLOT(applyOptions()));
    connect(options,SIGNAL(info(QString)),browser,SLOT(notice(QString)));
    connect(options,SIGNAL(info(QString)),this,SLOT(tell(QString)));
    applyOptions();
    engine->moveToThread(&thread);
    connect(&thread,SIGNAL(finished()),engine,SLOT(deleteLater()));
    connect(this,SIGNAL(start(int,QUrl,QString,QString,int,int)),engine,SLOT(open(int,QUrl,QString,QString,int,int)));
    connect(this,SIGNAL(command(int,int,int)),engine,SLOT(command(int,int,int)));
    connect(this,SIGNAL(stop()),engine,SLOT(release()));
    connect(engine,SIGNAL(snapshot(int,int,int,int,QSize,bool)),this,SLOT(refresh(int,int,int,int,QSize,bool)));
    connect(engine,SIGNAL(issue(int,int,int)),this,SLOT(issue(int,int,int)));
    connect(engine,SIGNAL(completed(int)),this,SLOT(completed(int)));
    thread.start();
    connect(&catalog,SIGNAL(details()),this,SLOT(details()));
    connect(&catalog,SIGNAL(ready(QList<QUrl>,int,int)),this,SLOT(ready(QList<QUrl>,int,int)));
    connect(&catalog,SIGNAL(failed(QString)),this,SLOT(fail(QString)));
    connect(&stream,SIGNAL(fault(QString)),this,SLOT(streamError(QString)));
    connect(&updater,SIGNAL(status(QString)),this,SLOT(updateStatus(QString)));
    connect(&updater,SIGNAL(installing()),this,SLOT(prepareInstall()));
    connect(&heartbeat,SIGNAL(timeout()),this,SLOT(heartbeatTick()));
    heartbeat.start(500);
    LayoutUpdateHandler *handler=new LayoutUpdateHandler(scene);
    connect(handler,SIGNAL(layoutFrameChanged(QRectF)),this,SLOT(resize(QRectF)));
    plan.w=plan.h=0;
    resize(QRectF(0,0,screen.width(),screen.height()));
    controls();
    connect(Application::instance(),SIGNAL(thumbnail()),this,SLOT(inactive()));
    connect(Application::instance(),SIGNAL(invisible()),this,SLOT(inactive()));
    connect(Application::instance(),SIGNAL(fullscreen()),this,SLOT(foreground()));
    connect(Application::instance(),SIGNAL(aboutToQuit()),this,SLOT(save()));
    QTimer *checkpoint=new QTimer(this);
    connect(checkpoint,SIGNAL(timeout()),this,SLOT(save()));
    checkpoint->start(15000);
    QTimer::singleShot(180,this,SLOT(focus()));
}
Player::~Player(){
    save();heartbeat.stop();catalog.cancel();stream.close();
    QMetaObject::invokeMethod(engine,"release",Qt::BlockingQueuedConnection);
    thread.quit();thread.wait();
}
void Player::focus(){if(!browsing)root->requestFocus();}
void Player::checkUpdate(){updater.check(diagnostics->testFeed());}
void Player::autoCheck(){
    if(browsing&&!background&&!dialog&&account->qr.isEmpty())updater.check(diagnostics->testFeed(),true);
}
void Player::browse(){
    if(browsing||dialog)return;
    cloudPosition=-1;catalog.requestedCid.clear();
    if(full){fullscreen();return;}
    subtitles=false;subtitle.clear();
    info->suspend();info->root->setVisible(false);
    diagnostics->log(Diagnostics::Stop,position,duration);
    syncProgress(true);listen=false;save();++generation;phase=Idle;position=duration=0;preview=-1;
    hideComment();video->setVisible(false);
    catalog.cancel();stream.close();emit stop();
    browsing=true;root->setVisible(false);browser->root->setVisible(true);
    browser->resume();downloads->hold(background);offlineFile.clear();
}
void Player::accountChanged(){
    if(browsing||local||account->mid==playbackOwner)return;
    cloudPosition=-1;catalog.requestedCid.clear();options->filters.clear();
    info->suspend();info->root->setVisible(false);
    if(bv==catalog.bv&&!catalog.pages.isEmpty()){
        info->bindVideo(catalog.viewData,index);info->root->setVisible(!full);
    }
}
void Player::playFile(QString file,QString id,int part,int ms){
    if(options->resting()){browser->notice(cn("青少年模式 · 休息 5 分钟"));return;}
    if(!browsing||dialog)return;
    offlineFile=file;offlineMs=ms;browser->suspend();browsing=false;
    browser->root->setVisible(false);root->setVisible(true);focus();
    load(true,id,part,false);
}
void Player::playFromBrowser(QString id,int part){
    if(dialog)return;
    if(options->resting()){
        cloudPosition=-1;catalog.requestedCid.clear();
        if(browsing)browser->notice(cn("青少年模式 · 休息 5 分钟"));else tell(cn("青少年模式 · 休息 5 分钟"));
        return;
    }
    if(browsing)browser->suspend();
    browsing=false;
    browser->root->setVisible(false);root->setVisible(true);focus();
    if(id.isEmpty()){
        id=account->logged()?QString("BV1b7411N7P2"):prefs.value("lastBV","BV1b7411N7P2").toString();
        if(!wire::bv(id.toAscii().constData()))id="BV1b7411N7P2";
        int saved=account->logged()?0:qBound(0,prefs.value("part",0).toInt(),1023);
        if(part==-1){
            bv=id;index=saved;local=false;position=duration=0;pendingResume=0;
            controls();prompt(false);return;
        }
        load(part==-2,id,saved,true);return;
    }
    if(part<0){
        int last=!account->logged()&&prefs.value("lastBV").toString()==id?prefs.value("part").toInt():0;
        part=qBound(0,entry(id).value("part",last).toInt(),1023);
    }
    load(false,id,part,true);
}
void Player::resize(const QRectF &rect){
    int w=qRound(rect.width()),h=qRound(rect.height());
    if(w<240||h<240||(w==plan.w&&h==plan.h))return;
    hideComment();
    plan.arrange(w,h);
    place(root,Box(0,0,w,h));place(browser->root,Box(0,0,w,h));
    browser->resize(w,h);
    int u=plan.unit;
    Box pane=plan.watch();
    place(info->root,pane);info->resize(pane.w,pane.h);
    info->root->setVisible(!full&&!local&&!browsing&&catalog.bv==bv&&!catalog.pages.isEmpty());
    if(full)plan.frame=Box(0,0,w,h);
    track->setVisible(!full);clockText->setVisible(!full);status->setVisible(!full);
    brand->setVisible(!full);logo->setVisible(!full);
    place(logo,plan.logo);text(brand,plan.brand,qMin(plan.brand.w/7,u*12/10));
    place(frame,plan.frame);fit();
    int middle=plan.frame.h/2;
    text(poster,Box(0,middle-2*u,plan.frame.w,2*u),u*13/10);
    text(hint,Box(0,middle+u/3,plan.frame.w,2*u),u*9/10);
    place(track,plan.track);
    int thickness=qMax(4,u/4);
    place(rail,Box(0,(plan.track.h-thickness)/2,plan.track.w,thickness));
    text(clockText,plan.time,u*8/10);
    text(status,plan.state,u*8/10);
    text(ticker,plan.state,u*8/10);
    for(int i=0;i<Actions;++i){
        keys[i]->setVisible(!full);
        Box r=plan.keys[i];
        place(keys[i],r);
        text(captions[i],Box(0,0,r.w,r.h),qMin(u*9/10,r.w/5));
    }
    progress();renderComments();chrome();
}
void Player::fit(){
    int a=dimensions.width(),b=dimensions.height();
    if(a>16384||b>16384)a=b=0;
    place(video,Box(0,0,plan.frame.w,plan.frame.h).fit(a,b));
}
void Player::progress(){
    int t=preview>=0?preview:position;
    int u=plan.unit;
    int width=duration?qBound(0,int(qlonglong(plan.track.w)*t/duration),plan.track.w):0;
    int thickness=qMax(4,u/4),d=preview>=0?u:u*6/10;
    place(fill,Box(0,(plan.track.h-thickness)/2,qMax(1,width),thickness));
    place(dot,Box(qBound(0,width-d/2,plan.track.w-d),(plan.track.h-d)/2,d,d));
    QString clock=stamp(t)+"  /  "+(duration?stamp(duration):QString("--:--"));
    if(clockText->text()!=clock)clockText->setText(clock);
}
void Player::hideComment(){
    if(motion.running)scroll->stop();
    motion.clear();ticker->setVisible(false);status->setVisible(!full);
    comment->setVisible(false);
}
void Player::renderSubtitle(){
    QString line;
    if(!local&&subtitles&&preview<0&&(phase==Playing||phase==Paused))line=subtitle.track.at(position);
    bool show=!line.isEmpty();
    subText->setVisible(show);subShadow->setVisible(show);
    if(!show)return;
    if(subText->text()!=line){subText->setText(line);subShadow->setText(line);}
    int u=plan.unit,w=plan.frame.w;
    int px=qMax(10,qMin(u,w/qMax(1,(line.size()+1)/2)));
    int height=px*31/10,y=plan.frame.h-height-u/4;
    text(subShadow,Box(2,y+2,w-4,height),px);
    text(subText,Box(0,y,w-4,height),px);
}
void Player::toggleCaption(){
    if(local||bv!=catalog.bv||index>=catalog.pages.size()){tell(cn("请先打开在线视频"));return;}
    subtitles=!subtitles;
    if(subtitles){tell(cn("读取字幕"));subtitle.load(bv,catalog.pages[index].cid);}
    else{subtitle.clear();tell(cn("字幕关"));}
    renderSubtitle();
}
bool Player::allowed(int ms,const Note &note)const{
    if(hideFixed&&note.mode>=4)return false;
    for(int j=0;j<options->filters.size();++j)if(note.text.contains(options->filters[j],Qt::CaseInsensitive))return false;
    for(int i=0;i<blocked.size();++i)if(note.text.contains(blocked[i],Qt::CaseInsensitive))return false;
    if(hideRepeats){
        QMap<int,Note>::const_iterator it=catalog.cues.lowerBound(ms);
        while(it!=catalog.cues.constBegin()){
            --it;if(ms-it.key()>30000)break;
            if(it.value().text==note.text)return false;
        }
    }
    return true;
}
void Player::renderComments(){
    renderSubtitle();
    if(!offlineFile.isEmpty()||background||!dm||preview>=0||(phase!=Playing&&phase!=Paused)||(bottom&&full)){hideComment();return;}
    static const int durations[]={6500,5000,3600},intervals[]={6000,3000,2000};
    static const unsigned colors[]={0,0xffffff,0xff96bc,0x80ceff,0x83f5c0,0xffe274};
    int duration=durations[speedIndex],delta=position%duration;
    unsigned mode=1,color=0xffffff;
    QString value;
    if(local)value=cn("BiliBerry  滚动弹幕测试");
    else{
        QMap<int,Note>::const_iterator it=catalog.cues.upperBound(position);
        while(it!=catalog.cues.constBegin()){
            --it;delta=position-it.key();
            if(delta>=duration)break;
            if(!allowed(it.key(),it.value()))continue;
            QMap<int,Note>::const_iterator prev=it;
            if(prev!=catalog.cues.constBegin()){
                --prev;
                if(prev.key()/intervals[density]==it.key()/intervals[density]&&allowed(prev.key(),prev.value()))continue;
            }
            value=it.value().text;mode=it.value().mode;color=it.value().color;break;
        }
        if(value.isEmpty()){hideComment();return;}
    }
    if(colorIndex)color=colors[colorIndex];
    color|=0xff000000;
    if(bottom){
        if(motion.cue==position-delta)return;
        motion.cue=position-delta;
        comment->setVisible(false);status->setVisible(false);ticker->setVisible(true);
        ticker->textStyle()->setColor(Color::fromARGB(prefs.value("light").toBool()?0xff75133a:color));ticker->setText(value);return;
    }
    bool fixed=mode>=4;
    bool moving=!fixed&&phase==Playing&&!buffering&&advance.elapsed()<450;
    bool wasRunning=motion.running;
    int elapsed=wasRunning?int(animationTime.elapsed()):0;
    if(fixed&&motion.cue==position-delta)return;
    if(!motion.update(position-delta,delta,moving,elapsed))return;
    if(wasRunning)scroll->stop();
    int u=plan.unit*(8+fontIndex*2)/10;
    int maxLetters=qMax(3,plan.frame.w/u-1);
    if(value.size()>maxLetters)value=value.left(maxLetters-1)+cn("…");
    int width=qMin(plan.frame.w,(value.size()+2)*u);
    cue->setText(value);shadow->setText(value);
    cue->textStyle()->setColor(Color::fromARGB(color));
    shadow->textStyle()->setColor(Color::fromARGB((color&0xffffff)<0x333333?0xc0ffffff:0xc0000000));
    int pad=qMax(1,u/20),range=(plan.frame.h-2*u)*(coverage+1)/3;
    int lanes=3+spacing;
    int top=mode==4?qMax(0,plan.frame.h-u*(subtitles?6:3)):mode==5?0:
        qMax(0,range*((position-delta)/2000%lanes)/lanes);
    place(comment,Box(0,top,width,u*2));
    text(shadow,Box(pad,pad,width-pad,u*2-pad),u*9/10);
    text(cue,Box(0,0,width-pad,u*2-pad),u*9/10);
    float x=fixed?(plan.frame.w-width)/2:motion.x(plan.frame.w,width,duration);
    comment->setTranslationX(x);
    comment->setVisible(true);
    if(moving){
        scroll->setFromX(x);
        scroll->setToX(-width);
        scroll->setDuration(duration-delta);
        animationTime.start();scroll->play();
    }
}
void Player::controls(){
    bool loading=phase==Fetching||phase==Starting;
    bool active=phase==Playing||phase==Paused;
    poster->setVisible(!active);
    hint->setVisible(!active);
    video->setVisible(active||phase==Starting);
    QString play=phase==Playing?cn("暂停"):phase==Finished?cn("重播"):phase==Failed?cn("重试"):
                 loading?cn("取消"):phase==Paused||pendingResume?cn("继续"):cn("播放");
    captions[Play]->setText(play);
    captions[AutoPlay]->setText(autoNext?cn("连播 开"):cn("连播 关"));
    captions[Comments]->setText(dm?cn("弹幕 开"):cn("弹幕 关"));
    int count=local||catalog.bv!=bv?0:catalog.pages.size();
    if(phase==Idle)poster->setText(pendingResume?cn("继续播放  ")+stamp(pendingResume):cn("点按播放"));
    else if(phase==Failed)poster->setText(cn("播放未成功"));
    else if(phase==Finished)poster->setText(cn("已播完"));
    else if(loading)poster->setText(phase==Starting?cn("正在缓冲"):count?cn("获取播放地址"):cn("读取视频详情"));
    if(!active){
        hint->setText(phase==Failed?problem:local?cn(offlineFile.isEmpty()?"本地样片    ·    10 秒":"离线视频"):
                      bv+cn("    ·    360p    ·    访客"));
    }
    progress();renderComments();watch();chrome();
}
void Player::fromCloud(QString id,QString cid,int part,int ms){
    if(!browsing||!account->logged())return;
    cloudPosition=ms;catalog.requestedCid=cid;
    playFromBrowser(id,part);
}
void Player::syncProgress(bool force){
    if(local||browsing||playbackOwner!=account->mid||!account->logged()||firstFrame<0||position<1||catalog.bv!=bv||
       index<0||index>=catalog.pages.size()||phase==Idle||phase==Failed)return;
    if(!force&&(buffering||!synced.isValid()||synced.elapsed()<30000))return;
    if(synced.isValid()&&synced.elapsed()<800&&phase!=Finished)return;
    account->report(QString::number(catalog.viewData.value("aid").toLongLong()),catalog.pages[index].cid,
        phase==Finished?-1:position/1000);
    synced.start();
}
void Player::save(){
    prefs.setValue("dm",dm);prefs.setValue("volume",volume);prefs.setValue("channelV2",true);
    if(!browsing&&!local&&playbackOwner.isEmpty()&&!account->logged()&&firstFrame>=0&&(phase==Finished||position>0)&&index>=0&&index<catalog.pages.size()&&catalog.bv==bv){
        prefs.setValue("lastBV",bv);
        prefs.setValue("part",index);prefs.setValue("cid",catalog.pages[index].cid);
        int ms=phase==Finished||(duration>0&&position+3000>=duration)?0:position;
        prefs.setValue("ms",ms);browser->record(catalog.viewData,index,ms);
    }
    prefs.sync();
}
void Player::load(bool offline,const QString &id,int page,bool resume){
    if(options->resting()){
        if(!browsing){bv=id;index=page;local=offline;position=duration=0;firstFrame=-1;fail(cn("青少年模式 · 休息 5 分钟"));}
        return;
    }
    syncProgress(true);save();
    if(cloudPosition<0)catalog.requestedCid.clear();
    synced.start();
    ++generation;
    stream.close();catalog.cancel();emit stop();
    subtitles=false;subtitle.clear();
    info->suspend();info->root->setVisible(false);
    downloads->hold(true);if(!offline)offlineFile.clear();
    diagnostics->log(offline?Diagnostics::Offline:Diagnostics::Online);
    playbackOwner=account->mid;
    local=offline;bv=id;index=page;
    position=duration=0;preview=-1;firstFrame=-1;buffering=false;
    viewMs=urlMs=-1;partLine.clear();
    problem.clear();transient.invalidate();
    launch.start();advance.start();
    pendingResume=resume&&!offline&&!account->logged()&&prefs.value("lastBV").toString()==bv&&
                  prefs.value("part").toInt()==page?prefs.value("ms",0).toInt():0;
    if(resume&&!offline){
        QVariantMap prior=entry(id);
        if(!prior.isEmpty()&&prior.value("part").toInt()==page)pendingResume=prior.value("ms").toInt();
    }
    if(local){
        phase=Starting;dimensions=QSize(640,360);duration=offlineFile.isEmpty()?10000:offlineMs;
        fit();controls();
        emit start(generation,QUrl::fromLocalFile(offlineFile.isEmpty()?QDir::current().absoluteFilePath("app/native/assets/beat.mp4"):offlineFile),
                   video->windowId(),video->windowGroup(),volume,0);
    }else{
        phase=Fetching;
        controls();catalog.load(bv,index);
    }
}
void Player::details(){
    viewMs=int(launch.elapsed());
    index=catalog.part;
    const VideoPart &p=catalog.pages[index];
    dimensions=p.dimensions;duration=p.duration;
    if(cloudPosition>=0){
        pendingResume=catalog.requestedCid==p.cid?cloudPosition:0;
        cloudPosition=-1;catalog.requestedCid.clear();
    }else if(entry(bv).value("cid",prefs.value("cid")).toString()!=p.cid)pendingResume=0;
    info->deferPhotos(true);
    info->bindVideo(catalog.viewData,index);
    info->root->setVisible(!full);
    partLine=catalog.owner+(catalog.pages.size()>1?QString("   /   P%1  ").arg(index+1)+p.name:"    /    "+bv);
    fit();controls();
}
void Player::ready(QList<QUrl> sources,int size,int ms){
    if(phase!=Fetching||local)return;
    urlMs=int(launch.elapsed())-viewMs;
    QUrl source=stream.open(bv,sources,size);
    if(source.isEmpty()){fail(cn("本机视频通道不可用"));return;}
    duration=ms;
    if(pendingResume<0||pendingResume>=ms-3000)pendingResume=0;
    phase=Starting;
    advance.start();controls();
    emit start(generation,source,video->windowId(),video->windowGroup(),volume,pendingResume);
}
void Player::refresh(int id,int state,int ms,int length,QSize size,bool waiting){
    if(id!=generation||phase==Finished||phase==Failed)return;
    if(buffering!=waiting)diagnostics->log(Diagnostics::Buffer,waiting?1:0,ms);
    buffering=waiting;
    if(length>0&&length<=86400000)duration=length;
    if(!size.isEmpty()&&size!=dimensions){dimensions=size;fit();}
    Phase before=phase;
    if(state==bb::multimedia::MediaState::Started)phase=Playing;
    if(state==bb::multimedia::MediaState::Paused)phase=Paused;
    if(phase==Playing&&before!=Playing&&((background&&!listen)||options->resting()))emit command(generation,Engine::Pause,0);
    if(before!=Playing&&phase==Playing)fade.start(3500);
    if(before==Paused&&phase==Playing)advance.restart();
    bool changed=ms>=0&&ms<=86400000&&ms!=position;
    if(changed){
        advance.restart();position=ms;
        if(firstFrame<0&&ms>0){firstFrame=int(launch.elapsed());diagnostics->log(Diagnostics::FirstClock,firstFrame,urlMs);}
    }
    if(phase==Playing||phase==Paused){
        syncProgress(before!=Paused&&phase==Paused);
        info->deferPhotos(waiting||firstFrame<0);
        if(!local&&dm&&firstFrame>=0)catalog.sync(position);
        if(phase!=before){controls();if(phase==Paused)save();}
        else{if(changed)progress();renderComments();}
    }
}
void Player::fail(QString text){
    diagnostics->log(Diagnostics::Failure,int(phase),position);
    cloudPosition=-1;catalog.requestedCid.clear();
    save();
    if(!local)catalog.invalidateSource();
    ++generation;catalog.cancel();stream.close();emit stop();
    info->deferPhotos(false);phase=Failed;problem=text;transient.invalidate();
    controls();
}
void Player::streamError(QString text){problem=text;tell(text);}
void Player::issue(int id,int action,int code){
    if(id==generation)diagnostics->log(Diagnostics::EngineError,action,code);
    if(generation!=id)return;
    if(action<0){
        QString why=problem;
        if(why.isEmpty()&&!local&&!stream.requests)why=cn("未收到本机读取请求");
        fail(cn("播放器 %1  ").arg(code)+why);
    }else if(action==Engine::Seek)tell(cn("暂不可跳转"));
    else tell(cn("操作失败 %1").arg(code));
}
void Player::completed(int id){
    if(generation!=id)return;
    phase=Finished;position=duration;pendingResume=0;
    if(autoNext&&!local&&!background&&!dialog){
        if(index+1<catalog.pages.size()){load(false,bv,index+1,false);return;}
        QString next=info->nextInSet(bv);
        if(!next.isEmpty()&&next!=bv){load(false,next,0,false);return;}
    }
    syncProgress(true);save();++generation;stream.close();catalog.cancel();emit stop();controls();
    if(!local&&!full&&!background&&!dialog)info->panel(2);
}
void Player::tell(QString value){
    transient.start();status->setText(value);
}
void Player::updateStatus(QString value){
    updateMessage=value;
    if(value==cn("已交给安装器")){updateMessage.clear();tell(value);}
    else watch();
}
void Player::prepareInstall(){
    save();
    if(phase==Playing)emit command(generation,Engine::Pause,0);
}
static QString seconds(int ms){
    return ms<0?QString("-"):QString::number(ms/1000.,'f',1);
}
void Player::timing(){
    if(!generation||local||urlMs<0||partLine.isEmpty()||dialog)return;
    SystemDialog *p=new SystemDialog(this);
    p->setTitle(cn("播放信息"));
    p->setBody(partLine+cn("\n%1 × %2    ·    %3 KiB/s（均值）\n头部预读 %4 KiB    ·    %5 次读取\n详情 %6 秒    地址 %7 秒\n首包 %8 秒    起播 %9 秒")
        .arg(dimensions.width()).arg(dimensions.height()).arg(stream.averageRate()).arg(stream.headSize()/1024)
        .arg(stream.requests).arg(seconds(viewMs)).arg(seconds(urlMs)).arg(seconds(stream.firstDataMs)).arg(seconds(firstFrame)));
    p->confirmButton()->setLabel(cn("关闭"));p->cancelButton()->setLabel(QString());
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),p,SLOT(deleteLater()));
    p->show();
}
void Player::watch(){

    if((phase==Starting||phase==Playing)&&advance.elapsed()>30000){
        fail(problem.isEmpty()?cn("播放超时，请重试"):problem);return;
    }
    if(!updateMessage.isEmpty()){status->setText(updateMessage);return;}
    if(transient.isValid()&&transient.elapsed()<2400)return;
    QString s;
    if(phase==Idle)s=cn("M3    ·    " APP_VERSION);
    if(phase==Fetching||phase==Starting)s=cn("加载中  %1 秒").arg(launch.elapsed()/1000);
    if(phase==Paused)s=options->resting()?cn("青少年模式 · 休息中"):cn("已暂停    ·    音量 %1").arg(volume);
    if(phase==Playing){
        if(buffering||advance.elapsed()>3000)s=cn("缓冲中");
        else if(firstFrame>=0&&launch.elapsed()-firstFrame<4500)
            s=cn("起播 %1 秒").arg(firstFrame/1000.,0,'f',1);
        else s=local?cn(offlineFile.isEmpty()?"本地样片":"离线视频"):dm?catalog.dmInfo:cn("360p    ·    弹幕关");
    }
    if(phase==Failed)s=cn("点按重试");
    if(phase==Finished)s=cn("已结束");
    if(status->text()!=s)status->setText(s);
}
void Player::jump(int target){
    if((phase!=Playing&&phase!=Paused)||duration<2)return;
    hideComment();
    emit command(generation,Engine::Seek,qBound(0,target,qMax(0,duration-250)));
}
void Player::drag(TouchEvent *e){
    if(phase!=Playing&&phase!=Paused)return;
    if(e->isCancel())preview=-1;
    else if(e->isDown()||e->isMove()||e->isUp()){
        preview=int(qBound(0.f,e->localX()/plan.track.w,1.f)*duration);
        if(e->isUp()){jump(preview);preview=-1;focus();}
    }
    progress();renderComments();
}
void Player::chrome(){
    bool show=!full&&(plan.wide||phase!=Playing||fade.isActive());
    logo->setVisible(show);brand->setVisible(show);
    keys[MoreTools]->setVisible(show);keys[FullMode]->setVisible(show);keys[AutoPlay]->setVisible(show);
}
void Player::clicked(){
    int action=sender()->property("choice").toInt();
    if(full){fullscreen();return;}
    if(action==Actions){
        if(plan.wide||phase!=Playing)invoke(Play);
        else{if(fade.isActive())fade.stop();else fade.start(3500);chrome();}
    }
    else if(action==MoreTools)menu();
    else if(action==AutoPlay){autoNext=!autoNext;prefs.setValue("autoplay",autoNext);controls();}
    else if(action==FullMode)fullscreen();
    else if(action==Backward||action==Forward){
        int bar=prefs.value("bar").toInt();
        invoke(bar==1?(action==Backward?Quieter:Louder):bar==2?(action==Backward?Previous:Next):action);
    }else invoke(action);
}
void Player::press(KeyEvent *e){
    if(browsing||dialog)return;
    QString k=options->physical(e->unicode().toLower());
    if(k=="x"||e->key()==KEYCODE_ESCAPE||e->key()==KEYCODE_BACKSPACE){
        if(full||!info->popPanel())browse();
        return;
    }
    if(k==" "||e->key()==32||e->keycap()==32)invoke(Play);
    else if(k=="f")fullscreen();
    else if(k=="a"){autoNext=!autoNext;prefs.setValue("autoplay",autoNext);controls();}
    else if(k=="m")menu();
    else if(k=="s")toggleCaption();
    else if(k=="z")styles();
    else if(k=="w")timeline();
    else if(k=="h"&&!full)info->panel(4);
    else if(!full&&k=="c")info->panel(1);
    else if(!full&&k=="e")info->panel(3);
    else if(!full&&e->key()==KEYCODE_UP)info->control(-1);
    else if(!full&&e->key()==KEYCODE_DOWN)info->control(1);
    else if(!full&&e->key()==KEYCODE_RETURN)info->control(0);
    else if(k=="g")invoke(Input);
    else if(k=="u")invoke(Update);
    else if(k=="v")timing();
    else if(k=="p")invoke(Part);
    else if(k=="b")invoke(Previous);
    else if(k=="n")invoke(Next);
    else if(k=="j")invoke(Backward);
    else if(k=="l")invoke(Forward);
    else if(k=="d")invoke(Comments);
    else if(k=="i")invoke(Quieter);
    else if(k=="o")invoke(Louder);
    else if(k=="t")invoke(Local);
    else if(k=="r"&&!dialog)load(local,bv,index,false);
}
void Player::invoke(int choice){
    if(dialog)return;
    focus();
    if(choice==Update){checkUpdate();return;}
    if(choice==Input){prompt(false);return;}
    if(choice==Local){load(!local,bv,index,true);return;}
    if(choice==Play){
        if(options->resting()&&phase!=Playing){tell(cn("青少年模式 · 休息 5 分钟"));return;}
        if(phase==Starting||phase==Fetching){
            ++generation;catalog.cancel();stream.close();emit stop();
            phase=Idle;controls();
        }else if(phase==Playing||phase==Paused)emit command(generation,Engine::Toggle,0);
        else load(local,bv,index,phase!=Finished);
    }else if(choice==Backward||choice==Forward)jump(position+(choice==Forward?10000:-10000));
    else if(choice==Quieter||choice==Louder){
        volume=qBound(0,volume+(choice==Louder?10:-10),100);
        emit command(generation,Engine::Volume,volume);
        tell(cn("音量 %1%").arg(volume));
    }else if(choice==Comments){
        dm=!dm;
        controls();
    }else if(!local&&bv==catalog.bv&&!catalog.pages.isEmpty()){
        if(choice==Part){prompt(true);return;}
        int next=index+(choice==Next?1:-1);
        if(next>=0&&next<catalog.pages.size())load(false,bv,next,false);
        else tell(cn("没有更多分 P"));
    }else tell(cn("请先打开在线视频"));
}
void Player::prompt(bool parts){
    SystemPrompt *p=new SystemPrompt(this);
    dialog=true;
    p->setProperty("part",parts);
    p->setTitle(parts?cn("选择分 P"):cn("打开哔哩哔哩视频"));
    p->setBody(parts?cn("输入 1 至 %1 的集数").arg(catalog.pages.size()):cn("输入 BV 号或粘贴包含 BV 号的视频链接"));
    p->inputField()->setInputMode(parts?SystemUiInputMode::NumbersAndPunctuation:SystemUiInputMode::Url);
    p->inputField()->setMaximumLength(parts?4:512);
    p->inputField()->setEmptyText(parts?QString::number(index+1):bv);
    p->confirmButton()->setLabel(cn("播放"));
    p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(promptDone()));
    p->show();
}
void Player::promptDone(){
    SystemPrompt *p=static_cast<SystemPrompt*>(sender());
    p->deleteLater();dialog=false;focus();
    if(p->result()!=SystemUiResult::ConfirmButtonSelection){
        if(phase==Idle&&!p->property("part").toBool())browse();
        return;
    }
    QString s=p->inputFieldTextEntry().trimmed();
    if(p->property("part").toBool()){
        int n=s.toInt();
        if(n<1||n>catalog.pages.size()){tell(cn("分 P 序号无效"));return;}
        load(false,bv,n-1,false);
    }else{
        QRegExp match("(?:^|/)[Bb][Vv]([a-zA-Z0-9]{10})(?:$|[/?#])");
        if(match.indexIn(s)<0){tell(cn("BV 号格式不正确"));return;}
        QString id="BV"+match.cap(1);
        QRegExp page("[?&]p=([0-9]{1,4})(?:$|[&#])");
        int n=page.indexIn(s)>=0?qMax(1,page.cap(1).toInt()):1;
        load(false,id,n-1,true);
    }
}
Q_DECL_EXPORT int main(int argc,char **argv){
    struct CurlScope {
        CurlScope(){Updater::initNetwork();}
        ~CurlScope(){Updater::cleanupNetwork();}
    } curlScope;
    Application app(argc,argv);
    OrientationSupport::instance()->setSupportedDisplayOrientation(SupportedDisplayOrientation::All);
    Player player;
    Page *page=new Page;
    page->setContent(player.scene);
    app.setScene(page);
    return Application::exec();
}

QVariantMap Player::entry(const QString &id)const{
    if(account->logged())return QVariantMap();
    QVariantList rows=prefs.value("recent").toList();
    for(int i=0;i<rows.size();++i){
        QVariantMap row=rows[i].toMap();
        if(row.value("id").toString()==id)return row;
    }
    return QVariantMap();
}
void Player::fullscreen(){
    int w=plan.w,h=plan.h;
    full=!full;plan.w=0;resize(QRectF(0,0,w,h));focus();
}
void Player::menu(){
    if(dialog)return;
    dialog=true;
    SystemListDialog *p=new SystemListDialog(this);
    p->setTitle(local?cn(offlineFile.isEmpty()?"本地测试":"离线视频"):catalog.bv==bv?catalog.title:bv);
    p->appendItem(cn("从头播放"));
    p->appendItem(cn("上一 P"));
    p->appendItem(cn("选择分 P"));
    p->appendItem(cn("下一 P"));
    p->appendItem(cn("降低音量"));
    p->appendItem(cn("提高音量"));
    p->appendItem(cn("输入 BV 号或链接"));
    p->appendItem(local?cn("回到在线"):cn("本地音画测试"));
    p->appendItem(cn("检查更新"));
    p->appendItem(cn("弹幕样式与过滤"));
    p->appendItem(cn("弹幕时间线"));
    p->appendItem(subtitles?cn("关闭字幕"):cn("加载字幕"));
    p->appendItem(cn("播放信息"));
    p->appendItem(cn("视频合集"));
    p->appendItem(listen?cn("关闭后台听"):cn("开启后台听（本次）"));
    p->appendItem(cn("下载当前分 P"),!local&&bv==catalog.bv);
    p->appendItem(cn("设置"));
    p->confirmButton()->setLabel(cn("确定"));
    p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(menuDone()));
    p->show();
}
void Player::menuDone(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());
    dialog=false;p->deleteLater();focus();
    if(p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    int action=p->selectedIndices().value(0,-1);
    const int map[]={Previous,Part,Next,Quieter,Louder,Input,Local,Update};
    if(action==0)load(local,bv,index,false);
    else if(action>0&&action<=8)invoke(map[action-1]);
    else if(action==9)styles();
    else if(action==10)timeline();
    else if(action==11)toggleCaption();
    else if(action==12)timing();
    else if(action==13)info->panel(4);
    else if(action==16)options->show();
    else if(action==15&&!local&&bv==catalog.bv)downloads->add(catalog);
    else if(action==14){listen=!listen;tell(listen?cn("允许后台听"):cn("切后台暂停"));}
}

void Player::readStyles(){
    colorIndex=qBound(0,prefs.value("ink",0).toInt(),5);
    fontIndex=qBound(0,prefs.value("size",1).toInt(),2);
    density=qBound(0,prefs.value("density",1).toInt(),2);
    speedIndex=qBound(0,prefs.value("speed",1).toInt(),2);
    opacity=qBound(0,prefs.value("opacity",2).toInt(),2);
    spacing=qBound(0,prefs.value("spacing",1).toInt(),2);
    coverage=qBound(0,prefs.value("coverage",1).toInt(),2);
    bottom=prefs.value("bottom",false).toBool();
    hideRepeats=prefs.value("unique",false).toBool();
    hideFixed=prefs.value("scrollOnly",false).toBool();
    blocked=prefs.value("blocked").toStringList().mid(0,20);
    comment->setOpacity((50+25*opacity)/100.f);
    ticker->setOpacity((50+25*opacity)/100.f);
}
void Player::styles(){
    if(dialog)return;
    dialog=true;
    const char *colors[]={"原色","白","粉","蓝","绿","黄"};
    const char *sizes[]={"小","中","大"},*speeds[]={"慢","中","快"};
    int seconds[]={6,3,2};
    SystemListDialog *p=new SystemListDialog(this);
    p->setTitle(cn("弹幕设置    ·    选择切换"));
    p->appendItem(bottom?cn("位置    底栏"):cn("位置    画面"));
    p->appendItem(cn("颜色    ")+cn(colors[colorIndex]));
    p->appendItem(cn("字号    ")+cn(sizes[fontIndex]));
    p->appendItem(cn("滚动速度    ")+cn(speeds[speedIndex]));
    p->appendItem(cn("不透明度    %1%").arg(50+opacity*25));
    p->appendItem(cn("滚动区域    %1/3").arg(coverage+1));
    p->appendItem(cn("采样间隔    %1 秒").arg(seconds[density]));
    p->appendItem(hideRepeats?cn("重复过滤    开"):cn("重复过滤    关"));
    p->appendItem(hideFixed?cn("隐藏固定弹幕    开"):cn("隐藏固定弹幕    关"));
    p->appendItem(cn("屏蔽词    %1 个").arg(blocked.size()));
    p->appendItem(cn("弹幕行数    %1").arg(3+prefs.value("spacing",1).toInt()));
    p->confirmButton()->setLabel(cn("调整"));p->cancelButton()->setLabel(cn("完成"));
    p->setDismissOnSelection(true);
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(styleDone()));
    p->show();
}
void Player::styleDone(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());
    dialog=false;p->deleteLater();focus();
    if(p->result()!=SystemUiResult::ConfirmButtonSelection&&p->result()!=SystemUiResult::ItemSelection)return;
    switch(p->selectedIndices().value(0,-1)){
    case 0:prefs.setValue("bottom",!bottom);break;
    case 1:prefs.setValue("ink",(colorIndex+1)%6);break;
    case 2:prefs.setValue("size",(fontIndex+1)%3);break;
    case 3:prefs.setValue("speed",(speedIndex+1)%3);break;
    case 4:prefs.setValue("opacity",(opacity+1)%3);break;
    case 5:prefs.setValue("coverage",(coverage+1)%3);break;
    case 6:prefs.setValue("density",(density+1)%3);break;
    case 7:prefs.setValue("unique",!hideRepeats);break;
    case 8:prefs.setValue("scrollOnly",!hideFixed);break;
    case 9:block();return;
    case 10:prefs.setValue("spacing",(prefs.value("spacing",1).toInt()+1)%3);break;
    default:return;
    }
    prefs.sync();hideComment();readStyles();renderComments();
    styles();
}
void Player::block(){
    SystemPrompt *p=new SystemPrompt(this);dialog=true;
    p->setTitle(cn("屏蔽词"));
    p->setBody(cn("空格或逗号分隔，最多 20 个。"));
    p->inputField()->setMaximumLength(160);
    p->inputField()->setDefaultText(blocked.join(" "));
    p->confirmButton()->setLabel(cn("保存"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(blockDone()));
    p->show();
}
void Player::blockDone(){
    SystemPrompt *p=static_cast<SystemPrompt*>(sender());
    dialog=false;p->deleteLater();focus();
    if(p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    blocked=p->inputFieldTextEntry().replace(',',' ').replace(QChar(0xff0c),' ').simplified().split(' ',QString::SkipEmptyParts).mid(0,20);
    prefs.setValue("blocked",blocked);prefs.sync();hideComment();renderComments();
}
void Player::timeline(){
    if(dialog)return;
    if(local||catalog.cues.isEmpty()){tell(cn("暂无弹幕，请开启后重试"));return;}
    moments.clear();
    SystemListDialog *p=new SystemListDialog(this);
    p->setTitle(cn("已加载的弹幕"));
    for(QMap<int,Note>::const_iterator it=catalog.cues.constBegin();it!=catalog.cues.constEnd();++it){
        if(!allowed(it.key(),it.value()))continue;
        moments.append(it.key());p->appendItem(stamp(it.key())+"   "+it.value().text);
    }
    if(moments.isEmpty()){delete p;tell(cn("已过滤全部弹幕"));return;}
    dialog=true;p->setProperty("generation",generation);
    p->confirmButton()->setLabel(cn("跳转"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(timelineDone()));
    p->show();
}
void Player::timelineDone(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());
    dialog=false;p->deleteLater();focus();
    if(p->property("generation").toInt()!=generation||p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    int i=p->selectedIndices().value(0,-1);
    if(i>=0&&i<moments.size())jump(moments[i]);
}

void Player::inactive(){
    if(background)return;
    background=true;downloads->hold(true);
    if(!browsing){
        if(!listen&&phase==Playing)emit command(generation,Engine::Pause,0);
        hideComment();save();
    }
}
void Player::foreground(){
    background=false;downloads->hold(!browsing);
    if(!browsing){focus();renderComments();}
}

void Player::applyOptions(){
    bool light=prefs.value("light").toBool();
    unsigned paper=light?0xfff4f5fa:bg,primary=light?0xff1b1d2c:fg,accent=light?0xffac144a:rose;
    scene->setBackground(Color::fromARGB(paper));root->setBackground(Color::fromARGB(paper));
    track->setBackground(Color::fromARGB(paper));brand->textStyle()->setColor(Color::fromARGB(accent));
    clockText->textStyle()->setColor(Color::fromARGB(primary));
    status->textStyle()->setColor(Color::fromARGB(light?0xff125448:mint));
    brand->setText(cn("‹  返回"));
    for(int i=0;i<Actions;++i){
        keys[i]->setBackground(Color::fromARGB(i==Play?rose:light?0xffe6e6ef:i==AutoPlay?0xff412638:panel));
        captions[i]->textStyle()->setColor(Color::fromARGB(i==Play?ink:i==AutoPlay?accent:primary));
    }
    captions[FullMode]->setText(cn("全屏"));captions[MoreTools]->setText(cn("更多"));
    int bar=prefs.value("bar").toInt();
    captions[Backward]->setText(cn(bar==1?"Vol −":bar==2?"上一 P":"−10 秒"));
    captions[Forward]->setText(cn(bar==1?"Vol +":bar==2?"下一 P":"+10 秒"));
    if(!browsing)controls();
}
void Player::heartbeatTick(){
    if(options->tick(phase==Playing&&!buffering&&advance.elapsed()<1500)){
        emit command(generation,Engine::Pause,0);
        tell(cn(options->youth()?"青少年模式 · 休息 5 分钟":"休息提醒 · 已暂停"));
    }
    watch();
}
