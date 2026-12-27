#ifndef BILIBERRY_PLAYBACK_H
#define BILIBERRY_PLAYBACK_H
namespace playback {
enum { HeaderBytes=384*1024 };
enum Source { Cached, WaitForHead, ContinueStream, NewRange };
// A pending prefix read must never hold up a distant seek.
inline Source sourceFor(int offset,int size,bool pending){
    if(offset<size)return Cached;
    if(!pending)return NewRange;
    if(offset==HeaderBytes&&size==HeaderBytes)return ContinueStream;
    if(offset<HeaderBytes&&offset-size<=32768)return WaitForHead;
    return NewRange;
}
inline int volume(int saved,bool legacy){
    // 0.2.0.1 persisted the default even if the user never touched volume.
    if(legacy&&saved==80)return 100;
    return saved<0?0:saved>100?100:saved;
}
struct Motion {
    enum { Duration=5000 };
    int cue,origin;
    bool running;
    Motion():cue(-1),origin(0),running(false){}
    void clear(){cue=-1;running=false;}
    // Re-anchor on a different cue, pause, stall, seek or significant drift.
    // Normal player callbacks must not restart a compositor animation.
    bool update(int start,int age,bool moving,int elapsed){
        int error=age-origin-(running?elapsed:0);
        int tolerance=moving?260:0;
        if(start==cue&&moving==running&&error>=-tolerance&&error<=tolerance)return false;
        cue=start;origin=age;running=moving;return true;
    }
    float x(int area,int width,int duration=Duration)const{
        return area-(area+width)*float(origin)/duration;
    }
};
}
#endif
