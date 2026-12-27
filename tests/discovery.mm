#include "Choices.h"
// Feed the Qt 4 discovery model real JSON without a handset or a network.
// Only for the macOS host. This file is never shipped in the BAR.
#import <Foundation/Foundation.h>
#include "Discovery.h"
#include "CaptionData.h"
#include <assert.h>
using namespace discover;
static QVariant decode(id v){
    if([v isKindOfClass:[NSString class]])return QString::fromUtf8([v UTF8String]);
    if([v isKindOfClass:[NSNumber class]])return [v doubleValue];
    if([v isKindOfClass:[NSArray class]]){
        QVariantList list;
        for(id el in v)list.append(decode(el));
        return list;
    }
    if([v isKindOfClass:[NSDictionary class]]){
        QVariantMap map;
        for(NSString *key in v)map.insert(QString::fromUtf8([key UTF8String]),decode([v objectForKey:key]));
        return map;
    }
    return QVariant();
}
static QVariant load(NSString *path){
    NSData *bytes=[NSData dataWithContentsOfFile:path];assert(bytes);
    NSDictionary *j=[NSJSONSerialization JSONObjectWithData:bytes options:0 error:NULL];
    assert(j&&[[j objectForKey:@"code"] intValue]==0);
    return decode([j objectForKey:@"data"]);
}
int main(int argc,char **argv){
    @autoreleasepool {
        assert(argc==2);
        assert(choices::tabs("557912")=="5791"&&choices::tabs("a")=="1234");
        assert(choices::assign("fal",0,'l')=="laf"&&choices::assign("fal",0,'m')=="fal");
        assert(!choices::due(1199999,20)&&choices::due(1200000,20)&&!choices::due(3600000,0));
        QString defaultKeys=choices::defaults();
        assert(choices::valid(defaultKeys)&&!choices::valid(QString(21,'j')));
        for(int ch='a';ch<='z';++ch)for(int j=0;j<defaultKeys.size();++j)
            assert(choices::valid(choices::assign(defaultKeys,j,QChar(ch))));
        puts("PASS settings tabs, 546 key assignments and breaks");
        Screen discussion(Responses,"","123");discussion.category=17;assert(discussion.route().contains("type=17&"));
        Screen laterThread(Responses,"","123");laterThread.batch=2;laterThread.items<<Item(Description,"","","123","123");
        discussion.append(laterThread);assert(discussion.items.isEmpty());
        discussion.category=4;assert(discussion.route().isEmpty());
        QString term=QString::fromUtf8("黑莓 &?#");
        assert(Screen(Videos,"",term).route().endsWith("%E9%BB%91%E8%8E%93%20%26%3F%23"));
        assert(Screen(Uploads,"","-5").route().isEmpty());
        assert(Screen(Region,"","4&x=1").route().isEmpty());
        assert(Screen(View,"","BV1b7411N7P?").route().isEmpty());
        assert(picture("//i0.hdslb.com.evil/bfs/x.jpg").isEmpty());
        assert(picture("https://i0.hdslb.com/bfs/../x.jpg").isEmpty());
        assert(!picture("//i1.hdslb.com/bfs/archive/a.jpg").isEmpty());
        QVariantMap en,zh,bad;
        en["lan"]=QString("en");en["subtitle_url"]=QString("//aisubtitle.hdslb.com/a");
        zh["lan"]=QString("zh-CN");zh["subtitle_url"]=QString("https://aisubtitle.hdslb.com/b");
        bad["lan"]=QString("zh");bad["subtitle_url"]=QString("https://aisubtitle.hdslb.com.evil/path");
        assert(caption::select(QVariantList()<<bad).isEmpty());
        assert(caption::select(QVariantList()<<en<<bad<<zh).endsWith("/b"));
        caption::Track track;
        QVariantMap line;line["from"]=0.5;line["to"]=1.8;line["content"]=QString("hello");
        track.read(QVariantList()<<line);
        assert(track.at(499).isEmpty()&&track.at(500)=="hello"&&track.at(1799)=="hello"&&track.at(1800).isEmpty());
        assert(track.at(700)=="hello");
        puts("PASS caption host, language priority, time boundaries and reverse seek");
        Screen history(Cloud);history.batch=2;history.cursor="1&x=2/1/archive";assert(history.route().isEmpty());
        history.cursor="12/34/archive";assert(history.route().contains("&view_at=34"));
        history.batch=1;history.cursor.clear();
        QVariantMap item,meta,cur,result;
        meta["business"]=QString("archive");meta["cid"]=300;meta["page"]=2;meta["bvid"]=QString("BV1b7411N7P2");
        item["title"]=QString("part two");item["history"]=meta;item["progress"]=25;
        cur["max"]=100;cur["view_at"]=10;cur["business"]=QString("archive");
        result["cursor"]=cur;result["list"]=QVariantList()<<item;
        assert(history.parse(result)&&history.more&&history.items.size()==1);
        assert(history.items[0].index==1&&history.items[0].extra=="300"&&history.items[0].resume==25000);
        Screen posts(Activities);QVariantMap original,mods,major,dynamic,act;
        major["archive"]=meta;dynamic["major"]=major;mods["module_dynamic"]=dynamic;
        original["modules"]=mods;act["orig"]=original;act["id_str"]=QString("1234");
        result["items"]=QVariantList()<<act;
        assert(posts.parse(result)&&posts.items.size()==1&&posts.items[0].target==View);
        puts("PASS history cursor, CID resume and reposted video");
        Screen feed(Hot);
        for(int batch=2;batch<=101;++batch){
            Screen next(Hot);next.batch=batch;next.more=true;
            for(int n=0;n<11;++n)next.items.append(Item(View,"","",QString::number(batch*10+n)));
            feed.append(next);
            assert(feed.more&&feed.items.size()==(batch-1)*10+1&&feed.keys.size()==feed.items.size());
        }
        puts("PASS 100 batches, 1001 unique cards with overlapping results");
        Screen regions(Zones);regions.zones();assert(regions.items.size()==12);
        for(int i=0;i<regions.items.size();++i)assert(!Screen(Region,"",regions.items[i].id).route().isEmpty());
        struct Fixture {const char *file;Mode mode;const char *key;};
        Fixture examples[]={{"hot",Hot,""},{"rank",Ranking,""},{"trends",Trends,""},{"zone",Region,"188"},
            {"search",Videos,"BlackBerry"},{"search2",Videos,"test"},{"user",Users,"BlackBerry"},
            {"comments",Responses,"117856385699722"},{"thread",Thread,"117856385699722"},
            {"view",View,"BV1b7411N7P2"},{"related",Related,"BV1b7411N7P2"},{"space",Profile,"946974"},
            {"uploads",Uploads,"946974"},{"library",Library,"946974"},{"season",Season,"946974"}};
        for(unsigned i=0;i<sizeof(examples)/sizeof(*examples);++i){
            Fixture f=examples[i];Screen screen(f.mode,"",f.key,"2046621");
            assert(!screen.route().isEmpty());
            QVariant d=load([NSString stringWithFormat:@"%s/%s.json",argv[1],f.file]);
            assert(screen.parse(d)&&!screen.items.isEmpty());
            int covers=0;
            for(int j=0;j<screen.items.size();++j){
                const Item &item=screen.items[j];
                assert(!item.title.isEmpty()&&!item.title.contains("<em"));
                if(!item.picture.isEmpty())++covers;
                if(item.target==View||item.target==Profile||item.target==Season||item.target==Series)
                    assert(!Screen(item.target,"",item.id,item.extra).route().isEmpty());
            }
            if(!screen.simple())assert(covers>0);
            if(f.mode==Hot){
                assert(screen.more);
                QVariantMap recommendation;
                recommendation["item"]=d.toMap().value("list");
                Screen rec(Recommend);
                assert(rec.parse(recommendation)&&rec.more&&rec.items.size()==screen.items.size());
                puts("PASS account recommendation video mapping");
                Screen next=screen;next.batch=2;
                assert(next.parse(load([NSString stringWithFormat:@"%s/more.json",argv[1]])));
                assert(next.route().contains("pn=2&"));
                const int before=screen.items.size();screen.scroll=256;screen.pick=2;
                next.items.prepend(screen.items[1]);
                Screen stale=next;stale.id="old";screen.append(stale);
                assert(screen.items.size()==before&&screen.batch==1);
                screen.append(next);
                assert(screen.batch==2&&screen.scroll==256&&screen.pick==2);
                assert(screen.items.size()<=before+next.items.size()-1);
                assert(screen.items.size()>before);
                next.batch=3;screen.append(next);assert(!screen.more);
            }
            if(f.mode==Responses){
                bool child=false;
                for(int j=0;j<screen.items.size();++j){
                    Item it=screen.items[j];
                    if(it.target==Thread)child=!Screen(Thread,"",it.id,it.extra).route().isEmpty();
                }
                assert(child&&screen.more);
            }
            if(f.mode==View){
                assert(!screen.parts.isEmpty()&&!screen.hero.extra.isEmpty());
                assert(!Screen(View,"","BV1uJ411k7wy").parse(d));
                QVariantMap row=d.toMap(),person,group,episode,season;
                person.insert("name",QString("A"));person.insert("mid",123);
                row.insert("staff",QVariantList()<<person);
                episode.insert("arc",row);episode.insert("bvid",screen.id);
                group.insert("episodes",QVariantList()<<episode);
                season.insert("sections",QVariantList()<<group);
                row.insert("ugc_season",season);
                assert(screen.parse(row)&&screen.staff.size()==1&&screen.featured.size()==1);
            }
            printf("PASS %s: %d items, %d covers\n",f.file,screen.items.size(),covers);
        }
    }
}
