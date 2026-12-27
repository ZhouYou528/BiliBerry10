#ifndef BILI_ACTIONS_H
#define BILI_ACTIONS_H
namespace action {
enum Kind { Like,Unlike,Coin,Both,Triple,Folder,Add,Remove,Later,Queue,Unqueue,Follow,Unfollow,Reply,Next };
inline unsigned allowed(int coins,int cap,bool liked,bool saved){
    if(coins<0||coins>2||cap<1||cap>2)return 0;
    unsigned flags=(1u<<(liked?Unlike:Like))|(1u<<Folder)|(1u<<Later);
    if(coins<cap){
        flags|=1u<<Coin;
        if(!liked)flags|=1u<<Both;
        if(!liked&&!saved&&!coins&&cap==2)flags|=1u<<Triple;
    }
    return flags;
}
inline bool costs(int k){return k==Coin||k==Both||k==Triple;}
inline bool accepted(int http,bool parsed,int code){return http==200&&parsed&&code==0;}
}
#endif
