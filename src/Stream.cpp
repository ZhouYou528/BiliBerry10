#include "Stream.h"
#include "Wire.h"
#include "Playback.h"
#include <QNetworkProxy>
#include <QUuid>

QNetworkRequest guest(const QUrl &url,const QString &bv){
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent","BiliBerry/1.8.1");
    req.setRawHeader("Referer","https://www.bilibili.com/video/"+bv.toAscii()+"/");
    req.setRawHeader("Accept-Encoding","identity");
    return req;
}
QUrl allowedMedia(const QString &value){
    if(value.size()>4096||value.contains('\\')||value.contains('\r')||value.contains('\n'))return QUrl();
    QUrl u=QUrl::fromEncoded(value.toUtf8(),QUrl::StrictMode);
    if(!u.isValid()||u.authority()!=u.host()||!wire::cdn(u.host().toAscii().constData())||
       (u.scheme()!="https"&&u.scheme()!="http")||u.hasFragment()||
       !u.path().endsWith(".mp4"))return QUrl();
    u.setScheme("https");
    return u;
}
// The native player is a blocking HTTP client. It gets only an ephemeral
// loopback URL. Only the authenticated HTTPS connection sees the CDN query.
Stream::Stream(QNetworkAccessManager *net,QObject *parent):QObject(parent),requests(0),firstDataMs(-1),received(0),network(net),total(0),head(0){
    listener.setProxy(QNetworkProxy::NoProxy);
    listener.setMaxPendingConnections(4);
    connect(&listener,SIGNAL(newConnection()),this,SLOT(accept()));
    headTimeout.setSingleShot(true);
    connect(&headTimeout,SIGNAL(timeout()),this,SLOT(cancelHead()));
}
static QNetworkRequest mediaRequest(const QUrl &url,const QString &bv,int offset,int last){
    QNetworkRequest r=guest(url,bv);
    r.setRawHeader("Range","bytes="+QByteArray::number(offset)+"-"+QByteArray::number(last));
    r.setPriority(QNetworkRequest::HighPriority);
    return r;
}
static bool correctSpan(QNetworkReply *r,int first,int last,int total){
    QByteArray span="bytes "+QByteArray::number(first)+"-"+QByteArray::number(last)+"/"+QByteArray::number(total);
    return r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==206&&
           r->rawHeader("Content-Range").trimmed()==span&&
           (!r->hasRawHeader("Content-Length")||r->rawHeader("Content-Length").toLongLong()==last-first+1);
}
QUrl Stream::open(const QString &id,const QList<QUrl> &sources,int length){
    close();requests=0;
    if(sources.isEmpty()||length<=0||!listener.listen(QHostAddress::LocalHost,0))return QUrl();
    bv=id;urls=sources;total=length;
    path="/"+QUuid::createUuid().toString().mid(1,36).toAscii()+".mp4";
    // Start the one media connection while BB10 opens its native output.
    // Retain a bounded prefix for repeated probes, then hand off the same
    // live reply to a sequential reader without a second CDN round trip.
    elapsed.start();firstDataMs=-1;received=0;
    head=network->get(mediaRequest(urls.first(),bv,0,total-1));
    head->setReadBufferSize(128*1024);
    connect(head,SIGNAL(readyRead()),this,SLOT(readHead()));
    connect(head,SIGNAL(finished()),this,SLOT(readHead()));
    headTimeout.start(4500);
    return QUrl("http://127.0.0.1:"+QString::number(listener.serverPort())+QString::fromLatin1(path));
}
void Stream::close(){
    listener.close();
    while(!clients.isEmpty())clients.last()->dispose();
    cancelHead();prefix=QByteArray();
    urls.clear();path.clear();requests=0;
}
QNetworkReply *Stream::takeHead(){
    QNetworkReply *r=head;
    r->disconnect(this);head=0;
    headTimeout.stop();return r;
}
void Stream::cancelHead(){
    if(!head)return;
    QNetworkReply *r=takeHead();
    if(!r->isFinished())r->abort();
    r->deleteLater();
    emit headChanged();
}
void Stream::readHead(){
    if(!head||sender()!=head)return;
    if(prefix.isEmpty()){
        if(head->bytesAvailable()<8&&!head->isFinished())return;
        if(!correctSpan(head,0,total-1,total)||head->peek(8).mid(4,4)!="ftyp"){
            cancelHead();return;
        }
        firstDataMs=int(elapsed.elapsed());
    }
    int room=qMin(int(playback::HeaderBytes),total)-prefix.size();
    if(room<=0)return;
    QByteArray block=head->read(room);
    prefix.append(block);received+=block.size();
    if(prefix.size()==total||(head->isFinished()&&!head->bytesAvailable())){cancelHead();return;}
    if(!block.isEmpty()){
        headTimeout.start(4500);
        emit headChanged();
    }
}
void Stream::accept(){
    while(listener.hasPendingConnections()){
        QTcpSocket *s=listener.nextPendingConnection();
        if(s->peerAddress()!=QHostAddress(QHostAddress::LocalHost)||clients.size()>=4){
            s->abort();s->deleteLater();continue;
        }
        clients.append(new Transfer(this,s));
    }
}
Transfer::Transfer(Stream *parent,QTcpSocket *socket):QObject(parent),server(parent),client(socket),
    reply(0),partial(false),started(false),validated(false),done(false),reading(false),lo(0),hi(parent->total-1),offset(0),tries(0){
    client->setParent(this);
    client->setReadBufferSize(8193);
    connect(client,SIGNAL(readyRead()),this,SLOT(read()));
    connect(client,SIGNAL(disconnected()),this,SLOT(closed()));
    connect(client,SIGNAL(bytesWritten(qint64)),this,SLOT(pump()));
    idle.setSingleShot(true);
    connect(&idle,SIGNAL(timeout()),this,SLOT(expire()));
    idle.start(5000);
    QTimer::singleShot(0,this,SLOT(read()));
}
void Transfer::drop(){
    if(!reply)return;
    reply->disconnect(this);
    if(!reply->isFinished())reply->abort();
    reply->deleteLater();reply=0;
}
void Transfer::dispose(){
    done=true;idle.stop();drop();
    server->clients.removeOne(this);
    server->disconnect(this);
    client->disconnect(this);
    client->abort();deleteLater();
}
void Transfer::closed(){dispose();}
void Transfer::finish(const QByteArray &error){
    done=true;drop();
    if(!error.isEmpty()&&!started){
        QByteArray fields;
        if(error.startsWith("416"))fields="Content-Range: bytes */"+QByteArray::number(server->total)+"\r\n";
        client->write("HTTP/1.1 "+error+"\r\n"+fields+"Content-Length: 0\r\nConnection: close\r\n\r\n");
    }
    idle.start(20000);
    client->disconnectFromHost();
}
QByteArray Transfer::response()const{
    QByteArray span=QByteArray::number(lo)+"-"+QByteArray::number(hi)+"/"+QByteArray::number(server->total);
    QByteArray s=partial?"HTTP/1.1 206 Partial Content\r\nContent-Range: bytes "+span+"\r\n":
                         QByteArray("HTTP/1.1 200 OK\r\n");
    return s+"Content-Type: video/mp4\r\nAccept-Ranges: bytes\r\nContent-Length: "+
           QByteArray::number(hi-lo+1)+"\r\nConnection: close\r\n\r\n";
}
void Transfer::read(){
    if(done||reading)return;
    headers+=client->readAll();
    if(headers.size()>8192||headers.contains('\0')){finish("400 Bad Request");return;}
    int end=headers.indexOf("\r\n\r\n");
    if(end<0)return;
    QList<QByteArray> lines=headers.left(end).split('\n');
    QList<QByteArray> first=lines.takeFirst().simplified().split(' ');
    if(first.size()!=3||first[1]!=server->path||(first[0]!="GET"&&first[0]!="HEAD")){
        finish("404 Not Found");return;
    }
    for(int i=0;i<lines.size();++i){
        int colon=lines[i].indexOf(':');
        if(colon<0||lines[i].left(colon).trimmed().toLower()!="range")continue;
        if(partial||!wire::range(lines[i].mid(colon+1).trimmed().toLower().constData(),server->total,lo,hi)){
            finish("416 Range Not Satisfiable");return;
        }
        partial=true;
    }
    if(first[0]=="HEAD"){client->write(response());finish();return;}
    ++server->requests;
    offset=lo;reading=true;
    connect(server,SIGNAL(headChanged()),this,SLOT(pump()));
    idle.start(12000);
    pump();
}
void Transfer::fetch(){
    validated=false;
    attach(server->network->get(mediaRequest(server->urls[tries%server->urls.size()],server->bv,offset,hi)));
}
void Transfer::attach(QNetworkReply *r){
    reply=r;
    reply->setReadBufferSize(256*1024);
    connect(reply,SIGNAL(readyRead()),this,SLOT(pump()));
    connect(reply,SIGNAL(finished()),this,SLOT(pump()));
    idle.start(12000);
}
void Transfer::retry(const QString &why){
    drop();
    if(++tries<=2&&offset<=hi){fetch();return;}
    emit server->fault(why);
    finish("502 Bad Gateway");
}
void Transfer::expire(){
    if(done)dispose();
    else if(client->bytesToWrite()>=128*1024)idle.start(12000);
    else if(!reply)dispose();
    else retry(QString::fromUtf8("CDN 超时"));
}
void Transfer::pump(){
    if(done||!reading)return;
    while(!reply){
        if(client->bytesToWrite()>=128*1024)return;
        playback::Source source=playback::sourceFor(offset,server->prefix.size(),server->head!=0);
        if(source==playback::WaitForHead)return;
        if(source==playback::NewRange){fetch();return;}
        if(!started){client->write(response());started=true;}
        if(source==playback::ContinueStream){
            validated=true;
            attach(server->takeHead());
            break;
        }
        int n=qMin(32768,qMin(server->prefix.size()-offset,hi-offset+1));
        if(client->write(server->prefix.constData()+offset,n)!=n){dispose();return;}
        offset+=n;idle.start(12000);
        if(offset>hi){finish();return;}
    }
    if(!validated){
        int code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(!code&&!reply->isFinished())return;
        if(!correctSpan(reply,offset,hi,server->total)){
            retry(QString("CDN %1 / %2").arg(code).arg(int(reply->error())));return;
        }
        if(!offset&&reply->bytesAvailable()<8&&!reply->isFinished()&&hi>=7)return;
        if(!offset&&hi>=7&&reply->peek(8).mid(4,4)!="ftyp"){
            retry(QString::fromUtf8("MP4 文件头异常"));return;
        }
        if(server->firstDataMs<0&&reply->bytesAvailable()>0)server->firstDataMs=int(server->elapsed.elapsed());
        validated=true;
        if(!started){client->write(response());started=true;}
    }
    while(reply->bytesAvailable()>0&&client->bytesToWrite()<128*1024&&offset<=hi){
        QByteArray chunk=reply->read(qMin(32768,hi-offset+1));
        if(chunk.isEmpty())break;
        server->received+=chunk.size();
        if(client->write(chunk)!=chunk.size()){dispose();return;}
        offset+=chunk.size();
        idle.start(12000);
    }
    if(offset>hi)finish();
    else if(reply->isFinished()&&!reply->bytesAvailable())retry(QString::fromUtf8("CDN 读取中断"));
}
