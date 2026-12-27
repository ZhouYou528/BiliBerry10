#ifndef BILIBERRY_UPDATE_INFO_H
#define BILIBERRY_UPDATE_INFO_H
#include "Wire.h"

// The manifest never supplies a URL or a path. The only accepted package
// location is the fixed repository and a canonical, four-part version.
namespace ota {
enum { MaxBytes=16*1024*1024 };
struct Version {
    int value[4];
    bool parse(const char *p){
        for(int i=0;i<4;++i){
            if((p[0]=='0'&&p[1]>='0'&&p[1]<='9')||!wire::decimal(p,value[i])||value[i]>65535)return false;
            if(i!=3&&*p++!='.')return false;
        }
        return !*p;
    }
    int compare(const Version &installed)const{
        for(int i=0;i<4;++i)if(value[i]!=installed.value[i])return value[i]-installed.value[i];
        return 0;
    }
};
struct Info {
    Version next;
    int bytes;
    char version[24],hash[65],note[193];
    bool parse(const char *p,int length){
        if(length<1||length>512||p[length-1]!='\n'||memchr(p,0,length))return false;
        static const char prefix[]="BiliBerry10/1\napp.biliberry.passportlab\n";
        if(length<=int(sizeof(prefix)-1)||memcmp(p,prefix,sizeof(prefix)-1))return false;
        const char *end=p+length;
        p+=sizeof(prefix)-1;
        char size[10];
        if(!field(p,end,version,sizeof(version))||!next.parse(version)||
           !field(p,end,size,sizeof(size))||!field(p,end,hash,sizeof(hash))||
           !field(p,end,note,sizeof(note))||p!=end||strlen(hash)!=64)return false;
        const char *n=size;
        if(*n=='0'||!wire::decimal(n,bytes)||*n||bytes<1024||bytes>MaxBytes)return false;
        return strspn(hash,"0123456789abcdef")==64;
    }
    static bool field(const char *&p,const char *end,char *dst,int cap){
        int used=0;
        while(p<end&&*p!='\n'){
            if(used>=cap-1||static_cast<unsigned char>(*p)<32)return false;
            dst[used++]=*p++;
        }
        if(p==end||!used)return false;
        ++p;dst[used]=0;return true;
    }
};
}
#endif
