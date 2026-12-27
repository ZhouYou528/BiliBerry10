#ifndef OFFLINE_POLICY_H
#define OFFLINE_POLICY_H
#include <string.h>
namespace offline {
inline bool format(const char *p,int n){return n>=12&&!memcmp(p+4,"ftyp",4);}
inline bool space(long long used,long long quota,long long available,long long missing){
    return used>=0&&missing>=0&&available>=missing+16777216LL&&
        (quota==0||quota>=used+missing);
}
inline bool response(int code,int start,int total,bool match){
    return start>=0&&start<total&&((code==206&&match)||(!start&&code==200));
}
}
#endif
