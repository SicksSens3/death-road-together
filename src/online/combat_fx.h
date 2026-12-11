#pragma once
#include <stddef.h>
#include <stdint.h>

namespace drfx {
enum Kind : uint8_t { Gun=1, Trail, Swoosh, Burst };
constexpr unsigned Cap=30;
#pragma pack(push,1)
struct Sprite {
    uint16_t id=0;
    int16_t x=0,y=0; // quarter-pixels in the room
    int16_t angle=0,sx=0,sy=0; // tenths of a degree and signed Q8 scales
    uint8_t kind=0,layer=0,flip=0,blend=0;
    uint8_t rgba[4]{};
};
struct Frame { uint32_t epoch=0; uint8_t room=0,count=0; Sprite sprites[Cap]{}; };
#pragma pack(pop)
constexpr size_t Header=offsetof(Frame,sprites);
inline bool valid(const Frame &f,size_t bytes,int sprites){
    if(!f.epoch||f.room>=200||f.count>Cap||bytes!=Header+f.count*sizeof(Sprite))return false;
    for(unsigned i=0;i<f.count;i++){
        const auto &s=f.sprites[i];
        if(!s.id||s.id>=sprites||s.kind<Gun||s.kind>Burst||s.layer>3||s.flip>1||s.blend>1||
           s.angle<-1800||s.angle>1800||!s.sx||!s.sy||s.sx<-8192||s.sx>8192||s.sy<-8192||s.sy>8192)return false;
    }
    return true;
}
}
