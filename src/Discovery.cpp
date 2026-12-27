#include "Discovery.h"
#include "Wire.h"
#include <QRegExp>
#include <QSet>
namespace discover {
static QString cn(const char *s){return QString::fromUtf8(s);}
static QString plain(QString s,int len=128){
    s=s.left(len*4);
    s.remove(QRegExp("</?em[^>]*>",Qt::CaseInsensitive));
    return s.replace("&lt;","<").replace("&gt;",">").replace("&quot;","\"")
        .replace("&#39;","'").replace("&amp;","&").simplified().left(len);
}
static QString number(const QVariant &v){
    qlonglong n=v.toLongLong();
    return n>0?QString::number(n):QString();
}
static QString count(const QVariant &v){
    bool ok=false;
    qlonglong n=v.toLongLong(&ok);
    if(!ok||n<0)return "-";
    if(n>=100000000)return QString::number(n/100000000.,'f',1)+cn("亿");
    if(n>=10000)return QString::number(n/10000.,'f',1)+cn("万");
    return QString::number(n);
}
static QString duration(int n){
    if(n<=0||n>864000)return "";
    return QString("%1:%2").arg(n/60).arg(n%60,2,10,QChar('0'));
}
static bool validBV(const QString &id){return id.size()==12&&wire::bv(id.toLatin1().constData());}
static bool digits(const QString &s){return QRegExp("[1-9][0-9]{0,18}").exactMatch(s);}
QString picture(const QString &value,bool avatar){
    if(value.size()>512)return "";
    QRegExp path("(?:(?:https?:)?//(?:i[0-2]\\.hdslb\\.com|archive\\.biliimg\\.com))(/bfs/[a-zA-Z0-9_/-]+\\.(?:jpg|jpeg|png))(?:@[^/?#]*)?");
    if(!path.exactMatch(value)||path.cap(1).contains("//"))return "";
    return "https://i1.hdslb.com"+path.cap(1)+(avatar?"@160w_160h_1c.jpg":"@480w_270h_1c.jpg");
}
static const char *zoneNames[]={"科技","游戏","美食","知识","音乐","动画","影视","生活","运动","汽车","动物圈","舞蹈"};
static const int zoneIds[]={188,4,211,36,3,1,181,160,234,223,217,129};
void Screen::zones(){
    items.clear();
    for(int i=0;i<12;++i)items.append(Item(Region,cn(zoneNames[i]),cn("最新投稿"),QString::number(zoneIds[i])));
}
QString Screen::sortText()const{
    const char *video[]={"综合","播放量","最新","弹幕数","收藏数"};
    const char *upload[]={"最新","播放量","收藏数"};
    return cn(mode==Uploads?upload[qBound(0,sort,2)]:video[qBound(0,sort,4)]);
}
static bool historyCursor(const QString &value){
    return QRegExp("[1-9][0-9]{0,18}/[1-9][0-9]{0,18}/(archive|pgc)").exactMatch(value);
}
QString Screen::route()const{
    if(batch<1||batch>1000)return "";
    QString pn=QString::number(batch),ps=QString::number(shelf::Batch);
    QString pages="&pn="+pn+"&ps="+ps,sets="&page_num="+pn+"&page_size="+ps;
    const char *video[]={"","click","pubdate","dm","stow"};
    const char *upload[]={"pubdate","click","stow"};
    switch(mode){
    case Following:case Fans:
        if(digits(id))return QString("relation/")+(mode==Fans?"fans":"followings")+"?vmid="+id+"&pn="+pn+"&ps=10";
        break;
    case Folders:if(digits(id))return "v3/fav/folder/created/list?up_mid="+id+"&pn="+pn+"&ps=10";break;
    case Favorites:if(digits(id))return "v3/fav/resource/list?media_id="+id+"&pn="+pn+"&ps=10&order=mtime&platform=web";break;
    case Later:return "v2/history/toview";
    case Cloud:
        if(batch==1)return "web-interface/history/cursor?type=archive&ps=10";
        if(historyCursor(cursor))return "web-interface/history/cursor?type=archive&ps=10&max="+cursor.section('/',0,0)+
            "&view_at="+cursor.section('/',1,1)+"&business="+cursor.section('/',2,2);
        break;
    case Posts:case Activities:
        if(batch>1&&!digits(cursor))break;
        if(mode==Posts&&digits(id))return "polymer/web-dynamic/v1/feed/space?host_mid="+id+"&timezone_offset=-480"+(batch>1?"&offset="+cursor:QString());
        if(mode==Activities)return "polymer/web-dynamic/v1/feed/all?type=all&offset="+(batch>1?cursor:QString());
        break;
    case Recommend:return "recommended";
    case Hot:return "web-interface/popular?pn="+pn+"&ps="+ps;
    case Ranking:return "web-interface/ranking/v2?rid=0&type=all";
    case Trends:return "web-interface/search/square?limit=10";
    case Region:
        for(int i=0;i<12;++i)if(id==QString::number(zoneIds[i]))return "web-interface/newlist?rid="+id+pages;
        break;
    case Videos:case Users:
        if(id.isEmpty()||id.size()>48||sort<0||sort>4)break;
        return "web-interface/search/type?search_type="+QString(mode==Users?"bili_user":"video")+
            "&page="+pn+"&page_size=20&keyword="+QString::fromLatin1(id.toUtf8().toPercentEncoding())+
            (mode==Videos&&sort?"&order="+QString(video[sort]):QString());
    case Responses:case Thread:
        if((category==1||category==11||category==12||category==17)&&digits(id)&&(mode!=Thread||digits(extra)))
            return QString(mode==Thread?"v2/reply/reply?type=":"v2/reply?type=")+QString::number(category)+(mode==Thread?"":"&sort=2")+
                   "&pn="+pn+"&ps=10&oid="+id+(mode==Thread?"&root="+extra:QString());
        break;
    case View:if(validBV(id))return "web-interface/view?bvid="+id;break;
    case Related:if(validBV(id))return "web-interface/archive/related?bvid="+id;break;
    case Profile:if(digits(id))return "web-interface/card?mid="+id+"&photo=0";break;
    case Uploads:
        if(digits(id)&&sort>=0&&sort<3)return "space/arc/search?mid="+id+"&order="+upload[sort]+pages;
        break;
    case Library:if(digits(id))return "polymer/web-space/seasons_series_list?mid="+id+sets;break;
    case Season:
        if(digits(id)&&digits(extra))return "polymer/web-space/seasons_archives_list?mid="+id+"&season_id="+extra+sets;
        break;
    case Series:
        if(digits(id)&&digits(extra))return "series/archives?mid="+id+"&series_id="+extra+pages+"&sort=asc";
        break;
    default:break;
    }
    return "";
}
static Item videoItem(const QVariantMap &m){
    QString bv=m.value("bvid").toString();
    if(!validBV(bv))return Item();
    QString name=plain(m.value("title").toString());
    if(name.isEmpty())return Item();
    QString author=plain(m.value("owner").toMap().value("name",m.value("author")).toString());
    QVariant views=m.value("stat").toMap().value("view",m.value("play"));
    QString info=author;
    if(views.isValid())info=(author.isEmpty()?QString():author+cn(" · "))+count(views)+cn(" 播放");
    Item item(View,name,info,bv);
    item.picture=picture(m.value("pic").toString());
    QString span=m.value("length",m.value("duration")).toString();
    QStringList parts=span.split(':');
    if(parts.size()==2)span=duration(qBound(0,parts[0].toInt(),14400)*60+qBound(0,parts[1].toInt(),59));
    else if(parts.size()!=3)span=duration(span.toInt());
    item.badge=span.left(9);
    return item;
}
static void appendUser(QList<Item> &out,const QVariantMap &user,bool result){
    QString mid=number(user.value("mid")),name=plain(user.value(result?"uname":"name").toString());
    if(mid.isEmpty()||name.isEmpty())return;
    Item person(Profile,name,result?count(user.value("fans"))+cn(" 粉丝"):plain(user.value("title").toString()),mid);
    person.picture=picture(user.value(result?"upic":"face").toString(),true);
    out.append(person);
}
static void appendLibrary(QList<Item> &out,const QVariantList &list,const QString &mid,bool series){
    for(int i=0;i<list.size()&&out.size()<100;++i){
        QVariantMap row=list[i].toMap(),meta=row.value("meta").toMap();
        QString key=number(meta.value(series?"series_id":"season_id"));
        if(key.isEmpty())continue;
        QString name=plain(meta.value("name",meta.value("title")).toString());
        Item item(series?Series:Season,name,(series?cn("列表"):cn("合集"))+cn(" · ")+count(meta.value("total"))+cn(" 集"),mid,key);
        item.picture=picture(meta.value("cover").toString());
        QVariantList videos=row.value("archives").toList();
        if(item.picture.isEmpty()&&!videos.isEmpty())item.picture=picture(videos.first().toMap().value("pic").toString());
        out.append(item);
    }
}
bool Screen::parse(const QVariant &value){
    QVariantMap data=value.toMap();
    QList<Item> rows;
    QVariantList list;
    int total=-1;
    more=false;
    if(mode==Following||mode==Fans){
        list=data.value("list").toList();
        more=!list.isEmpty()&&batch*10<data.value("total").toInt();
        for(int i=0;i<list.size();++i){
            QVariantMap user=list[i].toMap();
            user["name"]=user.value("uname");user["title"]=user.value("sign");
            appendUser(rows,user,false);
        }
    }else if(mode==Folders||mode==Favorites||mode==Later||mode==Cloud){
        list=data.value(mode==Favorites?"medias":"list").toList();
        more=mode!=Later&&data.value("has_more").toBool();
        if(mode==Cloud){
            QVariantMap cur=data.value("cursor").toMap();
            QString z=number(cur.value("max"))+"/"+number(cur.value("view_at"))+"/"+cur.value("business").toString();
            more=!list.isEmpty()&&z!=cursor&&historyCursor(z);cursor=z;
        }
        for(int i=0;i<list.size()&&i<200;++i){
            QVariantMap row=list[i].toMap();
            if(mode==Folders){
                QString fid=number(row.value("id"));
                if(digits(fid))rows<<Item(Favorites,plain(row.value("title").toString()),
                    cn("%1 个视频").arg(row.value("media_count").toInt()),fid);
                continue;
            }
            QVariantMap h=row.value("history").toMap();
            if(mode==Cloud){
                if(h.value("business").toString()!="archive")continue;
                row["bvid"]=h.value("bvid");row["author"]=row.value("author_name");
            }else if(mode==Favorites){
                if(row.value("type",2).toInt()!=2)continue;
                row["owner"]=row.value("upper");row["bvid"]=row.value("bvid",row.value("bv_id"));
            }
            row["pic"]=row.value("cover",row.value("pic"));
            Item video=videoItem(row);
            if(video.target!=View)continue;
            if(mode==Cloud){
                video.extra=number(h.value("cid"));
                video.index=qBound(0,h.value("page").toInt()-1,1023);
                int pos=row.value("progress").toInt();
                video.resume=pos>=5&&pos<86400?pos*1000:0;
                video.badge=pos<0?cn("已播完"):video.resume?cn("续播 ")+duration(pos):video.badge;
            }
            rows<<video;
        }
    }else if(mode==Activities||mode==Posts){
        list=data.value("items").toList();
        QString z=data.value("offset").toString();
        more=data.value("has_more").toBool()&&digits(z)&&cursor!=z;
        cursor=z;
        for(int i=0;i<list.size()&&i<50;++i){
            QVariantMap row=list[i].toMap();
            QString key=row.value("id_str").toString();
            if(!digits(key)||!row.value("visible",true).toBool())continue;
            QVariantMap modules=row.value("modules").toMap();
            QString name=plain(modules.value("module_author").toMap().value("name").toString());
            QString body;
            QVariantMap av;
            QStringList images;
            for(int k=0;k<2;++k){
                QVariantMap content=modules.value("module_dynamic").toMap();
                QString t=plain(content.value("desc").toMap().value("text").toString(),4096);
                if(!t.isEmpty())body+=(k?cn("\n转发 · "):QString())+t;
                QVariantMap major=content.value("major").toMap();
                if(av.isEmpty())av=major.value("archive").toMap();
                QVariantList pics=major.value("draw").toMap().value("items").toList();
                for(int j=0;j<pics.size()&&images.size()<9;++j){
                    QString img=picture(pics[j].toMap().value("src").toString());
                    if(!img.isEmpty())images<<img;
                }
                if(!row.value("orig").toMap().value("visible",true).toBool())break;
                modules=row.value("orig").toMap().value("modules").toMap();
            }
            QString bv=av.value("bvid").toString();
            QString title=plain(av.value("title").toString());
            if(validBV(bv)&&title.isEmpty())title=bv;
            if(title.isEmpty()&&body.isEmpty()&&images.isEmpty())continue;
            Item post(validBV(bv)?View:Description,title.isEmpty()?name:title,
                validBV(bv)?name+"  "+body:body,validBV(bv)?bv:key,key);
            post.picture=picture(av.value("cover").toString());
            if(post.picture.isEmpty())post.picture=images.value(0);
            QVariantMap basic=row.value("basic").toMap();
            post.category=basic.value("comment_type").toInt();
            post.oid=basic.value("comment_id_str").toString();
            if(!digits(post.oid)||(post.category!=1&&post.category!=11&&post.category!=12&&post.category!=17))post.oid.clear();
            post.images=images;rows<<post;
        }
    }else if(mode==View){

        hero=videoItem(data);
        if(hero.id!=id||hero.target!=View)return false;
        QVariantMap owner=data.value("owner").toMap();
        hero.extra=number(owner.value("mid"));
        body=plain(data.value("desc").toString(),4096);
        QVariantList pages=data.value("pages").toList(),people=data.value("staff").toList();
        parts.clear();staff.clear();featured.clear();
        for(int i=0;i<pages.size()&&i<1024;++i){
            QVariantMap row=pages[i].toMap();
            Item part(Play,QString("P%1   ").arg(i+1)+plain(row.value("part").toString()),
                      duration(row.value("duration").toInt()),id);
            part.index=i;parts.append(part);
        }
        for(int i=0;i<people.size()&&i<64;++i)appendUser(staff,people[i].toMap(),false);
        QVariantList groups=data.value("ugc_season").toMap().value("sections").toList();
        for(int i=0;i<groups.size()&&featured.size()<512;++i){
            QVariantList episodes=groups[i].toMap().value("episodes").toList();
            for(int j=0;j<episodes.size()&&featured.size()<512;++j){
                QVariantMap ep=episodes[j].toMap(),video=ep.value("arc").toMap();
                video.insert("bvid",ep.value("bvid",video.value("bvid")));
                if(!video.contains("title"))video.insert("title",ep.value("title"));
                Item entry=videoItem(video);
                if(entry.target==View)featured.append(entry);
            }
        }
        if(!hero.extra.isEmpty()){
            Item up(Profile,plain(owner.value("name").toString()),cn("查看 UP 主空间  ›"),hero.extra);
            up.picture=picture(owner.value("face").toString(),true);
            rows.append(up);
        }
        if(!body.isEmpty())rows.append(Item(Description,cn("视频简介"),body));
        if(!staff.isEmpty())rows.append(Item(Staff,cn("联合投稿"),cn("%1 位创作者").arg(staff.size())));
        if(!featured.isEmpty())rows.append(Item(Featured,cn("视频合集"),cn("%1 个视频").arg(featured.size())));
        QVariantMap stat=data.value("stat").toMap();
        rows.append(Item(Nothing,cn("%1 点赞    %2 投币    %3 收藏").arg(count(stat.value("like"))).arg(count(stat.value("coin"))).arg(count(stat.value("favorite"))),
                         cn("%1 条弹幕   ·   ").arg(count(stat.value("danmaku")))+id));
    }else if(mode==Profile){
        QVariantMap card=data.value("card").toMap();
        if(number(card.value("mid"))!=id)return false;
        hero=Item(Profile,plain(card.value("name").toString()),cn("%1 粉丝    %2 投稿").arg(count(data.value("follower"))).arg(count(data.value("archive_count"))),id);
        hero.picture=picture(card.value("face").toString(),true);
        body=plain(card.value("sign").toString(),1024);
        QString stats="UID "+id;
        if(card.contains("level_info"))stats+="   LV"+QString::number(card.value("level_info").toMap().value("current_level").toInt());
        if(card.contains("attention"))stats+=cn("   关注 ")+count(card.value("attention"));
        if(data.contains("like_num"))stats+=cn("   获赞 ")+count(data.value("like_num"));
        rows.append(Item(FollowUser,cn("关注管理"),stats,id));
        rows.append(Item(Posts,cn("个人动态"),hero.title,id));
        rows.append(Item(Uploads,cn("视频投稿"),hero.title,id));
        rows.append(Item(Library,cn("合集与列表"),"UID "+id,id));
        if(!body.isEmpty())rows.append(Item(Description,cn("个人签名"),body));
    }else if(mode==Responses||mode==Thread){
        QVariantMap page=data.value("page").toMap();
        list=data.value("replies").toList();
        more=batch*10<page.value("count").toInt()&&list.size()>0;
        QVariantMap pin=data.value("upper").toMap().value("top").toMap();
        if(batch==1&&mode==Responses&&!pin.isEmpty())list.prepend(pin);
        QStringList seen;
        for(int i=0;i<list.size()&&i<30;++i){
            QVariantMap row=list[i].toMap(),user=row.value("member").toMap();
            QString key=row.value("rpid_str",row.value("rpid")).toString();
            if(!digits(key))key=number(row.value("rpid"));
            if(!digits(key)||seen.contains(key))continue;
            seen.append(key);
            QString body=plain(row.value("content").toMap().value("message").toString(),2000);
            QString who=plain(user.value("uname").toString());
            if(i==0&&batch==1&&!pin.isEmpty()&&mode==Responses)who=cn("置顶 · ")+who;
            int n=row.value("rcount").toInt();
            QString ip=plain(row.value("reply_control").toMap().value("location").toString());
            Item comment(mode==Responses&&n>0?Thread:Description,who+cn("   ·   %1 赞").arg(count(row.value("like")))+
                (n?cn("   %1 回复").arg(n):QString())+(ip.isEmpty()?QString():"   "+ip),body,id,key);
            comment.picture=picture(user.value("avatar").toString(),true);
            QVariantList pics=row.value("content").toMap().value("pictures").toList();
            for(int j=0;j<pics.size()&&j<9;++j){
                QString url=picture(pics[j].toMap().value("img_src").toString());
                if(!url.isEmpty())comment.images<<url;
            }
            if(!comment.images.isEmpty())comment.title+=cn(" · 配图");
            rows.append(comment);
        }
    }else if(mode==Library){
        QVariantMap sets=data.value("items_lists").toMap();
        if(sets.isEmpty())return false;
        appendLibrary(rows,sets.value("seasons_list").toList(),id,false);
        appendLibrary(rows,sets.value("series_list").toList(),id,true);
        total=sets.value("page").toMap().value("total").toInt();
    }else{
        if(mode==Recommend){list=data.value("item").toList();more=!list.isEmpty();}
        else if(mode==Hot||mode==Ranking)list=data.value("list").toList();
        else if(mode==Region||mode==Season||mode==Series)list=data.value("archives").toList();
        else if(mode==Videos||mode==Users)list=data.value("result").toList();
        else if(mode==Uploads)list=data.value("list").toMap().value("vlist").toList();
        else if(mode==Related)list=value.toList();
        else if(mode==Trends)list=data.value("trending").toMap().value("list").toList();
        else return false;
        if(mode==Hot)more=!data.value("no_more").toBool()&&list.size()>=shelf::Batch;
        if(mode==Region)more=list.size()>=shelf::Batch;
        if(mode==Users||mode==Videos)more=batch<data.value("numPages").toInt();
        if(mode==Season||mode==Series||mode==Uploads){
            QVariantMap page=data.value("page").toMap();
            total=page.value("total",page.value("count")).toInt();
        }
        for(int i=0;i<list.size()&&i<120;++i){
            QVariantMap row=list[i].toMap();
            if(mode==Users)appendUser(rows,row,true);
            else if(mode==Trends){
                QString key=plain(row.value("keyword").toString(),48);
                if(!key.isEmpty())rows.append(Item(Word,key,cn("热搜 %1").arg(i+1),key));
            }else{
                Item item=videoItem(row);
                if(item.target!=View)continue;
                if(mode==Ranking)item.title=QString("%1   ").arg(i+1)+item.title;
                rows.append(item);
            }
        }
        if(!list.isEmpty()&&rows.isEmpty())return false;
    }
    if(total>=0)more=batch*shelf::Batch<total;
    keys.clear();items=rows;
    more=more&&!items.isEmpty()&&batch<1000;
    pick=qBound(0,pick,qMax(0,items.size()-1));
    return true;
}

void Screen::append(const Screen &next){
    if(mode!=next.mode||category!=next.category||id!=next.id||extra!=next.extra||sort!=next.sort||next.batch!=batch+1)return;
    if(keys.isEmpty())for(int i=0;i<items.size();++i)keys.insert(items[i].id+"/"+items[i].extra);
    int before=items.size();
    for(int i=0;i<next.items.size();++i){
        const Item &item=next.items[i];
        QString key=item.id+"/"+item.extra;
        if(keys.contains(key))continue;
        items.append(item);keys.insert(key);
    }
    cursor=next.cursor;batch=next.batch;more=next.more&&before<items.size();
}
}
