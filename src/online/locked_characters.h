#pragma once
#include "fair_play.h"

namespace drfair {
// Local only. Fixed records prevent unbounded allocation on damaged files.
// An empty but initialized file records that migration has already occurred.
struct Shelf {
    static constexpr unsigned Capacity=96;
    Character original[Capacity]{},saved[Capacity]{};
    Bits recruitOnly{};
    static bool same(const Character &a,const Character &b){
        return memcmp(&a,&b,sizeof(a))==0;
    }
    bool grandfathered(const Character &look)const{
        if(!look.name[0])return false;
        for(auto &c:original)if(same(c,look))return true;
        return false;
    }
    bool valid()const{
        if(recruitOnly.has(0)||recruitOnly.has(256))return false;
        for(auto &c:original)if(!drnet::valid_character(c))return false;
        for(auto &c:saved)if(!drnet::valid_character(c)||c.rare||c.special)return false;
        return true;
    }
    int add(const Character &look){
        if(!look.name[0]||look.rare||look.special||!drnet::valid_character(look))return -1;
        int free=-1;
        for(unsigned i=0;i<Capacity;++i){
            if(same(saved[i],look))return int(i);
            if(free<0&&!saved[i].name[0])free=int(i);
        }
        if(free>=0)saved[free]=look;
        return free;
    }
    // Require the exact revision displayed at confirmation, even if another
    // instance has replaced this slot since the player opened the menu.
    bool replace(unsigned index,const Character &expected,const Character &next={}){
        if(index>=Capacity||!expected.name[0]||!same(saved[index],expected)||
           !drnet::valid_character(next)||next.special||next.rare)return false;
        saved[index]=next;
        return true;
    }
};
struct File {
    uint32_t magic=0x53435244,version=1,capacity=Shelf::Capacity,digest=0;
    Shelf shelf{};
    uint32_t checksum()const{
        auto p=reinterpret_cast<const unsigned char*>(&shelf);
        uint32_t result=2166136261u;
        for(size_t i=0;i<sizeof(shelf);i++)result=(result^p[i])*16777619u;
        return result;
    }
    bool valid()const{
        return magic==0x53435244&&version==1&&capacity==Shelf::Capacity&&
               checksum()==digest&&shelf.valid();
    }
};
static_assert(sizeof(File)==16+64+2*96*211,"Change the sidecar version if its layout changes");
}
