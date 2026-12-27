#include <QStringList>
#ifndef BILI_DOWNLOADS_H
#define BILI_DOWNLOADS_H
#include "Catalog.h"
#include <QFile>
#include <QSettings>
#include <QSet>
class Downloads:public QObject{
    Q_OBJECT
public:
    Downloads(QSettings *settings,QObject *parent);
    ~Downloads();
    void add(const Catalog &video);
    void hold(bool blocked);
signals:
    void play(QString path,QString bv,int part,int ms);
    void notify(QString message);
public slots:
    void show();
private slots:
    void selected();
    void confirmed();
    void pump();
    void source(QList<QUrl> urls,int bytes,int duration);
    void failed(QString reason);
    void drain();
    void finish();
    void expire();
private:
    QSettings *prefs;
    QNetworkAccessManager net;
    Catalog catalog;
    QNetworkReply *job;
    QTimer timer;
    QFile file;
    QVariantList rows;
    QVariantMap pending;
    QSet<QString> queue;
    int active,sheet,chosen,offset;
    QList<QUrl> backup;
    void retry();
    bool blocked,checked,dialog;
    QString location(bool sd)const;
    QString path(QVariantMap item)const;
    qint64 used()const;
    int limit()const;
    void save();
    void stop();
    void ask(QString title,QString text);
    void menu(QString title,QStringList items,int step);
};
#endif
