#include "Engine.h"
using namespace bb::multimedia;
void Engine::release(){
    if(!player)return;
    timer->stop();
    player->disconnect(this);
    player->stop();
    player->reset();
    delete player;player=0;timer=0;
}
void Engine::open(int id,QUrl source,QString window,QString group,int volume,int resume){
    release();
    generation=id;
    resumeAt=resume;
    player=new MediaPlayer(this);
    timer=new QTimer(player);
    connect(player,SIGNAL(playbackCompleted()),this,SLOT(end()));
    connect(player,SIGNAL(error(bb::multimedia::MediaError::Type,uint)),
            this,SLOT(error(bb::multimedia::MediaError::Type,uint)));
    connect(timer,SIGNAL(timeout()),this,SLOT(refresh()));
    player->setWindowId(window);
    if(!group.isEmpty())player->setWindowGroupId(group);
    MediaError::Type result=player->setVideoOutput(VideoOutput::PrimaryDisplay);
    if(result==MediaError::None)result=player->setSourceUrl(source);
    if(result==MediaError::None){
        player->setStatusInterval(100);
        player->setVolume(volume/100.0);
    }
    if(result==MediaError::None)result=player->play();
    if(result!=MediaError::None){error(result,0);return;}
    command(id,Volume,volume);
    timer->start(100);
    refresh();
}
void Engine::refresh(){
    if(!player)return;
    if(resumeAt>0&&(player->isSeekable()||player->position()>3000)){
        int ms=resumeAt;resumeAt=0;
        command(generation,Seek,ms);
    }
    emit snapshot(generation,int(player->mediaState()),int(player->position()),
                  int(player->duration()),player->videoDimensions(),
                  player->bufferStatus()==BufferStatus::Buffering);
}
void Engine::command(int id,int action,int value){
    if(!player||generation!=id)return;
    MediaError::Type result=MediaError::None;
    if(action==Pause){
        if(player->mediaState()==MediaState::Started)result=player->pause();
    }else if(action==Toggle){
        result=player->mediaState()==MediaState::Started?player->pause():player->play();
    }else if(action==Seek){
        resumeAt=0;
        if(!player->isSeekable()){emit issue(id,Seek,-1);return;}
        result=player->seekTime(value);
    }else if(action==Volume)result=player->setVolume(value/100.0);
    if(result!=MediaError::None)emit issue(id,action,int(result));
}
void Engine::end(){
    if(player&&sender()==player){timer->stop();emit completed(generation);}
}
void Engine::error(MediaError::Type code,unsigned int){
    if(code==MediaError::None||!player)return;
    timer->stop();
    emit issue(generation,-1,int(code));
}
