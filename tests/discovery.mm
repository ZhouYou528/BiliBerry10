// Feed the Qt 4 discovery model real JSON without a handset or a network.
// Only for the macOS host. This file is never shipped in the BAR.
#import <Foundation/Foundation.h>
#include "Discovery.h"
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
        QString term=QString::fromUtf8("黑莓 &?#");
        assert(Screen(Videos,"",term).route().endsWith("%E9%BB%91%E8%8E%93%20%26%3F%23"));
        assert(Screen(Uploads,"","-5").route().isEmpty());
        assert(Screen(Region,"","4&x=1").route().isEmpty());
        assert(Screen(View,"","BV1b7411N7P?").route().isEmpty());
        assert(picture("//i0.hdslb.com.evil/bfs/x.jpg").isEmpty());
        assert(picture("https://i0.hdslb.com/bfs/../x.jpg").isEmpty());
        assert(!picture("//i1.hdslb.com/bfs/archive/a.jpg").isEmpty());
        Screen regions(Zones);regions.zones();assert(regions.items.size()==12);
        for(int i=0;i<regions.items.size();++i)assert(!Screen(Region,"",regions.items[i].id).route().isEmpty());
        struct Fixture {const char *file;Mode mode;const char *key;};
        Fixture examples[]={{"hot",Hot,""},{"rank",Ranking,""},{"trends",Trends,""},{"zone",Region,"188"},
            {"search",Videos,"BlackBerry"},{"search2",Videos,"test"},{"user",Users,"BlackBerry"},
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
