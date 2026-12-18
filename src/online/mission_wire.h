#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <algorithm>
#include <cmath>
#include "party.h"
#include "tile_art.h"
#include "fire.h"

// UVULA uses a 600-entry thing pool. A complete snapshot replaces the
// previous one, including removals. No native addresses cross this boundary.
namespace drmission {
// Reserve every living player first. A simultaneous death must not let
// an earlier seat claim a later seat's assigned companion as its fallback.
template<class Available>
inline void fill_survivors(int (&owned)[4],const int (&team)[8],const uint64_t (&players)[4],
                           const uint64_t (&follows)[256],unsigned lost,Available available){
    // Prefer assigned followers, then unassigned companions, then any NPC.
    // Initial seats and spectators keep the existing rotating roster order.
    for(int pass=0;pass<4;pass++){
        for(int seat=0;seat<4;seat++){
            if(owned[seat]||!players[seat]||(pass<3&&!(lost&(1u<<seat))))continue;
            for(int k=0;k<8;k++){
                const int id=team[(seat+k)%8];
                if(id<=0||id>255||std::find(owned,owned+4,id)!=owned+4)continue;
                if((pass==0&&follows[id]!=players[seat])||(pass==1&&follows[id]))continue;
                if(available(id)){owned[seat]=id;break;}
            }
        }
    }
}
// At the native 2x scale, 63 rows cover a 1920-pixel portrait window
// with a tile of margin on each side of the vertical viewport.
constexpr int Columns=63, Rows=63, Capacity=599, Batch=8, RemovalBatch=64;
static_assert(Rows<64);
constexpr uint64_t AllRows=(uint64_t(1)<<Rows)-1;
#pragma pack(push,1)
constexpr uint16_t HiddenClock=24*60;
// Up to eight doors from this window, nearest to the watched survivor. Coordinates
// are window-relative. The host always tests the actual tile when applying input.
constexpr unsigned DoorSites=8,NearRows=7;
constexpr uint8_t DoorEnterable=1;
struct DoorSite { uint8_t column=0,row=0,facing=0,flags=0; };
struct DoorIntent { uint16_t id=0;uint32_t generation=0;uint16_t x=0,y=0;uint8_t room=0; };
struct ArrivalCamera {
    int16_t x=INT16_MIN,y=0; // Quarter pixels. The missing value leaves the camera on the guest's survivor.
    bool active()const{return x!=INT16_MIN;}
};
inline bool use_vehicle_camera(ArrivalCamera c,bool preview,bool aboard){
    return !preview&&aboard&&c.active();
}
inline bool valid_arrival_camera(ArrivalCamera c,int columns,int rows){
    constexpr int Margin=256*4;
    return c.active()?c.x>=-Margin&&c.y>=-Margin&&c.x<=columns*64+Margin&&c.y<=rows*64+Margin:c.y==0;
}
// Protocol 75. Keep the host decision separate from predicted screen position.
struct Interaction {
    uint16_t car=0;
    uint32_t generation=0;
    uint8_t riders=0,total=0,board=0,edges=0,menu=0;
    bool valid()const{
        if(edges>15||board>1||riders>total||total>8)return false;
        if(menu&&(!(menu&1)||menu>15||(menu&6)==6||board))return false;
        return car?car<=Capacity&&generation:!generation&&!board&&!riders&&!total;
    }
};
// The serial distinguishes consecutive attacks separated by a lost idle frame.
// Start is in simulation ticks, including wraparound, never in wall-clock time.
struct ActionStamp {uint32_t start=0;uint16_t serial=0;};
struct PlayerAction {
    ActionStamp stamp{};
    uint16_t aim=0;
    uint8_t ticks=0,pause=0;
};
struct Frame {
    uint32_t epoch, number;
    int16_t left, top;
    uint16_t count;
    uint8_t room, seat, spectator;
    uint16_t room_columns,room_rows;
    uint64_t changed_rows=AllRows;
    uint64_t changed_cols=0;
    uint16_t clock_minute=HiddenClock,clock_day=0;
    uint32_t input_ack=0;
    uint8_t actor_delta=0; // 0 = full actor list (count actors), 1 = delta (removed_count removals + upserted_count upserts -> count total)
    uint16_t removed_count=0,upserted_count=0;
    uint8_t door_count=0,near_start=0,near_count=0;
    DoorSite doors[DoorSites]{};
    uint32_t links_digest=0;
    uint8_t exit_marker_eligible=0;
    uint8_t siege_label=0;
    ArrivalCamera arrival_camera{};
    uint32_t tick=0;
    Interaction interaction{};
    uint16_t precipitation=0;
};
constexpr unsigned ArtChangeCap=8;
struct ArtEdit { uint8_t col=0,row=0; drtile::Art art{}; };
struct ArtFrame { Frame frame{}; ArtEdit edits[ArtChangeCap]{}; };
inline bool valid_art_edits(const Frame& f,const ArtEdit* edits,unsigned count,unsigned sprites){
    if(count>ArtChangeCap)return false;
    for(unsigned i=0;i<count;++i){
        const auto& e=edits[i];
        if(e.col>=Columns||e.row>=Rows||f.left<0||f.top<0||f.left+e.col>=f.room_columns||
           f.top+e.row>=f.room_rows||!drtile::valid(e.art,sprites))return false;
        for(unsigned j=0;j<i;++j)if(e.col==edits[j].col&&e.row==edits[j].row)return false;
    }
    return true;
}
inline void set_clock(Frame &frame,int seconds,int day,bool hidden){
    frame.clock_minute=(hidden||seconds<=0)?HiddenClock:uint16_t((seconds/60)%HiddenClock);
    frame.clock_day=frame.clock_minute!=HiddenClock&&day>0&&day<=9999?uint16_t(day):0;
}
struct TileRow { uint32_t number; uint8_t row; uint16_t sprite[Columns][5]; uint64_t solid=0; };
struct TileCol { uint32_t number; uint8_t col; uint16_t sprite[Rows][5]; uint64_t solid=0; };
// Sampled together with the equipped weapon and position. Angles use tenths of a degree.
struct WeaponPose {
    int16_t arm=0,angle=0,recoil=0;
    int8_t tilt=0;
    uint8_t flags=0; // native arm pose, running, two reserved bits, countdown in high nibble
    uint8_t sprite_frame=0; // unsigned offset from the equipped weapon's base sprite
};
inline bool valid_weapon_pose(const WeaponPose &p,unsigned weapon){
    if(!weapon)return !p.flags&&!p.sprite_frame&&!p.arm&&!p.angle&&!p.recoil&&!p.tilt;
    if(!(p.flags&1))return !(p.flags&~2u)&&!p.arm&&!p.angle&&!p.recoil&&!p.tilt;
    return !(p.flags&12)&&p.arm>=-1800&&p.arm<=1800;
}
struct Actor {
    uint16_t id;
    uint32_t generation;
    int16_t x,y,z; // quarter pixels
    uint8_t room, kind, seat, facing;
    uint16_t visual; // prop sprite, zombie parts, pet body, or human death marker
    uint8_t upper, step, pose;
    uint16_t weapon=0, aim_angle=0; // 0 = unarmed/default; aim_angle 1..3600 tenths of a degree
    uint8_t swing_ticks=0; // 0..15 host swing/recoil countdown
    // Protocol 33. flash: the native int8 0x190, which every thing's update moves one tick toward 0 (0x456a5d).
    //   Survivors and residents (kind 1, 4): positive hurt flash or negative shudder. The car (a kind 3 with
    //   a wheel step): its damage shake, negative (-30 on a crash). Zombies keep theirs in swing_ticks: 0 here.
    // fatigue: a survivor's 0x278 (0..65; above 59 tired: the tired look and sweat). 0 for other kinds.
    int8_t flash=0;
    uint8_t fatigue=0;
    // Protocol 43 (fire.h): any kind. fire: 0 when its burn timer (int 0x68) isn't above 0, else 1 + its
    //   flammability (int8 0x6d, 0..126) in bits 0-6 and FireTwice in bit 7. fire_w, fire_h: how far its flames
    //   spread across and up (_flame_base: 0xac and 0xb0, at least half its sprite), whole pixels; 0 unless burning.
    uint8_t fire=0,fire_w=0,fire_h=0;
    uint8_t hit_pause=0; // Protocol 55: remaining native melee freeze ticks for a human at contact.
    uint8_t pet_pose=0; // bits 0–1 face, 2 back view, 3 suppress alternate pose (native state 11)
    int8_t pet_tilt=0;  // degrees, including the bite windup
    int8_t draw_layer=0; // Protocol 57: native signed byte 0xb. Higher layers draw first.
    WeaponPose wield{};
    int16_t item_dx=0,item_dy=0; // local translation before the selected item sprite is plotted, quarter pixels
    uint8_t item_turn=0;
    // P85. Presentation only. Inverse RGBA and signed deviations from
    // unit scale keep the ordinary, unmodified actor all zero here.
    uint8_t dim[4]{};
    int8_t size_x=0,size_y=0;
    // Bit zero bypasses the corner shader (thing +0x6f). Bits 1..2
    // optionally select a parked wheel frame without setting vehicle state.
    // Bit 3 is the searched state of this specific container (P91).
    uint8_t prop_flags=0;
    uint8_t zombie_gait=0; // bits 0–1 native leg step, bit 2 alternate head frame
    int8_t shake_x=0,shake_y=0; // native scale coefficients, in sixty-fourths
    uint8_t head_ticks=0;
    // Reliable attachment changes. The carrier is a scene identity, never
    // a pointer or an instruction to the native inventory code.
    uint16_t carrier=0;
    uint32_t carrier_generation=0;
    ActionStamp action{};
};
inline void capture_prop_style(Actor &a,const float *v){
    for(unsigned c=0;c<4;++c)a.dim[c]=std::isfinite(v[c])?
        uint8_t(255-std::lround(std::clamp(v[c],0.f,1.f)*255.f)):0;
    auto size=[](float s){return int8_t(s>0&&std::isfinite(s)?
        std::lround(std::clamp(s,.03125f,4.f)*32.f)-32:0);};
    a.size_x=size(v[4]);a.size_y=size(v[5]);
}
constexpr uint8_t LyingWeapon=1,WeaponCentred=2,FireOnly=4,DroppedEmber=8,PropBlocker=16,PropNotMelee=32;
// P91. The check travels in the reliable actor image. A moved cabinet
// keeps its check, and removal or slot reuse retires it with that actor.
constexpr uint8_t PropSearched=8;
inline unsigned parked_frame(const Actor &a){return (a.prop_flags>>1)&3;}
inline bool searched_prop(const Actor &a){return a.kind==3&&(a.prop_flags&PropSearched);}
inline bool prop_style_valid(const Actor &a){
    if(!a.prop_flags&&!a.size_x&&!a.size_y&&!(a.dim[0]|a.dim[1]|a.dim[2]|a.dim[3]))return true;
    if(a.prop_flags&~15u||parked_frame(a)>2)return false;
    if(parked_frame(a)&&(a.step||a.pose||a.carrier||searched_prop(a)))return false;
    if(searched_prop(a)&&(a.step||a.weapon||(a.pose&~(PropBlocker|PropNotMelee))))return false;
    return a.kind==3&&a.size_x>=-31&&a.size_x<=96&&a.size_y>=-31&&a.size_y<=96;
}
constexpr int FlashLimit=64,FatigueLimit=100;
// A survivor's pose (kind 1 or 4): bit 0 = inside a vehicle (native word 0x54, the vehicle's id). The game
// hides a survivor in a car, so the guest doesn't draw one either. Zombies use pose for their animation.
// With bit 0 set, the other bits describe that car for the guest's own car menu: CarArriving (its
// .anim.state is -2: it just pulled in, LET'S BOOGIE), CarStopped (off or cranking: START THE CAR, otherwise
// FLOOR IT!) and CarReady (slow enough, |vel.x| <= 1, for the menu to work, as the game's own requires).
constexpr uint8_t InVehicle=1,CarArriving=2,CarStopped=4,CarReady=8;
inline bool in_vehicle(const Actor &a){return (a.kind==1||a.kind==4)&&(a.pose&InVehicle);}
// A zombie's look beyond its sprite (Protocol 31, Death Road Together), in the fields a zombie doesn't otherwise
// use, so the guest draws it as the game does (_zombie_draw 0x4c17f0, its attack 0x4c09b0):
//   seat        tilt in whole degrees, int8 (native float 0x44: a walking wobble, -90 when it falls dead)
//   weapon      attack timer (native int 0x22c, clamped to 1023): the reaching arms while > 0
//   aim_angle   arm angle in tenths of a degree + 1 (native float 0x164), 0 when not attacking
//   swing_ticks hit flash (native int8 0x190 when > 0, clamped to 15)
//   pose        bits 0-1 native pose 0x23a; bits 2-3 the shuffle bits 1-2 of 0x239; bit 4 0x23d; bit 5 0x234 != 0
constexpr uint8_t ZombiePoseMax=63;
// A prop's step (Protocol 31): 0, or 1 + the wheel frame of a car the game draws with wheels (the location's car):
// its sprite group (6 sprites from the engine's cars base) has the wheels at +4 and +5, drawn under the body.
// Such a car also sends (Protocol 33) what its draw (0x4bc180) shakes it by: seat = its angle 0x44 in whole
// degrees (int8, like a zombie's tilt), aim_angle = its speed |0x38, 0x3c| in hundredths of a pixel per tick, and
// flash. Other props send 0 in all three.
// A prop's pose and upper: a weapon lying on the floor (native sub 2) sets LyingWeapon and sends the angle its draw
// (_item_draw 0x46ebd0) turns it to, 0x44 - 90 * _flipx, in 256ths of a turn in upper; WeaponCentred when that draw
// plots it centred (its weapon info's byte 0x82). Other props send 0 in both. Added within Protocol 33: an earlier
// Protocol 33 host sends 0 (the guest draws the weapon upright, as before), an earlier guest ignores both.
// Protocol 41: a lying weapon's weapon is its type (1..1025) when a survivor could pick it up, else 0; the guest
// shows the game's pickup prompt from it (pickup.h). Other props still send 0.
// Protocol 43: FireOnly is a burning thing the game draws invisible (alpha 0, e.g. a fire patch, things.df
// burnpatch): sent for its flames only, with visual 0 and no other prop field.
// A dropped ember (native type 3, subtype 4) uses upper for green in the native 0.1..0.6 range.
// Protocol 50: any other prop (no step, no pose) that a melee swing can strike sends its hit box for the guest's own
// hit pause (guestanim::swing_lands): seat = its half width 0xac in half pixels (1..255), aim_angle = its half
// height 0xb0 in tenths of a pixel (0: a circle of the half width). seat 0: the swing passes through it.

struct HitBox {float w=0,h=0;};
inline void encode_hit_box(Actor &a,float w,float h){
    if(!std::isfinite(w)||!std::isfinite(h)||w<=0.f||h<0.f){a.seat=0;a.aim_angle=0;return;}
    a.seat=uint8_t(std::clamp(int(std::lround(w*2.f)),1,255));
    a.aim_angle=uint16_t(std::clamp(int(std::lround(h*10.f)),0,3600));
}
// A rectangular blocker uses the same dimensions, even when melee skips it.
// Its upper byte is the signed quarter-pixel difference from the drawn X to the physical center.
inline bool valid_attachment(const Actor &a){
    if(!a.carrier)return !a.carrier_generation;
    return a.kind==3&&!a.step&&!a.pose&&a.carrier<=Capacity&&a.carrier!=a.id&&a.carrier_generation;
}
inline bool follows(const Actor &a,const Actor &carrier){
    return valid_attachment(a)&&a.carrier&&a.carrier==carrier.id&&a.carrier_generation==carrier.generation&&
        a.room==carrier.room&&carrier.kind==1&&carrier.seat<4&&!in_vehicle(carrier)&&
        std::abs(int(a.x)-carrier.x)<=96&&std::abs(int(a.y)-carrier.y)<=96;
}
inline bool prop_blocks(const Actor &a){return a.kind==3&&(a.pose&PropBlocker);}
inline bool has_hit_box(const Actor &a){return a.kind==3&&!a.step&&(a.pose==0||a.pose==PropBlocker)&&a.seat;}
inline HitBox hit_box(const Actor &a){return has_hit_box(a)?HitBox{a.seat*.5f,a.aim_angle*.1f}:HitBox{};}
// Host scenery visibility. A script can hide a fully opaque timer or
// trigger independently of colour. Fire still has its own presentation.
inline bool hidden_prop(uint8_t invisible,float alpha){
    return invisible!=0||!(alpha>0.f);
}
inline bool fire_only(const Actor &a){return a.kind==3&&a.pose==FireOnly;}
inline bool dropped_ember(const Actor &a){return a.kind==3&&a.pose==DroppedEmber;}
// The first native things pass is a black, displaced silhouette. The
// regular scenery path does not cover active vehicles or inventory icons.
constexpr float PropShadowDrop=.99f;
inline float scenery_shadow(const Actor &a){
    if(a.kind!=3||a.step||!a.visual||fire_only(a)||dropped_ember(a)||
       (a.pose&LyingWeapon)||(a.prop_flags&1))return 0.f;
    return .75f*(1.f-a.dim[3]/255.f);
}
inline uint8_t encode_ember_green(float green){
    if(!std::isfinite(green))return 0;
    return uint8_t(std::lround((std::clamp(green,.1f,.6f)-.1f)*510.f));
}
inline float ember_green(const Actor &a){return .1f+a.upper/510.f;}
inline uint8_t encode_lying_angle(float degrees){
    if(!(degrees==degrees)||std::fabs(degrees)>1e6f)return 0;
    return uint8_t(int(std::lround(degrees*256.f/360.f))&255);
}
inline float lying_angle(const Actor &a){return a.upper*360.f/256.f;}
inline uint16_t encode_car_speed(float vx,float vy){
    const float v=std::sqrt(vx*vx+vy*vy)*100.f;
    if(!(v==v))return 0;
    return uint16_t(std::min(v,3600.f)+.5f);
}
// Native _game_draw_things translates by -(world Y + signed Z) on the upward turtle axis.
inline float projected_y(float y,float z){return y+z;}
inline float car_speed(const Actor &a){return a.aim_angle*.01f;}
// The car draw's shake (0x4bc180): k = s/(s+1) with s the squared speed, h = flash/2, r in [0,1) from the draw's
// seeded random; the wheels go up 8 + 3|a|k with a = r*k - 0.5, everything turns by angle + 3*a*k*h, and the body
// goes up another (-0.5..0.5)*k.
struct CarShake {float lift,turn;};
inline CarShake car_shake(float speed,float angle,int flash,float r){
    const float s=speed*speed,k=s/(s+1.f),h=flash*.5f,a=r*k-.5f;
    return {8.f+3.f*std::fabs(a)*k,angle+3.f*a*k*h};
}
inline int car_wheel_frame(float vx,int odometer){ // as the game's car draw computes it (0x4bc1d4)
    const float v=(5.f*vx+float(odometer))*20.f;
    if(!(v==v)||v>2e9f||v<-2e9f)return 0;
    return int(v)%20<=9?1:0;
}
inline float zombie_tilt(const Actor &a){return float(int8_t(a.seat));}
// _item_draw indexes a sprite by its signed frame stride and phase.
inline int16_t item_offset(float px){
    return std::isfinite(px)?int16_t(std::lround(std::clamp(px,-8192.f,8191.75f)*4.f)):0;
}
inline uint16_t item_sprite(uint16_t base,int8_t stride,int8_t phase,int limit){
    const int selected=int(base)+int(stride)*int(phase);
    return selected>0&&selected<limit&&selected<=0x3fff?uint16_t(selected):0;
}
inline int8_t shake_coefficient(float value){
    return std::isfinite(value)?int8_t(std::lround(std::clamp(value,-1.f,1.f)*64.f)):0;
}
inline uint8_t encode_zombie_tilt(float degrees){
    if(!(degrees==degrees))return 0;
    return uint8_t(int8_t(std::clamp(int(std::lround(degrees)),-127,127)));
}
inline uint16_t encode_zombie_arm(float degrees){
    if(!(degrees==degrees))return 0;
    float d=std::fmod(degrees,360.f);if(d<0)d+=360.f;
    return uint16_t(std::min(3599,int(std::lround(d*10.f))%3600)+1);
}
inline float zombie_arm(const Actor &a){return a.aim_angle?(a.aim_angle-1)*.1f:0.f;}
// Protocol 51: a survivor, resident or pet out of the car that is knocked down, dead or falling sends its body
// in pose: bit 7 Lying (the native state 0x23a is 10: down, `.thing_liedown`), bits 1-6 its tilt 0x44 in 3-degree
// steps + 32 (1..63; -93..93 degrees), bit 0 clear. Sent while Lying or |tilt| >= 30; the guest plays its own
// swing tilts (under 30) from the swing. pose 0: standing, as before.
constexpr uint8_t Lying=0x80;
constexpr float BodyTiltMin=30.f;
// Protocol 87: carry the whole death animation, including the first small tilt.
// Only a non-pet survivor or resident can use this marker in visual.
constexpr uint16_t DeadHuman=9;
inline uint8_t encode_body(float tilt,bool lying,bool dead=false){
    if(!std::isfinite(tilt))tilt=0.f;
    if(!lying&&!dead&&std::fabs(tilt)<BodyTiltMin)return 0;
    const int code=std::clamp(int(std::lround(tilt/3.f)),-31,31)+32;
    return uint8_t((lying?Lying:0)|(code<<1));
}
inline bool body_down(const Actor &a){return (a.kind==1||a.kind==4)&&!(a.pose&InVehicle)&&((a.pose>>1)&63);}
inline bool body_lying(const Actor &a){return body_down(a)&&(a.pose&Lying);}
inline bool dead_human(const Actor &a){
    return !a.upper&&a.visual==DeadHuman&&body_down(a)&&!body_lying(a);
}
inline float body_tilt(const Actor &a){return body_down(a)?float((((a.pose>>1)&63)-32)*3):0.f;}
inline bool survivor_pose_ok(uint8_t pose){return !pose||((pose&InVehicle)&&pose<16)||(!(pose&InVehicle)&&((pose>>1)&63));}
// Protocol 52: a pet (kind 1 or 4 with upper) sends its character's foot offset (.footoff.x and .footoff.y, floats
// 0x124 and 0x128: 6 down for a dog, cat or rat) in aim_angle, which a pet's draw (0x489c60) never reads:
// 1 + (x + 16) * 64 + (y + 32), x whole pixels -16..15, y -32..31 (1..2048). 0: none (drawn at its feet).
constexpr uint16_t PetFootMax=2048;
inline uint16_t encode_pet_foot(float x,float y){
    if(!std::isfinite(x))x=0.f;
    if(!std::isfinite(y))y=0.f;
    const int px=std::clamp(int(std::lround(x)),-16,15),py=std::clamp(int(std::lround(y)),-32,31);
    return uint16_t(1+(px+16)*64+(py+32));
}
struct PetFoot {float x,y;};
inline PetFoot pet_foot(const Actor &a){
    if(!a.upper||!a.aim_angle||a.aim_angle>PetFootMax)return {};
    const int v=a.aim_angle-1;
    return {float(v/64-16),float(v%64-32)};
}
// A guest's own car menu (Death Road Together): the items, as car-logic.df car-menu-setup builds them.
// word: 0 car-get-out (LET'S BOOGIE / GET OUT), 1 car-start, 2 car-go, 3 car-honk.
constexpr int CarWords=4;
// Native ignition switches to 3 while trying to start. Its menu stays
// on START THE CAR until a successful attempt changes the state to 1.
inline uint8_t vehicle_menu_pose(int state,bool ready){
    // State 2 is committed driveout, including the first slow frames.
    return uint8_t(InVehicle|((ready&&state!=2)?CarReady:0)|(state==-2?CarArriving:0)|
                   ((state==0||state==3)?CarStopped:0));
}
// Allow the native AI to act first. A parked follower can otherwise stay
// seated indefinitely. Measure consecutive simulation ticks, never wall time.
struct RideFollow {
    unsigned rider,leader,car;
    uint32_t last;
    unsigned ticks;
    bool boarding;
    bool due(unsigned bot,unsigned owner,unsigned vehicle,bool enter,uint32_t tick){
        if(!bot||!owner||bot==owner||!vehicle){*this={};return false;}
        if(bot!=rider||owner!=leader||vehicle!=car||boarding!=enter||tick-last>1){
            *this={bot,owner,vehicle,tick,0,enter};return false;
        }
        if(tick==last)return false;
        last=tick;
        if(++ticks<(enter?30u:10u))return false;
        ticks=0;return true;
    }
};
// The native menu is built on arrival and outlives the drive-in animation.
// Remember the initial attachment per seat, without changing the vehicle
// animation, available drive actions or the authoritative ignition state.
struct ArrivalMenu {
    unsigned vehicle=0,owner=0;
    bool initial=false;
    void observe(unsigned car,unsigned character,int state){
        if(!car||!character){*this={};return;}
        if(vehicle!=car||owner!=character){
            vehicle=car;owner=character;initial=state==-2;
        }
        if(state==0||state==2||state==3)initial=false;
    }
    uint8_t project(uint8_t pose)const{
        return initial&&pose==(InVehicle|CarReady)?uint8_t(pose|CarArriving):pose;
    }
};
// A Stay ballot belongs to the whole car. Ignore sustained drive commands
// until the host observes a short quiet interval in active play. Never
// count a paused frame, a duplicate tick or time spent on another map.
struct DepartureHold {
    uint32_t visit=0,last=0;
    unsigned quiet=0;
    bool blocked=false;
    void stay(uint32_t epoch,uint32_t tick){visit=epoch;last=tick;quiet=0;blocked=true;}
    void advance(uint32_t epoch,uint32_t tick){
        if(!blocked)return;
        if(epoch!=visit){blocked=false;return;}
        if(tick!=last){
            last=tick;
            if(++quiet>=8)blocked=false;
        }
    }
    bool suppress(uint32_t epoch,uint32_t tick){
        if(!blocked||epoch!=visit)return false;
        last=tick;quiet=0;return true;
    }
};
// Local host state only. Bridge short delivery gaps for a held accelerator.
// Never replay boarding, start, honk or exit. No queue or catch-up bursts.
struct DriveSample {
    uint64_t at=0;
    uint32_t epoch=0,car=0,generation=0;
    int character=0;
    void receive(unsigned word,uint64_t now,uint32_t visit,unsigned id,uint32_t life,int rider){
        *this={};
        if(word==2&&visit&&id&&id<=Capacity&&rider)
            *this={now,visit,id,life,rider};
    }
    bool live(uint64_t now,uint32_t visit,unsigned id,uint32_t life,int rider,bool enabled){
        if(!enabled||!car||epoch!=visit||car!=id||generation!=life||character!=rider||
           now<at||now-at>=84){
            *this={};return false;
        }
        return true;
    }
};
inline bool driver_can_depart(bool host_alive,bool host_aboard){
    return !host_alive||host_aboard;
}
inline bool car_choice_allowed(uint8_t pose,int word){
    if(!(pose&InVehicle)||!(pose&CarReady)||word<0||word>=CarWords)return false;
    if(word==1||word==2)return word==((pose&CarStopped)?1:2);
    return true;
}
// Native menurun keeps calling the chosen word while an action is held.
// The first press is reliable. Send a sustained action on ordinary input
// samples, so release, loss or a stall cannot leave a repeating command queued.
struct CarButton {
    uint64_t ready_at=0;
    uint8_t previous=7,held=0,drive=0;
    bool suspended(uint8_t pose,uint8_t buttons,uint64_t now)const{
        // The car briefly lurches above the menu speed while revving.
        // Preserve a live drive hold only. The host checks readiness on use.
        return pose==InVehicle&&drive==2&&(held&buttons)&&now>=ready_at&&now-ready_at<=350;
    }
    bool poll(unsigned word,uint8_t buttons,bool navigating,uint64_t now){
        const uint8_t down=buttons&7,edge=down&~previous;
        previous=down;
        if(navigating||(word!=1&&word!=2))held=0;
        else if(edge)held=edge;
        held&=down;
        drive=held?uint8_t(word):0;
        ready_at=now;
        return edge!=0;
    }
};
// The optional arrival row precedes the same three actions. Keep the
// driver's selection on the same action as that row appears or leaves.
// A suspended drive can resume at the accelerator without a new press.
inline int car_selection(int old_count,int selected,int count,uint8_t drive){
    if(count!=3&&count!=4)return 0;
    if(drive==1||drive==2)return count-3;
    if((old_count!=3&&old_count!=4)||selected<0||selected>=old_count)return 0;
    return std::max(0,selected+count-old_count);
}
inline int car_menu_items(uint8_t pose,int *word,const char **label){
    if(!(pose&InVehicle)||!(pose&CarReady))return 0;
    int n=0;
    if(pose&CarArriving){word[n]=0;label[n++]="LET'S BOOGIE";}
    if(pose&CarStopped){word[n]=1;label[n++]="START THE CAR";}else{word[n]=2;label[n++]="FLOOR IT!";}
    word[n]=3;label[n++]="HONK";word[n]=0;label[n++]="GET OUT";
    return n;
}
inline bool appearance_ready(uint32_t epoch,const Actor &actor,uint32_t look_epoch,uint32_t look_generation){
    return actor.kind!=4||actor.upper||(epoch==look_epoch&&actor.generation==look_generation);
}
struct Actors { uint32_t number; uint8_t count; Actor values[Batch]; };
struct ActorRemovals { uint32_t number; uint8_t count; uint16_t ids[RemovalBatch]; };
// A seat is bound to the actor in this exact committed scene.
// anim[seat]: bit 0 = facing (0/1), bits 1..2 = walk step (0..2), upper bits 0.
// attack_state[seat]: bits 0..3 = can attack, swinging, last attack accepted, ranged attack.
constexpr uint8_t AttackSwinging=2,AttackHitPause=16,AttackStateMask=31;
struct Position { int16_t x,y,z; };
// The recipient's own survivor movement state (Protocol 24), for the guest's own prediction.
// x,y pixels; vx,vy pixels per 60 Hz tick; gain and damp the native _human_update factors.
enum OwnFlag:uint8_t {
    OwnNoCollide=1,    // native t[0xc]&1, word t[0x54] or the global no-collision switch: no tile test
    OwnFrozen=2,       // native t[0xe]: velocity zeroed before the move
    OwnInputBlocked=4, // native word t[0x25e]: input ignored
    OwnUnsupported=8,  // a native movement mode the guest does not predict (vehicle, follower catch-up, ...)
    OwnPresent=16,     // the block is filled; otherwise every byte is zero
    OwnChainsaw=32,    // Protocol 27: the wielded weapon is a chainsaw (_chainsaw_anim) whose engine runs (byte t[0x208])
                       // with fuel: holding Attack keeps the swing countdown at 2 every tick
    OwnDoorReady=64,   // Host reports the survivor can attempt an unencumbered door crossing.
    OwnCarrying=128,   // Carrying a world object. Native gain and drag still come from the host.
    OwnFlagsMask=255
};
// ticks: the host's running count of native input ticks for this survivor (read_human_input calls), so the
// guest can tell a host tick that repeated or skipped an input packet from a real difference.
struct OwnMotion { float x=0,y=0,vx=0,vy=0,gain=0,damp=0; uint8_t flags=0; uint32_t ticks=0; uint8_t radius=0; };
constexpr float MaxOwnSpeed=64.f,MinOwnGain=0.1f,MaxOwnGain=4.f;
// Protocol 77. 0 means no countdown sample. 1..61 encode native
// zombie countdown 0..60, so a positively observed idle is unambiguous.
struct ActorPose { uint16_t id, generation; int16_t x,y,z; uint8_t anim; uint8_t phase=0; };
inline uint8_t attack_phase(int value){return value>=0&&value<=60?uint8_t(value+1):0;}
struct CarWheelHistory {
    uint32_t tick=0; // Newest native game tick. Bit 0 is its wheel frame.
    uint16_t bits=0;
    uint8_t count=0;
    void record(uint32_t next,unsigned frame){
        if(count&&next==tick)return;
        if(count&&next-tick!=1){bits=0;count=0;}
        tick=next;bits=uint16_t((bits<<1)|(frame&1));count=uint8_t(std::min(16,int(count)+1));
    }
};
struct PlayerMotion {
    uint32_t epoch,frame; uint8_t room,mask;
    Position positions[4]; uint8_t anim[4]={}; uint32_t input_ack=0; // input_ack: newest applied MissionInput counter
    uint16_t weapon[4]={}; uint8_t attack_ack[4]={}; uint8_t attack_state[4]={};
    OwnMotion own{};
    ActorPose arrival_car{}; // Shares the per-tick send while the guest is in the arriving car.
    CarWheelHistory arrival_wheels{};
    WeaponPose wield[4]{};
    uint32_t tick=0;
    PlayerAction actions[4]{};
};
// Protocol 74 ActorMotion carries a host tick and the positions of moving zombies, residents and props.
// The nearest 12 can update each native step, the wider set at 30 Hz. Poses are sorted by id. Spawns, despawns, kind and state changes stay on the reliable scene; the guest applies a
// pose only to an actor it already has with the same generation (low 16 bits) and ignores the rest.
// anim: bit 0 facing, bits 1..2 walk step (0..2), bits 3..4 zombie pose.
constexpr int ActorMotionMax=54, MotionNearest=39; // 15 rotation slots, at most five sweeps for 112 actors
struct ActorMotion { uint32_t epoch, frame, tick; uint8_t room, count; ActorPose poses[ActorMotionMax]; };
constexpr size_t ActorMotionHeader=offsetof(ActorMotion,poses);
// Host-side applied control state (and the guest's local sample). Not sent on the wire since Protocol 24.
struct Input { uint32_t epoch; int8_t x,y; uint8_t buttons; uint16_t aim=0; int8_t weapon_steps=0; uint8_t attack_seq=0; }; // 0 uses native aiming; 1..3600 encode tenths of a degree.
// Protocol 25 guest-to-host MissionInput retains the newest-wins Protocol 24 counters.
// An optional door hint names a tile and the guest's current actor. The host resolves the link.
// It carries the complete current state, so a lost packet loses nothing:
//   held     - buttons held now (bit 0 Attack, 1 Special, 2 Use);
//   presses  - running press counters per button (0 Attack, 1 Special, 2 Use, 3 Tab), wrapping at 256;
//   wheel_total - running weapon-wheel notch total, wrapping at 65536;
//   attack_seq  - prediction id of the newest Attack press (one per Attack press, 1..255);
//   sent_ms  - guest send clock (ms, wraps); scene_ack - newest scene the guest committed.
// All counters restart at zero for each mission epoch and each new connection.
enum PressIndex:uint8_t {PressAttack,PressSpecial,PressUse,PressTab,PressKinds};
struct TickInput {int8_t x,y;uint8_t held,back;}; // back = packet distance, including zero for catch-up steps
struct InputState {
    uint32_t epoch, scene_ack;
    uint16_t aim, sent_ms;
    int16_t wheel_total;
    int8_t x, y;
    uint8_t held, attack_seq;
    uint8_t presses[PressKinds];
    DoorIntent door{};
    uint32_t step=0;
    uint8_t delay_ms=0,prior=0;
    TickInput history[3]{};
    uint8_t drive=0; // held ignition (1) or acceleration (2), never get-out or honk
};
static_assert(sizeof(DoorSite)==4 && sizeof(DoorIntent)==11 && sizeof(Frame)==112 && sizeof(InputState)==52);
enum MenuAction:uint8_t {OpenMenu=1,CloseMenu,SwapGear,CarMenu}; // CarMenu: a guest's car menu pick (target = word)
struct MenuCommand {uint32_t epoch,revision;uint8_t action,target,from,to,target_id=0;};
// One local roster position, including independent gear/status data for NPCs.
struct CrewEntry {
    uint32_t revision;
    uint8_t slot,id,owner,fielded,pet,pet_body,health,slots,bound;
    uint8_t look[offsetof(drnet::Character,rare)];
    int8_t stats[13];
    uint16_t weapons[3],stacks[3],carried[8];
    uint16_t default_action; // native fallback label, never an inventory cell
};
static_assert(sizeof(CrewEntry)<=224);
// The portrait ends just before Character::rare. Recover the display fields
// from this crew member, keeping gear, unlocks and event data out of the look.
inline drnet::Character crew_look(const CrewEntry &entry){
    drnet::Character look{};
    memcpy(&look,entry.look,sizeof(entry.look));
    if(look.special){
        look.rare=1;
        look.slots=entry.slots?entry.slots:1;
        look.health=std::min<unsigned>(entry.health,64);
    }
    return look;
}
inline bool valid_default_action(unsigned id,unsigned limit){
    return !id||(id<=1025&&id<limit);
}
// Host tracking is keyed by the life of a thing, not by the seat observing it.
struct ActionSource {
    uint32_t epoch=0,generation=0,last=0;
    uint16_t serial=0,prior=0;
    uint8_t held=0;
    ActionStamp capture(uint32_t ep,uint32_t gen,uint32_t tick,unsigned ticks,unsigned pause,bool zombie){
        if(epoch!=ep||generation!=gen){*this={};epoch=ep;generation=gen;}
        if(!ticks){prior=0;held=0;last=tick;return {};}
        if(!prior||ticks>prior||tick-last>60){
            if(!++serial)++serial;
            held=0;
        }
        // Contact freezes a human at tick 4. Preserve the elapsed hold on
        // subsequent samples even after the native pause counter clears.
        if(pause)held=uint8_t(5-pause);
        else if(held||(!zombie&&prior==4&&ticks==4&&tick!=last))held=5;
        last=tick;prior=uint16_t(ticks);
        const unsigned age=(zombie?std::max(ticks,60u):std::max(ticks,14u))-ticks;
        return {tick-age-held,serial};
    }
};
inline bool valid_stamp(ActionStamp stamp,uint32_t tick,unsigned count,bool zombie){
    if(!stamp.serial)return !stamp.start&&(!count||!tick);
    if(!count)return false;
    const unsigned age=std::max(count,zombie?60u:14u)-count;
    return tick-stamp.start>=age&&tick-stamp.start<=age+(zombie?0u:5u);
}
// Bystanders can board too. Count player seats against fielded crew owners,
// and limit unseated riders to the number of fielded companions.
struct CarOccupancy {
    unsigned boarded=0,total=0;
    bool show_count()const{return boarded&&boarded<=total;}
    bool full()const{return boarded&&boarded==total;}
};
inline CarOccupancy car_occupancy(const Actor *actors,unsigned n,uint8_t room,const CrewEntry (&roster)[8]){
    unsigned owners=0,riders=0,companions=0,others=0;
    CarOccupancy result;
    for(const auto &c:roster)if(c.id&&c.fielded&&c.health){
        ++result.total;
        if(!c.owner)++companions;
        else if(c.owner<=4)owners|=1u<<(c.owner-1);
    }
    for(unsigned i=0;i<n;++i){
        const auto &a=actors[i];
        if(a.room!=room||!in_vehicle(a))continue;
        if(a.kind==4)++others;
        else if(a.seat<4)riders|=1u<<a.seat;
    }
    result.boarded=std::min(companions,others);
    for(unsigned i=0;i<4;++i)if(owners&riders&(1u<<i))++result.boarded;
    return result;
}
struct MenuState {
    uint32_t epoch,revision;uint8_t deployed,opened,nearby[4],slots[4],notice[4],health[4];
    uint16_t weapons[4][3];
    uint16_t supplies[7],carried[4][8],stacks[4][3];
    uint8_t bound[4];
    int8_t stats[4][13];
};
#pragma pack(pop)
inline bool valid_door_sites(const Frame &f){
    if(f.door_count>DoorSites)return false;
    for(unsigned i=0;i<DoorSites;++i){
        const auto &d=f.doors[i];
        if(i>=f.door_count){if(d.column||d.row||d.facing||d.flags)return false;continue;}
        if(d.column>=Columns||d.row>=Rows||d.facing>3||d.flags>DoorEnterable||
           f.left+d.column>=f.room_columns||f.top+d.row>=f.room_rows)return false;
        for(unsigned j=0;j<i;++j)if(d.column==f.doors[j].column && d.row==f.doors[j].row)return false;
    }
    return true;
}
inline int door_distance(DoorSite d,int col,int row){
    const int dx=int(d.column)-col,dy=int(d.row)-row;return dx*dx+dy*dy;
}
inline void include_door(Frame &f,DoorSite site,int col,int row){
    unsigned i=0;
    const int distance=door_distance(site,col,row);
    while(i<f.door_count && door_distance(f.doors[i],col,row)<=distance)++i;
    if(i==DoorSites)return;
    if(f.door_count<DoorSites)++f.door_count;
    for(unsigned j=f.door_count-1;j>i;--j)f.doors[j]=f.doors[j-1];
    f.doors[i]=site;
}
inline bool can_enter_link(uint8_t type,int8_t state){return type==15 || (type==16 && state<=0);}
inline bool toward_door(float x,float y,unsigned facing){
    switch(facing){case 0:return -y>.5f;case 1:return x>.5f;case 2:return y>.5f;case 3:return -x>.5f;default:return false;}
}
// Distance along the input ray to the closed tile rectangle (in native pixels).
// An origin inside the tile has distance zero. A perpendicular or backward ray misses.
inline bool touches_door(float x,float y,float dx,float dy,unsigned tx,unsigned ty,float reach){
    if(!(x>=0 && y>=0 && x<8192 && y<8192) || tx>=512 || ty>=512)return false;
    float enter=0,leave=reach;
    auto axis=[&](float p,float v,float start){
        if(v==0)return p>=start && p<start+16;
        float a=(start-p)/v,b=(std::nextafter(start+16.f,start)-p)/v;
        if(a>b)std::swap(a,b);
        enter=std::max(enter,a);leave=std::min(leave,b);
        return enter<=leave;
    };
    return axis(x,dx,float(tx*16)) && axis(y,dy,float(ty*16));
}
// The AI target must be the centre of the actual open door. The follower
// must already be aligned with its mouth and within normal interaction reach.
inline bool follower_at_door(float x,float y,float gx,float gy,unsigned tx,unsigned ty,unsigned facing){
    if(tx>=512||ty>=512||facing>3||gx!=16*tx+8||gy!=16*ty+8)return false;
    int dx=(facing==1)-(facing==3),dy=(facing==2)-(facing==0);
    return toward_door(gx-x,gy-y,facing)&&touches_door(x,y,float(dx),float(dy),tx,ty,10.f);
}
struct DoorFollow {
    unsigned bot=0,leader=0,from=0,to=0;
    uint32_t since=0,last=0;
    bool waiting(unsigned id,unsigned owner,unsigned source,unsigned dest,uint32_t tick){
        if(!id||!owner||id==owner||source==dest||source>=200||dest>=200){*this={};return false;}
        if(id!=bot||owner!=leader||source!=from||dest!=to||tick-last>1)
            *this={id,owner,source,dest,tick,tick};
        last=tick;
        return tick-since>=30;
    }
};
inline DoorIntent predict_door(const Frame &f,const Actor &self,float x,float y,int8_t ix,int8_t iy,float reach=10.f){
    if(f.door_count>DoorSites || f.spectator || self.kind!=1 || self.seat!=f.seat || self.room!=f.room)return {};
    float dx=ix/127.f,dy=iy/127.f,mag=std::hypot(dx,dy);
    if(mag>1){dx/=mag;dy/=mag;}
    for(unsigned i=0;i<f.door_count;++i){
        const auto &site=f.doors[i];unsigned tx=f.left+site.column,ty=f.top+site.row;
        if(toward_door(dx,dy,site.facing) && touches_door(x,y,dx,dy,tx,ty,reach))
            return {self.id,self.generation,uint16_t(tx),uint16_t(ty),self.room};
    }
    return {};
}
struct DoorVisit {
    uint32_t epoch=0,first=0,recent[24]{};unsigned next=0;uint8_t room=0;bool used=false;
    void published(const Frame &f){
        if(!first||epoch!=f.epoch||room!=f.room){
            epoch=f.epoch;first=f.number;room=f.room;used=false;next=0;std::fill(recent,recent+24,0u);
        }
        recent[next]=f.number;next=(next+1)%24;
    }
    bool permits(const DoorIntent &d,uint32_t input_epoch,uint32_t ack,uint16_t id,uint32_t generation,uint8_t live_room,
                 int width,int height,uint64_t age_ms)const{
        return age_ms<=100 && !used && first && input_epoch==epoch && ack && std::find(recent,recent+24,ack)!=recent+24 && live_room==room &&
               d.room==room && d.id && d.id==id && d.generation && d.generation==generation &&
               d.x<512 && d.y<512 && int(d.x)<width && int(d.y)<height;
    }
};
inline bool same_door(const DoorIntent &a,const DoorIntent &b){
    return a.id==b.id && a.generation==b.generation && a.x==b.x && a.y==b.y && a.room==b.room;
}
// Host: the newest input packet drives each tick, so two packets that arrive together skip the older one. A door
// tap (a packet whose intent and direction the next packet drops) would then never drive a tick, though the
// guest's prediction stepped it and may already show the room behind that door. Such a packet keeps one tick:
// the tick after it is replaced applies its direction and intent, then the newer packet drives as usual.
struct DoorTap {
    DoorIntent door{};
    uint32_t useq=0,ack=0,tick=0;
    int8_t x=0,y=0;
    bool used=false;
    // Unused, or taken by the current tick (another poll of the same tick sees the same input).
    bool active(uint32_t ticks)const{return useq && (!used || tick==ticks);}
    // previous: the packet being replaced and its scene ack; applied: the newest packet a tick applied.
    void replace(const DoorIntent &previous,uint32_t previous_ack,int8_t px,int8_t py,uint32_t previous_useq,uint32_t applied,
                 const DoorIntent &next,int8_t nx,int8_t ny){
        if(useq && !used)return; // the oldest unapplied tap keeps its tick
        *this={};
        if(!previous.id || !previous_useq || previous_useq==applied || !(px||py))return;
        if(same_door(previous,next) && px==nx && py==ny)return; // the newer packet drives the same crossing
        door=previous;ack=previous_ack;x=px;y=py;useq=previous_useq;
    }
    // The tick `ticks` reads its input: true when this tap drives it.
    bool take(uint32_t ticks){
        if(useq && used && tick!=ticks)*this={};
        if(!useq)return false;
        if(!used){used=true;tick=ticks;}
        return true;
    }
};
inline uint64_t near_rows(const Frame &f){
    return f.near_count?((uint64_t(1)<<NearRows)-1)<<f.near_start:0;
}
inline bool near_position(const Frame &f,const Actor &a){
    const int first=(f.top+f.near_start)*64;
    return a.room==f.room && a.x<f.room_columns*64 && a.y<f.room_rows*64 && a.x>=f.left*64 && a.x<(f.left+Columns)*64 &&
           a.y>=first && a.y<first+int(NearRows)*64;
}
struct NearActors {
    uint16_t ids[Batch]{};
    bool includes(unsigned count,uint16_t id)const{
        return std::find(ids,ids+count,id)!=ids+count;
    }
    void select(Frame &f,const Actor *actors){
        const Actor *focus=nullptr;
        for(unsigned i=0;i<f.count;++i)if(actors[i].kind==1 && actors[i].seat==f.seat){focus=actors+i;break;}
        if(!focus||f.spectator||focus->room!=f.room||focus->x<0||focus->y<0)return;
        const int row=focus->y/64-f.top;
        if(row<0||row>=Rows||focus->x/64<f.left||focus->x/64>=f.left+Columns)return;
        f.near_start=uint8_t(std::clamp(row-int(NearRows/2),0,Rows-int(NearRows)));
        if(!near_position(f,*focus)){f.near_start=0;return;}
        int64_t distances[Batch]{};
        for(unsigned i=0;i<f.count;++i){
            const auto &a=actors[i];if(!near_position(f,a))continue;
            const int64_t dx=int(a.x)-focus->x,dy=int(a.y)-focus->y;
            const int64_t distance=a.id==focus->id?-1:dx*dx+dy*dy;
            unsigned at=0;
            while(at<f.near_count && distances[at]<=distance)++at;
            if(at==Batch)continue;
            if(f.near_count<Batch)++f.near_count;
            for(unsigned j=f.near_count-1;j>at;--j){ids[j]=ids[j-1];distances[j]=distances[j-1];}
            ids[at]=a.id;distances[at]=distance;
        }
    }
};


// Host-local selection. Keep the nearest 42 at full rate, and share the last
// 14 slots among other eligible poses by time since their last successful send.
// Omit only fields represented on the live stream. Keep the actual reliable baseline
// until a real upsert, including when a moving object stops at a different position.
inline bool streamed_change(Actor old,const Actor &a){
    if(a.kind<1||a.kind>4||(a.kind==3&&a.step))return false;
    // Takeoff and landing are reliable state changes. Losing the last
    // motion packet must not strand a chair above the ground.
    if(a.kind==3&&((old.z<0)!=(a.z<0)))return false;
    old.x=a.x;old.y=a.y;old.z=a.z;
    if(a.kind!=3){old.facing=a.facing;old.step=a.step;}
    if(a.kind==2){old.zombie_gait=a.zombie_gait;old.pose=uint8_t((old.pose&~3u)|(a.pose&3u));}
    return !memcmp(&old,&a,sizeof(a));
}
// ActorMotion updates the renderer, but own movement collides with the
// committed scene. Refresh a nearby pushed prop before its old box can
// straddle the player. Compare against the last reliable box so small
// movements accumulate. Include props moving both into and out of reach.
inline bool refresh_blocker(const Actor &old,const Actor &a,uint8_t room,float x,float y){
    if(!prop_blocks(a)||a.room!=room)return false;
    const int dx=int(a.x)-old.x,dy=int(a.y)-old.y;
    if(std::abs(dx)<=2&&std::abs(dy)<=2&&dx*dx+dy*dy<=4)return false;
    const auto near_player=[&](const Actor &v){
        const float cx=(v.x+int8_t(v.upper))*.25f;
        return std::abs(cx-x)<=v.seat*.5f+32.f&&std::abs(v.y*.25f-y)<=v.aim_angle*.1f+32.f;
    };
    return near_player(old)||near_player(a);
}
struct MotionCandidate { int64_t distance;uint64_t sent_us;uint16_t i; };
inline void select_motion_candidates(MotionCandidate *p,unsigned n){
    if(n<=ActorMotionMax)return;
    constexpr unsigned nearest=MotionNearest;
    auto closer=[](const MotionCandidate &a,const MotionCandidate &b){
        return a.distance!=b.distance?a.distance<b.distance:a.i<b.i;
    };
    std::nth_element(p,p+nearest,p+n,closer);
    std::nth_element(p+nearest,p+ActorMotionMax,p+n,[&](const MotionCandidate &a,const MotionCandidate &b){
        return a.sent_us!=b.sent_us?a.sent_us<b.sent_us:closer(a,b);
    });
}
static_assert(sizeof(OwnMotion)==30&&sizeof(PlayerMotion)==187);
static_assert(sizeof(ActorPose)==12&&ActorMotionHeader==14&&sizeof(ActorMotion)==14+ActorMotionMax*12);
// Actors grew to 229 bytes with Protocol 33's flash and fatigue, and to 253 with Protocol 43's fire; a reliable
// body may be 672 (704 - header).
static_assert(sizeof(Actor)==72);
static_assert(sizeof(TileRow)<=672 && sizeof(TileCol)<=672 && sizeof(Actors)<=672 && sizeof(ActorRemovals)<=224);
static_assert(sizeof(MenuState)<=224);
constexpr uint16_t UnknownTileSprite=0xffffu;
inline void shift_tiles(TileRow rows[Rows],int dx,int dy,uint16_t fill_sprite=0){
    if(!dx&&!dy)return;
    TileRow next[Rows]{};
    const bool wipe=dx<=-Columns||dx>=Columns||dy<=-Rows||dy>=Rows;
    for(int y=0;y<Rows;y++){
        next[y].row=uint8_t(y);
        const int sy=wipe?-1:(y+dy);
        for(int x=0;x<Columns;x++){
            const int sx=wipe?-1:(x+dx);
            if(sy>=0&&sy<Rows&&sx>=0&&sx<Columns){
                memcpy(next[y].sprite[x],rows[sy].sprite[sx],sizeof(next[y].sprite[x]));
                if(rows[sy].solid&(uint64_t(1)<<sx))next[y].solid|=uint64_t(1)<<x;
            }else if(fill_sprite){
                next[y].sprite[x][0]=fill_sprite;
            }
        }
    }
    memcpy(rows,next,sizeof(next));
}
struct Scene { Frame header{}; TileRow tiles[Rows]{}; Actor actors[Capacity]{}; };
struct Receiver {
    Scene staging{},shown{};
    uint64_t remaining_rows=0,remaining_cols=0;
    unsigned removed_recv=0,upserted_recv=0,expected_upserts=0,recipient=0;
    uint16_t removed_ids[Capacity]{};
    Actor upserted_actors[Capacity]{};
    bool pending=false;
    bool preview_ready()const{return pending && staging.header.near_count && upserted_recv>=staging.header.near_count;}
    bool try_finish_commit(){
        if(remaining_rows||remaining_cols||removed_recv<staging.header.removed_count||upserted_recv<expected_upserts)return true;
        if(staging.header.actor_delta==0){
            if(upserted_recv!=staging.header.count)return false;
            const unsigned split=staging.header.near_count;
            if(!split)memcpy(staging.actors,upserted_actors,sizeof(Actor)*upserted_recv);
            else std::merge(upserted_actors,upserted_actors+split,upserted_actors+split,upserted_actors+upserted_recv,
                            staging.actors,[](const Actor &a,const Actor &b){return a.id<b.id;});
        }else{
            unsigned bi=0,ri=0,ui=0,out=0;
            const unsigned base_n=shown.header.count;
            while(bi<base_n||ui<upserted_recv){
                if(bi<base_n&&ri<removed_recv&&shown.actors[bi].id==removed_ids[ri]){
                    if(ui<upserted_recv&&upserted_actors[ui].id==removed_ids[ri])return false; // Cannot both remove and upsert same id.
                    ++bi;++ri;continue;
                }
                if(ri<removed_recv&&(bi>=base_n||removed_ids[ri]<shown.actors[bi].id))return false; // Forged removal of non-existent id.
                if(out>=Capacity)return false;
                if(bi<base_n&&(ui>=upserted_recv||shown.actors[bi].id<upserted_actors[ui].id)){
                    staging.actors[out++]=shown.actors[bi++];
                }else if(bi<base_n&&shown.actors[bi].id==upserted_actors[ui].id){
                    staging.actors[out++]=upserted_actors[ui++];++bi;
                }else{
                    staging.actors[out++]=upserted_actors[ui++];
                }
            }
            if(ri!=removed_recv||out!=staging.header.count)return false;
        }
        unsigned seatMask=0;
        for(unsigned i=0;i<staging.header.count;i++){
            const auto &v=staging.actors[i];
            if(i&&v.id<=staging.actors[i-1].id)return false;
            if(v.kind==1){
                if(v.seat>3||(seatMask&(1u<<v.seat)))return false;
                seatMask|=1u<<v.seat;
                if(v.seat==staging.header.seat&&v.room!=staging.header.room)return false;
            }
        }
        if((staging.header.spectator&&(seatMask&(1u<<recipient)))||!(seatMask&(1u<<staging.header.seat)))return false;
        if(staging.header.near_count){
            Frame expected=staging.header;expected.near_count=0;expected.near_start=0;
            NearActors nearest{};nearest.select(expected,staging.actors);
            if(expected.near_count!=staging.header.near_count || expected.near_start!=staging.header.near_start)return false;
            for(unsigned i=0;i<expected.near_count;++i)if(!nearest.includes(expected.near_count,upserted_actors[i].id))return false;
        }
        shown=staging;pending=false;return true;
    }
    bool begin(Frame f,unsigned seat){
        // A newer full room may supersede an interrupted room. Deltas depend on the last full commit.
        if(pending && (f.number<=staging.header.number||f.epoch<staging.header.epoch||
           (f.epoch==staging.header.epoch && f.room==staging.header.room)||
           f.actor_delta||f.changed_rows!=AllRows||f.changed_cols))return false;
        if(!f.epoch||!f.number||f.number<=shown.header.number||f.seat>3||f.spectator>1||(f.seat!=seat)!=bool(f.spectator)||
           !seat||seat>3||!f.room_columns||!f.room_rows||f.room_columns>512||f.room_rows>512||f.room>=200||!f.count||f.count>Capacity||
           f.exit_marker_eligible>1||f.siege_label>1||f.clock_minute>HiddenClock||f.clock_day>9999||(f.clock_minute==HiddenClock&&f.clock_day)||f.actor_delta>1)return false;
        if(f.precipitation>1000||(f.room&&f.precipitation)||!f.interaction.valid()||!valid_arrival_camera(f.arrival_camera,f.room_columns,f.room_rows)||
           !valid_door_sites(f)||f.near_count>Batch||f.near_count>f.count||
           (f.near_count?(f.near_start>Rows-NearRows||f.spectator||f.actor_delta||f.changed_rows!=AllRows||f.changed_cols):f.near_start!=0))return false;
        bool new_room=!shown.header.number||shown.header.epoch!=f.epoch||shown.header.room!=f.room;
        if(!new_room&&(f.room_columns!=shown.header.room_columns||f.room_rows!=shown.header.room_rows))return false;
        if(new_room&&f.actor_delta!=0)return false;
        if(f.actor_delta==0){
            if(f.removed_count||f.upserted_count)return false;
        }else{
            if(f.removed_count>shown.header.count||f.upserted_count>f.count||f.upserted_count>Capacity)return false;
        }
        const int room_cols=int(new_room?f.room_columns:shown.header.room_columns);
        const int room_rows=int(new_room?f.room_rows:shown.header.room_rows);
        if(f.left<0||f.top<0||f.left>std::max(0,room_cols-Columns)||f.top>std::max(0,room_rows-Rows))return false;
        if((f.changed_rows&~AllRows)||(f.changed_cols&~AllRows)||(new_room&&(f.changed_rows!=AllRows||f.changed_cols!=0)))return false;
        // Staging starts identical to the last committed tile window. Shift in place
        // when the camera window scrolls within the same room before applying delta rows/cols.
        if(!new_room&&(f.left!=shown.header.left||f.top!=shown.header.top))
            shift_tiles(staging.tiles,f.left-shown.header.left,f.top-shown.header.top,0);
        recipient=seat;staging.header=f;remaining_rows=f.changed_rows;remaining_cols=f.changed_cols;
        removed_recv=0;upserted_recv=0;expected_upserts=f.actor_delta?f.upserted_count:f.count;
        pending=true;
        return try_finish_commit();
    }
    bool tile(const TileRow &r,int sprites){
        if(!pending||r.number!=staging.header.number||r.row>=Rows||(r.solid&~AllRows))return false;
        uint64_t bit=uint64_t(1)<<r.row;
        const auto prefix=remaining_rows&near_rows(staging.header);
        if(!prefix && upserted_recv<staging.header.near_count)return false;
        const auto ordered=prefix?prefix:remaining_rows;
        if(!(ordered&bit)||(ordered&(bit-1)))return false;
        for(auto &cell:r.sprite)for(auto id:cell)if(id>=sprites)return false;
        staging.tiles[r.row]=r;remaining_rows^=bit;
        return try_finish_commit();
    }
    bool col(const TileCol &c,int sprites){
        if(!pending||remaining_rows||c.number!=staging.header.number||c.col>=Columns||(c.solid&~AllRows))return false;
        uint64_t bit=uint64_t(1)<<c.col;
        if(!(remaining_cols&bit)||(remaining_cols&(bit-1)))return false;
        for(auto &cell:c.sprite)for(auto id:cell)if(id>=sprites)return false;
        for(int y=0;y<Rows;y++){
            memcpy(staging.tiles[y].sprite[c.col],c.sprite[y],sizeof(c.sprite[y]));
            if(c.solid&(uint64_t(1)<<y))staging.tiles[y].solid|=bit;
            else staging.tiles[y].solid&=~bit;
        }
        remaining_cols^=bit;
        return try_finish_commit();
    }
    bool removals(const ActorRemovals &rem){
        if(!pending||remaining_rows||remaining_cols||staging.header.actor_delta!=1||upserted_recv||
           rem.number!=staging.header.number||!rem.count||rem.count>RemovalBatch||
           removed_recv+rem.count>staging.header.removed_count)return false;
        for(int i=0;i<rem.count;i++){
            const uint16_t id=rem.ids[i];
            if(!id||id>Capacity||(removed_recv&&id<=removed_ids[removed_recv-1]))return false;
            removed_ids[removed_recv++]=id;
        }
        return try_finish_commit();
    }
    bool actors(const Actors &a,int sprites){
        const unsigned split=staging.header.near_count;
        const bool prefix=split && upserted_recv<split;
        if(!pending||(prefix?((remaining_rows&near_rows(staging.header))!=0||upserted_recv!=0||a.count!=split):remaining_rows!=0)||
           remaining_cols||removed_recv<staging.header.removed_count||
           a.number!=staging.header.number||!a.count||a.count>Batch||upserted_recv+a.count>expected_upserts)return false;
        unsigned seats=0;
        for(int i=0;i<a.count;i++){
            const auto &v=a.values[i];
            const unsigned index=upserted_recv+i;
            if(!valid_attachment(v)||!prop_style_valid(v))return false;
            if(!v.id||v.id>Capacity||!v.generation||(index && index!=split && v.id<=(i?a.values[i-1].id:upserted_actors[index-1].id))||
               v.room>=200||!v.kind||v.kind>4||v.facing>1||v.weapon>1025||v.aim_angle>3600||v.swing_ticks>15||
               v.flash<-FlashLimit||v.flash>FlashLimit||!drfire::valid_fire(v.fire,v.fire_w,v.fire_h))return false;
            const unsigned action_count=v.kind==2?v.weapon:(v.kind==1||v.kind==4)&&!v.upper?v.swing_ticks:0;
            if(!valid_stamp(v.action,staging.header.tick,action_count,v.kind==2))return false;
            if((v.item_dx||v.item_dy||v.item_turn)&&(v.kind!=3||v.step||fire_only(v)||dropped_ember(v)||(v.pose&LyingWeapon)))return false;
            if(!valid_weapon_pose(v.wield,((v.kind==1||v.kind==4)&&!v.upper)?v.weapon:0))return false;
            if(std::abs(int(v.shake_x))>64||std::abs(int(v.shake_y))>64||
               (v.kind==3&&(v.shake_x||v.shake_y))||((v.kind!=1&&v.kind!=4)&&v.head_ticks))return false;
            if(v.zombie_gait>6||(v.zombie_gait&3)==3||(v.kind!=2&&v.zombie_gait))return false;
            const bool pet=(v.kind==1||v.kind==4)&&v.upper;
            if(v.pet_pose>15||v.pet_tilt==-128||(!pet&&(v.pet_pose||v.pet_tilt)))return false;
            if(v.hit_pause&&(v.hit_pause>5||v.swing_ticks!=4||(v.kind!=1&&v.kind!=4)))return false;
            if(v.kind==1){
                if(v.seat>3||v.step>2)return false;
                if(v.seat==staging.header.seat&&v.room!=staging.header.room)return false;
            }else if(v.kind==2){
                // aim_angle and swing_ticks: checked above
                if(v.step>1||v.pose>ZombiePoseMax||v.weapon>1023||v.flash||v.fatigue)return false;
            }else if(v.kind==3&&v.pose==FireOnly){
                // Flames only: nothing else of a prop.
                if(!drfire::burning(v.fire)||v.visual||v.upper||v.step||v.seat||v.weapon||v.aim_angle||v.swing_ticks||
                   v.flash||v.fatigue)return false;
            }else if(dropped_ember(v)){
                if(!v.visual||v.visual>=sprites||v.step||v.seat||v.weapon||v.aim_angle||
                   v.swing_ticks||v.flash||v.fatigue)return false;
            }else if(prop_blocks(v)){
                if(!v.visual||v.visual>=sprites||!v.seat||!v.aim_angle||v.step||v.weapon||v.swing_ticks||v.flash||v.fatigue||
                   (v.pose&~(PropBlocker|PropNotMelee)))return false;
            }else if(v.kind==3&&(!v.visual||v.visual>=sprites||(v.weapon&&!(v.pose&LyingWeapon))||v.swing_ticks||v.step>2||v.fatigue||
                                 (!v.step&&(v.flash||((v.seat||v.aim_angle)&&(v.pose||!v.seat))))||v.pose>(LyingWeapon|WeaponCentred)||
                                 ((v.step||!(v.pose&LyingWeapon))&&(v.pose||v.upper))))return false;
            if((v.kind==1||v.kind==4)&&(v.upper>drnet::MaxPetBank||v.step>2||!survivor_pose_ok(v.pose)||v.fatigue>FatigueLimit||
                                        (v.upper&&v.aim_angle>PetFootMax)||(!v.upper&&v.visual&&!dead_human(v))))return false;
            if(prefix){
                if(!near_position(staging.header,v))return false;
                if(v.kind==1){
                    if(seats&(1u<<v.seat))return false;
                    seats|=1u<<v.seat;
                }
            }else if(split){
                for(unsigned j=0;j<split;++j)if(upserted_actors[j].id==v.id)return false;
            }
        }
        if(prefix && !(seats&(1u<<staging.header.seat)))return false;
        memcpy(upserted_actors+upserted_recv,a.values,sizeof(Actor)*a.count);
        upserted_recv+=a.count;
        return try_finish_commit();
    }
};
inline bool tile_solid(const Scene &scene,int qx,int qy){
    if(qx<0||qy<0)return true;
    const int tx=qx>>6,ty=qy>>6;
    if(tx>=scene.header.room_columns||ty>=scene.header.room_rows)return true;
    const int rx=tx-scene.header.left,ry=ty-scene.header.top;
    if(rx<0||rx>=Columns||ry<0||ry>=Rows)return true;
    return (scene.tiles[ry].solid&(uint64_t(1)<<rx))!=0;
}
// Range checks written so that NaN and infinities fail.
inline bool valid_own_motion(const OwnMotion &o){
    if(!(o.flags&OwnPresent)){static const OwnMotion zero{};return memcmp(&o,&zero,sizeof(o))==0;}
    if((o.flags&~OwnFlagsMask)||o.radius>128)return false;
    if((o.flags&OwnDoorReady)&&(o.flags&(OwnFrozen|OwnNoCollide|OwnInputBlocked|OwnUnsupported|OwnCarrying)))return false;
    if(!(o.x>=0.f&&o.x<8192.f&&o.y>=0.f&&o.y<8192.f))return false;
    if(!(std::fabs(o.vx)<=MaxOwnSpeed&&std::fabs(o.vy)<=MaxOwnSpeed))return false;
    return o.gain>=MinOwnGain&&o.gain<=MaxOwnGain&&o.damp>=0.f&&o.damp<=1.f;
}
// A filled own block describes the recipient's seat, which the motion must carry, at the same quarter pixel.
inline bool own_motion_matches(const PlayerMotion &m,unsigned seat){
    if(!(m.own.flags&OwnPresent))return true;
    if(seat>=4||!(m.mask&(1u<<seat)))return false;
    return int16_t(m.own.x*4.f)==m.positions[seat].x&&int16_t(m.own.y*4.f)==m.positions[seat].y;
}
inline uint8_t zombie_gait(unsigned leg,unsigned flop){
    return uint8_t(std::min(leg,2u)|((flop&1u)<<2));
}
inline uint8_t actor_anim(const Actor &a){
    return uint8_t((a.facing&1u)|(std::min<unsigned>(2,a.step)<<1)|((a.pose&3u)<<3)|(a.zombie_gait<<5));
}
// bytes: the received body size. Ids strictly ascending (no repeats), every field in range.
inline bool valid_actor_motion(const ActorMotion &m,size_t bytes){
    if(!m.epoch||!m.frame||m.room>=200||!m.count||m.count>ActorMotionMax)return false;
    if(bytes!=ActorMotionHeader+size_t(m.count)*sizeof(ActorPose))return false;
    for(int i=0;i<m.count;i++){
        const auto &p=m.poses[i];
        if(!p.id||p.id>Capacity||(i&&p.id<=m.poses[i-1].id))return false;
        if(p.phase>61||((p.anim>>5)&3u)>2||((p.anim>>1)&3u)>2)return false;
    }
    return true;
}
inline bool valid_motion_wire(const PlayerMotion &m){
    if(!m.epoch||!m.frame||m.room>=200||!m.mask||(m.mask&~15))return false;
    if(!valid_own_motion(m.own))return false;
    const auto &car=m.arrival_car;
    if(car.phase)return false;
    if(car.id?(car.id>Capacity||car.anim<2||car.anim>5):(car.generation||car.x||car.y||car.z||car.anim))return false;
    const auto &w=m.arrival_wheels;
    if(car.id){
        if(!w.count||w.count>16||(w.bits>>w.count)||((car.anim>>1)-1)!=(w.bits&1))return false;
    }else if(w.tick||w.bits||w.count)return false;
    for(int i=0;i<4;i++){
        const auto &a=m.actions[i];
        if(a.aim>3600||a.ticks>15||a.pause>5||(a.pause&&a.ticks!=4)||
           !valid_stamp(a.stamp,m.tick,a.ticks,false)||(!(m.mask&(1u<<i))&&(a.aim||a.ticks))||
           (a.ticks&&!(m.attack_state[i]&AttackSwinging)))return false;
        if(!valid_weapon_pose(m.wield[i],m.weapon[i]))return false;
        if(m.mask&(1u<<i)){
            if((m.anim[i]&~7u)||(m.anim[i]>>1)>2)return false;
            if(m.weapon[i]>1025||(m.attack_state[i]&~AttackStateMask)||(!m.attack_ack[i]&&(m.attack_state[i]&4u))||
               ((m.attack_state[i]&AttackHitPause)&&!(m.attack_state[i]&AttackSwinging)))return false;
        }else if(m.anim[i]||m.weapon[i]||m.attack_ack[i]||m.attack_state[i])return false;
    }
    return true;
}
// A ballot suspends the normal motion stream. Return a newly declined
// attack on the last complete pose for this recipient. Never synthesize
// an input acknowledgement or a motion tick from a partial scene anchor.
inline bool ballot_decline(PlayerMotion &pose,unsigned seat,uint32_t epoch,uint8_t room,
                           uint8_t press,uint64_t sent_us,uint64_t reply_us,uint64_t now_us){
    if(!seat||seat>=4||!press||!sent_us||now_us<sent_us||now_us-sent_us>1000000||
       (reply_us&&(now_us<reply_us||now_us-reply_us<50000))||
       pose.epoch!=epoch||pose.room!=room||!(pose.own.flags&OwnPresent)||
       !valid_motion_wire(pose)||!own_motion_matches(pose,seat)||pose.attack_ack[seat]==press)return false;
    pose.attack_ack[seat]=press;
    pose.attack_state[seat]&=uint8_t(~4u);
    return true;
}
inline bool motion_applicable(const PlayerMotion &m,const Receiver &r){
    const auto &s=r.shown;
    if(!s.header.number||m.epoch!=s.header.epoch||m.room!=s.header.room||m.frame<s.header.number)return false;
    unsigned present=0;
    for(int i=0;i<s.header.count;i++){
        const auto &a=s.actors[i];
        if(a.kind==1&&a.room==m.room)present|=1u<<a.seat;
    }
    return (m.mask&present)!=0;
}
inline bool valid_motion(const PlayerMotion &m,const Receiver &r){
    if(!valid_motion_wire(m)||!motion_applicable(m,r))return false;
    const auto &s=r.shown;
    unsigned remaining=m.mask;
    for(int i=0;i<s.header.count&&remaining;i++){
        const auto &a=s.actors[i];
        if(a.kind==1&&a.room==m.room)remaining&=~(1u<<a.seat);
    }
    return remaining==0;
}
inline bool valid_input_state(const InputState &v,uint64_t sequence=UINT64_MAX){
    if(v.delay_ms>150||v.prior>3||v.drive>2)return false;
    if(v.drive&&(v.x||v.y||v.held||v.aim||v.door.id))return false;
    unsigned back=0;
    for(unsigned k=0;k<3;k++){
        const auto &h=v.history[k];
        if(k>=v.prior){if(h.x||h.y||h.held||h.back)return false;continue;}
        if(h.x==-128||h.y==-128||h.held>7||h.back<back||h.back>back+1||h.back>=sequence)return false;
        back=h.back;
    }
    return v.epoch&&v.x!=-128&&v.y!=-128&&(v.held&~7)==0&&v.aim<=3600;
}
constexpr uint8_t MaxPressesPerPacket=4, MaxQueuedPresses=8;
constexpr int MaxWheelPerPacket=8, MaxPendingWeaponSteps=12;
// Host baselines of one guest's running totals. Kept apart from HostInputLatch so a menu, death or
// view reset (which clears queued presses) never turns the totals already seen into a burst.
// Cleared with the peer on reconnect; restarts at zero on a new epoch.
struct InputCounters {
    uint32_t epoch=0;
    uint8_t presses[PressKinds]={};
    uint16_t wheel=0;
    // New presses per button since the baseline (wraps; a counter that went backwards gives 0),
    // capped at MaxPressesPerPacket, and the wheel delta capped at +-MaxWheelPerPacket.
    // The baselines always advance to the packet's totals, so discarded deltas never return.
    // A packet from an older epoch changes nothing and returns false.
    bool take(const InputState &v,uint8_t out[PressKinds],int &wheel_out){
        memset(out,0,PressKinds);wheel_out=0;
        if(v.epoch<epoch)return false;
        if(v.epoch!=epoch){*this={};epoch=v.epoch;}
        for(int i=0;i<PressKinds;i++){
            const uint8_t d=uint8_t(v.presses[i]-presses[i]);
            out[i]=d>=128?0:(d>MaxPressesPerPacket?MaxPressesPerPacket:d);
            presses[i]=v.presses[i];
        }
        const int wd=int(int16_t(uint16_t(uint16_t(v.wheel_total)-wheel)));
        wheel_out=std::clamp(wd,-MaxWheelPerPacket,MaxWheelPerPacket);
        wheel=uint16_t(v.wheel_total);
        return true;
    }
};
// The host may render several times without running human_update. Only
// expire unpolled edges after two simulation ticks. A melee contact can
// suspend human_input for five ticks while the world clock keeps running.
// Contact can leave 2, 3 or 4 on the swing clock. Never extend a stun or a
// blocked input, and never restart the wall-clock limit on repeat hits.
struct AttackPollWindow {
    uint32_t first=0;
    uint64_t since=0;
    bool active=false,contact=false;
    bool expired(uint32_t tick,uint64_t now,int swing=0,unsigned freeze=0,bool blocked=false){
        if(!active){first=tick;since=now;active=true;}
        if(blocked||swing<2||swing>4)contact=false;
        else if(freeze&&freeze<=5)contact=true;
        return tick-first>=(contact?6u:2u)||now<since||now-since>=100;
    }
};
// A held input can begin its native animation a few ticks after the edge.
// Only defer the answer. Never synthesize an input or extend a released tap.
struct AttackEvaluation {
    uint32_t epoch=0,life=0,world=0,step=0;
    uint16_t actor=0,weapon=0;
    uint8_t room=0;
    uint64_t since=0;
    enum Result { Reject, Await, Accept };
    Result check(uint32_t tick,uint32_t input_tick,uint64_t now,unsigned cooldown,
                 int previous,int current,bool same_actor,bool held,bool blocked)const{
        if(!same_actor||blocked)return Reject;
        const unsigned age=tick-world,steps=input_tick-step;
        const bool started=current>=13&&current>previous;
        // Keep immediate native decisions, including a final use that
        // changes the equipped item. Never accept a continuing old swing.
        if(now<since||now-since>150)return Reject;
        if(!steps&&age<=1&&started)return Accept;
        if(previous||cooldown==0||cooldown>6||!held||age>cooldown+1||
           steps>cooldown+1)return Reject;
        if(started)return Accept;
        return age<cooldown+1&&steps<cooldown+1?Await:Reject;
    }
};
// Applies a guest's state to the host's native input, one tick at a time. Each counted press becomes
// exactly one native rising edge: queued presses are released one per tick, with a released tick
// between two presses of the same button, so taps are never merged or repeated.
struct HostInputLatch {
    Input input{};
    uint8_t queued[PressKinds]={};
    uint8_t active_buttons=0,pending_attack_seq=0,attack_seq_tail=0;
    uint8_t dropped_attack_seq=0; // prediction id of the newest Attack press discarded by drop_mask
    int pending_weapon_steps=0;
    void reset(){*this={};}
    void clear_presses(){memset(queued,0,sizeof(queued));active_buttons=0;pending_attack_seq=0;}
    // drop_mask: press kinds (bit per PressIndex) whose new presses are discarded, e.g. stale or held input.
    // Returns true when the movement direction changed.
    bool receive(const InputState &v,InputCounters &c,uint8_t drop_mask,bool drop_wheel,uint32_t seq,uint32_t &direction_sequence){
        uint8_t d[PressKinds];int wheel=0;
        if(!c.take(v,d,wheel))return false; // older epoch: ignored
        if(v.epoch!=input.epoch){clear_presses();attack_seq_tail=0;pending_weapon_steps=0;}
        for(int i=0;i<PressKinds;i++){
            if(drop_mask&(1u<<i)){
                if(i==PressAttack&&d[i]&&v.attack_seq)dropped_attack_seq=v.attack_seq;
                continue;
            }
            const int q=int(queued[i])+d[i];
            queued[i]=uint8_t(q>MaxQueuedPresses?MaxQueuedPresses:q);
            if(i==PressAttack&&d[i])attack_seq_tail=v.attack_seq;
        }
        if(wheel&&!drop_wheel)
            pending_weapon_steps=std::clamp(pending_weapon_steps+wheel,-MaxPendingWeaponSteps,MaxPendingWeaponSteps);
        const auto dir=[](int a){return (a>0)-(a<0);};
        const bool turned=v.epoch!=input.epoch||dir(v.x)!=dir(input.x)||dir(v.y)!=dir(input.y);
        if(turned)direction_sequence=seq;
        input={v.epoch,v.x,v.y,uint8_t(v.held&7),v.aim};
        return turned;
    }
    uint8_t poll_tick_buttons(uint8_t levels=255){
        uint8_t out=0;
        for(int b=0;b<3;b++){
            const uint8_t bit=uint8_t(1u<<b);
            if(queued[b]){
                if(active_buttons&bit)continue; // one released tick so the next press is a new edge
                out|=bit;--queued[b];
                if(b==PressAttack&&attack_seq_tail){
                    // Prediction ids run one per Attack press, so earlier queued presses get earlier ids.
                    int s=int(attack_seq_tail)-int(queued[b]);
                    while(s<1)s+=255;
                    pending_attack_seq=uint8_t(s);
                }
            }else if(input.buttons&levels&bit)out|=bit;
        }
        active_buttons=out;
        return out;
    }
    uint8_t consume_attack_seq(){
        const uint8_t s=pending_attack_seq;pending_attack_seq=0;return s;
    }
    // The newest discarded Attack press (stale or held back), to acknowledge as not accepted; 0 if none.
    uint8_t take_dropped_attack(){
        const uint8_t s=dropped_attack_seq;dropped_attack_seq=0;return s;
    }
    // The survivor is not reading input (a stunned or blocked survivor skips _human_input): its queued and
    // released Attack presses are rejected. Returns the newest prediction id to acknowledge as not accepted.
    uint8_t drop_attacks(){
        uint8_t id=pending_attack_seq;
        if(queued[PressAttack]){id=attack_seq_tail;queued[PressAttack]=0;}
        pending_attack_seq=0;
        return id;
    }
    // The vote opened after admission, before a native input read. Only
    // cancel unpolled edges. A polled press still owns its evaluation.
    uint8_t cancel_ballot_queue(Input &current){
        if(!queued[PressAttack])return 0;
        queued[PressAttack]=0;
        input.buttons&=uint8_t(~1u);
        current.buttons&=uint8_t(~1u);
        return attack_seq_tail;
    }
    bool consume_tab(){
        if(!queued[PressTab])return false;
        --queued[PressTab];return true;
    }
};
// Host-only. Never move a live object or restore health/state from a historical sample.
struct ZombieTrail {
    struct Point {uint64_t ms;float x,y,r;};
    Point samples[20]{};
    uint32_t epoch=0,generation=0;
    uint8_t room=0,head=0,count=0;
    void record(uint32_t ep,uint32_t gen,uint8_t rm,Point v){
        if(!(v.x>=0&&v.x<8192&&v.y>=0&&v.y<8192&&v.r>0&&v.r<=32)){count=0;return;}
        if(ep!=epoch||gen!=generation||rm!=room){epoch=ep;generation=gen;room=rm;count=0;}
        if(count){
            const auto &prev=samples[(head+19)%20];
            if(v.ms-prev.ms>70||std::abs(v.x-prev.x)>12||std::abs(v.y-prev.y)>12)count=0;
        }
        samples[head]=v;head=(head+1)%20;if(count<20)++count;
    }
    bool sample(uint32_t ep,uint32_t gen,uint8_t rm,uint64_t now,unsigned delay,Point &out)const{
        if(!count||!delay||delay>200||delay>now||ep!=epoch||gen!=generation||rm!=room)return false;
        const auto when=now-delay;
        auto right=samples[(head+19)%20];
        if(now-right.ms>70||when>right.ms)return false;
        for(unsigned i=0;i<count;i++){
            const auto &a=samples[(head+19-i)%20];
            if(a.ms<=when){
                const float t=right.ms>a.ms?float(when-a.ms)/float(right.ms-a.ms):0.f;
                out={when,a.x+t*(right.x-a.x),a.y+t*(right.y-a.y),std::min(a.r,right.r)};
                return true;
            }
            right=a;
        }
        return false;
    }
};
struct InputHistory {
    TickInput tail[4]{};
    uint32_t step=0;
    unsigned count=0;
    void stamp(InputState &v,unsigned steps,uint32_t delay){
        for(unsigned i=0;i<count;i++)++tail[i].back;
        for(unsigned i=0;i<std::min(steps,4u);i++){
            memmove(tail+1,tail,3*sizeof(TickInput));
            tail[0]={v.x,v.y,v.held,0};++step;count=std::min(4u,count+1);
        }
        v.step=step;v.delay_ms=uint8_t(std::min(150u,delay));
        v.prior=uint8_t(count?count-1:0);
        for(unsigned k=0;k<v.prior;k++)v.history[k]=tail[k+1];
    }
};
// Playback is advanced only by native input polls, never by incoming packet volume.
// A one-tick reserve absorbs a missing datagram. Hard gaps rebase, never fast-forward.
// History cannot create presses: the existing bounded counters own all rising edges.
struct InputPlayback {
    struct Sample {TickInput input;uint32_t seq,dir;};
    Sample queue[5]{};
    unsigned count=0;
    uint32_t newest=0,epoch=0,last_seq=0;
    bool prime=false;
    void bypass(const InputState &v,uint32_t seq){
        count=0;prime=false;newest=v.step;epoch=v.epoch;last_seq=seq;
    }
    unsigned receive(const InputState &v,uint32_t seq,uint32_t direction){
        const unsigned delta=v.step-newest;
        if(epoch==v.epoch&&!delta)return 0;
        // A recovered step must belong to a packet newer than the last accepted one.
        // Never rewind the ack using an inconsistent peer-supplied step jump.
        const bool restart=epoch!=v.epoch||delta>unsigned(v.prior)+1||delta+count>5||
            (delta>1&&v.history[delta-2].back>=seq-last_seq);
        if(restart){count=0;prime=true;}
        const unsigned n=restart?1:delta;
        for(unsigned i=n;i>0;i--){
            auto h=i==1?TickInput{v.x,v.y,v.held,0}:v.history[i-2];
            const uint32_t ack=seq-h.back;
            queue[count++]={h,ack,int32_t(direction-ack)>0?ack:direction};
        }
        epoch=v.epoch;newest=v.step;last_seq=seq;
        // Count only steps from missing packets, excluding same-packet catch-up ticks.
        unsigned rescued=0;
        for(unsigned i=1;i<n;i++)if(v.history[i-1].back)++rescued;
        return rescued;
    }
    void poll(Input &v,uint32_t &ack,uint32_t &dir,uint8_t active){
        if(!count)return;
        if(prime&&count==1){
            prime=false;v.x=v.y=0;v.buttons&=active;ack=dir=0;return;
        }
        prime=false;
        // Repeated idle snapshots are identical levels, never additional
        // presses. Drain them together instead of delaying the next turn.
        // Keep one buffered moving step for loss. Preserve direction changes,
        // button transitions and the history of multi-step catch-up packets.
        unsigned skip=0;
        while(!active&&skip+1<count){
            const auto &a=queue[skip],&b=queue[skip+1];
            if(a.input.held||b.input.held||a.seq==b.seq||
               a.input.x!=b.input.x||a.input.y!=b.input.y)break;
            if((a.input.x||a.input.y)&&count-skip<=2)break;
            ++skip;
        }
        auto sample=queue[skip];count-=skip+1;
        memmove(queue,queue+skip+1,sizeof(Sample)*count);
        v.x=sample.input.x;v.y=sample.input.y;
        v.buttons&=uint8_t(sample.input.held&active);
        ack=sample.seq;dir=sample.dir;
    }
};
// Guest-side running totals reset on each epoch and connection.
struct GuestInputCounters {
    InputHistory history{};
    uint32_t epoch=0;
    uint8_t presses[PressKinds]={};
    uint16_t wheel=0;
    uint8_t attack_seq=0;
    void sync_epoch(uint32_t e){if(e!=epoch){*this={};epoch=e;}}
    // Counts each rising edge of held buttons (bits 0..2); returns the Attack edge.
    bool count(uint8_t pressed,bool tab,int wheel_steps){
        for(int b=0;b<3;b++)if(pressed&(1u<<b))++presses[b];
        if(tab)++presses[PressTab];
        wheel=uint16_t(wheel+uint16_t(int16_t(wheel_steps)));
        if(pressed&1){attack_seq=uint8_t(attack_seq%255u+1u);return true;}
        return false;
    }
    InputState state(const Input &v,uint32_t scene_ack,uint16_t sent_ms)const{
        InputState s{};
        s.epoch=v.epoch;s.scene_ack=scene_ack;s.aim=v.aim;s.sent_ms=sent_ms;s.wheel_total=int16_t(wheel);
        s.x=v.x;s.y=v.y;s.held=uint8_t(v.buttons&7);s.attack_seq=attack_seq;
        memcpy(s.presses,presses,sizeof(presses));
        return s;
    }
};
inline bool valid_menu_command(const MenuCommand &v){
    if(!v.epoch)return false;
    if(v.action==CarMenu)return !v.revision&&v.target<CarWords&&!v.from&&!v.to&&!v.target_id;
    if(v.action==SwapGear)return v.revision&&v.target<12&&bool(v.target_id)==(v.target>=4)&&v.from<3&&v.to<3;
    return (v.action==OpenMenu||v.action==CloseMenu)&&!v.revision&&!v.target&&!v.target_id&&!v.from&&!v.to;
}
}
