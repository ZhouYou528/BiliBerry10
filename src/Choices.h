#ifndef BILI_CHOICES_H
#define BILI_CHOICES_H
#include <QString>
namespace choices {
inline QString defaults(){return "fazwhceguvpbnjldiotrs";}
inline bool valid(const QString &keys){
    if(keys.size()!=defaults().size())return false;
    for(int i=0;i<keys.size();++i){
        QChar c=keys.at(i);
        if(c<'a'||c>'z'||c=='m'||c=='x'||keys.indexOf(c)!=i)return false;
    }
    return true;
}
inline QString assign(QString keys,int index,QChar c){
    if(index<0||index>=keys.size()||c<'a'||c>'z'||c=='m'||c=='x')return keys;
    int other=keys.indexOf(c);
    if(other>=0)keys[other]=keys.at(index);
    keys[index]=c;return keys;
}
inline QString tabs(QString text){
    QString out;
    for(int i=0;i<text.size()&&out.size()<4;++i)if(QString("123456789").contains(text[i])&&!out.contains(text[i]))out+=text[i];
    return out.isEmpty()?QString("1234"):out;
}
inline bool due(int elapsed,int minutes){return minutes>0&&elapsed>=minutes*60000;}
}
#endif
