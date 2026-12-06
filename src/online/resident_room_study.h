#pragma once
#include <algorithm>
#include <cstdint>

// Local observation of already allocated terrain. No native creation, selection or update calls.
namespace drstudy {
inline bool resolved_link(int source,int type,int dest,int x,int y){
    return source>=0 && source<200 && dest>=0 && dest<200 && dest!=source &&
           (type==15 || type==16) && (x||y) && x>=0 && x<512 && y>=0 && y<512;
}
inline bool inside(int w,int h,int x,int y){
    return w>0 && w<=512 && h>0 && h<=512 && x>=0 && x<w && y>=0 && y<h;
}
struct ResidentTiles {
    const uint8_t *base=nullptr;
    int w=0,h=0;
    const uint8_t *at(int x,int y)const{
        if(!base || !inside(w,h,x,y))return nullptr;
        return base+0x110u*(unsigned(y)*unsigned(w)+unsigned(x));
    }
};
#ifdef DRTC_RESIDENT_TILE_UNIT_TEST
struct Sample {unsigned cells=0;uint32_t hash=2166136261u;};
template<typename Lookup>
Sample sample(int w,int h,int x,int y,Lookup tile){
    if(!inside(w,h,x,y))return {};
    Sample s;
    for(int row=std::max(0,y-3);row<=std::min(h-1,y+3);++row){
        for(int col=std::max(0,x-3);col<=std::min(w-1,x+3);++col){
            const auto *t=tile(col,row);
            if(!t)return {};
            ++s.cells;
            s.hash=(s.hash^t[0])*16777619u;
            for(int layer=0;layer<5;++layer){
                for(int off=2;off<=4;++off)s.hash=(s.hash^t[10*layer+off])*16777619u;
            }
        }
    }
    return s;
}
#endif
}
