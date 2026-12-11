#pragma once
// Protocol 29 Part D: host-confirmed blood. The host records each _game_blood_spray (0x4c30e0) and
// _game_blood_drop (0x4c3260) call with the draw-RNG word it starts from. Guests replay the same random
// sequence into a local blood-bit simulation (typed renderer inputs only; native particles never run on the
// guest because a landing bit writes debris into the guest's own map). Stains stay host tile state: they reach
// guests through the terrain dictionary and scene ArtEdits.
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>

namespace drblood {
constexpr int CasingBase=40,CasingVariants=3;
constexpr unsigned EventCap=8;      // events per packet
constexpr unsigned SprayMax=32;     // bits per spray event
constexpr unsigned BitCap=384;      // guest bits alive at once
constexpr unsigned LogCap=32;       // host events kept for repetition
constexpr uint64_t RepeatMs=100;    // the host repeats an event in each send for this long
// Sweat (Protocol 33): a tired survivor's drop (_human_update 0x466d69, fatigue 0x278 > 59, every 32 ticks) is a
// _game_blood_drop the game then turns white, raises 4, moves 4 to the facing side, throws up 0.5 more, gives the
// sweat sprite (*0x86c938 + 0x9b), state -1 and flip = facing left. It lands as a faint cyan splat for 30 ticks
// (0x4c0970) and leaves no stain.
enum Kind:uint8_t {Spray=0,Drop=1,Sweat=2,Casing=3};
#pragma pack(push,1)
// x,y,z: the thing's position (+0x2c/+0x30/+0x34); vx,vy: its velocity (+0x38/+0x3c); red: the native kind
// argument was non-zero (red blood), else dark; for Sweat, the survivor's facing (byte 8 != 0) instead.
// rng: the native draw-RNG word. Casings use variant 0..2, red for flip and signed Q8 vertical velocity and spin.
struct Event { uint32_t seq,rng; float x,y,z,vx,vy; uint8_t kind,count,red,variant; int16_t casing_vz=0,casing_spin=0; };
struct Events { uint32_t epoch; uint8_t room,count; uint16_t reserved; Event events[EventCap]; };
#pragma pack(pop)
static_assert(sizeof(Event)==36 && sizeof(Events)==8+36*EventCap);
constexpr size_t EventsHeader=offsetof(Events,events);
inline bool finite_in(float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;}
inline bool valid(const Event& e){
    if(!e.seq||e.kind>Casing||e.red>1)return false;
    if(e.kind==Casing){
        if(e.variant>=CasingVariants||std::abs(int(e.casing_vz))>16384||std::abs(int(e.casing_spin))>2560)return false;
    }else if(e.variant||e.casing_vz||e.casing_spin)return false;
    if(e.kind==Spray?(!e.count||e.count>SprayMax):e.count!=1)return false;
    return finite_in(e.x,-512.f,8704.f)&&finite_in(e.y,-512.f,8704.f)&&finite_in(e.z,-1024.f,1024.f)&&
           finite_in(e.vx,-64.f,64.f)&&finite_in(e.vy,-64.f,64.f);
}
inline bool valid(const Events& e,size_t bytes){
    if(!e.epoch||e.room>=200||!e.count||e.count>EventCap||e.reserved)return false;
    if(bytes!=EventsHeader+size_t(e.count)*sizeof(Event))return false;
    for(unsigned i=0;i<e.count;i++){
        if(!valid(e.events[i]))return false;
        if(i&&int32_t(e.events[i].seq-e.events[i-1].seq)<=0)return false; // strictly increasing
    }
    return true;
}
// Host: the recent events of one mission epoch, numbered from 1, each with its room and record time.
struct HostLog {
    uint32_t epoch=0,next=1;
    Event ring[LogCap]{};uint8_t rooms[LogCap]{};uint64_t at_ms[LogCap]{};
    unsigned head=0,size=0;
    void reset(uint32_t e){*this={};epoch=e;}
    uint32_t record(uint32_t e,uint8_t room,Event v,uint64_t now_ms){
        if(e!=epoch)reset(e);
        v.seq=next++;if(!next)next=1;
        const unsigned at=(head+size)%LogCap;
        if(size==LogCap)head=(head+1)%LogCap;else ++size;
        ring[at]=v;rooms[at]=room;at_ms[at]=now_ms;
        return v.seq;
    }
    // The events of `room` recorded within RepeatMs, oldest first, at most EventCap (the newest win).
    unsigned collect(uint32_t e,uint8_t room,uint64_t now_ms,Events& out)const{
        out={};
        if(e!=epoch||!e)return 0;
        unsigned picked[LogCap],n=0;
        for(unsigned i=0;i<size;i++){
            const unsigned at=(head+i)%LogCap;
            if(rooms[at]==room&&now_ms>=at_ms[at]&&now_ms-at_ms[at]<=RepeatMs)picked[n++]=at;
        }
        const unsigned first=n>EventCap?n-EventCap:0;
        out.epoch=e;out.room=room;
        for(unsigned i=first;i<n;i++)out.events[out.count++]=ring[picked[i]];
        return out.count;
    }
};
// Guest: each event plays once. Sequence numbers arrive in order per packet but packets may reorder.
struct Seen {
    uint32_t epoch=0,top=0;uint64_t bits=0;
    bool fresh(uint32_t e,uint32_t seq){
        if(!seq)return false;
        if(e!=epoch){epoch=e;top=0;bits=0;}
        if(!top||int32_t(seq-top)>0){
            const uint32_t shift=top?seq-top:64;
            bits=shift>=64?0:bits<<shift;
            bits|=1;top=seq;return true;
        }
        const uint32_t back=top-seq;
        if(back>=64)return false;
        const uint64_t mask=uint64_t(1)<<back;
        if(bits&mask)return false;
        bits|=mask;return true;
    }
};
// The native draw RNG (_mrand_seed 0x567f60): _rnd 0x405c10, _frnd 0x405cd0 and _rnd5050 0x405d70 each advance it
// once. The guest replays it in its own word, so the game's word is never touched.
struct Mrand {
    uint32_t seed=1;
    uint32_t next(){
        const uint32_t x=seed*0x41c64e6du+0x3039u;
        seed=(x^(x>>1))^((0u-(x&1u))&0xd0000001u); // 0x405cd3..0x405cfb: x^(x>>1), then the tap mask on bit 0
        return seed>>16;
    }
    float frnd(float lo,float hi){const uint32_t r=next();return float(double(lo)+double(r)*(double(hi)-double(lo))/65535.0);}
    int rnd(int lo,int hi){
        const uint32_t r=next(),span=uint32_t(hi>lo?hi-lo:lo-hi)+1u;
        return int(r%span)+(hi>lo?lo:hi);
    }
    int coin(){return int(next()&1u);}
};
// One blood bit, the native particle fields blood uses (offsets of the native particle in comments).
struct Bit {
    float x,y,z,vx,vy,vz;          // +0x14.. +0x28
    float scale,grow;              // +0x40, +0x4c
    float r,g,b;                   // +0x84..+0x8c (alpha +0x90 stays 1)
    int life,start,fade;           // +0xbc, +0xc4, +0xcc (fade as an integer: 45, 180 or 30)
    int state;                     // +0xe0: 1 drop and 2 spray in the air, 0 landed; sweat -1 in the air, -2 landed
    uint8_t flip,variant,layer;    // +0x5c, sprite offset from the particle base, +0xe4
    float angle=0,spin=0;uint32_t spin_seed=0,event_seq=0;
    bool casing=false;
    uint8_t sweat_sprite;          // 1: variant counts from the sweat base (*0x86c938), not the particle base
};
// What a landing bit needs from the room: whether the tile exists, whether its type stops a bit in the air
// (tiledef +0x118, the 0xa3fcb8 table) and whether it is a short-lived surface (tile +0xe9).
struct Surface { bool exists,stops,brief; };
// Rnd(lo,hi) and Frnd(lo,hi) draw from the replayed native RNG; Xy is _calc_xy(angle,speed,&vx,&vy).
struct Sim {
    Bit bits[BitCap]{};unsigned count=0;uint32_t epoch=0;uint8_t room=0;
    void reset(){count=0;}
    void place(uint32_t e,uint8_t r){if(e!=epoch||r!=room){count=0;epoch=e;room=r;}}
    Bit* add(){
        if(count==BitCap){std::copy(bits+1,bits+BitCap,bits);--count;} // the oldest makes room
        return &bits[count++];
    }
    template<class Frnd,class Xy> void spawn(const Event& e,Frnd frnd,Xy calc_xy){
        if(e.kind==Casing){
            Bit v{};v.casing=true;v.event_seq=e.seq;v.x=e.x;v.y=e.y;v.z=e.z;v.vx=e.vx;v.vy=e.vy;
            v.vz=e.casing_vz/256.f;v.spin=e.casing_spin/256.f;v.spin_seed=e.rng;v.variant=uint8_t(CasingBase+e.variant);
            v.flip=e.red;v.r=v.g=v.b=v.scale=v.grow=1.f;v.life=90;
            *add()=v;return;
        }
        const float r=e.red?.894f:.1f,g=e.red?.109f:.1f,b=e.red?.149f:.1f;
        const unsigned n=e.kind==Spray?std::min<unsigned>(e.count,SprayMax):1;
        for(unsigned i=0;i<n;i++){
            Bit v{};v.x=e.x;v.y=e.y;v.z=e.z;v.r=r;v.g=g;v.b=b;v.life=180;v.fade=45;v.layer=0;v.variant=1;
            const float angle=frnd(0.f,360.f);
            const float speed=frnd(0.f,e.kind==Spray?1.f:.25f);
            calc_xy(angle,speed,&v.vx,&v.vy);
            if(e.kind==Spray){
                v.vz=-frnd(2.f,3.f);v.scale=1.f;v.grow=.99f;v.state=2;
                v.vx+=.25f*e.vx;v.vy+=.25f*e.vy;
            }else{
                v.y+=8.f;v.z=-8.f;v.vz=-.3f;v.scale=.5f;v.grow=1.1f;v.state=1;
                v.vx+=.5f*e.vx;v.vy+=.5f*e.vy;
            }
            if(e.kind==Sweat){ // 0x466d6e..0x466dd5
                v.r=v.g=v.b=1.f;v.z-=4.f;v.x+=e.red?4.f:-4.f;v.vz-=.5f;
                v.sweat_sprite=1;v.variant=0x9b;v.state=-1;v.flip=e.red?0:1;
            }
            *add()=v;
        }
    }
    // One native tick (_particles_update then _blood_bits_update); Ground(x,y) returns the Surface under a point,
    // Coin() is _rnd5050 and Rnd(lo,hi) is _rnd on the bits' own replayed RNG.
    template<class Ground,class Coin,class Rnd> void step(Ground ground,Coin coin,Rnd rnd){
        unsigned kept=0;
        for(unsigned i=0;i<count;i++){
            Bit v=bits[i];
            if(v.life<=0)continue;
            if(!v.start)v.start=v.life;
            --v.life;
            if(v.casing){
                v.vz+=.15f;v.z+=v.vz;v.x+=v.vx;v.y+=v.vy;v.angle+=v.spin;
                const Surface surface=ground(v.x,v.y);
                // The native shell reverses on a blocked or out-of-map point (0x447303).
                if(!surface.exists||surface.stops){v.vx=-v.vx;v.vy=-v.vy;}
                if(v.z>=0.f&&v.vz>0.f){
                    v.z=0.f;v.vz*=-.5f;v.vx*=.9f;v.vy*=.9f;v.layer=2;
                    if(v.vz<-.15f){Mrand spin_rng{v.spin_seed};v.spin*=spin_rng.frnd(-2.f,2.f);v.spin_seed=spin_rng.seed;v.life=300;v.fade=30;}
                    else v.spin=0.f;
                }
                bits[kept++]=v;continue;
            }
            const bool flying=((v.state+2)&~2)!=0;
            if(flying){v.vz+=.15f;v.z+=v.vz;v.x+=v.vx;v.y+=v.vy;}
            v.scale*=v.grow;
            if(v.scale>1.f){v.scale=1.f;v.grow=1.f;} // a landed splat drops its stain here on the host
            const Surface s=ground(v.x,v.y);
            if(!s.exists){continue;}
            if(flying&&(v.z>=0.f||s.stops)){
                v.z=v.vz=v.vx=v.vy=0.f;
                v.flip=uint8_t(coin()!=0);
                v.life=v.start=300;v.fade=180;
                const bool sweat=v.state<0;
                if(sweat){v.r=0.f;v.g=v.b=1.f;v.life=30;v.fade=30;} // 0x4c0970: a short cyan splat
                if(s.brief){v.life=30;v.fade=30;}
                v.variant=uint8_t(0x10+(sweat?0:v.state*4-4)+rnd(0,3));v.sweat_sprite=0;
                v.scale=.5f;v.grow=1.1f;v.layer=3;v.state=sweat?-2:0;
            }
            bits[kept++]=v;
        }
        count=kept;
    }
    // Native _particle_pre_draw_and_fade with no fade-in: min(1,(life+1)/fade).
    static float alpha(const Bit& v){return v.fade?std::min(1.f,float(v.life+1)/float(v.fade)):1.f;}
};
}
