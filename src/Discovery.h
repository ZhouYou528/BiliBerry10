#ifndef BILIBERRY_DISCOVERY_H
#define BILIBERRY_DISCOVERY_H
#include <QVariant>
#include <QStringList>
#include "Shelf.h"

namespace discover {
enum Mode { Hot, Zones, Region, Ranking, Trends, Search, Videos, Users, View, Related,
            Profile, Uploads, Library, Season, Series, Parts, Staff, Featured, Description,
            Play, Word, Nothing };
struct Item {
    Mode target;
    QString title,sub,id,extra,picture,badge;
    int index;
    Item(Mode mode=Nothing,const QString &name=QString(),const QString &note=QString(),
         const QString &key=QString(),const QString &aux=QString()):
        target(mode),title(name),sub(note),id(key),extra(aux),index(0){}
};
struct Screen {
    Mode mode;
    QString title,id,extra,body;
    int sort,batch,pick;
    bool more,rowFocus;
    QList<Item> items,parts,staff,featured;
    Item hero;
    Screen(Mode m=Hot,const QString &caption=QString(),const QString &key=QString(),
           const QString &aux=QString()):mode(m),title(caption),id(key),extra(aux),
           sort(0),batch(1),pick(0),more(false),rowFocus(m!=View){}
    bool feature()const{return mode==View||mode==Profile;}
    bool simple()const{return feature()||mode==Zones||mode==Trends||mode==Search||
                             mode==Parts||mode==Staff;}
    bool guest()const{return mode==Videos||mode==Users||mode==Uploads;}
    QString route()const;
    QString sortText()const;
    void zones();
    bool parse(const QVariant &data);
};
QString picture(const QString &value,bool avatar=false);
}
#endif
