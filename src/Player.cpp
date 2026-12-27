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
static QString cn(const char *s){return QString::fromUtf8(s);}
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
Player::Player():scene(new Container),root(new Container),browsing(true),dpi(0),prefs(QDir::homePath()+"/passport.ini",QSettings::IniFormat),
    engine(new Engine),catalog(&network,this),stream(&network,this),generation(0),position(0),
    duration(0),volume(playback::volume(prefs.value("volume",100).toInt(),!prefs.contains("channelV2"))),preview(-1),index(0),
    pendingResume(0),firstFrame(-1),phase(Idle),local(false),dm(prefs.value("dm",true).toBool()),dialog(false),buffering(false){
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
    browser=new Browser(&prefs,dpi,this);
    attach(scene,browser->root);
    connect(browser,SIGNAL(play(QString,int)),this,SLOT(playFromBrowser(QString,int)));
    connect(browser,SIGNAL(update()),this,SLOT(checkUpdate()));
    connect(&updater,SIGNAL(status(QString)),browser,SLOT(status(QString)));
    root->setLayout(new AbsoluteLayout);
    root->setBackground(Color::fromARGB(bg));
    root->setFocusPolicy(FocusPolicy::KeyAndTouch);
    KeyListener *listener=new KeyListener;
    connect(listener,SIGNAL(keyPressed(bb::cascades::KeyEvent*)),this,SLOT(press(bb::cascades::KeyEvent*)));
    root->addKeyListener(listener);
    ImageView *image=new ImageView;
    image->setImageSource(QUrl("asset:///icon.png"));
    logo=image;attach(root,logo);
    brand=label(root,cn("‹  返回"),rose,true);
    TapHandler *back=new TapHandler;
    connect(back,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(browse()));
    brand->addGestureHandler(back);
    frame=box(root,0xff080912);
    frame->setClipContentToBounds(true);
    video=new ForeignWindowControl;
    video->setWindowId("BiliBerryM1");
    video->setUpdatedProperties(WindowProperty::Position|WindowProperty::Size|WindowProperty::Visible);
    attach(frame,video);
    poster=label(frame,cn("点按播放"),fg,true,1);
    hint=label(frame,cn("访客模式    ·    360p"),rose,false,1);
    hit(frame,Play);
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
    track=box(root,bg);
    rail=box(track,0xff414359);
    fill=box(track,rose);
    dot=box(track,rose);
    connect(track,SIGNAL(touch(bb::cascades::TouchEvent*)),this,SLOT(drag(bb::cascades::TouchEvent*)));
    clockText=label(root,"",soft,true);
    status=label(root,cn("就绪"),mint,false,2);
    TapHandler *stats=new TapHandler;
    connect(stats,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(timing()));
    status->addGestureHandler(stats);
    title=label(root,prefs.value("lastTitle",cn("公开视频试播")).toString(),fg,true);
    detail=label(root,bv+"    /    P"+QString::number(index+1),soft);
    const char *actions[Actions]={"本地样片","输入 BV","−10 秒","播放","+10 秒","上一 P","选集","下一 P","音量 −","弹幕","音量 +","更新"};
    for(int i=0;i<Actions;++i){
        keys[i]=box(root,i==Play?rose:i==Input?0xff412638:panel);
        captions[i]=label(keys[i],cn(actions[i]),i==Play?ink:i==Input?rose:fg,true,1);
        hit(keys[i],i);
    }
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
    connect(&heartbeat,SIGNAL(timeout()),this,SLOT(watch()));
    heartbeat.start(500);
    LayoutUpdateHandler *handler=new LayoutUpdateHandler(scene);
    connect(handler,SIGNAL(layoutFrameChanged(QRectF)),this,SLOT(resize(QRectF)));
    plan.w=plan.h=0;
    resize(QRectF(0,0,screen.width(),screen.height()));
    controls();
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
void Player::checkUpdate(){updater.check();}
void Player::browse(){
    if(browsing||dialog)return;
    save();++generation;phase=Idle;preview=-1;
    hideComment();video->setVisible(false);
    catalog.cancel();stream.close();emit stop();
    browsing=true;root->setVisible(false);browser->root->setVisible(true);
    browser->resume();
}
void Player::playFromBrowser(QString id,int part){
    if(!browsing)return;
    browser->suspend();browsing=false;
    browser->root->setVisible(false);root->setVisible(true);focus();
    if(id.isEmpty()){
        id=prefs.value("lastBV","BV1b7411N7P2").toString();
        if(!wire::bv(id.toAscii().constData()))id="BV1b7411N7P2";
        int saved=qBound(0,prefs.value("part",0).toInt(),1023);
        if(part==-1){
            bv=id;index=saved;local=false;position=duration=0;pendingResume=0;
            title->setText(bv);detail->setText(cn("输入 BV 号或链接"));
            controls();prompt(false);return;
        }
        load(part==-2,id,saved,true);return;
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
    text(title,plan.title,u);
    text(detail,plan.detail,u*8/10);
    for(int i=0;i<Actions;++i){
        Box r=plan.keys[i];
        place(keys[i],r);
        text(captions[i],Box(0,0,r.w,r.h),qMin(u*9/10,r.w/5));
    }
    progress();renderComments();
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
    motion.clear();
    comment->setVisible(false);
}
void Player::renderComments(){
    if(!dm||preview>=0||(phase!=Playing&&phase!=Paused)){hideComment();return;}
    int delta;
    QString value;
    if(local){
        delta=position%playback::Motion::Duration;
        value=cn("BiliBerry  滚动弹幕测试");
    }else{
        QMap<int,QString>::const_iterator it=catalog.cues.upperBound(position);
        if(it==catalog.cues.constBegin()){hideComment();return;}
        --it;value=it.value();delta=position-it.key();
    }
    if(delta>=playback::Motion::Duration){hideComment();return;}
    bool moving=phase==Playing&&!buffering&&advance.elapsed()<450;
    bool wasRunning=motion.running;
    int elapsed=wasRunning?int(animationTime.elapsed()):0;
    if(!motion.update(position-delta,delta,moving,elapsed))return;
    if(wasRunning)scroll->stop();
    int u=plan.unit;
    int width=qMin(plan.frame.w,(value.size()+2)*u);
    cue->setText(value);shadow->setText(value);
    int pad=qMax(1,u/20);
    place(comment,Box(0,u,width,u*2));
    text(shadow,Box(pad,pad,width-pad,u*2-pad),u*9/10);
    text(cue,Box(0,0,width-pad,u*2-pad),u*9/10);
    float x=motion.x(plan.frame.w,width);
    comment->setTranslationX(x);
    comment->setVisible(true);
    if(moving){
        scroll->setFromX(x);
        scroll->setToX(-width);
        scroll->setDuration(playback::Motion::Duration-delta);
        animationTime.start();
        scroll->play();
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
    captions[Local]->setText(local?cn("回到在线"):cn("本地样片"));
    captions[Comments]->setText(dm?cn("弹幕 开"):cn("弹幕 关"));
    int count=local||catalog.bv!=bv?0:catalog.pages.size();
    captions[Part]->setText(count>0?QString("P%1 / %2").arg(index+1).arg(count):cn("选集"));
    keys[Previous]->setOpacity(count>0&&index>0?1.f:.48f);
    keys[Next]->setOpacity(index+1<count?1.f:.48f);
    if(phase==Idle)poster->setText(pendingResume?cn("继续播放  ")+stamp(pendingResume):cn("点按播放"));
    else if(phase==Failed)poster->setText(cn("播放未成功"));
    else if(phase==Finished)poster->setText(cn("已播完"));
    else if(loading)poster->setText(phase==Starting?cn("正在缓冲"):count?cn("获取播放地址"):cn("读取视频详情"));
    if(!active){
        hint->setText(phase==Failed?problem:local?cn("本地样片    ·    10 秒"):
                      bv+cn("    ·    360p    ·    访客"));
    }
    progress();renderComments();watch();
}
void Player::save(){
    prefs.setValue("dm",dm);prefs.setValue("volume",volume);prefs.setValue("channelV2",true);
    if(!local&&(phase==Finished||position>0)&&index<catalog.pages.size()&&catalog.bv==bv){
        prefs.setValue("lastBV",bv);prefs.setValue("lastTitle",catalog.title);
        prefs.setValue("part",index);prefs.setValue("cid",catalog.pages[index].cid);
        prefs.setValue("ms",phase==Finished||position+3000>=duration?0:position);
    }
    prefs.sync();
}
void Player::load(bool offline,const QString &id,int page,bool resume){
    save();
    ++generation;
    stream.close();catalog.cancel();emit stop();
    local=offline;bv=id;index=page;
    position=duration=0;preview=-1;firstFrame=-1;buffering=false;
    viewMs=urlMs=-1;metrics.invalidate();partLine.clear();
    problem.clear();transient.invalidate();
    launch.start();advance.start();
    pendingResume=resume&&!offline&&prefs.value("lastBV").toString()==bv&&
                  prefs.value("part").toInt()==page?prefs.value("ms",0).toInt():0;
    if(local){
        phase=Starting;dimensions=QSize(640,360);duration=10000;
        title->setText(cn("本地音画测试"));
        detail->setText(cn("数字 1 至 4 各响一声    ·    T 回到在线"));
        fit();controls();
        emit start(generation,QUrl::fromLocalFile(QDir::current().absoluteFilePath("app/native/assets/beat.mp4")),
                   video->windowId(),video->windowGroup(),volume,0);
    }else{
        phase=Fetching;
        title->setText(bv);detail->setText(cn("正在连接哔哩哔哩"));
        controls();catalog.load(bv,index,browser->cachedView(bv));
    }
}
void Player::details(){
    viewMs=int(launch.elapsed());
    index=catalog.part;
    const VideoPart &p=catalog.pages[index];
    dimensions=p.dimensions;duration=p.duration;
    if(prefs.value("cid").toString()!=p.cid)pendingResume=0;
    title->setText(catalog.title);
    partLine=catalog.owner+(catalog.pages.size()>1?QString("   /   P%1  ").arg(index+1)+p.name:"    /    "+bv);
    detail->setText(partLine);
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
    buffering=waiting;
    if(length>0&&length<=86400000)duration=length;
    if(!size.isEmpty()&&size!=dimensions){dimensions=size;fit();}
    Phase before=phase;
    if(state==bb::multimedia::MediaState::Started)phase=Playing;
    if(state==bb::multimedia::MediaState::Paused)phase=Paused;
    if(before==Paused&&phase==Playing)advance.restart();
    bool changed=ms>=0&&ms<=86400000&&ms!=position;
    if(changed){
        advance.restart();position=ms;
        if(firstFrame<0&&ms>0)firstFrame=int(launch.elapsed());
    }
    if(phase==Playing||phase==Paused){
        if(!local&&dm&&firstFrame>=0)catalog.sync(position);
        if(phase!=before){controls();if(phase==Paused)save();}
        else{if(changed)progress();renderComments();}
    }
}
void Player::fail(QString text){
    save();
    if(!local)catalog.invalidateSource();
    ++generation;catalog.cancel();stream.close();emit stop();
    phase=Failed;problem=text;transient.invalidate();
    controls();
}
void Player::streamError(QString text){problem=text;tell(text);}
void Player::issue(int id,int action,int code){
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
    save();++generation;stream.close();catalog.cancel();emit stop();controls();
}
void Player::tell(const QString &value){
    transient.start();status->setText(value);
}
void Player::updateStatus(QString value){
    updateMessage=value;
    if(value==cn("已交给安装器")){updateMessage.clear();tell(value);}
    else watch();
}
void Player::prepareInstall(){
    save();
    if(phase==Playing)emit command(generation,Engine::Toggle,0);
}
static QString seconds(int ms){
    return ms<0?QString("-"):QString::number(ms/1000.,'f',1);
}
void Player::timing(){
    if(!generation||local||urlMs<0||partLine.isEmpty())return;
    if(metrics.isValid()){metrics.invalidate();detail->setText(partLine);return;}
    metrics.start();
    detail->setText(cn("秒   详情 %1   地址 %2   首包 %3   起播 %4")
        .arg(seconds(viewMs)).arg(seconds(urlMs)).arg(seconds(stream.firstDataMs)).arg(seconds(firstFrame)));
}
void Player::watch(){
    if(metrics.isValid()&&metrics.elapsed()>8000)timing();
    if((phase==Starting||phase==Playing)&&advance.elapsed()>30000){
        fail(problem.isEmpty()?cn("播放超时，请重试"):problem);return;
    }
    if(!updateMessage.isEmpty()){status->setText(updateMessage);return;}
    if(transient.isValid()&&transient.elapsed()<2400)return;
    QString s;
    if(phase==Idle)s=cn("M2    ·    " APP_VERSION);
    if(phase==Fetching||phase==Starting)s=cn("加载中  %1 秒").arg(launch.elapsed()/1000);
    if(phase==Paused)s=cn("已暂停    ·    音量 %1").arg(volume);
    if(phase==Playing){
        if(buffering||advance.elapsed()>3000)s=cn("缓冲中");
        else if(firstFrame>=0&&launch.elapsed()-firstFrame<4500)
            s=cn("起播 %1 秒").arg(firstFrame/1000.,0,'f',1);
        else s=local?cn("本地样片"):dm?catalog.dmInfo:cn("360p    ·    弹幕关");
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
void Player::clicked(){invoke(sender()->property("choice").toInt());}
void Player::press(KeyEvent *e){
    if(browsing||dialog)return;
    QString k=e->unicode().toLower();
    if(k=="x"||e->key()==KEYCODE_ESCAPE||e->key()==KEYCODE_BACKSPACE){browse();return;}
    if(k==" "||e->key()==32||e->keycap()==32)invoke(Play);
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
    if(choice==Update){updater.check();return;}
    if(choice==Input){prompt(false);return;}
    if(choice==Local){load(!local,bv,index,true);return;}
    if(choice==Play){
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
    if(p->result()!=SystemUiResult::ConfirmButtonSelection)return;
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
