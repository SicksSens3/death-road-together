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
// A straight approach can look in bounds on the predicted client while
// crowd movement already carried the host past the near tile edge. On a
// delayed link, defer the camera only. Never alter the input or widen a door.
inline bool door_preview_aligned(const DoorIntent &door,uint8_t facing,float x,float y,
                                  int8_t ix,int8_t iy,const OwnMotion &own,unsigned rtt){
    if(rtt<=250)return true;
    const bool vertical=(facing&1)==0;
    const float center=16.f*(vertical?door.x:door.y)+8.f;
    const float local=(vertical?x:y)-center,host=(vertical?own.x:own.y)-center;
    const float side=float(vertical?ix:iy)/127.f;
    // On a slow link the extended 16 px intent can point into one door
    // while a diagonal turn or crowd contact sends the body into another.
    // Still send that intent. Wait for the usual 10 px approach before
    // moving the camera, and require a plausible lateral starting point.
    if(std::abs(side)>.2f){
        const float along=vertical?y:x;
        const float tile=16.f*(vertical?door.y:door.x);
        const float gap=facing==0||facing==3?along-(tile+16.f):tile-along;
        if(gap>10.f||std::abs(local)>=8.f)return false;
        // An older host sample may still be outside the tile while
        // the current body is already aligned. Only allow that difference
        // for a converging ray, bounded to 1.5 tiles of lateral travel.
        if(std::abs(host)>=8.f&&(std::abs(host-local)>24.f||
            side*local>0.f||side*host>=0.f))return false;
    }
    // Do not hide a deliberate diagonal approach aimed back into the tile.
    if(side*host<0.f&&std::abs(side)>.2f)return true;
    if(std::abs(host)>=7.f || std::abs(local)>=7.f)return false;
    return !(std::abs(local)>2.f && std::abs(host)>2.f && local*host>0.f);
}
enum class DoorDecision { Wait, Confirm, Refused, Timeout, OtherRoom };
// A single low heartbeat can understate the return trip through a busy
// doorway. Remember a few recent crossings in this mission only. Budget one
// scene for a fluctuating slow link, then keep the original hard cap. This
// changes the initial prediction deadline only, never a lease in flight.
struct DoorTiming {
    struct Sample { uint64_t at=0; uint32_t rtt=0; };
    Sample samples[5]{};
    uint32_t epoch=0;
    unsigned cursor=0;
    uint32_t estimate(uint32_t ep,uint64_t now,uint32_t rtt){
        if(epoch!=ep){*this={};epoch=ep;}
        rtt=std::min(rtt,1000u);
        samples[cursor]={now,rtt};
        cursor=(cursor+1)%5;
        if(rtt<=250)return rtt;
        unsigned high=rtt,low=rtt;
        for(const auto &s:samples)if(s.at&&now>=s.at&&now-s.at<=4000000&&s.rtt>250){
            high=std::max(high,s.rtt);low=std::min(low,s.rtt);
        }
        if(high-low<16)return rtt;
        return std::min(rtt+150u,high+50u);
    }
};
struct SpeculativeRoom {
    static constexpr uint32_t AckGrace=3;
    static constexpr uint64_t MinLimitUs=300000,MaxLimitUs=1000000;
    static constexpr uint64_t ApplyAndReplyUs=250000;
    DoorIntent intent{};
    uint32_t epoch=0,seq=0,source_frame=0,source_links_digest=0,confirmed_frame=0;
    uint8_t destination=0,facing=0;
    uint64_t started_us=0,limit_us=MinLimitUs;
    float dx=0,dy=0;
    bool extended=false,slow=false;
    uint32_t extension_ack=0;
    // Presentation only. The living mask can retire the survivor one scene
    // before the spectator camera arrives. Keep only an already visible
    // destination during that gap, never control, prompts or a longer lease.
    uint64_t retired_us=0;
    // No remaining seat can supply a new spectator view. A prediction
    // still waiting on the final survivor should yield to the death camera
    // as soon as its authoritative living mask arrives.
    bool final_retirement(uint32_t ep,int living)const{
        return active()&&epoch==ep&&living==0;
    }
    bool spectator_gap(uint32_t ep,bool drawn,bool retired,uint64_t now){
        if(!retired||!drawn||!active()||epoch!=ep||expired(now))return false;
        if(!retired_us)retired_us=now;
        return now>=retired_us&&now-retired_us<50000;
    }

    bool active()const{return seq!=0;}
    bool waiting()const{return active()&&!confirmed_frame;}
    // An input that can take this door: the host crosses only on a tick whose clamped input points into it.
    bool toward(int8_t x,int8_t y)const{
        float ix=x/127.f,iy=y/127.f;const float mag=std::sqrt(ix*ix+iy*iy);
        if(mag>1.f){ix/=mag;iy/=mag;}
        return toward_door(ix,iy,facing);
    }
    bool start(const Frame &frame,const DoorIntent &door,const TerrainLink &link,uint32_t input_seq,uint64_t now_us,
               int8_t x,int8_t y,uint32_t round_trip_ms=0){
        if(active() || !input_seq || !door.id)return false;
        retired_us=0;extended=false;slow=round_trip_ms>=500;extension_ack=0;confirmed_frame=0;intent=door;epoch=frame.epoch;seq=input_seq;source_frame=frame.number;facing=link.facing;
        source_links_digest=frame.links_digest;destination=link.destination;started_us=now_us;
        // The input travels to the host before its confirming motion or scene travels back.
        limit_us=std::clamp(uint64_t(round_trip_ms)*1000+ApplyAndReplyUs,MinLimitUs,MaxLimitUs);
        dx=x/127.f;dy=y/127.f;
        const float mag=std::sqrt(dx*dx+dy*dy);
        if(mag>1.f){dx/=mag;dy/=mag;}
        return true;
    }
    // Still at the doorway: within reach of the predicted door tile or of either neighbour across the doorway.
    // At a double door the seam between two door tiles is a fraction of a pixel, so the host can take the
    // neighbouring tile of the same doorway a few ticks later; its own crossing then decides.
    bool at_door(const PlayerMotion &motion,float reach=16.f)const{
        if(touches_door(motion.own.x,motion.own.y,dx,dy,intent.x,intent.y,reach))return true;
        const bool across=std::fabs(dy)>=std::fabs(dx);
        for(int s=-1;s<=1;s+=2){
            const int nx=int(intent.x)+(across?s:0),ny=int(intent.y)+(across?0:s);
            if(nx>=0 && ny>=0 && touches_door(motion.own.x,motion.own.y,dx,dy,unsigned(nx),unsigned(ny),reach))return true;
        }
        return false;
    }
    bool expired(uint64_t now_us)const{return waiting() && now_us>=started_us && now_us-started_us>=limit_us;}
    // Slow links sometimes report the approach just outside normal reach
    // before delivering the crossing. An extra 10 px (one native probe)
    // qualifies for waiting only. Never change which tile is enterable.
    void allow_door_reply(const PlayerMotion &motion,uint64_t now_us,bool heading){
        if(!heading||now_us<started_us||expired(now_us))return;
        const bool late=now_us-started_us>=limit_us-100000;
        // A short native input stall can leave the host at the door with
        // the last pre-crossing ack. One new motion close to that door
        // buys one reply window. Never grant this on silence or after expiry.
        if(motion.input_ack<seq){
            if(late&&!extended&&limit_us<500000&&motion.frame>source_frame&&motion.input_ack&&
               seq-motion.input_ack<=AckGrace&&at_door(motion,26.f)){
                extended=true;limit_us+=125000;
            }
            return;
        }
        if(limit_us<=MinLimitUs)return;
        if(slow && at_door(motion,26.f)){
            // Require an advancing ack in the final window. Silence or a
            // replayed ack cannot extend the normal one-second ceiling.
            if(late && extension_ack && motion.input_ack>extension_ack){
                extended=true;
                limit_us=MaxLimitUs+300000;
                return;
            }
            extension_ack=std::max(extension_ack,motion.input_ack);
        }
        if(!late||extended||!at_door(motion))return;
        extended=true;
        limit_us=std::min(MaxLimitUs,limit_us+std::min<uint64_t>(200000,limit_us-ApplyAndReplyUs));
    }
    bool refused(const PlayerMotion &motion,uint64_t now_us,bool heading)const{
        if(motion.input_ack<seq||motion.input_ack-seq<AckGrace)return false;
        if(!heading)return true;
        // A source-room input ack does not reject a door. Even in the last
        // 100 ms of a delayed lease it can predate a crossing already made
        // by the host. Keep pointing inputs until the original deadline.
        // Turn-away, another room and an expired lease still decide at once.
        if(!extended&&limit_us>MinLimitUs&&!expired(now_us))return false;
        return !at_door(motion,limit_us>MaxLimitUs?26.f:16.f);
    }
    // heading: the input the host applied last (motion.input_ack), which drives its ticks until a newer one
    // arrives, or a newer input points into the door. Otherwise the host cannot cross before the player turns
    // back, so a survivor still standing at the door no longer keeps the visit waiting.
    DoorDecision observe(const PlayerMotion &motion,unsigned seat,uint64_t now_us,bool heading=true){
        if(expired(now_us))return DoorDecision::Timeout;
        if(!waiting() || motion.epoch!=epoch || motion.frame<source_frame || seat>=4 ||
           !(motion.mask&(1u<<seat)) || !(motion.own.flags&OwnPresent))return DoorDecision::Wait;
        if(motion.room!=intent.room){
            if(motion.frame==source_frame)return DoorDecision::Wait;
            if(motion.room!=destination)return DoorDecision::OtherRoom;
            confirmed_frame=motion.frame;
            return DoorDecision::Confirm;
        }
        allow_door_reply(motion,now_us,heading);
        if(refused(motion,now_us,heading))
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
    // A scene no newer than the source predates the crossing (a late reliable frame) and decides nothing.
    bool predates(const Frame &f)const{return active() && f.epoch==epoch && f.number<=source_frame;}
    // A return chained onto a forward crossing that may still be in flight. Until the host has crossed forward,
    // its motion still reports the return's destination (the room the forward crossing left), so that room
    // proves the return only when the motion is newer than the forward confirmation or the host has applied
    // the return's own input. Motion in the room crossed into decides as observe() does.
    DoorDecision observe_chained(const PlayerMotion &motion,unsigned seat,uint64_t now_us,bool forward_confirmed,uint32_t forward_frame,
                                 bool heading=true){
        if(expired(now_us))return DoorDecision::Timeout;
        if(!waiting() || motion.epoch!=epoch || seat>=4 ||
           !(motion.mask&(1u<<seat)) || !(motion.own.flags&OwnPresent))return DoorDecision::Wait;
        if(motion.room==destination){
            if((forward_confirmed && motion.frame>forward_frame) || motion.input_ack>=seq){
                confirmed_frame=motion.frame;
                return DoorDecision::Confirm;
            }
            return DoorDecision::Wait;
        }
        if(motion.room!=intent.room)return forward_confirmed?DoorDecision::OtherRoom:DoorDecision::Wait;
        allow_door_reply(motion,now_us,heading);
        if(refused(motion,now_us,heading))
            return DoorDecision::Refused;
        return DoorDecision::Wait;
    }
};
// After a crossing the native game skips the survivor's door checks for 5 ticks (0x448990 sets byte +0x64 to 5;
// a C5 host crossed back on the fifth tick after arriving). The guest steps once per host tick, so a return can
// cross on the fifth step after the crossing input at the earliest.
constexpr unsigned ReturnLockoutSteps=5;
// Rapid return: while a visit waits for its destination scene, confirmed or not, the door just crossed can be
// taken back once the native lockout has passed (steps: the guest's movement steps since the crossing input).
// The return link is a cached link of the room entered that leads to the source room, sits within two tiles of
// the arrival tile and arrives within two tiles of the forward door. The host's own door test picks the tile
// 10 px ahead along the clamped input direction, so the guest uses exactly that tile. From anywhere on the
// native push out of the arrival tile, 10 px back toward the door is still that door tile.
inline const TerrainLink *return_link(const TerrainCache &cache,const SpeculativeRoom &l,uint16_t entry_column,uint16_t entry_row,
                                      float px,float py,int8_t vx,int8_t vy,unsigned steps,DoorIntent &door){
    if(!l.active() || steps<ReturnLockoutSteps || !(vx||vy) || !l.intent.id || cache.epoch!=l.epoch ||
       !cache.ready(l.destination) || !cache.ready(l.intent.room))return nullptr;
    if(!(px>=0.f && py>=0.f && px<8192.f && py<8192.f))return nullptr;
    const auto &links=cache.rooms[l.destination].links;
    if(!links.digest || links.epoch!=l.epoch || links.room!=l.destination || links.count>TerrainLinkCap)return nullptr;
    float ix=vx/127.f,iy=vy/127.f;const float mag=std::sqrt(ix*ix+iy*iy);
    if(mag>1){ix/=mag;iy/=mag;}
    const int tx=int(std::floor((px+ix*10)/16)),ty=int(std::floor((py+iy*10)/16));
    auto paired=[](int ax,int ay,int bx,int by){return std::max(std::abs(ax-bx),std::abs(ay-by))<=2;};
    for(unsigned i=0;i<links.count;++i){
        const auto &e=links.entries[i];
        if(e.resolved!=1 || e.destination!=l.intent.room || int(e.column)!=tx || int(e.row)!=ty ||
           !paired(e.column,e.row,entry_column,entry_row) || !paired(e.entry_column,e.entry_row,l.intent.x,l.intent.y) ||
           !toward_door(ix,iy,e.facing))continue;
        door={l.intent.id,l.intent.generation,e.column,e.row,l.destination};
        return &e;
    }
    return nullptr;
}
}
