#ifndef BILIBERRY_SHELF_H
#define BILIBERRY_SHELF_H
#include "Layout.h"
namespace shelf {
using layout::Box;
enum { MaxCells=30, MaxHistory=12, Batch=18 };
inline int min(int x,int y){return x<y?x:y;}
inline int max(int x,int y){return x>y?x:y;}
struct Grid {
    int width,height,u,gap,cols,pitch,offset,tileWidth;
    bool list;
    Box head[4],tabs[4],status,area,hero;
    void arrange(int w,int h,int style,bool simple,bool feature,bool search,bool embedded=false){
        width=w;height=h;
        int s=min(w,h);
        u=max(12,min(w*40/1000,max(s*36/1000,w*25/1000)));
        gap=max(4,w/94);
        int pad=gap*2,room=w-2*pad,bar=u*25/10;
        int logo=room*37/100,btn=(room-logo-3*gap)/3;
        head[0]=Box(pad,gap,logo,bar);
        for(int i=1;i<4;++i)head[i]=Box(pad+logo+gap+(i-1)*(btn+gap),gap,btn,bar);
        int y=embedded?0:head[0].bottom()+gap;
        for(int i=0;i<4;++i)tabs[i]=Box(pad+i*((room-3*gap)/4+gap),y,(room-3*gap)/4,bar);
        status=Box(pad,tabs[0].bottom()+gap,room,search?bar+gap:u*15/10);
        int top=embedded?tabs[0].bottom()+gap:status.bottom()+gap;
        area=Box(pad,top,room,max(1,h-top));
        list=simple||style==0||embedded;
        cols=list?1:style==1?2:3;
        tileWidth=(area.w-(cols-1)*gap)/cols;
        pitch=list?u*(simple?37:48)/10+gap:tileWidth*9/16+u*(style==3?31:43)/10+gap;
        // Leave one overscan row above the viewport even on tall compact grids.
        pitch=max(pitch,area.h/(MaxCells/cols-2)+1);
        hero=feature?Box(0,0,area.w,u*5):Box();
        offset=feature?hero.h+gap:0;
    }
    Box cell(int i)const{
        return Box((i%cols)*(tileWidth+gap),offset+(i/cols)*pitch,tileWidth,pitch-gap);
    }
    int end(int count)const{return offset+(count+cols-1)/cols*pitch;}
    int extent(int count)const{return max(area.h+1,end(count)+u*3);}
    int first(int y)const{return max(0,(y-offset)/pitch-1)*cols;}
    int last(int y,int count)const{return min(count,min(first(y)+MaxCells,max(0,(y+area.h-offset)/pitch+3)*cols));}
    bool nearEnd(int y,int count)const{return y+area.h+max(pitch*2,area.h/2)>=end(count);}
    int reveal(int y,int i)const{
        Box b=cell(i);
        return max(0,b.y<y?b.y:b.bottom()>y+area.h?b.bottom()-area.h:y);
    }
};
// Only hand bounded, resized JPEGs to the native image decoder.
inline bool thumbnail(const unsigned char *p,int n){
    if(n<10||n>196608||p[0]!=255||p[1]!=216||p[n-2]!=255||p[n-1]!=217)return false;
    int i=2;
    while(i+4<=n&&p[i++]==255){
        int marker=p[i++],len=p[i]*256+p[i+1];
        if(len<2||len>n-i)return false;
        if(marker==192||marker==194){
            if(len<8)return false;
            int h=p[i+3]*256+p[i+4],w=p[i+5]*256+p[i+6];
            return w>0&&w<=480&&h>0&&h<=480;
        }
        if(marker==218)return false;
        i+=len;
    }
    return false;
}
}
#endif
