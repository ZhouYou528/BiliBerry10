#ifndef BILI_ACCOUNT_H
#define BILI_ACCOUNT_H
#include "Stream.h"
#include <QSettings>
#include <QDateTime>
class Account:public QObject {
    Q_OBJECT
public:
    Account(QSettings *settings,QObject *parent);
    QString qr,message,mid;
    QVariantMap profile;
    bool logged()const;
    void begin(bool remember);
    void unlock();
    void forget();
    void abort();
    bool authorize(QNetworkRequest &r)const;
    QString recommended(int batch)const;
signals:
    void changed();
    void status();
private slots:
    void finished();
    void poll();
    void timeout();
    void entered();
    void limit();
private:
    enum Step { Generate, Poll, Verify };
    Step step;
    QSettings *prefs;
    QNetworkAccessManager net;
    QNetworkReply *job;
    QTimer retry,guard;
    QElapsedTimer issued;
    QString key,mix;
    QByteArray session,csrf,password;
    qint64 expiry;
    void stop();
    void read(Step s);
    void ask(bool save);
    void error(QString why);
};
#endif
