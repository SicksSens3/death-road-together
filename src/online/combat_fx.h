#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace drfx {
enum Kind : uint8_t { Gun=1, Trail, Swoosh, Burst, Smoke, Impact, Gib, Debris };
constexpr uint8_t LayerMask=0x03, FlipBit=0x04, BlendBit=0x08, CropBit=0x10, ShadowBit=0x20, FlagMask=0x3f;
constexpr unsigned MaxRooms=4; // host room plus up to three distinct guest rooms
constexpr unsigned Cap=29;           // max sprites per packet: 10 + 29*22 = 648B (+36B hdr = 684B <= 704B)
constexpr unsigned MaxParts=3;       // up to 3 chunks per host frame
constexpr unsigned FrameCap=Cap*MaxParts; // 87 sprites per assembled frame
constexpr unsigned BufferCap=32;     // ~533 ms at 60 Hz for remote playout alignment
// Bridge short losses only. A stale flash must not hang around through an
// interpolation stall or reappear when the adaptive target moves backwards.
constexpr uint64_t MaxPlaybackAgeMs=34;
constexpr uint64_t MaxArrivalAgeMs=40;
// FX come from a completed native render. Unlike actor motion they are
// captured before the next send and sampled at or before the target.
// Reserve one 60 Hz frame for that work, without holding a transient
// through a long increase in the body buffer.
constexpr uint64_t playback_delay(uint64_t body_ms,uint64_t rtt_ms=0){
    // On a delayed link reclaim up to half a frame from cosmetic playback.
    // Taper the limit so RTT noise cannot switch it by a full frame.
    const uint64_t budget=rtt_ms<=100?17:rtt_ms>=172?8:17-(rtt_ms-100)/8;
    return body_ms<=17?0:body_ms-17>budget?budget:body_ms-17;
}
#pragma pack(push,1)
struct Sprite {
    uint16_t id=0;
    int16_t x=0,y=0; // quarter-pixels in the room
    int16_t angle=0,sx=0,sy=0; // tenths of a degree and signed Q8 scales
    uint8_t kind=0,flags=0; // flags: bits 0..1 layer, bit 2 flip, bit 3 blend, bit 4 cropped, bit 5 debris shadow
    uint8_t rgba[4]{};
    uint8_t cx=0,cy=0,cw=0,ch=0; // sub-rect inside atlas sprite when CropBit is set; 0 otherwise
    uint8_t layer() const { return flags&LayerMask; }
    uint8_t flip() const { return (flags&FlipBit)?1:0; }
    uint8_t blend() const { return (flags&BlendBit)?1:0; }
    bool cropped() const { return (flags&CropBit)!=0; }
    bool shadow() const { return (flags&ShadowBit)!=0; }
    void set_flags(uint8_t layer,uint8_t flip,uint8_t blend,bool crop=false,bool sh=false){
        flags=uint8_t((layer&LayerMask)|(flip?FlipBit:0)|(blend?BlendBit:0)|(crop?CropBit:0)|(sh?ShadowBit:0));
    }
};
struct Frame {
    uint32_t epoch=0;
    uint16_t seq=0;
    uint8_t room=0,part=0,parts=1,count=0;
    Sprite sprites[Cap]{};
};
#pragma pack(pop)
static_assert(sizeof(Sprite)==22);
constexpr size_t Header=offsetof(Frame,sprites);
static_assert(Header==10 && sizeof(Frame)==10+Cap*sizeof(Sprite));

// Native particle layers map in reverse order to the guest map pass loop (layer 1..3):
// map pass 1 (after floor layer 0) -> particle layer 3, pass 2 -> layer 2, pass 3 -> layer 1; post-loop -> layer 0.
inline unsigned map_pass_to_particle_layer(unsigned map_pass){
    return (map_pass>=1&&map_pass<=3)?(4u-map_pass):0u;
}
inline unsigned kind_priority(uint8_t kind){
    switch(kind){
    case Swoosh: case Gun: case Trail: case Burst: case Impact: return 0;
    case Smoke: return 1;
    case Gib: return 2;
    case Debris: return 3;
    default: return 4;
    }
}
inline bool valid(const Frame &f,size_t bytes,int sprites){
    if(!f.epoch||f.room>=200||!f.parts||f.parts>MaxParts||f.part>=f.parts||f.count>Cap||
       bytes!=Header+size_t(f.count)*sizeof(Sprite))return false;
    if(f.parts>1&&!f.count)return false;
    for(unsigned i=0;i<f.count;i++){
        const auto &s=f.sprites[i];
        if(!s.id||s.id>=sprites||s.kind<Gun||s.kind>Debris||(s.flags&~FlagMask)!=0||
           s.angle<-1800||s.angle>1800||!s.sx||!s.sy||s.sx<-8192||s.sx>8192||s.sy<-8192||s.sy>8192)return false;
        if(s.cropped()){
            if(!s.cw||!s.ch||unsigned(s.cx)+unsigned(s.cw)>255u||unsigned(s.cy)+unsigned(s.ch)>255u)return false;
        }else if(s.shadow()||s.cx||s.cy||s.cw||s.ch)return false;
    }
    return true;
}

// One assembled host frame on the guest, holding up to MaxParts chunks (FrameCap sprites).
struct Assembled {
    uint32_t epoch=0;
    uint16_t seq=0;
    uint8_t room=0,parts=0,part_mask=0;
    uint16_t count=0;
    uint64_t at_ms=0;
    uint8_t part_count[MaxParts]{};
    Sprite part_sprites[MaxParts][Cap]{};
    void recount(){
        uint16_t n=0;
        for(unsigned p=0;p<parts&&p<MaxParts;p++)if(part_mask&(1u<<p))n=uint16_t(n+part_count[p]);
        count=n;
    }
    template<class Fn> void for_each(Fn &&fn) const {
        for(unsigned p=0;p<parts&&p<MaxParts;p++){
            if(!(part_mask&(1u<<p)))continue;
            const unsigned c=part_count[p];
            for(unsigned i=0;i<c;i++)fn(part_sprites[p][i]);
        }
    }
};

// Bounded timestamped guest playout ring: aligns CombatFx with remote body interpolation delay,
// bridges short unreliable packet drops, assembles multi-chunk frames in place, and resets on room/epoch change.
struct Buffer {
    uint32_t epoch=0;
    uint8_t room=0;
    unsigned head=0,size=0;
    Assembled entries[BufferCap]{};

    void reset(){ epoch=0;room=0;head=0;size=0; }
    void push(const Frame &f,uint64_t now_ms){
        if(!f.epoch||f.room>=200||!f.parts||f.parts>MaxParts||f.part>=f.parts||f.count>Cap)return;
        if(epoch!=f.epoch||room!=f.room){
            reset();
            epoch=f.epoch;room=f.room;
        }
        // Merge chunk into an existing recent entry with the same seq (if present).
        for(unsigned i=0;i<size;i++){
            const unsigned idx=(head+BufferCap-1-i)%BufferCap;
            auto &e=entries[idx];
            if(e.seq==f.seq&&e.parts==f.parts){
                e.part_count[f.part]=f.count;
                if(f.count)memcpy(e.part_sprites[f.part],f.sprites,f.count*sizeof(Sprite));
                e.part_mask=uint8_t(e.part_mask|(1u<<f.part));
                e.recount();
                return;
            }
            if(i>=3)break; // only merge among the most recent few frames
        }
        if(size){
            const auto &newest=entries[(head+BufferCap-1)%BufferCap];
            const uint16_t ahead=uint16_t(f.seq-newest.seq);
            if(!ahead||ahead>=0x8000)return;
        }
        auto &dst=entries[head];
        dst={};
        dst.epoch=f.epoch;dst.seq=f.seq;dst.room=f.room;dst.parts=f.parts;
        dst.part_mask=uint8_t(1u<<f.part);
        dst.at_ms=now_ms;
        dst.part_count[f.part]=f.count;
        if(f.count)memcpy(dst.part_sprites[f.part],f.sprites,f.count*sizeof(Sprite));
        dst.recount();
        head=(head+1)%BufferCap;
        if(size<BufferCap)++size;
    }
    const Assembled *sample(uint32_t want_epoch,uint8_t want_room,uint64_t target_ms,uint64_t now_ms,
                            uint64_t max_playback_age_ms=MaxPlaybackAgeMs,
                            uint64_t max_arrival_age_ms=MaxArrivalAgeMs) const {
        if(!size||epoch!=want_epoch||room!=want_room)return nullptr;
        const unsigned newest_idx=(head+BufferCap-1)%BufferCap;
        if(now_ms>entries[newest_idx].at_ms&&now_ms-entries[newest_idx].at_ms>max_arrival_age_ms)return nullptr;
        const Assembled *chosen=nullptr;
        for(unsigned i=0;i<size;i++){
            const unsigned idx=(head+BufferCap-1-i)%BufferCap;
            const auto &e=entries[idx];
            if(e.at_ms<=target_ms){chosen=&e;break;}
        }
        if(!chosen||now_ms<chosen->at_ms||now_ms-chosen->at_ms>max_arrival_age_ms)return nullptr;
        if(target_ms>chosen->at_ms&&target_ms-chosen->at_ms>max_playback_age_ms)return nullptr;
        return chosen;
    }
};
// Host-only helpers for split-room and off-camera CombatFx capture (no wire change).
struct ViewerBox {
    uint8_t room=0;
    float x=0.f,y=0.f,half_w=0.f,half_h=0.f;
};
inline bool in_any_view(uint8_t room,float x,float y,bool cull,const ViewerBox *boxes,unsigned count){
    if(!boxes||!count||!isfinite(x)||!isfinite(y))return false;
    for(unsigned i=0;i<count;i++){
        const auto &b=boxes[i];
        if(b.room!=room)continue;
        if(!cull)return true;
        if(fabsf(x-b.x)<=b.half_w&&fabsf(y-b.y)<=b.half_h)return true;
    }
    return false;
}
struct RoomCapture {
    uint32_t epoch=0;
    uint8_t room=0;
    unsigned count=0;
    Sprite sprites[FrameCap]{};
};
struct RoomTable {
    RoomCapture rooms[MaxRooms]{};
    unsigned count=0;
    void reset(){ count=0; }
    RoomCapture *begin_room(uint32_t epoch,uint8_t room){
        if(!epoch||room>=200)return nullptr;
        for(unsigned i=0;i<count;i++){
            if(rooms[i].epoch==epoch&&rooms[i].room==room){rooms[i].count=0;return &rooms[i];}
        }
        if(count>=MaxRooms)return nullptr;
        auto &f=rooms[count++];
        f={};f.epoch=epoch;f.room=room;
        return &f;
    }
    const RoomCapture *find_room(uint32_t epoch,uint8_t room) const {
        if(!epoch||room>=200)return nullptr;
        for(unsigned i=0;i<count;i++){
            if(rooms[i].epoch==epoch&&rooms[i].room==room)return &rooms[i];
        }
        return nullptr;
    }
};
}
