#include "Probe.h"
#include <bb/cascades/Application>
#include <bb/cascades/Page>
#include <bb/cascades/ImageView>
#include <bb/cascades/AbsoluteLayout>
#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/TextStyleDefinition>
#include <bb/cascades/TapHandler>
#include <bb/cascades/KeyListener>
#include <bb/device/DisplayInfo>
#include <bb/device/HardwareInfo>
#include <bb/platform/PlatformInfo>
#include <QDir>
#include <QTimer>
#include <QUrl>
using namespace bb::cascades;
static const unsigned BG=0xff12121a, ACCENT=0xffff89af, WHITE=0xfff9f7ff;
#if !MEDIA_TEST
static const unsigned PANEL=0xff222330, SOFT=0xffbabdd3, MINT=0xff79e3c1;
#endif

void Probe::place(Container *parent,Control *c,int x,int y,int w,int h) {
    AbsoluteLayoutProperties *p=new AbsoluteLayoutProperties;
    p->setPositionX(x*scale);
    p->setPositionY(y*scale);
    c->setLayoutProperties(p);
    c->setPreferredSize(w*scale,h*scale);
    c->setMaxWidth(w*scale);
    c->setMaxHeight(h*scale);
    parent->add(c);
}
Container *Probe::box(Container *parent,int x,int y,int w,int h,unsigned rgb) {
    Container *c=new Container;
    c->setLayout(new AbsoluteLayout);
    c->setBackground(Color::fromARGB(rgb));
    place(parent,c,x,y,w,h);
    return c;
}
Label *Probe::line(Container *parent,int x,int y,int w,int px,const QString& text,
                   unsigned rgb,bool bold,int align) {
    Label *l=new Label;
    l->setText(text);
    TextStyleDefinition *s=l->textStyle();
    s->setFontSize(FontSize::PointValue);
    s->setFontSizeValue(px*scale*72.f/453.f);
    s->setColor(Color::fromARGB(rgb));
    if(bold)s->setFontWeight(FontWeight::Bold);
    s->setTextAlign(align==1?TextAlign::Center:align==2?TextAlign::Right:TextAlign::Left);
    place(parent,l,x,y,w,px*17/10+10);
    return l;
}
Container *Probe::button(int x,int y,int w,const QString& text,const char *slot,bool primary) {
    Container *c=box(root,x,y,w,136,primary?ACCENT:0xff323348);
    line(c,0,31,w,48,text,primary?0xff35152a:WHITE,true,1);
    TapHandler *tap=new TapHandler;
    connect(tap,SIGNAL(tapped(bb::cascades::TapEvent*)),this,slot);
    c->addGestureHandler(tap);
    return c;
}
void Probe::header() {
    ImageView *logo=new ImageView;
    logo->setImageSource(QUrl("asset:///icon.png"));
    place(root,logo,64,29,92,92);
    line(root,182,36,560,62,"BiliBerry 10",WHITE,true);
    line(root,710,53,664,41,MEDIA_TEST?tr8("B   /   播放测试     0.1.0.2"):tr8("A   /   安装测试     0.1.0.1"),ACCENT,true,2);
    box(root,64,150,1312,3,0xff373749);
}
Probe::Probe(QObject *parent)
    :QObject(parent),root(new Container),pixels(bb::device::DisplayInfo().pixelSize()),
     scale(qMin(pixels.width(),pixels.height())/1440.f),
     prefs(QDir::homePath()+"/passport.ini",QSettings::IniFormat) {
    if(scale<=0)scale=1;
    pink=prefs.value("pink",true).toBool();
    previous=prefs.contains("pink")?(pink?tr8("樱花粉"):tr8("薄荷绿")):tr8("无记录");
    root->setLayout(new AbsoluteLayout);
    root->setBackground(Color::fromARGB(BG));
    root->setFocusPolicy(FocusPolicy::KeyAndTouch);
    KeyListener *keys=new KeyListener;
    connect(keys,SIGNAL(keyPressed(bb::cascades::KeyEvent*)),this,SLOT(press(bb::cascades::KeyEvent*)));
    root->addKeyListener(keys);
    header();
#if MEDIA_TEST
    mediaPage();
#else
    installPage();
#endif
    QTimer::singleShot(180,this,SLOT(focus()));
}
void Probe::focus(){root->requestFocus();}
#if !MEDIA_TEST
Probe::~Probe(){}
void Probe::installPage() {
    keyCount=touchCount=0;
    line(root,62,218,1320,92,tr8("原生应用已启动"),WHITE,true);
    line(root,64,376,1312,46,tr8("切换颜色后重启手机，再打开这里检查保存结果。"),SOFT);
    Container *info=box(root,64,514,1312,446,PANEL);
    QString name=bb::device::HardwareInfo().modelName();
    if(name.isEmpty())name="BlackBerry";
    line(info,46,33,1220,48,name+"    /    BB10 "+bb::platform::PlatformInfo().osVersion(),WHITE,true);
    line(info,46,132,1220,45,QString::number(pixels.width())+tr8(" × ")+QString::number(pixels.height())+tr8("    ·    ARMv7    ·    Cascades"),SOFT);
    box(info,46,233,1220,2,0xff3d3e50);
    line(info,46,300,539,48,tr8("上次保存    ")+previous,SOFT);
    marker=box(info,686,308,55,55,pink?ACCENT:MINT);
    storeLine=line(info,773,300,520,48,QString(),WHITE,true);
    input=line(root,63,1016,1314,48,tr8("按任意字母键，检查实体键盘输入"),SOFT);
    button(64,1162,1312,tr8("空格    /    点按切换颜色并保存"),SLOT(tap()),true);
    line(root,62,1340,1316,39,tr8("下一步    保留本应用，直接覆盖安装 B 包"),SOFT,false,1);
    save();
}
void Probe::save(){
    prefs.setValue("pink",pink);
    prefs.sync();
    marker->setBackground(Color::fromARGB(pink?ACCENT:MINT));
    storeLine->setText((pink?tr8("樱花粉"):tr8("薄荷绿"))+
                       (prefs.status()==QSettings::NoError?tr8("   已保存"):tr8("   写入失败")));
}
void Probe::count(const QString& k){
    input->setText(tr8("按键 %1 次     触屏 %2 次     最近输入    %3").arg(keyCount).arg(touchCount).arg(k));
}
void Probe::tap(){++touchCount;pink=!pink;save();count(tr8("点按"));focus();}
void Probe::press(KeyEvent *e){
    ++keyCount;
    QString k=e->unicode();
    if(k==" "||e->key()==32){pink=!pink;save();k=tr8("空格");}
    count(k.isEmpty()?QString::number(e->key()):k.left(4));
}
#endif

Q_DECL_EXPORT int main(int argc,char **argv){
    Application app(argc,argv);
    Probe probe(&app);
    Page *page=new Page;
    page->setContent(probe.root);
    app.setScene(page);
    return Application::exec();
}
