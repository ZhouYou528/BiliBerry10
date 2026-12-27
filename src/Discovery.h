#ifndef BILIBERRY_DISCOVERY_H
#define BILIBERRY_DISCOVERY_H
#include <QVariant>
#include <QStringList>
#include <QSet>
#include "Shelf.h"

namespace discover {
enum Mode { Hot, Zones, Region, Ranking, Trends, Search, Videos, Users, View, Related,
            Profile, Uploads, Library, Season, Series, Parts, Staff, Featured, Description,
            Responses, Thread, Recent, Mine, Recommend, Activities, Posts, Fans, Following, Folders, Favorites, Later, Cloud, Scan, Remember, Unlock, Logout, Play, Word, Interact, FollowUser, Write, Photos, Offline, Nothing };
struct Item {
    Mode target;
    QString title,sub,id,extra,picture,badge;
    QStringList images;
    QString oid;int category;
    int index,resume;
    Item(Mode mode=Nothing,const QString &name=QString(),const QString &note=QString(),
         const QString &key=QString(),const QString &aux=QString()):
        target(mode),title(name),sub(note),id(key),extra(aux),category(1),index(0),resume(0){}
};
struct Screen {
    Mode mode;
    QString title,id,extra,body,cursor;
    int category,sort,batch,pick,scroll;
    bool more,rowFocus;
    QList<Item> items,parts,staff,featured;
    QSet<QString> keys;
    Item hero;
    Screen(Mode m=Hot,const QString &caption=QString(),const QString &key=QString(),
           const QString &aux=QString()):mode(m),title(caption),id(key),extra(aux),
           category(1),sort(0),batch(1),pick(0),scroll(0),more(false),rowFocus(m==Parts){}
    bool feature()const{return mode==Mine||mode==View||mode==Profile;}
    bool privatePage()const{return mode>=Recommend&&mode<=Cloud;}
    bool simple()const{return mode==Activities||mode==Posts||mode==Fans||mode==Following||mode==Folders||feature()||mode==Zones||mode==Trends||mode==Search||
                             mode==Responses||mode==Thread||mode==Parts||mode==Staff;}
    bool guest()const{return mode==Videos||mode==Users||mode==Uploads;}
    QString route()const;
    QString sortText()const;
    void zones();
    bool parse(const QVariant &data);
    void append(const Screen &next);
};
QString picture(const QString &value,bool avatar=false);
}
#endif
