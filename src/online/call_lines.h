#pragma once
#include <stdint.h>
namespace drjournal {
// Slots are clockwise from 12 o'clock. Here is the separate mouse ping.
// Guests request a wheel slot. Only the host can publish a specific line.
enum SignalKind : uint8_t {
    Quiet,Greetings,Follow,Retreat,Ammo,Ready,Weapon,Help,Exit,Danger,Taunt,Here,AmmoPin,FoodPin,
    FirstGreeting=16,FirstTaunt=128
};
inline constexpr const char *greetings[]={
    "HELLO!","GOOD TO SEE YOU!","HOW'S IT GOING?","HEY, BUDDY!","HOWDY!","STILL KICKING?",
    "YOU MADE IT!","OH HEY, A HUMAN!","THERE YOU ARE!","NICE TO SEE A PULSE!",
    "ROOM FOR ONE MORE?","HEY FROM THE ROAD!","LOOK WHO IT IS!","HEY, NEIGHBOR!"
};
inline constexpr const char *taunts[]={
    "HEY, STINKER!","COME GET ME!","TOO SLOW!","EAT DUST!","NICE TRY!","BRING IT ON!",
    "BITE MY DUST!","YOUR SHOE'S UNTIED!","GO EAT A SALAD!","NICE STUMBLE!",
    "NEED A NAP?","CATCH UP, SLOWPOKE!","SMELL YA LATER!","TRY THE NEXT TOWN!"
};
inline constexpr int greeting_count=sizeof(greetings)/sizeof(*greetings);
inline constexpr int taunt_count=sizeof(taunts)/sizeof(*taunts);
constexpr int repeat_window=3;
static_assert(greeting_count>repeat_window&&taunt_count>repeat_window,"Need more lines than the repeat window");
static_assert(greeting_count<=FirstTaunt-FirstGreeting&&taunt_count<=256-FirstTaunt,"Too many call variants");
inline int variants(int kind){return kind==Greetings?greeting_count:kind==Taunt?taunt_count:0;}
inline int choice(int kind,int index){
    if(index<0||index>=variants(kind))return Quiet;
    return (kind==Greetings?FirstGreeting:FirstTaunt)+index;
}
inline bool requestable(int id){return id>=Greetings&&id<=Here;}
inline bool displayable(int id){
    return (id>=Follow&&id<=Danger)||(id>=Here&&id<=FoodPin)||
        (id>=FirstGreeting&&id<FirstGreeting+greeting_count)||(id>=FirstTaunt&&id<FirstTaunt+taunt_count);
}
inline bool on_player(int id){return id<=Ready||id==Help||id==Taunt||id>=FirstGreeting;}

// Two independent histories per speaker. Pick directly from the remaining
// choices so a run of identical random draws can never repeat a recent line.
struct RecentCalls {
    uint8_t history[2][repeat_window]{};
    uint8_t resolve(uint8_t kind,uint32_t roll){
        if(!requestable(kind))return Quiet;
        if(!variants(kind))return kind;
        auto &recent=history[kind==Taunt];
        uint8_t available[128];
        int count=0;
        for(int i=0;i<variants(kind);i++){
            auto id=uint8_t(choice(kind,i));
            bool used=false;
            for(auto prior:recent)if(id==prior)used=true;
            if(!used)available[count++]=id;
        }
        for(int i=repeat_window-1;i>0;i--)recent[i]=recent[i-1];
        recent[0]=available[(uint64_t(roll)*count)>>32];
        return recent[0];
    }
};
inline const char *label(int id){
    static constexpr const char *calls[]={"","GREETINGS","FOLLOW ME","RETREAT","NEED AMMO","READY",
                                          "WEAPON","HELP","EXIT","DANGER","TAUNT","HERE","AMMO","FOOD"};
    if(id>=0&&id<=FoodPin)return calls[id];
    if(!displayable(id))return "";
    return id>=FirstTaunt?taunts[id-FirstTaunt]:greetings[id-FirstGreeting];
}
}
