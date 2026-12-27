#ifndef BILIBERRY_UPDATER_H
#define BILIBERRY_UPDATER_H
#include "UpdateInfo.h"
#include "GitHub.h"
#include <QThread>
#include <QAtomicInt>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslError>
#include <QTimer>
#include <bb/system/InvokeManager>

class UpdateFetch : public QThread, public ota::Transfer {
    Q_OBJECT
public:
    explicit UpdateFetch(QObject *parent):QThread(parent),stopFlag(0),last(-1){}
    QByteArray body,url,ca;
    QAtomicInt stopFlag;
    int maximum,last;
    CURLcode result;
signals:
    void progressChanged(int percent);
private:
    void run();
    void append(const char *data,int count);
    bool cancelled();
};

class Updater : public QObject {
    Q_OBJECT
public:
    Updater();
    ~Updater();
    void check(bool testing,bool silent=false);
    static bool initNetwork();
    static void cleanupNetwork();
signals:
    void status(QString message);
    void installing();
    void audit(int step,int code);
private slots:
    void tlsErrors(const QList<QSslError> &errors);
    void read();
    void complete();
    void timeout();
    void respond();
    void invoked();
    void nativeDone();
    void nativeProgress(int percent);
private:
    enum Step { Idle, Check, Ask, Download, Handoff, Info };
    Step step;
    QNetworkAccessManager net;
    QNetworkReply *reply;
    UpdateFetch *job;
    QTimer timer;
    bb::system::InvokeManager invoker;
    ota::Info update;
    QByteArray bytes;
    QString fileName,tlsProblem,path,nativeReason;
    bool shared,beta,quiet;
    void request(Step stage,const QString &path);
    void qtRequest();
    void process();
    void release();
    void show(const QString &text,bool ask=false);
    void install();
    void unavailable();
    bool verified(const QByteArray &file)const;
    bool store(const QString &directory);
};
#endif
