#ifndef BILIBERRY_INFLATE_H
#define BILIBERRY_INFLATE_H
#if defined(__QNXNTO__) && defined(__clang__)
// Clang supplies ::va_list while the QNX zlib header uses std::va_list.
#include <stdarg.h>
namespace std { using ::va_list; }
#endif
#include <zlib.h>
#include <string.h>
namespace wire {
// Both the network reply and the inflated JSON have independent size limits.
inline int inflateJson(const char *encoded,int length,char *output,int capacity){
    if(length<=0||capacity<=0)return -1;
    z_stream z;
    memset(&z,0,sizeof(z));
    if(inflateInit2(&z,MAX_WBITS+16)!=Z_OK)return -1;
    z.next_in=(Bytef*)encoded;z.avail_in=length;
    z.next_out=(Bytef*)output;z.avail_out=capacity;
    int result=inflate(&z,Z_FINISH);
    bool valid=result==Z_STREAM_END&&z.avail_in==0;
    int size=int(z.total_out);
    inflateEnd(&z);
    return valid?size:-1;
}
}
#endif
