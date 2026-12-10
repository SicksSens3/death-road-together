#pragma once
// Protocol 43: flames on burning things, played on the guest (Death Road Together). The host sends each burning
// thing's fire in its Actor (mission_wire.h: fire, fire_w, fire_h); the guest makes the game's flame particles
// itself, on its own random numbers, as the host's _thing_burn_effect (0x450730) makes them every tick. No native
// particle runs on a guest; these are typed renderer inputs only.
//
// What the host's game does, every tick a thing's burn timer (int 0x68) is above 0 (_game_update_things 0x456de1),
// once more when its size 0xac or 0xb0 is over 16 (0x456e04):
// - f = int8 0x6d / 100 (its flammability); a burn sound one tick in 45 (f < 0.5), 60 - 30f (f < 1) or 30;
// - one particle: an ember (_thing_ember_effect 0x44e4a0) when bit 1 of (id * 0x1e240 + its tick count 0x74) is
//   set, else a flame (_thing_flame_effect 0x44e510) or a lick (0x44e550), 50/50. Each one's green and blue are
//   then times f, and it adds two dynamic lights (not played here: the guest's lighting is the host's tint);
// - each starts from _flame_base (0x44e1f0): skipped while (id * 0x1e240 + tick) & (particles alive >> 6); at the
//   thing's x and y + z - lift 0x250, additive (_game_particle_ex 0x44e080), 15 ticks, a random flip, moving half
//   the thing's speed and 0.5-1.5 up, sprite particles base + 0x2e, colour (1, 0.1 + 0.2 rnd, 0.01), turned to
//   where it moves (_calc_angle_to_point of half its x speed and its y speed), moved across by +-(rnd^2) w and up
//   or down by +-rnd h, scaled 0.75-1.125 in x and y apart, fading out over its last 10 ticks and in over its
//   first 4 (_particle_pre_draw_and_fade 0x41f710), updated by _flame_update (0x445620): moved by its speed, the
//   x and y scales times their growth, and a new random flip on odd ticks. w and h are the thing's 0xac and 0xb0
//   (h = w when 0xb0 is 0), each at least half its sprite's width and height: the host sends them worked out.
// - a flame: sprite + 1, its x scale shrinks 0.98 and y scale grows 1.02 a tick. A lick: as made.
//   An ember: sprite base + 0xf, 0-15 ticks longer, its x speed +-0.25.
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>

namespace drfire {
constexpr unsigned FlameCap=320;   // guest particles alive at once (the host's pool holds 1024 of every kind)
constexpr unsigned SourceCap=64;   // burning things drawn in one frame
constexpr int LevelMax=126;        // the fire byte holds 1 + the flammability 0..126 in bits 0-6
constexpr uint8_t FireTwice=0x80;  // bit 7: the thing gets two particles a tick (0xac or 0xb0 over 16)
inline uint8_t encode_fire(int burn_timer,int flammability,float w,float h){
    if(burn_timer<=0)return 0;
    const bool twice=(w==w&&w>16.f)||(h==h&&h>16.f);
    return uint8_t((1+std::clamp(flammability,0,LevelMax))|(twice?FireTwice:0));
}
inline bool burning(uint8_t fire){return (fire&0x7f)!=0;}
inline bool valid_fire(uint8_t fire,uint8_t w,uint8_t h){return fire?burning(fire):!w&&!h;}
inline float level(uint8_t fire){return burning(fire)?float((fire&0x7f)-1)/100.f:0.f;}
inline int spawns(uint8_t fire){return burning(fire)?((fire&FireTwice)?2:1):0;}
// _flame_base's spread: the thing's 0xac (w) and 0xb0 (h, or w when 0), at least half its sprite's width and height.
inline float spread(float raw,float sprite_half){return std::max(std::isfinite(raw)?raw:0.f,sprite_half);}
inline uint8_t encode_spread(float v){return uint8_t(std::isfinite(v)?std::clamp(int(std::lround(v)),0,255):0);}

enum Look:uint8_t {Lick=0,Flame=1,Ember=2};
struct Particle {
    float x,y,vx,vy,angle;  // +0x14, +0x18, +0x20, +0x24, +0x38 (the y already holds z and the lift)
    float sx,sy,gx,gy;      // x and y scale +0x44/+0x48 and their growth +0x50/+0x54 (the scale +0x40 stays 1)
    float r,g,b;            // +0x84..+0x8c (alpha +0x90 stays 1)
    int life,start;         // +0xbc, +0xc4
    uint8_t sprite,flip;    // sprite: the particles base + this; +0x5c
};
// One burning thing as the guest draws it this frame: where its body is drawn (y includes z) and its speed in
// pixels a tick.
struct Source { uint16_t id; uint8_t fire,w,h; float x,y,vx,vy; };
struct Sim {
    Particle parts[FlameCap]{};unsigned count=0;uint32_t epoch=0;uint8_t room=0;
    void reset(){count=0;}
    void place(uint32_t e,uint8_t r){if(e!=epoch||r!=room){count=0;epoch=e;room=r;}}
    Particle* add(){
        if(count==FlameCap){std::copy(parts+1,parts+FlameCap,parts);--count;} // the oldest makes room
        return &parts[count++];
    }
    // _thing_burn_effect's particles for one source on one tick. tick: the thing's tick count (0x74 on the host,
    // the guest's own clock here). Rnd is _rnd(lo,hi), Frnd _frnd(lo,hi), Coin _rnd5050, Angle
    // _calc_angle_to_point(dx,dy); alive is the particles alive (the guest's flames, standing in for the pool).
    template<class Rnd,class Frnd,class Coin,class Angle>
    void burn(const Source &s,uint32_t tick,unsigned alive,Rnd rnd,Frnd frnd,Coin coin,Angle angle_to){
        if(!burning(s.fire))return;
        const float f=level(s.fire);
        const uint32_t key=uint32_t(s.id)*0x1e240u+tick;
        Look look=Lick;
        if(key&2u)look=Ember;else if(coin())look=Flame;
        if(key&(alive>>6))return; // _flame_base: fewer when many are alive
        const float w=s.w,h=s.h?s.h:s.w;
        Particle p{};p.x=s.x;p.y=s.y;p.r=1.f;p.sx=p.sy=1.f;p.gx=p.gy=1.f;
        p.life=15;p.flip=uint8_t(coin()!=0);
        p.vx=s.vx*.5f;p.vy=s.vy*.5f-frnd(.5f,1.5f);
        p.sprite=0x2e;
        p.g=frnd(0.f,1.f)*.2f+.1f;p.b=.01f;
        p.angle=angle_to(.5f*p.vx,p.vy);
        const float across=frnd(0.f,1.f),up=frnd(0.f,1.f);
        p.x+=(coin()?1.f:-1.f)*across*across*w; // _rndsign
        p.y+=(coin()?1.f:-1.f)*h*up;
        p.sx=frnd(.75f,1.125f);p.sy=frnd(.75f,1.125f);
        if(look==Flame){p.sprite=0x2f;p.gx=.98f;p.gy=1.02f;}
        else if(look==Ember){p.life+=rnd(0,15);p.sprite=0xf;p.vx+=frnd(-1.f,1.f)*.25f;}
        p.g*=f;p.b*=f;
        *add()=p;
    }
    // One native tick of _particles_update for these particles: count the life down, then _flame_update.
    template<class Coin> void step(Coin coin){
        unsigned kept=0;
        for(unsigned i=0;i<count;i++){
            Particle p=parts[i];
            if(p.life<=0)continue;
            if(!p.start)p.start=p.life;
            --p.life;
            p.x+=p.vx;p.y+=p.vy;p.sx*=p.gx;p.sy*=p.gy; // 0x41ed20 (no spin, the scale +0x40 grows by 1)
            if(p.life&1)p.flip=uint8_t(coin()!=0);
            parts[kept++]=p;
        }
        count=kept;
    }
    // _particle_pre_draw_and_fade with fade 10 and fade-in 4: min(1, (life + 1) / 10) * clamp((start - life) / 4).
    static float alpha(const Particle &p){
        const float out=std::min(1.f,float(p.life+1)/10.f);
        const float in=std::clamp(float(p.start-p.life)/4.f,0.f,1.f);
        return out*in;
    }
};

// The smoke of a fire's hurt (_game_update_things 0x456e32..0x457094). While a thing burns, once its
// timer is 120 or less, every 30 ticks (120, 90, 60, 30 and the 0 it goes out on) the game rolls _rnd(0, 99) < its
// flammability (int8 0x6d); on a hit it makes three puffs, then hurts the thing (a living human's hurt throws the
// pain glyph 0x92, the same glyph being grappled throws, so the glyph can't stand for the smoke). Any thing that
// burns can produce smoke: survivors, residents, pets, zombies, props. The host notes each set (its first puff's
// _game_particle_ex call, 0x456ee2) and sends a Smoke record to the guests in that room; the guest makes the three
// puffs where it draws that thing, on its own random numbers. Each puff (_game_particle_ex 0x44e080, plotted plain
// by 0x41f810, not lit):
// - at the thing's x and y - lift - 8, moved across by rnd^3 w and up or down by rnd^3 h (rnd in -1..1; w and h at
//   least half its sprite's width and height), sprite particles base + 0x2c, grey (0.2, 0.2, 0.2);
// - 90 ticks, waiting i * 5 ticks first (+0xb8: neither aged nor moved, and drawn at alpha 0), rising
//   0.125-0.25 a tick, plus a quarter of the thing's horizontal velocity on both axes (0x456fd0);
// - turned 0-360 and spinning 1-3 degrees a tick, left for the middle puff; scale 0.75-1, growing 0.5% a tick;
// - fading in over its first 15 ticks and out over its whole life (_particle_pre_draw_and_fade, 0xc8 15, 0xcc 90).
constexpr unsigned SmokeCap=48,SmokeIds=599;
constexpr int SmokeLife=90,SmokeFadeIn=15,SmokeSprite=0x2c;
constexpr int SmokeDriftUnits=256,SmokeDriftLimit=16*SmokeDriftUnits;
inline int16_t encode_smoke_drift(float vx){
    if(!std::isfinite(vx))return 0;
    const float drift=std::clamp(vx*.25f,-16.f,16.f);
    return int16_t(std::lround(drift*SmokeDriftUnits));
}
#pragma pack(push,1)
struct Smoke {
    uint32_t epoch=0;
    uint16_t id=0;          // the burning thing's actor id (1..599)
    uint32_t generation=0;  // its actor generation
    uint8_t room=0;         // its room (< 200)
    uint8_t w=0,h=0;        // how far the puffs spread across and up or down (px)
    float x=0,y=0;          // the host's point: the thing's x, and its y less its lift 0x250 (world px)
    int16_t drift=0;        // signed motion added to both axes in 1/256 px per tick
};
#pragma pack(pop)
static_assert(sizeof(Smoke)==23);
inline bool valid(const Smoke &s){
    return s.epoch&&s.id&&s.id<=SmokeIds&&s.generation&&s.room<200&&
           s.drift>=-SmokeDriftLimit&&s.drift<=SmokeDriftLimit&&
           s.x>=-1024.f&&s.x<=16384.f&&s.y>=-1024.f&&s.y<=16384.f; // (NaN fails these)
}
struct Puff {
    float x,y,vx,vy,angle,spin,scale;
    int life,start,delay;
    uint8_t flip;
};
struct SmokeSim {
    Puff parts[SmokeCap]{};unsigned count=0;uint32_t epoch=0;uint8_t room=0;
    void reset(){count=0;}
    void place(uint32_t e,uint8_t r){if(e!=epoch||r!=room){count=0;epoch=e;room=r;}}
    // The three puffs at (x, y): the thing's x and its y less its lift (where the guest draws it, its drawn height in
    // place of the lift); spread and drift are fixed when the host emits the smoke.
    template<class Frnd,class Coin> void puff(float x,float y,const Smoke &s,Frnd frnd,Coin coin){
        const float drift=float(s.drift)/SmokeDriftUnits;
        for(int i=0;i<3;i++){
            Puff p{};
            p.x=x;p.y=y-8.f;p.life=SmokeLife;p.delay=i*5;
            p.vx=drift;
            p.vy=drift-frnd(.5f,1.f)*.25f;
            float r=frnd(-1.f,1.f);p.x+=r*r*r*float(s.w);
            r=frnd(-1.f,1.f);p.y+=r*r*r*float(s.h);
            p.angle=frnd(0.f,360.f);
            p.spin=frnd(1.f,3.f)*float((i&1)*2-1);
            p.scale=frnd(.75f,1.f);
            p.flip=uint8_t(coin()!=0);
            if(count==SmokeCap){std::copy(parts+1,parts+SmokeCap,parts);--count;}
            parts[count++]=p;
        }
    }
    // One native tick of _particles_update: a waiting puff only counts its wait down; else it ages, then 0x41ed20
    // moves it, turns it by its spin and grows its scale (+0x4c 1.005).
    void step(){
        unsigned kept=0;
        for(unsigned i=0;i<count;i++){
            Puff p=parts[i];
            if(p.life<=0)continue;
            if(p.delay>0)--p.delay;
            else{
                if(!p.start)p.start=p.life;
                --p.life;
                p.x+=p.vx;p.y+=p.vy;p.angle+=p.spin;p.scale*=1.005f;
            }
            parts[kept++]=p;
        }
        count=kept;
    }
    static float alpha(const Puff &p){
        const float out=std::min(1.f,float(p.life+1)/float(SmokeLife));
        const float in=std::clamp(float(p.start-p.life)/float(SmokeFadeIn),0.f,1.f);
        return out*in;
    }
};
}
