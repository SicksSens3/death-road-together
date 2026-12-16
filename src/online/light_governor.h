#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace drlight {
struct LinkSample {
    int ping=-1;
    float delivery=-1;
    int64_t queue_us=0, pending_bytes=0;
    bool available=false;
};

// Reserve the low-priority lane for short-lived feedback when optional
// preview traffic is already queued. Never change reliable or input ordering.
struct PreviewPressure {
    uint64_t next=0,blocked_until=0;
    unsigned skipped=0;
    void observe(uint64_t now,const LinkSample &sample){
        next=now+100;
        if(sample.available&&(sample.queue_us>=20000||sample.pending_bytes>=16384))
            blocked_until=now+250;
    }
    bool allow(uint64_t now){
        if(now>=blocked_until)return true;
        ++skipped;return false;
    }
};
// One instance per connection. Milliseconds are monotonic and all sizes include the wire envelope.
struct Governor {
    static constexpr unsigned Cap=8192, Minimum=1024, MaxPacket=704;
    static constexpr uint64_t SampleMs=100, RaiseMs=4000, ResumeMs=8000;
    unsigned rate=Minimum;
    uint64_t next_sample=0, clean_since=0, credit_at=0;
    uint64_t credit=0; // thousandths of a byte; one packet of burst credit at most
    int baseline[30]{};
    unsigned ping_slots=0,ping_cursor=0;
    uint64_t ping_at=0;
    float previous_delivery=-1;
    int64_t previous_queue=0, previous_pending=0;
    bool seen=false;
    bool due(uint64_t now)const{return !seen || now>=next_sample;}
    void observe(uint64_t now,const LinkSample& s){
        if(!due(now))return;
        const bool gap=seen && now-next_sample>2*SampleMs;
        next_sample=now+SampleMs;
        const int base=ping_slots?*std::min_element(baseline,baseline+ping_slots):s.ping;
        const bool late=s.ping>=0 && base>=0 && s.ping>base+20;
        const bool loss=s.delivery>=0 && (s.delivery<.98f ||
                        (previous_delivery>=0 && previous_delivery-s.delivery>.01f));
        const bool backlog=s.queue_us>5000 || s.pending_bytes>=4096 ||
                           (seen && (s.queue_us>previous_queue+1500 || s.pending_bytes>previous_pending+1024));
        const bool bad=!s.available || late || loss || backlog;
        previous_queue=s.queue_us;previous_pending=s.pending_bytes;
        previous_delivery=s.delivery;
        if(s.available && s.ping>=0 && (!ping_slots || now>=ping_at)){
            baseline[ping_cursor]=s.ping;ping_cursor=(ping_cursor+1)%30;
            ping_slots=std::min(30u,ping_slots+1);ping_at=now+1000;
        }
        if(gap)clean_since=0;
        if(bad){
            // Consume a single sample per interval, even when a frame tries many fragments.
            rate=rate>Minimum?std::max(Minimum,rate/2):0;
            credit=0;clean_since=0;
        }else{
            if(!clean_since)clean_since=now;
            if(now-clean_since>=(rate?RaiseMs:ResumeMs)){
                rate=rate?std::min(Cap,rate+Minimum):Minimum;
                clean_since=now;
            }
        }
        credit_at=seen?credit_at:now;
        seen=true;
    }
    bool admit(uint64_t now,unsigned bytes){
        if(!seen || !rate || !bytes || bytes>MaxPacket)return false;
        const auto elapsed=now-credit_at;
        credit_at=now;
        credit=std::min<uint64_t>(MaxPacket*1000ull,credit+std::min<uint64_t>(elapsed,1000)*rate);
        if(credit<bytes*1000ull)return false;
        credit-=bytes*1000ull;return true;
    }
};
}
