#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "party.h"

// UVULA uses a 600-entry thing pool. A complete snapshot replaces the
// previous one, including removals. No native addresses cross this boundary.
namespace drmission {
// At the native 2x scale, 63 rows cover a 1920-pixel portrait window
// with a tile of margin on each side of the vertical viewport.
constexpr int Columns=63, Rows=63, Capacity=599, Batch=10;
static_assert(Rows<64);
constexpr uint64_t AllRows=(uint64_t(1)<<Rows)-1;
#pragma pack(push,1)
struct Frame {
    uint32_t epoch, number;
    int16_t left, top;
    uint16_t count;
    uint8_t room, seat, spectator;
    uint16_t room_columns,room_rows;
    uint64_t changed_rows=AllRows;
};
struct TileRow { uint32_t number; uint8_t row; uint16_t sprite[Columns][5]; };
struct Actor {
    uint16_t id;
    uint32_t generation;
    int16_t x,y,z; // quarter pixels
    uint8_t room, kind, seat, facing;
    uint16_t visual; // prop sprite id, or zombie head and lower body indices
    uint8_t upper, step, pose;
};
struct Actors { uint32_t number; uint8_t count; Actor values[Batch]; };
struct Input { uint32_t epoch; int8_t x,y; uint8_t buttons; uint16_t aim=0; int8_t weapon_steps=0; }; // 0 uses native aiming; 1..3600 encode tenths of a degree.
enum MenuAction:uint8_t {OpenMenu=1,CloseMenu,SwapGear,CarMenu}; // CarMenu: a guest's own car menu pick (target = the item)
struct MenuCommand {uint32_t epoch,revision;uint8_t action,target,from,to,target_id=0;};
// One local roster position, including independent gear/status data for NPCs.
struct CrewEntry {
    uint32_t revision;
    uint8_t slot,id,owner,fielded,pet,pet_body,health,slots,bound;
    uint8_t look[offsetof(drnet::Character,rare)];
    int8_t stats[13];
    uint16_t weapons[3],stacks[3],carried[8];
};
static_assert(sizeof(CrewEntry)<=224);
struct MenuState {
    uint32_t epoch,revision;uint8_t deployed,opened,nearby[4],slots[4],notice[4],health[4];
    uint16_t weapons[4][3];
    uint16_t supplies[7],carried[4][8],stacks[4][3];
    uint8_t bound[4];
    int8_t stats[4][13];
};
#pragma pack(pop)
static_assert(sizeof(TileRow)<=672 && sizeof(Actors)<=224);
static_assert(sizeof(MenuState)<=224);
struct Scene { Frame header{}; TileRow tiles[Rows]{}; Actor actors[Capacity]{}; };
struct Receiver {
    Scene staging{},shown{};
    uint64_t remaining_rows=0;
    unsigned count=0,seatMask=0,recipient=0;
    bool pending=false;
    bool begin(Frame f,unsigned seat){
        if(pending||!f.epoch||!f.number||f.number<=shown.header.number||f.seat>3||f.spectator>1||(f.seat!=seat)!=bool(f.spectator)||
           !seat||seat>3||!f.room_columns||!f.room_rows||f.room_columns>512||f.room_rows>512||f.room>=200||!f.count||f.count>Capacity||
           f.left< -Columns||f.top< -Rows||f.left>512||f.top>512)return false;
        bool new_room=!shown.header.number||shown.header.epoch!=f.epoch||shown.header.room!=f.room;
        if((f.changed_rows&~AllRows)||(new_room&&f.changed_rows!=AllRows))return false;
        // Staging still contains the last committed rows. Unchanged rows stay in place.
        recipient=seat;staging.header=f;remaining_rows=f.changed_rows;count=seatMask=0;pending=true;return true;
    }
    bool tile(const TileRow &r,int sprites){
        if(!pending||r.number!=staging.header.number||r.row>=Rows)return false;
        uint64_t bit=uint64_t(1)<<r.row;
        if(!(remaining_rows&bit)||(remaining_rows&(bit-1)))return false;
        for(auto &cell:r.sprite)for(auto id:cell)if(id>=sprites)return false;
        staging.tiles[r.row]=r;remaining_rows^=bit;return true;
    }
    bool actors(const Actors &a,int sprites){
        if(!pending||remaining_rows||a.number!=staging.header.number||!a.count||
           a.count>Batch||count+a.count>staging.header.count)return false;
        for(int i=0;i<a.count;i++){
            const auto &v=a.values[i];
            if(!v.id||v.id>Capacity||!v.generation||(count&&v.id<=staging.actors[count-1].id)||
               v.room>=200||!v.kind||v.kind>4||v.facing>1)return false;
            if(v.kind==1){
                if(v.seat>3||(seatMask&(1u<<v.seat))||v.step>2)return false;
                seatMask|=1u<<v.seat;
                if(v.seat==staging.header.seat&&v.room!=staging.header.room)return false;
            }else if(v.kind==2){
                if(v.step>1||v.pose>3)return false;
            }else if(v.kind==3&&(!v.visual||v.visual>=sprites))return false;
            if((v.kind==1||v.kind==4)&&(v.upper>2||v.step>2))return false;
            staging.actors[count++]=v;
        }
        if(count==staging.header.count){
            if((staging.header.spectator&&(seatMask&(1u<<recipient)))||!(seatMask&(1u<<staging.header.seat)))return false;
            shown=staging;pending=false;
        }
        return true;
    }
};
inline bool valid_input(const Input &v){return v.epoch&&v.x!=-128&&v.y!=-128&&(v.buttons&~15)==0&&v.aim<=3600&&v.weapon_steps>=-5&&v.weapon_steps<=5;}
inline bool valid_menu_command(const MenuCommand &v){
    if(!v.epoch)return false;
    if(v.action==CarMenu)return !v.revision&&v.target<4&&!v.from&&!v.to&&!v.target_id;
    if(v.action==SwapGear)return v.revision&&v.target<12&&bool(v.target_id)==(v.target>=4)&&v.from<3&&v.to<3;
    return (v.action==OpenMenu||v.action==CloseMenu)&&!v.revision&&!v.target&&!v.target_id&&!v.from&&!v.to;
}
}
