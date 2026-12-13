// Local QA driver. Feed a redacted contiguous host track through production
// playback types. No game, Steam, sockets, assets or profile loading.
#include "../src/online/protocol.h"
#include "../src/online/remote_interpolation.h"
#include "../src/online/speculative_room.h"
#include <cstdio>
#include <vector>
#include <deque>
#include <cstdlib>
using namespace drmission;
namespace {
struct Recorder {
    unsigned state;
    unsigned pick(unsigned bound){
        state^=state<<13;state^=state>>17;state^=state<<5;
        return state%bound;
    }
};
struct Tick { int x,y,attack; };
struct Packet { unsigned due,tick; bool scene,motion,effect,clear; };
struct Report {
    unsigned active=0,near=0,prior=0,exact=0,missing=0,received=0,shown=0,duplicate=0,doors=0,
        turns=0,timeouts=0,violations=0,draws=0,presses=0,echoes=0;
};
constexpr unsigned links[]={10,50,100,200,300,450,0};
constexpr unsigned loss[]={0,0,1,3,5,10,0};
static Scene s;
static RemoteInterpolation view;
static drfx::Buffer effects;
static drfx::Emitters particles;
void play(const std::vector<Tick> &track,unsigned scenario,unsigned peer,unsigned fps,bool asym,
          unsigned seed,unsigned ticks,Report &r){
    Recorder jitter{seed+113*peer},drop{seed*17+peer},actions{seed+257*peer};
    std::deque<Packet> queue;
    view.reset();effects.reset();particles.reset();
    s.header={};s.header.epoch=1;s.header.room=0;s.header.count=1;s.header.seat=1;
    auto &actor=s.actors[0];actor={};actor.id=1;actor.generation=1;actor.kind=2;
    guestanim::ZombieAttack z;
    ActionSource source;
    DoorTiming timing;
    unsigned last_send=0,latest=0,last_event=0,prior_display=0;
    uint32_t sent_frame=0;
    int previous_attack=0;
    std::deque<unsigned> echoes;
    const unsigned stride=60/fps;
    for(unsigned i=0;i<ticks+60;++i){
        const unsigned now=1000+i*1000/60;
        const unsigned rtt=scenario==6?50+((i/90+peer+seed)*137%451):links[scenario];
        const unsigned inbound=asym?rtt*3/4:rtt/2,outbound=rtt-inbound;
        const unsigned pct=scenario==6?(i/90+seed)%11:loss[scenario];
        const unsigned variance=scenario==6?60:rtt>=300?30:rtt>=100?8:0;
        if(i<ticks){
            const auto &p=track[i%track.size()];
            if(i%stride==0){
                const bool scene=i%(stride*3)==0;
                const bool motion=drop.pick(100)>=pct;
                const bool changed=p.attack>previous_attack;
                const bool fx=changed&&drop.pick(100)>=pct;
                const bool clear=previous_attack>0&&!p.attack;
                previous_attack=p.attack;
                // The fake transport preserves delivery order. Simulation
                // still advances on each tick between 30 Hz host draws.
                const unsigned due=std::max(last_send,now+inbound+jitter.pick(variance+1));
                last_send=due;
                queue.push_back({due,i,scene,motion,fx,clear});
            }
            if(i%25==0){
                guestanim::LocalAction local;
                local.begin(1,now,901);
                ++r.presses;
                if(!local.pending_direction(now,1,0)||local.pending_direction(now,1,1)||
                   !local.press_cue(now,1,0,i%2)||local.press_cue(now+66,1,0,i%2))++r.violations;
                // Four redundant input samples, capped retry horizon.
                for(unsigned k=0;k<4;k++)if(drop.pick(100)>=pct){
                    const auto arrival=now+outbound+k*17;
                    const auto host_tick=(arrival*fps+999)/1000;
                    echoes.push_back(host_tick*1000/fps+inbound+jitter.pick(variance+1));break;
                }
            }
            if(i%47==0){
                Frame f{};f.epoch=1;f.number=1;f.room=0;
                DoorIntent intent{};intent.id=1;intent.room=0;
                TerrainLink link{};link.destination=1;
                SpeculativeRoom gate;
                if(!gate.start(f,intent,link,20,now*1000ull,127,0,timing.estimate(1,now*1000ull,rtt)))++r.violations;
                PlayerMotion m{};m.epoch=1;m.frame=2;m.mask=2;m.own.flags=OwnPresent;m.input_ack=25;
                const bool back=actions.pick(4)==0;
                m.room=back?0:1;
                const auto applied=((now+outbound)*fps+999)/1000;
                const uint64_t at=(applied*1000/fps+inbound+actions.pick(variance+1)+stride*17)*1000ull;
                const auto result=gate.observe(m,1,at,!back);
                if(back)++r.turns;else ++r.doors;
                if(result==DoorDecision::Timeout)++r.timeouts;
                else if(result!=(back?DoorDecision::Refused:DoorDecision::Confirm))++r.violations;
            }
        }
        while(!echoes.empty()&&echoes.front()<=now){echoes.pop_front();++r.echoes;}
        while(!queue.empty()&&queue.front().due<=now){
            const auto p=queue.front();queue.pop_front();
            const auto &data=track[p.tick%track.size()];
            const unsigned tick=p.tick+100;
            if(p.scene){
                s.header.tick=tick;s.header.number=++sent_frame;
                actor.x=int16_t(data.x);actor.y=int16_t(data.y);actor.weapon=uint16_t(data.attack);
                actor.action=source.capture(1,1,tick,data.attack,0,true);
                const double stamp=view.scene_time(s.header,now);
                z.host_sample(data.attack,1,actor.action.serial,tick-actor.action.start,stamp);
                view.commit(s,now);
            }
            if(p.motion){
                ActorPose m{};m.id=1;m.generation=1;m.x=int16_t(data.x);m.y=int16_t(data.y);
                m.phase=attack_phase(data.attack);
                view.push_motion(1,0,sent_frame,m,view.timestamp(tick,now));
            }
            if(p.effect||p.clear){
                drfx::Frame f{};f.epoch=1;f.tick=tick;f.seq=uint16_t(++latest);f.count=p.effect?1:0;
                if(p.effect){
                    f.sprites[0].kind=drfx::Impact;f.sprites[0].event=tick;
                    ++r.received;
                }
                if(!effects.push(f,now))++r.violations;
            }
        }
        if(!s.header.number)continue;
        view.begin_render(now);
        const auto delay=view.current_delay_ms(now);
        RenderPose pose{};
        view.sample(actor,now,delay,&pose);
        const auto t=double(now)-delay;
        const int timed=z.value(t);
        if(pose.tick_valid&&pose.pose_tick>=100&&pose.pose_tick-100<ticks){
            const auto raw=actor.weapon;
            const int ref=track[(pose.pose_tick-100)%track.size()].attack;
            const int old=z.body_value(t,timed,raw,actor.action.serial,s.header.tick,pose.pose_tick);
            const int baseline=view.attack_entry(1,now)?
                z.tracked_value(t,timed,raw,actor.action.serial,s.header.tick,pose.pose_tick):old;
            const int estimated=z.aligned_value(t,baseline,raw,actor.action.serial,s.header.tick,pose.pose_tick);
            const int value=pose.phase?int(pose.phase)-1:estimated;
            if(!timed&&value&&!pose.phase)++r.violations;
            if(value<0||value>60)++r.violations;
            if(ref){
                ++r.active;
                r.near+=value>0&&abs(value-ref)<=1;r.prior+=baseline>0&&abs(baseline-ref)<=1;
                r.exact+=value==ref;r.missing+=!value;
            }
            ++r.draws;
        }
        uint64_t target=now-drfx::playback_delay(delay,rtt);
        const auto *frame=effects.for_draw(1,0,target,now,rtt);
        if(particles.started)frame=effects.burst_start(frame,particles.seq,now);
        auto *miss=!frame?nullptr:particles.started?effects.skipped_before(*frame,particles.seq,now):
            effects.first_burst(*frame,now);
        auto *older=!miss?nullptr:particles.started?effects.skipped_pair(*frame,*miss,particles.seq,now):
            effects.first_burst(*frame,now,true);
        if(!miss&&frame&&particles.started)miss=effects.partial_events(*frame,particles.seq,now);
        particles.advance(1,0,frame,target,now,rtt);
        if(miss)particles.rescue(*miss,target);
        if(older)particles.rescue(*older,target);
        particles.present_pending(effects,1,0,view.motion_tick,target,now);
        particles.render(target,0,[&](const auto &sp,const auto&,uint16_t){
            if(sp.event!=prior_display){
                ++r.shown;
                if(sp.event<=last_event)++r.duplicate;
                last_event=sp.event;
            }
            prior_display=sp.event;
        });
        if(!particles.count)prior_display=0;
        if(particles.count&&(particles.epoch!=1||particles.room!=0))++r.violations;
    }
}
}
int main(int argc,char **argv){
    if(argc!=2)return 2;
    const int seconds=atoi(argv[1]);
    if(seconds<5||seconds>7200)return 2;
    std::vector<Tick> track;
    Tick p{};
    while(scanf("%d,%d,%d",&p.x,&p.y,&p.attack)==3){
        if(p.x<0||p.y<0||p.x>32767||p.y>32767||p.attack<0||p.attack>60||track.size()>=24000)return 2;
        track.push_back(p);
    }
    if(track.size()<240||!feof(stdin))return 2;
    puts("profile,players,fps,asymmetric,seed,seconds,draws,active,prior,near,exact,missing,received,shown,duplicate,doors,turns,timeouts,violations,presses,echoes");
    int failed=0;
    for(unsigned scenario=0;scenario<7;scenario++)for(unsigned count:{2u,4u})
    for(unsigned fps:{30u,60u})for(unsigned asymmetric:{0u,1u})for(unsigned seed:{1u,7u,917u}){
        Report r;
        for(unsigned n=1;n<count;++n)play(track,scenario,n,fps,asymmetric,seed,seconds*60,r);
        printf("%u,%u,%u,%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
            scenario,count,fps,asymmetric,seed,seconds,r.draws,r.active,r.prior,r.near,r.exact,r.missing,
            r.received,r.shown,r.duplicate,r.doors,r.turns,r.timeouts,r.violations,r.presses,r.echoes);
        failed|=r.violations||r.duplicate||r.timeouts||!r.active||!r.received||!r.doors||r.shown!=r.received;
    }
    return failed;
}
