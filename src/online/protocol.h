#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "party.h"
#include "mission_wire.h"
#include "vote.h"

namespace drnet {
constexpr uint32_t Magic = 0x4f325244;
constexpr uint16_t Version = 20;
constexpr const char *VersionText = "20";
constexpr size_t HeaderBytes = 32, FingerprintBytes = 32, MaxPacketBytes = 704;
// Closed set of fixed game records. No file, URL, path, script or blob message.
enum class Type : uint8_t { Challenge=1, Hello=2, Ready=3, Ping=4, Pong=5, Pick=6, SeatUpdate=7, Activity=8, Award=9, Collect=10, MissionFrame, MissionTiles, MissionActors, MissionInput, MissionEnd, Appearance, Resident, MenuCommand, MenuState, CrewEntry, VoteOpen, VoteText, VotePick, VoteMarks, VoteClose, LobbyRules, StatGain, LivingSeats, ReturnLobby, RoadPause, VoteRoll, Sound, Light, ReadyUp, ReadyState, Particles, World };
enum class Phase { AwaitChallenge, AwaitHello, AwaitReady, Ready, Closed };
struct Packet { Type type; uint32_t seq; uint8_t nonce[16]; const uint8_t *body; size_t size; };
inline uint32_t rd32(const uint8_t *b){return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;}
inline void wr32(uint8_t *b,uint32_t v){for(int i=0;i<4;i++)b[i]=uint8_t(v>>(i*8));}
// A host sound effect for the guests (sound_sync.h): a voice's slot, start or stop, its generator and
// its synth parameters (the voice's bytes 0x10..0xa8).
enum SoundOp:uint8_t {SoundStart=1,SoundStop=2};
#pragma pack(push,1)
struct Sound {uint8_t slot,op;uint16_t pad;uint32_t generator;uint8_t params[0xa8-0x10];};
#pragma pack(pop)
static_assert(sizeof(Sound)==160);
// The host's mission lighting block (light_sync.h): 0x9d62b0..0x9d6360.
struct Light {uint8_t block[0xb0];};
// The host's showing particles (particle_sync.h), 36 to a packet.
#pragma pack(push,1)
struct ParticleRec {uint16_t sprite;int16_t x,y,z;uint8_t rgba[4];int16_t angle;uint8_t sx,sy,layer,flip;};
struct Particles {uint32_t frame;uint8_t part,parts,count,pad;ParticleRec recs[36];};
#pragma pack(pop)
static_assert(sizeof(ParticleRec)==18&&sizeof(Particles)==656);
// The host's world (world_mirror.h): epoch, used bytes, flags, then records.
constexpr size_t WorldBytes=668;
inline bool type_valid(Type t){return t>=Type::Challenge&&t<=Type::World;}
inline size_t body_bytes(Type t){
    switch(t){
    case Type::MissionFrame:return sizeof(drmission::Frame);
    case Type::MissionTiles:return sizeof(drmission::TileRow);
    case Type::MissionActors:return sizeof(drmission::Actors);
    case Type::MissionInput:return sizeof(drmission::Input);
    case Type::MenuCommand:return sizeof(drmission::MenuCommand);
    case Type::MenuState:return sizeof(drmission::MenuState);
    case Type::MissionEnd:return 4;
    case Type::Appearance:return 1+sizeof(Character);
    case Type::Resident:return 10+sizeof(Character);
    case Type::VoteOpen:return sizeof(drvote::Open);
    case Type::VoteText:return sizeof(drvote::Text);
    case Type::VotePick:return sizeof(drvote::Pick);
    case Type::VoteRoll:return sizeof(drvote::Roll);
    case Type::Sound:return sizeof(Sound);
    case Type::Light:return sizeof(Light);
    case Type::ReadyUp:return 1;
    case Type::ReadyState:return 2;
    case Type::Particles:return sizeof(Particles);
    case Type::World:return WorldBytes;
    case Type::RoadPause:case Type::ReturnLobby:case Type::LivingSeats:return 1;
    case Type::StatGain:return 5;
    case Type::VoteClose:return 4;
    case Type::CrewEntry:return sizeof(drmission::CrewEntry);
    case Type::LobbyRules:return sizeof(drvote::Rules);
    case Type::VoteMarks:return sizeof(drvote::Marks);
    case Type::Pick:case Type::Collect:return sizeof(Character);case Type::SeatUpdate:return SeatBytes;case Type::Activity:return 1;case Type::Award:return 2;case Type::Ping:case Type::Pong:return 8;default:return FingerprintBytes;}
}
inline bool decode(const void *data,size_t bytes,Packet &out){
    if(!data||bytes<HeaderBytes||bytes>MaxPacketBytes)return false;
    auto b=static_cast<const uint8_t *>(data);
    if(rd32(b)!=Magic||b[4]!=Version||b[5]!=0||b[7]!=0)return false;
    Type t=Type(b[6]);if(!type_valid(t))return false;
    size_t n=rd32(b+8);if(n!=bytes-HeaderBytes)return false;
    if(n!=body_bytes(t))return false;
    out={t,rd32(b+12),{},b+HeaderBytes,n};memcpy(out.nonce,b+16,16);
    return out.seq!=0;
}
inline size_t encode(uint8_t *dst,Type type,uint32_t seq,const uint8_t nonce[16],const void *body,size_t size){
    if(!dst||!nonce||!body||!seq||!type_valid(type)||size>((MaxPacketBytes-HeaderBytes)))return 0;
    if(size!=body_bytes(type))return 0;
    memset(dst,0,HeaderBytes);wr32(dst,Magic);dst[4]=Version;dst[6]=uint8_t(type);
    wr32(dst+8,uint32_t(size));wr32(dst+12,seq);memcpy(dst+16,nonce,16);memcpy(dst+32,body,size);return HeaderBytes+size;
}
struct Session {
    bool host=false;Phase phase=Phase::Closed;uint32_t tx=0,rx=0;uint8_t nonce[16]={};
    uint8_t fingerprint[FingerprintBytes]={};
    void begin(bool is_host,const uint8_t fp[32],const uint8_t seed[16]){
        host=is_host;phase=host?Phase::AwaitHello:Phase::AwaitChallenge;tx=rx=0;
        memcpy(fingerprint,fp,32);memset(nonce,0,16);if(host)memcpy(nonce,seed,16);
    }
    // Called only after the Steam transport has authenticated and authorized
    // its peer. No SteamID, player slot, command or path is accepted in packets.
    bool accept(const Packet &p){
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
            }else if(p.type!=Type::Ping&&p.type!=Type::Pong&&p.type!=Type::RoadPause){
                if(host ? (p.type!=Type::Pick&&p.type!=Type::MissionInput&&p.type!=Type::VotePick&&p.type!=Type::MenuCommand&&p.type!=Type::ReturnLobby&&p.type!=Type::ReadyUp) :
                   (p.type!=Type::SeatUpdate&&p.type!=Type::Activity&&p.type!=Type::Award&&p.type!=Type::Collect&&
                    p.type!=Type::MissionFrame&&p.type!=Type::MissionTiles&&p.type!=Type::MissionActors&&p.type!=Type::MissionEnd&&
                    p.type!=Type::Appearance&&p.type!=Type::Resident&&p.type!=Type::CrewEntry&&p.type!=Type::VoteOpen&&p.type!=Type::VoteText&&p.type!=Type::MenuState&&p.type!=Type::VoteMarks&&p.type!=Type::VoteClose&&p.type!=Type::LobbyRules&&p.type!=Type::StatGain&&p.type!=Type::LivingSeats&&p.type!=Type::VoteRoll&&p.type!=Type::Sound&&p.type!=Type::Light&&p.type!=Type::ReadyState&&p.type!=Type::Particles&&p.type!=Type::World))return false;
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
struct Rate {
    uint64_t at=0;uint32_t tokens=60;
    bool take(uint64_t now){
        if(now<at)return false;
        if(!at)at=now;
        uint64_t add=(now-at)/34;if(add){uint64_t total=tokens+add;tokens=total>60?60:uint32_t(total);at+=add*34;}
        if(!tokens)return false;tokens--;return true;
    }
};
}
