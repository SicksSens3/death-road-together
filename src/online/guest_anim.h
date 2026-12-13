#pragma once
// Guest-side animation (Protocol 32, local presentation only). The guest plays the game's own animation rules
// on the same delayed timeline as each actor's drawn body. The rules are ported, never called: the native
// update functions also run hit checks, movement, particles and sounds.
//   _human_do_swing_anim 0x464c00 (pose part only) and its idle path 0x459c90 for survivors and residents;
//   _zombie_update 0x4c3e00 (legs, flop, attack flash) for zombies.
// Gameplay stays on the host: nothing here feeds back into the scene, prediction or input.
#include <stdint.h>
#include <string.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace guestanim {
constexpr double TickMs=1000./60.;
constexpr float DegToIndex=22.755556106567383f; // the game's 8192 / 360 (float constant 0x4d5bf0)

// The game's sine table at 0x952720 (8192 steps per turn), indexed the way the game indexes it: the angle
// times 8192/360, truncated toward zero, masked to the table. Falls back to sinf before the game filled it.
inline float native_sin(float deg){
    const float *table=(const float*)0x952720;
    if(table[2048]!=1.f)return sinf(deg*0.017453292f);
    return table[int(deg*DegToIndex)&0x1fff];
}
inline float wf(const uint8_t *w,unsigned off){float v;memcpy(&v,w+off,4);return std::isfinite(v)?v:0.f;}

// The fields of the human draw model a melee swing writes. _flipx: -1 facing right (byte 8 == 0), else 1.
struct HumanSwingPose {
    float tilt44=0,arm15c=0,spin21c=0,spring220=0,spring224=0,lunge24c=0,lunge250=0;
    int8_t flash190=0;
};
// Ticks the arm takes to return to rest after the swing ends: _human_cooldown_time 0x460900 (at least 36,
// at most 300 ticks) less the 15 swing ticks. The character's stat bonus and tiredness are not known here.
inline int melee_recover_ticks(float weapon_cooldown_s){
    float t=weapon_cooldown_s*60.f;
    if(!(t>=36.f))t=36.f;
    if(t>300.f)t=300.f;
    return std::max(1,int(t)-15);
}
// w: weapon_info of the swung weapon (0x8e0080 + id*0x1c4; id 0 = fists). fx: _flipx. aim: 0x164 in degrees.
// e: ticks since the swing started (e = 0 is the tick on which the native countdown 0x22c reads 14);
// negative = no swing seen. recover: melee_recover_ticks. calc_xy: the game's _calc_xy (pure).
template<typename CalcXY>
inline HumanSwingPose melee_pose(const uint8_t *w,int fx,float aim,double e,int recover,CalcXY calc_xy){
    HumanSwingPose o;
    const float B=fx*wf(w,0x90),A=fx*wf(w,0x94),C=fx*wf(w,0x98);
    const float a8=wf(w,0xa8),w78=wf(w,0x78);
    o.spring220=wf(w,0x100);o.spring224=wf(w,0x104);
    o.arm15c=B;
    if(e<0)return o;
    auto tilt_at=[&](float p){const float q=1.f-p;return fx*(-30.f*native_sin((1.f-q*q)*360.f))*w78;};
    auto spin_at=[&](float p){const float q=1.f-p;return 2.f*a8*q*q-a8*(1.f-p*p);};
    // Native 0x190 = 0xf8 (-8) on the tick the countdown reads 4, then +1 a tick back to 0.
    const int k=int(e)-10;
    if(k>=0&&k<8)o.flash190=int8_t(-8+k);
    if(e<14.){
        const float n=float(14.-e),p=n/15.f;
        float x=0,y=0;calc_xy(aim,4.f*native_sin(2.f*p*180.f),&x,&y);
        o.lunge24c=x;o.lunge250=-y;
        o.tilt44=tilt_at(p);
        o.spin21c=spin_at(p);
        const float q=(n-7.5f)/7.5f;
        o.arm15c=n>=7.5f?B+(1.f-q)*(A-B):A+q*(A-C);
        return o;
    }
    // The countdown reached 0: tilt halves and the spin decays (x weapon 0xac) each tick; the arm eases
    // from the swing's end angle back to rest as the cooldown 0x258 runs out (0x459c90).
    const double t=e-14.;
    const float p1=1.f/15.f;
    o.tilt44=float(tilt_at(p1)*pow(.5,t+1.));
    const float ac=wf(w,0xac);
    o.spin21c=ac>0.f&&ac<1.f?float(spin_at(p1)*pow(double(ac),t+1.)):0.f;
    if(std::fabs(o.tilt44)<.01f)o.tilt44=0.f;
    if(std::fabs(o.spin21c)<.01f)o.spin21c=0.f;
    const float r=recover>0?float(std::max(0.,recover-t)/recover):0.f;
    const float f=r>=1.f?1.f:.5f+.5f*native_sin(r*180.f-90.f);
    o.arm15c=C+(1.f-f)*(B-C);
    return o;
}

// Hit pause. At swing countdown 4 the host's melee hit test runs (_human_attack_hit 0x4649a0, its sweep 0x460260):
//   reach r: _weapon_reach 0x4bea30 (16 unarmed); h = r/2, ahead = r - h (whole pixels);
//   centre = the attacker + ahead x the unit vector of its angle 0x164 (0 up the screen); a thing with half size
//   w = 0xac, hh = 0xb0 is hit (0x447b30) when hh is 0 and |thing - centre| <= h + w (a zombie: w 6), else when
//   |dx| <= h + w and |dy| <= h + hh (props: Protocol 50 sends their box); walls: from the attacker toward
//   1.5 x ahead, a point every 8 px while i < max(|dx|,|dy|) / 8, solid where the tile exists (0x47d930) and
//   _is_pos_solid (0x447940).
// A thing or a wall struck sets the attacker's freeze byte 0x27e to 5 (0x465482, 0x464a8b): the swing holds at
// countdown 4 for 5 more ticks. Residents and survivors (type 1) are never hit. Host log (DRTC_TEST_HIT_LOG):
// strikes land at 15-18 px from the centre with reach 24, so the zombies' drawn delay decides the edge cases.
constexpr int HitPauseTicks=5,HitCheckTick=10; // countdown 4 of 14
struct HitTarget {float x,y,w,h;};
template<class Solid>
inline bool swing_lands(float x,float y,float ux,float uy,int reach,const HitTarget *t,int n,Solid solid){
    const int h=reach/2,ahead=reach-h;
    const float cx=x+ux*float(ahead),cy=y+uy*float(ahead);
    for(int i=0;i<n;i++){
        const float dx=t[i].x-cx,dy=t[i].y-cy,rw=float(h)+t[i].w;
        if(t[i].h==0.f?dx*dx+dy*dy<=rw*rw:std::fabs(dx)<=rw&&std::fabs(dy)<=float(h)+t[i].h)return true;
    }
    const float ex=ux*float(ahead)*1.5f,ey=uy*float(ahead)*1.5f;
    const float steps=std::max(std::fabs(ex),std::fabs(ey))*.125f;
    if(steps<1.f)return false;
    const float len=std::sqrt(ex*ex+ey*ey),sx=ex/len*8.f,sy=ey/len*8.f;
    for(int i=0;float(i)<steps;i++)if(solid(x+sx*float(i),y+sy*float(i)))return true;
    return false;
}
// The drawn swing ticks once a hit has paused it: the countdown stays at 4 for `held` ticks.
inline double held_swing(double e,int held){return e>HitCheckTick?e-std::min(e-HitCheckTick,double(held)):e;}

// A countdown the host runs on a thing (zombie attack 0x22c, hit flash 0x190, a human's swing 0x22c), seen
// only at the scene rate. Anchor its start on the guest's arrival clock, then read it on the drawn (delayed)
// timeline at full frame rate. len: the value on the countdown's first tick.
struct Countdown {
    double start=-1e18,stop=1e18;int len=0;
    void reset(){*this=Countdown{};}
    bool running(double t)const{return t>=start&&t<stop&&value(t)>0;}
    void observe(int v,int first,double at){
        if(v<=0){
            // Ended early on the host (the thing died, was knocked back...): stop it there.
            if(value(at)>3&&stop>at)stop=at;
            return;
        }
        // Scenes arrive with jitter: keep the anchor unless the host's count disagrees by over 3 ticks
        // (a new countdown cannot start that soon after the last).
        const int l=std::max(v,first);
        const double s=at-(l-v)*TickMs;
        if(l!=len||std::fabs(s-start)>3*TickMs||at>=stop){start=s;len=l;stop=1e18;}
    }
    // A countdown whose start value varies (hurt flash 30, 20, 15...; a car's shake): anchor on the host's value
    // whenever the local count disagrees by over 3 ticks (a new hit, or the first look at one).
    void follow(int v,double at){
        if(v<=0){if(value(at)>3&&stop>at)stop=at;return;}
        if(at>=stop||std::abs(value(at)-v)>3){start=at;len=v;stop=1e18;}
    }
    int value(double t)const{
        if(!len||t<start||t>=stop||t-start>=len*TickMs)return 0;
        const int v=len-int((t-start)/TickMs);
        return v>0?v:0;
    }
    double ticks_since_start(double t)const{return t>=start&&start>-1e17?(t-start)/TickMs:-1.;}
};


// A reliable scene can span many packets. Timestamp the attack at the first packet,
// before assembling the room. Motion sent just before it has a jitter-filtered time.
// Limit its influence to one tick and never let it date a scene in the future.
inline double attack_sample_ms(double arrival,double motion,bool delayed=true){
    // A missed motion packet used to move the clock a whole tick later the
    // instant its age crossed TickMs. Keep the one-tick cap, then taper
    // back to arrival time as the motion stream goes stale.
    const double age=arrival-motion;
    if(!(motion>0. && age>=0. && age<2.*TickMs))return arrival;
    // On a local connection the preceding tick can be a complete tick
    // old without any transit jitter. Preserve the direct arrival sample.
    if(!delayed&&age>TickMs)return arrival;
    return arrival-std::min(age,2.*TickMs-age);
}

// Each predicted press owns one visual clock. Host feedback can lengthen
// its contact pause but cannot replay its approach or restart a finished hit.
struct LocalAction {
    uint64_t start=0;
    uint8_t press=0;
    double shown=0.;
    uint16_t direction=0;
    void begin(uint8_t seq,uint64_t now,uint16_t aim=0){
        press=seq;start=now;shown=0.;direction=aim<=3600?aim:0;
    }
    uint16_t pending_direction(uint64_t now,uint8_t active,uint8_t acknowledged)const{
        return active==press&&windup(now,acknowledged)>0.f?direction:0;
    }
    bool press_cue(uint64_t now,uint8_t active,uint8_t ack,bool ranged)const{
        return active&&active==press&&active!=ack&&now>=start&&
               now-start<(ranged?42u:66u);
    }
    double elapsed(uint64_t now,int held){
        const double ticks=now>=start?double(now-start)/TickMs:0.;
        shown=std::max(shown,held_swing(ticks,held));
        return shown;
    }
    // Brief local arm anticipation while the host evaluates the shot.
    // Authoritative sprite, recoil and impact still come from the host.
    float windup(uint64_t now,uint8_t acknowledged)const{
        if(!press||press==acknowledged||now<start||now-start>=100)return 0.f;
        return float(100-(now-start))*.025f;
    }
};

struct ZombieAttack {
    Countdown current,previous,before_cut;
    double cut_at=-1e18;
    double observed=-1e18;
    int last=0;
    uint16_t arm=0,previous_arm=0,serial=0;
    bool continuous=false;
    void host_sample(unsigned v,uint16_t angle,uint16_t seq,unsigned age,double at){
        if(at<observed)return;
        continuous=v&&seq&&serial==seq&&last>int(v)&&last-int(v)<=6&&at-observed<=100.&&
            std::abs((at-observed)-(last-int(v))*TickMs)<=TickMs*1.5;
        if(!v||!seq){observe(v,at,angle);serial=0;return;}
        const double start=at-age*TickMs;
        if(at-observed>250.){
            // Never carry the arm of a previous visit through a cold gap.
            previous.reset();previous_arm=0;cut_at=-1e18;
            current={start,1e18,int(v+age)};
        }else if(serial!=seq){
            cut_at=-1e18;previous=current;previous_arm=arm;
            previous.stop=std::min(previous.stop,start);
            current={start,1e18,int(v+age)};
        }else{
            // Timestamp jitter is not a new swing. Re-anchoring the same
            // serial used to discard the interrupted swing still on screen.
            const double correction=start-current.start;
            // Native contact can cut the countdown directly to 20, or
            // shorten the remaining recovery again. Do not spend the
            // rest of the attack smoothing out a deliberate phase change.
            if(correction < -6*TickMs && last>int(v)+6){
                before_cut=current;
                const double rewind=last>26&&v<=20?(20-v)*TickMs:0.;
                cut_at=std::max(observed,at-rewind);
                current.start=start;
            }else{
                const double budget=std::fabs(correction)>2*TickMs?.75:.25;
                current.start+=std::clamp(correction,-TickMs*budget,TickMs*budget);
            }
            current.len=int(v+age);
        }
        arm=angle;observed=at;last=int(v);serial=seq;
    }
    void observe(int v,double at,uint16_t angle=0){
        if(at<observed)return;
        if(at-observed>250.){current.reset();previous.reset();last=0;cut_at=-1e18;}
        observed=at;
        if(!v){
            if(last)current.stop=std::min(current.stop,at);
        }else{
            // A new attack can replace the last one at 31 and starts at 60.
            const int len=std::max(v,60);
            const double start=at-(len-v)*TickMs;
            if(!last||v>last||len!=current.len||std::fabs(start-current.start)>3*TickMs){
                cut_at=-1e18;
                // A second attack may arrive before the delayed body finishes the first.
                previous=current;previous_arm=arm;
                previous.stop=std::min(previous.stop,start);
                current={start,1e18,len};
            }else{
                // A late scene must not restart the pose. Correct a late first
                // observation gradually when subsequent packets arrive sooner.
                current.start+=std::clamp((start-current.start)*.25,-TickMs*.5,TickMs*.5);
            }
        }
        if(v)arm=angle;
        last=v;
    }
    // A preview may reference a recent off-room pose, or a newer validated
    // staging record. Never synthesize a start, a different serial or a hit.
    int preview_value(unsigned raw,uint16_t seq,double now,unsigned delay)const{
        if(!raw||!seq||seq!=serial||last!=int(raw)||now<observed||now-observed>100.)return int(raw);
        const double at_ms=now-double(delay);
        const int n=value(at_ms);
        if(!n||&at(at_ms)==&previous||std::abs(n-int(raw))>3)return int(raw);
        // A preview body still uses its packet pose. Let an arm follow the
        // shared clock, but never run several frames away from those feet.
        return std::clamp(n,int(raw)-1,int(raw)+1);
    }
    // A scene clock includes a hold for the completed tick. Its attack
    // countdown can consequently trail the interpolated body. Recover only
    // one tick, within this action and on the same side of a contact cut.
    int body_value(double t,int displayed,unsigned raw,uint16_t seq,
                   uint32_t scene_tick,uint32_t pose_tick)const{
        if(displayed<=1||!raw||raw>60||!seq||seq!=serial||last!=int(raw)||
           &at(t)!=&current||t<observed-100.||t>observed+100.)return displayed;
        const auto dt=int32_t(pose_tick-scene_tick);
        if(dt < -6||dt>6)return displayed;
        const int expected=int(raw)-dt;
        // One tick of quantization is normal when two poses straddle a draw.
        // Only adjust clear misses. Keep the last tick before contact intact.
        if(expected<1||expected>60||displayed-expected<2||displayed-expected>5||
           (expected<=20&&displayed>20))return displayed;
        return displayed-1;
    }
    // Use two consecutive reliable samples of this swing to distinguish
    // normal progression from a contact cut. A delayed render can have
    // skipped two host updates. Move only toward the sampled body tick.
    int tracked_value(double t,int displayed,unsigned raw,uint16_t seq,
                      uint32_t scene_tick,uint32_t pose_tick)const{
        const int first=body_value(t,displayed,raw,seq,scene_tick,pose_tick);
        if(first==displayed||!continuous||t<current.start||t<cut_at)return first;
        const auto gap=int32_t(pose_tick-scene_tick);
        const int expected=int(raw)-gap;
        if(expected>0&&first-expected>=2&&first>2&&!(first>20&&expected<=20))
            return first-1;
        return first;
    }
    // The movement pair can identify the precise tick of a continuous
    // swing even when a rounded receive-time clock is a tick off. Do not
    // create attacks, cross a contact cut or extend recovery into idle.
    int aligned_value(double t,int prior,unsigned raw,uint16_t seq,
                      uint32_t scene_tick,uint32_t pose_tick)const{
        if(!continuous||prior<=2||prior>=60||!raw||raw>60||!seq||seq!=serial||
           last!=int(raw)||&at(t)!=&current||t<current.start||t<cut_at||
           std::abs(t-observed)>80.)return prior;
        const auto gap=int32_t(pose_tick-scene_tick);
        if(gap < -3||gap>3)return prior;
        const int target=int(raw)-gap;
        if(target<=2||target>=60||(target>20)!=(prior>20)||
           (target>20)!=(raw>20)||std::abs(target-prior)!=1)return prior;
        return target;
    }
    uint16_t aim_at(double t)const{
        const auto &pose=at(t);
        return pose.running(t)?(&pose==&previous?previous_arm:arm):0;
    }
    const Countdown &at(double t)const{
        const auto &pose=t<cut_at?before_cut:current;
        return t<pose.start?previous:pose;
    }
    int value(double t)const{
        const auto &c=at(t);
        if(!c.running(t))return 0;
        // Sample the closest pose without starting early or discarding the final tick.
        return std::max(1,c.len-int((t-c.start)/TickMs+.5));
    }
};

// The committed actor's displayed swing runs on the scene's own delayed clock.
// A native pause sample turns its elapsed ticks into a 5-tick hold at contact.
struct HumanSwing {
    Countdown clock;
    int held=0,last=0;
    void observe(int count,int pause,double at){
        if(count>0){
            if(!last||count>last){clock.reset();held=0;}
            if(pause)held=HitPauseTicks;
            const int consumed=pause?held-pause:count<=4?held:0;
            clock.observe(count,14,at-consumed*TickMs);
        }else clock.observe(0,14,at-held*TickMs);
        last=count;
    }
    double elapsed(double at)const{return held_swing(clock.ticks_since_start(at),held);}
};

}
