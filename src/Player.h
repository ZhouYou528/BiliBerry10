#ifndef BILIBERRY_PLAYER_H
#define BILIBERRY_PLAYER_H
#include "Catalog.h"
#include "Caption.h"
#include "Engine.h"
#include "Layout.h"
#include "Updater.h"
#include "Playback.h"
#include "Browser.h"
#include "Downloads.h"
#include "Preferences.h"
#include "Diagnostics.h"
#include <bb/cascades/TranslateTransition>
#include <QThread>
#include <QSettings>
#include <QElapsedTimer>
#include <bb/cascades/Container>
#include <bb/cascades/ForeignWindowControl>
#include <bb/cascades/Label>
#include <bb/cascades/KeyEvent>
#include <bb/cascades/TouchEvent>
namespace ui=bb::cascades;
class Player : public QObject {
    Q_OBJECT
public:
    Player();
    ~Player();
    ui::Container *scene;
signals:
    void start(int id,QUrl source,QString window,QString group,int volume,int resume);
    void command(int id,int action,int value);
    void stop();
private slots:
    void resize(const QRectF &rect);
    void focus();
    void press(bb::cascades::KeyEvent *e);
    void drag(bb::cascades::TouchEvent *e);
    void clicked();
    void promptDone();
    void details();
    void ready(QList<QUrl> sources,int size,int ms);
    void refresh(int id,int state,int position,int ms,QSize dimensions,bool buffering);
    void issue(int id,int action,int code);
    void completed(int id);
    void fail(QString text);
    void streamError(QString text);
    void watch();
    void timing();
    void save();
    void updateStatus(QString value);
    void prepareInstall();
    void playFromBrowser(QString id,int part);
    void browse();
    void playFile(QString file,QString id,int part,int ms);
    void fromCloud(QString id,QString cid,int part,int ms);
    void checkUpdate();
    void autoCheck();
    void menuDone();
    void chrome();
    void applyOptions();
    void accountChanged();
    void heartbeatTick();
    void inactive();
    void foreground();
    void styleDone();
    void blockDone();
    void timelineDone();
    void tell(QString value);
private:
    ui::Container *root;
    Diagnostics *diagnostics;
    Preferences *options;
    Downloads *downloads;
    QString offlineFile,playbackOwner;
    int offlineMs;
    Account *account;
    Browser *browser,*info;
    void menu();
    void fullscreen();
    bool full,autoNext,background,listen;
    QVariantMap entry(const QString &id)const;
    bool browsing;
    layout::Plan plan;
    float dpi;
    QSize dimensions;
    ui::Container *frame,*track,*rail,*fill,*dot,*comment,*keys[layout::Actions];
    ui::ForeignWindowControl *video;
    ui::Label *brand,*clockText,*status,*cue,*poster,*hint,*captions[layout::Actions];
    ui::Control *logo;
    ui::Label *shadow,*subText,*subShadow,*ticker;
    ui::TranslateTransition *scroll;
    QElapsedTimer animationTime;
    playback::Motion motion;
    QSettings prefs;
    QThread thread;
    Engine *engine;
    QNetworkAccessManager network;
    Catalog catalog;
    Caption subtitle;
    Stream stream;
    Updater updater;
    QTimer heartbeat,fade;
    QElapsedTimer launch,transient,advance;
    QString partLine;
    int viewMs,urlMs;
    int generation,position,duration,volume,preview,index,pendingResume,firstFrame;
    QString bv,problem,updateMessage;
    enum Phase { Idle, Fetching, Starting, Playing, Paused, Finished, Failed };
    Phase phase;
    bool local,dm,dialog,buffering;
    ui::Container *box(ui::Container*,unsigned color);
    ui::Label *label(ui::Container*,const QString&,unsigned color,bool bold=false,int align=0);
    void hit(ui::Container*,int action);
    void text(ui::Label*,layout::Box,int pixels);
    void fit();
    void controls();
    void progress();
    void renderComments();
    void hideComment();
    void invoke(int action);
    void prompt(bool parts);
    void load(bool offline,const QString &id,int page,bool resume);
    void jump(int target);
    QElapsedTimer synced;
    int cloudPosition;
    void syncProgress(bool force);
    void toggleCaption();
    void renderSubtitle();
    void styles();
    void timeline();
    void block();
    bool allowed(int ms,const Note &note)const;
    void readStyles();
    int spacing,colorIndex,fontIndex,speedIndex,density,opacity,coverage;
    bool bottom,hideRepeats,hideFixed,subtitles;
    QStringList blocked;
    QList<int> moments;
};
#endif
