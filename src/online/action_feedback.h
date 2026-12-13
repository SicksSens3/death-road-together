#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace drmission {
// Presentation only. A transport acknowledgement isn't a successful pickup,
// and a confirmed swing isn't a damage receipt. Never write inventory here.
struct ActionFeedback {
    enum Outcome : uint8_t { Rejected, Accepted, Expired };
    struct Action {
        uint32_t number=0,epoch=0,generation=0;
        uint64_t start=0;
        uint16_t id=0;
        uint8_t press=0;
        bool pending=false;
    } actions[16]{};
    uint32_t serial=0;
    Action &begin(uint32_t epoch,uint16_t id,uint32_t generation,uint8_t press,uint64_t now){
        if(!++serial)++serial;
        auto &a=actions[serial%16];
        a={serial,epoch,generation,now,id,press,true};
        return a;
    }
    template<class Callback>
    void observe(uint32_t epoch,uint16_t id,uint32_t generation,uint8_t ack,bool accepted,
                 uint64_t now,Callback close){
        for(auto &a:actions){
            if(!a.pending)continue;
            const bool stale=a.epoch!=epoch||a.id!=id||a.generation!=generation||
                             now<a.start||now-a.start>2000;
            if(!stale&&(!ack||a.press!=ack))continue;
            a.pending=false;
            close(a,stale?Expired:accepted?Accepted:Rejected);
        }
    }
    struct InteractionPulse {
        uint32_t epoch=0,seq=0;
        uint64_t start=0,echo=0;
        uint8_t room=255;
        void sent(uint32_t ep,uint8_t rm,uint32_t input,uint64_t now){
            *this={ep,input,now,0,rm};
        }
        void acknowledge(uint32_t ep,uint8_t rm,uint32_t ack,uint64_t now){
            if(ep!=epoch||rm!=room||now<start||now-start>800){*this={};return;}
            if(!echo&&ack&&int32_t(ack-seq)>=0)echo=now;
        }
        float amount(uint32_t ep,uint8_t rm,uint64_t now)const{
            if(!seq||ep!=epoch||rm!=room||now<start||now-start>=220)return 0.f;
            const float decay=1.f-float(now-start)/220.f;
            const float tail=echo&&now>=echo?std::max(0.f,1.f-float(now-echo)/65.f):1.f;
            return .38f*std::min(decay,tail);
        }
    } interaction;
};
// Isolate camera damping from aim and collision. Only the correction
// component is filtered. Direct local input and the hit effect stay immediate.
struct CameraOffset {
    float x=0,y=0;
    uint64_t last=0;
    uint32_t epoch=0,generation=0;
    uint16_t id=0;
    uint8_t room=255;
    void update(uint32_t ep,uint8_t rm,uint16_t actor,uint32_t gen,uint64_t now,
                float dx,float dy){
        const bool live=ep==epoch&&rm==room&&actor==id&&gen==generation&&last&&now>=last&&now-last<=80;
        const float ease=live?std::exp(-float(now-last)/32.f):0.f;
        x=std::clamp((x+dx)*ease,-1.25f,1.25f);
        y=std::clamp((y+dy)*ease,-1.25f,1.25f);
        last=now;epoch=ep;room=rm;id=actor;generation=gen;
    }
};
}
