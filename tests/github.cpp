// Offline checks by default. With a CA file and output path, also read the
// published manifest and its BAR through the same transfer code as BB10.
#include "GitHub.h"
#include "UpdateInfo.h"
#include <assert.h>
#include <stdio.h>
#include <fstream>
#include <string>
struct Probe : public ota::Transfer {
    std::string body;
    bool stop;
    Probe():stop(false){}
    void append(const char *p,int n){body.append(p,n);}
    bool cancelled(){return stop;}
    bool get(const char *ca,const std::string &path,int cap){
        std::string url=std::string(ota::origin)+path;
        CURLcode result=runGet(url.c_str(),ca,cap);
        printf("curl=%d HTTP=%ld verify=%ld bytes=%d\n",int(result),http,verify,received);
        return result==CURLE_OK&&verify==0&&http==200;
    }
};
int main(int argc,char **argv){
    assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);
    Probe p;
    char data[6]="hello";
    p.limit=4;
    assert(p.runGet("https://example.invalid/","root",12)==CURLE_BAD_FUNCTION_ARGUMENT);
    assert(Probe::write(data,2,2,&p)==4&&p.body=="hell");
    assert(Probe::write(data,1,1,&p)==0&&p.overflow&&p.received==4);
    p.stop=true;p.limit=100;
    assert(Probe::write(data,1,5,&p)==0&&Probe::progress(&p,0,0,0,0)==1);
    printf("PASS origin, size limit, cancellation\n");
    if(argc==3){
        Probe manifest,bar;
        assert(manifest.get(argv[1],"latest.txt",512));
        ota::Info info;assert(info.parse(manifest.body.data(),manifest.received));
        std::string version=info.version;
        assert(bar.get(argv[1],"v"+version+"/BiliBerry10-"+version+".bar",info.bytes));
        assert(bar.received==info.bytes&&bar.body.substr(0,4)=="PK\003\004");
        std::ofstream out(argv[2],std::ios::binary);
        out.write(bar.body.data(),bar.received);assert(out.good());
        printf("%s %s\n",info.version,info.hash);
    }
    curl_global_cleanup();
}
