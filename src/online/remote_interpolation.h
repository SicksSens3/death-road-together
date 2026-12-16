#pragma once
#include "mission_wire.h"
#include "guest_anim.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace drmission {
// The actor record carries quarter pixels. Keep the renderer's fractional pose
// separately so high-refresh draws do not round back to the previous pose.
struct RenderPose {
    float x=0,y=0,z=0;
    bool blended=false;
    // Host tick of the sampled zombie body, including the interpolation fraction.
    // Local renderer data only. A zero tick is usable only when explicitly marked.
    uint32_t pose_tick=0;
    bool tick_valid=false;
    uint8_t phase=0;
    // RemotePlayerInterp only: the teammate's animation at the drawn time (one clock with its body).
    bool anim=false;
    double swing_ms=-1; // since the newest swing that started at or before the drawn time; -1: none seen
    uint32_t prop_left=0,prop_right=0;
    float prop_alpha=0;
#ifdef DRTC_ROAD_BENCH
    uint8_t phase_source=0;
    uint8_t gap_left=0,gap_right=0;
    uint32_t left_tick=0,right_tick=0;
    uint8_t left_phase=0,right_phase=0;
    uint8_t windup_span=0,windup_end=0,windup_offset=0;
    uint16_t windup_ms=0;
    bool windup_sparse=false;
#endif
};
// PlayerMotion's animation fields for one seat (anim: facing | step << 1; attack: attack_state bits).
struct PlayerAnim { uint8_t anim=0; uint16_t weapon=0; uint8_t attack=0; WeaponPose wield{}; PlayerAction action{}; };
// A carried prop uses delayed ActorMotion while the local carrier is predicted.
// Subtract the carrier at the prop's sample time, not its newest network pose.
// Only exact, recent samples can replace the usual latest-position fallback.
struct CarrierHistory {
    struct Point { uint32_t tick=0; Position p{}; };
    Point samples[8]{};
    uint32_t epoch=0,generation=0;
    uint16_t id=0;
    uint8_t room=0,seat=0;
    unsigned count=0;
    uint64_t last_us=0;
    uint32_t released_tick=0;
    bool released=false;
    bool matches(uint32_t ep,const Actor &a)const{
        return epoch==ep&&room==a.room&&seat==a.seat&&id==a.id&&generation==a.generation;
    }
    void observe(const PlayerMotion &m,const Actor *owner,uint64_t now){
        if(!owner||owner->seat>=4||owner->room!=m.room||!(m.mask&(1u<<owner->seat))||
           !(m.own.flags&OwnPresent)){
            count=0;released=false;return;
        }
        if(!matches(m.epoch,*owner)||now<last_us||now-last_us>100000||
           (count&&m.tick-samples[0].tick>6)){
            count=0;released=false;
        }
        if(!(m.own.flags&OwnCarrying)){
            if(count&&m.tick!=samples[0].tick){
                released_tick=m.tick;released=true;last_us=now;
            }
            count=0;return;
        }
        released=false;
        epoch=m.epoch;generation=owner->generation;id=owner->id;
        room=m.room;seat=owner->seat;last_us=now;
        if(!count||m.tick!=samples[0].tick){
            count=std::min(count+1,8u);
            for(unsigned i=count-1;i;i--)samples[i]=samples[i-1];
        }
        samples[0]={m.tick,m.positions[seat]};
    }
    bool sample(uint32_t ep,const Actor &owner,const RenderPose &pose,float &x,float &y)const{
        if(!count||!matches(ep,owner)||pose.prop_right-pose.prop_left>6||
           samples[0].tick-pose.prop_left>6)return false;
        const Position *a=nullptr,*b=nullptr;
        for(unsigned i=0;i<count;++i){
            if(samples[i].tick==pose.prop_left)a=&samples[i].p;
            if(samples[i].tick==pose.prop_right)b=&samples[i].p;
        }
        if(!a||!b)return false;
        const auto u=pose.prop_alpha;
        const float px=(a->x+(b->x-a->x)*u)*.25f,py=(a->y+(b->y-a->y)*u)*.25f;
        if(std::abs(px-x)>8.f||std::abs(py-y)>8.f)return false;
        x=px;y=py;return true;
    }
};
struct CarWheelPlayback {
    uint32_t epoch=0,generation=0;
    uint16_t id=0;
    uint64_t last_arrival=0;
    int64_t clock_offset=0,played_tick=-1;
    uint32_t display_tick=0;
    CarWheelHistory history{};
    void push(uint32_t ep,uint32_t gen,const ActorPose &car,const CarWheelHistory &w,uint64_t now){
        // A lower offset represents a packet with less network queueing. Keep it
        // for the current arrival, so jitter does not change the wheel cadence.
        const int64_t offset=int64_t(now)*60-int64_t(w.tick)*1000;
        if(ep!=epoch||car.id!=id||gen!=generation||now<last_arrival||now-last_arrival>350||w.tick<history.tick){
            clock_offset=offset;played_tick=-1;
        }else clock_offset=std::min(clock_offset,offset);
        epoch=ep;id=car.id;generation=gen;last_arrival=now;history=w;
    }
    unsigned frame(const Actor &car,uint32_t ep,uint64_t render_at,uint32_t local_tick,uint32_t &native_tick){
        native_tick=0;
        if(!history.count||ep!=epoch||car.id!=id||car.generation!=generation)return car.step;
        const int64_t target=(int64_t(render_at)*60-clock_offset)/1000;
        const int64_t oldest=int64_t(history.tick)-history.count+1;
        if(target<oldest||target>int64_t(history.tick)+3){played_tick=-1;return car.step;}
        // The position delay can change a few milliseconds between renders. Within that
        // buffer, play one native tick per game tick so a short wheel frame is not skipped.
        const int64_t next=played_tick+uint32_t(local_tick-display_tick);
        const bool continuous=played_tick>=0&&next>=oldest&&std::abs(next-target)<=3;
        played_tick=std::clamp<int64_t>(continuous?next:target,oldest,history.tick);
        display_tick=local_tick;native_tick=uint32_t(played_tick);
        return 1u+((history.bits>>(history.tick-native_tick))&1u);
    }
};
template<typename Pose>
inline void interpolate_pose(Actor &actor,const Pose &a,const Pose &b,double alpha,RenderPose *render){
    const double x=a.x+(b.x-a.x)*alpha,y=a.y+(b.y-a.y)*alpha,z=a.z+(b.z-a.z)*alpha;
    actor.x=int16_t(std::lround(x));actor.y=int16_t(std::lround(y));actor.z=int16_t(std::lround(z));
    if(render)*render={float(x*.25),float(y*.25),float(z*.25),true};
}
// Local presentation only. Blends remote non-player actors (zombies, residents, props) across a pose
// history with an adaptive playout delay, clamped to [25, 150] ms:
//   ActorMotion stream live (a packet in the last 250 ms): the smaller of 1.5 x interval + jitter and 1.25 x interval + 2 x jitter;
//   otherwise (reliable scenes only):                      1.5 x scene interval + scene jitter.
// Poses come from committed reliable scenes and from the unreliable ActorMotion stream. A stream pose is
// applied only to an actor the committed scene has, with the same generation. A scene pose is not added
// for an actor whose last stream pose is from the same or a later host frame (the stream is newer; stream
// poses sent between scenes carry the last published frame number). Spawns, despawns, kind and identity
// always come from the scene. Never extrapolates.
struct RemoteInterpolation {
    static constexpr int History=8;
    static constexpr uint64_t MinDelayMs=25,MaxDelayMs=150,StreamLiveMs=250;
    static constexpr uint8_t NoAnim=0xff;
    struct Pose { int16_t x=0,y=0,z=0; uint8_t anim=NoAnim; uint64_t at=0; uint32_t tick=0; uint8_t phase=0; };
    struct Entry {
        uint32_t generation=0,motion_frame=0,carrier_generation=0;
        uint16_t carrier=0;
        uint8_t room=0,kind=0,count=0;
        uint64_t motion_at=0;
        Pose poses[History]{};
    };
    Entry entries[Capacity+1]{};
    Entry arrival_camera{};
    CarWheelPlayback arrival_wheels{};
    uint32_t epoch=0,last_frame=0;
    uint8_t room=255,seat=255,spectator=255;
    uint64_t last_commit_at=0,scene_interval_ms=50,scene_jitter_ms=0;
    uint64_t last_motion_at=0,motion_interval_ms=33,motion_jitter_ms=0,last_now=0;
    uint32_t motion_tick=0,base_tick=0;
    uint64_t base_ms=0;
    double phase_ms=0,period_ms=1000./60.;
    unsigned motion_applied=0,motion_ignored=0;
    uint64_t rendered_at=0;
    double display_delay=0;
    // Add a bounded reserve only when the motion stream actually starves.
    // Constant high RTT without delivery gaps needs no extra buffer.
    double reserve=0;
    uint64_t reserve_at=0;
    void observe_gap(uint64_t now,uint32_t ticks){
        if(!last_motion_at||now<last_motion_at||now-last_motion_at>350||ticks>24){
            reserve=0;reserve_at=now;return;
        }
        const double elapsed=double(now-last_motion_at);
        const double late=elapsed-std::max(period_ms*double(ticks),16.);
        if(ticks&&ticks<=6&&late>24.&&elapsed>display_delay)
            reserve=std::min(16.,reserve+std::min(6.,late*.1));
        else if(now>=reserve_at)
            reserve=std::max(0.,reserve-double(now-reserve_at)*.02);
        reserve_at=now;
    }
    // A short door preview interrupts actor ownership, not link cadence.
    // Carry only a bounded scalar from a recent healthy motion stream.
    uint32_t warm_epoch=0,warm_delay=0;
    uint64_t warm_at=0,entered_at=0;
    bool warm(uint32_t ep,uint64_t now)const{
        return ep&&ep==warm_epoch&&warm_at&&now>=warm_at&&now-warm_at<=1200;
    }
    // A long or lossy preview can invalidate the last room's clock.
    // Anchor the attack correction to the new committed view itself.
    // tracked_value still requires continuity of this specific swing.
    bool attack_entry(uint32_t ep,uint64_t now)const{
        return ep&&epoch==ep&&entered_at&&now>=entered_at&&now-entered_at<150&&!spectator;
    }
    void preview_reset(uint32_t ep,uint64_t now){
        if(!last_frame)return;
        const bool fresh=epoch==ep&&rendered_at&&stream_live(now)&&now>=rendered_at&&
            now-rendered_at<=100&&motion_jitter_ms<=28&&motion_interval_ms<=34;
        const auto delay=current_delay_ms(now);
        reset();
        if(fresh&&delay<=60){
            warm_at=now;warm_epoch=ep;warm_delay=std::max(25u,delay);
        }
    }

    void reset(){
        memset(entries,0,sizeof(entries));
        warm_epoch=warm_delay=0;warm_at=entered_at=0;
        base_ms=rendered_at=0;arrival_camera={};
        arrival_wheels={};
        epoch=0;last_frame=0;room=255;seat=255;spectator=255;
        last_commit_at=0;scene_interval_ms=50;scene_jitter_ms=0;
        last_motion_at=0;motion_interval_ms=33;motion_jitter_ms=0;last_now=0;
    }
    bool stream_live(uint64_t now)const{return last_motion_at&&now>=last_motion_at&&now-last_motion_at<=StreamLiveMs;}
    uint32_t target_delay_ms(uint64_t now)const{
        // Start at the known delay instead of a synthetic 50 ms scene interval
        // multiplied by 1.5. Return to measured timing over the next few draws.
        if(warm(epoch,now)&&now>=entered_at&&now-entered_at<100&&!stream_live(now))
            return warm_delay;
        const uint64_t target=stream_live(now)?std::min((motion_interval_ms*3+1)/2+motion_jitter_ms,(motion_interval_ms*5+2)/4+2*motion_jitter_ms):(scene_interval_ms*3+1)/2+scene_jitter_ms;
        // On a live near-actor stream, one short burst should not build
        // another full frame of queueing. Keep the old safety margin for
        // slow or interrupted streams and for severe jitter.
        const bool fast_stream=stream_live(now)&&motion_interval_ms<=34&&motion_jitter_ms<=28;
        const uint64_t margin=fast_stream?std::min<uint64_t>(target,(motion_interval_ms*5+2)/4+motion_jitter_ms):target;
        return uint32_t(std::clamp<uint64_t>(margin+(fast_stream?uint64_t(reserve+.5):0),MinDelayMs,MaxDelayMs));
    }
    // Choose one playout time per render, shared by animation, pose, car,
    // camera and FX. Burst arrivals change the target immediately, but a
    // rising buffer must not wind the displayed animation backwards.
    void begin_render(uint64_t now){
        const double target=target_delay_ms(now);
        if(!rendered_at||now<rendered_at||now-rendered_at>250)display_delay=target;
        else{
            // Release excess buffer quickly after a room entry. A symmetric
            // slow ramp kept distant scene timing on a live motion stream.
            const double elapsed=double(now-rendered_at);
            display_delay+=std::clamp(target-display_delay,-elapsed,elapsed*.25);
        }
        rendered_at=now;
    }
    uint32_t current_delay_ms(uint64_t now)const{
        if(rendered_at&&now>=rendered_at&&now-rendered_at<=250)
            return uint32_t(display_delay+.5);
        return target_delay_ms(now);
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
    // Estimate the sample time separately from packet age. Bound both phase corrections
    // and the horizon so burst delivery and tick wrap cannot poison the history.
    uint64_t timestamp(uint32_t tick,uint64_t now){
        const uint32_t dt=tick-motion_tick;
        observe_gap(now,dt);
        if(!base_ms||!last_motion_at||now<last_motion_at||now-last_motion_at>350||dt>24){
            base_ms=now;base_tick=tick;phase_ms=double(now);period_ms=1000./60.;
        }else if(dt){
            if(tick-base_tick>=24){
                const double sample=double(now-base_ms)/(tick-base_tick);
                period_ms+=.125*(std::clamp(sample,14.,40.)-period_ms);
                base_tick=tick;base_ms=now;
            }
            const double next=phase_ms+dt*period_ms;
            phase_ms=std::clamp(next+std::clamp(.04*(now-next),-1.,1.),double(now)-100.,double(now)+period_ms);
        }
        motion_tick=tick;note_motion_packet(now);
        return uint64_t(std::max(0.,phase_ms)+.5);
    }
    // A fast path must not move a cue far ahead of its actor. At most
    // one render interval of lead, using the same estimate as body motion.
    bool effect_ready(uint32_t ep,uint8_t rm,uint32_t tick,uint64_t now)const{
        if(ep!=epoch||rm!=room||!base_ms||!stream_live(now))return false;
        const int32_t age=int32_t(motion_tick-tick);
        if(age<0||age>6)return false;
        const double due=phase_ms-age*period_ms+double(current_delay_ms(now));
        return due<=double(now)+guestanim::TickMs;
    }
    // Map the scene's host tick onto the same timeline as its poses.
    // A stale or unrelated stream must never lend its clock to a new visit.
    double scene_time(const Frame &f,double arrival)const{
        if(!base_ms||epoch!=f.epoch||room!=f.room||!stream_live(uint64_t(arrival)))return arrival;
        const int32_t dt=int32_t(f.tick-motion_tick);
        if(dt < -12||dt>12)return arrival;
        // A scene labels the completed update. Keep that pose through its
        // display interval instead of rounding into the next pose early.
        // A delayed reliable scene can be several packets behind motion.
        // Preserve its tick spacing through ordinary jitter rather than
        // pinning the animation to the late packet's receive time.
        const double mapped=phase_ms+dt*period_ms+.75*guestanim::TickMs;
        return std::clamp(mapped,arrival-3.*guestanim::TickMs,arrival+2.*guestanim::TickMs);
    }
    // One pose from ActorMotion. Unknown ids, other rooms or epochs and stale generations are ignored.
    bool push_motion(uint32_t ep,uint8_t rm,uint32_t fr,const ActorPose &p,uint64_t now,bool arrival=false){
        if(!last_frame||ep!=epoch||rm!=room||fr<last_frame||!p.id||p.id>Capacity){++motion_ignored;return false;}
        auto &e=entries[p.id];
        if(!e.count||(e.generation&0xffffu)!=p.generation||e.room!=rm){++motion_ignored;return false;}
        const Pose &last=e.poses[e.count-1];
        if(arrival!=(e.kind==3&&last.anim!=NoAnim)||(e.kind==3&&!arrival&&p.anim)){++motion_ignored;return false;}
        if(p.phase>61||(p.phase&&e.kind!=2))return false;
        if((e.kind!=2&&(p.anim>>5))||(e.kind==2&&((p.anim>>1)&3u)>1)||now<last.at)return false;
        // A jump of more than 32 px is a teleport: restart the history at the new pose.
        if(std::abs(p.x-last.x)>128||std::abs(p.y-last.y)>128||std::abs(p.z-last.z)>128)e.count=0;
        add_pose(e,{p.x,p.y,p.z,e.kind==3&&!arrival?NoAnim:p.anim,now,motion_tick,p.phase});
        e.motion_at=now;e.motion_frame=fr;++motion_applied;
        return true;
    }

    // The reliable detach may arrive a tick into flight. Keep the motion
    // clock only if an airborne sample agrees exactly with that scene.
    // Never interpolate from the old held pose into a launch.
    static bool keep_release(Entry &e,const Actor &a,const Frame &h,uint64_t now,const CarrierHistory *owner){
        if(!e.carrier||a.carrier||a.kind!=3||e.kind!=3||a.step||a.pose||a.z>=0||
           e.generation!=a.generation||e.room!=a.room||!e.motion_at||e.motion_frame<h.number||
           now>e.motion_at+100||e.motion_at>now+40)return false;
        unsigned first=e.count;
        for(unsigned i=0;i<e.count;++i){
            const auto &p=e.poses[i];
            if(p.tick==h.tick&&p.x==a.x&&p.y==a.y&&p.z==a.z)first=i;
        }
        if(first==e.count)return false;
        // Only the local player's matching PlayerMotion can independently
        // confirm that the preceding tick was already free.
        if(first&&owner&&owner->released&&owner->epoch==h.epoch&&owner->room==h.room&&
           owner->seat==h.seat&&owner->id==e.carrier&&owner->generation==e.carrier_generation&&
           now>=owner->last_us/1000&&now-owner->last_us/1000<=100&&
           h.tick-owner->released_tick==1){
            const auto &p=e.poses[first-1];
            if(p.tick==owner->released_tick&&p.z<0&&p.at<e.poses[first].at&&
               e.poses[first].at-p.at<=40&&now<=p.at+100)--first;
        }
        for(unsigned i=first;i<e.count;++i){
            const auto &p=e.poses[i];
            if(p.anim!=NoAnim||p.z>=0||now>p.at+100)return false;
            if(i>first&&(p.tick-e.poses[i-1].tick!=1||p.at<=e.poses[i-1].at||
                         p.at-e.poses[i-1].at>40))return false;
        }
        e.count-=first;
        memmove(e.poses,e.poses+first,e.count*sizeof(Pose));
        e.carrier=0;e.carrier_generation=0;
        return true;
    }
    void commit(const Scene &scene,uint64_t now,const CarrierHistory *owner=nullptr){
        const Frame &h=scene.header;
        if(!h.number)return;
        if(h.number==last_frame&&h.epoch==epoch&&h.room==room&&h.seat==seat&&h.spectator==spectator)return;
        const bool discontinuous=!last_frame||h.epoch!=epoch||h.room!=room||h.seat!=seat||
                                 h.spectator!=spectator||now<last_commit_at;
        if(discontinuous){
            entered_at=now;
            if(!warm(h.epoch,now)||last_frame||h.spectator)warm_at=0;
            // Changing seats or following a teammate clears pose ownership,
            // but the room's playout clock must keep moving forward.
            if(!last_frame||epoch!=h.epoch||room!=h.room||now<last_commit_at)rendered_at=0;
            memset(entries,0,sizeof(entries));base_ms=last_motion_at=0;
        }
        // A long gap between scenes restarts the rate estimate; the stream may have kept poses current.
        if(discontinuous||(last_commit_at&&now-last_commit_at>350)){scene_interval_ms=50;scene_jitter_ms=0;last_commit_at=0;}
        estimate(last_commit_at,scene_interval_ms,scene_jitter_ms,now,20,200);
        if(discontinuous||!h.arrival_camera.active())arrival_camera={};
        if(h.arrival_camera.active())add_pose(arrival_camera,{h.arrival_camera.x,h.arrival_camera.y,0,NoAnim,now});
        bool seen[Capacity+1]{};
        for(int i=0;i<h.count;i++){
            const Actor &a=scene.actors[i];
            if(a.kind==1||!a.id||a.id>Capacity||a.room!=h.room)continue;
            const uint8_t anim=a.kind==2||(a.kind==3&&a.step)?actor_anim(a):NoAnim;
            const uint8_t phase=a.kind==2?attack_phase(a.weapon):0;
            seen[a.id]=true;
            auto &e=entries[a.id];
            if(!discontinuous&&e.count>0&&e.generation==a.generation&&e.room==a.room&&e.kind==a.kind&&
               e.carrier==a.carrier&&e.carrier_generation==a.carrier_generation){
                // The stream already has this actor at this frame or later; the scene's position is older.
                const Pose &last=e.poses[e.count-1];
                const bool contact=a.kind==3&&!a.step&&((last.z<0)!=(a.z<0));
                if(e.motion_at&&(e.motion_frame>=h.number||
                    (!contact&&base_ms&&now<=e.motion_at+120&&!(a.kind==3&&a.step))))continue;
                // Reject delayed motion from before the confirmed landing.
                if(contact)e.motion_frame=h.number;
                if(std::abs(a.x-last.x)<=128&&std::abs(a.y-last.y)<=128&&std::abs(a.z-last.z)<=128){
                    add_pose(e,{a.x,a.y,a.z,anim,now,h.tick,phase});
                    continue;
                }
            }
            if(!discontinuous&&keep_release(e,a,h,now,owner))continue;
            e={};
            e.generation=a.generation;e.room=a.room;e.kind=a.kind;e.count=1;
            e.carrier=a.carrier;e.carrier_generation=a.carrier_generation;
            e.poses[0]={a.x,a.y,a.z,anim,now,h.tick,phase};
        }
        // Clear despawned or absent slots immediately so future ID reuse starts clean.
        for(int id=1;id<=Capacity;id++)if(!seen[id])entries[id]={};
        epoch=h.epoch;last_frame=h.number;room=h.room;seat=h.seat;spectator=h.spectator;
    }

    static void apply(Actor &shown,const Pose &p){
        shown.x=p.x;shown.y=p.y;shown.z=p.z;
        if(p.anim!=NoAnim){
            shown.facing=p.anim&1u;shown.step=(p.anim>>1)&3u;
            if(shown.kind==2){
                shown.pose=uint8_t((shown.pose&~3u)|((p.anim>>3)&3u));
                shown.zombie_gait=p.anim>>5;
            }
        }
    }
    // Observed endpoints take priority, including a cut to recovery and
    // the first idle after an attack. Interpolate only proven continuity.
    static uint8_t phase_at(const Pose &a,const Pose &b,uint32_t tick){
        if(tick==a.tick)return a.phase;
        if(tick==b.tick)return b.phase;
        const unsigned span=b.tick-a.tick,dt=tick-a.tick;
        if(!a.phase||!b.phase||span>6||dt>=span)return 0;
        if(a.phase==1&&b.phase==1)return 1;
        if(a.phase!=b.phase+span||b.phase==1)return 0;
        return uint8_t(a.phase-dt);
    }
    // Resolve a missing attack sample only between poses of this actor.
    // An exact committed scene takes precedence over any inferred phase.
    static uint8_t gap_phase(const Pose &a,const Pose &b,uint32_t tick,uint32_t scene_tick,unsigned scene_value){
        if(tick==scene_tick&&scene_value<=60)return attack_phase(int(scene_value));
        // Hit pause can hold a countdown while the body continues to move.
        // Do not run the guest clock through two matching active samples.
        // Only bridge the interior of the same short interval as the feet.
        const unsigned span=b.tick-a.tick,dt=tick-a.tick;
        if(a.phase>1&&a.phase<=61&&a.phase==b.phase&&dt&&dt<span&&span<=6&&
           b.at>a.at&&b.at-a.at<=100)return a.phase;
        if(b.tick-a.tick!=2||tick-a.tick!=1||b.at<=a.at||b.at-a.at>50)return 0;
        // A dropped tick can hide the start of a swing, the transition
        // from 31 to 60 on a restart, or the first tick at rest. Keep
        // ambiguous endings (in particular 2 to 0) on the usual clock.
        if(a.phase==attack_phase(32)&&b.phase==attack_phase(60))return attack_phase(31);
        if(a.phase==attack_phase(31)&&b.phase==attack_phase(59))return attack_phase(60);
        if(a.phase==attack_phase(1)&&(b.phase==attack_phase(0)||b.phase==attack_phase(59)))
            return attack_phase(0);
        if(a.phase==attack_phase(0)&&b.phase==attack_phase(58))return attack_phase(59);
        if(a.phase==attack_phase(59)&&b.phase==attack_phase(20))return attack_phase(58);
        return 0;
    }
    // Only infer the single missing visual tick at the end of a regular
    // countdown. An abrupt cut or earlier pause remains on the fallback clock.
    static uint8_t tail_phase(const Pose &prev,const Pose &a,const Pose &b,uint32_t tick){
        if(a.phase!=attack_phase(2)||b.phase!=attack_phase(0)||tick-a.tick!=1||
           b.tick-a.tick!=2||b.at<=a.at||b.at-a.at>50||a.at<=prev.at||a.at-prev.at>50)return 0;
        const auto gap=a.tick-prev.tick;
        if((gap!=1&&gap!=2)||prev.phase!=attack_phase(2+gap))return 0;
        return attack_phase(1);
    }
    // A partial countdown alone cannot locate the end of a hold. Require
    // the preceding held pose and a following uninterrupted countdown in
    // the same actor history. Never delay rendering to wait for either.
    static uint8_t release_phase(const Pose &prev,const Pose &a,const Pose &b,const Pose &next,uint32_t tick){
        auto close=[](const Pose &l,const Pose &r){
            const unsigned dt=r.tick-l.tick;
            return dt&&dt<=6&&r.at>l.at&&r.at-l.at<=100;
        };
        if(!close(prev,a)||!close(a,b)||!close(b,next))return 0;
        const unsigned dt=tick-a.tick,span=b.tick-a.tick;
        if(!dt||dt>=span||a.phase>61||prev.phase!=a.phase||next.phase<=1||
           b.phase!=next.phase+(next.tick-b.tick)||a.phase<=b.phase||
           a.phase>=b.phase+span)return 0;
        return uint8_t(std::min(unsigned(a.phase),unsigned(b.phase)+(b.tick-tick)));
    }
    // An unchanged zombie drops out of the motion stream until its
    // attack starts. A bounded idle-to-windup interval can still contain
    // known countdown steps. Native attacks can begin at either 59 or 60,
    // so never backfill 60 or an earlier idle from a later countdown.
    static bool windup_pair(const Pose &a,const Pose &b){
        const unsigned span=b.tick-a.tick;
        const uint64_t ms=b.at-a.at;
        return a.phase==attack_phase(0)&&b.phase>=attack_phase(54)&&b.phase<=attack_phase(60)&&
            span>=2&&span<=12&&b.at>a.at&&ms>=10*span&&ms<=25*span&&ms<=210&&
            unsigned(b.phase-1)+span>=60;
    }
    static uint8_t windup_phase(const Pose &a,const Pose &b,uint32_t tick){
        if(!windup_pair(a,b)||tick-a.tick>b.tick-a.tick)return 0;
        if(tick==a.tick)return a.phase;
        if(tick==b.tick)return b.phase;
        const unsigned value=unsigned(b.phase-1)+(b.tick-tick);
        return value<60?attack_phase(value):0;
    }
    struct PoseSpan { const Pose &from,&to; float alpha; };
    static PoseSpan poses_at(const Entry &e,uint64_t at){
        const Pose &first=e.poses[0],&last=e.poses[e.count-1];
        if(at<=first.at)return {first,first,0.f};
        if(at>=last.at)return {last,last,0.f};
        for(unsigned i=1;i<e.count;++i){
            const Pose &a=e.poses[i-1],&b=e.poses[i];
            if(at<b.at)return {a,b,float(at-a.at)/float(b.at-a.at)};
        }
        return {last,last,0.f};
    }
    // Use the car's scene playout time so the camera and the car advance together.
    void sample_arrival_camera(uint64_t now,float &x,float &y)const{
        if(!arrival_camera.count)return;
        const auto delay=current_delay_ms(now);
        const auto [a,b,alpha]=poses_at(arrival_camera,now>delay?now-delay:0);
        x=(a.x+(b.x-a.x)*alpha)*.25f;
        y=(a.y+(b.y-a.y)*alpha)*.25f;
    }
    Actor draw(const Actor &raw,const Scene &scene,bool enabled,uint64_t now,RenderPose *render=nullptr){
        if(!enabled){if(last_frame)reset();return raw;}
        commit(scene,now);last_now=now;
        return sample(raw,now,current_delay_ms(now),render,&scene.header);
    }
    Actor sample(const Actor &raw,uint64_t now,uint64_t delay,RenderPose *render=nullptr,
                 const Frame *committed=nullptr)const{
        if(raw.kind==1||!raw.id||raw.id>Capacity)return raw;
        const auto &e=entries[raw.id];
        if(!e.count||e.generation!=raw.generation||e.room!=raw.room||e.kind!=raw.kind)return raw;
        Actor shown=raw;
        if(e.count<2){
            // A single stream pose (after a teleport) is newer than the scene: show it.
            if(e.motion_at)apply(shown,e.poses[0]);
            if(render&&raw.kind==3&&raw.carrier)
                render->prop_left=render->prop_right=e.poses[0].tick;
            if(render&&raw.kind==2&&now>=e.poses[0].at&&now-e.poses[0].at<=50){
                render->pose_tick=e.poses[0].tick;render->tick_valid=true;render->phase=e.poses[0].phase;
            }
            return shown;
        }
        const uint64_t render_at=now>delay?now-delay:0;
        const auto [a,b,alpha]=poses_at(e,render_at);
        apply(shown,a);
        // Bridge at most one tick of a confirmed airborne throw. Never
        // anticipate a launch, bounce, landing, attachment or blocked tile.
        if(render && &a==&b&&raw.kind==3&&!raw.step&&!raw.pose&&!raw.carrier&&
           a.z < -8&&render_at>a.at&&render_at-a.at<=17&& &a!=e.poses){
            const auto &prev=*(&a-1);
            const auto dt=a.at-prev.at;
            if(prev.z < -8&&dt>=10&&dt<=50&&std::abs(a.x-prev.x)<=32&&std::abs(a.y-prev.y)<=32){
                const float u=std::min(1.f,float(render_at-a.at)/float(dt));
                const float x=a.x+(a.x-prev.x)*u,y=a.y+(a.y-prev.y)*u;
                if(int(x)/64==a.x/64&&int(y)/64==a.y/64){
                    render->blended=true;render->x=x*.25f;render->y=y*.25f;render->z=a.z*.25f;
                }
            }
        }
        if(&a!=&b){
            interpolate_pose(shown,a,b,alpha,render);
            // Furniture uses a bounded quadratic through the preceding two
            // host positions and the next one. Never extrapolate a landing
            // or bend the path across a pick-up, bounce or a network gap.
            if(raw.kind==3&&!raw.step&&a.z<0&&b.z<=0&& &a!=e.poses){
                const Pose &prev=*(&a-1);
                const auto before=a.at-prev.at,after=b.at-a.at;
                if(before&&before<=65&&after&&after<=65&&prev.z<0&&
                   int(a.z-prev.z)*int(b.z-a.z)>=0){
                    const double ratio=double(after)/before;
                    const double bend=((b.z-a.z)-(a.z-prev.z)*ratio)*ratio/(1.+ratio);
                    const double linear=a.z+(b.z-a.z)*double(alpha);
                    const double height=std::clamp(linear-std::clamp(bend,0.,8.)*alpha*(1.-alpha),
                        double(std::min(a.z,b.z)),double(std::max(a.z,b.z)));
                    shown.z=int16_t(std::lround(height));
                    if(render)render->z=float(height*.25);
                }
            }
        }
        // Use the exact same pair as the feet. Never infer the phase from a
        // different actor, a long gap or out-of-order ticks after a correction.
        const uint32_t span=b.tick-a.tick;
        if(render&&raw.kind==3&&raw.carrier){
            render->prop_left=a.tick;render->prop_right=b.tick;render->prop_alpha=alpha;
        }
        if(!render||raw.kind!=2)return shown;
        const bool ordinary=span<=6&&b.at-a.at<=100&&render_at<=b.at+35&&render_at+100>=a.at;
        const bool windup=windup_pair(a,b);
        if(ordinary||windup){
            render->pose_tick=a.tick+uint32_t(std::lround(alpha*span));
            render->phase=phase_at(a,b,render->pose_tick);
#ifdef DRTC_ROAD_BENCH
            render->left_tick=a.tick;render->right_tick=b.tick;
            render->left_phase=a.phase;render->right_phase=b.phase;
#endif
            if(!render->phase&&committed&&committed->epoch==epoch&&committed->room==room&&committed->number==last_frame){
                render->phase=gap_phase(a,b,render->pose_tick,committed->tick,raw.weapon);
#ifdef DRTC_ROAD_BENCH
                if(render->phase)render->phase_source=committed->tick==render->pose_tick?1:a.phase==b.phase?3:2;
                if(span==2&&render->pose_tick==a.tick+1&&a.phase&&b.phase){
                    render->gap_left=a.phase;render->gap_right=b.phase;
                }
#endif
            }
            if(!render->phase&&ordinary&&span==2&& &a!=e.poses){
                render->phase=tail_phase(*(&a-1),a,b,render->pose_tick);
#ifdef DRTC_ROAD_BENCH
                if(render->phase)render->phase_source=6;
#endif
            }
            if(!render->phase&&ordinary&&span>=2&& &a!=e.poses&& &b+1<e.poses+e.count){
                render->phase=release_phase(*(&a-1),a,b,*(&b+1),render->pose_tick);
#ifdef DRTC_ROAD_BENCH
                if(render->phase)render->phase_source=4;
#endif
            }
            if(windup){
#ifdef DRTC_ROAD_BENCH
                render->windup_span=uint8_t(span);
                render->windup_offset=uint8_t(render->pose_tick-a.tick);
                render->windup_ms=uint16_t(b.at-a.at);
                render->windup_end=b.phase-1;
                render->windup_sparse=!ordinary;
#endif
                if(!render->phase)render->phase=windup_phase(a,b,render->pose_tick);
            }
            // Preserve the previous fallback on uncertain wide gaps.
            render->tick_valid=ordinary||render->phase!=0;
        }
        return shown;
    }
};

// Lightweight 4-seat smoother for remote teammates fed by 60 Hz unreliable PlayerMotion.
struct RemotePlayerInterp {
    static constexpr unsigned History=12;
    static constexpr uint8_t NoAnim=0xff;
    // anim/weapon/attack: that pose's animation, so it plays on the body's delayed timeline.
    struct Pose {int16_t x,y,z; double at; uint8_t anim=NoAnim,attack=0; uint16_t weapon=0;WeaponPose wield{};PlayerAction action{};};
    struct Slot {
        uint32_t epoch=0,tick=0,base_tick=0;
        uint8_t room=255,count=0;
        uint64_t received=0,base_at=0,motion_at=0;
        double period=1000./60.,arrival_jitter=0.;
        unsigned arrival_samples=0;
        Pose poses[History]{};
        double swing_at[2]{-1e18,-1e18}; // the newest swing starts (attack bit 1 rising), newest first
        bool swing_held[2]{};
    };
    // A teammate that fresh motion for the shown room no longer lists has left it (or is gone).
    // Hidden until motion lists it again or a scene newer than that motion commits.
    struct Departure { uint32_t epoch=0,frame=0;uint8_t room=255;bool active=false; };
    Slot slots[4]{};
    Departure departures[4]{};
    void reset(){for(auto &s:slots)s=Slot{};for(auto &d:departures)d={};}
    void absent(uint32_t epoch,uint8_t room,unsigned seat,uint32_t frame){
        if(seat<4)departures[seat]={epoch,frame,room,true};
    }
    bool departed(const Actor &raw,uint32_t epoch,uint32_t shown_frame)const{
        if(raw.kind!=1||raw.seat>=4)return false;
        const auto &d=departures[raw.seat];
        return d.active&&d.epoch==epoch&&d.room==raw.room&&d.frame>=shown_frame;
    }
    void push(uint32_t epoch,uint8_t room,unsigned seat,int16_t x,int16_t y,int16_t z,uint64_t now,
              uint32_t tick=0,bool motion=false,const PlayerAnim *anim=nullptr){
        if(seat>=4)return;
        if(departures[seat].epoch==epoch&&departures[seat].room==room)departures[seat]={};
        auto &s=slots[seat];
        // A committed scene can arrive behind a motion update for the same seat.
        // Use its pose to bridge a genuine stream outage or a new room.
        if(!motion && s.epoch==epoch && s.room==room && s.motion_at && now-s.motion_at<150)return;
        const Pose *last=s.count?&s.poses[s.count-1]:nullptr;
        if(last && (s.epoch!=epoch || s.room!=room || now<s.received ||
                    std::abs(x-last->x)>128 || std::abs(y-last->y)>128 || std::abs(z-last->z)>128)){
            s=Slot{};last=nullptr;
        }else if(last && now-s.received>200){
            // The last pose was held during the outage. Resume from that displayed
            // position over one playout interval once fresh nearby motion arrives.
            Pose held=*last;
            s=Slot{};
            held.at=double(now)-50.;
            s.poses[s.count++]=held;last=&s.poses[0];
        }
        double at=double(now);
        if(tick && s.tick && last){
            const uint32_t delta=tick-s.tick;
            if(delta==0 && motion && x==last->x && y==last->y && z==last->z)return;
            if(delta>0 && delta<=12){
                if(motion&&s.motion_at&&now>=s.motion_at){
                    ++s.arrival_samples;
                    const double deviation=std::abs(double(now-s.motion_at)-delta*s.period);
                    s.arrival_jitter=(3.*s.arrival_jitter+std::min(deviation,75.))/4.;
                }
                const double expected=last->at+delta*s.period;
                at=expected+std::clamp((at-expected)*.04,-1.,1.);
            }
        }
        if(tick){
            if(!s.base_tick || tick-s.base_tick>120 || tick<s.base_tick){s.base_at=now;s.base_tick=tick;}
            else if(tick-s.base_tick>=24){
                const double observed=double(now-s.base_at)/(tick-s.base_tick);
                s.period=std::clamp(observed,14.,40.);
                s.base_at=now;s.base_tick=tick;
            }
        }
        if(last)at=std::max(at,last->at);
        // A resumed connection can deliver seconds of host ticks in one batch.
        // Keep the tick spacing but move the retained window back with the newest
        // sample. Otherwise even its oldest pose can stay in the future for seconds.
        const double excess=at-double(now)-s.period;
        if(excess>0){
            for(unsigned i=0;i<s.count;++i)s.poses[i].at-=excess;
            for(double &e:s.swing_at)e-=excess;
            at-=excess;
        }
        Pose pose{x,y,z,at};
        if(anim){
            pose.anim=anim->anim;pose.attack=anim->attack;pose.weapon=anim->weapon;pose.wield=anim->wield;
            pose.action=anim->action;
            const bool was=last&&last->anim!=NoAnim&&(last->attack&2u);
            const bool paused=(anim->attack&AttackHitPause)!=0;
            if((anim->attack&AttackSwinging)&&(!was||(pose.action.stamp.serial&&last->action.stamp.serial!=pose.action.stamp.serial))){
                s.swing_at[1]=s.swing_at[0];s.swing_held[1]=s.swing_held[0];
                s.swing_at[0]=paused?at-guestanim::HitCheckTick*guestanim::TickMs:at;
                s.swing_held[0]=false;
            }
            if(pose.action.stamp.serial){
                const unsigned age=tick-pose.action.stamp.start;
                if(age<=19){
                    s.swing_at[0]=at-age*s.period;
                    s.swing_held[0]=paused||int(age)+pose.action.ticks>14;
                }
            }
            if(paused)s.swing_held[0]=true;
        }else if(last){pose.anim=last->anim;pose.attack=last->attack;pose.weapon=last->weapon;pose.wield=last->wield;pose.action=last->action;}
        if(s.count==History){
            std::move(s.poses+1,s.poses+History,s.poses);--s.count;
        }
        s.poses[s.count++]=pose;
        s.epoch=epoch;s.room=room;s.tick=tick;s.received=now;
        if(motion)s.motion_at=now;
    }
    Actor draw(const Actor &raw,uint32_t epoch,bool enabled,uint64_t now,RenderPose *render=nullptr,uint32_t shared_delay=0)const{
        if(!enabled||raw.kind!=1||raw.seat>=4)return raw;
        const auto &s=slots[raw.seat];
        if(!s.count||s.epoch!=epoch||s.room!=raw.room)return raw;
        // On a steady stream, one sample interval plus half a tick is enough.
        // Recent arrival variation adds buffering and stale motion keeps the old fallback.
        const bool fresh=s.motion_at&&now>=s.motion_at&&now-s.motion_at<150;
        const double delay=fresh&&s.arrival_samples>=8?std::clamp(s.period*1.5+2.*s.arrival_jitter,25.,100.):
            std::clamp(s.period*3.,45.,90.);
        // Use the room timeline when both streams are current. Keep a
        // bounded seat-specific fallback if teammate updates go sparse.
        const double play=double(now)-(fresh&&shared_delay?std::clamp(double(shared_delay),
            std::max(25.,delay-12.),delay+12.):delay);
        unsigned k=0;
        while(k+1<s.count && s.poses[k+1].at<=play)++k;
        const auto &a=s.poses[k],&b=s.poses[std::min<unsigned>(k+1,s.count-1)];
        const double alpha=b.at>a.at?std::clamp((play-a.at)/(b.at-a.at),0.,1.):0.;
        Actor out=raw;
        interpolate_pose(out,a,b,alpha,render);
        // The animation of the pose at or before the drawn time, not the newest motion's.
        if(a.anim!=NoAnim){
            out.facing=a.anim&1u;out.step=a.anim>>1;out.weapon=a.weapon;out.wield=a.wield;
            out.swing_ticks=a.action.ticks;
            if(!out.swing_ticks&&(a.attack&AttackSwinging))out.swing_ticks=8;
            if(a.action.aim)out.aim_angle=a.action.aim;
            out.hit_pause=a.action.pause;
            if(render){
                render->anim=true;
                for(unsigned i=0;i<2;++i)if(s.swing_at[i]>-1e17&&s.swing_at[i]<=play){
                    const double elapsed=(play-s.swing_at[i])/guestanim::TickMs;
                    render->swing_ms=guestanim::held_swing(elapsed,s.swing_held[i]?guestanim::HitPauseTicks:0)*guestanim::TickMs;
                    break;
                }
            }
        }
        return out;
    }
};
}
