#ifndef BILIBERRY_ENGINE_H
#define BILIBERRY_ENGINE_H
#include <bb/multimedia/MediaPlayer>
#include <QTimer>
#include <QUrl>

// All native player calls live on one worker. Only values cross the UI boundary.
class Engine : public QObject {
    Q_OBJECT
public:
    enum Command { Toggle, Seek, Volume, Pause };
    explicit Engine():player(0),timer(0),generation(0),resumeAt(0){}
public slots:
    void open(int id,QUrl source,QString window,QString group,int volume,int resume);
    void command(int id,int action,int value);
    void release();
signals:
    void snapshot(int id,int state,int position,int duration,QSize dimensions,bool buffering);
    void issue(int id,int operation,int code);
    void completed(int id);
private slots:
    void refresh();
    void end();
    void error(bb::multimedia::MediaError::Type code,unsigned int position);
private:
    bb::multimedia::MediaPlayer *player;
    QTimer *timer;
    int generation,resumeAt;
};
#endif
