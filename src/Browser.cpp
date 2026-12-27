#include "Preferences.h"
#include "Community.h"
#include "Browser.h"
#include "Stream.h"
#include "Inflate.h"
#include <bb/data/JsonDataAccess>
#include <QSet>
#include <bb/cascades/AbsoluteLayout>
#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/TapHandler>
#include <bb/cascades/KeyListener>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextInputProperties>
#include <bb/cascades/SubmitKey>
#include <bb/cascades/ScrollMode>
#include <bb/cascades/ScrollViewProperties>
#include <bb/cascades/OverScrollEffectMode>
#include <bb/cascades/ScrollAnimation>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemDialog>
#include <bb/system/SystemUiButton>
#include <sys/keycodes.h>
using namespace bb::cascades;
using namespace bb::system;
using namespace discover;
using layout::Box;
static unsigned base=0xff11121b,card=0xff232534,rose=0xffff95bc,muted=0xffc2c6dc,
    white=0xfffbfaff,selected=0xff502940;
static QString cn(const char *s){return Preferences::label(s);}
static void add(Container *parent,Control *c){
    c->setLayoutProperties(new AbsoluteLayoutProperties);
    parent->add(c);
}
static void put(Control *c,Box r){
    AbsoluteLayoutProperties *p=static_cast<AbsoluteLayoutProperties*>(c->layoutProperties());
    p->setPositionX(r.x);p->setPositionY(r.y);
    c->setMaxWidth(r.w);c->setMaxHeight(r.h);c->setPreferredSize(r.w,r.h);
}
Container *Browser::box(Container *parent,int action,unsigned rgb){
    Container *c=new Container;
    c->setLayout(new AbsoluteLayout);c->setClipContentToBounds(true);
    c->setBackground(Color::fromARGB(rgb));
    if(action>=0){
        TapHandler *tap=new TapHandler;
        tap->setProperty("action",action);
        connect(tap,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(tap()));
        c->addGestureHandler(tap);
    }
    add(parent,c);return c;
}
Label *Browser::label(Container *parent,unsigned rgb,bool bold,int align){
    Label *l=new Label;
    l->setTextFormat(TextFormat::Plain);
    TextStyleDefinition *style=l->textStyle();
    style->setFontSize(FontSize::PointValue);
    style->setColor(Color::fromARGB(rgb));
    if(bold)style->setFontWeight(FontWeight::Bold);
    style->setTextAlign(align==2?TextAlign::Right:align?TextAlign::Center:TextAlign::Left);
    add(parent,l);
    return l;
}
void Browser::text(Label *l,const Box &r,int px,bool wrap){
    l->textStyle()->setFontSizeValue(px*72.f/dpi);
    l->setMultiline(wrap);
    int dy=wrap?0:qMax(0,(r.h-px*15/10)/2);
    put(l,Box(r.x,r.y+dy,r.w,r.h-dy));
}
Browser::Browser(QSettings *settings,float density,QObject *parent,Account *shared,bool embedded):
    QObject(parent),root(new Container),embedded(embedded),restoring(false),pulling(false),held(false),lastRow(-1),topRow(-1),anchor(0),startY(-1),prefs(settings),dpi(density),
    style(qBound(0,settings->value("grid",1).toInt(),3)),w(0),h(0),
    visitor(false),active(!embedded),started(embedded),failed(false),clearing(false),request(0),photos(32){
    account=shared;
    root->setLayout(new AbsoluteLayout);
    root->setBackground(Color::fromARGB(base));
    root->setFocusPolicy(FocusPolicy::KeyAndTouch);
    KeyListener *listener=new KeyListener;
    connect(listener,SIGNAL(keyPressed(bb::cascades::KeyEvent*)),this,SLOT(key(bb::cascades::KeyEvent*)));
    if(!embedded)root->addKeyListener(listener);else delete listener;
    for(int i=0;i<Cell;++i){
        buttons[i]=box(root,i,i==Back?base:card);
        names[i]=label(buttons[i],i==Back?rose:white,true,i==Back?0:1);
    }
    underline=box(root,-1,rose);
    caption=label(root,muted,false);counter=label(root,rose,true,2);
    TapHandler *refresh=new TapHandler;
    connect(refresh,SIGNAL(tapped(bb::cascades::TapEvent*)),this,SLOT(refreshList()));
    counter->addGestureHandler(refresh);
    input=new TextField;
    input->setMaximumLength(512);
    input->setHintText(cn("关键词、BV 号或视频链接"));
    input->input()->setSubmitKey(SubmitKey::Search);
    add(root,input);input->setVisible(false);
    connect(input,SIGNAL(textChanging(QString)),this,SLOT(suggest(QString)));
    connect(input->input(),SIGNAL(submitted(bb::cascades::AbstractTextControl*)),this,SLOT(submit()));
    viewport=new ScrollView;
    viewport->scrollViewProperties()->setScrollMode(ScrollMode::Vertical);
    viewport->scrollViewProperties()->setPinchToZoomEnabled(false);
    viewport->scrollViewProperties()->setOverScrollEffectMode(OverScrollEffectMode::Default);
    sheet=new Container;sheet->setLayout(new AbsoluteLayout);
    sheet->setBackground(Color::fromARGB(base));
    viewport->setContent(sheet);add(root,viewport);
    connect(viewport,SIGNAL(viewableAreaChanging(QRectF,float)),this,SLOT(scrolled(QRectF,float)));
    connect(viewport,SIGNAL(viewableAreaChanged(QRectF,float)),this,SLOT(settled(QRectF,float)));
    connect(viewport,SIGNAL(touchCapture(bb::cascades::TouchEvent*)),this,SLOT(touch(bb::cascades::TouchEvent*)));
    endBox=box(sheet,Reload,base);endText=label(endBox,muted,false,1);
    for(int i=0;i<=shelf::MaxCells;++i){
        Tile &t=tiles[i];t.index=-1;
        t.box=box(sheet,Cell+i,card);
        t.art=new ImageView;t.art->setScalingMethod(ScalingMethod::AspectFill);add(t.box,t.art);
        t.mark=box(t.box,-1,0xd9090a15);
        t.badge=label(t.mark,white,true,1);
        t.name=label(t.box,white,true);
        t.sub=label(t.box,muted,false);
        t.box->setVisible(false);
    }
    qr=0;
    if(!embedded){
        for(int i=0;i<3;++i){
            nav[i]=box(root,Nav+i,card);navText[i]=label(nav[i],white,true,1);nav[i]->setVisible(false);
        }
        qr=new bb::cascades::multimedia::QrCodeView;
        add(root,qr);qr->setVisible(false);
        connect(account,SIGNAL(changed()),this,SLOT(identity()));
        connect(account,SIGNAL(status()),this,SLOT(loginState()));
    }
    noticeTimer.setSingleShot(true);
    connect(&noticeTimer,SIGNAL(timeout()),this,SLOT(dismissNotice()));
    theme();
    words=settings->value("queries").toStringList().mid(0,10);
    page=Screen(Hot,cn("热门视频"));
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(overdue()));
    QTimer::singleShot(0,this,SLOT(begin()));
    QTimer::singleShot(180,this,SLOT(focus()));
}
Browser::~Browser(){active=false;release();clearPhotos();}
void Browser::begin(){
    if(!active||started)return;
    started=true;focus();fetch(page);
}
void Browser::focus(){
    if(!active||embedded)return;
    if(page.mode==Search)input->requestFocus();else root->requestFocus();
}
void Browser::resize(int width,int height){
    if(width==w&&height==h)return;
    if(w&&page.scroll>0){
        anchor=qMin(page.items.size()-1,qMax(0,(page.scroll-grid.offset)/grid.pitch)*grid.cols);
        if(!anchor)page.scroll=0;
    }
    w=width;h=height;
    if(active)render();
}
void Browser::suspend(){
    active=false;restoring=false;release();clearPhotos();
    if(embedded){
        history.clear();videoPage=Screen();page=Screen();pending=Screen();aid.clear();failed=false;
        photos.clear();
    }else if(page.mode==Mine&&!account->logged()){
        account->abort();qr->setData("");qr->setVisible(false);
    }
    for(int i=0;i<=shelf::MaxCells;++i){tiles[i].art->resetImage();tiles[i].source.clear();tiles[i].index=-1;}
}
void Browser::resume(){
    active=true;
    if(page.mode==Recent){recent();return;}
    if(page.mode==Mine){mine();return;}
    if(!started){begin();return;}
    render();focus();
    if(page.items.isEmpty()&&!page.route().isEmpty()&&!failed)fetch(page);
}
void Browser::release(){
    timer.stop();
    if(!request)return;
    request->disconnect(this);
    if(!request->isFinished())request->abort();
    request->deleteLater();request=0;
}
void Browser::fetch(const Screen &next){
    Screen copy=next;release();pending=copy;message.clear();failed=false;
    if(pending.route().isEmpty()){error(cn("请求参数无效"));return;}
    visitor=pending.guest()&&(!visitorTime.isValid()||visitorTime.elapsed()>1800000);
    send();
}
void Browser::send(){
    QString route=pending.mode==Recommend?account->recommended(pending.batch):pending.route();
    if(route.isEmpty()){error(cn("请重新登录"));return;}
    QUrl url=visitor?QUrl("https://www.bilibili.com/"):
        QUrl::fromEncoded("https://api.bilibili.com/x/"+route.toAscii(),QUrl::StrictMode);
    QNetworkRequest r=guest(url,"");
    r.setRawHeader("Referer","https://www.bilibili.com/");
    if(pending.privatePage()&&!account->authorize(r)){error(cn("请先登录"));return;}
    r.setRawHeader("Accept-Encoding","gzip");
    request=network.get(r);
    request->setReadBufferSize(visitor?8192:2097153);
    if(visitor)connect(request,SIGNAL(readyRead()),this,SLOT(visitorReady()));
    else connect(request,SIGNAL(readyRead()),this,SLOT(limit()));
    connect(request,SIGNAL(finished()),this,SLOT(receive()));
    timer.start(visitor?6000:14000);
    repaintBar();
}
void Browser::visitorReady(){
    if(sender()!=request||!visitor||!request)return;
    // Qt maintains this public web session in memory. No page body is needed.
    if(request->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200)visitorTime.start();
    release();visitor=false;send();
}
void Browser::overdue(){
    if(visitor&&request){release();visitor=false;send();return;}
    if(request)error(cn("加载超时，点刷新重试"));
}
void Browser::limit(){
    if(request&&sender()==request&&request->bytesAvailable()>2097152)error(cn("数据过大"));
}
void Browser::error(const QString &reason){
    release();failed=true;message=reason;
    if(pending.guest())visitorTime.invalidate();
    repaintBar();
}
void Browser::receive(){
    if(!request||sender()!=request)return;
    if(visitor){visitorReady();return;}
    int code=request->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(code!=200||request->error()!=QNetworkReply::NoError){
        error(request->error()==QNetworkReply::SslHandshakeFailedError?cn("安全连接失败"):
              cn("加载失败  HTTP %1 / %2").arg(code).arg(int(request->error())));return;
    }
    QByteArray bytes=request->readAll();
    bool gzip=request->rawHeader("Content-Encoding").toLower()=="gzip";
    release();
    if(bytes.size()>2097152){error(cn("数据过大"));return;}
    if(gzip){
        QByteArray out(2097153,0);
        int len=wire::inflateJson(bytes.constData(),bytes.size(),out.data(),out.size());
        if(len<1||len>2097152){error(cn("压缩数据异常"));return;}
        out.truncate(len);bytes.swap(out);
    }
    bb::data::JsonDataAccess json;
    QVariantMap result=json.loadFromBuffer(bytes).toMap();
    if(json.hasError()||!result.contains("code")){error(cn("未返回列表，点刷新重试"));return;}
    if(result.value("code").toInt()!=0){error(cn("请求未成功  API ")+result.value("code").toString());return;}
    if(!pending.parse(result.value("data"))){error(cn("数据格式异常"));return;}
    if(pending.mode==Responses&&pending.batch==1)
        pending.items.prepend(Item(Write,cn("发表评论"),cn("点击输入，确认后公开发布"),pending.id));
    if(pending.mode==Thread&&pending.batch==1&&!pending.body.isEmpty())
        pending.items.prepend(Item(Description,cn("原评论"),pending.body,pending.id,pending.extra));
    if(pending.batch>1&&pending.batch==page.batch+1){
        page.append(pending);pending=Screen();
        extend();window(true);checkTail();return;
    }
    page=pending;pending=Screen();
    render();
}
void Browser::clearPhotos(){
    queue.clear();
    while(!downloads.isEmpty()){
        QNetworkReply *r=downloads.begin().key();
        downloads.remove(r);r->disconnect(this);r->abort();r->deleteLater();
    }
}
void Browser::deferPhotos(bool hold){
    if(hold==held)return;
    held=hold;
    if(!hold)pump();
}
void Browser::pump(){
    while(!held&&active&&!queue.isEmpty()&&downloads.size()<3){
        QString entry=queue.takeFirst();
        int attempt=entry.left(1).toInt();
        QString source=entry.mid(1);
        bool needed=false;
        for(int i=0;i<=shelf::MaxCells;++i)if(tiles[i].source==source)needed=true;
        if(!needed||photos.contains(source)||downloads.values().contains(source))continue;
        QString url=source;
        if(attempt==1)url.replace("://i1.","://i2.");
        if(attempt==2)url.replace("://i1.","://i0.");
        QNetworkRequest r=guest(QUrl(url),"");
        r.setRawHeader("Referer","https://www.bilibili.com/");
        r.setPriority(QNetworkRequest::LowPriority);
        QNetworkReply *job=network.get(r);
        job->setProperty("attempt",attempt);
        job->setReadBufferSize(196609);
        downloads.insert(job,source);
        connect(job,SIGNAL(finished()),this,SLOT(photoDone()));
        connect(job,SIGNAL(readyRead()),this,SLOT(photoLimit()));
        QTimer *alarm=new QTimer(job);
        alarm->setSingleShot(true);
        connect(alarm,SIGNAL(timeout()),this,SLOT(photoTimeout()));
        alarm->start(4200);
    }
}
void Browser::photoTimeout(){finishPhoto(static_cast<QNetworkReply*>(sender()->parent()),false);}
void Browser::photoLimit(){
    QNetworkReply *r=static_cast<QNetworkReply*>(sender());
    if(r->bytesAvailable()>196608)finishPhoto(r,false);
}
void Browser::photoDone(){finishPhoto(static_cast<QNetworkReply*>(sender()),true);}
void Browser::finishPhoto(QNetworkReply *r,bool valid){
    if(!downloads.contains(r))return;
    QString source=downloads.take(r);
    r->disconnect(this);
    if(!valid)r->abort();
    r->deleteLater();
    if(valid&&r->error()==QNetworkReply::NoError&&r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200){
        QByteArray data=r->readAll();
        if(shelf::thumbnail(reinterpret_cast<const unsigned char*>(data.constData()),data.size())){
            Image image(data);photos.insert(source,new Image(image));
            for(int i=0;i<=shelf::MaxCells;++i)if(tiles[i].source==source)tiles[i].art->setImage(image);
        }
    }
    int attempt=r->property("attempt").toInt();
    if(!photos.contains(source)&&attempt<2)queue.append(QString::number(attempt+1)+source);
    pump();
}
void Browser::draw(Tile &t,const Item &item,Box r,bool banner){
    put(t.box,r);t.box->setVisible(true);
    t.art->resetImage();t.source.clear();
    t.art->setScalingMethod(page.mode==Photos?ScalingMethod::AspectFit:ScalingMethod::AspectFill);
    int u=grid.u,g=grid.gap;
    bool side=grid.list||banner||r.w>r.h*2;
    int artW=side?(item.picture.isEmpty()?0:qMin(r.w*(banner||!grid.list?45:34)/100,r.h*16/9)):r.w;
    int artH=side?r.h:qMin(r.h*64/100,r.w*9/16);
    if((item.target==Profile||page.mode==Responses||page.mode==Thread)&&side)artW=qMin(artW,artH);
    if(page.mode==Photos){artW=r.w;artH=r.h;}
    if(banner&&embedded)artW=0;
    if(artW){
        t.art->setVisible(true);
        put(t.art,Box(0,0,artW,artH));
        if(!item.picture.isEmpty()){
            t.source=item.picture;
            if(Image *image=photos.object(t.source))t.art->setImage(*image);
            else if(!queue.contains("0"+t.source))queue.append("0"+t.source);
        }
    }else t.art->setVisible(false);
    int px=qMin(u*7/10,qMax(9,artH/4));
    bool showTime=!item.badge.isEmpty()&&artW>px*3;
    t.mark->setVisible(showTime);
    if(showTime){
        int bw=qMin(artW-g,px*(item.badge.size()*6+12)/10),bh=px*16/10;
        put(t.mark,Box(artW-bw-g,artH-bh-g,bw,bh));
        t.badge->setText(item.badge);text(t.badge,Box(0,0,bw,bh),px);
    }
    t.name->setVisible(page.mode!=Photos);t.sub->setVisible(page.mode!=Photos);
    if(page.mode==Photos)return;
    int x=(side?artW:0)+g,y=side?0:artH,tw=r.w-x-g,th=r.h-y;
    int font=qMax(9,qMin(banner?u*12/10:side?u:u*9/10,th*32/100));
    int sub=qMax(8,font*8/10),line=sub*15/10;
    bool wrap=th>=font*32/10+line;
    int nh=wrap?font*31/10:font*15/10;
    y+=qMax(0,(th-nh-line)/2);
    t.name->setText(item.title);t.sub->setText(item.sub);
    text(t.name,Box(x,y,tw,nh),font,wrap);
    text(t.sub,Box(x,y+nh,tw,line),sub);
    if(page.mode==Responses||page.mode==Thread){
        int px=qMin(u*8/10,r.h/5);
        text(t.name,Box(x,g/3,tw,px*15/10),px);
        text(t.sub,Box(x,g/3+px*15/10,tw,r.h-g/3-px*15/10),px,true);
    }
}
void Browser::render(){
    if(!w||!h||!active)return;
    clearPhotos();
    restoring=true;pulling=false;topRow=-1;
    if(qr){qr->setVisible(false);viewport->setVisible(true);}
    bool searching=page.mode==Search;
    bool dock=!embedded&&account->logged()&&!searching;
    int bar=dock?qMin(h/9,w/10):0;
    grid.arrange(w,h-bar,style,page.simple()||page.mode==Photos,page.feature(),searching,embedded);
    if(page.mode==Photos)grid.pitch=qMax(grid.pitch,qMin(w,grid.area.h));
    if(!embedded)for(int i=0;i<3;++i){
        nav[i]->setVisible(dock);if(!dock)continue;
        put(nav[i],Box(i*w/3,h-bar,w/3,bar));
        navText[i]->setText(cn(i==0?"首页":i==1?"动态":"我的"));
        text(navText[i],Box(0,0,w/3,bar),qMin(grid.u,bar/2));
        bool active=i==0?(page.mode==Hot||page.mode==Recommend):i==1?page.mode==Activities:page.mode==Mine;
        navText[i]->textStyle()->setColor(Color::fromARGB(active?rose:muted));
        nav[i]->setBackground(Color::fromARGB(active?selected:card));
    }
    int u=grid.u;
    QStringList tabs;
    int current=-1;
    if(embedded){
        bool child=!history.isEmpty();
        tabs<<(child?cn("‹ 返回"):cn("简介"))<<cn("评论")<<cn("相关")<<cn("选集");
        current=page.mode==View?0:page.mode==Responses?1:page.mode==Related?2:page.mode==Parts?3:-1;
    }else if(searching)tabs<<cn("搜视频")<<cn("搜 UP 主")<<cn("BV 直达")<<cn("清历史");
    else if(page.mode==Videos||page.mode==Users){
        tabs<<cn("视频")<<cn("UP 主")<<(page.mode==Videos?page.sortText():cn("热搜"))<<cn("改搜索");
        current=page.mode==Videos?0:1;
    }else if(page.mode==Uploads||page.mode==Library){
        tabs<<cn("投稿")<<cn("合集")<<(page.mode==Uploads?page.sortText():cn("空间"))<<cn("首页");
        current=page.mode==Uploads?0:1;
    }else{
        QString order=tabsOrder();current=-1;
        for(int k=0;k<4;++k){
            if(k>=order.size()){tabs<<QString();continue;}
            Screen t=homePage(order.at(k).digitValue());
            tabs<<t.title;
            if(t.mode==page.mode||(t.mode==Zones&&page.mode==Region))current=k;
        }
    }
    QStringList labels;
    labels<<(history.isEmpty()?QString("BiliBerry 10"):cn("‹   返回"))<<cn("搜索")<<cn("我的")<<cn("更多")<<tabs;
    for(int i=0;i<Cell;++i){
        buttons[i]->setVisible((i>=Tab0||!embedded)&&!labels[i].isEmpty());
        Box r=i<Tab0?grid.head[i]:grid.tabs[i-Tab0];
        put(buttons[i],r);
        bool accent=i==Back||(i==Tab0+current&&current>=0);
        buttons[i]->setBackground(Color::fromARGB(i< Tab0&&i!=Back?card:base));
        names[i]->textStyle()->setColor(Color::fromARGB(accent?rose:white));
        names[i]->setText(labels[i]);
        text(names[i],Box(0,0,r.w,r.h),i==Back?u*11/10:u*9/10);
    }
    underline->setVisible(current>=0);
    if(current>=0){
        Box tab=grid.tabs[current];
        put(underline,Box(tab.x+tab.w/3,tab.bottom()-grid.gap/2,tab.w/3,grid.gap/2));
    }
    input->setVisible(searching);
    if(searching)put(input,grid.status);
    caption->setVisible(!searching&&!embedded);counter->setVisible(!searching&&!embedded);
    Box b=grid.status;
    int sw=b.w*73/100;
    text(caption,Box(b.x,b.y,sw,b.h),u*8/10);
    text(counter,Box(b.x+sw,b.y,b.w-sw,b.h),u*8/10);
    put(viewport,grid.area);
    for(int i=0;i<=shelf::MaxCells;++i){
        tiles[i].box->setVisible(false);tiles[i].art->resetImage();
        tiles[i].source.clear();tiles[i].index=-1;
    }
    if(page.feature()&&!page.hero.title.isEmpty())draw(tiles[shelf::MaxCells],page.hero,grid.hero,true);
    if(anchor>0&&anchor<page.items.size())page.scroll=grid.cell(anchor).y;
    anchor=0;extend();window(true);
    if(page.mode==Mine)loginState();
    QTimer::singleShot(0,this,SLOT(restore()));
}
void Browser::extend(){
    int height=grid.extent(page.items.size());
    sheet->setPreferredSize(grid.area.w,height);sheet->setMinHeight(height);
    page.scroll=qBound(0,page.scroll,height-grid.area.h);
    int y=page.items.isEmpty()?grid.area.h/4:grid.end(page.items.size());
    put(endBox,Box(0,y,grid.area.w,grid.u*3));
    text(endText,Box(0,0,grid.area.w,grid.u*3),grid.u*8/10);
}
void Browser::restore(){
    if(!active||!restoring)return;
    viewport->scrollToPoint(0,page.scroll,ScrollAnimation::None);
    restoring=false;
    checkTail();
}
void Browser::window(bool force){
    int first=grid.first(page.scroll),last=grid.last(page.scroll,page.items.size());
    if(!force&&topRow==first&&lastRow==last)return;
    lastRow=last;
    topRow=first;
    for(int i=0;i<shelf::MaxCells;++i){
        Tile &t=tiles[i];
        if(t.index<first||t.index>=last){
            if(t.index>=0){t.index=-1;t.source.clear();t.art->resetImage();t.box->setVisible(false);}
        }
    }
    for(int i=first;i<last;++i){
        Tile &t=tiles[i%shelf::MaxCells];
        if(t.index!=i){t.index=i;draw(t,page.items[i],grid.cell(i),false);}
    }
    // When flinging, release stale work before starting a request for a
    // newly visible tile. Keep the fallback order for images still on screen.
    QSet<QString> wanted;
    for(int i=0;i<=shelf::MaxCells;++i)if(!tiles[i].source.isEmpty())wanted.insert(tiles[i].source);
    for(int i=queue.size()-1;i>=0;--i)if(!wanted.contains(queue[i].mid(1)))queue.removeAt(i);
    QList<QNetworkReply*> jobs=downloads.keys();
    for(int i=0;i<jobs.size();++i){
        QNetworkReply *r=jobs[i];
        if(wanted.contains(downloads.value(r)))continue;
        downloads.remove(r);r->disconnect(this);r->abort();r->deleteLater();
    }
    for(int i=last-1;i>=first;--i){
        if(grid.cell(i).bottom()<=page.scroll||grid.cell(i).y>=page.scroll+grid.area.h)continue;
        QString key="0"+tiles[i%shelf::MaxCells].source;
        if(queue.removeOne(key))queue.prepend(key);
    }
    highlight();pump();
}
void Browser::scrolled(QRectF rect,float){
    if(!active||restoring||!w)return;
    page.scroll=qBound(0,qRound(rect.y()),grid.extent(page.items.size())-grid.area.h);
    if(rect.y() < -grid.u*2&&!request&&page.batch>=1&&!page.route().isEmpty()){
        pulling=true;caption->setText(cn("松开刷新"));
    }
    window(false);checkTail();
}
void Browser::settled(QRectF rect,float scale){
    scrolled(rect,scale);
    if(active&&!restoring&&pulling&&!request&&page.scroll==0){
        pulling=false;choose(Reload);
    }
}
void Browser::touch(TouchEvent *e){
    if(!active||!w)return;
    if(e->isDown()){if(page.rowFocus){page.rowFocus=false;highlight();}startY=page.scroll==0?qRound(e->localY()):-1;pulling=false;}
    else if(e->isMove()&&startY>=0&&!request&&!page.route().isEmpty()){
        pulling=e->localY()-startY>grid.u*3;
        if(pulling)caption->setText(cn("松开刷新"));
    }else if(e->isUp()||e->isCancel()){
        startY=-1;
        bool fire=e->isUp()&&pulling&&!request&&page.scroll==0;pulling=false;
        if(fire)choose(Reload);else repaintBar();
    }
}
void Browser::checkTail(){
    if(!active||restoring||failed||request||!page.more||!grid.nearEnd(page.scroll,page.items.size()))return;
    Screen next(page.mode,page.title,page.id,page.extra);
    next.category=page.category;next.sort=page.sort;next.batch=page.batch+1;next.cursor=page.cursor;
    fetch(next);
}
void Browser::highlight(){
    for(int i=0;i<shelf::MaxCells;++i){
        if(tiles[i].index<0)continue;
        bool picked=page.rowFocus&&tiles[i].index==page.pick;
        tiles[i].box->setBackground(Color::fromARGB(picked?selected:card));
        tiles[i].sub->textStyle()->setColor(Color::fromARGB(picked?white:muted));
    }
    repaintBar();
}
void Browser::status(QString value){noticeTimer.stop();updateText=value;if(active)repaintBar();}
void Browser::notice(QString value){
    if(!active)return;
    if(updateText.isEmpty()||noticeTimer.isActive()){status(value);noticeTimer.start(3500);}
}
void Browser::dismissNotice(){status("");}
void Browser::repaintBar(){
    if(!w||!active)return;
    bool moreRequest=request&&pending.batch>page.batch;
    QString state=request&&!moreRequest?cn("正在加载…"):message;
    if(!updateText.isEmpty())state=updateText;
    caption->setText(state.isEmpty()?page.title:state);
    counter->setText(failed?cn("点此重试"):page.mode==Hot?cn("下拉刷新"):QString());
    QString tail=failed?message+cn("  ·  点此重试"):request?cn("加载中…"):page.more?cn("继续加载"):
        page.items.isEmpty()?(page.mode==Search?cn("输入关键词后按回车搜索"):cn("暂无内容")):cn("已全部显示");
    endBox->setEnabled(failed);endText->setText(tail);
}
void Browser::move(int dir){
    if(page.items.isEmpty())return;
    int n=page.pick;
    if(grid.cell(n).bottom()<page.scroll||grid.cell(n).y>=page.scroll+grid.area.h)
        n=qBound(0,(page.scroll-grid.offset+grid.pitch/2)/grid.pitch*grid.cols,page.items.size()-1);
    else n=qBound(0,n+dir,page.items.size()-1);
    page.pick=n;page.rowFocus=true;
    int dest=grid.reveal(page.scroll,n);
    if(dest!=page.scroll)viewport->scrollToPoint(0,dest,ScrollAnimation::Smooth);
    highlight();checkTail();
}
void Browser::control(int code){if(!active)return;
    if(!code){if(page.pick>=0&&page.pick<page.items.size())open(page.items[page.pick]);}
    else move(code);}
void Browser::show(const Screen &next,bool remember){
    if(page.mode==Mine&&next.mode!=Mine&&!account->logged())account->abort();
    release();message.clear();failed=false;
    if(remember){
        if(history.size()>=shelf::MaxHistory)history.removeAt(1);
        history.append(page);
    }
    page=next;
    if(page.mode==Zones&&page.items.isEmpty())page.zones();
    if(page.mode==Search){
        input->setText(page.id);suggest(page.id);
    }else render();
    focus();
    if(!page.route().isEmpty()&&page.items.isEmpty())fetch(page);
}
void Browser::goBack(){
    if(history.isEmpty()){if(page.mode!=Hot)show(savedTabs.contains(0)?savedTabs.take(0):Screen(Hot,cn("热门视频")),false);return;}
    Screen prior=history.takeLast();
    show(prior,false);
}
void Browser::open(const Item &item){
    Item choice=item;
    if((page.mode==Thread||page.mode==Responses)&&choice.target!=Write){context(choice);return;}
    if((page.mode==Posts||page.mode==Activities)&&choice.target==Description){context(choice);return;}
    switch(choice.target){
    case Offline:emit offlineMenu();return;
    case Interact:(new Community(account))->video(choice.id,choice.index);return;
    case FollowUser:(new Community(account))->user(choice.id);return;
    case Write:(new Community(account))->reply(choice.id,page.category,"","",page.title);return;
    case Scan:case Remember:account->begin(choice.target==Remember);return;
    case Unlock:account->unlock();return;
    case Recent:recent();return;
    case Logout:{
        SystemDialog *p=new SystemDialog(this);
        p->setTitle(cn("退出并清除本机保存的登录？"));
        p->confirmButton()->setLabel(cn("清除"));p->cancelButton()->setLabel(cn("取消"));
        connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(logoutDone()));
        p->show();return;
    }
    case Play:emit play(choice.id,choice.index);return;
    case Word:input->setText(choice.id);search(false);return;
    case Nothing:return;
    case View:
        if(page.mode==Cloud)emit cloudVideo(choice.id,choice.extra,choice.index,choice.resume);
        else emit play(choice.id,-1);
        return;
    case Posts:
        if(!account->logged()){message=cn("请先在首页登录");repaintBar();return;}
        show(Screen(Posts,choice.title,choice.id));return;
    case Profile:show(Screen(Profile,cn("UP 主空间"),choice.id));return;
    case Thread:{
        Screen replies(Thread,cn("楼中楼"),choice.id,choice.extra);
        replies.body=choice.sub;
        show(replies);return;
    }
    case Description:{
        SystemDialog *dialog=new SystemDialog(this);
        dialog->setTitle(choice.title);dialog->setBody(choice.sub);
        dialog->confirmButton()->setLabel(cn("关闭"));dialog->cancelButton()->setLabel(QString());
        connect(dialog,SIGNAL(finished(bb::system::SystemUiResult::Type)),dialog,SLOT(deleteLater()));
        dialog->show();return;
    }
    case Staff:case Parts:case Featured:{
        Screen list(choice.target,choice.title);
        list.items=choice.target==Staff?page.staff:choice.target==Parts?page.parts:page.featured;
        show(list);return;
    }
    default:show(Screen(choice.target,choice.title,choice.id,choice.extra));return;
    }
}
void Browser::suggest(QString value){
    if(page.mode!=Search||!active)return;
    page.id=value;
    QString pattern=value.trimmed();
    QStringList options=words;
    options<<cn("黑莓手机")<<cn("摄影")<<cn("数码")<<cn("科技")<<cn("游戏")<<"BlackBerry";
    options.removeDuplicates();
    page.items.clear();page.pick=0;page.scroll=0;message.clear();
    for(int i=0;i<options.size();++i){
        if(!options[i].contains(pattern,Qt::CaseInsensitive))continue;
        page.items.append(Item(Word,options[i],i<words.size()?cn("最近搜索"):cn("本地建议"),options[i]));
    }
    render();
}
void Browser::submit(){if(page.mode==Search&&active)search(false);}
void Browser::search(bool users){
    QString term=input->text().trimmed();
    QRegExp bv("(?:^|/)[Bb][Vv]([a-zA-Z0-9]{10})(?:$|[/?#])");
    if(!users&&bv.indexIn(term)>=0){
        QString id="BV"+bv.cap(1);
        QRegExp part("[?&]p=([0-9]{1,4})(?:$|[&#])");
        if(part.indexIn(term)>=0)emit play(id,qMax(0,part.cap(1).toInt()-1));
        else emit play(id,-1);
        return;
    }
    if(term.isEmpty()||term.size()>48){
        input->setHintText(cn("请输入 1 至 48 个字"));input->requestFocus();
        if(term.size()>48){
            page.items.clear();message=cn("关键词最多 48 个字");render();
        }
        return;
    }
    for(int i=words.size()-1;i>=0;--i)if(!words[i].compare(term,Qt::CaseInsensitive))words.removeAt(i);
    words.prepend(term);words=words.mid(0,10);
    prefs->setValue("queries",words);prefs->sync();
    show(Screen(users?Users:Videos,term,term));
}
void Browser::confirmClear(){
    SystemDialog *p=static_cast<SystemDialog*>(sender());
    clearing=false;p->deleteLater();
    if(p->result()==SystemUiResult::ConfirmButtonSelection){
        if(p->property("history").toBool()){
            const char *keys[]={"recent","lastBV","lastTitle","cid","part","ms"};
            for(int i=0;i<6;++i)prefs->remove(keys[i]);
            prefs->sync();
            for(int i=history.size()-1;i>=0;--i)if(history[i].mode==Recent)history.removeAt(i);
            if(page.mode==Recent)recent();
            focus();return;
        }
        words.clear();prefs->remove("queries");prefs->sync();suggest(input->text());
    }
    focus();
}
void Browser::tab(int i){
    if(embedded){
        if(i==0&&popPanel())return;
        panel(i);return;
    }
    if(page.mode==Search){
        if(i<2){search(i==1);return;}
        if(i==2){
            if(input->text().contains(QRegExp("(?:^|/)[Bb][Vv][a-zA-Z0-9]{10}(?:$|[/?#])")))search(false);
            else emit play("",-1);
            return;
        }
        if(clearing||words.isEmpty())return;
        clearing=true;
        SystemDialog *p=new SystemDialog(this);
        p->setTitle(cn("清空搜索历史？"));p->setBody(cn("将删除本机保存的所有搜索关键词。"));
        p->confirmButton()->setLabel(cn("清空"));p->cancelButton()->setLabel(cn("取消"));
        connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(confirmClear()));
        p->show();return;
    }
    if(page.mode==Videos||page.mode==Users){
        if(i<2)show(Screen(i==0?Videos:Users,page.id,page.id),false);
        else if(i==2&&page.mode==Videos){
            Screen next(Videos,page.id,page.id);next.sort=(page.sort+1)%5;show(next,false);
        }else if(i==2)show(Screen(Trends,cn("热搜")));
        else show(Screen(Search,cn("搜索"),page.id));
        return;
    }
    if(page.mode==Uploads||page.mode==Library){
        if(i<2)show(Screen(i==0?Uploads:Library,i==0?cn("视频投稿"):cn("合集与列表"),page.id),false);
        else if(i==2&&page.mode==Uploads){
            Screen next(Uploads,page.title,page.id);next.sort=(page.sort+1)%3;show(next,false);
        }else if(i==2)show(Screen(Profile,cn("UP 主空间"),page.id));
        else choose(Home);
        return;
    }
    QString order=tabsOrder();
    if(i<0||i>=order.size())return;
    int digit=order.at(i).digitValue();
    Screen target=homePage(digit);
    if(page.mode==target.mode){viewport->scrollToPoint(0,0,ScrollAnimation::Smooth);return;}
    for(int n=1;n<=9;++n)if(page.mode==homePage(n).mode)savedTabs[n-1]=page;
    if(digit==1)history.clear();
    Screen to=savedTabs.take(digit-1);
    show(to.title.isEmpty()?target:to,digit!=1&&history.isEmpty());
}
void Browser::choose(int action){
    if(!active||!w||clearing)return;
    if(action==Back){goBack();return;}
    if(action>=Nav&&action<Nav+3){
        if(action==Nav+2)mine();
        else{
            Mode target=action==Nav?Recommend:Activities;
            if(page.mode==target){viewport->scrollToPoint(0,0,ScrollAnimation::Smooth);return;}
            if(page.mode==Recommend||page.mode==Activities)savedTabs[100+page.mode]=page;
            Screen dest=savedTabs.take(100+target);
            if(dest.title.isEmpty())dest=Screen(target,cn(target==Recommend?"个性化推荐":"关注动态"));
            show(dest);
        }
        return;
    }
    if(page.mode==Mine&&!account->qr.isEmpty()){account->abort();mine();return;}
    if(action==Find){if(page.mode==Search)focus();else show(Screen(Search,cn("搜索")));return;}
    if(action==Resume){mine();return;}
    if(action==Upgrade){more();return;}
    if(action>=Tab0&&action<=Tab3){tab(action-Tab0);return;}
    if(action==Home){
        history.clear();show(savedTabs.contains(0)?savedTabs.take(0):Screen(Hot,cn("热门视频")),false);return;
    }
    if(action==Style&&!page.simple()){
        anchor=page.scroll>0?qMax(1,(page.scroll-grid.offset)/grid.pitch*grid.cols):0;style=(style+1)%4;prefs->setValue("grid",style);prefs->sync();render();return;
    }
    if(action==Reload){
        if(failed)fetch(pending);
        else if(embedded&&page.mode==View)panel(0);
        else if(page.mode==Recent)recent();
        else if(!page.route().isEmpty()){
            Screen fresh(page.mode,page.title,page.id,page.extra);fresh.category=page.category;fresh.sort=page.sort;fresh.body=page.body;
            fetch(fresh);
        }
        else if(page.mode==Search)suggest(input->text());
        else render();
        return;
    }
    if(action==Banner){
        if(page.mode==View&&!page.body.isEmpty())open(Item(Description,cn("视频简介"),page.body));
        else if(page.mode==Profile&&!page.items.isEmpty())open(page.items.first());
        return;
    }
    if(action>=Cell&&action<Banner){
        int index=tiles[action-Cell].index;
        if(index<0||index>=page.items.size())return;
        page.rowFocus=true;page.pick=index;highlight();open(page.items[index]);
    }
}
void Browser::tap(){choose(sender()->property("action").toInt());}
void Browser::key(KeyEvent *e){
    if(!active||clearing||!w)return;
    QString k=e->unicode().toLower();
    int code=e->key();
    if(code==KEYCODE_ESCAPE){goBack();return;}
    if(page.mode==Search)return;
    if(k=="x"||code==KEYCODE_BACKSPACE||k=="\b")goBack();
    else if(k=="s")choose(Find);
    else if(k=="g")emit play("",-1);
    else if(k=="t")emit play("",-2);
    else if(k=="z")emit options();
    else if(k=="u")emit update();
    else if(k=="m")more();
    else if(k=="y")recent();
    else if(k=="i")mine();
    else if(k=="d"&&account->logged())show(Screen(Activities,cn("关注动态")));
    else if(k=="f"&&account->logged())show(Screen(Folders,cn("我的收藏"),account->mid));
    else if(k=="o"&&account->logged())show(Screen(Later,cn("稍后再看")));
    else if(k=="w"&&!page.items.isEmpty()&&(page.mode==Activities||page.mode==Posts||page.mode==Thread||page.mode==Responses))context(page.items.value(page.pick));
    else if(k=="w"&&!page.items.isEmpty())open(Item(Description,page.items[page.pick].title,page.items[page.pick].sub));
    else if(k=="h")choose(Home);
    else if(k=="j"||code==KEYCODE_DOWN)move(grid.cols);
    else if(k=="k"||code==KEYCODE_UP)move(-grid.cols);
    else if(k=="b"||code==KEYCODE_LEFT)move(-1);
    else if(k=="n"||code==KEYCODE_RIGHT)move(1);
    else if(k=="r")choose(Reload);
    else if(k=="l"&&!page.simple())choose(Style);
    else if(k==" "||code==32){if(account->logged())recent();else emit play("",0);}
    else if(code==KEYCODE_RETURN||code==KEYCODE_KP_ENTER||k=="\r"||k=="\n"){
        if(!page.items.isEmpty()){
            if(grid.cell(page.pick).bottom()<=page.scroll||grid.cell(page.pick).y>=page.scroll+grid.area.h)
                page.pick=qBound(0,(page.scroll-grid.offset+grid.pitch/2)/grid.pitch*grid.cols,page.items.size()-1);
            page.rowFocus=true;highlight();open(page.items[page.pick]);
        }
    }
}

void Browser::more(){
    if(!active||clearing)return;
    clearing=true;
    SystemListDialog *p=new SystemListDialog(this);
    p->setTitle(cn("更多")+"    ·    " APP_VERSION);
    p->appendItem(cn(account->logged()?"观看历史":"继续上次播放"));
    p->appendItem(cn("切换列表 / 双列 / 三列 / 紧凑"),!page.simple());
    p->appendItem(cn("刷新"));
    p->appendItem(cn("输入 BV 号或视频链接"));
    p->appendItem(cn("本地音画测试"));
    p->appendItem(cn("检查更新"));
    p->appendItem(cn("清理封面缓存"));
    p->appendItem(cn("清空本机观看历史"));
    p->appendItem(cn("离线视频"));
    p->appendItem(cn("设置"));
    p->appendItem(cn("诊断与更新"));
    if(page.mode==Posts||page.mode==Activities)p->appendItem(cn("所选动态 · 全文、配图与评论"),!page.items.isEmpty());
    p->confirmButton()->setLabel(cn("打开"));
    p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(menuDone()));
    p->show();
}
void Browser::menuDone(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());
    clearing=false;p->deleteLater();focus();
    if(!active||p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    switch(p->selectedIndices().value(0,-1)){
    case 0:if(account->logged())recent();else emit play("",0);break;
    case 1:choose(Style);break;
    case 2:choose(Reload);break;
    case 3:emit play("",-1);break;
    case 4:emit play("",-2);break;
    case 5:emit update();break;
    case 6:photos.clear();message=cn("已清理封面缓存");repaintBar();break;
    case 8:emit offlineMenu();break;
    case 9:emit options();break;
    case 10:emit diagnostics();break;
    case 11:if(!page.items.isEmpty())context(page.items.value(page.pick));break;
    case 7:{
        clearing=true;
        SystemDialog *confirm=new SystemDialog(this);
        confirm->setProperty("history",true);
        confirm->setTitle(cn("清空本机观看历史？"));
        confirm->setBody(cn("同时清除这些视频的续播进度。"));
        confirm->confirmButton()->setLabel(cn("清空"));confirm->cancelButton()->setLabel(cn("取消"));
        connect(confirm,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(confirmClear()));
        confirm->show();break;
    }
    }
}
void Browser::record(const QVariantMap &data,int index,int ms){
    QString id=data.value("bvid").toString();
    if(id.isEmpty())return;
    QVariantList rows=prefs->value("recent").toList();
    for(int i=rows.size()-1;i>=0;--i)if(rows[i].toMap().value("id").toString()==id)rows.removeAt(i);
    QVariantMap row;
    row["id"]=id;row["name"]=data.value("title").toString().left(128);
    row["owner"]=data.value("owner").toMap().value("name").toString().left(64);
    row["image"]=picture(data.value("pic").toString());
    row["part"]=index;row["ms"]=ms;
    row["cid"]=data.value("pages").toList().value(index).toMap().value("cid",data.value("cid")).toLongLong();
    rows.prepend(row);prefs->setValue("recent",rows.mid(0,50));
}
void Browser::recent(){
    if(account->logged()){show(Screen(Cloud,cn("云端历史")));return;}
    Screen list(Recent,cn("本机观看历史"));
    QVariantList rows=prefs->value("recent").toList();
    for(int i=0;i<rows.size();++i){
        QVariantMap m=rows[i].toMap();int sec=m.value("ms").toInt()/1000;
        Item v(View,m.value("name").toString(),m.value("owner").toString(),m.value("id").toString());
        v.picture=picture(m.value("image").toString());
        v.badge=QString("P%1  ").arg(m.value("part").toInt()+1)+
            (sec?QString("%1:%2").arg(sec/60).arg(sec%60,2,10,QChar('0')):cn("从头播放"));
        list.items.append(v);
    }
    if(page.mode==Recent)list.scroll=page.scroll;
    show(list,page.mode!=Recent);
}
void Browser::bindVideo(const QVariantMap &data,int part){
    videoPage=Screen(View,cn("视频详情"),data.value("bvid").toString());
    if(!videoPage.parse(data))return;
    aid=QString::number(data.value("aid").toLongLong());
    Item interact(Interact,cn("点赞 · 投币 · 收藏 · 稍后再看"),cn("查看状态和可用操作"),aid);
    interact.index=data.value("copyright").toInt()==1?2:1;
    videoPage.items.prepend(interact);
    startPart=part;
    active=true;panel(0);
}
void Browser::panel(int i){
    if(!active||!embedded||videoPage.id.isEmpty())return;
    history.clear();
    if(i==1&&page.mode==Responses&&page.id==aid&&!failed){viewport->scrollToPoint(0,0,ScrollAnimation::Smooth);return;}
    if(i==1)show(Screen(Responses,cn("评论"),aid),false);
    else if(i==2)show(Screen(Related,cn("相关推荐"),videoPage.id),false);
    else if(i==3){
        Screen parts(Parts,cn("选集"));
        parts.items=videoPage.parts;
        parts.pick=qBound(0,startPart,qMax(0,parts.items.size()-1));
        if(w)parts.scroll=grid.reveal(0,parts.pick);
        show(parts,false);
    }else if(i==4){
        Screen list(Featured,cn("视频合集"));list.items=videoPage.featured;
        history.append(videoPage);show(list,false);
    }else{
        Screen intro=videoPage;intro.pick=0;
        show(intro,false);
    }
}
bool Browser::popPanel(){
    if(!active||history.isEmpty())return false;
    goBack();return true;
}
QString Browser::nextInSet(const QString &id)const{
    for(int i=0;i+1<videoPage.featured.size();++i)
        if(videoPage.featured[i].id==id)return videoPage.featured[i+1].id;
    return QString();
}
void Browser::refreshList(){choose(Reload);}

void Browser::identity(){
    release();clearPhotos();photos.clear();history.clear();savedTabs.clear();
    pending=Screen();focused=Item();message.clear();failed=false;status("");
    if(qr){qr->setData("");qr->setVisible(false);}
    page=Screen(Hot,cn("热门视频"));
    if(active&&account->logged()){
        const int ids[]={5,6,1,7,8,9};show(homePage(ids[qBound(0,prefs->value("start").toInt(),5)]),false);
    }else if(active)mine();
}
void Browser::loginState(){
    if(!qr||page.mode!=Mine||!active)return;
    bool show=!account->qr.isEmpty();qr->setVisible(show);viewport->setVisible(!show);
    if(show){
        int size=qMin(grid.area.w,grid.area.h)-grid.gap*3;
        put(qr,Box((w-size)/2,grid.area.y+grid.gap,size,size));
        qr->setData(account->qr);
    }else qr->setData("");
    message=account->message;repaintBar();
}
void Browser::logoutDone(){
    SystemDialog *p=static_cast<SystemDialog*>(sender());p->deleteLater();
    if(p->result()==SystemUiResult::ConfirmButtonSelection)account->forget();
}
void Browser::mine(){
    if(page.mode==Recommend||page.mode==Activities)savedTabs[100+page.mode]=page;
    Screen list(Mine,cn("我的"));
    if(account->logged()){
        QVariantMap d=account->profile;
        list.hero=Item(Nothing,d.value("uname").toString(),cn("UID %1    LV%2    硬币 %3").arg(account->mid)
            .arg(d.value("level_info").toMap().value("current_level").toInt()).arg(d.value("money").toString()));
        list.items<<Item(Activities,cn("关注动态"))<<Item(Cloud,cn("云端历史"))<<Item(Folders,cn("我的收藏"),"",account->mid)
            <<Item(Later,cn("稍后再看"))<<Item(Following,cn("我的关注"),"",account->mid)<<Item(Fans,cn("我的粉丝"),"",account->mid)
            <<Item(Uploads,cn("我的投稿"),"",account->mid)<<Item(Posts,cn("我的动态"),"",account->mid);
        list.hero.picture=picture(d.value("face").toString(),true);
        list.items<<Item(Recommend,cn("个性化推荐"))<<Item(Profile,cn("我的空间"),"",account->mid);
    }else{
        list.hero=Item(Nothing,cn("访客"),cn("无需登录即可浏览公开视频"));
        if(prefs->contains("sealed"))list.items<<Item(Unlock,cn("解锁保存的登录"));
        list.items<<Item(Scan,cn("扫码登录"),cn("仅本次"))<<Item(Remember,cn("扫码并记住登录"),cn("口令加密，最长 30 天"));
    }
    list.items<<Item(Offline,cn("离线视频"),cn("下载队列与存储"));
    if(!account->logged())list.items<<Item(Recent,cn("本机观看历史"));
    if(account->logged()||prefs->contains("sealed"))list.items<<Item(Logout,cn("退出及清除登录"));
    show(list,page.mode!=Mine);
}

void Browser::context(const Item &item){
    if(clearing)return;
    clearing=true;focused=item;
    SystemListDialog *p=new SystemListDialog(this);p->setTitle(item.title.left(65));
    bool post=page.mode==Posts||page.mode==Activities;
    p->appendItem(cn("阅读全文"));
    p->appendItem(cn("查看配图"),!item.images.isEmpty());
    p->appendItem(cn(post?"动态评论":"查看楼中楼"),post?!item.oid.isEmpty():item.target==Thread);
    p->appendItem(cn("回复评论"),!post);
    p->confirmButton()->setLabel(cn("打开"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(contextDone()));p->show();
}
void Browser::contextDone(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());p->deleteLater();clearing=false;
    Item it=focused;focused=Item();
    if(!active||p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    int i=p->selectedIndices().value(0,-1);
    if(i==0){
        SystemDialog *d=new SystemDialog(this);d->setTitle(it.title);d->setBody(it.sub);
        d->confirmButton()->setLabel(cn("关闭"));d->cancelButton()->setLabel(QString());
        connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),d,SLOT(deleteLater()));d->show();
    }else if(i==1){
        Screen gallery(Photos,cn("配图"));
        for(int j=0;j<it.images.size();++j){
            Item pic(Nothing);pic.picture=it.images[j].section('@',0,0)+"@480w_480h_0e.jpg";
            gallery.items<<pic;
        }
        show(gallery);
    }else if(i==2){
        bool post=page.mode==Activities||page.mode==Posts;
        Screen list(post?Responses:Thread,cn(post?"动态评论":"楼中楼"),post?it.oid:it.id,post?QString():it.extra);
        list.category=post?it.category:page.category;list.body=it.sub;
        if(!list.route().isEmpty())show(list);
    }else if(i==3&&(page.mode==Responses||page.mode==Thread)){
        (new Community(account))->reply(page.id,page.category,page.mode==Thread?page.extra:it.extra,it.extra,it.sub);
    }
}

QString Browser::tabsOrder()const{
    return account->logged()?choices::tabs(prefs->value("tabs","1234").toString()):QString("1234");
}
Screen Browser::homePage(int digit)const{
    const Mode modes[]={Hot,Zones,Ranking,Trends,Recommend,Activities,Folders,Later,Cloud};
    const char *names[]={"热门","分区","榜单","热搜","推荐","动态","收藏","稍后","历史"};
    int i=qBound(1,digit,9)-1;
    return Screen(modes[i],cn(names[i]),i==6?account->mid:QString());
}
void Browser::theme(){
    bool light=prefs->value("light").toBool();
    base=light?0xfff4f5fa:0xff11121b;card=light?0xffffffff:0xff232534;
    rose=light?0xffac144a:0xffff95bc;muted=light?0xff495169:0xffc2c6dc;
    white=light?0xff1b1d2c:0xfffbfaff;selected=light?0xffffd7e5:0xff502940;
    root->setBackground(Color::fromARGB(base));sheet->setBackground(Color::fromARGB(base));
    endBox->setBackground(Color::fromARGB(base));underline->setBackground(Color::fromARGB(rose));
    counter->textStyle()->setColor(Color::fromARGB(rose));caption->textStyle()->setColor(Color::fromARGB(muted));
    endText->textStyle()->setColor(Color::fromARGB(muted));
    for(int j=0;j<=shelf::MaxCells;++j){
        Tile &t=tiles[j];t.box->setBackground(Color::fromARGB(card));
        t.name->textStyle()->setColor(Color::fromARGB(white));t.sub->textStyle()->setColor(Color::fromARGB(muted));
        t.badge->textStyle()->setColor(Color::fromARGB(0xffffffff));
    }
    if(active&&w>0)render();
}
