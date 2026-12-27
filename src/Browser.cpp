#include "Browser.h"
#include "Stream.h"
#include "Inflate.h"
#include <bb/data/JsonDataAccess>
#include <bb/cascades/AbsoluteLayout>
#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/TapHandler>
#include <bb/cascades/KeyListener>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/TextFormat>
#include <bb/cascades/TextInputProperties>
#include <bb/cascades/SubmitKey>
#include <bb/system/SystemDialog>
#include <bb/system/SystemUiButton>
#include <sys/keycodes.h>
using namespace bb::cascades;
using namespace bb::system;
using namespace discover;
using layout::Box;
static const unsigned base=0xff11121b,card=0xff232534,rose=0xffff95bc,muted=0xffc2c6dc,
    white=0xfffbfaff,selected=0xff502940,ink=0xff341128;
static QString cn(const char *s){return QString::fromUtf8(s);}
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
Browser::Browser(QSettings *settings,float density,QObject *parent):
    QObject(parent),root(new Container),prefs(settings),dpi(density),
    style(qBound(0,settings->value("grid",3).toInt(),3)),w(0),h(0),
    visitor(false),active(true),started(false),failed(false),clearing(false),request(0),photos(32){
    root->setLayout(new AbsoluteLayout);
    root->setBackground(Color::fromARGB(base));
    root->setFocusPolicy(FocusPolicy::KeyAndTouch);
    KeyListener *listener=new KeyListener;
    connect(listener,SIGNAL(keyPressed(bb::cascades::KeyEvent*)),this,SLOT(key(bb::cascades::KeyEvent*)));
    root->addKeyListener(listener);
    for(int i=0;i<Cell;++i){
        buttons[i]=box(root,i,i==Back?base:card);
        names[i]=label(buttons[i],i==Back?rose:white,true,i==Back?0:1);
    }
    underline=box(root,-1,rose);
    caption=label(root,muted,false);counter=label(root,rose,true,2);
    empty=label(root,muted,false,1);
    input=new TextField;
    input->setMaximumLength(512);
    input->setHintText(cn("关键词、BV 号或视频链接"));
    input->input()->setSubmitKey(SubmitKey::Search);
    add(root,input);input->setVisible(false);
    connect(input,SIGNAL(textChanging(QString)),this,SLOT(suggest(QString)));
    connect(input->input(),SIGNAL(submitted(bb::cascades::AbstractTextControl*)),this,SLOT(submit()));
    for(int i=0;i<=shelf::MaxCells;++i){
        Tile &t=tiles[i];
        t.box=box(root,Cell+i,card);
        t.art=new ImageView;t.art->setScalingMethod(ScalingMethod::AspectFill);add(t.box,t.art);
        t.mark=box(t.box,-1,0xd9090a15);
        t.badge=label(t.mark,white,true,1);
        t.name=label(t.box,white,true);
        t.sub=label(t.box,muted,false);
        t.box->setVisible(false);
    }
    words=settings->value("queries").toStringList().mid(0,10);
    page=Screen(Hot,cn("热门视频"));
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(overdue()));
    QTimer::singleShot(0,this,SLOT(begin()));
    QTimer::singleShot(180,this,SLOT(focus()));
}
Browser::~Browser(){suspend();}
void Browser::begin(){
    if(!active||started)return;
    started=true;focus();fetch(page);
}
void Browser::focus(){
    if(!active)return;
    if(page.mode==Search)input->requestFocus();else root->requestFocus();
}
void Browser::resize(int width,int height){
    if(width==w&&height==h)return;
    w=width;h=height;
    if(active)render();
}
void Browser::suspend(){
    active=false;release();clearPhotos();
}
void Browser::resume(){
    active=true;
    if(!started){begin();return;}
    render();focus();
    if(page.items.isEmpty()&&!page.route().isEmpty()&&!failed)fetch(page);
}
QVariantMap Browser::cachedView(const QString &id)const{
    if(viewTime.isValid()&&viewTime.elapsed()<60000&&lastView.value("bvid").toString()==id)return lastView;
    return QVariantMap();
}
void Browser::release(){
    timer.stop();
    if(!request)return;
    request->disconnect(this);
    if(!request->isFinished())request->abort();
    request->deleteLater();request=0;
}
void Browser::fetch(const Screen &next){
    release();pending=next;message.clear();failed=false;
    if(pending.route().isEmpty()){error(cn("请求参数无效"));return;}
    visitor=pending.guest()&&(!visitorTime.isValid()||visitorTime.elapsed()>1800000);
    send();
}
void Browser::send(){
    QUrl url=visitor?QUrl("https://www.bilibili.com/"):
        QUrl::fromEncoded("https://api.bilibili.com/x/"+pending.route().toAscii(),QUrl::StrictMode);
    QNetworkRequest r=guest(url,"");
    r.setRawHeader("Referer","https://www.bilibili.com/");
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
    if(pending.mode==View){lastView=result.value("data").toMap();viewTime.start();}
    if(pending.batch!=page.batch&&pending.items.isEmpty()){
        if(pending.batch>page.batch)page.more=false;
        message=cn("没有更多内容");repaintBar();return;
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
void Browser::pump(){
    while(active&&!queue.isEmpty()&&downloads.size()<3){
        QString url=queue.takeFirst();
        QNetworkRequest r=guest(QUrl(url),"");
        r.setPriority(QNetworkRequest::LowPriority);
        QNetworkReply *job=network.get(r);
        job->setReadBufferSize(196609);
        downloads.insert(job,url);
        connect(job,SIGNAL(finished()),this,SLOT(photoDone()));
        connect(job,SIGNAL(readyRead()),this,SLOT(photoLimit()));
        QTimer *alarm=new QTimer(job);
        alarm->setSingleShot(true);
        connect(alarm,SIGNAL(timeout()),this,SLOT(photoTimeout()));
        alarm->start(8500);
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
    pump();
}
void Browser::draw(Tile &t,const Item &item,Box r,bool banner){
    put(t.box,r);t.box->setVisible(true);
    int u=grid.u,g=grid.gap;
    bool side=grid.list||banner||r.w>r.h*2;
    int artW=side?(item.picture.isEmpty()?0:qMin(r.w*(banner||!grid.list?45:34)/100,r.h*16/9)):r.w;
    int artH=side?r.h:qMin(r.h*64/100,r.w*9/16);
    if(item.target==Profile&&side)artW=qMin(artW,artH);
    if(artW){
        t.art->setVisible(true);
        put(t.art,Box(0,0,artW,artH));
        if(!item.picture.isEmpty()){
            t.source=item.picture;
            if(Image *image=photos.object(t.source))t.art->setImage(*image);
            else if(!queue.contains(t.source))queue.append(t.source);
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
    int x=(side?artW:0)+g,y=side?0:artH,tw=r.w-x-g,th=r.h-y;
    int font=qMax(9,qMin(banner?u*12/10:side?u:u*9/10,th*32/100));
    int sub=qMax(8,font*8/10),line=sub*15/10;
    bool wrap=th>=font*32/10+line;
    int nh=wrap?font*31/10:font*15/10;
    y+=qMax(0,(th-nh-line)/2);
    t.name->setText(item.title);t.sub->setText(item.sub);
    text(t.name,Box(x,y,tw,nh),font,wrap);
    text(t.sub,Box(x,y+nh,tw,line),sub);
}
void Browser::render(){
    if(!w||!h||!active)return;
    clearPhotos();
    bool searching=page.mode==Search;
    grid.arrange(w,h,style,page.simple(),page.feature(),searching);
    int u=grid.u;
    QStringList tabs;
    int current=-1;
    if(searching)tabs<<cn("搜视频")<<cn("搜 UP 主")<<cn("BV 直达")<<cn("清历史");
    else if(page.mode==Videos||page.mode==Users){
        tabs<<cn("视频")<<cn("UP 主")<<(page.mode==Videos?page.sortText():cn("热搜"))<<cn("改搜索");
        current=page.mode==Videos?0:1;
    }else if(page.mode==View){
        tabs<<cn("播放")<<cn("选集")<<cn("UP 主")<<cn("相关");
    }else if(page.mode==Uploads||page.mode==Library){
        tabs<<cn("投稿")<<cn("合集")<<(page.mode==Uploads?page.sortText():cn("空间"))<<cn("首页");
        current=page.mode==Uploads?0:1;
    }else{
        tabs<<cn("热门")<<cn("分区")<<cn("榜单")<<cn("热搜");
        current=page.mode==Hot?0:page.mode==Zones||page.mode==Region?1:page.mode==Ranking?2:page.mode==Trends?3:-1;
    }
    const char *styles[]={"列表","2 × 2","3 × 2","3 × 3"};
    QStringList labels;
    labels<<(history.isEmpty()?QString("BiliBerry 10"):cn("‹   返回"))<<cn("搜索")
          <<(prefs->contains("lastBV")?cn("续播"):cn("试播"))<<cn("更新")
          <<tabs<<cn("‹ 上页")<<cn("下页 ›")<<(page.simple()?cn("首页"):cn(styles[style]))<<cn("刷新");
    for(int i=0;i<Cell;++i){
        Box r=i<Tab0?grid.head[i]:i<Prev?grid.tabs[i-Tab0]:grid.foot[i-Prev];
        put(buttons[i],r);
        bool on=i==Tab0&&page.mode==View;
        bool accent=i==Back||(i==Tab0+current&&current>=0);
        buttons[i]->setBackground(Color::fromARGB(on?rose:i==Back?base:card));
        names[i]->textStyle()->setColor(Color::fromARGB(on?ink:accent?rose:white));
        names[i]->setText(labels[i]);
        text(names[i],Box(0,0,r.w,r.h),i==Back?u*11/10:u*9/10);
    }
    buttons[Tab1]->setOpacity(page.mode==View&&page.parts.isEmpty()?.5f:1.f);
    buttons[Tab2]->setOpacity(page.mode==View&&page.hero.extra.isEmpty()?.5f:1.f);
    underline->setVisible(current>=0);
    if(current>=0){
        Box tab=grid.tabs[current];
        put(underline,Box(tab.x+tab.w/3,tab.bottom()-grid.gap/2,tab.w/3,grid.gap/2));
    }
    input->setVisible(searching);
    if(searching)put(input,grid.status);
    caption->setVisible(!searching);counter->setVisible(!searching);
    Box b=grid.status;
    int sw=b.w*73/100;
    text(caption,Box(b.x,b.y,sw,b.h),u*8/10);
    text(counter,Box(b.x+sw,b.y,b.w-sw,b.h),u*8/10);
    text(empty,grid.area,u);
    for(int i=0;i<=shelf::MaxCells;++i){
        tiles[i].box->setVisible(false);tiles[i].art->resetImage();tiles[i].source.clear();
    }
    if(page.feature()&&!page.hero.title.isEmpty())draw(tiles[shelf::MaxCells],page.hero,grid.hero,true);
    int start=shelf::first(page.pick,grid.size);
    for(int i=0;i<grid.size&&i+start<page.items.size();++i)draw(tiles[i],page.items[start+i],grid.cell[i],false);
    highlight();pump();
}
void Browser::highlight(){
    for(int i=0;i<grid.size;++i){
        bool picked=page.rowFocus&&i==page.pick%grid.size;
        tiles[i].box->setBackground(Color::fromARGB(picked?selected:card));
        tiles[i].sub->textStyle()->setColor(Color::fromARGB(picked?0xffffdce9:muted));
    }
    repaintBar();
}
void Browser::status(QString value){updateText=value;if(active)repaintBar();}
void Browser::repaintBar(){
    if(!w||!active)return;
    int n=page.items.size(),start=shelf::first(page.pick,grid.size);
    QString state=request?cn("正在加载…"):message;
    if(!updateText.isEmpty())state=updateText;
    caption->setText(state.isEmpty()?page.title:state);
    int batchSize=page.mode==Videos||page.mode==Users?20:shelf::Batch;
    int number=(page.batch-1)*batchSize+page.pick+1;
    counter->setText(n?QString("%1  /  %2%3").arg(number).arg((page.batch-1)*batchSize+n).arg(page.more?"+":""):QString());
    buttons[Prev]->setOpacity(page.batch>1||start>0?1.f:.5f);
    buttons[Next]->setOpacity(start+grid.size<n||page.more?1.f:.5f);
    empty->setVisible(!n);
    if(!n)empty->setText(!state.isEmpty()?state:page.mode==Search?cn("输入关键词后按回车搜索"):cn("暂无内容"));
}
void Browser::show(const Screen &next,bool remember){
    release();message.clear();failed=false;
    if(remember){
        if(history.size()>=shelf::MaxHistory)history.removeAt(1);
        history.append(page);
    }
    page=next;
    if(page.mode==Zones)page.zones();
    if(page.mode==Search){
        input->setText(page.id);suggest(page.id);
    }else render();
    focus();
    if(!page.route().isEmpty()&&page.items.isEmpty())fetch(page);
}
void Browser::goBack(){
    if(history.isEmpty()){if(page.mode!=Hot)show(Screen(Hot,cn("热门视频")),false);return;}
    Screen prior=history.takeLast();
    show(prior,false);
}
void Browser::flip(int direction){
    if(request&&page.items.isEmpty())return;
    if(request){release();message.clear();}
    failed=false;
    shelf::Flip how=shelf::turn(page.pick,page.items.size(),grid.size,page.batch,page.more,direction);
    if(how==shelf::Repaint){message.clear();page.rowFocus=true;render();}
    else if(how==shelf::FetchNext||how==shelf::FetchPrevious){
        Screen next=page;
        next.batch+=direction;next.pick=direction<0?100000:0;
        fetch(next);
    }else repaintBar();
}
void Browser::move(int dir){
    if(page.items.isEmpty()||request)return;
    if(page.mode==View&&(!page.rowFocus||(page.pick==0&&dir<0))){
        page.rowFocus=dir>0;page.pick=0;highlight();return;
    }
    int n=page.pick+dir;
    if(n<0||n>=page.items.size()){flip(dir>0?1:-1);return;}
    int old=page.pick;page.pick=n;
    if(old/grid.size==page.pick/grid.size)highlight();else render();
}
void Browser::open(const Item &item){
    Item choice=item;
    switch(choice.target){
    case Play:emit play(choice.id,choice.index);return;
    case Word:input->setText(choice.id);search(false);return;
    case Nothing:return;
    case View:show(Screen(View,cn("视频详情"),choice.id));return;
    case Profile:show(Screen(Profile,cn("UP 主空间"),choice.id));return;
    case Description:{
        SystemDialog *dialog=new SystemDialog(this);
        dialog->setTitle(choice.title);dialog->setBody(page.body);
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
    page.items.clear();page.pick=0;message.clear();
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
        else show(Screen(View,cn("视频详情"),id));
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
        words.clear();prefs->remove("queries");prefs->sync();suggest(input->text());
    }
    focus();
}
void Browser::playDetail(){
    int part=0;
    if(prefs->value("lastBV").toString()==page.id){
        int saved=prefs->value("part").toInt();
        if(saved>=0&&saved<page.parts.size())part=saved;
    }
    emit play(page.id,part);
}
void Browser::tab(int i){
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
    if(page.mode==View){
        if(i==0){playDetail();return;}
        if(i==1){if(!page.parts.isEmpty())open(Item(Parts,cn("选择分 P")));return;}
        if(i==2){if(!page.hero.extra.isEmpty())show(Screen(Profile,cn("UP 主空间"),page.hero.extra));return;}
        show(Screen(Related,cn("相关推荐"),page.id));return;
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
    const Mode modes[]={Hot,Zones,Ranking,Trends};
    const char *tabs[]={"热门视频","分区","全站榜单","热搜"};
    if(i==0){history.clear();show(Screen(Hot,cn(tabs[i])),false);}
    else if(page.mode!=modes[i])show(Screen(modes[i],cn(tabs[i])));
}
void Browser::choose(int action){
    if(!active||!w||clearing)return;
    if(action==Back){goBack();return;}
    if(action==Find){if(page.mode==Search)focus();else show(Screen(Search,cn("搜索")));return;}
    if(action==Resume){emit play("",0);return;}
    if(action==Upgrade){emit update();return;}
    if(action>=Tab0&&action<=Tab3){tab(action-Tab0);return;}
    if(action==Prev||action==Next){flip(action==Next?1:-1);return;}
    if(action==Home||(action==Style&&page.simple())){
        history.clear();show(Screen(Hot,cn("热门视频")),false);return;
    }
    if(action==Style){
        style=(style+1)%4;prefs->setValue("grid",style);prefs->sync();render();return;
    }
    if(action==Reload){
        if(failed)fetch(pending);
        else if(!page.route().isEmpty())fetch(page);
        else if(page.mode==Search)suggest(input->text());
        else render();
        return;
    }
    if(action==Banner){
        if(page.mode==View)playDetail();
        else if(page.mode==Profile&&!page.items.isEmpty())open(page.items.first());
        return;
    }
    if(action>=Cell&&action<Cell+grid.size){
        int index=shelf::first(page.pick,grid.size)+action-Cell;
        if(index>=page.items.size())return;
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
    else if(k=="u")choose(Upgrade);
    else if(k=="h")choose(Home);
    else if(k=="j"||code==KEYCODE_DOWN)move(1);
    else if(k=="k"||code==KEYCODE_UP)move(-1);
    else if(k=="b"||code==KEYCODE_LEFT)flip(-1);
    else if(k=="n"||code==KEYCODE_RIGHT)flip(1);
    else if(k=="r")choose(Reload);
    else if(k=="l"&&!page.simple())choose(Style);
    else if(k=="p"&&page.mode==View)tab(1);
    else if(k==" "||code==32){if(page.mode==View)tab(0);else choose(Resume);}
    else if(code==KEYCODE_RETURN||code==KEYCODE_KP_ENTER||k=="\r"||k=="\n"){
        if(!page.rowFocus)playDetail();
        else if(!page.items.isEmpty())open(page.items[page.pick]);
    }
}
