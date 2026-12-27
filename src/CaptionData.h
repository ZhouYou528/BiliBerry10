#ifndef BILIBERRY_CAPTIONDATA_H
#define BILIBERRY_CAPTIONDATA_H
#include <QVariant>
#include <QMap>
namespace caption {
inline QString select(const QVariantList &choices){
    int best=0;
    QString result;
    for(int i=0;i<choices.size();++i){
        QVariantMap item=choices[i].toMap();
        QString link=item.value("subtitle_url").toString();
        if(link.startsWith("//"))link.prepend("https:");
        if(link.size()>2048||!link.startsWith("https://aisubtitle.hdslb.com/")||link.contains('\\')||
           link.contains("..")||link.contains('#')||link.contains(' '))continue;
        if(link.size()<=QString("https://aisubtitle.hdslb.com/").size()||link.contains("\r")||link.contains("\n"))continue;
        QString language=item.value("lan").toString();
        int score=language.startsWith("zh")?3:language=="ai-zh"?2:1;
        if(score>best){best=score;result=link;}
    }
    return result;
}
struct Line { int end;QString text; };
struct Track {
    QMap<int,Line> lines;
    void read(const QVariantList &rows){
        lines.clear();
        for(int i=0;i<rows.size()&&i<1500;++i){
            QVariantMap row=rows[i].toMap();
            bool ok=false;
            double a=row.value("from").toDouble(&ok),b=row.value("to").toDouble();
            if(!ok||!(a>=0&&b>a&&b<=86400))continue;
            Line l;l.end=qRound(b*1000);
            l.text=row.value("content").toString().simplified().left(128);
            if(!l.text.isEmpty())lines.insert(qRound(a*1000),l);
        }
    }
    QString at(int ms)const{
        QMap<int,Line>::const_iterator it=lines.upperBound(ms);
        if(it==lines.constBegin())return QString();
        --it;
        return ms<it.value().end?it.value().text:QString();
    }
};
}
#endif
