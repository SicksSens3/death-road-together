// Built for the verified 32-bit UVULA executable. Only the host runs the
// mission. The guest state has no save, AI, RNG, region scripts or map loader.
#include <cmath>
namespace mission {
using namespace drmission;
static bool installed,active;
static bool switch_requested;
static Character appearance[4];
struct Resident {uint32_t epoch,generation;Character look;};
static Resident residents[Capacity+1];
static bool pet_valid(unsigned bank,unsigned body){
    return bank>=1&&bank<=2&&body<unsigned(FN(0x489bb0,int,int)(bank));
}
static uint32_t epoch,frame,life[Capacity+1];
static int character[4];
static bool roster_started;
static int remote_living=-1;
static uint8_t *survivor[4];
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
static bool in_mission(){return state()==0x4d1400||native_menu();}
static bool receive(Peer&,const drnet::Packet&);
static bool key(int);
static bool install();
static int focus();
static void popup(int);
}
static uint64_t sent_at,input_at;
static Receiver replica;
static Scene outbound;
struct PublishedTiles {uint8_t room;TileRow rows[Rows];};
static PublishedTiles published_tiles[4];
static int sprites(){return FN(0x406960,int,void)();}
static uint8_t *thing(int id){return (uint8_t*)0x9632e0+id*0x304;}
static int seat_of(uint8_t *t){
    for(int i=0;i<4;i++)if(survivor[i]==t)return i;
    return -1;
}
static int vote_buttons(int);
// Run game script with "player" being another survivor (a guest's): the script word reads the followed
// player slot, 0x9e20e8[0x9e223c]; it's swapped for the one call and put back.
static void as_player(uint8_t *who,const char *script){
    int idx=*(int*)0x9e223c;if(idx<0||idx>3)idx=0;
    auto slot=(uint8_t**)0x9e20e8+idx;auto keep=*slot;
    *slot=who;eval_local(script);*slot=keep;
}
static uint16_t mission_car; // the location's vehicle (a survivor's .inside_id at the start)
// Each player has their own car menu (the game's is the host's own). Its items, as the game builds them
// (car-logic.df car-menu-setup): LET'S BOOGIE (get out) while the car has just arrived (.anim.state -2),
// START THE CAR (state 0) or FLOOR IT!, HONK, GET OUT. Like the game's, it only works while the car is
// slow (|vel.x| <= 1): not while it drives in.
static const char *car_words[4]={"car-get-out","car-start","car-go","car-honk"};
static int car_menu_items(const uint8_t *car,int *word,const char **label,bool arriving){
    int n=0;int8_t st=int8_t(car[0x23a]);
    // the game builds its menu once as the car pulls in (LET'S BOOGIE then); a guest's shows it until the
    // guest has been out once
    if(st==-2||arriving){word[n]=0;label[n++]="LET'S BOOGIE";}
    if(st==0){word[n]=1;label[n++]="START THE CAR";}else{word[n]=2;label[n++]="FLOOR IT!";}
    word[n]=3;label[n++]="HONK";word[n]=0;label[n++]="GET OUT";
    return n;
}
static bool car_menu_ready(const uint8_t *car){float vx;memcpy(&vx,car+0x38,4);return std::isfinite(vx)&&std::fabs(vx)<=1.f;}
// host: a guest's pick, run as that guest (GET OUT gets only that guest out; bots following it go too)
static void car_menu_pick(int seat,int word){
    if(seat<1||seat>3||word<0||word>3)return;auto t=survivor[seat];if(!t)return;
    unsigned v=field(t,0x54);if(!v||v>=600)return;auto car=thing(v);
    if(field(car,0)!=v||!car_menu_ready(car))return;
    as_player(t,car_words[word]);
    char l[64];snprintf(l,sizeof(l),"P%d car menu: %s",seat+1,car_words[word]);log_line(l);
}
// players' own survivors don't copy their leader in and out of the car (the follower logic, 0x4694a0:
// a follower gets in when its leader is in, out when it's out): only the bots do
static unsigned follow_skips;
extern "C" int __cdecl dr_player_survivor(uint8_t *t){bool p=active&&hosting&&t&&seat_of(t)>=0;if(p)++follow_skips;return p;}
__attribute__((naked)) static void follow_car_stub(){
    __asm__ volatile(
        "push %eax\n push %ecx\n push %edx\n push %edx\n call _dr_player_survivor\n add $4,%esp\n"
        "test %eax,%eax\n pop %edx\n pop %ecx\n pop %eax\n jnz 1f\n push $0x4694a0\n ret\n 1: ret\n");
}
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
static uint8_t *new_actor(int kind){
    auto t=FN(0x452710,uint8_t*,int)(kind);
    if(t){unsigned id=field(t,0);if(id&&id<=Capacity&&!++life[id])++life[id];}
    return t;
}
static int input_poll(int pad,int mode,float *axes){
    if(!polling_seat){
        if(active&&hosting&&(panel::opened||!survivor[0])){axes[0]=axes[1]=0;return 0;}
        return FN(0x44c9e0,int,int,int,float*)(pad,mode,axes);
    }
    const auto &p=peers[polling_seat-1];
    Input v{};
    if(p.connection&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350)v=p.input;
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
    if(seat<1||!peers[seat-1].connection||!survivor[seat])return action();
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
    with_owner(hero,[&]{FN(0x4555a0,void,uint8_t*,uint8_t*)(target,hero);return 0;});
    dialogue_seat=seat_of(hero);dialogue_epoch=epoch;
    dialogue_character=*(int*)(hero+0x148);
}
static void dialogue_choice(void *handler){
    auto execute=[&]{FN(0x48fa50,void,void*)(handler);return 0;};
    if(!hosting||!active||dialogue_epoch!=epoch||dialogue_seat<1||dialogue_seat>=4){execute();return;}
    auto hero=survivor[dialogue_seat];
    if(!hero||!peers[dialogue_seat-1].connection||*(int*)(hero+0x148)!=dialogue_character)return;
    int previous=FN(0x47d2e0,int,int)(hero[4]);
    with_owner(hero,execute);
    FN(0x47d2e0,int,int)(previous);
}
// The engine dispatches expired thing timers separately from actor updates.
static int thing_timer(uint8_t *t,uint8_t *other,int event,void *handler,int flags){
    auto execute=[&]{return FN(0x4525f0,int,uint8_t*,uint8_t*,int,void*,int)(t,other,event,handler,flags);};
    if(!t||t[2]!=2)return execute();
    return with_owner(t,[&]{
        int result=execute();
        return result;
    });
}
static int actor_event(uint8_t *t,int event,void *other){
    return with_owner(t,[&]{return FN(0x4468a0,int,uint8_t*,int,void*)(t,event,other);});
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
        if(field(npc,0)!=id||npc[2]!=1||npc[4]!=hero[4]||seat_of(npc)>=0||!*(void**)(npc+0x94))continue;
        float dx=*(float*)(npc+0x2c)-*(float*)(hero+0x2c),dy=*(float*)(npc+0x30)-*(float*)(hero+0x30);
        float distance=dx*dx+dy*dy;
        bool touching=distance<=100.f&&
            int(*(float*)(npc+0x2c)/16)==int(*(float*)(hero+0x2c)/16)&&
            int(*(float*)(npc+0x30)/16)==int(*(float*)(hero+0x30)/16);
        if(distance<=nearest&&(touching||FN(0x45b800,int,void*,void*,int,int)(hero,npc,8,0))){
            target=npc;nearest=distance;
        }
    }
    return target;
}
static void read_human_input(uint8_t *t){
    int seat=active&&hosting?seat_of(t):-1;
    if(seat<1||!peers[seat-1].connection){FN(0x45ea80,void,uint8_t*)(t);return;}
    // Human input can take the follower-AI branch even inside a player
    // update. Supply the same bounded intent fields consumed by human_update.
    auto &p=peers[seat-1];Input v{};
    if(!(panel::view.opened&(1u<<seat))&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350)v=p.input;
    memcpy(t+0x174,t+0x16c,8);memcpy(t+0x264,t+0x260,4);
    *(uint32_t*)(t+0x260)=v.buttons;
    float x=v.x/127.f,y=v.y/127.f,mag=std::sqrt(x*x+y*y);
    if(mag>1){x/=mag;y/=mag;}
    *(float*)(t+0x16c)=x;*(float*)(t+0x170)=y;t[0x90]=0;
    if(x||y)*(float*)(t+0x158)=FN(0x41d4e0,float,float,float)(x,y);
    // Native Use is bit 4. The current target contributes its eligible flags
    // during human_update, and the native handler consumes exactly one item.
    const auto pressed=v.buttons&~*(uint32_t*)(t+0x264);
    const bool interact=(pressed&4)!=0;
    if(interact&&!field(t,0x54)&&mission_car){
        auto car=thing(mission_car);
        float dx=*(float*)(car+0x2c)-*(float*)(t+0x2c),dy=*(float*)(car+0x30)-*(float*)(t+0x30);
        if(field(car,0)==mission_car&&car[4]==t[4]&&dx*dx+dy*dy<40.f*40.f){
            as_player(t,"mission.vehicle@ cyoa-car");
            char l[48];snprintf(l,sizeof(l),"P%d got in the vehicle",seat+1);log_line(l);
            return;
        }
    }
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
        const int tx=int(std::floor((*(float*)(t+0x2c)+x*10)/16)),
                  ty=int(std::floor((*(float*)(t+0x30)+y*10)/16));
        int old=FN(0x47d2e0,int,int)(t[4]);
        if(tx>=0&&ty>=0&&tx<FN(0x47d580,int,void)()&&ty<FN(0x47d590,int,void)()){
            auto tile=FN(0x47d730,uint8_t*,int,int)(tx,ty);
            if(tile[0]==15||tile[0]==16){
                auto dir=(float*)0x4d6e60+2*(tile[0xfb]&3);
                if(dir[0]*x+dir[1]*y>.5f){
                    if(tile[0]==16&&tile[0xe8]==1){
                        if(interact){*(uint32_t*)(t+0x270)=0;
                            FN(0x4683e0,int,uint8_t*,void*,int,int)(t,tile,tx,ty);}
                    }else if(tile[0]==15||int8_t(tile[0xe8])<=0){
                        with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,tx,ty);});
                    }
                }
            }
        }
        FN(0x47d2e0,int,int)(old);
    }
}
static int follow_link(uint8_t *t,void *tile,int x,int y){
    return with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,x,y);});
}
static bool hook_sites(){
    struct Call {uintptr_t address,original,replacement;uint8_t opcode=0xe8;};
    Call calls[]={
        {0x433068,0x47ad50,(uintptr_t)text_size::wrap},{0x433089,0x47ad50,(uintptr_t)text_size::wrap},
        {0x432b00,0x47ad50,(uintptr_t)text_size::wrap},{0x432d29,0x47ad50,(uintptr_t)text_size::wrap},
        {0x474b31,0x4038b0,(uintptr_t)text_size::label},{0x474b76,0x4038b0,(uintptr_t)text_size::label,0xe9},
        {0x41bf58,0x403630,(uintptr_t)text_size::span},{0x41c0b7,0x4038b0,(uintptr_t)text_size::label},
        {0x4571eb,0x4525f0,(uintptr_t)thing_timer},
        {0x456bda,0x4468a0,(uintptr_t)actor_event},{0x456da6,0x4468a0,(uintptr_t)actor_event},
        {0x45ed74,0x44c9e0,(uintptr_t)input_poll},
        {0x46b63f,0x4694a0,(uintptr_t)follow_car_stub},{0x46be44,0x4694a0,(uintptr_t)follow_car_stub},
        {0x46716a,0x45ea80,(uintptr_t)read_human_input},
        {0x457518,0x4794d0,(uintptr_t)panel::world_buttons},{0x457543,0x4751a0,(uintptr_t)panel::world_start},
        {0x4b032f,0x478490,(uintptr_t)panel::options_return},
        {0x457553,0x477a90,(uintptr_t)panel::world_key},{0x4b0b57,0x4b0350,(uintptr_t)panel::swap_buttons},
        {0x4575b0,0x4051b0,(uintptr_t)panel::focus},{0x457563,0x48ae20,(uintptr_t)panel::popup},
        {0x4b8457,0x454b20,(uintptr_t)follow_link,0xe9},{0x45519d,0x454b20,(uintptr_t)follow_link},
        {0x4339a2,0x48fa50,(uintptr_t)dialogue_choice},
        {0x4338b9,0x4794d0,(uintptr_t)vote_buttons},{0x433903,0x4794d0,(uintptr_t)vote_buttons},
        {0x45c48b,0x452710,(uintptr_t)new_actor},{0x4c35f8,0x452710,(uintptr_t)new_actor}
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
static void assign_living(){
    auto team=road_team;
    for(int i=0;i<4;i++)if(!seats[i].id||!alive_on_team(character[i])){
        if(i&&character[i]){peers[i-1].input={};peers[i-1].input_at=0;}
        character[i]=0;
    }
    // Reserve all surviving owners before assigning any vacant seat.
    for(int i=0;i<4;i++)if(!character[i]&&seats[i].id){
        for(int k=0;k<8;k++){
            int id=team[(i+k)%8];
            if(alive_on_team(id)&&std::find(character,character+4,id)==character+4){
                character[i]=id;roster_started=true;break;
            }
        }
    }
}
static void reconcile_team(bool entering){
    assign_living();find_survivors();
    for(int id=1;id<256;id++)if(follow_player[id]&&!field_npc(id))follow_player[id]=0;
    if(entering)roster_started=true;
    auto &local=*(uint8_t**)0x9e20e8;
    if(!survivor[0]){
        for(int i=1;i<4;i++)if(survivor[i]){
            auto watch=survivor[i];local=watch;*(int*)0x9e2238=character[i];
            if(*(int*)0x9d6294!=watch[4])FN(0x4548f0,void,int)(watch[4]);
            memcpy((void*)0xa10340,watch+0x2c,8);break;
        }
        return;
    }
    if(local==survivor[0])return;
    if(!local||local[2]!=1||seat_of(local)>0||!alive_on_team(*(int*)(local+0x148))){
        // A native pause-menu selection cannot take another connected seat.
        local=survivor[0];*(int*)0x9e2238=character[0];
        FN(0x4548f0,void,int)(local[4]);memcpy((void*)0xa10340,local+0x2c,8);
    }else if(seat_of(local)<0){
        int id=*(int*)(local+0x148);
        character[0]=id;survivor[0]=local;
    }
}
static int collect(){
    int n=0,limit=sprites();
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[4]>=200)continue;
        // not shown on the host either: inside a vehicle (.inside_id), invisible or unseen
        if((field(t,0x54)||t[0x13]||t[0x12])&&!(t[2]==1&&seat_of(t)>=0))continue; // (players' own survivors always go)
        Actor a{};a.id=id;a.generation=life[id]?life[id]:1;a.room=t[4];
        a.x=coordinate(t,0x2c);a.y=coordinate(t,0x30);a.z=coordinate(t,0x34);
        a.facing=t[8]!=0;
        if(t[2]==1){
            int seat=seat_of(t);int ch=*(int*)(t+0x148);if(ch<1||ch>255)continue;
            auto c=FN(0x428ae0,uint8_t*,int)(ch);
            a.kind=seat>=0?1:4;a.seat=seat>=0?seat:0;a.step=std::min<unsigned>(2,t[0x152]);
            if(field(c,0x96)){
                unsigned bank=field(c,0x96),body=field(c,0xbc);
                if(!pet_valid(bank,body))continue;
                a.upper=bank;a.visual=body;
            }else if(seat<0){
                auto look=describe(c);if(!look.name[0]||!engine_valid(look))continue;
                auto &r=residents[id];
                static uint64_t resident_sent[Capacity+1];
                // (and every 3 s again: a guest that missed it, or joined later, still gets the look)
                if(r.epoch!=epoch||r.generation!=a.generation||memcmp(&look,&r.look,sizeof(look))||GetTickCount64()-resident_sent[id]>3000){
                    r={epoch,a.generation,look};resident_sent[id]=GetTickCount64();
                    uint8_t wire[10+sizeof(Character)];drnet::wr32(wire,epoch);drnet::wr32(wire+4,a.generation);
                    memcpy(wire+8,&a.id,2);memcpy(wire+10,&look,sizeof(look));
                    broadcast(Type::Resident,wire,sizeof(wire));
                }
            }
        }else if(t[2]==2){
            a.kind=2;a.visual=field(t,0x14c);a.upper=t[0x14e];a.step=t[0x153]&1;a.pose=t[0x23a]&3;
        }else{
            a.kind=3;a.visual=field(t,0xd8)&0x3fff;
            if(!a.visual||a.visual>=limit)continue;
        }
        outbound.actors[n++]=a;
    }
    return n;
}
static bool end_view(Peer &p){
    if(!p.has_view)return true;
    p.has_view=false;p.input={};p.input_at=0;
    return send_packet(p,Type::MissionEnd,&p.mission_epoch,sizeof(p.mission_epoch));
}
static bool publish(Peer &p,int seat,int n){
    int watch=seat;
    if(!survivor[seat]){for(watch=0;watch<4&&!survivor[watch];++watch){}}
    if(watch==4||!n)return end_view(p);
    auto hero=survivor[watch];
    const int old=FN(0x47d2e0,int,int)(hero[4]);
    const int width=FN(0x47d580,int,void)(),height=FN(0x47d590,int,void)();
    // Keep the window inside the map wherever possible. A room smaller than
    // the window is sent once, even as its occupants move or enter by car.
    const int left=std::clamp(int(std::floor(*(float*)(hero+0x2c)/16))-Columns/2,0,std::max(0,std::min(512,width)-Columns));
    const int top=std::clamp(int(std::floor(*(float*)(hero+0x30)/16))-Rows/2,0,std::max(0,std::min(512,height)-Rows));
    Frame h{epoch,frame,int16_t(left),int16_t(top),uint16_t(n),hero[4],uint8_t(watch),uint8_t(watch!=seat),
            uint16_t(std::clamp(width,1,512)),uint16_t(std::clamp(height,1,512))};
    auto &last=published_tiles[seat];
    const bool keyframe=!p.has_view||p.mission_epoch!=epoch||last.room!=h.room;
    h.changed_rows=0;
    auto base=*(uint8_t**)0x86ca3c;
    auto tileAtlas=**(uint8_t***)0x4d14b0;
    int tileBase=int(((uintptr_t)tileAtlas-(uintptr_t)base)/32),limit=sprites();
    for(int y=0;y<Rows;y++){
        TileRow r{};r.number=frame;r.row=y;
        for(int x=0;x<Columns;x++)if(left+x>=0&&left+x<width&&top+y>=0&&top+y<height){
            auto tile=FN(0x47d730,uint8_t*,int,int)(left+x,top+y);
            for(int layer=0;layer<5;layer++){
                auto data=tile+10*layer;int index=int16_t(field(data,2));
                int sprite=tileBase+index+data[4];
                if(index>0&&sprite>0&&sprite<limit)r.sprite[x][layer]=sprite;
            }
        }
        if(keyframe||memcmp(last.rows[y].sprite,r.sprite,sizeof(r.sprite))){
            h.changed_rows|=uint64_t(1)<<y;
            last.rows[y]=r;
        }
    }
    FN(0x47d2e0,int,int)(old);
    bool ok=send_packet(p,Type::MissionFrame,&h,sizeof(h));
    for(int y=0;y<Rows&&ok;y++)if(h.changed_rows&(uint64_t(1)<<y))
        ok=send_packet(p,Type::MissionTiles,&last.rows[y],sizeof(TileRow));
    last.room=h.room;p.mission_epoch=epoch;p.has_view=true;
    for(int i=0;i<n&&ok;i+=Batch){
        Actors a{};a.number=frame;a.count=std::min(n-i,Batch);
        memcpy(a.values,outbound.actors+i,sizeof(Actor)*a.count);
        ok=send_packet(p,Type::MissionActors,&a,sizeof(a));
    }
    return ok;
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
static unsigned rendered_frames,rendered_tiles,rendered_zombies;
static void spectator_hud(bool paused){
    const float w=FN(0x404e00,float,void)();
    const float native=*(float*)0x4d14ac,ui=native*text_size::scales[text_size::level];
    set_position(w*.5f-30.f*ui,16.f*ui,native);
    FN(0x474b80,void,const char*,int)("SPECTATING",0);
    if(paused){
        set_position(w*.5f-33.f*ui,27.f*ui,native);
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
static void replica_pan(const Actor &hero,float w,float h,float scale){
    const auto &frame=replica.shown.header;
    uint64_t now=GetTickCount64();
    if(pan_room!=hero.room||pan_epoch!=frame.epoch||frame.spectator||!(dr_mouse_settings()&2)){
        pan_room=hero.room;pan_epoch=frame.epoch;pan_time=now;pan_x=pan_y=0;
    }
    float x,y,gx=0,gy=0;
    if(!frame.spectator&&(dr_mouse_settings()&2)&&dr_pointer(&x,&y)){
        gx=32.f*dr_mouse_edge(x,w);gy=32.f*dr_mouse_edge(y,h);
    }
    float ease=1.f-std::exp(-float(std::min<uint64_t>(now-pan_time,64))/85.f);pan_time=now;
    pan_x=replica_bound_pan(pan_x+(gx-pan_x)*ease,hero.x*.25f,w*.5f/scale,frame.left,Columns,frame.room_columns);
    pan_y=replica_bound_pan(pan_y+(gy-pan_y)*ease,hero.y*.25f,h*.5f/scale,frame.top,Rows,frame.room_rows);
}
static uint16_t pointer_angle(){
    float x,y;
    if(!(dr_mouse_settings()&1)||!dr_pointer(&x,&y))return 0;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),scale=replica_scale(w,h);
    float dx=(x-w*.5f)/scale+pan_x,dy=(y-h*.5f)/scale+pan_y;
    if(dx*dx+dy*dy<4.f)return 0;
    int tenths=int(std::lround(FN(0x41d4e0,float,float,float)(dx,dy)*10));
    return uint16_t(1+(tenths+3600)%3600);
}
// a guest's own car menu (drawn by native_view; input in mission_tick)
static struct {int shown,sel;int word[4];const char *label[4];int8_t y;uint8_t buttons;uint32_t epoch;bool arriving;} car_menu;
static void draw_car_menu(float w,float h){
    if(!car_menu.shown)return;
    const float native=*(float*)0x4d14ac;
    char text[64];snprintf(text,sizeof(text),"\x8e %s \x8b",car_menu.label[car_menu.sel]);
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    set_position(w*.5f,h-20.f*native,native);
    FN(0x474b80,void,const char*,int)(text,1);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// The mission clock, top left, as the game draws it (0x44c020): the host's time of day (0x9e20fc, seconds)
// as h:mm with A/P, minutes in fives, and " L<day>" (the leaf) when 0x9d62b8 is set.
static void guest_clock(){
    int secs=*(int*)0x9e20fc;if(secs<=0||*(int*)0xa1164c||*(int*)0x9d6394)return;
    int hours=secs/3600,h24=hours%24,h12=hours%12;if(!h12)h12=12;int minute=(secs/60)%60/5*5;
    char text[32];int n=snprintf(text,sizeof(text),"%d:%02d%s",h12,minute,h24>11?"P":"A");
    if(int day=*(int*)0x9d62b8)snprintf(text+n,sizeof(text)-n," L%d",day);
    // the clock's own glyphs: digits shifted into the digital set, A/P, the leaf (L), a blank, the colon
    const uint8_t colon=(*(int*)0x7cba40&0x40)?0xc1:0xcd;
    for(char *c=text;*c;c++){uint8_t v=uint8_t(*c);
        *c=char(v==' '?0xc1:v=='A'?0xce:v=='P'?0xcf:v=='L'?0xd6:v==':'?colon:uint8_t(v-0x6d));}
    const float native=*(float*)0x4d14ac;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    set_position(0,0,native);
    float width=FN(0x4039f0,float,void*,const char*)((void*)0xa3fb04,text);
    FN(0x409c70,void,double,double)(int(width)/native*.5+8.,11.);
    FN(0x409d20,void,float,float,float,float)(.6f,.2f,.2f,1.f);
    FN(0x474b80,void,const char*,int)(text,1);
    // the glow: two additive passes, a little smaller and then a little larger, dimmed (flickering)
    int mode=*(int*)0x86db24;FN(0x474a70,void,int)(1);
    float k=.25f+.05f*std::sin(float(GetTickCount64()%1000)*.00628f);
    FN(0x409d20,void,float,float,float,float)(.6f*k,.2f*k,.2f*k,1.f);
    *(double*)0x4d10d8*=.9;*(double*)0x4d10e0*=.9;
    FN(0x474b80,void,const char*,int)(text,1);
    *(double*)0x4d10d8/=.8571428344363258;*(double*)0x4d10e0/=.8571428344363258;
    FN(0x474b80,void,const char*,int)(text,1);
    FN(0x474a70,void,int)(mode);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// The host's world, drawn by the game's own mission renderer (world_mirror.h), camera on our survivor.
static bool native_view(const Actor &hero,float w,float h){
    static const bool off=getenv("DRTC_TEST_NO_WORLD")!=nullptr; // tests: the sketch renderer
    float x,y;int map;
    if(off||!world::survivor(hero.id,x,y,map))return false;
    world::write();
    world::smooth();
    // the camera on our survivor as it's shown (glided), not where the newest update put it
    if(hero.id>0&&hero.id<world::ThingCount){
        auto ht=(uint8_t*)(world::Things+size_t(hero.id)*world::ThingBytes);
        float sx,sy;memcpy(&sx,ht+0x2c,4);memcpy(&sy,ht+0x30,4);
        if(*(uint16_t*)ht&&std::isfinite(sx)&&std::isfinite(sy)&&(sx!=0||sy!=0)){x=sx;y=sy;}
        // in the car (arriving, waiting): what the host's camera shows, not the car
        if(*(uint16_t*)(ht+0x54)&&(world::guest.host_camera[0]||world::guest.host_camera[1])){x=world::guest.host_camera[0];y=world::guest.host_camera[1];}
    }
    if(static const bool sl=getenv("DRTC_TEST_SMOOTH_LOG")!=nullptr;sl){ // tests: how often the shown position moves
        static float lx,ly;static unsigned frames,moved;static uint64_t at;
        ++frames;if(x!=lx||y!=ly)++moved;lx=x;ly=y;
        if(GetTickCount64()-at>5000){at=GetTickCount64();char m_[96];snprintf(m_,sizeof(m_),"smooth: %u of %u frames moved",moved,frames);log_line(m_);frames=moved=0;}
    }
    world::particles_frame();
    world::fade();
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
    const float scale=*(float*)0x4d14ac;
    replica_pan(hero,w,h,scale);
    light::apply(x,y);
    *(int*)0x9d6294=map;
    *(float*)0xa10340=x+pan_x;*(float*)0xa10344=y+pan_y;
    // the followed player is our own survivor while drawing (the exit hint and the like are drawn for it)
    int keep_follow=*(int*)0x9e223c;uintptr_t keep_slot=*(uintptr_t*)0x9e20e8;
    if(hero.id>0&&hero.id<world::ThingCount){*(int*)0x9e223c=0;*(uintptr_t*)0x9e20e8=world::Things+size_t(hero.id)*world::ThingBytes;}
    // drawn as the mission screen (the world draw puts particle layer -1 at the camera only then)
    int keep_state=*(int*)0x4d1038;*(int*)0x4d1038=0x4d1400;
    FN(0x44bc20,void,void)();
    *(int*)0x4d1038=keep_state;
    *(int*)0x9e223c=keep_follow;*(uintptr_t*)0x9e20e8=keep_slot;
    guest_clock();
    draw_car_menu(w,h);
    const float ox=w*.5f-(x+pan_x)*scale,oy=h*.5f-(y+pan_y)*scale;
    // (blood and decals are the game's own now; the old particle overlay drew loose sprites over them)
    static const bool overlay=getenv("DRTC_TEST_PARTICLE_OVERLAY")!=nullptr; // tests
    if(overlay)particle_draw(0,255,ox,oy,scale,light::have);
    if(replica.shown.header.spectator)spectator_hud(panel::freeze()||vote_showing());
    memcpy((void*)0x4d10c0,turtle,96);
    FN(0x47c7d0,void,void)();++rendered_frames;
    static uint64_t said;if(GetTickCount64()-said>10000){said=GetTickCount64();
        char t[160];snprintf(t,sizeof(t),"world: drawing the host's world natively (map %d at %.0f,%.0f), %u particles",map,x,y,world::guest.particles);log_line(t);}
    return true;
}
static void render(){
    // A native mission updates global_scale through main_update_with_buttons.
    // The guest owns a separate state and must service live window resizes too.
    FN(0x472330,int,void)();
    // A replica owns its entire viewport, including the space outside the room.
    // The previous native state may have left dialogue buttons in either buffer.
    glPushAttrib(GL_COLOR_BUFFER_BIT|GL_SCISSOR_BIT);
    glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glPopAttrib();
    const auto &s=replica.shown;if(!s.header.number)return;
    const Actor *hero=nullptr;
    for(int i=0;i<s.header.count;i++)if(s.actors[i].kind==1&&s.actors[i].seat==s.header.seat)hero=&s.actors[i];
    if(!hero)return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    if(native_view(*hero,w,h))return;
    const float scale=replica_scale(w,h);
    replica_pan(*hero,w,h,scale);
    const float ox=w*.5f-(hero->x*.25f+pan_x)*scale,oy=h*.5f-(hero->y*.25f+pan_y)*scale;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
    // Submit only visible terrain plus a margin for tile artwork at the edge.
    const float span=16.f*scale;
    const int x0=std::clamp(int(std::floor(-ox/span))-s.header.left-2,0,Columns);
    const int x1=std::clamp(int(std::ceil((w-ox)/span))-s.header.left+2,0,Columns);
    const int y0=std::clamp(int(std::floor(-oy/span))-s.header.top-2,0,Rows);
    const int y1=std::clamp(int(std::ceil((h-oy)/span))-s.header.top+2,0,Rows);
    unsigned tiles=0,zombies=0;
    // the host's lighting, centred on our own survivor (light_sync.h)
    const bool lit=light::apply(hero->x*.25f,hero->y*.25f);
    static uint64_t near_log;if(getenv("DRTC_TEST_NEAR_LOG")&&GetTickCount64()-near_log>5000){near_log=GetTickCount64();
        char t[900];int n=snprintf(t,sizeof(t),"near hero:");
        for(int i=0;i<s.header.count&&n<850;i++){auto &a=s.actors[i];float dx=(a.x-hero->x)*.25f,dy=(a.y-hero->y)*.25f;
            if(dx*dx+dy*dy<40*40)n+=snprintf(t+n,sizeof(t)-n," [id%d k%d vis%x up%d st%d po%d z%d d%.0f,%.0f]",a.id,a.kind,a.visual,a.upper,a.step,a.pose,a.z,dx,dy);}
        log_line(t);}
    static uint64_t light_log;if(getenv("DRTC_TEST_LIGHT_LOG")&&GetTickCount64()-light_log>5000){light_log=GetTickCount64();
        set_position(0,0,1);light::tile(hero->x*.25f+64,hero->y*.25f);float*c=(float*)0x4d1110;int mode=*(int*)0x9d62cc;
        char t[160];snprintf(t,sizeof(t),"light: have %d mode %d lit %d gloom %.2f size %d colour %.2f %.2f %.2f",light::have,mode,lit,*(float*)0x9d62c0,*(int*)0x9d62c8,c[0],c[1],c[2]);log_line(t);}
    static const unsigned skip_layers=getenv("DRTC_TEST_SKIP_LAYERS")?unsigned(atoi(getenv("DRTC_TEST_SKIP_LAYERS"))):0u; // tests
    for(int layer=0;layer<5;layer++){
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)if(auto id=s.tiles[y].sprite[x][layer])if(!(skip_layers>>layer&1)){
            // Whole-pixel tile edges: at a fractional scale, independently rounded tiles leave hairline
            // gaps between rows. Each tile fills exactly from its edge to its neighbour's.
            float l=std::round(ox+(x+s.header.left)*16*scale),r=std::round(ox+(x+s.header.left+1)*16*scale);
            float t=std::round(oy+(y+s.header.top)*16*scale),b=std::round(oy+(y+s.header.top+1)*16*scale);
            set_position((l+r)*.5f,(t+b)*.5f,scale);
            FN(0x409d00,void,double)((r-l)/16.);FN(0x409d10,void,double)((b-t)/16.);
            if(lit)light::tile(float((x+s.header.left)*16+8),float((y+s.header.top)*16+8));
            draw_sprite(id,0);++tiles;
        }
        if(layer!=3)continue;
        particle_draw(0,3,ox,oy,scale,lit); // the host's blood and floor particles, under the people
        for(int i=0;i<s.header.count;i++){
            const auto &a=s.actors[i];if(a.room!=hero->room)continue;
            set_position(ox+a.x*.25f*scale,oy+(a.y-a.z)*.25f*scale,scale);
            if(a.kind==3){if(lit)light::tile(a.x*.25f,a.y*.25f);draw_sprite(a.visual,a.facing);continue;}
            // Construct only local renderer inputs. Never deserialize native structures.
            alignas(4) uint8_t model[0x304]{};
            field(model,0)=601;model[8]=a.facing;model[0x152]=a.step;
            if(a.kind==2){
                field(model,0x14c)=a.visual;model[0x14e]=a.upper;model[0x153]=a.step;
                model[0x23a]=a.pose;FN(0x4c17f0,void,void*,int)(model,0);++zombies;
            }else{
                // an NPC whose look hasn't arrived would draw as a blank (a white blob): skip it until it does
                if(a.kind==4&&!a.upper){auto &r=residents[a.id];if(r.epoch!=s.header.epoch||r.generation!=a.generation){
                    static uint64_t said;if(GetTickCount64()-said>10000){said=GetTickCount64();log_line("guest: an NPC's look hasn't arrived; not drawing it yet");}
                    continue;}}
                auto ch=FN(0x428ae0,uint8_t*,int)(255);
                uint8_t original[0x2e0];memcpy(original,ch,sizeof(original));memset(ch,0,sizeof(original));
                if(a.upper){field(ch,0x96)=a.upper;field(ch,0xbc)=a.visual;}
                else if(a.kind==4){auto &r=residents[a.id];if(r.epoch==s.header.epoch&&r.generation==a.generation)apply_character(ch,r.look,false);}
                else apply_character(ch,appearance[a.seat].name[0]?appearance[a.seat]:seats[a.seat].character,false);
                for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1;
                *(int*)(model+0x148)=255;model[0x23a]=11;
                FN(0x461a10,void,void*,int)(model,0);memcpy(ch,original,sizeof(original));
            }
        }
    }
    particle_draw(4,255,ox,oy,scale,lit); // and the ones above them
    if(s.header.spectator)spectator_hud(panel::freeze()||vote_showing());
    memcpy((void*)0x4d10c0,turtle,96);
    FN(0x47c7d0,void,void)();++rendered_frames;rendered_tiles=tiles;rendered_zombies=zombies;

}
static void (*guest_state[])()={nullptr,nullptr,render,nullptr};
static bool replica_control(){
    return !hosting&&party_active&&replica.shown.header.number&&!replica.shown.header.spectator&&
           !panel::opened&&!vote_showing()&&state()==(int)(uintptr_t)guest_state;
}
static bool local_weapon_control(){
    return (!lobby_id||(hosting&&active&&survivor[0]&&!panel::opened&&!vote_showing()&&!run_ending))&&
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
static void clear_view(){
    pan_x=pan_y=0;pan_room=-1;dr_clear_mouse_buttons();
    bool exit_replica=game_mode&&!hosting&&
        (state()==(int)(uintptr_t)guest_state||panel::native_menu());
    panel::reset();
    if(exit_replica){FN(0x474760,void,void)();FN(0x474780,void,int)(0x4d147c);}
    memset(&replica,0,sizeof(replica));
    world::reset();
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
static void seat_tick(){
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
static bool mission_owned(int id){
    if(!hosting||!mission::active||!id)return false;
    for(int i=1;i<4;i++)if(peers[i-1].connection&&mission::character[i]==id)return true;
    return false;
}
static void mission_reset(){
    mission::active=false;mission::clear_view();
    memset(mission::crew,0,sizeof(mission::crew));mission::next_crew=0;
    for(auto &p:peers)memset(p.last_crew,0,sizeof(p.last_crew));
    memset(mission::character,0,sizeof(mission::character));
    memset(mission::survivor,0,sizeof(mission::survivor));
    memset(mission::appearance,0,sizeof(mission::appearance));
    memset(mission::residents,0,sizeof(mission::residents));
    mission::switch_requested=false;mission::roster_started=false;mission::remote_living=-1;
}
static void cycle_survivor(int seat){
    using namespace mission;
    auto team=road_team;int start=0;
    for(int i=0;i<8;i++)if(team[i]==character[seat])start=i;
    for(int step=1;step<=8;step++){
        int id=team[(start+step)%8];if(!id)continue;
        bool taken=false;for(int i=0;i<4;i++)if(seats[i].id&&character[i]==id)taken=true;
        if(taken)continue;
        for(int n=1;n<=Capacity;n++){
            auto t=thing(n);
            if(field(t,0)!=n||t[2]!=1||*(int*)(t+0x148)!=id)continue;
            auto ch=FN(0x428ae0,uint8_t*,int)(id);
            if(*(int*)(ch+320)<=0)continue;
            if(!pet_valid(field(ch,0x96),field(ch,0xbc))){
                auto look=describe(ch);if(!look.name[0]||!engine_valid(look))continue;
            }
            character[seat]=id;find_survivors();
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
    if(vote_showing()||!lobby_id)return false;
    if(hosting&&active&&state()==0x4d1400){if(survivor[0])cycle_survivor(0);return true;}
    if(!hosting&&state()==(int)(uintptr_t)guest_state){switch_requested=true;return true;}
    return false;
}
template<typename T> static T mission_value(const drnet::Packet &p){T v;memcpy(&v,p.body,sizeof(v));return v;}
static bool mission_receive(Peer &p,const drnet::Packet &packet){
    using namespace mission;
    if(!game_mode||!installed)return false;
    if(packet.type==Type::LivingSeats){
        if(hosting||packet.body[0]>15||!party_active)return false;
        remote_living=packet.body[0];return true;
    }
    if(packet.type==Type::MenuCommand||packet.type==Type::MenuState)return panel::receive(p,packet);
    if(packet.type==Type::MissionInput){
        auto v=mission_value<Input>(packet);
        if(!hosting||!valid_input(v)||(v.aim&&!dr_mouse_enabled())||(v.weapon_steps&&!dr_wheel_available())||!p.mission_epoch||v.epoch>p.mission_epoch)return false;
        if(active&&alive_on_team(character[1+(&p-peers)])&&p.has_view&&v.epoch==epoch&&!vote_showing()&&panel::in_mission()&&!(panel::view.opened&(1u<<(1+(&p-peers))))){
            int seat=int(&p-peers)+1;
            if(v.buttons&8)cycle_survivor(seat);
            else if(v.weapon_steps&&!panel::freeze()&&survivor[seat]&&*(int*)(survivor[seat]+0x148)==character[seat])
                cycle_weapon(survivor[seat],v.weapon_steps);
            v.weapon_steps=0; // Apply each reliable input once, never during held-input polling.
            v.buttons&=7;p.input=v;p.input_at=GetTickCount64();
        }
        return true;
    }
    if(hosting||!party_active||(!guest_on_road&&!town_session))return false;
    if(packet.type==Type::Resident){
        Resident r{};r.epoch=drnet::rd32(packet.body);r.generation=drnet::rd32(packet.body+4);
        uint16_t id;memcpy(&id,packet.body+8,2);memcpy(&r.look,packet.body+10,sizeof(r.look));
        if(!id||id>Capacity||!r.epoch||r.epoch<p.mission_epoch||!r.generation||
           !r.look.name[0]||!engine_valid(r.look))return false;
        residents[id]=r;return true;
    }
    if(packet.type==Type::CrewEntry)return receive_crew(mission_value<CrewEntry>(packet));
    if(packet.type==Type::Appearance){
        unsigned seat=packet.body[0];Character look{};
        memcpy(&look,packet.body+1,sizeof(look));
        if(seat>=4||!seats[seat].id||!look.name[0]||!drnet::valid_character(look)||!engine_valid(look))return false;
        appearance[seat]=look;return true;
    }
    if(packet.type==Type::MissionEnd){
        if(mission_value<uint32_t>(packet)!=p.mission_epoch)return false;
        clear_view();return true;
    }
    if(packet.type==Type::MissionFrame){
        auto h=mission_value<Frame>(packet);
        if(!replica.shown.header.number)refresh_road_roster(true);
        if(!h.epoch||(p.mission_epoch&&h.epoch<p.mission_epoch))return false;
        if(!replica.begin(h,local_slot()))return false;
        p.mission_epoch=h.epoch;return true;
    }
    if(packet.type==Type::MissionTiles)return replica.tile(mission_value<TileRow>(packet),sprites());
    if(packet.type==Type::MissionActors){
        auto a=mission_value<Actors>(packet);if(a.count>Batch)return false;
        for(int i=0;i<a.count;i++){auto &v=a.values[i];if((v.kind==1||v.kind==4)&&v.upper&&!pet_valid(v.upper,v.visual))return false;}
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.actors(a,sprites()))return false;
        // Native title/road effects can still be active when the first complete
        // scene takes over. Stop those voices once, preserving local music and volume.
        if(replica.shown.header.epoch!=previous_epoch){
            FN(0x409160,int,const void*)(nullptr);
        }
        return true;
    }
    return false;
}
static void mission_tick(){
    using namespace mission;
    if(dr_wheel_available()&&at_title())dr_migrate_weapon_bindings();
    bool local_raid=dr_wheel_available()&&local_weapon_control()&&dr_local_mouse_raid();
    if(local_raid||replica_control()){
        dr_poll_weapon_keys();
        if(local_raid)cycle_weapon(lobby_id?survivor[0]:FN(0x45bdf0,uint8_t*,int)(0),dr_take_weapon_steps());
    }else dr_clear_mouse_buttons();
    if(!installed||!lobby_id||run_ending||vote_showing())return;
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
        if(entering){active=true;if(!++epoch)++epoch;sent_at=0;memset(appearance,0,sizeof(appearance));mission_car=0;}
        reconcile_team(entering);
        panel::refresh();
        if(panel::freeze())return;
        if(panel::native_menu()){
            panel::background=true;
            FN(0x457500,void,void)();
            panel::background=false;
            if(!panel::native_menu())return;
        }
        world::host_tick(epoch,true);
        world::host_particles();
        for(int i=0;i<4;i++)if(survivor[i]&&field(survivor[i],0x54))mission_car=field(survivor[i],0x54);
        {static unsigned was_in[4];static uint32_t was_epoch; // (the log: who gets out or in, and when)
         if(was_epoch!=epoch){was_epoch=epoch;memset(was_in,0,sizeof(was_in));}
         for(int i=0;i<4;i++){unsigned in=survivor[i]?field(survivor[i],0x54):0;
            if(in!=was_in[i]){char l[96];snprintf(l,sizeof(l),"P%d %s the vehicle (frame %u, follower logic skipped %u times)",i+1,in?"is in":"left",*(uint32_t*)0x530320,follow_skips);log_line(l);was_in[i]=in;}}}
        // tests (DRTC_TEST_KILL_GUEST=ms): the first guest's survivor loses all its health that long into the location
        if(static const char *kill=getenv("DRTC_TEST_KILL_GUEST");kill&&survivor[1]){
            static uint32_t done_epoch;static uint64_t since;static uint32_t since_epoch;
            if(since_epoch!=epoch){since_epoch=epoch;since=now;}
            if(done_epoch!=epoch&&now-since>uint64_t(atoi(kill))){done_epoch=epoch;
                if(auto ch=FN(0x45c500,uint8_t*,void*)(survivor[1]))*(int*)(ch+0x140)=0;log_line("test: the guest's survivor's health set to 0");}
        }
        // tests (DRTC_TEST_KILL_HOST=ms): the same for the host's survivor
        if(static const char *killh=getenv("DRTC_TEST_KILL_HOST");killh&&survivor[0]){
            static uint32_t done_h;static uint64_t since_h;static uint32_t since_he;
            if(since_he!=epoch){since_he=epoch;since_h=now;}
            if(done_h!=epoch&&now-since_h>uint64_t(atoi(killh))){done_h=epoch;
                if(auto ch=FN(0x45c500,uint8_t*,void*)(survivor[0]))*(int*)(ch+0x140)=0;log_line("test: the host's survivor's health set to 0");}
        }
        // tests (DRTC_TEST_SAY=text): the host's survivor says it every 4 s (the game's own speech text)
        if(static const char *say=getenv("DRTC_TEST_SAY");say&&survivor[0]){
            static uint64_t said;if(now-said>4000){said=now;FN(0x44f9a0,void,void*,const char*,int)(survivor[0],say,240);} // (4 s on screen)
        }
        if(now-sent_at<100)return;
        sent_at=now;++frame;int count=collect();
        for(int i=0;i<4;i++)if(survivor[i]){
            auto look=describe(FN(0x428ae0,uint8_t*,int)(character[i]));
            if(look.name[0]&&engine_valid(look)&&memcmp(&look,&appearance[i],sizeof(look))){
                uint8_t wire[sizeof(look)+1];wire[0]=uint8_t(i);memcpy(wire+1,&look,sizeof(look));
                broadcast(Type::Appearance,wire,sizeof(wire));appearance[i]=look;
            }
        }
        for(int i=1;i<4;i++)if(peers[i-1].session.phase==drnet::Phase::Ready&&
            !publish(peers[i-1],i,count))close_connection(peers[i-1],"Mission send failed");
    }else if(replica.shown.header.number&&party_active&&(guest_on_road||town_session)){
        panel::refresh_menu();
        if(!panel::native_menu()&&state()!=(int)(uintptr_t)guest_state)FN(0x474780,void,void*)(guest_state);
        if(replica.shown.header.spectator){switch_requested=false;return;}
        if(now-input_at<16)return; // (every frame: controls feel immediate)
        input_at=now;float axes[2]{};
        int buttons=FN(0x44c9e0,int,int,int,float*)(0,2,axes);
        Input v{replica.shown.header.epoch,int8_t(std::clamp(axes[0],-1.f,1.f)*127),
            int8_t(std::clamp(axes[1],-1.f,1.f)*127),uint8_t(buttons&7)};
        if(replica_control()){v.aim=pointer_angle();v.buttons|=dr_replica_mouse_buttons();v.weapon_steps=int8_t(dr_take_weapon_steps());}
        if(panel::opened||vote_showing()){v.x=v.y=0;v.buttons=0;v.aim=0;v.weapon_steps=0;}
        if(switch_requested){v.buttons|=8;switch_requested=false;}
        // our own car menu: up/down to choose, any action to pick (sent to the host, run as us)
        car_menu.shown=0;
        if(!panel::opened&&!vote_showing()){
            unsigned hid=0;for(int i=0;i<replica.shown.header.count;i++)if(replica.shown.actors[i].kind==1&&replica.shown.actors[i].seat==replica.shown.header.seat)hid=replica.shown.actors[i].id;
            if(hid&&hid<600&&world::ready()){
                auto me=(uint8_t*)&world::guest.things[hid*world::ThingWords];unsigned cv=field(me,0x54);
                if(cv&&cv<600){auto car=(uint8_t*)&world::guest.things[cv*world::ThingWords];
                    if(field(car,0)==cv&&car_menu_ready(car)){
                        if(car_menu.epoch!=replica.shown.header.epoch){car_menu.epoch=replica.shown.header.epoch;car_menu.arriving=true;}
                        int n=car_menu_items(car,car_menu.word,car_menu.label,car_menu.arriving);car_menu.shown=n;
                        if(car_menu.sel>=n)car_menu.sel=n-1;
                        int nav=(v.y<-64&&car_menu.y>=-64)?-1:(v.y>64&&car_menu.y<=64)?1:0;
                        if(nav)car_menu.sel=(car_menu.sel+nav+n)%n;
                        uint8_t b=v.buttons&7,pressed=b&~car_menu.buttons;
                        // tests (DRTC_TEST_CAR_PICK=ms): pick the first item once the menu has shown that long
                        if(static const char *tp=getenv("DRTC_TEST_CAR_PICK");tp){static uint64_t since;static bool done;if(!since)since=now;
                            if(!done&&now-since>uint64_t(atoi(tp))){done=true;car_menu.sel=n-1;pressed=1; // (GET OUT, the last)
                                char l[64];snprintf(l,sizeof(l),"test: car state %d, %d items, picking %s",int(int8_t(car[0x23a])),n,car_menu.label[n-1]);log_line(l);}}
                        if(pressed){MenuCommand c{replica.shown.header.epoch,0,CarMenu,uint8_t(car_menu.word[car_menu.sel]),0,0};
                            if(!send_packet(peers[0],Type::MenuCommand,&c,sizeof(c)))leave();car_menu.sel=0;}
                        car_menu.y=v.y;car_menu.buttons=b;v.x=v.y=0;v.buttons=0; // (the menu has the controls)
                    }}
                else if(world::guest.things[hid*world::ThingWords])car_menu.arriving=false; // (out of the car: no LET'S BOOGIE next time)
            }
        }
        if(!car_menu.shown){car_menu.y=0;car_menu.buttons=0xff;} // (a button held while getting in doesn't pick)
        // tests (DRTC_TEST_GUEST_WALK=ms): the guest walks right, down, left, up, each for that long
        if(static const char *walk=getenv("DRTC_TEST_GUEST_WALK");walk&&!panel::opened&&!vote_showing()){
            int ms=std::max(500,atoi(walk));int leg=int((now/ms)%4);
            const int8_t dx[4]={127,0,-127,0},dy[4]={0,127,0,-127};v.x=dx[leg];v.y=dy[leg];
            // DRTC_TEST_GUEST_MELEE=1 too: swings (the attack button) a few times a second while walking
            if(static const bool melee=getenv("DRTC_TEST_GUEST_MELEE")!=nullptr;melee&&now%400<120)v.buttons|=1;
        }
        if(!send_packet(peers[0],Type::MissionInput,&v,sizeof(v)))leave();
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
