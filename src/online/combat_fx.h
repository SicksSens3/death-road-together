#pragma once
#include <math.h>
#include <algorithm>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace drfx {
enum Kind : uint8_t { Gun=1, Trail, Swoosh, Burst, Smoke, Impact, Gib, Debris };
constexpr uint8_t LayerMask=0x03, FlipBit=0x04, BlendBit=0x08, CropBit=0x10, ShadowBit=0x20, FlagMask=0x3f;
constexpr unsigned MaxRooms=4; // host room plus up to three distinct guest rooms
constexpr unsigned Cap=23; // 14 + 23 * 28 + 36 = 694 bytes
constexpr unsigned MaxParts=4;
constexpr unsigned FrameCap=Cap*MaxParts;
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
    // At high RTT even an 8 ms hold can cost the next render. Taper to
    // the newest complete sample, retaining room, age and sequence checks.
    const uint64_t budget=rtt_ms<=100?17:rtt_ms<172?17-(rtt_ms-100)/8:
                          rtt_ms>=268?0:8-(rtt_ms-172)/12;
    return body_ms<=17?0:body_ms-17>budget?budget:body_ms-17;
}
#pragma pack(push,1)
struct Sprite {
    uint32_t event=0; // host particle allocation and sprite ordinal
    uint16_t id=0;
    int16_t x=0,y=0; // quarter-pixels in the room
    int16_t angle=0,sx=0,sy=0; // tenths of a degree and signed Q8 scales
    uint8_t kind=0,flags=0; // flags: bits 0..1 layer, bit 2 flip, bit 3 blend, bit 4 cropped, bit 5 debris shadow
    uint8_t rgba[4]{};
    uint8_t cx=0,cy=0,cw=0,ch=0; // sub-rect inside atlas sprite when CropBit is set; 0 otherwise
    // Host velocity at the most recent visual sample, quarter pixels/tick.
    // Only freely moving particles use this. Flash, impact and sweep events
    // have a fixed native origin. Never advance their damage or lifetime.
    int8_t vx=0,vy=0;
    bool mobile()const{return kind==Smoke||kind==Gib||kind==Debris||kind==Trail;}
    void track(const Sprite &prior,unsigned ticks){
        vx=vy=0;
        if(!ticks||ticks>2||!mobile()||prior.kind!=kind||prior.event!=event||
           prior.id!=id||prior.flags!=flags)return;
        const int dx=int(x)-prior.x,dy=int(y)-prior.y;
        if(std::abs(dx)>32*int(ticks)||std::abs(dy)>32*int(ticks))return;
        vx=int8_t(dx/int(ticks));vy=int8_t(dy/int(ticks));
    }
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
    uint32_t tick=0;
    uint16_t seq=0;
    uint8_t room=0,part=0,parts=1,count=0;
    Sprite sprites[Cap]{};
};
#pragma pack(pop)
static_assert(sizeof(Sprite)==28);
constexpr size_t Header=offsetof(Frame,sprites);
static_assert(Header==14 && sizeof(Frame)==14+Cap*sizeof(Sprite));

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
        for(unsigned j=0;j<i;++j)if(f.sprites[j].event==s.event)return false;
        if(!s.event||!s.id||s.id>=sprites||s.kind<Gun||s.kind>Debris||(s.flags&~FlagMask)!=0||
           s.angle<-1800||s.angle>1800||!s.sx||!s.sy||s.sx<-8192||s.sx>8192||s.sy<-8192||s.sy>8192)return false;
        if((s.vx||s.vy)&&(!s.mobile()||s.vx < -32||s.vx>32||s.vy < -32||s.vy>32))return false;
        if(s.cropped()){
            if(!s.cw||!s.ch||unsigned(s.cx)+unsigned(s.cw)>255u||unsigned(s.cy)+unsigned(s.ch)>255u)return false;
        }else if(s.shadow()||s.cx||s.cy||s.cw||s.ch)return false;
    }
    return true;
}

// One assembled host frame on the guest, holding up to MaxParts chunks (FrameCap sprites).
struct Assembled {
    uint32_t epoch=0;
    uint32_t tick=0;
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

// Destination effects may arrive while the validated near prefix is on
// screen. A cached door alone never authorizes an effect, and an old
// packet from the last visit cannot satisfy the new scene tick.
inline bool in_prefix(const Frame &f,uint32_t ep,uint8_t room,uint32_t tick,bool ready){
    return ready&&ep&&f.epoch==ep&&f.room==room&&f.tick-tick<=12;
}

// Bounded timestamped guest playout ring: aligns CombatFx with remote body interpolation delay,
// bridges short unreliable packet drops, assembles multi-chunk frames in place, and resets on room/epoch change.
struct Buffer {
    uint32_t epoch=0;
    uint8_t room=0;
    unsigned head=0,size=0;
    Assembled entries[BufferCap]{};

    void reset(){ epoch=0;room=0;head=0;size=0; }
    bool push(const Frame &f,uint64_t now_ms){
        if(!f.epoch||f.room>=200||!f.parts||f.parts>MaxParts||f.part>=f.parts||f.count>Cap)return false;
        if(epoch!=f.epoch||room!=f.room){
            reset();
            epoch=f.epoch;room=f.room;
        }
        // Merge chunk into an existing recent entry with the same seq (if present).
        for(unsigned i=0;i<size;i++){
            const unsigned idx=(head+BufferCap-1-i)%BufferCap;
            auto &e=entries[idx];
            if(e.seq==f.seq&&e.parts==f.parts){
                if(f.tick!=e.tick||(e.part_mask&(1u<<f.part)))return false;
                // Each allocation + ordinal is a single event, even when
                // the renderer splits a capture across many packets.
                for(unsigned j=0;j<f.count;j++){
                    bool duplicate=false;
                    e.for_each([&](const Sprite &s){if(s.event&&s.event==f.sprites[j].event)duplicate=true;});
                    if(duplicate)return false;
                }
                e.part_count[f.part]=f.count;
                if(f.count)memcpy(e.part_sprites[f.part],f.sprites,f.count*sizeof(Sprite));
                e.part_mask=uint8_t(e.part_mask|(1u<<f.part));
                e.recount();
                return true;
            }
            if(i>=3)break; // only merge among the most recent few frames
        }
        if(size){
            const auto &newest=entries[(head+BufferCap-1)%BufferCap];
            const uint16_t ahead=uint16_t(f.seq-newest.seq);
            if(!ahead||ahead>=0x8000)return false;
        }
        auto &dst=entries[head];
        dst={};
        dst.epoch=f.epoch;dst.tick=f.tick;dst.seq=f.seq;dst.room=f.room;dst.parts=f.parts;
        dst.part_mask=uint8_t(1u<<f.part);
        dst.at_ms=now_ms;
        dst.part_count[f.part]=f.count;
        if(f.count)memcpy(dst.part_sprites[f.part],f.sprites,f.count*sizeof(Sprite));
        dst.recount();
        head=(head+1)%BufferCap;
        if(size<BufferCap)++size;
        return true;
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
    // The newest frame may have lost a part. A received non-empty part
    // rules out a clear for that sequence. Recover only from a complete
    // consecutive predecessor, never from the partial update itself.
    const Assembled *skipped_before(const Assembled &next,uint16_t last_seq,uint64_t now)const{
        if(size<2||next.epoch!=epoch||next.room!=room||!next.count||next.seq==last_seq||
           !next.part_mask||uint16_t(next.seq-last_seq)>=0x8000)return nullptr;
        for(unsigned i=1;i<size&&i<5;++i){
            const auto &later=entries[(head+BufferCap-i)%BufferCap];
            if(&later!=&next)continue;
            const auto &f=entries[(head+BufferCap-1-i)%BufferCap];
            if(f.epoch!=epoch||f.room!=room||!f.count||f.part_mask!=(1u<<f.parts)-1||
               !uint16_t(f.seq-last_seq)||uint16_t(f.seq-last_seq)>=0x8000||
               uint16_t(next.seq-f.seq)!=1||next.tick-f.tick>2||
               now<f.at_ms||now-f.at_ms>MaxPlaybackAgeMs)return nullptr;
            return &f;
        }
        return nullptr;
    }
    // A burst of three complete consecutive packets can hide two separate
    // first appearances. Require the same two-tick budget across the whole
    // burst. A gap could stand for a lost clear, so never reach across one.
    const Assembled *skipped_pair(const Assembled &next,const Assembled &middle,uint16_t last_seq,uint64_t now)const{
        if(next.part_mask!=(1u<<next.parts)-1||uint16_t(next.seq-middle.seq)!=1)return nullptr;
        const auto *first=skipped_before(middle,last_seq,now);
        if(!first||uint16_t(middle.seq-first->seq)!=1||next.tick-first->tick>2)return nullptr;
        return first;
    }
    // The first draw in a fresh destination has no prior emitter sequence.
    // Only recover from the same delivery burst in its scoped buffer. Never
    // carry an older visit across a reset, gap, clear or a delayed first draw.
    const Assembled *first_burst(const Assembled &next,uint64_t now,bool earlier=false)const{
        if(now<next.at_ms||now-next.at_ms>17)return nullptr;
        const uint16_t lower=uint16_t(next.seq-3);
        const auto *f=skipped_before(next,lower,now);
        if(earlier&&f)f=skipped_pair(next,*f,lower,now);
        if(!f||next.at_ms<f->at_ms||next.at_ms-f->at_ms>2)return nullptr;
        return f;
    }
    // Individual effects in a validated part have complete identities.
    // During a receive burst allow just the predecessor's observed events,
    // once. Missing parts never serve as a clear or as motion samples.
    const Assembled *partial_events(const Assembled &next,uint16_t last,uint64_t now)const{
        if(!next.count||!next.part_mask||next.epoch!=epoch||next.room!=room)return nullptr;
        for(unsigned i=1;i<size&&i<=2;i++){
            if(&entries[(head+BufferCap-i)%BufferCap]!=&next)continue;
            const auto &f=entries[(head+BufferCap-1-i)%BufferCap];
            if(f.epoch!=epoch||f.room!=room||!f.count||f.part_mask==(1u<<f.parts)-1||
               !uint16_t(f.seq-last)||uint16_t(f.seq-last)>=0x8000||uint16_t(next.seq-f.seq)!=1||
               next.tick-f.tick>2||next.at_ms<f.at_ms||next.at_ms-f.at_ms>2||
               now<f.at_ms||now-f.at_ms>17)return nullptr;
            return &f;
        }
        return nullptr;
    }
    // Play a burst in order when picking its newest part would strand
    // an earlier short effect. Never mix more than two ticks in one draw.
    // Only the newest three consecutive, nonempty, same-room updates
    // from one fresh arrival batch qualify. Never defer a clear.
    const Assembled *burst_start(const Assembled *next,uint16_t last,uint64_t now)const{
        if(!next||size<2||!next->count||!next->part_mask||
           next!=&entries[(head+BufferCap-1)%BufferCap])return next;
        const auto &f=entries[(head+BufferCap-2)%BufferCap];
        if(!f.count||!f.part_mask||f.epoch!=next->epoch||f.room!=next->room||
           uint16_t(next->seq-f.seq)!=1||!uint16_t(f.seq-last)||uint16_t(f.seq-last)>=0x8000||
           next->at_ms<f.at_ms||next->at_ms-f.at_ms>2||now<f.at_ms||now-f.at_ms>17)return next;
        auto brief=[](const Assembled &a){
            bool result=false;
            a.for_each([&](const Sprite &s){
                if(s.kind==Gun||s.kind==Swoosh||s.kind==Impact||s.kind==Burst)result=true;
            });
            return result;
        };
        const bool partial=next->part_mask!=(1u<<next->parts)-1;
        if(next->tick-f.tick<=2&&size>=3){
            const auto *first=skipped_before(f,last,now);
            if(!first)first=partial_events(f,last,now);
            if(first&&first->at_ms<=f.at_ms&&next->at_ms-first->at_ms<=2&&
               now-first->at_ms<=17&&brief(*first)){
                // Existing rescue can already collect a complete, compact triple.
                if(!partial&&skipped_before(*next,last,now)==&f&&skipped_pair(*next,f,last,now)==first)
                    return next;
                return &f;
            }
        }
        return partial&&next->tick-f.tick==3&&f.part_mask==(1u<<f.parts)-1&&brief(f)?&f:next;
    }
    // After a delivery gap, a fresh burst can be the only usable frame.
    // On delayed links avoid waiting an extra render to refill an empty
    // timeline. Preserve ordinary interpolation whenever a sample exists.
    const Assembled *for_draw(uint32_t ep,uint8_t rm,uint64_t &target,uint64_t now,uint32_t rtt)const{
        const auto *f=sample(ep,rm,target,now);
        if(f||rtt<172||target>=now)return f;
        const auto *fresh=sample(ep,rm,now,now);
        if(!fresh||fresh->at_ms<=target||!fresh->count)return nullptr;
        target=fresh->at_ms;
        return fresh;
    }
};
// Host-only helpers for split-room and off-camera CombatFx capture (no wire change).
// A short-lived effect instance is identified by allocation serial and sprite
// ordinal. A correction never creates a second copy of that effect. Hosts send
// initial poses and refresh stationary effects at half rate. The guest advances
// moving particles between samples and retires missing events after two ticks.
struct Emitters {
    struct Entry {
        Sprite source{};
        uint32_t tick=0;
        uint16_t seq=0;
        uint64_t at=0;
        float vx=0,vy=0;
        bool once=false;
    };
    Entry live[FrameCap*2]{};
    unsigned count=0;
    uint32_t epoch=0;
    uint16_t seq=0;
    uint8_t room=0,mask=0;
    bool started=false;
    // Retire recent transient identities independently of position updates.
    // An expired emitter must not reappear through the missed-frame path.
    static constexpr unsigned RecentCap=FrameCap*4;
    uint32_t recent[RecentCap]{};
    unsigned cursor=0,filled=0;
    static bool transient(const Sprite &s){
        return s.kind==Gun||s.kind==Swoosh||s.kind==Impact||s.kind==Burst;
    }
    // A steady fragment is refreshed every second simulation tick. Hold
    // its host opacity through a normal gap, with one tick of jitter.
    static bool fragment(const Sprite &s){return s.kind==Gib||s.kind==Debris;}
    static constexpr uint64_t FragmentAgeMs=68;
    void remember(const Sprite &s){
        if(!s.event||(!transient(s)&&!s.mobile()))return;
        recent[cursor]=s.event;
        cursor=(cursor+1)%RecentCap;
        if(filled<RecentCap)++filled;
    }
    bool familiar(const Sprite &s)const{
        return std::find(recent,recent+filled,s.event)!=recent+filled;
    }
    void reset(){count=0;started=false;mask=0;cursor=filled=0;}
    void consume(const Assembled &f){
        if(!started||epoch!=f.epoch||room!=f.room){
            reset();epoch=f.epoch;room=f.room;seq=f.seq;started=true;
        }
        if(f.seq!=seq){
            if(uint16_t(f.seq-seq)>=0x8000)return;
            seq=f.seq;mask=0;
        }
        if(mask==f.part_mask)return;
        if(!f.count){count=0;mask=f.part_mask;return;}
        for(unsigned p=0;p<f.parts;++p){
            if(!(f.part_mask&(1u<<p))||(mask&(1u<<p)))continue;
            for(unsigned i=0;i<f.part_count[p];++i){
                const auto &s=f.part_sprites[p][i];
                unsigned j=0;
                while(j<count&&live[j].source.event!=s.event)++j;
                if(j==count){
                    if(count>=FrameCap*2)continue;
                    remember(s);
                    live[count++]={};
                }
                auto &e=live[j];
                if(e.source.event&&e.seq==f.seq)continue;
                const uint32_t dt=f.tick-e.tick;
                if(e.source.event&&dt>=0x80000000u)continue;
                const bool mobile=s.kind==Smoke||s.kind==Gib||s.kind==Debris||s.kind==Trail;
                const bool track=mobile&&e.source.id==s.id&&e.source.kind==s.kind&&dt&&dt<=4;
                const int dx=int(s.x)-e.source.x,dy=int(s.y)-e.source.y;
                // A lost allocation frame must not leave a moving event stuck
                // in place. The host's short velocity sample survives packet loss.
                const bool seeded=mobile&&(s.vx||s.vy);
                e.vx=seeded?float(s.vx):track&&dx>=-64&&dx<=64?float(dx)/dt:0.f;
                e.vy=seeded?float(s.vy):track&&dy>=-64&&dy<=64?float(dy)/dt:0.f;
                e.source=s;e.tick=f.tick;e.seq=f.seq;e.at=f.at_ms;
            }
        }
        mask=f.part_mask;
    }
    void advance(uint32_t ep,uint8_t rm,const Assembled *frame,uint64_t target,uint64_t now,uint32_t rtt=0){
        if(started&&(ep!=epoch||rm!=room))reset();
        // At high RTT spend less time repeating already displayed sprites.
        // A newly observed frame remains eligible for its first draw.
        const uint64_t limit=MaxArrivalAgeMs-std::min<unsigned>(12,rtt>80?(rtt-80)/6:0);
        unsigned n=0;
        for(unsigned i=0;i<count;++i){
            const auto &e=live[i];
            const bool piece=fragment(e.source);
            if(e.once||now<e.at||now-e.at>(piece?FragmentAgeMs+16:limit)||
               target>e.at+(piece?FragmentAgeMs:MaxPlaybackAgeMs))continue;
            if(n!=i)live[n]=e;
            ++n;
        }
        count=n;
        if(frame&&frame->epoch==ep&&frame->room==rm)consume(*frame);
    }
    // Newer corrections win. Keep only a unique short transient from
    // the skipped update for this render. Never carry it into the next frame.
    unsigned rescue(const Assembled &f,uint64_t target){
        if(!started||f.epoch!=epoch||f.room!=room||!uint16_t(seq-f.seq)||
           uint16_t(seq-f.seq)>=0x8000||target<f.at_ms||target-f.at_ms>MaxPlaybackAgeMs)return 0;
        unsigned added=0;
        f.for_each([&](const Sprite &s){
            if(!s.event||count>=FrameCap*2||
               !transient(s)||familiar(s))return;
            for(unsigned j=0;j<count;j++)if(live[j].source.event==s.event)return;
            remember(s);
            live[count++]={s,f.tick,f.seq,f.at_ms,0.f,0.f,true};++added;
        });
        return added;
    }
    // A skipped update may be the only receipt of a moving particle. Keep
    // the newest pose only, after ordinary playback and short effects have
    // taken priority. A split packet can finish after its first draw.
    unsigned recover_motion(const Buffer &q,const Assembled &selected,uint16_t previous,
                           uint8_t previous_mask,uint64_t target,uint64_t now){
        const uint16_t advance=uint16_t(selected.seq-previous);
        if(!started||!advance||advance>=0x8000||seq!=selected.seq||
           epoch!=selected.epoch||room!=selected.room||q.epoch!=epoch||q.room!=room)return 0;
        unsigned index=0;
        for(;index<q.size;++index){
            if(&q.entries[(q.head+BufferCap-1-index)%BufferCap]==&selected)break;
        }
        unsigned added=0;
        for(unsigned gap=1;gap<=2&&gap<=advance&&index+gap<q.size;++gap){
            const auto &old=q.entries[(q.head+BufferCap-1-index-gap)%BufferCap];
            const unsigned distance=uint16_t(selected.seq-old.seq);
            if(old.epoch!=epoch||old.room!=room||!old.count||distance>advance||
               selected.tick-old.tick>2||old.at_ms>target||old.at_ms>now||now-old.at_ms>MaxPlaybackAgeMs)break;
            // At zero playout delay an entire puff can arrive in the
            // same batch as its end. The clear already removed all live
            // poses. Allow only a never-presented final sample for this
            // render. No older entry or later render can use that batch.
            if(!selected.count&&(gap!=1||distance!=1||advance<=1||
               selected.tick-old.tick!=1||target!=now||now-old.at_ms>2||
               selected.at_ms>now||old.part_mask!=(1u<<old.parts)-1))break;
            // A missing packet might have cleared the room. Bridge one
            // hole only for two complete snapshots in the same delivery
            // burst with a common live allocation on both sides.
            if(distance!=gap){
                if(gap!=1||distance!=2||selected.tick-old.tick!=2||
                   selected.at_ms<old.at_ms||selected.at_ms-old.at_ms>2||
                   old.part_mask!=(1u<<old.parts)-1||selected.part_mask!=(1u<<selected.parts)-1)break;
                bool continuous=false;
                old.for_each([&](const Sprite &a){
                    if(!continuous&&a.event)selected.for_each([&](const Sprite &b){
                        if(a.event==b.event&&a.kind==b.kind)continuous=true;
                    });
                });
                if(!continuous)break;
            }
            // Never rewind an existing emitter or revisit consumed parts.
            const unsigned parts=old.part_mask&~unsigned(distance==advance?previous_mask:0);
            for(unsigned p=0;p<old.parts;++p)if(parts&(1u<<p)){
                for(unsigned i=0;i<old.part_count[p];++i){
                    const auto &s=old.part_sprites[p][i];
                    // Submit the host's exact blend and opacity, including the
                    // start of a fade. Never manufacture a minimum opacity.
                    if(!s.mobile()||!s.event||familiar(s))continue;
                    if(count>=FrameCap*2)return added;
                    unsigned j=0;
                    while(j<count&&live[j].source.event!=s.event)++j;
                    if(j!=count)continue;
                    remember(s);
                    live[count++]={s,old.tick,old.seq,old.at_ms,float(s.vx),float(s.vy),true};
                    ++added;
                }
            }
        }
        return added;
    }
    // A complete frame may have arrived during this render interval. Admit
    // only a new transient whose host tick is covered by the current view.
    // Don't consume the sequence here. The normal path still owns every
    // persistent sprite, clear, velocity update and subsequent frame.
    unsigned present_new(const Assembled &f,uint32_t ep,uint8_t rm,uint32_t shown_tick,
                         uint64_t target,uint64_t now){
        if(!f.count||!f.parts||f.parts>MaxParts||f.part_mask!=(1u<<f.parts)-1||
           f.epoch!=ep||f.room!=rm||!shown_tick||shown_tick-f.tick>2||
           f.at_ms<=target||f.at_ms>now||now-f.at_ms>17)return 0;
        if(!started||epoch!=ep||room!=rm||!uint16_t(f.seq-seq)||uint16_t(f.seq-seq)>=0x8000)return 0;
        unsigned added=0;
        f.for_each([&](const Sprite &s){
            if(!s.event||count>=FrameCap*2||
               !transient(s)||familiar(s))return;
            for(unsigned j=0;j<count;j++)if(live[j].source.event==s.event)return;
            remember(s);
            live[count++]={s,f.tick,f.seq,target,0.f,0.f};++added;
        });
        return added;
    }
    // A clear can share a receive burst with a short event. Emit distinct
    // events while the burst is queued, before its clear is selected. No
    // pointer survives a render and a selected clear can never be crossed.
    unsigned present_pending(const Buffer &buffer,uint32_t ep,uint8_t rm,uint32_t shown,
                             uint64_t target,uint64_t now){
        if(!started||ep!=epoch||rm!=room||buffer.epoch!=ep||buffer.room!=rm||
           !shown||target>=now)return 0;
        unsigned n=0;
        for(unsigned i=0;i<buffer.size&&i<4;++i){
            const auto &f=buffer.entries[(buffer.head+BufferCap-1-i)%BufferCap];
            if(f.at_ms<=target||f.at_ms>now||now-f.at_ms>17||
               f.seq==seq||uint16_t(f.seq-seq)>=0x8000)break;
            // Only reach back into the same received burst. Do not
            // reintroduce a particle that ended on a previous render.
            if(i&&now-f.at_ms>2)break;
            n+=present_new(f,ep,rm,shown,target,now);
        }
        return n;
    }
    template<class Fn> void render(uint64_t target,unsigned layer,Fn fn)const{
        for(unsigned i=0;i<count;++i){
            const auto &e=live[i];
            if(e.source.layer()!=layer||target<e.at)continue;
            const auto age=target-e.at;
            const uint64_t life=fragment(e.source)?FragmentAgeMs:MaxPlaybackAgeMs;
            if(age>life)continue;
            Sprite drawn=e.source;
            const float dt=float(std::min(age,MaxPlaybackAgeMs))*.06f;
            auto step=[&](int v,float speed){
                const int next=v+int(speed*dt);
                return int16_t(next<-32768?-32768:next>32767?32767:next);
            };
            drawn.x=step(drawn.x,e.vx);drawn.y=step(drawn.y,e.vy);
            if(age>life-16)drawn.rgba[3]=uint8_t(unsigned(drawn.rgba[3])*(life+1-age)/17);
            fn(drawn,e.source,e.seq);
        }
    }
};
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
    uint32_t tick=0;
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
