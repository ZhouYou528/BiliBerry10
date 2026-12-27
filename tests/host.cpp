#include "Channel.h"
#include "OfflinePolicy.h"
#include "Actions.h"
#include "Layout.h"
#include "UpdateInfo.h"
#include "Inflate.h"
#include "Playback.h"
#include "Shelf.h"
#include <assert.h>
#include <stdio.h>
#include <string>
#include <fstream>
#include <iterator>
using namespace layout;
static bool overlaps(Box a,Box b){
    return a.x<b.end()&&b.x<a.end()&&a.y<b.bottom()&&b.y<a.bottom();
}
static void browserScreen(int w,int h){
    Plan p;p.arrange(w,h);
    Box pane=p.watch();
    if(w==1440&&h==1440)assert(p.frame.w==1440&&p.frame.h==810);
    Box watch[]={p.logo,p.brand,p.frame,p.track,p.time,p.state,p.keys[Backward],p.keys[Play],
        p.keys[Forward],p.keys[Comments],p.keys[MoreTools],p.keys[AutoPlay],p.keys[FullMode],pane};
    for(unsigned i=0;i<sizeof(watch)/sizeof(Box);++i){
        Box b=watch[i];
        assert(b.x>=0&&b.y>=0&&b.w>0&&b.h>0&&b.end()<=w&&b.bottom()<=h);
        for(unsigned j=0;j<i;++j)if(!p.wide&&((i==2&&j<2)||(j==2&&i>=10&&i<=12)))assert(b.bottom()<=p.frame.bottom());
            else assert(!overlaps(b,watch[j]));
    }
    for(int mode=0;mode<10;++mode){
        shelf::Grid grid;
        bool embed=mode>=7,feature=mode==5||mode==8;
        int width=embed?pane.w:w,height=embed?pane.h:h;
        grid.arrange(width,height,mode%4,mode>=4&&mode!=7,feature,mode==6,embed);
        Box boxes[10];int n=0;
        for(int i=0;i<4;++i){
            if(!embed)boxes[n++]=grid.head[i];
            boxes[n++]=grid.tabs[i];
        }
        if(!embed)boxes[n++]=grid.status;
        boxes[n++]=grid.area;
        for(int i=0;i<n;++i){
            Box b=boxes[i];
            assert(b.x>=0&&b.y>=0&&b.w>0&&b.h>0&&b.end()<=width&&b.bottom()<=height);
            for(int j=0;j<i;++j)assert(!overlaps(b,boxes[j]));
        }
        const int count=127;
        int bottom=grid.extent(count)-grid.area.h;
        assert(grid.nearEnd(bottom,count)&&!grid.nearEnd(0,count));
        int offset[]={0,grid.pitch+5,bottom/2,bottom};
        for(int k=0;k<4;++k){
            int y=offset[k],first=grid.first(y),last=grid.last(y,count);
            assert(first>=0&&last-first<=shelf::MaxCells&&last<=count);
            if(first>0)assert(grid.cell(first-1).bottom()<=y);
            if(last<count)assert(grid.cell(last).y>=y+grid.area.h);
            for(int i=first;i<last;++i){
                Box b=grid.cell(i);
                assert(b.x>=0&&b.end()<=grid.area.w&&b.y>=grid.hero.bottom());
                if(i)assert(!overlaps(b,grid.cell(i-1)));
                if(i>=grid.cols)assert(!overlaps(b,grid.cell(i-grid.cols)));
            }
        }
    }
}
static void browserChecks(){
    shelf::Grid grid;
    for(int style=0;style<4;++style){
        grid.arrange(1440,1440,style,false,false,false);
        int y=0;
        for(int i=0;i<1200;++i){
            y=grid.reveal(y,i);
            assert(grid.cell(i).y>=y&&grid.cell(i).bottom()<=y+grid.area.h);
            assert(grid.first(y)<=i&&grid.last(y,1200)>i);
        }
        assert(grid.reveal(y,0)==0);
    }
    unsigned char jpg[]={255,216,255,224,0,3,0,255,192,0,8,8,1,14,1,224,3,255,217};
    assert(shelf::thumbnail(jpg,sizeof(jpg)));
    for(int len=0;len<int(sizeof(jpg));++len)assert(!shelf::thumbnail(jpg,len));
    jpg[15]=225;assert(!shelf::thumbnail(jpg,sizeof(jpg)));
    puts("PASS continuous feed, selection and JPEG bounds");
}
static void screen(int w,int h,bool print){
    Plan p;p.arrange(w,h);
    p.watch();
    int ratios[][2]={{16,9},{9,16},{4,3},{1,1}};
    for(int i=0;i<4;++i){
        int a=ratios[i][0],b=ratios[i][1];
        Box fit=p.frame.fit(a,b);
        assert(fit.x>=p.frame.x&&fit.end()<=p.frame.end()&&fit.y>=p.frame.y&&fit.bottom()<=p.frame.bottom());
        assert(abs(fit.w*b-fit.h*a)<a+b);
        assert(abs(fit.x*2+fit.w-p.frame.x*2-p.frame.w)<=1);
        assert(abs(fit.y*2+fit.h-p.frame.y*2-p.frame.h)<=1);
    }
    assert(p.brand.w>=p.unit*7);
    if(print)printf("%dx%d: %s, video area %dx%d, action row height %d\n",w,h,
        p.wide?"wide":p.tall?"tall":"square",p.frame.w,p.frame.h,p.keys[Play].h);
}
static std::string file(const char *path){
    std::ifstream f(path,std::ios::binary);assert(f.good());
    return std::string((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
}
static void manifest(const std::string &s){
    ota::Info info;ota::Version old,same,newer;
    assert(info.parse(s.data(),s.size()));
    assert(old.parse("0.8.0.1")&&same.parse(info.version)&&newer.parse("2.0.0.1"));
    assert(info.next.compare(old)>0&&info.next.compare(same)==0&&info.next.compare(newer)<0);
    assert(!same.parse("0.2.0/")&&!same.parse("00.2.0.1")&&!same.parse("0.2.0.1\nx"));
    assert(!same.parse("0.2.0.99999999999999")&&!same.parse("0.2.0.1/../../x"));
    std::string tamper=s;
    tamper[15]='_';assert(!info.parse(tamper.data(),tamper.size()));
    tamper=s+"https://another.invalid\n";assert(!info.parse(tamper.data(),tamper.size()));
    tamper=s;tamper[tamper.find(info.hash)]='Z';assert(!info.parse(tamper.data(),tamper.size()));
    for(size_t i=0;i<s.size();++i)assert(!info.parse(s.data(),i));
    puts("PASS OTA manifest, numeric upgrades, invalid version, wrong identity, truncation and URL injection");
}
static void playerTests(){
    using namespace playback;
    assert(volume(80,true)==100&&volume(80,false)==80&&volume(0,true)==0&&volume(60,true)==60);
    Motion motion;
    assert(motion.update(1130,0,true,0));
    assert(motion.x(1440,560)==1440);
    for(int t=100;t<=2500;t+=100)assert(!motion.update(1130,t,true,t+20));
    assert(motion.update(1130,2500,false,2500));
    assert(motion.x(1440,560)==440&&!motion.update(1130,2500,false,3000));
    assert(motion.update(1130,2500,true,0));
    assert(!motion.update(1130,2600,true,100));
    assert(motion.update(1130,4550,true,200));
    assert(motion.update(7000,0,true,100));
    assert(sourceFor(0,0,true)==WaitForHead&&sourceFor(0,16,true)==Cached);
    assert(sourceFor(700000,16,true)==NewRange&&sourceFor(16,16,false)==NewRange);
    assert(sourceFor(HeaderBytes,HeaderBytes,true)==ContinueStream);
    assert(sourceFor(HeaderBytes,HeaderBytes,false)==NewRange);
    assert(sourceFor(0,HeaderBytes,false)==Cached);
    char encoded[128],plain[64];
    z_stream z;memset(&z,0,sizeof(z));
    assert(deflateInit2(&z,6,Z_DEFLATED,MAX_WBITS+16,8,Z_DEFAULT_STRATEGY)==Z_OK);
    char json[]="{\"code\":0}";
    z.next_in=(Bytef*)json;z.avail_in=sizeof(json)-1;
    z.next_out=(Bytef*)encoded;z.avail_out=sizeof(encoded);
    assert(deflate(&z,Z_FINISH)==Z_STREAM_END);
    int size=z.total_out;
    deflateEnd(&z);
    assert(wire::inflateJson(encoded,size,plain,64)==sizeof(json)-1);
    assert(!memcmp(json,plain,sizeof(json)-1));
    assert(wire::inflateJson(encoded,size,plain,3)==-1);
    assert(wire::inflateJson(encoded,size-1,plain,64)==-1);
    encoded[size-2]^=1;
    assert(wire::inflateJson(encoded,size,plain,64)==-1);
    puts("PASS motion cadence, pause, drift, seek, volume migration, prefix handoff and bounded gzip");
}
int main(int argc,char **argv){
    assert(!channel::testing(false,false,true)&&channel::testing(false,true,true));
    assert(channel::testing(true,false,true)&&!channel::testing(true,true,false));
    assert(!strcmp(channel::manifest(false),"stable.txt")&&!strcmp(channel::manifest(true),"latest.txt"));
    puts("PASS channel public, admin, preference, manifest");
    assert(offline::space(100,0,20000000,800)&&!offline::space(1,500,20000000,501));
    assert(!offline::space(0,0,100,30)&&offline::format("0000ftyp0000",12)&&!offline::format("",0));
    assert(offline::response(206,10,20,true)&&!offline::response(206,10,20,false)&&!offline::response(200,10,20,true));
    puts("PASS download resume, disk reserve, quota, MP4");
    for(int n=0;n<3;++n)for(int liked=0;liked<2;++liked){
        unsigned mask=action::allowed(n,2,liked,false);
        assert(bool(mask&(1<<action::Like))==!liked);
        assert(bool(mask&(1<<action::Coin))==(n<2));
        assert(bool(mask&(1<<action::Triple))==(!liked&&!n));
    }
    assert(!action::allowed(-1,1,true,true)&&!action::accepted(0,false,0)&&!action::accepted(200,true,-401));
    puts("PASS actions state + unknown and rejected results");
    playerTests();
    browserChecks();
    for(int w=480;w<=1600;w+=10)for(int h=480;h<=1600;h+=10){
        screen(w,h,false);browserScreen(w,h);
    }
    puts("PASS 127,690 feed and watch panel layouts");
    int sizes[][2]={{1440,1440},{720,720},{720,1280},{768,1280},{1280,720},{1280,768}};
    for(int i=0;i<6;++i)screen(sizes[i][0],sizes[i][1],true);
    int a,b;
    assert(wire::bv("BV1b7411N7P2")&&!wire::bv("BV1b7411N7P?"));
    assert(wire::cdn("upos-sz-mirrorcosov.bilivideo.com")&&!wire::cdn("upos-a.bilivideo.com.x")&&!wire::cdn("upos-e.e.bilivideo.com"));
    assert(wire::range("bytes=20-99",50,a,b)&&a==20&&b==49);
    assert(wire::range("bytes=0-",50,a,b)&&a==0&&b==49);
    assert(wire::range("bytes=-12",50,a,b)&&a==38&&b==49);
    const char *bad[]={"","bytes=-","bytes=2-1","bytes=-0","bytes=0-1,2-4","bytes=50-","bytes=3000000000-","bytes=a-b"};
    for(int i=0;i<8;++i)assert(!wire::range(bad[i],50,a,b));
    wire::Cue out[wire::Count];
    const char sample[]={10,7,16,8,24,1,58,1,65};
    assert(wire::comments(sample,sizeof(sample),0,out)&&out[0].len==1&&out[0].ms==8);
    assert(out[0].color==0xffffff&&out[0].mode==1);
    const char fixed[]={10,9,16,8,24,5,40,64,58,1,65};
    assert(wire::comments(fixed,sizeof(fixed),0,out)&&out[0].mode==5&&out[0].color==64);
    assert(!wire::comments(sample,sizeof(sample)-1,0,out));
    assert(wire::comments(sample,sizeof(sample),360000,out)&&out[0].len==0);
    puts("PASS 12769 layouts, media fit, range, BV, CDN and protobuf checks");
    if(argc>1)manifest(file(argv[1]));
    for(int i=2;i<argc;++i){
        std::string raw=file(argv[i]);
        assert(wire::comments(raw.data(),raw.size(),0,out));
        int count=0,first=-1;
        for(int j=0;j<wire::Count;++j)if(out[j].len){++count;if(first<0)first=out[j].ms;}
        printf("%s: %d comments, earliest %d ms\n",argv[i],count,first);
    }
}
