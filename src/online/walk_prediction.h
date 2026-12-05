#pragma once
#include "mission_wire.h"
#include <algorithm>
#include <cmath>

namespace drmission {
// Local presentation only. Wall-aware start lead plus bounded jitter
// continuation during held walking. Never alters host simulation or authority.
struct WalkPrediction {
    Actor previous{};
    uint32_t epoch=0,command=0,held_epoch=0;
    uint64_t sampled=0,started=0,acknowledged=0,last_progress_at=0;
    uint64_t last_motion=0,last_pose_change=0;
    int origin_x=0,origin_y=0,last_dx=0,last_dy=0;
    float dx=0,dy=0,held_dx=0,held_dy=0,vx=0,vy=0,max_progress=0;

    void set_held(const Input &input){
        held_epoch=input.epoch;
        if(!input.x&&!input.y){held_dx=held_dy=0;return;}
        const float length=std::max(127.f,std::hypot(float(input.x),float(input.y)));
        held_dx=input.x/length;held_dy=input.y/length;
    }

    void start(const Input &input,uint32_t sequence,uint64_t now){
        set_held(input);
        command=0;
        if(!previous.id||input.epoch!=epoch||now<sampled||now-sampled>120||(!input.x&&!input.y))return;
        dx=held_dx;dy=held_dy;
        // Native survivors coast before reversing. Previewing the opposite step
        // while they still coast produces a visible false turn.
        if(last_motion&&now>=last_motion&&now-last_motion<=130&&last_dx*dx+last_dy*dy<0)return;
        origin_x=previous.x;origin_y=previous.y;
        command=sequence;started=now;acknowledged=0;last_progress_at=now;max_progress=0;
    }

    Actor draw(const Actor &raw,const Scene &scene,uint32_t ack,bool enabled,uint64_t now){
        const Frame &frame=scene.header;
        if(!enabled||frame.spectator){*this={};return raw;}
        if(epoch!=frame.epoch||previous.id!=raw.id||previous.generation!=raw.generation||
           previous.room!=raw.room||previous.seat!=raw.seat||now<sampled||now-sampled>150||
           std::abs(raw.x-previous.x)>128||std::abs(raw.y-previous.y)>128){
            command=0;last_motion=0;last_pose_change=0;vx=vy=0;
            previous=raw;epoch=frame.epoch;sampled=now;
            return raw;
        }
        if(raw.x!=previous.x||raw.y!=previous.y){
            const int sx=raw.x-previous.x,sy=raw.y-previous.y;
            if(last_pose_change&&now>last_pose_change&&now-last_pose_change<=80){
                const float dt=float(now-last_pose_change);
                float ivx=sx/dt,ivy=sy/dt;
                const float speed=std::hypot(ivx,ivy);
                if(speed>0.40f){const float k=0.40f/speed;ivx*=k;ivy*=k;}
                const bool had_v=vx!=0.f||vy!=0.f;
                vx=had_v?(0.5f*vx+0.5f*ivx):ivx;
                vy=had_v?(0.5f*vy+0.5f*ivy):ivy;
            }else{
                vx=vy=0.f;
            }
            last_dx=sx;last_dy=sy;last_motion=now;last_pose_change=now;
        }else if(last_pose_change&&now>last_pose_change+70){
            vx=vy=0.f;
        }
        previous=raw;epoch=frame.epoch;sampled=now;

        float off_x=0.f,off_y=0.f;
        if(command){
            if(ack>=command&&!acknowledged)acknowledged=now;
            const float progress=std::max(0.f,(raw.x-origin_x)*dx+(raw.y-origin_y)*dy);
            if(progress>max_progress+0.25f){max_progress=progress;last_progress_at=now;}
            if(progress>=8.f){
                command=0;
            }else{
                // Keep leading smoothly while host progress is advancing; never trigger the
                // short post-ack stall timeout before the command has been acknowledged.
                uint64_t fade_from=started+240;
                if(acknowledged){
                    fade_from=max_progress>0.f?std::max(acknowledged+90,last_progress_at+90)
                                              :std::min(started+240,acknowledged+90);
                }
                if(now>=fade_from+64){
                    command=0;
                }else{
                    const float fade=now<=fade_from?1.f:1.f-float(now-fade_from)/64.f;
                    const float age=now>=started?float(now-started):0.f;
                    const float target=std::min(8.f,1.25f+0.085f*age);
                    const float lead=std::max(0.f,target-progress)*fade;
                    off_x=dx*lead;off_y=dy*lead;
                }
            }
        }else if(last_pose_change&&held_epoch==epoch&&(held_dx!=0.f||held_dy!=0.f)&&
                 (vx*held_dx+vy*held_dy)>0.01f&&now>last_pose_change){
            // Bridge brief 60 Hz packet jitter while the player continues holding the
            // same walking direction. Stops immediately on key release or reversal.
            const uint64_t gap=now-last_pose_change;
            if(gap>18&&gap<96){
                const float dt=std::min(float(gap-16),24.f);
                const float fade=gap<=48?1.f:1.f-float(gap-48)/48.f;
                off_x=vx*dt*fade;off_y=vy*dt*fade;
                const float mag=std::hypot(off_x,off_y);
                if(mag>6.f){const float k=6.f/mag;off_x*=k;off_y*=k;}
            }
        }

        const float mag=std::hypot(off_x,off_y);
        if(mag<0.5f)return raw;
        if(mag>8.f){const float k=8.f/mag;off_x*=k;off_y*=k;}
        const int target_x=raw.x+int(std::round(off_x));
        const int target_y=raw.y+int(std::round(off_y));
        const int raw_tx=raw.x>>6,raw_ty=raw.y>>6;
        auto blocked=[&](int qx,int qy){
            if(qx<0||qx>32767||qy<0||qy>32767)return true;
            const int tx=qx>>6,ty=qy>>6;
            if(tx==raw_tx&&ty==raw_ty)return false;
            return tile_solid(scene,qx,qy);
        };
        Actor shown=raw;
        const int sx=(target_x>raw.x)-(target_x<raw.x);
        for(int nx=raw.x+sx;sx&&nx!=target_x+sx;nx+=sx){
            if(blocked(nx,shown.y))break;
            shown.x=int16_t(nx);
        }
        const int sy=(target_y>raw.y)-(target_y<raw.y);
        for(int ny=raw.y+sy;sy&&ny!=target_y+sy;ny+=sy){
            if(blocked(shown.x,ny))break;
            shown.y=int16_t(ny);
        }
        return shown;
    }
};
}
