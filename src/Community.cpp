#include "Community.h"
#include "Actions.h"
#include <bb/data/JsonDataAccess>
#include <bb/system/SystemDialog>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemUiButton>
#include <bb/system/SystemPrompt>
#include <bb/system/SystemUiInputField>
using namespace bb::system;
using namespace action;
static QString trc(const char *s){return QString::fromUtf8(s);}
static bool number(QString s){return QRegExp("[1-9][0-9]{0,18}").exactMatch(s);}
enum { State, Relation, Lists, Watch, Visitor, Submit };
Community::Community(Account *user):QObject(user),a(user),phase(0),kind(-1),cap(0),type(1),batch(1),sent(false),job(0){
    timer.setSingleShot(true);connect(&timer,SIGNAL(timeout()),this,SLOT(timed()));
}
void Community::done(QString text){
    if(!text.isEmpty()){
        SystemDialog *d=new SystemDialog(a);
        d->setTitle(trc("社区互动"));d->setBody(text);
        d->confirmButton()->setLabel(trc("知道了"));d->cancelButton()->setLabel(QString());
        connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),d,SLOT(deleteLater()));d->show();
    }
    deleteLater();
}
bool Community::start(QString id){
    if(!a->logged()){done(trc("请先在「我的」中登录"));return false;}
    if(!number(id)){done(trc("目标无效"));return false;}
    if(a->findChildren<Community*>().size()>1){done(trc("请等待上一次操作完成"));return false;}
    owner=a->mid;target=id;return true;
}
void Community::video(QString id,int limit){if(start(id)){cap=limit;read(State);}}
void Community::user(QString id){
    if(!start(id))return;
    if(owner==id){done(trc("这是你自己"));return;}
    read(Relation);
}
void Community::reply(QString id,int category,QString r,QString p,QString text){
    if(!start(id))return;
    if((category!=1&&category!=11&&category!=12&&category!=17)||
       ((!r.isEmpty()||!p.isEmpty())&&(!number(r)||!number(p)))){done(trc("评论目标无效"));return;}
    if(a->youth()){done(trc("青少年模式无法发言"));return;}
    type=category;root=r;parent=p;kind=Reply;
    SystemPrompt *d=new SystemPrompt(this);d->setTitle(trc(r.isEmpty()?"发表评论":"回复评论"));
    d->setBody(text.left(280));d->inputField()->setMaximumLength(200);
    d->confirmButton()->setLabel(trc("预览"));d->cancelButton()->setLabel(trc("取消"));
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(written()));d->show();
}
void Community::written(){
    SystemPrompt *d=static_cast<SystemPrompt*>(sender());
    if(d->result()!=SystemUiResult::ConfirmButtonSelection){done("");return;}
    msg=d->inputFieldTextEntry().trimmed();
    if(msg.isEmpty()||msg.size()>200){done(trc("请输入 1 至 200 字"));return;}
    summary=trc("公开发表")+"\n"+msg;ask();
}
void Community::wait(QNetworkReply *r){
    if(!r){done(trc("无法获取授权，请重新登录"));return;}
    job=r;job->setReadBufferSize(1048577);
    connect(job,SIGNAL(finished()),this,SLOT(received()));timer.start(14000);
}
void Community::timed(){if(job)job->abort();}
void Community::read(int step){
    if(!a->logged()||a->mid!=owner){done(trc("登录已变化"));return;}
    phase=step;
    QString path;
    if(step==State)path="web-interface/archive/relation?aid="+target;
    if(step==Relation)path="relation?fid="+target;
    if(step==Lists)path="v3/fav/folder/created/list?up_mid="+owner+"&type=2&rid="+target+"&ps=10&pn="+QString::number(batch);
    if(step==Watch)path="v2/history/toview";
    if(step==Visitor)path="frontend/finger/spi";
    QNetworkRequest req=guest(QUrl("https://api.bilibili.com/x/"+path),"");
    if(step!=Visitor&&!a->authorize(req)){done(trc("登录已失效"));return;}
    wait(a->api()->get(req));
}
void Community::add(int op,QString label,QString key){ops<<op;labels<<label;folders<<key;}
void Community::present(QString title){
    if(ops.isEmpty()){done(trc("暂无可用操作"));return;}
    SystemListDialog *d=new SystemListDialog(this);d->setTitle(title);
    for(int i=0;i<labels.size();++i)d->appendItem(labels[i]);
    d->confirmButton()->setLabel(trc("继续"));d->cancelButton()->setLabel(trc("取消"));
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(choose()));d->show();
}
void Community::received(){
    timer.stop();
    QNetworkReply *r=job;job=0;r->deleteLater();
    if(!a->logged()||owner!=a->mid){done(trc("登录已变化"));return;}
    bb::data::JsonDataAccess json;
    QVariantMap body=json.loadFromBuffer(r->readAll()).toMap();
    bool ok=false;int code=body.value("code").toInt(&ok);
    if(!accepted(r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),ok&&!json.hasError()&&!r->error(),code)){
        if(sent&&(!ok||!code||r->error()))done(trc("提交结果未知，未重试。请刷新核对状态后再操作。"));
        else done(ok?trc("操作未完成，API %1").arg(code):trc("未取得状态，请稍后再试"));
        return;
    }
    QVariantMap data=body.value("data").toMap();
    if(phase==Submit){done(trc("已提交，请刷新对应列表查看实际状态"));return;}
    if(phase==Visitor){
        QByteArray id=data.value("b_3").toString().toAscii();
        if(!a->setVisitor(id)){done(trc("无法取得访客标识，未投币"));return;}
        post();return;
    }
    ops.clear();labels.clear();folders.clear();
    if(phase==State){
        int n=data.value("coin").toInt(&ok);
        if(!ok||!data.contains("like")||!data.contains("favorite")){done(trc("互动状态不完整"));return;}
        bool liked=data.value("like").toBool(),saved=data.value("favorite").toBool();
        unsigned flags=allowed(n,cap,liked,saved);
        const char *titles[]={"点赞","取消点赞","投 1 枚硬币","投 1 枚硬币并点赞","一键三连（可消耗 2 枚硬币）","管理收藏夹"};
        for(int i=Like;i<=Folder;++i)if((flags&(1u<<i))&&(!a->youth()||!costs(i)))add(i,trc(titles[i]));
        if(flags&(1u<<Later))add(Later,trc("管理稍后再看"));
        present(trc(liked?"已赞":"未赞")+trc(" · 已投 %1 币").arg(n)+trc(saved?" · 已收藏":" · 未收藏"));
    }else if(phase==Relation){
        int attr=data.value("attribute").toInt(&ok);
        if(!ok||(attr!=0&&attr!=2&&attr!=6)){done(trc("当前关注状态不支持更改"));return;}
        add(attr?Unfollow:Follow,trc(attr?"取消关注":"关注 UP 主"));present("UID "+target);
    }else if(phase==Lists){
        QVariantList rows=data.value("list").toList();
        for(int i=0;i<rows.size();++i){
            QVariantMap f=rows[i].toMap();QString id=QString::number(f.value("id").toLongLong());
            int state=f.value("fav_state").toInt(&ok);
            if(number(id)&&ok&&(state==0||state==1))add(state?Remove:Add,trc(state?"移出 · ":"加入 · ")+f.value("title").toString(),id);
        }
        if(data.value("has_more").toBool()&&!rows.isEmpty()&&batch<100)add(Next,trc("更多收藏夹"));
        present(trc("选择收藏夹"));
    }else{
        if(!data.contains("list")){done(trc("稍后再看状态未知"));return;}
        QVariantList list=data.value("list").toList();bool exists=false;
        for(int i=0;i<list.size();++i)if(QString::number(list[i].toMap().value("aid").toLongLong())==target)exists=true;
        if(!exists&&data.value("count").toInt()>list.size()){done(trc("稍后再看列表不完整"));return;}
        add(exists?Unqueue:Queue,trc(exists?"移出稍后再看":"加入稍后再看"));present(trc("稍后再看"));
    }
}
void Community::choose(){
    SystemListDialog *d=static_cast<SystemListDialog*>(sender());
    int n=d->selectedIndices().value(0,-1);
    if(d->result()!=SystemUiResult::ConfirmButtonSelection||n<0||n>=ops.size()){done("");return;}
    kind=ops[n];folder=folders[n];summary=labels[n];
    if(kind==Next)++batch;
    if(kind==Folder||kind==Next)read(Lists);
    else if(kind==Later)read(Watch);
    else ask();
}
void Community::ask(){
    SystemDialog *d=new SystemDialog(this);d->setTitle(trc("确认操作 · ")+(kind==Follow||kind==Unfollow?"UID ":"ID ")+target);
    d->setBody(summary+(costs(kind)?trc("\n投币不可撤销。"):QString()));
    d->confirmButton()->setLabel(trc("确认"));d->cancelButton()->setLabel(trc("取消"));
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(confirmed()));d->show();
}
void Community::confirmed(){
    SystemDialog *d=static_cast<SystemDialog*>(sender());
    if(d->result()!=SystemUiResult::ConfirmButtonSelection){done("");return;}
    if(costs(kind))read(Visitor);else post();
}
void Community::post(){
    if(a->youth()&&(kind==Reply||costs(kind))){done(trc("青少年模式已限制此操作"));return;}
    if(sent||!a->logged()||a->mid!=owner){done(trc("授权已变化"));return;}
    QByteArray id=target.toAscii(),form="aid="+id;QString path;
    switch(kind){
    case Like:case Unlike:path="web-interface/archive/like";form+=kind==Like?"&like=1":"&like=2";break;
    case Triple:path="web-interface/archive/like/triple";break;
    case Coin:case Both:path="web-interface/coin/add";form+=kind==Coin?"&multiply=1&select_like=0":"&multiply=1&select_like=1";break;
    case Queue:case Unqueue:path=kind==Queue?"v2/history/toview/add":"v2/history/toview/del";break;
    case Follow:case Unfollow:path="relation/modify";form="fid="+id+(kind==Follow?"&act=1":"&act=2")+"&re_src=11";break;
    case Add:case Remove:path="v3/fav/resource/deal";
        form="rid="+id+"&type=2&add_media_ids="+(kind==Add?folder.toAscii():QByteArray())+"&del_media_ids="+(kind==Remove?folder.toAscii():QByteArray());break;
    case Reply:path="v2/reply/add";form="type="+QByteArray::number(type)+"&oid="+id+"&plat=1&message="+QUrl::toPercentEncoding(msg);
        if(!root.isEmpty())form+="&root="+root.toAscii()+"&parent="+parent.toAscii();
        break;
    default:done(trc("操作无效"));return;
    }
    sent=true;phase=Submit;wait(a->submit(path,form,target,costs(kind)));
}
