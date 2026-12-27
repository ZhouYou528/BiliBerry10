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
enum Action { Local, Input, Backward, Play, Forward, Previous, Part, Next,
              Quieter, Comments, Louder, Update, Actions };
struct Plan {
    int w,h,unit,gap,inset;
    bool wide,tall;
    Box logo,brand,frame,track,time,state,title,detail,keys[Actions];
    void row(int x,int y,int width,int height,int first,int middle){
        int side=(width-middle-2*gap)/2;
        keys[first]=Box(x,y,side,height);
        keys[first+1]=Box(x+side+gap,y,middle,height);
        keys[first+2]=Box(x+side+middle+2*gap,y,side,height);
    }
    void arrange(int width,int height){
        w=width;h=height;
        wide=w*10>=h*13;
        tall=h*10>=w*13;
        // A square display reserves most of its height for the picture. On a
        // phone in landscape the video and controls sit next to one another.
        int s=w<h?w:h;
        unit=s*(wide?43:tall?41:31)/1000;
        gap=s/85;inset=s/36;
        int bar=s*(wide?14:tall?13:8)/100;
        int cap=bar-2*gap;
        logo=Box(inset,2*gap,bar-4*gap,bar-4*gap);
        int headerUnit=tall?s*35/1000:unit;
        int k=headerUnit*5;
        keys[Input]=Box(w-inset-k,gap,k,cap);
        keys[Local]=Box(w-inset-2*k-gap,gap,k,cap);
        keys[Update]=Box(keys[Local].x-4*headerUnit-gap,gap,4*headerUnit,cap);
        brand=Box(logo.end()+gap,0,keys[Update].x-logo.end()-2*gap,bar);
        int left=wide?w*62/100:w;
        int x=wide?left+inset:inset;
        int room=w-x-inset;
        int bh=wide?(h-bar-inset-2*gap)*18/100:tall?s*125/1000:s*74/1000;
        int base=h-inset-3*bh-2*gap;
        if(wide||tall){
            row(x,base,room,bh,Backward,room*41/100);
            row(x,base+bh+gap,room,bh,Previous,room*41/100);
            row(x,base+2*(bh+gap),room,bh,Quieter,room*41/100);
        }else{
            base+=bh+gap;
            int fourth=(room-3*gap)/4;
            row(x,base,room-fourth-gap,bh,Backward,fourth);
            keys[Comments]=Box(x+room-fourth,base,fourth,bh);
            int edge=room*16/100;
            int y=base+bh+gap;
            row(x,y,room-2*(edge+gap),bh,Previous,room*26/100);
            keys[Quieter]=Box(x+room-2*edge-gap,y,edge,bh);
            keys[Louder]=Box(x+room-edge,y,edge,bh);
        }
        int line=unit*15/10;
        int top=wide?bar+(base-bar-line*2)/2:base-line*2-gap;
        title=Box(x,top,room,line);
        detail=Box(x,top+line,room,line);
        int bottom=wide?h-gap:top-gap;
        int th=unit*18/10;
        int avail=left-2*inset;
        frame=Box(0,bar,left,bottom-bar-th-line);
        track=Box(inset,frame.bottom(),avail,th);
        time=Box(inset,track.bottom(),avail*45/100,line);
        state=Box(time.end(),time.y,avail-time.w,line);
    }
};
}
#endif
