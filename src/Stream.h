#ifndef BILIBERRY_STREAM_H
#define BILIBERRY_STREAM_H
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>
#include <QElapsedTimer>

QNetworkRequest guest(const QUrl &url,const QString &bv);
QUrl allowedMedia(const QString &value);
class Transfer;
class Stream : public QObject {
    Q_OBJECT
public:
    Stream(QNetworkAccessManager *net,QObject *parent);
    QUrl open(const QString &id,const QList<QUrl> &sources,int length);
    void close();
    int requests,firstDataMs;
    qint64 received;
    int headSize()const{return prefix.size();}
    int averageRate()const{return elapsed.isValid()&&elapsed.elapsed()>0?
        int(received*1000/elapsed.elapsed()/1024):0;}
signals:
    void fault(QString reason);
    void headChanged();
private slots:
    void accept();
    void readHead();
    void cancelHead();
private:
    friend class Transfer;
    QTcpServer listener;
    QNetworkAccessManager *network;
    QString bv;
    QByteArray path;
    int total;
    QList<QUrl> urls;
    QList<Transfer*> clients;
    QElapsedTimer elapsed;
    QTimer headTimeout;
    QNetworkReply *head;
    QByteArray prefix;
    QNetworkReply *takeHead();
};

class Transfer : public QObject {
    Q_OBJECT
public:
    Transfer(Stream *parent,QTcpSocket *socket);
    void dispose();
private slots:
    void read();
    void pump();
    void expire();
    void closed();
private:
    Stream *server;
    QTcpSocket *client;
    QNetworkReply *reply;
    QTimer idle;
    QByteArray headers;
    bool partial,started,validated,done,reading;
    int lo,hi,offset,tries;
    QByteArray response()const;
    void fetch();
    void attach(QNetworkReply *r);
    void retry(const QString &why);
    void drop();
    void finish(const QByteArray &error=QByteArray());
};
#endif
