#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "party.h"
#include "option_wire.h"
#include "team_result.h"
#include "team_tools.h"
#include "mission_wire.h"
#include "room_prefetch.h"
#include "terrain_cache.h"
#include "vote.h"
#include "blood.h"
#include "road_hud.h"
#include "combat_fx.h"
#include "float_text.h"
#include "fire.h"
#include "npc_dialogue.h"
#include "shared_drag.h"
#include "roster_order.h"
#include "journal.h"

namespace drnet {
constexpr uint32_t Magic = 0x4f325244;
// Check the original number before narrowing it for the wire or lobby.
constexpr bool protocol_fits(uint64_t value){return value>0 && value<=UINT8_MAX;}
#define DRTC_PROTOCOL_VERSION(value) \
    static_assert(protocol_fits(value), "Widen both packet headers before changing the one-byte protocol version"); \
    constexpr uint16_t Version = value; constexpr char VersionText[] = #value
DRTC_PROTOCOL_VERSION(98);
#undef DRTC_PROTOCOL_VERSION
constexpr uint8_t DefeatWithSiegeCaption=8; // Activity 4 with the native siege message on the ending backdrop.
constexpr size_t HeaderBytes = 32, UnreliableHeaderBytes = 36, FingerprintBytes = 32, MaxPacketBytes = 704;
static_assert(UnreliableHeaderBytes+sizeof(drmission::ActorMotion)<=MaxPacketBytes);
static_assert(UnreliableHeaderBytes+sizeof(drfx::Frame)<=MaxPacketBytes);
static_assert(HeaderBytes+sizeof(drnpc::Open)<=MaxPacketBytes && HeaderBytes+sizeof(drnpc::Text)<=MaxPacketBytes &&
              HeaderBytes+sizeof(drnpc::Icon)<=MaxPacketBytes && HeaderBytes+sizeof(drnpc::Close)<=MaxPacketBytes &&
              HeaderBytes+sizeof(drnpc::Action)<=MaxPacketBytes);
// Closed set of fixed game records. No file, URL, path, script or blob message.
enum class Type : uint8_t { Challenge=1, Hello=2, Ready=3, Ping=4, Pong=5, Pick=6, SeatUpdate=7, Activity=8, Award=9, Collect=10, MissionFrame, MissionTiles, MissionActors, MissionInput, MissionEnd, Appearance, Resident, MenuCommand, MenuState, CrewEntry, VoteOpen, VoteText, VotePick, VoteMarks, VoteClose, LobbyRules, StatGain, LivingSeats, ReturnLobby, RoadPause, Recovery, VoteRoll, PlayerMotion, MissionTileCol, MissionActorRemovals, ActorMotion, RoomPrefetch, TerrainHead, TerrainDict, TerrainRuns, TerrainLinks, StaticLight, LiveLight, LiveEmitters, RoomTint, BloodEvents, RoomSigns, RoadHud, ReservedReadyUp, StartCountdown, VoteIcon, FloatText, PainGlyph, FireSmoke, RoadScenery, RoadMotion, CombatFx, NpcOpen, NpcText, NpcIcon, NpcClose, NpcAction, DragInput, DragView, RosterInput, RosterView, CodeHello, Options, LobbyOptions, Recruit, LoanPage, Journal, Result, History, Signal, Cast, TeamAction, TeamSignal, TeamPulse };
static_assert(HeaderBytes+sizeof(drjournal::Snapshot)<=MaxPacketBytes);
static_assert(HeaderBytes+sizeof(drjournal::HistoryChunk)<=MaxPacketBytes);
static_assert(HeaderBytes+sizeof(drorder::Snapshot)<=MaxPacketBytes);
static_assert(HeaderBytes+sizeof(drdrag::View)<=MaxPacketBytes);
enum class Phase { AwaitChallenge, AwaitHello, AwaitReady, Ready, Closed };
enum class UnreliableStatus : uint8_t { Accepted, Stale, Invalid };
// stream 2: the host's location terrain (Protocol 27), its own ordered reliable stream on the lowest-priority lane.
struct Packet { Type type; uint32_t seq; uint8_t nonce[16]; const uint8_t *body; size_t size; bool unreliable=false; uint64_t useq=0; uint8_t stream=0; };
inline uint32_t rd32(const uint8_t *b){return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;}
inline void wr32(uint8_t *b,uint32_t v){for(int i=0;i<4;i++)b[i]=uint8_t(v>>(i*8));}
inline uint64_t rd64(const uint8_t *b){return uint64_t(rd32(b))|(uint64_t(rd32(b+4))<<32);}
inline void wr64(uint8_t *b,uint64_t v){wr32(b,uint32_t(v));wr32(b+4,uint32_t(v>>32));}
// Local scheduling only. The caller must still check membership, owner,
// access, content and the recovery deadline before opening a connection.
struct RecoveryRetry {
    uint64_t due=0;
    unsigned delay=250;
    bool poll(uint64_t now,bool connected){
        if(connected||now<due)return false;
        due=now+delay;
        if(delay<2000)delay*=2;
        return true;
    }
};
// Only the host advances simulation. Guests display the remaining seconds
// and stay frozen until the matching reliable Continue arrives.
struct ResumeCountdown {
    uint64_t deadline=0;
    bool active()const{return deadline!=0;}
    bool begin(uint32_t generation,uint32_t expected,uint64_t now){
        if(!generation||generation!=expected||active())return false;
        deadline=now+5000;
        return true;
    }
    unsigned seconds(uint64_t now)const{
        return now>=deadline?0:unsigned(std::min<uint64_t>(5,1+(deadline-now-1)/1000));
    }
};
namespace recovery_wire {
enum Record:uint8_t {Policy,Hold,Continue,Skip,Barrier,Applied,Run,SceneCheck,SceneOK,SceneMismatch,ResumeInFive};
inline bool valid(bool receiver_is_host,const uint8_t *body,size_t size){
    if(!body||size!=5)return false;
    auto op=body[0];auto value=rd32(body+1);
    if(receiver_is_host)return (op==Skip||op==Applied||op==SceneOK||op==SceneMismatch)&&value;
    if(op==Policy)return !value||(value>=120&&value<=300);
    if(op==Run)return true;
    return (op==Hold||op==Continue||op==Barrier||op==SceneCheck||op==ResumeInFive)&&value;
}
inline bool expired(uint64_t start,unsigned seconds,uint64_t now){
    return start&&seconds&&now>=start&&now-start>=uint64_t(seconds)*1000;
}
}
// Keep the retired guest-ready packet number reserved so later packet IDs stay fixed.
constexpr uint8_t StartCountdownSeconds=5;
inline bool type_valid(Type t){return t>=Type::Challenge&&t<=Type::TeamPulse&&t!=Type::ReservedReadyUp;}
inline bool terrain_type(Type t){return t==Type::TerrainHead||t==Type::TerrainDict||t==Type::TerrainRuns||t==Type::TerrainLinks||t==Type::StaticLight||t==Type::RoomTint||t==Type::RoomSigns;}
// PlayerMotion may carry a door proof (Protocol 27): the confirmed patch's ticket (0 for none), then the published
// destination frame, its window origin and window_digest, for the guest's cached room.
struct DoorProof { uint32_t patch_ticket,frame; int16_t left,top; uint32_t digest,source_links_digest=0; };
static_assert(sizeof(DoorProof)==20);
inline bool valid_door_proof(const DoorProof &d,uint32_t motion_frame){
    return d.frame && d.frame<=motion_frame && (!d.patch_ticket||d.patch_ticket<motion_frame) &&
           d.left>=0 && d.top>=0 && d.left<512 && d.top<512;
}
inline bool cosmetic_type(Type t){return t==Type::FloatText||t==Type::PainGlyph||t==Type::FireSmoke;}
#pragma pack(push,1)
template<class T> struct Cosmetic {uint64_t seq;T value;};
#pragma pack(pop)
template<class T> struct Repeats {
    using Event=Cosmetic<T>;
    static constexpr unsigned Limit=(MaxPacketBytes-UnreliableHeaderBytes)/sizeof(Event);
    Event events[Limit]{};
    uint64_t at[Limit]{},serial=0,next=0;
    unsigned count=0;
    void pop(){
        --count;memmove(events,events+1,count*sizeof(Event));memmove(at,at+1,count*sizeof(*at));
    }
    void add(const T &v,uint64_t now){
        if(count==Limit)pop();
        events[count]={++serial,v};at[count++]=now;next=0;
    }
    size_t due(uint32_t epoch,uint8_t room,uint64_t now){
        while(count&&(events[0].value.epoch!=epoch||events[0].value.room!=room||now-at[0]>200))pop();
        if(!count||now<next)return 0;
        next=now+55;return sizeof(Event)*count;
    }
};
inline bool blocked_command(Type t,bool held,bool barrier){
    return (held||barrier)&&(t==Type::MenuCommand||t==Type::DragInput||t==Type::RosterInput||
        t==Type::TeamSignal||t==Type::Signal||t==Type::TeamAction||t==Type::VotePick||t==Type::RoadPause||t==Type::ReturnLobby||t==Type::NpcAction);
}
constexpr size_t RewardHeader=8;
inline bool reward_type(Type t){return t==Type::Collect||t==Type::Recruit||t==Type::Award||t==Type::StatGain;}
struct RewardLedger {
    uint32_t run=0,last=0,amounts[35]{};
    uint64_t achievements=0;
    bool take(uint32_t expected,const uint8_t *header){
        auto id=rd32(header),serial=rd32(header+4);
        if(!id||id!=expected||!serial||(run&&id<run))return false;
        if(run!=id){*this={};run=id;}
        if(serial<=last)return false;
        last=serial;return true;
    }
    bool stat(unsigned key,uint32_t delta,uint32_t seconds=86400){
        if(!delta)return false;
        if(key>=64&&key<114&&delta==1){
            uint64_t flag=uint64_t(1)<<(key-64);
            if(achievements&flag)return false;
            achievements|=flag;return true;
        }
        if(key>=35)return false;
        if(key==34){if(delta<=amounts[key]||delta>1000000)return false;amounts[key]=delta;return true;}
        if(key>=10&&key<=32){
            if(delta!=1||amounts[key])return false;
            amounts[key]=1;return true;
        }
        const uint32_t elapsed=std::min(seconds,86400u);
        const uint32_t cap=key==0?std::min(1000000u,512+128*elapsed):
            key==33?std::min(1000000u,10000+1000*elapsed):
            key==8?1u:std::min(10000u,32+4*elapsed);
        if(amounts[key]>cap||delta>cap-amounts[key])return false;
        amounts[key]+=delta;return true;
    }
};
inline size_t body_bytes(Type t){
    switch(t){
    case Type::MissionActorRemovals:return sizeof(drmission::ActorRemovals);
    case Type::ActorMotion:return sizeof(drmission::ActorMotion); // the largest; the body may be shorter
    case Type::MissionTileCol:return sizeof(drmission::TileCol);
    case Type::PlayerMotion:return sizeof(drmission::PlayerMotion);
    case Type::RoomPrefetch:return sizeof(drmission::RoomPatch);
    case Type::RoomTint:return sizeof(drlight::RoomTint);
    case Type::RoomSigns:return sizeof(drtile::Sign);
    case Type::CombatFx:return sizeof(drfx::Frame);
    case Type::NpcOpen:return sizeof(drnpc::Open);
    case Type::NpcText:return sizeof(drnpc::Text);
    case Type::NpcIcon:return sizeof(drnpc::Icon);
    case Type::NpcClose:return sizeof(drnpc::Close);
    case Type::RosterInput:return sizeof(drorder::Action);
    case Type::Journal:return sizeof(drjournal::Snapshot);
    case Type::Result:return sizeof(drjournal::Result);
    case Type::Cast:return sizeof(drjournal::Cast);
    case Type::TeamAction:return sizeof(drjournal::TeamAction);
    case Type::Signal:return sizeof(drjournal::Signal);
    case Type::History:return sizeof(drjournal::HistoryChunk);
    case Type::LoanPage:return sizeof(drfair::LoanPage);
    case Type::Options:return sizeof(drfair::Options);
    case Type::LobbyOptions:return sizeof(drfair::LobbyOptions);
    case Type::TeamSignal:return sizeof(drteam::Signal);
    case Type::TeamPulse:return sizeof(drteam::Pulse);
    case Type::CodeHello:return 32; // HMAC bound to nonce, both identities, lobby and content
    case Type::RosterView:return sizeof(drorder::Snapshot);
    case Type::DragInput:return sizeof(drdrag::Input);
    case Type::DragView:return sizeof(drdrag::View);
    case Type::NpcAction:return sizeof(drnpc::Action);
    case Type::RoadHud:return sizeof(drroad::Hud);
    case Type::RoadScenery:return sizeof(drroad::SceneryLayer);
    case Type::RoadMotion:return sizeof(drroad::Motion);
    case Type::StartCountdown:return 1; // host to guests: seconds left (0 clears the display)
    case Type::VoteIcon:return sizeof(drvote::Icon); // host to guests: the open event's picture
    case Type::FloatText:return sizeof(Cosmetic<drfloat::Text>); // host to guests: a line over a thing (Protocol 42)
    case Type::PainGlyph:return sizeof(Cosmetic<drfloat::Glyph>); // host to guests: a hurt survivor's pain glyph (Protocol 45)
    case Type::FireSmoke:return sizeof(Cosmetic<drfire::Smoke>); // host to guests: a fire's hurt smoked, with drift
    case Type::StaticLight:return sizeof(drlight::StaticFragment);
    case Type::LiveLight:return sizeof(drlight::Fragment);
    case Type::LiveEmitters:return sizeof(drlight::Emitters);
    case Type::BloodEvents:return sizeof(drblood::Events);
    case Type::TerrainHead:return sizeof(drmission::TerrainHead);
    case Type::TerrainDict:return sizeof(drmission::TerrainDict);
    case Type::TerrainRuns:return sizeof(drmission::TerrainRuns);
    case Type::TerrainLinks:return sizeof(drmission::TerrainLinks);
    case Type::MissionFrame:return sizeof(drmission::Frame);
    case Type::MissionTiles:return sizeof(drmission::TileRow);
    case Type::MissionActors:return sizeof(drmission::Actors);
    case Type::MissionInput:return sizeof(drmission::InputState);
    case Type::MenuCommand:return sizeof(drmission::MenuCommand);
    case Type::MenuState:return sizeof(drmission::MenuState);
    case Type::MissionEnd:return 4;
    case Type::Appearance:return 1+sizeof(Character);
    case Type::Resident:return 10+sizeof(Character);
    case Type::VoteOpen:return sizeof(drvote::Open);
    case Type::VoteText:return sizeof(drvote::Text);
    case Type::VotePick:return sizeof(drvote::Pick);
    case Type::RoadPause:case Type::ReturnLobby:case Type::LivingSeats:return 1;
    case Type::Recovery:return 5;case Type::StatGain:return RewardHeader+5;
    case Type::VoteRoll:return sizeof(drvote::Roll);
    case Type::VoteClose:return 4;
    case Type::CrewEntry:return sizeof(drmission::CrewEntry);
    case Type::LobbyRules:return sizeof(drvote::Rules);
    case Type::VoteMarks:return sizeof(drvote::Marks);
    case Type::Pick:return sizeof(Character);case Type::Recruit:case Type::Collect:return RewardHeader+sizeof(Character);case Type::SeatUpdate:return SeatBytes;case Type::Activity:return 1;case Type::Award:return RewardHeader+2;case Type::Ping:case Type::Pong:return 8;default:return FingerprintBytes;}
}
// Newest-wins state that may be lost: host->guest PlayerMotion and ActorMotion, guest->host MissionInput.
// Each travels only in its own direction (Session::accept_unreliable) and never on the reliable lane.
inline bool unreliable_type(Type t){return cosmetic_type(t)||t==Type::CombatFx||t==Type::RoadMotion||t==Type::LiveLight||t==Type::LiveEmitters||t==Type::BloodEvents||t==Type::RoomPrefetch||t==Type::PlayerMotion||t==Type::ActorMotion||t==Type::MissionInput;}
// Body size check. ActorMotion carries only its used poses: header plus whole poses, up to the full record.
inline bool body_size_ok(Type t,size_t n){
    if(cosmetic_type(t))return n&&n<=MaxPacketBytes-UnreliableHeaderBytes&&n%body_bytes(t)==0;
    if(t==Type::MissionFrame)return n>=sizeof(drmission::Frame) && n<=sizeof(drmission::ArtFrame) &&
        (n-sizeof(drmission::Frame))%sizeof(drmission::ArtEdit)==0;
    if(t==Type::PlayerMotion)return n==sizeof(drmission::PlayerMotion)||n==sizeof(drmission::PlayerMotion)+sizeof(DoorProof);
    if(t==Type::LiveLight)return n>=offsetof(drlight::Fragment,cells)&&n<=body_bytes(t)&&(n- offsetof(drlight::Fragment,cells))%sizeof(drlight::Cell)==0;
    if(t==Type::LiveEmitters)return n>=offsetof(drlight::Emitters,lights)&&n<=body_bytes(t)&&(n- offsetof(drlight::Emitters,lights))%sizeof(drlight::Emitter)==0;
    if(t==Type::CombatFx)return n>=drfx::Header&&n<=sizeof(drfx::Frame)&&(n-drfx::Header)%sizeof(drfx::Sprite)==0;
    if(t==Type::BloodEvents)return n>drblood::EventsHeader&&n<=body_bytes(t)&&(n-drblood::EventsHeader)%sizeof(drblood::Event)==0;
    if(t==Type::ActorMotion)return n>=drmission::ActorMotionHeader+sizeof(drmission::ActorPose)&&n<=body_bytes(t)&&
                                   (n-drmission::ActorMotionHeader)%sizeof(drmission::ActorPose)==0;
    return n==body_bytes(t);
}
inline bool reliable_body_size_ok(Type t,size_t n){
    return !cosmetic_type(t)&&(t==Type::MissionFrame?body_size_ok(t,n):n==body_bytes(t));
}
inline bool decode(const void *data,size_t bytes,Packet &out){
    if(!data||bytes<HeaderBytes||bytes>MaxPacketBytes)return false;
    auto b=static_cast<const uint8_t *>(data);
    if(rd32(b)!=Magic||b[4]!=Version||b[7]!=0)return false;
    Type t=Type(b[6]);if(!type_valid(t))return false;
    if(b[5]==1){
        if(!unreliable_type(t)||bytes<UnreliableHeaderBytes)return false;
        size_t n=rd32(b+8);if(n!=bytes-UnreliableHeaderBytes||!body_size_ok(t,n))return false;
        out={t,0,{},b+UnreliableHeaderBytes,n,true,rd64(b+12)};memcpy(out.nonce,b+20,16);
        return out.useq!=0;
    }
    if(b[5]!=0&&b[5]!=2)return false;
    if((b[5]==2)!=terrain_type(t))return false;
    size_t n=rd32(b+8);if(n!=bytes-HeaderBytes)return false;
    if(!reliable_body_size_ok(t,n))return false;
    out={t,rd32(b+12),{},b+HeaderBytes,n,false,0,b[5]};memcpy(out.nonce,b+16,16);
    return out.seq!=0;
}
inline size_t encode(uint8_t *dst,Type type,uint32_t seq,const uint8_t nonce[16],const void *body,size_t size){
    if(!dst||!nonce||!body||!seq||!type_valid(type)||size>((MaxPacketBytes-HeaderBytes)))return 0;
    if(!reliable_body_size_ok(type,size))return 0;
    memset(dst,0,HeaderBytes);wr32(dst,Magic);dst[4]=Version;dst[5]=terrain_type(type)?2:0;dst[6]=uint8_t(type);
    wr32(dst+8,uint32_t(size));wr32(dst+12,seq);memcpy(dst+16,nonce,16);memcpy(dst+32,body,size);return HeaderBytes+size;
}
inline size_t encode_unreliable(uint8_t *dst,Type type,uint64_t useq,const uint8_t domain_nonce[16],const void *body,size_t size){
    if(!dst||!domain_nonce||!body||!useq||!unreliable_type(type)||size>((MaxPacketBytes-UnreliableHeaderBytes)))return 0;
    if(!body_size_ok(type,size))return 0;
    memset(dst,0,UnreliableHeaderBytes);wr32(dst,Magic);dst[4]=Version;dst[5]=1;dst[6]=uint8_t(type);
    wr32(dst+8,uint32_t(size));wr64(dst+12,useq);memcpy(dst+20,domain_nonce,16);memcpy(dst+UnreliableHeaderBytes,body,size);
    return UnreliableHeaderBytes+size;
}
struct Session {
    drlight::ReplayWindow light_fragments,light_emitters,blood_events,combat_fx,cosmetics;
    bool host=false;Phase phase=Phase::Closed;uint32_t tx=0,rx=0,tx2=0,rx2=0;uint64_t utx=0,urx=0,urx_actors=0,urx_patch=0,urx_road=0;uint8_t nonce[16]={};
    uint8_t fingerprint[FingerprintBytes]={};
    static void derive_unreliable_nonce(const uint8_t base[16],bool host_to_guest,uint8_t out[16]){
        static constexpr uint8_t H2G[16]={0x55,0x4d,0x48,0x32,0x47,0xa5,0x5a,0xc3,0x3c,0x96,0x69,0x0f,0xf0,0x1e,0xe1,0x7b};
        static constexpr uint8_t G2H[16]={0x55,0x4d,0x47,0x32,0x48,0x5a,0xa5,0x3c,0xc3,0x69,0x96,0xf0,0x0f,0xe1,0x1e,0x84};
        const uint8_t *mask=host_to_guest?H2G:G2H;
        for(int i=0;i<16;i++)out[i]=uint8_t(base[i]^mask[i]);
    }
    void begin(bool is_host,const uint8_t fp[32],const uint8_t seed[16]){
        light_fragments={};light_emitters={};blood_events={};combat_fx={};cosmetics={};
        host=is_host;phase=host?Phase::AwaitHello:Phase::AwaitChallenge;tx=rx=tx2=rx2=0;utx=urx=urx_actors=urx_patch=urx_road=0;
        memcpy(fingerprint,fp,32);memset(nonce,0,16);if(host)memcpy(nonce,seed,16);
    }
    // A guest receives host streams, a host only MissionInput, each under its own
    // direction nonce. The sender numbers all its unreliable packets with one counter (utx); the receiver keeps
    // a newest-wins counter per type (urx, urx_actors), so a reordered packet of one type never discards the
    // other. Older or repeated counters are Stale.
    UnreliableStatus accept_unreliable(const Packet &p){
        const bool type_ok=host?p.type==Type::MissionInput:(cosmetic_type(p.type)||p.type==Type::PlayerMotion||p.type==Type::ActorMotion||p.type==Type::RoomPrefetch||p.type==Type::LiveLight||p.type==Type::LiveEmitters||p.type==Type::BloodEvents||p.type==Type::RoadMotion||p.type==Type::CombatFx);
        uint64_t &newest=p.type==Type::ActorMotion?urx_actors:p.type==Type::RoomPrefetch?urx_patch:p.type==Type::RoadMotion?urx_road:urx;
        if(!p.unreliable||phase!=Phase::Ready||!type_ok||!p.useq||newest==UINT64_MAX)
            return UnreliableStatus::Invalid;
        uint8_t expected[16];derive_unreliable_nonce(nonce,!host,expected);
        if(memcmp(p.nonce,expected,16))return UnreliableStatus::Invalid;
        if(cosmetic_type(p.type))return cosmetics.take(p.useq)?UnreliableStatus::Accepted:UnreliableStatus::Stale;
        if(p.type==Type::CombatFx)
            return combat_fx.take(p.useq)?UnreliableStatus::Accepted:UnreliableStatus::Stale;
        if(p.type==Type::LiveLight||p.type==Type::LiveEmitters||p.type==Type::BloodEvents){
            auto& window=p.type==Type::LiveLight?light_fragments:p.type==Type::LiveEmitters?light_emitters:blood_events;
            return window.take(p.useq)?UnreliableStatus::Accepted:UnreliableStatus::Stale;
        }
        if(p.useq<=newest)return UnreliableStatus::Stale;
        newest=p.useq;return UnreliableStatus::Accepted;
    }
    // Called only after the Steam transport has authenticated and authorized
    // its peer. No SteamID, player slot, command or path is accepted in packets.
    bool accept(const Packet &p){
        if(p.unreliable)return accept_unreliable(p)==UnreliableStatus::Accepted;
        // The terrain stream: host to guest only, once ready, numbered on its own.
        if(p.stream==2||terrain_type(p.type)){
            if(p.stream!=2||!terrain_type(p.type)||host||phase!=Phase::Ready||rx2==UINT32_MAX||p.seq!=rx2+1||
               memcmp(p.nonce,nonce,16))return false;
            rx2=p.seq;return true;
        }
        if(p.type==Type::Recovery&&!recovery_wire::valid(host,p.body,p.size))return false;
        if(p.type==Type::StartCountdown&&(!p.body||p.size!=1||p.body[0]>StartCountdownSeconds))return false;
        if(phase==Phase::Closed||rx==UINT32_MAX||p.seq!=rx+1)return false;
        if(phase==Phase::AwaitChallenge){
            if(p.type!=Type::Challenge||memcmp(p.body,fingerprint,32))return false;
            uint8_t bits=0;for(uint8_t v:p.nonce)bits|=v;if(!bits)return false;
            memcpy(nonce,p.nonce,16);phase=Phase::AwaitReady;
        }else{
            if(memcmp(p.nonce,nonce,16))return false;
            if(phase==Phase::AwaitHello){
                if(p.type!=Type::Hello||memcmp(p.body,fingerprint,32))return false;
                phase=Phase::Ready;
            }else if(phase==Phase::AwaitReady){
                if(p.type!=Type::Ready||memcmp(p.body,fingerprint,32))return false;
                phase=Phase::Ready;
            }else if(p.type!=Type::Ping&&p.type!=Type::Pong&&p.type!=Type::Recovery&&p.type!=Type::RoadPause){
                if(host ? (p.type!=Type::TeamSignal&&p.type!=Type::TeamAction&&p.type!=Type::Signal&&p.type!=Type::Options&&p.type!=Type::Pick&&p.type!=Type::VotePick&&p.type!=Type::MenuCommand&&p.type!=Type::ReturnLobby&&p.type!=Type::NpcAction&&p.type!=Type::DragInput&&p.type!=Type::RosterInput) :
                   (p.type!=Type::Cast&&p.type!=Type::Journal&&p.type!=Type::Result&&p.type!=Type::History&&p.type!=Type::LoanPage&&p.type!=Type::LobbyOptions&&p.type!=Type::SeatUpdate&&p.type!=Type::Activity&&p.type!=Type::Award&&p.type!=Type::Collect&&p.type!=Type::Recruit&&
                    p.type!=Type::MissionActorRemovals&&p.type!=Type::MissionTileCol&&p.type!=Type::MissionFrame&&p.type!=Type::MissionTiles&&p.type!=Type::MissionActors&&p.type!=Type::MissionEnd&&
                    p.type!=Type::Appearance&&p.type!=Type::Resident&&p.type!=Type::CrewEntry&&p.type!=Type::VoteOpen&&p.type!=Type::VoteText&&p.type!=Type::MenuState&&p.type!=Type::VoteRoll&&p.type!=Type::VoteMarks&&p.type!=Type::VoteClose&&p.type!=Type::LobbyRules&&p.type!=Type::StatGain&&p.type!=Type::LivingSeats&&p.type!=Type::RoadHud&&p.type!=Type::StartCountdown&&p.type!=Type::VoteIcon&&p.type!=Type::RoadScenery&&p.type!=Type::NpcOpen&&p.type!=Type::NpcText&&p.type!=Type::NpcIcon&&p.type!=Type::NpcClose&&p.type!=Type::DragView&&p.type!=Type::RosterView&&p.type!=Type::TeamPulse))return false;
            }
        }
        rx=p.seq;return true;
    }
};
inline bool individual_steam_id(uint64_t id){
    return uint32_t(id)!=0 && (id>>56)==1 && ((id>>52)&15)==1 && ((id>>32)&0xfffff)==1;
}
struct Access {
    uint64_t ids[16]={};size_t count=0;
    bool contains(uint64_t id)const{for(size_t i=0;i<count;i++)if(ids[i]==id)return true;return false;}
    bool parse(const char *text){
        Access draft;
        if(!draft.parse_impl(text)){count=0;return false;}
        *this=draft;return true;
    }
private:
    bool parse_impl(const char *text){
        count=0;if(!text)return false;const char *p=text;
        while(*p){
            while(*p==' '||*p=='\t')p++;if(!*p)break;
            uint64_t v=0;size_t digits=0;
            while(*p>='0'&&*p<='9'){
                uint32_t d=uint32_t(*p++-'0');if(v>(UINT64_MAX-d)/10)return false;v=v*10+d;digits++;
            }
            if(!digits||!individual_steam_id(v)||contains(v)||count==16)return false;
            ids[count++]=v;while(*p==' '||*p=='\t')p++;
            if(*p&&*p!=',')return false;if(*p==','){p++;while(*p==' '||*p=='\t')p++;if(!*p)return false;}
        }
        return true;
    }
};
inline bool authorized(const Access &a,uint64_t self,uint64_t peer,bool authenticated,bool member,bool friend_peer){
    return authenticated&&individual_steam_id(peer)&&peer!=self&&member&&friend_peer&&a.contains(peer);
}
enum class RateResult : uint8_t { Accept, Drop, Kick };
struct Rate {
    static constexpr uint32_t Capacity=180, RefillMs=15; // ~66.7 pkt/s sustained (>2x legit ~30/s), 180-token (6s) lag-clump burst.
    uint64_t at=0,flood_since=0;
    uint32_t tokens=Capacity,dropped=0,control_excess=0;
    RateResult check(Type type,uint64_t now){
        if(now<at)return RateResult::Kick;
        if(!at)at=now;
        const uint64_t add=(now-at)/RefillMs;
        if(add){
            const uint64_t total=uint64_t(tokens)+add;
            tokens=total>Capacity?Capacity:uint32_t(total);
            at+=add*RefillMs;
            if(tokens>=30){flood_since=0;dropped=0;control_excess=0;}
        }
        if(tokens){tokens--;return RateResult::Accept;}
        if(!flood_since)flood_since=now;
        ++dropped;
        if(type!=Type::MissionInput)++control_excess;
        if(now-flood_since>=3000||dropped>400||control_excess>32)
            return RateResult::Kick;
        return type==Type::MissionInput?RateResult::Drop:RateResult::Accept;
    }
    RateResult check_malformed_unreliable(uint64_t now){
        if(now<at)return RateResult::Kick;
        if(!flood_since)flood_since=now;
        ++dropped;++control_excess;
        if(now-flood_since>=3000||control_excess>32)return RateResult::Kick;
        return RateResult::Drop;
    }
    bool take(uint64_t now){return check(Type::MissionInput,now)==RateResult::Accept;}
};
// Unreliable full-state MissionInput, limited apart from control packets. A guest sends at most ~60/s;
// this allows ~125/s sustained with a 120-packet burst. An extra packet is dropped without losing
// anything (the next one carries the same totals). A sustained flood is still kicked with 1005.
struct InputRate {
    static constexpr uint32_t Capacity=120, RefillMs=8;
    uint64_t at=0,flood_since=0;
    uint32_t tokens=Capacity,dropped=0;
    RateResult check(uint64_t now){
        if(now<at)return RateResult::Kick;
        if(!at)at=now;
        const uint64_t add=(now-at)/RefillMs;
        if(add){
            const uint64_t total=uint64_t(tokens)+add;
            tokens=total>Capacity?Capacity:uint32_t(total);
            at+=add*RefillMs;
            if(tokens>=30){flood_since=0;dropped=0;}
        }
        if(tokens){tokens--;return RateResult::Accept;}
        if(!flood_since)flood_since=now;
        ++dropped;
        if(now-flood_since>=3000||dropped>400)return RateResult::Kick;
        return RateResult::Drop;
    }
};
}
