#ifndef BILI_DIAGNOSTICS_H
#define BILI_DIAGNOSTICS_H
#include <QSettings>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QStringList>
class Diagnostics : public QObject{
    Q_OBJECT
public:
    enum Event { Launch,SelfTest,Network,Online,Offline,FirstClock,Buffer,Failure,EngineError,Manifest,Package,Stop };
    Diagnostics(QSettings *p,QObject *owner);
    void log(Event id,int a=0,int b=0);
    bool testFeed()const;
signals:
    void check();
public slots:
    void show();
    void otaEvent(int code,int value);
private slots:
    void chosen();
    void entered();
    void received();
    void timeout();
    void clearLog();
private:
    QSettings *prefs;
    QStringList lines;
    QNetworkAccessManager net;
    QNetworkReply *job;
    QTimer timer;
    bool shown;
    void report(QString text);
};
#endif
