#ifndef BILIBERRY_LAYOUT_H
#define BILIBERRY_LAYOUT_H
namespace layout {
struct Box {
    int x,y,w,h;
    Box(int left=0,int top=0,int width=0,int height=0):x(left),y(top),w(width),h(height){}
    int bottom()const{return y+h;}
    int end()const{return x+w;}
    Box fit(int width,int height)const{
        if(width<1||height<1){width=16;height=9;}
        int a=w,b=h;
        if(w*height>h*width)a=h*width/height;
        else b=w*height/width;
        if(a<1)a=1;
        if(b<1)b=1;
        return Box(x+(w-a)/2,y+(h-b)/2,a,b);
    }
};
enum Action { MoreTools, AutoPlay, Backward, Play, Forward, Comments, FullMode, Actions,
              Local, Input, Previous, Part, Next, Quieter, Louder, Update };
struct Plan {
    int w,h,unit,gap,inset;
    bool wide,tall;
    Box logo,brand,frame,track,time,state,keys[Actions];
    void row(int x,int y,int width,int height,int first,int middle){
        int side=(width-middle-2*gap)/2;
        keys[first]=Box(x,y,side,height);
        keys[first+1]=Box(x+side+gap,y,middle,height);
        keys[first+2]=Box(x+side+middle+2*gap,y,side,height);
    }
    Box watch(){
        // Reserve the lower part of a square/portrait screen for the scrollable
        // panel. Rotate it beside the video on wider devices.
        int left=wide?w*61/100:w;
        int top=wide?brand.bottom():0,line=unit*15/10;
        int bh=unit*23/10,th=unit*16/10;
        int bottom=wide?h-inset:top+left*9/16+th+line+bh+gap;
        if(!wide&&bottom>h*83/100)bottom=h*83/100;
        int room=left-2*inset;
        frame=Box(0,top,left,bottom-top-bh-gap-line-th);
        track=Box(inset,frame.bottom(),room,th);
        time=Box(inset,track.bottom(),room*48/100,line);
        state=Box(time.end(),time.y,room-time.w,line);
        int fourth=(room-3*gap)/4;
        row(inset,bottom-bh,room-fourth-gap,bh,Backward,fourth);
        keys[Comments]=Box(left-inset-fourth,bottom-bh,fourth,bh);
        return wide?Box(left,top,w-left,h-top):Box(0,bottom+gap,w,h-bottom-gap);
    }
    void arrange(int width,int height){
        w=width;h=height;
        wide=w*10>=h*13;
        tall=h*10>=w*13;
        int s=w<h?w:h;
        unit=s*(wide?43:tall?41:31)/1000;
        gap=s/85;inset=s/36;
        int bar=s*(wide?14:tall?13:8)/100;
        int cap=bar-2*gap;
        logo=Box(inset,2*gap,bar-4*gap,bar-4*gap);
        int headerUnit=tall?s*35/1000:unit;
        int k=headerUnit*5;
        keys[AutoPlay]=Box(w-inset-k,gap,k,cap);
        keys[MoreTools]=Box(w-inset-2*k-gap,gap,k,cap);
        keys[FullMode]=Box(keys[MoreTools].x-4*headerUnit-gap,gap,4*headerUnit,cap);
        brand=Box(logo.end()+gap,0,keys[FullMode].x-logo.end()-2*gap,bar);
    }
};
}
#endif
