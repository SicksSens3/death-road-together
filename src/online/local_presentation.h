#pragma once
#include <stdint.h>
#include <string.h>
#include <initializer_list>

namespace drlocal {
// Track deliberate navigation independently of the engine's cached default
// button. SDL keycodes here are physical scancodes, not text characters.
struct MenuFocus {
    enum Device {Mouse,Keys,Pad};
    Device device=Mouse;
    int screen=0;
    bool inside=true;
    void input(uint32_t type,uint32_t scan,int detail,int value,int current,bool menu){
        if(type==0x200){
            if(detail==11||detail==13||detail==7)inside=false;
            if(detail==10)inside=true;
            if(detail==13&&device==Keys)device=Mouse;
        }else if(type==0x400||type==0x401||type==0x403){
            device=Mouse;inside=true;
        }else if(type==0x300&&menu&&((scan>=79&&scan<=82)||scan==4||scan==7||scan==22||scan==26||scan==43)){
            device=Keys;screen=current;
        }else if(type==0x651||type==0x603||(type==0x602&&value)||
                 ((type==0x650||type==0x600)&&detail<2&&(value>16000||value< -16000))){
            device=Pad;
        }else if(type==0x654||type==0x606){
            if(device==Pad)device=Mouse;
        }
    }
    bool navigating(int current){
        if(device==Keys&&screen!=current)device=Mouse;
        return device!=Mouse;
    }
    bool show(int player,bool navigation,bool valid,bool hover)const{
        return navigation?valid:player==0&&inside&&hover;
    }
};
// A vote or game-over screen draws its own title. Spectator decoration is for the field.
// Stay below the connection strip even with the small text preference.
inline float spectator_row(float native,float ui,bool ping){
    return ping&&16.f*ui<28.f*native?28.f*native:16.f*ui;
}
// The native camera stays in the mission for about 60 ticks between the
// final death and the start of its fade. Allow two extra render intervals
// for a capped host. Never extend a view by observing a corpse again.
struct FinalCamera {
    uint32_t tick=0,generation=0;
    int character=0;
    bool bridge(uint32_t now,uint32_t life,int current,bool dead,bool no_survivors)const{
        return dead&&no_survivors&&character>0&&character<=255&&current==character&&
               generation==life&&now-tick<=64;
    }
};
inline bool spectator_header(bool terminal,bool ballot,bool native_dialog){
    return !terminal && !ballot && !native_dialog;
}
inline bool departure_title(const char *title){
    return title && (!strcmp(title,"LEAVING") || !strcmp(title,"EXITING ZOMBO TOWN"));
}
// The console lays out its bitmap glyphs, cursor and rows at the native scale.
template<class ReadTyping> inline int cursor_typing(bool console,ReadTyping native){
    return console?1:native();
}
class ScopedDrawFlag {
    bool &drawing_flag;
    const bool prior;
public:
    explicit ScopedDrawFlag(bool &active):drawing_flag(active),prior(active){drawing_flag=true;}
    ScopedDrawFlag(const ScopedDrawFlag&)=delete;
    ~ScopedDrawFlag(){drawing_flag=prior;}
};
inline const char *cheat_feedback(bool accepted,bool guest,bool unlocked){
    if(!accepted)return guest?"Only the host controls team cheats.\n":"Cheats are unavailable.\n";
    return unlocked?"Cheats enabled.\n":"Cheats disabled.\n";
}
constexpr int ConsoleOption=57, PingOption=58;
constexpr int GoodPingMs=100, PingRecoveryMarginMs=10;
enum class PingColor { Unknown, Good, High };
inline PingColor classify_ping(int ms,PingColor previous){
    if(ms<=0)return PingColor::Unknown;
    const int limit=previous==PingColor::High?GoodPingMs-PingRecoveryMarginMs:GoodPingMs;
    return ms<=limit?PingColor::Good:PingColor::High;
}
inline bool guest_console_allows(int op,bool guest,bool console){
    return !guest || !console || op==ConsoleOption || op==PingOption;
}
inline bool personal_menu_choice(const char *text){
    return text && (!strcmp(text,"Console (local): ON") || !strcmp(text,"Console (local): OFF") ||
                    !strcmp(text,"Ping Indicator (local): ON") || !strcmp(text,"Ping Indicator (local): OFF"));
}
inline bool filtered_console_line(const char *line,size_t size){
    char text[514]{};
    size_t n=0;
    while(n<size && n<sizeof(text)-1 && line[n]){
        char c=line[n];text[n]=(c>='A' && c<='Z')?char(c-'A'+'a'):c;++n;
    }
    for(const char *word:{"steam","relay","datacenter","data center","persona","username","connection desc","lobby id","pop id","pop_id"})
        if(strstr(text,word))return true;
    unsigned digits=0,octets=0;
    for(size_t i=0;i<n;++i){
        char c=text[i];
        if(c=='\\' || (c=='/' && i+1<n && text[i+1]!=' '))return true;
        if(c>='0' && c<='9'){
            if(++digits>=15 || (octets==3 && digits==1))return true;
        }else{
            octets=(c=='.' && digits>=1 && digits<=3)?octets+1:0;
            digits=0;
        }
    }
    return false;
}
// Reserve a top-row slot for each connected seat and leave the pause button clear.
inline int ping_right_units(int seats,int index){return 44+58*(seats-index);}
enum class CheatCommand { Other, Enable, Disable };
inline CheatCommand cheat_command(const char *line){
    if(line && !strcmp(line,"cheats enabled"))return CheatCommand::Enable;
    if(line && !strcmp(line,"cheats disabled"))return CheatCommand::Disable;
    return CheatCommand::Other;
}
struct CheatSession {
    bool unlocked=false;
    bool effective(bool guest)const{return unlocked && !guest;}
    bool change(CheatCommand command,bool console,bool guest,bool installed){
        if(command==CheatCommand::Other || !console || guest || !installed)return false;
        unlocked=command==CheatCommand::Enable;
        return true;
    }
};
struct ConsoleGate {
    bool enabled=false,release=false;
    bool toggle_key(uint32_t event,unsigned scan,bool repeat)const{
        return enabled && scan==53 && event==0x300 && !repeat;
    }
    bool neutral(bool capturing,bool active_input){
        if(capturing)release=true;
        const bool suppressed=capturing || release;
        if(!capturing && !active_input)release=false;
        return suppressed;
    }
};
}
