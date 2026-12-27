#ifndef BILIBERRY_WIRE_H
#define BILIBERRY_WIRE_H
#include <string.h>

// Pure C++98 so the exact same parsers can be exercised on the build host.
namespace wire {
inline bool decimal(const char *&p, int &value) {
    if(*p<'0'||*p>'9')return false;
    value=0;
    while(*p>='0'&&*p<='9'){
        int n=*p++-'0';
        if(value>(2147483647-n)/10)return false;
        value=value*10+n;
    }
    return true;
}
inline bool range(const char *s,int total,int &lo,int &hi){
    if(total<=0 || strncmp(s,"bytes=",6))return false;
    s+=6;
    hi=total-1;
    if(*s=='-'){
        ++s;
        int tail;
        if(!decimal(s,tail)||!tail||*s)return false;
        lo=tail>=total?0:total-tail;
        return true;
    }
    if(!decimal(s,lo)||lo>=total||*s++!='-')return false;
    if(*s && !decimal(s,hi))return false;
    if(hi>=total)hi=total-1;
    return !*s&&lo<=hi;
}
inline bool bv(const char *s){
    if(strlen(s)!=12||s[0]!='B'||s[1]!='V')return false;
    for(int i=2;i<12;++i){
        char c=s[i];
        if(!(c>='A'&&c<='Z')&&!(c>='a'&&c<='z')&&!(c>='0'&&c<='9'))return false;
    }
    return true;
}
inline bool cdn(const char *host){
    if(!strcmp(host,"upos-hz-mirrorakam.akamaized.net"))return true;
    int n=int(strlen(host))-14;
    if(n<6||n>63||strncmp(host,"upos-",5)||strcmp(host+n,".bilivideo.com")||host[n-1]=='-')return false;
    for(int i=5;i<n;++i){
        char c=host[i];
        if(c!='-'&&!(c>='a'&&c<='z')&&!(c>='0'&&c<='9'))return false;
    }
    return true;
}
struct Cursor {
    const unsigned char *p,*end;
    bool var(unsigned &v,bool wide=false){
        v=0;
        for(int i=0;i<(wide?10:5) && p<end;++i){
            unsigned b=*p++;
            if((i==4&&!wide&&b>15)||(i==9&&b>1))return false;
            if(i<5)v|=(b&127)<<(7*i);
            if(b<128)return true;
        }
        return false;
    }
    bool block(Cursor &out){
        unsigned n;
        if(!var(n)||n>unsigned(end-p))return false;
        out.p=p; p+=n; out.end=p;
        return true;
    }
    bool skip(unsigned tag){
        if(tag<8)return false;
        unsigned v;
        Cursor tmp;
        switch(tag&7){
        case 0:return var(v,true);
        case 1:if(end-p<8)return false;p+=8;return true;
        case 2:return block(tmp);
        case 5:if(end-p<4)return false;p+=4;return true;
        default:return false;
        }
    }
};
// Keep a bounded timeline. Display density and filters are applied separately.
// Text references are valid only until the caller discards the response.
struct Cue { int ms,len; const char *text; unsigned color,mode; };
enum { Span=360000, Lane=2000, Count=Span/Lane };
inline bool comments(const char *buf,int length,int offset,Cue *out){
    if(length<0||length>1048576||offset<0||offset>2147483647-Span)return false;
    for(int i=0;i<Count;++i)out[i].len=0;
    const unsigned char *begin=reinterpret_cast<const unsigned char*>(buf);
    Cursor c={begin,begin+length};
    while(c.p<c.end){
        unsigned tag;
        if(!c.var(tag))return false;
        if(tag!=10){if(!c.skip(tag))return false;continue;}
        Cursor e,field={0,0};
        if(!c.block(e))return false;
        unsigned ms=0,mode=1,color=0xffffff;
        while(e.p<e.end){
            if(!e.var(tag))return false;
            if(tag==16){if(!e.var(ms))return false;}
            else if(tag==24){if(!e.var(mode))return false;}
            else if(tag==40){if(!e.var(color))return false;}
            else if(tag==58){if(!e.block(field))return false;}
            else if(!e.skip(tag))return false;
        }
        if(ms<unsigned(offset)||ms>=unsigned(offset+Span)||mode<1||mode>5||
           !field.p||field.p==field.end||field.end-field.p>256)continue;
        Cue &item=out[(ms-offset)/Lane];
        if(!item.len||item.ms>int(ms)){
            item.ms=int(ms);item.mode=mode;item.color=color&0xffffff;
            item.len=int(field.end-field.p);
            item.text=reinterpret_cast<const char*>(field.p);
        }
    }
    return true;
}
}
#endif
