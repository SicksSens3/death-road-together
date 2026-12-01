#pragma once
#include <stdint.h>
#include <string.h>
namespace drnet {
// Only plain text and appearance choices cross the network. Each engine builds
// its own survivor and resolves perk names and sprites against its local pack.
struct Character {
    char name[40], perk[40], trait[40];
    uint8_t female, large;
    uint8_t parts[7], special, specialHead, specialBody, headLarge;
    uint8_t tint[12], skin, hair, body;
    uint8_t rare, hasEvent, slots, health;
    int8_t stats[13], bonus[13];
    uint8_t gear[8], stacks[6], bound[3], flags[16];
};
static_assert(sizeof(Character)==211, "Fixed character wire layout");
inline bool text_field(const char (&s)[40]) {
    bool ended=false;
    for(unsigned char c:s) {
        if(c==0)ended=true;
        else if(ended||c<32||c>126||c==34||c==92||c==36)return false;
    }
    return ended;
}
inline bool valid_character(const Character &c){
    if(!text_field(c.name)||!text_field(c.perk)||!text_field(c.trait)||c.female>1||c.large>1||c.headLarge>1)return false;
    if(!c.name[0]){Character empty{};return !memcmp(&c,&empty,sizeof(c));}
    if(c.rare>1||c.hasEvent>1||c.slots>3||c.health>64)return false;
    for(auto v:c.bound)if(v>1)return false;
    for(auto v:c.stats)if(v< -32||v>63)return false;
    for(auto v:c.bonus)if(v< -32||v>63)return false;
    return true;
}
struct Seat {uint64_t id;Character character;};
constexpr size_t SeatBytes=9+sizeof(Character);
inline void write_seat(uint8_t *out,unsigned i,const Seat &seat){
    out[0]=uint8_t(i);memcpy(out+1,&seat.id,8);memcpy(out+9,&seat.character,sizeof(Character));
}
inline bool read_seat(const uint8_t *in,Seat &seat){
    if(in[0]>=4)return false;
    memcpy(&seat.id,in+1,8);memcpy(&seat.character,in+9,sizeof(Character));
    // a seat with a character has a player, or is a bot (a buddy seat, 1-3, with no player)
    return valid_character(seat.character)&&(seat.id||!seat.character.name[0]||in[0]>=1);
}
}

