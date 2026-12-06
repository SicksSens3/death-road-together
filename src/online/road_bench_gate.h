#pragma once
#include <cstring>

namespace road_bench {
inline bool enabled(const char *value){return value && std::strcmp(value,"1")==0;}
inline bool road_state(int value){return value==0x4d1364 || value==0x4d1374;}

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
