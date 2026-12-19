// Built for the verified 32-bit UVULA executable. Only the host runs the
// mission. The guest state has no save, AI, RNG, region scripts or map loader.
#include <cmath>
#include "own_prediction.h"
#include "action_feedback.h"
#include "speculative_room.h"
#include "remote_interpolation.h"
#include "room_wait.h"
#include "resident_room_study.h"
#include "anim_log.h"
#include "guest_anim.h"
namespace shared_drag {static void pip(int,float,float,float);}
namespace mission {
using namespace drmission;
static bool installed,active;
static bool switch_requested;
static Character appearance[4];
struct Resident {uint32_t epoch,generation;Character look;};
static Resident residents[Capacity+1];
static unsigned pet_bank_bodies(unsigned bank){
    if(bank<1||bank>drnet::MaxPetBank)return 0;
    return unsigned(std::max(0,FN(0x489bb0,int,int)(bank)));
}
static bool pet_valid(unsigned bank,unsigned body){return body<pet_bank_bodies(bank);}
static uint32_t epoch,frame,life[Capacity+1];
static int character[4];
static bool roster_started;
static int remote_living=-1;
static uint64_t death_fade_at; // guest: when the host's Activity 7 said its death fade began (0: none); see render()
static bool defeat_siege_caption;
static uint8_t *survivor[4];
struct Watch {uint32_t epoch;uint64_t owner;int seat;};
static Watch watching[4];
static int watched_survivor(int seat);
static int polling_seat;
namespace panel {
static bool opened;
static MenuState view{};
static void reset();
static bool freeze();
static void refresh();
static bool native_menu();
static void refresh_menu();
static bool background;
static int world_buttons(int mode){return background?0:FN(0x4794d0,int,int)(mode);}
static int world_start(int who){return background?0:FN(0x4751a0,int,int)(who);}
static int world_key(int key){return background?0:FN(0x477a90,int,int)(key);}
static void swap_buttons(void*,void*);
static void options_return(int original);
static void open_menu(int);
static bool in_mission(){return state()==0x4d1400||native_menu()||npcdlg::host_viewing();}
static bool receive(Peer&,const drnet::Packet&);
static bool key(int);
static bool install();
static int focus();
static void popup(int);
}
static uint64_t sent_at,sent_at_us,input_at;
static Receiver replica;
static RoomWait room_wait;
static Scene patch_scene{};
static uint32_t visit_frame=0,visit_epoch=0,draw_ticket=0;
// Guest: the current location's terrain (Protocol 27) and the destination window it proved for a door crossing.
static TerrainCache terrain_cache;
static ArrivalLight arrival_light;
static RecoveryLighting recovery_lighting;
static drlight::Receiver live_grid;
static drlight::LiveActivity live_activity;
static bool live_lighting_recent(){
    const uint64_t now=GetTickCount64();
    return live_activity.grid(now)||live_activity.emitters(now);
}
static drlight::Emitters live_emitters{};
static Scene cache_scene{};
static uint32_t cache_ticket=0;
static uint8_t visit_room=0;
static bool replica_view_active();
static bool replica_control();
static Scene outbound;
static PlayerMotion visible_motion;
static CarrierHistory carrier_history;
// Newest motion of the room a speculative crossing committed into, kept for door readiness only (teammates are
// still drawn from visible_motion and the scene, so a late scene keeps feeding remote_player_interp).
static PlayerMotion door_motion;
// The guest's own survivor: native-movement prediction stepped at 60 Hz, rebased on every PlayerMotion.
static OwnPrediction own_prediction;
static HoldView hold_view;
static VoteReturn vote_return;
#ifdef DRTC_ROAD_BENCH
// Same delivered anchors and inputs as the actual predictor, from contact
// through the first resumed acknowledgement. Never used to drive the game.
static OwnPrediction pause_reference;
static bool tracing_pause;
// Compare the same packets and local steps with the previous replay policy.
static OwnPrediction entry_reference;
static bool tracing_entry;
#endif
static uint64_t own_clock3; // guest: next prediction step, in thirds of a microsecond (1/60 s = 50000)
static bool own_predicting();
static bool own_body_dead();
static RemoteInterpolation remote_interpolation;
static RemotePlayerInterp remote_player_interp;
static bool prediction_enabled=true,remote_interp_enabled=true;
struct MotionAnchor { Actor players[4]; PlayerMotion previous; uint64_t last_sent_us=0,ballot_reply_us=0; };
static MotionAnchor anchors[4];
static uint64_t last_motion_us;
static unsigned movement_hz=60,scene_hz=20;
static Input last_input;
static uint8_t latched_buttons,prev_raw_buttons;
static int pending_weapon_steps;
struct PredictedAttack {
    guestanim::LocalAction clock;
    ObservedSwing observed;
    uint8_t next_seq=0,pending_wire_seq=0,active_seq=0,last_started_seq=0,last_acked_seq=0;
    bool ranged=false;
    bool pending_step=false; // the next own-prediction step carries this swing's start
    uint32_t epoch=0;
    // A crossing changes rooms mid-swing. Only the same survivor and equipment may continue it.
    uint32_t generation=0;
    uint16_t id=0,weapon=0;
    uint8_t room=255;
    bool cue=false;
    uint64_t started_ms=0,cooldown_until_ms=0;
    bool hit_checked=false; // the guest ran the game's hit test at countdown 4 (guestanim::swing_lands)
    int held=0;             // and it struck: the swing holds this many ticks, as the host's does
};
static PredictedAttack predicted_attack;
static ActionFeedback feedback;
static CameraOffset camera_offset;
static VehicleView vehicle_view;
static uint32_t pending_interaction_epoch;
static uint8_t pending_interaction_room;
// Native _main_update_camera samples a per-axis offset within the strength
// each tick, multiplying it by .8 until it falls below .05 game pixels.
struct GuestCameraRumble {
    drblood::Mrand random{0x8bfb4269u};
    uint32_t last_tick=0;
    uint8_t attack=0;
    float strength=0.f,x=0.f,y=0.f;
    void advance(uint32_t tick){
        const unsigned elapsed=std::min(tick-last_tick,32u);
        last_tick=tick;
        for(unsigned i=0;i<elapsed;++i){
            if(strength<=.05f){strength=x=y=0.f;return;}
            x=random.frnd(-strength,strength);
            y=random.frnd(-strength,strength);
            strength*=.8f;
        }
    }
    void hit(uint8_t seq){
        if(!seq||seq==attack)return;
        attack=seq;
        advance(*(const uint32_t*)0x530320);
        strength+=2.f;
        if(animlog::enabled()){
            char line[80];snprintf(line,sizeof(line),"test: guest melee camera shake ack %u",seq);log_line(line);
        }
    }
};
static GuestCameraRumble guest_camera_rumble;

static unsigned predicted_swings_started,predicted_swings_confirmed,predicted_swings_cancelled;
static uint64_t edge_refill;
static unsigned edge_credit=5;
static uint64_t last_motion_rx_us,motion_bucket_sec[5];
static uint32_t motion_bucket_max_ms[5];
static uint64_t scene_rate_start_ms;
static unsigned scene_rate_accum,measured_scene_hz;

static uint64_t monotonic_us(){
    static LARGE_INTEGER freq{};
    if(!freq.QuadPart)QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now{};
    if(freq.QuadPart&&QueryPerformanceCounter(&now)){
        return uint64_t(now.QuadPart/freq.QuadPart)*1000000ull+
               uint64_t(now.QuadPart%freq.QuadPart)*1000000ull/uint64_t(freq.QuadPart);
    }
    return GetTickCount64()*1000ull;
}
static uint64_t monotonic_ms(){return monotonic_us()/1000ull;}
static void reset_net_telemetry(){
    last_motion_rx_us=0;memset(motion_bucket_sec,0,sizeof(motion_bucket_sec));
    memset(motion_bucket_max_ms,0,sizeof(motion_bucket_max_ms));
    scene_rate_start_ms=0;scene_rate_accum=0;measured_scene_hz=0;
}
static void record_motion_arrival(uint64_t now_us){
    if(last_motion_rx_us&&now_us>=last_motion_rx_us){
        const uint32_t gap_ms=uint32_t(std::min<uint64_t>((now_us-last_motion_rx_us)/1000ull,9999ull));
        const uint64_t sec=now_us/1000000ull;
        const size_t idx=size_t(sec%5ull);
        if(motion_bucket_sec[idx]!=sec){motion_bucket_sec[idx]=sec;motion_bucket_max_ms[idx]=gap_ms;}
        else if(gap_ms>motion_bucket_max_ms[idx])motion_bucket_max_ms[idx]=gap_ms;
    }
    last_motion_rx_us=now_us;
}
static uint32_t max_motion_gap_5s_ms(uint64_t now_us){
    const uint64_t sec=now_us/1000000ull;
    uint32_t best=0;
    for(int i=0;i<5;i++){
        if(motion_bucket_sec[i]&&sec>=motion_bucket_sec[i]&&sec-motion_bucket_sec[i]<5)
            best=std::max(best,motion_bucket_max_ms[i]);
    }
    if(last_motion_rx_us&&now_us>last_motion_rx_us){
        const uint64_t live_ms=(now_us-last_motion_rx_us)/1000ull;
        if(live_ms<5000ull)best=std::max(best,uint32_t(live_ms));
    }
    return best;
}
static void record_scene_rate(uint64_t now_ms){
    if(!scene_rate_start_ms){scene_rate_start_ms=now_ms;scene_rate_accum=1;return;}
    ++scene_rate_accum;
    const uint64_t el=now_ms-scene_rate_start_ms;
    if(el>=1000){
        measured_scene_hz=unsigned((scene_rate_accum*1000ull+el/2)/el);
        scene_rate_start_ms=now_ms;scene_rate_accum=0;
    }
}

struct PublishedTiles {uint8_t room;int16_t left,top;TileRow rows[Rows];};
static PublishedTiles published_tiles[4];
struct PublishedActors {uint32_t epoch;uint8_t room;uint16_t count;Actor values[Capacity];};
static PublishedActors published_actors[4];
static uint16_t delta_removed[Capacity];
static Actor delta_upserted[Capacity];
static TileRow current_tiles[Rows];
static int sprites(){return FN(0x406960,int,void)();}
static uint16_t actor_equipped_weapon(uint8_t *t){
    if(!t||field(t,0x200))return 0;
    int w=FN(0x45fe70,int,void*)(t);
    return (w>0&&w<weapon_limit&&w<=1025)?uint16_t(w):0;
}
static bool weapon_is_ranged_def(uint16_t wid){
    if(!wid||wid>=unsigned(weapon_limit))return false;
    auto *wdef=FN(0x4be5e0,const uint8_t*,int)(wid);
    return wdef&&FN(0x4c0250,int,const uint8_t*)(wdef)!=0; // _weapon_is_ranged
}
static int16_t pose_tenths(float value){
    return std::isfinite(value)?int16_t(std::lround(std::clamp(value,-3276.f,3276.f)*10.f)):0;
}
// The native update callback is the first entry of the definition's action triplet.
static bool chainsaw_definition(const uint8_t *info){
    return info&&*(const uint32_t*)(info+0x1b8)==0x4bdbd0u;
}
static WeaponPose native_weapon_pose(uint8_t *t,uint16_t weapon){
    WeaponPose p{};
    if(!weapon)return p;
    p.sprite_frame=t[0x20a];p.flags=t[0x208]?2:0;
    const auto *info=FN(0x4be5e0,const uint8_t*,int)(weapon);
    if(!info||(!FN(0x4c0250,int,const uint8_t*)(info)&&!chainsaw_definition(info)))return p;
    p.arm=pose_tenths(std::remainder(*(float*)(t+0x15c)-*(float*)(t+0x164),360.f));
    p.angle=pose_tenths(*(float*)(t+0x218));p.recoil=pose_tenths(*(float*)(t+0x21c));
    p.tilt=int8_t(encode_zombie_tilt(*(float*)(t+0x44)));
    p.flags|=uint8_t(1|(std::clamp(*(int*)(t+0x22c),0,15)<<4));
    return p;
}
static unsigned weapon_cooldown_ms(uint16_t wid){
    if(!wid||wid>=unsigned(weapon_limit))return 250u;
    auto *wdef=FN(0x4be5e0,const uint8_t*,int)(wid);
    if(!wdef)return 250u;
    float f=*(const float*)(wdef+0xd4);
    return std::isfinite(f)?unsigned(std::clamp<int>(int(f*16.67f+0.5f),180,900)):250u;
}
// Where a survivor looks: 0x164, which the human draw reads for left/right, the back view and the swing. Not 0x158
// (where they walk): 0x461e30 turns 0x164 toward a locked target (0x1ec at 0x1f0/0x1f4) and holds it while an
// attack recovers, so the two often differ.
static uint16_t encode_actor_aim(uint8_t *t){
    float deg=*(float*)(t+0x164);
    if(!std::isfinite(deg))return 0;
    int tenths=int(std::lround(deg*10.f));
    return uint16_t(1+((tenths%3600)+3600)%3600);
}

static uint8_t native_hit_pause(const uint8_t *actor,int swing){
    // The melee hit test pauses the swing at countdown 4. Other freezes can
    // belong to unrelated states, such as a survivor being stunned.
    return swing==4?uint8_t(std::min<unsigned>(actor[0x27e],5)):0;
}
static uint8_t host_survivor_attack_bits(uint8_t *t,int seat){
    if(!t)return 0;
    auto *c=FN(0x45c500,uint8_t*,void*)(t);
    bool alive=c&&*(int*)(c+320)>0&&!t[0x64];
    // The context-dependent query can return false in a quiet camp or
    // with an empty inventory. That must not turn the equipped item into
    // a predicted melee attack. The host still resolves every press.
    const auto equipped=actor_equipped_weapon(t);
    const bool ranged=equipped&&weapon_is_ranged_def(equipped);
    // The game's ranged test uses the primary resource (definition +0x140).
    // The adjacent secondary lookup returns zero even for a loaded pistol.
    const bool has_ammo=!ranged||FN(0x45ff00,int,void*)(t)>0;
    // USE_FLAG_SHOOT is a survivor-specific restriction, independent of stock.
    const bool filtered=ranged&&FN(0x45f870,int,uint8_t*,int)(t,0x1000)!=0;
#ifdef DRTC_ROAD_BENCH
    if(seat==1&&animlog::enabled()&&getenv("DRTC_TEST_INTERACT_LOG")&&!field(t,0x200)){
        static int last_w=-1,last_primary=-1,last_secondary=-1;
        const int w=actor_equipped_weapon(t);
        if(w&&weapon_is_ranged_def(uint16_t(w))){
            const int primary=FN(0x45ff00,int,void*)(t),secondary=FN(0x45ffa0,int,void*)(t);
            if(last_w!=w||last_primary!=primary||last_secondary!=secondary){
                animlog::event(animlog::open(save_dir),monotonic_us(),"ranged-ready",
                    int(ranged),primary,secondary);
                last_w=w;last_primary=primary;last_secondary=secondary;
            }
        }
    }
#endif
    const int swing=*(int*)(t+0x22c);
    const bool swinging=swing>0;
    const bool can_atk=cue_ready(alive&&!field(t,0x54)&&!field(t,0x25e),has_ammo,swing,field(t,0x258),filtered,field(t,0x200)!=0);
    uint8_t bits=uint8_t((can_atk?1u:0u)|(swinging?2u:0u)|(ranged?8u:0u));
    if(!ranged&&native_hit_pause(t,swing))bits|=AttackHitPause;
    if(seat>0&&seat<4&&peers[seat-1].last_attack_ack&&peers[seat-1].last_attack_accepted)bits|=4u;
    return bits;
}
static uint8_t *thing(int id){return (uint8_t*)0x9632e0+id*0x304;}
static int seat_of(uint8_t *t){
    for(int i=0;i<4;i++)if(survivor[i]==t)return i;
    return -1;
}
static int vote_buttons(int);
static bool alive_on_team(int id);
// Store the chosen player identity against the campaign character, so changing
// seats or switching controlled bodies cannot transfer another NPC's orders.
static uint64_t follow_player[256];
static void clear_followers(){memset(follow_player,0,sizeof(follow_player));}
static bool field_npc(int id){
    return alive_on_team(id)&&std::find(character,character+4,id)==character+4;
}
static int follow_seat(int id){
    int first=-1;
    for(int i=0;i<4;i++){
        if(!seats[i].id||!survivor[i]||(i&&peers[i-1].session.phase!=drnet::Phase::Ready))continue;
        if(first<0)first=i;
        if(seats[i].id==follow_player[id])return i;
    }
    return first;
}
static int cycle_follower(int id){
    if(!field_npc(id))return 0;
    int current=follow_seat(id);if(current<0)return 0;
    for(int step=1;step<=4;step++){
        int next=(current+step)%4;
        if(!seats[next].id||!survivor[next]||(next&&peers[next-1].session.phase!=drnet::Phase::Ready))continue;
        follow_player[id]=seats[next].id;return 1;
    }
    return 0;
}
static uint8_t *new_actor(int kind){
    auto t=FN(0x452710,uint8_t*,int)(kind);
    if(t){unsigned id=field(t,0);if(id&&id<=Capacity&&!++life[id])++life[id];}
    return t;
}
static int input_poll(int pad,int mode,float *axes){
    if(!polling_seat){
        if(active&&hosting&&(panel::opened||npcdlg::host_viewing()||!survivor[0])){axes[0]=axes[1]=0;return 0;}
        return FN(0x44c9e0,int,int,int,float*)(pad,mode,axes);
    }
    auto &p=peers[polling_seat-1];
    Input v{};
    if(p.connection&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350){
        v=p.input;v.buttons=uint8_t((v.buttons|p.latch.active_buttons)&7);
        p.applied_direction=p.direction_sequence;p.applied_input=p.input_useq;
        if(p.door_tap.active(p.input_ticks)){v.x=p.door_tap.x;v.y=p.door_tap.y;p.applied_input=p.door_tap.useq;}
    }
    axes[0]=v.x/127.f;axes[1]=v.y/127.f;
    return v.buttons;
}
template<class Action> static int with_owner(uint8_t *t,Action action){
    if(!active||!hosting||!t)return action();
    int seat=seat_of(t);
    if(seat<0&&t[2]==1){
        int id=*(int*)(t+0x148);
        if(field_npc(id)){
            seat=follow_seat(id);
            if(seat>=0)field(t,0x2d4)=field(survivor[seat],0); // native .ai.followid
        }
    }
    // Off-camera zombies must see the survivor occupying their own room.
    if(t[2]==2&&survivor[0]&&survivor[0][4]!=t[4]){
        for(int i=1;i<4;i++)if(survivor[i]&&survivor[i][4]==t[4]){seat=i;break;}
    }
    if(seat<1||!seats[seat].id||!survivor[seat])return action();
    auto &leader=*(uint8_t**)0x9e20e8;
    auto &view=*(int*)0x9d6294, &pad=*(int*)0x9e223c;
    auto oldLeader=leader;int oldView=view,oldPad=pad;
    float camera[9];memcpy(camera,(void*)0xa10340,sizeof(camera));
    auto owner=survivor[seat];leader=owner;pad=0;view=owner[4];
    memcpy((void*)0xa10340,owner+0x2c,2*sizeof(float));
    int previousSeat=polling_seat;polling_seat=seat;
    int result=action();
    polling_seat=previousSeat;leader=oldLeader;view=oldView;pad=oldPad;
    memcpy((void*)0xa10340,camera,sizeof(camera));
    return result;
}
// A native CYOA choice executes after the interaction returns. Keep its
// initiating survivor for the lifetime of this dialogue, including result pages.
static int dialogue_seat=-1,dialogue_character;
static uint32_t dialogue_epoch;
static void open_dialogue(uint8_t *target,uint8_t *hero){
    journal::targeted(target,hero);
    const int seat=seat_of(hero);
    if(hosting&&active&&seat>=0&&target&&target[2]==1&&seat_of(target)<0&&npcdlg::is_safe_area()){
        if(npcdlg::interact_safe(seat,target,hero))return;
    }
    with_owner(hero,[&]{FN(0x4555a0,void,uint8_t*,uint8_t*)(target,hero);return 0;});
    dialogue_seat=seat;dialogue_epoch=epoch;
    dialogue_character=*(int*)(hero+0x148);
}
static void host_interact_cyoa(uint8_t *target,uint8_t *hero){
    journal::targeted(target,hero);
    if(hosting&&active&&target&&hero&&target[2]==1&&seat_of(target)<0&&seat_of(hero)==0&&npcdlg::is_safe_area()){
        if(npcdlg::interact_safe(0,target,hero))return;
    }
    FN(0x4555a0,void,uint8_t*,uint8_t*)(target,hero);
}
static void dialogue_choice(void *handler){
    auto execute=[&]{
        journal::choice_start();
        FN(0x48fa50,void,void*)(handler);
        journal::choice_end();
        return 0;
    };
    if(!hosting||!active||dialogue_epoch!=epoch||dialogue_seat<1||dialogue_seat>=4){execute();return;}
    auto hero=survivor[dialogue_seat];
    if(!hero||!seats[dialogue_seat].id||*(int*)(hero+0x148)!=dialogue_character)return;
    int previous=FN(0x47d2e0,int,int)(hero[4]);
    with_owner(hero,execute);
    FN(0x47d2e0,int,int)(previous);
}
// The engine dispatches expired thing timers separately from actor updates.
static int fx_actor_room=-1;
static int thing_timer(uint8_t *t,uint8_t *other,int event,void *handler,int flags){
    const int prev=fx_actor_room;
    if(t&&t[4]<200)fx_actor_room=int(t[4]);
    auto execute=[&]{return FN(0x4525f0,int,uint8_t*,uint8_t*,int,void*,int)(t,other,event,handler,flags);};
    int result=(!t||t[2]!=2)?execute():with_owner(t,[&]{return execute();});
    fx_actor_room=prev;
    return result;
}
static int actor_event(uint8_t *t,int event,void *other){
    const int prev=fx_actor_room;
    if(t&&t[4]<200)fx_actor_room=int(t[4]);
    auto observation=journal::before_actor(t,event);
    const int r=with_owner(t,[&]{return FN(0x4468a0,int,uint8_t*,int,void*)(t,event,other);});
    journal::after_actor(observation);
    fx_actor_room=prev;
    return r;
}
// Death Road Together: each player gets in and out of the car on their own (the game's car menu is only the
// host's). A guest's pick runs the game's own car word as that guest's survivor.
static void as_player(uint8_t *who,const char *script){
    int idx=*(int*)0x9e223c;if(idx<0||idx>3)idx=0;
    auto slot=(uint8_t**)0x9e20e8+idx;auto keep=*slot;
    *slot=who;eval_local(script);*slot=keep;
}
static uint16_t mission_car; // the location's vehicle: a survivor's .inside_id (word 0x54) this mission
static uint32_t mission_car_epoch;
static CarWheelHistory host_wheels;
static uint32_t host_wheel_epoch,host_wheel_generation;
static uint16_t host_wheel_car;
static void capture_car_wheels(){
    if(!mission_car||mission_car_epoch!=epoch)return;
    const auto car=thing(mission_car);
    if(field(car,0)!=mission_car||int8_t(car[0x23a])!=-2){host_wheels={};return;}
    const uint32_t generation=life[mission_car]?life[mission_car]:1;
    if(host_wheel_epoch!=epoch||host_wheel_car!=mission_car||host_wheel_generation!=generation){
        host_wheels={};host_wheel_epoch=epoch;host_wheel_car=mission_car;host_wheel_generation=generation;
    }
    host_wheels.record(*(const uint32_t*)0x7cba40,car_wheel_frame(*(const float*)(car+0x38),*(const int*)(car+0x228)));
}
static bool car_menu_ready(const uint8_t *car){float vx;memcpy(&vx,car+0x38,4);return std::isfinite(vx)&&std::fabs(vx)<=1.f;}
static ArrivalMenu arrival_menus[4];
static uint8_t car_pose(uint8_t *t){
    const unsigned v=field(t,0x54);if(!v)return 0;
    if(v<=Capacity){mission_car=uint16_t(v);mission_car_epoch=epoch;}
    if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl&&v<=Capacity){ // tests only: how the car is drawn
        static uint32_t logged_epoch;auto c=thing(v);
        if(logged_epoch!=epoch){logged_epoch=epoch;char l[160];
            snprintf(l,sizeof(l),"test: car %u kind %d d4=%08x d8=%08x 14c=%u 23a=%d 238=%d",v,c[2],*(uint32_t*)(c+0xd4),
                     *(uint32_t*)(c+0xd8),field(c,0x14c),int(int8_t(c[0x23a])),c[0x238]);log_line(l);}
    }
    uint8_t pose=InVehicle;
    auto car=v<=Capacity?thing(v):nullptr;
    if(car&&field(car,0)==v){
        pose=vehicle_menu_pose(int8_t(car[0x23a]),car_menu_ready(car));
    }
    return pose;
}
static const char *const car_words[CarWords]={"car-get-out","car-start","car-go","car-honk"};
static void car_menu_pick(int seat,int word,bool continuous=false){
    if(seat<1||seat>3||word<0||word>=CarWords)return;
    auto t=survivor[seat];if(!t)return;
    const unsigned v=field(t,0x54);if(!v||v>Capacity)return;
    auto car=thing(v);if(field(car,0)!=v||car[4]!=t[4])return;
    // An in-flight start/go selection can be stale when another rider
    // starts the engine. Only execute a choice still on the live menu.
    const int state=int8_t(car[0x23a]);
    if(vote_showing()||!car_choice_allowed(vehicle_menu_pose(state,car_menu_ready(car)),word))return;
    // Native driveout follows the host's body across updates. Running
    // car-go as a guest alone strands the vehicle beyond the map edge.
    // The host can also be spectating, with no survivor of their own.
    if(word==2){
        const auto host=survivor[0];
        if(!driver_can_depart(character[0]!=0,host&&host[4]==t[4]&&field(host,0x54)==v)){
#ifdef DRTC_ROAD_BENCH
            static uint32_t blocked_epoch;
            if(blocked_epoch!=epoch&&getenv("DRTC_TEST_INTERACT_LOG")){
                blocked_epoch=epoch;log_line("test: waiting for P1 before driveout");
            }
#endif
            return;
        }
    }
    if(word==1||word==2){
        // Collapse bunched input and the reliable leading edge into at most
        // one engine action per seat per native update.
        static uint32_t acted_epoch[4],acted_tick[4];
        const uint32_t tick=*(const uint32_t*)0x7cba40;
        if(acted_epoch[seat]==epoch&&acted_tick[seat]==tick)return;
        acted_epoch[seat]=epoch;acted_tick[seat]=tick;
    }
    as_player(t,car_words[word]);
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_INTERACT_LOG")){
        char msg[88];snprintf(msg,sizeof(msg),"test: ignition %d -> %d word %d",state,int(int8_t(car[0x23a])),word);log_line(msg);
    }
#endif
    if(!continuous){
        char l[64];snprintf(l,sizeof(l),"P%d car menu: %s",seat+1,car_words[word]);log_line(l);
    }
}
#ifdef DRTC_ROAD_BENCH
// Exercise the actual host menu words, without injecting desktop keys,
// setting the ignition state, ending the mission or overriding the vote.
static uint32_t bench_departing,bench_regroup;
static road_bench::ExitCase bench_exit_case(){
    static const auto mode=getenv("DRTC_FAKE_STEAM")?
        road_bench::exit_case(getenv("DRTC_TEST_EXIT_CHOICES")):road_bench::ExitCase::Default;
    return mode;
}
static void bench_host_drive(){
    static const bool enabled=getenv("DRTC_TEST_HOST_DRIVE")&&getenv("DRTC_FAKE_STEAM");
    if(!enabled||!active||!hosting)return;
    static uint32_t visit;
    static uint64_t start,at;
    static int last;
    const uint64_t now=GetTickCount64();
    if(!visit){visit=epoch;start=now;last=-1;}
    if(visit!=epoch||bench_departing==epoch||now<start+7500||now>start+(bench_exit_case()==road_bench::ExitCase::Spare?140000:19500)||now<at||hold_since||
       vote_showing()||panel::freeze()||panel::opened||npcdlg::host_viewing())return;
    if(getenv("DRTC_TEST_RELEASE_DRIVE")&&now>=start+16400&&now<start+17500)return;
    auto t=survivor[0];
    if(!t||t!=*(uint8_t**)0x9e20e8||FN(0x45c800,int,const void*)(t)<=0)return;
    const unsigned id=field(t,0x54);
    if(!id||id>Capacity)return;
    auto car=thing(id);
    if(field(car,0)!=id||t[4]!=car[4]||!car_menu_ready(car))return;
    const int state=int8_t(car[0x23a]);
    if(state!=0&&state!=1&&state!=3)return;
    const int word=state==1?2:1;
    at=now+16;
    if(last!=word){
        log_line(word==2?"test: P1 car menu: car-go":"test: P1 car menu: car-start");
        last=word;
    }
    eval_local(car_words[word]);
}
#endif
// A guest's Use next to the location's car gets them in, as the game's own interaction does for the host.
static bool get_in_car(int seat,uint8_t *t){
    if(field(t,0x54)||!mission_car||mission_car_epoch!=epoch)return false;
    auto car=thing(mission_car);
    if(field(car,0)!=mission_car||car[4]!=t[4]||!car_menu_ready(car))return false;
    const float dx=*(float*)(car+0x2c)-*(float*)(t+0x2c),dy=*(float*)(car+0x30)-*(float*)(t+0x30);
    if(dx*dx+dy*dy>=40.f*40.f)return false;
    as_player(t,"mission.vehicle@ cyoa-car");
    char l[48];snprintf(l,sizeof(l),"P%d got in the car",seat+1);log_line(l);
    return true;
}
// Tests only. DRTC_TEST_GUEST_DROPS="script|script|...": every 8 s in a mission, the host runs the next
// script as P2's survivor (so `player` is P2), e.g. "pistol player .pos lt .pos!" drops a pistol at their feet.
// DRTC_TEST_INTERACT_LOG: the host logs P2's presses and every change to what P2 holds or carries.
#ifdef DRTC_ROAD_BENCH
template<bool Follow=false> static void test_route_input(uint8_t *hero,Input *intent=nullptr);
static uint32_t walk_epoch,entry_epoch;
static float entry_x,walk_y;
static uint64_t walk_started;
static bool test_walk_exit(){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_HOST_WALK_EXIT");
    return enabled;
}
static void test_trunk(){
    static uint32_t recorded;
    static int snapshots;
    if(!epoch||recorded==epoch||snapshots>=2||!survivor[0]||!alive_on_team(character[0])||
       !getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_TRUNK_TRACE")||vote_showing())return;
    recorded=epoch;
    if(test_walk_exit()&&survivor[0][4]==1){
        entry_epoch=epoch;
        entry_x=*(float*)(survivor[0]+0x2c);
    }
    // Only team and trunk rows. Never call dumpgame (it changes the event timer).
    eval_local(++snapshots==1?
        "filesave{ save-start dumpteam dumploot dumpweapons strbuf@ \"qa-trunk-before.txt\" $swrite save-end }":
        "filesave{ save-start dumpteam dumploot dumpweapons strbuf@ \"qa-trunk-after.txt\" $swrite save-end }");
    log_line(snapshots==1?"test: trunk before":"test: trunk after");
}
#endif
static void test_guest_items(int seat,uint8_t *t,unsigned pressed){
    if(static const bool dl=getenv("DRTC_TEST_DOOR_LOG")!=nullptr;dl&&seat>=1&&seat<4){
        static int last_room[4]={-1,-1,-1,-1};
        if(t[4]!=last_room[seat]){
            char l[92];snprintf(l,sizeof(l),"test: host P%d room %d -> %d at %llu",seat+1,last_room[seat],t[4],(unsigned long long)GetTickCount64());
            log_line(l);last_room[seat]=t[4];
        }
    }
    static const char *drops=getenv("DRTC_TEST_GUEST_DROPS");
    static const bool log=getenv("DRTC_TEST_INTERACT_LOG")!=nullptr;
#ifdef DRTC_ROAD_BENCH
    // Exercise the selected native exit choice only after a real crossing.
    // Avoid deferred script polls after the mission dictionary is unloaded.
    static const auto split=road_bench::split_exit(getenv("DRTC_TEST_INDOOR_SPLIT"));
    if(seat==1&&hosting&&getenv("DRTC_FAKE_STEAM")&&!getenv("DRTC_TEST_ROUTE_PAIR")&&!getenv("DRTC_TEST_TRAIL")&&
       split!=road_bench::SplitExit::Off){
        static uint32_t visit;
        static uint64_t apart;
        static bool prompted;
        if(visit!=epoch){visit=epoch;apart=0;prompted=false;}
        auto host=survivor[0];
        if(!host||host==t||survivor[seat]!=t||character[0]==character[seat]||
           !alive_on_team(character[0])||!alive_on_team(character[seat])||
           host[4]!=1||t[4]<=1||field(host,0x54)||field(t,0x54)||vote_showing()){
            apart=0;
        }else if(!prompted){
            const uint64_t tick=GetTickCount64();
            if(!apart)apart=tick;
            if(tick-apart>=120){
                prompted=true;
                as_player(t,"\"QA-P2\" player .character@ .name!");
                log_line("test: indoor split P1 in first room and P2 away");
                if(test_walk_exit()){
                    // In the sewer and garage controls the native exit object
                    // is placed up the entry aisle. Never move either survivor.
                    walk_y=split==road_bench::SplitExit::Indoor?1.f:-1.f;
                    walk_epoch=epoch;walk_started=GetTickCount64();
                    log_line("test: walk to exit armed");
                    return;
                }
                const char *choice=split==road_bench::SplitExit::Sewer?"cyoa{ cyoa-exit-ladder }":
                    split==road_bench::SplitExit::Garage?"map{ roomgen{ cyoa{ leaveonfoot } } }":
                    "mission{ cyoa-leave-location }";
                as_player(host,choice);
            }
        }
    }
    // Return missing guests after a Stay ballot in a disposable camp.
    if(seat>=2&&seat<4&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CAR_REJOIN")){
        static uint32_t seen[4];
        static uint64_t due[4];
        if(seen[seat]!=epoch){seen[seat]=epoch;due[seat]=GetTickCount64()+17500;}
        if(due[seat]&&GetTickCount64()>=due[seat]&&!vote_showing()&&!field(t,0x54)){
            due[seat]=0;as_player(t,"mission.vehicle@ player .enter");
        }
    }
#endif
    int test_seat=1;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")){
        const char *slot=getenv("DRTC_TEST_DROP_SEAT");
        if(slot&&(*slot=='3'||*slot=='4')&&!slot[1])test_seat=*slot-'1';
    }
#endif
    if(seat!=test_seat||(!drops&&!log))return;
    const uint64_t now=GetTickCount64();
    static uint32_t seen_epoch;static uint64_t next_drop;static const char *cursor;
    if(seen_epoch!=epoch){seen_epoch=epoch;next_drop=now+6000;cursor=drops;}
    bool due=now>=next_drop;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_BALLOT_PRESS")&&cursor==drops)
        due=peers[0].input_ticks>=430;
    // B3 setup is external to the game. Do not replace the survivor's
    // equipment while native input is applying or a swing is in flight.
    if(due&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_STABLE_LOADOUT")&&
       ((peers[test_seat-1].latch.active_buttons&1u)||peers[test_seat-1].eval_attack_seq||*(int*)(t+0x22c)>0))
        due=false;
#endif
    if(drops&&cursor&&*cursor&&due&&!field(t,0x54)){
        const char *end=strchr(cursor,'|');size_t n=end?size_t(end-cursor):strlen(cursor);
        char script[256];snprintf(script,sizeof(script),"%.*s",int(std::min<size_t>(n,255)),cursor);
        cursor=end?end+1:cursor+n;next_drop=now+8000;
        as_player(t,script);
        char l[300];snprintf(l,sizeof(l),"test: dropped for P%d: %s",test_seat+1,script);log_line(l);
    }
    if(!log)return;
    struct Snap{uint16_t weapon;int loot[8];};
    static Snap last{};static bool have;
    Snap s{};s.weapon=actor_equipped_weapon(t);
    for(int k=0;k<8;k++)s.loot[k]=FN(0x45c530,int,uint8_t*,int)(t,k);
    if(pressed&6){char l[64];snprintf(l,sizeof(l),"test: P%d pressed %s",test_seat+1,pressed&4?"Use":"button 2");log_line(l);}
    if(have&&memcmp(&s,&last,sizeof(s))){
        char l[200];snprintf(l,sizeof(l),"test: P%d now holds weapon %u, loot %d %d %d %d %d %d %d %d",test_seat+1,s.weapon,
                             s.loot[0],s.loot[1],s.loot[2],s.loot[3],s.loot[4],s.loot[5],s.loot[6],s.loot[7]);
        log_line(l);
    }
    last=s;have=true;
}
// Players' own survivors don't copy their leader in and out of the car (the follower logic, 0x4694a0: a
// follower gets in when its leader is in, out when it's out). Bots still do.
extern "C" int __cdecl dr_player_survivor(uint8_t *t){return active&&hosting&&t&&seat_of(t)>=0;}
__attribute__((naked)) static void follow_car_stub(){
    __asm__ volatile(
        "push %eax\n push %ecx\n push %edx\n push %edx\n call _dr_player_survivor\n add $4,%esp\n"
        "test %eax,%eax\n pop %edx\n pop %ecx\n pop %eax\n jnz 1f\n push $0x4694a0\n ret\n 1: ret\n");
}
static uint8_t *dialogue_target(uint8_t *hero){
    auto target=FN(0x45b9b0,uint8_t*,uint8_t*,int)(hero,8);
    if(target&&target[4]==hero[4])return target;
    // The local player has a native interaction cursor. Find a guest's
    // nearby resident using the same game-owned distance and activity checks.
    float nearest=16.f*16.f;
    target=nullptr;
    for(int id=1;id<=Capacity;id++){
        auto npc=thing(id);
        const uint32_t gen=life[id]?life[id]:1u;
        const bool has_cyoa=*(void**)(npc+0x94)!=nullptr||npcdlg::has_session(epoch,uint16_t(id),gen);
        if(field(npc,0)!=id||npc[2]!=1||npc[4]!=hero[4]||seat_of(npc)>=0||!has_cyoa)continue;
        float dx=*(float*)(npc+0x2c)-*(float*)(hero+0x2c),dy=*(float*)(npc+0x30)-*(float*)(hero+0x30);
        float distance=dx*dx+dy*dy;
        bool touching=distance<=100.f&&
            int(*(float*)(npc+0x2c)/16)==int(*(float*)(hero+0x2c)/16)&&
            int(*(float*)(npc+0x30)/16)==int(*(float*)(hero+0x30)/16);
        if(distance<=nearest&&(touching||FN(0x45b800,int,void*,void*,int,int)(hero,npc,8,0))){
            target=npc;nearest=distance;
        }
    }
    if(target||!active||!hosting||seat_of(hero)<1||field(hero,0x54)||field(hero,0x200))return target;
    // The native lookup only checks a cached cursor. Off-camera guests
    // can stand beside a spare car without ever receiving that cursor.
    // Never replace a resident or a native selection. Require a live
    // scripted vehicle and the game's own reach and motion checks.
    nearest=40.f*40.f;
    for(int id=1;id<=Capacity;++id){
        auto car=thing(id);
        if(field(car,0)!=id||car[2]!=3||car[3]!=3||car[4]!=hero[4]||
           (mission_car_epoch==epoch&&mission_car==id)||field(car,0x54)||
           !*(void**)(car+0x94)||hidden_prop(car[0x13],*(float*)(car+0xcc)))continue;
        const float dx=*(float*)(car+0x2c)-*(float*)(hero+0x2c);
        const float dy=*(float*)(car+0x30)-*(float*)(hero+0x30);
        const float distance=dx*dx+dy*dy;
        if(distance<nearest&&FN(0x45b800,int,void*,void*,int,int)(hero,car,8,0)){
            target=car;nearest=distance;
        }
    }
    return target;
}
static int dry_gun(uint8_t *t){
    if(!t||t[2]!=1||t[0x64]||field(t,0x54)||field(t,0x25e)||FN(0x45c800,int,const void*)(t)<=0)return 0;
    const auto w=actor_equipped_weapon(t);
    if(!weapon_is_ranged_def(w)||FN(0x45ff00,int,void*)(t)>0)return 0;
    int k=FN(0x4be5e0,const uint8_t*,int)(w)[0x140];
    return k>=4&&k<=6?k:0; // bullets, rifle shells and shotgun shells
}
// Both native P1 and the remote playback path call this on the Use edge.
// Only the host resolves the nearest eligible teammate and changes reserves.
static bool give_ammo(int seat,uint8_t *t){
    if(!journal::authority()||!journal::in_field()||!party_active||hold_since||vote_showing()||seat<0||seat>=4||
       (!journal::solo()&&!seats[seat].id)||journal::actor(seat)!=t||t[0x64]||t[4]>=200||field(t,0x200)||
       field(t,0x54)||field(t,0x25e)||FN(0x45c800,int,const void*)(t)<=0||
       (panel::view.opened&(1u<<seat))||npcdlg::seat_viewing(seat))return false;
    auto from=FN(0x45c500,uint8_t*,void*)(t);
    if(!from)return false;
    int *debit=nullptr,*credit=nullptr;
    float best=24.f*24.f;
    for(int i=0;i<4;i++){
        auto u=journal::actor(i);
        if(i==seat||(!journal::solo()&&!seats[i].id)||!u||u==t||t[4]!=u[4])continue;
        float dx=*(float*)(t+0x2c)-*(float*)(u+0x2c),dy=*(float*)(t+0x30)-*(float*)(u+0x30);
        float d=dx*dx+dy*dy;
        if(!(d<=best))continue;
        int k=dry_gun(u);if(!k)continue;
        auto to=FN(0x45c500,uint8_t*,void*)(u);
        if(!to||to==from)continue;
        auto a=(int*)(from+0x288)+k,b=(int*)(to+0x288)+k;
        if(*a<=0||*a>65535||*b!=0)continue;
        best=d;debit=a;credit=b;
    }
    if(!credit)return false;
    int amount=int(drjournal::share(*debit));*debit-=amount;*credit+=amount;
    if(seat>=0&&seat<4&&journal::book.score[seat].gifts!=UINT32_MAX)++journal::book.score[seat].gifts;

    *(uint32_t*)(t+0x270)=0;
    return true;
}
static void read_human_input(uint8_t *t){
    int seat=active&&hosting?seat_of(t):-1;
#ifdef DRTC_ROAD_BENCH
    if(seat>=0&&seat<4&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FUEL_LOG")){
        static uint32_t visit[4];static int previous[4];
        const int gas=FN(0x45c530,int,uint8_t*,int)(t,2);
        if(visit[seat]!=epoch||previous[seat]!=gas){
            char message[80];snprintf(message,sizeof(message),"test: fuel P%d epoch %u amount %d",seat+1,epoch,gas);
            log_line(message);previous[seat]=gas;visit[seat]=epoch;
        }
    }
#endif
    if(seat<1||!seats[seat].id){
        FN(0x45ea80,void,uint8_t*)(t);
#ifdef DRTC_ROAD_BENCH
        if(journal::solo()&&journal::actor(0)==t&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SOLO_SEARCH")){
            static uint64_t due;
            if(!field(t,0x54)&&GetTickCount64()>=due){
                due=GetTickCount64()+1100;
                *(uint32_t*)(t+0x260)|=4;
            }
        }
#endif
#ifdef DRTC_ROAD_BENCH
        if(seat==0&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TEAM_AMMO")){
            static uint64_t ready_at;
            auto other=survivor[1];
            if(other&&dry_gun(other)&&!field(t,0x54)&&other[4]==t[4]&&!ready_at){
                ready_at=GetTickCount64()+3500;
                auto c=FN(0x45c500,uint8_t*,void*)(t);
                ((int*)(c+0x288))[dry_gun(other)]=9;
                log_line("test: team empty gun");
            }
            if(ready_at&&GetTickCount64()>=ready_at&&other&&dry_gun(other)){
                ready_at=UINT64_MAX;
                int k=dry_gun(other);
                auto a=(int*)(FN(0x45c500,uint8_t*,void*)(t)+0x288)+k;
                auto b=(int*)(FN(0x45c500,uint8_t*,void*)(other)+0x288)+k;
                const bool ok=give_ammo(seat,t);
                char line[120];snprintf(line,sizeof(line),"test: team give %d ammo %d %d %d second %d",
                   ok,k,*a,*b,give_ammo(seat,t));log_line(line);
            }
        }
#endif
        if((seat==0||(journal::solo()&&journal::actor(0)==t))&&(field(t,0x260)&4)&&!(field(t,0x264)&4)&&give_ammo(0,t))return;
#ifdef DRTC_ROAD_BENCH
        if(seat==0&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROUTE"))test_route_input(t);
        if(seat==0&&walk_epoch&&walk_epoch==epoch&&entry_epoch==epoch&&test_walk_exit()){
            const auto elapsed=GetTickCount64()-walk_started;
            if(vote_showing()||t[4]!=1||elapsed>=4000)walk_epoch=0;
            else{
                // Track the entry column even when crowd contact displaced P1.
                // Steer through the same movement fields without changing position.
                const float dx=entry_x-*(float*)(t+0x2c);
                const float x=std::abs(dx)>4.f?(dx>0.f?1.f:-1.f):0.f;
                const float y=x==0.f?walk_y:0.f;
                *(float*)(t+0x16c)=x;*(float*)(t+0x170)=y;
                *(float*)(t+0x158)=FN(0x41d4e0,float,float,float)(x,y);
                // Native input ran before this injected Use. Arm its interaction
                // mask on each edge, just as a remote Use does, and only accept
                // the game-selected target in the current room.
                const bool use=walk_y<0.f&&elapsed%200<80;
                *(uint32_t*)(t+0x260)=use?4:0;
                if(use&&!(field(t,0x264)&4)){
                    *(uint32_t*)(t+0x270)=0x8000a1feu;
                    *(uint32_t*)(t+0x274)=*(uint32_t*)0x530320;
                    auto target=FN(0x45b9b0,uint8_t*,uint8_t*,int)(t,8);
                    if(target&&target[4]==t[4]&&*(void**)(target+0x94)){
                        *(uint32_t*)(t+0x270)=0;
                        log_line("test: walker used native exit target");
                        open_dialogue(target,t);
                    }
                }
            }
        }
#endif
        return;
    }
    // Human input can take the follower-AI branch even inside a player
    // update. Supply the same bounded intent fields consumed by human_update.
    auto &p=peers[seat-1];Input v{};
    // A door intent belongs to the input packet that carried it and drives every tick that input drives, as the
    // guest's prediction steps it: consumed on the first tick only, a survivor a fraction of a pixel short of
    // reach never crossed when the next packet reversed. The next packet replaces it; permits() ages it out.
    DoorIntent door=p.pending_door;uint32_t door_ack=p.door_ack;
    ++p.input_ticks; // one native input tick for this guest's survivor (sent in PlayerMotion.own.ticks)
    if(!(panel::view.opened&(1u<<seat))&&!npcdlg::seat_viewing(seat)&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350){
        v=p.input;
        uint32_t ack=p.input_useq,dir=p.direction_sequence;
        if(!door.id&&(!p.door_tap.useq||p.door_tap.used))p.playback.poll(v,ack,dir,p.latch.active_buttons);
        v.buttons=p.latch.poll_tick_buttons(v.buttons);
        if(uint8_t aseq=p.latch.consume_attack_seq()){
            if(v.buttons&1){
                p.eval_attack_seq=aseq;p.eval_prev_258=field(t,0x258);p.eval_prev_22c=*(int*)(t+0x22c);
                const unsigned actor=field(t,0);
                p.evaluation={epoch,actor<=Capacity?life[actor]:0,*(const uint32_t*)0x7cba40,
                              p.input_ticks,uint16_t(actor),actor_equipped_weapon(t),t[4],GetTickCount64()};
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled())
                    animlog::event(animlog::open(save_dir),monotonic_us(),"host-edge",
                                   ((seat+1)<<8)|aseq,int(p.evaluation.world),p.eval_prev_258);
#endif
            }else{
                p.eval_attack_seq=0;p.last_attack_ack=aseq;p.last_attack_accepted=false;
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "edge-filtered",((seat+1)<<8)|aseq,epoch,0);
#endif
            }
        }
        if(ack){p.applied_direction=dir;p.applied_input=ack;}
        if(p.door_tap.useq && !p.door_tap.used && p.door_tap.door.room!=t[4])p.door_tap={}; // already crossed
        if(p.door_tap.take(p.input_ticks)){
            v.x=p.door_tap.x;v.y=p.door_tap.y;door=p.door_tap.door;door_ack=p.door_tap.ack;p.applied_input=p.door_tap.useq;
        }
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"input-apply",epoch,p.applied_input,seat);
        // A paired route starts the same follower before the first ballot.
        // Supply axes and Use only, retaining native collision and room checks.
        static const bool paired=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROUTE_PAIR");
        if(seat==1&&epoch&&(bench_regroup==epoch||paired)&&!p.input_barrier&&getenv("DRTC_TEST_ROUTE"))
            test_route_input<true>(t,&v);
#endif
        p.attack_wait={}; // input read this tick
    }else{
        p.door_tap={};
        p.attack_wait={};
        if(uint8_t aseq=p.latch.consume_attack_seq()){
            p.eval_attack_seq=0;p.last_attack_ack=aseq;p.last_attack_accepted=false;
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "edge-inactive",((seat+1)<<8)|aseq,epoch,0);
#endif
        }
        p.playback={};p.seen_delay_ms=0;p.latch.clear_presses(); // stale input (no packet for 350 ms) or this seat's menu is open
    }
#ifdef DRTC_ROAD_BENCH
    if(seat==1&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS")&&!field(t,0x54)){
        static uint64_t start;
        if(!start)start=GetTickCount64();
        auto now=GetTickCount64()-start;
        v.buttons=(now%1200<90)?4:0;
    }
#endif
    memcpy(t+0x174,t+0x16c,8);memcpy(t+0x264,t+0x260,4);
    *(uint32_t*)(t+0x260)=v.buttons;
    float x=v.x/127.f,y=v.y/127.f,mag=std::sqrt(x*x+y*y);
    if(mag>1){x/=mag;y/=mag;}
#ifdef DRTC_ROAD_BENCH
    // IM rows use epoch, seat, room, id, generation, world tick, input tick and ack.
    // I samples the start of a native input step, H its outgoing anchor, G the guest rebase.
    if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")){
        const unsigned id=field(t,0);
        if(id&&id<=Capacity)if(auto log=animlog::open(save_dir))
            fprintf(log,"IM,I,%llu,%u,%d,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f,%d,%d,%u,%u,%u\n",
                (unsigned long long)monotonic_us(),epoch,seat,unsigned(t[4]),id,life[id]?life[id]:1u,
                *(const uint32_t*)0x7cba40,unsigned(p.input_ticks),p.applied_input,
                *(float*)(t+0x2c),*(float*)(t+0x30),*(float*)(t+0x38),*(float*)(t+0x3c),
                int(v.x),int(v.y),unsigned(t[0x27e]),unsigned(field(t,0x25e)),unsigned(t[0xe]));
    }
#endif
    *(float*)(t+0x16c)=x;*(float*)(t+0x170)=y;t[0x90]=0;
    if(x||y)*(float*)(t+0x158)=FN(0x41d4e0,float,float,float)(x,y);
    // Native Use is bit 4. The current target contributes its eligible flags
    // during human_update, and the native handler consumes exactly one item.
    const auto pressed=v.buttons&~*(uint32_t*)(t+0x264);
    const bool interact=(pressed&4)!=0;
#ifdef DRTC_ROAD_BENCH
    if(seat==1&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_PROP_INPUT")&&animlog::enabled()){
        // 0x200 is the owner's full carried id. The object's inside-id
        // field is not the carrier, and the actor log stores only a byte.
        static uint32_t visit,held_id,held_gen;
        if(visit!=epoch){visit=epoch;held_id=held_gen=0;}
        const unsigned id=field(t,0x200);
        const unsigned gen=id&&id<=Capacity?(life[id]?life[id]:1u):0;
        auto log=animlog::open(save_dir);
        const auto when=monotonic_us();
        if(id!=held_id||gen!=held_gen){
            if(held_id)animlog::event(log,when,"chair-detach",int(held_id),int(held_gen),int(id));
            if(gen)animlog::event(log,when,"chair-attach",int(id),int(gen),int(field(t,0)));
            held_id=id;held_gen=gen;
        }
        if(gen&&(pressed&3))animlog::event(log,when,"chair-read",int(id),int(gen),int(pressed&3));
    }
#endif
    test_guest_items(seat,t,pressed);
    if(interact&&(give_ammo(seat,t)||get_in_car(seat,t)))return;
    if(interact){
        *(uint32_t*)(t+0x270)=0x8000a1feu;
        *(uint32_t*)(t+0x274)=*(uint32_t*)0x530320;
        if(auto target=dialogue_target(t)){
            *(uint32_t*)(t+0x270)=0;
            open_dialogue(target,t);
            return;
        }
    }
    if(pressed&2){int flag=field(t,0x200)?0x4000:1;
        FN(0x45e770,int,uint8_t*,int,int)(t,flag,0);*(int*)(t+0x270)=flag;}
    if((x||y)&&!t[0x64]){
        // Only consider the tile in touching distance in the direction of
        // travel. The host resolves its link, door state and destination.
        int tx=int(std::floor((*(float*)(t+0x2c)+x*10)/16)),
                  ty=int(std::floor((*(float*)(t+0x30)+y*10)/16));
        int old=FN(0x47d2e0,int,int)(t[4]);
        const int width=FN(0x47d580,int,void)(),height=FN(0x47d590,int,void)();
        const unsigned id=field(t,0);
        bool requested=false;
        if(id && id<=Capacity && !t[0xe] && !field(t,0x25e) && !field(t,0x54) && !hold_since && !p.input_barrier && !vote_showing() &&
           p.door_visit.permits(door,v.epoch,door_ack,uint16_t(id),life[id]?life[id]:1,t[4],width,height,GetTickCount64()-p.input_at)){
            auto candidate=FN(0x47d730,uint8_t*,int,int)(door.x,door.y);
            if(candidate && can_enter_link(candidate[0],int8_t(candidate[0xe8])) &&
               toward_door(x,y,candidate[0xfb]&3) &&
               touches_door(*(float*)(t+0x2c),*(float*)(t+0x30),x,y,door.x,door.y,16.f)){
                tx=door.x;ty=door.y;requested=true;
            }
        }
#ifdef DRTC_ROAD_BENCH
        if(door.id&&getenv("DRTC_TEST_DOOR_LOG")&&animlog::enabled()){
            if(auto *log=animlog::open(save_dir))
                fprintf(log,"DOR,%llu,%d,%u,%u,%u,%u,%.2f,%.2f,%d,%d,%d\n",
                    (unsigned long long)monotonic_us(),int(seat),unsigned(p.applied_input),unsigned(t[4]),
                    unsigned(door.x),unsigned(door.y),*(float*)(t+0x2c),*(float*)(t+0x30),int(v.x),int(v.y),int(requested));
        }
#endif
        if(tx>=0&&ty>=0&&tx<width&&ty<height){
            auto tile=FN(0x47d730,uint8_t*,int,int)(tx,ty);
            if(tile[0]==15||tile[0]==16){
                auto dir=(float*)0x4d6e60+2*(tile[0xfb]&3);
                if(dir[0]*x+dir[1]*y>.5f){
                    if(tile[0]==16&&tile[0xe8]==1){
                        if(interact){*(uint32_t*)(t+0x270)=0;
                            FN(0x4683e0,int,uint8_t*,void*,int,int)(t,tile,tx,ty);}
                    }else if(can_enter_link(tile[0],int8_t(tile[0xe8]))){
                        {
                            if(requested){
                                p.door_visit.used=true;
                            }
                            with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,tx,ty);});
                        }
                    }
                }
            }
        }
        FN(0x47d2e0,int,int)(old);
    }
}
static int follow_link(uint8_t *t,void *tile,int x,int y){
    const int result=with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,x,y);});
    return result;
}
// The stock siege script uses msgtickxy with a fixed flashing caption. Capture
// its lifetime without sending native particle state or arbitrary script text.
static char siege_caption[]="\xf9" "SIEGE!";
static uint32_t siege_caption_epoch;
static const uint8_t *siege_caption_particle;
static bool native_siege_caption_live(){
    const auto *p=siege_caption_particle;
    return p&&siege_caption_epoch==epoch&&*(const uint32_t*)(p+0xd4)==0x4464b0&&
        *(const uint32_t*)(p+0xd8)==0x44a520&&*(const int*)(p+0xbc)>0&&
        *(const int*)(p+0x70)==int(sizeof(siege_caption)-1)&&
        *(const char* const*)(p+0xdc)&&!strcmp(*(const char* const*)(p+0xdc),siege_caption);
}
static uint8_t *host_xy_message(const char *text,float x,float y,int ticks){
    auto *particle=FN(0x44f810,uint8_t*,const char*,float,float,int)(text,x,y,ticks);
    if(hosting&&active&&text&&ticks>0&&ticks<=60&&!strcmp(text,siege_caption)){
        constexpr uintptr_t pool=0x6e3de0, stride=0xe8;
        const uintptr_t offset=uintptr_t(particle)-pool;
        if(offset<1024*stride&&offset%stride==0){
            siege_caption_epoch=epoch;siege_caption_particle=particle;
        }
    }
    return particle;
}
static void (*native_mission_render)();
static void draw_net_debug_overlay();
static void draw_ping_indicator(bool field);
// Capture only the sprite submissions of the native combat callbacks. The
// guest receives render values and never runs a particle or weapon update.
static void set_position(double x,double y,double scale);
namespace fx {
struct EventMotion { uint32_t event,tick;int8_t vx,vy; };
static EventMotion motion[4][drfx::FrameCap];
static constexpr unsigned RawCap=128;
static drfx::Sprite raw[RawCap];
static unsigned raw_count;
static uint64_t captured_seq;
static drfx::Buffer buffer,prefix;
static uint32_t prefix_frame;
static drfx::Emitters emitters;
static uint64_t play_at;
static uint32_t allocation,active_event;
static unsigned ordinal;
static uint32_t next_event(){
    allocation=(allocation+1)&0xffffffu;
    if(!allocation)allocation=1;
    return allocation<<8;
}
constexpr unsigned PoolSlots=1024;
constexpr uintptr_t PoolBase=0x6e3de0u;
constexpr unsigned PoolStride=0xe8u;
constexpr int GuestPoolLimit=900;
static drfx::RoomTable rooms;
static unsigned kind,layer,source_sprite;
static bool emit_shadow;
static uint32_t cur_upd,cur_draw;
static unsigned uncaptured_count;
static uint64_t uncaptured_keys[48];
static uint8_t capture_room;
static double root_x,root_y,world_x,world_y;
static bool capturing,headless;
static uint8_t slot_room[PoolSlots];
static uint32_t slot_epoch[PoolSlots],slot_event[PoolSlots];
static void begin_event(int slot){
    if(slot>=0&&slot<PoolSlots){
        if(!slot_event[slot])slot_event[slot]=next_event();
        active_event=slot_event[slot];
    }else active_event=next_event();
    ordinal=0;
}
static int effective_room(){
    if(fx_actor_room>=0&&fx_actor_room<200)return fx_actor_room;
    return FN(0x47d310,int,void)();
}
static void reset_host(){
    rooms.reset();raw_count=0;capturing=false;headless=false;
    memset(slot_epoch,0,sizeof(slot_epoch));memset(slot_event,0,sizeof(slot_event));
}
static int slot_of(const uint8_t *p){
    const uintptr_t addr=reinterpret_cast<uintptr_t>(p);
    if(addr<PoolBase)return -1;
    const uintptr_t off=addr-PoolBase;
    if(off>=PoolSlots*PoolStride||off%PoolStride!=0)return -1;
    return int(off/PoolStride);
}
static unsigned classify(const uint8_t *p,uintptr_t draw,uintptr_t update){
    unsigned kind=0;
    if(draw==0x45a000)kind=drfx::Swoosh;
    else if(draw==0x41f860&&update==0x4bd2e0)kind=drfx::Gun;
    else if((draw==0x41f860||draw==0x41f810)&&(update==0x4bd340||update==0x4bd3a0))kind=drfx::Trail;
    else if(draw==0x45a110&&update==0x4bd3a0)kind=drfx::Trail;
    else if((draw==0x4a0440||draw==0x4a04e0)&&update==0x41eec0)kind=drfx::Burst;
    else if(draw==0x44a410&&(update==0x41ed20||update==0x44fdd0))kind=drfx::Burst;
    else if(draw==0x41f860&&update==0x41ed20)kind=drfx::Smoke;
    else if(draw==0x41f810&&update==0x41ed20){
        // Exclude FireSmoke puffs (already replicated by Type::FireSmoke: base+0x2c, fade_in 15, fade_out 90).
        const int base=*(const int*)0x86c88c;
        const bool fire_smoke=base>0&&*(const int*)(p+0x78)==base+drfire::SmokeSprite&&
            *(const int*)(p+0xc8)==drfire::SmokeFadeIn&&*(const int*)(p+0xcc)==drfire::SmokeLife;
        if(!fire_smoke)kind=drfx::Smoke;
    }
    else if(draw==0x45a110&&(update==0x45a720||update==0x4c0e80))kind=drfx::Impact;
    else if(draw==0x4c0780&&update==0x4c0e80)kind=drfx::Gib;
    else if((draw==0x44a180||draw==0x44a2a0)&&update==0x4473b0)kind=drfx::Debris;
    return kind;
}
static uint8_t *alloc_slot_tagged(){
    auto *p=FN(0x41efc0,uint8_t*,void)();
    const int slot=slot_of(p);
    if(slot>=0){
        slot_event[slot]=next_event();
        const int active_room=effective_room();
        if(hosting&&active&&epoch&&active_room>=0&&active_room<200){
            slot_room[slot]=uint8_t(active_room);
            slot_epoch[slot]=epoch;
        }else slot_epoch[slot]=0;
    }
    return p;
}
// Replacement for 0x44e080 (particle_alloc): keeps exact native host camera check, and during a multiplayer
// host mission also admits particles visible to any connected guest (in another room or far across a large
// outdoor room). Slot room tagging happens at 0x41f8c0 (alloc_slot_tagged) so direct 0x41f8c0 callers are covered too.
static uint8_t *alloc_particle(float x,float y,int p_layer,int cull){
    const int active_room=effective_room();
    const int host_room=*(const int*)0x9d6294;
    const float half_w=float(*(const int*)0x86c940)*.5f+48.f;
    const float half_h=float(*(const int*)0x86c93c)*.5f+48.f;
    const float cam_x=*(const float*)0xa10340,cam_y=*(const float*)0xa10344;
    bool allow=(active_room==host_room)&&(!cull||(std::isfinite(x)&&std::isfinite(y)&&
                fabsf(x-cam_x)<=half_w&&fabsf(y-cam_y)<=half_h));
    if(!allow&&hosting&&active&&epoch&&active_room>=0&&active_room<200&&*(const int*)0x6e3dc0<GuestPoolLimit){
        drfx::ViewerBox boxes[4]{};
        unsigned box_count=0;
        for(int seat=1;seat<4;seat++){
            const auto &p=peers[seat-1];
            if(p.session.phase!=drnet::Phase::Ready||!p.has_view)continue;
            if(auto *t=survivor[seat];t&&t[4]<200){
                boxes[box_count++]={t[4],*(const float*)(t+0x2c),*(const float*)(t+0x30),320.f,220.f};
            }else if(published_actors[seat].epoch==epoch&&published_actors[seat].room<200){
                boxes[box_count++]={published_actors[seat].room,0.f,0.f,1e9f,1e9f};
            }
        }
        allow=drfx::in_any_view(uint8_t(active_room),x,y,cull!=0,boxes,box_count);
    }
    if(!allow)return (uint8_t*)0x7cbc60;
    auto *p=FN(0x41f8c0,uint8_t*,float,float,int)(x,y,p_layer);
    *(int*)(p+0x80)=1;
    *(int*)(p+0x78)=*(const int*)0x86c88c;
    return p;
}
// Runs p->update(p) inside the particle's own room so off-camera guest particles never collide with or
// stamp decals onto the host's room.
__attribute__((regparm(1))) static void update_particle(uint8_t *p){
    const auto fn=*(const uintptr_t*)(p+0xd4);
    if(!fn)return;
    int prev=-1;
    if(hosting&&active&&epoch){
        const int slot=slot_of(p);
        if(slot>=0&&slot_epoch[slot]==epoch&&slot_room[slot]<200){
            const int cur=FN(0x47d310,int,void)();
            if(int(slot_room[slot])!=cur)prev=FN(0x47d2e0,int,int)(slot_room[slot]);
        }
    }
    FN(fn,void,uint8_t*)(p);
    if(prev>=0)FN(0x47d2e0,int,int)(prev);
}
static void draw_particle(uint8_t *p){
    if(!headless&&hosting&&active&&epoch){
        const int slot=slot_of(p);
        const int host_room=*(const int*)0x9d6294;
        if(slot>=0&&slot_epoch[slot]==epoch&&host_room>=0&&host_room<200&&slot_room[slot]!=uint8_t(host_room))return;
    }
    const auto draw=*(const uintptr_t*)(p+0xd8),update=*(const uintptr_t*)(p+0xd4);
    // _exit_draw belongs to a local HUD, never to the shared particle stream.
    if(lobby_id&&hosting&&active&&epoch&&draw==0x45a5f0)return;
    layer=p[0xe4]==255?0:p[0xe4];kind=0;emit_shadow=false;
    cur_upd=uint32_t(update);cur_draw=uint32_t(draw);
    if(capturing&&layer<=3){
        begin_event(slot_of(p));kind=classify(p,draw,update);
        emit_shadow=kind==drfx::Debris&&draw==0x44a2a0;
    }
    if(kind){
        source_sprite=*(const unsigned*)(p+0x78);
        root_x=*(const double*)0x4d10c0;root_y=*(const double*)0x4d10c8;
        world_x=*(const float*)(p+0x14);world_y=*(const float*)(p+0x18);
    }else if(capturing&&animlog::enabled()&&uncaptured_count<48&&update!=0x446e50u&&update!=0x445620u){
        // Tests only: bounded census of native particle callbacks outside CombatFx (deduplicated per frame).
        const unsigned sp=*(const unsigned*)(p+0x78);
        const float px=*(const float*)(p+0x14),py=*(const float*)(p+0x18);
        const auto tile=[](float v){return uint64_t(std::isfinite(v)&&fabsf(v)<8192.f?int(v/16.f)&0xff:0);};
        const uint64_t key=(uint64_t(cur_upd)<<32)^uint64_t(cur_draw)^(uint64_t(sp&0xfff)<<12)^(uint64_t(layer&7)<<24)^
                           (tile(px)<<28)^(tile(py)<<36);
        bool seen=false;for(unsigned i=0;i<uncaptured_count;i++)if(uncaptured_keys[i]==key){seen=true;break;}
        if(!seen){
            uncaptured_keys[uncaptured_count++]=key;
            animlog::fx_row(animlog::open(save_dir),'H',monotonic_us(),epoch,capture_room,0,sp,layer,layer,
                            px,py,0,256,256,cur_upd,cur_draw,0);
        }
    }
    FN(draw,void,uint8_t*)(p);kind=0;
}
static unsigned resolve_atlas_id(uintptr_t address,uintptr_t primary,uintptr_t secondary,unsigned limit){
    for(uintptr_t atlas:{primary,secondary}){
        if(atlas&&address>=atlas&&(address-atlas)%32==0){
            const unsigned id=unsigned((address-atlas)/32);
            if(id&&id<limit)return id;
        }
    }
    return 0;
}
template<uintptr_t Native> static void plot(void *sprite,int flip,int blend){
    if(kind&&raw_count<RawCap&&flip>=0&&flip<=1&&blend>=0&&blend<=1){
        const auto address=reinterpret_cast<uintptr_t>(sprite);
        const auto atlas_a=*(const uintptr_t*)0x86ca3c,atlas_b=*(const uintptr_t*)0x6e3dc4;
        const auto *t=(const double*)0x4d10c0;
        const double scale=*(const float*)0x4d14ac;
        const double x=world_x+(t[0]-root_x)/scale,y=world_y+(root_y-t[1])/scale;
        const unsigned limit=unsigned(sprites());
        // The scripted 3-D burst draws and cropped debris draws pass a stack copy of their atlas entry.
        const bool stack_copy=(Native==0x47c460)||((Native==0x47a720)&&kind==drfx::Burst&&!resolve_atlas_id(address,atlas_a,atlas_b,limit));
        const unsigned id=stack_copy?source_sprite:
            resolve_atlas_id(address,Native==0x406460?atlas_b:atlas_a,Native==0x406460?atlas_a:atlas_b,limit);
        if(id&&id<limit&&
           x>=-8191.&&x<=8191.&&y>=-8191.&&y<=8191.&&std::isfinite(t[5])&&
           std::abs(t[3]/scale)<=32.&&std::abs(t[4]/scale)<=32.){
            drfx::Sprite s{};
            s.id=uint16_t(id);s.x=int16_t(std::lround(x*4));s.y=int16_t(std::lround(y*4));
            s.angle=int16_t(std::lround(std::remainder(t[5],360.)*10));
            s.sx=int16_t(std::lround(t[3]/scale*256));s.sy=int16_t(std::lround(t[4]/scale*256));
            bool crop_ok=true;bool cropped=false;
            if(Native==0x47c460){
                const auto *base=atlas_a?(const uint8_t*)(atlas_a+32*id):nullptr;
                const auto *sp=(const uint8_t*)sprite;
                if(!base||!sp)crop_ok=false;
                else{
                    const int bu=*(const uint16_t*)(base+0),bv=*(const uint16_t*)(base+2);
                    const int bw=*(const uint16_t*)(base+4),bh=*(const uint16_t*)(base+6);
                    const int su=*(const uint16_t*)(sp+0),sv=*(const uint16_t*)(sp+2);
                    const int sw=*(const uint16_t*)(sp+4),sh=*(const uint16_t*)(sp+6);
                    if(bw<=0||bh<=0||sw<=0||sh<=0)crop_ok=false;
                    else{
                        const int dx=std::clamp(su-bu,0,std::min(254,bw-1));
                        const int dy=std::clamp(sv-bv,0,std::min(254,bh-1));
                        const int cw=std::clamp(sw,1,std::min(255-dx,bw-dx));
                        const int ch=std::clamp(sh,1,std::min(255-dy,bh-dy));
                        s.cx=uint8_t(dx);s.cy=uint8_t(dy);s.cw=uint8_t(cw);s.ch=uint8_t(ch);
                        cropped=true;
                    }
                }
            }
            if(crop_ok&&s.sx&&s.sy){
                s.kind=uint8_t(kind);s.set_flags(uint8_t(layer),uint8_t(flip),uint8_t(blend),cropped,cropped&&emit_shadow);
                const auto *rgb=(const float*)0x4d1110;
                for(unsigned i=0;i<4;i++)s.rgba[i]=std::isfinite(rgb[i])?uint8_t(std::clamp(rgb[i],0.f,1.f)*255.f+.5f):0;
                s.event=active_event|(++ordinal);
                raw[raw_count++]=s;
                if(animlog::enabled())
                    animlog::fx_row(animlog::open(save_dir),'H',monotonic_us(),epoch,capture_room,s.kind,s.id,
                                    s.layer(),s.layer(),s.x*.25f,s.y*.25f,s.angle,s.sx,s.sy,cur_upd,cur_draw,1,uint16_t(captured_seq+1));
            }
        }
    }
    if(!headless)FN(Native,void,void*,int,int)(sprite,flip,blend);
}
static void finalize_capture(drfx::RoomCapture &dst){
    dst.tick=*(const uint32_t*)0x7cba40;
    for(unsigned prio=0;prio<=3&&dst.count<drfx::FrameCap;prio++){
        for(unsigned i=0;i<raw_count&&dst.count<drfx::FrameCap;i++)
            if(drfx::kind_priority(raw[i].kind)==prio)dst.sprites[dst.count++]=raw[i];
    }
}
static void capture_offscreen_room(uint32_t want_epoch,uint8_t room){
    auto *dst=rooms.begin_room(want_epoch,room);
    if(!dst)return;
    const int n=*(const int*)0x6e3dc0;
    if(n<=0)return;
    const double scale=*(const float*)0x4d14ac;
    if(!(scale>0.))return;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
    raw_count=0;headless=true;capturing=true;capture_room=room;
    const int previous_room=FN(0x47d2e0,int,int)(room);
    const auto *order=(const unsigned*)0x6e2dc0;
    const int limit=std::min<int>(n,int(PoolSlots));
    for(int i=0;i<limit&&raw_count<RawCap;i++){
        const unsigned slot=order[i];
        if(slot>=PoolSlots||slot_epoch[slot]!=want_epoch||slot_room[slot]!=room)continue;
        auto *p=(uint8_t*)PoolBase+slot*PoolStride;
        const auto draw=*(const uintptr_t*)(p+0xd8),update=*(const uintptr_t*)(p+0xd4);
        if(!draw||!update)continue;
        if(*(const int*)(p+0xb8)>0)continue;
        const unsigned l=p[0xe4]==255?0:p[0xe4];
        const unsigned k=l<=3?classify(p,draw,update):0;
        if(!k)continue;
        set_position(0.,0.,scale);
        const auto *start_rgba=(const float*)(p+0x84),*end_rgba=(const float*)(p+0xa4);
        float rgba[4]{start_rgba[0],start_rgba[1],start_rgba[2],start_rgba[3]};
        if(*(const int*)(p+0xb4)!=0){
            const int life=*(const int*)(p+0xbc),max_life=*(const int*)(p+0xc4);
            const float t=max_life>0?float(life)/float(max_life):1.f,inv=1.f-t;
            for(int c=0;c<4;c++)rgba[c]=start_rgba[c]*t+end_rgba[c]*inv;
        }
        FN(0x409d20,void,float,float,float,float)(rgba[0],rgba[1],rgba[2],rgba[3]);
        FN(0x409bb0,void,double)(*(const float*)(p+0x38));
        begin_event(int(slot));layer=l;kind=k;emit_shadow=k==drfx::Debris&&draw==0x44a2a0;
        cur_upd=uint32_t(update);cur_draw=uint32_t(draw);
        source_sprite=*(const unsigned*)(p+0x78);
        root_x=*(const double*)0x4d10c0;root_y=*(const double*)0x4d10c8;
        world_x=*(const float*)(p+0x14);world_y=*(const float*)(p+0x18);
        FN(draw,void,uint8_t*)(p);
        kind=0;
    }
    capturing=false;headless=false;
    FN(0x47d2e0,int,int)(previous_room);
    finalize_capture(*dst);
    memcpy((void*)0x4d10c0,turtle,96);
}
static bool patch_bytes(uintptr_t addr,const uint8_t *expected,size_t len,uint8_t op,uintptr_t target){
    auto *site=(uint8_t*)addr;
    if(memcmp(site,expected,len))return false;
    DWORD old;
    if(!VirtualProtect(site,len,PAGE_EXECUTE_READWRITE,&old))return false;
    const auto rel=uint32_t(target-addr-5);
    site[0]=op;memcpy(site+1,&rel,4);
    for(size_t i=5;i<len;i++)site[i]=0x90;
    FlushInstructionCache(GetCurrentProcess(),site,len);
    DWORD ignored;VirtualProtect(site,len,old,&ignored);
    return true;
}
static bool dispatch_installed=false;
static bool hook_dispatch(){
    const uint8_t draw_exp[]={0xff,0x96,0xb8,0x3e,0x6e,0x00};
    const uint8_t slot_exp[]={0xe8,0xfb,0xf6,0xff,0xff};
    const uint8_t alloc_exp[]={0x56,0x53,0x83,0xec,0x24};
    const uint8_t upd_exp[]={0x89,0x04,0x24,0xff,0xd7};
    bool ok=patch_bytes(0x41f41b,draw_exp,sizeof(draw_exp),0xe8,uintptr_t(draw_particle));
    if(!patch_bytes(0x41f8c0,slot_exp,sizeof(slot_exp),0xe8,uintptr_t(alloc_slot_tagged)))
        log_line("Split-room particle slot hook unavailable.");
    if(!patch_bytes(0x44e080,alloc_exp,sizeof(alloc_exp),0xe9,uintptr_t(alloc_particle)))
        log_line("Split-room particle alloc hook unavailable.");
    if(!patch_bytes(0x41f254,upd_exp,sizeof(upd_exp),0xe8,uintptr_t(update_particle)))
        log_line("Split-room particle update hook unavailable.");
    dispatch_installed=ok;
    return ok;
}
static void draw_layer(unsigned layer,float ox,float oy,float scale,unsigned pass_layer){
    emitters.render(play_at,layer,[&](const drfx::Sprite &s,const drfx::Sprite &origin,uint16_t seq){
        auto *sprite=FN(0x406930,uint8_t*,int)(s.id);
        if(!sprite||!*(void**)(sprite+0x1c))return;
        set_position(ox+s.x*.25f*scale,oy+s.y*.25f*scale,scale);
        FN(0x409c60,void,double)(s.angle*.1);
        FN(0x409d00,void,double)(scale*s.sx/256.);
        FN(0x409d10,void,double)(scale*s.sy/256.);
        FN(0x409d20,void,float,float,float,float)(s.rgba[0]/255.f,s.rgba[1]/255.f,s.rgba[2]/255.f,s.rgba[3]/255.f);
        if(s.cropped()){
            const uint16_t aw=*(const uint16_t*)(sprite+4),ah=*(const uint16_t*)(sprite+6);
            if(unsigned(s.cx)+unsigned(s.cw)>aw||unsigned(s.cy)+unsigned(s.ch)>ah)return;
            uint8_t copy[32];memcpy(copy,sprite,32);
            *(uint16_t*)(copy+0)=uint16_t(*(const uint16_t*)(copy+0)+s.cx);
            *(uint16_t*)(copy+2)=uint16_t(*(const uint16_t*)(copy+2)+s.cy);
            *(uint16_t*)(copy+4)=s.cw;
            *(uint16_t*)(copy+6)=s.ch;
            if(s.shadow()){
                set_position(ox+s.x*.25f*scale,oy+(s.y*.25f+1.f)*scale,scale);
                FN(0x409c60,void,double)(s.angle*.1);
                FN(0x409d00,void,double)(scale*s.sx/256.);
                FN(0x409d10,void,double)(scale*s.sy/256.);
                FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,(s.rgba[3]/255.f)*.4f);
                FN(0x406570,void,void*,int,int)(copy,s.flip(),s.blend());
                set_position(ox+s.x*.25f*scale,oy+s.y*.25f*scale,scale);
                FN(0x409c60,void,double)(s.angle*.1);
                FN(0x409d00,void,double)(scale*s.sx/256.);
                FN(0x409d10,void,double)(scale*s.sy/256.);
                FN(0x409d20,void,float,float,float,float)(s.rgba[0]/255.f,s.rgba[1]/255.f,s.rgba[2]/255.f,s.rgba[3]/255.f);
            }
            FN(0x406570,void,void*,int,int)(copy,s.flip(),s.blend());
        }else{
            FN(0x406460,void,void*,int,int)(sprite,s.flip(),s.blend());
        }
        if(animlog::enabled()){
            auto *log=animlog::open(save_dir);const auto at=monotonic_us();
            animlog::event(log,at,"combat-fx-draw",s.kind,s.id,s.layer());
#ifdef DRTC_ROAD_BENCH
            if(log)fprintf(log,"Y,%llu,%u,%u,%u,%u,%u\n",(unsigned long long)at,
                           emitters.epoch,emitters.room,seq,s.event,s.kind);
#endif
            // Pair the emitted sprite with its exact source. Log displacement separately.
            if(s.x!=origin.x||s.y!=origin.y)animlog::event(log,at,"fx-step",s.kind,int(s.x)-origin.x,int(s.y)-origin.y);
            animlog::fx_row(log,'G',at,emitters.epoch,emitters.room,s.kind,s.id,s.layer(),pass_layer,
                            origin.x*.25f,origin.y*.25f,s.angle,s.sx,s.sy,0,0,1,seq);
        }
    });
    set_position(ox,oy,scale);
}
}
static void draw_host_exit();
#ifdef DRTC_ROAD_BENCH
// Fake Steam only. Compare the same mission at normal speed, 30 renders/s, then normal
// again. Do not change native tick frequency or the transport clock.
static void bench_render_rate(){
    static const bool enabled=getenv("DRTC_TEST_RENDER_30")&&getenv("DRTC_FAKE_STEAM");
    if(!enabled||!hosting||!active||!epoch)return;
    static uint32_t mission;
    static uint64_t start,due;
    uint64_t now=monotonic_us();
    if(mission!=epoch){mission=epoch;start=now;due=0;}
    const bool capped=now-start>=12000000&&now-start<27000000;
    if(capped){
        if(!due||now>due+33333)due=now;
        while(now<due){Sleep(1);now=monotonic_us();}
        due+=33333;
    }
    if(animlog::enabled())animlog::event(animlog::open(save_dir),now,"host-render",capped,*(const uint32_t*)0x7cba40);
}
#endif
static void send_fx();
static drlight::GloomBridge room_gloom;
static float display_gloom(){
    const float raw=*(float*)0x9d62c0;
    if(!hosting||!active||!epoch)return raw;
    const int room=*(int*)0x9d6294;
    bool split=false;
    for(unsigned seat=0;seat<4;seat++)
        if(seats[seat].id&&survivor[seat]&&survivor[seat][4]!=room)split=true;
    return room_gloom.sample(epoch,*(const uint32_t*)0x7cba40,*(int*)0x9d62cc!=0,
                             split&&room>0&&room<200,raw);
}
static void host_mission_render(){
#ifdef DRTC_ROAD_BENCH
    bench_render_rate();
#endif
    const int room=*(const int*)0x9d6294;
    fx::rooms.reset();
    fx::headless=false;
    auto *const captured=(hosting&&active&&epoch&&room>=0&&room<200)?fx::rooms.begin_room(epoch,uint8_t(room)):nullptr;
    fx::raw_count=0;
    fx::capturing=captured!=nullptr;
    fx::uncaptured_count=0;fx::capture_room=uint8_t(room);
    // Use the same presentation sample that goes on the terrain lane.
    // Restore the engine value before simulation or script callbacks resume.
    auto& gloom=*(float*)0x9d62c0;
    const float original=gloom,shown=display_gloom();
    const bool bridge=shown!=original&&original==5.f;
    if(bridge)gloom=shown;
    if(native_mission_render)native_mission_render();
    if(bridge&&gloom==shown)gloom=original;
    fx::capturing=false;
    if(captured)fx::finalize_capture(*captured);
    if(hosting&&active&&epoch){
        uint8_t extra[3]{};
        unsigned extra_n=0;
        for(int seat=1;seat<4;seat++){
            const auto &p=peers[seat-1];
            const auto &view=published_actors[seat];
            if(p.session.phase!=drnet::Phase::Ready||!p.has_view||view.epoch!=epoch||view.room>=200)continue;
            if(int(view.room)==room)continue;
            if(std::find(extra,extra+extra_n,view.room)==extra+extra_n)extra[extra_n++]=view.room;
        }
        for(unsigned i=0;i<extra_n;i++)fx::capture_offscreen_room(epoch,extra[i]);
        ++fx::captured_seq;
        // Submit the complete capture before presenting the window. Waiting
        // for the next pump adds the entire present stall on a busy host.
        // send_fx deduplicates by capture sequence, including the pump fallback.
        if(lobby_id&&party_active&&(in_shared_run||town_session)&&!run_ending&&
           !hold_since&&!vote_showing()&&panel::in_mission()&&!panel::freeze())
            send_fx();
    }
    const bool local_exit=hosting&&active&&epoch&&fx::dispatch_installed;
    if(lobby_id && (net_debug_overlay || ping_enabled || local_exit)){
        uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
        if(local_exit){
            draw_host_exit();
            const float scale=*(float*)0x4d14ac;
            const float x=FN(0x404e00,float,void)()*.5f-*(float*)0xa10340*scale;
            const float y=FN(0x404e20,float,void)()*.5f-*(float*)0xa10344*scale;
            const int room=*(int*)0x9d6294;
            journal::marks(room,x,y,scale);
            journal::pins(room,x,y,scale);
            for(int i=0;i<4;i++){
                auto t=survivor[i];if(!t||t[4]!=room||field(t,0x54))continue;
                journal::head(i,x+*(float*)(t+0x2c)*scale,y+*(float*)(t+0x30)*scale,scale);
            }
        }
        if(hosting&&active){
            float z=*(const float*)0x4d14ac;
            teamui::field(FN(0x404e00,float,void)()*.5f-*(float*)0xa10340*z,
                          FN(0x404e20,float,void)()*.5f-*(float*)0xa10344*z,z,*(int*)0x9d6294,epoch);
        }
        if(net_debug_overlay)draw_net_debug_overlay();
        draw_ping_indicator(true);
        memcpy((void*)0x4d10c0,turtle,96);
        FN(0x47c7d0,void,void)();
    }
}
// Part D: host-confirmed blood. Each native spray or drop is recorded with the draw-RNG word it starts from, then
// runs unchanged. The thing's room is byte +4; position +0x2c..+0x34, velocity +0x38/+0x3c.
static drblood::HostLog blood_log;
static void blood_record(uint8_t *thing,drblood::Kind kind,int count,int red){
    if(!hosting||!active||!epoch||!thing||count<=0||thing[4]>=200)return;
    drblood::Event v{};v.seq=1;v.rng=*(const uint32_t*)0x567f60;
    memcpy(&v.x,thing+0x2c,4);memcpy(&v.y,thing+0x30,4);memcpy(&v.z,thing+0x34,4);
    memcpy(&v.vx,thing+0x38,4);memcpy(&v.vy,thing+0x3c,4);
    v.kind=kind;v.count=uint8_t(std::min<int>(count,int(drblood::SprayMax)));v.red=red!=0;
    if(!drblood::valid(v))return;
    const uint32_t seq=blood_log.record(epoch,thing[4],v,GetTickCount64());
    (void)seq;
}
// The gun calls _human_drop_shell once when it ejects brass. Capture the particle
// after native initialization, including the velocity and spin selected by the game.
static uint8_t *last_casing;
static uint8_t *allocate_casing(float x,float y,int layer){
    return last_casing=FN(0x44f6c0,uint8_t*,float,float,int)(x,y,layer);
}
static void host_drop_shell(uint8_t *actor){
    last_casing=nullptr;
    FN(0x4606e0,void,uint8_t*)(actor);
    const uint8_t *p=last_casing;
    if(!hosting||!active||!epoch||!p||!actor||actor[4]>=200||*(const uint32_t*)(p+0xd4)!=0x45a140u)return;
    const int variant=*(const int*)(p+0x78)-*(const int*)0x86c88c-drblood::CasingBase;
    const float vz=*(const float*)(p+0x28),spin=*(const float*)(p+0x3c);
    if(variant<0||variant>=drblood::CasingVariants||!drblood::finite_in(vz,-64.f,64.f)||!drblood::finite_in(spin,-10.f,10.f))return;
    drblood::Event v{};v.kind=drblood::Casing;v.count=1;v.seq=1;v.red=p[0x5c]!=0;v.variant=uint8_t(variant);
    v.x=*(const float*)(p+0x14);v.y=*(const float*)(p+0x18);v.z=*(const float*)(p+0x1c);
    v.vx=*(const float*)(p+0x20);v.vy=*(const float*)(p+0x24);v.rng=*(const uint32_t*)0x567f60;
    v.casing_vz=int16_t(std::lround(vz*256));v.casing_spin=int16_t(std::lround(spin*256));
    if(!drblood::valid(v))return;
    const auto seq=blood_log.record(epoch,actor[4],v,GetTickCount64());
    if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"casing",seq,variant,actor[4]);
}
static void host_blood_spray(uint8_t *thing,int count,int kind){
    blood_record(thing,drblood::Spray,count,kind);
    FN(0x4c30e0,void,uint8_t*,int,int)(thing,count,kind);
}
// Callers use the particle it returns (0x45acf0, 0x466d70), so pass it on.
static uint8_t *host_blood_drop(uint8_t *thing,int kind){
    if(thing && !*(const uint16_t*)(thing+0x54))blood_record(thing,drblood::Drop,1,kind); // the native returns early
    return FN(0x4c3260,uint8_t*,uint8_t*,int)(thing,kind);
}
// A tired survivor's sweat drop (0x466d69): the same native drop, sent as Sweat with the survivor's facing, so the
// guest shows white sweat instead of a red blood drop.
static uint8_t *host_sweat_drop(uint8_t *thing,int kind){
    if(thing && !*(const uint16_t*)(thing+0x54))blood_record(thing,drblood::Sweat,1,thing[8]!=0);
    return FN(0x4c3260,uint8_t*,uint8_t*,int)(thing,kind);
}
// Death Road Together: the crown over the host's survivor. _human_update (0x465d23) makes the team leader the
// leader again whenever the leader it sees isn't the team leader's character, and shows the new leader's crown
// (_human_leader_report 0x45d170: glyph 0x94 as a 30-tick report, and a sound). with_owner makes each guest's
// survivor the leader while it updates, so the host's survivor got the crown again every tick, for good. Online,
// players are told apart by their rings (draw_player_ring), so no crown.
static void quiet_leader_report(void *leader){
    if(!active)FN(0x45d170,void,void*)(leader);
}
// Death Road Together: each player's survivor stands on a ring in that player's colour: the game's own colour for
// player N (_cursor_colour 0x4319c0, also the menu cursors' and the pickup prompts'). A pixel ellipse 19 x 9 around
// the turtle at the feet, one game pixel thick: each pixel is the game's line sprite (particle 0xf, the 2 x 2 dot its
// debug circles and boxes are drawn with, 0x447e40 and 0x447d10) at half size.
static void draw_player_ring(int seat,float pulse=0.f){
    auto *atlas=*(uint8_t**)0x86ca3c;const int id=*(const int*)0x86c88c+0xf;
    if(seat<0||seat>3||!atlas||id<=0||id>=sprites())return;
    auto *dot=atlas+32*id;
    if(!*(void**)(dot+0x1c))return;
    static int8_t pixels[96][2];static int count;
    if(!count)for(int k=0;k<360;k++){ // every pixel the ellipse passes through, once
        const double a=k*3.14159265358979/180.;
        const int8_t x=int8_t(std::lround(9.*std::cos(a))),y=int8_t(std::lround(4.*std::sin(a)));
        bool seen=false;for(int j=0;j<count&&!seen;j++)seen=pixels[j][0]==x&&pixels[j][1]==y;
        if(!seen&&count<96){pixels[count][0]=x;pixels[count][1]=y;++count;}
    }
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    float rgb[4]{};FN(0x4319c0,void,float*,int)(rgb,seat);
    for(int i=0;i<3;++i)rgb[i]+=(1.f-rgb[i])*pulse;
    for(int j=0;j<count;j++){
        if(teamui::symbol(seat)!=' '&&seat&&j%(12-seat*2)<seat)continue;
        memcpy((void*)0x4d10c0,keep,sizeof(keep));
        FN(0x409f10,void,double,double)(pixels[j][0],pixels[j][1]);
        *(double*)0x4d10d8*=.5;*(double*)0x4d10e0*=.5;
        FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
        FN(0x406460,void,void*,int,int)(dot,0,0);
    }
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// A tiny local press flash or arc, drawn from the same pixel as the ring.
// Never create an emitter, a projectile, an impact, audio or a hit here.
static void draw_press_cue(float angle,bool ranged,unsigned age){
    auto *atlas=*(uint8_t**)0x86ca3c;const int id=*(const int*)0x86c88c+0xf;
    if(!atlas||id<=0||id>=sprites()||!std::isfinite(angle))return;
    auto *dot=atlas+32*id;
    if(!*(void**)(dot+0x1c))return;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    const float alpha=ranged?.9f-age*.012f:.60f-age*.006f;
    const auto pixel=[&](float dx,float dy){
        memcpy((void*)0x4d10c0,keep,sizeof(keep));
        FN(0x409f10,void,double,double)(std::round(dx),std::round(dy)-6.);
        *(double*)0x4d10d8*=.5;*(double*)0x4d10e0*=.5;
        FN(0x409d20,void,float,float,float,float)(1.f,ranged?.85f:1.f,ranged?.4f:1.f,alpha);
        FN(0x406460,void,void*,int,int)(dot,0,0);
    };
    // Use the renderer's own polar convention, including diagonal aims.
    for(int j=-2;j<=2;++j){
        const float direction=ranged?angle:angle+float(j)*5.f+float(age)*.45f-15.f;
        const float reach=ranged?13.f+j:10.f;
        const auto packed=FN(0x41d370,uint64_t,float,float)(direction,reach);
        float offset[2];memcpy(offset,&packed,sizeof(offset));
        pixel(offset[0],offset[1]);
        if(!j&&ranged){
            pixel(offset[0]-offset[1]/reach,offset[1]+offset[0]/reach);
            pixel(offset[0]+offset[1]/reach,offset[1]-offset[0]/reach);
        }
    }
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// Center the ring under the survivor's feet. The same offset is used by the host and guest.
constexpr float RingDrop=5.f;
static int seat_alive(const uint8_t *t){return t&&t[2]==1&&FN(0x45c800,int,const void*)(t)>0;}
// The host's rings, under every thing: _base_render (0x44be9b) draws the things right after the floor's sprites,
// from the turtle at the camera, each at (x, -y) from there (_game_draw_things 0x44b030).
#ifdef DRTC_ROAD_BENCH
static void trace_room_light(char phase,int room){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_BURST_MS");
    if(!enabled||!animlog::enabled())return;
    if(auto f=animlog::open(save_dir)){
        const float *p=(float*)0x9d62d0;
        fprintf(f,"QAlight,%c,%llu,%d,%d,%d,%d,%d,%.3f,%d,%.4f,%.4f,%.4f,%.4f,%d,%d,%d,%u\n",
            phase,(unsigned long long)monotonic_us(),room,*(int*)0x9d6294,*(int*)0x86dba4,
            *(int*)0x9d62c8,*(int*)0x9d62cc,*(float*)0x9d62c0,*(int*)0x9d62c4,
            p[0],p[3],p[6],p[9],*(int*)0x9d6364,survivor[0]?survivor[0][4]:-1,
            survivor[1]?survivor[1][4]:-1,*(unsigned*)0x7cba40);
    }
}
#endif
static void host_draw_things(){
    if(active&&hosting){
        const float cx=*(float*)0xa10340,cy=*(float*)0xa10344;const int view=*(int*)0x9d6294;
#ifdef DRTC_ROAD_BENCH
        trace_room_light('H',view);
#endif
        for(int seat=0;seat<4;seat++){
            auto t=survivor[seat];
            if(!t||(seat&&!seats[seat].id)||t[4]!=view||field(t,0x54)||!seat_alive(t))continue;
            uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
            FN(0x409f10,void,double,double)(double(*(float*)(t+0x2c)-cx),-double(*(float*)(t+0x30)+RingDrop-cy));
            draw_player_ring(seat);
            memcpy((void*)0x4d10c0,keep,sizeof(keep));
        }
    }
    FN(0x44b030,void,void)();
}
// Protocol 42 (float_text.h): every caller of _thing_report_ex (0x44f8c0) but _check_for_weapon's pickup prompt goes
// through here. The line is noted with its thing; send_floats reads it once the caller has coloured it.
namespace float_host {
struct Pending {uint8_t *particle;uint16_t id;bool clear;};
static Pending pending[32];static unsigned pending_count;
struct Sent : drfloat::Text {uint32_t tick=0;uint64_t refreshed=0;};
static Sent sent[drfloat::Capacity+1];
struct Thrown {uint16_t id;uint8_t room,glyph;int8_t push;float x,y;};
static Thrown thrown[8];static unsigned thrown_count;
static drfire::Smoke smoked[8];static unsigned smoked_count;
}
// The fire smoke loop in _game_update_things (fire.h) (0x456eb9..0x457094, the thing in esi, the puff 0..2 in
// edi) calls _game_particle_ex at 0x456ee2 for each puff. The stub notes the thing on the first puff, then goes on
// into _game_particle_ex with the loop's own arguments and return address.
extern "C" {uint8_t *dr_smoke_thing;int dr_smoke_index;}
extern "C" void __cdecl dr_note_smoke(){
    auto *const t=dr_smoke_thing;
    if(!hosting||!active||!t||dr_smoke_index!=0||float_host::smoked_count>=8)return;
    const uintptr_t addr=reinterpret_cast<uintptr_t>(t),base=reinterpret_cast<uintptr_t>(thing(0));
    if(addr<=base)return;
    const uintptr_t off=addr-base,id=off/0x304;
    if(off%0x304||id>drfire::SmokeIds||field(t,0)!=id||t[4]>=200)return;
    // The loop's spread: the thing's 0xac and 0xb0, each at least half its sprite's width and height.
    float sw=0.f,sh=0.f;
    if(const auto *sprite=FN(0x406930,const uint8_t*,int)(*(const uint16_t*)(t+0xd8))){sw=*(const int16_t*)(sprite+4)*.5f;sh=*(const int16_t*)(sprite+6)*.5f;}
    const float rw=*(const float*)(t+0xac),rh=*(const float*)(t+0xb0);
    const drfire::Smoke smoke{epoch,uint16_t(id),life[id]?life[id]:1,t[4],
        drfire::encode_spread(drfire::spread(rw,sw)),drfire::encode_spread(drfire::spread(rh,sh)),
        *(const float*)(t+0x2c),*(const float*)(t+0x30)-*(const float*)(t+0x250),
        drfire::encode_smoke_drift(*(const float*)(t+0x38))};
    if(drfire::valid(smoke))float_host::smoked[float_host::smoked_count++]=smoke;
}
__attribute__((naked)) static void smoke_particle_stub(){
    __asm__ volatile("movl %esi,_dr_smoke_thing\n movl %edi,_dr_smoke_index\n call _dr_note_smoke\n push $0x44e080\n ret\n");
}
// Protocol 45 (float_text.h): _human_float_angst's three callers (0x457481 in _game_update_things, 0x45d869 in
// _human_grapple, 0x45f915 in _human_do_grappled) come here. It returns its particle; the glyph and push are noted.
static uint8_t *__cdecl host_angst(uint8_t *thing,const char *glyph){
    auto *const p=FN(0x45be10,uint8_t*,uint8_t*,const char*)(thing,glyph);
    if(hosting&&active&&thing&&p&&glyph&&float_host::thrown_count<8){
        const ptrdiff_t off=thing-(uint8_t*)0x9632e0;
        const ptrdiff_t id=off>=0&&off%0x304==0?off/0x304:0;
        if(id>0&&id<=ptrdiff_t(drfloat::Capacity)&&thing[4]<200)
            float_host::thrown[float_host::thrown_count++]={uint16_t(id),thing[4],uint8_t(glyph[0]),
                drfloat::glyph_push(*(const float*)(p+0x20)),*(const float*)(p+0x14),*(const float*)(p+0x18)};
    }
    if(static const bool hold=getenv("DRTC_TEST_GLYPH_HOLD")!=nullptr;hold&&p){ // tests only: 5 s, still, at its end
        *(float*)(p+0x18)-=drfloat::GlyphRise*float(drfloat::GlyphTicks-1);
        *(float*)(p+0x14)+=*(const float*)(p+0x20)*float(drfloat::GlyphTicks-1);
        *(float*)(p+0x20)=0.f;*(float*)(p+0x24)=0.f;*(int*)(p+0xbc)=300;
    }
    return p;
}
static uint8_t *__cdecl host_report(uint8_t *thing,const char *text,int duration,int instant){
    auto *const p=FN(0x44f8c0,uint8_t*,uint8_t*,const char*,int,int)(thing,text,duration,instant);
    const bool clear=text&&!*text;
    if(hosting&&active&&thing&&(p||clear)&&float_host::pending_count<32){
        const ptrdiff_t off=thing-(uint8_t*)0x9632e0;
        const ptrdiff_t id=off>=0&&off%0x304==0?off/0x304:0;
        if(id>0&&id<=ptrdiff_t(drfloat::Capacity))float_host::pending[float_host::pending_count++]={p,uint16_t(id),clear};
    }
    return p;
}
#ifdef DRTC_ROAD_BENCH
// Capture the layers actually submitted by _pet_draw. A guest uses a temporary
// model with a synthetic ID, so its caller supplies the original scene identity.
struct TestPetDraw { uint32_t epoch=0,generation=0;unsigned room=0,id=0; };
static TestPetDraw test_guest_pet,test_drawing_pet;
static void test_pet_draw(uint8_t *t,int index){
    const auto saved=test_drawing_pet;
    test_drawing_pet={};
    if(animlog::enabled()){
        const unsigned id=field(t,0);
        if(hosting&&active&&id&&id<=Capacity&&t==thing(id))
            test_drawing_pet={epoch,life[id]?life[id]:1,t[4],id};
        else if(!hosting&&id==601)test_drawing_pet=test_guest_pet;
    }
    FN(0x489c60,void,uint8_t*,int)(t,index);
    test_drawing_pet=saved;
}
template<unsigned Layer> static void test_pet_plot(void *sprite,int flip,int index){
    const auto &p=test_drawing_pet;
    if(p.id){
        const auto base=*(uintptr_t*)0x86ca3c,addr=reinterpret_cast<uintptr_t>(sprite);
        if(addr>=base&&(addr-base)%32==0){
            if(auto *f=animlog::open(save_dir))
                fprintf(f,"L,%llu,%u,%u,%u,%u,%u,%u\n",(unsigned long long)monotonic_us(),
                        p.epoch,p.room,p.id,p.generation,Layer,unsigned((addr-base)/32));
        }
    }
    FN(0x47a720,void,void*,int,int)(sprite,flip,index);
}
#endif
namespace rewind_hits {
static ZombieTrail trails[Capacity+1];
static void capture(){
    const auto now=monotonic_ms();
    for(unsigned id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[2]!=2||t[4]>=200||field(t,0x54)||*(int*)(t+0x254)<=0){
            trails[id].count=0;continue;
        }
        trails[id].record(epoch,life[id],t[4],{now,*(float*)(t+0x2c),*(float*)(t+0x30),*(float*)(t+0xac)});
    }
}
// The native spatial queries retain candidate selection, vertical checks, hit filters,
// ordering, damage and knockback. Scope only the failed 2D overlap test to a guest.
struct Query {int seat;uint8_t room;uint64_t now;unsigned delay;bool shot;};
static Query query{};
// Score only a confirmed lethal transition from a player-owned action.
// The bench additionally tracks serials and logs the selected target.
// A projectile keeps its allocation serial across repeated collision probes.
// A melee action keeps its serial until the survivor starts another swing.
namespace audit {
struct Action { unsigned serial=0,seat=0,id=0; bool shot=false; };
static Action action;
#ifdef DRTC_ROAD_BENCH
static unsigned serial,projectile[Capacity+1];
static uint32_t birth[Capacity+1],observed[Capacity+1];
struct Swing { uint32_t epoch,generation;unsigned serial;int last; };
static Swing swings[Capacity+1];
static bool enabled(){
    static const bool requested=getenv("DRTC_TEST_HIT_LOG")!=nullptr;
    return requested&&hosting&&active&&animlog::enabled();
}
static unsigned next(){if(!++serial)++serial;return serial;}
static uint8_t *allocate(int kind){
    auto *t=FN(0x452710,uint8_t*,int)(kind);
    if(t&&enabled()){
        const unsigned id=field(t,0);
        if(id&&id<=Capacity){
            projectile[id]=next();birth[id]=*(const uint32_t*)0x7cba40;
            observed[id]=0;
        }
    }
    return t;
}
static void swing(uint8_t *t,unsigned id){
    if(!enabled())return;
    auto &s=swings[id];const int v=*(int*)(t+0x22c);
    if(s.epoch!=epoch||s.generation!=life[id])s={epoch,life[id],0,0};
    if(v>0&&v>s.last){
        s.serial=next();
        animlog::event(animlog::open(save_dir),monotonic_us(),"native-start",
                       int(s.serial),int(*(const uint32_t*)0x7cba40),int(((seat_of(t)+1)<<16)|id));
    }
    s.last=v;
}
#endif
static Action source(uint8_t *t,bool shot){
    if(!journal::authority()||!journal::in_field()||!party_active||!t)return {};
    const unsigned id=field(t,0),owner=shot?field(t,0x114):id;
    if(!id||id>Capacity||!owner||owner>Capacity||thing(id)!=t)return {};
    auto *hero=thing(owner);
    if(field(hero,0)!=owner||hero[2]!=1||hero[4]!=t[4])return {};
    const int seat=journal::player_slot(hero);
    if(seat<0||seat>=4)return {};
#ifdef DRTC_ROAD_BENCH
    if(!enabled())return {0,unsigned(seat+1),id,shot};
    const auto &st=swings[id];
    const unsigned token=shot?projectile[id]:(st.epoch==epoch&&st.generation==life[id]?st.serial:0);
    if(shot&&token&&observed[id]!=token){
        observed[id]=token;
        animlog::event(animlog::open(save_dir),monotonic_us(),"projectile-origin",
                       int(token),int(birth[id]),int(((seat+1)<<16)|owner));
    }
    return {token,unsigned(seat+1),id,shot};
#else
    return {0,unsigned(seat+1),id,shot};
#endif
}
// Selection is distinct from the later damage call. Log target identity
// on entry even when native logic returns before applying any damage.
static void application(uint8_t *t){
#ifdef DRTC_ROAD_BENCH
    if(!enabled())return;
    if(!action.seat||!action.serial)return;
    const unsigned target=field(t,0x118);
    if(!target||target>Capacity)return;
    auto *victim=thing(target);
    if(field(victim,0)!=target||victim[2]!=2||victim[4]!=t[4])return;
    if(auto *f=animlog::open(save_dir))
        fprintf(f,"QAapply,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                (unsigned long long)monotonic_us(),epoch,*(const uint32_t*)0x7cba40,
                unsigned(t[4]),action.seat,unsigned(action.shot),action.id,action.serial,target,life[target]);
#else
    (void)t;
#endif
}
// A single player-owned hit can also kill secondary targets inside the
// native action. Observe only that call and the same room and generation.
// The journal deduplicates against direct damage and any nested action.
struct HitWindow {
    uint16_t ids[Capacity];
    uint32_t gens[Capacity],scene;
    unsigned count=0,seat,room;
    HitWindow(uint8_t *t){
        if(!action.seat||!t||!journal::in_field()||hold_since)return;
        scene=journal::field_epoch();seat=action.seat-1;room=t[4];
        for(int i=1;i<=Capacity;i++){
            auto z=thing(i);
            if(z[2]==2&&z[4]==room&&field(z,0)==i&&*(int*)(z+0x254)>0){
                ids[count]=uint16_t(i);gens[count++]=life[i];
            }
        }
    }
    ~HitWindow(){
        if(!count||!journal::in_field()||scene!=journal::field_epoch())return;
        for(unsigned k=0;k<count;k++){
            int i=ids[k];auto z=thing(i);
            if(life[i]==gens[k]&&field(z,0)==i&&z[2]==2&&z[4]==room&&*(int*)(z+0x254)<=0)
                journal::kill(seat,i,gens[k]);
        }
    }
};
static int melee(uint8_t *t,int extra){
    const auto saved=action;action=source(t,false);
    HitWindow window(t);
    application(t);
    const int ret=FN(0x45dae0,int,uint8_t*,int)(t,extra);
    action=saved;return ret;
}
static int shot(uint8_t *t){
    const auto saved=action;action=source(t,true);
    HitWindow window(t);
    application(t);
    const int ret=FN(0x45e190,int,uint8_t*)(t);
    action=saved;return ret;
}
static int damage(uint8_t *t,int amount){
    if(!action.seat||!t)return FN(0x4c38f0,int,uint8_t*,int)(t,amount);
    const unsigned id=field(t,0);
    if(!id||id>Capacity||thing(id)!=t||t[2]!=2)return FN(0x4c38f0,int,uint8_t*,int)(t,amount);
    const auto gen=life[id];const unsigned room=t[4];const int hp=*(int*)(t+0x254);
    const int ret=FN(0x4c38f0,int,uint8_t*,int)(t,amount);
    const bool valid=field(t,0)==id&&t[2]==2&&t[4]==room&&life[id]==gen;
    if(valid&&hp>0&&*(int*)(t+0x254)<=0)journal::kill(action.seat-1,id,gen);
#ifdef DRTC_ROAD_BENCH
    if(enabled())if(auto *f=animlog::open(save_dir))
        fprintf(f,"D,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%d\n",
            (unsigned long long)monotonic_us(),epoch,*(const uint32_t*)0x7cba40,room,action.seat,
            unsigned(action.shot),action.id,action.serial,id,gen,amount,hp,valid?*(int*)(t+0x254):hp,int(valid));
#endif
    return ret;
}
}
#ifdef DRTC_ROAD_BENCH
// Capture HP at successful overlap and at the return of the same native query.
// Some callbacks merely select a target. Equal HP is inconclusive, never a miss.
struct QueryHealth {
    struct Sample {unsigned id,generation;int hp;bool historical;};
    Sample samples[Capacity];
    unsigned count=0;
    QueryHealth *parent;
    static inline QueryHealth *active_query=nullptr;
    uint8_t room=0;
    bool shot=false;
    // Audit live native queries even when rewind is unavailable (e.g.
    // immediately after a reconnect). Never make an ineligible query rewind.
    QueryHealth(uint8_t *source,uintptr_t callback,bool area):parent(active_query){
        active_query=nullptr;
        shot=area||callback==0x4bd9f0;
        const bool known=area?callback==0x4bd7a0:
            (shot||callback==0x459d90||callback==0x459ef0);
        if(!known||!source||!audit::enabled())return;
        room=source[4];
        active_query=this;
    }
    static void record(uint8_t *z,bool historical){
        auto *q=active_query;
        if(!q||!z||z[2]!=2||z[4]!=q->room||q->count>=Capacity)return;
        const unsigned id=field(z,0);
        if(!id||id>Capacity||thing(id)!=z)return;
        for(unsigned i=0;i<q->count;i++)if(q->samples[i].id==id)return;
        q->samples[q->count++]={id,life[id],*(int*)(z+0x254),historical};
    }
    void finish(uint8_t *source,uintptr_t callback){
        active_query=parent;
        if(!count)return;
        const auto origin=audit::source(source,shot);
        const unsigned mode=callback==0x4bd7a0?2u:unsigned(shot);
        const unsigned selected=mode==2?0u:field(source,0x118);
        for(unsigned i=0;i<count;++i){
            const auto &v=samples[i];
            if(origin.seat&&origin.serial)
                if(auto *f=animlog::open(save_dir))
                    fprintf(f,"%s,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                            v.hp<=0?"QAdead":"QAcontact",
                            (unsigned long long)monotonic_us(),epoch,*(const uint32_t*)0x7cba40,
                            unsigned(room),origin.seat,mode,origin.id,origin.serial,v.id,v.generation,
                            selected,unsigned(v.historical));
            // Native melee checks obstruction after this query. Record presence,
            // never the raw collision field, and don't infer a rejection from it alone.
            if(origin.seat&&origin.serial&&!mode&&v.hp>0&&v.id==selected)
                if(auto *f=animlog::open(save_dir))
                    fprintf(f,"QAswingGate,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                            (unsigned long long)monotonic_us(),epoch,*(const uint32_t*)0x7cba40,
                            unsigned(room),origin.seat,mode,origin.id,origin.serial,v.id,v.generation,
                            unsigned(*(const uint32_t*)(source+0x110)!=0));
            // Compare the same two vectors as the native melee obstacle
            // branch. Record only the comparison, never change the attack.
            if(origin.seat&&origin.serial&&!mode&&v.hp>0&&v.id==selected&&
               *(const uint32_t*)(source+0x110)&&field(thing(v.id),0)==v.id&&life[v.id]==v.generation){
                auto target=thing(v.id);
                const float x=*(const float*)(source+0x2c),y=*(const float*)(source+0x30);
                const float dx=x-*(const float*)(source+0x140),dy=y-*(const float*)(source+0x144);
                const auto nearest=FN(0x4481b0,uint64_t,float,float,uint8_t*)(x,y,target);
                float delta[2];memcpy(delta,&nearest,sizeof(delta));
                float victim2=delta[0]*delta[0]+delta[1]*delta[1],wall2=dx*dx+dy*dy;
                if(std::isfinite(victim2)&&std::isfinite(wall2))
                    if(auto *f=animlog::open(save_dir))
                        fprintf(f,"QAobstacle,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                            (unsigned long long)monotonic_us(),epoch,*(const uint32_t*)0x7cba40,
                            unsigned(room),origin.seat,mode,origin.id,origin.serial,v.id,v.generation,
                            unsigned(target[0x27a]!=0),unsigned(victim2>wall2));
            }
            // Keep the historical HP metric limited to eligible, living targets.
            if(v.hp<=0||!query.seat)continue;
            auto t=thing(v.id);
            const bool valid=field(t,0)==v.id&&t[2]==2&&t[4]==room&&life[v.id]==v.generation;
            if(!valid){animlog::event(animlog::open(save_dir),monotonic_us(),"hp-unresolved",v.id,query.shot,v.historical);continue;}
            const char *tag=query.shot?(v.historical?"hp-shot-rewind":"hp-shot"):(v.historical?"hp-swing-rewind":"hp-swing");
            animlog::event(animlog::open(save_dir),monotonic_us(),tag,v.id,v.hp,*(int*)(t+0x254));
        }
    }
};
#endif
static Query context(uint8_t *source,bool shot){
    if(!hosting||!active||!source||hold_since)return {};
    const unsigned id=field(source,shot?0x114:0);
    if(!id||id>Capacity)return {};
    auto hero=thing(id);
    const int seat=seat_of(hero);
    if(seat<=0||hero[4]!=source[4]||!seat_alive(hero)||field(hero,0)!=id)return {};
    const auto &p=peers[seat-1];
    if(!p.connection||p.input.epoch!=epoch||p.input_barrier||p.repairing_scene||!p.has_view||!p.seen_delay_ms||
       GetTickCount64()-p.input_at>=350||published_tiles[seat].room!=source[4])return {};
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_HIT_LOG")){
        static unsigned samples[2]{};
        if(samples[shot]++<4)log_line(shot?"test: guest shot query":"test: guest swing query");
    }
#endif
    if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"hit-query",shot,p.seen_delay_ms);
    return {seat,source[4],monotonic_ms(),p.seen_delay_ms,shot};
}
static int nearby(float x,float y,uintptr_t callback,uint8_t *source){
    const Query old=query;
    query=(callback==0x459d90||callback==0x459ef0||callback==0x4bd9f0)?context(source,callback==0x4bd9f0):Query{};
#ifdef DRTC_ROAD_BENCH
    QueryHealth health(source,callback,false);
#endif
    const int result=FN(0x44d580,int,float,float,uintptr_t,uint8_t*)(x,y,callback,source);
#ifdef DRTC_ROAD_BENCH
    health.finish(source,callback);
#endif
    query=old;return result;
}
static int area(float x,float y,float range,uintptr_t callback,uint8_t *source){
    const Query old=query;
    query=callback==0x4bd7a0?context(source,true):Query{};
#ifdef DRTC_ROAD_BENCH
    QueryHealth health(source,callback,true);
#endif
    const int result=FN(0x44d6c0,int,float,float,float,uintptr_t,uint8_t*)(x,y,range,callback,source);
#ifdef DRTC_ROAD_BENCH
    health.finish(source,callback);
#endif
    query=old;return result;
}
static int overlap(float x,float y,float r,uint8_t *z){
    const auto test=FN(0x447b30,int,float,float,float,uint8_t*);
    const int live=test(x,y,r,z);
#ifdef DRTC_ROAD_BENCH
    if(live)QueryHealth::record(z,false);
#endif
    if(live||!query.seat||!z||z[2]!=2||z[4]!=query.room||field(z,0x54)||*(int*)(z+0x254)<=0)return live;
    const unsigned id=field(z,0);
    ZombieTrail::Point at{};
    if(!id||id>Capacity||!trails[id].sample(epoch,life[id],query.room,query.now,query.delay,at))return 0;
    const float zx=*(float*)(z+0x2c),zy=*(float*)(z+0x30);
    const float dx=zx-at.x,dy=zy-at.y;
    if(!(dx*dx+dy*dy<=32*32&&x>=0&&y>=0&&x<8192&&y<8192))return 0;
    // Translate the query, never the zombie. A historical radius cannot enlarge the live one.
    const float radius=std::max(0.f,r+std::min(0.f,at.r-*(float*)(z+0xac)));
    if(!test(x+dx,y+dy,radius,z))return 0;
    // Reject shortcuts through solid tiles, including the current path of the target.
    const auto clear=[&](float ax,float ay){
        const int n=int(std::ceil(std::max(std::abs(ax-at.x),std::abs(ay-at.y))/2.f));
        if(n>32)return false;
        for(int i=0;i<=n;i++){
            const float f=n?float(i)/n:0;
            if(FN(0x447940,int,float,float)(at.x+f*(ax-at.x),at.y+f*(ay-at.y)))return false;
        }
        return true;
    };
    if(!clear(x,y)||!clear(zx,zy))return 0;
    if(!query.shot){
        auto hero=survivor[query.seat];
        if(!hero||!clear(*(float*)(hero+0x2c),*(float*)(hero+0x30)))return 0;
    }
    if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"hit-overlap",query.shot,query.delay);
#ifdef DRTC_ROAD_BENCH
    QueryHealth::record(z,true);
    if(getenv("DRTC_TEST_HIT_LOG"))log_line(query.shot?"test: historical shot overlap":"test: historical swing overlap");
#endif
    return 1;
}
}
#ifdef DRTC_ROAD_BENCH
// Sample numeric cosmetic inputs at the native character slot, including
// the replica cache after seat-to-resident changes. Never log profile names.
static void trace_look(char side,unsigned id,unsigned gen,unsigned room,uint8_t *ch){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_LOOK_LOG");
    if(!enabled||!animlog::enabled()||!ch||!id||id>Capacity||field(ch,0x96))return;
    static uint64_t next[Capacity+1];
    const auto t=monotonic_us();
    if(t<next[id])return;
    next[id]=t+100000;
    if(auto f=animlog::open(save_dir)){
        fprintf(f,"QAlook,%c,%llu,%u,%u,%u,%u",side,(unsigned long long)t,
                hosting?epoch:replica.shown.header.epoch,room,id,gen);
        for(int offset=0xbe;offset<=0xca;offset+=2)fprintf(f,",%u",unsigned(field(ch,offset)));
        for(int offset=220;offset<268;offset+=4){
            const float component=*(float*)(ch+offset);
            fprintf(f,",%d",std::isfinite(component)?int(std::clamp(component,0.f,1.f)*255.f+.5f):-1);
        }
        fputc('\n',f);
    }
}
// Compare submitted vertex colours, not screenshots of different camera
// positions. No actor, camera or renderer state is modified by the observer.
static void shade_trace(char side,unsigned id,unsigned generation,unsigned room,int sprite,
                        float x,float y,float cx,float cy,const uint8_t *quad){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SHADE_LOG");
    if(!enabled||!quad||id==0||id>Capacity||!animlog::enabled())return;
    static uint64_t due[2][Capacity+1];
    const auto now=monotonic_us();
    auto &next=due[side=='S'||side=='T'][id];
    if(now<next)return;
    next=now+250000;
    if(auto f=animlog::open(save_dir)){
        fprintf(f,"QAshade,%c,%llu,%u,%u,%u,%u,%d,%.2f,%.2f,%.2f,%.2f",
                side,(unsigned long long)now,hosting?epoch:replica.shown.header.epoch,room,id,generation,sprite,x,y,cx,cy);
        for(int i=0;i<4;++i){
            const auto c=quad+32*i+16;
            fprintf(f,",%u,%u,%u,%u",unsigned(c[0]),unsigned(c[1]),unsigned(c[2]),unsigned(c[3]));
        }
        fputc('\n',f);
    }
}
static uint8_t *test_shaded_item(uint8_t *t,void *sprite,int blend){
    static const bool observe=getenv("DRTC_TEST_SHADE_LOG")!=nullptr;
    const auto *ink=(const float*)0x4d1110;
    const bool shadow=observe&&ink[0]==0&&ink[1]==0&&ink[2]==0;
    auto *quad=FN(0x44a860,uint8_t*,uint8_t*,void*,int)(t,sprite,blend);
    if(observe&&hosting&&active&&!blend&&t&&sprite){
        const unsigned id=field(t,0);
        const uintptr_t delta=uintptr_t(sprite)-*(const uintptr_t*)0x86ca3c;
        if(id&&id<=Capacity&&thing(id)==t&&delta%32==0&&delta/32<unsigned(sprites()))
            shade_trace(shadow?'S':'H',id,life[id]?life[id]:1,t[4],int(delta/32),*(float*)(t+0x2c),*(float*)(t+0x30),
                        *(float*)0xa10340,*(float*)0xa10344,quad);
    }
    return quad;
}
#endif
static bool hook_sites(){
    if(!fx::hook_dispatch())log_line("Combat particle draw hook unavailable.");
    struct Call {uintptr_t address,original,replacement;uint8_t opcode=0xe8;};
    Call calls[]={
#ifdef DRTC_ROAD_BENCH
        {0x46eb78,0x44a860,(uintptr_t)test_shaded_item},
        {0x46ed5c,0x44a860,(uintptr_t)test_shaded_item},
        {0x4bf40b,0x452710,(uintptr_t)rewind_hits::audit::allocate},
#endif
        {0x464b3c,0x45dae0,(uintptr_t)rewind_hits::audit::melee,0xe9},
        {0x4bec5e,0x45e190,(uintptr_t)rewind_hits::audit::shot},
        {0x45e0a8,0x4c38f0,(uintptr_t)rewind_hits::audit::damage},
        {0x46062c,0x44d580,(uintptr_t)rewind_hits::nearby},{0x4bec26,0x44d580,(uintptr_t)rewind_hits::nearby},
        {0x4bed3f,0x44d6c0,(uintptr_t)rewind_hits::area},{0x459e35,0x447b30,(uintptr_t)rewind_hits::overlap},
        {0x4bd88a,0x447b30,(uintptr_t)rewind_hits::overlap},{0x4bdaf3,0x447b30,(uintptr_t)rewind_hits::overlap},
        {0x41f84a,0x406460,(uintptr_t)fx::plot<0x406460>},{0x41f8b6,0x406460,(uintptr_t)fx::plot<0x406460>},
        {0x45a0ab,0x47a720,(uintptr_t)fx::plot<0x47a720>},{0x45a0f9,0x47a720,(uintptr_t)fx::plot<0x47a720>},
        {0x4a04d1,0x47a720,(uintptr_t)fx::plot<0x47a720>},{0x4a057d,0x47a720,(uintptr_t)fx::plot<0x47a720>},
        {0x44a466,0x47a720,(uintptr_t)fx::plot<0x47a720>},
        {0x44a253,0x47c460,(uintptr_t)fx::plot<0x47c460>},{0x44a3f1,0x47c460,(uintptr_t)fx::plot<0x47c460>},
#ifdef DRTC_ROAD_BENCH
        {0x461b0f,0x489c60,(uintptr_t)test_pet_draw},
        {0x489f14,0x47a720,(uintptr_t)test_pet_plot<0>},{0x489fdb,0x47a720,(uintptr_t)test_pet_plot<1>},
        {0x48a162,0x47a720,(uintptr_t)test_pet_plot<1>},{0x48a20f,0x47a720,(uintptr_t)test_pet_plot<0>},
#endif
        {0x432164,0x431b60,(uintptr_t)menu_bracket},{0x43219d,0x431b60,(uintptr_t)menu_bracket},
        {0x4759c5,0x4343a0,(uintptr_t)text_size::cursor_typing}, // Native menu cursors yield to text entry.
        {0x42e9b5,0x475770,(uintptr_t)text_size::console_buttons}, // Only the console widget draw pass.
        {0x4304e9,0x48f9c0,(uintptr_t)submit_console_line}, // Native console submission only.
        {0x433068,0x47ad50,(uintptr_t)text_size::wrap},{0x433089,0x47ad50,(uintptr_t)text_size::wrap},
        {0x432b00,0x47ad50,(uintptr_t)text_size::wrap},{0x432d29,0x47ad50,(uintptr_t)text_size::wrap},
        {0x474b31,0x4038b0,(uintptr_t)text_size::label},{0x474b76,0x4038b0,(uintptr_t)text_size::label,0xe9},
        {0x41bf58,0x403630,(uintptr_t)text_size::span},{0x41c0b7,0x4038b0,(uintptr_t)text_size::label},
        {0x4bf986,0x4606e0,(uintptr_t)host_drop_shell},{0x46073a,0x44f6c0,(uintptr_t)allocate_casing},
        {0x4571eb,0x4525f0,(uintptr_t)thing_timer},
        {0x457481,0x45be10,(uintptr_t)host_angst},{0x45d869,0x45be10,(uintptr_t)host_angst},{0x45f915,0x45be10,(uintptr_t)host_angst},
        {0x456ee2,0x44e080,(uintptr_t)smoke_particle_stub}, // Protocol 46: a fire's hurt smoked
        {0x456bda,0x4468a0,(uintptr_t)actor_event},{0x456da6,0x4468a0,(uintptr_t)actor_event},
        {0x45ed74,0x44c9e0,(uintptr_t)input_poll},
        {0x4646c8,0x4555a0,(uintptr_t)host_interact_cyoa},
        {0x46716a,0x45ea80,(uintptr_t)read_human_input},
        {0x49833a,0x44f810,(uintptr_t)host_xy_message},
        {0x46b63f,0x4694a0,(uintptr_t)follow_car_stub},{0x46be44,0x4694a0,(uintptr_t)follow_car_stub},
        {0x457518,0x4794d0,(uintptr_t)panel::world_buttons},{0x457543,0x4751a0,(uintptr_t)panel::world_start},
        {0x4b032f,0x478490,(uintptr_t)panel::options_return},
        {0x457553,0x477a90,(uintptr_t)panel::world_key},{0x4b0b57,0x4b0350,(uintptr_t)panel::swap_buttons},
        {0x4575b0,0x4051b0,(uintptr_t)panel::focus},{0x457563,0x48ae20,(uintptr_t)panel::popup},
        {0x4b8457,0x454b20,(uintptr_t)follow_link,0xe9},{0x45519d,0x454b20,(uintptr_t)follow_link},
        {0x4339a2,0x48fa50,(uintptr_t)dialogue_choice},
        {0x4338b9,0x4794d0,(uintptr_t)vote_buttons},{0x433903,0x4794d0,(uintptr_t)vote_buttons},
        {0x45c48b,0x452710,(uintptr_t)new_actor},{0x4c35f8,0x452710,(uintptr_t)new_actor},
        // _human_hit_ex, _chainsaw_anim, _zombie_hit and _zombie_update spray; _check_step_on_stuff,
        // _human_update (2) and _zombie_update drop.
        {0x45da15,0x4c30e0,(uintptr_t)host_blood_spray},{0x4be004,0x4c30e0,(uintptr_t)host_blood_spray},
        {0x4c39ad,0x4c30e0,(uintptr_t)host_blood_spray},{0x4c4160,0x4c30e0,(uintptr_t)host_blood_spray},
        {0x45ace7,0x4c3260,(uintptr_t)host_blood_drop},{0x466d69,0x4c3260,(uintptr_t)host_sweat_drop},
        {0x467017,0x4c3260,(uintptr_t)host_blood_drop},{0x4c4800,0x4c3260,(uintptr_t)host_blood_drop},
        // The leader's crown (_human_update, _cycle_set_buddy, _human_buddy_join_logic) and the players' rings.
        {0x465d87,0x45d170,(uintptr_t)quiet_leader_report},{0x45d340,0x45d170,(uintptr_t)quiet_leader_report},
        {0x45d7b4,0x45d170,(uintptr_t)quiet_leader_report},{0x44be9b,0x44b030,(uintptr_t)host_draw_things},
        // Protocol 42: _thing_report_ex's callers (_thing_report, _thing_say, health x2, fuel, ammo, weapon switch x2,
        // _human_do_anim x4, the four thing-report script words); not _check_for_weapon (0x45ea6c).
        {0x44f9c2,0x44f8c0,(uintptr_t)host_report},{0x44fa41,0x44f8c0,(uintptr_t)host_report},
        {0x45d955,0x44f8c0,(uintptr_t)host_report},{0x45d9a4,0x44f8c0,(uintptr_t)host_report},
        {0x4600f9,0x44f8c0,(uintptr_t)host_report},{0x461c72,0x44f8c0,(uintptr_t)host_report},
        {0x4633ab,0x44f8c0,(uintptr_t)host_report},{0x463412,0x44f8c0,(uintptr_t)host_report},
        {0x465922,0x44f8c0,(uintptr_t)host_report},{0x465a9d,0x44f8c0,(uintptr_t)host_report},
        {0x465ad3,0x44f8c0,(uintptr_t)host_report},{0x465bdc,0x44f8c0,(uintptr_t)host_report},
        {0x4a4c7f,0x44f8c0,(uintptr_t)host_report},{0x4a4cff,0x44f8c0,(uintptr_t)host_report},
        {0x4a4d6f,0x44f8c0,(uintptr_t)host_report},{0x4a4db2,0x44f8c0,(uintptr_t)host_report},
        // A lobby seat's button frame in its player's colour (party_game.h, seat_frame_plot): the 8 frame pieces of
        // _main_btn_frame_draw_ex, not its fill (0x47a9dd).
        {0x47aac6,0x47a720,(uintptr_t)seat_frame_plot},{0x47aaf9,0x47a720,(uintptr_t)seat_frame_plot},
        {0x47ab51,0x47a720,(uintptr_t)seat_frame_plot},{0x47ab8b,0x47a720,(uintptr_t)seat_frame_plot},
        {0x47abe9,0x47a720,(uintptr_t)seat_frame_plot},{0x47ac1c,0x47a720,(uintptr_t)seat_frame_plot},
        {0x47ac52,0x47a720,(uintptr_t)seat_frame_plot},{0x47ac8a,0x47a720,(uintptr_t)seat_frame_plot}
    };
    DWORD protections[sizeof(calls)/sizeof(*calls)]{};
    for(auto c:calls){
        int32_t displacement;memcpy(&displacement,(void*)(c.address+1),4);
        if(*(uint8_t*)c.address!=c.opcode||c.address+5+displacement!=c.original)return false;
    }
    unsigned locked=0;
    for(auto c:calls){
        if(!VirtualProtect((void*)c.address,5,PAGE_EXECUTE_READWRITE,&protections[locked]))break;
        ++locked;
    }
    bool ok=locked==sizeof(calls)/sizeof(*calls)&&panel::install();
    if(ok)for(auto c:calls){
        uint32_t displacement=c.replacement-c.address-5;
        memcpy((void*)(c.address+1),&displacement,4);
        FlushInstructionCache(GetCurrentProcess(),(void*)c.address,5);
    }
    while(locked){--locked;DWORD old;VirtualProtect((void*)calls[locked].address,5,protections[locked],&old);}
    if(ok&&!native_mission_render){
        auto entry=(void(**)())(0x4d1400+8);
        DWORD old;
        if(VirtualProtect(entry,4,PAGE_READWRITE,&old)){
            native_mission_render=*entry;*entry=host_mission_render;
            DWORD tmp;VirtualProtect(entry,4,old,&tmp);
        }
    }
    return ok;
}
static int16_t coordinate(uint8_t *t,int offset){
    float v;memcpy(&v,t+offset,4);
    return std::isfinite(v)?int16_t(std::clamp(v*4.f,-32768.f,32767.f)):0;
}
static int road_team[8];
static CrewEntry crew[8];
static uint64_t next_crew;
static bool crew_dirty,road_names_dirty;
static uint8_t *crew_body(int id);
static void read_team(){
    memcpy(road_team,(void*)0x9e2250,4*sizeof(int));
    eval_local("dr-online-riders");
    for(int i=7;i>=4;i--)road_team[i]=FN(0x425560,int,void*)((void*)0xa3fb20);
}
static bool alive_on_team(int id){
    auto team=road_team;
    return id>0&&id<=255&&std::find(team,team+8,id)!=team+8&&
        (!active||std::find(team,team+4,id)!=team+4||(FN(0x428ae0,uint8_t*,int)(id)[16]==1&&crew_body(id)))&&
        *(int*)(FN(0x428ae0,uint8_t*,int)(id)+320)>0;
}
#include "crew_game.h"
static void find_survivors(){
    memset(survivor,0,sizeof(survivor));
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[2]!=1)continue;
        int ch=*(int*)(t+0x148);
        for(int i=0;i<4;i++)if(ch&&ch==character[i]&&seats[i].id&&alive_on_team(ch))survivor[i]=t;
    }
}
static int host_takeover;
static void assign_living(){
    journal::on_death();
    unsigned lost=0;
    uint64_t players[4]{};
    bool vacant=false;
    for(int i=0;i<4;i++){
        players[i]=seats[i].id;
        if(players[i]&&alive_on_team(character[i]))continue;
        if(players[i])vacant=true;
        if(players[i]&&character[i])lost|=1u<<i;
        if(i&&character[i]){
            auto &p=peers[i-1];p.playback={};p.seen_delay_ms=0;p.latch.reset();p.input={};p.input_at=0;
            p.pending_door={};p.door_tap={};p.accelerator={};p.evaluation={};p.attack_wait={};
            p.eval_attack_seq=p.last_attack_ack=0;p.last_attack_accepted=false;
        }
        character[i]=0;
    }
    if(!vacant)return;
    fill_survivors(character,road_team,players,follow_player,lost,[](int id){
        // Undeployed reserves have no controllable body during a mission.
        return alive_on_team(id)&&(!active||crew_body(id));
    });
    for(int i=0;i<4;i++)if(character[i]){
        roster_started=true;
        // A former follower must not inherit a stale order when it becomes
        // an NPC again after a manual survivor switch.
        follow_player[character[i]]=0;
    }
    if(lost&1)host_takeover=active?character[0]:0;
#ifdef DRTC_ROAD_BENCH
    if(lost&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CREW_RIDE")){
        char msg[112];snprintf(msg,sizeof(msg),"test: lost mask %u owners %d %d %d %d",
                              lost,character[0],character[1],character[2],character[3]);log_line(msg);
    }
#endif
}
#ifdef DRTC_ROAD_BENCH
// Test the same status-menu assignment and car paths on isolated copies.
// All trace identifiers below are local crew slots or entity numbers.
namespace panel { static void bench_follow_menu(int slot); }
static void bench_crew_command(const char *cmd){
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_CREW_RIDE")||
       !active||!hosting||hold_since||vote_showing())return;
    int slot=0;
    if(!strcmp(cmd,"!crew-pair")&&survivor[0]&&survivor[1]&&survivor[0]!=survivor[1]){
        as_player(survivor[0],"player .character@ .kill");
        as_player(survivor[1],"player .character@ .kill");
    }else if(sscanf(cmd,"!crew-down %d",&slot)==1&&slot>=1&&slot<=4&&survivor[slot-1]){
        as_player(survivor[slot-1],"player .character@ .kill");
    }else if(sscanf(cmd,"!crew-menu %d",&slot)==1&&slot>=0&&slot<=8){
        panel::bench_follow_menu(slot);
    }else if(sscanf(cmd,"!crew-cycle %d",&slot)==1&&slot>=1&&slot<=8){
        cycle_follower(road_team[slot-1]);
    }else if(sscanf(cmd,"!crew-out %d",&slot)==1&&slot>=1&&slot<=4&&survivor[slot-1]){
        if(slot>1)car_menu_pick(slot-1,0);
        else if(field(survivor[0],0x54))eval_local("car-get-out");
    }else if(sscanf(cmd,"!crew-in %d",&slot)==1&&slot>=1&&slot<=4&&survivor[slot-1]){
        get_in_car(slot-1,survivor[slot-1]);
    }
}
static void bench_crew_trace(){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CREW_RIDE");
    if(!enabled||!active||!hosting)return;
    static char previous[8][136];
    for(unsigned i=0;i<8;i++){
        const int id=road_team[i];
        auto actor=crew_body(id);
        if(!actor){previous[i][0]=0;continue;}
        const int player=seat_of(actor);
        const int owner=player<0&&field_npc(id)?follow_seat(id):-1;
        // A room with no remaining human stops producing visible actor rows.
        // Keep enough off-camera samples to separate a blocked path from death.
        static uint64_t next_sample[8];
        if(owner>=0&&survivor[owner]&&actor[4]!=survivor[owner][4]&&
           GetTickCount64()>=next_sample[i]){
            next_sample[i]=GetTickCount64()+500;
            char path[144];
            snprintf(path,sizeof(path),"test: crew trail %d room %u leader %u xy %.1f %.1f state %d target %.1f %.1f",
                     id,unsigned(actor[4]),unsigned(survivor[owner][4]),*(float*)(actor+0x2c),*(float*)(actor+0x30),
                     int(actor[0x23a]),*(float*)(actor+0x2dc),*(float*)(actor+0x2e0));
            log_line(path);
        }
        char msg[136];
        snprintf(msg,sizeof(msg),"test: crew slot %u char %d actor %u player %d owner %d target %u room %u vehicle %u",
                 i+1,id,unsigned(field(actor,0)),player+1,owner+1,unsigned(field(actor,0x2d4)),
                 unsigned(actor[4]),unsigned(field(actor,0x54)));
        if(strcmp(msg,previous[i])){
            snprintf(previous[i],sizeof(previous[i]),"%s",msg);
            log_line(msg);
        }
    }
}
#endif
// Some followers never run the car branch of their native AI. Resolve only
// a persistent difference with their own live leader, using the same native
// leave, reach and enter operations as the follower routine at 0x4694a0.
static void follow_parked_car(bool enabled){
    static RideFollow waits[4]{};
    const auto v=mission_car;
    auto car=v&&v<=Capacity&&mission_car_epoch==epoch?thing(v):nullptr;
    if(!enabled||!car||field(car,0)!=v||car[2]!=3||!car_menu_ready(car)||
       int8_t(car[0x23a])==-2||int8_t(car[0x23a])==2){
        for(auto &wait:waits)wait={};
        return;
    }
    const auto tick=*(const uint32_t*)0x7cba40;
    for(int i=0;i<4;i++){
        auto &wait=waits[i];
        int id=road_team[i];
        auto bot=field_npc(id)?crew_body(id):nullptr;
        int seat=bot?follow_seat(id):-1;
        auto leader=seat>=0?survivor[seat]:nullptr;
        if(!leader||seat_of(bot)>=0||!alive_on_team(character[seat])||
           bot[4]!=car[4]||leader[4]!=car[4]||field(bot,0x2d4)!=field(leader,0)){
            wait={};continue;
        }
        const unsigned riding=field(bot,0x54),target=field(leader,0x54);
        const bool board=!riding&&target==v;
        if(!board&&!(riding==v&&!target)){wait={};continue;}
        if(!wait.due(id,character[seat],v,board,tick))continue;
        if(board){
            // Do not pull anyone across the map or through a wall.
            if(!FN(0x45b980,int,uint8_t*,uint8_t*,int)(bot,car,8))continue;
            FN(0x44ae10,void,uint8_t*,int)(bot,v);
        }else{
            *(float*)(bot+0x170)=*(float*)(leader+0x30)<*(float*)(bot+0x30)?-1.f:1.f;
            FN(0x44adb0,void,uint8_t*)(bot);
        }
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_TEST_CREW_RIDE"))log_line(board?"test: recovered boarding":"test: recovered exit");
#endif
    }
}
static void reconcile_team(bool entering){
    assign_living();find_survivors();
    for(int id=1;id<256;id++)if(follow_player[id]&&!field_npc(id))follow_player[id]=0;
    if(entering)roster_started=true;
    auto &local=*(uint8_t**)0x9e20e8;
    static drjournal::WatchCamera follow;
    if(entering||survivor[0])follow={};
    if(!survivor[0]){
        int i=watched_survivor(0);
        if(i<4){
            auto watch=survivor[i];local=watch;*(int*)0x9e2238=character[i];
            if(*(int*)0x9d6294!=watch[4])FN(0x4548f0,void,int)(watch[4]);
            float x=*(float*)(watch+0x2c),y=*(float*)(watch+0x30);
            if(field(watch,0x54)||hold_since)follow={};
            else follow.update(epoch,watch[4],i,GetTickCount64(),x,y);
            *(float*)0xa10340=x;*(float*)0xa10344=y;
        }else follow={};
        return;
    }
    // Native leader selection may already point at a different free NPC.
    // Bind P1 to the chosen replacement once, then allow manual switching.
    bool replacing=host_takeover&&host_takeover==character[0];
    host_takeover=0;
    if(local==survivor[0])return;
    if(replacing||!local||local[2]!=1||seat_of(local)>0||!alive_on_team(*(int*)(local+0x148))){
        // A native pause-menu selection cannot take another connected seat.
        local=survivor[0];*(int*)0x9e2238=character[0];
        FN(0x4548f0,void,int)(local[4]);memcpy((void*)0xa10340,local+0x2c,8);
    }else if(seat_of(local)<0){
        int id=*(int*)(local+0x148);
        character[0]=id;survivor[0]=local;
    }
}
// The body each guest's view last followed (view_hero): once the whole team is dead, the game's death fade
// (0x9d62a4 counting down to the game-over screen) keeps its camera on the dead, and the view stays there too.
static struct LastView {
    uint8_t *t;int id;uint32_t epoch;int watch;
    drlocal::FinalCamera camera;
} last_view[4];
static bool dead_view(const LastView &l){
    if(!l.t||l.epoch!=epoch||l.id<=0||l.id>Capacity||int(field(l.t,0))!=l.id||
       l.t[2]!=1||l.t[4]>=200||life[l.id]!=l.camera.generation)return false;
    const int ch=*(int*)(l.t+0x148);
    if(ch<=0||ch>255||ch!=l.camera.character)return false;
    if(*(const int*)0x9d62a4>0)return true;
    // Without a view the guest switches back to the road for one second
    // and loses its entire motion history just before the fade.
    const auto *character_data=FN(0x428ae0,uint8_t*,int)(ch);
    return l.camera.bridge(*(const uint32_t*)0x7cba40,life[l.id],ch,
        character_data&&*(const int*)(character_data+320)<=0,
        !survivor[0]&&!survivor[1]&&!survivor[2]&&!survivor[3]);
}
static int dead_seat(const uint8_t *t){
    for(auto &l:last_view)if(l.t==t&&dead_view(l))return l.watch;
    return -1;
}
// Protocol 43 (fire.h): a thing's fire as its _thing_burn_effect would make flames this tick: burning while its
// timer (int 0x68) is above 0, how hot from its flammability (int8 0x6d), how far the flames spread from its size
// (0xac, 0xb0) and its sprite (word 0xd8, _sprite_get 0x406930: width +4, height +6).
static void fill_fire(uint8_t *t,Actor &a){
    const int timer=*(const int*)(t+0x68);
    if(timer<=0)return;
    const float rw=*(const float*)(t+0xac),rh=*(const float*)(t+0xb0);
    a.fire=drfire::encode_fire(timer,int(int8_t(t[0x6d])),rw,rh);
    float sw=0.f,sh=0.f;
    if(const auto *sprite=FN(0x406930,const uint8_t*,int)(field(t,0xd8))){sw=*(const int16_t*)(sprite+4)*.5f;sh=*(const int16_t*)(sprite+6)*.5f;}
    a.fire_w=drfire::encode_spread(drfire::spread(rw,sw));
    a.fire_h=drfire::encode_spread(drfire::spread(rh!=0.f?rh:rw,sh));
    if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl){ // tests only: each burning thing, once a second
        static uint64_t at;static int logged;const uint64_t now=GetTickCount64();
        if(now-at>=1000){at=now;logged=0;}
        if(logged<4){++logged;char l[200];snprintf(l,sizeof(l),
            "test: host fire %u type %d timer %d level %d size %.1f,%.1f sprite %.1f,%.1f sent %u %u,%u pose %u at %.0f,%.0f",
            a.id,t[2],timer,int(int8_t(t[0x6d])),rw,rh,sw,sh,a.fire,a.fire_w,a.fire_h,a.pose,*(const float*)(t+0x2c),*(const float*)(t+0x30));
            log_line(l);}
    }
}
static ActionSource host_actions[Capacity+1];
static int collect(){
    int n=0,limit=sprites();
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[4]>=200)continue;
        Actor a{};a.id=id;a.generation=life[id]?life[id]:1;a.room=t[4];

        a.x=coordinate(t,0x2c);a.y=coordinate(t,0x30);a.z=coordinate(t,0x34);
        a.facing=t[8]!=0;a.draw_layer=int8_t(t[0xb]);
        if(t[2]==1||t[2]==2){
            a.shake_x=shake_coefficient(*(float*)(t+0x194));
            a.shake_y=shake_coefficient(*(float*)(t+0x198));
        }
        if(t[2]==1){
            a.head_ticks=t[0x27f];
            int seat=seat_of(t);int ch=*(int*)(t+0x148);if(ch<1||ch>255)continue;
            if(seat<0)seat=dead_seat(t); // a dead player a view still follows (the death fade)
            auto c=FN(0x428ae0,uint8_t*,int)(ch);
            a.kind=seat>=0?1:4;a.seat=seat>=0?seat:0;a.step=std::min<unsigned>(2,t[0x152]);
#ifdef DRTC_ROAD_BENCH
            trace_look('H',id,a.generation,t[4],c);
#endif
            a.weapon=actor_equipped_weapon(t);
            a.aim_angle=encode_actor_aim(t);
            a.swing_ticks=*(int*)(t+0x22c)>0?uint8_t(std::clamp(*(int*)(t+0x22c),0,15)):0;
            a.hit_pause=native_hit_pause(t,a.swing_ticks);
            if(static const bool hl=getenv("DRTC_TEST_HIT_LOG")!=nullptr;hl){ // tests only: the last hit test's sweep
                static float seen[Capacity+1];const float cx=*(const float*)(t+0x138);
                if(*(int*)(t+0x22c)>0&&*(int*)(t+0x22c)<=4&&seen[id]!=cx){
                    seen[id]=cx;const uint16_t target=*(const uint16_t*)(t+0x118);
                    const uint8_t *tt=target?thing(target):nullptr;
                    char l[260];snprintf(l,sizeof(l),"test: host sweep %u countdown %d freeze %d at %.1f,%.1f angle %.1f centre %.1f,%.1f radius %.1f walls %d wall %.1f,%.1f target %u type %d sub %d at %.1f,%.1f size %.1f,%.1f",
                        id,*(int*)(t+0x22c),t[0x27e],*(float*)(t+0x2c),*(float*)(t+0x30),*(float*)(t+0x164),cx,*(float*)(t+0x13c),*(float*)(t+0x11c),
                        *(int*)(t+0x110),*(float*)(t+0x140),*(float*)(t+0x144),target,tt?tt[2]:-1,tt?tt[3]:-1,tt?*(float*)(tt+0x2c):0.f,tt?*(float*)(tt+0x30):0.f,
                        tt?*(float*)(tt+0xac):0.f,tt?*(float*)(tt+0xb0):0.f);
                    log_line(l);
                }
            }
            a.pose=car_pose(t);
            // Protocol 51: knocked down, dead or falling (see encode_body): its tilt, and Lying while state 0x23a is 10.
            if(!a.pose){
                const bool dead=t[0x23a]==9&&!field(c,0x96)&&*(const int*)(c+320)<=0;
                if(dead)a.visual=DeadHuman;
                a.pose=encode_body(*(const float*)(t+0x44),t[0x23a]==10,dead);
            }
            // Signed native shudder countdown and fatigue.
            a.flash=int8_t(std::clamp(int(int8_t(t[0x190])),-FlashLimit,FlashLimit));
            a.fatigue=uint8_t(std::min<int>(t[0x278]<0x80?t[0x278]:0,FatigueLimit));
            if(field(c,0x96)){
                const unsigned bank=field(c,0x96),bodies=pet_bank_bodies(bank);
                if(!bodies)continue;
                // The native draw indexes the sheet by body modulo its bank count.
                a.upper=uint8_t(bank);a.visual=uint16_t(field(c,0xbc)%bodies);
                a.pet_pose=uint8_t(std::min<unsigned>(3,t[0x154])|(t[0x153]?4:0)|(t[0x23a]==11?8:0));
                a.pet_tilt=int8_t(encode_zombie_tilt(*(const float*)(t+0x44)));
                a.aim_angle=encode_pet_foot(*(const float*)(c+0x124),*(const float*)(c+0x128)); // Protocol 52 (the draw reads no aim)
            }else{
                a.wield=native_weapon_pose(t,a.weapon);
            }
            if(!a.upper&&seat<0){
                unsigned defaults=0;
                auto look=describe(c,false,&defaults);
#ifdef DRTC_ROAD_BENCH
                if((defaults||!look.name[0])&&animlog::enabled()&&getenv("DRTC_TEST_NPC_LOG")){
                    static uint32_t seen[Capacity+1],mission[Capacity+1];
                    if(seen[id]!=a.generation||mission[id]!=epoch){
                        seen[id]=a.generation;mission[id]=epoch;
                        animlog::event(animlog::open(save_dir),monotonic_us(),"resident-look",id,a.generation,
                            defaults|(!look.name[0]?512:0)|(!c[28]?1024:0));
                    }
                }
#endif
                if(!look.name[0]||!engine_valid(look))continue;
                auto &r=residents[id];
                if(r.epoch!=epoch||r.generation!=a.generation||memcmp(&look,&r.look,sizeof(look))){
                    r={epoch,a.generation,look};
                    uint8_t wire[10+sizeof(Character)];drnet::wr32(wire,epoch);drnet::wr32(wire+4,a.generation);
                    memcpy(wire+8,&a.id,2);memcpy(wire+10,&look,sizeof(look));
                    broadcast(Type::Resident,wire,sizeof(wire));
                }
            }
        }else if(t[2]==2){
            a.kind=2;a.visual=field(t,0x14c);a.upper=t[0x14e];a.step=t[0x153]&1;
            a.pose=uint8_t((t[0x23a]&3)|(((t[0x239]>>1)&3)<<2)|(t[0x23d]?16:0)|(*(int*)(t+0x234)?32:0));
            a.zombie_gait=zombie_gait(t[0x152],t[0x239]);
            a.seat=encode_zombie_tilt(*(float*)(t+0x44));
            const int attack=*(int*)(t+0x22c);
            a.weapon=uint16_t(std::clamp(attack,0,1023));
            a.aim_angle=attack>0?encode_zombie_arm(*(float*)(t+0x164)):0;
            a.swing_ticks=uint8_t(std::clamp(int(int8_t(t[0x190])),0,15));
            if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl){ // tests only: the fields the zombie draw reads
                static uint64_t at;static int logged;const uint64_t now=GetTickCount64();
                if(now-at>3000){at=now;logged=0;}
                if(logged<6&&(t[0x23a]||*(float*)(t+0x44)!=0.f||*(int*)(t+0x22c)||t[0x190]||t[0x239])){
                    ++logged;char l[160];snprintf(l,sizeof(l),"test: zombie %d 23a=%d 239=%d 44=%.2f 22c=%d 190=%d 152=%d 153=%d 164=%.1f 23d=%d 234=%d 158=%.1f",
                        id,t[0x23a],t[0x239],*(float*)(t+0x44),*(int*)(t+0x22c),int(int8_t(t[0x190])),int(int8_t(t[0x152])),t[0x153],
                        *(float*)(t+0x164),t[0x23d],*(int*)(t+0x234),*(float*)(t+0x158));
                    log_line(l);
                }
            }
        }else{
            // Things the game never shows aren't sent (Death Road Together): one inside another (word 0x54;
            // _game_sort_things 0x44af10 leaves it out), and one with no alpha (float 0xcc multiplies the colour in
            // _game_draw_things). An invisible item rides 30 px above the car (sprite 11231, alpha 0): sent, the
            // guest drew it as a white disc on the car's roof.
            // Protocol 43: an invisible thing that burns (a fire patch, things.df burnpatch) is sent for its
            // flames only (FireOnly).
            if(field(t,0x54))continue;
            // _game_draw_things skips .invisible at +0x13 in both passes,
            // even at full alpha (e.g. the sewer's time-zomber triggers).
            const bool unseen=hidden_prop(t[0x13],*(const float*)(t+0xcc));
#ifdef DRTC_ROAD_BENCH
            if(t[0x13]&&getenv("DRTC_TEST_PROP_PATH")&&animlog::enabled()){
                static uint32_t logged_epoch[Capacity+1],logged_generation[Capacity+1];
                if(logged_epoch[id]!=epoch||logged_generation[id]!=a.generation){
                    logged_epoch[id]=epoch;logged_generation[id]=a.generation;
                    animlog::event(animlog::open(save_dir),monotonic_us(),"prop-invisible",
                                   id,field(t,0xd8),*(const int*)(t+0x68)>0);
                }
            }
#endif
            if(unseen&&!(*(const int*)(t+0x68)>0))continue;
            a.kind=3;
#ifdef DRTC_ROAD_BENCH
            if(getenv("DRTC_TEST_PROP_PATH")){
                static uint32_t noted[Capacity+1],generation[Capacity+1];
                if(noted[id]!=epoch||generation[id]!=a.generation){
                    noted[id]=epoch;generation[id]=a.generation;
                    char line[225];
                    const auto c=(const float*)(t+0xc0);
                    snprintf(line,sizeof(line),"test: appearance %d sub %d role %d draw %d sprite %d rgba %.2f %.2f %.2f %.2f scale %.2f %.2f",
                        id,t[3],int8_t(t[0x23a]),int(id==mission_car&&mission_car_epoch==epoch),field(t,0xd8),c[0],c[1],c[2],c[3],c[4],c[5]);
                    log_line(line);
                }
            }
#endif
            if(unseen){a.pose=FireOnly;a.facing=0;}else{
            a.visual=field(t,0xd8)&0x3fff;
            // A car placed by a location script may never have carried a
            // player. Its wheels are visual only, independent of admission.
            const int cars=*(const int*)0x86c898;
            const bool native_car=id==mission_car&&mission_car_epoch==epoch;
            const bool parked=!native_car&&t[2]==3&&t[3]==3&&cars>0&&a.visual>=cars&&
                (a.visual-cars)%6<4&&cars+(a.visual-cars)/6*6+5<limit;
            const int particles_base=*(const int*)0x86c88c;
            const bool ember=t[3]==4&&particles_base>0&&a.visual==particles_base+0xf;
            // Native draw multiplies the tint and alpha for every visible
            // thing. Only an actual ember uses the separate green channel.
            if(!ember){
                capture_prop_style(a,(const float*)(t+0xc0));
                a.prop_flags=t[0x6f]!=0;
                if(parked)a.prop_flags|=uint8_t((1+car_wheel_frame(*(float*)(t+0x38),*(int*)(t+0x228)))<<1);
            }
            if(ember){
                // _thing_spawn_ember (0x452890) makes a world actor with unlit color (1, random green, .01).
                a.pose=DroppedEmber;
                a.upper=encode_ember_green(*(const float*)(t+0xc4));
                if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl){
                    static uint32_t seen[Capacity+1];
                    if(seen[id]!=a.generation){
                        seen[id]=a.generation;char l[96];
                        snprintf(l,sizeof(l),"test: host ember %u generation %u green %u",a.id,a.generation,a.upper);log_line(l);
                    }
                }
            }else if(t[3]==2){
                // A weapon lying on the floor (_item_draw 0x46ebd0): turned to its angle 0x44 - 90 * _flipx, and
                // plotted centred when its weapon info's byte 0x82 is set (see mission_wire.h, LyingWeapon).
                const int w=field(t,0xdc);
                const uint8_t *info=w>0&&w<weapon_limit?FN(0x4be5e0,const uint8_t*,int)(w):nullptr;
                if(!a.visual&&info){
                    auto *sprite=FN(0x4bea00,uint8_t*,int)(w),*base=*(uint8_t**)0x86ca3c;
                    if(sprite>base)a.visual=uint16_t(std::min<ptrdiff_t>((sprite-base)/32,0x3fff));
                }
                a.pose=LyingWeapon|(info&&info[0x82]?WeaponCentred:0);
                a.upper=encode_lying_angle(*(const float*)(t+0x44)-90.f*(t[8]?1.f:-1.f));
                // Protocol 41: its weapon, for the guest's own pickup prompt (pickup.h), when _check_for_weapon
                // would offer it: not held (byte 0x11), not taken (byte 0xe0), word 0x25e clear.
                if(info&&w<=1025&&!t[0x11]&&!t[0xe0]&&!field(t,0x25e))a.weapon=uint16_t(w);
            }else if(!native_car){
                const int base=a.visual;
                if(!parked&&t[2]==3)a.visual=item_sprite(base,int8_t(t[0xde]),int8_t(t[0xdf]),limit);
                // Native _item_draw rotates about the physical origin, then takes its first
                // sprite offset from the base frame. The plot applies the selected frame's offset.
                float dx=*(const float*)(t+0x24c),dy=*(const float*)(t+0x250);
                if(!t[0xda]&&base>0&&base<limit){
                    const auto *sprite=*(uint8_t**)0x86ca3c+32*base;
                    dx+=*(const int16_t*)(sprite+0x14);dy+=*(const int16_t*)(sprite+0x16);
                }
                a.item_dx=item_offset((t[8]?1.f:-1.f)*dx);a.item_dy=item_offset(dy);
                a.item_turn=encode_lying_angle(*(const float*)(t+0x44));
                if(animlog::enabled()&&a.item_turn)
                    animlog::event(animlog::open(save_dir),monotonic_us(),"item-turn",id,a.item_turn,a.z);
                // Protocol 50: its hit box when a melee swing's sweep would take it (the sweep's callback 0x459d90:
                // layer byte 0xb, words 0xa and 0x202, bytes 0x279 and 0x27a all clear; word 0x54 is above).
                const bool melee=!t[0xb]&&!field(t,0xa)&&!field(t,0x202)&&!t[0x279]&&!t[0x27a];
                const float hw=*(const float*)(t+0xac),hh=*(const float*)(t+0xb0),z=*(const float*)(t+0x34);
                const bool blocks=t[3]!=3&&t[3]!=4&&!t[9]&&!t[0xd]&&!(t[0xc]&1)&&!t[0x10]&&!t[0x1a5]&&
                    !field(t,0x202)&&std::abs(z)<=.25f&&hw>0.f&&hw<=127.5f&&hh>=.05f&&hh<=360.f;
                if(melee||blocks)encode_hit_box(a,hw,hh);
                if(blocks)a.pose=PropBlocker|(melee?0:PropNotMelee);
            }
            if(native_car){
                a.step=uint8_t(1+car_wheel_frame(*(float*)(t+0x38),*(int*)(t+0x228)));
                // What its draw shakes it by (Protocol 33): angle, speed and the damage flash.
                a.seat=encode_zombie_tilt(*(float*)(t+0x44));
                a.aim_angle=encode_car_speed(*(float*)(t+0x38),*(float*)(t+0x3c));
                a.flash=int8_t(std::clamp(int(int8_t(t[0x190])),-FlashLimit,FlashLimit));
                if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl&&t[0x190]){ // tests only: the car's shudder
                    static uint64_t at;const uint64_t now=GetTickCount64();
                    if(now-at>=100){at=now;char l[128];snprintf(l,sizeof(l),"test: car shudder %d vector %.2f,%.2f speed %.3f",
                        int(int8_t(t[0x190])),*(float*)(t+0x194),*(float*)(t+0x198),std::hypot(*(float*)(t+0x38),*(float*)(t+0x3c)));log_line(l);}
                }
            }
            if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl){ // tests only: each prop draw routine once
                static uint32_t seen[64];static int nseen;const uint32_t d8=*(uint32_t*)(t+0xd8);
                if(nseen<64&&std::find(seen,seen+nseen,d8)==seen+nseen){seen[nseen++]=d8;char l[280];
                    // _item_draw (0x46eae0) draws sprite d8 + int8 de * int8 df unless sub (byte 3) is 2.
                    // _game_draw_things multiplies the colour by the thing's rgba (0xc0..0xcc) and the scale by 0xd0/0xd4.
                    const float *c=(const float*)(t+0xc0);
                    snprintf(l,sizeof(l),"test: prop %d type %d sub %d d8=%u da=%d de=%d df=%d 13=%d 14=%d 70=%d rgba %.2f %.2f %.2f %.2f scale %.2f %.2f at %.0f,%.0f z %.1f 24c %.1f 250 %.1f 8=%d",
                             id,t[2],t[3],field(t,0xd8),t[0xda],int(int8_t(t[0xde])),int(int8_t(t[0xdf])),t[0x13],t[0x14],int(int8_t(t[0x70])),
                             c[0],c[1],c[2],c[3],c[4],c[5],*(float*)(t+0x2c),*(float*)(t+0x30),*(float*)(t+0x34),*(float*)(t+0x24c),*(float*)(t+0x250),t[8]);log_line(l);}
            }
            if(!a.visual||a.visual>=limit)continue;
            }
        }
        if(a.kind==2||((a.kind==1||a.kind==4)&&!a.upper))
            a.action=host_actions[id].capture(epoch,a.generation,*(const uint32_t*)0x7cba40,
                a.kind==2?a.weapon:a.swing_ticks,a.hit_pause,a.kind==2);
#ifdef DRTC_ROAD_BENCH
        if(a.kind==2&&a.action.serial&&animlog::enabled())
            if(auto *log=animlog::open(save_dir))fprintf(log,"Z,H,%llu,%u,%u,%u,%u,%u,%u,%u,%u,0,0\n",
                (unsigned long long)monotonic_us(),epoch,a.room,id,a.generation,a.action.serial,
                host_actions[id].last,a.action.start,a.weapon);
#endif
        if(a.kind==3&&!a.step&&!a.pose&&!parked_frame(a)&&t[2]==3&&t[3]!=2){
            for(auto *owner:survivor){
                if(!owner||owner[4]!=a.room||field(owner,0x200)!=a.id||field(owner,0x54))continue;
                const unsigned parent=field(owner,0);
                if(!parent||parent>Capacity||parent==a.id||thing(parent)!=owner)continue;
                a.carrier=uint16_t(parent);
                a.carrier_generation=life[parent]?life[parent]:1;
                break;
            }
        }
        if(a.kind==3&&!a.step&&!parked_frame(a)&&t[2]==3&&t[3]==0&&
           !fire_only(a)&&journal::checked(id,a.generation))a.prop_flags|=PropSearched;
        fill_fire(t,a);
        outbound.actors[n++]=a;
    }
    return n;
}
// Tests only (DRTC_TEST_ANIM_LOG, anim_log.h): every survivor, resident, pet and zombie in a player's room, once
// per native tick (0x7cba40), as the host's game has it.
static int log_weapon_sprite(unsigned weapon,const uint8_t *model){
    if(!weapon||weapon>=unsigned(weapon_limit))return 0;
    const auto *info=FN(0x4be5e0,const uint8_t*,int)(weapon);
    return info?*(const int*)(info+0x5c)+int(model[0x20a]):0;
}
static void host_anim_log(){
    if(!animlog::enabled())return;
    static uint32_t last_tick;const uint32_t tick=*(const uint32_t*)0x7cba40;
    if(tick==last_tick)return;
    last_tick=tick;
    FILE *f=animlog::open(save_dir);if(!f)return;
    uint8_t rooms[4];int room_count=0;
    for(int i=0;i<4;i++)if(survivor[i]&&std::find(rooms,rooms+room_count,survivor[i][4])==rooms+room_count)rooms[room_count++]=survivor[i][4];
    const uint64_t now=monotonic_us();
    const int host_room=*(const int*)0x9d6294;
#ifdef DRTC_ROAD_BENCH
    // The last survivor can disappear six seconds before the host stops
    // sending motion. Keep the active room and each subscribed view as
    // references through the fade. Never follow a previous mission.
    if(!room_count&&getenv("DRTC_FAKE_STEAM")){
        auto include=[&](int room){
            if(room<0||room>=200||room_count>=4||
               std::find(rooms,rooms+room_count,room)!=rooms+room_count)return;
            rooms[room_count++]=uint8_t(room);
            animlog::event(f,now,"host-final-room",epoch,tick,room);
        };
        include(host_room);
        for(int i=1;i<4;++i){
            const auto &view=published_actors[i];
            const auto &peer=peers[i-1];
            if(peer.session.phase==drnet::Phase::Ready&&peer.has_view&&
               peer.mission_epoch==epoch&&view.epoch==epoch&&view.count)include(view.room);
        }
    }
#endif
    if(host_room>=0&&host_room<200){
        const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),scale=*(const float*)0x4d14ac;
        if(scale>0.f)animlog::camera(f,'H',now,epoch,unsigned(host_room),*(const float*)0xa10340,*(const float*)0xa10344,w/scale,h/scale,scale,0);
    }
    struct HostRow { uint8_t *t; int id,kind,seat,boarded,draw_layer; unsigned bank,weapon; int sprite; float x,y; };
    static HostRow hrows[Capacity+1];unsigned hcount=0;
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[4]>=200||std::find(rooms,rooms+room_count,t[4])==rooms+room_count)continue;
        int kind,seat=-1;
        if(t[2]==1){seat=seat_of(t);kind=seat>=0?1:4;
#ifdef DRTC_ROAD_BENCH
            if(seat>=0)rewind_hits::audit::swing(t,id);
#endif
        }
        else if(t[2]==2)kind=2;
        else if(id==mission_car)kind=3;
        else{
#ifdef DRTC_ROAD_BENCH
            if(t[2]==3&&t[3]!=2&&getenv("DRTC_TEST_PROP_PATH")){
                // The existing +0x54 field is not a carrier. Append the actual
                // survivor link at the same instant as the sampled position.
                unsigned carrier=0;
                for(auto *owner:survivor){
                    if(!owner||owner[4]!=t[4]||field(owner,0x200)!=id||field(owner,0x54))continue;
                    const unsigned parent=field(owner,0);
                    if(parent&&parent<=Capacity&&parent!=unsigned(id)&&thing(parent)==owner){carrier=parent;break;}
                }
                fprintf(f,"J,H,%llu,%u,%u,%d,%u,%.2f,%.2f,%.2f,%u,%u\n",(unsigned long long)now,epoch,t[4],id,
                        life[id]?life[id]:1,*(float*)(t+0x2c),*(float*)(t+0x30),*(float*)(t+0x34),unsigned(field(t,0x54)),carrier);
            }
#endif
            if(t[2]==3&&t[3]!=2&&!field(t,0x54)&&!hidden_prop(t[0x13],*(float*)(t+0xcc))){
#ifdef DRTC_ROAD_BENCH
                // Hold each of two adjacent frames for half a second so both copies
                // exercise a complete cycle even if a random room has no active animation.
                static const bool cycle=getenv("DRTC_TEST_ITEM_CYCLE")!=nullptr;
                if(cycle&&t[0xde]==1&&field(t,0xd8)>0&&field(t,0xd8)+1<sprites())
                    t[0xdf]=uint8_t((tick/30)&1);
#endif
                const int sprite=field(t,0xd8)+int(int8_t(t[0xde]))*int(int8_t(t[0xdf]));
                if(sprite>0&&sprite<sprites())animlog::item(f,now,epoch,t[4],id,life[id]?life[id]:1,sprite);
            }
            continue;
        }
        unsigned bank=0,weapon=0;
        if(t[2]==1){
            const int ch=*(const int*)(t+0x148);
            if(ch>0&&ch<=255)bank=field(FN(0x428ae0,uint8_t*,int)(ch),0x96);
            if(!bank)weapon=actor_equipped_weapon(t);
        }
        const int boarded=(t[2]==1&&field(t,0x54)!=0)?1:0;
        hrows[hcount++]={t,id,kind,seat,boarded,int(int8_t(t[0xb])),bank,weapon,log_weapon_sprite(weapon,t),*(float*)(t+0x2c),*(float*)(t+0x30)};
    }
    // Sort by room then native _game_sort_things order (higher draw_layer first, ascending Y) to record draw_order.
    std::stable_sort(hrows,hrows+hcount,[](const HostRow &l,const HostRow &r){
        if(l.t[4]!=r.t[4])return l.t[4]<r.t[4];
        if(l.draw_layer!=r.draw_layer)return l.draw_layer>r.draw_layer;
        return l.y<r.y;
    });
    int room_order=0;int prev_room=-1;
    for(unsigned idx=0;idx<hcount;idx++){
        const auto &hr=hrows[idx];
        if(int(hr.t[4])!=prev_room){prev_room=hr.t[4];room_order=0;}
        const int order=hr.boarded?-1:room_order++;
        animlog::row(f,'H',now,tick,hr.id,hr.kind,hr.seat,0,hr.x,hr.y,hr.t,
                     epoch,hr.t[4],life[hr.id]?life[hr.id]:1,hr.bank,hr.weapon,hr.sprite,hr.boarded,hr.draw_layer,order);
        if(hr.kind==3)animlog::event(f,now,"wheel-tick",tick,tick,car_wheel_frame(*(float*)(hr.t+0x38),*(int*)(hr.t+0x228)));
        if(hr.kind==3)animlog::event(f,now,"car-view",int(std::lround((hr.x-*(float*)0xa10340)*100)),
            int(std::lround((hr.y-*(float*)0xa10344)*100)),
            car_wheel_frame(*(float*)(hr.t+0x38),*(int*)(hr.t+0x228)));
        // The idle breathing the draw will use (_human_breath only reads), in thousandths.
        if(hr.t[2]==1)animlog::event(f,now,"breath",hr.id,int(FN(0x45c600,float,void*)(hr.t)*1000.f),int(tick));
    }
    animlog::flush(f,now);
}
static void anchor_players(int seat,const Frame &h,int count){
    auto &a=anchors[seat];
    const uint64_t prev_sent_us=a.last_sent_us;
    uint8_t prev_ack[4]{},prev_state[4]{};
    const bool same_scene=(a.previous.epoch==h.epoch&&a.previous.room==h.room);
    if(same_scene){
        memcpy(prev_ack,a.previous.attack_ack,sizeof(prev_ack));
        memcpy(prev_state,a.previous.attack_state,sizeof(prev_state));
    }
    a={};a.last_sent_us=same_scene?prev_sent_us:0;
    a.previous.epoch=h.epoch;a.previous.frame=h.number;a.previous.room=h.room;a.previous.input_ack=h.input_ack;
    for(int i=0;i<count;i++){
        const Actor &v=outbound.actors[i];
        if(v.kind!=1||v.room!=h.room)continue;
        a.players[v.seat]=v;a.previous.mask|=uint8_t(1u<<v.seat);
        a.previous.positions[v.seat]={v.x,v.y,v.z};
        a.previous.anim[v.seat]=uint8_t((v.facing&1u)|(std::min<unsigned>(2,v.step)<<1));
        a.previous.weapon[v.seat]=v.weapon;
        // Preserve last sent attack_ack/attack_state (not carried in Frame/Actors) so send_positions()
        // always detects changes that happen on a publish() tick and delivers them immediately!
        a.previous.attack_ack[v.seat]=prev_ack[v.seat];
        a.previous.attack_state[v.seat]=prev_state[v.seat];
    }
}
// The recipient's own movement state for its prediction (own_prediction.h): the inputs of the native
// _human_update velocity step and _thing_move. A mode the guest's port does not cover is marked unsupported.
static OwnMotion own_motion(uint8_t *t){
    OwnMotion o{};
    float x,y,vx,vy,damp,bonus=0.f;
    memcpy(&x,t+0x2c,4);memcpy(&y,t+0x30,4);memcpy(&vx,t+0x38,4);memcpy(&vy,t+0x3c,4);memcpy(&damp,t+0x5c,4);
    if(!(x>=0.f&&x<8192.f&&y>=0.f&&y<8192.f))return o; // no block: drawn as sent
    o.flags=OwnPresent;o.x=x;o.y=y;
    auto chara=FN(0x45c500,uint8_t*,uint8_t*)(t);                         // _human_char
    // Non-walking _human_update branch: a pet character (character id at 0x148 whose _chara_get_safe record
    // has a pet bank at 0x96: _pet_logic / _pet_walk). (t[0x74] is a running tick counter: its every-16-tick
    // stat/stamina branch at 0x466cd8 rejoins the walking path, so it does not change movement.)
    const int ch=*(int*)(t+0x148);
    // Attached survivors follow the car, not the walking integrator.
    bool unsupported=!chara||field(t,0x54)||(ch&&field(FN(0x428bb0,uint8_t*,int)(ch),0x96)!=0);
    if(chara)memcpy(&bonus,chara+0x1f0,4);
    // gain = clamp(1 + char speed bonus + 0.1 * effective stat 10, 0.1, 4), as _human_update computes it.
    const int stat=FN(0x45bb10,int,uint8_t*,int)(t,10);                  // _human_effective_stat
    float gain=float(double(float(double(stat)*0.1))+(1.0+double(bonus)));
    if(!(gain==gain)){gain=MinOwnGain;unsupported=true;}
    gain=std::clamp(gain,MinOwnGain,MaxOwnGain);
    // A follower of the local leader that is not a player slot may use the 0.116 catch-up factor.
    if(FN(0x469710,uint8_t*,uint8_t*)(t)==FN(0x446a30,uint8_t*,void)()&&*(int*)(t+0x2c4)&&
       std::none_of((uint8_t**)0x9e20e8,(uint8_t**)0x9e20e8+4,[&](uint8_t *slot){return slot==t;}))unsupported=true;
    if(!(std::fabs(vx)<=MaxOwnSpeed&&std::fabs(vy)<=MaxOwnSpeed)){vx=vy=0.f;unsupported=true;}
    if(!(damp>=0.f&&damp<=1.f)){damp=0.f;unsupported=true;}
    o.vx=vx;o.vy=vy;o.gain=gain;o.damp=damp;
    const float radius=*(const float*)(t+0xac);
    if(radius>0.f&&radius<=32.f)o.radius=uint8_t(std::lround(radius*4.f));
    if(field(t,0x200))o.flags|=OwnCarrying;
    if(t[0xe])o.flags|=OwnFrozen;
    if((t[0xc]&1)||field(t,0x54)||*(int*)0x7cba34)o.flags|=OwnNoCollide; // _thing_move / _game_no_collision
    if(field(t,0x25e))o.flags|=OwnInputBlocked;
    // _chainsaw_anim (weapon_info+0x1b8) sets word 0x22c = 2 each tick while Attack (t[0x260] bit 0) is held, the
    // engine runs (t[0x208], started by its random pull) and fuel remains (_human_loot_count(t,2) > 0), unless
    // _human_is_use_filtered(t,0x1000). The guest knows its own Attack button; the rest comes from here.
    if(const uint8_t *info=FN(0x463540,uint8_t*,uint8_t*)(t))                    // _human_weapon_info
        if(chainsaw_definition(info) && t[0x208] && FN(0x45c530,int,uint8_t*,int)(t,2)>0 &&
           !FN(0x45f870,int,uint8_t*,int)(t,0x1000))o.flags|=OwnChainsaw;
    if(unsupported)o.flags|=OwnUnsupported;
    return o;
}
static MoveParams prediction_params(const OwnMotion &motion){
    return {motion.gain,motion.damp,motion.flags,{},motion.radius*.25f};
}
#ifdef DRTC_ROAD_BENCH
// Pair nearby blocker geometry with IM anchors. The live footprint and the
// latest published box can differ when the guest pushes a movable prop.
static void trace_blockers(FILE *log,uint64_t us,const PlayerMotion &m,unsigned seat,
                           const Actor *list,unsigned count,uint32_t scene_tick,bool host){
    if(!log||!getenv("DRTC_TEST_BLOCKERS")||!getenv("DRTC_FAKE_STEAM"))return;
    for(unsigned i=0;i<count;i++){
        const auto &a=list[i];
        if(a.room!=m.room||!prop_blocks(a)||!a.id||a.id>Capacity)continue;
        const float x=(a.x+int8_t(a.upper))*.25f,y=a.y*.25f,w=a.seat*.5f,h=a.aim_angle*.1f;
        if(std::abs(x-m.own.x)>w+32||std::abs(y-m.own.y)>h+32)continue;
        fprintf(log,"BX,%c,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%u,%u",
            host?'H':'G',(unsigned long long)us,m.epoch,seat,unsigned(m.room),m.tick,scene_tick,
            unsigned(a.id),unsigned(a.generation),unsigned(a.visual),unsigned(a.pose),
            m.own.x,m.own.y,m.own.radius*.25f,x,y,w,h,unsigned(m.own.ticks),m.input_ack);
        if(host){
            const auto t=thing(a.id);
            if(t&&field(t,0)==a.id&&t[4]==m.room&&(life[a.id]?life[a.id]:1)==a.generation)
                fprintf(log,",%.4f,%.4f,%.4f,%.4f,%.4f,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
                    *(const float*)(t+0x2c),*(const float*)(t+0x30),*(const float*)(t+0xac),
                    *(const float*)(t+0xb0),*(const float*)(t+0x34),unsigned(t[2]),unsigned(t[3]),
                    unsigned(t[9]),unsigned(t[0xa]),unsigned(t[0xb]),unsigned(t[0xc]),unsigned(t[0xd]),
                    unsigned(t[0x10]),unsigned(t[0x1a5]),unsigned(field(t,0x202)));
        }
        fputc('\n',log);
    }
}
#endif
static void send_positions(){
    const uint64_t now_us=monotonic_us();
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];auto &a=anchors[seat];
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||!a.previous.frame||p.mission_epoch!=epoch||
           a.previous.epoch!=epoch || a.previous.room!=published_tiles[seat].room)continue;
        PlayerMotion m=a.previous;m.tick=*(const uint32_t*)0x7cba40;
        std::fill_n(m.actions,4,PlayerAction{});
        m.mask=0;memset(m.anim,0,sizeof(m.anim));
        memset(m.weapon,0,sizeof(m.weapon));memset(m.attack_ack,0,sizeof(m.attack_ack));memset(m.attack_state,0,sizeof(m.attack_state));
        std::fill_n(m.wield,4,WeaponPose{});
        m.input_ack=p.applied_input;m.own={};m.arrival_car={};m.arrival_wheels={};
        for(int i=0;i<4;i++){
            auto t=survivor[i];const auto &v=a.players[i];
            if(!v.id||!t||t!=thing(v.id)||field(t,0)!=v.id||t[4]!=m.room||
               (life[v.id]?life[v.id]:1)!=v.generation)continue;
            m.mask|=uint8_t(1u<<i);
            m.positions[i]={coordinate(t,0x2c),coordinate(t,0x30),coordinate(t,0x34)};
            m.anim[i]=uint8_t((t[8]!=0?1u:0u)|(std::min<unsigned>(2,t[0x152])<<1));
            m.weapon[i]=actor_equipped_weapon(t);
            if(!v.upper)m.wield[i]=native_weapon_pose(t,m.weapon[i]);
            if(i>0)m.attack_ack[i]=peers[i-1].last_attack_ack;
            m.attack_state[i]=host_survivor_attack_bits(t,i);
            if(!v.upper){
                auto &action=m.actions[i];
                action.aim=encode_actor_aim(t);
                action.ticks=uint8_t(std::clamp(*(int*)(t+0x22c),0,15));
                action.pause=native_hit_pause(t,action.ticks);
                action.stamp=host_actions[v.id].capture(epoch,v.generation,m.tick,action.ticks,action.pause,false);
            }
            if(i==seat){
                m.own=own_motion(t);
                if(m.own.flags&OwnPresent){
                    m.own.ticks=p.input_ticks;
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM"))
                        if(auto log=animlog::open(save_dir))
                            fprintf(log,"IM,H,%llu,%u,%d,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f,%u,%u,%u,%d,%d,%d,%u\n",
                                (unsigned long long)now_us,m.epoch,seat,unsigned(m.room),unsigned(v.id),
                                unsigned(v.generation),m.tick,unsigned(m.own.ticks),m.input_ack,
                                m.own.x,m.own.y,m.own.vx,m.own.vy,unsigned(m.own.flags),unsigned(t[0x27e]),
                                unsigned(field(t,0x25e)),int(int8_t(t[0x190])),*(int*)(t+0x22c),
                                *(int*)(t+0x254),unsigned(t[0xe]));
                    const auto &published=published_actors[seat];
                    if(animlog::enabled()&&published.epoch==m.epoch&&published.room==m.room)
                        trace_blockers(animlog::open(save_dir),now_us,m,seat,published.values,published.count,0,true);
#endif
                    const auto blocker=OwnNoCollide|OwnFrozen|OwnInputBlocked|OwnUnsupported;
                    if(!(m.own.flags&blocker) && !t[0x64] && !field(t,0x200) && !field(t,0x202) && !field(t,0x204) &&
                       !hold_since && !p.input_barrier && !p.repairing_scene && !vote_showing() &&
                       !(panel::view.opened&(1u<<seat)) && p.door_visit.first && !p.door_visit.used)
                        m.own.flags|=OwnDoorReady;
                }
            }
        }
        // Sent on every host tick (Protocol 24 Step 5), changed or not: the guest's own prediction is rebased
        // on each one and a lost packet is replaced by the next tick's.
        if(!m.mask){
            continue;
        }
        if((m.mask&(1u<<seat))&&mission_car&&mission_car_epoch==epoch&&host_wheels.count&&
           host_wheel_epoch==epoch&&host_wheel_car==mission_car&&field(survivor[seat],0x54)==mission_car){
            const auto car=thing(mission_car);
            if(field(car,0)==mission_car&&car[4]==m.room&&int8_t(car[0x23a])==-2){
                const unsigned wheel=1+(host_wheels.bits&1u);
                m.arrival_wheels=host_wheels;
                m.arrival_car={mission_car,uint16_t(life[mission_car]?life[mission_car]:1),
                               coordinate(car,0x2c),coordinate(car,0x30),coordinate(car,0x34),
                               uint8_t((wheel<<1)|(car[8]!=0))};
            }
        }
        SteamNetConnectionRealTimeStatus_t status{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets&&(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)!=k_EResultOK||
                     lanes[0].m_usecQueueTime>=100000)){
            continue;
        }
        bool sent;
        const auto before=p.session.utx;
        const uint64_t now_ms=now_us/1000;
        // Door proof (Protocol 27): the destination window for the guest's terrain cache, plus the patch ticket
        // while a matched resident patch is confirmed for this room.
        const bool confirmed=p.door_proof_until>now_ms && p.door_proof_room==m.room && !p.hiccup.stopped &&
                             !p.repairing_scene && !p.input_barrier && (m.own.flags&OwnPresent) && p.patch_slot.take_proof(now_ms);
        if(confirmed){
            drnet::DoorProof proof=p.door_proof;
            if(!(p.proof_until>now_ms && p.patch_slot.patch.destination==m.room))proof.patch_ticket=0;
            uint8_t wire[sizeof(m)+sizeof(proof)];memcpy(wire,&m,sizeof(m));memcpy(wire+sizeof(m),&proof,sizeof(proof));
            sent=send_unreliable(p,Type::PlayerMotion,wire,sizeof(wire));
        }else sent=send_unreliable_motion(p,m);
        if(!sent)close_connection(p,"Player position send failed");
        else if(p.session.utx!=before){a.previous=m;a.last_sent_us=now_us;}
    }
}
// Per-step nearest 12, 30 Hz wider set of moving zombies, props and residents in and near each guest's published view,
// on lane 0 (ActorMotion). Spawns, despawns, kind, look and state stay in the reliable scene: only actors the
// guest's last published scene has are sent, under that scene's identity (id + generation), and the guest
// ignores any other. An actor is sent while its position or animation changed in the last 250 ms.
static constexpr uint64_t ActorMotionGapUs=1000000/30,ActorMotionLingerUs=250000;
static constexpr int ActorMotionMarginQpx=4*16*4; // 4 tiles beyond the published window
struct ActorStream {uint32_t epoch;uint8_t room;uint64_t sent_us,refresh[Capacity+1];ActorPose last[Capacity+1];uint64_t changed_us[Capacity+1],pose_sent_us[Capacity+1];};
static ActorStream actor_stream[4];
static void send_actor_motion(uint64_t now_us){
    static MotionCandidate picks[Capacity];
    static ActorPose fresh[Capacity];
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];auto &st=actor_stream[seat];
        const auto &pa=published_actors[seat];const auto &pt=published_tiles[seat];
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||p.mission_epoch!=epoch||pa.epoch!=epoch||!pa.count||
           pt.room!=pa.room||!anchors[seat].previous.frame||
           anchors[seat].previous.epoch!=epoch || anchors[seat].previous.room!=pa.room)continue;
        if(st.epoch!=epoch||st.room!=pa.room){memset(&st,0,sizeof(st));st.epoch=epoch;st.room=pa.room;}
        const uint64_t slot=pacing_slot(st.sent_us,now_us,ActorMotionGapUs);
        const int x0=pt.left*64-ActorMotionMarginQpx,x1=(pt.left+Columns)*64+ActorMotionMarginQpx;
        const int y0=pt.top*64-ActorMotionMarginQpx,y1=(pt.top+Rows)*64+ActorMotionMarginQpx;
        // Nearest to the hero this seat watches (as publish() picks it), else to the window centre.
        int cx=(x0+x1)/2,cy=(y0+y1)/2;
        uint8_t *hero=survivor[seat];
        for(int w=0;w<4&&!hero;w++)hero=survivor[w];
        if(hero&&hero[4]==pa.room){cx=coordinate(hero,0x2c);cy=coordinate(hero,0x30);}
        unsigned n=0;
        for(unsigned i=0;i<pa.count;i++){
            const Actor &v=pa.values[i];
            if((v.kind!=2&&v.kind!=4&&(v.kind!=3||v.step))||v.room!=pa.room||!v.id||v.id>Capacity)continue;
            auto t=thing(v.id);
            if(field(t,0)!=v.id||t[4]!=v.room||(life[v.id]?life[v.id]:1)!=v.generation)continue;
            if(v.kind==2&&t[2]!=2)continue;
            if(v.kind==4&&(t[2]!=1||seat_of(t)>=0))continue;
            if(v.kind==3&&(t[2]<=2||field(t,0x54)||v.pose==FireOnly))continue;
            Actor live=v;
            live.x=coordinate(t,0x2c);live.y=coordinate(t,0x30);live.z=coordinate(t,0x34);live.facing=t[8]!=0;
            if(v.kind==2){
                live.step=t[0x153]&1;live.pose=t[0x23a]&3;
                live.zombie_gait=zombie_gait(t[0x152],t[0x239]);
            }else if(v.kind==4)live.step=std::min<unsigned>(2,t[0x152]);
            const ActorPose pose{v.id,uint16_t(v.generation),live.x,live.y,live.z,uint8_t(v.kind==3?0:actor_anim(live)),
                uint8_t(v.kind==2?attack_phase(*(int*)(t+0x22c)):0)};
            auto &last=st.last[v.id];
            if(!last.id)last=pose; // first sight: the scene has it; send once it moves
            else if(memcmp(&last,&pose,sizeof(pose))){last=pose;st.changed_us[v.id]=now_us;}
            if(!st.changed_us[v.id]||now_us>st.changed_us[v.id]+ActorMotionLingerUs)continue;
            if(live.x<x0||live.x>x1||live.y<y0||live.y>y1)continue;
            const int64_t dx=live.x-cx,dy=live.y-cy;
            fresh[n]=pose;picks[n]={dx*dx+dy*dy,st.pose_sent_us[v.id],uint16_t(n)};++n;
        }
        if(!n)continue;
        if(!slot&&n>12){
            std::nth_element(picks,picks+12,picks+n,[](const MotionCandidate &a,const MotionCandidate &b){
                return a.distance<b.distance||(a.distance==b.distance&&a.i<b.i);
            });
            n=12;
        }else if(n>unsigned(ActorMotionMax)){
            select_motion_candidates(picks,n);
            n=ActorMotionMax;
        }
        std::sort(picks,picks+n,[](const MotionCandidate &a,const MotionCandidate &b){return fresh[a.i].id<fresh[b.i].id;});
        ActorMotion m{};m.tick=*(const uint32_t*)0x7cba40;m.epoch=epoch;m.frame=anchors[seat].previous.frame;m.room=pa.room;m.count=uint8_t(n);
        for(unsigned k=0;k<n;k++)m.poses[k]=fresh[picks[k].i];
        const size_t bytes=ActorMotionHeader+n*sizeof(ActorPose);
        if(!valid_actor_motion(m,bytes))continue;
        SteamNetConnectionRealTimeStatus_t status{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets&&(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)!=k_EResultOK||
                     lanes[0].m_usecQueueTime>=100000))continue;
        const auto before=p.session.utx;
        if(send_unreliable(p,Type::ActorMotion,&m,bytes)&&p.session.utx!=before){
            if(slot)st.sent_us=slot;
            for(unsigned k=0;k<n;k++)st.pose_sent_us[m.poses[k].id]=now_us;
        }
    }
}
// Run before drawing, even if the render loop later stalls. The normal network tick
// remains a fallback for transitions that bypass the native world update.
static uint64_t last_step_us;
static void step_motion(uint64_t now){
    const unsigned hz=std::clamp(movement_hz,20u,60u);
    // At 60 Hz every native step counts, even two steps in a single render.
    const uint64_t slot=hz==60?now:pacing_slot(last_step_us,now,1000000ull/hz);
    if(!slot)return;
    last_step_us=slot;
    send_positions();send_actor_motion(now);
    if(sockets)for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)
        sockets->FlushMessagesOnConnection(p.connection);
}
// Part D: each guest gets the blood events of its published room on lane 2. Every event of the last RepeatMs
// rides along in each send (at most one per motion tick), so a lost packet is covered by the next and the guest
// plays each sequence number once.
struct BloodStream {uint32_t epoch,newest;uint8_t room;};
static BloodStream blood_stream[4];
static void send_fx(){
    static uint64_t last_sent_seq;
    struct Clear {uint32_t epoch=0;uint8_t room=0,left=0;};
    static Clear clear[4];
    if(!fx::captured_seq||fx::captured_seq==last_sent_seq||!epoch||!fx::rooms.count)return;
    last_sent_seq=fx::captured_seq;
    if(animlog::enabled()){
        auto *log=animlog::open(save_dir);
        const auto at=monotonic_us();
        for(unsigned r=0;r<fx::rooms.count;r++){
            const auto &f=fx::rooms.rooms[r];
            if(f.epoch!=epoch||!f.count)continue;
#ifdef DRTC_ROAD_BENCH
            const bool split=(int(f.room)!=*(const int*)0x9d6294);
#endif
            for(unsigned i=0;i<f.count;i++){
                const auto &s=f.sprites[i];
                animlog::event(log,at,"combat-fx-host",s.kind,s.id,s.layer());
#ifdef DRTC_ROAD_BENCH
                if(split)animlog::event(log,at,"combat-fx-split",s.kind,s.id,f.room);
#endif
            }
        }
    }
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];
        const auto &view=published_actors[seat];
        auto &pending=clear[seat];
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||view.epoch!=epoch||view.room>=200){
            pending={};continue;
        }
        if(pending.epoch!=epoch||pending.room!=view.room)pending={epoch,view.room,0};
        const auto *captured=fx::rooms.find_room(epoch,view.room);
        if(!captured)continue;
        // New sprites and changing animation frames go out immediately.
        // Static and freely moving effects receive alternate-tick corrections.
        static drfx::RoomCapture prior[4];
        auto &before=prior[seat];
        drfx::Sprite updates[drfx::FrameCap];
        unsigned total=0;
        fx::EventMotion motion[drfx::FrameCap]{};
        for(unsigned j=0;j<captured->count;++j){
            auto s=captured->sprites[j];
            bool skip=false;
            if(before.epoch==epoch&&before.room==view.room&&captured->tick-before.tick<=2){
                for(unsigned k=0;k<before.count;++k){
                    const auto &old=before.sprites[k];
                    if(s.event!=old.event)continue;
                    const unsigned dt=captured->tick-before.tick;
                    const bool identical=!memcmp(&old,&s,sizeof(s));
                    s.track(old,dt);
                    // Always send the first moving correction and any abrupt
                    // direction change. Thin only intervening steady updates.
                    auto &velocity=fx::motion[seat][k];
                    const bool steady=velocity.event==s.event&&velocity.tick==before.tick&&
                        std::abs(int(velocity.vx)-s.vx)<=1&&std::abs(int(velocity.vy)-s.vy)<=1;
                    skip=(fx::captured_seq&1)&&dt<=1&&(identical||
                         (steady&&s.mobile()&&s.kind!=drfx::Trail&&old.id==s.id&&old.flags==s.flags&&
                          (!drfx::Emitters::fragment(s)||!memcmp(s.rgba,old.rgba,sizeof(s.rgba)))&&
                          old.kind==s.kind&&std::abs(int(s.x)-old.x)<=16&&std::abs(int(s.y)-old.y)<=16));
                    break;
                }
            }
            motion[j]={s.event,captured->tick,s.vx,s.vy};
            if(!skip)updates[total++]=s;
        }
        memcpy(fx::motion[seat],motion,sizeof(motion));
        before=*captured;
        if(!total&&captured->count)continue;
        if(!total&&!pending.left)continue;
        const unsigned parts=total?(total+drfx::Cap-1)/drfx::Cap:1u;
        bool sent=false;
        for(unsigned part=0;part<parts;part++){
            drfx::Frame f{};
            f.tick=captured->tick;f.epoch=epoch;f.seq=uint16_t(fx::captured_seq);f.room=view.room;
            f.part=uint8_t(part);f.parts=uint8_t(parts);
            const unsigned off=part*drfx::Cap;
            const unsigned n=std::min<unsigned>(drfx::Cap,total-off);
            f.count=uint8_t(n);
            if(n)memcpy(f.sprites,updates+off,n*sizeof(drfx::Sprite));
            if(send_unreliable(p,Type::CombatFx,&f,drfx::Header+n*sizeof(drfx::Sprite))){
                sent=true;
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled())if(auto *log=animlog::open(save_dir))
                    fprintf(log,"X,H,%llu,%u,%u,%u,%u,%u,%u,%u,%u\n",(unsigned long long)monotonic_us(),
                            f.epoch,f.room,f.seq,f.tick,f.part,f.parts,f.count,seat);
#endif
            }
        }
        if(sent){
            if(total)pending.left=3;else --pending.left;
            if(animlog::enabled()&&total)
                animlog::event(animlog::open(save_dir),monotonic_us(),"combat-fx-send",view.room,total,seat);
        }
    }
}
static void send_blood(){
    const uint64_t now_ms=GetTickCount64();
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];auto &st=blood_stream[seat];
        const auto &pa=published_actors[seat];
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||p.mission_epoch!=epoch||pa.epoch!=epoch||pa.room>=200)continue;
        drblood::Events e;
        const unsigned n=blood_log.collect(epoch,pa.room,now_ms,e);
        if(!n)continue;
        const size_t bytes=drblood::EventsHeader+n*sizeof(drblood::Event);
        if(!drblood::valid(e,bytes))continue;
        if(send_unreliable(p,Type::BloodEvents,&e,bytes)){
            st={epoch,e.events[n-1].seq,pa.room};
        }
    }
}
// Protocol 42: the lines host_report noted, each to the guests whose published room has its thing, read now that
// the caller has coloured it. The same line on the same thing again within 10 ticks (one renewed every tick) isn't
// sent again: the guest's copy is still up.
// Tests only (DRTC_TEST_PARTICLE_DUMP): twice a second, the live particles (pool of 1024 x 0xe8 at 0x6e3de0, live
// while +0xd4 is set) within 48 px of a player's survivor, with their sprite, update and draw routines, timer and colour.
static void dump_particles(){
    static const bool on=getenv("DRTC_TEST_PARTICLE_DUMP")!=nullptr;
    if(!on)return;
    static uint64_t at;const uint64_t now=GetTickCount64();
    if(now-at<500)return;
    at=now;
    for(int s=0;s<4;s++){
        auto *t=survivor[s];if(!t)continue;
        const float sx=*(const float*)(t+0x2c),sy=*(const float*)(t+0x30);
        int logged=0;
        for(int i=0;i<1024&&logged<12;i++){
            auto *p=(const uint8_t*)0x6e3de0+i*0xe8;
            if(!*(const uint32_t*)(p+0xd4))continue;
            const float dx=*(const float*)(p+0x14)-sx,dy=*(const float*)(p+0x18)-sy;
            if(dx*dx+dy*dy>48.f*48.f)continue;
            ++logged;char l[220];
            snprintf(l,sizeof(l),"test: particle P%d #%d at %+.0f,%+.0f sprite %d upd %06x draw %06x timer %d rgb %.2f %.2f %.2f a %.2f e0 %d",
                     s+1,i,dx,dy,*(const int*)(p+0x78),*(const uint32_t*)(p+0xd4),*(const uint32_t*)(p+0xd8),*(const int*)(p+0xbc),
                     *(const float*)(p+0x84),*(const float*)(p+0x88),*(const float*)(p+0x8c),*(const float*)(p+0x90),*(const int*)(p+0xe0));
            log_line(l);
        }
    }
}
static void send_floats(){
    using namespace float_host;
    const auto now=monotonic_ms();
    dump_particles();
    auto publish=[&](const drfloat::Text& m,bool clear){
        (void)clear;
        for(int seat=1;seat<4;seat++){
            auto &peer=peers[seat-1];const auto &pa=published_actors[seat];
            if(peer.session.phase!=drnet::Phase::Ready||!peer.has_view||peer.mission_epoch!=epoch||pa.epoch!=epoch||pa.room!=m.room)continue;
            peer.lines.add(m,now);
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled()&&getenv("DRTC_TEST_NPC_LOG")&&(clear||drfloat::trader_label(m.text,m.length)))
                animlog::event(animlog::open(save_dir),monotonic_us(),"trader-queue",m.id,m.generation,
                    (seat+1)*256+(clear?0:uint8_t(m.text[m.length-1])));
            if(drfloat::death_label(m.text,m.length)&&animlog::enabled())
                animlog::event(animlog::open(save_dir),monotonic_us(),"skull-queued",m.id,m.generation,seat+1);
#endif
        }
    };
    const unsigned n=std::min(pending_count,32u);pending_count=0;
    const uint32_t tick=*(const uint32_t*)0x530320;
    for(unsigned i=0;i<n;i++){
        const auto pe=pending[i];auto *t=thing(pe.id);auto *p=pe.particle;
        if(t[4]>=200||field(t,0)!=pe.id)continue;
        drfloat::Text m{};m.epoch=epoch;m.id=pe.id;m.generation=life[pe.id]?life[pe.id]:1;m.room=t[4];
        auto &last=sent[pe.id];
        const bool same=last.epoch==epoch&&last.generation==m.generation&&last.room==m.room;
        if(pe.clear){
            if(!same||!drfloat::trader_label(last.text,last.length))continue;
            drfloat::blank(m);
        }else{
            if(!p||*(uint8_t**)(t+0x88)!=p||*(uintptr_t*)(p+0xd4)!=0x446e50u)continue;
            const int timer=*(const int*)(p+0xbc);
            if(timer<=0)continue;
            const char *s=*(const char**)(p+0xdc);
#ifdef DRTC_ROAD_BENCH
            if(s&&getenv("DRTC_TEST_NPC_LOG")&&*(int*)(p+0x70)>0&&*(int*)(p+0x70)<=3){
                static bool seen[256]{};
                const int len=*(int*)(p+0x70);
                if(drfloat::trader_label(s,len)&&!seen[uint8_t(s[len-1])]){
                    seen[uint8_t(s[len-1])]=true;
                    char line[112];snprintf(line,sizeof(line),"test: short label %u length %d style %u icon %u timer %d",pe.id,len,
                        uint8_t(s[0])>=128?uint8_t(s[0]):0,uint8_t(s[len-1])>=128||s[len-1]=='$'?uint8_t(s[len-1]):0,timer);
                    log_line(line);
                }
            }
#endif
            if(!s||!drfloat::copy_text(m,s,unsigned(std::clamp(*(const int*)(p+0x70),0,200))))continue;
            m.instant=*(const int*)(p+0x68)?1:0;
            m.duration=uint16_t(std::min(timer,int(drfloat::MaxDuration)));
            int lift=20;
            if(t[2]==1){ // a survivor's line sits on its head (0x446e50: its head sprite's +0xe)
                auto *head=FN(0x45b580,const uint8_t*,uint8_t*,void*)(t,FN(0x45c500,void*,uint8_t*)(t));
                if(head)lift=*(const int16_t*)(head+0xe);
            }
            m.lift=uint8_t(std::clamp(lift,1,64));
            for(int c=0;c<3;c++){const float v=*(const float*)(p+0x84+4*c);m.rgb[c]=uint8_t(std::isfinite(v)?std::clamp(v,0.f,1.f)*255.f+.5f:255.f);}
        }
        if(drfloat::trader_label(m.text,m.length)&&npcdlg::table.occupied(epoch,m.id,m.generation))continue;
        if(!drfloat::valid(m))continue;
        if(same&&last.length==m.length&&!memcmp(last.text,m.text,m.length)&&tick-last.tick<10)continue;
        static_cast<drfloat::Text&>(last)=m;
        last.tick=tick;last.refreshed=now;
        publish(m,pe.clear);
    }
    for(const auto &s:npcdlg::table.slots){
        if(!s.active||!s.viewers||s.epoch!=epoch||!s.npc_id||s.npc_id>drfloat::Capacity)continue;
        auto &last=sent[s.npc_id];
        if(last.epoch!=epoch||last.generation!=s.npc_gen||!drfloat::trader_label(last.text,last.length))continue;
        drfloat::blank(last);last.tick=tick;last.refreshed=now;
        publish(last,true);
    }
    if(npcdlg::host_viewing()){
        // A participant can be trading, a camper may have left or its
        // actor slot may already have been reused. Never revive those.
        for(unsigned id=1;id<=drfloat::Capacity;++id){
            auto &last=sent[id];
            if(!last.id||last.epoch!=epoch||!drfloat::trader_label(last.text,last.length))continue;
            auto *actor=thing(id);
            const uint32_t gen=life[id]?life[id]:1;
            if(!drfloat::refresh_trader(last,epoch,gen,actor[4],now-last.refreshed)||
               field(actor,0)!=id||actor[2]!=1||!*(void**)(actor+0x94)||seat_of(actor)>=0||
               npcdlg::table.occupied(epoch,uint16_t(id),gen)||!seat_alive(actor))continue;
            last.refreshed=now;
            publish(last,false);
        }
    }
    // Protocol 45: the pain glyphs thrown since, each to the guests in its room.
    const unsigned g=std::min(thrown_count,8u);thrown_count=0;
    for(unsigned i=0;i<g;i++){
        const auto &th=thrown[i];
        drfloat::Glyph m{};m.epoch=epoch;m.id=th.id;m.generation=life[th.id]?life[th.id]:1;m.room=th.room;
        m.glyph=th.glyph;m.push=th.push;m.x=th.x;m.y=th.y;
        if(!drfloat::valid(m))continue;
        for(int seat=1;seat<4;seat++){
            auto &peer=peers[seat-1];const auto &pa=published_actors[seat];
            if(peer.session.phase!=drnet::Phase::Ready||!peer.has_view||peer.mission_epoch!=epoch||pa.epoch!=epoch||pa.room!=m.room)continue;
            peer.glyphs.add(m,now);
        }
        if(static const bool gl=getenv("DRTC_TEST_GLYPH_LOG")!=nullptr;gl){ // tests only
            char l[96];snprintf(l,sizeof(l),"test: glyph %02x id %u at %.1f,%.1f push %d",m.glyph,m.id,m.x,m.y,m.push);log_line(l);}
    }
    // Protocol 46: the fire smoke made since, each to the guests in its room.
    const unsigned sm=std::min(smoked_count,8u);smoked_count=0;
    for(unsigned i=0;i<sm;i++){
        const auto &m=smoked[i];
        if(m.epoch!=epoch)continue;
        for(int seat=1;seat<4;seat++){
            auto &peer=peers[seat-1];const auto &pa=published_actors[seat];
            if(peer.session.phase!=drnet::Phase::Ready||!peer.has_view||peer.mission_epoch!=epoch||pa.epoch!=epoch||pa.room!=m.room)continue;
            peer.smoke.add(m,now);
        }
        if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl){ // tests only
            char l[112];snprintf(l,sizeof(l),"test: smoke id %u at %.1f,%.1f spread %u,%u drift %d",m.id,m.x,m.y,m.w,m.h,m.drift);log_line(l);}
    }
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];const auto &pa=published_actors[seat];
        if(!p.patch_lane||p.session.phase!=drnet::Phase::Ready||!p.has_view||pa.epoch!=epoch)continue;
        auto send=[&](auto &q,Type t){
            if(const auto bytes=q.due(epoch,pa.room,now))send_unreliable(p,t,q.events,bytes);
        };
        send(p.lines,Type::FloatText);send(p.glyphs,Type::PainGlyph);send(p.smoke,Type::FireSmoke);
    }
}
static Actor display_actor(const Actor &a){
    Actor v=a;
    if(a.kind==1&&visible_motion.frame>=replica.shown.header.number&&visible_motion.epoch==replica.shown.header.epoch&&
       visible_motion.room==a.room&&(visible_motion.mask&(1u<<a.seat))){
        const auto &p=visible_motion.positions[a.seat];v.x=p.x;v.y=p.y;v.z=p.z;
        v.facing=visible_motion.anim[a.seat]&1u;v.step=visible_motion.anim[a.seat]>>1;
        v.weapon=visible_motion.weapon[a.seat];v.wield=visible_motion.wield[a.seat];
        if(visible_motion.attack_state[a.seat]&2u)v.swing_ticks=std::max<uint8_t>(v.swing_ticks,8);
        else v.swing_ticks=0;
    }
    return v;
}
// Guest-side animation clocks of zombies and residents (guest_anim.h). Each reads the committed scene's
// countdowns once per scene, on the arrival clock, and is read back at the actor's drawn (delayed) time.
struct ActorAnimClock {
    uint32_t epoch=0,generation=0,frame=0;uint8_t kind=0,room=255;
    guestanim::ZombieAttack attack;
#ifdef DRTC_ROAD_BENCH
    guestanim::ZombieAttack arrival_attack;
#endif
    guestanim::Countdown flash;guestanim::HumanSwing swing;
    // Protocol 33: a survivor's hurt flash, or the car's shake (negative on the host: hurt_sign), counted down
    // locally one per tick, as every thing's update does (0x456a5d).
    guestanim::Countdown hurt;int hurt_sign=1;
    double head_at=0;uint8_t head_ticks=0;
    uint8_t head_at_time(double at)const{
        const int elapsed=int(std::clamp((at-head_at)/guestanim::TickMs,0.,255.));
        return uint8_t(std::max(0,int(head_ticks)-elapsed));
    }
    int hurt_at(double t)const{return hurt_sign*hurt.value(t);}
    struct Held {double at;uint8_t seat;};
    Held held[8]{};unsigned held_count=0;
    // The tilt at the drawn time, blended between the scenes either side of it: a fall takes 27 native ticks and
    // scenes come a few times as slowly, so the guest drew only 5 of its poses. Scenes further apart than a
    // quarter second (a gap) aren't blended.
    float tilt_at(const Actor &a,double t)const{
        if(!held_count)return zombie_tilt(a);
        for(unsigned i=held_count;i-->0;){
            if(held[i].at>t&&i)continue;
            const float from=float(int8_t(held[i].seat));
            if(held[i].at>t||i+1>=held_count)return from;
            const double span=held[i+1].at-held[i].at;
            if(!(span>0.&&span<250.))return from;
            const float f=float(std::clamp((t-held[i].at)/span,0.,1.));
            return from+f*(float(int8_t(held[i+1].seat))-from);
        }
        return float(int8_t(held[0].seat));
    }
};
static ActorAnimClock anim_clocks[Capacity+1];
static uint32_t anim_scene_frame,anim_scene_epoch;
static uint64_t anim_scene_at;
static uint64_t scene_received_us;
static double pending_attack_ms,committed_attack_ms,pending_tick_ms,committed_tick_ms;
static ActorAnimClock &actor_clock(const Actor &raw,uint32_t scene_epoch){
    auto &c=anim_clocks[std::min<unsigned>(raw.id,Capacity)];
    if(c.epoch!=scene_epoch||c.generation!=raw.generation||c.kind!=raw.kind||c.room!=raw.room){
        c=ActorAnimClock{};c.epoch=scene_epoch;c.generation=raw.generation;c.kind=raw.kind;c.room=raw.room;
    }
    return c;
}
static ActorAnimClock &anim_clock(const Actor &raw,uint32_t scene_epoch){
    auto &c=actor_clock(raw,scene_epoch);
    if(c.frame!=anim_scene_frame){
        c.frame=anim_scene_frame;
        const double at=double(anim_scene_at);
        if(raw.kind==2){
            c.flash.observe(raw.swing_ticks,9,at);
            if(c.held_count==8){std::move(c.held+1,c.held+8,c.held);--c.held_count;}
            c.held[c.held_count++]={at,raw.seat};
        }else{
            if(raw.kind!=3){
                c.swing.observe(raw.swing_ticks,raw.hit_pause,raw.action.serial?committed_tick_ms:at);
                c.head_at=at;c.head_ticks=raw.head_ticks;
            }
            if(raw.flash&&(raw.flash<0?-1:1)!=c.hurt_sign){
                c.hurt.reset();c.hurt_sign=raw.flash<0?-1:1;
            }
            c.hurt.follow(std::abs(int(raw.flash)),at);
        }
    }
    return c;
}
static bool end_view(Peer &p){
    if(!p.has_view)return true;
    int seat=int(&p-peers)+1;
    if(seat>=1&&seat<4){published_actors[seat]={};memset(&actor_stream[seat],0,sizeof(actor_stream[seat]));}
    p.has_view=false;p.door_visit={};p.pending_door={};p.door_tap={};p.playback={};p.seen_delay_ms=0;p.latch.reset();p.input={};p.input_at=0;
    p.eval_attack_seq=0;p.last_attack_ack=0;p.attack_wait={};p.last_attack_accepted=false;
    return send_packet(p,Type::MissionEnd,&p.mission_epoch,sizeof(p.mission_epoch));
}
// Age of the oldest reliable byte to this guest still queued or unacknowledged, or Steam's lane 1 queue
// time if longer (Protocol 24 Step 6).
static uint64_t reliable_backlog_us(Peer &p,int seat,uint64_t now_us,uint64_t &outstanding){
    uint64_t queue_us=0;
    outstanding=0;
    if(sockets&&p.connection){
        SteamNetConnectionRealTimeStatus_t status{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)==k_EResultOK){
            outstanding=uint64_t(std::max(0,status.m_cbPendingReliable))+uint64_t(std::max(0,status.m_cbSentUnackedReliable));
            queue_us=uint64_t(std::max<int64_t>(0,lanes[1].m_usecQueueTime));
        }else if(p.hiccup.stopped||p.hiccup.keyframe_in_flight){
            // A missing observation cannot establish progress or a drained keyframe.
            outstanding=UINT64_MAX;
            return HiccupGate::StopUs;
        }
    }
    return std::max(p.backlog.age_us(outstanding,now_us),queue_us);
}
static int watched_survivor(int seat){
    auto &pref=watching[seat];
    if(survivor[seat]){pref={};return seat;}
    if(pref.epoch==epoch&&pref.owner==seats[seat].id&&pref.seat<4&&survivor[pref.seat])return pref.seat;
    pref={};
    int watch=0;
    while(watch<4&&!survivor[watch])++watch;
    return watch;
}
// What a guest's view follows: watched_survivor's survivor. Once the whole team is dead the game counts down its
// death fade (0x9d62a4, _game_update_things) to the game-over screen, its camera still on the dead; the view then
// stays on the body it last followed, sent as that seat's player (dead_seat) so the guest's camera finds it.
static uint8_t *view_hero(int seat,int &watch){
    watch=watched_survivor(seat);
    if(watch<4){
        auto t=survivor[watch];const int id=field(t,0);
        if(id>0&&id<=Capacity)
            last_view[seat]={t,id,epoch,watch,{*(const uint32_t*)0x7cba40,life[id],*(int*)(t+0x148)}};
        return t;
    }
    auto &l=last_view[seat];
    if(dead_view(l)){watch=l.watch;return l.t;}
    return nullptr;
}
// _map_exists/_map_tile read this descriptor without generating or selecting a map.
static drstudy::ResidentTiles resident_grid(unsigned room){
    drstudy::ResidentTiles grid{};
    if(room>=200)return grid;
    const auto *d=(const uint8_t*)0x86dbc0+0x34*room;
    memcpy(&grid.base,d+4,sizeof(grid.base));
    memcpy(&grid.w,d+8,4);memcpy(&grid.h,d+12,4);
    return grid;
}
static void offer_patch(Peer &p,const Frame &h,const Actor &hero,uint64_t now){
    p.pending_patch={};
    if(h.spectator || !h.door_count || p.proof_until || p.repairing_scene || p.input_barrier ||
       p.hiccup.stopped || p.hiccup.keyframe_in_flight || !p.patch_slot.budget(now))return;
    if(!p.patch_lane)return;
    const auto source=resident_grid(h.room);
    int best=17;
    const uint8_t *link=nullptr;
    for(unsigned i=0;i<h.door_count;++i){
        int x=h.left+h.doors[i].column,y=h.top+h.doors[i].row;
        int dx=x-hero.x/64,dy=y-hero.y/64,distance=dx*dx+dy*dy;
        if(distance>=best)continue;
        auto t=source.at(x,y);
        if(!t || !can_enter_link(t[0],int8_t(t[0xe8])) ||
           !drstudy::resolved_link(h.room,t[0],t[0xfa],t[0xfc],t[0xfd]) || !resident_grid(t[0xfa]).at(t[0xfc],t[0xfd]))continue;
        best=distance;link=t;
    }
    if(!link)return;
    auto grid=resident_grid(link[0xfa]);
    if(grid.w<PatchSide || grid.h<PatchSide)return;
    RoomPatch patch{};
    patch.epoch=h.epoch;patch.ticket=h.number;patch.seat=h.seat;patch.id=hero.id;patch.generation=hero.generation;
    patch.source=h.room;patch.destination=link[0xfa];patch.width=uint16_t(grid.w);patch.height=uint16_t(grid.h);
    patch.left=uint16_t(std::clamp(int(link[0xfc])-PatchSide/2,0,grid.w-PatchSide));
    patch.top=uint16_t(std::clamp(int(link[0xfd])-PatchSide/2,0,grid.h-PatchSide));
    const auto &prev=p.patch_slot.patch;
    if(prev.epoch==patch.epoch && prev.source==patch.source && prev.destination==patch.destination &&
       prev.id==patch.id && prev.generation==patch.generation && prev.left==patch.left && prev.top==patch.top &&
       p.patch_slot.fresh(now) && now-p.patch_slot.at<2000)return;
    uintptr_t atlas=0,base=(uintptr_t)*(uint8_t**)0x86ca3c;
    memcpy(&atlas,(const uint8_t*)0x86dbc0+0x34*patch.destination,sizeof(atlas));
    int limit=sprites();
    if(!base || atlas<base || (atlas-base)%32 || (atlas-base)/32>=unsigned(limit))return;
    int offset=int((atlas-base)/32);
    for(int y=0;y<PatchSide;++y)for(int x=0;x<PatchSide;++x){
        const auto *t=grid.at(patch.left+x,patch.top+y);
        for(int layer=0;layer<5;++layer){
            const auto *data=t+10*layer;
            patch.sprite[y][x][layer]=t[0]?drtile::sprite_id(data,offset,limit):0;
        }
    }
    if(patch_valid(patch,limit))p.pending_patch=patch;
}
static void send_patches(){
    const uint64_t now=monotonic_ms();
    for(int i=1;i<4;++i){
        auto &p=peers[i-1];
        const auto &patch=p.pending_patch;
        if(!patch.ticket)continue;
        if(p.session.phase!=drnet::Phase::Ready || !p.has_view || !survivor[i] ||
           survivor[i][4]!=patch.source || epoch!=patch.epoch || p.hiccup.stopped || p.hiccup.keyframe_in_flight ||
           p.input_barrier || p.repairing_scene || hold_since){p.pending_patch={};continue;}
        SteamNetConnectionRealTimeLaneStatus_t lanes[3]{};
        if(!p.patch_lane || !sockets || sockets->GetConnectionRealTimeStatus(p.connection,nullptr,3,lanes)!=k_EResultOK ||
           lanes[0].m_usecQueueTime>2000 || lanes[1].m_cbPendingReliable || lanes[2].m_cbPendingUnreliable)continue;
        const uint64_t before=p.session.utx;
        p.patch_slot.last_send=now;
        if(send_unreliable(p,Type::RoomPrefetch,&patch,sizeof(patch)) && p.session.utx!=before){
            p.patch_slot.patch=patch;p.patch_slot.at=now;
        }
        p.pending_patch={};
    }
}
// Protocol 27 location terrain (option A, terrain_cache.h). Rooms that exist: below the native room count (the
// descriptors past it can be stale, since _map_exit frees only 8), with a tile array of a size the scene allows.
// Nothing is generated: a room the game builds later (_game_follow_link) is queued when it appears.
static uint8_t terrain_known[TerrainRooms];
static uint32_t terrain_epoch;
static bool room_built(int room){
    if(room<0||room>=std::clamp(*(int*)0x9e04e0,0,TerrainRooms))return false;
    const auto grid=resident_grid(unsigned(room));
    return grid.base && grid.w>=1 && grid.w<=512 && grid.h>=1 && grid.h<=512;
}
// A trailing bot can keep aiming at the link but oscillate at its lip.
// Retry native entry only for a resolved adjacent room, never a map exit.
// No moving the bot, opening a closed door or overriding a combat target.
static void follow_open_door(bool enabled){
    static DoorFollow waits[4]{};
    const auto tick=*(const uint32_t*)0x7cba40;
    for(int i=0;i<4;i++){
        auto &wait=waits[i];
        const int id=road_team[i];
        auto bot=enabled&&field_npc(id)?crew_body(id):nullptr;
        const int seat=bot?follow_seat(id):-1;
        auto leader=seat>=0?survivor[seat]:nullptr;
        if(!leader||seat_of(bot)>=0||!alive_on_team(character[seat])||field(bot,0x54)||
           field(bot,0x2d4)!=field(leader,0)||bot[0xe]||bot[0x64]||field(bot,0x25e)||
           bot[0x23a]>1||*(int*)(bot+0x22c)>0){wait={};continue;}
        if(!wait.waiting(id,character[seat],bot[4],leader[4],tick))continue;
        const float gx=*(float*)(bot+0x2dc),gy=*(float*)(bot+0x2e0);
        if(!(gx>=0&&gy>=0&&gx<8192&&gy<8192))continue;
        const int x=int(gx)/16,y=int(gy)/16;
        const auto tile=resident_grid(bot[4]).at(x,y);
        if(!tile||tile[0xfa]!=leader[4]||!can_enter_link(tile[0],int8_t(tile[0xe8]))||
           !drstudy::resolved_link(bot[4],tile[0],tile[0xfa],tile[0xfc],tile[0xfd])||
           !resident_grid(leader[4]).at(tile[0xfc],tile[0xfd])||
           !follower_at_door(*(float*)(bot+0x2c),*(float*)(bot+0x30),gx,gy,x,y,tile[0xfb]&3))continue;
        const auto old=FN(0x47d2e0,int,int)(bot[4]);
        auto link=FN(0x47d730,uint8_t*,int,int)(x,y);
        if(link==tile)follow_link(bot,link,x,y);
        FN(0x47d2e0,int,int)(old);
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_TEST_CREW_RIDE"))log_line(bot[4]==leader[4]?"test: crew door recovered":"test: crew door deferred");
#endif
        wait={};
    }
}
struct TerrainDoorCandidates {
    struct Tile { uint16_t column,row; };
    Tile tiles[TerrainLinkCap]{};
    unsigned count=0;
};
static TerrainDoorCandidates terrain_door_candidates[TerrainRooms];
static TerrainLinks terrain_link_tables[TerrainRooms];
static void scan_terrain_door_tiles(int room){
    auto &candidates=terrain_door_candidates[room];
    candidates={};
    const auto grid=resident_grid(unsigned(room));
    for(int y=0;y<grid.h;++y)for(int x=0;x<grid.w;++x){
        const auto tile=grid.at(x,y);
        if(tile && (tile[0]==15 || tile[0]==16)){
            candidates.tiles[candidates.count++]={uint16_t(x),uint16_t(y)};
            if(candidates.count==TerrainLinkCap)return;
        }
    }
}
static TerrainLinks collect_terrain_links(uint8_t room){
    TerrainLinks table{};
    table.epoch=epoch;table.room=room;
    const auto grid=resident_grid(room);
    const auto &candidates=terrain_door_candidates[room];
    for(unsigned i=0;i<candidates.count;++i){
        const auto pos=candidates.tiles[i];
        const auto tile=grid.at(pos.column,pos.row);
        if(!tile || (tile[0]!=15 && tile[0]!=16))continue;
        const uint8_t dest=tile[0xfa],x=tile[0xfc],y=tile[0xfd];
        if(dest==room || (!dest && *(int*)0x9dfbec) || (!x && !y) || !room_built(dest))continue;
        if(!resident_grid(dest).at(x,y))continue;
        table.entries[table.count++]={pos.column,pos.row,x,y,dest,uint8_t(tile[0xfb]&3),1};
    }
    table.digest=terrain_links_digest(table);
    return table;
}
static uint32_t current_links_digest(uint8_t room){
    return terrain_epoch==epoch && room<TerrainRooms && terrain_known[room]
        ? collect_terrain_links(room).digest : 0;
}
static bool send_next_link_table(Peer &p){
    auto &out=p.terrain_out;
    for(int room=0;room<TerrainRooms;++room){
        const auto &table=terrain_link_tables[room];
        if(!out.sent_rooms[room]||!table.digest||out.sent_links[room]==table.digest)continue;
        bool known=true;
        for(unsigned i=0;i<table.count;++i)known&=out.sent_rooms[table.entries[i].destination]!=0;
        if(!known)continue;
        if(!send_terrain(p,Type::TerrainLinks,&table,sizeof(table)))return false;
        out.sent_links[room]=table.digest;
        return true;
    }
    return false;
}
// The sign tiles _map_draw hands to _shop_sign_action on layer 4: the shop-sign handler and a layer-4 sprite
// (word +2 non-zero and word +2 plus byte +4 positive), in row then column order. Signs past SignCap are left to
// draw as plain tiles.
static unsigned sign_overflow=0;
static void collect_room_signs(int room,std::vector<drtile::Sign>& out,uint32_t record_epoch=epoch){
    out.clear();
    if(!room_built(room))return;
    const auto grid=resident_grid(unsigned(room));
    for(int y=0;y<grid.h;++y)for(int x=0;x<grid.w;++x){
        const auto* t=grid.at(x,y);
        if(!t||!t[0]||t[0]>16||*(const uintptr_t*)(0xa3fce8+0x150*t[0])!=0x4b8e20)continue;
        int16_t base;memcpy(&base,t+42,2);
        if(!base||int(base)+t[44]<=0)continue;
        const auto* loc=FN(0x480740,const uint8_t*,int)(t[0xe4]);
        if(!loc)continue;
        if(out.size()==drtile::SignCap){++sign_overflow;continue;}
        drtile::Sign s{};
        s.epoch=record_epoch;s.room=uint8_t(room);s.index=uint8_t(out.size());
        s.x=uint16_t(x);s.y=uint16_t(y);
        int16_t width;memcpy(&width,t+0xe6,2);s.width=int16_t(std::clamp<int>(width,0,drtile::SignWidthMax));
        s.look=drtile::read_sign_location(loc);
        out.push_back(s);
    }
    for(auto& s:out){
        s.count=uint8_t(out.size());
        if(!drtile::valid(s)){out.clear();return;} // not expected: every field is clamped above
    }
}
static bool send_room_signs(Peer &p){
    auto &out=p.terrain_out;
    while(out.sign_room<0){
        int room=0;
        while(room<TerrainRooms&&(!out.sent_rooms[room]||out.signs_sent[room]))++room;
        if(room==TerrainRooms)return false;
        out.signs_sent[room]=1;
        collect_room_signs(room,out.sign_list);
        out.sign_digest[room]=drtile::sign_digest(out.sign_list);
        if(!out.sign_list.empty()){out.sign_room=room;out.sign_next=0;}
    }
    if(!send_terrain(p,Type::RoomSigns,&out.sign_list[out.sign_next],sizeof(drtile::Sign)))return false;
    if(++out.sign_next==out.sign_list.size()){
        out.sign_room=-1;out.sign_list.clear();
    }
    return true;
}
// What the survivor meets in a tile of the selected map: _is_pos_solid_for at the tile centre, the test _thing_move
// and _resolve_pos_dir make. The position-free tile action 6 reports some open doorway tiles as solid (on the bench
// map 4 of 14,940 tiles, all type 6 doorways, where the guest's prediction wobbled 4-5 px); the game answers per whole
// tile (a 4x4 sample never differed inside one), so one sample is exact.
static bool survivor_solid(uint8_t *hero,int x,int y){
    return FN(0x447240,int,float,float,uint8_t*)(float(x*16+8),float(y*16+8),hero)!=0;
}
#ifdef DRTC_ROAD_BENCH
// Opt-in, isolated road bench. Route through existing rooms using normal
// movement, doors and Use. Never create a door or move an entity directly.
template<bool Follow> static void test_route_input(uint8_t *hero,Input *intent){
    using road_bench::SplitExit;
    static const auto route=road_bench::split_exit(getenv("DRTC_TEST_INDOOR_SPLIT"));
    static uint32_t first;
    static uint64_t start,next,note;
    static int previous=-1,goal=-1,object=-1,tx,ty,door_dir=-1;
    static bool seen[200];
    // A tile centre can be free even when the path to it clips a prop.
    // On a sustained stall, try another route without moving the actor.
    static int blocked[8],cursor,waypoint=-1;
    static uint64_t progress;
    static float anchor_x,anchor_y;
    static bool routed;
    static float dx,dy;
    if(!epoch||!hosting||hero[4]>=200||!room_built(hero[4])||vote_showing()||hold_since||
       (route!=SplitExit::Garage&&route!=SplitExit::Sewer))return;
    const auto now=GetTickCount64();
    if(!first){first=epoch;start=now;}
    const bool spare=route==SplitExit::Garage&&bench_exit_case()==road_bench::ExitCase::Spare;
    if(epoch!=first||field(hero,0x54)||now-start<(Follow?0:3100)||
       now-start>(bench_regroup==epoch?175000:spare?140000:95000))return;
    // Issued from the host's first-mission input step, never from a timer on the road.
    if constexpr(!Follow){
        static const bool protect=road_bench::enabled(getenv("DRTC_TEST_ROUTE_VITALITY"));
        static uint64_t due;
        if(protect&&now>=due&&survivor[0]==hero&&survivor[1]&&character[0]!=character[1]&&
           alive_on_team(character[0])&&alive_on_team(character[1])){
            due=now+1000;
            for(int i=0;i<2;++i){
                const int id=character[i];
                auto c=FN(0x428ae0,uint8_t*,int)(id);
                auto &hp=*(int*)(c+320);
                if(road_bench::guard_pair(first,epoch,c[16]==1&&crew_body(id)==survivor[i],hp)){
                    hp=6;
                    log_line(i?"test: P2 route health protected":"test: P1 route health protected");
                }
            }
        }
    }
    static const bool paired=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROUTE_PAIR");
    static const bool client_walk=getenv("DRTC_FAKE_STEAM")&&road_bench::enabled(getenv("DRTC_TEST_TRAIL"));
    if(!Follow&&client_walk&&survivor[1]&&alive_on_team(character[1])){
        auto buddy=survivor[1];
        // Wait just beyond a door so the guest sees the next turn.
        if(hero[4]!=buddy[4]||std::hypot(*(float*)(hero+0x2c)-*(float*)(buddy+0x2c),
                                        *(float*)(hero+0x30)-*(float*)(buddy+0x30))>60.f)return;
    }
    if(bench_regroup==epoch||(Follow&&paired)){
        auto leader=survivor[0],buddy=survivor[1];
        if(!leader||!buddy||leader==buddy||!alive_on_team(character[0])||!alive_on_team(character[1]))return;
        const bool together=leader[4]==buddy[4]&&std::hypot(*(float*)(leader+0x2c)-*(float*)(buddy+0x2c),
                                                           *(float*)(leader+0x30)-*(float*)(buddy+0x30))<=24.f;
        if constexpr(Follow){
            if(together)return;
            goal=leader[4];
            if(goal<=0||goal>=200||!room_built(goal))return;
        }else{
            static bool announced;
            if(!together)return;
            if(!announced){log_line("test: living P2 rejoined P1 in reach");announced=true;}
        }
    }
    const int here=hero[4];
    const float px=*(float*)(hero+0x2c),py=*(float*)(hero+0x30);
    const auto grid=resident_grid(here);
    if(grid.w>96||grid.h>96||!here||!(px>=0&&px<16*grid.w&&py>=0&&py<16*grid.h))return;
    if(previous!=here||now>=next){
        const bool change=previous!=here;
        previous=here;next=now+80;
        seen[here]=true;routed=false;
        if(!Follow&&(goal<0||change)){
            goal=-1;
            for(int id=1;id<=Capacity;id++){
                auto t=thing(id);
                if(field(t,0)!=id||!t[4]||t[4]>=200||!room_built(t[4])||!*(void**)(t+0x94))continue;
                if(change){
                    char q[145];snprintf(q,sizeof(q),"test: route object %d kind %d room %d rad %.1f %.1f",id,t[2],t[4],*(float*)(t+0xac),*(float*)(t+0xb0));log_line(q);
                }
                float rx=*(float*)(t+0xac),ry=*(float*)(t+0xb0);
                if(spare){
                    if(t[2]!=3||t[3]!=3||field(t,0x54)||hidden_prop(t[0x13],*(float*)(t+0xcc))||
                       (mission_car_epoch==epoch&&mission_car==id))continue;
                }else if(route==SplitExit::Garage?(rx!=8||ry!=26):(rx!=4||ry!=4))continue;
                goal=t[4];object=id;break;
            }
            if(change||goal>=0){
                char l[120];snprintf(l,sizeof(l),"test: route room %d grid %d %d goal %d object %d",here,grid.w,grid.h,goal,object);log_line(l);
            }
        }
        dx=dy=0;
        door_dir=-1;
        if(here==goal){
            auto t=Follow?survivor[0]:thing(object);
            if(!t||t[4]!=here||(!Follow&&(field(t,0)!=object||!*(void**)(t+0x94))))return;
            tx=int(*(float*)(t+0x2c));ty=int(*(float*)(t+0x30));
        }else{
            int queue[200]={here},step[200]{},sx[200]{},sy[200]{};
            step[here]=-1;
            int frontier=-1,unresolved_x=-1,unresolved_y=-1,rank=1000;
            for(int head=0,tail=1;head<tail&&(goal<0||!step[goal]);head++){
                int room=queue[head];
                auto map=resident_grid(room);
                for(int j=0;j<map.h;j++)for(int i=0;i<map.w;i++){
                    auto tile=map.at(i,j);
                    if(!tile||(tile[0]!=15&&tile[0]!=16))continue;
                    int dest=tile[0xfa];
                    if(change&&room==here){
                        char q[128];snprintf(q,sizeof(q),"test: route link %d %d to %d at %u %u dir %u state %d",i,j,dest,tile[0xfc],tile[0xfd],tile[0xfb],int8_t(tile[0xe8]));log_line(q);
                    }
                    // Generated branches can end in a closet. Backtrack via the
                    // first connected door to a room with an unexplored exit.
                    if(dest<200&&(!dest||!seen[dest])&&!(room==1&&j>=map.h-2)&&
                       (!dest||!room_built(dest)||(!tile[0xfc]&&!tile[0xfd]))){
                        const bool edge=i<=1||j<=1||i>=map.w-2||j>=map.h-2;
                        const int score=head*2+(edge?0:1);
                        if(score<rank){
                            rank=score;
                            unresolved_x=room==here?i:sx[room];
                            unresolved_y=room==here?j:sy[room];
                        }
                    }
                    if(!dest||dest>=200||step[dest]||!room_built(dest)||(!tile[0xfc]&&!tile[0xfd]))continue;
                    queue[tail++]=dest;
                    if(frontier<0&&!seen[dest])frontier=dest;
                    step[dest]=room==here?dest:step[room];
                    sx[dest]=room==here?i:sx[room];sy[dest]=room==here?j:sy[room];
                }
            }
            int target=goal>0&&step[goal]?goal:frontier;
            if(target>=0){tx=sx[target]*16+8;ty=sy[target]*16+8;}
            else if(unresolved_x>=0){tx=unresolved_x*16+8;ty=unresolved_y*16+8;}
            else{if(change)log_line("test: route no link");return;}
            const auto door=grid.at(tx/16,ty/16);
            if(!door||(door[0]!=15&&door[0]!=16))return;
            door_dir=door[0xfb]&3;
        }
        if(tx<0||ty<0||tx>=grid.w*16||ty>=grid.h*16)return;
        const int w=grid.w,h=grid.h,from=int(py/16)*w+int(px/16),to=ty/16*w+tx/16;
        std::vector<int> prev(w*h,-1),queue(w*h);
        const int old=FN(0x47d2e0,int,int)(here);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            auto tile=grid.at(x,y);
            if(!tile||tile[0]==15||tile[0]==16||survivor_solid(hero,x,y))prev[y*w+x]=-2;
        }
        FN(0x47d2e0,int,int)(old);
        for(int id=1;id<=Capacity;id++){
            auto t=thing(id);
            if(id==object||field(t,0)!=id||t[2]!=3||t[4]!=here||field(t,0x54))continue;
            float rx=*(float*)(t+0xac),ry=*(float*)(t+0xb0);
            if(!(rx>=6&&rx<96&&ry>=3&&ry<96))continue;
            for(int y=0;y<h;y++)if(std::abs(y*16+8-*(float*)(t+0x30))<ry+4)
                for(int x=0;x<w;x++)if(std::abs(x*16+8-*(float*)(t+0x2c))<rx+4)prev[y*w+x]=-2;
        }
        if(change||std::hypot(px-anchor_x,py-anchor_y)>4.f){
            if(change){std::fill_n(blocked,8,-1);cursor=0;}
            anchor_x=px;anchor_y=py;progress=now;
        }else if(now-progress>=1250){
            if(waypoint>=0&&waypoint<w*h&&waypoint!=from&&waypoint!=to){
                blocked[cursor++%8]=waypoint;
                log_line("test: route retry around stalled tile");
            }
            progress=now;
        }
        for(int id:blocked)if(id>=0&&id<w*h&&id!=from&&id!=to)prev[id]=-2;
        prev[to]=-1;prev[from]=from;queue[0]=from;
        for(int head=0,tail=1;head<tail&&prev[to]<0;head++){
            int n=queue[head];
            for(int d:{-w,w,1,-1}){
                int k=n+d;
                if(k<0||k>=w*h||prev[k]!=-1||std::abs(n%w-k%w)>1)continue;
                prev[k]=n;queue[tail++]=k;
            }
        }
        int k=to;
        if(prev[k]>=0)while(k!=from&&prev[k]!=from)k=prev[k];
        waypoint=k;
        if(prev[k]<0)std::fill_n(blocked,8,-1);
        dx=(k==to?tx:k%w*16+8)-px;dy=(k==to?ty:k/w*16+8)-py;
        if(door_dir>=0&&std::hypot(tx-px,ty-py)<22){
            constexpr int fx[]={0,1,0,-1},fy[]={-1,0,1,0};
            dx=fx[door_dir]?float(fx[door_dir])*9:tx-px;
            dy=fy[door_dir]?float(fy[door_dir])*9:ty-py;
        }
        if(now>=note||change){
            note=now+1000;char l[150];
            snprintf(l,sizeof(l),"test: route step %d pos %.0f %.0f target %d %d via %d %d path %d",here,px,py,tx,ty,k%w,k/w,prev[to]>=0);log_line(l);
        }
        const float len=std::hypot(dx,dy);
        if(len>0){dx/=len;dy/=len;}
        routed=true;
    }
    if constexpr(Follow){
        if(!routed)return;
        intent->x=int8_t(std::lround(127*dx));intent->y=int8_t(std::lround(127*dy));
        intent->buttons=door_dir>=0&&std::hypot(tx-px,ty-py)<20&&now%200<80?4:0;
        return;
    }
    *(float*)(hero+0x16c)=dx;*(float*)(hero+0x170)=dy;
    if(dx||dy)*(float*)(hero+0x158)=FN(0x41d4e0,float,float,float)(dx,dy);
    if(!routed||std::hypot(tx-px,ty-py)>(spare&&here==goal?72:24))return;
    if(paired&&here==goal&&survivor[1]&&alive_on_team(character[1])&&survivor[1][4]!=here)return;
    const bool use=now%200<80;
    *(uint32_t*)(hero+0x260)=use?4:0;
    // Host input was synthesized after the native input read. Use the
    // same in-reach door operations as the guest input path.
    if(door_dir>=0&&!hero[0x64]&&toward_door(dx,dy,door_dir)&&
       touches_door(px,py,dx,dy,tx/16,ty/16,16.f)){
        const int old=FN(0x47d2e0,int,int)(here);
        auto tile=FN(0x47d730,uint8_t*,int,int)(tx/16,ty/16);
        if(tile&&tile[0]==16&&tile[0xe8]==1&&use&&!(field(hero,0x264)&4)){
            *(uint32_t*)(hero+0x270)=0;
            FN(0x4683e0,int,uint8_t*,void*,int,int)(hero,tile,tx/16,ty/16);
            log_line("test: route used closed door");
        }else if(tile&&can_enter_link(tile[0],int8_t(tile[0xe8]))){
            with_owner(hero,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(hero,tile,tx/16,ty/16);});
        }
        FN(0x47d2e0,int,int)(old);
        return;
    }
    if(use&&!(field(hero,0x264)&4)){
        *(uint32_t*)(hero+0x270)=0x8000a1feu;
        *(uint32_t*)(hero+0x274)=*(uint32_t*)0x530320;
        if(here==goal&&object>0){
            // A spare car's native reach check measures from the facing
            // vector. The scripted host axes run after the local aim poll.
            // Simulate looking at it before Use, without bypassing reach.
            if(spare&&std::hypot(tx-px,ty-py)<40.f&&!(field(hero,0x25e)||field(hero,0x54)||
               field(hero,0x200)||*(int*)(hero+0x22c)>0))
                *(float*)(hero+0x164)=FN(0x41d4e0,float,float,float)(tx-px,ty-py);
            auto target=FN(0x45b9b0,uint8_t*,uint8_t*,int)(hero,8);
            // The synthesized movement runs after the local cursor update.
            // If it has no target, use the same native reach check as P2.
            if(spare&&!target){
                auto car=thing(object);
                if(field(car,0)==object&&car[2]==3&&car[3]==3&&car[4]==here&&
                   !(mission_car_epoch==epoch&&mission_car==object)&&!field(car,0x54)&&
                   !field(hero,0x54)&&!field(hero,0x200)&&!hidden_prop(car[0x13],*(float*)(car+0xcc))&&*(void**)(car+0x94)&&
                   std::hypot(*(float*)(car+0x2c)-px,*(float*)(car+0x30)-py)<40.f&&
                   FN(0x45b800,int,void*,void*,int,int)(hero,car,8,0)){
                    log_line("test: spare car native reach confirmed");
                    target=car;
                }
            }
            if(target==thing(object)&&target[4]==here&&*(void**)(target+0x94)){
                *(uint32_t*)(hero+0x270)=0;
                log_line(spare?"test: native spare car selected":"test: natural exit selected");
                open_dialogue(target,hero);
            }
        }
    }
}
#endif
// One room's cells as publish() computes them, with the solid bit for `hero`.
// The tile at column x, row y of the selected room. _wet_draw draws its ripple unless _is_pos_solid (0x447940)
// holds at the tile centre, where it still draws when tile +0xe5 is 10 and the tile above has a type.
static bool wet_overlay(const uint8_t* tile,int x,int y){
    if(!tile||!tile[0xe9])return false;
    const float cx=float(16*x+8),cy=float(16*y+8);
    if(!FN(0x447940,int,float,float)(cx,cy))return true;
    if(tile[0xe5]!=10)return false;
    const auto above=FN(0x47d930,const uint8_t*,float,float)(cx,cy-16.f);
    return above&&above[0];
}
static drtile::Art tile_art(const uint8_t* tile,int limit,int x,int y){
    const auto handler=tile && tile[0] && tile[0]<=16 ? *(const uintptr_t*)(0xa3fce8+0x150*tile[0]) : 0;
    const bool linked=handler==0x4b8880;
    const bool visited=linked && tile[0xfa]<200 && *(const int*)(0x9db698+0x58*tile[0xfa])!=0;
    return drtile::read_art(tile,limit,linked,handler==0x4b85b0,visited,handler==0x4b8100,wet_overlay(tile,x,y));
}
static bool terrain_cells(int room,uint8_t *hero,std::vector<TerrainCell> &cells,uint16_t &w,uint16_t &h){
    if(!room_built(room)||!hero)return false;
    const int old=FN(0x47d2e0,int,int)(room);
    const int width=FN(0x47d580,int,void)(),height=FN(0x47d590,int,void)();
    bool ok=width>=1&&width<=512&&height>=1&&height<=512;
    if(ok){
        auto base=*(uint8_t**)0x86ca3c;
        auto atlas=**(uint8_t***)0x4d14b0;
        const int tile_base=int(((uintptr_t)atlas-(uintptr_t)base)/32),limit=sprites();
        cells.assign(size_t(width)*height,TerrainCell{});
        for(int y=0;y<height&&ok;y++)for(int x=0;x<width;x++){
            auto tile=FN(0x47d730,uint8_t*,int,int)(x,y);
            if(!tile){ok=false;break;}
            auto &c=cells[size_t(y)*width+x];
            for(int layer=0;layer<5;layer++){
                c.sprite[layer]=tile[0]?drtile::sprite_id(tile+10*layer,tile_base,limit):0;
            }
            c.art=tile_art(tile,limit,x,y);
            c.solid=survivor_solid(hero,x,y)?1:0;
        }
        w=uint16_t(width);h=uint16_t(height);
    }
    FN(0x47d2e0,int,int)(old);
    return ok;
}
static int16_t native_weather(){
    const float weather=*(const float*)0x9d62b0;
    if(!std::isfinite(weather)||weather==0.f)return 0;
    const int value=int(std::lround(std::clamp(weather,-10.f,10.f)*1000.f));
    return int16_t(value?value:weather>0.f?1:-1);
}
// Capture effective native colour inputs on the main thread. A split view changes the default
// size by room class. Sampling daylight is read-only; running the native update a second time is unnecessary.
static drlight::RoomTint read_room_tint(int room){
    drlight::RoomTint t{};t.epoch=epoch;t.room=uint8_t(room);
    if(room==0)t.precipitation=native_weather();
    t.second=uint32_t(std::max(0,*(int*)0x9e20fc)%86400);
    int size=*(int*)0x9d62c8;
    if(!*(int*)0x9d62cc && !*(int*)0xa11650 && (room!=0)!=(*(int*)0x9d6294!=0)){
        size=drlight::light_size(room!=0,FN(0x4487e0,float,void)());
    }
    t.size=uint32_t(size);t.gloom=display_gloom();
    for(int i=0;i<3;i++){
        t.tile_near[i]=((float*)0x9d62d0)[i];t.tile_far[i]=((float*)0x9d62dc)[i];
        t.actor_near[i]=((float*)0x9d62e8)[i];t.actor_far[i]=((float*)0x9d62f4)[i];
        t.water[i]=((float*)0x9d6288)[i];
    }
    return t;
}
// Static native corners belong to the resident room, regardless of who is watching it.
static bool send_static_lights(Peer& peer){
    auto& out=peer.terrain_out;
    if(out.light_room<0){
        int room=0;
        while(room<TerrainRooms&&(!out.sent_rooms[room]||out.lights_sent[room]))++room;
        if(room==TerrainRooms)return false;
        auto grid=resident_grid(room);
        if(!grid.at(0,0))return false;
        out.static_cells.clear();out.light_first=0;
        for(int y=0;y<grid.h;y++)for(int x=0;x<grid.w;x++){
            drlight::StaticCell c{};c.index=uint32_t(y*grid.w+x);
            memcpy(&c.value,grid.at(x,y)+0xb4,sizeof(c.value));
            if(!drlight::valid(c.value))return false;
            if(drlight::lit(c.value))out.static_cells.push_back(c);
        }
        const auto* desc=FN(0x4809e0,uint8_t*,int)(room);
        if(!desc)return false;
        out.light_exit_edges=drlight::exit_edges(desc+0x44);
        out.light_digest=drlight::static_digest(out.light_geometry[room],out.static_cells,out.light_exit_edges);
        out.light_room=room;
    }
    drlight::StaticFragment f{};
    f.epoch=epoch;f.room=uint8_t(out.light_room);f.terrain_digest=out.light_geometry[f.room];
    f.exit_edges=out.light_exit_edges;f.digest=out.light_digest;f.first=out.light_first;f.total=uint32_t(out.static_cells.size());
    f.count=uint8_t(std::min<unsigned>(drlight::FragmentCells,f.total-f.first));
    if(f.count)std::copy_n(out.static_cells.begin()+f.first,f.count,f.cells);
    if(!send_terrain(peer,Type::StaticLight,&f,sizeof(f)))return false;
    out.light_first+=f.count;
    if(out.light_first==f.total){
        out.lights_sent[f.room]=1;out.light_room=-1;out.static_cells.clear();
    }
    return true;
}
static int next_terrain_room(const TerrainOut &out,const uint8_t *hero){
    if(hero&&hero[4]<TerrainRooms){
        const unsigned room=hero[4];
        if(out.queued[room])return int(room);
        const auto &links=terrain_link_tables[room];
        const int x=int(*(const float*)(hero+0x2c)/16.f),y=int(*(const float*)(hero+0x30)/16.f);
        int nearest=-1,best=INT_MAX;
        for(unsigned i=0;i<links.count;++i){
            const auto &link=links.entries[i];
            if(!out.queued[link.destination])continue;
            const int dx=int(link.column)-x,dy=int(link.row)-y,distance=dx*dx+dy*dy;
            if(distance<best){nearest=link.destination;best=distance;}
        }
        if(nearest>=0)return nearest;
    }
    for(int room=0;room<TerrainRooms;++room)if(out.queued[room])return room;
    return -1;
}
// Protocol 78 already validates and renders LiveEmitters. Send verified
// vehicle-area lights on the cosmetic lane when budget permits.
static void send_vehicle_light(Peer &peer,int seat,uint8_t *watch){
    struct State {
        uint64_t next=0;
        uint32_t epoch=0,seq=0;
        unsigned clear=0;
    };
    static State states[4];
    auto &s=states[seat];
    if(epoch!=s.epoch){s={};s.epoch=epoch;}
    const uint64_t now=GetTickCount64();
    if(now<s.next||!epoch)return;
    s.next=now+100;
    // Keep sampling while suspended so eight clean seconds can restore the budget.
    update_lighting_budget(peer,now);
    if(!peer.light_governor.rate)return;
    drlight::Emitters out{};
    out.epoch=epoch;out.room=watch[4];
    if(out.room>=TerrainRooms||!room_built(out.room))return;
    const auto map=resident_grid(out.room);
    if(mission_car_epoch==epoch&&mission_car&&mission_car<=Capacity){
        auto car=thing(mission_car);
        const float x=*(float*)(car+0x2c),y=*(float*)(car+0x30);
#ifdef DRTC_ROAD_BENCH
        if(seat==1&&animlog::enabled()){
            if(auto log=animlog::open(save_dir))
                fprintf(log,"LV,%llu,%u,%u,%u,%u,%u,%.1f,%.1f\n",(unsigned long long)now,
                        epoch,mission_car,car[2],car[3],car[4],x,y);
        }
#endif
        if(field(car,0)==mission_car&&car[2]==3&&car[3]==3&&
           drlight::lamp_in_reach(x,y,map.w,map.h)&&
           drlight::vehicle_visible(out.room,car[4],x-*(float*)(watch+0x2c),y-*(float*)(watch+0x30))){
            // Recheck at the entry edge while the beam moves onto the
            // sampled grid. The existing connection budget gates every send.
            if(x<0||y<0||x>=map.w*16||y>=map.h*16)s.next=now+33;
            int ix=-1,iy=-1;
            // The red tail can move the apparent peak by a whole tile.
            // Locate the warm beam in green, then validate every channel.
            float peak=.039f*.7f;
            auto read=[&](int i,int j,float (&rgb)[3]){
                if(i<0||j<0||i>=map.w||j>=map.h)return false;
                const auto tile=map.at(i,j);
                if(!tile)return false;
                memcpy(rgb,tile+0x84,sizeof(rgb));return true;
            };
            for(int j=std::max(1,int(y/16)-7);j<std::min(map.h-1,int(y/16)+8);j++)
            for(int i=std::max(1,int(x/16)-7);i<std::min(map.w-1,int(x/16)+8);i++){
                float rgb[3];
                if(read(i,j,rgb)&&rgb[1]>peak){peak=rgb[1];ix=i;iy=j;}
            }
            if(ix>=1){
                float samples[3][3][3]{};
                for(int i=0;i<3;i++)for(int j=0;j<3;j++)read(ix+i-1,iy+j-1,samples[i][j]);
                auto &lamp=out.lights[0];
                if(drlight::vehicle_beam(samples,ix,iy,lamp)&&lamp.rgb[0]>lamp.rgb[1]&&
                   lamp.rgb[1]>lamp.rgb[2]&&std::hypot(x-lamp.x,y-lamp.y)<100.f){
                    lamp.id=mission_car;out.count=1;
                    if(drlight::rear_light(lamp,x,read,out.lights[1]))out.count=2;
                }
            }
        }
    }
    if(!out.count&&!s.clear)return;
    out.seq=s.seq+1;
    const auto before=peer.session.utx;
    if(drlight::valid(out)&&send_unreliable(peer,Type::LiveEmitters,&out,
       offsetof(drlight::Emitters,lights)+out.count*sizeof(drlight::Emitter))&&peer.session.utx!=before){
        s.seq=out.seq;
        s.clear=out.count?3:s.clear-1;
    }
}
// Called on the motion cadence. At most two records per guest per call, only while that guest's gameplay lanes are
// clear, so the stream fills idle bandwidth: a whole location is 1-30 KB.
static void send_location_terrain(){
    for(auto& p:peers)if(p.connection && p.has_view && p.session.phase==drnet::Phase::Ready)
        update_lighting_budget(p,GetTickCount64());
    if(terrain_epoch!=epoch){memset(terrain_known,0,sizeof(terrain_known));terrain_epoch=epoch;}
    const int count=std::clamp(*(int*)0x9e04e0,0,TerrainRooms);
    for(int r=0;r<count;++r)if(!terrain_known[r]&&room_built(r)){
        terrain_known[r]=1;scan_terrain_door_tiles(r);
        for(auto &p:peers)if(p.terrain_out.epoch==epoch)p.terrain_out.queued[r]=1;
    }
    for(int r=0;r<count;++r)if(terrain_known[r]){
        terrain_link_tables[r]=collect_terrain_links(uint8_t(r));
    }
    for(int seat=1;seat<4;++seat){
        auto &p=peers[seat-1];auto &o=p.terrain_out;
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||p.mission_epoch!=epoch||hold_since)continue;
        if(!p.patch_lane)continue;
        if(o.epoch!=epoch){o.reset(epoch);for(int r=0;r<TerrainRooms;++r)o.queued[r]=terrain_known[r];}
        if(p.hiccup.stopped||p.hiccup.keyframe_in_flight||p.repairing_scene||p.input_barrier)continue;
        SteamNetConnectionRealTimeLaneStatus_t lanes[3]{};
        if(!sockets||sockets->GetConnectionRealTimeStatus(p.connection,nullptr,3,lanes)!=k_EResultOK||
           lanes[1].m_cbPendingReliable>2048||lanes[2].m_cbPendingReliable>4096)continue;
        unsigned sent_tint=0;
        const int watched=watched_survivor(seat);
        if(watched<4 && survivor[watched]){
            const int room=survivor[watched][4];
            if(room<TerrainRooms && o.sent_rooms[room]){
#ifdef DRTC_ROAD_BENCH
                if(seat==1&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_STOP_TRACE")&&animlog::enabled()){
                    static uint64_t last_probe;
                    const auto now=GetTickCount64();
                    const auto map=resident_grid(room);
                    if(now-last_probe>=125&&map.base){
                        last_probe=now;
                        const int cx=int(*(float*)(survivor[watched]+0x2c)/16);
                        const int cy=int(*(float*)(survivor[watched]+0x30)/16);
                        if(auto log=animlog::open(save_dir)){
                            fprintf(log,"LQ,%llu,%u,%d,%d,%d,%d,%d,%d\n",(unsigned long long)now,epoch,room,cx,cy,watched,map.w,map.h);
                            for(int j=std::max(0,cy-14);j<std::min(map.h,cy+15);j++)
                            for(int i=std::max(0,cx-18);i<std::min(map.w,cx+19);i++){
                                auto tile=map.at(i,j);
                                if(!tile)continue;
                                drlight::Corners c{};memcpy(&c,tile+0x84,sizeof(c));
                                if(!drlight::valid(c)||!drlight::lit(c))continue;
                                fprintf(log,"LC,%d,%d,%.5f,%.5f,%.5f\n",i,j,c.rgb[0][0],c.rgb[0][1],c.rgb[0][2]);
                            }
                        }
                    }
                }
#endif
                send_vehicle_light(p,seat,survivor[watched]);
#ifdef DRTC_ROAD_BENCH
                trace_room_light('T',room);
#endif
                const auto tint=read_room_tint(room);
                const bool changed=drlight::valid(tint)&&drlight::tint_changed(tint,o.last_tint);
                if(changed && send_terrain(p,Type::RoomTint,&tint,sizeof(tint))){
                    o.last_tint=tint;o.finish_palette(tint);sent_tint=1;
                }
                // A sign restyled since its list was sent (an empty list included) is sent again, whole.
                const uint32_t now=*(const uint32_t*)0x530320;
                if(o.signs_sent[room] && o.sign_room!=room && now-o.sign_checked>=drtile::SignRecheckFrames){
                    o.sign_checked=now;
                    std::vector<drtile::Sign> current;collect_room_signs(room,current);
                    if(drtile::sign_digest(current)!=o.sign_digest[room]){
                        o.signs_sent[room]=0;
                    }
                }
            }
        }
        for(unsigned k=sent_tint;k<2;++k){
            if(o.pending_palette>=0){
                const auto seed=read_room_tint(o.pending_palette);
                if(drlight::valid(seed)){
                    if(!send_terrain(p,Type::RoomTint,&seed,sizeof(seed)))break;
                    o.finish_palette(seed);
                    continue;
                }
                // Never stall terrain delivery on an unusable native tint.
                o.pending_palette=-1;
            }
            if(o.room<0){
                // Publish ready door links before encoding another unrelated room.
                if(send_next_link_table(p))continue;
                const int next=next_terrain_room(o,watched<4?survivor[watched]:nullptr);
                if(next<0){if(!send_room_signs(p)&&!send_static_lights(p))break;continue;}
                o.queued[next]=0;o.signs_sent[next]=0;
                if(o.sign_room==next){o.sign_room=-1;o.sign_list.clear();} // resent terrain: its signs restart too
                std::vector<TerrainCell> cells;uint16_t w=0,h=0;
                const int watch=watched_survivor(seat);
                if(watch==4||!terrain_cells(next,survivor[watch],cells,w,h)||!encode_terrain(epoch,uint8_t(next),w,h,cells,o.enc))continue;
                o.room=next;o.next_dict=o.next_run=0;o.head_sent=false;
            }
            bool sent;
            if(!o.head_sent){
                sent=send_terrain(p,Type::TerrainHead,&o.enc.head,sizeof(o.enc.head));
                if(sent){o.head_sent=true;o.pending_palette=o.room;}
            }else if(o.next_dict<o.enc.dict.size()){
                TerrainDict d{};d.epoch=epoch;d.room=uint8_t(o.room);d.first=uint16_t(o.next_dict);
                d.count=uint8_t(std::min<size_t>(TerrainDictBatch,o.enc.dict.size()-o.next_dict));
                std::copy_n(o.enc.dict.begin()+o.next_dict,d.count,d.cells);
                sent=send_terrain(p,Type::TerrainDict,&d,sizeof(d));
                if(sent)o.next_dict+=d.count;
            }else{
                TerrainRuns u{};u.epoch=epoch;u.room=uint8_t(o.room);u.first=uint32_t(o.next_run);
                u.count=uint8_t(std::min<size_t>(TerrainRunBatch,o.enc.runs.size()-o.next_run));
                std::copy_n(o.enc.runs.begin()+o.next_run,u.count,u.runs);
                sent=send_terrain(p,Type::TerrainRuns,&u,sizeof(u));
                if(sent){
                    o.next_run+=u.count;
                    if(o.next_run>=o.enc.runs.size()){
                        const size_t area=size_t(o.enc.head.width)*o.enc.head.height;
                        if(o.history_tiles+area<=TerrainCacheTiles){
                            o.history[o.room].start(o.enc);o.history_tiles+=area;
                        }
                        o.light_geometry[o.room]=o.enc.head.digest;o.sent_rooms[o.room]=1;o.room=-1;o.enc={};
                    }
                }
            }
            if(!sent)break;
        }
    }
}
static drmission::ArtFrame pending_tile_art{};
static unsigned pending_art_count;
static uint32_t art_epoch;
static std::unordered_map<uint32_t,drtile::Art> changed_tile_art;
static uint32_t art_key(unsigned room,unsigned x,unsigned y){return (room<<18)|(y<<9)|x;}
static unsigned collect_art_changes(ArtHistory& history,const Frame& f,int limit,ArtEdit* edits){
    if(!history.ready(f.room_columns,f.room_rows))return 0;
    const auto grid=resident_grid(f.room);
    if(!grid.base||grid.w!=f.room_columns||grid.h!=f.room_rows)return 0;
    const unsigned w=std::min(Columns,grid.w-f.left),h=std::min(Rows,grid.h-f.top);
    if(!w||!h)return 0;
    const unsigned total=w*h;
    unsigned used=0;
    // The wet-ripple test queries the selected room.
    const int old=FN(0x47d2e0,int,int)(f.room);
    for(unsigned i=0;i<total;++i){
        const unsigned j=history.cursor%total;history.cursor=(j+1)%total;
        const unsigned x=j%w,y=j/w,tx=f.left+x,ty=f.top+y;
        auto art=tile_art(grid.at(tx,ty),limit,int(tx),int(ty));
        if(!history.differs(ty*grid.w+tx,art))continue;
        edits[used++]={uint8_t(x),uint8_t(y),art};
        if(used==ArtChangeCap)break;
    }
    FN(0x47d2e0,int,int)(old);
    return used;
}
static bool keyframe_due[4];
static ArrivalCamera native_arrival_camera(uint8_t *hero,int width,int height){
    const unsigned car=field(hero,0x54);
    auto host=survivor[0];
    if(!car||car>Capacity||!host||host[4]!=hero[4]||field(host,0x54)!=car)return {};
    const auto vehicle=thing(car);
    // Native camera framing continues after the drive-in. Publish it only
    // while both survivors are attached to this exact vehicle and room.
    if(field(vehicle,0)!=car||vehicle[4]!=hero[4])return {};
    const float x=*(const float*)0xa10340,y=*(const float*)0xa10344;
    if(!std::isfinite(x)||!std::isfinite(y))return {};
    const ArrivalCamera camera{int16_t(std::clamp(x*4.f,-32767.f,32767.f)),
                               int16_t(std::clamp(y*4.f,-32767.f,32767.f))};
    return valid_arrival_camera(camera,width,height)?camera:ArrivalCamera{};
}
static bool publish(Peer &p,int seat,int n){
    int watch;auto hero=view_hero(seat,watch);
    if(!hero||!n){p.pending_patch={};p.patch_slot.patch={};p.proof_until=0;return end_view(p);}
    const bool host_room=*(const int*)0x9d6294==hero[4];
    const int old=FN(0x47d2e0,int,int)(hero[4]);
    const int width=FN(0x47d580,int,void)(),height=FN(0x47d590,int,void)();
    const ArrivalCamera arrival=host_room?native_arrival_camera(hero,width,height):ArrivalCamera{};
    const float view_x=arrival.active()?arrival.x*.25f:*(float*)(hero+0x2c);
    const float view_y=arrival.active()?arrival.y*.25f:*(float*)(hero+0x30);
    // Keep the window inside the map wherever possible. A room smaller than
    // the window is sent once, even as its occupants move or enter by car.
    const int left=std::clamp(int(std::floor(view_x/16))-Columns/2,0,std::max(0,std::min(512,width)-Columns));
    const int top=std::clamp(int(std::floor(view_y/16))-Rows/2,0,std::max(0,std::min(512,height)-Rows));
    Frame h{epoch,frame,int16_t(left),int16_t(top),uint16_t(n),hero[4],uint8_t(watch),uint8_t(watch!=seat),
            uint16_t(std::clamp(width,1,512)),uint16_t(std::clamp(height,1,512))};
    h.tick=*(const uint32_t*)0x7cba40;
    if(!h.room)h.precipitation=uint16_t(std::clamp<int>(native_weather(),0,1000));
#ifdef DRTC_ROAD_BENCH
    // Test weather must affect the native host too. Never invent rain in a packet.
    if(!h.room&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_OUTDOOR_RAIN")){
        *(float*)0x9d62b0=1.f;
        h.precipitation=uint16_t(native_weather());
    }
#endif
    auto &hint=h.interaction;
    hint.menu=car_pose(hero);
    if(watch==seat&&seat>=1&&seat<4)
        hint.menu=arrival_menus[seat].project(hint.menu);
    if(const auto *desc=FN(0x4809e0,uint8_t*,int)(h.room))hint.edges=drlight::exit_edges(desc+0x44);
    for(int j=0;j<n;++j){
        const auto &car=outbound.actors[j];
        if(car.room!=h.room||car.kind!=3||!car.step)continue;
        const auto seats=car_occupancy(outbound.actors,n,h.room,crew);
        hint.car=car.id;hint.generation=car.generation;
        hint.total=uint8_t(seats.total);hint.riders=uint8_t(seats.boarded);
        hint.board=uint8_t(!hint.menu&&car_menu_ready(thing(car.id)));
        break;
    }
    h.input_ack=p.applied_input;
    // Native held-item processing rejoins the edge check. Only the attachment at 0x54 bypasses it.
    h.exit_marker_eligible=uint8_t(!field(hero,0x54));
    h.links_digest=current_links_digest(h.room);
    h.siege_label=uint8_t(native_siege_caption_live());
    h.arrival_camera=arrival;
    set_clock(h,*(int*)0x9e20fc,*(int*)0x9d62b8,*(int*)0xa1164c||*(int*)0x9d6394);
    const int focus_col=std::clamp(int(*(float*)(hero+0x2c)/16)-left,0,Columns-1);
    const int focus_row=std::clamp(int(*(float*)(hero+0x30)/16)-top,0,Rows-1);
    auto &last=published_tiles[seat];
    const bool keyframe=keyframe_due[seat]||!p.has_view||p.mission_epoch!=epoch||last.room!=h.room;
    keyframe_due[seat]=false;
    if(!keyframe&&(h.left!=last.left||h.top!=last.top))
        shift_tiles(last.rows,h.left-last.left,h.top-last.top,UnknownTileSprite);
    h.changed_rows=0;h.changed_cols=0;
    auto base=*(uint8_t**)0x86ca3c;
    auto tileAtlas=**(uint8_t***)0x4d14b0;
    int tileBase=int(((uintptr_t)tileAtlas-(uintptr_t)base)/32),limit=sprites();
    uint64_t diff[Rows]{};
    uint64_t row_mask=0,col_mask=0;
    for(int y=0;y<Rows;y++){
        TileRow &r=current_tiles[y];r={};r.number=frame;r.row=uint8_t(y);
        for(int x=0;x<Columns;x++)if(left+x>=0&&left+x<width&&top+y>=0&&top+y<height){
            auto tile=FN(0x47d730,uint8_t*,int,int)(left+x,top+y);
            if((tile[0]==15||tile[0]==16) && !h.spectator)
                include_door(h,{uint8_t(x),uint8_t(y),uint8_t(tile[0xfb]&3),
                                uint8_t((tile[0]==15 || (tile[0]==16 && tile[0xe8]==0))?DoorEnterable:0)},focus_col,focus_row);
            if(survivor_solid(hero,left+x,top+y))r.solid|=uint64_t(1)<<x;
            for(int layer=0;layer<5;layer++){
                r.sprite[x][layer]=tile[0]?drtile::sprite_id(tile+10*layer,tileBase,limit):0;
            }
        }
        if(!keyframe){
            uint64_t row_diff=r.solid^last.rows[y].solid;
            for(int x=0;x<Columns;x++){
                if(memcmp(last.rows[y].sprite[x],r.sprite[x],sizeof(r.sprite[x])))
                    row_diff|=uint64_t(1)<<x;
            }
            diff[y]=row_diff;
            if(row_diff){row_mask|=uint64_t(1)<<y;col_mask|=row_diff;}
        }
    }
    FN(0x47d2e0,int,int)(old);
    if(keyframe){
        h.changed_rows=AllRows;h.changed_cols=0;
    }else if(row_mask){
        uint64_t hybrid_rows=0,hybrid_cols=0;
        for(int y=0;y<Rows;y++){
            if(__builtin_popcountll(diff[y])>4)hybrid_rows|=uint64_t(1)<<y;
            else hybrid_cols|=diff[y];
        }
        const int n_rows=__builtin_popcountll(row_mask);
        const int n_cols=__builtin_popcountll(col_mask);
        const int n_hybrid=__builtin_popcountll(hybrid_rows)+__builtin_popcountll(hybrid_cols);
        if(n_rows<=n_cols&&n_rows<=n_hybrid){h.changed_rows=row_mask;h.changed_cols=0;}
        else if(n_cols<=n_hybrid){h.changed_rows=0;h.changed_cols=col_mask;}
        else{h.changed_rows=hybrid_rows;h.changed_cols=hybrid_cols;}
    }
    // Mirror the exact row-then-column application order performed by Receiver.
    for(int y=0;y<Rows;y++)if(h.changed_rows&(uint64_t(1)<<y))last.rows[y]=current_tiles[y];
    for(int x=0;x<Columns;x++)if(h.changed_cols&(uint64_t(1)<<x)){
        const uint64_t bit=uint64_t(1)<<x;
        for(int y=0;y<Rows;y++){
            memcpy(last.rows[y].sprite[x],current_tiles[y].sprite[x],sizeof(current_tiles[y].sprite[x]));
            if(current_tiles[y].solid&bit)last.rows[y].solid|=bit;
            else last.rows[y].solid&=~bit;
        }
    }
    auto &pa=published_actors[seat];
    const bool actor_keyframe=keyframe||p.repairing_scene||pa.epoch!=epoch||pa.room!=h.room||!pa.count;
    const auto scene_us=monotonic_us();
    auto &stream=actor_stream[seat];
    static Actor baseline[Capacity];
    memcpy(baseline,outbound.actors,sizeof(Actor)*n);
    unsigned rem_n=0,ups_n=0,omitted=0;
#ifdef DRTC_ROAD_BENCH
    unsigned blocker_updates=0;
#endif
    if(actor_keyframe){
        h.actor_delta=0;h.removed_count=0;h.upserted_count=0;
    }else{
        unsigned pi=0,ci=0;
        while(pi<pa.count||ci<unsigned(n)){
            if(pi<pa.count&&(ci>=unsigned(n)||pa.values[pi].id<outbound.actors[ci].id)){
                delta_removed[rem_n++]=pa.values[pi++].id;
            }else if(ci<unsigned(n)&&(pi>=pa.count||outbound.actors[ci].id<pa.values[pi].id)){
                delta_upserted[ups_n++]=outbound.actors[ci++];
            }else{
                const auto &a=outbound.actors[ci];
                if(memcmp(&pa.values[pi],&a,sizeof(Actor))!=0){
                    const bool player=a.kind==1&&a.seat<4&&(anchors[seat].previous.mask&(1u<<a.seat));
                    const auto sent=player?anchors[seat].last_sent_us:stream.pose_sent_us[a.id];
                    const bool live=stream.epoch==epoch&&stream.room==a.room&&sent&&scene_us<=sent+90000&&
                        (player||(a.kind!=1&&stream.last[a.id].generation==uint16_t(a.generation)));
                    if(live&&scene_us<stream.refresh[a.id]+350000+10000*(a.id%11)&&streamed_change(pa.values[pi],a)){
                        if(refresh_blocker(pa.values[pi],a,h.room,view_x,view_y)){
                            delta_upserted[ups_n++]=a;
#ifdef DRTC_ROAD_BENCH
                            ++blocker_updates;
#endif
                        }else{
                            baseline[ci]=pa.values[pi];++omitted;
                        }
                    }else delta_upserted[ups_n++]=a;
                }
                ++pi;++ci;
            }
        }
        h.actor_delta=1;h.removed_count=uint16_t(rem_n);h.upserted_count=uint16_t(ups_n);
    }
    NearActors nearby{};
    if(keyframe && p.has_view && p.mission_epoch==epoch && last.room!=h.room)nearby.select(h,outbound.actors);
    const bool changed_room=p.has_view && p.mission_epoch==epoch && last.room!=h.room;
    uint32_t source_links=changed_room?current_links_digest(last.room):0;
    const bool from_offer=changed_room && last.room==p.patch_slot.patch.source;
    ArtFrame payload{};payload.frame=h;
    auto &history=p.terrain_out.history[h.room];
    const unsigned edits=collect_art_changes(history,h,limit,payload.edits);
    // Queue a single validated sample ahead of the first keyframe.
    // The ordinary head and palette still follow on the terrain lane.
    if(p.patch_lane&&(!p.has_view||p.mission_epoch!=epoch)){
        const auto arrival=read_room_tint(h.room);
        if(drlight::valid(arrival))send_terrain(p,Type::RoomTint,&arrival,sizeof(arrival));
    }
    bool ok=send_packet(p,Type::MissionFrame,&payload,sizeof(Frame)+edits*sizeof(ArtEdit));
    if(ok)for(unsigned i=0;i<edits;++i){
        auto &e=payload.edits[i];
        history.saved((h.top+e.row)*width+h.left+e.col,e.art);
    }
    const uint64_t first_rows=near_rows(h);
    for(int y=h.near_start;ok && h.near_count && y<h.near_start+int(NearRows);++y)
        ok=send_packet(p,Type::MissionTiles,&last.rows[y],sizeof(TileRow));
    if(ok && h.near_count){
        Actors a{};a.number=frame;
        for(int i=0;i<n;++i)if(nearby.includes(h.near_count,outbound.actors[i].id))a.values[a.count++]=outbound.actors[i];
        ok=a.count==h.near_count && send_packet(p,Type::MissionActors,&a,sizeof(a));
    }
    for(int y=0;y<Rows&&ok;y++)if((h.changed_rows&~first_rows)&(uint64_t(1)<<y))
        ok=send_packet(p,Type::MissionTiles,&last.rows[y],sizeof(TileRow));
    for(int x=0;x<Columns&&ok;x++)if(h.changed_cols&(uint64_t(1)<<x)){
        TileCol c{};c.number=frame;c.col=uint8_t(x);
        const uint64_t bit=uint64_t(1)<<x;
        for(int y=0;y<Rows;y++){
            memcpy(c.sprite[y],last.rows[y].sprite[x],sizeof(c.sprite[y]));
            if(last.rows[y].solid&bit)c.solid|=uint64_t(1)<<y;
        }
        ok=send_packet(p,Type::MissionTileCol,&c,sizeof(TileCol));
    }
    last.room=h.room;last.left=h.left;last.top=h.top;p.mission_epoch=epoch;p.has_view=true;
    if(h.actor_delta){
        for(unsigned i=0;i<rem_n&&ok;i+=RemovalBatch){
            ActorRemovals rem{};rem.number=frame;rem.count=uint8_t(std::min<unsigned>(rem_n-i,RemovalBatch));
            memcpy(rem.ids,delta_removed+i,sizeof(uint16_t)*rem.count);
            ok=send_packet(p,Type::MissionActorRemovals,&rem,sizeof(rem));
        }
        for(unsigned i=0;i<ups_n&&ok;i+=Batch){
            Actors a{};a.number=frame;a.count=uint8_t(std::min<unsigned>(ups_n-i,Batch));
            memcpy(a.values,delta_upserted+i,sizeof(Actor)*a.count);
            ok=send_packet(p,Type::MissionActors,&a,sizeof(a));
        }
    }else{
        Actors a{};a.number=frame;
        for(int i=0;i<n&&ok;++i){
            if(nearby.includes(h.near_count,outbound.actors[i].id))continue;
            a.values[a.count++]=outbound.actors[i];
            if(a.count==Batch){ok=send_packet(p,Type::MissionActors,&a,sizeof(a));a={};a.number=frame;}
        }
        if(ok && a.count)ok=send_packet(p,Type::MissionActors,&a,sizeof(a));
    }
    if(ok){
        p.door_visit.published(h);
        pa.epoch=epoch;pa.room=h.room;pa.count=uint16_t(n);
        if(animlog::enabled())animlog::event(animlog::open(save_dir),scene_us,"actor-delta",omitted,actor_keyframe?n:ups_n,seat);
#ifdef DRTC_ROAD_BENCH
        if(blocker_updates&&animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_BLOCKERS"))
            animlog::event(animlog::open(save_dir),scene_us,"blocker-refresh",blocker_updates,
                           blocker_updates*sizeof(Actor),seat);
#endif
        memcpy(pa.values,baseline,sizeof(Actor)*n);
        for(unsigned j=0;j<(actor_keyframe?unsigned(n):ups_n);j++)
            stream.refresh[actor_keyframe?baseline[j].id:delta_upserted[j].id]=scene_us;
        anchor_players(seat,h,n);
        const auto &owner=anchors[seat].players[seat];
        uint64_t now=monotonic_ms();
        if(changed_room || p.proof_until){
            bool matched=(from_offer || (!changed_room && now<p.proof_until)) && p.patch_slot.fresh(now) &&
                         patch_matches(p.patch_slot.patch,h,owner,current_tiles);
            if(matched && from_offer)p.proof_until=now+350;
            if(!matched){p.proof_until=0;p.patch_slot.patch={};}
        }
        // The guest may draw this exact window from its terrain cache once motion shows it arrived.
        if(changed_room && owner.id){
            p.door_proof={p.proof_until>now?p.patch_slot.patch.ticket:0u,h.number,h.left,h.top,
                          window_digest(h.room,h.room_columns,h.room_rows,h.left,h.top,last.rows),source_links};
            p.door_proof_room=h.room;p.door_proof_until=now+350;
        }
        if(owner.id)offer_patch(p,h,owner,now);
        else{p.pending_patch={};p.patch_slot.patch={};p.proof_until=0;}
        if(keyframe)p.hiccup.sent_keyframe(h.number);
    }
    // SceneCheck hashes the reconstructed reliable baseline, never a newer streamed pose.
    return ok&&(!available||check_scene(p,h,last.rows,pa.values));
}

static void set_position(double x,double y,double scale){
    FN(0x409ca0,void,double,double)(x,y);FN(0x409ce0,void,double)(scale);
    FN(0x409c60,void,double)(0);FN(0x409d20,void,float,float,float,float)(1,1,1,1);
}
static void draw_sprite(int id,int flip){
    if(id<=0||id>=sprites())return;
    auto sprite=*(uint8_t**)0x86ca3c+32*id;
    if(*(void**)(sprite+0x1c))FN(0x47c460,void,void*,int,int)(sprite,flip,0);
}
// As the game's things are drawn (_thing_shaded_sprite_plot 0x44a860 -> _main_sprite_batch_plot 0x47a720): the
// sprite's own offset (+0x14, +0x16) applied, not centred. The car's wheels sit low in their frame, so drawn
// centred they hide under the body (Death Road Together).
static void draw_sprite_placed(int id,int flip){
    if(id<=0||id>=sprites())return;
    auto sprite=*(uint8_t**)0x86ca3c+32*id;
    if(*(void**)(sprite+0x1c))FN(0x47a720,void,void*,int,int)(sprite,flip,0);
}
using drtile::TileColours;
struct TileLightWindow {
    int left=0,top=0,width=0,height=0;
    float camera_x=0,camera_y=0;
    const drlight::RoomTint* tint=nullptr;
    TileColours cells[Rows*Columns]{};
    drlight::Corners prop_lights[Rows*Columns]{};
    void point_colour(int x,int y,float out[3])const{
        const auto* cell=get(x,y);
        if(!cell){out[0]=out[1]=out[2]=1;return;}
        drlight::ambient_rgb(*tint,x*16+8-camera_x,y*16+8-camera_y,true,out);
        for(int c=0;c<3;++c)out[c]=std::min(1.f,out[c]+cell->added[c]);
    }
    // _game_rgb_lighting_for_pos_ex at the tile centre, where the floating light is the corners' mean (added).
    void point_colour_ex(int x,int y,float lift,float floor,float out[3])const{
        const auto* cell=get(x,y);
        if(!cell){out[0]=out[1]=out[2]=1;return;}
        drlight::ambient_rgb_ex(*tint,x*16+8-camera_x,y*16+8-camera_y,true,lift,floor,out);
        if(!tint->size)return;
        for(int c=0;c<3;++c)out[c]=std::clamp(out[c]+cell->added[c],0.f,1.f);
    }
    // The game samples the same point light for humans, zombies and blood.
    void point_colour_at(float px,float py,float out[3])const{
        if(!width||!height||!tint){out[0]=out[1]=out[2]=1;return;}
        const int x=int(std::floor(px/16.f)),y=int(std::floor(py/16.f));
        const auto* cell=get(x,y);
        drlight::actor_rgb(*tint,px-camera_x,py-camera_y,cell?&prop_lights[cell-cells]:nullptr,
                          px/16.f-x,py/16.f-y,out);
    }
    const TileColours* get(int x,int y) const {
        x-=left;y-=top;
        return x>=0&&y>=0&&x<width&&y<height?cells+y*width+x:nullptr;
    }
};
static TileLightWindow tile_lights;
// _game_draw_things submits all silhouettes before the first coloured
// body. Preserve the base-frame pivot, facing, shake-free parked lift and
// transparency. Never resample animation, mutate gameplay or advance RNG.
static void draw_scenery_shadow(const Actor &a,DrawPosition at,float x,float y,float scale){
    const float alpha=scenery_shadow(a);
    if(alpha<=0.f||a.visual>=sprites())return;
    set_position(x,y+PropShadowDrop*scale,scale);
    if(a.size_x)FN(0x409d00,void,double)(scale*(1.+a.size_x/32.));
    if(a.size_y)FN(0x409d10,void,double)(scale*(1.+a.size_y/32.));
    FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,alpha);
    if(const unsigned parked=parked_frame(a)){
        const auto pose=car_shake(0.f,float(a.item_turn)*360.f/256.f,0,0.f);
        FN(0x409f60,void,double)(pose.lift);
        FN(0x409bb0,void,double)(pose.turn);
        const int base=*(int*)0x86c898;
        if(base>0&&a.visual>=base&&(a.visual-base)%6<4)
            draw_sprite_placed(base+(a.visual-base)/6*6+4+int(parked)-1,a.facing);
    }else{
        FN(0x409bb0,void,double)(a.item_turn*360./256.);
        FN(0x409f10,void,double,double)(a.item_dx*.25,a.item_dy*.25);
    }
#ifdef DRTC_ROAD_BENCH
    auto sprite=*(uint8_t**)0x86ca3c+32*a.visual;
    if(*(void**)(sprite+0x1c)){
        auto *quad=FN(0x47a720,uint8_t*,void*,int,int)(sprite,a.facing,0);
        shade_trace('T',a.id,a.generation,a.room,a.visual,at.x,at.y,tile_lights.camera_x,tile_lights.camera_y,quad);
    }
#else
    (void)at;
    draw_sprite_placed(a.visual,a.facing);
#endif
}
// The local sprite batch returns four vertices. Only RGB is replaced.
// Preserve the native placement, UVs, alpha and the previous unlit fallback.
static void draw_lit_prop(int id,int flip,DrawPosition at,float degrees,const Actor &style){
    const auto &grid=tile_lights;
    if((style.prop_flags&1)||!grid.width||!grid.height||!grid.tint||!grid.tint->size){
        draw_sprite_placed(id,flip);return;
    }
    if(id<=0||id>=sprites())return;
    auto sprite=*(uint8_t**)0x86ca3c+32*id;
    if(!*(void**)(sprite+0x1c))return;
    auto quad=FN(0x47a720,uint8_t*,void*,int,int)(sprite,flip,0);
    if(!quad)return;
    const int width=*(int16_t*)(sprite+4),height=*(int16_t*)(sprite+6);
    if(width<=0||height<=0||width>4096||height>4096)return;
    const float radians=degrees*.01745329252f;
    const float cs=std::cos(radians),sn=std::sin(radians);
    for(unsigned i=0;i<4;++i){
        const auto p=drlight::prop_corner(width,height,flip!=0,i,cs,sn);
        const float x=at.x+p.x,y=at.y+p.y;
        float rgb[3];
        drlight::ambient_rgb_ex(*grid.tint,x-grid.camera_x,y-grid.camera_y,true,0,0,rgb);
        const int col=int(std::floor(x/16.f)),row=int(std::floor(y/16.f));
        const auto *cell=grid.get(col,row);
        for(int c=0;c<3;++c){
            if(cell)rgb[c]+=drlight::corner_light(grid.prop_lights[cell-grid.cells],c,x/16.f-col,y/16.f-row);
            quad[i*32+16+c]=uint8_t((255-style.dim[c])*std::clamp(rgb[c],0.f,1.f));
        }
    }
#ifdef DRTC_ROAD_BENCH
    shade_trace('G',style.id,style.generation,style.room,id,at.x,at.y,grid.camera_x,grid.camera_y,quad);
#endif
}
// The light inputs of the shown room's sign tiles inside the lit window: the sign boxes rerun the native shader
// with their own width (_shop_sign_action).
struct SignLight { int x=0,y=0; drlight::Corners dynamic{},fixed{}; };
static SignLight sign_lights[drtile::SignCap];
static unsigned sign_light_count=0;
static const SignLight* sign_light(int x,int y){
    for(unsigned i=0;i<sign_light_count;++i)if(sign_lights[i].x==x&&sign_lights[i].y==y)return &sign_lights[i];
    return nullptr;
}
// Only renderer-owned inputs are installed while the native corner shader runs on a local quad.
struct NativeTileTint {
    float camera[2],palette[6],gloom;
    uint32_t size;
    NativeTileTint(const drlight::RoomTint& t,float cx,float cy){
        memcpy(camera,(void*)0xa10340,sizeof(camera));
        memcpy(palette,(void*)0x9d62d0,sizeof(palette));
        memcpy(&gloom,(void*)0x9d62c0,4);memcpy(&size,(void*)0x9d62c8,4);
        float center[2]={cx,cy};memcpy((void*)0xa10340,center,sizeof(center));
        memcpy((void*)0x9d62d0,t.tile_near,12);memcpy((void*)0x9d62dc,t.tile_far,12);
        memcpy((void*)0x9d62c0,&t.gloom,4);memcpy((void*)0x9d62c8,&t.size,4);
    }
    ~NativeTileTint(){
        memcpy((void*)0xa10340,camera,sizeof(camera));memcpy((void*)0x9d62d0,palette,sizeof(palette));
        memcpy((void*)0x9d62c0,&gloom,4);memcpy((void*)0x9d62c8,&size,4);
    }
};
static void prepare_tile_lighting(const Frame& h,const TerrainRoom &room,bool retained,float camera_x,float camera_y,int x0,int y0,int x1,int y1){
    tile_lights.width=tile_lights.height=0;sign_light_count=0;
    const bool stable=room.lights.ready&&!room.lights.cells.empty();
    const auto& tint=room.tint;
    if(tint.epoch!=h.epoch || tint.room!=h.room)return;
    if(!tint.size)return;
    const auto& snap=retained?recovery_lighting.grid:live_grid.shown;
    const auto& sources=retained?recovery_lighting.sources:live_emitters;
    const uint64_t receipt_now=GetTickCount64();
    bool grid=(retained||live_activity.grid(receipt_now))&&snap.head.epoch==h.epoch&&snap.head.room==h.room;
    bool list=(retained||(live_activity.emitters(receipt_now)&&receipt_now-live_activity.emitters_ms<400))&&sources.epoch==h.epoch&&sources.room==h.room;
    NativeTileTint native(tint,camera_x,camera_y);
    tile_lights.left=h.left+x0;tile_lights.top=h.top+y0;
    tile_lights.tint=&tint;tile_lights.camera_x=camera_x;tile_lights.camera_y=camera_y;
    tile_lights.width=std::max(0,std::min(x1-x0,int(h.room_columns)-tile_lights.left));
    tile_lights.height=std::max(0,std::min(y1-y0,int(h.room_rows)-tile_lights.top));
    alignas(4) uint8_t tile[0x110]{},quad[128]{};
    tile[5]=15;unsigned static_tiles=0;
    auto fixed_it=room.lights.cells.end();
    if(stable)fixed_it=std::lower_bound(room.lights.cells.begin(),room.lights.cells.end(),
        uint32_t(tile_lights.top*room.width+tile_lights.left),
        [](const drlight::StaticCell& cell,uint32_t index){return cell.index<index;});
    for(int iy=0;iy<tile_lights.height;++iy)for(int ix=0;ix<tile_lights.width;++ix){
        const int x=tile_lights.left+ix,y=tile_lights.top+iy;
        const uint32_t index=uint32_t(y*room.width+x);
        while(fixed_it!=room.lights.cells.end()&&fixed_it->index<index)++fixed_it;
        const auto* fixed=fixed_it!=room.lights.cells.end()&&fixed_it->index==index?&fixed_it->value:nullptr;
        auto moving=grid?snap.at(x,y):nullptr;
        static_tiles+=fixed!=nullptr;
        drlight::Corners dynamic{};
        if(moving)dynamic=*moving;
        if(list)for(unsigned k=0;k<sources.count;++k){
            const auto& v=sources.lights[k];const int reach=int(v.radius/8.f);
            if(std::abs(x-int(v.x/16))>reach||std::abs(y-int(v.y/16))>reach)continue;
            for(int i=0;i<4;++i){
                const float dx=(x+i/2)*16-v.x,dy=(y+i%2)*16-v.y,r2=v.radius*v.radius;
                const float a=r2/(r2+dx*dx+dy*dy),a2=a*a,f=a2*a2*a;
                for(int c=0;c<3;++c)dynamic.rgb[i][c]+=v.rgb[c]*f;
            }
        }
        memcpy(tile+0x84,&dynamic,sizeof(dynamic));
        if(fixed)memcpy(tile+0xb4,fixed,sizeof(*fixed));else memset(tile+0xb4,0,sizeof(dynamic));
        if(!room.signs.empty() && sign_light_count<drtile::SignCap && drtile::sign_at(room.signs,x,y)){
            auto& s=sign_lights[sign_light_count++];
            s.x=x;s.y=y;s.dynamic=dynamic;s.fixed=fixed?*fixed:drlight::Corners{};
        }
        FN(0x47e100,void,uint8_t*,float,float,int,uint8_t*,int,int)(tile,float(16*x+8),float(16*y+8),0,quad,16,16);
        auto& result=tile_lights.cells[iy*tile_lights.width+ix];
        for(unsigned i=0;i<4;++i)memcpy(result.rgb[i],quad+32*i+16,3);
        // A wet tile is also lit with the turtle colour times the water colour, as _map_draw tints it.
        result.has_wet=false;
        const drtile::Art* art=nullptr;
        if(const auto* c=room.cell(x,y))art=&c->art;
        if(art_epoch==h.epoch && !changed_tile_art.empty()){
            const auto it=changed_tile_art.find(art_key(h.room,unsigned(x),unsigned(y)));
            if(it!=changed_tile_art.end())art=&it->second;
        }
        if(art && (art->features&drtile::Wet)){
            float* colour=(float*)0x4d1110;float saved[3];memcpy(saved,colour,sizeof(saved));
            for(int c=0;c<3;++c)colour[c]=saved[c]*tint.water[c];
            FN(0x47e100,void,uint8_t*,float,float,int,uint8_t*,int,int)(tile,float(16*x+8),float(16*y+8),0,quad,16,16);
            memcpy(colour,saved,sizeof(saved));
            for(unsigned i=0;i<4;++i)memcpy(result.wet[i],quad+32*i+16,3);
            result.has_wet=true;
        }
        auto &corners=tile_lights.prop_lights[iy*tile_lights.width+ix];
        if(!fixed&&!moving&&(!list||!sources.count)){
            corners={};
            std::fill_n(result.added,3,0.f);
            continue;
        }
        for(unsigned c=0;c<3;++c){
            float sum=0;
            for(int i=0;i<4;++i){
                corners.rgb[i][c]=dynamic.rgb[i][c]+(fixed?fixed->rgb[i][c]:0.f);
                sum+=corners.rgb[i][c];
            }
            result.added[c]=sum*.25f;
        }
    }
}
// _shop_sign_action (0x4b8e20) on layer 4, from the turtle placed at the tile: two scaled boxes and the text
// (see drtile::Signs). Boxes are lit by the native shader on a local tile built from the received light inputs.
static void draw_shop_sign(const drtile::Sign& sign,uint8_t layer_bits){
    const auto& loc=sign.look;
    auto* box=*(uint8_t**)0x86ca40;
    if(!box)return;
    box+=0x200;
    if(!*(void**)(box+0x1c))return;
    // The turtle keeps _map_draw's per-tile SeamScale (TileProjection::place), as the native sign does.
    FN(0x409f10,void,double,double)((loc.flags&drtile::SignShift)?0.:-8.,-7.);
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    float* colour=(float*)0x4d1110;
    const float base[3]={colour[0],colour[1],colour[2]};
    const double sx=*(double*)0x4d10d8,sy=*(double*)0x4d10e0;
    const SignLight* light=(loc.flags&drtile::SignGlow)||!tile_lights.tint||!tile_lights.tint->size?nullptr:
        sign_light(sign.x,sign.y);
    auto plot=[&](const float* rgb,int extra,float y_scale){
        *(double*)0x4d10d8=double(sign.width+extra)*.125*sx;
        *(double*)0x4d10e0=sy*double(y_scale);
        for(int c=0;c<3;++c)colour[c]=base[c]*rgb[c];
        auto* quad=FN(0x47a720,uint8_t*,void*,int,int)(box,0,0);
        if(quad && light){
            NativeTileTint native(*tile_lights.tint,tile_lights.camera_x,tile_lights.camera_y);
            alignas(4) uint8_t tile[0x110]{};
            tile[4*10+5]=layer_bits;
            memcpy(tile+0x84,&light->dynamic,sizeof(light->dynamic));
            memcpy(tile+0xb4,&light->fixed,sizeof(light->fixed));
            FN(0x47e100,void,uint8_t*,float,float,int,uint8_t*,int,int)(tile,float(16*sign.x+8),float(16*sign.y+8),4,quad,
                sign.width,16);
        }
        memcpy((void*)0x4d10c0,saved,sizeof(saved));
    };
    plot(loc.border,8,1.625f);
    plot(loc.back,6,1.375f);
    for(int c=0;c<3;++c)colour[c]=base[c]*loc.text_rgb[c];
    char text[drtile::SignText];memcpy(text,loc.text,sizeof(text));text[drtile::SignText-1]=0;
    FN(0x474bb0,void,const char*,int)(text,1);
    memcpy((void*)0x4d10c0,saved,sizeof(saved));
}
// The guest's 60 Hz clock for things the game times with its update counter 0x7cba40. A guest never runs the
// game's update, so that counter stands still there (one value for a whole bench run): the frame counter
// 0x530320 advances instead.
static uint32_t guest_tick(){return *(const uint32_t*)0x530320;}
// Use the same font and anchoring as the native world reports.
static void draw_context_hint(const char *label,float x,float y,float scale){
    set_position(x,y,scale);
    FN(0x474b80,void,const char*,int)(label,1);
}
static bool draw_mission_car_hint(const Interaction &hint,const Actor *actors,unsigned n,const Actor &hero,
                                  DrawPosition center,DrawPosition position,float ox,float oy,float scale){
    const auto *car=std::find_if(actors,actors+n,[&](const Actor &a){
        return a.id==hint.car&&a.generation==hint.generation&&a.room==hero.room&&a.kind==3&&a.step;
    });
    if(car==actors+n)return false;
    const float x=position.x,y=position.y;
    const float dx=center.x-x,dy=center.y-y;
    const bool riding=in_vehicle(hero);
    if(!riding&&dx*dx+dy*dy>=40.f*40.f)return false;
    const CarOccupancy occupancy{hint.riders,hint.total};
    if(occupancy.show_count()){
        // Match the native report: only the words change colour. Measure
        // the entire line so both centred runs keep the normal space.
        char count[24],line[40];
        snprintf(count,sizeof(count),"%u / %u",occupancy.boarded,occupancy.total);
        constexpr const char *words="INSIDE CAR";
        snprintf(line,sizeof(line),"%s %s",count,words);
        // Native riders see the count 20 game pixels higher than the guest
        // ground prompt. Leave the approach and boarding labels in place.
        const float cx=ox+x*scale,cy=oy+(y-(riding?50.f:30.f))*scale;
        set_position(cx,cy,scale);
        auto width=[](const char *s){return FN(0x4039f0,float,void*,const char*)((void*)0xa3fb04,s);};
        const float total=width(line),left=width(count),right=width(words);
        draw_context_hint(count,cx-(total-left)*.5f,cy,scale);
        set_position(cx+(total-right)*.5f,cy,scale);
        if(occupancy.full())FN(0x409d20,void,float,float,float,float)(.8f,1.f,.3f,1.f);
        else FN(0x409d20,void,float,float,float,float)(1.f,.3f,.4f,1.f);
        FN(0x474b80,void,const char*,int)(words,1);
        FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
    }
    const bool boarding=!riding&&hint.board;
    if(boarding)draw_context_hint("USE TO GET IN",ox+x*scale,oy+(y-38.f)*scale,scale);
    return occupancy.show_count()||boarding;
}
static void draw_local_exit(int edge,DrawPosition hero,float ox,float oy,float scale,bool car_hint,uint32_t tick){
    if(edge<0)return;
    const auto m=drlight::exit_marker(edge,hero.x,hero.y,tick,*(const uint32_t*)0x530320,
                                      (const float*)0x952720);
    const int label=*(int*)0x86c88c+m.label;
    if(label<=0||label+2>=sprites())return;
    auto* atlas=*(uint8_t**)0x86ca3c;
    auto* text_sprite=atlas+label*32;
    auto* arrow_sprite=atlas+(label+2)*32;
    if(!*(void**)(text_sprite+0x1c)||!*(void**)(arrow_sprite+0x1c))return;
    set_position(ox+(m.x+m.arrow_x)*scale,oy+(m.y+m.arrow_y)*scale,scale);
    // _exit_draw turns the arrow to _calc_angle_to_point(+0x2c, -+0x30) of the particle's own (y-up) offset, i.e. to
    // the on-screen offset. The guest turned it to (dx, -dy): right for side exits, but a top or bottom exit's arrow
    // pointed back into its EXIT text, which is drawn over it, so the up arrow looked missing.
    FN(0x409c60,void,double)(FN(0x41d4e0,float,float,float)(m.arrow_x,m.arrow_y));
    FN(0x406460,void,void*,int,int)(arrow_sprite,0,0);
    set_position(ox+m.x*scale,oy+m.y*scale,scale);
    FN(0x406460,void,void*,int,int)(text_sprite,0,0);
    // Leave room around the ring on side exits. On a top exit the caption sits above the arrow.
    const float x=hero.x+(edge==3?-36.f:edge==1?36.f:0.f);
    const float y=hero.y+(edge==0?-42.f:edge==2?29.f:5.f);
    if(!car_hint)draw_context_hint("LEAVE AREA",ox+x*scale,oy+y*scale,scale);
}
static void draw_host_exit(){
    auto *hero=survivor[0];
    if(!seat_alive(hero)||field(hero,0x54)||hero[4]>=200||hero[4]!=*(const int*)0x9d6294||
       vote_showing()||panel::opened||npcdlg::host_viewing())return;
    const auto grid=resident_grid(hero[4]);
    const auto *desc=FN(0x4809e0,uint8_t*,int)(hero[4]);
    if(!desc||!grid.base)return;
    const DrawPosition pos{*(const float*)(hero+0x2c),*(const float*)(hero+0x30)};
    const int edge=drlight::exit_direction(drlight::exit_edges(desc+0x44),true,pos.x,pos.y,grid.w,grid.h);
    if(edge<0)return;
    const float scale=*(const float*)0x4d14ac;
    const float ox=FN(0x404e00,float,void)()*.5f-*(const float*)0xa10340*scale;
    const float oy=FN(0x404e20,float,void)()*.5f-*(const float*)0xa10344*scale;
    draw_local_exit(edge,pos,ox,oy,scale,false,*(const uint32_t*)0x7cba40);
}
static void draw_room_exit(const Frame& frame,DrawPosition hero,float ox,float oy,float scale,bool car_hint){
    if(frame.spectator||frame.seat!=local_slot()||vote_showing()||panel::opened||npcdlg::guest_viewing())return;
    int edge=drlight::exit_direction(frame.interaction.edges,frame.exit_marker_eligible,
                                     hero.x,hero.y,frame.room_columns,frame.room_rows);
    if(static const char* forced=getenv("DRTC_TEST_EXIT_EDGE");forced&&*forced>='0'&&*forced<='3')
        edge=*forced-'0'; // tests only: draw the marker for that edge wherever the survivor is
    draw_local_exit(edge,hero,ox,oy,scale,car_hint,guest_tick());
}
#include "tile_render.h"
static unsigned rendered_frames,rendered_tiles,rendered_zombies;
constexpr int CacheFirstSlot=220,CacheSlots=16;
struct HumanCacheKey {
    uint32_t epoch=0,generation=0;
    uint16_t actor_id=0,visual=0,weapon=0,foot=0;
    uint8_t room=255,kind=0,seat=255,upper=0;
    Character look{};
};
// A pet's character for the draw (0x489c60): its bank and body, its foot offset (floats 0x124, 0x128; Protocol 52)
// and the colour it multiplies the body by (floats 0xfc-0x108, 1 as the game leaves them). Left at 0 the pet
// was drawn with no alpha: the team dog the guest never saw.
static void apply_pet(uint8_t *ch,const Actor &a){
    field(ch,0x96)=a.upper;field(ch,0xbc)=a.visual;
    const auto foot=pet_foot(a);
    *(float*)(ch+0x124)=foot.x;*(float*)(ch+0x128)=foot.y;
    for(int off=0xfc;off<=0x108;off+=4)*(float*)(ch+off)=1.f;
}
struct HumanCacheEntry { bool valid=false; uint64_t used=0; HumanCacheKey key{}; };
static HumanCacheEntry char_cache[CacheSlots];
static uint8_t saved_cache_slots[CacheSlots][0x2e0];
static bool cache_slots_saved,char_cache_enabled=true;
static uint64_t char_cache_hits,char_cache_misses,char_cache_tick;
static void invalidate_char_cache(){for(auto &e:char_cache)e={};}
static void restore_char_cache(){
    invalidate_char_cache();
    if(!cache_slots_saved)return;
    for(int i=0;i<CacheSlots;i++)memcpy(FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+i),saved_cache_slots[i],0x2e0);
    cache_slots_saved=false;
}
static int acquire_human_cache_slot(const HumanCacheKey &key){
    if(!cache_slots_saved){
        for(int i=0;i<CacheSlots;i++)memcpy(saved_cache_slots[i],FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+i),0x2e0);
        cache_slots_saved=true;
    }
    int idx=-1;
    for(int i=0;i<CacheSlots;i++)if(char_cache[i].valid&&char_cache[i].key.actor_id==key.actor_id){idx=i;break;}
    if(idx<0){
        for(int i=0;i<CacheSlots;i++)if(!char_cache[i].valid){idx=i;break;}
    }
    if(idx<0){
        idx=0;
        for(int i=1;i<CacheSlots;i++)if(char_cache[i].used<char_cache[idx].used)idx=i;
    }
    auto &e=char_cache[idx];
    if(e.valid&&!memcmp(&e.key,&key,sizeof(key))){
        e.used=++char_cache_tick;++char_cache_hits;
        return CacheFirstSlot+idx;
    }
    auto ch=FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+idx);
    memset(ch,0,0x2e0);
    if(key.upper){Actor pet{};pet.upper=key.upper;pet.visual=key.visual;pet.aim_angle=key.foot;apply_pet(ch,pet);}
    else apply_character(ch,key.look,false);
    for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1.f;
    // Scratch character only. The native draw tests health even with a death pose.
    *(int*)(ch+320)=!key.upper&&key.visual==DeadHuman?0:6;ch[684]=1;*(int*)(ch+692)=key.weapon;
    e.valid=true;e.used=++char_cache_tick;e.key=key;++char_cache_misses;
    return CacheFirstSlot+idx;
}
// Clock glyphs and placement from SicksSens3/death-road-together a697232.
// Only validated time fields cross the network. The guest builds its own glyph string.
static void draw_clock(const Frame &frame){
    if(frame.clock_minute==HiddenClock)return;
    const int hour=frame.clock_minute/60;
    char text[24];
    int length=snprintf(text,sizeof(text),"%d:%02d%c",hour%12?hour%12:12,frame.clock_minute%60/5*5,hour<12?'A':'P');
    if(frame.clock_day)snprintf(text+length,sizeof(text)-length," L%u",unsigned(frame.clock_day));
    for(char *c=text;*c;++c){
        switch(*c){
            case 'A': *c=char(0xce);break;
            case 'P': *c=char(0xcf);break;
            case 'L': *c=char(0xd6);break;
            case ' ': *c=char(0xc1);break;
            case ':': *c=char((guest_tick()&0x40)?0xc1:0xcd);break;
            default: *c=char(uint8_t(*c)-0x6d);break;
        }
    }
    const float scale=*(float*)0x4d14ac;
    set_position(0,0,scale);
    float width=FN(0x4039f0,float,void*,const char*)((void*)0xa3fb04,text);
    FN(0x409c70,void,double,double)(int(width)/scale*.5+8.,11.);
    FN(0x409d20,void,float,float,float,float)(.6f,.2f,.2f,1.f);
    FN(0x474b80,void,const char*,int)(text,1);
}
static void draw_ping_indicator(bool field){
    // The inventory tabs occupy the whole header, including the host's three ping columns.
    if(!ping_enabled || !lobby_id || state()==0x4d14ec)return;
    const auto now=GetTickCount64();
    const float native=*(float*)0x4d14ac;
    const float scale=std::max(1.f,std::floor(native));
    const float width=FN(0x404e00,float,void)();
    const int seat_count=hosting?int(std::count_if(peers,peers+3,[](const Peer &p){return p.connection && p.session.phase==drnet::Phase::Ready;})):1;
    int column=0;
    // Panel headings and the front-end lobby cards start just below the header.
    const bool header_has_title=(!field&&!party_active)||eventvote::modal();
    const float y=(header_has_title?8.f:14.f)*scale;
    drlocal::ScopedDrawFlag native_font(text_size::drawing_scaled);
    // Which player this screen is, first (white): "YOU P1" on the host (P1 is always the host), "YOU P<seat>" on a
    // guest. Then the pings: every ping is a guest's link to the host, the same number on both ends. A guest shows
    // just its own number after its tag ("YOU P2  40 ms"), and so does a host with one guest ("YOU P1  40 ms"; the
    // owner read "YOU P1  P2 40 ms" as P2's tag on P1's number). With two or more guests the host names each
    // number by its guest ("YOU P1  P2 40 ms  P3 55 ms").
    {
        char own[16];const int me=local_slot();
        if(hosting)snprintf(own,sizeof(own),"YOU P1");
        else if(me>0&&me<4)snprintf(own,sizeof(own),"YOU P%d",me+1);
        else own[0]=0;
        const float x=width-drlocal::ping_right_units(seat_count+1,column++)*scale;
        if(own[0]){
            set_position(x+scale,y+scale,scale);
            FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,1.f);
            FN(0x474b80,void,const char*,int)(own,0);
            set_position(x,y,scale);
            FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
            FN(0x474b80,void,const char*,int)(own,0);
        }
    }
    for(int i=0;i<(hosting?3:1);++i){
        auto &peer=peers[i];
        if(!peer.connection || peer.session.phase!=drnet::Phase::Ready)continue;
        if(!peer.ping_sample_at || now-peer.ping_sample_at>=250){
            int sample=-1;
            SteamNetConnectionRealTimeStatus_t status{};
            if(sockets && sockets->GetConnectionRealTimeStatus(peer.connection,&status,0,nullptr)==k_EResultOK &&
               status.m_eState==k_ESteamNetworkingConnectionState_Connected)
                sample=status.m_nPing;
            peer.ping_ms=sample;
            peer.ping_color=drlocal::classify_ping(sample,peer.ping_color);
            peer.ping_sample_at=now;
        }
        // On the host, the guest's seat by its id; a guest's one connection is its own link to the host.
        char who[8]{};
        if(hosting&&seat_count>1){int seat=0;for(int s=1;s<4&&!seat;s++)if(peer.peer_id&&seats[s].id==peer.peer_id)seat=s;
            if(seat)snprintf(who,sizeof(who),"P%d ",seat+1);}
        char label[32];
        if(peer.ping_color==drlocal::PingColor::Unknown)snprintf(label,sizeof(label),"%s--",who);
        else if(peer.ping_ms>9999)snprintf(label,sizeof(label),"%s>9999 ms",who);
        else snprintf(label,sizeof(label),"%s%d ms",who,peer.ping_ms);
        const float x=width-drlocal::ping_right_units(seat_count+1,column++)*scale;
        set_position(x+scale,y+scale,scale);
        FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,1.f);
        FN(0x474b80,void,const char*,int)(label,0);
        set_position(x,y,scale);
        switch(peer.ping_color){
        case drlocal::PingColor::Good: FN(0x409d20,void,float,float,float,float)(.30f,1.f,.40f,1.f);break;
        case drlocal::PingColor::High: FN(0x409d20,void,float,float,float,float)(1.f,.34f,.30f,1.f);break;
        default: FN(0x409d20,void,float,float,float,float)(.80f,.80f,.80f,1.f);break;
        }
        FN(0x474b80,void,const char*,int)(label,0);
    }
}
static void draw_net_debug_overlay(){
    // Numbers-only network telemetry (toggled with F9). Never display IP/relay
    // addresses, POP IDs, connection descriptions, Steam names, or SteamIDs.
    SteamNetConnectionRealTimeStatus_t status{};
    SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
    bool have_status=false;
    uint32_t total_soft_drops=0;
    if(hosting){
        for(const auto &p:peers)total_soft_drops+=p.soft_dropped_inputs;
        for(const auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready&&sockets){
            if(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)==k_EResultOK){have_status=true;break;}
        }
    }else if(peers[0].connection&&sockets){
        have_status=sockets->GetConnectionRealTimeStatus(peers[0].connection,&status,2,lanes)==k_EResultOK;
    }
    const uint64_t now_us=monotonic_us();
    const int ping=have_status?status.m_nPing:0;
    const int ql=have_status&&status.m_flConnectionQualityLocal>=0.f?int(status.m_flConnectionQualityLocal*100.f+.5f):-1;
    const int qr=have_status&&status.m_flConnectionQualityRemote>=0.f?int(status.m_flConnectionQualityRemote*100.f+.5f):-1;
    const int64_t max_q_us=have_status?std::max<int64_t>(lanes[0].m_usecQueueTime,lanes[1].m_usecQueueTime):0;
    const double qms=double(max_q_us)/1000.0;
    const int out_bps=have_status?int(status.m_flOutBytesPerSec+.5f):0;
    const int in_bps=have_status?int(status.m_flInBytesPerSec+.5f):0;
    const int pend_r=have_status?std::max(status.m_cbPendingReliable,lanes[0].m_cbPendingReliable+lanes[1].m_cbPendingReliable):0;
    const int pend_u=have_status?std::max(status.m_cbPendingUnreliable,lanes[0].m_cbPendingUnreliable+lanes[1].m_cbPendingUnreliable):0;
    const uint32_t mgap=max_motion_gap_5s_ms(now_us);
    const unsigned sc_hz=measured_scene_hz;
    const uint32_t idly=uint32_t(remote_interp_enabled?remote_interpolation.current_delay_ms():0);
    char lines[4][96]{};
    snprintf(lines[0],sizeof(lines[0]),"PING:%dMS Q:%d/%d%% QT:%.1fMS",ping,ql,qr,qms);
    snprintf(lines[1],sizeof(lines[1]),"IO:%d/%d B/S PR:%d PU:%d",out_bps,in_bps,pend_r,pend_u);
    snprintf(lines[2],sizeof(lines[2]),"MG5S:%uMS SC:%uHZ ID:%uMS DR:%u",mgap,sc_hz,idly,total_soft_drops);
    const float native=*(float*)0x4d14ac;
    const float scale=std::max(1.f,native*.75f);
    if(hosting){
        size_t used=0;
        for(unsigned i=0;i<3;i++)if(peers[i].connection && peers[i].session.phase==drnet::Phase::Ready){
            const auto rate=peers[i].light_governor.rate;
            if(rate)used+=snprintf(lines[3]+used,sizeof(lines[3])-used,"P%u LIGHT %u B/S ",i+2,rate);
            else used+=snprintf(lines[3]+used,sizeof(lines[3])-used,"P%u LIGHT OFF ",i+2);
        }
    }else snprintf(lines[3],sizeof(lines[3]),"LIVE LIGHT %s",live_lighting_recent()?"ACTIVE":"QUIET");
    for(int i=0;i<4;i++){
        set_position(8.f*native,(24.f+i*9.f)*native,scale);
        FN(0x409d20,void,float,float,float,float)(.85f,1.f,.85f,1.f);
        FN(0x474b80,void,const char*,int)(lines[i],0);
    }
}
// A guest's own car menu (Death Road Together): shown while the guest's survivor is in a car that is ready
// for it. Up/down choose, any button picks; the host runs the pick as that guest.
static struct {int shown,sel;int word[CarWords];const char *label[CarWords];int8_t y;CarButton button;uint64_t since;} car_menu;
static void draw_car_menu(){
    if(!car_menu.shown)return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    const float native=*(float*)0x4d14ac;
    char text[64];snprintf(text,sizeof(text),"\x8e %s \x8b",car_menu.label[car_menu.sel]);
    set_position(w*.5f,h-20.f*native,native);
    FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
    FN(0x474b80,void,const char*,int)(text,1);
}
// Tests only (DRTC_TEST_GUEST_DOOR): the guest walks to the nearest door, through it, then straight back, again
// and again, logging each crossing so DRTC_TEST_DOOR_LOG can time the guest's view against the host.
static void test_door_walk(const Scene &s,Input &v){
    static int start_room=-1;static uint64_t crossed_at;static unsigned crossings;
    const Actor *self=nullptr;
    for(unsigned i=0;i<Capacity;i++){const auto &a=s.actors[i];if(a.id&&a.kind==1&&a.seat==s.header.seat){self=&a;break;}}
    if(!self||!s.header.door_count||in_vehicle(*self))return;
    const uint64_t now=GetTickCount64();
    if(start_room<0)start_room=s.header.room;
    if(s.header.room!=start_room){
        if(!crossed_at){crossed_at=now;++crossings;char l[80];snprintf(l,sizeof(l),"test: door walk crossing %u into room %d",crossings,s.header.room);log_line(l);}
        static const auto dwell=getenv("DRTC_TEST_RAPID_RETURN")?150u:400u;
#ifdef DRTC_ROAD_BENCH
        if(test_walk_exit()){v.x=v.y=0;v.buttons=0;return;}
#endif
        if(now-crossed_at<dwell){v.x=v.y=0;return;} // a moment in the new room, then straight back
        start_room=s.header.room;crossed_at=0;
    }
    const float px=self->x*.25f,py=self->y*.25f;
    // The location's way out (where the survivors arrive) is a door site too: leave it alone (it opens the
    // leave vote), so the walk uses the location's own inside doors.
    static int arrival_room=-1;static float ax,ay;
    if(arrival_room<0){arrival_room=s.header.room;ax=px;ay=py;}
    float best=1e9f,tx=0,ty=0;int facing=0;bool enterable=false;
    for(int pass=0;pass<2&&best==1e9f;pass++) // an enterable door first (pass 0), else any site
    for(unsigned i=0;i<s.header.door_count&&i<DoorSites;i++){
        const auto &d=s.header.doors[i];
        if(!pass&&!(d.flags&DoorEnterable))continue;
        const float dx=(s.header.left+d.column)*16.f+8.f,dy=(s.header.top+d.row)*16.f+8.f;
        if(s.header.room==arrival_room&&(dx-ax)*(dx-ax)+(dy-ay)*(dy-ay)<64.f*64.f)continue;
        const float dist=(dx-px)*(dx-px)+(dy-py)*(dy-py);
        if(dist<best){best=dist;tx=dx;ty=dy;facing=d.facing&3;enterable=!pass;}
    }
    if(best==1e9f)return; // only the way out in reach: stand still
    if(static float lx,ly;tx!=lx||ty!=ly){
        lx=tx;ly=ty;char l[140];snprintf(l,sizeof(l),"test: door walk target %.0f,%.0f facing %d enterable %d from %.0f,%.0f room %d sites %u",
                                         tx,ty,facing,int(enterable),px,py,s.header.room,s.header.door_count);log_line(l);
    }
    float mx=tx-px,my=ty-py;
#ifdef DRTC_ROAD_BENCH
    // The parking deck has a line of wrecks between the two doors.
    // Walk up the right-hand aisle before turning back to the door.
    static const auto split=road_bench::split_exit(getenv("DRTC_TEST_INDOOR_SPLIT"));
    if(test_walk_exit()&&split==road_bench::SplitExit::Garage&&s.header.room==1&&
       facing==0&&s.header.room_columns==31&&s.header.room_rows==18){
        // Door columns vary across seeds. The aisle stays at column 19.
        if(py>15.f*16.f){
            // Clear the narrow entrance before steering sideways.
            mx=0.f;my=-1.f;
        }else if(my<-40.f){
            mx=19.f*16.f+8.f-px;
            my=std::abs(mx)>8.f?0.f:std::max(my,-48.f);
        }else if(std::abs(mx)>10.f)my=0.f;
    }
#endif
    if(best<20.f*20.f){
        constexpr int fx[]={0,1,0,-1},fy[]={-1,0,1,0};
        // Stay aimed at the actual doorway if a crowd nudges the walker
        // sideways. A pure forward push outside the tile can last seconds.
        const float side=fx[facing]?my:mx;
        if(std::abs(side)>2.f){
            const float steer=std::clamp(side/9.f,-1.f,1.f);
            mx=fx[facing]?float(fx[facing]):steer;
            my=fy[facing]?float(fy[facing]):steer;
            static uint64_t note;
            if(now-note>400){log_line("test: door walk realign");note=now;}
        }else{mx=float(fx[facing]);my=float(fy[facing]);}
    }
    const float len=std::sqrt(mx*mx+my*my);if(len<=0)return;
    v.x=int8_t(mx/len*127);v.y=int8_t(my/len*127);v.buttons=0;
}
#ifdef DRTC_ROAD_BENCH
static void guest_trail(const Scene &s,Input &v){
    static uint32_t first;
    static int room=-1;
    static road_bench::Trail trail;
    static uint64_t note;
    const auto &h=s.header;
    if(!first)first=h.epoch;
    if(!first||first!=h.epoch||h.spectator||!h.room||h.seat!=1)return;
    const Actor *me=nullptr,*leader=nullptr;
    for(const auto &a:s.actors)if(a.id&&a.kind==1&&a.room==h.room){
        if(a.seat==h.seat)me=&a;
        if(a.seat==0)leader=&a;
    }
    if(!me||in_vehicle(*me))return;
    v.x=v.y=0;v.buttons=0;
    if(room!=h.room){room=h.room;trail={};note=0;}
    const auto now=GetTickCount64();
    using Point=road_bench::Trail::Point;
    Point at{me->x*.25f,me->y*.25f};
    const auto &own=own_prediction;
    if(own.active()&&own.epoch==h.epoch&&own.room==room&&own.id==me->id&&own.generation==me->generation)
        at={own.state.x,own.state.y};
    if(leader)trail.observe({leader->x*.25f,leader->y*.25f});
    Point aim{};
    bool moving=trail.target(at,aim);
    if(!trail.count)return;
    float dx=aim.x-at.x,dy=aim.y-at.y;
    if(!leader&&trail.count==1){
        float best=48*48;
        int facing=-1;
        for(unsigned k=0;k<h.door_count&&k<DoorSites;++k){
            const auto &d=h.doors[k];
            Point p{(h.left+d.column)*16.f+8,(h.top+d.row)*16.f+8};
            const float range=trail.gap(aim,p);
            if(range<best){best=range;dx=p.x-at.x;dy=p.y-at.y;facing=d.facing&3;}
        }
        if(facing>=0){
            moving=true;
            if(std::hypot(dx,dy)<22){
                constexpr int fx[]={0,1,0,-1},fy[]={-1,0,1,0};
                if(fx[facing])dx=9.f*fx[facing];
                else dy=9.f*fy[facing];
                v.buttons=now%200<80?4:0;
            }
        }
    }
    if(leader&&bench_exit_case()==road_bench::ExitCase::Spare){
        for(const auto &car:s.actors){
            if(!car.id||car.kind!=3||car.room!=room||!parked_frame(car))continue;
            const Point centre{car.x*.25f,car.y*.25f};
            if(trail.gap(centre,{leader->x*.25f,leader->y*.25f})>26*26||trail.gap(centre,at)>40*40)continue;
            dx=centre.x-at.x;dy=centre.y-at.y;moving=true;
            v.buttons=now%250<100?4:0;
            break;
        }
    }
    if(leader&&in_vehicle(*leader))v.buttons=now%250<100?4:0;
    const float len=std::max(10.f,std::hypot(dx,dy));
    if(moving){v.x=int8_t(std::lround(127*dx/len));v.y=int8_t(std::lround(127*dy/len));}
    if(now>=note){
        note=now+1000;
        char l[140];snprintf(l,sizeof(l),"test: guest trail room %d at %.0f %.0f aim %.0f %.0f remaining %u leader %d axes %d %d",
            room,at.x,at.y,aim.x,aim.y,trail.count,int(leader!=nullptr),int(v.x),int(v.y));log_line(l);
    }
}
#endif
// Returns true when the menu has the controls this frame (the survivor doesn't move or act).
static bool car_menu_input(const Scene &s,Input &v,bool blocked){
    const Actor *self=nullptr;
    for(unsigned i=0;i<Capacity;i++){const auto &a=s.actors[i];if(a.id&&a.kind==1&&a.seat==s.header.seat){self=&a;break;}}
    const uint8_t pose=(!blocked&&self&&!s.header.spectator&&!own_body_dead())?s.header.interaction.menu:0;
    const int n=car_menu_items(pose,car_menu.word,car_menu.label);
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_INTERACT_LOG")){
        static int previous=-1;
        if(previous!=pose){
            previous=pose;
            char buf[88];snprintf(buf,sizeof(buf),"test: guest vehicle menu %u first %d",unsigned(pose),n?car_menu.word[0]:-1);
            log_line(buf);
        }
    }
#endif
    if(n&&remote_living>=0&&(remote_living&1)){
        bool riding=false;
        for(const auto &a:s.actors)
            if(a.id&&a.kind==1&&a.seat==0&&a.room==self->room&&in_vehicle(a)){riding=true;break;}
        if(!riding)for(int j=0;j<n;++j)if(car_menu.word[j]==2)car_menu.label[j]="WAIT FOR P1";
    }
    const uint64_t now=monotonic_us()/1000;
    if(!car_menu.shown&&!car_menu.button.held)car_menu.since=now;
    car_menu.sel=car_selection(car_menu.shown,car_menu.sel,n,car_menu.button.drive);
#ifdef DRTC_ROAD_BENCH
    const bool campaign=getenv("DRTC_TEST_AFTER_EXIT")&&getenv("DRTC_FAKE_STEAM");
    const bool hold_drive=getenv("DRTC_TEST_HOLD_CAR")&&getenv("DRTC_FAKE_STEAM")&&
        (!campaign||s.header.epoch==1);
    // The initial ride has an extra exit option ahead of the drive action.
    if(hold_drive&&(n>=3||pose==InVehicle)){
        if(n>=3)car_menu.sel=(car_menu.word[0]==0)?1:0;
        const auto delay=getenv("DRTC_TEST_HOLD_DELAY");
        v.buttons=now-car_menu.since>=(delay?strtoull(delay,nullptr,10):250)?1:0;
    }
#else
    constexpr bool hold_drive=false;
#endif
    if(!n){
        car_menu.shown=0;
        if(car_menu.button.suspended(pose,v.buttons,now)){
            v.x=v.y=0;v.buttons=0;v.aim=0;
            return true;
        }
        car_menu.y=0;car_menu.button={};car_menu.since=0;return false;
    }
    car_menu.shown=n;if(car_menu.sel>=n)car_menu.sel=n-1;
    const int nav=(v.y<-64&&car_menu.y>=-64)?-1:(v.y>64&&car_menu.y<=64)?1:0;
    if(nav)car_menu.sel=(car_menu.sel+nav+n)%n;
    bool pressed=car_menu.button.poll(car_menu.word[car_menu.sel],v.buttons,nav!=0,now);
    if(static const char *tp=getenv("DRTC_TEST_GUEST_CAR");tp&&now-car_menu.since>strtoull(tp,nullptr,10)&&
       !(hold_drive&&n>=3)){
        car_menu.sel=n-1;
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_TEST_RETURN_CAR")&&n>1)car_menu.sel=0;
#endif
        pressed=1;car_menu.since=now;
        char l[64];snprintf(l,sizeof(l),"test: car menu, %d items, picking %s",n,car_menu.label[car_menu.sel]);log_line(l);
    }
    if(pressed){
        MenuCommand c{s.header.epoch,0,CarMenu,uint8_t(car_menu.word[car_menu.sel]),0,0};
        if(!send_packet(peers[0],Type::MenuCommand,&c,sizeof(c)))leave();
        // A held accelerator must not become LET'S BOOGIE on the next
        // poll. Other one-shot actions retain their normal reset.
        if(!car_menu.button.drive)car_menu.sel=0;
    }
    car_menu.y=v.y;
    v.x=v.y=0;v.buttons=0;v.aim=0;
    return true;
}
static void spectator_hud(bool paused){
    const int screen=state();
    if(!drlocal::spectator_header(run_ending || screen==0x4d13f0,vote_showing(),
                                 screen==0x4d1354 || screen==0x4d1344))return;
    const float w=FN(0x404e00,float,void)();
    const float native=*(float*)0x4d14ac,ui=native*text_size::scales[text_size::level];
    const float row=drlocal::spectator_row(native,ui,ping_enabled&&lobby_id);
    int watch=hosting?watched_survivor(0):int(replica.shown.header.seat);
    const int alive=hosting?int(living_seats()):remote_living;
    if(watch<0||watch>=4||(alive>=0&&!(alive&(1<<watch))))return;
    const bool can_cycle=alive>0&&(alive&(alive-1));
    const float left=w*.5f-(can_cycle?89.f:35.f)*ui;
    for(auto &e:crew)if(e.fielded&&e.owner==watch+1){
        shared_drag::pip(watch,left-8.f*ui,row-2.f*ui,native);break;
    }
    char caption[48];
    snprintf(caption,sizeof(caption),"SPECTATING P%d%s",watch+1,can_cycle?"   LMB NEXT   RMB PREV":"");
    set_position(left,row,native);
    FN(0x474b80,void,const char*,int)(caption,0);
    if(paused){
        set_position(w*.5f-33.f*ui,row+11.f*ui,native);
        float red=.75f+.25f*std::cos(float(GetTickCount64()%1200)*.005236f);
        FN(0x409d20,void,float,float,float,float)(red,.09f,.09f,1.f);
        FN(0x474b80,void,const char*,int)("GAME PAUSED",0);
    }
}
// The replica projects increasing world Y down the screen. Pan is expressed
// in that projection, so a downward screen delta aims toward increasing world Y.
static float pan_x,pan_y;
static int pan_room=-1;
static uint32_t pan_epoch;
static uint64_t pan_time;
static float replica_scale(float w,float h){
    // The native mission renderer reads global_scale after adjusting the local window layout.
    return std::max(*(float*)0x4d14ac,std::max(w/((Columns-2)*16),h/((Rows-2)*16)));
}
static float replica_bound_pan(float target,float actor,float half,int start,int tiles,int room){
    // Only clip where the snapshot ends before the actual map does.
    // Beyond a real map boundary the renderer can show its black background.
    float low=start>0?std::min(0.f,start*16.f+half-actor):-32.f;
    float high=start+tiles<room?std::max(0.f,(start+tiles)*16.f-half-actor):32.f;
    return std::clamp(target,low,high);
}
static void replica_pan(const Frame &frame,DrawPosition position,float w,float h,float scale){
    const auto room=frame.room;
    uint64_t now=GetTickCount64();
    if(pan_room!=room||pan_epoch!=frame.epoch||frame.spectator||!(dr_mouse_settings()&2)){
        pan_room=room;pan_epoch=frame.epoch;pan_time=now;pan_x=pan_y=0;
    }
    float x,y,gx=0,gy=0;
    if(!frame.spectator&&(dr_mouse_settings()&2)&&dr_pointer(&x,&y)){
        gx=32.f*dr_mouse_edge(x,w);gy=32.f*dr_mouse_edge(y,h);
    }
    float ease=1.f-std::exp(-float(std::min<uint64_t>(now-pan_time,64))/85.f);pan_time=now;
    pan_x=replica_bound_pan(pan_x+(gx-pan_x)*ease,position.x,w*.5f/scale,frame.left,Columns,frame.room_columns);
    pan_y=replica_bound_pan(pan_y+(gy-pan_y)*ease,position.y,h*.5f/scale,frame.top,Rows,frame.room_rows);
}
static uint16_t pointer_angle(){
    float x,y;
    if(!(dr_mouse_settings()&1)||!dr_pointer(&x,&y))return 0;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),scale=replica_scale(w,h);
    float dx=(x-w*.5f)/scale+pan_x+camera_offset.x,dy=(y-h*.5f)/scale+pan_y+camera_offset.y;
    dx+=vehicle_view.aim_x;dy+=vehicle_view.aim_y;
    if(dx*dx+dy*dy<4.f)return 0;
    int tenths=int(std::lround(FN(0x41d4e0,float,float,float)(dx,dy)*10));
    return uint16_t(1+(tenths+3600)%3600);
}
struct SpeculativeDisplay {
    SpeculativeRoom lease{};
    Scene scene{};
    OwnPrediction prediction{};
    DoorIntent failed{};
    uint32_t failed_epoch=0;
    // Newest destination-room motion after confirmation, and the forward link's arrival tile. Together they
    // let a rapid return through the same door be predicted before the destination scene arrives.
    PlayerMotion motion{};
    uint16_t entry_column=0,entry_row=0;
    uint32_t start_steps=0; // prediction.steps when the crossing input was sent (the native lockout counts from it)
    bool drawn=false,actors_seen=false,proof_mismatch=false,proof_seen=false,has_motion=false,return_refused=false;
};
static SpeculativeDisplay speculative;
static DoorTiming door_timing;
// A rapid return chained onto the visit it takes back (confirmed or still in flight). speculative shows the
// return; chain_parent keeps the visit, still stepped and reconciled, so a refused return restores it.
static SpeculativeDisplay chain_parent;
static bool chained=false;
static const Actor *own_actor(const Scene &scene,uint16_t id,uint32_t generation){
    if(scene.header.spectator)return nullptr;
    for(unsigned i=0;i<scene.header.count;++i){
        const auto &a=scene.actors[i];
        if(a.kind==1 && a.seat==scene.header.seat && a.room==scene.header.room &&
           a.id==id && a.generation==generation)return &a;
    }
    return nullptr;
}
static void speculation_event(const char *event,float value=0,const char *reason="none"){
    static const bool log_doors=getenv("DRTC_TEST_DOOR_LOG")!=nullptr;
    if(!log_doors)return;
    const auto &lease=speculative.lease;
    const uint64_t now=monotonic_us();
    const auto elapsed=lease.started_us&&now>=lease.started_us?(now-lease.started_us)/1000:0;
    char line[172];
    snprintf(line,sizeof(line),"test: door prediction %s %u -> %u input %u after %llu ms, lease %llu ms, RTT %u ms (%s, %.1f)",
             event,unsigned(lease.intent.room),unsigned(lease.destination),lease.seq,
             (unsigned long long)elapsed,(unsigned long long)(lease.limit_us/1000),peers[0].heartbeat_rtt_ms,reason,value);
    log_line(line);
}
static void clear_speculation(){
    speculative.lease={};speculative.prediction.reset();
    speculative.drawn=speculative.actors_seen=speculative.proof_mismatch=speculative.proof_seen=speculative.has_motion=false;
    speculative.return_refused=false;speculative.start_steps=0;
    chained=false;
}
// While a return is chained, the scene stream can still carry its destination (the room the forward crossing
// left) from before the forward crossing. Such a scene is the return's only once it is no older than the
// return's confirmation, or newer than the forward confirmation.
static bool after_chained_crossing(const Frame &h){
    const auto &l=speculative.lease;const auto &p=chain_parent.lease;
    return !chained || (!l.waiting() && h.number>=l.confirmed_frame) || (!p.waiting() && h.number>p.confirmed_frame);
}
static DoorWindows door_windows;
static bool prepare_speculative_window(){
    auto &display=speculative;
    auto &header=display.scene.header;
    if(terrain_cache.epoch!=display.lease.epoch || !terrain_cache.ready(header.room))return false;
    const auto &room=terrain_cache.rooms[header.room];
    const int cx=int(std::floor(display.prediction.state.x/16.f)),cy=int(std::floor(display.prediction.state.y/16.f));
    const auto left=int16_t(std::clamp(cx-Columns/2,0,std::max(0,int(room.width)-Columns)));
    const auto top=int16_t(std::clamp(cy-Rows/2,0,std::max(0,int(room.height)-Rows)));
    if(header.room_columns==room.width && header.room_rows==room.height && header.left==left && header.top==top)return true;
    if(const auto *ready=door_windows.find(terrain_cache,header.room,left,top)){
        memcpy(display.scene.tiles,ready->tiles,sizeof(ready->tiles));
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"door-warm",header.room,left,top);
#endif
    }else if(!terrain_cache.window(header.room,room.width,room.height,left,top,display.scene.tiles))return false;
    header.room_columns=room.width;header.room_rows=room.height;header.left=left;header.top=top;
    return true;
}
// A chained return draws the source room itself. Ending both leases then stays in that room, so the restored
// prediction blends from the position last drawn there instead of jumping to the host's pose.
static OwnPrediction::EntryDraw chain_drawn{};
static void restore_source_prediction(){
    const auto &shown=replica.shown;
    const auto &l=speculative.lease;
    const auto &m=visible_motion;
    const auto *self=own_actor(shown,l.intent.id,l.intent.generation);
    own_prediction.reset();
    own_prediction.entry_draw=chain_drawn;chain_drawn={};
    if(self && shown.header.epoch==l.epoch && shown.header.room==l.intent.room &&
       (m.own.flags&OwnPresent) && m.epoch==l.epoch && m.room==l.intent.room && m.frame>=shown.header.number){
        own_prediction.reconcile(shown,*self,{m.own.x,m.own.y,m.own.vx,m.own.vy},
                                 prediction_params(m.own),m.input_ack,monotonic_us(),m.own.ticks,
                                 (m.attack_state[self->seat]&2u)!=0);
    }
}
static void rollback_speculation(const char *reason,bool restore=true){
    auto &l=speculative.lease;
    if(!l.active())return;
    speculation_event(l.waiting()?"rollback":"ended",0,reason);
    if(l.waiting()){
        speculative.failed=l.intent;speculative.failed_epoch=l.epoch;
    }
    l.cancel(restore,restore_source_prediction);
    clear_speculation();
}
// The host did not take the chained return: show the visit it takes back again (its prediction kept stepping).
static void restore_chain_parent(const char *reason){
    speculation_event("rollback",0,reason);
    speculative=chain_parent;chained=false;
    speculative.return_refused=true; // no second return through the same visit
}
// The forward crossing failed or the view moved elsewhere: end both leases as the forward one ends.
static void rollback_chain(const char *reason,bool restore=true){
    speculation_event("rollback",0,reason);
    chain_drawn={};
    const auto &ret=speculative;
    if(restore && ret.drawn && ret.scene.header.count && ret.scene.header.room==chain_parent.lease.intent.room){
        const uint64_t now=monotonic_us();
        const Actor &hero=ret.scene.actors[0];
        const auto pos=ret.prediction.draw_position(hero,now,&ret.scene);
        chain_drawn={ret.lease.epoch,hero.generation,hero.id,hero.room,int16_t(pos.x*4.f),int16_t(pos.y*4.f),now};
    }
    speculative=chain_parent;chained=false;
    rollback_speculation(reason,restore);
    chain_drawn={};
}
static void expire_speculation(uint64_t now_us){
    const auto &l=speculative.lease;
    if(l.final_retirement(replica.shown.header.epoch,remote_living)&&own_body_dead()){
        // Neither restore stale movement nor blacklist a door the survivor
        // never reached. Keep the host's last confirmed body for the fade.
        speculation_event("retired",0,"no_living_seat");
        chain_drawn={};room_wait={};clear_speculation();
        return;
    }
    if(chained && l.waiting()){
        if(chain_parent.lease.expired(now_us)){rollback_chain("timeout");return;}
        if(l.expired(now_us)){restore_chain_parent("timeout");return;}
    }else if(l.expired(now_us)){rollback_speculation("timeout");return;}
    if(l.active() && (hold_since || vote_showing() || peers[0].repairing_scene)){
        if(chained)rollback_chain("session_gate");
        else rollback_speculation("session_gate");
    }
}
[[maybe_unused]] static const char *fallback_reason(DoorFallback reason){
    switch(reason){
        case DoorFallback::Closed:return "closed";
        case DoorFallback::UnknownLink:return "unknown_link";
        case DoorFallback::TerrainPending:return "terrain_pending";
        case DoorFallback::HostBlocked:return "host_gate";
        case DoorFallback::RetryBlocked:return "retry";
        default:return "none";
    }
}
static bool retry_blocked(const Frame &frame,const DoorIntent &intent,float x,float y){
    auto &old=speculative.failed;
    if(speculative.failed_epoch!=frame.epoch || old.room!=frame.room || old.id!=intent.id ||
       old.generation!=intent.generation)old={};
    if(old.id && (x<float(old.x)*16.f-20 || x>=float(old.x)*16.f+36 ||
                  y<float(old.y)*16.f-20 || y>=float(old.y)*16.f+36))old={};
    return old.id && old.x==intent.x && old.y==intent.y;
}
static void enter_speculative_room(const Frame &source,const Actor &actor,const DoorIntent &door,
                                   const TerrainLink &link,uint32_t seq,uint64_t now_us,int8_t x,int8_t y,
                                   const OwnPrediction *base=nullptr){
    auto &d=speculative;
    if(!base)base=&own_prediction;
    const MoveState base_state=base->state;
    const auto base_params=base->params;
    const auto &host=peers[0];
    const uint32_t round_trip_ms=std::max(host.heartbeat_rtt_ms,uint32_t(std::max(0,host.ping_ms)));
    const auto estimate=door_timing.estimate(source.epoch,now_us,round_trip_ms);
    if(!d.lease.start(source,door,link,seq,now_us,x,y,estimate))return;
    d.entry_column=link.entry_column;d.entry_row=link.entry_row;
    auto &h=d.scene.header;
    h=source;h.interaction={};h.precipitation=0;h.room=link.destination;h.count=1;h.room_columns=h.room_rows=0;h.door_count=0;
    d.scene.actors[0]=actor;d.scene.actors[0].room=h.room;
    auto &pred=d.prediction;
    pred.state=base_state;
    pred.state.x=float(link.entry_column*16+8);pred.state.y=float(link.entry_row*16+8);
    pred.params=base_params;
    pred.valid=true;pred.epoch=source.epoch;pred.id=actor.id;pred.generation=actor.generation;pred.room=h.room;
    pred.last_progress_us=now_us;
    if(!prepare_speculative_window()){clear_speculation();return;}
    pred.enter_scene(d.scene);
    pred.params.entry=preview_entry(d.scene,pred.state);
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,"preview-entry",
        h.room,int(move_solid(d.scene,pred.state.x,pred.state.y)),int(pred.params.entry.x>=0));
#endif
    d.scene.actors[0]=pred.draw(d.scene.actors[0],now_us);
    d.start_steps=pred.steps;d.return_refused=false;
    speculation_event("start");
}
// A confirmed visit follows the host's survivor in the room entered. Returns the correction, or -1 when the
// motion is not for that room.
static float follow_display_motion(SpeculativeDisplay &d,const PlayerMotion &m,bool proved,const drnet::DoorProof &proof,
                                   uint64_t now_us,unsigned seat){
    const auto &l=d.lease;
    if(!l.active() || l.waiting() || seat>=4 || m.epoch!=l.epoch || m.room!=l.destination || m.frame<l.confirmed_frame ||
       !(m.mask&(1u<<seat)) || !(m.own.flags&OwnPresent))return -1.f;
    if(proved && !d.proof_seen && proof.frame>l.source_frame){
        d.proof_seen=true;
        d.proof_mismatch=!l.proof_matches(proof.source_links_digest) || cache_ticket!=proof.frame;
        if(&d==&speculative)speculation_event("proof",0,d.proof_mismatch?"mismatch":"match");
    }
    auto &actor=d.scene.actors[0];
    actor.step=m.anim[seat]>>1;actor.facing=m.anim[seat]&1;actor.weapon=m.weapon[seat];actor.wield=m.wield[seat];
    actor.x=m.positions[seat].x;actor.y=m.positions[seat].y;actor.z=m.positions[seat].z;
    d.scene.header.number=m.frame;
    const auto &host=m.own;
    const float err=d.prediction.reconcile(d.scene,actor,{host.x,host.y,host.vx,host.vy},
                    prediction_params(host),m.input_ack,now_us,host.ticks,(m.attack_state[seat]&2u)!=0);
    if(!d.has_motion || m.frame>=d.motion.frame){d.motion=m;d.has_motion=true;}
    return err;
}
static void process_speculative_motion(const PlayerMotion &m,bool proved,const drnet::DoorProof &proof,uint64_t now_us){
    auto &d=speculative;
    auto &l=d.lease;
    if(!l.active())return;
    const unsigned seat=unsigned(local_slot());
    // Whether the input the host is applying, or a newer one, can still take the visit's door. Inputs the
    // display did not record (none at or after the ack) leave the visit waiting.
    auto heading=[&](const SpeculativeDisplay &s){
        bool toward=false;
        const bool recorded=s.prediction.inputs_from(m.input_ack,[&](int8_t x,int8_t y){if(s.lease.toward(x,y))toward=true;});
        return toward || !recorded;
    };
    const auto before_limit=l.limit_us;
    DoorDecision result=DoorDecision::Wait;
    if(chained && l.waiting()){
        // The forward crossing decides first: refused or elsewhere ends both. The room it entered keeps the
        // parent's prediction current in case the return is refused.
        auto &parent=chain_parent;
        const bool forward_waiting=parent.lease.waiting();
        const auto forward=parent.lease.observe(m,seat,now_us,heading(parent));
        switch(forward){
            case DoorDecision::OtherRoom:rollback_chain("different_room");return;
            case DoorDecision::Refused:rollback_chain("input_ack");return;
            case DoorDecision::Timeout:rollback_chain("timeout");return;
            default:break;
        }
        follow_display_motion(parent,m,proved,proof,now_us,seat);
        result=l.observe_chained(m,seat,now_us,!parent.lease.waiting(),parent.lease.confirmed_frame,heading(d));
        switch(result){
            case DoorDecision::OtherRoom:rollback_chain("different_room");return;
            case DoorDecision::Refused:restore_chain_parent("input_ack");return;
            case DoorDecision::Timeout:restore_chain_parent("timeout");return;
            default:break;
        }
        if(forward_waiting && !parent.lease.waiting())speculation_event("forward",0,"confirmed");
    }else{
        result=l.observe(m,seat,now_us,heading(d));
        switch(result){
            case DoorDecision::OtherRoom:rollback_speculation("different_room");return;
            case DoorDecision::Refused:rollback_speculation("input_ack");return;
            case DoorDecision::Timeout:rollback_speculation("timeout");return;
            default:break;
        }
    }
    if(before_limit!=l.limit_us)
        speculation_event("grace",0,m.input_ack<l.seq?"input_pending":"approach");
    const float err=follow_display_motion(d,m,proved,proof,now_us,seat);
    if(result==DoorDecision::Confirm){
        speculation_event("confirmed",std::max(0.f,err),chained?"chained":"motion");
        speculation_event("ack_delta",float(double(m.input_ack)-double(l.seq)),"motion");
    }
}
static void commit_speculation(const Scene &scene,uint64_t now_us){
    auto &d=speculative;
    auto &l=d.lease;
    if(!l.active())return;
    if(l.predates(scene.header))return;
    if(chained && scene.header.epoch==l.epoch){
        // The room the forward crossing entered belongs to the parent; the return's destination from before
        // the forward crossing decides nothing.
        if(scene.header.room==l.intent.room)return;
        if(scene.header.room==l.destination && !after_chained_crossing(scene.header))return;
    }
    if(scene.header.epoch==l.epoch && scene.header.room==l.intent.room &&
       own_actor(scene,l.intent.id,l.intent.generation))return;
    if(scene.header.epoch==l.epoch && scene.header.room==l.destination && scene.header.number>l.source_frame &&
       own_actor(scene,l.intent.id,l.intent.generation)){
        if(l.waiting()){
            const auto *self=own_actor(scene,l.intent.id,l.intent.generation);
            const float error=std::hypot(d.prediction.state.x-self->x*.25f,d.prediction.state.y-self->y*.25f);
            speculation_event("confirmed",error,"scene");
        }
        // Both confirmation paths have verified the room and survivor identity.
        // Keep the displayed prediction until the next authoritative motion replays it.
        own_prediction=d.prediction;
        // Motion for this room was dropped while the scene was late; keep the newest so door readiness is current.
        door_motion={};
        if(d.has_motion && d.motion.epoch==scene.header.epoch && d.motion.room==scene.header.room &&
           d.motion.frame>=scene.header.number)
            door_motion=d.motion;
        clear_speculation();
    }else{
        // A switch to watching another survivor ends the local lease.
        // Keep this distinct from a rejected crossing in test telemetry.
        const char *reason=scene.header.epoch!=l.epoch?"epoch_changed":
            scene.header.spectator?"spectator":"view_changed";
        if(chained)rollback_chain(reason,false);
        else rollback_speculation(reason,false);
    }
}
// A rapid return through the door just crossed, while the destination scene is still in flight. The return
// link comes from the cached links of the room just entered, paired with the forward door at both ends, and uses
// the native 10 px reach after the native lockout, so the guest predicts the crossing on the same input that
// crosses on the host. A confirmed visit also needs the host to report the survivor door-ready; a visit still in
// flight (the host has not reported the room entered yet) needs current motion from the host.
static const TerrainLink *return_link(const Input &v,uint64_t send_us,DoorIntent &door){
    const auto &d=speculative;const auto &l=d.lease;const auto &p=d.prediction;const auto &m=d.motion;
    const unsigned seat=unsigned(local_slot());
    if(!l.active() || (chained && l.waiting()) || d.return_refused || !replica_control() || seat>=4 ||
       !p.valid || p.epoch!=l.epoch || p.room!=l.destination || p.id!=l.intent.id || p.generation!=l.intent.generation ||
       hold_since || vote_showing() || peers[0].repairing_scene)return nullptr;
    // OwnDoorReady stays clear through the native lockout after arriving, and a survivor pushing into the door
    // crosses back on the first tick after it, so a quick return never sees it set: the lockout is counted in
    // steps instead, and only the blockers the motion carries refuse here. A return the host does not take
    // restores the visit (restore_chain_parent) and is not tried again during it.
    constexpr uint8_t blockers=OwnNoCollide|OwnFrozen|OwnInputBlocked|OwnUnsupported;
    if(l.waiting()){
        if(!last_motion_rx_us || send_us<last_motion_rx_us || send_us-last_motion_rx_us>100000 ||
           (visible_motion.own.flags&blockers))return nullptr;
    }else if(!d.has_motion || m.epoch!=l.epoch || m.room!=l.destination || !(m.mask&(1u<<seat)) ||
             !(m.own.flags&OwnPresent) || (m.own.flags&blockers) ||
             !p.last_anchor_us || send_us<p.last_anchor_us || send_us-p.last_anchor_us>100000)return nullptr;
    return drmission::return_link(terrain_cache,l,d.entry_column,d.entry_row,p.state.x,p.state.y,v.x,v.y,
                                  p.steps-d.start_steps,door);
}
static void enter_return_room(const DoorIntent &door,const TerrainLink &link,uint32_t seq,uint64_t now_us,int8_t x,int8_t y){
    auto &d=speculative;
    static SpeculativeDisplay previous_parent;
    const bool was_chained=chained;
    if(was_chained)previous_parent=chain_parent;
    chain_parent=d;
    Frame source=d.scene.header;
    source.links_digest=terrain_cache.rooms[d.lease.destination].links.digest;
    const Actor actor=d.scene.actors[0];
    const OwnPrediction base=d.prediction;
    // The visit becomes the source of the next one and stays as the chain's parent.
    d.lease={};d.drawn=d.actors_seen=d.proof_mismatch=d.proof_seen=d.has_motion=false;
    enter_speculative_room(source,actor,door,link,seq,now_us,x,y,&base);
    if(!d.lease.active()){
        d=chain_parent;chained=was_chained;
        if(was_chained)chain_parent=previous_parent;
        return;
    }
    chained=true;
    speculation_event("chained",0,chain_parent.lease.waiting()?"in_flight":"confirmed");
}
// Part D guest blood: bits of the shown room only, advanced once per native tick (0x530320) against the terrain
// cache. Landing uses the guest's own replayed RNG word (flip and splat variant are cosmetic).
static drblood::Sim blood_sim;
static drblood::Seen blood_seen;
static drblood::Mrand blood_land;
static uint32_t blood_tick;
static void blood_play(const drblood::Events &e){
    blood_sim.place(e.epoch,e.room);
    unsigned played=0;
    for(unsigned i=0;i<e.count;i++){
        const auto &v=e.events[i];
        if(!blood_seen.fresh(e.epoch,v.seq))continue;
        drblood::Mrand r{v.rng};
        blood_sim.spawn(v,[&](float lo,float hi){return r.frnd(lo,hi);},
            [](float angle,float speed,float *x,float *y){FN(0x41d2f0,void,float,float,float*,float*)(angle,speed,x,y);});
        if(v.kind==drblood::Casing&&animlog::enabled())
            animlog::event(animlog::open(save_dir),monotonic_us(),"casing",v.seq,v.variant,e.room);
        if(v.kind!=drblood::Casing)blood_land.seed=r.seed;
        ++played;
    }
    (void)played;
}
static void blood_advance(const Frame &h,const TerrainRoom *room){
    blood_sim.place(h.epoch,h.room);
    const uint32_t now=*(const uint32_t*)0x530320;
    const uint32_t ticks=blood_tick?std::min<uint32_t>(now-blood_tick,10):0;
    blood_tick=now;
    if(!blood_sim.count)return;
    for(uint32_t t=0;t<ticks&&blood_sim.count;t++)
        blood_sim.step([&](float x,float y){
            if(!room||!room->complete)return drblood::Surface{true,false,false};
            const auto *c=room->cell(int(std::floor(x/16.f)),int(std::floor(y/16.f)));
            return drblood::Surface{c!=nullptr,c&&c->solid,false};
        },[]{return blood_land.coin();},[](int lo,int hi){return blood_land.rnd(lo,hi);});
}
static void draw_blood(unsigned layer,float ox,float oy,float scale){
    auto *const atlas=*(uint8_t**)0x6e3dc4;
    const int base=*(const int*)0x86c88c;
    if(!blood_sim.count||!atlas)return;
    for(unsigned i=0;i<blood_sim.count;i++){
        const auto &b=blood_sim.bits[i];
        if(b.layer!=layer)continue;
        const int id=(b.sweat_sprite?*(const int*)0x86c938:base)+b.variant;
        if(id<=0||id>=sprites())continue;
        auto *sprite=atlas+32*id;
        if(!*(void**)(sprite+0x1c))continue;
        set_position(ox+b.x*scale,oy+(b.y+b.z)*scale,scale*b.scale);
        if(b.casing){
            FN(0x409bb0,void,double)(b.angle);
            if(animlog::enabled()){
                static drblood::Seen drawn;
                if(drawn.fresh(blood_sim.epoch,b.event_seq))
                    animlog::event(animlog::open(save_dir),monotonic_us(),"casing-draw",b.event_seq,b.variant-drblood::CasingBase,blood_sim.room);
            }
        }
        float light[3];tile_lights.point_colour_at(b.x,b.y,light);
        FN(0x409d20,void,float,float,float,float)(b.r*light[0],b.g*light[1],b.b*light[2],drblood::Sim::alpha(b));
        FN(0x406460,void,void*,int,int)(sprite,b.flip,0);
    }
}
// Protocol 43 guest flames (fire.h): the game's flame particles for each burning thing in the shown room, made each
// native tick (0x530320) where the guest draws its body, on the guest's own random numbers (a fire needs none of
// the host's). Its speed is how far the drawn body moved since an earlier tick.
static drfire::Sim fire_sim;
static drfire::Source fire_sources[drfire::SourceCap];
static unsigned fire_source_count;
static drblood::Mrand fire_rng{0x2468ace1u};
static uint32_t fire_tick;
static struct FireTrack {uint32_t epoch,generation,tick;float x,y,vx,vy;} fire_track[Capacity+1];
static void fire_source(uint32_t epoch,const Actor &a,float x,float y){
    if(!drfire::burning(a.fire)||!a.id||a.id>Capacity||fire_source_count>=drfire::SourceCap)return;
    auto &t=fire_track[a.id];const uint32_t now=guest_tick();
    if(t.epoch!=epoch||t.generation!=a.generation||now-t.tick>10)t={epoch,a.generation,now,x,y,0.f,0.f};
    else if(now!=t.tick){
        const float n=float(now-t.tick);
        t.vx=std::clamp((x-t.x)/n,-8.f,8.f);t.vy=std::clamp((y-t.y)/n,-8.f,8.f);t.x=x;t.y=y;t.tick=now;
    }
    fire_sources[fire_source_count++]={a.id,a.fire,a.fire_w,a.fire_h,x,y,t.vx,t.vy};
}
// Protocol 46 (fire.h): the smoke of a fire's hurt, three puffs the guest makes where it draws the thing the host's
// Smoke record names (the host's point when it doesn't draw it), placed on its first frame after it came.
static drfire::SmokeSim smoke_sim;
static drfire::Smoke smoke_queue[8];static unsigned smoke_queued;
static void receive_smoke(const drfire::Smoke &s){if(smoke_queued<8)smoke_queue[smoke_queued++]=s;}
static void place_smoke(const drfire::Smoke &s,bool drawn,float x,float y){
    if(!drawn){x=s.x;y=s.y;}
    smoke_sim.puff(x,y,s,[](float lo,float hi){return fire_rng.frnd(lo,hi);},[]{return fire_rng.coin();});
    if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl){ // tests only
        char l[128];snprintf(l,sizeof(l),"test: guest smoke for %u at %.1f,%.1f (host %.1f,%.1f) drawn %d drift %d",s.id,x,y,s.x,s.y,int(drawn),s.drift);
        log_line(l);
    }
}
static void draw_smoke(float ox,float oy,float scale){
    auto *const atlas=*(uint8_t**)0x6e3dc4;
    const int id=*(const int*)0x86c88c+drfire::SmokeSprite;
    if(!smoke_sim.count||!atlas||id<=0||id>=sprites())return;
    auto *sprite=atlas+32*id;
    if(!*(void**)(sprite+0x1c))return;
    for(unsigned i=0;i<smoke_sim.count;i++){
        const auto &p=smoke_sim.parts[i];
        const float a=drfire::SmokeSim::alpha(p);
        if(!(a>0.f))continue;
        // _particles_draw_ex, then 0x41f810: placed, turned, scaled, its colour at alpha times the fade, plain.
        set_position(ox+p.x*scale,oy+p.y*scale,scale);
        FN(0x409c60,void,double)(p.angle);
        FN(0x409d00,void,double)(scale*p.scale);FN(0x409d10,void,double)(scale*p.scale);
        FN(0x409d20,void,float,float,float,float)(.2f,.2f,.2f,a);
        FN(0x406460,void,void*,int,int)(sprite,p.flip,0);
    }
    set_position(ox,oy,scale);
}
static void fire_advance(const Frame &h){
    fire_sim.place(h.epoch,h.room);smoke_sim.place(h.epoch,h.room);
    const uint32_t now=guest_tick();
    const uint32_t ticks=fire_tick?std::min<uint32_t>(now-fire_tick,10):0;
    fire_tick=now;
    auto coin=[]{return fire_rng.coin();};
    for(uint32_t k=0;k<ticks;k++){
        const uint32_t tick=now-ticks+1+k;
        for(unsigned i=0;i<fire_source_count;i++)for(int n=drfire::spawns(fire_sources[i].fire);n>0;n--)
            fire_sim.burn(fire_sources[i],tick,fire_sim.count,[](int lo,int hi){return fire_rng.rnd(lo,hi);},
                [](float lo,float hi){return fire_rng.frnd(lo,hi);},coin,
                [](float dx,float dy){return FN(0x41d4e0,float,float,float)(dx,dy);});
        fire_sim.step(coin);
        smoke_sim.step();
    }
    if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl){ // tests only: what the guest burns
        static uint64_t at;const uint64_t ms=GetTickCount64();
        if(ms-at>=1000){at=ms;char l[200];
            snprintf(l,sizeof(l),"test: guest fire sources %u particles %u",fire_source_count,fire_sim.count);
            if(fire_source_count){const auto &s=fire_sources[0];
                snprintf(l+strlen(l),sizeof(l)-strlen(l)," first %u fire %u w %u h %u at %.0f,%.0f speed %.2f,%.2f",
                    s.id,s.fire,s.w,s.h,s.x,s.y,s.vx,s.vy);}
            log_line(l);}
    }
}
static void draw_fire(float ox,float oy,float scale){
    auto *const atlas=*(uint8_t**)0x6e3dc4;
    const int base=*(const int*)0x86c88c;
    if(!fire_sim.count||!atlas)return;
    for(unsigned i=0;i<fire_sim.count;i++){
        const auto &p=fire_sim.parts[i];
        const int id=base+p.sprite;
        if(id<=0||id>=sprites())continue;
        auto *sprite=atlas+32*id;
        const float a=drfire::Sim::alpha(p);
        if(!*(void**)(sprite+0x1c)||!(a>0.f))continue;
        // _particles_draw_ex, then _particle_default_additive_draw: placed, turned, scaled in x and y apart, the
        // colour times its alpha, plotted additive.
        set_position(ox+p.x*scale,oy+p.y*scale,scale);
        FN(0x409c60,void,double)(p.angle);
        FN(0x409d00,void,double)(scale*p.sx);FN(0x409d10,void,double)(scale*p.sy);
        FN(0x409d20,void,float,float,float,float)(p.r*a,p.g*a,p.b*a,1.f);
        FN(0x406460,void,void*,int,int)(sprite,p.flip,1);
    }
    set_position(ox,oy,scale);
}
// The game's pickup prompt (Protocol 41), worked out by the guest as _check_for_weapon (0x45e830) does each tick for
// every player's survivor, from the weapon type the host now sends with a lying weapon:
// - a weapon lying 10 px or less across from the survivor's feet, 10 above to 15 below, gets the hand icon
//   (_thing_show_icon 0x45a8d0: sprite particles base + 0x33 turned 180, 16 px up, bobbing 2 + 2 sin(16 ticks));
// - while the survivor stands still, the weapon's name over it (_thing_report_ex 0x44f8c0: 20 px up, 15 ticks,
//   shown whole, renewed every tick). Once the survivor moves off, the name rises 16 (10/(10+t))^3 px as its 15
//   ticks run out (_game_update_float_text 0x446e50).
// Both take the player's cursor colour (_icon_buddy_colour 0x45a280 -> _cursor_colour 0x4319c0). The name is drawn
// by the game's own float text draw (0x44a520) on a local particle: shadow, outline and the name in 6x8.
// _game_draw_things (0x44b030) moves every thing by its int8 0x190 before drawing it (Death Road Together):
// - above 0 (a hurt survivor, resident or zombie): across by 2 sin(60 * 0x190 degrees), a shake every tick;
// - below 0: scale each axis by the native coefficients, or move along the heading when both are zero.
static void flash_shake(int flash,int8_t x=0,int8_t y=0){
    if(!flash)return;
    const float d=2.f*guestanim::native_sin(float(flash*60));
    if(flash>0)FN(0x409f10,void,double,double)(d,0.);
    else if(x||y){
        const double phase=(1.+d*.5)/64.;
        *(double*)0x4d10d8*=1.+x*phase;
        *(double*)0x4d10e0*=1.+y*phase;
    }else FN(0x409f60,void,double)(d);
}
// The game's float text draw (0x44a520) on a local particle: its shadow, outline and 6x8 font, centred over (x, y)
// in world px, the first `shown` letters of `text` (a typed line grows).
static void draw_float_text(char *text,unsigned shown,float x,float y,const float rgb[3],float ox,float oy,float scale){
    const unsigned length=unsigned(strlen(text));
    if(!length)return;
    alignas(4) uint8_t particle[0x100]{};
    *(float*)(particle+0x14)=x;*(float*)(particle+0x18)=y;
    *(float*)(particle+0x40)=*(float*)(particle+0x44)=*(float*)(particle+0x48)=1.f;
    *(int*)(particle+0x70)=int(length);*(int*)(particle+0x74)=int(std::min(shown,length));*(int*)(particle+0x68)=1;
    *(int*)(particle+0xbc)=1;*(int*)(particle+0xe0)=1;*(char**)(particle+0xdc)=text;
    set_position(ox+x*scale,oy+y*scale,scale);
    FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
    FN(0x44a520,void,void*)(particle);
}
static void draw_siege_label(float screen_width){
    const float scale=*(const float*)0x4d14ac;
    if(!(scale>0.f))return;
    const float white[3]={1.f,1.f,1.f};
    draw_float_text(siege_caption,sizeof(siege_caption)-1,screen_width/(2.f*scale),16.f,white,0.f,0.f,scale);
}
namespace pickup {
struct Survivor {uint8_t seat;float x,y;};
struct Weapon {uint16_t id,weapon;float x,y,z;};
struct Label {uint16_t id=0,weapon=0;uint8_t seat=0;uint32_t renewed=0;float x=0,y=0,z=0;};
static Survivor survivors[4];static unsigned survivor_count;
static Weapon weapons[64];static unsigned weapon_count;
static Label labels[8];
struct Still {float x=0,y=0;uint32_t since=0;bool known=false;};
static Still still[4];
static uint32_t label_epoch;
static uint8_t label_room=255;
static void reset(){
    label_epoch=0;label_room=255;
    for(auto &label:labels)label={};
    for(auto &state:still)state={};
}
static void begin(uint32_t ep,uint8_t room){
    if(ep!=label_epoch||room!=label_room){reset();label_epoch=ep;label_room=room;}
    survivor_count=weapon_count=0;
}
static void add_survivor(uint8_t seat,float x,float y){if(seat<4&&survivor_count<4)survivors[survivor_count++]={seat,x,y};}
static void add_weapon(const Actor &a,float x,float y,float z){
    if(a.kind==3&&(a.pose&LyingWeapon)&&a.weapon&&a.weapon<unsigned(weapon_limit)&&weapon_count<64)
        weapons[weapon_count++]={a.id,a.weapon,x,y,z};
}
static void colour(uint8_t seat,float rgb[4]){
    rgb[0]=rgb[1]=rgb[2]=rgb[3]=1.f;
    FN(0x4319c0,void,float*,int)(rgb,seat);
}
static void draw(float ox,float oy,float scale){
    const uint32_t now=*(const uint32_t*)0x530320;
    for(unsigned i=0;i<survivor_count;i++){
        const auto &s=survivors[i];auto &st=still[s.seat];
        // Standing still: the native reads the survivor's movement (0x16c, 0x170); the guest, its drawn feet.
        if(!st.known||std::fabs(st.x-s.x)>.05f||std::fabs(st.y-s.y)>.05f){st={s.x,s.y,now,true};}
        const Weapon *best=nullptr;float best_d=1e9f;
        for(unsigned k=0;k<weapon_count;k++){
            const auto &w=weapons[k];const float dx=w.x-s.x,dy=w.y-s.y;
            if(std::fabs(dx)>10.f||dy>15.f||dy< -10.f||w.z< -1.f)continue;
            if(dx*dx+dy*dy<best_d){best_d=dx*dx+dy*dy;best=&w;}
        }
        if(!best)continue;
        float rgb[4];colour(s.seat,rgb);
        auto *const atlas=*(uint8_t**)0x6e3dc4;const int id=*(const int*)0x86c88c+0x33;
        if(atlas&&id>0&&id<sprites()&&*(void**)(atlas+32*id+0x1c)){
            const float bob=2.f*guestanim::native_sin(float((now*16u)%360u))+2.f;
            set_position(ox+best->x*scale,oy+(best->y-16.f+best->z+bob)*scale,scale);
            FN(0x409c60,void,double)(180.);
            FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
            FN(0x406460,void,void*,int,int)(atlas+32*id,0,0);
        }
        if(now==st.since)continue; // moving this frame
        Label *slot=nullptr;
        for(auto &l:labels)if(l.id==best->id){slot=&l;break;}
        if(!slot)for(auto &l:labels)if(!slot||l.renewed<slot->renewed)slot=&l;
        *slot={best->id,best->weapon,s.seat,now,best->x,best->y,best->z};
    }
    for(auto &l:labels){
        if(!l.id)continue;
        const uint32_t age=now-l.renewed;
        if(age>=15||l.weapon>=unsigned(weapon_limit)){l={};continue;}
        const auto *info=FN(0x4be5e0,const char*,int)(l.weapon);
        if(!info)continue;
        const size_t length=strnlen(info,63);
        if(!length)continue;
        char text[64];memcpy(text,info,length);text[length]=0;
        float rgb[4];colour(l.seat,rgb);
        draw_float_text(text,unsigned(length),l.x,l.y+l.z-20.f-drfloat::rise(15-int(age)),rgb,ox,oy,scale);
    }
}
}
// Lines the host's game hangs over things (Protocol 42, float_text.h): one per thing, a new one replaces it, each
// drawn over the guest's replica of the thing where _game_update_float_text (0x446e50) puts it, for its ticks.
namespace floats {
struct Label {drfloat::Text t{};uint32_t start=0;bool live=false;};
// Reserve a separate bounded bank so a burst of ordinary speech,
// loot counts or skulls cannot evict every trader on just one guest.
static Label labels[32];
constexpr unsigned BankSize=16;
struct Where {uint32_t epoch=0,generation=0,stamp=0;uint8_t room=0;float x=0,y=0,feet=0;};
static Where where[drfloat::Capacity+1];
// Protocol 45: pain glyphs, each thrown from where its survivor is drawn on its first frame here.
struct Thrown {drfloat::Glyph g{};uint32_t start=0;bool live=false,placed=false;float x=0,y=0;};
static Thrown thrown[16];
static uint32_t now_tick(){return *(const uint32_t*)0x530320;}
static void receive_glyph(const drfloat::Glyph &g){
    Thrown *slot=nullptr;
    for(auto &t:thrown)if(!t.live){slot=&t;break;}
    if(!slot){slot=&thrown[0];for(auto &t:thrown)if(t.start<slot->start)slot=&t;}
    *slot={g,now_tick(),true,false,0.f,0.f};
}
static void receive(const drfloat::Text &t){
    Label *slot=nullptr;
    for(auto &l:labels)if(l.live&&l.t.id==t.id){slot=&l;break;}
    if(drfloat::blank_label(t)){
        if(slot&&slot->t.epoch==t.epoch&&slot->t.room==t.room&&slot->t.generation==t.generation)slot->live=false;
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled()&&getenv("DRTC_TEST_NPC_LOG"))
            animlog::event(animlog::open(save_dir),monotonic_us(),"trader-receive",t.id,t.generation,0);
#endif
        return;
    }
    if(slot)slot->live=false;
    auto *bank=labels+(drfloat::trader_label(t.text,t.length)?BankSize:0);
    const auto now=now_tick();
    slot=bank;
    for(unsigned i=0;i<BankSize;++i){
        auto &l=bank[i];
        if(!l.live||l.t.epoch!=t.epoch||l.t.room!=t.room||now-l.start>=l.t.duration){slot=&l;break;}
        if(now-l.start>now-slot->start)slot=&l;
    }
    *slot={t,now,true};
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&getenv("DRTC_TEST_NPC_LOG")&&drfloat::trader_label(t.text,t.length))
        animlog::event(animlog::open(save_dir),monotonic_us(),"trader-receive",t.id,t.generation,
            uint8_t(t.text[t.length-1]));
    if(drfloat::death_label(t.text,t.length)&&animlog::enabled())
        animlog::event(animlog::open(save_dir),monotonic_us(),"skull-received",t.id,t.generation,t.duration);
#endif
}
// The sprite origin and ground position for each actor on this frame.
static void place(uint32_t epoch,const Actor &a,float x,float y,float feet){
    if(a.id&&a.id<=drfloat::Capacity)where[a.id]={epoch,a.generation,now_tick(),a.room,x,y,feet};
}
static void draw(uint32_t epoch,uint8_t room,float ox,float oy,float scale){
    const uint32_t now=now_tick();
    for(auto &l:labels){
        if(!l.live)continue;
        const uint32_t age=now-l.start;
        if(age>=l.t.duration||l.t.epoch!=epoch){l.live=false;continue;}
        const auto &w=where[l.t.id];
        if(l.t.room!=room||w.epoch!=epoch||w.generation!=l.t.generation||w.room!=room||now-w.stamp>1)continue;
        const float rgb[3]={l.t.rgb[0]/255.f,l.t.rgb[1]/255.f,l.t.rgb[2]/255.f};
        char text[drfloat::MaxText+1];memcpy(text,l.t.text,l.t.length);text[l.t.length]=0;
        draw_float_text(text,drfloat::shown(l.t,age),w.x,w.y-float(l.t.lift)-drfloat::rise(int(l.t.duration-age)),rgb,ox,oy,scale);
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled()&&getenv("DRTC_TEST_NPC_LOG")&&drfloat::trader_label(l.t.text,l.t.length))
            animlog::event(animlog::open(save_dir),monotonic_us(),"trader-draw",l.t.id,l.t.generation,
                uint8_t(l.t.text[l.t.length-1]));
        if(drfloat::death_label(l.t.text,l.t.length)&&animlog::enabled())
            animlog::event(animlog::open(save_dir),monotonic_us(),"skull-drawn",l.t.id,l.t.generation,age);
#endif
    }
    for(auto &t:thrown){
        if(!t.live)continue;
        static const bool hold=getenv("DRTC_TEST_GLYPH_HOLD")!=nullptr; // tests only: each glyph stays 5 s at its end
        const uint32_t age=hold?drfloat::GlyphTicks-1:now-t.start;
        if((hold?now-t.start>=300u:age>=drfloat::GlyphTicks)||t.g.epoch!=epoch){t.live=false;continue;}
        if(t.g.room!=room)continue;
        if(!t.placed){
            const auto &w=where[t.g.id];
            const bool drawn=w.epoch==epoch&&w.generation==t.g.generation&&w.room==room&&now-w.stamp<=1;
            t.x=drawn?w.x:t.g.x;t.y=drawn?w.feet-drfloat::GlyphLift:t.g.y;t.placed=true;
            if(static const bool gl=getenv("DRTC_TEST_GLYPH_LOG")!=nullptr;gl){ // tests only
                char l[112];snprintf(l,sizeof(l),"test: glyph %02x id %u at %.1f,%.1f (host %.1f,%.1f) drawn %d",
                    t.g.glyph,t.g.id,t.x,t.y,t.g.x,t.g.y,int(drawn));log_line(l);}
        }
        static const float red[3]={1.f,.25f,.25f};
        char text[2]={char(t.g.glyph),0};
        draw_float_text(text,1,t.x+float(t.g.push)/254.f*float(age),t.y-drfloat::GlyphRise*float(age),red,ox,oy,scale);
    }
}
// Place smoke after advancing to this room so a room change can't discard a newly received burst.
static void place_smoke_sources(uint32_t epoch,uint8_t room){
    const uint32_t now=now_tick();
    for(unsigned i=0;i<smoke_queued;i++){
        const auto &s=smoke_queue[i];
        if(s.epoch!=epoch||s.room!=room)continue;
        const auto &w=where[s.id];
        const bool drawn=w.epoch==epoch&&w.generation==s.generation&&w.room==room&&now-w.stamp<=1;
        place_smoke(s,drawn,w.x,w.y);
    }
    smoke_queued=0;
}
}
// Tests only (DRTC_TEST_ANIM_LOG, anim_log.h): the draw model as the guest hands it to the game's draw function.
// The survivor draw reads the game's update counter 0x7cba40 for the idle breathing (_human_breath 0x45c600: a sine of
// ticks * (1 + character +0x13c) * 5, twice as fast when tired, plus 123 * the thing's own word +0x7c) and the skin
// colour (_human_skin_colour 0x45c898). A guest never runs the update, so the counter stands still and every
// survivor's breathing froze: the guest draws them on its own 60 Hz clock instead, and puts the counter back.
static void draw_human_model(uint8_t *model,int id,unsigned generation,unsigned room){
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_LOOK_LOG")){
        const auto index=*(int*)(model+0x148);
        if(index>=1&&index<=255)trace_look('G',id,generation,room,FN(0x428ae0,uint8_t*,int)(index));
    }
#else
    (void)generation;(void)room;
#endif
    auto &ticks=*(uint32_t*)0x7cba40;const uint32_t saved=ticks;
    ticks=guest_tick();
    if(animlog::enabled()) // tests only: the breathing this draw uses, and the counter it would have read
        animlog::event(animlog::open(save_dir),monotonic_us(),"breath",id,int(FN(0x45c600,float,void*)(model)*1000.f),int(saved));
    FN(0x461a10,void,void*,int)(model,0);ticks=saved;
}
// +0x7c is a random word the host gives each thing; it only staggers the breathing. It isn't sent, so the guest
// makes a fixed one per body: survivors don't all breathe in step.
static uint16_t breath_phase(const Actor &a){return uint16_t((a.id*0x9e37u)^(a.generation*0x85ebu)^0x5bd1u);}
static void guest_anim_row(const Actor &a,DrawPosition xy,const uint8_t *model,bool own,bool preview,uint32_t scene_epoch,int draw_order=0){
    if(!animlog::enabled())return;
#ifdef DRTC_ROAD_BENCH
    test_guest_pet=!preview&&a.upper?TestPetDraw{scene_epoch,a.generation,a.room,a.id}:TestPetDraw{};
#endif
    animlog::row(animlog::open(save_dir),'G',monotonic_us(),guest_tick(),a.id,a.kind,a.kind==1?int(a.seat):-1,
                 preview?3:own?0:a.kind==1?1:2,xy.x,xy.y,model,scene_epoch,a.room,a.generation,
                 a.kind==1||a.kind==4?a.upper:0,(a.kind==1||a.kind==4)&&!a.upper?a.weapon:0,
                 (a.kind==1||a.kind==4)&&!a.upper?log_weapon_sprite(a.weapon,model):0,0,int(a.draw_layer),draw_order);
}
static drroad::WeatherClock location_weather_clock;
// Location rain is cosmetic. Draw locally with the native streak and splash
// sprites because a replica has tile snapshots instead of the native particle map.
static void draw_location_rain(const Scene &scene,const drlight::RoomTint *tint,float ox,float oy,float scale,float w,float h){
    struct Drop {float x,y,vx,angle;unsigned life;bool splash;};
    static Drop drops[2048];
    static unsigned count;
    static uint32_t last_tick;
    auto &clock=location_weather_clock;
    const bool fresh=!clock.received||scene.header.epoch!=clock.epoch;
    const uint32_t tick=clock.advance(scene.header.epoch,scene.header.tick,monotonic_ms());
    if(scene.header.room!=0||fresh||!tint){count=0;last_tick=tick;}
    if(!tint||scene.header.room!=0)return;
    const float weather=scene.header.precipitation*.001f;
    const int base=*(const int*)0x86c88c;
    if(!(scale>0.f)||!std::isfinite(scale)||base<=0||base>=sprites()-78||!*(void**)0x86ca3c)return;
    if(tick-last_tick>15){count=0;last_tick=tick-1;}
    if(!weather&&!count){last_tick=tick;return;}
    const float left=-ox/scale,top=-oy/scale,view_w=w/scale,view_h=h/scale;
    // Warm up precipitation after outdoor entry. A cold camera should
    // already contain falling drops, independent of the update cadence.
    const bool seed_rain=weather>0.f&&!count&&last_tick==tick;
    const unsigned steps=seed_rain?12:std::min<uint32_t>(tick-last_tick,4);
    last_tick=tick;
    for(unsigned frame=0;frame<steps;++frame){
        drblood::Mrand rng{drroad::WeatherClock::seed(scene.header.epoch,tick-steps+1+frame)};
        for(unsigned i=0;i<count;){
            auto &drop=drops[i];
            if(!drop.splash){drop.x+=drop.vx;drop.y+=10.f;}
            if(!--drop.life){
                if(drop.splash||move_solid(scene,drop.x,drop.y)){drop=drops[--count];continue;}
                drop.splash=true;drop.life=5;
            }
            ++i;
        }
        unsigned spawn=0;
        const float rate=15.f*weather;
        if(rate>=1.f)spawn=unsigned(std::ceil(std::min(rate,15.f)));
        else if(weather&&rng.rnd(1,int((2.f-weather)*5.f))==1)spawn=1;
        for(unsigned i=0;i<spawn&&count<std::size(drops);++i){
            const float vx=rng.frnd(.15f,.55f);
            drops[count++]={left+rng.frnd(-16.f,view_w+16.f),top-rng.frnd(16.f,48.f),vx,
                FN(0x41d4e0,float,float,float)(vx,10.f),unsigned(rng.rnd(1,std::max(1,int((view_h+96.f)/10.f)))),false};
        }
    }
    // The replica submits straight-alpha streaks without the native
    // particle fade. At full rain the old contrast was twice the host's.
    const float opacity=.5f*std::clamp(.5f+.5f*weather,.5f,.75f);
    unsigned drawn=0;
    for(unsigned i=0;i<count;++i){
        const auto &drop=drops[i];const float x=ox+drop.x*scale,y=oy+drop.y*scale;
        if(x<-16.f||x>w+16.f||y<-32.f||y>h+32.f)continue;
        set_position(x,y,scale*(drop.splash?.5f:1.f));
        if(!drop.splash)FN(0x409c60,void,double)(drop.angle);
        float rgb[3];
        drlight::ambient_rgb(*tint,drop.x-left-view_w*.5f,drop.y-top-view_h*.5f,false,rgb);
        FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],drop.splash?opacity*.7f:opacity);
        draw_sprite(base+(drop.splash?78:8),0);
        ++drawn;
    }
    if(static const bool report=getenv("DRTC_TEST_WEATHER_LOG")!=nullptr;report&&weather){
        static uint32_t reported;
        if(tick-reported>=60){reported=tick;char line[88];snprintf(line,sizeof(line),"test: location rain %d, drew %u",scene.header.precipitation,drawn);log_line(line);}
    }
}
static void render(){
    expire_speculation(monotonic_us());
    // A native mission updates global_scale through main_update_with_buttons.
    // The guest owns a separate state and must service live window resizes too.
    FN(0x472330,int,void)();
    // A replica owns its entire viewport, including the space outside the room.
    // The previous native state may have left dialogue buttons in either buffer.
    glPushAttrib(GL_COLOR_BUFFER_BIT|GL_SCISSOR_BIT);
    glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glPopAttrib();
    const bool waiting=replica_control() && room_wait.covered(replica.shown.header,monotonic_ms());
    const bool nearby=waiting && replica.preview_ready() && replica.staging.header.epoch==room_wait.epoch &&
                       replica.staging.header.room==room_wait.destination;
    // A proven terrain-cache window covers the whole screen, so it wins over the near rows and the patch.
    const bool cache_room=waiting && !hold_since && !peers[0].repairing_scene && cache_ticket && cache_scene.header.number &&
                          cache_scene.header.epoch==room_wait.epoch && cache_scene.header.room==room_wait.destination;
    const bool cached=waiting && !nearby && !cache_room && !hold_since && !peers[0].repairing_scene && draw_ticket && peers[0].patch_slot.fresh(monotonic_ms()) &&
                      patch_scene.header.epoch==room_wait.epoch && patch_scene.header.room==room_wait.destination;
    const bool retiring=speculative.lease.active()&&replica_view_active()&&
        !hold_since&&!peers[0].repairing_scene&&!panel::freeze()&&
        speculative.lease.spectator_gap(replica.shown.header.epoch,speculative.drawn,own_body_dead(),monotonic_us());
    const bool predicted_room=speculative.lease.active() && (replica_control()||retiring) && prepare_speculative_window();
    const bool destination_actors=predicted_room && !retiring && replica.preview_ready() &&
                                  replica.staging.header.epoch==speculative.lease.epoch &&
                                  replica.staging.header.room==speculative.lease.destination &&
                                  replica.staging.header.number>speculative.lease.source_frame &&
                                  after_chained_crossing(replica.staging.header);
    const bool preview=predicted_room || nearby || cached || cache_room;
    const bool near_rows=!predicted_room && nearby && !cache_room;
    const auto &s=predicted_room?speculative.scene:
        cache_room?cache_scene:nearby?replica.staging:cached?patch_scene:replica.shown;
    if(static const bool dl=getenv("DRTC_TEST_DOOR_LOG")!=nullptr;dl){ // tests only: when the guest's view changes room
        static int last_room=-1;
        // An empty replica during ballot recovery has no room. Do not
        // report a move outdoors before the next authoritative scene.
        if(s.header.number&&s.header.room!=last_room){char l[96];snprintf(l,sizeof(l),"test: guest view room %d -> %d at %llu (%s)",last_room,
            s.header.room,(unsigned long long)GetTickCount64(),predicted_room?"guest first":cache_room?"cached":nearby?"preloaded":cached?"patch":"host scene");
            log_line(l);last_room=s.header.room;}
    }
    const bool full_room_preview=predicted_room||cache_room;
    const auto *actors=near_rows?replica.upserted_actors:s.actors;
    const unsigned actor_count=near_rows?replica.staging.header.near_count:s.header.count;
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&getenv("DRTC_TEST_BURST_MS"))
        animlog::event(animlog::open(save_dir),monotonic_us(),"room-source",s.header.number,s.header.room,
            (waiting?1:0)|(predicted_room?2:0)|(cache_room?4:0)|(nearby?8:0)|(cached?16:0));
#endif
    if(!s.header.number){
        return;
    }
    const Actor *hero=full_room_preview?&s.actors[0]:nullptr;
    if(!hero)for(unsigned i=0;i<actor_count;i++)if(actors[i].kind==1&&actors[i].seat==s.header.seat)hero=&actors[i];
    if(!hero){
        return;
    }
    const Actor raw_camera=preview?*hero:display_actor(*hero);
    const uint64_t now_us=monotonic_us(),now_ms=now_us/1000ull;
#ifdef DRTC_ROAD_BENCH
    // The native game-over screen redraws a held mission in the background.
    // The preceding death fade still has live motion and is graded normally.
    if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM"))
        animlog::event(animlog::open(save_dir),now_us,"guest-view-state",s.header.epoch,s.header.room,
            !hosting&&run_ending==4&&state()==0x4d13f0?2:death_fade_at?1:0);
#endif
    // The guest's own survivor is drawn where its local prediction is (rebased on each PlayerMotion).
    const bool predict_own=!preview && !in_vehicle(raw_camera) && own_predicting();
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&!retiring&&(predict_own||predicted_room))
        animlog::event(animlog::open(save_dir),now_us,"input-render",s.header.epoch,uint32_t(peers[0].session.utx),s.header.room);
#endif
    auto *prediction=predicted_room?&speculative.prediction:predict_own?&own_prediction:nullptr;
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&predict_own&&!retiring){
        auto *log=animlog::open(save_dir);
        if(scene_received_us&&now_us>=scene_received_us&&now_us-scene_received_us<3000000)
            animlog::event(log,now_us,"presentation-age",int(now_us-scene_received_us),s.header.room,0);
        const auto &pred=own_prediction;
        const float speed=pred.fade(now_us)>0.f?std::hypot(pred.err_x,pred.err_y)*1000.f/pred.blend_ms:0.f;
        // Encode +1 so captures from before this field stay unmeasured.
        const float remaining=std::hypot(pred.blend_x(now_us),pred.blend_y(now_us));
        animlog::event(log,now_us,"view-correction",int(std::lround(speed*100)),s.header.room,
                       1+int(std::lround(remaining*100)));
    }
#endif
#ifdef DRTC_ROAD_BENCH
    DrawPosition before_clip{-1,-1},legacy_clip{};
    const bool trace_clip=prediction&&predict_own&&!retiring&&animlog::enabled()&&getenv("DRTC_FAKE_STEAM");
    DrawPosition center=prediction?prediction->draw_position(raw_camera,now_us,&s,
        trace_clip?&before_clip:nullptr,trace_clip?&legacy_clip:nullptr):
        DrawPosition{raw_camera.x*.25f,raw_camera.y*.25f};
    if(trace_clip&&before_clip.x>=0.f){
        auto emit=[&](const char *tag,DrawPosition xy){
            animlog::event(animlog::open(save_dir),now_us,tag,int(std::lround(xy.x*100)),int(std::lround(xy.y*100)),s.header.room);
        };
        emit("prop-input",before_clip);emit("prop-nearest",legacy_clip);emit("prop-output",center);
    }
#else
    DrawPosition center=prediction?prediction->draw_position(raw_camera,now_us,&s):
        DrawPosition{raw_camera.x*.25f,raw_camera.y*.25f};
#endif
    if(hold_since&&hold_view.since){
        if(preview||retiring||own_body_dead())hold_view={};
        else center=hold_view.settle(s,raw_camera,center,now_us);
    }
    if(prediction&&prediction->active()&&prediction->id==raw_camera.id&&
       prediction->generation==raw_camera.generation&&prediction->room==raw_camera.room){
        prediction->last_draw=center;prediction->last_draw_us=now_us;
    }
    Actor camera=raw_camera;camera.x=int16_t(center.x*4.f);camera.y=int16_t(center.y*4.f);
    if(predict_own || preview)own_prediction.remember_entry_draw(s.header.epoch,camera,now_us);
    const bool interp_active=!preview && remote_interp_enabled&&!hold_since&&!peers[0].repairing_scene&&!panel::freeze()&&!vote_showing();
    if(interp_active){
#ifdef DRTC_ROAD_BENCH
        // Inspect the motion history before a scene changes prop attachment.
        if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CARRY_WALK")&&
           remote_interpolation.last_frame!=s.header.number){
            for(int i=0;i<s.header.count;i++){
                const auto &a=s.actors[i];
                if(a.kind!=3||!a.id||a.id>Capacity)continue;
                const auto &e=remote_interpolation.entries[a.id];
                if(!e.carrier||a.carrier||e.generation!=a.generation||e.room!=a.room)continue;
                if(auto *log=animlog::open(save_dir)){
                    fprintf(log,"U,G,%llu,%u,%u,%u,%u,%u,%u,%d,%d,%d,%u,%d,%u,%u,%llu",
                        (unsigned long long)now_us,s.header.epoch,unsigned(a.room),unsigned(a.id),a.generation,
                        s.header.tick,s.header.number,a.x,a.y,a.z,visible_motion.tick,
                        int(bool(visible_motion.own.flags&OwnCarrying)),e.motion_frame,
                        remote_interpolation.current_delay_ms(now_ms),(unsigned long long)now_ms);
                    for(unsigned k=0;k<e.count;k++){
                        const auto &p=e.poses[k];
                        fprintf(log,",%u,%llu,%d,%d,%d",p.tick,(unsigned long long)p.at,p.x,p.y,p.z);
                    }
                    fputc('\n',log);
                    animlog::event(log,now_us,"prop-release-clock",int(a.id),
                        int(carrier_history.released),int(carrier_history.released_tick));
                }
            }
        }
#endif
        remote_interpolation.commit(s,now_ms,&carrier_history);
        remote_interpolation.begin_render(now_ms);
        if(session_metrics::enabled())session_metrics::sample(now_us,"playout",
            unsigned(remote_interpolation.target_delay_ms(now_ms)),unsigned(remote_interpolation.current_delay_ms(now_ms)),s.header.room);
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,"playout",
            int(remote_interpolation.target_delay_ms(now_ms)),int(remote_interpolation.current_delay_ms(now_ms)),s.header.room);
#endif
    }
    else if(preview&&!hold_since&&!peers[0].repairing_scene&&!s.header.spectator)
        remote_interpolation.preview_reset(s.header.epoch,now_ms);
    else remote_interpolation.reset();
    hero=&camera;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    const float scale=replica_scale(w,h);
    replica_pan(s.header,center,w,h,scale);
    guest_camera_rumble.advance(*(const uint32_t*)0x530320);
    if(predict_own&&prediction&&prediction->active()&&!s.header.spectator){
        const auto &p=*prediction;
        const uint64_t before=std::max(camera_offset.last*1000,p.err_at_us);
        camera_offset.update(s.header.epoch,s.header.room,raw_camera.id,raw_camera.generation,now_ms,
            p.blend_x(before)-p.blend_x(now_us),p.blend_y(before)-p.blend_y(now_us));
    }else camera_offset={};
    DrawPosition view{center.x+pan_x+camera_offset.x,center.y+pan_y+camera_offset.y};
    const auto arrival=s.header.arrival_camera;
    const bool riding=in_vehicle(camera),shared=use_vehicle_camera(arrival,preview,riding);
    if(shared){
        view={arrival.x*.25f,arrival.y*.25f};
        if(interp_active)remote_interpolation.sample_arrival_camera(now_ms,view.x,view.y);
    }
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&!preview&&!waiting&&(riding||vehicle_view.mode!=VehicleView::Walking||vehicle_view.changed))
        animlog::event(animlog::open(save_dir),now_us,"vehicle-target",int(std::lround(view.x*100)),
            int(std::lround(view.y*100)),shared?2:riding?1:0);
#endif
    if(preview||waiting)vehicle_view={};
    else vehicle_view.update(s.header.epoch,s.header.room,raw_camera.id,raw_camera.generation,now_us,
        shared?VehicleView::Shared:riding?VehicleView::Riding:VehicleView::Walking,view.x,view.y);
    static drjournal::WatchCamera follow;
    if(!s.header.spectator||waiting||preview||shared||riding||hold_since||peers[0].repairing_scene)follow={};
    else{
        const auto target=view;
        follow.update(s.header.epoch,s.header.room,s.header.seat,now_ms,view.x,view.y);
        // The outgoing player may be outside the newly replicated tiles.
        view.x=target.x+replica_bound_pan(view.x-target.x,target.x,w*.5f/scale,s.header.left,Columns,s.header.room_columns);
        view.y=target.y+replica_bound_pan(view.y-target.y,target.y,h*.5f/scale,s.header.top,Rows,s.header.room_rows);
        follow.x=view.x;follow.y=view.y;
    }
    if(!shared){view.x+=guest_camera_rumble.x;view.y+=guest_camera_rumble.y;}
    const float ox=w*.5f-view.x*scale,oy=h*.5f-view.y*scale;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
    const float light_cx=(w*.5f-ox)/scale,light_cy=(h*.5f-oy)/scale;
    if(animlog::enabled()&&scale>0.f)animlog::camera(animlog::open(save_dir),'G',now_us,s.header.epoch,s.header.room,light_cx,light_cy,w/scale,h/scale,scale,preview?1:0);
    const TileProjection tile_projection(w,h,light_cx,light_cy,scale);
    // Submit exactly the tiles _map_draw visits (5 columns and about 2 rows beyond the screen), so tile art at the
    // edge and the draw-RNG use of off-screen glints match the native.
    const auto &grid=tile_projection.origin;
    const int x0=std::clamp(grid.column-s.header.left,0,Columns);
    const int x1=std::clamp(grid.column+grid.columns-s.header.left,0,Columns);
    const int y0=std::clamp(grid.row-s.header.top,0,Rows);
    const int y1=std::clamp(grid.row+grid.rows-s.header.top,0,Rows);
    unsigned tiles=0,zombies=0;
    const bool cover=waiting && !preview;
    static TileRow remaining_preview_rows[Rows];
    const bool fill_preview=near_rows && terrain_cache.epoch==s.header.epoch &&
        terrain_cache.window(s.header.room,s.header.room_columns,s.header.room_rows,s.header.left,s.header.top,remaining_preview_rows);
    const auto* lightroom=terrain_cache.epoch==s.header.epoch && s.header.room<TerrainRooms?
        &terrain_cache.rooms[s.header.room]:nullptr;
    const auto* tint=lightroom && lightroom->tint.epoch==s.header.epoch && lightroom->tint.room==s.header.room?
        &lightroom->tint:nullptr;
    const auto *lit_surface=lightroom;
    if(!tint&&!preview&&!cover){
        if(const auto* early=arrival_light.match(s.header,GetTickCount64())){
            lit_surface=early;tint=&early->tint;
        }
    }
    const bool retained=!preview&&!cover&&recovery_lighting.use(s.header,tint!=nullptr,GetTickCount64());
    if(retained)tint=&recovery_lighting.room.tint;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_BURST_MS")&&animlog::enabled())if(auto f=animlog::open(save_dir))
        fprintf(f,"QAlight,G,%llu,%u,%u,%u,%u,%u,%.3f,%u,%.4f,%.4f,%.4f,%.4f,%u,%u,%u,%u\n",
            (unsigned long long)now_us,s.header.room,replica.shown.header.room,preview?1u:0u,
            tint?tint->size:0,tint?1u:0u,tint?tint->gloom:0.f,lightroom&&lightroom->lights.ready?1u:0u,
            tint?tint->tile_near[0]:0.f,tint?tint->tile_far[0]:0.f,tint?tint->actor_near[0]:0.f,tint?tint->actor_far[0]:0.f,
            live_grid.shown.head.room,live_emitters.room,live_emitters.count,s.header.tick);
#endif
    uint32_t tile_draw_rng=*(const uint32_t*)0x567f60;
    for(int c=0;c<3;++c)render_water[c]=tint?tint->water[c]:1.f;
    tile_lights.width=tile_lights.height=0;
    if(!cover&&tint)prepare_tile_lighting(s.header,retained?recovery_lighting.room:*lit_surface,
                                         retained,light_cx,light_cy,x0,y0,x1,y1);
    else sign_light_count=0;
    // Blood belongs to the shown room: a preview of another room hides it.
    const bool blood=!cover && !preview;
    // Cached terrain carries no interaction authority. Only use a checked
    // destination prefix after its own survivor and nearby actors arrive.
    const auto &dest=replica.staging.header;
    const bool ready_preview=preview&&!retiring&&!cover&&!hold_since&&!peers[0].repairing_scene&&
        (predicted_room?destination_actors:nearby)&&dest.epoch==s.header.epoch&&dest.room==s.header.room&&
        !dest.spectator&&dest.seat==local_slot()&&hero->seat==dest.seat;
    const auto &hints=ready_preview?dest:s.header;
    if(blood)blood_advance(s.header,lightroom);
    const uint64_t fx_delay_ms=(interp_active&&!preview)?drfx::playback_delay(remote_interpolation.current_delay_ms(now_ms),peers[0].heartbeat_rtt_ms):0ull;
    uint64_t fx_target_ms=now_ms>fx_delay_ms?now_ms-fx_delay_ms:0ull;
    const bool prefix_fx=ready_preview&&fx::prefix_frame==dest.number&&
        fx::prefix.room==dest.room&&fx::prefix.epoch==dest.epoch;
    if(blood||prefix_fx){
        const auto rtt=peers[0].heartbeat_rtt_ms;
        const auto *frame=(prefix_fx?fx::prefix:fx::buffer).for_draw(s.header.epoch,s.header.room,fx_target_ms,now_ms,rtt);
        if(!prefix_fx&&interp_active&&fx::emitters.started&&fx::emitters.epoch==s.header.epoch&&
           fx::emitters.room==s.header.room)
            frame=fx::buffer.burst_start(frame,fx::emitters.seq,now_ms);
#ifdef DRTC_ROAD_BENCH
        if(frame&&animlog::enabled())if(auto *log=animlog::open(save_dir))
            fprintf(log,"X,P,%llu,%u,%u,%u,%u,%u,%u,%u,%u\n",(unsigned long long)monotonic_us(),
                    frame->epoch,frame->room,frame->seq,frame->tick,frame->part_mask,frame->parts,frame->count,unsigned(fx_delay_ms));
        if(frame&&fx_target_ms+fx_delay_ms>now_ms&&animlog::enabled())
            animlog::event(animlog::open(save_dir),monotonic_us(),"fx-refill",frame->seq,frame->count,rtt);
#endif
        const auto &queue=prefix_fx?fx::prefix:fx::buffer;
        const bool same=fx::emitters.started&&fx::emitters.epoch==s.header.epoch&&
                        fx::emitters.room==s.header.room;
        const bool eligible=frame&&!hold_since&&!peers[0].repairing_scene;
        const auto *skipped=!eligible?nullptr:same?queue.skipped_before(*frame,fx::emitters.seq,now_ms):
            queue.first_burst(*frame,now_ms);
        const auto *older=!skipped?nullptr:same?queue.skipped_pair(*frame,*skipped,fx::emitters.seq,now_ms):
            queue.first_burst(*frame,now_ms,true);
        if(!skipped&&eligible&&same&&!prefix_fx&&interp_active)
            skipped=queue.partial_events(*frame,fx::emitters.seq,now_ms);
        const auto previous_fx_seq=fx::emitters.seq;
        const auto previous_fx_mask=fx::emitters.mask;
        fx::emitters.advance(s.header.epoch,s.header.room,frame,fx_target_ms,now_ms,rtt);
        if(skipped)for(const auto *miss:{skipped,older}){
            if(!miss)break;
            [[maybe_unused]] const auto added=fx::emitters.rescue(*miss,fx_target_ms);
#ifdef DRTC_ROAD_BENCH
            if(added&&animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "fx-rescue",miss->seq,added,frame->seq);
#endif
        }
        if(eligible&&same&&!prefix_fx){
            [[maybe_unused]] const auto motion_count=fx::emitters.recover_motion(queue,*frame,previous_fx_seq,
                previous_fx_mask,fx_target_ms,now_ms);
#ifdef DRTC_ROAD_BENCH
            if(motion_count&&animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "fx-motion-recovery",frame->seq,motion_count,previous_fx_seq);
#endif
        }
        if(interp_active&&fx_target_ms<now_ms){
            const auto *fresh=fx::buffer.sample(s.header.epoch,s.header.room,now_ms,now_ms);
            if(fresh&&fresh!=frame&&remote_interpolation.stream_live(now_ms)&&
               (remote_interpolation.effect_ready(fresh->epoch,fresh->room,fresh->tick,now_ms)||
                (!fresh->count&&now_ms-fresh->at_ms<=2))){
                // Only a committed scene or a newer in-room motion update
                // can vouch for the effect tick. Never advance a remote pose.
                auto shown=s.header.tick;
                if(visible_motion.epoch==s.header.epoch&&visible_motion.room==s.header.room&&
                   visible_motion.tick-shown<=6)shown=visible_motion.tick;
                [[maybe_unused]] const auto early=fx::emitters.present_pending(fx::buffer,s.header.epoch,
                    s.header.room,shown,fx_target_ms,now_ms);
#ifdef DRTC_ROAD_BENCH
                if(early&&animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                    "fx-early",fresh->seq,early,shown-fresh->tick);
#endif
            }
        }
    }
    fx::play_at=fx_target_ms;
    static DrawPosition mark_positions[Capacity];unsigned mark_count=0;
    const bool fx_view=(blood||prefix_fx)&&fx::emitters.count;
    fire_source_count=0;
    DrawPosition car_hint_position{};const Actor *hint_car=nullptr;
    for(int layer:{0,1,-1,2,-2,-3,3,4}){
        if(fx_view&&layer>=1&&layer<=3)fx::draw_layer(drfx::map_pass_to_particle_layer(unsigned(layer)),ox,oy,scale,unsigned(layer));
        if(layer==2 && blood)draw_blood(2,ox,oy,scale);
        if(layer==1 && blood)draw_blood(3,ox,oy,scale); // landed splats: native particle layer 3 after map layer 0
        if(layer<0 && (!lightroom||!lightroom->has_debris) && changed_tile_art.empty())continue;
        const bool prefix_only=near_rows&&!fill_preview;
        const int begin=prefix_only?std::max(y0,int(s.header.near_start)):y0;
        const int end=prefix_only?std::min(y1,int(s.header.near_start+NearRows)):cached&&!predicted_room?std::min(y1,PatchSide):y1;
        for(int y=begin;y<end;y++)for(int x=x0;x<(cached&&!predicted_room?std::min(x1,PatchSide):x1);x++){
            const int tx=x+s.header.left,ty=y+s.header.top;
            const auto* cell=lightroom?lightroom->cell(tx,ty):nullptr;
            const drtile::Art* effective=cell?&cell->art:nullptr;
            if(art_epoch==s.header.epoch && !changed_tile_art.empty() && tx>=0 && ty>=0){
                auto it=changed_tile_art.find(art_key(s.header.room,tx,ty));
                if(it!=changed_tile_art.end())effective=&it->second;
            }
            if(layer<0){
                if(effective)draw_tile_debris(effective->debris[-layer-1],tile_projection,tx,ty);
                continue;
            }
            const bool host_row=!fill_preview||(y>=s.header.near_start&&y<s.header.near_start+int(NearRows));
            auto id=(host_row?s.tiles[y]:remaining_preview_rows[y]).sprite[x][layer];
            if(destination_actors && speculative.proof_mismatch){
                const auto &staged=replica.staging;
                const int ty=s.header.top+y-staged.header.top,tx=s.header.left+x-staged.header.left;
                if(ty>=staged.header.near_start && ty<staged.header.near_start+NearRows && tx>=0 && tx<Columns){
                    const auto host_id=staged.tiles[ty].sprite[tx][layer];
                    if(host_id!=UnknownTileSprite)id=host_id;
                }
            }
            if(id){
                tile_projection.place(tx,ty);
                const auto* colours=tile_lights.get(tx,ty);
                if(layer==4 && tint && !colours){
                    float rgb[3];drlight::ambient_rgb(*tint,(x+s.header.left)*16+8-light_cx,(y+s.header.top)*16+8-light_cy,false,rgb);
                    FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
                }
                static constexpr drtile::Art plain{};
                const auto* sign=layer==4 && lightroom && !lightroom->signs.empty() ? drtile::sign_at(lightroom->signs,tx,ty) : nullptr;
                if(sign){
                    const auto& art=effective?*effective:plain;
                    draw_shop_sign(*sign,uint8_t(~(art.layers[4].transform>>4)&15));++tiles;
                    continue;
                }
                draw_tile_art(id,layer,effective?*effective:plain,tx,ty,tint && tint->size,colours,tile_draw_rng);++tiles;
                if(layer==1 && effective && (effective->features&drtile::WetOverlay))draw_wet_overlay(tx,ty,colours,*effective);
            }else if(layer==1 && effective && (effective->features&drtile::WetOverlay)){
                // A wet tile without a layer-1 sprite still gets the tint and the ripple.
                tile_projection.place(tx,ty);
                tint_wet_turtle();
                draw_wet_overlay(tx,ty,tile_lights.get(tx,ty),*effective);
            }
        }
        if(layer!=3)continue;
        // Flush terrain without consuming the once-per-frame film grain and fade.
        // The final batch draws them over props, actors and the upper wall layer too.
        FN(0x47c550,void,int)(0);
        struct DrawItem {const Actor *raw;Actor a;DrawPosition xy;float z;RenderPose remote;bool live;};
        static DrawItem items[Capacity+1];unsigned item_count=0;
        // Animation clocks read the committed scene: note when each scene first reaches the renderer.
        if(!preview&&(s.header.number!=anim_scene_frame||s.header.epoch!=anim_scene_epoch)){
            anim_scene_frame=s.header.number;anim_scene_epoch=s.header.epoch;anim_scene_at=now_ms;
        }
        // The drawn time of interpolated non-player actors: their body plays this far behind arrival.
        const double drawn_ms=interp_active&&!preview?double(now_ms)-double(remote_interpolation.current_delay_ms(now_ms)):double(now_ms);
        static const Actor *arrival_actors[Capacity+1];
        if(full_room_preview){
            // A committed scene already contains the validated actors in other rooms.
            // Use those until fresh destination actors arrive, then replace by actor ID.
            std::fill_n(arrival_actors,Capacity+1,nullptr);
            const auto &saved=replica.shown;
            if(saved.header.epoch==s.header.epoch)for(unsigned i=0;i<saved.header.count;i++){
                const auto &a=saved.actors[i];
                if(a.room==s.header.room)arrival_actors[a.id]=&a;
            }
            if(destination_actors||(cache_room&&nearby))for(unsigned i=0;i<replica.staging.header.near_count;i++){
                const auto &a=replica.upserted_actors[i];
                arrival_actors[a.id]=&a;
            }
            arrival_actors[hero->id]=&s.actors[0];
        }
        const unsigned total=full_room_preview?Capacity+1:actor_count;
        for(unsigned i=0;i<total;i++){
            const Actor *source=full_room_preview?arrival_actors[i]:&actors[i];
            if(!source||source->room!=hero->room||(retiring&&source->id==hero->id))continue;
            const auto &raw=*source;
            if(!preview&&raw.id!=hero->id&&remote_player_interp.departed(raw,s.header.epoch,s.header.number))continue;
            RenderPose remote{};
            const auto a=raw.id==hero->id&&(predicted_room||!preview)?camera:preview?raw:
                raw.kind==1?remote_player_interp.draw(display_actor(raw),s.header.epoch,interp_active,now_ms,&remote,
                    remote_interpolation.stream_live(now_ms)?remote_interpolation.current_delay_ms(now_ms):0):
                remote_interpolation.draw(raw,s,interp_active,now_ms,&remote);
            const DrawPosition xy=raw.id==hero->id?center:remote.blended?DrawPosition{remote.x,remote.y}:
                DrawPosition{a.x*.25f,a.y*.25f};
            items[item_count++]={&raw,a,xy,remote.blended?remote.z:a.z*.25f,remote,!preview&&raw.id&&raw.id<=Capacity};
        }
        // Preserve the native lift, bob and throw on the object timeline.
        // Only apply the local carrier's predicted lead over its remote body.
        // Remote owners already share the prop's timeline. The baseline can
        // be much older than either actor's motion, especially after pickup.
        if(predict_own&&visible_motion.epoch==s.header.epoch&&visible_motion.room==s.header.room&&
           last_motion_rx_us&&now_us>=last_motion_rx_us&&now_us-last_motion_rx_us<=100000)
        for(unsigned i=0;i<item_count;i++){
            auto &item=items[i];const auto &prop=*item.raw;
            if(!prop.carrier)continue;
            for(unsigned k=0;k<item_count;k++){
                const auto &owner=items[k];
                if(owner.a.id!=hero->id||!follows(prop,*owner.raw)||!(visible_motion.mask&(1u<<owner.a.seat))||
                   !(visible_motion.own.flags&OwnCarrying))continue;
                const auto &anchor=visible_motion.positions[owner.a.seat];
#ifdef DRTC_ROAD_BENCH
                // Trace both endpoints so the audit compares the relative
                // offset against the same host poses that drew the object.
                if(!preview&&animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CARRY_WALK"))
                    if(auto *log=animlog::open(save_dir))
                        fprintf(log,"Q,G,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%.5f,%.3f,%.3f,%.3f,%.3f,%u,%d,%d\n",
                            (unsigned long long)now_us,s.header.epoch,unsigned(prop.room),unsigned(prop.id),
                            prop.generation,unsigned(owner.a.id),owner.a.generation,item.remote.prop_left,
                            item.remote.prop_right,item.remote.prop_alpha,item.xy.x,item.xy.y,owner.xy.x,owner.xy.y,
                            visible_motion.tick,int(anchor.x),int(anchor.y));
#endif
                float x=anchor.x*.25f,y=anchor.y*.25f;
                carrier_history.sample(s.header.epoch,owner.a,item.remote,x,y);
                item.xy.x+=std::clamp(owner.xy.x-x,-12.f,12.f);
                item.xy.y+=std::clamp(owner.xy.y-y,-12.f,12.f);
                break;
            }
        }
        // Native _game_sort_things orders higher signed layers first, then
        // draws back to front by world Y within each layer.
        std::stable_sort(items,items+item_count,[](const DrawItem &l,const DrawItem &r){
            if(l.a.draw_layer!=r.a.draw_layer)return l.a.draw_layer>r.a.draw_layer;
            return l.xy.y<r.xy.y;
        });
        // The players' rings (draw_player_ring) at their feet, under every thing, as on the host.
        pickup::begin(s.header.epoch,s.header.room);
        for(unsigned k=0;k<item_count;k++){
            const auto &a=items[k].a;
            if(a.kind==3&&(!preview||(ready_preview&&
                std::any_of(replica.upserted_actors,replica.upserted_actors+dest.near_count,
                    [&](const Actor &known){return known.id==a.id&&known.generation==a.generation&&known.room==a.room;}))))
                pickup::add_weapon(a,items[k].xy.x,items[k].xy.y,a.z*.25f);
            const float visual_y=projected_y(items[k].xy.y,items[k].z);
            if(!preview&&searched_prop(a)&&!a.carrier&&mark_count<Capacity)
                mark_positions[mark_count++]={items[k].xy.x,visual_y};
            if(!preview)floats::place(s.header.epoch,a,items[k].xy.x,visual_y,items[k].xy.y);
            if(blood&&!in_vehicle(*items[k].raw)){ // Protocol 43: its flames start where its body is drawn
                Actor burning=*items[k].raw;burning.id=a.id;burning.generation=a.generation;
                fire_source(s.header.epoch,burning,items[k].xy.x,visual_y);
            }
            if(a.kind!=1||a.seat>3||in_vehicle(a)||(remote_living>=0&&!(remote_living&(1<<a.seat))))continue;
            if(!preview||(ready_preview&&a.seat==local_slot()))
                pickup::add_survivor(a.seat,items[k].xy.x,items[k].xy.y);
            set_position(ox+items[k].xy.x*scale,oy+(items[k].xy.y+RingDrop)*scale,scale);
            const float pulse=predict_own&&a.id==hero->id?
                feedback.interaction.amount(s.header.epoch,a.room,now_ms):0.f;
            draw_player_ring(a.seat,pulse);
        }
        for(unsigned k=0;k<item_count;++k){
            const auto &item=items[k];
            if(item.a.kind==3)draw_scenery_shadow(item.a,item.xy,ox+item.xy.x*scale,
                oy+projected_y(item.xy.y,item.z)*scale,scale);
        }
        for(unsigned k=0;k<item_count;k++){
            const auto &raw=*items[k].raw;const auto &a=items[k].a;
            const DrawPosition xy=items[k].xy;
            const float visual_y=projected_y(xy.y,items[k].z);
            set_position(ox+xy.x*scale,oy+visual_y*scale,scale);
            if(animlog::enabled()&&!preview&&a.kind==3&&a.item_turn&&items[k].z!=0.f)
                animlog::event(animlog::open(save_dir),now_us,"item-height",a.id,a.z,int(std::lround((visual_y-xy.y)*4.f)));
            if(tint&&!(a.prop_flags&1)){
                float rgb[3];
                if(a.kind!=3&&tile_lights.width&&tile_lights.height)
                    tile_lights.point_colour_at(xy.x,xy.y,rgb);
                else drlight::ambient_rgb(*tint,xy.x-light_cx,xy.y-light_cy,true,rgb);
                FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
            }
            if(a.kind==3){
                if(fire_only(a))continue; // invisible on the host too: only its flames are drawn
                if(a.size_x)FN(0x409d00,void,double)(scale*(1.+a.size_x/32.));
                if(a.size_y)FN(0x409d10,void,double)(scale*(1.+a.size_y/32.));
                auto colour=(float*)0x4d1110;
                for(unsigned c=0;c<4;++c)colour[c]*=1.f-a.dim[c]/255.f;
                if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl){ // tests only: each prop sprite the guest draws, once
                    static uint32_t seen[64];static int nseen;const uint32_t key=a.visual|(a.step?0x80000000u:0);
                    if(nseen<64&&std::find(seen,seen+nseen,key)==seen+nseen){seen[nseen++]=key;
                        const int base=*(int*)0x86c898,wheel=base>0&&a.visual>=base?base+(a.visual-base)/6*6+4+(a.step?a.step-1:0):0;
                        auto off=[](int id,int k){return id>0&&id<sprites()?int(*(int16_t*)(*(uint8_t**)0x86ca3c+32*id+k)):0;};
                        char l[240];snprintf(l,sizeof(l),"test: guest prop %d visual %d step %d offset %d,%d at %.0f,%.0f cars_base %d wheel %d offset %d,%d pose %d angle %.0f",
                            a.id,a.visual,a.step,off(a.visual,0x14),off(a.visual,0x16),xy.x,xy.y,base,wheel,off(wheel,0x14),off(wheel,0x16),
                            a.pose,lying_angle(a));log_line(l);}
                }
                if(const unsigned parked=parked_frame(a)){
                    // Native car origin is eight game pixels below the body
                    // even while stationary. Both layers share the lift.
                    const auto pose=car_shake(0.f,float(a.item_turn)*360.f/256.f,0,0.f);
                    FN(0x409f60,void,double)(pose.lift);
                    FN(0x409bb0,void,double)(pose.turn);
                    const int base=*(int*)0x86c898;
                    if(base>0&&a.visual>=base&&(a.visual-base)%6<4)
                        draw_lit_prop(base+(a.visual-base)/6*6+4+int(parked)-1,a.facing,xy,pose.turn,a);
                    draw_lit_prop(a.visual,a.facing,xy,pose.turn,a);
                    continue;
                }
                if(a.step){
                    if(a.id==hints.interaction.car&&a.generation==hints.interaction.generation){
                        car_hint_position=xy;hint_car=items[k].raw;
                    }
                    uint32_t shake_tick=0;
                    const unsigned wheel=interp_active&&arrival.active()&&(camera.pose&CarArriving)?
                        remote_interpolation.arrival_wheels.frame(a,s.header.epoch,uint64_t(std::max(0.,drawn_ms)),guest_tick(),shake_tick):a.step;
                    // The car as its draw (0x4bc180) shakes it: up and turned, the wheels under the body, the body
                    // up a little more. The wheels and body bounce use the same sampled native tick.
                    const int flash=items[k].live?anim_clock(raw,s.header.epoch).hurt_at(drawn_ms):int(a.flash);
                    uint32_t seed=(shake_tick?shake_tick:guest_tick())*0x12da00u;
                    const float r=FN(0x405d20,float,uint32_t*,float,float)(&seed,0.f,1.f);
                    const auto shake=car_shake(car_speed(a),zombie_tilt(a),flash,r);
                    flash_shake(flash);
                    if(static const bool zl=getenv("DRTC_TEST_ZOMBIE_LOG")!=nullptr;zl&&flash){ // tests only: the shudder drawn
                        static uint64_t at;const uint64_t now=GetTickCount64();
                        if(now-at>=100){at=now;char l[96];snprintf(l,sizeof(l),"test: guest car shudder %d up %.2f",flash,
                            2.f*guestanim::native_sin(float(flash*60)));log_line(l);}
                    }
                    if(animlog::enabled()){ // tests only: the car's shake (0x44 = its turn, 0x38 = its speed)
                        alignas(4) uint8_t m[0x304]{};m[8]=a.facing;*(float*)(m+0x44)=shake.turn;
                        m[0x190]=uint8_t(int8_t(flash));*(float*)(m+0x38)=car_speed(a);
                        animlog::event(animlog::open(save_dir),now_us,"car-view",int(std::lround((xy.x-light_cx)*100)),
                            int(std::lround((xy.y-light_cy)*100)),int(wheel)-1);
                        animlog::event(animlog::open(save_dir),now_us,"wheel-tick",shake_tick,guest_tick(),int(wheel)-1);
                        guest_anim_row(a,xy,m,false,preview,s.header.epoch,int(k));
                    }
                    FN(0x409f60,void,double)(shake.lift);FN(0x409bb0,void,double)(shake.turn);
                    const int base=*(int*)0x86c898;
                    if(base>0&&a.visual>=base)draw_lit_prop(base+(a.visual-base)/6*6+4+(wheel-1),a.facing,xy,shake.turn,a);
                    const float s2=car_speed(a)*car_speed(a);
                    FN(0x409f60,void,double)(FN(0x405d20,float,uint32_t*,float,float)(&seed,-.5f,.5f)*(s2/(s2+1.f)));
                    draw_lit_prop(a.visual,a.facing,xy,shake.turn,a);continue;
                }
                if(a.pose&LyingWeapon){
                    // _item_draw's floor weapon (0x46ebd0): turned, moved by the sprite's +0x16, then plotted
                    // centred with the colour reset (_sprite_batch_plot) or placed and lit.
                    if(a.visual<=0||a.visual>=sprites())continue;
                    auto sprite=*(uint8_t**)0x86ca3c+32*a.visual;
                    if(!*(void**)(sprite+0x1c))continue;
                    FN(0x409c60,void,double)(lying_angle(a));
                    FN(0x409f10,void,double,double)(0.,double(*(int16_t*)(sprite+0x16)));
                    if(a.pose&WeaponCentred){
                        FN(0x409d20,void,float,float,float,float)(1,1,1,1);
                        FN(0x406460,void,void*,int,int)(sprite,a.facing,0);
                    }else{
                        // Native _item_draw uses the physical rotation for
                        // lighting, separate from the floor sprite's pivot.
                        draw_lit_prop(a.visual,a.facing,xy,lying_angle(a)+(a.facing?90.f:-90.f),a);
                    }
                    continue;
                }
#ifdef DRTC_ROAD_BENCH
                if(!preview&&animlog::enabled()&&getenv("DRTC_TEST_PROP_PATH"))
                    if(auto *f=animlog::open(save_dir))
                        fprintf(f,"J,G,%llu,%u,%u,%u,%u,%.2f,%.2f,%.2f,%u\n",(unsigned long long)now_us,
                                s.header.epoch,a.room,a.id,a.generation,xy.x,xy.y,items[k].z,unsigned(a.carrier));
#endif
                if(!dropped_ember(a)){
                    if(animlog::enabled()&&a.item_turn&&!preview)
                        animlog::event(animlog::open(save_dir),now_us,"item-turn",a.id,a.item_turn,a.z);
                    FN(0x409bb0,void,double)(a.item_turn*360./256.);
                    FN(0x409f10,void,double,double)(a.item_dx*.25,a.item_dy*.25);
                }else if(a.visual>0&&a.visual<sprites()){
                    auto sprite=*(uint8_t**)0x86ca3c+32*a.visual;
                    FN(0x409f10,void,double,double)((a.facing?1:-1)*double(*(int16_t*)(sprite+0x14)),double(*(int16_t*)(sprite+0x16)));
                }
                if(dropped_ember(a)){
                    FN(0x409d20,void,float,float,float,float)(1.f,ember_green(a),.01f,1.f);
                    draw_sprite_placed(a.visual,a.facing);
                    FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
                    if(static const bool fl=getenv("DRTC_TEST_FIRE_LOG")!=nullptr;fl&&items[k].live){
                        static uint32_t seen[Capacity+1];
                        if(seen[a.id]!=a.generation){
                            seen[a.id]=a.generation;char l[96];
                            snprintf(l,sizeof(l),"test: guest ember %u generation %u green %u",a.id,a.generation,a.upper);log_line(l);
                        }
                    }
                }else{
                    if(animlog::enabled()&&!preview)animlog::item(animlog::open(save_dir),now_us,s.header.epoch,a.room,a.id,a.generation,a.visual);
                    draw_lit_prop(a.visual,a.facing,xy,float(a.item_turn)*360.f/256.f,a);
                }
                continue;
            }
            // Construct only local renderer inputs. Never deserialize native structures.
            alignas(4) uint8_t model[0x304]{};
            field(model,0)=601;model[8]=a.facing;model[0x152]=a.step;
            if(a.kind==2){
                field(model,0x14c)=a.visual;model[0x14e]=a.upper;model[0x153]=a.step;
                model[0x23a]=a.pose&3;model[0x152]=a.zombie_gait&3;model[0x239]=uint8_t((((a.pose>>2)&3)<<1)|(a.zombie_gait>>2));model[0x23d]=(a.pose>>4)&1;
                *(int*)(model+0x234)=(a.pose>>5)&1;
                *(float*)(model+0x44)=zombie_tilt(a);*(int*)(model+0x22c)=a.weapon;
                *(float*)(model+0x164)=zombie_arm(a);model[0x190]=a.swing_ticks;
                if(items[k].live){
                    // Play the attack and hit flash on the same delayed timeline as the sampled gait.
                    auto &c=anim_clock(raw,s.header.epoch);
                    // A restart can be queued while the previous swing is
                    // still on screen. The arm belongs to the displayed swing.
                    Actor held=a;held.aim_angle=c.attack.aim_at(drawn_ms);
                    *(float*)(model+0x44)=c.tilt_at(a,drawn_ms);*(float*)(model+0x164)=zombie_arm(held);
                    const auto &clock=c.attack.at(drawn_ms);
                    const int timed=c.attack.value(drawn_ms);
                    const auto &body=items[k].remote;
                    const bool can_track=body.tick_valid&&interp_active&&!hold_since&&!peers[0].repairing_scene;
                    int baseline=timed;
                    if(can_track){
                        baseline=remote_interpolation.attack_entry(s.header.epoch,now_ms)?
                            c.attack.tracked_value(drawn_ms,timed,raw.weapon,raw.action.serial,s.header.tick,body.pose_tick):
                            c.attack.body_value(drawn_ms,timed,raw.weapon,raw.action.serial,s.header.tick,body.pose_tick);
                    }
                    const int estimated=can_track?c.attack.aligned_value(drawn_ms,baseline,raw.weapon,
                        raw.action.serial,s.header.tick,body.pose_tick):baseline;
                    const int attack=can_track&&body.phase?int(body.phase)-1:estimated;
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled()){
                        const int old=c.arrival_attack.value(drawn_ms);
                        if(body.windup_span){
                            auto *log=animlog::open(save_dir);
                            animlog::event(log,now_us,"z-window",a.id,int(body.pose_tick),int(a.generation));
                            animlog::event(log,now_us,"z-range",body.windup_span,body.windup_offset,body.windup_ms);
                            const int before=body.windup_sparse?timed:body.phase_source?attack:estimated;
                            animlog::event(log,now_us,"z-onset",body.windup_end,before,attack);
                        }
                        if(can_track)animlog::event(animlog::open(save_dir),monotonic_us(),"z-tick",
                            a.id,int(body.pose_tick),int(a.generation));
                        if(can_track&&body.left_tick&&(attack||body.left_phase>1||body.right_phase>1)){
                            auto *log=animlog::open(save_dir);
                            animlog::event(log,now_us,"z-left",int(body.left_tick),int(body.left_phase)-1,estimated);
                            animlog::event(log,now_us,"z-right",int(body.right_tick),int(body.right_phase)-1,attack);
                        }
                        if(can_track&&body.gap_left)animlog::event(animlog::open(save_dir),monotonic_us(),
                            "z-pair",int(body.gap_left)-1,int(body.gap_right)-1,int(body.phase_source));
                        if(can_track&&body.phase_source)animlog::event(animlog::open(save_dir),monotonic_us(),
                            body.phase_source==4?"z-release":body.phase_source==3?"z-hold":"z-gap",
                            body.phase_source,estimated,attack);
                        if(estimated||attack)animlog::event(animlog::open(save_dir),monotonic_us(),"z-body",a.id,estimated,attack);
                        if(old||attack)animlog::event(animlog::open(save_dir),monotonic_us(),"z-phase",a.id,old,attack);
                    }
#endif
                    *(int*)(model+0x22c)=attack;
                    int flash=c.flash.value(drawn_ms);
                    if(!flash&&attack>0&&clock.len-attack<5)flash=-5+(clock.len-attack);
                    model[0x190]=uint8_t(int8_t(flash));
                }
                if(preview&&!hold_since&&!peers[0].repairing_scene&&a.id&&a.id<=Capacity){
                    const auto &c=anim_clocks[a.id];
                    if(c.epoch==s.header.epoch&&c.room==a.room&&c.kind==2&&c.generation==a.generation&&
                       remote_interpolation.warm(s.header.epoch,now_ms))
                        *(int*)(model+0x22c)=c.attack.preview_value(a.weapon,a.action.serial,double(now_ms),
                            remote_interpolation.warm_delay>12?remote_interpolation.warm_delay-12:0);
                }
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled()&&(a.action.serial||*(int*)(model+0x22c)))
                    if(auto *log=animlog::open(save_dir))fprintf(log,"Z,G,%llu,%u,%u,%u,%u,%u,%u,%u,%d,%u,%u\n",
                        (unsigned long long)monotonic_us(),s.header.epoch,a.room,a.id,a.generation,a.action.serial,
                        preview&&ready_preview&&std::any_of(replica.upserted_actors,replica.upserted_actors+dest.near_count,
                            [&](const Actor &v){return v.id==a.id&&v.generation==a.generation;})?dest.tick:
                            preview?replica.shown.header.tick:s.header.tick,a.action.start,*(int*)(model+0x22c),
                        unsigned(preview),visit_frame);
#endif
                guest_anim_row(a,xy,model,false,preview,s.header.epoch,int(k));
                flash_shake(int8_t(model[0x190]),a.shake_x,a.shake_y);
                FN(0x4c17f0,void,void*,int)(model,0);++zombies;
            }else{
                if(in_vehicle(raw))continue; // inside the car, hidden like the host's game hides them
                // Death Road Together waits for the look matching this use of the actor slot.
                const auto &look=residents[a.id];
                if(!appearance_ready(s.header.epoch,a,look.epoch,look.generation))continue;
                const uint16_t eff_weapon=(!a.upper&&a.weapon&&a.weapon<unsigned(weapon_limit))?a.weapon:0;
                if(a.upper){
                    model[0x153]=(a.pet_pose>>2)&1;model[0x154]=a.pet_pose&3;
                    model[0x23a]=(a.pet_pose&8)?11:0;
                    *(float*)(model+0x44)=float(a.pet_tilt);
                    *(int*)(model+0x22c)=a.swing_ticks;
                }
                if(!a.upper){
                    const bool own=(!preview||predicted_room)&&raw.kind==1&&raw.id==hero->id&&
                                   raw.seat==local_slot()&&!s.header.spectator;
                    uint16_t aim_enc=a.aim_angle;
                    if(own){
                        const auto &pa=predicted_attack;
                        if(uint16_t local_aim=pointer_angle())aim_enc=local_aim;
                        else if(!hold_since&&!vote_showing()&&!panel::opened&&!in_vehicle(a)&&
                                pa.epoch==s.header.epoch&&pa.id==a.id&&pa.generation==a.generation&&pa.weapon==eff_weapon){
                            if(auto pending=pa.clock.pending_direction(now_ms,pa.active_seq,pa.last_acked_seq)){
                                aim_enc=pending;
#ifdef DRTC_ROAD_BENCH
                                if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,
                                    "press-facing",pa.active_seq,aim_enc,int(now_ms-pa.started_ms));
#endif
                            }
                        }
                    }
                    float deg=aim_enc?(aim_enc-1)*.1f:(a.facing?180.f:0.f);
                    if(deg>180.f)deg-=360.f;
                    *(float*)(model+0x158)=deg;*(float*)(model+0x164)=deg;
                    // The game's own look rule (0x461d40): aiming within 60 degrees of straight up turns the
                    // survivor's back to the camera. Angle 0 is up the screen.
                    if(aim_enc)model[0x153]=std::fabs(deg)<60.f;
                    // Ticks since this survivor's newest swing started, on the timeline its body is drawn on:
                    // the own swing from the press (its body is predicted), a teammate's from the pose history
                    // its body plays from, a resident's from its scene countdown at the actor delay.
                    bool ranged=eff_weapon&&weapon_is_ranged_def(eff_weapon);
                    if(own&&eff_weapon){
                        const auto &m=visible_motion;
                        if(m.epoch==s.header.epoch&&m.room==raw.room&&a.seat<4&&(m.mask&(1u<<a.seat))&&m.weapon[a.seat]==eff_weapon)
                            ranged=(m.attack_state[a.seat]&8u)!=0;
                    }
                    double swing_e=-1;
                    if(own&&!ranged&&!(a.wield.flags&1)){
                        auto &pa=predicted_attack;
                        if(pa.started_ms&&pa.epoch==s.header.epoch&&pa.id==a.id&&pa.generation==a.generation&&
                           pa.weapon==eff_weapon&&!pa.ranged&&now_ms>=pa.started_ms){
                            swing_e=double(now_ms-pa.started_ms)/guestanim::TickMs;
                            // Hit pause (guestanim::swing_lands): at countdown 4 the game's hit test on the zombies
                            // as drawn and the room's walls; a strike holds the swing 5 ticks, and its cooldown with it.
                            if(!preview&&!pa.hit_checked&&!pa.held&&swing_e>=guestanim::HitCheckTick){
                                pa.hit_checked=true;
                                // Draw order is not distance order. A nearby target can be the last item.
                                static guestanim::HitTarget targets[Capacity+1];int zn=0;
                                for(unsigned j=0;j<item_count&&zn<Capacity+1;j++){
                                    const auto &z=items[j].a;
                                    if(z.room!=a.room)continue;
                                    // The reliable baseline may lag motion updates. Test the visible body for
                                    // cosmetic hit pause only. Actual damage remains host-authoritative.
                                    if(z.kind==2&&zombie_tilt(z)>-45.f)targets[zn++]={items[j].xy.x,items[j].xy.y,6.f,0.f};
                                    else if(has_hit_box(z)){const auto b=hit_box(z);targets[zn++]={items[j].xy.x,items[j].xy.y,b.w,b.h};}
                                }
                                uint64_t unit=FN(0x41d370,uint64_t,float,float)(deg,1.f);float u[2];memcpy(u,&unit,8);
                                const auto wall=[&s](float x,float y){
                                    if(!(x>=0.f)||!(y>=0.f))return false;
                                    const int tx=int(x)>>4,ty=int(y)>>4,rx=tx-s.header.left,ry=ty-s.header.top;
                                    if(tx>=s.header.room_columns||ty>=s.header.room_rows||rx<0||rx>=Columns||ry<0||ry>=Rows)return false;
                                    return (s.tiles[ry].solid&(uint64_t(1)<<rx))!=0;
                                };
                                const int reach=FN(0x4bea30,int,int)(eff_weapon);
                                if(guestanim::swing_lands(xy.x,xy.y,u[0],u[1],reach,targets,zn,wall)){
                                    pa.held=guestanim::HitPauseTicks;
                                    pa.cooldown_until_ms+=uint64_t(guestanim::HitPauseTicks*guestanim::TickMs+.5);
                                }
                                if(animlog::enabled()){
                                    char l[160];snprintf(l,sizeof(l),"test: guest swing check reach %d targets %d angle %.0f at %.0f,%.0f held %d",
                                        reach,zn,deg,xy.x,xy.y,pa.held);log_line(l);
                                }
                            }
                            swing_e=pa.clock.elapsed(now_ms,pa.held);
                        }
                        if(!preview){
                            const int phase=pa.observed.phase(s.header.epoch,a.id,a.generation,eff_weapon,
                                s.header.room,now_ms,swing_e>=0?pa.active_seq:0,swing_e);
                            if(phase>=0){
                                swing_e=phase;
#ifdef DRTC_ROAD_BENCH
                                if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,
                                    "observed-swing",pa.observed.press,phase,a.seat);
#endif
                            }
                        }
                    }else if(items[k].remote.anim){
                        if(items[k].remote.swing_ms>=0)swing_e=items[k].remote.swing_ms/guestanim::TickMs;
                    }else if(items[k].live){
                        swing_e=anim_clock(raw,s.header.epoch).swing.elapsed(a.kind==1?double(now_ms):drawn_ms);
                    }else if(a.swing_ticks>0)swing_e=14-std::min<int>(14,a.swing_ticks);
                    // Recoil follows the confirmed shot, including presses whose local prediction
                    // was skipped because its last motion sample still showed a cooldown.
                    if(eff_weapon){
                        model[0x208]=(a.wield.flags>>1)&1;
                        if(a.wield.sprite_frame){
                            const auto *info=FN(0x4be5e0,const uint8_t*,int)(eff_weapon);
                            const int base=info?*(const int*)(info+0x5c):-1,limit=sprites();
                            if(base>=0&&base<limit&&a.wield.sprite_frame<limit-base)model[0x20a]=a.wield.sprite_frame;
                        }
                    }
                    if(eff_weapon&&(a.wield.flags&1)){
                        const auto &p=a.wield;
                        const auto &pa=predicted_attack;
                        const float anticipation=own&&ranged&&pa.ranged&&pa.cue&&pa.room==a.room&&pa.active_seq&&pa.epoch==s.header.epoch&&
                            pa.id==a.id&&pa.generation==a.generation&&pa.weapon==eff_weapon&&!(p.flags>>4)?
                            pa.clock.windup(now_ms,pa.last_acked_seq):0.f;
                        *(float*)(model+0x15c)=deg+p.arm*.1f+(a.facing?anticipation:-anticipation);
                        *(float*)(model+0x218)=p.angle*.1f;*(float*)(model+0x21c)=p.recoil*.1f+
                            (p.recoil==0?std::clamp(anticipation*.12f,0.f,1.2f):0.f);
                        *(float*)(model+0x44)=float(p.tilt);*(int*)(model+0x22c)=p.flags>>4;
                    }else if(ranged){
                        *(float*)(model+0x15c)=deg;
                    }else{
                        // The game's melee swing (fists when unarmed): _human_do_swing_anim's pose, then the
                        // arm's ease back to rest. Never the hit check, lunge movement, particles or sounds.
                        const auto *w=FN(0x4be5e0,const uint8_t*,int)(eff_weapon);
                        const int recover=guestanim::melee_recover_ticks(FN(0x4bea50,float,int,int)(eff_weapon,1));
                        const auto pose=guestanim::melee_pose(w,a.facing?1:-1,deg,swing_e,recover,
                            [](float angle,float len,float *x,float *y){FN(0x41d2f0,void,float,float,float*,float*)(angle,len,x,y);});
                        *(float*)(model+0x44)=pose.tilt44;*(float*)(model+0x15c)=pose.arm15c;
                        *(float*)(model+0x21c)=pose.spin21c;*(float*)(model+0x220)=pose.spring220;*(float*)(model+0x224)=pose.spring224;
                        *(float*)(model+0x24c)=pose.lunge24c;*(float*)(model+0x250)=pose.lunge250;
                        model[0x190]=uint8_t(pose.flash190);
                        if(swing_e>=0&&swing_e<14)*(int*)(model+0x22c)=14-int(swing_e);
                    }
                }
                // Protocol 51: knocked down, dead or falling, the body as the host has it: its tilt (the draw, 0x461a10,
                // turns the body by 0x44), no lunge, and state 10 while it lies (`.thing_liedown`).
                if(body_down(a)){
                    *(float*)(model+0x44)=body_tilt(a);
                    *(float*)(model+0x24c)=0.f;*(float*)(model+0x250)=0.f;
                    if(body_lying(a))model[0x23a]=10;
                    else if(dead_human(a))model[0x23a]=9;
                }
                // Protocol 33: the hurt flash wins over the swing's (both live in 0x190 on the host too), and
                // fatigue, which the draw reads for the tired look (above 59).
                {
                    const int hurt=items[k].live?anim_clock(raw,s.header.epoch).hurt_at(a.kind==1?double(now_ms):drawn_ms):raw.flash;
                    if(hurt>0||(hurt<0&&!model[0x190]))model[0x190]=uint8_t(hurt);
                    model[0x278]=raw.fatigue;
                    const double at=a.kind==1?double(now_ms):drawn_ms;
                    model[0x27f]=items[k].live?anim_clock(raw,s.header.epoch).head_at_time(at):raw.head_ticks;
                    flash_shake(int8_t(model[0x190]),a.shake_x,a.shake_y);
                }
                field(model,0x7c)=breath_phase(a);
                guest_anim_row(a,xy,model,raw.id==hero->id&&!preview,preview,s.header.epoch,int(k));
                if(char_cache_enabled){
                    HumanCacheKey key{};
                    key.epoch=s.header.epoch;key.generation=a.generation;
                    key.actor_id=a.id;key.visual=a.visual;key.weapon=eff_weapon;
                    key.room=a.room;key.kind=a.kind;key.seat=a.seat;key.upper=a.upper;key.foot=a.upper?a.aim_angle:0;
                    if(!a.upper)key.look=a.kind==4?look.look:(appearance[a.seat].name[0]?appearance[a.seat]:seats[a.seat].character);
                    *(int*)(model+0x148)=acquire_human_cache_slot(key);
                    draw_human_model(model,a.id,a.generation,a.room);
                }else{
                    auto ch=FN(0x428ae0,uint8_t*,int)(255);
                    uint8_t original[0x2e0];memcpy(original,ch,sizeof(original));memset(ch,0,sizeof(original));
                    if(a.upper)apply_pet(ch,a);
                    else if(a.kind==4)apply_character(ch,look.look,false);
                    else apply_character(ch,appearance[a.seat].name[0]?appearance[a.seat]:seats[a.seat].character,false);
                    for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1;
                    *(int*)(ch+320)=dead_human(a)?0:6;ch[684]=1;*(int*)(ch+692)=eff_weapon;
                    *(int*)(model+0x148)=255;
                    draw_human_model(model,a.id,a.generation,a.room);memcpy(ch,original,sizeof(original));
                }
                const auto &pa=predicted_attack;
                if(!preview&&predict_own&&raw.kind==1&&a.id==hero->id&&!a.upper&&a.seat==local_slot()&&
                   !panel::freeze()&&!car_menu.shown&&pa.cue&&pa.room==a.room&&pa.epoch==s.header.epoch&&
                   pa.id==a.id&&pa.generation==a.generation&&pa.weapon==eff_weapon&&
                   pa.clock.press_cue(now_ms,pa.active_seq,pa.last_acked_seq,pa.ranged)){
                    set_position(ox+xy.x*scale,oy+projected_y(xy.y,items[k].z)*scale,scale);
                    draw_press_cue(*(float*)(model+0x158),pa.ranged,unsigned(now_ms-pa.started_ms));
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,
                        "local-cue",pa.active_seq,int(pa.ranged),int(now_ms-pa.started_ms));
#endif
                }
            }
        }
    }
    if(fx_view)fx::draw_layer(0,ox,oy,scale,0);
    if(blood)draw_blood(0,ox,oy,scale); // bits in the air: native particle layer 0 after map layer 4
    if(blood){ // Flames and fire damage smoke use particle layer 0.
        fire_advance(s.header);
        floats::place_smoke_sources(s.header.epoch,hero->room);
        draw_smoke(ox,oy,scale);
        draw_fire(ox,oy,scale);
    }
    const bool death_weather=!hosting&&(state()==0x4d13f0||death_fade_at);
    if(!death_weather)draw_location_rain(s,cover?nullptr:tint,ox,oy,scale,w,h);
    if(blood||(ready_preview&&!vote_showing()&&!panel::opened))pickup::draw(ox,oy,scale);     // the pickup prompt: particles too
    if(blood)floats::draw(s.header.epoch,hero->room,ox,oy,scale); // the host's lines over things (Protocol 42)
    const bool car_hint=(blood||ready_preview)&&hint_car&&!hints.spectator&&!vote_showing()&&!panel::opened&&
        draw_mission_car_hint(hints.interaction,hint_car,1,*hero,center,car_hint_position,ox,oy,scale);
    if(blood&&!preview)for(unsigned i=0;i<mark_count;i++)
        journal::marker(ox+mark_positions[i].x*scale,oy+mark_positions[i].y*scale,scale);
    if(blood&&!preview&&journal::book.epoch==s.header.epoch){
        journal::pins(s.header.room,ox,oy,scale);
        for(unsigned i=0;i<pickup::survivor_count;i++){
            auto &a=pickup::survivors[i];journal::head(a.seat,ox+a.x*scale,oy+a.y*scale,scale);
        }
    }
    if((blood||ready_preview)&&!in_vehicle(*hero))draw_room_exit(hints,center,ox,oy,scale,car_hint); // over the lines, as the host draws it
    // Guest simulation skips main_update_with_buttons, which normally rotates
    // the film grain seed. Use a local generator without advancing gameplay RNG.
    // The native effect honours the player's setting. Repeat draws use the same seed.
    if(!hosting&&!cover){
        auto &seed=*(uint32_t*)0x86dae4;
        const uint32_t saved=seed;
        drblood::Mrand local{guest_tick()};
        seed=local.next();
        // Grain tiles inherit both axes, angle and RGB from the last sprite.
        // The native tile counts are in logical pixels. Use the same
        // window scale, independent of splash size or map camera zoom.
        const float display_scale=*(const float*)0x4d14ac;
        set_position(0,0,display_scale>0.f&&std::isfinite(display_scale)?display_scale:scale);
        // The replica clears its viewport on every draw, including multiple
        // draws in the same native tick. A fresh buffer needs its own pass.
        auto &drawn=*(uint32_t*)0x86ca98;
        if(drawn==guest_tick())drawn=guest_tick()-1;
        FN(0x47c0d0,void,void)();
        seed=saved;
    }
    if(cover){
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"room-cover",s.header.number,s.header.room,waiting);
#endif
        // Flush native world sprites before clearing. The clock and network overlay draw above the cover.
        FN(0x47c7d0,void,void)();
        glPushAttrib(GL_COLOR_BUFFER_BIT|GL_SCISSOR_BIT);
        glDisable(GL_SCISSOR_TEST);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glPopAttrib();
    }
    // The death fade before the game-over screen (Protocol 44): the host's game counts 0x9d62a4 down from 300 a tick
    // once the whole team is dead, and its world draw (0x44bc74) tints the world by it. The guest counts its own from
    // the host's Activity 7, at 60 a second.
    int fade=*(const int*)0x9d62a4;
    if(!hosting&&state()!=0x4d13f0&&death_fade_at){
        // (It may come while this guest still shows the road: its view of the location follows.) Ten seconds on with
        // no game-over screen, it lapses.
        const uint64_t ticks=(GetTickCount64()-death_fade_at)*60/1000;
        if(ticks>=600)death_fade_at=0;
        else fade=ticks<300?int(300-ticks):1;
    }
    if(!hosting&&fade>0&&(state()==0x4d13f0||death_fade_at)){
        // Under the game-over screen (its render sets the death fade 0x9d62a4 to 1) or during the fade before it:
        // the world draw's tint, the world's colour times (0.5 + 0.5 f/300, f/300, f/300), here as a multiply pass
        // over the drawn view.
        FN(0x47c7d0,void,void)();
        const float t=std::min(fade,300)/300.f;
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT);
        glDisable(GL_TEXTURE_2D);glDisable(GL_SCISSOR_TEST);glEnable(GL_BLEND);glBlendFunc(GL_ZERO,GL_SRC_COLOR);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        glColor4f(.5f+.5f*t,t,t,1.f);
        glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
        glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }
    // Native weather remains blue over the death tint and below the end panel.
    if(death_weather)draw_location_rain(s,cover?nullptr:tint,ox,oy,scale,w,h);
    if(hosting||state()!=0x4d13f0){ // the HUD goes over the world (and its fade), not under the game-over screen
        draw_clock(s.header);
        draw_car_menu();
        if(s.header.spectator)spectator_hud(panel::freeze()||vote_showing());
    }
    // Siege is location-wide, including speculative door views and the ending backdrop.
    const auto &hud=replica.shown.header;
    if((!hosting&&state()==0x4d13f0)?defeat_siege_caption:(hud.epoch==s.header.epoch&&hud.siege_label))
        draw_siege_label(w);
    if(net_debug_overlay)draw_net_debug_overlay();
    draw_ping_indicator(true);
    if(!cover&&!preview&&state()!=(int)0x4d13f0)teamui::field(ox,oy,scale,s.header.room,s.header.epoch);
    journal::room_loading=cover;
    if(state()!=0x4d13f0)journal::draw();
    journal::room_loading=false;
    memcpy((void*)0x4d10c0,turtle,96);
    FN(0x47c7d0,void,void)();++rendered_frames;rendered_tiles=tiles;rendered_zombies=zombies;
    if(animlog::enabled())animlog::flush(animlog::open(save_dir),now_us);
    if(predicted_room && !speculative.drawn){
        speculative.drawn=true;
        speculation_event("draw_tiles",float(tiles));
        speculation_event("draw_zombies",float(zombies),destination_actors?"incoming":"committed");
    }

}
static void guest_update(){
    // The replica does not run the native world update that normally consumes console-open.
    if(local_console.enabled && *(int*)0x86c858==1){
        *(int*)0x86c858=0;
        FN(0x4042b0,void,void)();
        FN(0x474950,void,int)(0x4d12d0);
        return;
    }
    FN(0x4affe0,void,void)();
}
static void (*guest_state[])()={nullptr,guest_update,render,nullptr};
// The run lost (Activity 4) while this guest shows a location: it gets the game's own game-over screen
// (_game_over_state 0x4d13f0, as the host's game shows it), which draws the state it came from, this view.
// hold keeps the view until that screen is left (a MissionEnd then waits in pending); shown once it has shown.
static struct {bool hold,pending,shown;} ending;
static bool ending_view_live(){return !hosting&&state()==(int)(uintptr_t)guest_state&&replica.shown.header.number;}
static void clear_view(bool recovering=false);
static void release_ending(){
    const bool clear=ending.pending;ending={};death_fade_at=0;defeat_siege_caption=false;
    if(clear)clear_view();
}
// The view follows this guest's own survivor, which the host's LivingSeats says is dead: the whole team died and
// the view stays on the body for the game's death fade (view_hero). Nothing to control or predict.
static bool own_body_dead(){
    return !hosting&&remote_living>=0&&replica.shown.header.seat<4&&!(remote_living&(1<<replica.shown.header.seat));
}
static bool replica_view_active(){
    return !hosting&&party_active&&replica.shown.header.number&&!replica.shown.header.spectator&&
           !panel::opened&&!npcdlg::guest_viewing()&&!vote_showing()&&state()==(int)(uintptr_t)guest_state;
}
static bool replica_control(){return replica_view_active()&&!own_body_dead();}
// The guest predicts its own survivor only while it controls it and the host world is running.
static bool own_predicting(){
    return prediction_enabled&&replica_control()&&!hold_since&&!peers[0].repairing_scene&&!panel::freeze();
}
static bool local_weapon_control(){
    return (!lobby_id||(hosting&&active&&survivor[0]&&!panel::opened&&!npcdlg::host_viewing()&&!vote_showing()&&!run_ending))&&
           state()==0x4d1400;
}
static void cycle_weapon(uint8_t *actor,int steps){
    if(!actor||!steps||!actor[2]||field(actor,0x54)||FN(0x45c800,int,const void*)(actor)<=0)return;
    auto ch=FN(0x45c500,uint8_t*,void*)(actor);
    int slots=ch?FN(0x429b50,int,const void*)(ch):0;
    if(slots<2||slots>3||actor[0x1a0]>=slots)return;
    int target=(actor[0x1a0]+steps%slots+slots)%slots;
    if(target==actor[0x1a0])return;
    int previous=FN(0x47d2e0,int,int)(actor[4]);
    with_owner(actor,[&]{
        FN(0x463440,void,void*,int)(actor,target);
        if(!FN(0x429b80,int,const void*,int)(ch,target)){
            char label[32];snprintf(label,sizeof(label),"Empty slot %d/%d",target+1,slots);
            FN(0x44f9a0,void,void*,const char*,int)(actor,label,0);
        }
        return 0;
    });
    FN(0x47d2e0,int,int)(previous);
}
static void apply_pending_weapon(Peer &p,int seat,uint64_t now_ms){
    if(!p.latch.pending_weapon_steps||panel::freeze()||!survivor[seat]||*(int*)(survivor[seat]+0x148)!=character[seat])return;
    if(p.last_weapon_at&&now_ms<p.last_weapon_at+80)return;
    const int steps=p.latch.pending_weapon_steps;
    p.latch.pending_weapon_steps=0;p.last_weapon_at=now_ms;
    cycle_weapon(survivor[seat],steps);
}
// A spectator receives the watched player's motion, never a final personal
// attack acknowledgement. End the old body's cues without giving a hit,
// resending the press or calling an unacknowledged press a rejection.
static void interrupt_control(){
    feedback.interrupt([]([[maybe_unused]] const auto &action){
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())
            animlog::event(animlog::open(save_dir),monotonic_us(),"action-interrupted",
                int(action.number),int(action.press),int(action.epoch));
#endif
    });
    feedback.interaction={};
    pending_interaction_epoch=0;
    predicted_attack={};guest_camera_rumble={};
}
static void clear_view(bool recovering){
    const auto &old=replica.shown.header;
    if(recovering&&hold_since&&old.epoch==terrain_cache.epoch&&old.room<TerrainRooms)
        recovery_lighting.capture(old,terrain_cache.rooms[old.room],live_grid.shown,live_emitters,live_activity,GetTickCount64());
    else recovery_lighting={};
    if(recovering)hold_view.wait_until=0;
    else hold_view={};
    door_timing={};
    rollback_speculation("location_end",false);
    speculative.failed={};speculative.failed_epoch=0;
    restore_char_cache();
    for(auto &e:door_windows.slots)e.epoch=0;
    room_wait={};visit_frame=visit_epoch=draw_ticket=cache_ticket=0;
    // The terrain stream runs on its own lane: the next location's rooms can arrive before this view ends.
    live_grid.reset();live_emitters={};live_activity={};location_weather_clock={};
    blood_sim.reset();blood_seen={};blood_tick=0;
    {fx::buffer.reset();fx::prefix.reset();fx::prefix_frame=0;fx::emitters.reset();}
    fire_sim.reset();smoke_sim.reset();fire_tick=0;fire_source_count=0;
    smoke_queued=0;float_host::smoked_count=0;
    changed_tile_art.clear();art_epoch=0;pending_art_count=0;
    scene_received_us=0;
    pending_attack_ms=committed_attack_ms=pending_tick_ms=committed_tick_ms=0;
    pickup::reset();
    anim_scene_frame=anim_scene_epoch=0;
    for(auto &clock:anim_clocks)clock=ActorAnimClock{};
    if(terrain_cache.epoch<=replica.shown.header.epoch)terrain_cache.reset(0);
    for(auto &peer:peers){peer.patch_slot.patch={};peer.pending_patch={};peer.proof_until=0;peer.door_proof_until=0;peer.terrain_out={};}
    vote_return={};own_prediction.reset();own_clock3=0;remote_interpolation.reset();remote_player_interp.reset();carrier_history={};visible_motion={};door_motion={};last_input={};
    reset_net_telemetry();
    latched_buttons=0;prev_raw_buttons=0;pending_weapon_steps=0;
    interrupt_control();
    const auto last_action=feedback.serial;
    feedback={};feedback.serial=last_action;camera_offset={};pending_interaction_epoch=0;
    if(!recovering)vehicle_view={};
    predicted_attack={};guest_camera_rumble={};predicted_swings_started=predicted_swings_confirmed=predicted_swings_cancelled=0;
    input_at=0;sent_at_us=0;last_motion_us=last_step_us=0;edge_credit=5;edge_refill=GetTickCount64();
    car_menu={};pan_x=pan_y=0;pan_room=-1;dr_clear_mouse_buttons();
    // Keep the custom renderer while the returning seat waits for a fresh
    // keyframe. A trip through the title here can leave a native fade over
    // the resumed world. Reset all data and prediction either way.
    const bool keep_renderer=recovering&&state()==(int)(uintptr_t)guest_state;
    bool exit_replica=game_mode&&!hosting&&!keep_renderer&&
        (state()==(int)(uintptr_t)guest_state||panel::native_menu());
    panel::reset();
    npcdlg::reset();
    if(exit_replica){FN(0x474760,void,void)();FN(0x474780,void,int)(0x4d147c);}
    memset(&replica,0,sizeof(replica));
}
}
static const char *road_crew_name(int i){return i>=0&&i<8&&mission::crew[i].id?(const char*)mission::crew[i].look:"";}
static unsigned living_seats(){
    using namespace mission;
    if(!roster_started)return 15;
    unsigned mask=0;
    for(int i=0;i<4;i++)if(seats[i].id&&alive_on_team(character[i]))mask|=1u<<i;
    return mask;
}
static void activate_resumed_run();
static bool resume_pending;
static int saved_characters_by_seat[4];
static void seat_tick(){
    if(resume_pending)activate_resumed_run();
    using namespace mission;
    if(!party_active){
        roster_started=false;remote_living=-1;
        for(auto &p:peers)p.last_living=-1;
        return;
    }
    if(!hosting&&road_names_dirty){refresh_road_roster(false);road_names_dirty=false;}
    if(hosting){read_team();if(!active&&(in_shared_run||town_session))publish_crew();}
    // Road events can happen before the first scavenging mission. Start
    // checking seats as soon as the native starting party has been recruited.
    if(hosting&&in_shared_run&&!roster_started){
        for(int id:character)if(alive_on_team(id)){roster_started=true;break;}
    }
    if(hosting&&roster_started){
        assign_living();
        int mask=living_seats();
        for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready&&mask!=p.last_living){
            uint8_t wire=uint8_t(mask);if(send_packet(p,Type::LivingSeats,&wire,1))p.last_living=mask;
        }
    }
}
static bool mission_install(){return mission::installed=mission::hook_sites();}
static void mission_character(int seat,int id){
    if(seat>=0&&seat<4)mission::character[seat]=id;
}
// These comments travel only with the host's native save. The unmodified
// loader ignores them; old saves fall back to the saved team's roster order.
static const char *saved_owner(int seat){
    static char line[128+drtrunk::Length+2];
    if(journal::solo()&&in_shared_run&&seat==0){
        line[0]=0;journal::save_campaign(line,sizeof(line));return line;
    }
    if(!hosting||!party_active||!in_shared_run||seat<0||seat>=4||!seats[seat].id)return "";
    snprintf(line,sizeof(line),"// dr2c-seat %llu %d",(unsigned long long)seats[seat].id,mission::character[seat]);
    if(seat==0){
        drtrunk::Grid grid{};
        memcpy(&grid,(const void*)0x9e2280,sizeof(grid));
        const auto layout=drtrunk::encode(grid);
        const size_t used=strlen(line);
        if(*layout.text)snprintf(line+used,sizeof(line)-used,"\n%s",layout.text);
        const size_t end=strlen(line);
        journal::save_campaign(line+end,sizeof(line)-end);
    }
    return line;
}
static void resume_saved_run(const char *save){
    using namespace mission;
    if(!lobby_id&&!party_active&&save){
        journal::load_campaign(save);resume_pending=true;return;
    }
    if(!hosting||!lobby_id||party_active||!save)return;
    // The loader owns the VM call stack. Read its borrowed string here and
    // activate the session from the next main-thread tick after it returns.
    // The native save stores counts by item. Its loader has finished
    // before the host hands us the local save string through op 53.
    drtrunk::Grid grid{};
    memcpy(&grid,(const void*)0x9e2280,sizeof(grid));
    if(drtrunk::restore(save,grid)){
        memcpy((void*)0x9e2280,&grid,sizeof(grid));
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TRUNK_LAYOUT"))log_line("test: restored trunk grid");
#endif
    }
    journal::load_campaign(save);
    memset(saved_characters_by_seat,0,sizeof(saved_characters_by_seat));
    for(const char *line=save;line&&*line;){
        unsigned long long owner=0;int id=0,end=0;
        if(!strncmp(line,"// dr2c-seat ",13)&&sscanf(line+13,"%20llu %3d%n",&owner,&id,&end)==2&&
           strchr("\r\n",line[13+end])&&id>0&&id<=255){
            for(int i=0;i<4;i++)if(owner&&seats[i].id==owner)saved_characters_by_seat[i]=id;
        }
        line=strchr(line,'\n');if(line)++line;
    }
    resume_pending=true;
}
static void activate_resumed_run(){
    using namespace mission;
    resume_pending=false;
    if(!lobby_id&&!party_active){
        read_team();
        if(std::any_of(road_team,road_team+8,alive_on_team))party_active=in_shared_run=true;
        return;
    }
    if(!hosting||!lobby_id||party_active)return;
    read_team();
    if(std::none_of(road_team,road_team+8,alive_on_team)){joinable(true);return;}
    memset(character,0,sizeof(character));
    for(int i=0;i<4;i++){
        int id=saved_characters_by_seat[i];
        if(alive_on_team(id)&&std::find(character,character+4,id)==character+4)character[i]=id;
    }
    assign_living();roster_started=true;
    for(int i=0;i<4;i++)if(seats[i].id){
        seats[i].character={};
        if(character[i]){
            const auto loaded=describe_world(FN(0x428ae0,uint8_t*,int)(character[i]));
            if(engine_valid(loaded))seats[i].character=loaded;
        }
    }
    party_active=in_shared_run=true;
    fair::decide();fair::begin_totals();fair::pool.frozen=true;push_roster();
    uint8_t activity=2;broadcast(Type::Activity,&activity,1);
}
static drmission::DepartureHold departure_hold;
static bool car_departure_hold(int action){
    if(!hosting||!lobby_id||!mission::active||!party_active)return false;
    const auto tick=*(const uint32_t*)0x7cba40;
    if(action==1){
        departure_hold.stay(mission::epoch,tick);
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_TEST_INTERACT_LOG"))log_line("test: stay latched");
#endif
        return true;
    }
    if(action!=0)return false;
    const bool blocked=departure_hold.suppress(mission::epoch,tick);
#ifdef DRTC_ROAD_BENCH
    static bool was_blocked;
    if(blocked!=was_blocked&&getenv("DRTC_TEST_INTERACT_LOG"))
        log_line(blocked?"test: drive hold suppressed":"test: new drive attempt");
    was_blocked=blocked;
#endif
    return blocked;
}
static bool mission_owned(int id){
    if(!hosting||!mission::active||!id)return false;
    for(int i=1;i<4;i++)if(seats[i].id&&mission::character[i]==id)return true;
    return false;
}
static void mission_reset(bool recovering){
    resume_pending=false;mission::death_fade_at=0;
    mission::active=false;mission::clear_view(recovering);mission::fx::reset_host();
    mission::arrival_light={};
    memset(mission::crew,0,sizeof(mission::crew));mission::next_crew=0;
    for(auto &p:peers)memset(p.last_crew,0,sizeof(p.last_crew));
    memset(mission::character,0,sizeof(mission::character));
    memset(mission::survivor,0,sizeof(mission::survivor));
    memset(mission::appearance,0,sizeof(mission::appearance));
    memset(mission::residents,0,sizeof(mission::residents));
    memset(mission::published_actors,0,sizeof(mission::published_actors));
    mission::switch_requested=false;mission::roster_started=false;mission::remote_living=-1;mission::host_takeover=0;
}
static void cycle_survivor(int seat){
    using namespace mission;
    auto team=road_team;int start=0;
    const int current=journal::solo()?*(int*)0x9e2238:character[seat];
    for(int i=0;i<8;i++)if(team[i]==current)start=i;
    for(int step=1;step<=8;step++){
        int id=team[(start+step)%8];if(!id)continue;
        bool taken=id==current;
        if(lobby_id)for(int i=0;i<4;i++)if(seats[i].id&&character[i]==id)taken=true;
        if(taken)continue;
        for(int n=1;n<=Capacity;n++){
            auto t=thing(n);
            if(field(t,0)!=n||t[2]!=1||*(int*)(t+0x148)!=id)continue;
            auto ch=FN(0x428ae0,uint8_t*,int)(id);
            if(*(int*)(ch+320)<=0)continue;
            if(!pet_bank_bodies(field(ch,0x96))){
                auto look=describe_world(ch);if(!look.name[0]||!engine_valid(look))continue;
            }
            if(journal::solo()){
                if(t[0x64]||ch[16]!=1||t[4]>=200||field(t,0x54)||crew_body(id)!=t)continue;
            }else{character[seat]=id;find_survivors();}
            if(!seat){
                *(uint8_t**)0x9e20e8=t;*(int*)0x9e2238=id;
                FN(0x4548f0,void,int)(t[4]);
                memcpy((void*)0xa10340,t+0x2c,2*sizeof(float));
            }
            return;
        }
    }
}
static bool mission_cycle_key(){
    using namespace mission;
    if(journal::solo()&&state()==0x4d1400&&journal::in_field()){
        auto t=journal::actor(0);
        if(t&&!field(t,0x54)){cycle_survivor(0);return true;}
        return false;
    }
    if(vote_showing()||!lobby_id)return false;
    if(hosting&&active&&state()==0x4d1400){if(survivor[0])cycle_survivor(0);return true;}
    if(!hosting&&state()==(int)(uintptr_t)guest_state){switch_requested=true;return true;}
    return false;
}
template<typename T> static T mission_value(const drnet::Packet &p){T v;memcpy(&v,p.body,sizeof(v));return v;}
template<class T,class Validate,class Play>
static bool receive_effects(const drnet::Packet &packet,drlight::ReplayWindow &seen,Validate valid,Play play){
    using Event=drnet::Cosmetic<T>;
    if(hosting||!packet.unreliable||!drnet::body_size_ok(packet.type,packet.size))return false;
    Event events[drnet::Repeats<T>::Limit]{};
    memcpy(events,packet.body,packet.size);
    const auto count=packet.size/sizeof(Event);
    for(size_t i=0;i<count;i++)
        if(!events[i].seq||(i&&events[i-1].seq>=events[i].seq)||!valid(events[i].value))return false;
    const auto &view=mission::replica.shown.header;
    for(size_t i=0;i<count;i++){
        const auto &v=events[i].value;
        if(v.epoch==view.epoch&&v.room==view.room&&seen.take(events[i].seq))play(v,events[i].seq);
    }
    return true;
}
static void reply_to_ballot(Peer &p,int seat,uint8_t press,[[maybe_unused]] uint32_t seq,[[maybe_unused]] bool queued){
    using namespace mission;
    if(!active||!party_active||!p.has_view||p.mission_epoch!=epoch||hold_since||
       p.input_barrier||p.repairing_scene||p.session.phase!=drnet::Phase::Ready)return;
    auto &a=anchors[seat];
    PlayerMotion reply=a.previous;
    const auto us=monotonic_us();
    const auto before=p.session.utx;
    if(ballot_decline(reply,unsigned(seat),epoch,published_tiles[seat].room,press,
                      a.last_sent_us,a.ballot_reply_us,us)){
        // One best-effort copy. The ordinary motion stream
        // still repeats the decision after the vote.
        a.ballot_reply_us=us;
        if(send_unreliable_motion(p,reply)&&p.session.utx!=before)a.previous=reply;
    }
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_VOTE_EDGE"))
        animlog::event(animlog::open(save_dir),us,queued?"ballot-queued":"ballot-decline",int(press),
                       int(seq),int(p.session.utx!=before));
#endif
}
static bool mission_receive(Peer &p,const drnet::Packet &packet,bool soft_dropped){
    using namespace mission;
    if((drnet::cosmetic_type(packet.type)||packet.type==Type::CombatFx||packet.type==Type::RoomPrefetch||packet.type==Type::LiveLight||packet.type==Type::LiveEmitters||packet.type==Type::BloodEvents) && (!game_mode || !installed || !party_active ||
       (!guest_on_road && !town_session)))return true; // Optional traffic may overtake the end of a mission.
    if(!game_mode||!installed)return false;
    if(packet.type==Type::LivingSeats){
        if(hosting||packet.body[0]>15||!party_active)return false;
        remote_living=packet.body[0];
        const int local=local_slot();
        if(local>=0&&local<4&&!(remote_living&(1<<local)))interrupt_control();
        return true;
    }
    if(packet.type==Type::FloatText)return receive_effects<drfloat::Text>(packet,p.seen_lines,
        [](const auto &v){return drfloat::valid(v);},[&](const auto &v,uint64_t seq){
            if(p.line_order.accept(v.id,seq))floats::receive(v);
        });
    if(packet.type==Type::PainGlyph)return receive_effects<drfloat::Glyph>(packet,p.seen_glyphs,
        [](const auto &v){return drfloat::valid(v);},[](const auto &v,uint64_t){floats::receive_glyph(v);});
    if(packet.type==Type::FireSmoke)return receive_effects<drfire::Smoke>(packet,p.seen_smoke,
        [](const auto &v){return drfire::valid(v);},[](const auto &v,uint64_t){receive_smoke(v);});
    if(packet.type==Type::MenuCommand||packet.type==Type::MenuState)return panel::receive(p,packet);
    if(packet.type==Type::MissionInput){
        (void)soft_dropped;
        if(!packet.unreliable||packet.useq>UINT32_MAX)return false;
        auto v=mission_value<InputState>(packet);
        if(!hosting||!valid_input_state(v,packet.useq)||(v.aim&&!dr_mouse_enabled())||!p.mission_epoch||v.epoch>p.mission_epoch)return false;
        // A late datagram from a finished stop must not reset the new
        // visit's counters, drive sample, input clock or queued presses.
        if(v.epoch!=p.mission_epoch||!active||!p.has_view||v.epoch!=epoch)return true;
        // A wheel total without a wheel is ignored, not trusted.
        if(!dr_wheel_available())v.wheel_total=int16_t(p.input_counters.epoch==v.epoch?p.input_counters.wheel:0);
        const int seat=int(&p-peers)+1;
        // Stale input (Protocol 24 Step 6): a packet later than 500 ms beyond the smallest delay seen, or the
        // first after a 500 ms gap, carries presses the player made too long ago to apply now.
        const uint64_t rx_ms=monotonic_ms();
        p.hiccup.confirm_frame(v.scene_ack);
        const int32_t late_ms=p.input_age.observe(v.sent_ms,rx_ms);
        const bool stale=stale_input(p.input_counters.epoch,v.epoch,p.input_rx_ms,rx_ms,late_ms);
        p.input_rx_ms=rx_ms;
        const DoorIntent previous_door=p.pending_door;const uint32_t previous_ack=p.door_ack;
        p.pending_door={};
        if(active&&alive_on_team(character[seat])&&p.has_view&&v.epoch==epoch&&!vote_showing()&&panel::in_mission()&&!(panel::view.opened&(1u<<seat))&&!npcdlg::seat_viewing(seat)){
            // During a hold or a reconnect barrier presses are discarded (the baselines still advance).
            const bool held_back=hold_since||p.input_barrier;
            uint8_t drop_mask=held_back?uint8_t((1u<<PressKinds)-1):0;
            if(stale&&!held_back){
                // Attack and Special presses are discarded (baselines advance); Use, Tab and the wheel apply.
                drop_mask|=StaleDropMask;
                v.held=stale_held(v.held,p.latch.input.epoch==v.epoch?p.latch.input.buttons:0);
            }
            const uint8_t before_attack=p.input_counters.epoch==v.epoch?p.input_counters.presses[PressAttack]:0;
            p.latch.receive(v,p.input_counters,drop_mask,held_back,uint32_t(packet.useq),p.direction_sequence);
            if(const uint8_t id=p.latch.take_dropped_attack()){p.eval_attack_seq=0;p.last_attack_ack=id;p.last_attack_accepted=false;
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                    held_back?"edge-barrier":stale?"edge-stale":"edge-overflow",((seat+1)<<8)|id,epoch,0);
#endif
            }
            // Door taps and explicit attack edges need the direction from this packet.
            if(stale||held_back)p.playback={};
            else if(v.door.id||previous_door.id||v.presses[PressAttack]!=before_attack)
                p.playback.bypass(v,uint32_t(packet.useq));
            else{
                const auto added=p.playback.receive(v,uint32_t(packet.useq),p.direction_sequence);
                if(animlog::enabled())animlog::event(animlog::open(save_dir),rx_ms*1000,"input-buffer",added,p.playback.count,seat);
            }
            p.seen_delay_ms=stale||held_back?0:std::min(200u,std::min(200u,p.heartbeat_rtt_ms)+
                unsigned(std::max(0,late_ms))+v.delay_ms);
            if(!stale && !held_back){
                p.door_tap.replace(previous_door,previous_ack,p.input.x,p.input.y,p.input_useq,p.applied_input,
                                   v.door,p.latch.input.x,p.latch.input.y);
                p.pending_door=v.door;p.door_ack=v.scene_ack;
            }else p.door_tap={};
            p.input=p.latch.input;
            p.input_at=GetTickCount64();
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"input-arrive",v.epoch,uint32_t(packet.useq),seat);
#endif
            p.input_useq=uint32_t(packet.useq); // acknowledged in PlayerMotion once a tick applies it
            p.accelerator={};
            if(v.drive&&!held_back&&!stale&&!p.repairing_scene){
                const auto rider=survivor[seat];
                const unsigned id=rider?field(rider,0x54):0;
                if(id&&id<=Capacity)
                    p.accelerator.receive(v.drive,p.input_at,epoch,id,life[id],character[seat]);
                car_menu_pick(seat,v.drive,true);
            }
        }else{
            p.accelerator={};
            p.playback={};p.seen_delay_ms=0;p.door_tap={};
            uint8_t d[PressKinds];int wheel=0;
            p.input_counters.take(v,d,wheel);
            if(d[PressAttack]&&v.attack_seq){
                p.eval_attack_seq=0;p.last_attack_ack=v.attack_seq;p.last_attack_accepted=false;
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "edge-blocked",((seat+1)<<8)|v.attack_seq,epoch,
                (!active?1:0)|(!alive_on_team(character[seat])?2:0)|(!p.has_view?4:0)|
                (v.epoch!=epoch?8:0)|(vote_showing()?16:0)|(!panel::in_mission()?32:0)|
                ((panel::view.opened&(1u<<seat))?64:0)|(npcdlg::seat_viewing(seat)?128:0));
#endif
                if(vote_showing()&&v.epoch==epoch){
                    // A more recent blocked edge already supersedes the
                    // unpolled one. Never publish the older id afterward.
                    p.latch.cancel_ballot_queue(p.input);
                    p.attack_wait={};
                    reply_to_ballot(p,seat,v.attack_seq,uint32_t(packet.useq),false);
                }
            }
        }
        return true;
    }
    if(hosting||!party_active||(!guest_on_road&&!town_session))return false;
    // Location terrain (Protocol 27). Records of an older location are dropped; malformed ones close the peer.
    if(drnet::terrain_type(packet.type)){
        const uint32_t record_epoch=drnet::rd32(packet.body);
        if(p.mission_epoch&&record_epoch<p.mission_epoch)return record_epoch!=0;
        if(packet.type==Type::RoomTint){
            const auto sample=mission_value<drlight::RoomTint>(packet);
            if(!terrain_cache.set_tint(sample))return false;
            if(sample.epoch>terrain_cache.epoch)arrival_light.remember(sample,GetTickCount64());
            return true;
        }
        if(packet.type==Type::RoomSigns){
            const auto sign=mission_value<drtile::Sign>(packet);
            const bool ok=terrain_cache.set_sign(sign);
            return ok;
        }
        if(packet.type==Type::StaticLight){
            const auto f=mission_value<drlight::StaticFragment>(packet);
            if(!f.epoch||f.room>=TerrainRooms)return false;
            if(f.epoch!=terrain_cache.epoch||!terrain_cache.ready(f.room))return true;
            auto& room=terrain_cache.rooms[f.room];
            return room.lights.accept(f,uint32_t(room.width)*room.height,room.digest);
        }
        if(packet.type==Type::TerrainHead){
            const auto h=mission_value<TerrainHead>(packet);
            door_windows.invalidate(h.room);
            return terrain_cache.head(h);
        }
        if(packet.type==Type::TerrainDict)return terrain_cache.dict(mission_value<TerrainDict>(packet),sprites());
        if(packet.type==Type::TerrainLinks){
            const auto table=mission_value<TerrainLinks>(packet);
            if(!terrain_cache.accept_links(table))return false;
            return true;
        }
        const auto u=mission_value<TerrainRuns>(packet);
        const unsigned before=terrain_cache.completed;
        if(!terrain_cache.runs(u))return false;
        (void)before;
        return true;
    }
    if(packet.type==Type::CombatFx){
        drfx::Frame f{};
        if(packet.size>sizeof(f))return false;
        memcpy(&f,packet.body,packet.size);
        if(!drfx::valid(f,packet.size,sprites()))return false;
        const auto &view=replica.shown.header;
        const auto &dest=replica.staging.header;
        const bool shown=f.epoch==view.epoch&&f.room==view.room;
        const bool prefix=!shown&&drfx::in_prefix(f,dest.epoch,dest.room,dest.tick,
            replica.preview_ready()&&dest.seat==local_slot()&&!dest.spectator&&!hold_since&&!p.repairing_scene);
        if(prefix&&fx::prefix_frame!=dest.number){fx::prefix.reset();fx::prefix_frame=dest.number;}
        const bool ok=shown||prefix;
        [[maybe_unused]] const bool accepted=ok&&(prefix?fx::prefix:fx::buffer).push(f,monotonic_ms());
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())if(auto *log=animlog::open(save_dir))
            fprintf(log,"X,G,%llu,%u,%u,%u,%u,%u,%u,%u,%d\n",(unsigned long long)monotonic_us(),
                    f.epoch,f.room,f.seq,f.tick,f.part,f.parts,f.count,accepted?1:ok?0:-1);
        if(accepted&&f.count&&animlog::enabled())if(auto *log=animlog::open(save_dir)){
            for(unsigned j=0;j<f.count;++j)fprintf(log,"W,%u,%u,%u,%u,%u,%u\n",
                f.epoch,f.room,f.seq,f.tick,f.sprites[j].event,f.sprites[j].kind);
        }
#endif
        if(animlog::enabled()&&f.count)animlog::event(animlog::open(save_dir),monotonic_us(),"combat-fx-recv",f.room,f.count,ok?1:0);
        return true;
    }
    if(packet.type==Type::BloodEvents){
        drblood::Events e{};
        if(packet.size>sizeof(e))return false;
        memcpy(&e,packet.body,packet.size);
        if(!drblood::valid(e,packet.size))return false;
        const auto& view=replica.shown.header;
        // Blood of another room or an older location is cosmetic and dropped.
        if(e.epoch==view.epoch&&e.room==view.room)blood_play(e);
        return true;
    }
    if(packet.type==Type::LiveLight||packet.type==Type::LiveEmitters){
        const auto& view=replica.shown.header;
        if(packet.type==Type::LiveLight){
            drlight::Fragment f{};memcpy(&f,packet.body,packet.size);
            if(packet.size!=offsetof(drlight::Fragment,cells)+f.count*sizeof(drlight::Cell))return false;
            bool progressed=false;
            const bool ok=live_grid.accept(f,view.epoch,view.room,&progressed);
            if(progressed)live_activity.grid_ms=GetTickCount64();
            return ok;
        }
        drlight::Emitters e{};memcpy(&e,packet.body,packet.size);
        if(packet.size!=offsetof(drlight::Emitters,lights)+e.count*sizeof(drlight::Emitter)||!drlight::valid(e))return false;
        if(e.epoch==view.epoch&&e.room==view.room&&(live_emitters.epoch!=e.epoch||live_emitters.room!=e.room||e.seq>live_emitters.seq)){
            live_emitters=e;live_activity.emitters_ms=GetTickCount64();
        }
        return true;
    }
    if(packet.type==Type::RoomPrefetch){
        auto patch=mission_value<RoomPatch>(packet);
        if(!patch_valid(patch,sprites()))return false;
        if(!hold_since && !p.repairing_scene && replica_control() && visit_frame && patch.ticket>=visit_frame && patch_owner(replica.shown,patch)){
            p.patch_slot.patch=patch;p.patch_slot.at=monotonic_ms();
        }
        return true;
    }
    if(packet.type==Type::Resident){
        Resident r{};r.epoch=drnet::rd32(packet.body);r.generation=drnet::rd32(packet.body+4);
        uint16_t id;memcpy(&id,packet.body+8,2);memcpy(&r.look,packet.body+10,sizeof(r.look));
        if(!id||id>Capacity||!r.epoch||r.epoch<p.mission_epoch||!r.generation||
           !r.look.name[0]||!engine_valid(r.look))return false;
        residents[id]=r;invalidate_char_cache();return true;
    }
    if(packet.type==Type::CrewEntry)return receive_crew(mission_value<CrewEntry>(packet));
    if(packet.type==Type::Appearance){
        unsigned seat=packet.body[0];Character look{};
        memcpy(&look,packet.body+1,sizeof(look));
        if(seat>=4||!seats[seat].id||!look.name[0]||!drnet::valid_character(look)||!engine_valid(look))return false;
        appearance[seat]=look;invalidate_char_cache();return true;
    }
    if(packet.type==Type::MissionEnd){
        if(mission_value<uint32_t>(packet)!=p.mission_epoch)return false;
        if(ending.hold){ending.pending=true;return true;} // the game-over screen draws this view until it's left
        clear_view();return true;
    }
    if(packet.type==Type::PlayerMotion){
        auto m=mission_value<PlayerMotion>(packet);
        if(!valid_motion_wire(m)||m.input_ack>p.session.utx)return false;
        if(m.input_ack&&session_metrics::enabled())
            session_metrics::sample(monotonic_us(),"input-echo",m.epoch,m.input_ack,0);
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled()&&m.input_ack){
            static uint32_t last,ep;
            if(last!=m.input_ack||ep!=m.epoch){
                last=m.input_ack;ep=m.epoch;
                animlog::event(animlog::open(save_dir),monotonic_us(),"input-echo",m.epoch,m.input_ack,m.frame);
            }
        }
#endif

        if(!own_motion_matches(m,unsigned(local_slot())))return false; // own block only for this seat, at its position
        for(int i=0;i<4;i++)if(m.weapon[i]&&m.weapon[i]>=unsigned(weapon_limit))return false;
        if(replica_control())room_wait.observe(replica.shown.header,unsigned(local_slot()),m.epoch,m.frame,m.room,
                                               (m.own.flags&OwnPresent)!=0,monotonic_ms());
        const uint64_t arrived=monotonic_ms();
        drnet::DoorProof proof{};
        const bool proved=packet.size==sizeof(m)+sizeof(proof);
        if(proved)memcpy(&proof,packet.body+sizeof(m),sizeof(proof));
        if(replica_control() && m.frame>=room_wait.last_frame && m.epoch==replica.shown.header.epoch){
            // The destination window from the terrain cache, drawn only if it is exactly what the host published.
            const unsigned seat=unsigned(local_slot());
            if(proved && proof.frame && room_wait.covered(replica.shown.header,arrived) && m.room==room_wait.destination &&
               m.frame>=proof.frame && proof.frame>visit_frame && seat<4 && (m.own.flags&OwnPresent) && (m.mask&(1u<<seat)) &&
               terrain_cache.epoch==m.epoch && terrain_cache.ready(m.room)){
                const Actor *self=nullptr;
                for(unsigned i=0;i<replica.shown.header.count;++i){
                    const auto &a=replica.shown.actors[i];
                    if(a.kind==1&&a.seat==seat){self=&a;break;}
                }
                if(self && cache_ticket!=proof.frame){
                    const auto &r=terrain_cache.rooms[m.room];
                    auto &c=cache_scene;c.header={};
                    c.header.epoch=m.epoch;c.header.room=m.room;c.header.seat=uint8_t(seat);c.header.count=1;
                    c.header.left=proof.left;c.header.top=proof.top;c.header.room_columns=r.width;c.header.room_rows=r.height;
                    const bool same=terrain_cache.window(m.room,r.width,r.height,proof.left,proof.top,c.tiles) &&
                                    window_digest(m.room,r.width,r.height,proof.left,proof.top,c.tiles)==proof.digest;
                    cache_ticket=same?proof.frame:0;
                    if(same)c.actors[0]=*self;
                }
            }
            // The proof rides only the first motion packets; later ones keep moving the cached hero.
            if(cache_ticket && seat<4 && (m.own.flags&OwnPresent) && room_wait.covered(replica.shown.header,arrived) &&
               cache_scene.header.epoch==m.epoch && cache_scene.header.room==m.room && m.room==room_wait.destination){
                auto &hero=cache_scene.actors[0];const auto &pos=m.positions[seat];
                cache_scene.header.number=m.frame;
                hero.room=m.room;hero.x=pos.x;hero.y=pos.y;hero.z=pos.z;
                hero.step=m.anim[seat]>>1;hero.facing=m.anim[seat]&1;hero.weapon=m.weapon[seat];
            }
            const auto &patch=p.patch_slot.patch;
            const auto ticket=proved?proof.patch_ticket:0;
            if(room_wait.covered(replica.shown.header,arrived) && m.room==room_wait.destination &&
               patch_arrived(p.patch_slot,replica.shown,visit_frame,m,ticket,arrived)){
                if(draw_ticket!=ticket){
                    patch_scene.header={};patch_scene.header.epoch=m.epoch;patch_scene.header.room=m.room;
                    patch_scene.header.seat=patch.seat;patch_scene.header.count=1;
                    patch_scene.header.left=patch.left;patch_scene.header.top=patch.top;
                    patch_scene.header.room_columns=patch.width;patch_scene.header.room_rows=patch.height;
                    for(int y=0;y<PatchSide;++y)memcpy(patch_scene.tiles[y].sprite,patch.sprite[y],sizeof(patch.sprite[y]));
                    patch_scene.actors[0]=*patch_owner(replica.shown,patch);
                }
                draw_ticket=ticket;patch_scene.header.number=m.frame;
                auto &hero=patch_scene.actors[0];const auto &pos=m.positions[patch.seat];
                hero.room=m.room;hero.x=pos.x;hero.y=pos.y;hero.z=pos.z;
                hero.step=m.anim[patch.seat]>>1;hero.facing=m.anim[patch.seat]&1;hero.weapon=m.weapon[patch.seat];
            }else draw_ticket=0;
        }
        process_speculative_motion(m,proved,proof,monotonic_us());
        if(!motion_applicable(m,replica))return true; // Drop stale epoch/room/frame motion harmlessly.
        visible_motion=m;
        const uint64_t now_us=monotonic_us();
        record_motion_arrival(now_us);
        const uint64_t now_ms=now_us/1000ull;
        const unsigned my_seat=replica.shown.header.seat;
        // Rebase the own prediction on the host's state and replay the inputs it has not applied yet.
        const Actor *self=nullptr;
        {
            if(my_seat<4&&my_seat==unsigned(local_slot())&&!replica.shown.header.spectator)
                for(int i=0;i<replica.shown.header.count;i++){
                    const auto &a=replica.shown.actors[i];
                    if(a.kind==1&&a.seat==my_seat&&a.room==m.room){self=&a;break;}
                }
            if(self&&predicted_attack.id&&(predicted_attack.id!=self->id||
               predicted_attack.generation!=self->generation))interrupt_control();
            carrier_history.observe(m,self,now_us);
            if(self&&own_predicting()&&(m.own.flags&OwnPresent)&&!(m.own.flags&OwnUnsupported)){
                const unsigned snaps=own_prediction.snaps;
#ifdef DRTC_ROAD_BENCH
                const auto prior_state=own_prediction.state;
                tracing_entry=animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ENTRY_REPLAY");
                const bool vote_reference=tracing_entry&&getenv("DRTC_TEST_VOTE_REBASE");
                const bool batch_reference=vote_reference||(tracing_entry&&getenv("DRTC_TEST_ENTRY_BATCH"));
                if(tracing_entry&&(!own_prediction.valid||entry_reference.legacy_entry==batch_reference||
                    entry_reference.last_anchor_us!=own_prediction.last_anchor_us||
                    entry_reference.steps!=own_prediction.steps||entry_reference.epoch!=own_prediction.epoch||
                    entry_reference.room!=own_prediction.room)){
                    entry_reference=own_prediction;
                    entry_reference.legacy_entry=!batch_reference;
                    entry_reference.legacy_recovery=batch_reference&&!vote_reference;
                }
                if(!own_prediction.pause_lead.limit)tracing_pause=false;
                if(!tracing_pause&&m.actions[my_seat].pause&&animlog::enabled()&&getenv("DRTC_FAKE_STEAM")){
                    pause_reference=own_prediction;
                    pause_reference.unbounded_replay=true;
                    tracing_pause=true;
                }
#endif
                const float err=own_prediction.reconcile(replica.shown,*self,MoveState{m.own.x,m.own.y,m.own.vx,m.own.vy},
                                                         prediction_params(m.own),m.input_ack,now_us,
                                                         int64_t(m.own.ticks),(m.attack_state[my_seat]&2u)!=0,m.tick,
                                                         m.actions[my_seat].ticks,m.actions[my_seat].pause);
                if(session_metrics::enabled()&&err>=0.f)
                    session_metrics::sample(now_us,"own-reconcile",unsigned(std::lround(err*100.f)),own_prediction.snaps,own_prediction.corrections);
                if(animlog::enabled()&&err>=0.f)
                    animlog::event(animlog::open(save_dir),now_us,"own-reconcile",int(std::lround(err*100.f)),int(own_prediction.snaps),int(own_prediction.corrections));
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled()&&err>=0.f)
                    animlog::event(animlog::open(save_dir),now_us,"replay-contacts",int(own_prediction.replay_contacts),
                        int(own_prediction.last_slip),int(std::lround(own_prediction.replay_delta*100.f)));
                if(tracing_entry){
                    const float prior=entry_reference.reconcile(replica.shown,*self,
                        MoveState{m.own.x,m.own.y,m.own.vx,m.own.vy},prediction_params(m.own),m.input_ack,now_us,
                        int64_t(m.own.ticks),(m.attack_state[my_seat]&2u)!=0,m.tick,
                        m.actions[my_seat].ticks,m.actions[my_seat].pause);
                    const auto &o=own_prediction;
                    if(batch_reference)
                        animlog::event(animlog::open(save_dir),now_us,"entry-batch",int(entry_reference.entry_hold.limit),
                                       int(o.entry_hold.limit),int(o.entry_hold.deferred));
                    if(auto log=animlog::open(save_dir))
                        fprintf(log,"IM,L,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%u,%u\n",
                            (unsigned long long)now_us,m.epoch,my_seat,unsigned(m.room),unsigned(self->id),
                            unsigned(self->generation),m.tick,unsigned(m.own.ticks),m.input_ack,
                            o.entry_hold.limit,unsigned(o.entry_hold.stopped),unsigned(o.count),prior,err,
                            entry_reference.snaps,o.snaps);
                }
                if(tracing_pause){
                    const auto &o=own_prediction;
                    const float old=pause_reference.reconcile(replica.shown,*self,
                        MoveState{m.own.x,m.own.y,m.own.vx,m.own.vy},prediction_params(m.own),m.input_ack,now_us,
                        int64_t(m.own.ticks),(m.attack_state[my_seat]&2u)!=0,m.tick,
                        m.actions[my_seat].ticks,m.actions[my_seat].pause);
                    if(auto log=animlog::open(save_dir))
                        fprintf(log,"IM,P,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f\n",
                            (unsigned long long)now_us,m.epoch,my_seat,unsigned(m.room),unsigned(self->id),
                            unsigned(self->generation),m.tick,unsigned(m.own.ticks),m.input_ack,
                            o.pause_lead.limit,o.held_steps,old,err,pause_reference.replay_delta,o.replay_delta);
                    if(!o.pause_lead.limit||old<0||err<0)tracing_pause=false;
                }
                if(animlog::enabled()&&err>=0.f&&getenv("DRTC_FAKE_STEAM"))
                    if(auto log=animlog::open(save_dir)){
                        const auto &o=own_prediction;
                        fprintf(log,"IM,G,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%.4f,%.4f,%.4f,%.4f,%u,%.4f,%.4f,%.4f,%.4f\n",
                            (unsigned long long)now_us,m.epoch,my_seat,unsigned(m.room),unsigned(self->id),
                            unsigned(self->generation),m.tick,unsigned(m.own.ticks),m.input_ack,
                            o.acked_step,o.steps,unsigned(o.count),int(o.last_slip),o.state.x,o.state.y,
                            err,o.replay_delta,o.replay_contacts,prior_state.x,prior_state.y,o.state.vx,o.state.vy);
                        trace_blockers(log,now_us,m,my_seat,replica.shown.actors,replica.shown.header.count,
                                       replica.shown.header.tick,false);
                    }
#endif
                (void)err;(void)snaps;
            }else own_prediction.reset();
        }
        if(!replica.shown.header.spectator&&my_seat<4&&(m.mask&(1u<<my_seat))){
            if(self&&!vote_showing()&&(m.own.flags&OwnPresent))
                vote_return.observe(now_us,m.epoch,m.room,uint8_t(my_seat),self->id,self->generation,
                                    m.own.ticks,m.input_ack);
            const uint8_t ack=m.attack_ack[my_seat];
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&
               (getenv("DRTC_TEST_ENTRY_PRESS")||getenv("DRTC_TEST_VOTE_EDGE"))){
                static uint8_t seen_ack;
                if(ack&&ack!=seen_ack)
                    animlog::event(animlog::open(save_dir),now_us,"entry-answer",ack,
                        int((m.attack_state[my_seat]&4u)!=0),int(m.own.ticks));
                seen_ack=ack;
            }
#endif
            auto &seen=predicted_attack.observed;
            seen={};
            if(self&&!(m.attack_state[my_seat]&8u)&&m.actions[my_seat].ticks){
                seen={m.epoch,self->id,self->generation,m.weapon[my_seat],m.room,
                      m.actions[my_seat].ticks,ack,now_ms};
            }
            feedback.interaction.acknowledge(m.epoch,m.room,m.input_ack,now_ms);
            feedback.observe(m.epoch,self?self->id:0,self?self->generation:0,ack,
                (m.attack_state[my_seat]&4u)!=0,now_ms,[&](const auto &event,auto result){
                    if(result==ActionFeedback::Expired&&event.press==predicted_attack.active_seq){
                        predicted_attack.active_seq=0;
                        predicted_attack.started_ms=0;
                    }
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled())animlog::event(animlog::open(save_dir),now_us,"action-close",
                        int(event.number),int(result),int(event.press));
#endif
                });
            if(m.attack_state[my_seat]&AttackHitPause)guest_camera_rumble.hit(ack);
            // Contact is usually many packets later than the press acknowledgement.
            if(ack&&ack==predicted_attack.active_seq&&(m.attack_state[my_seat]&4u)&&
               m.actions[my_seat].pause&&!predicted_attack.held&&
               predicted_attack.clock.shown<14.&&predicted_attack.weapon==m.weapon[my_seat]){
                predicted_attack.held=guestanim::HitPauseTicks;
                predicted_attack.cooldown_until_ms+=uint64_t(guestanim::HitPauseTicks*guestanim::TickMs+.5);
            }
            if(ack&&ack!=predicted_attack.last_acked_seq){
                predicted_attack.last_acked_seq=ack;
                const bool accepted=(m.attack_state[my_seat]&4u)!=0;
                if(!accepted){
                    if(predicted_attack.active_seq==ack||predicted_attack.last_started_seq==ack){
                        predicted_attack.active_seq=0;predicted_attack.started_ms=0;predicted_attack.cooldown_until_ms=0;
                        ++predicted_swings_cancelled;
                    }
                }else{
                    ++predicted_swings_confirmed;
                }
            }
        }
        for(unsigned s=0;s<4;s++)if((m.mask&(1u<<s))&&s!=replica.shown.header.seat){
            const PlayerAnim anim{m.anim[s],m.weapon[s],m.attack_state[s],m.wield[s],m.actions[s]};
            remote_player_interp.push(m.epoch,m.room,s,m.positions[s].x,m.positions[s].y,m.positions[s].z,now_ms,m.tick,true,&anim);
        }
        if(m.arrival_car.id&&replica.shown.header.arrival_camera.active()&&remote_interp_enabled&&
           remote_interpolation.push_motion(m.epoch,m.room,m.frame,m.arrival_car,now_ms,true)){
            const auto generation=remote_interpolation.entries[m.arrival_car.id].generation;
            remote_interpolation.arrival_wheels.push(m.epoch,generation,m.arrival_car,m.arrival_wheels,now_ms);
        }
        // The host lists every survivor still in this room. A teammate in the committed scene that this
        // newer motion omits has left (through a door, or is gone): stop drawing it at its last pose.
        for(int i=0;i<replica.shown.header.count;i++){
            const auto &a=replica.shown.actors[i];
            if(a.kind==1&&a.room==m.room&&a.seat<4&&a.seat!=my_seat&&!(m.mask&(1u<<a.seat))){
                remote_player_interp.absent(m.epoch,m.room,a.seat,m.frame);
            }
        }
        return true;
    }
    if(packet.type==Type::ActorMotion){
        if(hosting||packet.size<ActorMotionHeader||packet.size>sizeof(ActorMotion))return false;
        ActorMotion m{};memcpy(&m,packet.body,packet.size);
        if(!valid_actor_motion(m,packet.size))return false;
        const auto &sh=replica.shown.header;
        // Another epoch, room or an older frame than the committed scene: harmless, dropped.
        if(!sh.number||m.epoch!=sh.epoch||m.room!=sh.room||m.frame<sh.number||!remote_interp_enabled)return true;
        const uint64_t now_ms=monotonic_ms();
        const auto stamp=remote_interpolation.timestamp(m.tick,now_ms);
        for(unsigned i=0;i<m.count;i++)remote_interpolation.push_motion(m.epoch,m.room,m.frame,m.poses[i],stamp);
        return true;
    }
    auto finish_replica_commit=[&](uint32_t previous_epoch){
        if(replica.pending)return;
        const uint64_t now_ms=monotonic_ms();
        record_scene_rate(now_ms);
        scene_received_us=monotonic_us();
        const auto &sh=replica.shown;
        // Observe every completed scene, even when a burst commits several between renders.
        // Never read staging actors or use the previous room's phase after a visit change.
        if(visit_epoch!=sh.header.epoch||visit_room!=sh.header.room){
            committed_tick_ms=committed_attack_ms=0;
            if(fx::prefix_frame==sh.header.number&&fx::prefix.epoch==sh.header.epoch&&fx::prefix.room==sh.header.room)
                fx::buffer=fx::prefix;
            else {fx::buffer.reset();fx::emitters.reset();}
        }
        fx::prefix.reset();fx::prefix_frame=0;
        committed_attack_ms=std::max(committed_attack_ms,pending_attack_ms);
        committed_tick_ms=std::max(committed_tick_ms,pending_tick_ms);
        for(int i=0;i<sh.header.count;++i){
            const auto &a=sh.actors[i];
            if(a.kind!=2||!a.id||a.id>Capacity)continue;
            auto &c=actor_clock(a,sh.header.epoch);
            // Committed off-room rows are validated too. Feed their own clock
            // before a door is crossed, without importing another room's poses.
            const bool visiting=a.room==sh.header.room;
            const double sample=visiting?committed_tick_ms:committed_attack_ms;
            c.attack.host_sample(a.weapon,a.aim_angle,a.action.serial,sh.header.tick-a.action.start,sample);
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())c.arrival_attack.observe(a.weapon,committed_attack_ms,a.aim_angle);
#endif
        }
        room_wait.commit(sh.header);
        commit_speculation(sh,monotonic_us());
        if(visit_epoch!=sh.header.epoch || visit_room!=sh.header.room || !visit_frame || sh.header.spectator){
            visit_epoch=sh.header.epoch;visit_room=sh.header.room;visit_frame=sh.header.number;
            draw_ticket=0;cache_ticket=0;p.patch_slot.patch={};
        }
        if(art_epoch!=sh.header.epoch){changed_tile_art.clear();art_epoch=sh.header.epoch;}
        if(pending_art_count && pending_tile_art.frame.number==sh.header.number &&
           pending_tile_art.frame.epoch==sh.header.epoch && pending_tile_art.frame.room==sh.header.room){
            for(unsigned i=0;i<pending_art_count;++i){
                const auto& e=pending_tile_art.edits[i];
                const int x=sh.header.left+e.col,y=sh.header.top+e.row;
                const auto key=art_key(sh.header.room,x,y);
                const auto* baseline=terrain_cache.rooms[sh.header.room].cell(x,y);
                if(baseline&&!memcmp(&baseline->art,&e.art,sizeof(e.art)))changed_tile_art.erase(key);
                else changed_tile_art[key]=e.art;
            }
            pending_art_count=0;
        }
        door_windows.invalidate(sh.header.room);
        terrain_cache.write_back(sh.header,sh.tiles);
        const Actor *walker=nullptr;
        for(unsigned i=0;i<sh.header.count;i++){
            const auto &a=sh.actors[i];
            if(a.room==sh.header.room&&a.kind==1&&a.seat==sh.header.seat){walker=&a;break;}
        }
        door_windows.warm(terrain_cache,sh.header,walker,last_input.x,last_input.y);
        if(visible_motion.epoch!=sh.header.epoch||visible_motion.room!=sh.header.room||visible_motion.frame<sh.header.number){
            for(int i=0;i<sh.header.count;i++){
                const auto &act=sh.actors[i];
                if(act.kind==1&&act.room==sh.header.room&&act.seat!=sh.header.seat){
                    const PlayerAnim anim{uint8_t((act.facing?1u:0u)|(std::min<unsigned>(act.step,2)<<1)),act.weapon,uint8_t((act.swing_ticks?AttackSwinging:0)|(act.hit_pause?AttackHitPause:0)),act.wield,{act.action,act.aim_angle,act.swing_ticks,act.hit_pause}};
                    remote_player_interp.push(sh.header.epoch,sh.header.room,act.seat,act.x,act.y,act.z,now_ms,sh.header.tick,false,&anim);
                }
            }
        }
        // Native title/road effects can still be active when the first complete
        // scene takes over. Stop those voices once, preserving local music and volume.
        if(sh.header.epoch!=previous_epoch){
            FN(0x409160,int,const void*)(nullptr);
        }
    };
    if(packet.type==Type::MissionFrame){
        auto h=mission_value<Frame>(packet);
        if(!replica.shown.header.number)refresh_road_roster(true);
        if(!h.epoch||(p.mission_epoch&&h.epoch<p.mission_epoch))return false;
        const auto previous_epoch=replica.shown.header.epoch;
        const bool room_or_epoch_changed=(h.epoch!=replica.shown.header.epoch||h.room!=replica.shown.header.room);
        const size_t art_count=(packet.size-sizeof(Frame))/sizeof(ArtEdit);
        ArtFrame art_packet{};
        if(packet.size>sizeof(art_packet))return false;
        memcpy(&art_packet,packet.body,packet.size);
        if(!valid_art_edits(h,art_packet.edits,unsigned(art_count),sprites()))return false;
        if(art_epoch==h.epoch && art_count && changed_tile_art.size()+art_count>TerrainCacheTiles)return false;
        if(h.input_ack>p.session.utx||!replica.begin(h,local_slot()))return false;
        const double arrival=double(monotonic_us())/1000.;
        const double phase=room_or_epoch_changed||!remote_interpolation.base_ms||
            remote_interpolation.epoch!=h.epoch||remote_interpolation.room!=h.room?0.:remote_interpolation.phase_ms;
        pending_tick_ms=room_or_epoch_changed?arrival:remote_interpolation.scene_time(h,arrival);
        pending_attack_ms=guestanim::attack_sample_ms(arrival,phase,peers[0].heartbeat_rtt_ms>2*guestanim::TickMs);
        pending_tile_art=art_packet;pending_art_count=unsigned(art_count);
        // A validated reliable frame identifies the recipient and room even if actor motion arrives first.
        if(h.spectator)room_wait={};
        else if(replica_control())room_wait.observe(replica.shown.header,unsigned(local_slot()),h.epoch,h.number,h.room,
                                                   h.seat==unsigned(local_slot()),monotonic_ms());
        if(room_or_epoch_changed)invalidate_char_cache();
        p.mission_epoch=h.epoch;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionTiles){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.tile(mission_value<TileRow>(packet),sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionTileCol){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.col(mission_value<TileCol>(packet),sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionActorRemovals){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.removals(mission_value<ActorRemovals>(packet)))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionActors){
        auto a=mission_value<Actors>(packet);if(a.count>Batch)return false;
        for(int i=0;i<a.count;i++){
            auto &v=a.values[i];
            if((v.kind==1||v.kind==4)&&v.upper&&!pet_valid(v.upper,v.visual))return false;
            if(v.weapon&&v.weapon>=unsigned(weapon_limit))return false;
        }
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.actors(a,sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    return false;
}
static void mission_tick(){
    using namespace mission;
#ifdef DRTC_ROAD_BENCH
    // The last host frame can be followed by a long vote or a load. Keep
    // draining the QA trace even when the simulation stops producing rows.
    if(animlog::enabled())animlog::flush(animlog::open(save_dir),monotonic_us());
#endif
    if(dr_wheel_available()&&at_title())dr_migrate_weapon_bindings();
    bool local_raid=dr_wheel_available()&&local_weapon_control()&&dr_local_mouse_raid();
    if(local_raid||replica_control()){
        dr_poll_weapon_keys();
        if(local_raid)cycle_weapon(lobby_id?survivor[0]:FN(0x45bdf0,uint8_t*,int)(0),dr_take_weapon_steps());
    }else dr_clear_mouse_buttons();
    if(!installed||!lobby_id||run_ending)return;
    if(vote_showing()){
        if(hosting&&active&&party_active){
            for(int seat=1;seat<4;++seat){
                auto &p=peers[seat-1];
                if(!p.has_view||p.mission_epoch!=epoch||p.input.epoch!=epoch)continue;
                if(const auto press=p.latch.cancel_ballot_queue(p.input)){
                    p.attack_wait={};
                    p.eval_attack_seq=0;p.last_attack_ack=press;p.last_attack_accepted=false;
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                "edge-vote",((seat+1)<<8)|press,epoch,0);
#endif
                    reply_to_ballot(p,seat,press,p.input_useq,true);
                }
            }
        }
        const auto &h=replica.shown.header;
        if(!hosting&&h.number&&!h.spectator&&party_active){
            const auto now_us=monotonic_us();
            vote_return.pause(now_us,h.epoch,h.room,h.seat);
#ifdef DRTC_ROAD_BENCH
            if(tracing_entry){
                if(!getenv("DRTC_TEST_VOTE_REBASE"))entry_reference.pause_for_vote();
                else if(!own_prediction.awaiting_vote_pose&&own_prediction.count){
                    const auto &o=own_prediction;
                    const auto &last=o.ring[(o.head+o.count-1)%OwnPrediction::Ring];
                    animlog::event(animlog::open(save_dir),now_us,"vote-rebase",int(o.count),int(o.steps),int(last.seq));
                }
            }
            tracing_pause=false;
#endif
            own_prediction.pause_for_vote();
        }
        return;
    }
    uint64_t now=GetTickCount64();
    if(hosting){
        if(active)panel::refresh_menu();
        bool running=party_active&&(in_shared_run||town_session)&&panel::in_mission();
        if(!running){
            if(active&&(!party_active||at_title()||*(uint8_t*)0x9e20e4!=1)){
                for(auto &p:peers)if(p.connection&&!end_view(p))close_connection(p,"Mission end send failed");
                active=false;panel::reset();
            }
            return;
        }
        bool entering=!active;
        if(entering){active=true;if(!++epoch)++epoch;fx::reset_host();sent_at=0;sent_at_us=0;last_motion_us=last_step_us=0;memset(appearance,0,sizeof(appearance));memset(published_actors,0,sizeof(published_actors));memset(actor_stream,0,sizeof(actor_stream));}
        reconcile_team(entering);
        journal::world();
#ifdef DRTC_ROAD_BENCH
        bench_crew_trace();
#endif
        // Observe actual attachments, including arrival and native player actions.
        // A command alone need not have boarded or released anyone.
        static unsigned occupants[4]{};
        if(entering){
            memset(occupants,0,sizeof(occupants));
            for(auto &menu:arrival_menus)menu={};
        }
        for(int i=0;i<4;++i){
            auto t=survivor[i];
            unsigned id=t?field(t,0x54):0;
            if(id>Capacity||(id&&field(thing(id),0)!=id)){arrival_menus[i]={};continue;}
            arrival_menus[i].observe(id,character[i],id?int8_t(thing(id)[0x23a]):0);
#ifdef DRTC_ROAD_BENCH
            if(id&&bench_departing!=epoch&&int8_t(thing(id)[0x23a])==2){
                bench_departing=epoch;
                if(getenv("DRTC_TEST_INTERACT_LOG"))log_line("test: vehicle departing");
            }
#endif
            if(id==occupants[i])continue;
            char line[48];
            if(occupants[i]){snprintf(line,sizeof(line),"P%d left the vehicle",i+1);log_line(line);}
            if(id){snprintf(line,sizeof(line),"P%d is in the vehicle",i+1);log_line(line);}
            occupants[i]=id;
        }
        panel::refresh();
        bool frozen=panel::freeze();
        bool live=!frozen&&!vote_showing()&&!hold_since&&!panel::opened&&!npcdlg::host_viewing();
        follow_parked_car(live&&!entering);
        follow_open_door(live&&!entering);
        if(live)departure_hold.advance(epoch,*(const uint32_t*)0x7cba40);
        // car_menu_pick still validates native menu state, P1 and the per-tick
        // action limit shared with reliable presses and immediate input samples.
        for(int seat=1;seat<4;++seat){
            auto &p=peers[seat-1];
            if(!p.accelerator.car)continue;
            const auto rider=survivor[seat];
            const unsigned id=rider?field(rider,0x54):0;
            const bool enabled=!frozen&&!vote_showing()&&!hold_since&&!panel::opened&&
                !npcdlg::host_viewing()&&!npcdlg::seat_viewing(seat)&&!(panel::view.opened&(1u<<seat))&&
                p.connection&&p.session.phase==drnet::Phase::Ready&&p.has_view&&!p.input_barrier&&
                !p.repairing_scene&&p.input.epoch==epoch&&p.mission_epoch==epoch&&
                id&&id<=Capacity&&alive_on_team(character[seat])&&
                driver_can_depart(character[0]!=0,survivor[0]&&field(survivor[0],0x54)==id);
            if(p.accelerator.live(GetTickCount64(),epoch,id,id<=Capacity?life[id]:0,character[seat],enabled))
                car_menu_pick(seat,2,true);
        }
#ifdef DRTC_ROAD_BENCH
        if(!frozen){bench_host_drive();test_trunk();}
#endif
        if(!frozen){capture_car_wheels();host_anim_log();}
        if(frozen&&std::none_of(peers,peers+3,[](const Peer &p){return p.session.phase==drnet::Phase::Ready&&!p.has_view;}))return;
        if(!frozen&&(panel::native_menu()||npcdlg::host_viewing())){
            if(npcdlg::host_viewing()&&!*(const int*)0x86c830)++*(uint32_t*)0x7cba40;
            panel::background=true;
            FN(0x457500,void,void)();
            panel::background=false;
            if(!panel::native_menu()&&!npcdlg::host_viewing())return;
        }
        // Finalize host attack evaluations from the previous native human_update tick.
        for(int i=0;i<3;i++){
            if(peers[i].eval_attack_seq){
                uint8_t *t=survivor[i+1];
                auto &peer=peers[i];
                const auto &edge=peer.evaluation;
                const bool same=t&&edge.actor&&edge.actor<=Capacity&&edge.epoch==epoch&&
                                edge.actor==field(t,0)&&edge.life==life[edge.actor]&&edge.room==t[4];
                const bool blocked=!same||t[0x64]||field(t,0x25e)||field(t,0x54)||hold_since||
                                   frozen||vote_showing()||(panel::view.opened&(1u<<(i+1)))||npcdlg::seat_viewing(i+1);
                const bool held=!blocked&&(peer.latch.active_buttons&1u)&&(peer.latch.input.buttons&1u)&&
                                !peer.latch.queued[PressAttack]&&actor_equipped_weapon(t)==edge.weapon;
                const auto tick=*(const uint32_t*)0x7cba40;
                const auto outcome=edge.check(tick,peer.input_ticks,GetTickCount64(),peer.eval_prev_258,
                                              peer.eval_prev_22c,same?*(int*)(t+0x22c):0,same,held,blocked);
                if(outcome==AttackEvaluation::Await)continue;
                const bool accepted=outcome==AttackEvaluation::Accept;
#ifdef DRTC_ROAD_BENCH
                if(t&&animlog::enabled()){
                    auto log=animlog::open(save_dir);
                    const auto when=monotonic_us();
                    const int key=((i+2)<<8)|peers[i].eval_attack_seq;
                    animlog::event(log,when,"host-press",key,peers[i].eval_prev_258,field(t,0x258));
                    animlog::event(log,when,"host-start",key,*(int*)(t+0x22c),int(accepted));
                    const auto token=accepted?rewind_hits::audit::swings[edge.actor].serial:0;
                    animlog::event(log,when,"host-decision",key,int(tick),int(token));
                    if(i==0&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_INTERACT_LOG")){
                        int mask=0;
                        for(int bit=1;bit<=0x4000;bit*=2)
                            if(FN(0x45f870,int,uint8_t*,int)(t,bit))mask|=bit;
                        animlog::event(log,when,"host-use-filter",mask,actor_equipped_weapon(t),int(t[0x208]));
                    }
                }
#endif
                peers[i].last_attack_ack=peers[i].eval_attack_seq;
                peers[i].last_attack_accepted=accepted;
                peers[i].eval_attack_seq=0;peers[i].attack_wait={};
            }else if((peers[i].latch.pending_attack_seq||peers[i].latch.queued[PressAttack])&&!frozen){
                const auto world=*(const uint32_t*)0x7cba40;
                auto *actor=survivor[i+1];
                const bool blocked=!actor||actor[0x64]||field(actor,0x25e)||field(actor,0x54)||
                    hold_since||vote_showing()||(panel::view.opened&(1u<<(i+1)))||npcdlg::seat_viewing(i+1);
                if(peers[i].attack_wait.expired(world,GetTickCount64(),
                       blocked?0:*(const int*)(actor+0x22c),blocked?0:actor[0x27e],blocked)){
                    peers[i].last_attack_ack=peers[i].latch.drop_attacks();
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),
                        "edge-unpolled",((i+2)<<8)|peers[i].last_attack_ack,epoch,
                        int(world-peers[i].attack_wait.first));
#endif
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_VOTE_EDGE"))
                        animlog::event(animlog::open(save_dir),monotonic_us(),"vote-drop",
                                       i+1,peers[i].last_attack_ack,int(peers[i].input_useq));
#endif
                    peers[i].last_attack_accepted=false;
                    peers[i].attack_wait={};
                }
            }else peers[i].attack_wait={};
        }
        // Pace full/delta scenes at 20 Hz via QPC (automatically relaxing to 10 Hz under
        // Steam send-queue congestion) and send player poses on every host tick (at most ~69 Hz),
        // scene ticks included.
        const uint64_t now_us=monotonic_us();
        if(!frozen){
            const uint64_t now_ms=now_us/1000ull;
            for(int i=0;i<3;i++)if(peers[i].session.phase==drnet::Phase::Ready&&peers[i].has_view&&!(panel::view.opened&(1u<<(i+1)))&&!npcdlg::seat_viewing(i+1)){
                auto &p=peers[i];
                // One queued Tab press per 250 ms; the rest wait instead of being lost.
                if(p.latch.queued[PressTab]&&(!p.last_switch_at||now_ms>=p.last_switch_at+250)&&p.latch.consume_tab()){
                    p.last_switch_at=now_ms;
                    cycle_survivor(i+1);
                }
                apply_pending_weapon(p,i+1,now_ms);
            }
        }
        bool due[4]{},any_due=false;
        int first_ready=0;
        for(int i=1;i<4;++i){
            auto &p=peers[i-1];
            if(p.session.phase!=drnet::Phase::Ready)continue;
            if(!first_ready)first_ready=i;
            uint64_t queue_us=0;
            if(sockets && p.connection){
                SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
                if(sockets->GetConnectionRealTimeStatus(p.connection,nullptr,2,lanes)==k_EResultOK)
                    queue_us=uint64_t(std::max<int64_t>(0,lanes[1].m_usecQueueTime));
            }
            int watch;const auto *followed=view_hero(i,watch);
            const uint8_t room=followed?followed[4]:255;
            due[i]=p.scene_clock.due(now_us,scene_hz,queue_us,epoch,room);
            any_due|=due[i];
        }
        // Preserve host-only world collection at the configured cadence before a guest joins.
        const uint64_t idle_slot=first_ready?0:pacing_slot(sent_at_us,now_us,1000000ull/std::clamp(scene_hz,10u,20u));
        const unsigned hz=std::clamp(movement_hz,20u,60u);
        const uint64_t min_gap_us=hz>=60?14500ull:(1000000ull/hz-1500ull);
        const bool motion_due=!last_motion_us||now_us>=last_motion_us+min_gap_us;
        if(!frozen)send_fx();
        if(!any_due&&!idle_slot){
            if(motion_due&&!frozen){last_motion_us=now_us;if(now_us>last_step_us+60000)step_motion(now_us);send_blood();send_floats();send_patches();send_location_terrain();}
            return;
        }
        if(idle_slot)sent_at_us=idle_slot;
        if(idle_slot || due[first_ready])record_scene_rate(now_us/1000ull);
        sent_at=now;++frame;int count=collect();
        for(int i=0;i<4;i++)if(survivor[i]){
            auto look=describe_world(FN(0x428ae0,uint8_t*,int)(character[i]));
            if(look.name[0]&&engine_valid(look)&&memcmp(&look,&appearance[i],sizeof(look))){
                uint8_t wire[sizeof(look)+1];wire[0]=uint8_t(i);memcpy(wire+1,&look,sizeof(look));
                broadcast(Type::Appearance,wire,sizeof(wire));appearance[i]=look;
            }
        }
        for(int i=1;i<4;i++){
            auto &p=peers[i-1];
            if(!due[i])continue;
            // Hiccup recovery (Protocol 24 Step 6): while this guest's reliable backlog exceeds the stop threshold no scene
            // deltas are queued behind it. Reliable drain progress admits one keyframe; further deltas
            // wait for its backlog to drain. Player and actor motion stay unreliable.
            auto act=HiccupGate::Publish;
            if(p.has_view){
                uint64_t outstanding;
                const uint64_t backlog=reliable_backlog_us(p,i,now_us,outstanding);
                const int watch=watched_survivor(i);
                const bool view_changed=p.mission_epoch==epoch && watch<4 && survivor[watch] &&
                                        published_tiles[i].room!=survivor[watch][4];
                act=p.hiccup.step(backlog,now_us,outstanding,view_changed);
            }else p.hiccup.reset();
            if(act==HiccupGate::Skip)continue;
            if(act==HiccupGate::Keyframe)keyframe_due[i]=true;
            if(!publish(p,i,count))close_connection(p,"Mission send failed");
        }
        if(motion_due&&!frozen){last_motion_us=now_us;if(now_us>last_step_us+60000)step_motion(now_us);send_blood();send_floats();send_patches();send_location_terrain();}
    }else if(replica.shown.header.number&&party_active&&(guest_on_road||town_session)){
        panel::refresh_menu();
        if(!console_captures()&&!panel::native_menu()&&!npcdlg::guest_viewing()&&state()!=(int)(uintptr_t)guest_state)FN(0x474780,void,void*)(guest_state);
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_STOP_TRACE")){
            static unsigned last_epoch,last_role;
            const auto &frame=replica.shown.header;
            if(last_epoch!=frame.epoch||last_role!=unsigned(frame.spectator)){
                last_epoch=frame.epoch;last_role=frame.spectator;
                char msg[100];snprintf(msg,sizeof(msg),"test: stop view %u %u %u",last_epoch,
                                      unsigned(frame.seat),last_role);log_line(msg);
            }
        }
#endif
        if(replica.shown.header.spectator){switch_requested=false;return;}
        float axes[2]{};
#ifdef DRTC_ROAD_BENCH
        const auto sampled_us=monotonic_us();
#endif
        int buttons=FN(0x44c9e0,int,int,int,float*)(0,2,axes);
        Input v{replica.shown.header.epoch,int8_t(std::clamp(axes[0],-1.f,1.f)*127),
            int8_t(std::clamp(axes[1],-1.f,1.f)*127),uint8_t(buttons&7)};
        bool allow_walk=true;
#ifdef DRTC_ROAD_BENCH
        // Leave the initial vehicle test in control. Exercise ordinary
        // movement only after the survivors enter the next playable stop.
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_AFTER_EXIT"))
            allow_walk=v.epoch>1&&!(replica.shown.header.interaction.menu&InVehicle);
#endif
        if(static const char *walk=getenv("DRTC_TEST_GUEST_WALK");walk&&allow_walk){
            uint64_t ms=strtoull(walk,nullptr,10);if(!ms)ms=1500;uint64_t t=GetTickCount64(),ph=(t/ms)%4;
            if(walk[0]!='s'){v.x=ph==0?127:ph==2?-127:0;v.y=ph==1?127:ph==3?-127:0;} // "still": only the button taps
#ifdef DRTC_ROAD_BENCH
            // A2 starts just inside the south exit. Anchor movement to the
            // mission, never to an arbitrary point on the machine clock.
            if(getenv("DRTC_TEST_BASELINE_WALK")&&getenv("DRTC_FAKE_STEAM")){
                static uint32_t visit;
                static uint64_t entered;
                if(!entered||visit!=v.epoch){visit=v.epoch;entered=t;}
                const uint64_t age=t-entered;
                const unsigned leg=age<600?0:unsigned(1+(age-600)/400%4);
                v.x=leg==1?127:leg==3?-127:0;
                v.y=leg==0||leg==2?-127:leg==4?127:0;
                v.buttons=0;
            }
            // Isolate presses from the normal walker which also switches equipment
            // and boards the car. Allow time for a full swing and round trip.
            if(getenv("DRTC_TEST_PRESS_ONLY")&&getenv("DRTC_FAKE_STEAM")){
                if(t%800<100&&!car_menu.shown)v.buttons|=1;
                // Test only, paired with a fixed camp entry and !disconnect-p2.
                // Isolate one real button edge before the cut and leave time
                // for the final ordinary acknowledgement before capture ends.
                if(const char *probe=getenv("DRTC_TEST_RECOVERY_PRESS");probe&&animlog::enabled()){
                    const uint32_t target=uint32_t(atoi(probe));
                    static bool fired=false;
                    const auto tick=visible_motion.tick;
                    if(target>=1500&&target<=1680){
                        if(!tick||(tick>=1400&&tick<1760)||tick>=2400)v.buttons&=uint8_t(~1u);
                        if(!fired&&local_slot()==1&&tick>=target&&tick<1680&&
                           visible_motion.epoch==v.epoch&&!car_menu.shown&&!(prev_raw_buttons&1)){
                            fired=true;v.buttons|=1;
                            animlog::event(animlog::open(save_dir),sampled_us,"recovery-edge",
                                           int(target),int(tick),int(visible_motion.input_ack));
                        }
                    }
                }
                // Probe one ordinary button edge per observed control hold.
                // Do not change the host clock, ack or input path.
                if(getenv("DRTC_TEST_VOTE_EDGE")&&animlog::enabled()){
                    // A single ordinary button edge on the first post-vote pose.
                    // Keep the regular walker quiet around it to isolate the ack.
                    static uint64_t fired=0,quiet_until=0;
                    const auto &h=replica.shown.header;
                    if(vote_return.matches(sampled_us,h.epoch,h.room,h.seat)){
                        v.buttons&=uint8_t(~1u);
                        if(vote_return.id&&vote_return.at!=fired&&!car_menu.shown&&
                           !panel::freeze()&&!(prev_raw_buttons&1)){
                            fired=vote_return.at;quiet_until=sampled_us+600000;
                            v.buttons|=1;
                            animlog::event(animlog::open(save_dir),sampled_us,"vote-edge",
                                           int(visible_motion.tick),int(visible_motion.own.ticks),int(visible_motion.input_ack));
                        }
                    }else if(sampled_us<quiet_until)v.buttons&=uint8_t(~1u);
                    else if(getenv("DRTC_TEST_BALLOT_PRESS")&&!vote_return.at){
                        // Time both ends against P2's native clock, including
                        // maps where the first pose arrives after a car ride.
                        static uint32_t probe_epoch;
                        const auto native=visible_motion.own.ticks;
                        if(native<430)v.buttons&=uint8_t(~1u);
                        if(visible_motion.epoch==h.epoch&&native>=420&&native<430&&probe_epoch!=h.epoch&&
                           !(prev_raw_buttons&1)&&!car_menu.shown&&!panel::freeze()){
                            probe_epoch=h.epoch;quiet_until=sampled_us+600000;v.buttons|=1;
                            animlog::event(animlog::open(save_dir),sampled_us,"ballot-probe",
                                           int(visible_motion.tick),int(visible_motion.own.ticks),int(visible_motion.input_ack));
                        }
                    }
                }else if(getenv("DRTC_TEST_ENTRY_PRESS")&&animlog::enabled()){
                    static bool probed=false;
                    if(!own_prediction.entry_hold.stopped)probed=false;
                    else if(!car_menu.shown&&!panel::freeze()&&!vote_showing()){
                        v.buttons&=uint8_t(~1u);
                        if(!probed&&!(prev_raw_buttons&1)){
                            v.buttons|=1;probed=true;
                        }
                    }
                }
            }else
#endif
            {
                if(getenv("DRTC_TEST_GUEST_MELEE")&&t%400<120)v.buttons|=1;
                if(t%3000<150&&!car_menu.shown)v.buttons|=(t/3000)%2?4:2;
            }
        } // (not in the car menu: DRTC_TEST_GUEST_CAR picks there)
        if(static const bool dw=getenv("DRTC_TEST_GUEST_DOOR")!=nullptr;dw&&replica_control())test_door_walk(replica.shown,v);
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&road_bench::enabled(getenv("DRTC_TEST_TRAIL"))&&replica_control())
            guest_trail(replica.shown,v);
        // Test only. The host supplies chairs. Seat 2 releases them with
        // the usual guest controls, once per confirmed object identity.
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_PROP_INPUT")&&local_slot()==1){
            static uint32_t visit,id,gen;
            static uint64_t since;
            static unsigned releases;
            if(visit!=v.epoch){visit=v.epoch;id=gen=releases=0;since=0;}
            const auto &scene=replica.shown;
            const Actor *owner=nullptr;
            for(int i=0;i<scene.header.count;i++){
                const auto &a=scene.actors[i];
                if(a.kind==1&&a.seat==1&&a.room==scene.header.room){owner=&a;break;}
            }
            if(owner&&releases<2&&!car_menu.shown&&!panel::opened&&!npcdlg::guest_viewing()){
                for(int i=0;i<scene.header.count;i++){
                    const auto &a=scene.actors[i];
                    if(!follows(a,*owner))continue;
                    if(id!=a.id||gen!=a.generation){id=a.id;gen=a.generation;since=sampled_us;}
                    if(since&&getenv("DRTC_TEST_CARRY_WALK")){
                        // Reverse twice while carrying. Let the first chair
                        // settle before dropping, then throw the second in motion.
                        const auto age=sampled_us-since;
                        const int sign=releases?-1:1;
                        v.x=int8_t(sign*(age<280000?100:age<840000?-100:
                                         age<1120000||releases?100:0));
                        v.y=0;
                    }
                    if(since&&sampled_us>=since+1200000&&!(prev_raw_buttons&3)){
                        const unsigned button=releases?1:2;
                        v.buttons=uint8_t(button);++releases;since=0;
                        if(animlog::enabled())animlog::event(animlog::open(save_dir),sampled_us,
                            "chair-press",int(id),int(gen),int(button));
                    }
                    break;
                }
            }
        }
        // Exercise the normal exit by walking back through the starting
        // doorway. No scripted position, map change or mission-end call.
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_WALK_OUT")){
            static uint64_t since;
            static uint32_t visit;
            if(visit!=v.epoch){visit=v.epoch;since=monotonic_ms();}
            auto elapsed=monotonic_ms()-since;
            v.x=0;v.y=elapsed<4000?127:0;
            v.buttons=elapsed<4000&&elapsed%450<100?4:0;
        }
#endif
        if(animlog::enabled()){ // tests only: when the guest's stick and buttons change (anim_log.h)
            static int8_t lx,ly;static uint8_t lb;
            if(v.x!=lx||v.y!=ly||v.buttons!=lb){animlog::event(animlog::open(save_dir),monotonic_us(),"input",v.x,v.y,v.buttons);lx=v.x;ly=v.y;lb=v.buttons;}
        }
        constexpr bool read_pointer=true;
        if(read_pointer&&replica_control()){
            v.aim=pointer_angle();v.buttons|=uint8_t(dr_replica_mouse_buttons()&7);
            pending_weapon_steps=std::clamp(pending_weapon_steps+dr_take_weapon_steps(),-5,5);
        }
        auto &gi=peers[0].guest_input;
        gi.sync_epoch(v.epoch);
        const bool typed=local_console.neutral(console_captures(),v.x||v.y||v.buttons||pending_weapon_steps||switch_requested);
#ifdef DRTC_ROAD_BENCH
        if(const char *start=getenv("DRTC_TEST_RETURN_CAR")){
            static uint64_t since;static uint32_t seen;
            const auto now=monotonic_ms();
            if(seen!=v.epoch){seen=v.epoch;since=now;}
            if(!car_menu.shown&&now-since>=strtoul(start,nullptr,10)&&(now-since)%800<90)v.buttons|=4;
        }
#endif
        if(car_menu_input(replica.shown,v,typed||panel::opened||npcdlg::guest_viewing()||vote_showing())){pending_weapon_steps=0;switch_requested=false;}
        if(typed||panel::opened||npcdlg::guest_viewing()||vote_showing()){
            v.x=v.y=0;v.buttons=0;v.aim=0;
            prev_raw_buttons=0;pending_weapon_steps=0;switch_requested=false;
            pending_interaction_epoch=0;feedback.interaction={};
            predicted_attack.pending_wire_seq=0;predicted_attack.active_seq=0;
        }else{
            // Every press is counted into running totals; the host applies each one exactly once.
            const uint8_t pressed=uint8_t(v.buttons&~prev_raw_buttons);
            prev_raw_buttons=v.buttons;
            if(((pressed&6)||switch_requested||pending_weapon_steps)&&replica_control()&&!hold_since&&!peers[0].repairing_scene){
                pending_interaction_epoch=v.epoch;
                pending_interaction_room=replica.shown.header.room;
            }
            const bool attack_edge=gi.count(pressed,switch_requested,pending_weapon_steps);
            switch_requested=false;pending_weapon_steps=0;
#ifdef DRTC_ROAD_BENCH
            if(attack_edge&&animlog::enabled())animlog::event(animlog::open(save_dir),
                monotonic_us(),"press-edge",gi.attack_seq,gi.epoch,0);
#endif
            if(attack_edge&&replica_control()){
                predicted_attack.next_seq=gi.attack_seq;
                const auto &sh=replica.shown;
                const Actor *hero=nullptr;
                for(int i=0;i<sh.header.count;i++)
                    if(sh.actors[i].kind==1&&sh.actors[i].seat==sh.header.seat){hero=&sh.actors[i];break;}
                const uint64_t now_ms=monotonic_ms();
                if(hero&&!hold_since&&!peers[0].repairing_scene&&!panel::freeze()&&now_ms>=predicted_attack.cooldown_until_ms){
                    const bool fresh_pm=visible_motion.epoch==sh.header.epoch&&visible_motion.room==hero->room&&
                                        (visible_motion.mask&(1u<<hero->seat));
                    const bool carrying=fresh_pm?(visible_motion.own.flags&OwnCarrying)!=0:
                        std::any_of(sh.actors,sh.actors+sh.header.count,[&](const Actor &a){return follows(a,*hero);});
                    const bool can_atk=!carrying&&(fresh_pm?((visible_motion.attack_state[hero->seat]&1u)!=0):
                        !weapon_is_ranged_def(hero->weapon));
#ifdef DRTC_ROAD_BENCH
                    if(animlog::enabled()&&fresh_pm)
                        animlog::event(animlog::open(save_dir),monotonic_us(),"press-state",gi.attack_seq,
                            int(visible_motion.weapon[hero->seat]),int(visible_motion.attack_state[hero->seat]));
#endif
                    const auto press_us=monotonic_us();
                    const bool waiting=can_atk&&(own_prediction.waiting_for_control(sh.header.epoch,*hero,press_us)||
                        vote_return.waiting(press_us,sh.header.epoch,hero->room,hero->seat,hero->id,hero->generation));
#ifdef DRTC_ROAD_BENCH
                    if(waiting&&animlog::enabled()&&getenv("DRTC_FAKE_STEAM"))
                        animlog::event(animlog::open(save_dir),monotonic_us(),"entry-press",gi.attack_seq,
                            int(own_prediction.entry_hold.native),int(own_prediction.entry_hold.ack));
#endif
                    if(can_atk&&!waiting){
                        const uint16_t wid=fresh_pm?visible_motion.weapon[hero->seat]:hero->weapon;
                        const bool is_ranged=fresh_pm?((visible_motion.attack_state[hero->seat]&8u)!=0):weapon_is_ranged_def(wid);
                        predicted_attack.active_seq=predicted_attack.next_seq;
                        predicted_attack.last_started_seq=predicted_attack.next_seq;
                        predicted_attack.started_ms=now_ms;
                        // For stick/keyboard attacks the pointer is absent. Match
                        // the native direction of this input until the host replies.
                        uint16_t aim=v.aim;
                        if(!aim&&(int(v.x)*v.x+int(v.y)*v.y>=32*32)){
                            const float angle=FN(0x41d4e0,float,float,float)(float(v.x),float(v.y));
                            if(std::isfinite(angle))aim=uint16_t(1+(int(std::lround(angle*10.f))%3600+3600)%3600);
                        }
                        predicted_attack.clock.begin(predicted_attack.active_seq,now_ms,aim);
                        predicted_attack.pending_step=true;
                        predicted_attack.cooldown_until_ms=now_ms+weapon_cooldown_ms(wid);
                        predicted_attack.ranged=is_ranged;
                        predicted_attack.epoch=sh.header.epoch;
                        predicted_attack.id=hero->id;
                        predicted_attack.generation=hero->generation;
                        predicted_attack.weapon=wid;
                        predicted_attack.room=hero->room;
                        // Local feedback requires a recent positive host eligibility
                        // bit, including ammunition for a ranged action.
                        predicted_attack.cue=fresh_pm&&(!is_ranged||wid)&&last_motion_rx_us&&
                            now_ms>=last_motion_rx_us/1000&&now_ms-last_motion_rx_us/1000<=120;
                        predicted_attack.hit_checked=false;predicted_attack.held=0;
                        ++predicted_swings_started;
                        [[maybe_unused]] const auto &event=feedback.begin(sh.header.epoch,hero->id,hero->generation,gi.attack_seq,now_ms);
#ifdef DRTC_ROAD_BENCH
                        if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"action-open",
                            int(event.number),gi.attack_seq,int(predicted_attack.cue));
#endif
                        if(animlog::enabled())animlog::event(animlog::open(save_dir),monotonic_us(),"own_swing",is_ranged,int(wid));
                        if(predicted_attack.cue){
                            if(is_ranged)eval_local("sfx{ crunch 650 filt! 0.45 q! 0.55 scale! 0.85 pitch! }");
                            else eval_local("sfx{ ruffle 0.55 scale! 0.85 pitch! }");
                            FN(0x4affe0,void,void)();
                        }
                    }
                }
            }
        }
        // Full current state once per 60 Hz step (the host's tick rate). A lost packet is replaced by the
        // next one, which carries the same running totals. Each step also advances the own prediction with
        // the input of the packet that carries it; a slow frame takes up to 4 steps in one packet.
        const uint64_t send_us=monotonic_us(),now3=send_us*3ull;
        expire_speculation(send_us);
        if(!own_clock3||now3>own_clock3+4ull*50000ull)own_clock3=now3;
        if(now3<own_clock3)return;
        unsigned steps=0;
        while(now3>=own_clock3&&steps<4){own_clock3+=50000ull;++steps;}
        peers[0].input_sent_us=send_us;
        last_input=v;input_at=now;
        auto wire=gi.state(v,replica.shown.header.number,uint16_t(monotonic_ms()));
        wire.drive=car_menu.button.drive;
        const auto &shown=replica.shown;
        const Frame &decision_frame=replica.pending?replica.staging.header:shown.header;
        const TerrainLink *entry_link=nullptr;
        const Actor *entry_actor=nullptr;
        const bool same_view=!replica.pending || (replica.staging.header.room==shown.header.room && replica.staging.header.epoch==shown.header.epoch);
        if(same_view && own_predicting() && own_prediction.active() &&
           own_prediction.epoch==shown.header.epoch && own_prediction.room==shown.header.room && (v.x||v.y)){
            for(unsigned i=0;i<shown.header.count;++i){
                const auto &a=shown.actors[i];
                if(a.id!=own_prediction.id || a.generation!=own_prediction.generation)continue;
                const float x=own_prediction.state.x,y=own_prediction.state.y;
                wire.door=predict_door(shown.header,a,x,y,v.x,v.y);
                if(speculative.lease.waiting() && speculative.lease.epoch==shown.header.epoch &&
                   speculative.lease.intent.room==shown.header.room){
                    wire.door=speculative.lease.intent;
                }else if(!speculative.lease.active()){
                    const auto intent=predict_door(decision_frame,a,x,y,v.x,v.y,16.f);
                    if(intent.id){
                        const bool carried=door_motion.epoch==shown.header.epoch && door_motion.room==shown.header.room &&
                            (visible_motion.epoch!=door_motion.epoch || visible_motion.room!=door_motion.room ||
                             visible_motion.frame<door_motion.frame);
                        const auto &m=carried?door_motion:visible_motion;
                        const bool ready=m.epoch==shown.header.epoch && m.room==shown.header.room && m.frame>=decision_frame.number &&
                                         own_prediction.last_anchor_us && send_us>=own_prediction.last_anchor_us &&
                                         send_us-own_prediction.last_anchor_us<=100000 && (m.own.flags&OwnDoorReady);
                        const auto candidate=retry_blocked(decision_frame,intent,x,y)
                            ? DoorCandidate{nullptr,DoorFallback::RetryBlocked}
                            : speculative_link(terrain_cache,decision_frame,intent,ready);
                        if(candidate.link){
                            wire.door=intent;
#ifdef DRTC_ROAD_BENCH
                            if(animlog::enabled()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_DOOR_LOG")){
                                auto *log=animlog::open(save_dir);
                                animlog::event(log,send_us,"door-local",int(x*100),int(y*100),candidate.link->facing);
                                animlog::event(log,send_us,"door-anchor",int(m.own.x*100),int(m.own.y*100),int(peers[0].heartbeat_rtt_ms));
                                animlog::event(log,send_us,"door-tile",int(intent.x),int(intent.y),int(intent.room));
                            }
#endif
                            if(door_preview_aligned(intent,candidate.link->facing,x,y,v.x,v.y,m.own,
                                                    peers[0].heartbeat_rtt_ms)){
                                entry_link=candidate.link;entry_actor=&a;
                            }
#ifdef DRTC_ROAD_BENCH
                            else if(getenv("DRTC_TEST_DOOR_LOG")){
                                static uint64_t last_defer;
                                if(send_us-last_defer>=200000){
                                    last_defer=send_us;
                                    log_line("test: door preview deferred for alignment");
                                }
                            }
#endif
                        }
                    }
                }
                break;
            }
        }
        // QA tag: the room the player sees, which is the lease's destination during any speculative visit.
        const auto &lease=speculative.lease;
        [[maybe_unused]] const uint8_t input_room=lease.active()?lease.destination:shown.header.room;
        DoorIntent return_door{};
        const TerrainLink *back_link=return_link(v,send_us,return_door);
        if(back_link)wire.door=return_door;
        // A waiting return repeats its intent, as a waiting forward visit does above, so one lost packet does not
        // decide it. The host still crosses only on a tick whose input points at the door.
        else if(!wire.door.id && lease.waiting() && lease.epoch==shown.header.epoch && lease.intent.room!=shown.header.room &&
                (v.x||v.y))wire.door=lease.intent;
        auto history=gi.history;
        history.stamp(wire,steps,remote_interp_enabled?remote_interpolation.current_delay_ms(send_us/1000):0);
        const auto prior_send=peers[0].session.utx;
        if(!send_unreliable_input(peers[0],wire)||prior_send==peers[0].session.utx)return;
        gi.history=history;
        if(pending_interaction_epoch){
            if(pending_interaction_epoch==v.epoch&&pending_interaction_room==shown.header.room)
                feedback.interaction.sent(v.epoch,shown.header.room,uint32_t(peers[0].session.utx),send_us/1000);
            pending_interaction_epoch=0;
        }
        const uint32_t input_seq=uint32_t(peers[0].session.utx);
        vote_return.sent(input_seq);
        session_metrics::sample(send_us,"input-send",v.epoch,input_seq,0);
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled()){
            auto *log=animlog::open(save_dir);
            static int logged_seat=-1;
            const int seat=local_slot();
            if(seat>0&&seat<4&&logged_seat!=seat){
                animlog::event(log,sampled_us,"local-seat",seat,0,0);logged_seat=seat;
            }
            animlog::event(log,sampled_us,"input-sample",v.epoch,input_seq,v.buttons);
            animlog::event(log,send_us,"input-send",v.epoch,input_seq,v.buttons);
            animlog::event(log,monotonic_us(),"input-submitted",v.epoch,input_seq,wire.attack_seq);
        }
#endif
        if(entry_link && entry_actor)
            enter_speculative_room(decision_frame,*entry_actor,wire.door,*entry_link,input_seq,send_us,v.x,v.y);
        else if(back_link)
            enter_return_room(return_door,*back_link,input_seq,send_us,v.x,v.y);
        if(own_predicting()){
            // The host applies this packet's attack press on the first tick that uses the packet.
            for(unsigned i=0;i<steps;++i){
                const bool attack=i==0&&predicted_attack.pending_step,held=(v.buttons&1)!=0;
                const uint64_t boundary=own_clock3-uint64_t(steps-i)*50000;
                own_prediction.step(replica.shown,v.x,v.y,input_seq,send_us,attack,held,boundary);
#ifdef DRTC_ROAD_BENCH
                if(tracing_entry)entry_reference.step(replica.shown,v.x,v.y,input_seq,send_us,attack,held,boundary);
                if(tracing_pause)pause_reference.step(replica.shown,v.x,v.y,input_seq,send_us,attack,held,boundary);
#endif
                if(speculative.lease.active() && prepare_speculative_window())
                    speculative.prediction.step(speculative.scene,v.x,v.y,input_seq,send_us,attack,held,boundary);
                if(chained)chain_parent.prediction.step(chain_parent.scene,v.x,v.y,input_seq,send_us,attack,held,boundary);
            }
        }else own_prediction.reset();
        predicted_attack.pending_step=false;
    }else if(!party_active&&replica.shown.header.number)clear_view();
}

extern "C" int dr_remote_mouse_angle(uint8_t *actor,float *angle){
    using namespace mission;
    if(!active||!hosting)return -1;
    if(!actor||!actor[2]||field(actor,0x54)||vote_showing())return 0;
    int seat=seat_of(actor);
    if(seat<0||(panel::view.opened&(1u<<seat)))return 0;
    if(!seat)return panel::opened?0:-1;
    const auto &p=peers[seat-1];
    if(!p.connection||!p.has_view||p.input.epoch!=epoch||!p.input.aim||
       GetTickCount64()-p.input_at>=350)return 0;
    *angle=(p.input.aim-1)*.1f;
    if(*angle>180.f)*angle-=360.f;
    return 1;
}
