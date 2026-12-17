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
    uint8_t outcome;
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
        for(auto &s:score)if(s.outcome>4||!plain(s.name,sizeof(s.name)))return false;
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
struct Mark {
    uint32_t epoch;
    uint16_t x,y;
    uint8_t room;
    bool valid()const{return epoch&&room<200&&x<512&&y<512;}
};
#pragma pack(pop)
}
