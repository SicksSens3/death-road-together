#pragma once
// Death Road Together (Protocol 32): the host's driving HUD for guests on the road, who draw it themselves (a guest
// on the road stays on the title; the game's road screen needs the run's own data). The host sends it about ten
// times a second while driving, only when it changed.
#include <stdint.h>
#include <string.h>
namespace drroad {
constexpr unsigned MaxLines=5,TextBytes=79,SupplyBytes=80;
enum LineKind:uint8_t {Plain=0,Reveal=1,Loot=2};
// One road message line as the host's widget shows it: its text (the font's icon glyphs included) and its height,
// in thousandths of the screen height.
// x: the widget's left edge in thousandths of the screen width (messages slide in from the side).
struct Line { int16_t y=0,x=0; uint8_t kind=Plain; char text[TextBytes]{}; };
struct Hud {
    uint32_t seq=0;
    uint32_t gas=0,gas_max=0,speed=0; // raw native words: trunk gas 0x9e2268, its full tank 0xa10310, car speed 0xa10308
    int16_t supplies_y=0;             // the supplies row's height (thousandths), and its text with icons
    uint8_t count=0;
    char supplies[SupplyBytes]{};
    Line lines[MaxLines]{};
    // Per road-team slot (the CrewEntry slots): morale as the portrait shows it (base + both bonus arrays, stat 0)
    // and whether it has been revealed. CrewEntry carries only the base stats.
    int8_t morale[8]{};
    uint8_t morale_known[8]{};
};
inline bool text_ok(const char *s,size_t n){
    size_t i=0;
    for(;i<n&&s[i];++i){const auto u=uint8_t(s[i]);if(!(u>=32&&u!=127))return false;}
    if(i==n)return false; // terminated
    for(;i<n;++i)if(s[i])return false; // and zero after
    return true;
}
inline bool valid(const Hud &h){
    if(!h.seq||h.count>MaxLines||h.supplies_y<0||h.supplies_y>1000||!text_ok(h.supplies,SupplyBytes))return false;
    for(auto k:h.morale_known)if(k>1)return false;
    for(unsigned i=0;i<MaxLines;i++){
        const auto &l=h.lines[i];
        if(i>=h.count){Line empty{};if(memcmp(&l,&empty,sizeof(l)))return false;continue;}
        if(l.kind>Loot||l.y<-200||l.y>1200||l.x<-1000||l.x>2000||!text_ok(l.text,TextBytes))return false;
    }
    return true;
}
}
