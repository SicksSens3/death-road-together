#pragma once
// Tests only (DRTC_TEST_ANIM_LOG): how things animate on the host and how the guest draws them.
// The host writes one row per animated thing in its players' rooms on every native tick, read from the real
// thing; the guest writes one row per thing it draws on every frame, read from the draw model it fills.
// Both sides log the same fields (the ones _zombie_draw, _human_draw and _pet_draw read), so
// tools/anim_compare.py can line the two files up. The file is anim_log.csv beside online.log (the
// profile's DR2C folder). It holds no names or Steam IDs. Does nothing unless the variable is set.
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
namespace animlog {
// side: H host thing, G guest draw model. src (guest): 0 own survivor, 1 teammate, 2 other actor, 3 preview.
// x,y: where the thing is (host) or is drawn (guest), in pixels.
static const char *const Header=
    "side,t_us,tick,id,kind,seat,src,x,y,"
    "facing,tilt44,step152,turn153,face154,arm158,aim15c,aim164,flash190,ranged200,w202,engine208,frame20a,"
    "sw218,sw21c,sw220,sw224,attack22c,wobble234,top238,flop239,state23a,mouth23d,hp254,tired278,talk27f,phase7c,glow70,"
    "vx38,vy3c,odo228,epoch,room,generation,pet_bank,weapon,weapon_sprite,boarded,draw_layer,draw_order\n";
// kind 3: the location's car (velocity 0x38/0x3c and odometer 0x228 drive its wheels and shake).
inline bool enabled(){static const bool on=getenv("DRTC_TEST_ANIM_LOG")!=nullptr;return on;}
inline FILE *open(const char *dir){
    static FILE *f;static bool tried;
    if(!tried&&enabled()){
        tried=true;char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\anim_log.csv",dir);
        f=fopen(path,"w");
        if(f){setvbuf(f,nullptr,_IOFBF,1<<20);fputs(Header,f);}
    }
    return f;
}
// Bound the unwritten tail on forced QA shutdown to less than a typical delayed draw.
inline void flush(FILE *f,uint64_t now_us){
    static uint64_t at;
    if(f&&now_us>=at&&now_us-at>=50000ull){at=now_us;fflush(f);}
}
template<typename T> inline T rd(const uint8_t *p,unsigned off){T v;memcpy(&v,p+off,sizeof(v));return v;}
inline void row(FILE *f,char side,uint64_t t_us,uint32_t tick,int id,int kind,int seat,int src,float x,float y,const uint8_t *p,
                uint32_t epoch,unsigned room,uint32_t generation,unsigned bank,unsigned weapon,int sprite,
                int boarded=0,int draw_layer=0,int draw_order=0){
    if(!f)return;
    fprintf(f,"%c,%llu,%u,%d,%d,%d,%d,%.2f,%.2f,"
              "%d,%.2f,%d,%d,%d,%.1f,%.1f,%.1f,%d,%d,%d,%d,%d,"
              "%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%d,%u,%u,%u,%u,%u,%d,%d,%d,%d\n",
            side,(unsigned long long)t_us,tick,id,kind,seat,src,x,y,
            p[8],rd<float>(p,0x44),int(int8_t(p[0x152])),p[0x153],p[0x154],
            rd<float>(p,0x158),rd<float>(p,0x15c),rd<float>(p,0x164),int(int8_t(p[0x190])),p[0x200],rd<uint16_t>(p,0x202),
            p[0x208],p[0x20a],
            rd<float>(p,0x218),rd<float>(p,0x21c),rd<float>(p,0x220),rd<float>(p,0x224),rd<int32_t>(p,0x22c),
            rd<int32_t>(p,0x234),p[0x238],p[0x239],int(int8_t(p[0x23a])),p[0x23d],rd<int32_t>(p,0x254),p[0x278],p[0x27f],
            rd<int32_t>(p,0x7c),p[0x70],rd<float>(p,0x38),rd<float>(p,0x3c),rd<int32_t>(p,0x228),epoch,room,generation,bank,weapon,sprite,
            boarded,draw_layer,draw_order);
}
// Camera/viewport sample per tick (host) or frame (guest), for camera registration and viewport culling.
inline void camera(FILE *f,char side,uint64_t t_us,uint32_t epoch,unsigned room,float cx,float cy,float vw,float vh,float scale,int preview){
    if(f)fprintf(f,"C,%c,%llu,%u,%u,%.2f,%.2f,%.2f,%.2f,%.3f,%d\n",side,(unsigned long long)t_us,epoch,room,cx,cy,vw,vh,scale,preview);
}
// Particle / combat FX draw submission (captured=1 replicated via CombatFx, captured=0 uncaptured native callback).
inline void fx_row(FILE *f,char side,uint64_t t_us,uint32_t epoch,unsigned room,unsigned kind,unsigned sprite,
                   unsigned layer,unsigned pass_layer,float x,float y,int angle10,int sx,int sy,uint32_t upd,uint32_t draw_fn,int captured,unsigned seq=0){
    if(f)fprintf(f,"F,%c,%llu,%u,%u,%u,%u,%u,%u,%.2f,%.2f,%d,%d,%d,%06x,%06x,%d,%u\n",
                 side,(unsigned long long)t_us,epoch,room,kind,sprite,layer,pass_layer,x,y,angle10,sx,sy,upd,draw_fn,captured,seq);
}
// Item sprite submitted to the guest draw, or selected by the host's native item model.
inline void item(FILE *f,uint64_t now,uint32_t epoch,unsigned room,unsigned id,uint32_t gen,unsigned sprite){
    if(f)fprintf(f,"P,%llu,%u,%u,%u,%u,%u\n",(unsigned long long)now,epoch,room,id,gen,sprite);
}
// An event row: E,t_us,name,a,b,c (the guest's input changes, its own predicted swings, and "breath": each survivor's
// idle breathing in thousandths as its draw uses it, with the host's tick or the counter the guest's draw replaced).
// "car-view" stores camera-relative x and y in hundredths of a game pixel and the native wheel frame (0 or 1).
inline void event(FILE *f,uint64_t t_us,const char *name,int a=0,int b=0,int c=0){
    if(f)fprintf(f,"E,%llu,%s,%d,%d,%d\n",(unsigned long long)t_us,name,a,b,c);
}
}
