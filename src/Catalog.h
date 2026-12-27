#ifndef BILIBERRY_CATALOG_H
#define BILIBERRY_CATALOG_H
#include "Stream.h"
#include "Wire.h"
#include <QMap>
#include <QSize>
#include <QElapsedTimer>
struct Note {
    QString text;
    unsigned mode,color;
};
struct VideoPart {
    QString name,cid;
    QSize dimensions;
    int duration;
};
class Catalog : public QObject {
    Q_OBJECT
public:
    explicit Catalog(QNetworkAccessManager *manager,QObject *parent);
    QString bv,title,owner,requestedCid;
    QVariantMap viewData;
    QList<VideoPart> pages;
    int part;
    void load(const QString &id,int index);
    void cancel();
    void invalidateSource();
    void sync(int ms);
    QMap<int,Note> cues;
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
    QElapsedTimer sourceAge;
    QList<QUrl> cachedUrls;
    QString cachedCid;
    int cachedBytes,cachedDuration;
    void stop();
    void request(Step action,const QString &path);
    void error(QString reason);
    void playUrl();
    void parseView(const QVariantMap &data);
    void parsePlay(const QVariantMap &data);
    void parseDm(const QByteArray &bytes);
};
#endif
