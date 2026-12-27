#ifndef BILIBERRY_BROWSER_H
#define BILIBERRY_BROWSER_H
#include "Discovery.h"
#include "Account.h"
#include <bb/cascades/multimedia/QrCodeView>
#include <QCache>
#include <QElapsedTimer>
#include <QSettings>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <bb/cascades/Container>
#include <bb/cascades/Label>
#include <bb/cascades/ImageView>
#include <bb/cascades/TextField>
#include <bb/cascades/ScrollView>
#include <bb/cascades/TouchEvent>
#include <bb/cascades/KeyEvent>
class Browser : public QObject {
    Q_OBJECT
public:
    Browser(QSettings *settings,float density,QObject *parent,Account *shared,bool embedded=false);
    void bindVideo(const QVariantMap &data,int part);
    void panel(int index);
    bool popPanel();
    QString nextInSet(const QString &bv)const;
    void record(const QVariantMap &data,int index,int ms);
    void control(int code);
    ~Browser();
    bb::cascades::Container *root;
    void resize(int width,int height);
    void resume();
    void suspend();
    void deferPhotos(bool hold);

signals:
    void play(QString id,int index);
    void update();
    void offlineMenu();
    void options();
    void diagnostics();
    void cloudVideo(QString id,QString cid,int index,int ms);
public slots:
    void notice(QString value);
private slots:
    void tap();
    void loginState();
    void identity();
    void theme();
    void logoutDone();
    void scrolled(QRectF rect,float zoom);
    void settled(QRectF rect,float zoom);
    void touch(bb::cascades::TouchEvent *e);
    void restore();
    void more();
    void refreshList();
    void menuDone();
    void contextDone();

    void key(bb::cascades::KeyEvent *event);
    void submit();
    void suggest(QString value);
    void confirmClear();
    void visitorReady();
    void receive();
    void limit();
    void overdue();
    void photoDone();
    void photoLimit();
    void photoTimeout();
    void focus();
    void begin();
    void status(QString value);
    void dismissNotice();
private:
    void context(const discover::Item &item);
    discover::Item focused;
    enum Button { Back, Find, Resume, Upgrade, Tab0, Tab1, Tab2, Tab3,
                  Cell, Banner=Cell+shelf::MaxCells, Home, Style, Reload, Nav };
    struct Tile {
        bb::cascades::Container *box,*mark;
        bb::cascades::Label *name,*sub,*badge;
        bb::cascades::ImageView *art;
        QString source;
        int index;
    };
    bb::cascades::Container *buttons[Cell],*underline;
    bb::cascades::Label *names[Cell],*caption,*counter;
    bb::cascades::Container *nav[3];
    bb::cascades::Label *navText[3];
    bb::cascades::TextField *input;
    Tile tiles[shelf::MaxCells+1];
    bb::cascades::ScrollView *viewport;
    bb::cascades::Container *sheet,*endBox;
    bb::cascades::Label *endText;
    bool embedded,restoring,pulling,held;
    QMap<int,discover::Screen> savedTabs;
    int startPart,lastRow,topRow,anchor,startY;
    discover::Screen videoPage;
    QString aid;
    QSettings *prefs;
    float dpi;
    int style,w,h;
    shelf::Grid grid;
    discover::Screen page,pending;
    QList<discover::Screen> history;
    QElapsedTimer visitorTime;
    QString message,updateText;
    QStringList words;
    bool visitor,active,started,failed,clearing;
    QNetworkAccessManager network;
    QNetworkReply *request;
    QTimer timer,noticeTimer;
    QCache<QString,bb::cascades::Image> photos;
    QMap<QNetworkReply*,QString> downloads;
    QStringList queue;
    bb::cascades::Container *box(bb::cascades::Container *parent,int choice,unsigned rgb);
    bb::cascades::Label *label(bb::cascades::Container *parent,unsigned color,bool bold,int align=0);
    void text(bb::cascades::Label *line,const layout::Box &rect,int size,bool wrap=false);
    void render();
    void draw(Tile &tile,const discover::Item &item,layout::Box rect,bool banner);
    void highlight();
    void repaintBar();
    void choose(int action);
    void tab(int action);
    QString tabsOrder()const;
    discover::Screen homePage(int digit)const;
    void open(const discover::Item &item);
    void window(bool force=false);
    void extend();
    void checkTail();
    void recent();
    void mine();
    Account *account;
    bb::cascades::multimedia::QrCodeView *qr;
    void move(int direction);
    void show(const discover::Screen &next,bool remember=true);
    void goBack();
    void search(bool users);
    void fetch(const discover::Screen &next);
    void send();
    void error(const QString &reason);
    void release();
    void clearPhotos();
    void pump();
    void finishPhoto(QNetworkReply *reply,bool valid);
};
#endif
