#ifndef BILIBERRY_CAPTION_H
#define BILIBERRY_CAPTION_H
#include "Stream.h"
#include "CaptionData.h"
class Caption : public QObject {
    Q_OBJECT
public:
    explicit Caption(QNetworkAccessManager *m,QObject *parent);
    void load(const QString &id,const QString &cid);
    void clear();
    caption::Track track;
signals:
    void status(QString message);
private slots:
    void finish();
    void limit();
    void failed();
private:
    void get(const QUrl &url,bool list);
    void stop();
    QString bv;
    bool listing;
    int cap;
    QNetworkAccessManager *network;
    QTimer timer;
    QNetworkReply *reply;
};
#endif
