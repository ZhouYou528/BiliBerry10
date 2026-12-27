#ifndef BILI_CHANNEL_H
#define BILI_CHANNEL_H
namespace channel {
// Test packages have always tracked latest.txt. A public release defaults
// to stable.txt even when it upgrades an existing development install.
inline bool testing(bool development,bool admin,bool preference){
    return (development||admin)&&preference;
}
inline const char *manifest(bool beta){return beta?"latest.txt":"stable.txt";}
}
#endif
