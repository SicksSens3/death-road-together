#pragma once
#include "mission_wire.h"
#include <algorithm>
#include <cmath>

namespace drmission {
// Guest-side prediction of the guest's own survivor (Protocol 24). Local presentation only: the host
// stays authoritative, and every PlayerMotion rebases the prediction on the host's state and replays
// the inputs the host has not applied yet.
//
// The movement step is a port of the native code the host runs for the same survivor (prog.exe):
//   read_human_input  input/127, normalised to length <= 1 (mission_game.h)
//   _human_update     vel = (vel + (input * 0.1) * gain) * damp; input ignored while word 0x25e is set
//   _thing_move       position += vel with tile collision (_is_pos_solid_for / _resolve_pos_dir)
// gain, damp, velocity, position and the movement flags are this survivor's native values, sent by the
// host in PlayerMotion.own. The guest constrains walking to the received collision boxes of furniture.
// The host corrects moving contacts such as hits, zombies and pushes.
//
// Tick slip: gaps larger than the input reserve can still repeat or skip a sample. PlayerMotion
// carries the host's running tick count; compared with the guest's own step count at the acknowledged
// packet it gives the host's offset. A short change of that offset by 1..2 ticks is such a slip: the replay
// leaves out (host ahead) or repeats (host behind) that many steps, so the prediction does not wobble by a
// tick of movement each time. A larger change, or one that lasts 500 ms, becomes the new baseline.
// swing: the survivor's native swing countdown (word 0x22c) as this port tracks it; 0 when idle.
struct MoveState { float x=0,y=0,vx=0,vy=0; int swing=0; };
// _human_update starts a swing in its input stage (0x468086: word 0x22c = 15, unless input is blocked).
// Every tick _human_do_anim then counts it down by one and, while it is still above zero,
// _human_do_swing_anim multiplies the velocity by damp once more (0x464d3e) before the walking step.
// So an attack slows the survivor for 14 ticks; a swing the guest predicted slows its prediction too.
constexpr int SwingTicks=15;
// Native room entry can put a survivor inside a tile the published grid marks solid.
struct EntryTile {
    int x=-1,y=-1;
    bool contains(float px,float py)const{
        return x>=0 && px>=16*x && px<16*(x+1) && py>=16*y && py<16*(y+1);
    }
    bool adjoins(EntryTile other)const{
        return x>=0 && other.x>=0 && std::abs(x-other.x)<=1 && std::abs(y-other.y)<=1;
    }
    static EntryTile from_host(const Scene &scene,const MoveState &host){
        if(!(host.x>=0 && host.x<8192 && host.y>=0 && host.y<8192))return {};
        const int tx=int(host.x)/16,ty=int(host.y)/16;
        const int col=tx-scene.header.left,row=ty-scene.header.top;
        if(tx>=scene.header.room_columns || ty>=scene.header.room_rows ||
           col<0 || col>=Columns || row<0 || row>=Rows)return {};
        if(!(scene.tiles[row].solid&(uint64_t(1)<<col)))return {};
        return {tx,ty};
    }
};
struct MoveParams { float gain=0,damp=0; uint8_t flags=OwnUnsupported; EntryTile entry{}; float radius=0.f; };

inline float native_sign(float v){return v<0.f?-1.f:1.f;} // prog.exe 0x41d0a0
// The shared grid records the generic tile action 6. The native query can also depend on
// the pixel position and survivor. The entry-cell exception below uses the last native anchor.
// Treat the room and published window boundaries as solid.

// A survivor has a circular footprint. The native overlap test measures the
// distance to the nearest point on a rectangular prop (0x453c04).
// Retain nearby moving contacts by host tick. Replaying an old input against
// every object's newest position can turn an ordinary push into a wall.
// Static geometry and actor membership always come from the validated scene.
struct ContactHistory {
    struct Sample { uint32_t generation; uint16_t id; int16_t x,y; uint8_t kind,flags; };
    struct Slice {
        uint32_t tick=0; unsigned count=0;
        Sample rows[16]{};
        const Sample *find(const Actor &a)const{
            for(unsigned i=0;i<count;++i){
                const auto &r=rows[i];
                if(r.id==a.id&&r.generation==a.generation&&r.kind==a.kind&&r.flags==a.pose)return &r;
            }
            return nullptr;
        }
    } frames[8]{};
    unsigned cursor=0,used=0;
    void observe(const Scene &scene,const MoveState &m){
        if(used&&frames[(cursor+7)%8].tick==scene.header.tick)return;
        auto &f=frames[cursor];f.tick=scene.header.tick;f.count=0;
        cursor=(cursor+1)%8;used=std::min(used+1,8u);
        for(int i=0;i<scene.header.count&&f.count<16;i++){
            const auto &a=scene.actors[i];
            if(!a.id||a.room!=scene.header.room||std::abs(a.z)>12||
               (a.kind!=1&&a.kind!=2&&a.kind!=4&&!prop_blocks(a)))continue;
            if(std::abs(a.x*.25f-m.x)>48||std::abs(a.y*.25f-m.y)>48)continue;
            f.rows[f.count++]={a.generation,a.id,a.x,a.y,a.kind,a.pose};
        }
    }
    const Slice *at(uint32_t tick)const{
        for(unsigned k=0;k<used;k++){
            const auto &f=frames[(cursor+7-k)%8];
            if(tick-f.tick<=3)return &f;
        }
        return nullptr;
    }
};
struct ReplayContacts {
    const ContactHistory::Slice *history=nullptr;
    uint16_t self=0;
    const MoveState *anchor=nullptr;
#ifdef DRTC_ROAD_BENCH
    unsigned *evidence=nullptr;
#endif
    void center(const Actor &a,float &x,float &y)const{
        x=a.x*.25f;y=a.y*.25f;
        if(!history)return;
        const auto *s=history->find(a);
        if(s&&std::abs(a.x-s->x)<=32&&std::abs(a.y-s->y)<=32){
            x=s->x*.25f;y=s->y*.25f;
        }
    }
};
// A blend can pass through a prop even when both endpoints are legal.
// Nearest-face clipping then flips across the corner bisector. For drawing
// only, intersect a ray from an inset corner with the rounded footprint.
// At either end of the arc this joins the adjacent flat face continuously.
inline bool draw_corner(float dx,float dy,float w,float h,float r,float &x,float &y){
    // A diagonal inset keeps the magnification at the corner near 1.5
    // on props large enough to fit it. Never extend beyond the center.
    const float inset=std::min({w,h,1.41421356f*r});
    const float u=std::abs(dx)-w+inset,v=std::abs(dy)-h+inset;
    if(inset<=0.f||u<=0.f||v<=0.f)return false;
    const float slope=std::min(u,v)/std::max(u,v);
    float major=inset+r;
    if(slope*major>inset){
        // (major-inset)^2 + (slope*major-inset)^2 = r^2
        const float a=1.f+slope*slope,b=inset*(1.f-slope);
        major=inset+(slope*b+std::sqrt(a*r*r-b*b))/a;
    }
    const float minor=slope*major;
    x=native_sign(dx)*(w-inset+(u>=v?major:minor));
    y=native_sign(dy)*(h-inset+(u>=v?minor:major));
    return true;
}
// When furniture lands against the survivor, the host may already be
// partway inside the contact radius. Do not teleport to the outside edge.
// Retain only that face's existing overlap. Outward steps cannot be undone
// by later replay, and a clean approach still uses the full radius.
struct PropPlane {
    float nx,ny,gap;
    static PropPlane at(const MoveState &m,float cx,float cy,float w,float h){
        const float dx=m.x-cx,dy=m.y-cy;
        const float u=std::abs(dx)-w,v=std::abs(dy)-h;
        if(u>0.f&&v>0.f){
            const float length=std::sqrt(u*u+v*v);
            return {native_sign(dx)*u/length,native_sign(dy)*v/length,length};
        }
        return u>v?PropPlane{native_sign(dx),0.f,u}:PropPlane{0.f,native_sign(dy),v};
    }
};
inline bool anchored_face(float &x,float &y,float cx,float cy,float w,float h,float radius,
                          const MoveState &host,const MoveState *prior){
    const auto a=PropPlane::at(host,cx,cy,w,h);
    // Near a map edge the replicated box can be clamped over the host
    // center. Only accept a shallow, unambiguous side in that case.
    if(a.gap>=radius||a.gap< -1.f||radius-a.gap>6.f)return false;
    if(a.gap<=0.f&&(std::abs(host.x-cx)*std::abs(a.nx)+std::abs(host.y-cy)*std::abs(a.ny)<1.f||
        std::abs((std::abs(host.x-cx)-w)-(std::abs(host.y-cy)-h))<.25f))return false;
    const auto b=prior?PropPlane::at(*prior,cx,cy,w,h):a;
    if(b.gap>=radius||a.nx*b.nx+a.ny*b.ny<0.f)return false;
    // A supporting plane through the less embedded point also protects
    // the rounded corner as the player slides off the end of a face.
    const auto &plane=b.gap>a.gap?b:a;
    const auto &base=prior&&b.gap>a.gap?*prior:host;
    const float step=(x-base.x)*plane.nx+(y-base.y)*plane.ny;
    if(step<0.f){x-=step*plane.nx;y-=step*plane.ny;}
    return true;
}
inline bool clip_prop_overlap(const Scene &scene,float radius,float &x,float &y,ReplayContacts contacts={},
                              bool drawing=false,const MoveState *prior=nullptr){
    if(radius<=0.f)return false;
    bool rounded=false;
    for(unsigned i=0;i<scene.header.count;++i){
        const auto &a=scene.actors[i];
        if(a.room!=scene.header.room||!prop_blocks(a))continue;
        float cx,cy;contacts.center(a,cx,cy);cx+=int8_t(a.upper)*.25f;
        const float w=a.seat*.5f,h=a.aim_angle*.1f;
        const float dx=x-cx,dy=y-cy;
        if(std::abs(dx)>=w+radius||std::abs(dy)>=h+radius)continue;
        const float edge_x=std::clamp(dx,-w,w),edge_y=std::clamp(dy,-h,h);
        const float gap_x=dx-edge_x,gap_y=dy-edge_y;
        const float squared=gap_x*gap_x+gap_y*gap_y;
        if(squared>=radius*radius)continue;
#ifdef DRTC_ROAD_BENCH
        if(contacts.evidence)*contacts.evidence|=4u;
#endif
        if(contacts.anchor&&anchored_face(x,y,cx,cy,w,h,radius,*contacts.anchor,prior)){
#ifdef DRTC_ROAD_BENCH
            if(contacts.evidence)*contacts.evidence|=64u;
#endif
            continue;
        }
        float ox,oy;
        if(drawing&&draw_corner(dx,dy,w,h,radius,ox,oy)){
            x=cx+ox;y=cy+oy;rounded=true;
        }else if(squared>0.f){
            const float push=radius/std::sqrt(squared);
            x=cx+edge_x+gap_x*push;y=cy+edge_y+gap_y*push;
        }else if(w-std::abs(dx)<h-std::abs(dy))x=cx+native_sign(dx)*(w+radius);
        else y=cy+native_sign(dy)*(h+radius);
    }
    return rounded;
}
inline bool move_solid(const Scene &scene,float x,float y){
    if(!(x>=0.f)||!(y>=0.f)||x>=8192.f||y>=8192.f)return true;
    return tile_solid(scene,int(x*4.f),int(y*4.f));
}
// The linked destination is the centre of a tile, not a measured host
// position. At a wall opening with one clear neighbour the native mover
// pushes the actor out over several ticks. Let collision do that same work
// during preview. Retain the occupied-cell rule for ambiguous corners.
inline EntryTile preview_entry(const Scene &scene,const MoveState &spawn){
    const auto tile=EntryTile::from_host(scene,spawn);
    if(tile.x<0)return {};
    const int col=tile.x-scene.header.left,row=tile.y-scene.header.top;
    if((col==0&&tile.x>0)||(row==0&&tile.y>0)||
       (col==Columns-1&&tile.x+1<scene.header.room_columns)||
       (row==Rows-1&&tile.y+1<scene.header.room_rows))return tile;
    const int open=int(!move_solid(scene,spawn.x-16.f,spawn.y))+
                   int(!move_solid(scene,spawn.x+16.f,spawn.y))+
                   int(!move_solid(scene,spawn.x,spawn.y-16.f))+
                   int(!move_solid(scene,spawn.x,spawn.y+16.f));
    return open==1?EntryTile{}:tile;
}
// _resolve_pos_dir: square spiral over tile offsets within +-10, nearest free tile centre wins.
// Returns half the step that moves p one pixel inside that tile's near edge.
inline void resolve_pos_dir(const Scene &scene,float px,float py,float &out_x,float &out_y,EntryTile occupied={}){
    float best=1e6f,res_x=0.f,res_y=0.f;
    int x=0,y=0,dx=0,dy=-1;
    for(int left=10000;;){
        if(x>=-10&&x<=10&&y>=-10&&y<=10){
            const float cx=px+float(16*x),cy=py+float(16*y);
            if(!move_solid(scene,cx,cy)||occupied.contains(cx,cy)){
                const float tx=float(int(cx*0.0625f)*16)+8.f,ty=float(int(cy*0.0625f)*16)+8.f;
                const float ddx=tx-px,ddy=ty-py,m=ddx*ddx+ddy*ddy;
                if(m<best){
                    best=m;
                    const float ox=cx-px,oy=cy-py;
                    res_x=0.f;res_y=0.f;
                    if(ox!=0.f){res_x=ddx-8.f*native_sign(ox);res_x+=native_sign(res_x);}
                    if(oy!=0.f){res_y=ddy-8.f*native_sign(oy);res_y+=native_sign(res_y);}
                }
            }
        }
        if(x==y||(x<0&&x==-y)||(x>0&&x==1-y)){const int t=dx;dx=-dy;dy=t;}
        x+=dx;y+=dy;
        if(float(256*(x*x+y*y))>4.f*best||--left==0)break;
    }
    out_x=res_x*0.5f;out_y=res_y*0.5f;
}
// _thing_move for a survivor (pixels, one 60 Hz tick).
inline void native_thing_move(const Scene &scene,MoveState &m,const MoveParams &p,ReplayContacts contacts={}){
    const uint8_t flags=p.flags;
    if(flags&OwnFrozen){m.vx=0.f;m.vy=0.f;}
    float nx=m.x+m.vx,ny=m.y+m.vy;
    if(!(flags&OwnNoCollide)&&move_solid(scene,nx,ny)&&
       !(p.entry.contains(m.x,m.y)&&p.entry.contains(nx,ny))){
        // (A survivor already inside a solid tile is pushed by the same resolve in native code, but that
        // push is overwritten by the move below, so it has no effect on the survivor itself.)
        // When leaving the host-confirmed entry cell, collision can push back
        // toward that cell. The generic solid mask alone can pick a perpendicular exit.
        const EntryTile occupied=p.entry.contains(m.x,m.y)?p.entry:EntryTile{};
        float rx,ry;resolve_pos_dir(scene,nx,ny,rx,ry,occupied);
        if(rx!=0.f||ry!=0.f){
#ifdef DRTC_ROAD_BENCH
        if(contacts.evidence)*contacts.evidence|=8u;
#endif
            nx+=0.5f*rx;ny+=0.5f*ry;
            if(ry!=0.f)m.vy*=-0.25f;
            if(rx!=0.f)m.vx*=-0.25f;
        }
    }
    if(!(flags&OwnNoCollide)&&p.radius>0.f){
        const float intended_x=nx,intended_y=ny;
        clip_prop_overlap(scene,p.radius,nx,ny,contacts,false,&m);
        if((nx!=intended_x||ny!=intended_y)&&move_solid(scene,nx,ny)&&!p.entry.contains(nx,ny)&&!move_solid(scene,m.x,m.y)){nx=m.x;ny=m.y;}
        if((nx-intended_x)*m.vx<0.f)m.vx=0.f;
        if((ny-intended_y)*m.vy<0.f)m.vy=0.f;
    }
    m.x=nx;m.y=ny;
}
// A running chainsaw (OwnChainsaw) with Attack held: _chainsaw_anim, called by _human_do_anim before the
// countdown, sets it to 2, so the survivor is slowed on every such tick and on none after Attack is released.
constexpr int ChainsawSwing=2;
// read_human_input + the swing slowdown + the _human_update velocity step + _thing_move.
// held: the Attack button in this step's input.
inline void native_step(const Scene &scene,MoveState &m,const MoveParams &p,int8_t ix,int8_t iy,bool attack=false,bool held=false,ReplayContacts contacts={}){
    float x=ix/127.f,y=iy/127.f;
    const float mag=std::sqrt(x*x+y*y);
    if(mag>1.f){x/=mag;y/=mag;}
    if(p.flags&OwnInputBlocked){x=0.f;y=0.f;}
    else{
        if(attack)m.swing=SwingTicks;
        if(held&&(p.flags&OwnChainsaw))m.swing=ChainsawSwing;
    }
    if(m.swing>0&&--m.swing>0){m.vx*=p.damp;m.vy*=p.damp;}
    const float ax=(x*0.1f)*p.gain,ay=(y*0.1f)*p.gain;
    m.vx=(m.vx+ax)*p.damp;
    m.vy=(m.vy+ay)*p.damp;
    // Only resist motion into an overlapping crowd. Never push a stationary survivor,
    // add speed, or bypass the tile/prop collision pass. Carrying leaves less clearance.
    if(p.radius>0&&!(p.flags&(OwnNoCollide|OwnFrozen|OwnUnsupported))&&(m.vx||m.vy)){
        const float clearance=p.radius+((p.flags&OwnCarrying)?6.f:4.f);
        float drag=0;
        for(int i=0;i<scene.header.count;i++){
            const auto &a=scene.actors[i];
            const bool teammate=contacts.self&&a.id!=contacts.self&&(a.kind==1||a.kind==4);
            if((a.kind!=2&&!teammate)||a.room!=scene.header.room||std::abs(a.z)>12)continue;
            float cx,cy;contacts.center(a,cx,cy);
            const float dx=cx-m.x,dy=cy-m.y,d2=dx*dx+dy*dy;
            if(dx*m.vx+dy*m.vy<=0||d2>=clearance*clearance)continue;
#ifdef DRTC_ROAD_BENCH
            if(contacts.evidence)*contacts.evidence|=(teammate?2u:1u);
#endif
            drag+=(teammate?.025f:.08f)*(1.f-d2/(clearance*clearance));
            if(drag>=.14f)break;
        }
        const float scale=1.f-std::min(.14f,drag);
        m.vx*=scale;m.vy*=scale;
    }
    native_thing_move(scene,m,p,contacts);
}

struct DrawPosition { float x,y; };
struct OwnPrediction {
    static constexpr int Ring=128;                        // > 2 s of 60 Hz steps
    static constexpr float BlendMs=100.f,SnapPx=32.f,CountPx=0.25f;
    static constexpr int32_t MaxSlip=2;static constexpr uint64_t SlipHoldUs=500000;
    struct Entry { uint32_t seq,step; int8_t x,y; bool attack,held; };  // attack: a predicted swing starts here; held: Attack down
    uint32_t swing_step=0;bool have_swing=false;           // step of the newest acknowledged predicted swing
    Entry ring[Ring]{};
    unsigned head=0,count=0;                              // ring[(head+i)%Ring], oldest first
    MoveState state{};                                    // predicted now (pixels)
    MoveState previous{};
    ContactHistory contacts{};
    uint64_t boundary3=0; // scheduled step boundary in thirds of a microsecond
    MoveParams params{};
    bool valid=false;
    uint32_t epoch=0,generation=0;uint16_t id=0;uint8_t room=0;
    float err_x=0.f,err_y=0.f;uint64_t err_at_us=0;
    // Small residuals can otherwise keep the guest drifting past a confirmed stop.
    static constexpr float RestBlendMs=45.f;
    // Repeated pushes in a crowd can keep restarting a long correction.
    // Catch up sooner on consecutive live anchors, but limit the correction
    // rate on larger offsets and preserve the first anchor after a gap.
    static float correction_ms(float pixels,bool fresh){
        if(!fresh||pixels<=1.f)return BlendMs;
        return std::clamp(std::max(100.f-(pixels-1.f)*18.f,pixels*10.f),65.f,BlendMs);
    }
    float last_host_x=0,last_host_y=0,blend_ms=BlendMs;
    uint64_t last_host_us=0;
    unsigned still_anchors=0;
    // A network pump can deliver several authoritative steps before a
    // single draw. Compare all of them with the preceding pump, never
    // count the intermediate packets as additional frames at rest.
    struct CorrectionBatch {
        uint64_t start=0;
        float host_x=0,host_y=0,offset_x=0,offset_y=0,error=0,vx=0,vy=0;
        unsigned still=0;
        bool fresh=false;
    } batch;
    uint32_t last_moving_step=0;
    static constexpr uint64_t CoastUs=350000; // host stops applying a missing guest's input at 350 ms
    uint64_t last_progress_us=0,last_anchor_us=0,wait_started_us=0;
    uint32_t resume_seq=0;
    uint32_t steps=0,acked_step=0;int8_t acked_x=0,acked_y=0;bool acked_held=false,have_acked=false; // guest step count, newest acked step
    int32_t tick_base=0;bool have_base=false;uint64_t slip_since_us=0;int32_t last_slip=0;
    // During hit pause the world can run while this survivor skips native
    // input ticks. Bound the movement lead at contact until the next ack.
    // This never retires an input or changes the host action clock.
    struct PauseLead {
        uint64_t start=0,last=0;
        uint32_t world=0,native=0,ack=0,last_world=0,last_native=0;
        unsigned limit=0;
        bool fresh(uint64_t now)const{
            return limit&&now>=last&&now-last<=75000&&now-start<=275000;
        }
        void observe(uint64_t now,uint32_t tick,uint32_t input,uint32_t seq,bool hit,int pending){
            if(limit){
                const uint32_t elapsed=tick-world,advanced=input-native;
                // One further native tick can start another freeze without
                // consuming a newer packet. Allow a second tick for playback.
                if(!fresh(now)||seq!=ack||elapsed>16||advanced>2||advanced>elapsed||
                   tick-last_world>16||input-last_native>tick-last_world||
                   (elapsed&&elapsed==advanced)){
                    *this={};
                    return;
                }
                last=now;last_world=tick;last_native=input;
            }else if(hit&&now&&pending>0&&pending<=18){
                *this={now,now,tick,input,seq,tick,input,unsigned(pending)};
            }
        }
    } pause_lead;
    // On entry the world clock can run for many ticks without reading
    // player input. After a vote the same pose can also be sent repeatedly
    // before the first local command is consumed. Neither interval is a
    // backlog of movement to predict when control returns.
    struct EntryHold {
        uint32_t local=0;
        unsigned deferred=0;
        uint64_t last=0;
        uint32_t world=0,native=0,ack=0;
        bool stopped=false,resume=false;
        unsigned limit=Ring;
        bool fresh(uint64_t now)const{return last&&now>=last&&now-last<=75000;}
        void observe(uint64_t now,uint32_t tick,uint32_t input,uint32_t seq,bool blocked,
                     bool can_wait,bool stationary,int pending,uint32_t steps,bool pace){
            const uint32_t elapsed=tick-world,advanced=input-native;
            const bool consecutive=fresh(now)&&elapsed<=6&&advanced<=elapsed;
            const bool still=consecutive&&stationary&&!advanced&&seq==ack&&(elapsed||stopped);
            // A newly attached body can carry a launch velocity while its
            // position is still locked. Wait for the first moving sample.
            stopped=(blocked&&!consecutive)||(still&&(blocked||can_wait));
            // An explicit spawn lock can still move the survivor. Its
            // ordinary recovery must not inherit the stationary vote policy.
            if(blocked||stopped){limit=0;deferred=0;resume=stopped&&!blocked;}
            else if(consecutive&&limit<Ring){
                // A second anchor in one draw can advance both the base
                // and the replay lead with no intervening guest movement.
                // Keep the same target tick in that batch. Always include
                // the latest input. Keep the 12-tick budget for short queues.
                const bool burst=pace&&resume&&deferred==0&&steps==local&&now-last<=4000&&
                    advanced==1&&limit>=2&&limit<10&&pending>=4&&pending<=10&&int(limit)<pending;
                if(burst){--limit;deferred=2;}
                else limit+=advanced;
                // At 450 ms RTT the first 12 native input ticks can still
                // leave 30 commands outstanding. Releasing them all on tick
                // 12 moved the replay target by 17 px in one frame. Pay down
                // a longer queue at the same cadence, at most 36 ticks in
                // total. Only pace replay, never trim commands or delay send.
                const unsigned budget=pace&&pending>12?36u:12u;
                if((!advanced&&elapsed)||limit+deferred>=budget||int(limit)>=pending)limit=Ring;
            }else limit=Ring;
            local=steps;last=now;world=tick;native=input;ack=seq;
        }
    } entry_hold;
    // A ready weapon alone does not prove the survivor is consuming inputs.
    // Keep the press on the wire. Only defer speculative feedback while
    // this particular survivor's native input clock is demonstrably stopped.
    bool waiting_for_control(uint32_t scene_epoch,const Actor &hero,uint64_t now)const{
        return active()&&epoch==scene_epoch&&id==hero.id&&generation==hero.generation&&room==hero.room&&
               entry_hold.fresh(now)&&(entry_hold.stopped||(params.flags&OwnInputBlocked));
    }
    // Statistics (local only).
#ifdef DRTC_ROAD_BENCH
    // Replay mask: crowd, teammate, prop, tile, discontinuity, unsupported, anchored face.
    unsigned replay_contacts=0;float replay_delta=0.f;
    bool unbounded_replay=false,legacy_entry=false,legacy_recovery=false;
    unsigned held_steps=0;
#endif
    unsigned corrections=0,snaps=0,replays=0,slips=0;float last_error_px=0.f,max_blend_px=0.f;

    // Only the main render records this. A chained preview query is read-only.
    DrawPosition last_draw{};
    uint64_t last_draw_us=0;
    struct EntryDraw {
        uint32_t epoch=0,generation=0;
        uint16_t id=0;
        uint8_t room=0;
        int16_t x=0,y=0;
        uint64_t at_us=0;
    } entry_draw;
    void remember_entry_draw(uint32_t shown_epoch,const Actor &drawn,uint64_t now){
        if(valid && epoch==shown_epoch && id==drawn.id && generation==drawn.generation && room!=drawn.room)
            entry_draw={shown_epoch,drawn.generation,drawn.id,drawn.room,drawn.x,drawn.y,now};
    }

    uint32_t history_epoch=0;
    uint8_t history_room=255;
    bool awaiting_vote_pose=false;
    void clear_replay(){
        head=count=0;have_acked=false;have_base=false;slip_since_us=0;last_slip=0;
        have_swing=false;pause_lead={};entry_hold={};boundary3=0;
    }
    void enter_scene(const Scene &scene){
        if(history_epoch==scene.header.epoch && history_room==scene.header.room)return;
        contacts.used=contacts.cursor=0;history_epoch=scene.header.epoch;history_room=scene.header.room;
        clear_replay();awaiting_vote_pose=false;
    }
    // A ballot suspends guest input. Commands from before the vote must
    // neither replay against a resumed pose nor count as a network stall.
    // Keep the displayed survivor, input numbering and last anchor time.
    void pause_for_vote(){
        if(awaiting_vote_pose)return;
        clear_replay();awaiting_vote_pose=true;
        wait_started_us=0;resume_seq=0;
    }
    void reset(){*this={};}
    // A recovery barrier discards queued movement on the host. During
    // the countdown guests draw the held scene, not their predicted pose.
    // Stay on that scene until fresh motion arrives. Preserve statistics
    // across this discontinuity, including any earlier snap evidence.
    void resume_after_hold(){
        const auto prior_snaps=snaps,prior_corrections=corrections,prior_replays=replays,prior_slips=slips;
        const float peak=max_blend_px;
        reset();
        snaps=prior_snaps;corrections=prior_corrections;replays=prior_replays;slips=prior_slips;
        max_blend_px=peak;
    }
    bool active()const{return valid&&!(params.flags&OwnUnsupported);}
    // Visits the recorded inputs of packet `seq` and newer, oldest first. Returns false when none is recorded.
    template<class Visit> bool inputs_from(uint32_t seq,Visit visit)const{
        bool any=false;
        for(unsigned i=0;i<count;++i){
            const auto &e=ring[(head+i)%Ring];
            if(int32_t(e.seq-seq)<0)continue;
            any=true;visit(e.x,e.y);
        }
        return any;
    }
    bool fresh_contact(const Scene &s,uint64_t now)const{
        return last_host_us&&now>=last_host_us&&now-last_host_us<=75000&&
               s.header.epoch==epoch&&s.header.room==room;
    }
    // One local 60 Hz step with the input carried by the MissionInput counter seq. attack: the first step of
    // the packet that carries a swing the guest predicted (the host starts it on the tick that applies it).
    void step(const Scene &scene,int8_t x,int8_t y,uint32_t seq,uint64_t now_us=0,bool attack=false,bool held=false,uint64_t scheduled3=0){
        enter_scene(scene);
        if(count==Ring){head=(head+1)%Ring;--count;}
        ring[(head+count)%Ring]={seq,++steps,x,y,attack,held};++count;
        if(x||y)last_moving_step=steps;
        const bool waiting_for_ack=now_us && last_progress_us && now_us>=last_progress_us+CoastUs;
        if(active() && room==scene.header.room && epoch==scene.header.epoch){
            previous=state;
            boundary3=scheduled3;
            // Record every input above, including turns during a pause.
            if(awaiting_vote_pose)return;
            if(entry_hold.stopped&&entry_hold.fresh(now_us)&&!attack)return;
            // Preserve immediate changes of direction and button presses.
            // Only continuing motion may wait for another fresh anchor.
            if(pause_lead.fresh(now_us)&&count>=2&&!attack&&
               int(count)-last_slip>int(pause_lead.limit)){
                const auto &prior=ring[(head+count-2)%Ring];
                if(prior.x==x&&prior.y==y&&prior.held==held)return;
            }
            const MoveState anchor{last_host_x,last_host_y};
            native_step(scene,state,params,waiting_for_ack?0:x,waiting_for_ack?0:y,attack&&!waiting_for_ack,
                        held&&!waiting_for_ack,{nullptr,id,fresh_contact(scene,now_us)?&anchor:nullptr});
        }
    }
    // The host's state for this survivor after it applied input `ack`, at its running tick count host_ticks
    // (-1: unknown): rebase and replay the newer steps. Returns the correction in pixels (0 when the prediction
    // already matched; 0 on a snap to a new identity). A negative result defers an obsolete anchor.
    // host_swinging: the host's swing countdown was running when it sent this state (PlayerMotion attack bit 1).
    float reconcile(const Scene &scene,const Actor &self,const MoveState &host,MoveParams p,uint32_t ack,uint64_t now_us,
                    int64_t host_ticks=-1,bool host_swinging=false,uint32_t anchor_tick=0,uint8_t countdown=0,uint8_t pause=0){
        const bool same=valid&&epoch==scene.header.epoch&&id==self.id&&generation==self.generation&&room==self.room&&
                        !(params.flags&OwnUnsupported);
        enter_scene(scene);
        // A stalled service can deliver many historical poses in one frame. Their
        // inputs may predate the whole replay ring. Wait for an echo of an input
        // sent by first arrival, while keeping the host's attack acknowledgements live.
        if(same && count>=21 && last_anchor_us && now_us>=last_anchor_us+CoastUs){
            wait_started_us=now_us;
            pause_lead={};
            resume_seq=ring[(head+count-1)%Ring].seq;
        }
        last_anchor_us=now_us;
        if(wait_started_us){
            if(same && !(p.flags&OwnUnsupported) && int32_t(ack-resume_seq)<0){
                if(now_us-wait_started_us<CoastUs)return -1.f;
                // A one-way outage must not leave presentation waiting indefinitely.
                head=count=0;have_acked=false;have_base=false;
            }
            wait_started_us=0;
        }
        if(!same)contacts.used=contacts.cursor=0;
        if(anchor_tick)contacts.observe(scene,host);
        const uint32_t prior_acked=acked_step;
        while(count&&int32_t(ring[head].seq-ack)<=0){
            const auto &e=ring[head];acked_step=e.step;acked_x=e.x;acked_y=e.y;acked_held=e.held;have_acked=true;
            if(e.attack){swing_step=e.step;have_swing=true;}
            head=(head+1)%Ring;--count;
        }
        if(!same||awaiting_vote_pose||prior_acked!=acked_step)last_progress_us=now_us;
        awaiting_vote_pose=false;
        int32_t slip=0;
        if(host_ticks>=0&&have_acked){
            const int32_t offset=int32_t(uint32_t(host_ticks)-acked_step);
            if(!same||!have_base){tick_base=offset;have_base=true;slip_since_us=0;}
            slip=offset-tick_base;
            if(!slip)slip_since_us=0;
            else if(slip>MaxSlip||slip<-MaxSlip||(slip_since_us&&now_us-slip_since_us>=SlipHoldUs)){
                tick_base=offset;slip=0;slip_since_us=0;           // a real shift, not a slip
            }else if(!slip_since_us)slip_since_us=now_us;
        }else have_base=false;
        last_slip=slip;if(slip)++slips;
        if(!same||!have_acked||host_ticks<0||!anchor_tick||
           (p.flags&(OwnInputBlocked|OwnFrozen|OwnUnsupported|OwnChainsaw))
#ifdef DRTC_ROAD_BENCH
           ||unbounded_replay
#endif
        )pause_lead={};
        else pause_lead.observe(now_us,anchor_tick,uint32_t(host_ticks),ack,
                                host_swinging&&countdown==4&&pause>0&&pause<=5,int(count)-slip);
        if(!same)entry_hold={};
        bool pace=true;
#ifdef DRTC_ROAD_BENCH
        pace=!legacy_recovery;
#endif
        // A vote can pause a swing mid-countdown. Before this body's
        // first local acknowledgement, let the stationary input-clock
        // check run even then. Keep ordinary swings and hit pause separate.
        const bool resuming_swing=pace&&countdown&&(!have_acked||entry_hold.limit<Ring);
        if(host_ticks<0||!anchor_tick||(host_swinging&&!resuming_swing)||pause||
           (p.flags&(OwnUnsupported|OwnFrozen|OwnChainsaw))||pause_lead.limit
#ifdef DRTC_ROAD_BENCH
           ||legacy_entry
#endif
        )entry_hold={};
        else entry_hold.observe(now_us,anchor_tick,uint32_t(host_ticks),ack,
                                (p.flags&OwnInputBlocked)!=0,!have_acked,
                                same&&host.x==last_host_x&&host.y==last_host_y,int(count)-slip,steps,pace);
        // The first motion in a new room can replay several inputs at once. If a frame of that
        // room was already drawn, blend from the last position actually displayed in that room.
        const bool drawn_entry=!same && entry_draw.at_us && now_us>=entry_draw.at_us &&
            now_us-entry_draw.at_us<=100000 && entry_draw.epoch==scene.header.epoch &&
            entry_draw.id==self.id && entry_draw.generation==self.generation && entry_draw.room==self.room;
        const float shown_x=drawn_entry?entry_draw.x*.25f:state.x+blend_x(now_us);
        const float shown_y=drawn_entry?entry_draw.y*.25f:state.y+blend_y(now_us);
        entry_draw={};
        MoveState next=host;
        // Use the validated action clock on the same tick as the movement
        // anchor, including remaining hit pause. Estimate only when a
        // legacy/special action reports its running bit without a clock.
        next.swing=0;
        // A running chainsaw ends every tick at 1 while Attack is held: its countdown is never the press's 15.
        if(host_swinging){
            next.swing=1;
            if(countdown&&countdown<=SwingTicks&&!(p.flags&OwnChainsaw))
                next.swing=int(countdown)+(countdown==4?int(std::min<unsigned>(5,pause)):0);
            else if(have_swing&&have_acked&&!(p.flags&OwnChainsaw)){
                const int32_t elapsed=int32_t(acked_step-swing_step)+1+slip;
                if(elapsed>=1&&elapsed<SwingTicks)next.swing=SwingTicks-elapsed;
            }
        }
        // A doorway can span several solid tiles. Only an actual host pose may
        // advance the occupied tile. A walkable cell or a discontinuity ends it.
        if(!same)p.entry=EntryTile::from_host(scene,host);
        else if(params.entry.x>=0){
            const EntryTile current=EntryTile::from_host(scene,host);
            if(current.adjoins(params.entry))p.entry=current;
        }
        params=p;
#ifdef DRTC_ROAD_BENCH
        replay_contacts=(same?0u:16u)|((p.flags&OwnUnsupported)?32u:0u);
#endif
        if(!(p.flags&OwnUnsupported)){
            // Host ahead: it already ran ticks for the oldest unacknowledged steps. Host behind: it will
            // run the acknowledged input again.
            // During a confirmed hold, prefer the newest commands. Slip
            // already accounts for repeated ticks. Never subtract them twice.
            const unsigned limit=pause_lead.limit?pause_lead.limit:entry_hold.limit;
            const int replay_slip=limit<Ring?std::max(int(slip),int(count)-int(limit)):slip;
            const unsigned first=replay_slip>0?std::min<unsigned>(unsigned(replay_slip),count):0;
#ifdef DRTC_ROAD_BENCH
            held_steps=unsigned(replay_slip-slip);
#endif
            ReplayContacts repeated{};
            repeated.anchor=&host;
#ifdef DRTC_ROAD_BENCH
            repeated.evidence=&replay_contacts;
#endif
            for(int32_t k=0;k<-replay_slip;k++)native_step(scene,next,p,acked_x,acked_y,false,acked_held,repeated);
            for(unsigned i=first;i<count;i++){
                const auto &e=ring[(head+i)%Ring];
                const uint32_t tick=anchor_tick+i-first+1;
                const auto *slice=anchor_tick&&int32_t(scene.header.tick-tick)>0?contacts.at(tick):nullptr;
                ReplayContacts sample{slice,self.id,&host};
#ifdef DRTC_ROAD_BENCH
                sample.evidence=&replay_contacts;
#endif
                native_step(scene,next,p,e.x,e.y,e.attack,e.held,sample);
            }
        }
        ++replays;
#ifdef DRTC_ROAD_BENCH
        replay_delta=same?std::hypot(next.x-state.x,next.y-state.y):0.f;
#endif
        const float ex=shown_x-next.x,ey=shown_y-next.y,err=std::sqrt(ex*ex+ey*ey);
        if(!same||!batch.start||now_us<batch.start||now_us-batch.start>4000){
            const bool fresh=same&&last_host_us&&now_us>=last_host_us&&
                now_us-last_host_us>=8000&&now_us-last_host_us<=75000;
            batch={now_us,last_host_x,last_host_y,err_x,err_y,last_error_px,state.vx,state.vy,still_anchors,fresh};
        }
        const bool fresh_pair=batch.fresh;
        const float dx=host.x-batch.host_x,dy=host.y-batch.host_y;
        still_anchors=fresh_pair&&dx*dx+dy*dy<=0.015625f?std::min(3u,batch.still+1):0;
        last_host_x=host.x;last_host_y=host.y;last_host_us=now_us;
        const bool neutral=have_acked && !acked_x && !acked_y && int32_t(acked_step-last_moving_step)>=0;
        blend_ms=still_anchors>=2 && neutral && err<=4.f?RestBlendMs:
            correction_ms(err,fresh_pair&&have_acked&&(acked_x||acked_y)&&batch.error>1.f);
        // During sustained drift spend the residual within roughly two
        // frames, but limit the incremental correction to one pixel/tick
        // for ordinary offsets. Preserve the slower first correction.
        if(fresh_pair&&same&&batch.error>.5f&&err>.5f&&err<=6.f&&have_acked&&
           (acked_x||acked_y)&&batch.offset_x*ex+batch.offset_y*ey>0.f)
            blend_ms=std::min(blend_ms,std::max(36.f,err*16.67f));
        // A host impulse is already included in velocity. Do not add it again
        // or let a long cosmetic offset conceal an authoritative stop.
        if(same&&fresh_pair&&((p.flags&(OwnFrozen|OwnInputBlocked))||
           std::abs(next.vx-batch.vx)+std::abs(next.vy-batch.vy)>2.5f))
            blend_ms=std::min(blend_ms,std::clamp(err*9.f,45.f,85.f));
        // Rebase both ends of the displayed segment. Reconciliation corrects the
        // stepped position, while the sub-tick phase stays continuous.
        previous.x+=next.x-state.x;previous.y+=next.y-state.y;
        state=next;
        epoch=scene.header.epoch;id=self.id;generation=self.generation;room=self.room;valid=true;
        if((!same&&!drawn_entry)||!(err<=SnapPx)||(p.flags&OwnUnsupported)){
            // A new identity, room or epoch, a teleport (> 32 px) or an unpredicted mode: jump to it.
            if((same||drawn_entry)&&!(err<=SnapPx))++snaps;
            boundary3=last_draw_us=0;pause_lead={};
            err_x=err_y=0.f;err_at_us=now_us;batch={};
            last_error_px=(same||drawn_entry)?err:0.f;
            return last_error_px;
        }
        // Keep what is on screen and fade the difference out over BlendMs.
        err_x=ex;err_y=ey;err_at_us=now_us;
        if(err>CountPx){++corrections;max_blend_px=std::max(max_blend_px,err);}
        last_error_px=err;
        return err;
    }
    float fade(uint64_t now_us)const{
        if(now_us<=err_at_us)return 1.f;
        const float t=float(now_us-err_at_us)/1000.f/blend_ms;
        return t>=1.f?0.f:1.f-t;
    }
    float blend_x(uint64_t now_us)const{return err_x*fade(now_us);}
    float blend_y(uint64_t now_us)const{return err_y*fade(now_us);}
    // World pixels. The Actor conversion below packs quarter pixels.
    DrawPosition draw_position(const Actor &raw,uint64_t now_us,const Scene *scene=nullptr
#ifdef DRTC_ROAD_BENCH
                               ,DrawPosition *before=nullptr,DrawPosition *legacy=nullptr
#endif
                               )const{
        const DrawPosition fallback{raw.x*.25f,raw.y*.25f};
        if(!active()||raw.id!=id||raw.generation!=generation||raw.room!=room)return fallback;
        const uint64_t now3=now_us*3;
        const float alpha=boundary3?float(std::min<uint64_t>(now3>boundary3?now3-boundary3:0,50000))/50000.f:1.f;
        const float lag=1.f-alpha;
        float x=(boundary3?state.x+(previous.x-state.x)*lag:state.x)+blend_x(now_us);
        float y=(boundary3?state.y+(previous.y-state.y)*lag:state.y)+blend_y(now_us);
        if(!std::isfinite(x)||!std::isfinite(y))return fallback;
        if(scene&&!(params.flags&OwnNoCollide)){
            const float bx=x,by=y;
            const bool blending=x!=state.x||y!=state.y;
            const MoveState anchor{last_host_x,last_host_y};
            const ReplayContacts contact{nullptr,id,fresh_contact(*scene,now_us)?&anchor:nullptr};
            const bool rounded=clip_prop_overlap(*scene,params.radius,x,y,contact,blending);
            if(rounded){
                // A newly spawned prop or multiple overlapping blockers can
                // force a large step. Never lengthen it to follow the arc.
                float nx=bx,ny=by;
                clip_prop_overlap(*scene,params.radius,nx,ny,contact);
                bool reject=move_solid(*scene,x,y);
                if(last_draw_us&&now_us>last_draw_us&&now_us-last_draw_us<=50000){
                    const float budget=std::max(.5f,float(now_us-last_draw_us)*.00012f);
                    const auto step=[&](float u,float v){
                        return std::hypot(last_draw.x-u,last_draw.y-v);
                    };
                    if(step(x,y)>std::max(budget,step(nx,ny)))reject=true;
                }
                float check_x=x,check_y=y;
                clip_prop_overlap(*scene,params.radius,check_x,check_y,contact);
                if(reject||std::abs(check_x-x)>.001f||std::abs(check_y-y)>.001f){
                    x=nx;y=ny;
                }
            }
#ifdef DRTC_ROAD_BENCH
            if(before&&legacy){
                *before={bx,by};*legacy=*before;
                clip_prop_overlap(*scene,params.radius,legacy->x,legacy->y);
            }
#endif
            // A blend across a tile corner must not place the guest inside a wall.
            if(move_solid(*scene,x,y)&&!params.entry.contains(x,y)&&!move_solid(*scene,state.x,state.y)){
                float u=state.x,v=state.y;
                for(int i=0;i<6;i++){
                    const float mx=(x+u)*.5f,my=(y+v)*.5f;
                    if(move_solid(*scene,mx,my)){x=mx;y=my;}else{u=mx;v=my;}
                }
                x=u;y=v;
            }
        }
        return {std::clamp(x,0.f,8191.75f),std::clamp(y,0.f,8191.75f)};
    }
    Actor draw(const Actor &raw,uint64_t now_us)const{
        const auto pos=draw_position(raw,now_us);
        Actor a=raw;
        a.x=int16_t(pos.x*4.f);
        a.y=int16_t(pos.y*4.f);
        return a;
    }
};

// The replica draws the host's frozen pose during recovery. Settle the
// last predicted drawing onto that pose without stepping the simulation.
struct HoldView {
    DrawPosition shown{};
    uint64_t since=0,last=0,wait_until=0;
    uint32_t epoch=0,generation=0;
    uint16_t id=0;
    uint8_t room=0;
    float radius=0;
    void begin(const OwnPrediction &p,uint64_t now,bool returning=false){
        *this={};
        if(!p.active()||!p.last_draw_us||now<p.last_draw_us||now-p.last_draw_us>50000)return;
        shown=p.last_draw;since=last=p.last_draw_us;
        if(returning)wait_until=now+1000000;
        epoch=p.epoch;generation=p.generation;id=p.id;room=p.room;radius=p.params.radius;
    }
    DrawPosition settle(const Scene &s,const Actor &hero,DrawPosition target,uint64_t now){
        const auto finish=[&](){since=0;return target;};
        if(!since||now<last||now-last>50000||now-since>350000||s.header.spectator||
           epoch!=s.header.epoch||room!=s.header.room||room!=hero.room||id!=hero.id||
           generation!=hero.generation||in_vehicle(hero))return finish();
        const float dx=target.x-shown.x,dy=target.y-shown.y,distance=std::hypot(dx,dy);
        if(!(distance<=24.f))return finish();
        // The returning guest's old frame may be several ticks behind
        // the host. Freeze briefly instead of travelling to it and back.
        // Ready clears this grace interval before the replacement scene.
        if(now<wait_until){since=last=now;return shown;}
        const float step=std::min(1.6f,float(now-last)*.00009f);
        if(distance<=step){
            // Keep the resting point if the authoritative scene changes
            // later during a slow reconnect. No prediction is running.
            since=last=now;shown=target;return target;
        }
        // Reject even a possible wall corner or newly solid prop. The
        // short visual transition must never carry us through a blocker.
        const float left=std::min(target.x,shown.x),right=std::max(target.x,shown.x);
        const float top=std::min(target.y,shown.y),bottom=std::max(target.y,shown.y);
        for(int y=int(top)/16;y<=int(bottom)/16;++y)
            for(int x=int(left)/16;x<=int(right)/16;++x)
                if(tile_solid(s,x*64,y*64))return finish();
        for(unsigned i=0;i<s.header.count;++i){
            const auto &a=s.actors[i];
            if(a.room!=room||!prop_blocks(a))continue;
            const float x=(a.x+int8_t(a.upper))*.25f,y=a.y*.25f;
            if(std::abs(x-std::clamp(x,left,right))<a.seat*.5f+radius&&
               std::abs(y-std::clamp(y,top,bottom))<a.aim_angle*.1f+radius)return finish();
        }
        last=now;shown.x+=dx*(step/distance);shown.y+=dy*(step/distance);
        return shown;
    }
};
}
