#pragma once
#include <stdint.h>
#include <string.h>

// Float texts over things (Protocol 42, Death Road Together): the lines the host's game reports over a survivor, a
// resident or an item through _thing_report_ex (0x44f8c0): "says" lines (_thing_say), health, ammo and fuel
// reports, the weapon switched to, script reports ("CAR START!"). The host's game makes each a particle hung on the
// thing (+0x88, update _game_update_float_text 0x446e50); guests get no particles from the world mirror, so the host
// sends each one and the guest draws it over its replica of the thing the way 0x446e50 places it. Text only, from
// the game's own lines: bounded printable ASCII or a complete, allowlisted label. The pickup prompt isn't sent (the guest works it out, pickup.h).
namespace drfloat {
constexpr unsigned MaxText=47,MaxDuration=600,Capacity=599;
#pragma pack(push,1)
struct Text {
    uint32_t epoch=0;
    uint16_t id=0;          // the thing's actor id (1..599)
    uint32_t generation=0;  // its actor generation
    uint8_t room=0;         // its room (< 200)
    uint8_t instant=0;      // 1: shown whole at once (+0x68); 0: typed in, a letter every other tick
    uint8_t lift=0;         // px above the thing's feet: 20, or a survivor's head sprite's +0xe
    uint16_t duration=0;    // ticks (+0xbc), 1..600
    uint8_t rgb[3]{};       // its colour (+0x84..0x8c) x 255
    uint8_t length=0;       // 1..47
    char text[MaxText]{};   // length bytes, then zeros
};
#pragma pack(pop)
static_assert(sizeof(Text)==66);
inline bool printable(char c){return c>=0x20&&c<=0x7e;}
// The native death report is one font glyph, not a loot icon or a prefix.
// Keep it out of trader_label so it cannot introduce a signed count.
inline bool death_label(const char *s,unsigned n){
    return s&&n==1&&uint8_t(s[0])==0xe7;
}
// Only an entire allowlisted label or a signed loot count may contain markup. Never accept
// arbitrary control codes embedded in network text.
inline bool trader_label(const char *s,unsigned n){
    if(!s||!n||n>2)return false;
    if(n==2&&uint8_t(s[0])==0xf2&&s[1]=='$')return true;
    const uint8_t glyph=uint8_t(s[n-1]);
    return n==1&&glyph>=0xb6&&glyph<=0xbc; // native loot windows, indices 1 through 7
}
// During P1's local trader dialogue native report timers can stop while
// other players keep exploring. Only bridge a recently refreshed symbol.
inline bool refresh_trader(const Text &line,uint32_t epoch,uint32_t generation,
                           unsigned room,uint64_t elapsed){
    return elapsed>=250&&elapsed<=750&&epoch&&line.epoch==epoch&&
        line.generation==generation&&line.room==room&&trader_label(line.text,line.length);
}
// Reports replace each other per actor. The packet replay window also
// admits unseen older packets so unrelated actors can recover from loss.
struct ReportOrder {
    uint64_t newest[Capacity+1]{};
    bool accept(unsigned id,uint64_t seq){
        if(!id||id>Capacity||seq<=newest[id])return false;
        newest[id]=seq;
        return true;
    }
};
// An empty native trader report hides its previous icon when approached.
// A one-tick blank replaces it even on older peers using the same format.
inline void blank(Text &line){
    memset(line.text,0,sizeof(line.text));
    line.text[0]=' ';line.length=1;line.instant=1;line.duration=1;line.lift=20;
}
inline bool blank_label(const Text &line){
    return line.length==1&&line.text[0]==' '&&line.instant&&line.duration==1;
}
// A single known icon followed by a signed decimal count. Never pass
// through arbitrary formatting, chained icons or text escape sequences.
inline bool loot_count(const char *s,unsigned n){
    if(!s||n<3||n>10||!trader_label(s,1))return false;
    unsigned i=s[1]==' '?2:1;
    if((s[i]!='+'&&s[i]!='-')||++i==n)return false;
    for(;i<n;++i)if(s[i]<'0'||s[i]>'9')return false;
    return true;
}
inline bool valid(const Text &t){
    if(!t.epoch||!t.id||t.id>Capacity||!t.generation||t.room>=200||t.instant>1||!t.lift||t.lift>64||
       !t.duration||t.duration>MaxDuration||!t.length||t.length>MaxText)return false;
    const bool label=death_label(t.text,t.length)||trader_label(t.text,t.length)||loot_count(t.text,t.length);
    for(unsigned i=0;i<MaxText;i++)if(i<t.length?(!label&&!printable(t.text[i])):t.text[i]!=0)return false;
    return true;
}
// Keep exact trader labels. Normalize coloured pickup counts to an icon and ASCII.
inline uint8_t copy_text(Text &t,const char *s,unsigned limit){
    unsigned n=0;
    if(death_label(s,limit)||trader_label(s,limit)){memcpy(t.text,s,limit);n=limit;}
    else{
        char icon=0;
        for(unsigned i=0;s&&i<limit&&s[i]&&n<MaxText;i++){
            if(!n&&!icon&&trader_label(s+i,1))icon=s[i];
            else if(printable(s[i]))t.text[n++]=s[i];
        }
        if(icon&&n<10){
            char label[10]={icon};
            memcpy(label+1,t.text,n);
            if(loot_count(label,n+1)){++n;memcpy(t.text,label,n);}
        }
    }
    for(unsigned i=n;i<MaxText;i++)t.text[i]=0;
    t.length=uint8_t(n);return t.length;
}
// The pain glyph (Protocol 45): _human_float_angst (0x45be10) throws one font glyph off a hurt survivor (0x92, or 0x93
// in a grapple) as a free particle: from its feet 8 px up, for 30 ticks, moving a push across (_frnd +-0.5) and 0.625
// up a tick (0x41ed20), in red (1, 0.25, 0.25). The host sends which survivor, the glyph and the push; the guest
// throws it from where it draws that survivor (the host's point if it doesn't).
#pragma pack(push,1)
struct Glyph {
    uint32_t epoch=0;
    uint16_t id=0;          // the survivor's actor id (1..599)
    uint32_t generation=0;  // its actor generation
    uint8_t room=0;         // its room (< 200)
    uint8_t glyph=0;        // 0x92 or 0x93
    int8_t push=0;          // across, in 1/254 px a tick (-127..127)
    float x=0,y=0;          // where the host threw it (world px)
};
#pragma pack(pop)
static_assert(sizeof(Glyph)==21);
constexpr unsigned GlyphTicks=30;
constexpr float GlyphRise=.625f,GlyphLift=8.f;
inline bool valid(const Glyph &g){
    return g.epoch&&g.id&&g.id<=Capacity&&g.generation&&g.room<200&&(g.glyph==0x92||g.glyph==0x93)&&g.push>=-127&&
           g.x>=-1024.f&&g.x<=16384.f&&g.y>=-1024.f&&g.y<=16384.f; // (NaN fails these)
}
inline int8_t glyph_push(float vx){
    if(!(vx>=-.5f))vx=vx>0.f?.5f:-.5f; // NaN or below
    if(vx>.5f)vx=.5f;
    const float v=vx*254.f;return int8_t(v<0.f?v-.5f:v+.5f);
}
// _game_update_float_text: the line rises 16 (10/(10+t))^3 px as its t ticks run out.
inline float rise(int remaining){const float k=10.f/(10.f+float(remaining<0?0:remaining));return 16.f*k*k*k;}
// _game_update_type_text: a typed line shows one more letter every other tick.
inline unsigned shown(const Text &t,unsigned age){
    if(t.instant)return t.length;
    const unsigned n=age/2+1;return n<t.length?n:t.length;
}
}
