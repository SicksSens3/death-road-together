#pragma once
#include <stdint.h>
#include <string.h>

// Float texts over things (Protocol 42, Death Road Together): the lines the host's game reports over a survivor, a
// resident or an item through _thing_report_ex (0x44f8c0): "says" lines (_thing_say), health, ammo and fuel
// reports, the weapon switched to, script reports ("CAR START!"). The host's game makes each a particle hung on the
// thing (+0x88, update _game_update_float_text 0x446e50); guests get no particles from the world mirror, so the host
// sends each one and the guest draws it over its replica of the thing the way 0x446e50 places it. Text only, from
// the game's own lines: printable ASCII, bounded. The pickup prompt isn't sent (the guest works it out, pickup.h).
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
inline bool valid(const Text &t){
    if(!t.epoch||!t.id||t.id>Capacity||!t.generation||t.room>=200||t.instant>1||!t.lift||t.lift>64||
       !t.duration||t.duration>MaxDuration||!t.length||t.length>MaxText)return false;
    for(unsigned i=0;i<MaxText;i++)if(i<t.length?!printable(t.text[i]):t.text[i]!=0)return false;
    return true;
}
// The host's line as sent: non-printable bytes (the game's colour and glyph codes) dropped, cut at MaxText.
inline uint8_t copy_text(Text &t,const char *s,unsigned limit){
    unsigned n=0;
    for(unsigned i=0;s&&i<limit&&s[i]&&n<MaxText;i++)if(printable(s[i]))t.text[n++]=s[i];
    for(unsigned i=n;i<MaxText;i++)t.text[i]=0;
    t.length=uint8_t(n);return t.length;
}
// _game_update_float_text: the line rises 16 (10/(10+t))^3 px as its t ticks run out.
inline float rise(int remaining){const float k=10.f/(10.f+float(remaining<0?0:remaining));return 16.f*k*k*k;}
// _game_update_type_text: a typed line shows one more letter every other tick.
inline unsigned shown(const Text &t,unsigned age){
    if(t.instant)return t.length;
    const unsigned n=age/2+1;return n<t.length?n:t.length;
}
}
