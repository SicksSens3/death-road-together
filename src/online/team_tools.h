#pragma once
#include <algorithm>
#include <cmath>
#include <stdint.h>
namespace drteam {
enum Phrase : uint8_t { None, Look, Help, Here, Loot, Leaving, Wait };
constexpr const char *phrases[]={"","LOOK HERE","HELP!","OVER HERE","LOOT","LEAVING","WAIT"};
constexpr unsigned Limit=8191;
#pragma pack(push,1)
struct Signal {uint32_t epoch;uint16_t x,y;uint8_t room,phrase;};
struct Member {uint16_t x,y,ms;uint8_t room,state;};
struct Note {uint16_t item;uint8_t seat,put;};
struct Pulse {
    uint32_t epoch;
    Member team[4];
    Signal mark;
    uint16_t serial,revision;
    uint8_t from,waiting;
    Note notes[4];
};
#pragma pack(pop)
inline bool focus_change(const Signal &v){
    return !v.epoch&&!v.room&&!v.phrase&&!v.y&&v.x>=1&&v.x<=2;
}
inline bool valid(const Signal &v){
    return v.epoch&&v.x<=Limit&&v.y<=Limit&&v.room<200&&v.phrase>=Look&&v.phrase<=Wait;
}
inline bool valid(const Pulse &p){
    if(p.from>=4||p.waiting>4)return false;
    for(auto v:p.team)if(v.x>Limit||v.y>Limit||v.room>=200||v.ms>9999||v.state>3)return false;
    if(p.mark.phrase&&(!valid(p.mark)||p.mark.epoch!=p.epoch||!p.serial))return false;
    if(!p.mark.phrase&&(p.mark.epoch||p.mark.x||p.mark.y||p.mark.room))return false;
    for(auto n:p.notes)if(n.item>1025||n.seat>=4||n.put>1)return false;
    return true;
}
inline int wheel(float x,float y,float radius){
    if(x*x+y*y<radius*radius)return Look;
    const float angle=std::atan2(x,-y);
    return Help+(int(std::lround(angle*(5.f/6.2831853f)))+5)%5;
}
struct Edge {float x,y;char arrow;};
inline Edge edge(float x,float y,float width,float height,float inset){
    float a=width*.5f,b=height*.5f,dx=x-a,dy=y-b;
    float k=std::max(std::fabs(dx)/std::max(1.f,a-inset),std::fabs(dy)/std::max(1.f,b-inset));
    if(k<=1.f)return {x,y,0};
    return {a+dx/k,b+dy/k,std::fabs(dx)>std::fabs(dy)?(dx>0?'>':'<'):(dy>0?'v':'^')};
}

inline bool in_range(int x,int y,const Signal &v){
    return std::abs(x-int(v.x))<=720&&std::abs(y-int(v.y))<=480;
}
inline bool gained(const uint16_t (&before)[3],const uint16_t (&after)[3],int index){
    auto item=after[index];if(!item)return false;
    return std::count(after,after+index+1,item)>std::count(before,before+3,item);
}
}
