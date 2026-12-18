#pragma once
#include <stdint.h>
namespace drjournal {
// Slots are clockwise from 12 o'clock. Here is the separate mouse ping.
// Only a chosen phrase can be transmitted. The two headings stay local.
enum SignalKind : uint8_t {
    Quiet,Greetings,Follow,Retreat,Ammo,Ready,Weapon,Help,Exit,Danger,Taunt,Here,
    FirstGreeting=16,FirstTaunt=128
};
inline constexpr const char *greetings[]={"HELLO!","GOOD TO SEE YOU!","HOW'S IT GOING?"};
inline constexpr const char *taunts[]={"HEY, STINKER!","COME GET ME!","TOO SLOW!"};
inline constexpr int greeting_count=sizeof(greetings)/sizeof(*greetings);
inline constexpr int taunt_count=sizeof(taunts)/sizeof(*taunts);
static_assert(greeting_count<=FirstTaunt-FirstGreeting&&taunt_count<=256-FirstTaunt,"Too many call variants");
inline int variants(int kind){return kind==Greetings?greeting_count:kind==Taunt?taunt_count:0;}
inline int choice(int kind,int index){
    if(index<0||index>=variants(kind))return Quiet;
    return (kind==Greetings?FirstGreeting:FirstTaunt)+index;
}
inline bool sendable(int id){
    return (id>=Follow&&id<=Danger)||id==Here||
        (id>=FirstGreeting&&id<FirstGreeting+greeting_count)||(id>=FirstTaunt&&id<FirstTaunt+taunt_count);
}
inline bool on_player(int id){return id<=Ready||id==Help||id>=FirstGreeting;}
inline const char *label(int id){
    static constexpr const char *calls[]={"","GREETINGS","FOLLOW ME","RETREAT","NEED AMMO","READY",
                                          "WEAPON","HELP","EXIT","DANGER","TAUNT","HERE"};
    if(id>=0&&id<=Here)return calls[id];
    if(!sendable(id))return "";
    return id>=FirstTaunt?taunts[id-FirstTaunt]:greetings[id-FirstGreeting];
}
}
