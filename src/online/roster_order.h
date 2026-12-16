#pragma once
#include "shared_drag.h"
namespace drorder {
#pragma pack(push,1)
struct Team {uint8_t id[8],owner[8];};
struct Action {
    uint32_t scene,revision;
    drdrag::Grip source;
    uint8_t seat,op,to,target;
};
struct Snapshot {
    uint32_t scene,revision,ack;
    Team team;
    drdrag::Grip held[4];
    uint8_t reply;
};
#pragma pack(pop)
enum :uint8_t {Drop=6};
inline bool valid(const Team &t){
    for(int i=0;i<8;i++){
        if(t.owner[i]>4||(!t.id[i]&&t.owner[i]))return false;
        for(int j=0;j<i;j++)if((t.id[i]&&t.id[i]==t.id[j])||
            (t.owner[i]&&t.owner[i]==t.owner[j]))return false;
    }
    return true;
}
inline bool card(const drdrag::Grip &g){
    return drdrag::valid(g,drdrag::Roster)&&g.item<=255;
}
inline bool valid(const Action &a){
    if(!a.scene||!a.revision||a.seat>=4||!card(a.source))return false;
    if(a.op==Drop)return a.to<8&&a.target&&a.source.key!=a.to&&a.source.item!=a.target;
    return !a.to&&!a.target&&(a.op==drdrag::Take||a.op==drdrag::Move||a.op==drdrag::Release);
}
inline bool valid(const Snapshot &v){
    if(!v.scene||!v.revision||!valid(v.team)||v.reply>drdrag::Closed||
       bool(v.ack)!=(v.reply==drdrag::Granted||v.reply==drdrag::Refused))return false;
    for(int i=0;i<4;i++){
        auto &g=v.held[i];
        if(drdrag::empty(g))continue;
        if(v.reply==drdrag::Closed||!card(g)||v.team.id[g.key]!=g.item)return false;
        for(int j=0;j<i;j++)if(v.held[j].token&&v.held[j].key==g.key)return false;
    }
    return true;
}
inline bool permutation(const Team &a,const Team &b){
    if(!valid(a)||!valid(b))return false;
    for(int i=0;i<8;i++){
        if(!b.id[i]){if(a.id[i])return false;continue;}
        if(i>=4&&b.owner[i])return false;
        int j=0;while(j<8&&a.id[j]!=b.id[i])++j;
        if(j==8||a.owner[j]!=b.owner[i])return false;
    }
    return true;
}
inline bool proposed(const Snapshot &v,const Action &q,Team &next){
    if(!valid(v)||!valid(q)||v.reply==drdrag::Closed||v.scene!=q.scene||
       v.revision!=q.revision||q.op!=Drop||v.team.id[q.to]!=q.target)return false;
    auto &g=v.held[q.seat];
    if(g.token!=q.source.token||g.key!=q.source.key||g.item!=q.source.item)return false;
    for(auto &other:v.held)if(other.token&&other.key==q.to)return false;
    next=v.team;
    next.id[q.to]=v.team.id[g.key];next.id[g.key]=v.team.id[q.to];
    next.owner[q.to]=v.team.owner[g.key];next.owner[g.key]=v.team.owner[q.to];
    return permutation(v.team,next);
}
}
