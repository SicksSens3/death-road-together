#pragma once
#include "fair_play.h"

namespace drfair {
// These masks can only authorize the sender's seat. Never copy them to
// personal progress. The host publishes its own shop separately on Steam.
struct Summary {
    uint8_t count,rareLo,rareHi,dayLo,dayHi;
    unsigned rares()const{return rareLo+256u*rareHi;}
    unsigned day()const{return dayLo+256u*dayHi;}
    bool valid()const{return count<=Active&&rares()<=510;}
};
// An exception belongs to one exact pick, never to the shop or another
// seat. Like the ownership mask it is self-reported, not authentication.
inline uint64_t pick_key(const Character &c){
    uint64_t h=14695981039346656037ULL;
    auto p=reinterpret_cast<const uint8_t*>(&c);
    for(unsigned i=0;i<sizeof(c);++i)h=(h^p[i])*1099511628211ULL;
    return h;
}
struct PickClaim {
    uint8_t key[8],legacy,perk,perkLarge,trait,traitLarge;
    bool matches(const Character &c)const{
        auto h=pick_key(c);return c.name[0]&&!memcmp(key,&h,8);
    }
    bool valid(const Bits &parts)const{
        return legacy<=1&&perkLarge<=1&&traitLarge<=1&&
            (perk?parts.has(perk+256u*perkLarge):!perkLarge)&&
            (trait?parts.has(trait+256u*traitLarge):!traitLarge);
    }
};
// Cosmetic ID and plain pick labels only. Never send character images,
// script callbacks, paths, stats or gear to populate a maker.
struct Loan {
    uint8_t row,large;
    char name[40],perk[40],trait[40];
    unsigned id()const{return row+256u*large;}
    bool valid()const{
        return row&&large<=1&&*name&&*perk&&*trait&&drnet::text_field(name)&&
               drnet::text_field(perk)&&drnet::text_field(trait);
    }
};
struct LoanPage {
    uint8_t size;
    Loan items[5];
    bool valid()const{
        if(!size||size>5)return false;
        Loan empty{};
        for(unsigned i=0;i<5;++i){
            if(i>=size){if(memcmp(items+i,&empty,sizeof(empty)))return false;continue;}
            if(!items[i].valid()||(i&&items[i].id()<=items[i-1].id()))return false;
        }
        return true;
    }
};
static_assert(sizeof(LoanPage)==611);
struct Options {
    uint8_t unlocked[6],cosmetics;
    Bits parts,characters;
    Summary info;
    PickClaim pick;
    static Options claim(const Owned &o,unsigned day){
        Options out{};
        for(unsigned i=0;i<48;i++)if(selectable(i)&&o.shop[i])out.unlocked[i/8]|=uint8_t(1u<<(i%8));
        out.cosmetics=std::min<unsigned>(o.shop[Statue],4);
        out.parts=o.parts;out.characters=o.characters;
        auto n=o.characters.size();
        day=std::min(day,65535u);
        out.info={uint8_t(o.count()),uint8_t(n),uint8_t(n>>8),uint8_t(day),uint8_t(day>>8)};
        return out;
    }
    bool valid()const{
        if(!pick.valid(parts)||(unlocked[3]&3)||cosmetics>4||parts.has(0)||parts.has(256)||
           characters.has(0)||characters.has(256)||!info.valid()||info.rares()!=characters.size())return false;
        unsigned n=0;
        for(unsigned i=0;i<48;i++)if(unlocked[i/8]&(1u<<(i%8)))++n;
        return info.count>=n+unsigned(cosmetics!=0)&&info.count<=n+9+unsigned(cosmetics!=0);
    }
    Owned read()const{
        Owned o{};
        for(unsigned i=0;i<48;i++)if(selectable(i))o.shop[i]=(unlocked[i/8]>>(i%8))&1;
        o.shop[Statue]=cosmetics;
        o.parts=parts;o.characters=characters;
        return o;
    }
};
struct LobbyOptions {
    Options host;
    Summary guests[3];
    uint8_t locked,practice;
    bool valid()const{
        if(locked>1||practice>1||!host.valid())return false;
        for(auto &s:guests)if(!s.valid())return false;
        return true;
    }
};
static_assert(sizeof(Options)==153&&sizeof(LobbyOptions)==170,"Fixed option records");
template<typename T> inline bool decode_options(const void *bytes,size_t size,T &out){
    if(!bytes||size!=sizeof(T))return false;
    T tmp{};memcpy(&tmp,bytes,sizeof(tmp));
    if(!tmp.valid())return false;
    out=tmp;return true;
}
}
