#ifndef BILIBERRY_BROWSER_H
#define BILIBERRY_BROWSER_H
#include "Discovery.h"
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
#include <bb/cascades/KeyEvent>
class Browser : public QObject {
    Q_OBJECT
public:
    Browser(QSettings *settings,float density,QObject *parent);
    ~Browser();
    bb::cascades::Container *root;
    void resize(int width,int height);
    void resume();
    void suspend();
    QVariantMap cachedView(const QString &id)const;
signals:
    void play(QString id,int index);
    void update();
private slots:
    void tap();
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
private:
    enum Button { Back, Find, Resume, Upgrade, Tab0, Tab1, Tab2, Tab3, Prev, Next, Style, Reload,
                  Cell, Banner=Cell+shelf::MaxCells, Home };
    struct Tile {
        bb::cascades::Container *box,*mark;
        bb::cascades::Label *name,*sub,*badge;
        bb::cascades::ImageView *art;
        QString source;
    };
    bb::cascades::Container *buttons[Cell],*underline;
    bb::cascades::Label *names[Cell],*caption,*counter,*empty;
    bb::cascades::TextField *input;
    Tile tiles[shelf::MaxCells+1];
    QSettings *prefs;
    float dpi;
    int style,w,h;
    shelf::Grid grid;
    discover::Screen page,pending;
    QList<discover::Screen> history;
    QVariantMap lastView;
    QElapsedTimer viewTime,visitorTime;
    QString message,updateText;
    QStringList words;
    bool visitor,active,started,failed,clearing;
    QNetworkAccessManager network;
    QNetworkReply *request;
    QTimer timer;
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
    void open(const discover::Item &item);
    void flip(int direction);
    void move(int direction);
    void show(const discover::Screen &next,bool remember=true);
    void goBack();
    void search(bool users);
    void playDetail();
    void fetch(const discover::Screen &next);
    void send();
    void error(const QString &reason);
    void release();
    void clearPhotos();
    void pump();
    void finishPhoto(QNetworkReply *reply,bool valid);
};
#endif
