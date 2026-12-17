#pragma once
#include "fair_play.h"
namespace drfair {
// The first four event IDs match the player's minimum personal tier.
// Base points are limited to actual road rewards, encounters and finishes.
enum class Result : uint8_t { Base, Rescue, Sale, Recruit, Death, Skull, Endless };
struct Event {
    Result kind;
    uint8_t value;
    bool valid()const{
        if(kind!=Result::Base)return kind<=Result::Endless&&value==1;
        switch(value){
        case 1:case 2:case 3:case 4:case 5:case 6:case 10:case 15:case 20:return true;
        default:return false;
        }
    }
};
static_assert(sizeof(Event)==2,"Result wire size");
struct Wallet {
    unsigned credit=0,bonus=0,denied=0,remainder=0,proposed=0,events=0;
    bool endless=false;
    // A wallet is scoped to one run, including reconnections and spectating.
    // Keep fractions until the guest earns a whole additional point.
    bool pay(Event event,unsigned balance,const Owned &owner,unsigned hostCount,
             uint64_t elapsedSeconds,unsigned &out){
        out=0;
        if(!event.valid()||hostCount>Active||balance>99||owner.shop[Cap]>99||
           events>=32+std::min<uint64_t>(elapsedSeconds,86400)*4)return false;
        unsigned tier=unsigned(event.kind);
        unsigned base=event.value;
        if(tier>=1&&tier<=4&&owner.shop[Extra]<tier)base=0;
        if(event.kind==Result::Endless){
            if(endless)return false;
            base=999;endless=true;
        }else{
            if(proposed+base>40+std::min<uint64_t>(elapsedSeconds,86400)*2)return false;
            proposed+=base;
        }
        ++events;
        unsigned n=owner.count(),gap=hostCount>n?hostCount-n:0;
        // Fourteen starter perks and the wallet are available at the start.
        constexpr unsigned span=Active-15;
        unsigned units=4*span;
        remainder+=base*std::min(gap,span);
        unsigned extra=remainder/units;remainder%=units;
        unsigned room=owner.shop[Cap]>balance?owner.shop[Cap]-balance:0;
        unsigned actual=std::min(room,base),added=std::min(room-actual,extra);
        credit+=actual;bonus+=added;denied+=base+extra-actual-added;
        out=actual+added;return true;
    }
};
}
