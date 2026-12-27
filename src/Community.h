#include <QStringList>
#ifndef BILI_COMMUNITY_H
#define BILI_COMMUNITY_H
#include "Account.h"
class Community:public QObject{
    Q_OBJECT
public:
    explicit Community(Account *user);
    void video(QString id,int limit);
    void user(QString id);
    void reply(QString id,int type,QString root,QString parent,QString text);
private slots:
    void received();
    void timed();
    void choose();
    void confirmed();
    void written();
private:
    Account *a;
    QString owner,target,root,parent,folder,msg,summary;
    int phase,kind,cap,type,batch;
    bool sent;
    QNetworkReply *job;
    QTimer timer;
    QList<int> ops;
    QStringList folders,labels;
    bool start(QString id);
    void read(int step);
    void wait(QNetworkReply *r);
    void add(int op,QString label,QString key=QString());
    void present(QString title);
    void ask();
    void post();
    void done(QString text);
};
#endif
