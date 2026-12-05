#pragma once
#include "mission_wire.h"
namespace drmission {
constexpr int PatchSide=5;
#pragma pack(push,1)
struct RoomPatch {
    uint32_t epoch=0, ticket=0, generation=0; // ticket is the source publication number
    uint16_t id=0, width=0, height=0, left=0, top=0;
    uint8_t source=0, destination=0, seat=0;
    uint16_t sprite[PatchSide][PatchSide][5]{};
};
#pragma pack(pop)
static_assert(sizeof(RoomPatch)==275);
inline bool patch_geometry(const RoomPatch &p){
    return p.epoch && p.ticket && p.id && p.id<=Capacity && p.generation && p.seat>=1 && p.seat<=3 &&
           p.source<200 && p.destination<200 && p.source!=p.destination &&
           p.width>=PatchSide && p.width<=512 && p.height>=PatchSide && p.height<=512 &&
           p.left+PatchSide<=p.width && p.top+PatchSide<=p.height;
}
inline bool patch_valid(const RoomPatch &p,int sprite_limit){
    if(!patch_geometry(p))return false;
    bool visible=false;
    for(const auto &row:p.sprite)for(const auto &cell:row)for(auto sprite:cell){
        if(sprite>=sprite_limit)return false;
        visible|=sprite!=0;
    }
    return visible;
}
inline bool patch_contains(const RoomPatch &p,int x,int y){
    return x>=p.left && x<p.left+PatchSide && y>=p.top && y<p.top+PatchSide;
}
inline const Actor *patch_owner(const Scene &source,const RoomPatch &p){
    if(!source.header.number || source.header.spectator || source.header.epoch!=p.epoch ||
       source.header.room!=p.source || source.header.seat!=p.seat)return nullptr;
    for(unsigned i=0;i<source.header.count;++i){
        const auto &a=source.actors[i];
        if(a.kind==1 && a.seat==p.seat && a.room==p.source && a.id==p.id && a.generation==p.generation)return &a;
    }
    return nullptr;
}
inline bool patch_matches(const RoomPatch &p,const Frame &h,const Actor &hero,const TileRow *rows){
    if(!patch_geometry(p) || h.spectator || h.epoch!=p.epoch || h.room!=p.destination || h.seat!=p.seat ||
       h.number<=p.ticket || h.room_columns!=p.width || h.room_rows!=p.height || hero.kind!=1 || hero.room!=h.room ||
       hero.seat!=p.seat || hero.id!=p.id || hero.generation!=p.generation || hero.x<0 || hero.y<0 || !patch_contains(p,hero.x/64,hero.y/64))return false;
    int dx=p.left-h.left,dy=p.top-h.top;
    if(dx<0 || dy<0 || dx+PatchSide>Columns || dy+PatchSide>Rows)return false;
    for(int y=0;y<PatchSide;++y)if(memcmp(rows[dy+y].sprite[dx],p.sprite[y],sizeof(p.sprite[y])))return false;
    return true;
}
struct PatchSlot {
    RoomPatch patch{};
    uint64_t at=0,last_send=0;
    // At most 32 four-byte confirmations plus one 311-byte offer in any sliding second.
    uint64_t proofs[32]{};
    unsigned proof_index=0;
    // Millisecond timestamps are truncated. The extra millisecond protects the rolling boundary.
    bool take_proof(uint64_t now){
        auto &old=proofs[proof_index];
        if(!now || (old && (now<old || now-old<=1000)))return false;
        old=now;proof_index=(proof_index+1)%32;return true;
    }
    bool fresh(uint64_t now)const{return patch.ticket && now>=at && now-at<4000;}
    bool budget(uint64_t now)const{return !last_send || (now>=last_send && now-last_send>1000);}
};
inline bool patch_arrived(const PatchSlot &slot,const Scene &source,uint32_t visit,const PlayerMotion &m,
                          uint32_t ticket,uint64_t now){
    const auto &p=slot.patch;
    if(!slot.fresh(now) || !visit || p.ticket<visit || p.ticket!=ticket || !patch_owner(source,p) ||
       m.epoch!=p.epoch || m.room!=p.destination || m.frame<=p.ticket || m.frame<=source.header.number ||
       !(m.own.flags&OwnPresent) || !(m.mask&(1u<<p.seat)))return false;
    const auto &pos=m.positions[p.seat];
    return pos.x>=0 && pos.y>=0 && patch_contains(p,pos.x/64,pos.y/64);
}
}
