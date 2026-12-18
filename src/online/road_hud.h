#pragma once
// Death Road Together (Protocol 32): the host's driving HUD for guests on the road, who draw it themselves (a guest
// on the road stays on the title; the game's road screen needs the run's own data). The host sends it about ten
// times a second while driving, only when it changed.
#include "party.h"
#include <algorithm>
#include <cmath>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
namespace drroad {
// Six equal columns between the road HUD's two margins. Keep the pair
// centred in column one and reserve the last column for the notebook.
struct Dashboard {
    float left,right,y,spacing;
    Dashboard(float w,float h,float native=0){
        // The engine steps its pixel scale independently of window height.
        // Both 1024x576 and 1280x720 use a 16 px inset and 64 px baseline.
        const float scale=native>0?native*.5f:std::min(w/1024.f,h/576.f);
        const float inset=16*scale;
        left=std::round(inset+(w-2*inset)/12);
        right=w-left;
        y=std::round(h-64*scale);
        spacing=std::round(34*scale);
    }
    float fuel()const{return left-spacing;}
    float speed()const{return left+spacing;}
};

constexpr unsigned MaxLines=5,TextBytes=79,SupplyBytes=80;
// How the host's line draws its picture (the line's +0xe8): an icon and the character's face (_draw_double
// 0x4b6a50), the icon only (_draw_event_icon 0x4b5150), or the face only (_draw_character_head 0x4b6a10).
enum LineKind:uint8_t {Plain=0,Reveal=1,Loot=2,Face=3};
// Position and colour are sampled from the host widget's draw pass.
#pragma pack(push,1)
struct Line {
    int16_t y=0,x=0,picture_y=0,picture_x=0;
    uint8_t kind=Plain,icon=0,chara=0,rgb[3]{};
    char text[TextBytes]{};
};
struct Hud {
    uint32_t seq=0;
    uint16_t colour_phase=0;
    uint32_t gas=0,gas_max=0,speed=0; // raw native words: trunk gas 0x9e2268, its full tank 0xa10310, car speed 0xa10308
    int16_t supplies_y=0;             // the supplies row's height (thousandths), and its text with icons
    uint8_t count=0;
    char supplies[SupplyBytes]{};
    Line lines[MaxLines]{};
    // Per road-team slot (the CrewEntry slots): morale as the portrait shows it (base + both bonus arrays, stat 0)
    // and whether it has been revealed. CrewEntry carries only the base stats.
    int8_t morale[8]{};
    uint8_t morale_known[8]{};
    // Protocol 37: the host's car as the road screen draws it (type 0xa102f8, 1-30 as the title road picks them, 0
    // unknown; frame set = variant 0xa102fc & 3) and its light (the nine colour scales at 0x9d62d0, thousandths; all
    // 1000 while the road isn't lit, 0x9d62b4 clear).
    uint8_t car=0,car_variant=0;
    uint16_t tint[9]{};
    // Protocol 38: 1 while the host's screen draws its road (the road screens, also behind a road event's panel);
    // 0 on its other screens (the event screen: black behind the panel).
    uint8_t backdrop=0;
    // Protocol 38: the road's scenery set (0x9d62ac). Each scenery layer draws its tile as sprite base + theme x the
    // layer's stride (_draw_road_layer 0x434430), so this picks the scenery's look (the tiles' order stays the guest's).
    uint8_t theme=0;
    // Protocol 39: the weather (0x9d62b0), in thousandths: rain on the road (its drops and the darker colours).
    int16_t weather=0;
    // Protocol 40: 1 while the host's screen isn't its road (0x4d1364/0x4d1374): an event panel, or the loadout screen
    // and fade before a location. A guest keeps its own panel up after a vote closes until the host is back on its
    // road, the next page replaces it, or the location starts.
    uint8_t away=0;
    uint8_t walkers[4]{},portraits=0,special_id=0,on_foot=0,gauges=0;
    // The extra road character (the Mountie at the border) is outside the crew.
    uint8_t special_look[offsetof(drnet::Character,rare)-offsetof(drnet::Character,female)]{};
};
#pragma pack(pop)
constexpr uint8_t MaxCar=30,MaxTheme=15;constexpr uint16_t MaxTint=4000;constexpr int16_t MaxWeather=10000;
static_assert(sizeof(Line)==93&&sizeof(Hud)==4*4+2+2+1+SupplyBytes+MaxLines*93+16+2+18+2+2+1+8+sizeof(Hud::special_look));
// A roadside portrait only carries appearance. Use display defaults for
// the rare fields outside that prefix. Never use it as a playable character.
inline drnet::Character road_special_look(const Hud &hud){
    drnet::Character look{};
    memcpy(look.name,"Road",5);
    memcpy(&look.female,hud.special_look,sizeof(hud.special_look));
    if(look.special)look.rare=look.slots=look.health=1;
    return look;
}

// Road widgets can be wrapped by the runtime. The four driving seats
// still identify the active cast, without exposing a local callback address.
inline uint8_t portrait_mask(uint8_t visible,uint8_t gauges,uint8_t active){
    return visible||!gauges?visible:uint8_t(active&15);
}

// A guest has no native driving simulation. Keep rain entirely in this view,
// separate from the game's particle pool and mission state.
struct WeatherClock {
    uint32_t epoch=0,anchor=0,last=0;
    uint64_t received=0;
    uint32_t advance(uint32_t scene,uint32_t host,uint64_t now){
        // A paused world can repeat the same tick indefinitely. Wall time
        // alone must never rewind the pool and replay its first 12 steps.
        if(!received||epoch!=scene||now<received){
            epoch=scene;anchor=last=host;received=now;
        }else if(int32_t(host-anchor)>0){
            anchor=host;received=now;
        }
        // Coast for at most 12 ticks through loss. A duplicate or a
        // jittery late sample must not generate the same drops twice.
        const uint32_t target=anchor+uint32_t(std::min<uint64_t>(12,(now-received)*60/1000));
        if(int32_t(target-last)>0)last=target;
        return last;
    }
    static uint32_t seed(uint32_t scene,uint32_t tick){
        return (scene*0x9e3779b9u)^(tick*0x85ebca6bu)^0x2545f491u;
    }
};
struct Rain {
    struct Drop {float x,y,vx,floor;unsigned splash;};
    static constexpr unsigned Capacity=512;
    Drop drops[Capacity]{};
    unsigned count=0;
    uint32_t generation=0,last=0;
    template<class Random>
    void advance(uint32_t scene,uint32_t tick,int weather,float width,float road,float scroll,Random &rng){
        if(!(width>=1&&width<=4096&&road>=0&&road<=256&&scroll>=-16&&scroll<=16)){
            count=0;last=tick;return;
        }
        if(generation!=scene||tick-last>15){count=0;generation=scene;last=tick-1;}
        const unsigned steps=std::min<uint32_t>(tick-last,4);last=tick;
        const float rate=std::clamp(weather,0,1000)*.001f;
        for(unsigned f=0;f<steps;++f){
            rng.seed=WeatherClock::seed(scene,tick-steps+1+f);
            for(unsigned i=0;i<count;){
                auto &d=drops[i];
                if(d.splash){
                    if(!--d.splash){d=drops[--count];continue;}
                    d.x+=scroll;
                }else{
                    d.x+=d.vx;d.y+=10.f;
                    if(d.y>=d.floor){d.y=d.floor;d.splash=5;}
                }
                ++i;
            }
            const unsigned spawn=rate>=1.f/15.f?unsigned(std::ceil(15.f*rate)):
                (weather&&rng.rnd(1,int((2.f-rate)*5.f))==1?1u:0u);
            for(unsigned i=0;i<spawn&&count<Capacity;++i){
                const float vx=std::clamp(scroll*.4f-4.5f,-9.f,1.f);
                drops[count++]={rng.frnd(-8.f,width+96.f),-rng.frnd(4.f,32.f),vx,
                                road+rng.frnd(0.f,42.f),0};
            }
        }
    }
};

// The eight native parallax layers contain sixteen cells each. Only fields read
// by the renderer go on the wire. The guest constructs its own native block.
constexpr unsigned Layers=8,Tiles=16;
struct SceneryTile {
    int32_t sprite=-1;
    float x=0,y=0,angle=0;
    uint32_t flip=0;
};
struct SceneryLayer {
    uint32_t generation=0;
    uint8_t index=0,theme=0;
    uint16_t reserved=0;
    int32_t base=0,stride=0;
    float parallax=0;
    SceneryTile tiles[Tiles]{};
};
struct Motion {
    uint32_t generation=0;
    uint32_t tick=0;
    float trip=0,velocity=0; // road pixels and road pixels per millisecond
};
static_assert(sizeof(SceneryTile)==20&&sizeof(SceneryLayer)==340&&sizeof(Motion)==16);
inline bool valid(const SceneryLayer &layer,int sprites){
    if(!layer.generation||layer.index>=Layers||layer.theme>MaxTheme||layer.reserved||
       layer.base<0||layer.base>=sprites||layer.stride<0||layer.stride>=sprites||
       !(layer.parallax>=0.f&&layer.parallax<=16.f))return false;
    for(const auto &t:layer.tiles){
        if(t.sprite==-1){if(t.x||t.y||t.angle||t.flip)return false;continue;}
        const int64_t sprite=int64_t(t.sprite)+layer.base+int64_t(layer.theme)*layer.stride;
        if(t.sprite<0||sprite>=sprites||t.flip>3||
           !(t.x>=-2048.f&&t.x<=2048.f&&t.y>=-2048.f&&t.y<=2048.f&&t.angle>=-360.f&&t.angle<=360.f))return false;
    }
    return true;
}
inline bool valid(const Motion &motion){
    return motion.generation&&motion.trip>=-10000000.f&&motion.trip<=10000000.f&&
           motion.velocity>=-4.f&&motion.velocity<=4.f;
}
// The native road can reset the trip counter when a mission hands back
// control. A large discontinuity belongs to a new set of scenery layers.
inline bool new_trip(const Motion &prior,float next,uint64_t elapsed){
    if(!prior.generation||elapsed>500)return true;
    return std::abs(next-prior.trip)>std::max(128.f,float(elapsed)*.75f);
}
// Extrapolate only the scrolling backdrop, never simulation or car controls.
// A small lead compensates for time in transit on a steady link. Bound the
// horizon and distance even for extreme but valid velocity samples.
struct TripClock {
    uint32_t generation=0;
    uint64_t received=0;
    float position=0,velocity=0,error=0;
    float at(uint64_t now)const{
        const float elapsed=now>received?float(std::min<uint64_t>(300,now-received)):0.f;
        return position+velocity*elapsed+error*std::max(0.f,1.f-elapsed*.01f);
    }
    void accept(const Motion &m,uint64_t now,uint32_t rtt){
        const bool continuous=generation==m.generation&&now>=received&&now-received<=500;
        const float lead=std::clamp(m.velocity*float(std::min(180u,rtt/2)),-32.f,32.f);
        const float next=m.trip+(continuous?lead:0.f);
        const float delta=continuous?at(now)-next:0.f;
        error=std::abs(delta)<=64.f?delta:0.f;
        generation=m.generation;received=now;position=next;velocity=m.velocity;
    }
};
inline bool text_ok(const char *s,size_t n){
    size_t i=0;
    for(;i<n&&s[i];++i){const auto u=uint8_t(s[i]);if(!(u>=32&&u!=127))return false;}
    if(i==n)return false; // terminated
    for(;i<n;++i)if(s[i])return false; // and zero after
    return true;
}
inline bool line_position(int x,int y){return x>=-1000&&x<=2000&&y>=-200&&y<=1200;}
inline bool valid(const Hud &h){
    if(!h.seq||h.count>MaxLines||h.supplies_y<0||h.supplies_y>1000||h.colour_phase>=360||!text_ok(h.supplies,SupplyBytes))return false;
    for(auto k:h.morale_known)if(k>1)return false;
    if(h.car>MaxCar||h.car_variant>3||h.backdrop>1||h.away>1||h.theme>MaxTheme||h.weather<-MaxWeather||h.weather>MaxWeather)return false;
    if(h.gauges>3)return false;
    if(h.on_foot>1||(h.on_foot&&h.car))return false;
    if(!h.on_foot){
        if(h.special_id)return false;
        for(auto id:h.walkers)if(id)return false;
    }
    if(!h.special_id){for(auto v:h.special_look)if(v)return false;}
    for(auto t:h.tint)if(t>MaxTint)return false;
    for(unsigned i=0;i<MaxLines;i++){
        const auto &l=h.lines[i];
        if(i>=h.count){Line empty{};if(memcmp(&l,&empty,sizeof(l)))return false;continue;}
        if(l.kind>Face||!line_position(l.x,l.y)||!line_position(l.picture_x,l.picture_y)||!text_ok(l.text,TextBytes))return false;
    }
    return true;
}
}
