#pragma once
#include "party.h"
#include <algorithm>
#include <stdint.h>
#include <string.h>

// No unlock in this file is an instruction to write a shop value.
// A guest can misrepresent their choices for a run. Their claim never
// contributes to another seat, a permanent save or the local unlock list.
namespace drfair {
using drnet::Character;
constexpr unsigned Fields=58, Active=56, Statue=57, Extra=52, Cap=56;
constexpr unsigned Copies=4, RareLimit=512;
inline bool selectable(unsigned i){return i<48 && i!=24 && i!=25;}
inline bool in_summary(unsigned i){return i<Fields && i!=24 && i!=25;}
struct Bits {
    uint8_t bytes[64]{};
    bool has(unsigned id)const{return id<RareLimit && (bytes[id/8]&(1u<<(id%8)));}
    void add(unsigned id){if(id && id<RareLimit && id!=256)bytes[id/8]|=uint8_t(1u<<(id%8));}
    unsigned size()const{unsigned n=0;for(auto b:bytes)for(;b;b&=b-1)++n;return n;}
};
struct Owned {
    uint8_t shop[Fields]{};
    Bits parts{},characters{};
    unsigned count()const{
        unsigned n=0;
        for(unsigned i=0;i<Fields;i++)if(in_summary(i)&&shop[i])++n;
        return n;
    }
};
inline Owned pool(const Owned &owner,const Owned &host){
    Owned out=owner;
    for(unsigned i=0;i<Fields;i++)if(selectable(i)||i==Statue)
        out.shop[i]=std::max(owner.shop[i],host.shop[i]);
    for(unsigned i=0;i<sizeof(out.parts.bytes);++i)out.parts.bytes[i]|=host.parts.bytes[i];
    return out;
}
struct Party {
    struct Seat {uint64_t player=0;Owned owned{};};
    Seat slots[Copies]{};
    bool frozen=false;
    bool update(unsigned i,uint64_t id,const Owned &what){
        if(frozen||i>=Copies)return false;
        slots[i]={id,id?what:Owned{}};return true;
    }
    Owned available(unsigned i)const{
        if(i>=Copies)return {};
        if(!i||!slots[i].player)return slots[0].owned;
        return pool(slots[i].owned,slots[0].owned);
    }
};
inline uint64_t key(const char *text){
    uint64_t h=14695981039346656037ULL;
    for(unsigned i=0;i<40&&text[i];i++)h=(h^uint8_t(text[i]))*1099511628211ULL;
    return h;
}
// Name keys follow the active registrations in perkdef.df, lines 2227-2663.
// An unlocked stock trait has no shop index. Indexes are zero-based.
constexpr int Base=-1, Unknown=-2;
struct Stock {uint64_t name;int index;};
inline int stock(const char *name,bool trait){
    if(!*name)return Base;
    static constexpr Stock choices[]={
        {0xb5f191c7220a01cfULL,  1}, // perk 0
        {0xd2a4310702cb35c0ULL,  2}, // perk 1
        {0xd011f7c3c15285c2ULL,  3}, // perk 2
        {0xb5cd590e7b9b36c4ULL,  4}, // perk 3
        {0xd6818bd606df5d53ULL,  5}, // perk 4
        {0x5ba826466bceab3cULL, 11}, // perk 5
        {0x1be5718527935a39ULL, 10}, // perk 6
        {0xf616b5d2165f49faULL,  6}, // perk 7
        {0x3ced14069b309624ULL,  0}, // perk 8
        {0xd5f62f4bc9eeda86ULL,  7}, // perk 9
        {0xc1fa988a3d394edeULL,  8}, // perk 10
        {0x7ca657f469d7d6dcULL,  9}, // perk 11
        {0x458d89633324f5bcULL, 12}, // perk 12
        {0x2c9893e0d072260aULL, 13}, // perk 13
        {0x3b68fc4c324eae09ULL, 17}, // perk 14
        {0x74e61438d07ea647ULL, 16}, // perk 15
        {0xa127aa445969842fULL, 15}, // perk 16
        {0x64689a6e9990d66aULL, 14}, // perk 17
        {0x60d71c08a05354a8ULL, 18}, // perk 18
        {0x8f9d592f3153c9aaULL, 19}, // perk 19
        {0x6db7dc40accb6cd5ULL, 20}, // perk 20
        {0x50fc21f894f69ee1ULL, 21}, // perk 21
        {0x837301507fc59300ULL, 22}, // perk 22
        {0x57e4a8c02602d4d6ULL, 23}, // perk 23
        {0x6c834ac80f713681ULL, 26}, // perk 24
        {0x1baff0a86f56da3fULL, 27}, // perk 25
        {0x1b85223704edd7e3ULL, 28}, // perk 26
        {0x87e8592640700020ULL, 31}, // perk 27
        {0xdbb538288e5fd5b8ULL, 29}, // perk 28
        {0x7e2d5bf17d94cc9cULL, 30}, // perk 29
        {0x3743957c10da8991ULL, 32}, // perk 30
        {0xa81fb820cd0d20feULL, 33}, // perk 31
        {0xd9fcec1cc992346dULL, -1}, // trait 0
        {0xd39d69f4b5ceb52fULL, -1}, // trait 1
        {0xc2449622113397b8ULL, -1}, // trait 2
        {0xfc7f92e6f6d7f748ULL, -1}, // trait 3
        {0xca69b96a648f7fcbULL, -1}, // trait 4
        {0x1d9ac5c4fcf686b1ULL, -1}, // trait 5
        {0xe2497507b797cd90ULL, -1}, // trait 6
        {0x380dac2710b593e9ULL, -1}, // trait 7
        {0x47f6876f2b5b8169ULL, -1}, // trait 8
        {0xecf9f59a6ecd59f0ULL, -1}, // trait 9
        {0x85476830a5223733ULL, -1}, // trait 10
        {0x31394feb94968c11ULL, -1}, // trait 11
        {0x4d57a3e47bbc6501ULL, -1}, // trait 12
        {0x1c2da872ae9a6064ULL, -1}, // trait 13
        {0xff31d5f8ffaae5a4ULL, -1}, // trait 14
        {0x7c50d14fa988a4caULL, -1}, // trait 15
        {0xfc5618897ab2ca20ULL, -1}, // trait 16
        {0xd4029a26cfc7fc49ULL, -1}, // trait 17
        {0x3dc9b42631a3390aULL, -1}, // trait 18
        {0xd7936eea5b3b3454ULL, 39}, // trait 19
        {0x5ae23ba0b8dcca38ULL, 42}, // trait 20
        {0xc990f2c48649e089ULL, 40}, // trait 21
        {0x64239e0418885825ULL, 36}, // trait 22
        {0x3aacd310cd2ef4a3ULL, 38}, // trait 23
        {0x6c5941390bf3de42ULL, 41}, // trait 24
        {0x4e889aec97b50e0aULL, 35}, // trait 25
        {0xc12dabc7e5373a04ULL, 34}, // trait 26
        {0x4705376a77cbcd62ULL, 37}, // trait 27
        {0xd7a45eb9c172ad2cULL, 43}, // trait 28
        {0x735f620f227c9670ULL, 44}, // trait 29
        {0x8b36b6ae673205eeULL, 45}, // trait 30
        {0xf4817fc2fe51174fULL, 46}, // trait 31
        {0xb51632e069de27d4ULL, 47}, // trait 32
    };
    auto hash=key(name);
    for(unsigned i=trait?32:0;i<(trait?65:32);i++)if(hash==choices[i].name)return choices[i].index;
    return Unknown;
}
enum class Part : uint8_t {Perk,Trait,Hat,Glasses,Head,Body,Survivor};
enum class Access : uint8_t {Owned,Borrowed,Missing};
struct Need { Part part;Access access;int shop;unsigned rare; };
struct Review {
    Need list[7]{};
    unsigned count=0;
    bool playable=true,permanent=true;
    void check(Part part,bool mine,bool possible,int index=Base,unsigned rare=0){
        if(mine)return;
        permanent=false;playable&=possible;
        list[count++]={part,possible?Access::Borrowed:Access::Missing,index,rare};
    }
};
// Keys for locally known rare abilities. A rare may teach a stock ability.
// The extracted survivor and the individual rewards have different ownership.
struct Abilities {
    uint64_t perks[RareLimit]{},traits[RareLimit]{};
    unsigned find(bool trait,const char *name,const Bits &ids)const{
        if(!*name)return 0;
        uint64_t value=key(name);
        for(unsigned i=1;i<RareLimit;i++)if(ids.has(i)&&(trait?traits:perks)[i]==value)return i;
        return 0;
    }
};
inline unsigned rank_for_hat(unsigned value,unsigned base){
    const unsigned more[]={0,9,15,27,45};
    for(unsigned i=0;i<5;i++)if(value<=base+more[i])return i;
    return 5;
}
inline Review inspect(const Character &c,const Owned &mine,const Owned &allowed,const Abilities &catalog,
                      bool grandfathered,unsigned base_hats,unsigned base_glasses){
    Review result;
    if(!c.name[0]||grandfathered)return result;
    if(c.rare){
        unsigned id=c.special+256u*c.large;
        result.check(Part::Survivor,mine.characters.has(id),false,Base,id);
        return result;
    }
    for(unsigned t=0;t<2;t++){
        const char *name=t?c.trait:c.perk;
        int index=stock(name,t);
        if(index==Base)continue;
        unsigned my_id=catalog.find(t,name,mine.parts);
        unsigned loan=catalog.find(t,name,allowed.parts);
        result.check(t?Part::Trait:Part::Perk,my_id||(index>=0&&mine.shop[index]),
                     loan||(index>=0&&allowed.shop[index]),index,loan);
    }
    auto hat=rank_for_hat(c.parts[2],base_hats);
    result.check(Part::Hat,hat<=mine.shop[Statue],hat<=allowed.shop[Statue],Statue);
    if(c.parts[3]>base_glasses)
        result.check(Part::Glasses,mine.shop[Statue]>=2,allowed.shop[Statue]>=2,Statue);
    auto layer=[&](Part part,unsigned row,unsigned large){
        if(row){unsigned id=row+large*256;result.check(part,mine.parts.has(id),allowed.parts.has(id),Base,id);}
    };
    layer(Part::Head,c.specialHead,c.headLarge);
    layer(Part::Body,c.specialBody,c.large);
    return result;
}
inline Character use_own(Character c,const Review &review,const Character &fallback){
    for(unsigned i=0;i<review.count;i++)switch(review.list[i].part){
    case Part::Perk:memcpy(c.perk,fallback.perk,sizeof(c.perk));break;
    case Part::Trait:memcpy(c.trait,fallback.trait,sizeof(c.trait));break;
    case Part::Hat:c.parts[2]=0;break;
    case Part::Glasses:c.parts[3]=0;break;
    case Part::Head:c.specialHead=c.headLarge=0;break;
    case Part::Body:c.specialBody=0;break;
    case Part::Survivor:return fallback;
    }
    return c;
}
}
