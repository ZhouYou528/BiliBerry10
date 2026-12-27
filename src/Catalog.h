#ifndef BILIBERRY_CATALOG_H
#define BILIBERRY_CATALOG_H
#include "Stream.h"
#include "Wire.h"
#include <QMap>
#include <QSize>
struct VideoPart {
    QString name,cid;
    QSize dimensions;
    int duration;
};
class Catalog : public QObject {
    Q_OBJECT
public:
    explicit Catalog(QNetworkAccessManager *manager,QObject *parent);
    QString bv,title,owner;
    QList<VideoPart> pages;
    int part;
    void load(const QString &id,int index);
    void cancel();
    void sync(int ms);
    QMap<int,QString> cues;
    QString dmInfo;
signals:
    void details();
    void ready(QList<QUrl> urls,int bytes,int duration);
    void failed(QString text);
private slots:
    void limit();
    void complete();
    void timeout();
private:
    QNetworkAccessManager *network;
    QNetworkReply *reply;
    QTimer timer;
    enum Step { View, Play, Danmaku };
    Step step;
    int segment,loaded,prior,limitBytes;
    void stop();
    void request(Step action,const QString &path);
    void error(QString reason);
    void playUrl();
    void parseView(const QVariantMap &data);
    void parsePlay(const QVariantMap &data);
    void parseDm(const QByteArray &bytes);
};
#endif
