#pragma once
#include "mission_wire.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace drmission {
// Local presentation only. Blends remote non-player actors (zombies, residents, props) across a pose
// history with an adaptive playout delay, clamped to [40, 150] ms:
//   ActorMotion stream live (a packet in the last 250 ms): the smaller of 1.5 x interval + jitter and 1.25 x interval + 2 x jitter;
//   otherwise (reliable scenes only):                      1.5 x scene interval + scene jitter.
// Poses come from committed reliable scenes and from the unreliable ActorMotion stream. A stream pose is
// applied only to an actor the committed scene has, with the same generation. A scene pose is not added
// for an actor whose last stream pose is from the same or a later host frame (the stream is newer; stream
// poses sent between scenes carry the last published frame number). Spawns, despawns, kind and identity
// always come from the scene. Never extrapolates.
struct RemoteInterpolation {
    static constexpr int History=8;
    static constexpr uint64_t MinDelayMs=40,MaxDelayMs=150,StreamLiveMs=250;
    static constexpr uint8_t NoAnim=0xff;
    struct Pose { int16_t x=0,y=0,z=0; uint8_t anim=NoAnim; uint64_t at=0; };
    struct Entry {
        uint32_t generation=0,motion_frame=0;
        uint8_t room=0,kind=0,count=0;
        uint64_t motion_at=0;
        Pose poses[History]{};
    };
    Entry entries[Capacity+1]{};
    uint32_t epoch=0,last_frame=0;
    uint8_t room=255,seat=255,spectator=255;
    uint64_t last_commit_at=0,scene_interval_ms=50,scene_jitter_ms=0;
    uint64_t last_motion_at=0,motion_interval_ms=33,motion_jitter_ms=0,last_now=0;
    unsigned motion_applied=0,motion_ignored=0;

    void reset(){
        memset(entries,0,sizeof(entries));
        epoch=0;last_frame=0;room=255;seat=255;spectator=255;
        last_commit_at=0;scene_interval_ms=50;scene_jitter_ms=0;
        last_motion_at=0;motion_interval_ms=33;motion_jitter_ms=0;last_now=0;
    }
    bool stream_live(uint64_t now)const{return last_motion_at&&now>=last_motion_at&&now-last_motion_at<=StreamLiveMs;}
    uint32_t current_delay_ms(uint64_t now)const{
        const uint64_t target=stream_live(now)?std::min((motion_interval_ms*3+1)/2+motion_jitter_ms,(motion_interval_ms*5+2)/4+2*motion_jitter_ms):(scene_interval_ms*3+1)/2+scene_jitter_ms;
        return uint32_t(std::clamp<uint64_t>(target,MinDelayMs,MaxDelayMs));
    }
    uint32_t current_delay_ms()const{return current_delay_ms(last_now);}
    static void add_pose(Entry &e,const Pose &p){
        if(e.count<History){e.poses[e.count++]=p;return;}
        memmove(e.poses,e.poses+1,sizeof(Pose)*(History-1));
        e.poses[History-1]=p;
    }
    static void estimate(uint64_t &last,uint64_t &interval,uint64_t &jitter,uint64_t now,uint64_t lo,uint64_t hi){
        if(last&&now>last){
            const uint64_t dt=std::clamp<uint64_t>(now-last,lo,hi);
            const uint64_t diff=dt>interval?dt-interval:interval-dt;
            jitter=(jitter*3+diff+2)/4;
            interval=(interval*7+dt*3+5)/10;
        }
        last=now;
    }
    // One ActorMotion packet arrived (call once per packet, before its poses).
    void note_motion_packet(uint64_t now){
        if(last_motion_at&&(now<last_motion_at||now-last_motion_at>350)){motion_interval_ms=33;motion_jitter_ms=0;last_motion_at=0;}
        estimate(last_motion_at,motion_interval_ms,motion_jitter_ms,now,10,200);
    }
    // One pose from ActorMotion. Unknown ids, other rooms or epochs and stale generations are ignored.
    bool push_motion(uint32_t ep,uint8_t rm,uint32_t fr,const ActorPose &p,uint64_t now){
        if(!last_frame||ep!=epoch||rm!=room||fr<last_frame||!p.id||p.id>Capacity){++motion_ignored;return false;}
        auto &e=entries[p.id];
        if(!e.count||(e.generation&0xffffu)!=p.generation||e.room!=rm){++motion_ignored;return false;}
        const Pose &last=e.poses[e.count-1];
        if(now<last.at)return false;
        // A jump of more than 32 px is a teleport: restart the history at the new pose.
        if(std::abs(p.x-last.x)>128||std::abs(p.y-last.y)>128||std::abs(p.z-last.z)>128)e.count=0;
        add_pose(e,{p.x,p.y,p.z,p.anim,now});
        e.motion_at=now;e.motion_frame=fr;++motion_applied;
        return true;
    }

    void commit(const Scene &scene,uint64_t now){
        const Frame &h=scene.header;
        if(!h.number)return;
        if(h.number==last_frame&&h.epoch==epoch&&h.room==room&&h.seat==seat&&h.spectator==spectator)return;
        const bool discontinuous=!last_frame||h.epoch!=epoch||h.room!=room||h.seat!=seat||
                                 h.spectator!=spectator||now<last_commit_at;
        if(discontinuous)memset(entries,0,sizeof(entries));
        // A long gap between scenes restarts the rate estimate; the stream may have kept poses current.
        if(discontinuous||(last_commit_at&&now-last_commit_at>350)){scene_interval_ms=50;scene_jitter_ms=0;last_commit_at=0;}
        estimate(last_commit_at,scene_interval_ms,scene_jitter_ms,now,20,200);
        bool seen[Capacity+1]{};
        for(int i=0;i<h.count;i++){
            const Actor &a=scene.actors[i];
            if(a.kind==1||!a.id||a.id>Capacity||a.room!=h.room)continue;
            seen[a.id]=true;
            auto &e=entries[a.id];
            if(!discontinuous&&e.count>0&&e.generation==a.generation&&e.room==a.room&&e.kind==a.kind){
                // The stream already has this actor at this frame or later; the scene's position is older.
                if(e.motion_at&&e.motion_frame>=h.number)continue;
                const Pose &last=e.poses[e.count-1];
                if(std::abs(a.x-last.x)<=128&&std::abs(a.y-last.y)<=128&&std::abs(a.z-last.z)<=128){
                    add_pose(e,{a.x,a.y,a.z,NoAnim,now});
                    continue;
                }
            }
            e={};
            e.generation=a.generation;e.room=a.room;e.kind=a.kind;e.count=1;
            e.poses[0]={a.x,a.y,a.z,NoAnim,now};
        }
        // Clear despawned or absent slots immediately so future ID reuse starts clean.
        for(int id=1;id<=Capacity;id++)if(!seen[id])entries[id]={};
        epoch=h.epoch;last_frame=h.number;room=h.room;seat=h.seat;spectator=h.spectator;
    }

    static void apply(Actor &shown,const Pose &p){
        shown.x=p.x;shown.y=p.y;shown.z=p.z;
        if(p.anim!=NoAnim){
            shown.facing=p.anim&1u;shown.step=(p.anim>>1)&3u;
            if(shown.kind==2)shown.pose=(p.anim>>3)&3u;
        }
    }
    Actor draw(const Actor &raw,const Scene &scene,bool enabled,uint64_t now){
        if(!enabled){if(last_frame)reset();return raw;}
        commit(scene,now);last_now=now;
        return sample(raw,now,current_delay_ms(now));
    }
    Actor sample(const Actor &raw,uint64_t now,uint64_t delay)const{
        if(raw.kind==1||!raw.id||raw.id>Capacity)return raw;
        const auto &e=entries[raw.id];
        if(!e.count||e.generation!=raw.generation||e.room!=raw.room||e.kind!=raw.kind)return raw;
        Actor shown=raw;
        if(e.count<2){
            // A single stream pose (after a teleport) is newer than the scene: show it.
            if(e.motion_at)apply(shown,e.poses[0]);
            return shown;
        }
        const uint64_t render_at=now>delay?now-delay:0;
        if(render_at<=e.poses[0].at){apply(shown,e.poses[0]);return shown;}
        const Pose &newest=e.poses[e.count-1];
        if(render_at>=newest.at){apply(shown,newest);return shown;}
        for(unsigned k=0;k+1<e.count;k++){
            const Pose &a=e.poses[k],&b=e.poses[k+1];
            if(render_at>=a.at&&render_at<=b.at){
                const uint64_t span=b.at>a.at?b.at-a.at:1;
                const float alpha=std::clamp(float(render_at-a.at)/float(span),0.f,1.f);
                apply(shown,a);
                shown.x=int16_t(std::lround(a.x+(b.x-a.x)*alpha));
                shown.y=int16_t(std::lround(a.y+(b.y-a.y)*alpha));
                shown.z=int16_t(std::lround(a.z+(b.z-a.z)*alpha));
                return shown;
            }
        }
        return raw;
    }
};

// Lightweight 4-seat smoother for remote teammates fed by 60 Hz unreliable PlayerMotion.
struct RemotePlayerInterp {
    struct Slot {
        uint32_t epoch=0;
        uint8_t room=255;
        int16_t prev_x=0,prev_y=0,prev_z=0;
        int16_t curr_x=0,curr_y=0,curr_z=0;
        uint64_t prev_at=0,curr_at=0;
        bool valid=false,has_prev=false;
    };
    // A teammate that fresh motion for the shown room no longer lists has left it (or is gone).
    // Hidden until motion lists it again or a scene newer than that motion commits.
    struct Departure { uint32_t epoch=0,frame=0;uint8_t room=255;bool active=false; };
    Slot slots[4]{};
    Departure departures[4]{};
    void reset(){memset(slots,0,sizeof(slots));for(auto &s:slots)s.room=255;for(auto &d:departures)d={};}
    void absent(uint32_t epoch,uint8_t room,unsigned seat,uint32_t frame){
        if(seat<4)departures[seat]={epoch,frame,room,true};
    }
    bool departed(const Actor &raw,uint32_t epoch,uint32_t shown_frame)const{
        if(raw.kind!=1||raw.seat>=4)return false;
        const auto &d=departures[raw.seat];
        return d.active&&d.epoch==epoch&&d.room==raw.room&&d.frame>=shown_frame;
    }
    void push(uint32_t epoch,uint8_t room,unsigned seat,int16_t x,int16_t y,int16_t z,uint64_t now){
        if(seat>=4)return;
        if(departures[seat].epoch==epoch&&departures[seat].room==room)departures[seat]={};
        auto &s=slots[seat];
        if(s.valid&&s.epoch==epoch&&s.room==room&&now>=s.curr_at&&now-s.curr_at<=200&&
           std::abs(x-s.curr_x)<=128&&std::abs(y-s.curr_y)<=128&&std::abs(z-s.curr_z)<=128){
            if(x==s.curr_x&&y==s.curr_y&&z==s.curr_z){s.curr_at=now;return;}
            s.prev_x=s.curr_x;s.prev_y=s.curr_y;s.prev_z=s.curr_z;s.prev_at=s.curr_at;
            s.curr_x=x;s.curr_y=y;s.curr_z=z;s.curr_at=now;s.has_prev=true;
        }else{
            s={epoch,room,x,y,z,x,y,z,now,now,true,false};
        }
    }
    Actor draw(const Actor &raw,uint32_t epoch,bool enabled,uint64_t now)const{
        if(!enabled||raw.kind!=1||raw.seat>=4)return raw;
        const auto &s=slots[raw.seat];
        if(!s.valid||!s.has_prev||s.epoch!=epoch||s.room!=raw.room)return raw;
        const uint64_t span_ms=std::clamp<uint64_t>(s.curr_at>s.prev_at?s.curr_at-s.prev_at:18,16,60);
        const float elapsed=now>=s.curr_at?float(now-s.curr_at):0.f;
        const float alpha=std::clamp(elapsed/float(span_ms),0.f,1.f);
        Actor out=raw;
        out.x=int16_t(std::lround(s.prev_x+(s.curr_x-s.prev_x)*alpha));
        out.y=int16_t(std::lround(s.prev_y+(s.curr_y-s.prev_y)*alpha));
        out.z=int16_t(std::lround(s.prev_z+(s.curr_z-s.prev_z)*alpha));
        return out;
    }
};
}
