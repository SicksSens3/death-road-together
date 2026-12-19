#pragma once
#include <algorithm>
#include <cstdint>
#include "road_hud.h"

namespace drnotebook {
// A guest uses the title renderer for travel. Receiving a road snapshot
// alone is insufficient because missions can keep that scenery resident.
inline bool road(bool guest,int screen,bool driving,bool blocked,unsigned theme=0){
    // The credits reuse travel screens with the finale-only scenery set.
    if(blocked||theme==4)return false;
    if(guest)return driving&&(screen==0x4d147c||screen==0x4d145c);
    return screen==0x4d1364||screen==0x4d1374;
}
struct Button {
    float x,y,u;
    Button(float w,float h,float native=0):u(std::min(w/366.f,h/205.f)){
        drroad::Dashboard dash(w,h,native);
        x=dash.right;y=dash.y;
        u=std::min(u,(h-y)/11.f);
    }
    bool hit(float px,float py)const{
        return px>=x-10*u&&px<x+10*u&&py>=y-11*u&&py<y+11*u;
    }
};
struct Sheet {int tab,page,member,offset;};
struct Motion {
    uint64_t start=0;
    int direction=0; // zero opens the cover, +/-1 turn a sheet
    Sheet from{};
    float progress(uint64_t now)const{
        if(!start)return 1;
        float t=std::min(1.f,float(now-start)/(direction?255.f:360.f));
        return t*t*(3-2*t);
    }
};
}
