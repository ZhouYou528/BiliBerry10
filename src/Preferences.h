#ifndef BILI_PREFERENCES_H
#define BILI_PREFERENCES_H
#include <QStringList>
#include <QSettings>
#include "Choices.h"
class QNetworkReply;
class Account;
class Preferences:public QObject{
    Q_OBJECT
public:
    Preferences(QSettings *s,Account *user,QObject *parent);
    static QString label(const char *s);
    QString physical(QString key)const;
    QStringList filters;
    bool youth()const;
    bool resting()const;
    bool tick(bool playing);
signals:
    void changed();
    void info(QString message);
public slots:
    void show();
private slots:
    void picked();
    void entered();
    void clearAccount();
    void imported();
    void timeout();
private:
    Account *account;
    QSettings *prefs;
    QString keys;
    int page,index,elapsed;
    bool visible;
    class QNetworkReply *job;
    void select(int id,QString title,QStringList items);
    void input(int id,QString title,QString hint,QString initial,int max);
    void save();
};
#endif
