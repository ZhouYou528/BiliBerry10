#ifndef BILIBERRY_GITHUB_H
#define BILIBERRY_GITHUB_H
#include <curl/curl.h>
#include <string.h>
namespace ota {
static const char origin[]="https://raw.githubusercontent.com/ZhouYou528/BiliBerry10/ota/";

// The BB10 SDK's libcurl 7.24 has no CURL_SSLVERSION_TLSv1_2.
// Leave protocol negotiation to OpenSSL, with only TLS 1.2 suites enabled
// on this device. Do not request CURL_SSLVERSION_TLSv1 (TLS 1.0 here).
struct Transfer {
    long http,verify;
    int limit,received;
    bool overflow;
    Transfer():http(0),verify(0),limit(0),received(0),overflow(false){}
    virtual ~Transfer(){}
    virtual void append(const char *p,int count)=0;
    virtual bool cancelled()=0;
    static size_t write(char *data,size_t size,size_t count,void *user){
        Transfer *job=static_cast<Transfer*>(user);
        if(!count||!size||job->cancelled())return 0;
        if(count>size_t(job->limit-job->received)/size){job->overflow=true;return 0;}
        job->received+=int(size*count);
        job->append(data,int(size*count));
        return size*count;
    }
    static int progress(void *user,double,double,double,double){
        return static_cast<Transfer*>(user)->cancelled()?1:0;
    }
    CURLcode runGet(const char *url,const char *ca,int maximum){
        if(!url||strncmp(url,origin,sizeof(origin)-1)||!ca||!*ca||maximum<1||maximum>16777216)
            return CURLE_BAD_FUNCTION_ARGUMENT;
        http=verify=received=0;limit=maximum;overflow=false;
        CURL *handle=curl_easy_init();
        if(!handle)return CURLE_FAILED_INIT;
        CURLcode error=CURLE_OK;
#define SETOPT(name,value) do { if(error==CURLE_OK)error=curl_easy_setopt(handle,CURLOPT_##name,value); } while(0)
        SETOPT(URL,url);
        SETOPT(PROTOCOLS,long(CURLPROTO_HTTPS));
        SETOPT(FOLLOWLOCATION,0L);
        SETOPT(NOSIGNAL,1L);
        SETOPT(CONNECTTIMEOUT_MS,8500L);
        SETOPT(TIMEOUT_MS,maximum==512?14000L:90000L);
        SETOPT(USERAGENT,"BiliBerry10/" APP_VERSION);
        SETOPT(HTTP_VERSION,long(CURL_HTTP_VERSION_1_1));
        SETOPT(CAINFO,ca);
        SETOPT(SSL_VERIFYPEER,1L);
        SETOPT(SSL_VERIFYHOST,2L);
        SETOPT(SSL_CIPHER_LIST,"ECDHE-RSA-AES128-GCM-SHA256:ECDHE-ECDSA-AES128-GCM-SHA256:"
                              "ECDHE-RSA-AES256-GCM-SHA384:ECDHE-ECDSA-AES256-GCM-SHA384");
        SETOPT(WRITEFUNCTION,&Transfer::write);
        SETOPT(WRITEDATA,this);
        SETOPT(NOPROGRESS,0L);
        SETOPT(PROGRESSFUNCTION,&Transfer::progress);
        SETOPT(PROGRESSDATA,this);
#undef SETOPT
        if(error==CURLE_OK)error=curl_easy_perform(handle);
        curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&http);
        curl_easy_getinfo(handle,CURLINFO_SSL_VERIFYRESULT,&verify);
        curl_easy_cleanup(handle);
        return error;
    }
};
}
#endif
