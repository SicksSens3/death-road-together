#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace drmission {
// Presentation only. A transport acknowledgement isn't a successful pickup,
// and a confirmed swing isn't a damage receipt. Never write inventory here.
// Native recovery can continue long after the visible swing ends. This
// controls the speculative cue only. Every press still enters host input.
// A stocked item can still be unavailable to this survivor. The native
// action may fall back to a different animation, so wait for its pose.
// Attack while carrying a prop is a throw. Its release and trajectory
// come from the host, so do not start a predicted weapon swing or sound.
inline bool cue_ready(bool mobile,bool stocked,int swing,uint16_t recovery,bool filtered,bool carrying=false){
    return mobile&&stocked&&!filtered&&!carrying&&swing==0&&recovery==0;
}
// The first pose after a ballot can advertise a ready weapon while the
// native input clock is still stopped. Wait for a post-vote input ack or
// clock progress before predicting an action. Never hold the input itself.
struct VoteReturn {
    uint64_t at=0;
    uint32_t epoch=0,first=0,ticks=0,generation=0;
    uint16_t id=0;
    uint8_t room=0,seat=0;
    bool submitted=false;
    void pause(uint64_t now,uint32_t ep,uint8_t rm,uint8_t owner){
        *this={};at=now;epoch=ep;room=rm;seat=owner;
    }
    bool matches(uint64_t now,uint32_t ep,uint8_t rm,uint8_t owner)const{
        return at&&now>=at&&now-at<=500000&&epoch==ep&&room==rm&&seat==owner;
    }
    void sent(uint32_t seq){
        if(at&&!submitted){first=seq;submitted=true;}
    }
    void observe(uint64_t now,uint32_t ep,uint8_t rm,uint8_t owner,uint16_t actor,
                 uint32_t gen,uint32_t native,uint32_t ack){
        if(!at)return;
        if(!matches(now,ep,rm,owner)||!actor||
           (id&&(actor!=id||gen!=generation||int32_t(native-ticks)>0))||
           (submitted&&ack&&int32_t(ack-first)>=0)){
            *this={};
            return;
        }
        if(!id){id=actor;generation=gen;ticks=native;}
    }
    bool waiting(uint64_t now,uint32_t ep,uint8_t rm,uint8_t owner,uint16_t actor,uint32_t gen)const{
        return matches(now,ep,rm,owner)&&(!id||(actor==id&&gen==generation));
    }
};
// A held press can start on the host after the earlier edge was declined.
// Draw the observed countdown without issuing another press or hit effect.
struct ObservedSwing {
    uint32_t epoch=0;
    uint16_t actor=0;
    uint32_t generation=0;
    uint16_t equipment=0;
    uint8_t room=0,ticks=0,press=0;
    uint64_t at=0;
    int phase(uint32_t ep,uint16_t id,uint32_t gen,uint16_t item,uint8_t rm,
              uint64_t now,uint8_t predicted,double elapsed)const{
        if(!actor||epoch!=ep||actor!=id||generation!=gen||equipment!=item||room!=rm||
           now<at||now-at>100||!ticks||ticks>14)return -1;
        if((predicted&&predicted==press)||(elapsed>=0.&&elapsed<14.))return -1;
        return 14-int(ticks);
    }
};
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
    template<class Callback> void interrupt(Callback report){
        for(auto &action:actions)if(action.pending){
            action.pending=false;
            report(action);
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
// A rider can attach one snapshot before shared native framing arrives.
// Bridge only those short changes of camera owner, never ordinary movement,
// initial placement, a new survivor or room, or a distant teleport.
struct VehicleView {
    enum Mode : uint8_t { Walking, Riding, Shared };
    Mode mode=Walking;
    uint64_t last=0,changed=0;
    uint32_t epoch=0,generation=0;
    uint16_t id=0;
    uint8_t room=255;
    float x=0,y=0,aim_x=0,aim_y=0;
    void update(uint32_t ep,uint8_t rm,uint16_t actor,uint32_t gen,uint64_t us,
                Mode next,float &vx,float &vy){
        const bool same=last&&us>=last&&us-last<=200000&&epoch==ep&&room==rm&&id==actor&&generation==gen;
        if(!same)changed=0;
        else if(mode!=next)changed=us;
        aim_x=aim_y=0;
        if(changed){
            const float dx=vx-x,dy=vy-y;
            const float distance=std::sqrt(dx*dx+dy*dy);
            const float step=.00016f*float(std::min<uint64_t>(us-last,33333));
            if(distance>step&&distance<=96.f&&us-changed<650000){
                const float fraction=step/distance;
                const float nx=x+dx*fraction,ny=y+dy*fraction;
                if(next==Walking){aim_x=nx-vx;aim_y=ny-vy;}
                vx=nx;vy=ny;
            }else changed=0;
        }
        last=us;epoch=ep;room=rm;id=actor;generation=gen;
        mode=next;x=vx;y=vy;
    }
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
