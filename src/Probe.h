#ifndef PASSPORT_PROBE_H
#define PASSPORT_PROBE_H
#include <QObject>
#include <QString>
#include <QSize>
#include <QSettings>
#include <bb/cascades/Container>
#include <bb/cascades/Label>
#include <bb/cascades/KeyEvent>
#if MEDIA_TEST
#include <bb/cascades/TouchEvent>
#include <bb/cascades/ForeignWindowControl>
#include <bb/multimedia/MediaPlayer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#endif

namespace ui=bb::cascades;
inline QString tr8(const char *s) {return QString::fromUtf8(s);}
class Probe : public QObject {
    Q_OBJECT
public:
    explicit Probe(QObject *parent);
    ~Probe();
    ui::Container *root;
private:
    QSize pixels;
    float scale;
    QSettings prefs;
    bool pink;
    QString previous;
    void place(ui::Container*,ui::Control*,int,int,int,int);
    ui::Container *box(ui::Container*,int,int,int,int,unsigned);
    ui::Label *line(ui::Container*,int,int,int,int,const QString&,unsigned,bool=false,int=0);
    ui::Container *button(int,int,int,const QString&,const char*,bool=false);
    void header();
#if MEDIA_TEST
    bb::multimedia::MediaPlayer *player;
    ui::ForeignWindowControl *video;
    ui::Label *clockLabel,*message,*net,*clipState;
    ui::Container *comment,*progress;
    QNetworkAccessManager *network;
    QNetworkReply *reply;
    QTimer deadline;
    bool finished,expired,hadWindow,failed,showComment,started;
    int stage,preview,lastPosition;
    void jump(int);
    void mediaPage();
    void request(int, const QUrl&);
#else
    ui::Label *storeLine,*input;
    ui::Container *marker;
    int keyCount,touchCount;
    void installPage();
    void save();
    void count(const QString&);
#endif
private slots:
    void focus();
    void press(bb::cascades::KeyEvent*);
    void tap();
#if MEDIA_TEST
    void start();
    void status();
    void tick();
    void ended();
    void seek();
    void drag(bb::cascades::TouchEvent*);
    void testNetwork();
    void timeout();
    void netReady();
    void netDone();
    void playbackError(bb::multimedia::MediaError::Type,unsigned int);
#endif
};
#endif
