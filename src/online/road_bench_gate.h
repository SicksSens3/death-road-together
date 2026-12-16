#pragma once
#include <cstring>
#include <cstdint>

namespace road_bench {
inline bool enabled(const char *value){return value && std::strcmp(value,"1")==0;}
inline bool road_state(int value){return value==0x4d1364 || value==0x4d1374;}

// Isolated clients load sequentially. Start the admission budget when the
// launcher observes every Steam-ready marker. Only live Ready peers count.
struct Admission {
    enum State { Waiting, Ready, Failed };
    uint64_t opened, signalled=0;
    State state=Waiting;
    State poll(uint64_t now,bool all_booted,int wanted,int participants,bool title){
        if(state!=Waiting)return state;
        if(wanted<2||wanted>4||now<opened)return state=Failed;
        if(!signalled){
            if(now-opened>180000)return state=Failed;
            if(!all_booted)return Waiting;
            signalled=now;
        }
        if(now-signalled>35000)return state=Failed;
        if(now-opened>=16000&&title&&participants==wanted)state=Ready;
        return state;
    }
};

// The button driver owns an opted-in summary. Never let the road driver
// submit the same one-choice ballot while its text is still appearing.
inline bool summary_driver(const char *setting,int choices,const char *title){
    return setting && choices==1 && title && !std::strcmp(title,"MISSION SUMMARY");
}

enum class SplitExit { Off, Indoor, Sewer, Garage };
inline SplitExit split_exit(const char *value){
    if(enabled(value))return SplitExit::Indoor;
    if(value&&!std::strcmp(value,"sewer"))return SplitExit::Sewer;
    if(value&&!std::strcmp(value,"garage"))return SplitExit::Garage;
    return SplitExit::Off;
}
// Only the first question differs between the three native exit routes.
inline int exit_pick(SplitExit route,const char *title){
    if(route==SplitExit::Off||!title)return -1;
    if(!std::strcmp(title,"OH NO!"))return 1;
    if(route==SplitExit::Indoor)return !std::strcmp(title,"LEAVING")?1:-1;
    return !std::strcmp(title,"The Way Out")?(route==SplitExit::Sewer?0:1):-1;
}

enum class ExitCase { Default, Stay, Split, Spare };
inline ExitCase exit_case(const char *setting){
    if(setting&&!std::strcmp(setting,"stay"))return ExitCase::Stay;
    if(setting&&!std::strcmp(setting,"split"))return ExitCase::Split;
    if(setting&&!std::strcmp(setting,"spare"))return ExitCase::Spare;
    return ExitCase::Default;
}
inline int scripted_pick(ExitCase mode,SplitExit route,const char *title,bool host){
    if(!title||route==SplitExit::Off)return -1;
    if(!std::strcmp(title,"OH NO!")){
        if(mode==ExitCase::Stay)return 0;
        if(mode==ExitCase::Split)return host?1:0;
    }
    if(mode==ExitCase::Spare&&route==SplitExit::Garage&&!std::strcmp(title,"Let's Roll!"))return 0;
    return exit_pick(route,title);
}

// A guest-side walker follows positions it actually received. Retain
// the last approach through an exit while the leader is in another room.
struct Trail {
    struct Point {float x,y;};
    Point path[32]{};
    unsigned head=0,count=0;
    static float gap(Point a,Point b){
        const float dx=a.x-b.x,dy=a.y-b.y;
        return dx*dx+dy*dy;
    }
    void observe(Point p){
        if(count&&gap(path[(head+count-1)%32],p)<36)return;
        if(count==32){head=(head+1)%32;--count;}
        path[(head+count++)%32]=p;
    }
    bool target(Point at,Point &out){
        while(count>1&&gap(at,path[head])<=49){head=(head+1)%32;--count;}
        if(!count)return false;
        out=path[head];
        return count>1||gap(at,out)>144;
    }
};

// The fixture can protect a living pair in the first mission only.
// Never enqueue a script in a later dictionary or revive an absent seat.
inline bool guard_pair(uint32_t first,uint32_t current,bool deployed,int hp){
    return first&&current==first&&deployed&&hp>0&&hp<6;
}

struct Route {
    bool finished=false, picked=false, submitted=false;
    bool ready(bool shared_host,bool in_location,bool peer_ready,bool blocked){
        if(!shared_host){*this={};return false;}
        if(in_location)finished=true;
        return !finished && peer_ready && !blocked;
    }
    bool equipment(int screen,int parent)const{
        return picked && !submitted && screen==0x4d14fc && road_state(parent);
    }
};
}
