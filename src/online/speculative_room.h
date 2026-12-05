#pragma once
#include "terrain_cache.h"

namespace drmission {
enum class DoorFallback {
    None, Closed, UnknownLink, TerrainPending, HostBlocked, RetryBlocked
};
struct DoorCandidate {
    const TerrainLink *link=nullptr;
    DoorFallback reason=DoorFallback::UnknownLink;
};
inline DoorCandidate speculative_link(const TerrainCache &cache,const Frame &frame,const DoorIntent &intent,bool ready){
    if(frame.epoch!=cache.epoch || frame.room!=intent.room || !intent.id)return {};
    for(unsigned i=0;i<frame.door_count;++i){
        const auto &site=frame.doors[i];
        if(frame.left+site.column!=intent.x || frame.top+site.row!=intent.y)continue;
        if(site.flags!=DoorEnterable)return {nullptr,DoorFallback::Closed};
        const auto *link=cache.link(intent.room,intent.x,intent.y,frame.links_digest);
        if(!link || link->facing!=site.facing)return {};
        if(!cache.ready(link->destination))return {nullptr,DoorFallback::TerrainPending};
        if(!ready)return {nullptr,DoorFallback::HostBlocked};
        return {link,DoorFallback::None};
    }
    return {};
}
enum class DoorDecision { Wait, Confirm, Refused, Timeout, OtherRoom };
struct SpeculativeRoom {
    static constexpr uint32_t AckGrace=3;
    static constexpr uint64_t LimitUs=300000;
    DoorIntent intent{};
    uint32_t epoch=0,seq=0,source_frame=0,source_links_digest=0,confirmed_frame=0;
    uint8_t destination=0;
    uint64_t started_us=0;
    float dx=0,dy=0;

    bool active()const{return seq!=0;}
    bool waiting()const{return active()&&!confirmed_frame;}
    bool start(const Frame &frame,const DoorIntent &door,const TerrainLink &link,uint32_t input_seq,uint64_t now_us,int8_t x,int8_t y){
        if(active() || !input_seq || !door.id)return false;
        intent=door;epoch=frame.epoch;seq=input_seq;source_frame=frame.number;
        source_links_digest=frame.links_digest;destination=link.destination;started_us=now_us;
        dx=x/127.f;dy=y/127.f;
        const float mag=std::sqrt(dx*dx+dy*dy);
        if(mag>1.f){dx/=mag;dy/=mag;}
        return true;
    }
    bool expired(uint64_t now_us)const{return waiting() && now_us>=started_us && now_us-started_us>=LimitUs;}
    DoorDecision observe(const PlayerMotion &motion,unsigned seat,uint64_t now_us){
        if(expired(now_us))return DoorDecision::Timeout;
        if(!waiting() || motion.epoch!=epoch || motion.frame<source_frame || seat>=4 ||
           !(motion.mask&(1u<<seat)) || !(motion.own.flags&OwnPresent))return DoorDecision::Wait;
        if(motion.room!=intent.room){
            if(motion.frame==source_frame)return DoorDecision::Wait;
            if(motion.room!=destination)return DoorDecision::OtherRoom;
            confirmed_frame=motion.frame;
            return DoorDecision::Confirm;
        }
        if(motion.input_ack>=seq && motion.input_ack-seq>=AckGrace &&
           !touches_door(motion.own.x,motion.own.y,dx,dy,intent.x,intent.y,16.f))
            return DoorDecision::Refused;
        return DoorDecision::Wait;
    }
    bool matches(const Frame &f,const Actor &a)const{
        return active() && f.epoch==epoch && !f.spectator && a.room==destination &&
               a.id==intent.id && a.generation==intent.generation && a.seat==f.seat;
    }
    template<class Restore> void cancel(bool restore,Restore rollback){
        if(waiting()&&restore)rollback();
        *this={};
    }
    bool proof_matches(uint32_t link_digest)const{return link_digest && link_digest==source_links_digest;}
};
}
