#include "Layout.h"
#include "UpdateInfo.h"
#include <assert.h>
#include <stdio.h>
#include <string>
#include <fstream>
#include <iterator>
using namespace layout;
static bool overlaps(Box a,Box b){
    return a.x<b.end()&&b.x<a.end()&&a.y<b.bottom()&&b.y<a.bottom();
}
static void screen(int w,int h,bool print){
    Plan p;p.arrange(w,h);
    Box rect[Actions+8]={p.logo,p.brand,p.frame,p.track,p.time,p.state,p.title,p.detail};
    for(int i=0;i<Actions;++i)rect[i+8]=p.keys[i];
    for(int i=0;i<Actions+8;++i){
        Box b=rect[i];
        assert(b.x>=0&&b.y>=0&&b.w>0&&b.h>0&&b.end()<=w&&b.bottom()<=h);
        for(int j=0;j<i;++j)assert(!overlaps(b,rect[j]));
    }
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
    assert(old.parse("0.1.0.2")&&same.parse(info.version)&&newer.parse("0.10.0.1"));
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
int main(int argc,char **argv){
    for(int w=480;w<=1600;w+=10)for(int h=480;h<=1600;h+=10)screen(w,h,false);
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
