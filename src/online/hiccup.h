#pragma once
#include <algorithm>
#include <cstdint>

// Protocol 24 Step 6: recovery from a link hiccup (a stall of the host->guest or guest->host path).
// Pure helpers without game or Steam calls, shared by the game and the protocol tests.
namespace drmission {

// One send opportunity per host tick. Keep fractional-frame overshoot across ordinary
// ticks and start a new schedule after a stall lasting a whole extra period.
inline uint64_t pacing_slot(uint64_t previous,uint64_t now,uint64_t period){
    if(!previous)return now;
    const uint64_t next=previous+period;
    if(now+1500<next)return 0;
    return now>=next+period?now:next;
}

// A recipient's scene schedule. A new native view gets one immediate opportunity;
// the caller still applies that recipient's hiccup gate before sending anything.
struct SeatSceneClock {
    uint64_t slot_us=0;
    uint32_t epoch=0;
    uint8_t room=255;
    bool due(uint64_t now,unsigned configured_hz,uint64_t queue_us,uint32_t next_epoch,uint8_t next_room){
        const unsigned hz=queue_us>=100000?10u:std::clamp(configured_hz,10u,20u);
        const uint64_t slot=pacing_slot(slot_us,now,1000000ull/hz);
        const bool changed=next_epoch!=epoch || next_room!=room;
        if(!slot && !changed)return false;
        slot_us=slot?slot:now;
        epoch=next_epoch;room=next_room;
        return true;
    }
};

// Host: age of the oldest reliable byte sent to one guest that is still queued or unacknowledged.
// The host records the running total of reliable bytes it sent the guest (one sample per few ms) and the
// transport reports how many bytes are still outstanding (queued + sent but not acknowledged). The oldest
// outstanding byte left when the running total passed total-outstanding.
struct ReliableBacklog {
    static constexpr unsigned Samples=256;
    static constexpr uint64_t MergeUs=4000; // sends within 4 ms share a sample (time of the first)
    // Steam frames every reliable message with a small header (2 B per message measured on the probe) and
    // counts it as outstanding. Each send is counted with this allowance so the running total never falls
    // behind Steam's count: over-counting reads the age at most one sample young, while under-counting read
    // it as old as the sample before a large keyframe (a false stop right after recovery).
    static constexpr uint64_t MessageOverhead=4;
    uint64_t total=0;
    uint64_t at_us[Samples]={}, sum[Samples]={}; // sum[i]: running total after the sends of sample i
    unsigned head=0, count=0;
    void reset(){*this={};}
    void sent(uint64_t bytes,uint64_t now_us){
        if(!bytes)return;
        total+=bytes+MessageOverhead;
        const unsigned last=(head+Samples-1)%Samples;
        if(count&&now_us>=at_us[last]&&now_us<=at_us[last]+MergeUs){sum[last]=total;return;}
        at_us[head]=now_us;sum[head]=total;head=(head+1)%Samples;
        if(count<Samples)++count;
    }
    // outstanding: bytes queued or not yet acknowledged. 0 when none is outstanding; when the oldest
    // outstanding byte is older than the samples kept, the age of the oldest sample (a lower bound).
    uint64_t age_us(uint64_t outstanding,uint64_t now_us)const{
        if(!outstanding||!count)return 0;
        const uint64_t mark=outstanding>=total?0:total-outstanding; // bytes known to be delivered
        const unsigned first=(head+Samples-count)%Samples;
        uint64_t at=at_us[first];
        for(unsigned k=0;k<count;k++){
            const unsigned i=(first+k)%Samples;
            if(sum[i]>mark){at=at_us[i];break;}
        }
        return now_us>at?now_us-at:0;
    }
};

// Host: per-guest scene pacing around a hiccup. Once the backlog passes StopUs the host stops sending
// scene deltas. An observed decrease in outstanding reliable bytes lets one keyframe
// enter the ordered stream early. Deltas resume once the backlog is below ResumeUs.
struct HiccupGate {
    static constexpr uint64_t StopUs=350000, ResumeUs=150000;
    bool stopped=false;
    uint32_t episodes=0;
    uint64_t since_us=0, outstanding_at_stop=0;
    bool keyframe_in_flight=false,committed=false;
    uint32_t recovery_frame=0;
    void sent_keyframe(uint32_t frame){
        keyframe_in_flight=true;committed=false;recovery_frame=frame;
    }
    void confirm_frame(uint32_t frame){
        if(keyframe_in_flight && frame && frame==recovery_frame)committed=true;
    }
    void reset(){*this={};}
    enum Action:uint8_t {Publish,Skip,Keyframe};
    // view_changed: the recipient's watched survivor is now in another room than the last scene sent. That
    // scene is a keyframe of the new room and supersedes the keyframe in flight, so it is not held behind it
    // (a quick return through a door would otherwise wait for the previous room's keyframe to be acknowledged).
    // A real backlog still stops it.
    Action step(uint64_t backlog_us,uint64_t now_us,uint64_t outstanding=0,bool view_changed=false){
        if(keyframe_in_flight && view_changed && backlog_us<StopUs)return Publish; // never stopped while in flight
        if(keyframe_in_flight){
            // Newly enqueued keyframe bytes are young, even if most have not left yet.
            // Keep the gate latched until the reliable flight clears or this seat
            // reports the exact committed recovery scene, and the queue is healthy.
            if(outstanding&&!committed)return Skip;
            if(backlog_us>=ResumeUs)return Skip;
            keyframe_in_flight=false;committed=false;recovery_frame=0;
        }
        if(!stopped){
            if(backlog_us<StopUs)return Publish;
            stopped=true;since_us=now_us;outstanding_at_stop=outstanding;++episodes;return Skip;
        }
        if(backlog_us>=ResumeUs){
            // A full reliable keyframe can be queued once older bytes have begun draining.
            if(!outstanding_at_stop||outstanding>=outstanding_at_stop)return Skip;
        }
        keyframe_in_flight=true;
        stopped=false;return Keyframe;
    }
};

// Host: how late one guest input packet is, from the guest's 16-bit send clock (sent_ms). The clocks are not
// shared, so the one-way delay is known only up to a constant: the smallest delay seen in the last 10-20 s
// stands for "on time" and the result is the extra delay of this packet over it (ms, >= 0).
struct InputAge {
    static constexpr uint64_t WindowMs=10000;
    bool have=false;
    uint16_t base=0;            // host_ms - sent_ms (mod 2^16) of the floor
    int32_t min_cur=0,min_prev=0;
    uint64_t window_at=0;
    void reset(){*this={};}
    int32_t observe(uint16_t sent_ms,uint64_t host_ms){
        const uint16_t d=uint16_t(uint16_t(host_ms)-sent_ms);
        if(!have){have=true;base=d;min_cur=min_prev=0;window_at=host_ms;return 0;}
        if(host_ms>=window_at+WindowMs){
            // Rotate the windows and move the base to the floor so later deltas stay small.
            const int32_t shift=min_cur;
            base=uint16_t(base+uint16_t(int16_t(shift)));
            min_prev=0;min_cur=int16_t(uint16_t(d-base));window_at=host_ms;
        }
        const int32_t rel=int16_t(uint16_t(d-base));
        min_cur=std::min(min_cur,rel);
        return rel-std::min(min_cur,min_prev);
    }
};
// Inputs later than this (beyond the smallest delay), or the first after a gap this long, are stale:
// their new Attack and Special presses are discarded (the baselines still advance), while Use, Tab and the
// weapon wheel still apply.
constexpr int32_t StaleInputMs=500;
constexpr uint64_t InputGapMs=500;
// A road interlude has no mission inputs. A gap counts only between
// packets in one visit. Keep the measured delay check across visits.
inline bool stale_input(uint32_t previous_epoch,uint32_t current_epoch,
                        uint64_t previous_ms,uint64_t now_ms,int32_t late_ms){
    return late_ms>StaleInputMs||(previous_epoch==current_epoch&&previous_ms&&
           now_ms>=previous_ms&&now_ms-previous_ms>=InputGapMs);
}
constexpr uint8_t StaleDropMask=uint8_t((1u<<0)|(1u<<1)); // PressAttack | PressSpecial
// Held Attack/Special bits of a stale packet: a button may stay held, but a stale packet never starts a hold.
inline uint8_t stale_held(uint8_t held,uint8_t previous){
    return uint8_t((held&~3u)|(held&previous&3u));
}

}
