#include "Preferences.h"
#include "Account.h"
#include <QDateTime>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemPrompt>
#include <bb/system/SystemUiInputField>
#include <bb/system/SystemUiButton>
#include <bb/data/JsonDataAccess>
using namespace bb::system;
static int language;
static QString cn(const char *s){return Preferences::label(s);}
QString Preferences::label(const char *s){
    static const char *labels[][3]={
        {"设置","設定","Settings"},{"外观","外觀","Theme"},{"语言","語言","Language"},{"深色","深色","Dark"},{"浅色","淺色","Light"},
        {"登录后启动页","登入後啟動頁","After login"},{"首页标签","首頁標籤","Home tabs"},{"播放键位","播放鍵位","Playback keys"},
        {"播放栏","播放欄","Controls"},{"青少年模式","青少年模式","Youth mode"},{"休息提醒","休息提醒","Break reminders"},
        {"导入账号屏蔽词","匯入帳號封鎖詞","Import account filters"},{"关闭","關閉","Off"},{"开启","開啟","On"},
        {"搜索","搜尋","Search"},{"我的","我的","Me"},{"更多","更多","More"},{"首页","首頁","Home"},{"动态","動態","Feed"},
        {"‹   返回","‹   返回","‹ Back"},{"‹  返回","‹  返回","‹ Back"},{"热门","熱門","Hot"},{"分区","分區","Topics"},{"榜单","榜單","Charts"},{"热搜","熱搜","Trends"},
        {"收藏","收藏","Saved"},{"历史","歷史","History"},{"推荐","推薦","For you"},{"稍后","稍後","Later"},{"关注动态","關注動態","Feed"},
        {"热门视频","熱門影片","Popular"},{"个性化推荐","個人化推薦","For you"},{"我的收藏","我的收藏","Favorites"},{"稍后再看","稍後再看","Watch later"},
        {"观看历史","觀看記錄","History"},{"我的关注","我的關注","Following"},{"我的粉丝","我的粉絲","Followers"},{"我的动态","我的動態","Posts"},
        {"扫码登录","掃碼登入","QR login"},{"扫码并记住登录","掃碼並記住登入","Remember login"},{"离线视频","離線影片","Offline"},
        {"继续上次播放","繼續上次播放","Resume"},{"刷新","重新整理","Refresh"},{"输入 BV 号或视频链接","輸入 BV 號或影片連結","Enter BV or URL"},
        {"本地音画测试","本地影音測試","Playback test"},{"检查更新","檢查更新","Check updates"},{"清理封面缓存","清理封面快取","Clear covers"},
        {"清空本机观看历史","清空本機觀看記錄","Clear local history"},{"切换列表 / 双列 / 三列 / 紧凑","切換列表 / 雙列 / 三列 / 緊湊","Switch layout"},
        {"简介","簡介","Info"},{"评论","評論","Replies"},{"相关","相關","Related"},{"选集","選集","Parts"},{"播放","播放","Play"},{"暂停","暫停","Pause"},
        {"重播","重播","Replay"},{"重试","重試","Retry"},{"继续","繼續","Resume"},{"取消","取消","Cancel"},{"全屏","全螢幕","Full"},
        {"弹幕 开","彈幕 開","DM on"},{"弹幕 关","彈幕 關","DM off"},{"连播 开","連播 開","Auto"},{"连播 关","連播 關","Manual"},
        {"打开","開啟","Open"},{"确定","確定","OK"},{"保存","儲存","Save"},{"从头播放","從頭播放","Restart"},{"上一 P","上一 P","Previous part"},
        {"下一 P","下一 P","Next part"},{"选择分 P","選擇分 P","Select part"},{"降低音量","降低音量","Volume down"},{"提高音量","提高音量","Volume up"},
        {"弹幕样式与过滤","彈幕樣式與過濾","Danmaku settings"},{"弹幕时间线","彈幕時間軸","Danmaku timeline"},{"播放信息","播放資訊","Playback info"},
        {"加载字幕","載入字幕","Subtitles"},{"关闭字幕","關閉字幕","Hide subtitles"},{"视频合集","影片合集","Collection"},{"下载当前分 P","下載目前分 P","Download this part"},
        {"诊断与更新","診斷與更新","Diagnostics & OTA"}
    };
    if(language)for(unsigned i=0;i<sizeof(labels)/sizeof(labels[0]);++i)if(!strcmp(s,labels[i][0]))return QString::fromUtf8(labels[i][language]);
    return QString::fromUtf8(s);
}
Preferences::Preferences(QSettings *s,Account *a,QObject *parent):QObject(parent),account(a),prefs(s),page(0),index(0),visible(false),job(0){
    keys=s->value("keys",choices::defaults()).toString();
    if(keys.size()!=choices::defaults().size())keys=choices::defaults();
    language=qBound(0,s->value("language").toInt(),2);
    elapsed=qBound(0,s->value("elapsed").toInt(),3600000);
    connect(a,SIGNAL(changed()),this,SLOT(clearAccount()));
}
bool Preferences::youth()const{return prefs->value("youth").toBool();}
bool Preferences::resting()const{return youth()&&prefs->value("restUntil").toLongLong()>QDateTime::currentDateTimeUtc().toTime_t();}
bool Preferences::tick(bool playing){
    if(!playing)return false;
    if(resting())return true;
    elapsed+=500;
    if(elapsed%10000==0)prefs->setValue("elapsed",elapsed);
    int mins=youth()?20:prefs->value("break").toInt();
    if(!mins){elapsed=0;return false;}
    if(!choices::due(elapsed,mins))return false;
    if(youth())prefs->setValue("restUntil",qint64(QDateTime::currentDateTimeUtc().toTime_t())+300);
    elapsed=0;prefs->setValue("elapsed",0);prefs->sync();return true;
}
QString Preferences::physical(QString k)const{
    if(k.size()!=1||k[0]<'a'||k[0]>'z'||k=="m"||k=="x")return k;
    int n=keys.indexOf(k);return n<0?QString():choices::defaults().mid(n,1);
}
void Preferences::select(int id,QString title,QStringList items){
    visible=true;page=id;
    SystemListDialog *p=new SystemListDialog(this);p->setTitle(title);
    foreach(QString item,items)p->appendItem(item);
    p->confirmButton()->setLabel(cn("确定"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(picked()));p->show();
}
static QStringList homes(){
    return QStringList()<<cn("推荐")<<cn("动态")<<cn("热门")<<cn("收藏")<<cn("稍后")<<cn("历史");
}
static QStringList bars(){
    return QStringList()<<cn("−10 / +10")<<cn("音量 − / +")<<cn("上一 P / 下一 P");
}
void Preferences::show(){
    if(visible)return;
    QStringList rows;
    rows<<cn("外观")+" · "+cn(prefs->value("light").toBool()?"浅色":"深色")<<cn("语言")+" · 简 / 繁 / EN"
        <<cn("登录后启动页")+" · "+homes().value(prefs->value("start").toInt())
        <<cn("首页标签")+" · "+prefs->value("tabs","1234").toString()<<cn("播放键位")
        <<cn("播放栏")+" · "+bars().value(prefs->value("bar").toInt())<<cn("青少年模式")+" · "+cn(youth()?"开启":"关闭")
        <<cn("休息提醒")+" · "+QString::number(prefs->value("break").toInt())+" min"
        <<cn("导入账号屏蔽词")+QString(" · %1").arg(filters.size());
    select(0,cn("设置"),rows);
}
void Preferences::save(){
    language=qBound(0,prefs->value("language").toInt(),2);
    prefs->sync();emit changed();
}
void Preferences::input(int id,QString title,QString hint,QString initial,int max){
    page=id;visible=true;
    SystemPrompt *p=new SystemPrompt(this);p->setTitle(title);p->setBody(hint);
    p->inputField()->setDefaultText(initial);p->inputField()->setMaximumLength(max);
    p->confirmButton()->setLabel(cn("保存"));p->cancelButton()->setLabel(cn("取消"));
    connect(p,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(entered()));p->show();
}
void Preferences::picked(){
    SystemListDialog *p=static_cast<SystemListDialog*>(sender());p->deleteLater();visible=false;
    int n=p->selectedIndices().value(0,-1);
    if(n<0||p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    if(!page){
        switch(n){
        case 0:prefs->setValue("light",!prefs->value("light").toBool());break;
        case 1:select(1,cn("语言"),QStringList()<<cn("简体中文")<<cn("繁體中文")<<"English");return;
        case 2:select(2,cn("登录后启动页"),homes());return;
        case 3:input(3,cn("首页标签"),cn("按顺序输入 1 至 4 个数字。1 热门 2 分区 3 榜单 4 热搜 5 推荐 6 动态 7 收藏 8 稍后 9 历史。访客使用默认标签。"),prefs->value("tabs","1234").toString(),4);return;
        case 4:{
            const char *names[]={"全屏","连播","弹幕样式与过滤","弹幕时间线","视频合集","评论","选集","输入 BV 号或视频链接","检查更新","播放信息","选择分 P","上一 P","下一 P","−10","+10","弹幕","降低音量","提高音量","本地音画测试","重试","加载字幕"};
            QStringList rows;
            for(int i=0;i<keys.size();++i)rows<<keys.mid(i,1).toUpper()+" · "+cn(names[i]);
            select(4,cn("播放键位"),rows);return;
        }
        case 5:select(5,cn("播放栏"),bars());return;
        case 6:prefs->setValue("youth",!youth());elapsed=0;prefs->setValue("elapsed",0);break;
        case 7:select(7,cn("休息提醒"),QStringList()<<cn("关闭")<<"15 min"<<"30 min"<<"45 min"<<"60 min");return;
        case 8:{
            if(!job){
                QNetworkRequest req=guest(QUrl("https://api.bilibili.com/x/dm/filter/user"),"");
                if(!account->authorize(req)){emit info(cn("请先登录"));return;}
                job=account->api()->get(req);job->setReadBufferSize(131073);
                connect(job,SIGNAL(finished()),this,SLOT(imported()));
                QTimer *t=new QTimer(job);t->setSingleShot(true);connect(t,SIGNAL(timeout()),this,SLOT(timeout()));t->start(12000);
            }
            return;
        }}
    }else if(page==1)prefs->setValue("language",n);
    else if(page==2)prefs->setValue("start",n);
    else if(page==4){index=n;input(4,cn("播放键位"),cn("输入字母，冲突时交换。保留 M 和 X。"),keys.mid(n,1),1);return;}
    else if(page==5)prefs->setValue("bar",n);
    else if(page==7){prefs->setValue("break",n*15);elapsed=0;prefs->setValue("elapsed",0);}
    save();show();
}
void Preferences::entered(){
    SystemPrompt *p=static_cast<SystemPrompt*>(sender());p->deleteLater();visible=false;
    if(p->result()!=SystemUiResult::ConfirmButtonSelection)return;
    QString text=p->inputFieldTextEntry().toLower().trimmed();
    if(page==3)prefs->setValue("tabs",choices::tabs(text));
    if(page==4&&text.size()==1){keys=choices::assign(keys,index,text.at(0));prefs->setValue("keys",keys);}
    save();show();
}
void Preferences::clearAccount(){filters.clear();if(job)job->abort();}
void Preferences::timeout(){if(job&&sender()->parent()==job)job->abort();}
void Preferences::imported(){
    QNetworkReply *r=job;job=0;r->deleteLater();
    bb::data::JsonDataAccess json;
    QVariantMap body=json.loadFromBuffer(r->readAll()).toMap();
    QVariantMap data=body.value("data").toMap();
    if(!account->logged()||r->error()||json.hasError()||body.value("code",-1).toInt()!=0||!data.contains("rule")){
        emit info(cn("未能导入屏蔽词"));return;
    }
    filters.clear();
    foreach(QVariant v,data.value("rule").toList()){
        QVariantMap rule=v.toMap();QString word=rule.value("filter").toString().trimmed();
        if(rule.value("type",-1).toInt()==0&&!word.isEmpty()&&word.size()<=48&&!filters.contains(word))filters<<word;
        if(filters.size()>=64)break;
    }
    emit info(cn("已导入 %1 个屏蔽词").arg(filters.size()));emit changed();
}
