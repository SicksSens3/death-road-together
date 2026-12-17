#pragma once
#include <stdint.h>
#include <string.h>
namespace drjournal {
// Values displayed by the notebook never drive simulation or profile writes.
inline bool plain(const char *s,unsigned n){
    for(unsigned i=0;i<n;i++){
        if(!s[i])return true;
        if(s[i]<32||s[i]>126||s[i]=='$')return false;
    }
    return false;
}
inline unsigned share(int reserve){
    return reserve>0?1u+(unsigned(reserve)-1)/4:0;
}
inline bool current(uint64_t stamp,uint64_t now,unsigned limit){
    return stamp&&stamp<=now&&limit>=120&&limit<=300&&now-stamp<=limit;
}
#pragma pack(push,1)
struct Score {
    uint32_t kills,items,revives,travel;
    uint16_t deaths;
    uint8_t outcome,alive;
    char last[16];
    char name[20];
};
struct Sheet { uint8_t id;int8_t stats[13]; };
struct Snapshot {
    uint32_t epoch;
    uint8_t checked,waiting,menus,loading,dry;
    char trading[4][32];
    Sheet sheet[8];
    Score score[4];
    bool valid()const{
        if((checked|waiting|menus|loading|dry)>15)return false;
        for(auto &s:score)if(s.outcome>5||s.alive>1||!plain(s.name,sizeof(s.name))||!plain(s.last,sizeof(s.last)))return false;
        for(auto &s:trading)if(!plain(s,sizeof(s)))return false;
        for(auto &s:sheet)for(auto v:s.stats)if(v < -64||v>99)return false;
        return true;
    }
};
struct Result {
    uint32_t id;
    char choice[80],changes[128];
    bool valid()const{return id&&plain(choice,sizeof(choice))&&plain(changes,sizeof(changes));}
};
#pragma pack(pop)

// A search is tied to the native object, never to a grid square or to who
// happened to be nearest. Finishing the last charge is different from using
// one charge. Do not turn a failed lock attempt into an open container.
struct Prop {
    uint32_t generation;
    int amount,charges;
    uint8_t loot;
    bool open,openable,locked,action,dialogue;
    bool stocked()const{return loot>0&&loot<8&&amount>0;}
    bool useful()const{return action||dialogue;}
};
struct Search {
    Prop prior{};
    bool searched=false;
    bool sample(Prop next,bool targeted){
        const auto p=prior;prior=next;
        if(!next.generation||p.generation!=next.generation){searched=false;return false;}
        if(next.locked||(!p.stocked()&&next.stocked())||next.charges>p.charges||
           (next.useful()&&p.open&&!next.open)){searched=false;return false;}
        if(searched)return false;
        const bool opened=!p.open&&next.open&&(p.openable||p.stocked()||targeted);
        const bool drained=p.stocked()&&!next.stocked();
        const bool spent=p.charges>0&&next.charges==0;
        const bool retired=p.useful()&&!next.useful();
        if(next.charges>0&&!retired)return false;
        searched=opened||(targeted&&((drained||spent)||(retired&&p.openable)))||
            (retired&&(drained||spent));
        return searched;
    }
};
struct Inventory {
    int supply[8]{};
    uint16_t gear[3]{};
    int copies(unsigned w)const{
        return (gear[0]==w)+(gear[1]==w)+(gear[2]==w);
    }
};
// Match each world stack to an increase inside one survivor's update.
// Two distinct stacks can share a type. One increase cannot pay twice.
struct Gains {
    Inventory before{},after{};
    bool take(unsigned kind,int amount){
        if(!kind||kind>=8||amount<=0||before.supply[kind]<0||
           after.supply[kind]<=before.supply[kind])return false;
        const int available=after.supply[kind]-before.supply[kind];
        before.supply[kind]+=amount<available?amount:available;
        return true;
    }
    bool weapon(unsigned w){
        if(!w||after.copies(w)<=before.copies(w))return false;
        for(auto &slot:after.gear)if(slot==w){slot=0;return true;}
        return false;
    }
};
struct Observation {
    int seat=-1,character=0;
    uint32_t epoch=0;
    Inventory before{};
    bool zombie=false;
};
struct Life {
    int id=0;
    uint32_t seed=0;
    bool down=false;
    bool died(int hp){
        if(!id||down||hp>0)return false;
        down=true;return true;
    }
    bool bind(int next,uint32_t identity){
        const bool revived=down&&next==id&&seed==identity;
        id=next;seed=identity;down=false;
        return revived;
    }
};
struct Road {
    uint32_t generation=0;
    float prior=0;
    bool moving=false;
    double total=0;
    void advance(unsigned trip,float now,bool driving){
        // The host's road counter runs down. Only count consecutive driving
        // samples, never a reset, backwards jitter or a menu-to-road jump.
        if(moving&&driving&&generation==trip&&trip){
            if(now>prior)return; // recovering from backwards jitter earns no distance
            if(prior-now<2048.f)total+=prior-now;
        }
        moving=driving;prior=now;generation=trip;
    }
};
}
