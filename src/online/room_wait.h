#pragma once
#include "mission_wire.h"

namespace drmission {
// Guest presentation only. One lease per departure, including any newer
// destination observed before the old room is confirmed again.
struct RoomWait {
    static constexpr uint64_t LimitMs=1000;
    uint32_t epoch=0,last_frame=0;
    uint8_t source=0,destination=0;
    bool waiting=false;
    uint64_t started_ms=0;

    void observe(const Frame &shown,unsigned seat,uint32_t e,uint32_t frame,uint8_t room,
                 bool owned,uint64_t now){
        if(!owned || !shown.number || shown.spectator || !seat || seat>3 || shown.seat!=seat ||
           e!=shown.epoch || frame<shown.number || room>=200)return;
        if(epoch!=e || source!=shown.room){
            *this={};epoch=e;source=destination=shown.room;
        }
        if(frame<last_frame || (frame==last_frame && room!=destination))return;
        last_frame=frame;destination=room;
        if(room==source){waiting=false;return;}
        if(!waiting){waiting=true;started_ms=now;}
    }
    void commit(const Frame &shown){
        if(shown.spectator || shown.epoch!=epoch || shown.room!=source){*this={};return;}
        // A later full or delta in the original room authoritatively cancels a refused crossing.
        if(waiting && shown.number>last_frame){waiting=false;destination=source;last_frame=shown.number;}
    }
    bool covered(const Frame &shown,uint64_t now)const{
        return waiting && !shown.spectator && shown.epoch==epoch && shown.room==source &&
               now>=started_ms && now-started_ms<LimitMs;
    }
};
}
