#pragma once
#include <cstdint>
#include <cstring>

namespace drdrag {
enum Menu:uint8_t { Gear=1, Trunk=2, Roster=3 };
enum Op:uint8_t { Watch=1, Leave, Take, Move, Release };
enum Reply:uint8_t { Update, Granted, Refused, Closed };
constexpr uint16_t Extent=4095;
#pragma pack(push,1)
// Gear keys are seat (or NPC row + 4) times three plus slot. Trunk
// keys exclude Trash. Token distinguishes consecutive grabs of one slot.
struct Grip {
    uint32_t token;
    uint16_t item,x,y;
    uint8_t key;
};
struct Input {
    uint32_t epoch,revision;
    uint8_t menu,seat,op;
    Grip grip;
};
struct Cell {uint16_t item;uint8_t count;};
struct View {
    uint32_t epoch,revision,ack;
    uint8_t menu,reply;
    Grip held[4];
    Cell trunk[14];
};
#pragma pack(pop)
inline bool empty(const Grip &g){return !g.token&&!g.item&&!g.x&&!g.y&&!g.key;}
inline bool valid(const Grip &g,int menu){
    return g.token&&g.item&&g.item<=1025&&g.x<=Extent&&g.y<=Extent&&
        ((menu==Gear&&g.key<36)||(menu==Trunk&&g.key<14)||(menu==Roster&&g.key<8&&g.item<=255));
}
inline bool valid(const Input &v){
    if(!v.epoch||!v.revision||v.seat>=4||v.menu!=Gear||v.op<Watch||v.op>Release)return false;
    return v.op<=Leave?empty(v.grip):valid(v.grip,v.menu);
}
inline bool valid(const View &v){
    if(!v.epoch||!v.revision||(v.menu!=Gear&&v.menu!=Trunk)||v.reply>Closed||
       bool(v.ack)!=(v.reply==Granted||v.reply==Refused))return false;
    for(auto c:v.trunk)if((v.menu!=Trunk||v.reply==Closed)?(c.item||c.count):
                         (c.item>1025||bool(c.item)!=bool(c.count)))return false;
    for(int i=0;i<4;i++){
        auto &g=v.held[i];if(empty(g))continue;
        if(v.reply==Closed||!valid(g,v.menu))return false;
        if(v.menu==Trunk&&(i||v.trunk[g.key].item!=g.item))return false;
        for(int j=0;j<i;j++)if(v.held[j].token&&v.held[j].key==g.key)return false;
    }
    return true;
}
struct Holds {
    Grip held[4]{};
    uint64_t last[4]{};
    void clear(int i){if(unsigned(i)<4){held[i]={};last[i]=0;}}
    bool busy(int key,int except=-1)const{
        for(int i=0;i<4;i++)if(i!=except&&held[i].token&&held[i].key==key)return true;
        return false;
    }
    void expire(uint64_t now,unsigned viewers){
        for(int i=0;i<4;i++)if(!(viewers&(1u<<i))||now-last[i]>=10000)clear(i);
    }
    bool apply(int i,Op op,const Grip &g,int menu,uint64_t now){
        if(unsigned(i)>=4||!valid(g,menu))return false;
        auto &a=held[i];
        if(op==Take){
            if(a.token||busy(g.key))return false;
        }else{
            if(a.token!=g.token||a.key!=g.key||a.item!=g.item)return false;
            if(op==Release){clear(i);return true;}
            if(op!=Move||now-last[i]<50)return false;
        }
        a=g;last[i]=now;return true;
    }
};
}
