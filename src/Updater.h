#ifndef BILIBERRY_UPDATER_H
#define BILIBERRY_UPDATER_H
#include "UpdateInfo.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslError>
#include <QTimer>
#include <bb/system/InvokeManager>

class Updater : public QObject {
    Q_OBJECT
public:
    Updater();
    ~Updater();
    void check();
signals:
    void status(QString message);
    void installing();
private slots:
    void tlsErrors(const QList<QSslError> &errors);
    void read();
    void complete();
    void timeout();
    void respond();
    void invoked();
private:
    enum Step { Idle, Check, Ask, Download, Handoff, Info };
    Step step;
    QNetworkAccessManager net;
    QNetworkReply *reply;
    QTimer timer;
    bb::system::InvokeManager invoker;
    ota::Info update;
    QByteArray bytes;
    QString fileName,tlsProblem;
    bool shared;
    void request(Step stage,const QString &path);
    void release();
    void show(const QString &text,bool ask=false);
    void install();
    void unavailable();
    bool verified(const QByteArray &file)const;
    bool store(const QString &directory);
};
#endif
