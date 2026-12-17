#pragma once
#include <stdint.h>
#include <cstdio>
#include <cstring>
namespace drjoin {
constexpr const char* file[]={"main-menu","rare-rewards","cheats","vehicle-seats","rare-recruitment","mouse-bindings","mission-clock","purrmz-cats","fullscreen","map-builder"};
constexpr const char* name[]={"Menu background","Rare rewards","Cheat menu","Vehicle Seats","Rare recruitment","Mouse bindings","Mission clock","Purrmz cats","Fullscreen","Map builder"};
constexpr unsigned Count=sizeof(file)/sizeof(file[0]),All=(1u<<Count)-1;
struct Details {
    unsigned features=0,mode=0,day=0,players=0,vote=0,seconds=0,flags=0,drop=0,car=0,season=0,deploy=0,fit=0,rare=0;
    bool parse(const char *s){
        if(!s)return false;
        unsigned *parts[]={&features,&mode,&day,&players,&vote,&seconds,&flags,&drop,&car,&season,&deploy,&fit,&rare};
        const unsigned limits[]={All,255,255,4,2,60,63,1,30,6,8,1,1};
        for(int k=0;k<13;k++){
            unsigned v=0,n=0;
            while(*s>='0'&&*s<='9'){
                if(++n>4)return false;
                v=v*10+unsigned(*s++-'0');
            }
            if(!n||v>limits[k]||(k==12?*s!=0:*s++!=','))return false;
            *parts[k]=v;
        }
        return players!=0&&seconds>=5&&(!deploy||deploy>=4);
    }
    bool same(const Details &d) const {
        return features==d.features&&mode==d.mode&&day==d.day&&vote==d.vote&&seconds==d.seconds&&
            flags==d.flags&&car==d.car&&season==d.season&&deploy==d.deploy&&fit==d.fit&&rare==d.rare;
    }
};
inline bool connect_id(const char *s,size_t cap,uint64_t &id){
    constexpr char key[]="+connect_lobby ";
    size_t i=sizeof(key)-1;
    if(!s||cap<=i||memcmp(s,key,i))return false;
    uint64_t v=0;
    for(;i<cap&&s[i];i++){
        if(s[i]<'0'||s[i]>'9'||v>(UINT64_MAX-unsigned(s[i]-'0'))/10)return false;
        v=10*v+unsigned(s[i]-'0');
    }
    if(!v||i==cap)return false;
    id=v;return true;
}
}
