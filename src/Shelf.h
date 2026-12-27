#ifndef BILIBERRY_SHELF_H
#define BILIBERRY_SHELF_H
#include "Layout.h"
namespace shelf {
using layout::Box;
enum { MaxCells=9, MaxHistory=12, Batch=18 };
inline int min(int x,int y){return x<y?x:y;}
inline int max(int x,int y){return x>y?x:y;}
struct Grid {
    int width,height,u,gap,cols,rows,size;
    bool list;
    Box head[4],tabs[4],status,foot[4],area,hero,cell[MaxCells];
    void row(Box *buttons,int x,int y,int w,int h){
        int item=(w-3*gap)/4;
        for(int i=0;i<4;++i)buttons[i]=Box(x+i*(item+gap),y,item,h);
    }
    void arrange(int w,int h,int style,bool simple,bool feature,bool search){
        width=w;height=h;
        int s=min(w,h);
        bool wide=w*10>=h*13,tall=h*10>=w*13;
        u=s*(wide?41:tall?42:32)/1000;
        gap=max(4,s/90);
        int pad=gap*2, room=w-2*pad,bar=u*(wide?23:26)/10;
        int logo=room*37/100,btn=(room-logo-3*gap)/3;
        head[0]=Box(pad,gap,logo,bar);
        for(int i=1;i<4;++i)head[i]=Box(pad+logo+gap+(i-1)*(btn+gap),gap,btn,bar);
        row(tabs,pad,head[0].bottom()+gap,room,bar);
        row(foot,pad,h-bar-pad,room,bar);
        status=Box(pad,tabs[0].bottom()+gap,room,search?bar+gap:u*15/10);
        int top=status.bottom()+gap;
        area=Box(pad,top,room,foot[0].y-gap-top);
        hero=Box();
        if(feature){
            hero=Box(pad,top,room,area.h*46/100);
            top=hero.bottom()+gap;
        }
        list=simple||style==0;
        cols=list?1:style==1?2:3;
        rows=feature?3:list?(wide?4:tall?7:5):style==3?3:2;
        size=rows*cols;
        int cw=(room-(cols-1)*gap)/cols,ch=(area.bottom()-top-(rows-1)*gap)/rows;
        for(int i=0;i<size;++i)cell[i]=Box(pad+(i%cols)*(cw+gap),top+(i/cols)*(ch+gap),cw,ch);
    }
};
// The selection is a batch-relative item index. Rotation and layout switches
// leave it untouched, so the same item stays on screen even if page sizes vary.
enum Flip { Stay, Repaint, FetchPrevious, FetchNext };
inline int first(int pick,int size){return pick/size*size;}
inline Flip turn(int &pick,int count,int size,int batch,bool more,int dir){
    int dest=first(pick,size)+dir*size;
    if(dest<0)return batch>1?FetchPrevious:Stay;
    if(dest>=count)return more?FetchNext:Stay;
    pick=dest;
    return Repaint;
}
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
