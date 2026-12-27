#include "Downloads.h"
#include "OfflinePolicy.h"
#include <QDir>
#include <QFileInfo>
#include <QUuid>
#include <QRegExp>
#include <sys/statvfs.h>
#include <bb/system/SystemListDialog>
#include <bb/system/SystemDialog>
#include <bb/system/SystemUiButton>
using namespace bb::system;
static QString cn(const char *s){return QString::fromUtf8(s);}
static QString key(QVariantMap m){return m.value("bv").toString()+"-"+m.value("cid").toString();}
static bool permitted(const Catalog &c){
    return c.viewData.value("rights").toMap().value("download").toInt()==1&&c.part>=0&&c.part<c.pages.size();
}
static qint64 space(QString dir){
    struct statvfs v;
    if(dir.isEmpty()||::statvfs(QFile::encodeName(dir).constData(),&v))return -1;
    return qint64(v.f_bavail)*(v.f_frsize?v.f_frsize:v.f_bsize);
}
static QString mb(qint64 n){return n<0?cn("未知"):QString::number(n/1048576.0,'f',1)+" MiB";}
Downloads::Downloads(QSettings *s,QObject *p):QObject(p),prefs(s),catalog(&net,this),job(0),
    active(-1),sheet(0),chosen(-1),offset(0),blocked(false),checked(false),dialog(false){
    rows=s->value("offline/list").toList();
    timer.setSingleShot(true);
    connect(&timer,SIGNAL(timeout()),this,SLOT(expire()));
    connect(&catalog,SIGNAL(ready(QList<QUrl>,int,int)),this,SLOT(source(QList<QUrl>,int,int)));
    connect(&catalog,SIGNAL(failed(QString)),this,SLOT(failed(QString)));
}
Downloads::~Downloads(){stop();}
QString Downloads::location(bool sd)const{
    QDir base(sd?"/accounts/1000/removable/sdcard":QDir::homePath());
    if(!base.exists())return "";
    QString leaf=sd?"BiliBerry10":"offline";
    QFileInfo d(base.filePath(leaf));
    if(d.isSymLink()||(!d.exists()&&!base.mkdir(leaf)))return "";
    return QDir(base.filePath(leaf)).canonicalPath();
}
QString Downloads::path(QVariantMap item)const{
    QString dir=location(item.value("sd").toBool()),id=key(item);
    if(dir.isEmpty()||!QRegExp("BV[a-zA-Z0-9]{10}-[1-9][0-9]{0,18}").exactMatch(id))return "";
    QString token=item.value("token").toString();
    if(!token.isEmpty()&&!QRegExp("[0-9a-fA-F-]{36}").exactMatch(token))return "";
    QString f=dir+"/"+id+(token.isEmpty()?QString():"-"+token)+".mp4";
    if(QFileInfo(f).isSymLink()||QFileInfo(f+".part").isSymLink())return "";
    return f;
}
int Downloads::limit()const{return qBound(0,prefs->value("offline/quota",1024).toInt(),2048);}
qint64 Downloads::used()const{
    qint64 n=0;
    for(int i=0;i<rows.size();++i){
        QVariantMap m=rows[i].toMap();QString f=path(m);
        if(!f.isEmpty())n+=QFileInfo(f).size()+QFileInfo(f+".part").size();
    }
    return n;
}
void Downloads::save(){prefs->setValue("offline/list",rows);prefs->sync();}
void Downloads::menu(QString title,QStringList items,int step){
    dialog=true;sheet=step;
    SystemListDialog *d=new SystemListDialog(this);d->setTitle(title);
    for(int i=0;i<items.size();++i)d->appendItem(items[i]);
    d->confirmButton()->setLabel(cn("选择"));d->cancelButton()->setLabel(cn("关闭"));
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(selected()));d->show();
}
void Downloads::ask(QString title,QString text){
    dialog=true;
    SystemDialog *d=new SystemDialog(this);d->setTitle(title);d->setBody(text);
    d->confirmButton()->setLabel(cn("确认"));d->cancelButton()->setLabel(cn("取消"));
    connect(d,SIGNAL(finished(bb::system::SystemUiResult::Type)),this,SLOT(confirmed()));d->show();
}
void Downloads::add(const Catalog &v){
    if(dialog)return;
    if(!permitted(v)){emit notify(cn("该分 P 未开放下载"));return;}
    pending.clear();pending["token"]=QUuid::createUuid().toString().mid(1,36);
    pending["bv"]=v.bv;pending["part"]=v.part;pending["cid"]=v.pages[v.part].cid;
    pending["title"]=v.title+QString(" P%1").arg(v.part+1);
    for(int i=0;i<rows.size();++i)if(key(rows[i].toMap())==key(pending)){emit notify(cn("已在离线列表"));return;}
    if(rows.size()>=100){emit notify(cn("队列已满"));return;}
    bool sd=prefs->value("offline/card",true).toBool()&&space(location(true))>0;
    pending["sd"]=sd;sheet=3;
    ask(cn(sd?"下载到存储卡？":"下载到机身？"),pending.value("title").toString()+cn("\n返回列表后开始下载。"));
}
void Downloads::show(){
    if(dialog)return;
    bool sd=prefs->value("offline/card",true).toBool()&&space(location(true))>0;
    QStringList lines;
    lines<<cn("新任务存储 · ")+cn(sd?"卡":"机身")+cn(" 可用 ")+mb(space(location(sd)))
         <<cn("已用 ")+mb(used())+" / "+(limit()?QString::number(limit())+" MiB":cn("不限"))+cn(" · 改上限")<<cn("刷新");
    for(int i=0;i<rows.size();++i){
        QVariantMap m=rows[i].toMap();QString f=path(m);
        int percent=int(100LL*QFileInfo(f+".part").size()/qMax(1,m.value("bytes").toInt()));
        QString status=f.isEmpty()?cn("存储不可用"):m.value("done").toBool()?cn("播放"):
            (queue.contains(key(m))?(i==active?cn("下载中"):cn("排队")):m.value("error",cn("暂停")).toString())+QString(" %1%").arg(percent);
        lines<<status+cn(m.value("sd").toBool()?" · 卡 · ":" · 机身 · ")+m.value("title").toString();
    }
    menu(cn("离线视频"),lines,0);
}
void Downloads::selected(){
    SystemListDialog *d=static_cast<SystemListDialog*>(sender());d->deleteLater();dialog=false;
    int i=d->selectedIndices().value(0,-1);
    if(d->result()!=SystemUiResult::ConfirmButtonSelection||i<0)return;
    if(sheet==0){
        if(i==0){menu(cn("新任务位置"),QStringList()<<cn("机身")<<cn("优先存储卡"),4);return;}
        if(i==1){menu(cn("离线上限"),QStringList()<<"256 MiB"<<"512 MiB"<<"1 GiB"<<"2 GiB"<<cn("不限"),5);return;}
        if(i==2){show();return;}
        chosen=i-3;if(chosen>=rows.size())return;
        pending=rows[chosen].toMap();
        menu(pending.value("title").toString(),QStringList()<<cn(pending.value("done").toBool()?"播放":queue.contains(key(pending))?"暂停":"继续")<<cn("删除"),1);
    }else if(sheet==4||sheet==5){
        const int values[]={256,512,1024,2048,0};
        if(sheet==4)prefs->setValue("offline/card",i==1);
        else if(i<5)prefs->setValue("offline/quota",values[i]);
        show();
    }else if(sheet==1){
        QVariantMap m=rows[chosen].toMap();QString f=path(m);
        if(i==1){sheet=2;ask(cn("删除离线文件和任务？"),m.value("title").toString());return;}
        if(m.value("done").toBool()){
            QFile file(f);
            if(f.isEmpty()||!file.open(QIODevice::ReadOnly)||file.size()!=m.value("bytes").toInt()||file.peek(12).mid(4,4)!="ftyp"){emit notify(cn("文件缺失或损坏"));return;}
            emit play(f,m.value("bv").toString(),m.value("part").toInt(),m.value("duration").toInt());return;
        }
        if(queue.remove(key(m))){if(active==chosen)stop();}
        else queue.insert(key(m));
        pump();show();
    }
}
void Downloads::confirmed(){
    SystemDialog *d=static_cast<SystemDialog*>(sender());d->deleteLater();dialog=false;
    if(d->result()!=SystemUiResult::ConfirmButtonSelection)return;
    if(sheet==3){rows<<pending;queue.insert(key(pending));save();pump();emit notify(cn("已加入离线队列"));return;}
    if(sheet!=2)return;
    QString f=path(pending);
    if(f.isEmpty()){emit notify(cn("请检查存储卡"));return;}
    queue.remove(key(pending));if(active==chosen)stop();
    QVariantMap m=rows[chosen].toMap();
    QString name=f+(m.value("done").toBool()?"":".part");
    if(QFile::exists(name)&&!QFile::remove(name)){emit notify(cn("删除失败"));pump();return;}
    if(active>chosen)--active;
    rows.removeAt(chosen);save();pump();show();
}
void Downloads::hold(bool yes){blocked=yes;if(yes)stop();else pump();}
void Downloads::stop(){
    timer.stop();catalog.cancel();file.close();backup.clear();active=-1;
    if(job){job->disconnect(this);job->abort();job->deleteLater();job=0;}
}
void Downloads::pump(){
    if(blocked||active>=0)return;
    for(int i=0;i<rows.size();++i){
        QVariantMap m=rows[i].toMap();
        if(!queue.contains(key(m)))continue;
        active=i;catalog.bv.clear();catalog.requestedCid=m.value("cid").toString();
        catalog.load(m.value("bv").toString(),m.value("part").toInt());return;
    }
}
void Downloads::failed(QString why){
    if(active<0)return;
    QVariantMap m=rows[active].toMap();queue.remove(key(m));m["error"]=why;
    rows[active]=m;stop();save();QTimer::singleShot(0,this,SLOT(pump()));
}
void Downloads::source(QList<QUrl> urls,int bytes,int ms){
    if(active<0)return;
    QVariantMap m=rows[active].toMap();QString f=path(m);
    if(!permitted(catalog)||catalog.pages[catalog.part].cid!=m.value("cid").toString()){failed(cn("下载权限或分 P 已变化"));return;}
    if(f.isEmpty()){failed(cn("检查存储或同名文件"));return;}
    if(QFile::exists(f)){
        // Recover a completed rename if the process exited before the index was saved.
        QFile prior(f);
        if(!m.value("token").toString().isEmpty()&&m.value("bytes").toInt()==bytes&&
            prior.open(QIODevice::ReadOnly)&&prior.size()==bytes&&prior.peek(12).mid(4,4)=="ftyp"){
            m["done"]=true;rows[active]=m;queue.remove(key(m));stop();save();QTimer::singleShot(0,this,SLOT(pump()));
        }else failed(cn("同名文件，未覆盖"));
        return;
    }
    file.setFileName(f+".part");
    if(!file.open(QIODevice::ReadWrite)){failed(cn("无法写入"));return;}
    offset=int(file.size());
    if(file.size()>=bytes||offset<0||m.value("bytes").toInt()!=bytes||m.value("etag").toByteArray().isEmpty()){
        if(!file.resize(0)){failed(cn("文件异常"));return;}else offset=0;
    }
    if(!offline::space(used(),qint64(limit())*1048576,space(QFileInfo(f).absolutePath()),bytes-offset)){failed(cn("空间或额度不足"));return;}
    if(!file.seek(offset)){failed(cn("定位失败"));return;}
    m["part"]=catalog.part;m["bytes"]=bytes;m["duration"]=ms;m.remove("error");rows[active]=m;save();
    backup=urls;QNetworkRequest r=guest(backup.takeFirst(),catalog.bv);
    r.setRawHeader("Range","bytes="+QByteArray::number(offset)+"-");
    if(offset)r.setRawHeader("If-Range",m.value("etag").toByteArray());
    checked=false;job=net.get(r);job->setReadBufferSize(131072);
    connect(job,SIGNAL(readyRead()),this,SLOT(drain()));connect(job,SIGNAL(finished()),this,SLOT(finish()));timer.start(20000);
}
void Downloads::retry(){
    if(!job||active<0)return;
    if(backup.isEmpty()){failed(cn("网络中断，可手动继续"));return;}
    timer.stop();job->disconnect(this);job->abort();job->deleteLater();job=0;
    file.close();
    QVariantMap m=rows[active].toMap();
    source(backup,m.value("bytes").toInt(),m.value("duration").toInt());
}
void Downloads::expire(){retry();}
void Downloads::drain(){
    if(!job||active<0)return;
    QVariantMap m=rows[active].toMap();int total=m.value("bytes").toInt();
    if(!checked){
        int status=job->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status!=200&&status!=206){retry();return;}
        QByteArray tag=job->rawHeader("ETag");
        if(!tag.startsWith('"')||!tag.endsWith('"')||tag.size()>150)tag.clear();
        if(status==200&&offset){
            if(job->hasRawHeader("Content-Length")&&job->rawHeader("Content-Length").toLongLong()!=total){failed(cn("文件大小已变化"));return;}
            if(!file.resize(0)||!file.seek(0)){failed(cn("写入失败"));return;}offset=0;
        }
        QByteArray span="bytes "+QByteArray::number(offset)+"-"+QByteArray::number(total-1)+"/"+QByteArray::number(total);
        if(!offline::response(status,offset,total,job->rawHeader("Content-Range").trimmed()==span)||
            (offset&&tag!=m.value("etag").toByteArray())){
            m.remove("etag");rows[active]=m;failed(cn("源已变化，请继续重下"));return;
        }
        m["etag"]=tag;rows[active]=m;save();checked=true;
    }
    QByteArray data=job->readAll();
    if(file.pos()+data.size()>total||file.write(data)!=data.size()){failed(cn("长度或写入异常"));return;}
    timer.start(20000);
}
void Downloads::finish(){
    if(!job)return;
    if(job->error()!=QNetworkReply::NoError){retry();return;}
    drain();if(!job)return;
    QVariantMap m=rows[active].toMap();
    bool ok=file.flush()&&file.size()==m.value("bytes").toInt()&&file.seek(0);
    QByteArray head=file.read(12);
    file.close();
    if(!ok||!offline::format(head.constData(),head.size())||!file.rename(path(m))){failed(cn("文件校验失败"));return;}
    m["done"]=true;queue.remove(key(m));rows[active]=m;stop();save();pump();
}
