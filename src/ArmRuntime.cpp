// Clang targets ARM EABI. The BB10 runtime exports the ISO C equivalents.
#include <string.h>
extern "C" void __aeabi_memclr4(void *p,size_t count){memset(p,0,count);}
extern "C" void __aeabi_memclr8(void *p,size_t count){memset(p,0,count);}
extern "C" void __aeabi_memcpy4(void *dst,const void *src,size_t count){memcpy(dst,src,count);}
