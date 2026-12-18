#pragma once
#include <stdint.h>
#include <string.h>
#include "party.h"
#include "story_index.h"
namespace drvote {
constexpr int DefaultSeconds=15;
// These are bounded native CYOA fields, never assume a menu is safe to
// dismiss just because the first choice says BACK.
inline bool upgrade_exit(const char *first,const char *text,int count){
    return count>0&&count<=8&&memchr(first,0,80)&&memchr(text,0,5000)&&
        (!strcmp(first,"Leave for now")||!strcmp(first,"Leave this thing be")||!strcmp(first,"BACK"))&&
        strstr(text,"ZOMBO POINTS:");
}
// Once every voter has picked, a timed vote is decided SettleMs later, or at its deadline if that's sooner (the owner,
// 2026-12-09: a 3 second countdown after everyone picks). Picks can still change until then. Every screen works out
// the countdown from the same marks (all_picked), so it needs nothing new on the wire.
constexpr unsigned SettleMs=3000;
enum Mode:uint8_t {Timed,Host,First};
inline bool all_picked(unsigned members,const int8_t picks[4]){
    if(!members)return false;
    for(int i=0;i<4;i++)if((members&(1u<<i))&&picks[i]<0)return false;
    return true;
}
struct Ballot {
    uint32_t id=0;uint64_t deadline=0;uint8_t count=0,members=0,mode=Timed;
    int8_t picks[4]{-1,-1,-1,-1};int first=-1,first_seat=-1;
    bool pick(int seat,unsigned choice){
        if(seat<0||seat>=4||!(members&(1<<seat))||choice>=count||(mode==Host&&seat!=0))return false;
        picks[seat]=choice;if(first<0){first=choice;first_seat=seat;}return true;
    }
    int result(uint64_t now)const{
        if(!members)return 0;
        if(mode==Host)return (members&1)?picks[0]:-1;
        if(mode==First){
            if(first_seat>=0&&(members&(1<<first_seat)))return first;
            for(int i=0;i<4;i++)if((members&(1<<i))&&picks[i]>=0)return picks[i];
            return -1;
        }
        // Until the deadline (brought forward by settle() once everyone has picked), nothing is decided.
        if(now<deadline)return -1;
        int tally[8]{};
        for(int i=0;i<4;i++)if((members&(1<<i))&&picks[i]>=0)++tally[picks[i]];
        // Most votes wins. Any tie for the most votes is settled by a d20 roll-off
        // (Tie, then roll_off over tie_mask()); with no votes at all, the first choice.
        int best=0;
        for(int i=0;i<count;i++)if(tally[i]>tally[best])best=i;
        if(!tally[best])return 0;
        for(int i=0;i<count;i++)if(i!=best&&tally[i]==tally[best])return Tie;
        return best;
    }
    // Every tick on the host, before result(): everyone has picked, so the vote ends SettleMs from the first tick that
    // saw it (later ticks leave that deadline alone: now + SettleMs is past it).
    void settle(uint64_t now){
        if(mode==Timed&&all_picked(members,picks)&&now+SettleMs<deadline)deadline=now+SettleMs;
    }
    static constexpr int Tie=-2;
    // The choices tied for the most votes (bit per choice); only meaningful when result() is Tie.
    unsigned tie_mask()const{
        int tally[8]{};
        for(int i=0;i<4;i++)if((members&(1<<i))&&picks[i]>=0)++tally[picks[i]];
        int top=0;for(int i=0;i<count;i++)top=tally[i]>top?tally[i]:top;
        unsigned mask=0;for(int i=0;i<count;i++)if(top&&tally[i]==top)mask|=1u<<i;
        return mask;
    }
};
// The d20 roll-off: one die per tied choice; the highest among them all rolls again until one
// stands alone. rolls[i] is choice i's last roll (0 when it didn't roll). rand20() gives 1..20.
template<class R> inline int roll_off(unsigned tied,uint8_t rolls[8],R rand20){
    for(int i=0;i<8;i++)rolls[i]=0;
    for(int round=0;round<64;round++){
        int best=0,at=-1,count=0;
        for(int i=0;i<8;i++)if(tied&(1u<<i)){rolls[i]=uint8_t(rand20());if(rolls[i]>best){best=rolls[i];at=i;}}
        unsigned next=0;
        for(int i=0;i<8;i++)if((tied&(1u<<i))&&rolls[i]==best){next|=1u<<i;++count;}
        if(count<=1)return at;
        tied=next;
    }
    for(int i=0;i<8;i++)if(tied&(1u<<i))return i;
    return 0;
}
#pragma pack(push,1)
// Only settings that govern shared gameplay belong in this record.
constexpr unsigned MaxFeatureRules=16;
struct Rules {
    uint8_t mode,seconds,flags,car,season;
    uint8_t count=0;
    int16_t values[MaxFeatureRules]{};
    bool matches(unsigned expected,const int *low,const int *high) const {
        if(count!=expected||count>MaxFeatureRules)return false;
        for(unsigned i=0;i<count;i++)if(values[i]<low[i]||values[i]>high[i])return false;
        for(unsigned i=count;i<MaxFeatureRules;i++)if(values[i])return false;
        return true;
    }
    bool valid() const {
        return count<=MaxFeatureRules && mode<=First && seconds>=5 && seconds<=60 && flags<64 && car>=1 && car<=30 && season<=6;
    }
};
static_assert(sizeof(Rules)==6+2*MaxFeatureRules);
struct Note {
    uint16_t stop;
    uint8_t condition,story,forecast,line;
    bool valid()const{
        if(stop>drstories::StopCount||condition>5)return false;
        if(stop&&(drstories::entries[stop-1].siege?(condition==1||condition==2):condition==5))return false;
        return story<10&&forecast<=89&&line<10&&
            (stop||(!condition&&!story))&&(forecast||!line);
    }
};
struct Open {uint32_t id;uint8_t count,mode,seconds,lines,members;char title[40];Note note;};
struct Text {uint32_t id;uint8_t index;char text[200];};
struct Pick {uint32_t id;uint8_t choice;};
struct Marks {
    uint32_t id;int8_t picks[4];
    uint8_t voters=0;
    uint16_t left_ms=0;
};
// Death Road Together roll, with elapsed time for an original-mod reconnect.
constexpr unsigned RollDuration=2170;
struct Roll {uint32_t id;uint8_t rolls[8],winner;uint16_t elapsed_ms;};
// Death Road Together (Protocol 35): the event's picture beside its text, as the host's game shows it. The game's
// event scripts set it (cyoa-set-char-icon / cyoa-set-image-icon): a character (kind 1: its look; kind 2: a pet or
// other drawn body, bank 1-2 and body), or an event card (kind 3: a sprite of the installed content, tinted).
enum IconKind:uint8_t {NoIcon,CharacterIcon,PetIcon,CardIcon};
struct Icon {uint32_t id;uint8_t kind,hint,upper,rgb[3];uint16_t visual;uint32_t image;drnet::Character look;uint8_t crew_id=0;};
#pragma pack(pop)
// Disposable display cache only. A restored ballot still has to pass every
// wire check. The host sends the remaining seconds, which may have decreased.
struct HeldPanel {
    Open prior{};
    Icon image{};
    char text[5200]{},choices[8][80]{};
    bool matches(const Open &o,const Icon &i,const char *body,const char (&labels)[8][80])const{
        if(!prior.id||prior.id!=o.id||o.mode!=Timed||prior.mode!=o.mode||
           !o.count||o.count>8||prior.count!=o.count||prior.members!=o.members||
           prior.lines!=o.lines||strcmp(prior.title,o.title)||strcmp(text,body)||
           i.id!=o.id||memcmp(&image,&i,sizeof(i)))return false;
        for(unsigned j=0;j<o.count;j++)if(strcmp(choices[j],labels[j]))return false;
        return true;
    }
};
inline bool valid_icon(const Icon &i,unsigned sprite_count){
    if(!i.id||i.kind>CardIcon||bool(i.crew_id)!=(i.kind==CharacterIcon||i.kind==PetIcon))return false;
    if(i.kind==CharacterIcon)return !i.upper&&!i.visual&&!i.image&&i.look.name[0]&&drnet::valid_character(i.look);
    if(i.kind==PetIcon)return i.upper>=1&&i.upper<=drnet::MaxPetBank&&!i.image;
    if(i.kind==CardIcon)return i.image>0&&i.image<sprite_count&&!i.upper&&!i.visual;
    return !i.upper&&!i.visual&&!i.image;
}
inline bool valid_marks(const Marks &m,const Open &o){
    if(!o.id||o.id!=m.id||m.voters>15||m.left_ms>60000||
       (o.mode!=Timed&&m.left_ms))return false;
    for(int i=0;i<4;++i)if(m.picks[i]<-1||m.picks[i]>=int(o.count)||
                           (!(m.voters&(1u<<i))&&m.picks[i]!=-1))return false;
    return true;
}
inline Marks snapshot(const Ballot &b,uint64_t now){
    Marks m{};m.id=b.id;m.voters=b.members;
    if(b.mode==Timed&&b.deadline>now)
        m.left_ms=uint16_t(b.deadline-now>60000?60000:b.deadline-now);
    for(int i=0;i<4;++i)m.picks[i]=(m.voters&(1u<<i))?b.picks[i]:-1;
    return m;
}
// Project the host budget onto the local monotonic clock. Repeated marks
// may shorten a ballot but can never extend it or restart the countdown.
struct Deadline {
    uint32_t id=0;
    uint64_t end=0;
    void resume(uint64_t paused,uint64_t now){
        if(id&&end>paused&&now>paused)end+=now-paused;
    }
    void sync(const Marks &m,uint64_t now,uint32_t rtt_ms){
        const unsigned transit=rtt_ms>500?250:rtt_ms/2;
        const uint64_t projected=now+(m.left_ms>transit?m.left_ms-transit:0);
        if(id!=m.id||projected<end)end=projected;
        id=m.id;
    }
};
inline bool valid_roll(const Roll &r,const Open &open,const Marks &marks){
    if(!r.id||r.id!=open.id||r.id!=marks.id||open.mode!=Timed||open.count>8||
       r.winner>=open.count||!r.rolls[r.winner]||r.elapsed_ms>RollDuration)return false;
    Ballot tally;tally.count=open.count;tally.members=15;
    for(int i=0;i<4;i++){
        if(marks.picks[i]<-1||marks.picks[i]>=int(open.count))return false;
        tally.picks[i]=marks.picks[i];
    }
    unsigned tied=tally.tie_mask();
    if(!tied||!(tied&(tied-1)))return false;
    unsigned others=tied&~(1u<<r.winner);
    for(int i=0;i<8;i++){
        if(bool(r.rolls[i])!=bool(tied&(1u<<i))||r.rolls[i]>20)return false;
        // In a two-choice roll neither die was eliminated in an earlier round.
        if(others==(1u<<i)&&r.rolls[i]>r.rolls[r.winner])return false;
    }
    return true;
}
// Vote text: printable ASCII, newlines, and the game font's picture glyphs (bytes 128-255: portraits, items and
// icons inside event text, Protocol 31); no other control bytes.
inline bool text_byte(char c){const auto u=uint8_t(c);return u=='\n'||(u>=32&&u!=127);}
template<unsigned N> inline bool plain(const char (&s)[N]){
    bool end=false;
    for(auto c:s){if(!c){end=true;continue;}if(end||!text_byte(c))return false;}
    return end;
}
}
