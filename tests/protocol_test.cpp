#include "../src/online/protocol.h"
#include "../src/online/content.h"
#include "../src/online/own_prediction.h"
#include "../src/online/speculative_room.h"
#include "../src/online/room_wait.h"
#include "../src/online/local_presentation.h"
#include "../src/online/remote_interpolation.h"
#include "../src/online/hiccup.h"
#define DRTC_RESIDENT_TILE_UNIT_TEST 1
#include "../src/online/resident_room_study.h"
#undef DRTC_RESIDENT_TILE_UNIT_TEST
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include <vector>
#include <string>
#include "../src/online/walk_prediction.h"
using namespace drnet;
constexpr uint64_t fixture_id(unsigned seat){return (uint64_t(1)<<56) | (uint64_t(1)<<52) | (uint64_t(1)<<32) | seat;}
static int checks;
#define CHECK(x) do{checks++;if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
// Deterministic presentation replay. The input and host poses are identical in both modes.
static int walking_replay(){
    using namespace drmission;
    puts("scenario mode first_draw_ms peak_error_world_px final_error_world_px backsteps");
    const char *names[]={"walk","walk_100ms_rtt","solid_wall","dynamic_block"};
    for(int scenario=0;scenario<4;scenario++)for(int enabled:{0,1}){
        Scene scene{};scene.header.epoch=1;scene.header.number=1;scene.header.room_columns=scene.header.room_rows=16;
        if(scenario==2)scene.tiles[2].solid=uint64_t(1)<<3; // Solid wall at x=[192..255], y=[128..191]
        Actor raw{};raw.id=3;raw.kind=1;raw.generation=1;raw.seat=1;
        raw.x=int16_t(scenario==2?191:160);raw.y=160;
        const int start_x=raw.x;
        WalkPrediction preview{};
        preview.draw(raw,scene,0,enabled,980);
        preview.start(Input{1,127,0,0},4,1000);
        int first=-1,peak=0,last=0,prev_x=start_x,backsteps=0;bool nudged=false;
        const int ack_ms=scenario==1?112:32;
        const int move_ms=scenario==1?160:64;
        for(int ms=0;ms<=384;ms+=16){
            if((scenario==0||scenario==1)&&ms>=move_ms)raw.x=int16_t(start_x+2*(1+(ms-move_ms)/16));
            auto shown=preview.draw(raw,scene,ms>=ack_ms?4:0,enabled,1000+ms);
            if(first<0&&shown.x!=start_x)first=ms;
            if(shown.x>prev_x)nudged=true;
            if(nudged&&shown.x<prev_x&&raw.x-start_x<=8)backsteps++;
            prev_x=shown.x;
            last=std::abs(shown.x-raw.x);peak=std::max(peak,last);
        }
        printf("%s %s %d %.2f %.2f %d\n",names[scenario],enabled?"on":"off",first,peak*.25,last*.25,backsteps);
        if(scenario==2){CHECK(first==-1&&peak==0&&last==0&&backsteps==0);}
        else if(scenario==3){CHECK(first==(enabled?0:-1)&&peak<=8&&last==0);}
        else{CHECK(first==(enabled?0:move_ms)&&peak<=8&&last==0&&backsteps==0);}
    }
    return 0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--walk-replay"))return walking_replay();
    {
        // A teammate that newer motion for the shown room omits is hidden, not frozen at its last pose.
        using drmission::RemotePlayerInterp;using drmission::Actor;
        RemotePlayerInterp r{};r.reset();
        Actor p2{};p2.kind=1;p2.seat=1;p2.room=3;p2.id=7;
        Actor zombie=p2;zombie.kind=2;
        CHECK(!r.departed(p2,5,40));
        r.absent(5,3,1,40);
        CHECK(r.departed(p2,5,40));               // motion of the shown scene's frame omits P2
        CHECK(r.departed(p2,5,39));               // still hidden behind an older committed scene
        CHECK(!r.departed(p2,5,41));              // a newer committed scene decides
        CHECK(!r.departed(p2,6,40));              // another epoch
        Actor other_room=p2;other_room.room=4;
        CHECK(!r.departed(other_room,5,40));      // another room
        CHECK(!r.departed(zombie,5,40));          // only teammates
        Actor p3=p2;p3.seat=2;
        CHECK(!r.departed(p3,5,40));              // only the omitted seat
        Actor bad=p2;bad.seat=9;
        CHECK(!r.departed(bad,5,40));
        r.absent(5,3,9,40);                       // out-of-range seat ignored
        r.push(5,4,1,0,0,0,1000);                 // motion in another room does not clear it
        CHECK(r.departed(p2,5,40));
        r.push(5,3,1,64,64,0,1000);               // listed again in this room: shown again
        CHECK(!r.departed(p2,5,40));
        r.absent(5,3,1,40);r.reset();
        CHECK(!r.departed(p2,5,40));
    }
    {
        CHECK(drlocal::personal_menu_choice("Console (local): OFF")&&drlocal::personal_menu_choice("Console (local): ON"));
        CHECK(!drlocal::personal_menu_choice(nullptr)&&!drlocal::personal_menu_choice("CHANGE EVENT MODE")&&
              !drlocal::personal_menu_choice("Console (local): ON extra"));
        CHECK(!drlocal::filtered_console_line("2 2 +",5));
        CHECK(drlocal::filtered_console_line("sTeAm NAME: fixture",19));
        CHECK(drlocal::filtered_console_line("mods/example",12));
        CHECK(drlocal::filtered_console_line("123456789012345",15));
        const char dotted[]={'1','.','2','.','3','.','4',0};
        CHECK(drlocal::filtered_console_line(dotted,7)&&!drlocal::filtered_console_line("3.14",4));
        CHECK(drlocal::ping_right_units(3,0)==218 && drlocal::ping_right_units(3,1)==160 && drlocal::ping_right_units(3,2)==102);
        CHECK(drlocal::ping_right_units(1,0)==102);
        using drlocal::CheatCommand;
        CHECK(drlocal::cheat_command("cheats enabled")==CheatCommand::Enable);
        CHECK(drlocal::cheat_command("cheats disabled")==CheatCommand::Disable);
        for(auto input:{"","enabled","CHEATS ENABLED"," cheats enabled","cheats enabled ","cheats enabled x","cheats  enabled","cheats enabled\n"})
            CHECK(drlocal::cheat_command(input)==CheatCommand::Other);
        CHECK(drlocal::cheat_command(nullptr)==CheatCommand::Other);
        int native_calls=0;
        auto native_typing=[&]{++native_calls;return 7;};
        CHECK(drlocal::cursor_typing(true,native_typing)==1 && native_calls==0);
        CHECK(drlocal::cursor_typing(false,native_typing)==7 && native_calls==1);
        CHECK(drlocal::cursor_typing(false,[]{return 0;})==0);
        bool drawing_scaled=false;
        {
            drlocal::ScopedDrawFlag outer(drawing_scaled);
            CHECK(drawing_scaled);
            {drlocal::ScopedDrawFlag inner(drawing_scaled);CHECK(drawing_scaled);}
            CHECK(drawing_scaled);
        }
        CHECK(!drawing_scaled);
        CHECK(!strcmp(drlocal::cheat_feedback(true,false,true),"Cheats enabled.\n"));
        CHECK(!strcmp(drlocal::cheat_feedback(true,false,false),"Cheats disabled.\n"));
        CHECK(!strcmp(drlocal::cheat_feedback(false,true,true),"Only the host controls team cheats.\n"));
        CHECK(!strcmp(drlocal::cheat_feedback(false,false,false),"Cheats are unavailable.\n"));
        drlocal::CheatSession cheats{};
        CHECK(!cheats.effective(false) && !cheats.effective(true));
        CHECK(!cheats.change(CheatCommand::Enable,false,false,true) && !cheats.unlocked);
        CHECK(!cheats.change(CheatCommand::Enable,true,true,true) && !cheats.unlocked);
        CHECK(!cheats.change(CheatCommand::Enable,true,false,false) && !cheats.unlocked);
        CHECK(cheats.change(CheatCommand::Enable,true,false,true) && cheats.effective(false) && !cheats.effective(true));
        CHECK(!cheats.change(CheatCommand::Disable,true,true,true) && cheats.unlocked);
        CHECK(!cheats.change(CheatCommand::Other,true,false,true) && cheats.unlocked);
        CHECK(cheats.change(CheatCommand::Disable,true,false,true) && !cheats.unlocked);
        using drlocal::PingColor;
        CHECK(drlocal::classify_ping(-1,PingColor::Good)==PingColor::Unknown);
        CHECK(drlocal::classify_ping(100,PingColor::Unknown)==PingColor::Good);
        CHECK(drlocal::classify_ping(101,PingColor::Good)==PingColor::High);
        CHECK(drlocal::classify_ping(91,PingColor::High)==PingColor::High);
        CHECK(drlocal::classify_ping(90,PingColor::High)==PingColor::Good);
        CHECK(drlocal::classify_ping(0,PingColor::Unknown)==PingColor::Unknown);
        CHECK(drlocal::classify_ping(INT32_MAX,PingColor::Good)==PingColor::High);
        CHECK(drlocal::guest_console_allows(58,true,true));
        CHECK(drlocal::personal_menu_choice("Ping Indicator (local): OFF") && drlocal::personal_menu_choice("Ping Indicator (local): ON"));
        CHECK(!drlocal::personal_menu_choice("Ping Indicator (local): ON extra"));
        drlocal::ConsoleGate gate{};
        CHECK(!gate.toggle_key(0x300,53,false));gate.enabled=true;
        CHECK(gate.toggle_key(0x300,53,false)&&!gate.toggle_key(0x301,53,false));
        CHECK(!gate.toggle_key(0x300,53,true)&&!gate.toggle_key(0x300,66,false));
        CHECK(!gate.neutral(false,true)&&gate.neutral(true,true)&&gate.neutral(true,false));
        CHECK(gate.neutral(false,true)&&gate.neutral(false,false)&&!gate.neutral(false,true));
        CHECK(drlocal::guest_console_allows(57,true,true));
        for(int op:{0,11,23,28,29,33,52,53,54,56,999})CHECK(!drlocal::guest_console_allows(op,true,true));
        CHECK(drlocal::guest_console_allows(28,false,true)&&drlocal::guest_console_allows(28,true,false));
        uint8_t zero[32]{},policy[5]={recovery_wire::Policy};wr32(policy+1,300);
        Session host{};host.begin(true,zero,zero);host.phase=Phase::Ready;
        Packet forbidden{Type::Recovery,1,{},policy,sizeof(policy)};
        CHECK(!host.accept(forbidden)&&host.rx==0);forbidden.type=Type::LobbyRules;
        CHECK(!host.accept(forbidden)&&host.rx==0);
    }
    {
        using namespace drmission;
        RoomPatch patch{};patch.epoch=7;patch.ticket=21;patch.generation=10;patch.id=2;
        patch.source=1;patch.destination=2;patch.seat=1;patch.width=12;patch.height=9;patch.left=7;patch.top=4;
        CHECK(!patch_valid(patch,100));patch.sprite[2][2][0]=99;CHECK(patch_valid(patch,100));
        CHECK(!patch_valid(patch,99));auto invalid=patch;
        ++invalid.left;CHECK(!patch_valid(invalid,100));invalid=patch;invalid.destination=invalid.source;CHECK(!patch_valid(invalid,100));
        invalid=patch;invalid.width=513;CHECK(!patch_valid(invalid,100));invalid=patch;invalid.seat=0;CHECK(!patch_valid(invalid,100));
        static Scene shown{};shown.header={7,23,0,0,1,1,1,0,12,9};
        auto &hero=shown.actors[0];hero.id=2;hero.kind=1;hero.room=1;hero.seat=1;hero.generation=10;hero.x=9*64;hero.y=6*64;
        CHECK(patch_owner(shown,patch)==&hero);
        PatchSlot slot{};slot.patch=patch;slot.at=1000;slot.last_send=1000;
        CHECK(!slot.budget(2000)&&slot.budget(2001));
        for(unsigned i=0;i<32;++i)CHECK(slot.take_proof(1010+i));
        CHECK(!slot.take_proof(2010)&&slot.take_proof(2011)&&!slot.take_proof(2011));
        Frame arrival=shown.header;arrival.room=2;Actor entered=hero;entered.room=2;
        static TileRow rows[Rows]{};rows[6].sprite[9][0]=99;
        CHECK(patch_matches(patch,arrival,entered,rows));
        rows[6].sprite[9][0]=98;CHECK(!patch_matches(patch,arrival,entered,rows));rows[6].sprite[9][0]=99;
        ++entered.generation;CHECK(!patch_matches(patch,arrival,entered,rows));--entered.generation;
        arrival.spectator=1;CHECK(!patch_matches(patch,arrival,entered,rows));arrival.spectator=0;
        PlayerMotion m{};m.epoch=7;m.frame=25;m.room=2;m.mask=2;m.own.flags=OwnPresent;m.positions[1]={9*64,6*64,0};
        CHECK(patch_arrived(slot,shown,20,m,21,1001));
        PatchSlot missing{};CHECK(!patch_arrived(missing,shown,20,m,21,1001));
        m.mask=1;CHECK(!patch_arrived(slot,shown,20,m,21,1001));m.mask=2;
        ++shown.header.room;CHECK(!patch_arrived(slot,shown,20,m,21,1001));--shown.header.room;
        ++shown.header.seat;CHECK(!patch_arrived(slot,shown,20,m,21,1001));--shown.header.seat;
        CHECK(!patch_arrived(slot,shown,22,m,21,1001));CHECK(!patch_arrived(slot,shown,20,m,22,1001));
        CHECK(!patch_arrived(slot,shown,20,m,21,5000));CHECK(!patch_arrived(slot,shown,20,m,21,999));
        ++hero.generation;CHECK(!patch_arrived(slot,shown,20,m,21,1002));--hero.generation;
        shown.header.spectator=1;CHECK(!patch_arrived(slot,shown,20,m,21,1002));shown.header.spectator=0;
        ++m.epoch;CHECK(!patch_arrived(slot,shown,20,m,21,1002));--m.epoch;
        m.room=1;CHECK(!patch_arrived(slot,shown,20,m,21,1002));m.room=2;
        m.frame=23;CHECK(!patch_arrived(slot,shown,20,m,21,1002));m.frame=25;
        m.own.flags=0;CHECK(!patch_arrived(slot,shown,20,m,21,1002));m.own.flags=OwnPresent;
        m.positions[1].x=6*64;CHECK(!patch_arrived(slot,shown,20,m,21,1002));
        slot.patch.left=0;m.positions[1].x=-1;CHECK(!patch_arrived(slot,shown,20,m,21,1002));
        uint8_t bytes[MaxPacketBytes]{},fp[32]{},base[16]{1},nonce[16]{},reverse[16]{};
        Session guest{},host{};guest.begin(false,fp,base);host.begin(true,fp,base);
        guest.phase=host.phase=Phase::Ready;memcpy(guest.nonce,base,16);
        Session::derive_unreliable_nonce(base,true,nonce);Session::derive_unreliable_nonce(base,false,reverse);
        Packet packet{};auto n=encode_unreliable(bytes,Type::RoomPrefetch,20,nonce,&patch,sizeof(patch));
        CHECK(n==311&&decode(bytes,n,packet)&&guest.accept_unreliable(packet)==UnreliableStatus::Accepted);
        CHECK(guest.accept_unreliable(packet)==UnreliableStatus::Stale);
        CHECK(!decode(bytes,n-1,packet));CHECK(!encode_unreliable(bytes,Type::RoomPrefetch,21,nonce,&patch,sizeof(patch)-1));
        n=encode_unreliable(bytes,Type::RoomPrefetch,21,reverse,&patch,sizeof(patch));
        CHECK(decode(bytes,n,packet)&&host.accept_unreliable(packet)==UnreliableStatus::Invalid&&guest.accept_unreliable(packet)==UnreliableStatus::Invalid);
        n=encode(bytes,Type::RoomPrefetch,1,base,&patch,sizeof(patch));CHECK(decode(bytes,n,packet)&&!guest.accept(packet));
        n=encode_unreliable(bytes,Type::PlayerMotion,5,nonce,&m,sizeof(m));
        CHECK(decode(bytes,n,packet)&&guest.accept_unreliable(packet)==UnreliableStatus::Accepted);
        CHECK(sizeof(DoorProof)==20&&body_size_ok(Type::PlayerMotion,sizeof(m)+sizeof(DoorProof)));
        CHECK(valid_door_proof({0,10,0,0,1},10)&&valid_door_proof({9,10,3,4,1},12)&&!valid_door_proof({0,0,0,0,0},10)&&!valid_door_proof({0,11,0,0,0},10));
        CHECK(!valid_door_proof({10,10,0,0,0},10)&&!valid_door_proof({0,10,-1,0,0},10)&&!valid_door_proof({0,10,0,512,0},10));
        CHECK(!body_size_ok(Type::PlayerMotion,sizeof(m)+4)&&!body_size_ok(Type::PlayerMotion,sizeof(m)+15)&&!body_size_ok(Type::PlayerMotion,sizeof(m)+17));
    }

    {
        using namespace drmission;
        RoomWait w{};Frame f{};f.epoch=3;f.number=20;f.seat=1;f.room=2;
        w.observe(f,1,4,21,3,true,100);w.observe(f,2,3,21,3,true,100);w.observe(f,1,3,21,3,false,100);
        CHECK(!w.covered(f,101));
        f.spectator=1;w.observe(f,1,3,21,3,true,101);f.spectator=0;CHECK(!w.covered(f,102));
        w.observe(f,1,3,21,3,true,110);CHECK(w.covered(f,110));
        w.observe(f,1,3,20,2,true,120);CHECK(w.covered(f,120));
        w.observe(f,1,3,22,3,true,1000);CHECK(w.covered(f,1109)&&!w.covered(f,1110));
        w.observe(f,1,3,23,3,true,1200);CHECK(!w.covered(f,1200));
        w.observe(f,1,3,24,2,true,1300);w.observe(f,1,3,25,3,true,1310);CHECK(w.covered(f,1311));
        w.observe(f,1,3,26,2,true,1320);CHECK(!w.covered(f,1321));
        w.observe(f,1,3,27,3,true,1330);f.number=28;w.commit(f);CHECK(!w.covered(f,1331));
        w.observe(f,1,3,29,3,true,1340);f.room=3;f.number=29;w.commit(f);CHECK(!w.covered(f,1340));
    }
    {
        using namespace drstudy;
        CHECK(resolved_link(0,15,1,10,18) && !resolved_link(0,15,0,10,18));
        CHECK(!resolved_link(0,16,200,10,18) && !resolved_link(0,4,1,10,18));
        CHECK(!resolved_link(0,15,1,0,0) && !resolved_link(0,15,1,-1,18));
        uint8_t bytes[9*8*0x110]{};
        ResidentTiles grid{bytes,9,8},absent{},oversize{bytes,513,8};
        CHECK(grid.at(3,2)==bytes+(2*9+3)*0x110 && !grid.at(9,0) && !grid.at(0,-1));
        CHECK(!absent.at(0,0) && !oversize.at(0,0));
        const auto read=[&](int x,int y){return grid.at(x,y);};
        auto center=sample(9,8,4,4,read);CHECK(center.cells==49);
        CHECK(sample(9,8,0,0,read).cells==16 && !sample(9,8,9,8,read).cells);
        bytes[(2*9+3)*0x110+32]=1;
        CHECK(sample(9,8,4,4,read).hash!=center.hash);
        CHECK(!sample(9,8,4,4,[&](int x,int y){return x==3&&y==2?nullptr:grid.at(x,y);}).cells);
    }
    // Protocol 25 door intent binds to a host-published room visit and live actor identity.
    {
        using namespace drmission;
        Frame f{};f.epoch=4;f.number=100;f.room=2;f.seat=1;f.room_columns=f.room_rows=90;
        include_door(f,{10,12,1},8,12);
        CHECK(valid_door_sites(f));
        Actor hero{};hero.kind=1;hero.id=7;hero.generation=9;hero.seat=1;hero.room=2;
        auto d=predict_door(f,hero,151,198,127,0);
        CHECK(d.id==7 && d.x==10 && d.y==12 && d.room==2);
        CHECK(!predict_door(f,hero,148,198,127,0).id && !predict_door(f,hero,151,198,-127,0).id);
        CHECK(!predict_door(f,hero,165,198,-127,0).id);
        CHECK(!predict_door(f,hero,151,175,127,0).id && !predict_door(f,hero,151,198,0,0).id);
        CHECK(touches_door(145,198,1,0,10,12,16) && !touches_door(140,198,1,0,10,12,16));
        CHECK(!touches_door(176,198,1,0,10,12,16) && !touches_door(160,198,1,0,512,12,16));
        CHECK(!can_enter_link(16,1) && !can_enter_link(4,0) && can_enter_link(16,0) && can_enter_link(15,0));
        CHECK(!toward_door(1,0,3) && !toward_door(0,1,7));
        DoorVisit visit;visit.published(f);++f.number;visit.published(f);f.number=105;visit.published(f);
        auto accepts=[&](DoorIntent intent,uint32_t e=4,uint32_t ack=101){
            return visit.permits(intent,e,ack,7,9,2,90,90,0);
        };
        CHECK(accepts(d) && !accepts(d,3) && !accepts(d,4,99) && !accepts(d,4,103) && !accepts(d,4,106));
        CHECK(visit.permits(d,4,101,7,9,2,90,90,100) && !visit.permits(d,4,101,7,9,2,90,90,101));
        auto bad=d;++bad.id;CHECK(!accepts(bad));bad=d;++bad.generation;CHECK(!accepts(bad));
        bad=d;++bad.room;CHECK(!accepts(bad));bad=d;bad.x=90;CHECK(!accepts(bad));bad=d;bad.y=65535;CHECK(!accepts(bad));
        visit.used=true;CHECK(!accepts(d));f.number++;visit.published(f);CHECK(!accepts(d));
        ++f.room;f.number++;visit.published(f);--f.room;f.number++;visit.published(f);
        CHECK(!accepts(d) && accepts(d,4,f.number));
        const uint32_t old_ack=f.number;
        for(int i=0;i<24;++i){++f.number;visit.published(f);}
        CHECK(!accepts(d,4,old_ack) && accepts(d,4,f.number));
        f.spectator=1;CHECK(!predict_door(f,hero,151,198,127,0).id);f.spectator=0;
        ++hero.seat;CHECK(!predict_door(f,hero,151,198,127,0).id);
        f.doors[1]=f.doors[0];CHECK(!valid_door_sites(f));f.door_count=2;CHECK(!valid_door_sites(f));
        f.door_count=1;f.doors[1]={};f.doors[0].facing=4;CHECK(!valid_door_sites(f));
        f.doors[0].facing=0;f.doors[0].flags=2;CHECK(!valid_door_sites(f));
        f.doors[0].flags=DoorEnterable;CHECK(valid_door_sites(f));
        f.doors[1].flags=DoorEnterable;CHECK(!valid_door_sites(f));
        f.doors[0]={63,0,1};CHECK(!valid_door_sites(f));
        f={};f.room_columns=f.room_rows=63;
        for(int i=0;i<20;i++)include_door(f,{uint8_t(i),8,3},18,8);
        CHECK(f.door_count==DoorSites && f.doors[0].column==18 && valid_door_sites(f));
    }
    {
        using namespace drmission;
        static Receiver rx;
        Frame f{};f.epoch=4;f.number=101;f.seat=1;f.room=2;f.room_columns=f.room_rows=63;f.count=4;
        Actor all[4]{};
        for(int i=0;i<4;++i){auto &a=all[i];a.id=uint16_t(i+1);a.generation=1;a.kind=2;a.room=2;a.x=6*64;a.y=(i%2?20:2)*64;}
        all[3].kind=1;all[3].seat=1;NearActors selection{};selection.select(f,all);
        CHECK(f.near_start==17 && f.near_count==2 && selection.includes(2,2) && selection.includes(2,4));
        auto corrupt=f;corrupt.near_start=Rows-NearRows+1;CHECK(!rx.begin(corrupt,1));
        corrupt=f;corrupt.near_count=Batch+1;CHECK(!rx.begin(corrupt,1));
        corrupt=f;corrupt.changed_rows=1;CHECK(!rx.begin(corrupt,1));
        CHECK(rx.begin(f,1) && !rx.preview_ready());
        auto row=[&](int y){TileRow r{};r.number=f.number;r.row=uint8_t(y);r.sprite[0][0]=2;return r;};
        Actors near{};near.number=f.number;near.count=2;near.values[0]=all[1];near.values[1]=all[3];
        CHECK(!rx.actors(near,16) && !rx.tile(row(0),16) && !rx.tile(row(18),16));
        CHECK(rx.tile(row(17),16) && !rx.tile(row(17),16));
        auto badrow=row(18);badrow.sprite[0][0]=16;CHECK(!rx.tile(badrow,16));
        for(int y=18;y<24;y++)CHECK(rx.tile(row(y),16));
        CHECK(!rx.tile(row(0),16) && !rx.preview_ready());
        auto bad=near;bad.count=1;bad.values[0]=all[3];CHECK(!rx.actors(bad,16));
        bad=near;bad.values[1].kind=2;CHECK(!rx.actors(bad,16));
        bad=near;bad.values[0].y=0;CHECK(!rx.actors(bad,16));
        bad=near;std::swap(bad.values[0],bad.values[1]);CHECK(!rx.actors(bad,16));
        CHECK(rx.actors(near,16) && rx.preview_ready() && !rx.shown.header.number);
        CHECK(!rx.actors(near,16) && !rx.begin(f,1));
        for(int y=0;y<Rows;y++)if(y<17||y>=24)CHECK(rx.tile(row(y),16));
        Actors rest{};rest.number=f.number;rest.count=2;rest.values[0]=all[0];rest.values[1]=all[2];
        bad=rest;bad.values[1]=near.values[0];CHECK(!rx.actors(bad,16));
        CHECK(rx.actors(rest,16) && !rx.pending && !rx.preview_ready());
        for(int i=0;i<4;++i)CHECK(rx.shown.actors[i].id==i+1);
        Frame next=f;++next.number;++next.room;
        CHECK(rx.begin(next,1));
        auto replacement=next;++replacement.number;
        CHECK(!rx.begin(replacement,1));++replacement.room;replacement.changed_rows=1;
        CHECK(!rx.begin(replacement,1) && rx.staging.header.number==next.number);
        replacement.changed_rows=AllRows;CHECK(rx.begin(replacement,1) && rx.shown.header.number==f.number);
        CHECK(!rx.tile(row(17),16) && !rx.preview_ready());
    }
    // Protocol 24 own-survivor prediction: native movement port, rebase + replay, blend and snap.
    {
        using namespace drmission;
        Scene s{};s.header.epoch=3;s.header.number=1;s.header.room=4;s.header.room_columns=s.header.room_rows=32;
        for(int y=0;y<32;y++)s.tiles[y].solid|=uint64_t(1)<<20; // wall column x=[320,336)
        const MoveParams walk{1.3f,0.82f,0};
        const float accel=0.1f*walk.gain;
        // Open floor: velocity converges to accel*damp/(1-damp); diagonal input is normalised.
        MoveState m{100.f,100.f,0.f,0.f};
        for(int i=0;i<240;i++)native_step(s,m,walk,127,0);
        CHECK(std::fabs(m.vx-accel*walk.damp/(1.f-walk.damp))<1e-3f&&m.vy==0.f&&m.y==100.f);
        MoveState d{100.f,100.f,0.f,0.f};
        for(int i=0;i<240;i++)native_step(s,d,walk,127,127);
        CHECK(std::fabs(std::hypot(d.vx,d.vy)-std::fabs(m.vx))<1e-3f);
        // The velocity step is (vel + (input*0.1)*gain)*damp, bit for bit.
        MoveState one{50.f,50.f,0.5f,-0.25f};
        native_step(s,one,walk,64,-127);
        {
            float x=64/127.f,y=-127/127.f;const float mag=std::sqrt(x*x+y*y);if(mag>1.f){x/=mag;y/=mag;}
            const float vx=(0.5f+(x*0.1f)*1.3f)*0.82f,vy=(-0.25f+(y*0.1f)*1.3f)*0.82f;
            CHECK(one.vx==vx&&one.vy==vy&&one.x==50.f+vx&&one.y==50.f+vy);
        }
        // A swing (word 0x22c = 15) damps the velocity once more on 14 ticks, from the attack tick on.
        {
            const double d=walk.damp;
            MoveState sw{100.f,100.f,1.f,0.f};
            native_step(s,sw,walk,0,0,true);
            CHECK(sw.swing==14 && std::fabs(sw.vx-float(d*d))<1e-6f);
            for(int i=1;i<SwingTicks;i++)native_step(s,sw,walk,0,0);
            CHECK(sw.swing==0 && std::fabs(sw.vx-float(std::pow(d,29)))<1e-6f);
            native_step(s,sw,walk,0,0);
            CHECK(std::fabs(sw.vx-float(std::pow(d,30)))<1e-6f);
            MoveState idle{100.f,100.f,1.f,0.f};native_step(s,idle,walk,0,0);
            CHECK(idle.swing==0 && std::fabs(idle.vx-float(d))<1e-6f);
            MoveState held{100.f,100.f,1.f,0.f};native_step(s,held,MoveParams{walk.gain,walk.damp,OwnInputBlocked},0,0,true);
            CHECK(held.swing==0 && std::fabs(held.vx-float(d))<1e-6f);
            // Rebase: a predicted swing the host applied is counted from its step; an unacknowledged one replays.
            Actor self{};self.id=4;self.generation=1;self.room=s.header.room;
            const MoveState host{100,100,2.f,0};
            OwnPrediction sp{};sp.reconcile(s,self,host,walk,0,1000);
            sp.step(s,0,0,1,0,true);sp.step(s,0,0,2);sp.step(s,0,0,3);
            auto acked=sp;acked.reconcile(s,self,host,walk,1,18000,-1,true);
            CHECK(acked.state.swing==12 && std::fabs(acked.state.vx-float(2.0*std::pow(d,4)))<1e-5f);
            auto over=sp;over.reconcile(s,self,host,walk,1,18000,-1,false);
            CHECK(over.state.swing==0 && std::fabs(over.state.vx-float(2.0*d*d))<1e-5f);
            OwnPrediction un{};un.reconcile(s,self,host,walk,0,1000);
            un.step(s,0,0,1);un.step(s,0,0,2);un.step(s,0,0,3);
            un.reconcile(s,self,host,walk,1,18000,-1,true);
            CHECK(un.state.swing==0 && std::fabs(un.state.vx-float(2.0*d*d))<1e-5f);
            OwnPrediction later{};later.reconcile(s,self,host,walk,0,1000);
            later.step(s,0,0,1);later.step(s,0,0,2,0,true);later.step(s,0,0,3);
            later.reconcile(s,self,host,walk,1,18000,-1,false);
            CHECK(later.state.swing==13 && std::fabs(later.state.vx-float(2.0*std::pow(d,4)))<1e-5f);
            auto slipped=sp;slipped.reconcile(s,self,host,walk,1,18000,5,true);  // baseline
            slipped.step(s,0,0,4);slipped.reconcile(s,self,host,walk,3,35000,8,true); // host one tick ahead
            CHECK(slipped.state.swing==11 && slipped.last_slip==1);
            // A running chainsaw (Protocol 27 OwnChainsaw): Attack held damps every tick, release stops it at once.
            const MoveParams saw{walk.gain,walk.damp,uint8_t(OwnChainsaw)};
            MoveState cs{100.f,100.f,1.f,0.f};
            native_step(s,cs,saw,0,0,true,true);
            CHECK(cs.swing==1 && std::fabs(cs.vx-float(d*d))<1e-6f);
            for(int i=0;i<9;i++)native_step(s,cs,saw,0,0,false,true);
            CHECK(cs.swing==1 && std::fabs(cs.vx-float(std::pow(d,20)))<1e-6f);
            native_step(s,cs,saw,0,0,false,false);
            CHECK(cs.swing==0 && std::fabs(cs.vx-float(std::pow(d,21)))<1e-6f);
            MoveState off{100.f,100.f,1.f,0.f};native_step(s,off,walk,0,0,false,true);       // engine not running
            CHECK(off.swing==0 && std::fabs(off.vx-float(d))<1e-6f);
            MoveState bl{100.f,100.f,1.f,0.f};native_step(s,bl,MoveParams{walk.gain,walk.damp,uint8_t(OwnChainsaw|OwnInputBlocked)},0,0,false,true);
            CHECK(bl.swing==0 && std::fabs(bl.vx-float(d))<1e-6f);
            // Rebase: the host's countdown is 1 at a held tick; replayed held steps damp, released ones do not.
            OwnPrediction ch{};ch.reconcile(s,self,host,saw,0,1000);
            ch.step(s,0,0,1,0,true,true);ch.step(s,0,0,2,0,false,true);ch.step(s,0,0,3,0,false,false);ch.step(s,0,0,4,0,false,false);
            auto cr=ch;cr.reconcile(s,self,host,saw,1,18000,-1,true);
            CHECK(cr.state.swing==0 && std::fabs(cr.state.vx-float(2.0*std::pow(d,4)))<1e-5f);
            auto cn=ch;cn.reconcile(s,self,host,saw,1,18000,-1,false);                        // host not swinging
            CHECK(cn.state.swing==0 && std::fabs(cn.state.vx-float(2.0*std::pow(d,4)))<1e-5f);
            OwnPrediction rel{};rel.reconcile(s,self,host,saw,0,1000);                        // pressed, then released
            rel.step(s,0,0,1,0,true,true);rel.step(s,0,0,2);rel.step(s,0,0,3);
            rel.reconcile(s,self,host,saw,1,18000,-1,true);
            CHECK(rel.state.swing==0 && std::fabs(rel.state.vx-float(2.0*d*d))<1e-5f);
            OwnPrediction ck{};ck.reconcile(s,self,host,saw,0,1000);
            ck.step(s,0,0,1,0,false,true);ck.step(s,0,0,2,0,false,true);
            ck.reconcile(s,self,host,saw,1,18000,-1,true);                                     // acked held tick, then one more
            CHECK(ck.state.swing==1 && std::fabs(ck.state.vx-float(2.0*d*d))<1e-5f);
            {OwnMotion o{};o.flags=OwnPresent|OwnChainsaw;o.gain=1.f;o.damp=.5f;CHECK(valid_own_motion(o));o.flags=OwnPresent|128;CHECK(!valid_own_motion(o));}
        }
        {
            Scene after=s;after.header.epoch=11;after.header.room=0;
            Actor a{};a.id=3;a.generation=2;a.room=0;
            OwnPrediction base{};base.reconcile(after,a,{100,100,0,0},walk,1,1000);
            after.header.room=1;a.room=1;a.x=400;a.y=400;
            base.remember_entry_draw(after.header.epoch,a,10000);
            auto small=base;
            CHECK(small.reconcile(after,a,{108,100,0,0},walk,2,20000)==8.f);
            CHECK(small.draw(a,20000).x==400 && small.draw(a,120000).x==432);
            auto large=base;
            CHECK(large.reconcile(after,a,{133,100,0,0},walk,2,20000)==33.f);
            CHECK(large.snaps==1 && large.draw(a,20000).x==532);
            auto stale=base;
            CHECK(stale.reconcile(after,a,{108,100,0,0},walk,2,110001)==0.f && stale.draw(a,110001).x==432);
            auto replaced=base;++a.generation;
            CHECK(replaced.reconcile(after,a,{108,100,0,0},walk,2,20000)==0.f && replaced.draw(a,20000).x==432);
        }
        {
            OwnPrediction stopped{};Actor self{};self.id=4;self.generation=1;self.room=s.header.room;
            MoveState host{100,100,0,0};
            stopped.reconcile(s,self,host,walk,0,1000);
            stopped.step(s,0,0,1);stopped.reconcile(s,self,host,walk,1,18000);
            stopped.state.x=103;
            stopped.step(s,0,0,2);stopped.reconcile(s,self,host,walk,2,35000);
            CHECK(stopped.blend_ms==OwnPrediction::RestBlendMs && stopped.draw(self,80000).x==400);
            auto pending=stopped;pending.step(s,127,0,3);
            pending.reconcile(s,self,host,walk,2,52000);CHECK(pending.blend_ms==OwnPrediction::BlendMs);
            auto moving=stopped;host.x+=1.f;
            moving.reconcile(s,self,host,walk,2,52000);CHECK(moving.blend_ms==OwnPrediction::BlendMs);
            auto stale=stopped;host.x-=1.f;
            stale.reconcile(s,self,host,walk,2,200000);CHECK(stale.blend_ms==OwnPrediction::BlendMs);
        }
        // Blocked input and frozen survivors do not move under their own input.
        MoveState b{100.f,100.f,0.f,0.f};
        for(int i=0;i<30;i++)native_step(s,b,MoveParams{walk.gain,walk.damp,OwnInputBlocked},127,0);
        CHECK(b.x==100.f&&b.vx==0.f);
        MoveState f{100.f,100.f,2.f,0.f};
        native_step(s,f,MoveParams{walk.gain,walk.damp,OwnFrozen},127,0);
        CHECK(f.x==100.f);
        // Walls: like the native resolve (a quarter of the way back per tick), walking right touches the solid
        // column for at most a tick and less than a pixel, never passes it, and the velocity bounces (x -0.25).
        MoveState w{280.f,100.f,0.f,0.f};bool bounced=false;int inside=0;
        for(int i=0;i<400;i++){
            const float before=w.vx;
            native_step(s,w,walk,127,0);
            CHECK(w.x<321.f);inside+=move_solid(s,w.x,w.y);
            if(before>0.f&&w.vx<0.f)bounced=true;
        }
        CHECK(bounced&&inside<=2&&w.x>319.f&&!move_solid(s,w.x,w.y));
        // No collision mode passes through.
        MoveState g{280.f,100.f,0.f,0.f};
        for(int i=0;i<400;i++)native_step(s,g,MoveParams{walk.gain,walk.damp,OwnNoCollide},127,0);
        CHECK(g.x>340.f);
        // _resolve_pos_dir from inside the wall points out of it, toward the nearer side.
        float rx=0,ry=0;resolve_pos_dir(s,322.f,100.f,rx,ry);
        CHECK(rx<0.f&&ry==0.f&&!move_solid(s,322.f+2.f*rx,100.f));
        resolve_pos_dir(s,334.f,100.f,rx,ry);
        CHECK(rx>0.f&&ry==0.f&&!move_solid(s,334.f+2.f*rx,100.f));
        // Outside the room and outside the published window are solid.
        CHECK(move_solid(s,-0.1f,5.f)&&move_solid(s,5.f,32*16.f)&&!move_solid(s,5.f,5.f)&&move_solid(s,8192.f,5.f));

        // Rebase and replay: a host running the same code with the same inputs, acknowledging each input
        // 6 ticks later, produces zero corrections and no snaps, including along the wall.
        Actor self{};self.id=9;self.generation=2;self.kind=1;self.room=4;self.seat=1;
        {
            OwnPrediction entry{};
            MoveState spawn{326.f,100.f,0.f,0.f};
            entry.reconcile(s,self,spawn,walk,1,1000);
            CHECK(entry.params.entry.contains(326.f,100.f));
            entry.step(s,127,0,2,17000);
            CHECK(entry.state.x>326.f && entry.state.x<327.f && entry.state.y==100.f);
            entry.reconcile(s,self,spawn,walk,2,34000);
            CHECK(entry.params.entry.contains(326.f,100.f));
            // A second solid cell still runs ordinary collision even while the
            // starting cell is allowed. Re-entry from open floor is blocked too.
            Scene walls=s;walls.tiles[6].solid|=uint64_t(1)<<21;
            MoveState crossing{335.5f,100.f,2.f,0.f},expected=crossing;
            native_step(walls,crossing,entry.params,127,0);
            CHECK(crossing.vx<0 && crossing.y==100.f && crossing.x<337.5f);
            MoveState back{319.5f,100.f,2.f,0.f};expected=back;
            native_step(s,back,entry.params,127,0);native_step(s,expected,walk,127,0);
            CHECK(back.x==expected.x && back.y==expected.y && back.vx==expected.vx && back.vy==expected.vy);
            // Native entry spans two wall tiles. Only a new host anchor can
            // permit walking inside the second. A distant solid cell is unrelated.
            OwnPrediction joined=entry;
            joined.reconcile(walls,self,MoveState{338.f,100.f,0,0},walk,3,51000);
            CHECK(joined.params.entry.contains(338.f,100.f) && !joined.params.entry.contains(326.f,100.f));
            joined.step(walls,127,0,4,68000);
            CHECK(joined.state.x>338.f && joined.state.x<339.f && joined.state.y==100.f);
            walls.tiles[6].solid|=uint64_t(1)<<25;
            joined.reconcile(walls,self,MoveState{402.f,100.f,0,0},walk,5,85000);
            CHECK(!joined.params.entry.contains(402.f,100.f));
            entry.reconcile(s,self,MoveState{319.f,100.f,0,0},walk,3,51000);
            entry.reconcile(s,self,spawn,walk,4,68000);
            CHECK(!entry.params.entry.contains(326.f,100.f));
            Scene shifted=s;shifted.header.left=21;
            CHECK(!EntryTile::from_host(shifted,spawn).contains(326.f,100.f));
            CHECK(!EntryTile::from_host(s,MoveState{8192.f,100.f,0,0}).contains(8192.f,100.f));
            CHECK(!EntryTile::from_host(s,MoveState{311.f,100.f,0,0}).contains(311.f,100.f));
        }
        {
            // Six consecutive native frames at the controlled C2 interior contact.
            // Both doorway cells are flagged solid in the shared scene.
            Scene corner=s;
            corner.tiles[18].solid|=(uint64_t(1)<<9)|(uint64_t(1)<<10);
            MoveState contact{160.076f,295.784f,-.041f,-.007f};
            MoveParams local{1.f,.9f,0,EntryTile::from_host(corner,contact)};
            const float native_x[]={160.211f,160.150f,160.005f,160.088f,160.048f,160.191f};
            for(float expected_x:native_x){
                native_step(corner,contact,local,-127,0);
                CHECK(std::abs(contact.x-expected_x)<.003f);
            }
            CHECK(std::abs(contact.y-295.757f)<.004f);
            MoveState outside{143.9f,295.8f,.2f,0.f},control=outside;
            native_step(corner,outside,local,127,0);local.entry={};
            native_step(corner,control,local,127,0);
            CHECK(outside.x==control.x && outside.y==control.y);
        }
        OwnPrediction own{};
        CHECK(own.draw(self,1).x==self.x&&!own.active()); // nothing drawn until the first host state
        MoveState host{200.f,100.f,0.f,0.f};
        int8_t inputs[600];uint32_t seq0=0xfffffff0u; // counters wrap during the run
        for(int i=0;i<600;i++)inputs[i]=int8_t((i/45)%3==0?127:(i/45)%3==1?-127:64);
        uint64_t now=1000000;float worst=0.f;
        own.reconcile(s,self,host,walk,seq0,now);
        CHECK(own.active()&&own.snaps==0&&own.corrections==0);
        std::vector<MoveState> host_after;
        for(int i=0;i<600;i++){
            const uint32_t seq=seq0+1u+uint32_t(i);
            own.step(s,inputs[i],int8_t(i%90<30?40:0),seq);
            native_step(s,host,walk,inputs[i],int8_t(i%90<30?40:0));
            host_after.push_back(host);
            now+=16667;
            if(i>=6){
                const uint32_t ack=seq0+1u+uint32_t(i-6);
                const float err=own.reconcile(s,self,host_after[size_t(i-6)],walk,ack,now);
                worst=std::max(worst,err);
            }
        }
        CHECK(worst<0.01f&&own.snaps==0&&own.corrections==0&&own.count==6);
        // The drawn position is the prediction (no lead cap), truncated to quarter pixels like the host's.
        const auto shown=own.draw(self,now);
        CHECK(shown.x==int16_t(host.x*4.f)&&shown.y==int16_t(host.y*4.f));
        // A host that applied one packet for two ticks (a late packet): the prediction is behind by one
        // step, a small correction that blends in.
        {
            OwnPrediction late=own;MoveState extra=host_after[593];native_step(s,extra,walk,inputs[593],int8_t(593%90<30?40:0));
            const float e=late.reconcile(s,self,extra,walk,seq0+1u+593u,now);
            CHECK(e>0.f&&e<4.f&&late.snaps==0);
        }
        // A small host difference blends: no jump at the correction, gone after 100 ms.
        OwnPrediction small=own;
        const auto before=small.draw(shown,now);
        MoveState nudged=host_after[593];nudged.x+=2.f;
        const float e2=small.reconcile(s,self,nudged,walk,seq0+1u+593u,now);
        CHECK(e2>1.9f&&e2<2.1f&&small.snaps==0&&small.corrections==1);
        CHECK(std::abs(small.draw(shown,now).x-before.x)<=1);
        const int fin=int16_t(small.state.x*4.f),mid=small.draw(shown,now+50000).x;
        CHECK(fin!=before.x&&mid>=std::min<int>(before.x,fin)-1&&mid<=std::max<int>(before.x,fin)+1&&mid!=before.x&&mid!=fin);
        CHECK(small.draw(shown,now+100000).x==fin);
        // A large difference (> 32 px), a room change or a new identity snaps at once.
        OwnPrediction big=own;
        MoveState far=host_after[593];far.x+=40.f;
        CHECK(big.reconcile(s,self,far,walk,seq0+1u+593u,now)>32.f&&big.snaps==1&&big.corrections==0);
        CHECK(big.draw(shown,now).x==int16_t(big.state.x*4.f));
        MoveState shifted=host_after[593];shifted.x-=10.f;
        OwnPrediction moved=own;Actor other_room=self;other_room.room=5;
        Scene s5=s;s5.header.room=5;
        CHECK(moved.reconcile(s5,other_room,shifted,walk,seq0+1u+593u,now)==0.f);
        CHECK(moved.room==5&&moved.err_x==0.f&&moved.err_y==0.f&&moved.snaps==0);
        CHECK(moved.draw(self,now).x==self.x); // the old room's actor is drawn as sent
        OwnPrediction reborn=own;Actor next_life=self;next_life.generation++;
        CHECK(reborn.reconcile(s,next_life,shifted,walk,seq0+1u+593u,now)==0.f);
        CHECK(reborn.generation==next_life.generation&&reborn.err_x==0.f&&reborn.corrections==0);
        // NaN never blends: it snaps.
        OwnPrediction other_epoch=own;Scene s4=s;s4.header.epoch++;
        CHECK(other_epoch.reconcile(s4,self,shifted,walk,seq0+1u+593u,now)==0.f&&other_epoch.err_x==0.f&&other_epoch.epoch==s4.header.epoch);
        OwnPrediction other_id=own;Actor next_id=self;next_id.id++;
        CHECK(other_id.reconcile(s,next_id,shifted,walk,seq0+1u+593u,now)==0.f&&other_id.err_x==0.f);
        OwnPrediction odd=own;MoveState nan_state=host_after[593];nan_state.x=std::nanf("");
        odd.reconcile(s,self,nan_state,walk,seq0+1u+593u,now);CHECK(odd.err_x==0.f&&odd.snaps==1);
        // Unsupported native movement modes are drawn at the host position.
        OwnPrediction off=own;
        off.reconcile(s,self,host_after[593],MoveParams{walk.gain,walk.damp,OwnUnsupported},seq0+1u+593u,now);
        Actor raw=shown;raw.x=1234;CHECK(off.draw(raw,now).x==1234&&!off.active());
        // Acknowledged inputs leave the ring even across the counter wrap; the ring is bounded.
        CHECK(own.count==6&&int32_t(own.ring[own.head].seq-(seq0+1u+594u))==0);
        OwnPrediction full{};
        for(uint32_t i=0;i<1000;i++)full.step(s,0,0,i+1);
        CHECK(full.count==OwnPrediction::Ring);
        full.reconcile(s,self,host,walk,995,now);CHECK(full.count==5);
        // Tick slip (jitter): the host runs one tick per frame with the newest input packet that has arrived, so a
        // late packet is used for two ticks and the next is skipped. With the host's tick count the replay follows
        // those slips; without it each slip is a correction of up to a tick of movement.
        {
            const int N=900,Lag=3;
            auto in_x=[](int i){return int8_t((i/45)%3==0?127:(i/45)%3==1?-127:64);};
            auto in_y=[](int i){return int8_t(i%90<30?40:0);};
            static int arrive[N];uint32_t rng=12345;
            for(int i=0;i<N;i++){rng=rng*1664525u+1013904223u;arrive[i]=i+2+int((rng>>24)%3u);}
            std::vector<MoveState> hs(N);std::vector<uint32_t> hack(N),hticks(N);
            MoveState h{200.f,100.f,0.f,0.f};int newest=-1;
            for(int t=0;t<N;t++){
                for(int i=std::max(0,newest+1);i<=t;i++)if(arrive[i]<=t)newest=i;
                native_step(s,h,walk,newest>=0?in_x(newest):int8_t(0),newest>=0?in_y(newest):int8_t(0));
                hs[size_t(t)]=h;hack[size_t(t)]=newest>=0?seq0+1u+uint32_t(newest):seq0;hticks[size_t(t)]=0xfffffc00u+uint32_t(t);
            }
            float worst[2]{};unsigned moved[2]{},slips=0,snapped=0;
            for(int pass=0;pass<2;pass++){
                OwnPrediction g{};uint64_t at=now;
                for(int t=0;t<N;t++){
                    g.step(s,in_x(t),in_y(t),seq0+1u+uint32_t(t));at+=16667;
                    if(t<Lag)continue;
                    const size_t r=size_t(t-Lag);
                    const float e=g.reconcile(s,self,hs[r],walk,hack[r],at,pass?int64_t(hticks[r]):-1);
                    if(t>=120){worst[pass]=std::max(worst[pass],e);if(e>OwnPrediction::CountPx)++moved[pass];}
                }
                if(pass){slips=g.slips;snapped=g.snaps;}
            }
            CHECK(slips>0&&snapped==0&&moved[1]*5<moved[0]&&worst[1]<=worst[0]&&worst[1]<1.f);
        }
        {
            // One packet used for two host ticks (host one tick ahead), then one skipped (one behind): with the
            // tick count both replays land exactly on the prediction.
            std::vector<MoveState> host_at;MoveState k{200.f,100.f,0.f,0.f};host_at.push_back(k);
            for(int i=0;i<40;i++){native_step(s,k,walk,64,0);host_at.push_back(k);}
            OwnPrediction g{};uint64_t at=now;
            g.reconcile(s,self,host_at[0],walk,0,at);
            for(uint32_t i=1;i<=20;i++)g.step(s,64,0,i);
            CHECK(g.reconcile(s,self,host_at[10],walk,10,at+=16667,10)<0.01f&&g.last_slip==0&&g.tick_base==0);
            CHECK(g.reconcile(s,self,host_at[11],walk,10,at+=16667,11)<0.01f&&g.last_slip==1);
            CHECK(g.reconcile(s,self,host_at[12],walk,13,at+=16667,12)<0.01f&&g.last_slip==-1);
            CHECK(g.reconcile(s,self,host_at[14],walk,14,at+=16667,14)<0.01f&&g.last_slip==0&&g.corrections==0);
            // Without the tick count the same host states are one-tick corrections.
            OwnPrediction u{};u.reconcile(s,self,host_at[0],walk,0,now);
            for(uint32_t i=1;i<=20;i++)u.step(s,64,0,i);
            u.reconcile(s,self,host_at[10],walk,10,now+16667);
            CHECK(u.reconcile(s,self,host_at[11],walk,10,now+33334)>0.05f);
        }
        {
            // Baseline: a jump of more than 2 ticks, or a slip that lasts 500 ms, is a new baseline; a new identity
            // restarts it; an unknown tick count forgets it.
            OwnPrediction g{};uint64_t at=now;MoveState hh{200.f,100.f,0.f,0.f};
            g.reconcile(s,self,hh,walk,0,at);
            for(uint32_t i=1;i<=10;i++)g.step(s,0,0,i);
            g.reconcile(s,self,hh,walk,4,at+=16667,1004);CHECK(g.tick_base==1000&&g.last_slip==0);
            g.reconcile(s,self,hh,walk,5,at+=16667,1006);CHECK(g.last_slip==1);
            g.reconcile(s,self,hh,walk,6,at+=16667,1011);CHECK(g.last_slip==0&&g.tick_base==1005);
            g.reconcile(s,self,hh,walk,6,at+=16667,1012);CHECK(g.last_slip==1);
            g.reconcile(s,self,hh,walk,6,at+600000,1012);CHECK(g.last_slip==0&&g.tick_base==1006);
            Actor other=self;other.generation++;
            g.reconcile(s,other,hh,walk,7,at+=700000,1014);CHECK(g.last_slip==0&&g.tick_base==1007);
            g.reconcile(s,other,hh,walk,8,at+=16667);CHECK(!g.have_base&&g.last_slip==0);
        }
    }
    {
        using namespace drmission;
        Scene s{};s.header.epoch=3;s.header.room=1;
        Actor self{};self.id=7;self.generation=1;self.room=1;
        OwnPrediction g{};MoveParams walk{1.f,.9f,OwnPresent};MoveState h{100.f,100.f,0,0};
        g.reconcile(s,self,h,walk,0,1000);
        g.step(s,127,0,1,368000);
        CHECK(g.state.x==100.f&&g.ring[g.head].x==127);
        g.reconcile(s,self,h,walk,1,370000);
        g.step(s,127,0,2,371000);
        CHECK(g.state.vx>0);
        Scene next=s;next.header.room=2;self.room=2;
        g.reconcile(next,self,h,walk,1,380000);
        CHECK(!g.count&&g.state.x==h.x&&g.state.vx==h.vx);
        g.step(next,127,0,3,381000);
        CHECK(g.count==1&&g.state.vx>0);
        for(uint32_t i=4;i<=165;i++)g.step(next,127,0,i,381000ull+(i-3)*16667ull);
        const auto replays=g.replays;
        CHECK(g.reconcile(next,self,h,walk,4,3100000)<0 && g.replays==replays);
        CHECK(g.reconcile(next,self,h,walk,100,3120000)<0 && g.replays==replays);
        OwnPrediction timeout=g;
        CHECK(timeout.reconcile(next,self,h,walk,100,3450000)>=0 && !timeout.count);
        CHECK(g.reconcile(next,self,h,walk,165,3200000)>=0 && g.replays==replays+1 && !g.wait_started_us);
    }
    // PlayerMotion own-movement block: range checked, present only for the recipient's own seat at its position.
    {
        using namespace drmission;
        PlayerMotion m{1,2,0,2,{},{}};
        CHECK(valid_motion_wire(m)&&own_motion_matches(m,1)&&own_motion_matches(m,0));
        auto bad=m;bad.own.vx=1.f;CHECK(!valid_motion_wire(bad));        // absent block must be all zero
        bad=m;bad.own.flags=OwnFrozen;CHECK(!valid_motion_wire(bad));
        PlayerMotion ok=m;ok.own={100.5f,40.25f,1.5f,-2.f,1.3f,0.82f,uint8_t(OwnPresent|OwnFrozen)};
        ok.positions[1]={int16_t(100.5f*4.f),int16_t(40.25f*4.f),0};
        CHECK(valid_motion_wire(ok)&&own_motion_matches(ok,1));
        CHECK(!own_motion_matches(ok,0)&&!own_motion_matches(ok,2)&&!own_motion_matches(ok,4)&&!own_motion_matches(ok,~0u));
        bad=ok;bad.positions[0]=ok.positions[1];CHECK(!own_motion_matches(bad,0)); // unmasked seat, same position
        bad=ok;bad.positions[1].x++;CHECK(!own_motion_matches(bad,1));
        bad=ok;bad.positions[1].y--;CHECK(!own_motion_matches(bad,1));
        bad=ok;bad.own.flags=uint8_t(OwnPresent|128);CHECK(!valid_motion_wire(bad));
        bad=ok;bad.own.flags=uint8_t(OwnPresent|OwnDoorReady);CHECK(valid_motion_wire(bad));
        for(auto reason:{OwnFrozen,OwnNoCollide,OwnInputBlocked,OwnUnsupported}){
            bad.own.flags=uint8_t(OwnPresent|OwnDoorReady|reason);CHECK(!valid_motion_wire(bad));
        }
        bad=ok;bad.own.flags=OwnFlagsMask&~OwnDoorReady;CHECK(valid_motion_wire(bad));
        const float nan=std::nanf(""),inf=INFINITY;
        for(float v:{nan,inf,-inf,-0.01f,8192.f}){bad=ok;bad.own.x=v;CHECK(!valid_motion_wire(bad));bad=ok;bad.own.y=v;CHECK(!valid_motion_wire(bad));}
        for(float v:{nan,inf,-inf,64.01f,-64.01f}){bad=ok;bad.own.vx=v;CHECK(!valid_motion_wire(bad));bad=ok;bad.own.vy=v;CHECK(!valid_motion_wire(bad));}
        for(float v:{nan,inf,0.09f,4.01f,0.f}){bad=ok;bad.own.gain=v;CHECK(!valid_motion_wire(bad));}
        for(float v:{nan,inf,-0.01f,1.01f}){bad=ok;bad.own.damp=v;CHECK(!valid_motion_wire(bad));}
        bad=ok;bad.own.x=8191.99f;bad.own.vx=64.f;bad.own.vy=-64.f;bad.own.gain=4.f;bad.own.damp=1.f;CHECK(valid_motion_wire(bad));
        bad.own.gain=0.1f;bad.own.damp=0.f;bad.own.x=0.f;CHECK(valid_motion_wire(bad));
        CHECK(UnreliableHeaderBytes+sizeof(PlayerMotion)==123&&sizeof(OwnMotion)==29);
    }
    {
        using namespace drmission;
        Receiver r{};
        r.shown.header.epoch=2;r.shown.header.number=17;r.shown.header.room=4;r.shown.header.count=2;
        auto &player=r.shown.actors[0];player.kind=1;player.room=4;player.seat=1;
        auto &other=r.shown.actors[1];other.kind=1;other.room=3;other.seat=0;
        PlayerMotion m{2,17,4,2,{},{}};
        CHECK(valid_motion(m,r));
        // Unreliable PlayerMotion stays applicable while a newer scene is pending or m.frame > shown.header.number (same epoch/room).
        r.pending=true;CHECK(valid_motion(m,r));r.pending=false;
        m.frame=18;CHECK(valid_motion(m,r));m.frame=17;
        m.anim[1]=uint8_t(1|(2<<1));CHECK(valid_motion(m,r));
        m.anim[1]=uint8_t(0|(3<<1));CHECK(!valid_motion(m,r)); // invalid step 3
        m.anim[1]=8;CHECK(!valid_motion(m,r)); // invalid upper bit
        m.anim[1]=1;m.anim[0]=1;CHECK(!valid_motion(m,r)); // unmasked seat must have anim 0
        m.anim[0]=0;m.anim[1]=0;
        for(unsigned mask=0;mask<=255;mask++){m.mask=uint8_t(mask);CHECK(valid_motion(m,r)==(mask==2));}
        m.mask=2;m.epoch--;CHECK(!valid_motion(m,r));m.epoch++;
        m.frame--;CHECK(!valid_motion(m,r));m.frame++;
        m.room--;CHECK(!valid_motion(m,r));m.room++;
        player.kind=2;CHECK(!valid_motion(m,r));
        r.shown.header.count=4;
        for(int i=0;i<4;i++){
            auto &a=r.shown.actors[i];a.kind=1;a.room=m.room;a.seat=uint8_t(i);
        }
        for(unsigned mask=1;mask<16;mask++){m.mask=uint8_t(mask);CHECK(valid_motion(m,r));}
        m.mask=2;
        m.weapon[1]=1025;CHECK(valid_motion(m,r));
        m.weapon[1]=1026;CHECK(!valid_motion(m,r));m.weapon[1]=0;
        m.weapon[0]=5;CHECK(!valid_motion(m,r));m.weapon[0]=0; // unmasked weapon rejected
        m.attack_ack[1]=7;m.attack_state[1]=15;CHECK(valid_motion(m,r));
        m.attack_state[1]=16;CHECK(!valid_motion(m,r)); // upper bit rejected
        m.attack_ack[1]=0;m.attack_state[1]=4;CHECK(!valid_motion(m,r)); // accepted bit requires non-zero ack
        m.attack_state[1]=1;CHECK(valid_motion(m,r));
        m.attack_state[0]=1;CHECK(!valid_motion(m,r));m.attack_state[0]=0;
        m.attack_ack[0]=1;CHECK(!valid_motion(m,r));m.attack_ack[0]=0;
        CHECK(UnreliableHeaderBytes+sizeof(m)==123&&UnreliableHeaderBytes+sizeof(m)<1100);
    }
    // Step 4: Unreliable PlayerMotion 64-bit counter, replay/out-of-order rejection, domain-separated nonce, and malformed flood kick.
    {
        uint8_t ubuf[MaxPacketBytes]{},h2g[16]{},g2h[16]{};
        uint8_t fp[32]{1,2,3,4},seed[16]{9,8,7,6,5,4,3,2,1,10,11,12,13,14,15,16};
        Session::derive_unreliable_nonce(seed,true,h2g);
        Session::derive_unreliable_nonce(seed,false,g2h);
        CHECK(memcmp(h2g,seed,16)!=0&&memcmp(g2h,seed,16)!=0&&memcmp(h2g,g2h,16)!=0);
        Session guest{},host{};
        guest.begin(false,fp,seed);guest.phase=Phase::Ready;memcpy(guest.nonce,seed,16);
        host.begin(true,fp,seed);host.phase=Phase::Ready;memcpy(host.nonce,seed,16);
        drmission::PlayerMotion pm{1,10,2,2,{},{}};
        Packet up{};
        // A body of the wrong size cannot be encoded unreliable; reliable nonce must NEVER be accepted as unreliable.
        CHECK(encode_unreliable(ubuf,Type::MissionInput,1,h2g,&pm,sizeof(pm))==0);
        size_t bad_nonce_n=encode_unreliable(ubuf,Type::PlayerMotion,1,seed,&pm,sizeof(pm));
        CHECK(bad_nonce_n==123&&decode(ubuf,bad_nonce_n,up)&&up.unreliable);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Reverse direction nonce also rejected.
        size_t rev_n=encode_unreliable(ubuf,Type::PlayerMotion,1,g2h,&pm,sizeof(pm));
        CHECK(rev_n==123&&decode(ubuf,rev_n,up)&&guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Valid 64-bit monotonic counter accepted; host must reject unreliable from guest.
        size_t n1=encode_unreliable(ubuf,Type::PlayerMotion,100,h2g,&pm,sizeof(pm));
        CHECK(n1==123&&decode(ubuf,n1,up)&&up.useq==100);
        CHECK(host.accept_unreliable(up)==UnreliableStatus::Invalid);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==100);
        // Replay (same counter 100) and out-of-order older (99) are Stale (not Accepted!).
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Stale);
        size_t n0=encode_unreliable(ubuf,Type::PlayerMotion,99,h2g,&pm,sizeof(pm));
        CHECK(n0==123&&decode(ubuf,n0,up)&&guest.accept_unreliable(up)==UnreliableStatus::Stale);
        // Large 64-bit counter (> 32-bit) works cleanly.
        uint64_t big=(uint64_t(5)<<32)|77ull;
        size_t n2=encode_unreliable(ubuf,Type::PlayerMotion,big,h2g,&pm,sizeof(pm));
        CHECK(n2==123&&decode(ubuf,n2,up)&&up.useq==big);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==big);
        // Reliable PlayerMotion is rejected on reliable stream (strict separation).
        size_t rel_pm=encode(ubuf,Type::PlayerMotion,1,seed,&pm,sizeof(pm));
        CHECK(rel_pm==119&&decode(ubuf,rel_pm,up)&&!up.unreliable&&!guest.accept(up));
        // Protocol 24: guest->host MissionInput uses the guest->host nonce and its own counter; only a host takes it.
        {
            drmission::InputState in{};in.epoch=1;
            Session g2{},h2{};g2.begin(false,fp,seed);g2.phase=Phase::Ready;memcpy(g2.nonce,seed,16);
            h2.begin(true,fp,seed);h2.phase=Phase::Ready;memcpy(h2.nonce,seed,16);
            size_t ni=encode_unreliable(ubuf,Type::MissionInput,7,g2h,&in,sizeof(in));
            CHECK(ni==69&&decode(ubuf,ni,up)&&up.unreliable&&up.type==Type::MissionInput&&up.useq==7);
            CHECK(g2.accept_unreliable(up)==UnreliableStatus::Invalid); // a guest never takes input
            CHECK(h2.accept_unreliable(up)==UnreliableStatus::Accepted&&h2.urx==7&&h2.utx==0);
            CHECK(h2.accept_unreliable(up)==UnreliableStatus::Stale); // replay
            ni=encode_unreliable(ubuf,Type::MissionInput,6,g2h,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&h2.accept_unreliable(up)==UnreliableStatus::Stale); // older counter
            ni=encode_unreliable(ubuf,Type::MissionInput,8,h2g,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&h2.accept_unreliable(up)==UnreliableStatus::Invalid); // host->guest nonce
            ni=encode_unreliable(ubuf,Type::MissionInput,9,seed,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&h2.accept_unreliable(up)==UnreliableStatus::Invalid); // reliable-stream nonce
            ni=encode_unreliable(ubuf,Type::MissionInput,10,g2h,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&h2.accept_unreliable(up)==UnreliableStatus::Accepted&&h2.urx==10);
            // Right nonce, wrong direction: a host refuses PlayerMotion and a guest refuses MissionInput.
            ni=encode_unreliable(ubuf,Type::PlayerMotion,30,g2h,&pm,sizeof(pm));
            CHECK(decode(ubuf,ni,up)&&h2.accept_unreliable(up)==UnreliableStatus::Invalid);
            ni=encode_unreliable(ubuf,Type::MissionInput,31,h2g,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&g2.accept_unreliable(up)==UnreliableStatus::Invalid);
            Session h3=h2;h3.phase=Phase::AwaitHello;ni=encode_unreliable(ubuf,Type::MissionInput,20,g2h,&in,sizeof(in));
            CHECK(decode(ubuf,ni,up)&&h3.accept_unreliable(up)==UnreliableStatus::Invalid); // not before Ready
            // Reliable MissionInput is refused since Protocol 24.
            size_t rel_in=encode(ubuf,Type::MissionInput,1,seed,&in,sizeof(in));
            Session h4{};h4.begin(true,fp,seed);h4.phase=Phase::Ready;memcpy(h4.nonce,seed,16);
            CHECK(rel_in==HeaderBytes+sizeof(in)&&decode(ubuf,rel_in,up)&&!up.unreliable&&!h4.accept(up));
            // Only PlayerMotion and MissionInput travel unreliable: a hand-made unreliable MissionFrame is refused.
            drmission::Frame fr{};uint8_t raw[MaxPacketBytes]{};
            wr32(raw,Magic);raw[4]=uint8_t(Version);raw[5]=1;raw[6]=uint8_t(Type::MissionFrame);
            wr32(raw+8,uint32_t(sizeof(fr)));wr64(raw+12,1);memcpy(raw+20,g2h,16);memcpy(raw+UnreliableHeaderBytes,&fr,sizeof(fr));
            CHECK(!decode(raw,UnreliableHeaderBytes+sizeof(fr),up));
            CHECK(encode_unreliable(ubuf,Type::MissionFrame,1,h2g,&fr,sizeof(fr))==0);
        }
        // Sustained malformed unreliable flood triggers 1005 kick via Rate::check_malformed_unreliable.
        Rate mr{};bool mkicked=false;
        for(int i=0;i<40;i++){if(mr.check_malformed_unreliable(1000+i*10)==RateResult::Kick){mkicked=true;break;}}
        CHECK(mkicked);
    }
    // Remote-actor display interpolation: 8-pose adaptive playout buffer [40, 150] ms,
    // smooth bridging through late scenes, zero extrapolation, instant despawn/reuse/discontinuity reset.
    {
        using namespace drmission;
        RemoteInterpolation interp{};
        Scene s{};s.header.epoch=1;s.header.number=10;s.header.room=2;s.header.seat=1;s.header.count=2;
        s.actors[0]={1,1,100,100,0,2,1,1,0,0,0,0,0}; // player
        s.actors[1]={9,5,200,300,0,2,2,0,1,12,1,1,2}; // zombie
        CHECK(interp.draw(s.actors[1],s,true,1000).x==200);
        CHECK(interp.current_delay_ms()==75); // 1.5x 50ms + 0 jitter
        // Scene 11 at +50 ms (1050): zombie moved +20 qpx in x, +8 qpx in z.
        s.header.number=11;s.actors[1].x=220;s.actors[1].z=8;s.actors[1].facing=0;s.actors[1].step=0;
        auto mid0=interp.draw(s.actors[1],s,true,1050); // render_at=975 <= 1000 -> 200
        auto mid1=interp.draw(s.actors[1],s,true,1090); // render_at=1015 -> 206
        // Scene 12 at +50 ms (1100): zombie moved to 240, z=16.
        s.header.number=12;s.actors[1].x=240;s.actors[1].z=16;
        interp.commit(s,1100);
        auto mid2=interp.draw(s.actors[1],s,true,1110); // render_at=1035 -> 214
        // Even if scene 13 is 25 ms late (doesn't arrive by 1165), the 3-pose buffer smoothly bridges!
        auto bridge1=interp.draw(s.actors[1],s,true,1140); // render_at=1065 -> 226
        auto bridge2=interp.draw(s.actors[1],s,true,1165); // render_at=1090 -> 236
        auto end=interp.draw(s.actors[1],s,true,1175);     // render_at=1100 -> 240
        auto held=interp.draw(s.actors[1],s,true,1220);    // never extrapolates past 240
        CHECK(mid0.x==200&&mid1.x>200&&mid1.x<mid2.x&&mid2.x<220);
        CHECK(bridge1.x>220&&bridge1.x<bridge2.x&&bridge2.x<240&&end.x==240&&held.x==240);
        CHECK(mid1.z>0&&mid1.z<8&&bridge1.z>8&&bridge1.z<16&&end.z==16&&mid1.facing==0&&mid1.step==0&&mid1.pose==2);
        // Adaptive delay increases cleanly under 10 Hz / jittery arrivals and clamps to [40, 150] ms.
        uint64_t t=1220;
        for(int k=0;k<8;k++){
            t+=(k%2==0)?140:80;
            s.header.number++;s.actors[1].x=int16_t(240+(k+1)*10);
            interp.commit(s,t);
        }
        CHECK(interp.current_delay_ms()>=110&&interp.current_delay_ms()<=150);
        // Very slow 200 ms intervals never push delay above 150 ms.
        for(int k=0;k<10;k++){t+=200;s.header.number++;s.actors[1].x+=4;interp.commit(s,t);}
        CHECK(interp.current_delay_ms()==150);
        // Player actor is never modified by RemoteInterpolation.
        CHECK(interp.draw(s.actors[0],s,true,t+16).x==100);
        // Reused ID with incremented generation starts cleanly with zero blend error.
        s.header.number++;s.actors[1].generation=6;s.actors[1].x=224;
        CHECK(interp.draw(s.actors[1],s,true,t+50).x==224);
        // Despawn clears entry immediately so later reuse at same ID starts clean.
        s.header.number++;s.header.count=1;interp.commit(s,t+100);
        CHECK(!interp.entries[9].generation);
        // Teleport > 128 qpx does not blend across the room.
        s.header.number++;s.header.count=2;s.actors[1].generation=7;s.actors[1].x=220;
        interp.draw(s.actors[1],s,true,t+150);
        s.header.number++;s.actors[1].x=400;
        CHECK(interp.draw(s.actors[1],s,true,t+200).x==400);
        // Room change resets history cleanly.
        s.header.number++;s.header.room=3;s.actors[0].room=3;s.actors[1].room=3;s.actors[1].x=410;
        CHECK(interp.draw(s.actors[1],s,true,t+250).x==410);
        // A long gap (> 350 ms) keeps the actor (the stream may have kept it current), restarts the scene
        // rate estimate, and reaches the new pose within one playout delay without overshooting.
        s.header.number++;s.actors[1].x=420;
        {
            const auto gap=interp.draw(s.actors[1],s,true,t+650);
            CHECK(gap.x>=410&&gap.x<=420&&interp.current_delay_ms()==75);
            CHECK(interp.draw(s.actors[1],s,true,t+650+75).x==420);
        }
        // Disabled immediately returns raw.
        s.header.number++;s.actors[1].x=430;
        CHECK(interp.draw(s.actors[1],s,false,t+700).x==430);
    }
    {
        using namespace drmission;
        uint64_t sent[112]={};
        for(uint64_t tick=1;tick<=10;tick++){
            MotionCandidate p[112];
            for(unsigned i=0;i<112;i++)p[i]={int64_t(i),sent[i],uint16_t(i)};
            select_motion_candidates(p,112);
            for(unsigned i=0;i<ActorMotionMax;i++)sent[p[i].i]=tick;
            for(unsigned i=0;i<42;i++)CHECK(sent[i]==tick);
            if(tick>=5)for(auto t:sent)CHECK(t && tick-t<5);
        }
    }
    // Protocol 24 Step 4: unreliable nearby-actor positions (ActorMotion), variable size, own newest counter.
    {
        using namespace drmission;
        ActorMotion am{};am.epoch=3;am.frame=40;am.room=2;am.count=3;
        am.poses[0]={9,5,200,300,0,uint8_t(1|(1<<1)|(2<<3))};
        am.poses[1]={12,1,10,20,4,0};
        am.poses[2]={Capacity,7,-4,8,0,uint8_t(2<<1)};
        const size_t body3=ActorMotionHeader+3*sizeof(ActorPose);
        CHECK(body3==43&&valid_actor_motion(am,body3));
        CHECK(!valid_actor_motion(am,body3+1)&&!valid_actor_motion(am,body3-sizeof(ActorPose))&&!valid_actor_motion(am,sizeof(am)));
        {auto b=am;b.epoch=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.frame=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.room=200;CHECK(!valid_actor_motion(b,body3));b.room=199;CHECK(valid_actor_motion(b,body3));}
        {auto b=am;b.count=0;CHECK(!valid_actor_motion(b,ActorMotionHeader));}
        {auto b=am;b.poses[0].id=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.poses[2].id=Capacity+1;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.poses[1].id=9;CHECK(!valid_actor_motion(b,body3));}  // repeated id
        {auto b=am;b.poses[1].id=8;CHECK(!valid_actor_motion(b,body3));}  // descending id
        {auto b=am;b.poses[1].anim=32;CHECK(!valid_actor_motion(b,body3));} // unknown anim bit
        {auto b=am;b.poses[1].anim=uint8_t(3<<1);CHECK(!valid_actor_motion(b,body3));} // step 3
        {auto b=am;b.poses[1].anim=31&~uint8_t(2<<1);CHECK(valid_actor_motion(b,body3));}
        {
            ActorMotion full{};full.epoch=1;full.frame=1;full.room=0;full.count=ActorMotionMax;
            for(int i=0;i<ActorMotionMax;i++)full.poses[i]={uint16_t(1+i),1,int16_t(i),0,0,0};
            CHECK(valid_actor_motion(full,sizeof(full)));
            full.count=ActorMotionMax+1;CHECK(!valid_actor_motion(full,sizeof(full)));
            // An over-long count is refused by itself, even when the byte count matches it (the pose array
            // must never be read past ActorMotionMax).
            alignas(ActorMotion) uint8_t big[sizeof(ActorMotion)+64]{};
            auto &over=*reinterpret_cast<ActorMotion*>(big);
            over.epoch=1;over.frame=1;over.count=ActorMotionMax+1;
            auto *poses=reinterpret_cast<ActorPose*>(big+ActorMotionHeader);
            for(int i=0;i<=ActorMotionMax;i++)poses[i]={uint16_t(1+i),1,int16_t(i),0,0,0};
            CHECK(!valid_actor_motion(over,ActorMotionHeader+size_t(ActorMotionMax+1)*sizeof(ActorPose)));
            CHECK(UnreliableHeaderBytes+sizeof(full)==662&&UnreliableHeaderBytes+sizeof(full)<1100);
        }
        CHECK(actor_anim(Actor{1,1,0,0,0,2,2,1,1,0,0,7,3})==uint8_t(1|(2<<1)|(3<<3)));
        // Framing: only whole poses, at most ActorMotionMax; the declared length must match the datagram.
        uint8_t ubuf[MaxPacketBytes]{},h2g[16]{},g2h[16]{};
        uint8_t fp[32]{1,2,3,4},seed[16]{9,8,7,6,5,4,3,2,1,10,11,12,13,14,15,16};
        Session::derive_unreliable_nonce(seed,true,h2g);Session::derive_unreliable_nonce(seed,false,g2h);
        Packet up{};
        CHECK(body_size_ok(Type::ActorMotion,body3)&&!body_size_ok(Type::ActorMotion,ActorMotionHeader)&&
              !body_size_ok(Type::ActorMotion,body3+5)&&!body_size_ok(Type::ActorMotion,sizeof(ActorMotion)+sizeof(ActorPose)));
        CHECK(body_size_ok(Type::PlayerMotion,sizeof(PlayerMotion))&&!body_size_ok(Type::PlayerMotion,sizeof(PlayerMotion)-1));
        CHECK(encode_unreliable(ubuf,Type::ActorMotion,1,h2g,&am,body3+1)==0);
        CHECK(encode_unreliable(ubuf,Type::ActorMotion,1,h2g,&am,ActorMotionHeader)==0);
        size_t na=encode_unreliable(ubuf,Type::ActorMotion,5,h2g,&am,body3);
        CHECK(na==UnreliableHeaderBytes+body3&&decode(ubuf,na,up)&&up.unreliable&&up.type==Type::ActorMotion&&up.size==body3&&up.useq==5);
        CHECK(!decode(ubuf,na-1,up)&&!decode(ubuf,na+1,up)); // declared length and datagram disagree
        {uint8_t raw[MaxPacketBytes]{};memcpy(raw,ubuf,na);wr32(raw+8,uint32_t(body3-1));CHECK(!decode(raw,na-1,up));}
        {uint8_t raw[MaxPacketBytes]{};memcpy(raw,ubuf,na);raw[5]=0;CHECK(!decode(raw,na,up));} // not a reliable body size
        // Per-type newest counters: ActorMotion and PlayerMotion share the sender's counter but never discard each other.
        Session guest{},host{};
        guest.begin(false,fp,seed);guest.phase=Phase::Ready;memcpy(guest.nonce,seed,16);
        host.begin(true,fp,seed);host.phase=Phase::Ready;memcpy(host.nonce,seed,16);
        CHECK(decode(ubuf,na,up)&&host.accept_unreliable(up)==UnreliableStatus::Invalid); // a host never takes it
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx_actors==5&&guest.urx==0);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Stale); // replay
        PlayerMotion pm{1,10,2,2,{},{}};
        size_t np=encode_unreliable(ubuf,Type::PlayerMotion,4,h2g,&pm,sizeof(pm)); // older counter, other type
        CHECK(decode(ubuf,np,up)&&guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==4&&guest.urx_actors==5);
        na=encode_unreliable(ubuf,Type::ActorMotion,3,h2g,&am,body3);
        CHECK(decode(ubuf,na,up)&&guest.accept_unreliable(up)==UnreliableStatus::Stale);
        na=encode_unreliable(ubuf,Type::ActorMotion,6,g2h,&am,body3);
        CHECK(decode(ubuf,na,up)&&guest.accept_unreliable(up)==UnreliableStatus::Invalid); // guest->host nonce
        // A guest can sign ActorMotion with its own (guest->host) nonce; the host still refuses the type.
        CHECK(host.accept_unreliable(up)==UnreliableStatus::Invalid&&host.urx==0&&host.urx_actors==0);
        na=encode_unreliable(ubuf,Type::ActorMotion,6,seed,&am,body3);
        CHECK(decode(ubuf,na,up)&&guest.accept_unreliable(up)==UnreliableStatus::Invalid); // reliable-stream nonce
        na=encode_unreliable(ubuf,Type::ActorMotion,7,h2g,&am,body3);
        CHECK(decode(ubuf,na,up)&&guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx_actors==7);
        {Session g3=guest;g3.phase=Phase::AwaitReady;CHECK(g3.accept_unreliable(up)==UnreliableStatus::Invalid);}
        {Session g4{};g4.begin(false,fp,seed);CHECK(g4.urx_actors==0);}
        // Never on the reliable stream.
        ActorMotion fullbody=am;
        size_t rel_am=encode(ubuf,Type::ActorMotion,1,seed,&fullbody,sizeof(fullbody));
        CHECK(rel_am==HeaderBytes+sizeof(ActorMotion)&&decode(ubuf,rel_am,up)&&!up.unreliable&&!guest.accept(up));
        CHECK(encode(ubuf,Type::ActorMotion,1,seed,&am,body3)==0);
    }
    // Protocol 24 Step 4: stream poses in the remote-actor interpolation.
    {
        using namespace drmission;
        RemoteInterpolation interp{};
        Scene s{};s.header.epoch=1;s.header.number=10;s.header.room=2;s.header.seat=1;s.header.count=3;
        s.actors[0]={1,1,100,100,0,2,1,1,0,0,0,0,0};   // player
        s.actors[1]={9,5,200,300,0,2,2,0,1,12,1,1,2};  // zombie, generation 5
        s.actors[2]={11,2,400,400,0,2,4,0,0,0,0,0,0};  // resident, generation 2
        interp.commit(s,1000);
        // Unknown id, stale generation, other room, other epoch, older frame, before any scene: ignored.
        ActorPose z{9,5,204,300,0,uint8_t(1|(1<<1)|(3<<3))};
        CHECK(!interp.push_motion(1,2,10,ActorPose{10,1,0,0,0,0},1010));
        CHECK(!interp.push_motion(1,2,10,ActorPose{10,0,0,0,0,0},1010)); // an empty slot has generation 0 too
        CHECK(!interp.push_motion(1,2,10,ActorPose{9,4,204,300,0,0},1010));
        CHECK(!interp.push_motion(1,3,10,z,1010)&&!interp.push_motion(2,2,10,z,1010)&&!interp.push_motion(1,2,9,z,1010));
        CHECK(!interp.push_motion(1,2,10,ActorPose{1,1,0,0,0,0},1010)); // a player is never streamed here
        CHECK(interp.motion_ignored==7&&interp.motion_applied==0);
        {RemoteInterpolation fresh{};CHECK(!fresh.push_motion(1,2,10,z,1010));}
        {
            // In room 0 an empty slot matches room and generation 0: only the known-id test refuses it.
            RemoteInterpolation r0{};Scene s0=s;s0.header.room=0;for(int i=0;i<3;i++)s0.actors[i].room=0;
            r0.commit(s0,1000);
            CHECK(!r0.push_motion(1,0,10,ActorPose{10,0,0,0,0,0},1010)&&r0.entries[10].count==0&&r0.motion_applied==0);
        }
        // 30 Hz stream: delay = 1.5 x 33 ms, poses drawn in order, animation applied from the stream.
        uint64_t t=1000;
        for(int k=1;k<=6;k++){
            t+=33;interp.note_motion_packet(t);
            z.x=int16_t(200+8*k);CHECK(interp.push_motion(1,2,10,z,t));
        }
        CHECK(interp.motion_applied==6&&interp.current_delay_ms(t)==41);
        const Actor drawn=interp.draw(s.actors[1],s,true,t);
        CHECK(drawn.x>200+8*4&&drawn.x<200+8*5&&drawn.facing==1&&drawn.step==1&&drawn.pose==3);
        CHECK(interp.draw(s.actors[1],s,true,t+50).x==248); // never extrapolates past the newest pose
        // The resident's animation keeps its pose field (only zombies take the pose bits).
        t+=33;interp.note_motion_packet(t);
        CHECK(interp.push_motion(1,2,10,ActorPose{11,2,404,400,0,uint8_t(2<<1|(3<<3))},t));
        {auto r=interp.draw(s.actors[2],s,true,t+200);CHECK(r.x==404&&r.step==2&&r.pose==0);}
        // A scene from an older or the same frame as the stream does not pull the actor back.
        s.header.number=10;s.actors[1].x=200;
        interp.commit(s,t); // same frame: no change
        s.header.number=11;s.actors[1].x=210;interp.commit(s,t+10);
        // Frame 11 is newer than the stream's frame 10: its pose is added.
        CHECK(interp.entries[9].poses[interp.entries[9].count-1].x==210);
        // Stream at frame 11 again owns the actor; scene 11 repeats nothing, scene 12 (older position) is skipped
        // only while the stream is at frame 12 or later.
        z.x=260;CHECK(interp.push_motion(1,2,12,z,t+20));
        s.header.number=12;s.actors[1].x=230;interp.commit(s,t+30);
        CHECK(interp.entries[9].poses[interp.entries[9].count-1].x==260);
        // A jump of more than 128 qpx restarts the history at the stream pose (no slide across the room).
        z.x=600;CHECK(interp.push_motion(1,2,12,z,t+40)&&interp.entries[9].count==1);
        CHECK(interp.draw(s.actors[1],s,true,t+41).x==600);
        // Delay clamps: a very fast stream stays at 40 ms, a jittery one at most 150 ms.
        RemoteInterpolation fast{};fast.commit(s,5000);
        for(uint64_t k=1;k<=20;k++)fast.note_motion_packet(5000+10*k);
        CHECK(fast.current_delay_ms(5200)==40);
        RemoteInterpolation slow{};slow.commit(s,5000);
        for(uint64_t k=1,at=5000;k<=20;k++){at+=(k%2)?20:200;slow.note_motion_packet(at);}
        CHECK(slow.current_delay_ms(slow.last_motion_at)<=150&&slow.current_delay_ms(slow.last_motion_at)>=100);
        // A stream that stopped falls back to the scene-rate delay.
        CHECK(fast.current_delay_ms(5200+300)==75);
        // A stream pause longer than 350 ms restarts the stream rate estimate.
        fast.note_motion_packet(6000);CHECK(fast.motion_interval_ms==33&&fast.motion_jitter_ms==0);
        // A new generation for the same id in a later scene drops the old stream history.
        s.header.number=13;s.actors[1].generation=6;s.actors[1].x=100;interp.commit(s,t+60);
        CHECK(interp.entries[9].generation==6&&interp.entries[9].count==1&&!interp.entries[9].motion_at);
        CHECK(!interp.push_motion(1,2,13,ActorPose{9,5,104,300,0,0},t+70));
    }
    for(unsigned seconds=120;seconds<=300;seconds+=30){
        const uint64_t start=29000,end=start+1000*seconds;
        CHECK(!recovery_wire::expired(start,seconds,end-1));
        CHECK(recovery_wire::expired(start,seconds,end));
        CHECK(recovery_wire::expired(start,seconds,end+1));
        CHECK(!recovery_wire::expired(start,0,end+1));
    }
    for(unsigned op=0;op<256;op++){
        uint8_t wire[5]={uint8_t(op)};
        for(auto value:{0u,1u,119u,120u,300u,301u,UINT32_MAX}){
            wr32(wire+1,value);
            CHECK(recovery_wire::valid(true,wire,5)==((op==3||op==5||op==8||op==9)&&value!=0));
            CHECK(recovery_wire::valid(false,wire,5)==(op==6||(op==0&&(!value||(value>=120&&value<=300)))||((op==1||op==2||op==4||op==7)&&value)));
            CHECK(!recovery_wire::valid(true,wire,4));
        }
    }
    const auto first_id=std::to_string(fixture_id(1)), second_id=std::to_string(fixture_id(2));
    Access a;CHECK(a.parse(""));CHECK(!a.contains(fixture_id(1)));
    CHECK(a.parse((first_id+", "+second_id).c_str()));CHECK(a.count==2);
    CHECK(authorized(a,fixture_id(9),fixture_id(1),true,true,true));
    CHECK(!authorized(a,fixture_id(9),fixture_id(1),false,true,true));
    CHECK(!authorized(a,fixture_id(9),fixture_id(1),true,false,true));
    CHECK(!authorized(a,fixture_id(9),fixture_id(1),true,true,false));
    CHECK(!authorized(a,fixture_id(1),fixture_id(1),true,true,true));
    CHECK(!authorized(a,fixture_id(9),fixture_id(3),true,true,true));
    for(const auto &s:std::initializer_list<std::string>{"1","0","-1",first_id+"x","18446744073709551616",first_id+",",first_id+","+first_id})CHECK(!a.parse(s.c_str()));
    uint8_t fp[32]={1,3,5},seed[16]={4,2,1},buf[MaxPacketBytes];Session h,c;h.begin(true,fp,seed);c.begin(false,fp,seed);Packet p;
    size_t n=encode(buf,Type::Challenge,++h.tx,h.nonce,fp,32);CHECK(n==64);CHECK(decode(buf,n,p));CHECK(c.accept(p));
    CHECK(!c.accept(p)); // replay
    n=encode(buf,Type::Hello,++c.tx,c.nonce,fp,32);CHECK(decode(buf,n,p));CHECK(h.accept(p));
    n=encode(buf,Type::Ready,++h.tx,h.nonce,fp,32);CHECK(decode(buf,n,p));CHECK(c.accept(p));CHECK(c.phase==Phase::Ready);
    uint8_t stamp[8]={7};n=encode(buf,Type::Ping,++c.tx,c.nonce,stamp,8);CHECK(decode(buf,n,p));CHECK(h.accept(p));
    CHECK(!h.accept(p));buf[16]^=1;wr32(buf+12,h.rx+1);CHECK(decode(buf,n,p));CHECK(!h.accept(p));
    c.begin(false,fp,seed);n=encode(buf,Type::Challenge,1,seed,fp,32);buf[32]^=1;CHECK(decode(buf,n,p));CHECK(!c.accept(p));
    for(size_t size=0;size<64;size++)CHECK(!decode(buf,size,p));
    CHECK(!decode(buf,MaxPacketBytes+1,p));n=encode(buf,Type::Challenge,1,seed,fp,32);buf[7]=1;CHECK(!decode(buf,n,p));buf[7]=0;buf[6]=250;CHECK(!decode(buf,n,p));
    n=encode(buf,Type::Ping,1,seed,stamp,8);wr32(buf+8,0xffffffff);CHECK(!decode(buf,n,p));
    CHECK(!encode(buf,Type::Hello,0,seed,fp,32));
    Character pick{};strcpy(pick.name,"Buddy");
    CHECK(valid_character(pick));
    for(int i=0;i<3;i++){
        Session host,guest;uint8_t key[16]={uint8_t(i+1)};
        host.begin(true,fp,key);guest.begin(false,fp,key);
        auto deliver=[&](Session &from,Session &to,Type t,const void *body,size_t len){
            size_t bytes=encode(buf,t,++from.tx,from.nonce,body,len);return bytes&&decode(buf,bytes,p)&&to.accept(p);
        };
        CHECK(deliver(host,guest,Type::Challenge,fp,32));CHECK(deliver(guest,host,Type::Hello,fp,32));CHECK(deliver(host,guest,Type::Ready,fp,32));
        CHECK(deliver(guest,host,Type::Pick,&pick,sizeof(pick)));
        uint8_t wire[SeatBytes];Seat slot{fixture_id(10)+unsigned(i),pick},copy{};
        write_seat(wire,i+1,slot);CHECK(deliver(host,guest,Type::SeatUpdate,wire,sizeof(wire)));
        CHECK(read_seat(p.body,copy));CHECK(copy.id==slot.id);CHECK(!strcmp(copy.character.name,"Buddy"));
        CHECK(!deliver(guest,host,Type::SeatUpdate,wire,sizeof(wire)));guest.tx--;
        uint8_t award[2]={1,2};CHECK(!deliver(guest,host,Type::Award,award,2));guest.tx--;
        CHECK(deliver(host,guest,Type::Award,award,2));
        CHECK(!deliver(guest,host,Type::Collect,&pick,sizeof(pick)));guest.tx--;
        CHECK(deliver(host,guest,Type::Collect,&pick,sizeof(pick)));
        uint8_t town=1;CHECK(deliver(host,guest,Type::Activity,&town,1));
        CHECK(!deliver(guest,host,Type::Activity,&town,1));guest.tx--;
        CHECK(deliver(guest,host,Type::ReturnLobby,&town,1));
        CHECK(!deliver(host,guest,Type::ReturnLobby,&town,1));
        wire[0]=4;CHECK(!read_seat(wire,copy));
    }
    Character bad=pick;memset(bad.name,'x',40);CHECK(!valid_character(bad));bad=pick;bad.name[0]=34;CHECK(!valid_character(bad));
    bad=pick;bad.name[0]=0;CHECK(!valid_character(bad));bad=pick;bad.slots=9;CHECK(!valid_character(bad));
    // Every bit of the pack ID is checked in BOTH directions, including Ready.
    for(int bit=0;bit<256;bit++){
        uint8_t other[32];memcpy(other,fp,32);other[bit/8]^=uint8_t(1u<<(bit%8));
        for(Type type:{Type::Challenge,Type::Hello,Type::Ready}){
            Session receiver;receiver.begin(type==Type::Hello,fp,seed);
            if(type==Type::Ready){receiver.phase=Phase::AwaitReady;memcpy(receiver.nonce,seed,16);}
            n=encode(buf,type,1,seed,other,32);CHECK(decode(buf,n,p));
            const auto phase=receiver.phase;CHECK(!receiver.accept(p));CHECK(receiver.rx==0&&receiver.phase==phase);
        }
    }
    // No file/blob/URL extension can be smuggled in through an unknown type,
    // appended bytes, a different protocol or a pre-handshake game record.
    for(int type=0;type<256;type++)if(!type_valid(Type(type))){
        n=encode(buf,Type::Ping,1,seed,stamp,8);buf[6]=uint8_t(type);CHECK(!decode(buf,n,p));
    }
    n=encode(buf,Type::Pick,1,seed,&pick,sizeof(pick));buf[n]=0;CHECK(!decode(buf,n+1,p));
    buf[4]=2;CHECK(!decode(buf,n,p));
    for(bool host:{false,true}){
        Session before;before.begin(host,fp,seed);
        n=encode(buf,Type::Pick,1,seed,&pick,sizeof(pick));CHECK(decode(buf,n,p));CHECK(!before.accept(p));
    }
    uint8_t catalog[ContentBytes]={};memcpy(catalog,"DRAC0002",8);
    for(int i=0;i<14;i++)catalog[8+2*i]=3;
    catalog[8+2*(7+4)]=0;
    catalog[36]=27;catalog[38]=24;
    catalog[41]=7;catalog[42]=4;catalog[297]=7;
    ContentCatalog content;CHECK(!content.appearance(pick));CHECK(content.load(catalog,sizeof(catalog)));
    CHECK(content.appearance(pick));
    bad=pick;bad.specialHead=1;CHECK(content.appearance(bad));
    bad.headLarge=1;CHECK(content.appearance(bad));bad.specialHead=2;CHECK(!content.appearance(bad));
    bad=pick;bad.specialHead=2;CHECK(!content.appearance(bad));
    bad.specialHead=255;CHECK(!content.appearance(bad));
    bad=pick;bad.specialBody=2;CHECK(content.appearance(bad));bad.specialBody=3;CHECK(!content.appearance(bad));
    bad=pick;bad.special=3;CHECK(!content.appearance(bad));bad.special=1;CHECK(content.appearance(bad));
    bad=pick;bad.headLarge=2;CHECK(!content.appearance(bad));
    for(size_t size=0;size<ContentBytes;size++)CHECK(!content.load(catalog,size));
    CHECK(!content.load(catalog,ContentBytes+1));CHECK(content.load(catalog,sizeof(catalog)));
    catalog[0]^=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[0]^=1;
    catalog[40]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[40]=0;
    catalog[296]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[296]=0;
    catalog[44]=8;CHECK(!content.load(catalog,sizeof(catalog)));CHECK(!content.appearance(pick));catalog[44]=0;
    catalog[9]=2;CHECK(!content.load(catalog,sizeof(catalog)));catalog[9]=0;
    catalog[36]=0;CHECK(!content.load(catalog,sizeof(catalog)));catalog[36]=27;
    catalog[8+2*(7+4)]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[8+2*(7+4)]=0;
    CHECK(content.load(catalog,sizeof(catalog)));
    bad=pick;bad.parts[0]=3;CHECK(!content.appearance(bad));
    bad=pick;bad.skin=27;CHECK(!content.appearance(bad));
    bad=pick;bad.hair=24;CHECK(!content.appearance(bad));
    for(unsigned part=0;part<7;part++){
        CHECK(part_in_pack(part,0,3));CHECK(part_in_pack(part,2,3));
        CHECK(part_in_pack(part,3,3)==(part>0&&part<5));
        CHECK(!part_in_pack(part,4,3));CHECK(!part_in_pack(part,256,3));
        CHECK(!part_in_pack(part,0,-1));
    }
    CHECK(part_in_pack(4,0,0));CHECK(!part_in_pack(0,0,0));CHECK(!part_in_pack(5,0,0));
    // Two-stage host flood guard: absorbs 6s lag clumps (180 burst), soft-drops transient
    // MissionInput bursts without kicking, and kicks only on sustained >=3s or runaway floods.
    {
        Rate r;
        CHECK(r.check(Type::MissionInput,1000)==RateResult::Accept);
        CHECK(r.check(Type::MissionInput,999)==RateResult::Kick); // monotonic violation
        r={};
        for(int i=0;i<180;i++)CHECK(r.check(Type::MissionInput,1000)==RateResult::Accept);
        // Transient burst of 40 extra MissionInputs in the same clump drops cleanly without kicking.
        for(int i=0;i<40;i++)CHECK(r.check(Type::MissionInput,1000)==RateResult::Drop);
        // Rare control message during transient burst is still accepted.
        CHECK(r.check(Type::Ping,1000)==RateResult::Accept);
        // Resuming normal ~30 pkt/s refills above threshold and clears flood state.
        for(int step=1;step<=40;step++){
            CHECK(r.check(Type::MissionInput,1000+step*35)==RateResult::Accept);
        }
        CHECK(r.flood_since==0&&r.dropped==0);
        // Sustained 100 pkt/s flood (> 66.7/s limit) kicks once overflow persists >= 3000 ms.
        r={};
        bool saw_drop=false,saw_kick=false;uint64_t kick_at=0;
        for(uint64_t t=1000;t<=10000&&!saw_kick;t+=10){
            auto res=r.check(Type::MissionInput,t);
            if(res==RateResult::Drop)saw_drop=true;
            if(res==RateResult::Kick){saw_kick=true;kick_at=t;}
        }
        CHECK(saw_drop&&saw_kick&&kick_at>=4000);
        // Runaway bot (> 400 excess packets in one frame) is kicked immediately.
        r={};
        for(int i=0;i<180;i++)CHECK(r.check(Type::MissionInput,2000)==RateResult::Accept);
        for(int i=0;i<400;i++)CHECK(r.check(Type::MissionInput,2000)==RateResult::Drop);
        CHECK(r.check(Type::MissionInput,2000)==RateResult::Kick);
    }
    // Deterministic malformed-input corpus; parser must never read outside it.
    uint32_t rng=83;for(int t=0;t<100000;t++){for(auto &b:buf){rng=rng*1664525+1013904223;b=uint8_t(rng>>24);}decode(buf,size_t(t%(MaxPacketBytes+1)),p);}
    // Exercise body parsing too: random noise almost always fails at Magic.
    // These packets have valid headers and exact lengths, but hostile payloads.
    unsigned semantic_rejections=0;
    for(int t=0;t<10000;t++){
        uint8_t body[MaxPacketBytes-HeaderBytes];
        for(auto &b:body){rng=rng*1664525+1013904223;b=uint8_t(rng>>24);}
        Type type=Type(1+t%10);size_t bytes=body_bytes(type);
        n=encode(buf,type,1,seed,body,bytes);CHECK(n!=0);CHECK(decode(buf,n,p));
        if(type==Type::Pick||type==Type::Collect){
            Character fuzz{};memcpy(&fuzz,p.body,sizeof(fuzz));
            if(!valid_character(fuzz))semantic_rejections++;
        }else if(type==Type::SeatUpdate){
            Seat fuzz{};if(!read_seat(p.body,fuzz))semantic_rejections++;
        }
    }
    CHECK(semantic_rejections==3000);
    {
        using namespace drmission;
        Receiver r;Frame f{1,1,0,0,2,1,1,0,24,32};TileRow row{};row.number=1;
        Frame clock=f;
        set_clock(clock,86460,7,false);CHECK(clock.clock_minute==1&&clock.clock_day==7);
        set_clock(clock,46800,10000,false);CHECK(clock.clock_minute==780&&!clock.clock_day);
        set_clock(clock,60,9,true);CHECK(clock.clock_minute==HiddenClock&&!clock.clock_day);
        set_clock(clock,0,9,false);CHECK(clock.clock_minute==HiddenClock&&!clock.clock_day);
        clock.clock_day=1;CHECK(!r.begin(clock,1));
        clock.clock_minute=1441;CHECK(!r.begin(clock,1));
        clock.clock_minute=1439;clock.clock_day=10000;CHECK(!r.begin(clock,1));
        Actor npc{};npc.kind=4;npc.generation=3;
        CHECK(!appearance_ready(2,npc,2,1));CHECK(!appearance_ready(2,npc,1,3));
        CHECK(appearance_ready(2,npc,2,3));npc.upper=1;CHECK(appearance_ready(2,npc,0,0));
        auto bad_room=f;bad_room.room_columns=0;CHECK(!r.begin(bad_room,1));
        bad_room=f;bad_room.room_rows=513;CHECK(!r.begin(bad_room,1));
        CHECK(!r.begin(f,2));CHECK(r.begin(f,1));CHECK(!r.begin(f,1));
        row.sprite[0][0]=33;CHECK(!r.tile(row,33));row.sprite[0][0]=32;
        row.solid=uint64_t(1)<<Rows;CHECK(!r.tile(row,33));row.solid=uint64_t(1)<<2;
        for(int y=0;y<Rows;y++){row.row=y;CHECK(r.tile(row,33));}
        Actors batch{};batch.number=1;batch.count=2;
        batch.values[0]={1,1,10,20,0,0,1,0,0,0,0,0,0};
        batch.values[1]={2,1,30,40,0,1,1,1,1,0,0,0,0};
        CHECK(r.actors(batch,33));CHECK(r.shown.header.number==1);
        // Actor weapon / aim_angle / swing_ticks bounds checks
        {
            Frame bf=f;bf.number=2;bf.changed_rows=0;bf.count=2;
            Actors ba=batch;ba.number=2;
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].weapon=1026;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].weapon=5;ba.values[0].aim_angle=3601;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].aim_angle=900;ba.values[0].swing_ticks=16;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].swing_ticks=15;CHECK(tmp.actors(ba,33));}
            // Non-human actors (zombies/props) must have 0 weapon/aim/swing_ticks.
            bf.count=3;Actors bz=batch;bz.number=2;bz.count=3;
            bz.values[2]={3,1,50,60,0,1,2,0,0,1,0,0,0,5,0,0};
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=0;bz.values[2].swing_ticks=1;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].swing_ticks=0;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
        }
        CHECK(!r.begin(f,1));f.number=2;
        f.changed_rows=uint64_t(1)<<Rows;CHECK(!r.begin(f,1));
        f.changed_rows=0;auto moved=f;moved.room=2;CHECK(!r.begin(moved,1));
        CHECK(r.begin(f,1));row.number=2;CHECK(!r.tile(row,33));
        batch.number=2;CHECK(r.actors(batch,33));CHECK(r.shown.tiles[0].sprite[0][0]==32);
        f.number=3;f.changed_rows=8;CHECK(r.begin(f,1));
        row.number=3;row.row=4;CHECK(!r.tile(row,33));
        batch.number=3;CHECK(!r.actors(batch,33));CHECK(r.shown.header.number==2);
        row.row=3;row.sprite[0][0]=7;CHECK(r.tile(row,33));CHECK(!r.tile(row,33));
        CHECK(r.actors(batch,33));CHECK(r.shown.header.number==3);
        CHECK(r.shown.tiles[3].sprite[0][0]==7&&r.shown.tiles[0].sprite[0][0]==32);
        // Tight Frame room bounds & held room-size invariant:
        // Current room is 24x32 (< 63x63), so any non-zero left/top or mid-room resize must be rejected.
        {
            Frame bad=f;bad.number=4;bad.changed_rows=0;
            bad.left=-1;CHECK(!r.begin(bad,1));
            bad.left=-Columns;CHECK(!r.begin(bad,1));
            bad.left=1;CHECK(!r.begin(bad,1));
            bad.left=0;bad.top=-1;CHECK(!r.begin(bad,1));
            bad.top=1;CHECK(!r.begin(bad,1));
            bad.top=0;bad.room_columns=100;CHECK(!r.begin(bad,1)); // mid-room resize without new_room rejected
            bad.room_columns=24;bad.room_rows=100;CHECK(!r.begin(bad,1));
        }
        // Raw shift_tiles extreme jump safety (Â±500, INT_MIN/INT_MAX) and UnknownTileSprite sentinel.
        {
            TileRow grid[Rows]{};
            grid[10].sprite[20][0]=19;grid[10].solid=uint64_t(1)<<20;
            shift_tiles(grid,500,-500,UnknownTileSprite);
            for(int y=0;y<Rows;y++){
                CHECK(grid[y].row==y&&grid[y].solid==0);
                for(int x=0;x<Columns;x++)CHECK(grid[y].sprite[x][0]==UnknownTileSprite);
            }
            shift_tiles(grid,INT32_MIN,INT32_MAX,0);
            for(int y=0;y<Rows;y++)for(int x=0;x<Columns;x++)CHECK(grid[y].sprite[x][0]==0);
        }
        // Enter a 512x512 room (new_room requires AllRows and changed_cols==0) and verify
        // out-of-room anchors (> 512-63 = 449) fail, then test jump matrix:
        // (0,0), (+1,0), (-1,0), (0,+1), (0,-1), (+1,+1), (-8,+5), (+62,0), (-62,0),
        // (0,+62), (+63,0), (+449,+449), (-449,-449), including all-zero floor regions
        // to prove UnknownTileSprite prevents silent holes and guest == host after every jump.
        {
            auto world_cell=[](int wx,int wy,uint16_t out[5],bool &solid){
                memset(out,0,sizeof(uint16_t)*5);
                // Leave region x in [70..80] intentionally all-zero empty floor to verify UnknownTileSprite!
                if(wx<70||wx>80){
                    out[0]=uint16_t(1+(wx*7+wy*13)%31);
                    out[2]=uint16_t((wx+wy)%5==0?14:0);
                }
                solid=((wx*3+wy*5)%11)==0;
            };
            TileRow host_rows[Rows]{},cur_rows[Rows]{};
            auto build_window=[&](int left,int top,uint32_t num){
                for(int y=0;y<Rows;y++){
                    cur_rows[y]={};cur_rows[y].number=num;cur_rows[y].row=uint8_t(y);
                    for(int x=0;x<Columns;x++){
                        bool sol=false;world_cell(left+x,top+y,cur_rows[y].sprite[x],sol);
                        if(sol)cur_rows[y].solid|=uint64_t(1)<<x;
                    }
                }
            };
            f.number=4;f.room=5;f.room_columns=512;f.room_rows=512;f.left=0;f.top=0;
            f.changed_rows=AllRows;f.changed_cols=1;CHECK(!r.begin(f,1)); // new_room rejects changed_cols
            f.changed_cols=0;
            Frame over=f;over.left=450;CHECK(!r.begin(over,1));
            over=f;over.top=450;CHECK(!r.begin(over,1));
            CHECK(r.begin(f,1));
            build_window(0,0,4);
            for(int y=0;y<Rows;y++){host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));}
            batch.number=4;batch.values[0].room=5;batch.values[1].room=5;
            CHECK(r.actors(batch,33));
            CHECK(!memcmp(r.shown.tiles,host_rows,sizeof(host_rows)));

            // Check ordering & bit-63 guards on TileCol explicitly on a (+1,+1) step first.
            {
                Frame step=f;step.number=5;step.left=1;step.top=1;
                step.changed_rows=uint64_t(1)<<(Rows-1);step.changed_cols=uint64_t(1)<<(Columns-1);
                Receiver tmp=r;CHECK(tmp.begin(step,1));
                TileCol col{};col.number=5;col.col=Columns-1;col.solid=uint64_t(1)<<2;
                CHECK(!tmp.col(col,33)); // rows must arrive before columns
                TileRow erow{};erow.number=5;erow.row=Rows-1;CHECK(tmp.tile(erow,33));
                Actors ab=batch;ab.number=5;CHECK(!tmp.actors(ab,33)); // cols must arrive before actors
                col.solid=uint64_t(1)<<Rows;CHECK(!tmp.col(col,33)); // bit 63 invalid
            }

            const int jumps[][2]={
                {0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{18,0},{-8,5},
                {62,0},{-62,0},{0,62},{0,-62},{63,0},{-63,0},{449,449},{-449,-449}
            };
            int cur_left=0,cur_top=0;uint32_t seq_num=5;
            for(auto &j:jumps){
                int next_left=std::clamp(cur_left+j[0],0,512-Columns);
                int next_top=std::clamp(cur_top+j[1],0,512-Rows);
                //Ensure exact requested jump is exercised from valid starting point when large.
                if(j[0]==-62&&cur_left<62){cur_left=100;next_left=38;}
                if(j[1]==-62&&cur_top<62){cur_top=100;next_top=38;}
                if(j[0]==-63&&cur_left<63){cur_left=100;next_left=37;}
                if(cur_left!=r.shown.header.left||cur_top!=r.shown.header.top){
                    f.number=seq_num++;f.left=int16_t(cur_left);f.top=int16_t(cur_top);
                    shift_tiles(host_rows,cur_left-r.shown.header.left,cur_top-r.shown.header.top,UnknownTileSprite);
                    build_window(cur_left,cur_top,f.number);
                    f.changed_rows=AllRows;f.changed_cols=0;
                    CHECK(r.begin(f,1));
                    for(int y=0;y<Rows;y++){host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));}
                    batch.number=f.number;CHECK(r.actors(batch,33));
                }
                const int dx=next_left-cur_left,dy=next_top-cur_top;
                shift_tiles(host_rows,dx,dy,UnknownTileSprite);
                build_window(next_left,next_top,seq_num);
                uint64_t diff[Rows]{},row_mask=0,col_mask=0,h_rows=0,h_cols=0;
                for(int y=0;y<Rows;y++){
                    uint64_t rd=cur_rows[y].solid^host_rows[y].solid;
                    for(int x=0;x<Columns;x++)
                        if(memcmp(host_rows[y].sprite[x],cur_rows[y].sprite[x],sizeof(cur_rows[y].sprite[x])))
                            rd|=uint64_t(1)<<x;
                    diff[y]=rd;
                    if(rd){row_mask|=uint64_t(1)<<y;col_mask|=rd;}
                    if(__builtin_popcountll(rd)>4)h_rows|=uint64_t(1)<<y;
                    else h_cols|=rd;
                }
                f.number=seq_num++;f.left=int16_t(next_left);f.top=int16_t(next_top);
                int nr=__builtin_popcountll(row_mask),nc=__builtin_popcountll(col_mask);
                int nh=__builtin_popcountll(h_rows)+__builtin_popcountll(h_cols);
                if(!row_mask){f.changed_rows=0;f.changed_cols=0;}
                else if(nr<=nc&&nr<=nh){f.changed_rows=row_mask;f.changed_cols=0;}
                else if(nc<=nh){f.changed_rows=0;f.changed_cols=col_mask;}
                else{f.changed_rows=h_rows;f.changed_cols=h_cols;}
                CHECK(r.begin(f,1));
                for(int y=0;y<Rows;y++)if(f.changed_rows&(uint64_t(1)<<y)){
                    host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));
                }
                for(int x=0;x<Columns;x++)if(f.changed_cols&(uint64_t(1)<<x)){
                    const uint64_t bit=uint64_t(1)<<x;
                    TileCol c{};c.number=f.number;c.col=uint8_t(x);
                    for(int y=0;y<Rows;y++){
                        memcpy(host_rows[y].sprite[x],cur_rows[y].sprite[x],sizeof(c.sprite[y]));
                        if(cur_rows[y].solid&bit){host_rows[y].solid|=bit;c.solid|=uint64_t(1)<<y;}
                        else host_rows[y].solid&=~bit;
                        memcpy(c.sprite[y],host_rows[y].sprite[x],sizeof(c.sprite[y]));
                    }
                    CHECK(r.col(c,33));
                }
                batch.number=f.number;CHECK(r.actors(batch,33));
                for(int y=0;y<Rows;y++){
                    CHECK(r.shown.tiles[y].solid==host_rows[y].solid);
                    CHECK(!memcmp(r.shown.tiles[y].sprite,host_rows[y].sprite,sizeof(host_rows[y].sprite)));
                }
                cur_left=next_left;cur_top=next_top;
            }
        }
        // Protocol 24: guest->host MissionInput is unreliable full state with running press/wheel totals.
        {
            InputState base{};base.epoch=1;
            CHECK(valid_input_state(base));
            {auto v=base;v.epoch=0;CHECK(!valid_input_state(v));}
            {auto v=base;v.x=-128;CHECK(!valid_input_state(v));v.x=-127;CHECK(valid_input_state(v));}
            {auto v=base;v.y=-128;CHECK(!valid_input_state(v));v.y=127;CHECK(valid_input_state(v));}
            {auto v=base;v.held=7;CHECK(valid_input_state(v));v.held=8;CHECK(!valid_input_state(v));}
            {auto v=base;v.aim=3600;CHECK(valid_input_state(v));v.aim=3601;CHECK(!valid_input_state(v));}
            CHECK(sizeof(InputState)==33&&UnreliableHeaderBytes+sizeof(InputState)==69);
        }
        {
            // End to end through encode/decode/Session at 0/5/12% loss, with replays and reordering:
            // every tap is applied exactly once, in order, and every wheel notch lands.
            struct SimResult { unsigned sent[4]={},applied[4]={},bad_seq=0,stale=0,lost=0; int wheel_sent=0,wheel_applied=0; uint32_t max_queue=0; };
            auto simulate=[&](int loss_pct,uint32_t rng)->SimResult{
                SimResult out{};
                uint8_t fp[32]{4,3,2,1},sd[16]{1,3,5,7,9,11,13,15,2,4,6,8,10,12,14,16},g2h[16];
                Session::derive_unreliable_nonce(sd,false,g2h);
                Session hs{};hs.begin(true,fp,sd);hs.phase=Phase::Ready;
                GuestInputCounters gc{};InputCounters hc{};HostInputLatch latch{};
                uint32_t dir=0;uint64_t useq=0;uint8_t prev_out=0,last_seq=0;
                auto next=[&]{rng=rng*1664525u+1013904223u;return rng>>8;};
                std::vector<std::vector<uint8_t>> held_back;
                for(int t=0;t<1500;t++){
                    Input v{1,int8_t(t%40<20?127:-127),0,0};
                    uint8_t pressed=0;bool tab=false;int wheel=0;
                    if(t<1400){
                        if(t%7==0)pressed|=1;       // Attack tap, 1 tick
                        if(t%11==3)pressed|=2;      // Special tap
                        if(t%13==5)pressed|=4;      // Use, held 2 ticks
                        tab=t%97==50;
                        if(t%17==0)wheel=1;if(t%29==0)wheel=-2;
                    }
                    v.buttons=pressed|((t%13==6&&t<1400)?4:0);
                    gc.sync_epoch(1);gc.count(pressed,tab,wheel);
                    for(int b=0;b<3;b++)if(pressed&(1u<<b))out.sent[b]++;
                    if(tab)out.sent[3]++;out.wheel_sent+=wheel;
                    auto wire=gc.state(v,0,uint16_t(t*16));
                    std::vector<uint8_t> pkt(MaxPacketBytes);
                    size_t n=encode_unreliable(pkt.data(),Type::MissionInput,++useq,g2h,&wire,sizeof(wire));
                    pkt.resize(n);
                    std::vector<std::vector<uint8_t>> arriving;
                    if(int(next()%100)<loss_pct)out.lost++;
                    else if(next()%100<4)held_back.push_back(pkt);           // arrives late (after newer ones)
                    else{arriving.push_back(pkt);if(next()%100<3)arriving.push_back(pkt);} // occasional duplicate
                    if(t%5==0){for(auto &h:held_back)arriving.push_back(h);held_back.clear();}
                    for(auto &m:arriving){
                        Packet p{};
                        if(!decode(m.data(),m.size(),p)||!p.unreliable){out.bad_seq++;continue;}
                        const auto us=hs.accept_unreliable(p);
                        if(us==UnreliableStatus::Stale){out.stale++;continue;}
                        if(us!=UnreliableStatus::Accepted){out.bad_seq++;continue;}
                        InputState in;memcpy(&in,p.body,sizeof(in));
                        latch.receive(in,hc,0,false,uint32_t(p.useq),dir);
                    }
                    for(int b=0;b<4;b++)out.max_queue=std::max<uint32_t>(out.max_queue,latch.queued[b]);
                    const uint8_t o=latch.poll_tick_buttons();
                    for(int b=0;b<3;b++)if((o&(1u<<b))&&!(prev_out&(1u<<b)))out.applied[b]++;
                    prev_out=o;
                    if(uint8_t sq=latch.consume_attack_seq()){if(sq!=uint8_t(last_seq%255u+1u))out.bad_seq++;last_seq=sq;}
                    while(latch.consume_tab())out.applied[3]++;
                    out.wheel_applied+=latch.pending_weapon_steps;latch.pending_weapon_steps=0;
                }
                return out;
            };
            for(int loss:{0,5,12}){
                const auto r=simulate(loss,uint32_t(77+loss));
                CHECK(r.sent[0]>150&&r.sent[1]>100&&r.sent[2]>90&&r.sent[3]>=14);
                CHECK(r.applied[0]==r.sent[0]); // Attack: no dropped or doubled taps
                CHECK(r.applied[1]==r.sent[1]); // Special
                CHECK(r.applied[2]==r.sent[2]); // Use
                CHECK(r.applied[3]==r.sent[3]); // Tab
                CHECK(r.wheel_applied==r.wheel_sent); // wheel spins land exactly
                CHECK(r.bad_seq==0); // attack prediction ids applied in order, one per press
                CHECK(r.max_queue<=MaxQueuedPresses);
                if(loss)CHECK(r.lost>0&&r.stale>0); // the run really lost, replayed and reordered packets
            }
        }
        {
            // Counters wrap at 256 (presses) and 65536 (wheel) without losing or inventing input.
            InputCounters c{};InputState v{};v.epoch=3;uint8_t d[PressKinds];int w=0;unsigned total=0;int wsum=0;
            for(int i=1;i<=100;i++){
                for(int b=0;b<PressKinds;b++)v.presses[b]=uint8_t(v.presses[b]+3);
                v.wheel_total=int16_t(uint16_t(uint16_t(v.wheel_total)+(i<50?700u:uint16_t(-5))));
                CHECK(c.take(v,d,w));total+=d[0];wsum+=w;
                for(int b=1;b<PressKinds;b++)CHECK(d[b]==3);
            }
            CHECK(total==300); // passed 255 more than once
            // A 700-notch jump is far beyond the per-packet wheel cap: capped to +8 each, -5 not capped.
            CHECK(wsum==49*8-51*5);
            // Oversized deltas are capped per packet; a counter that runs backwards applies nothing.
            InputCounters k{};InputState s{};s.epoch=9;
            s.presses[0]=50;CHECK(k.take(s,d,w)&&d[0]==MaxPressesPerPacket);
            s.presses[0]=45;CHECK(k.take(s,d,w)&&d[0]==0);
            s.presses[0]=46;CHECK(k.take(s,d,w)&&d[0]==1);
            s.presses[0]=uint8_t(46+200);CHECK(k.take(s,d,w)&&d[0]==0); // reads as backwards (>=128)
            s.wheel_total=-300;CHECK(k.take(s,d,w)&&w==-MaxWheelPerPacket);
            s.wheel_total=-299;CHECK(k.take(s,d,w)&&w==1);
            // A packet from an older epoch changes nothing; a newer epoch restarts from zero.
            InputState old=s;old.epoch=8;old.presses[0]=200;old.presses[2]=9;
            CHECK(!k.take(old,d,w)&&d[0]==0&&d[2]==0&&w==0&&k.epoch==9&&k.presses[0]==uint8_t(246));
            InputState fresh{};fresh.epoch=10;fresh.presses[2]=2;fresh.wheel_total=3;
            CHECK(k.take(fresh,d,w)&&d[2]==2&&d[0]==0&&w==3&&k.epoch==10);
        }
        {
            // Host latch: queue cap, one released tick between presses, prediction ids, Tab queue,
            // discarded presses advance the baselines, and a latch reset (menu/death) never replays totals.
            HostInputLatch latch{};InputCounters c{};uint32_t dir=0;
            InputState v{};v.epoch=1;v.x=127;v.aim=900;
            v.presses[PressAttack]=3;v.attack_seq=12;v.presses[PressTab]=2;
            CHECK(latch.receive(v,c,0,false,5,dir)&&dir==5);
            CHECK(latch.input.x==127&&latch.input.aim==900&&latch.queued[PressAttack]==3&&latch.queued[PressTab]==2);
            CHECK(latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==10);
            CHECK(latch.poll_tick_buttons()==0&&latch.consume_attack_seq()==0);
            CHECK(latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==11);
            CHECK(latch.poll_tick_buttons()==0);
            CHECK(latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==12);
            CHECK(latch.poll_tick_buttons()==0&&latch.poll_tick_buttons()==0);
            CHECK(latch.consume_tab()&&latch.consume_tab()&&!latch.consume_tab());
            {
                // A survivor that skips its input read rejects every queued Attack under the newest id.
                HostInputLatch stunned{};InputCounters sc{};uint32_t sd=0;InputState sv=v;
                sv.presses[PressAttack]=2;sv.attack_seq=21;stunned.receive(sv,sc,0,false,1,sd);
                CHECK(stunned.queued[PressAttack]==2&&stunned.drop_attacks()==21&&!stunned.queued[PressAttack]);
                CHECK(stunned.drop_attacks()==0&&stunned.poll_tick_buttons()==0);
                sv.presses[PressAttack]=3;sv.attack_seq=22;stunned.receive(sv,sc,0,false,2,sd);
                CHECK(stunned.poll_tick_buttons()==1&&stunned.drop_attacks()==22&&stunned.consume_attack_seq()==0);
            }
            // Same direction: direction sequence unchanged.
            CHECK(!latch.receive(v,c,0,false,6,dir)&&dir==5);
            // A held button keeps the native button down without new edges; a press while held gets a released tick.
            v.held=1;CHECK(!latch.receive(v,c,0,false,7,dir));
            CHECK(latch.poll_tick_buttons()==1&&latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==0);
            v.presses[PressAttack]=4;v.attack_seq=13;latch.receive(v,c,0,false,8,dir);
            CHECK(latch.poll_tick_buttons()==0&&latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==13);
            v.held=0;latch.receive(v,c,0,false,9,dir);CHECK(latch.poll_tick_buttons()==0);
            // Queue cap: 3 packets of +4 queue at most MaxQueuedPresses.
            for(int i=0;i<3;i++){v.presses[PressUse]=uint8_t(v.presses[PressUse]+4);latch.receive(v,c,0,false,10+i,dir);}
            CHECK(latch.queued[PressUse]==MaxQueuedPresses);
            // Discarded presses (hold / stale): baselines advance, nothing is applied later.
            latch.reset();
            v.presses[PressSpecial]=uint8_t(v.presses[PressSpecial]+2);v.wheel_total=4;
            latch.receive(v,c,0xF,true,20,dir);
            CHECK(!latch.queued[PressSpecial]&&!latch.pending_weapon_steps);
            latch.receive(v,c,0,false,21,dir);
            CHECK(!latch.queued[PressSpecial]&&!latch.pending_weapon_steps&&latch.poll_tick_buttons()==0);
            // Only the masked kinds are discarded (stale input keeps Use, Tab and wheel).
            v.presses[PressAttack]=uint8_t(v.presses[PressAttack]+1);v.presses[PressUse]=uint8_t(v.presses[PressUse]+1);v.wheel_total=6;
            latch.receive(v,c,uint8_t((1u<<PressAttack)|(1u<<PressSpecial)),false,22,dir);
            CHECK(!latch.queued[PressAttack]&&latch.queued[PressUse]==1&&latch.pending_weapon_steps==2);
            // Menu/death reset clears queued presses; repeating the same totals does not bring them back.
            latch.reset();latch.receive(v,c,0,false,23,dir);
            CHECK(!latch.queued[PressUse]&&!latch.pending_weapon_steps&&latch.poll_tick_buttons()==0);
            // Wheel pending total stays clamped.
            for(int i=0;i<10;i++){v.wheel_total=int16_t(v.wheel_total+8);latch.receive(v,c,0,false,30+i,dir);}
            CHECK(latch.pending_weapon_steps==MaxPendingWeaponSteps);
            // A new epoch restarts from zero; a late packet from the older epoch is ignored entirely.
            InputState nv{};nv.epoch=2;nv.x=127;nv.presses[PressUse]=1;
            CHECK(latch.receive(nv,c,0,false,50,dir)&&latch.queued[PressUse]==1&&!latch.pending_weapon_steps&&c.epoch==2);
            InputState old=v;old.x=-127;old.presses[PressAttack]=200;old.presses[PressUse]=0;
            CHECK(!latch.receive(old,c,0,false,51,dir));
            CHECK(latch.input.epoch==2&&latch.input.x==127&&!latch.queued[PressAttack]&&latch.queued[PressUse]==1&&c.epoch==2&&c.presses[PressUse]==1);
        }
        {
            // Step 6: a discarded Attack press is acknowledged as not accepted (its prediction id), once.
            HostInputLatch latch{};InputCounters c{};uint32_t dir=0;InputState v{};v.epoch=1;
            latch.receive(v,c,0,false,1,dir);
            v.presses[PressAttack]=2;v.attack_seq=7;
            latch.receive(v,c,StaleDropMask,false,2,dir);
            CHECK(!latch.queued[PressAttack]&&latch.take_dropped_attack()==7&&latch.take_dropped_attack()==0);
            v.presses[PressUse]=1;latch.receive(v,c,StaleDropMask,false,3,dir);
            CHECK(latch.take_dropped_attack()==0&&latch.queued[PressUse]==1);
            v.presses[PressAttack]=3;v.attack_seq=8;latch.receive(v,c,0,false,4,dir);
            CHECK(latch.queued[PressAttack]==1&&latch.take_dropped_attack()==0);
            // A stale packet keeps a hold going but never starts one (Attack/Special; Use is unaffected).
            CHECK(stale_held(1,0)==0&&stale_held(1,1)==1&&stale_held(3,2)==2&&stale_held(4,0)==4&&stale_held(7,0)==4);
        }
        {
            // InputAge: lateness over the smallest delay of the last 10-20 s, across the 16-bit clock wrap.
            InputAge a{};uint64_t host=5000000;uint16_t guest=65000;
            CHECK(a.observe(guest,host)==0);
            int worst=0;
            for(int i=1;i<=3000;i++){ // 50 s at 60 Hz with 0-10 ms jitter
                host+=16;guest=uint16_t(guest+16);
                worst=std::max(worst,int(a.observe(uint16_t(guest-(i*7919)%11),host)));
            }
            CHECK(worst<=10);
            // A packet held 2.5 s and one held 600 ms are late; the next on-time packet is not.
            CHECK(a.observe(uint16_t(guest-2500),host)>=2490);
            CHECK(a.observe(uint16_t(guest-600),host+1)>StaleInputMs);
            CHECK(a.observe(uint16_t(guest+16),host+17)<=10);
            // The floor follows a path that became slower for good (within 20 s).
            for(int i=0;i<1500;i++){host+=16;guest=uint16_t(guest+16);a.observe(uint16_t(guest-200),host);}
            CHECK(a.observe(uint16_t(guest-200),host)<=10);
            // The first packet sets the floor; a quicker one lowers it.
            InputAge b{};CHECK(b.observe(100,1000)==0&&b.observe(150,1040)==0&&b.observe(200,1200)==110);
        }
        {
            // ReliableBacklog: the age of the oldest outstanding byte from the running total of bytes sent.
            ReliableBacklog b{};uint64_t t=1000000;
            CHECK(b.age_us(100,t)==0);
            for(int i=0;i<200;i++){b.sent(1000,t);t+=10000;} // 1000 B every 10 ms
            const uint64_t last=t-10000;
            CHECK(b.age_us(0,last)==0);
            CHECK(b.age_us(8000,last)==70000);     // the last 8 sends outstanding: the oldest left 70 ms ago
            // Exactly on a sample boundary (as counted, framing allowance included): that sample is delivered.
            CHECK(b.age_us(8*(1000+ReliableBacklog::MessageOverhead),last)==70000);
            CHECK(b.age_us(8*(1000+ReliableBacklog::MessageOverhead)+1,last)==80000);
            CHECK(b.age_us(1,last)==0);
            CHECK(b.age_us(1500,last+5000)==15000);
            CHECK(b.age_us(1000000,last)==1990000); // more than recorded: the oldest sample (a lower bound)
            // Sends within 4 ms share one sample (the time of the first).
            ReliableBacklog m{};m.sent(500,100);m.sent(500,2000);m.sent(500,4100);m.sent(500,9000);m.sent(0,9500);
            CHECK(m.count==2&&m.total==2000+4*ReliableBacklog::MessageOverhead&&m.age_us(1000,9000)==8900&&m.age_us(500,9000)==0);
            // Steam counts its own framing (2 B per message here) as outstanding. Steady 20 Hz scenes of 7
            // messages with the last two outstanding read 50 ms, not one scene older; a 70-message keyframe sent
            // after a drained 2.5 s stall reads as fresh, not as old as the last scene before the stall.
            ReliableBacklog q{};uint64_t tq=0;
            for(int s=0;s<20;s++){for(int j=0;j<7;j++)q.sent(220,tq);tq+=50000;}
            CHECK(q.age_us(2*7*(220+2),tq-50000)==50000);
            tq+=2500000;for(int j=0;j<70;j++)q.sent(630,tq);
            CHECK(q.age_us(70*(630+2),tq+50000)==50000);
            CHECK(q.age_us(7*(220+2)+70*(630+2),tq+50000)>=2500000); // the last scene too: still the old one
            // A long stall: the newest 256 samples are kept.
            ReliableBacklog r{};for(int i=0;i<1000;i++)r.sent(100,uint64_t(i)*10000);
            CHECK(r.count==ReliableBacklog::Samples&&r.age_us(r.total,999*10000ull)==255*10000ull);
            CHECK(r.age_us(100,999*10000ull)==0&&r.age_us(0,0)==0&&r.age_us(5,0)==0);
        }
        {
            // HiccupGate: stop at 350 ms; resume with exactly one keyframe once under 150 ms.
            for(const uint64_t tick:{15625ull,16667ull,33333ull}){
                for(const uint64_t period:{33333ull,50000ull,100000ull}){
                    uint64_t last=0;unsigned sends=0;
                    for(uint64_t t=1;t<10000001;t+=tick){
                        if(auto slot=pacing_slot(last,t,period)){last=slot;++sends;}
                    }
                    CHECK(std::abs(int(sends)-int(10000000/period))<=1);
                }
            }
            CHECK(pacing_slot(100000,400000,50000)==400000);
            CHECK(pacing_slot(400000,401000,50000)==0);
            SeatSceneClock healthy{},slow{};
            CHECK(healthy.due(100000,20,0,1,0) && slow.due(100000,20,100000,1,0));
            CHECK(healthy.due(150000,20,99999,1,0) && !slow.due(150000,20,100000,1,0));
            CHECK(slow.due(200000,20,100000,1,0));
            CHECK(healthy.due(151000,20,0,1,1) && !healthy.due(152000,20,0,1,1));
            CHECK(healthy.due(153000,20,0,2,1));
            HiccupGate door_gate{};
            CHECK(door_gate.step(400000,200000,1000)==HiccupGate::Skip);
            CHECK(slow.due(201000,20,100000,1,2));
            CHECK(door_gate.step(400000,201000,1000)==HiccupGate::Skip);
            CHECK(!slow.due(202000,20,100000,1,2));
            CHECK(slow.due(301000,20,0,1,2) && door_gate.step(1000,301000,0)==HiccupGate::Keyframe);
            door_gate.sent_keyframe(9);
            CHECK(door_gate.step(1000,351000,4000)==HiccupGate::Skip);
            CHECK(door_gate.step(0,401000,0)==HiccupGate::Publish);
            HiccupGate g{};
            CHECK(g.step(100000,1)==HiccupGate::Publish&&g.step(349999,2)==HiccupGate::Publish);
            CHECK(g.step(350000,3)==HiccupGate::Skip&&g.stopped&&g.since_us==3&&g.episodes==1);
            CHECK(g.step(2000000,4)==HiccupGate::Skip&&g.step(150000,5)==HiccupGate::Skip);
            CHECK(g.step(149999,6)==HiccupGate::Keyframe&&!g.stopped);
            // A large initial/room keyframe can take longer than the stop threshold
            // without any blackout. This flight is already the recovery baseline.
            HiccupGate bootstrap{};bootstrap.sent_keyframe(1);
            CHECK(bootstrap.step(350000,300001,16003)==HiccupGate::Skip && bootstrap.episodes==0);
            CHECK(bootstrap.step(149000,350001,2713)==HiccupGate::Skip && bootstrap.episodes==0);
            bootstrap.confirm_frame(1);
            CHECK(bootstrap.step(100000,400001,256)==HiccupGate::Publish && bootstrap.episodes==0);
            HiccupGate partial{};
            CHECK(partial.step(420000,1,8000)==HiccupGate::Skip);
            CHECK(partial.step(900000,2,8000)==HiccupGate::Skip);
            CHECK(partial.step(850000,3,6500)==HiccupGate::Keyframe);
            CHECK(partial.step(850000,4,48000)==HiccupGate::Skip && partial.episodes==1);
            partial.sent_keyframe(27);
            partial.confirm_frame(26);partial.confirm_frame(28);
            CHECK(partial.step(50000,5,44000)==HiccupGate::Skip);
            CHECK(partial.step(400000,5,12000)==HiccupGate::Skip && partial.episodes==1);
            partial.confirm_frame(27);
            CHECK(partial.step(160000,5,1000)==HiccupGate::Skip);
            CHECK(partial.step(145000,5,1000)==HiccupGate::Publish);
            CHECK(partial.step(350000,6,9000)==HiccupGate::Skip && partial.episodes==2);
            CHECK(partial.step(0,7,0)==HiccupGate::Keyframe);
            CHECK(partial.step(30000,8,12000)==HiccupGate::Skip);
            CHECK(partial.step(100000,9,0)==HiccupGate::Publish);
            CHECK(g.step(149999,7)==HiccupGate::Publish&&g.step(300000,8)==HiccupGate::Publish&&g.episodes==1);
        }
        {
            // End to end (bench link model): 20 Hz scenes of 5 x 1000 B, 40 ms one way, link frozen 2.5 s.
            // Ungated, every scene sent during the stall arrives in one burst at release. Gated, only those
            // sent in its first 350 ms do, and one keyframe follows as soon as they are delivered.
            for(int gated=0;gated<2;gated++){
                ReliableBacklog b{};HiccupGate g{};
                std::vector<std::pair<uint64_t,uint64_t>> flight;
                const uint64_t freeze0=3000000,freeze1=5500000,lag=40000;
                unsigned burst=0,keyframes=0,sent=0;uint64_t key_at=0;
                for(uint64_t t=0;t<8000000;t+=50000){
                    uint64_t outstanding=0;
                    flight.erase(std::remove_if(flight.begin(),flight.end(),[&](const std::pair<uint64_t,uint64_t> &f){return f.first<=t;}),flight.end());
                    for(const auto &f:flight)outstanding+=f.second;
                    auto act=gated?g.step(b.age_us(outstanding,t),t):HiccupGate::Publish;
                    if(act==HiccupGate::Skip)continue;
                    if(act==HiccupGate::Keyframe){++keyframes;key_at=t;}
                    const uint64_t deliver=(t>=freeze0&&t<freeze1?freeze1:t)+lag;
                    if(t>=freeze0&&t<freeze1)++burst; // delivered together at release
                    ++sent;
                    for(int k=0;k<5;k++){b.sent(1000,t);flight.push_back({deliver,1002});} // Steam adds 2 B framing
                }
                if(gated)CHECK(burst==7&&keyframes==1&&key_at==freeze1+50000&&g.episodes==1&&sent==116);
                else CHECK(burst==50&&sent==160);
            }
        }
        {
            // InputRate: a legitimate 60 Hz guest, including a 1 s lag clump delivered at once, is never
            // dropped or kicked; a flood is soft-dropped first, then kicked (1005).
            InputRate r{};uint64_t t=1000;unsigned drops=0;bool kicked=false;
            for(int i=0;i<600;i++){auto x=r.check(t);if(x==RateResult::Drop)drops++;if(x==RateResult::Kick)kicked=true;t+=16;}
            for(int i=0;i<60;i++){auto x=r.check(t);if(x==RateResult::Drop)drops++;if(x==RateResult::Kick)kicked=true;}
            for(int i=0;i<600;i++){auto x=r.check(t);if(x==RateResult::Drop)drops++;if(x==RateResult::Kick)kicked=true;t+=16;}
            CHECK(!drops&&!kicked);
            InputRate f{};bool saw_drop=false;kicked=false;
            for(int i=0;i<1000&&!kicked;i++){auto x=f.check(5000);if(x==RateResult::Drop)saw_drop=true;if(x==RateResult::Kick)kicked=true;}
            CHECK(saw_drop&&kicked);
            // Sustained 250/s (twice the allowance) is kicked within ~3 s even below the drop-count limit.
            InputRate g{};kicked=false;uint64_t tg=9000,kicked_at=0;
            for(int i=0;i<2000&&!kicked;i++){if(g.check(tg)==RateResult::Kick){kicked=true;kicked_at=tg;}tg+=4;}
            CHECK(kicked&&kicked_at-9000<=4500);
            CHECK(f.check(4999)==RateResult::Kick); // clock going backwards
        }        CHECK(valid_menu_command({1,0,OpenMenu,0,0,0}));
        CHECK(valid_menu_command({1,0,CloseMenu,0,0,0}));
        CHECK(valid_menu_command({31,77,SwapGear,3,2,2}));
        CHECK(!valid_menu_command({1,0,SwapGear,1,0,0}));
        CHECK(!valid_menu_command({1,1,SwapGear,4,0,0}));
        CHECK(valid_menu_command({1,1,SwapGear,11,0,0,25}));
        CHECK(!valid_menu_command({1,1,SwapGear,12,0,0,25}));
        CHECK(!valid_menu_command({1,1,SwapGear,1,3,0}));
        CHECK(!valid_menu_command({1,1,SwapGear,1,0,3}));
        CHECK(!valid_menu_command({1,1,OpenMenu,0,0,0}));
        CHECK(!valid_menu_command({0,0,OpenMenu,0,0,0}));
        // Step 7a: Actor-delta protocol (MissionActorRemovals + upserted MissionActors).
        {
            Receiver dr{};
            Frame kf{1,1,0,0,4,1,1,0,24,32,AllRows,0};
            // New room / keyframe must reject actor_delta == 1 and non-zero removed/upserted counts.
            {Frame bad=kf;bad.actor_delta=1;Receiver t;CHECK(!t.begin(bad,1));}
            {Frame bad=kf;bad.removed_count=1;Receiver t;CHECK(!t.begin(bad,1));}
            {Frame bad=kf;bad.upserted_count=1;Receiver t;CHECK(!t.begin(bad,1));}
            CHECK(dr.begin(kf,1));
            TileRow r0{};r0.number=1;
            for(int y=0;y<Rows;y++){r0.row=uint8_t(y);CHECK(dr.tile(r0,33));}
            Actors ka{};ka.number=1;ka.count=4;
            ka.values[0]={1,1,10,20,0,1,1,0,0,0,0,0,0}; // host seat 0
            ka.values[1]={2,1,30,40,0,1,1,1,0,0,0,0,0}; // guest seat 1
            ka.values[2]={10,1,50,60,0,1,2,0,0,1,0,0,0}; // zombie 10
            ka.values[3]={20,1,70,80,0,1,3,0,0,5,0,0,0}; // prop 20
            CHECK(dr.actors(ka,33)&&!dr.pending&&dr.shown.header.count==4);

            // 1) Zero-change delta frame commits immediately in begin() with zero follow-up packets.
            Frame dz=kf;dz.number=2;dz.changed_rows=0;dz.actor_delta=1;dz.removed_count=0;dz.upserted_count=0;
            CHECK(dr.begin(dz,1)&&!dr.pending&&dr.shown.header.number==2&&dr.shown.header.count==4);
            CHECK(dr.shown.actors[2].id==10&&dr.shown.actors[3].id==20);

            // 2) Delta with 1 removal (id=10), 1 modify (id=2 x=35), 1 insert (id=15) -> count still 4!
            Frame d3=dz;d3.number=3;d3.count=4;d3.removed_count=1;d3.upserted_count=2;
            CHECK(dr.begin(d3,1)&&dr.pending);
            ActorRemovals rm{};rm.number=3;rm.count=1;rm.ids[0]=10;
            // Cannot send upserts before removals complete!
            Actors ua{};ua.number=3;ua.count=2;
            ua.values[0]=ka.values[1];ua.values[0].x=35;
            ua.values[1]={15,2,90,95,0,1,2,0,0,2,0,0,0};
            {Receiver tmp=dr;CHECK(!tmp.actors(ua,33));}
            CHECK(dr.removals(rm)&&dr.pending);
            CHECK(dr.actors(ua,33)&&!dr.pending&&dr.shown.header.number==3&&dr.shown.header.count==4);
            CHECK(dr.shown.actors[0].id==1&&dr.shown.actors[1].id==2&&dr.shown.actors[1].x==35);
            CHECK(dr.shown.actors[2].id==15&&dr.shown.actors[3].id==20);

            // 3) Removal-only delta commits right inside removals() with zero MissionActors packets.
            Frame d4=d3;d4.number=4;d4.count=3;d4.removed_count=1;d4.upserted_count=0;
            CHECK(dr.begin(d4,1)&&dr.pending);
            ActorRemovals rm4{};rm4.number=4;rm4.count=1;rm4.ids[0]=20;
            CHECK(dr.removals(rm4)&&!dr.pending&&dr.shown.header.number==4&&dr.shown.header.count==3);
            CHECK(dr.shown.actors[0].id==1&&dr.shown.actors[1].id==2&&dr.shown.actors[2].id==15);

            // 4) Hostile/malformed delta checks:
            // Forged removal of non-existent id (99) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=2;bad.removed_count=1;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=99;
                CHECK(!tmp.removals(brm));
            }
            // Forged removal of non-existent id (5, strictly less than existing id 15) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=2;bad.removed_count=1;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=5;
                CHECK(!tmp.removals(brm));
            }
            // Removing AND upserting the same id (15) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=3;bad.removed_count=1;bad.upserted_count=1;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=15;CHECK(tmp.removals(brm));
                Actors ba{};ba.number=5;ba.count=1;ba.values[0]={15,3,90,95,0,1,2,0,0,2,0,0,0};
                CHECK(!tmp.actors(ba,33));
            }
            // Unsorted removal ids must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=1;bad.removed_count=2;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=2;brm.ids[0]=15;brm.ids[1]=2;
                CHECK(!tmp.removals(brm));
            }
            // Count mismatch (says count=5 when merge yields 3) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=5;bad.removed_count=0;bad.upserted_count=0;
                CHECK(!tmp.begin(bad,1));
            }
            // Upsert introducing duplicate seat 1 on another id must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=4;bad.removed_count=0;bad.upserted_count=1;
                CHECK(tmp.begin(bad,1));
                Actors ba{};ba.number=5;ba.count=1;ba.values[0]={25,1,30,40,0,1,1,1,0,0,0,0,0};
                CHECK(!tmp.actors(ba,33));
            }
        }
        for(auto t:{Type::MissionTileCol,Type::MissionActorRemovals,Type::MissionFrame,Type::MissionTiles,Type::MissionActors,Type::MissionInput,Type::MissionEnd,
                    Type::Appearance,Type::Resident,Type::CrewEntry,Type::MenuCommand,Type::MenuState,Type::VoteOpen,Type::VoteText,Type::VotePick,Type::VoteMarks,Type::VoteRoll,Type::VoteClose,Type::LobbyRules,Type::StatGain,Type::LivingSeats}){
            uint8_t body[MaxPacketBytes]{};size_t n=encode(buf,t,1,seed,body,body_bytes(t));CHECK(n&&decode(buf,n,p));
            for(bool host:{false,true}){
                Session s;s.begin(host,fp,seed);s.phase=Phase::Ready;memcpy(s.nonce,seed,16);
                CHECK(s.accept(p)==(t!=Type::MissionInput&&host==(t==Type::VotePick||t==Type::MenuCommand))); // MissionInput is unreliable-only since Protocol 24
            }
        }
    }
    {
        using namespace drvote;
        Rules rules{First,60,63,30,6}; CHECK(rules.valid());
        int lo[]={4,0},hi[]={8,1};
        rules.count=2;rules.values[0]=8;rules.values[1]=1;CHECK(rules.matches(2,lo,hi));
        rules.values[0]=3;CHECK(!rules.matches(2,lo,hi));rules.values[0]=4;
        rules.values[2]=1;CHECK(!rules.matches(2,lo,hi));rules.values[2]=0;
        CHECK(!rules.matches(1,lo,hi));rules.count=17;CHECK(!rules.valid());
        for(int i=0;i<256;i++){
            rules={uint8_t(i),10,0,1,0}; CHECK(rules.valid()==(i<=First));
            rules={Timed,uint8_t(i),0,1,0}; CHECK(rules.valid()==(i>=5&&i<=60));
            rules={Timed,10,uint8_t(i),1,0}; CHECK(rules.valid()==(i<64));
            rules={Timed,10,0,uint8_t(i),0}; CHECK(rules.valid()==(i>=1&&i<=30));
            rules={Timed,10,0,1,uint8_t(i)}; CHECK(rules.valid()==(i<=6));
        }
        Open o{5,3,Timed,15,1,7,"Vote"};Marks marks{5,{1,2,-1,-1}};
        Roll r{5,{0,15,17},2,0};CHECK(valid_roll(r,o,marks));
        r.id=4;CHECK(!valid_roll(r,o,marks));r.id=5;
        r.rolls[1]=21;CHECK(!valid_roll(r,o,marks));r.rolls[1]=15;
        r.elapsed_ms=RollDuration;CHECK(valid_roll(r,o,marks));
        r.elapsed_ms++;CHECK(!valid_roll(r,o,marks));r.elapsed_ms=0;
        r.winner=0;CHECK(!valid_roll(r,o,marks));r.winner=1;CHECK(!valid_roll(r,o,marks));r.winner=2;
        marks.picks[2]=1;CHECK(!valid_roll(r,o,marks));marks.picks[2]=-1;
        o.mode=Host;CHECK(!valid_roll(r,o,marks));o.mode=First;CHECK(!valid_roll(r,o,marks));
        uint8_t rolls[8];int samples[]={7,15,15,3,9},k=0;
        CHECK(roll_off(11,rolls,[&]{return samples[k++];})==3&&k==5&&rolls[2]==0);
        Ballot empty;empty.count=3;empty.members=3;CHECK(empty.result(100)==0);
        Ballot b;b.members=7;b.count=3;b.deadline=10000;
        CHECK(!b.pick(3,0));CHECK(!b.pick(0,3));CHECK(b.result(9999)==-1);
        CHECK(b.pick(0,2)&&b.pick(1,1));CHECK(b.result(10000)==Ballot::Tie&&b.tie_mask()==6);CHECK(b.pick(2,1));CHECK(b.result(100)==-1);CHECK(b.result(10000)==1);
        CHECK(b.pick(1,2)&&b.pick(2,2)&&b.result(100)==2);
        b.mode=Host;CHECK(!b.pick(1,2));CHECK(b.result(0)==2);
        b.mode=First;CHECK(b.result(0)==2);
        Ballot four;four.members=15;four.count=2;four.deadline=10000;
        for(int seat:{0,1,3})CHECK(four.pick(seat,1));
        CHECK(four.picks[2]==-1&&four.result(100)==-1);
        CHECK(four.pick(2,1)&&four.result(100)==1);
        char badText[]={'a',0,'b',0};CHECK(!plain(badText));CHECK(plain("Food\nfound"));CHECK(!plain("bad\ttext"));
    }
    {
        using namespace drmission;
        TerrainCache cache;
        auto announce=[&](uint8_t room){return cache.head({12,room,80,48,1,1,0});};
        CHECK(announce(1)&&announce(2));
        TerrainLinks table{};
        table.epoch=12;table.room=1;table.count=2;
        table.entries[0]={3,4,5,6,2,1,1};
        table.entries[1]={6,4,5,7,2,0,1};
        auto sign=[](TerrainLinks &t){t.digest=terrain_links_digest(t);};
        auto bad=[&](TerrainLinks t){sign(t);return !cache.accept_links(t);};
        sign(table);
        CHECK(cache.accept_links(table));
        CHECK(cache.link(1,3,4,table.digest)&&!cache.link(1,3,5,table.digest));
        CHECK(!cache.link(1,3,4,0)&&!cache.link(1,3,4,table.digest^1));
        auto wrong=table;++wrong.epoch;++wrong.entries[0].destination;sign(wrong);
        CHECK(cache.accept_links(wrong)&&cache.link(1,3,4,table.digest)&&!cache.link(1,3,4,wrong.digest));
        wrong=table;--wrong.epoch;sign(wrong);CHECK(cache.accept_links(wrong));
        auto corrupt=table;corrupt.digest^=1;CHECK(!cache.accept_links(corrupt));
        corrupt=table;corrupt.epoch=0;CHECK(bad(corrupt));
        corrupt=table;corrupt.count=TerrainLinkCap+1;CHECK(bad(corrupt));
        corrupt=table;corrupt.room=TerrainRooms;CHECK(bad(corrupt));
        corrupt=table;corrupt.room=3;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[2].column=1;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[1]=corrupt.entries[0];CHECK(bad(corrupt));
        corrupt=table;std::swap(corrupt.entries[0],corrupt.entries[1]);CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[1].column=80;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[1].row=48;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].entry_column=80;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].entry_row=48;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].entry_column=corrupt.entries[0].entry_row=0;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].facing=4;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].destination=TerrainRooms;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].destination=1;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].destination=3;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].resolved=0;CHECK(bad(corrupt));
        corrupt=table;corrupt.entries[0].resolved=2;CHECK(bad(corrupt));
        cache.rooms[1].links.entries[0].resolved=0;CHECK(!cache.link(1,3,4,table.digest));
        CHECK(cache.accept_links(table));
        auto updated=table;++updated.entries[0].entry_row;sign(updated);
        CHECK(cache.accept_links(updated)&&!cache.link(1,3,4,table.digest)&&cache.link(1,3,4,updated.digest));
        auto maximum=table;maximum.count=TerrainLinkCap;
        for(unsigned i=0;i<maximum.count;++i)maximum.entries[i]={uint16_t(i),4,5,6,2,1,1};
        sign(maximum);CHECK(cache.accept_links(maximum));
        CHECK(announce(TerrainRooms-1));
        auto final_room=table;final_room.entries[0].destination=TerrainRooms-1;sign(final_room);
        CHECK(cache.accept_links(final_room)&&cache.link(1,3,4,final_room.digest));
        cache.reset(0);CHECK(cache.accept_links(table)&&!cache.link(1,3,4,table.digest));

        uint8_t bytes[MaxPacketBytes]{},fp[32]{},nonce[16]{1};
        Session guest{},host{};guest.begin(false,fp,nonce);host.begin(true,fp,nonce);
        guest.phase=host.phase=Phase::Ready;memcpy(guest.nonce,nonce,16);memcpy(host.nonce,nonce,16);
        Packet packet{};
        const auto size=encode(bytes,Type::TerrainLinks,1,nonce,&table,sizeof(table));
        CHECK(size==HeaderBytes+sizeof(table)&&decode(bytes,size,packet)&&packet.stream==2);
        CHECK(!host.accept(packet)&&guest.accept(packet)&&!guest.accept(packet));
        CHECK(!decode(bytes,size-1,packet));
        bytes[4]=27;CHECK(!decode(bytes,size,packet));bytes[4]=Version;
        bytes[5]=0;CHECK(!decode(bytes,size,packet));
    }
    {
        using namespace drmission;
        Frame f{};f.epoch=4;f.number=90;f.room=1;f.seat=1;f.links_digest=123;
        f.door_count=1;f.doors[0]={10,12,1,DoorEnterable};
        const DoorIntent door{7,9,10,12,1};
        TerrainCache cache;cache.epoch=4;cache.rooms[2].complete=true;
        auto &links=cache.rooms[1].links;links.digest=f.links_digest;links.count=1;
        links.entries[0]={10,12,2,3,2,1,1};
        CHECK(speculative_link(cache,f,door,true).link==links.entries);
        CHECK(!speculative_link(cache,f,door,false).link && speculative_link(cache,f,door,false).reason==DoorFallback::HostBlocked);
        f.doors[0].flags=0;CHECK(!speculative_link(cache,f,door,true).link);f.doors[0].flags=DoorEnterable;
        cache.rooms[2].complete=false;CHECK(!speculative_link(cache,f,door,true).link);cache.rooms[2].complete=true;
        links.entries[0].resolved=0;CHECK(!speculative_link(cache,f,door,true).link);links.entries[0].resolved=1;
        links.entries[0].facing=2;CHECK(!speculative_link(cache,f,door,true).link);links.entries[0].facing=1;
        ++f.links_digest;CHECK(!speculative_link(cache,f,door,true).link);--f.links_digest;
        ++f.epoch;CHECK(!speculative_link(cache,f,door,true).link);--f.epoch;
        SpeculativeRoom lease{};
        CHECK(!lease.start(f,door,links.entries[0],0,10000,127,0));
        CHECK(lease.start(f,door,links.entries[0],80,10000,127,0));
        CHECK(lease.active()&&lease.waiting()&&!lease.start(f,door,links.entries[0],81,20000,127,0)&&lease.seq==80);
        CHECK(!lease.proof_matches(0)&&!lease.proof_matches(122)&&lease.proof_matches(123));
        PlayerMotion m{};m.epoch=4;m.frame=90;m.room=1;m.mask=2;m.own.flags=OwnPresent;
        m.input_ack=82;m.own.x=130;m.own.y=198;
        CHECK(lease.observe(m,1,60000)==DoorDecision::Wait);
        m.input_ack=83;m.mask=1;CHECK(lease.observe(m,1,60000)==DoorDecision::Wait);m.mask=2;
        CHECK(lease.observe(m,1,60000)==DoorDecision::Refused);
        m.own.x=145;CHECK(lease.observe(m,1,70000)==DoorDecision::Wait);
        CHECK(!lease.expired(309999) && lease.expired(310000));
        CHECK(lease.observe(m,1,310000)==DoorDecision::Timeout);
        m.room=2;CHECK(lease.observe(m,1,70000)==DoorDecision::Wait);
        m.frame=91;m.room=3;CHECK(lease.observe(m,1,70000)==DoorDecision::OtherRoom);
        m.epoch=5;m.room=2;CHECK(lease.observe(m,1,70000)==DoorDecision::Wait);
        m.epoch=4;CHECK(lease.observe(m,1,70000)==DoorDecision::Confirm);
        CHECK(!lease.waiting()&&!lease.expired(310000)&&lease.confirmed_frame==91);
        Actor a{};a.id=7;a.generation=9;a.seat=1;a.room=2;
        CHECK(lease.matches(f,a));++a.generation;CHECK(!lease.matches(f,a));
        int restores=0;
        lease.cancel(true,[&]{++restores;});
        CHECK(!lease.active() && restores==0);
        CHECK(lease.start(f,door,links.entries[0],81,10000,127,0));
        lease.cancel(true,[&]{++restores;});
        CHECK(!lease.active() && restores==1 && lease.observe(m,1,80000)==DoorDecision::Wait);
        CHECK(lease.start(f,door,links.entries[0],82,10000,127,0));
        lease.cancel(false,[&]{++restores;});
        CHECK(!lease.active() && restores==1);
    }
    {
        // Protocol 27 location terrain: encode, stream to the cache, rebuild the host's window, keep it current.
        using namespace drmission;
        const uint16_t W=90,H=70;const int sprites=4000;
        std::vector<TerrainCell> cells(size_t(W)*H);
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){
            auto &c=cells[size_t(y)*W+x];c={};
            c.sprite[0]=uint16_t(10+((x/7+y/5)%9));
            if(x%13==0)c.sprite[2]=uint16_t(300+y%4);
            c.solid=(x==0||y==0||x==W-1||y==H-1||(x==40&&y%10))?1:0;
        }
        TerrainEncoded enc{};
        CHECK(encode_terrain(7,3,W,H,cells,enc)&&enc.head.cells==enc.dict.size()&&enc.head.runs==enc.runs.size());
        {uint32_t total=0;for(auto &r:enc.runs)total+=r.length;CHECK(total==uint32_t(W)*H&&enc.runs.size()<cells.size()/2);}
        CHECK(!encode_terrain(0,3,W,H,cells,enc)&&!encode_terrain(7,200,W,H,cells,enc)&&!encode_terrain(7,3,W,H+1,cells,enc));
        CHECK(!encode_terrain(7,3,513,1,std::vector<TerrainCell>(513),enc));
        CHECK(encode_terrain(7,3,W,H,cells,enc));
        auto dict_batch=[&](size_t first){TerrainDict d{};d.epoch=enc.head.epoch;d.room=enc.head.room;d.first=uint16_t(first);
            d.count=uint8_t(std::min<size_t>(TerrainDictBatch,enc.dict.size()-first));
            for(unsigned i=0;i<d.count;++i)d.cells[i]=enc.dict[first+i];return d;};
        auto run_batch=[&](size_t first){TerrainRuns u{};u.epoch=enc.head.epoch;u.room=enc.head.room;u.first=uint32_t(first);
            u.count=uint8_t(std::min<size_t>(TerrainRunBatch,enc.runs.size()-first));
            for(unsigned i=0;i<u.count;++i)u.runs[i]=enc.runs[first+i];return u;};
        auto load=[&](TerrainCache &c)->bool{
            if(!c.head(enc.head))return false;
            for(size_t i=0;i<enc.dict.size();i+=TerrainDictBatch)if(!c.dict(dict_batch(i),sprites))return false;
            for(size_t i=0;i<enc.runs.size();i+=TerrainRunBatch)if(!c.runs(run_batch(i)))return false;
            return true;};
        static TerrainCache cache;cache.reset(0);
        CHECK(load(cache)&&cache.ready(3)&&cache.completed==1&&cache.epoch==7&&!cache.ready(4));
        CHECK(cache.solid_at(3,8.f,8.f)==1&&cache.solid_at(3,20.f*16+3,30.f*16+9)==0&&cache.solid_at(3,-1.f,0.f)==-1&&cache.solid_at(4,8.f,8.f)==-1);
        // The window the host would publish at (left, top): cells inside the room, zero outside.
        static TileRow expect[Rows],got[Rows];
        auto host_window=[&](int16_t left,int16_t top){
            for(int y=0;y<Rows;++y){expect[y]=TileRow{};expect[y].row=uint8_t(y);
                for(int x=0;x<Columns;++x){const int tx=left+x,ty=top+y;if(tx>=W||ty>=H)continue;
                    const auto &c=cells[size_t(ty)*W+tx];memcpy(expect[y].sprite[x],c.sprite,sizeof(c.sprite));
                    if(c.solid)expect[y].solid|=uint64_t(1)<<x;}}};
        host_window(20,7);
        CHECK(cache.window(3,W,H,20,7,got)&&window_digest(3,W,H,20,7,got)==window_digest(3,W,H,20,7,expect));
        CHECK(window_digest(3,W,H,20,7,got)!=window_digest(3,W,H,21,7,got)&&window_digest(3,W,H,20,7,got)!=window_digest(2,W,H,20,7,got));
        CHECK(!cache.window(3,W,H,int16_t(W-Columns+1),0,got)&&!cache.window(3,W,H,-1,0,got)&&!cache.window(3,W,uint16_t(H+1),0,0,got)&&!cache.window(4,W,H,0,0,got));
        // One changed tile changes the digest; a committed scene writes it back so the next window matches the host again.
        host_window(20,7);expect[5].sprite[6][1]=777;expect[5].solid|=uint64_t(1)<<6;
        CHECK(cache.window(3,W,H,20,7,got)&&window_digest(3,W,H,20,7,got)!=window_digest(3,W,H,20,7,expect));
        {static Scene sc;sc={};sc.header.epoch=7;sc.header.room=3;sc.header.left=20;sc.header.top=7;sc.header.room_columns=W;sc.header.room_rows=H;
         for(int y=0;y<Rows;++y)sc.tiles[y]=expect[y];
         sc.tiles[9].sprite[2][0]=UnknownTileSprite;                    // unknown tiles are never written back
         cache.write_back(sc.header,sc.tiles);
         CHECK(cache.window(3,W,H,20,7,got)&&window_digest(3,W,H,20,7,got)==window_digest(3,W,H,20,7,expect));
         CHECK(cache.solid_at(3,(26*16)+8.f,(12*16)+8.f)==1);
         sc.header.epoch=8;sc.tiles[5].sprite[6][1]=778;cache.write_back(sc.header,sc.tiles);
         CHECK(cache.window(3,W,H,20,7,got)&&got[5].sprite[6][1]==777);}
        // Hostile and out-of-order records.
        {TerrainCache c;c.reset(0);
         CHECK(c.dict(dict_batch(0),sprites)&&!c.ready(3));                      // no head yet: another location's record, dropped
         CHECK(c.head(enc.head));
         CHECK(!c.runs(run_batch(0)));                                          // runs before the dictionary
         CHECK(!c.dict(dict_batch(TerrainDictBatch),sprites));                   // dictionary out of order
         {auto d=dict_batch(0);d.cells[0].solid=2;CHECK(!c.dict(d,sprites));}
         {auto d=dict_batch(0);d.cells[0].sprite[4]=uint16_t(sprites);CHECK(!c.dict(d,sprites));}
         {auto d=dict_batch(0);d.count=0;CHECK(!c.dict(d,sprites));d.count=TerrainDictBatch+1;CHECK(!c.dict(d,sprites));}
         CHECK(enc.dict.size()%TerrainDictBatch&&enc.runs.size()%TerrainRunBatch);   // both end in a partial batch
         for(size_t i=0;i<enc.dict.size();i+=TerrainDictBatch){auto d=dict_batch(i);   // unused slots must be zero
             if(d.count<TerrainDictBatch){auto bad=d;bad.cells[d.count].sprite[0]=1;CHECK(!c.dict(bad,sprites));}CHECK(c.dict(d,sprites));}
         CHECK(!c.dict(dict_batch(0),sprites));                                 // dictionary already complete
         {auto u=run_batch(0);u.runs[0].length=0;CHECK(!c.runs(u));}
         {auto u=run_batch(0);u.runs[0].cell=uint16_t(enc.dict.size());CHECK(!c.runs(u));}
         if(enc.runs.size()>TerrainRunBatch)CHECK(!c.runs(run_batch(TerrainRunBatch)));
         {TerrainHead h=enc.head;h.epoch=6;CHECK(c.head(h)&&c.epoch==7);}       // older location: dropped harmlessly
         {TerrainRuns u=run_batch(0);u.epoch=6;CHECK(c.runs(u));}
         {TerrainRuns u=run_batch(0);u.epoch=9;CHECK(c.runs(u)&&c.epoch==7&&!c.ready(3));} // newer epoch before its head: dropped
         for(size_t i=0;i<enc.runs.size();i+=TerrainRunBatch){auto u=run_batch(i);
             if(u.count<TerrainRunBatch){auto bad=u;bad.runs[u.count].length=1;CHECK(!c.runs(bad));}CHECK(c.runs(u));}
         CHECK(c.ready(3));
         CHECK(c.runs(run_batch(0))&&c.ready(3)&&c.completed==1);             // room complete: nothing changes
        }
        {TerrainCache c;c.reset(0);TerrainHead h=enc.head;h.digest^=1;CHECK(c.head(h));
         for(size_t i=0;i<enc.dict.size();i+=TerrainDictBatch)CHECK(c.dict(dict_batch(i),sprites));
         bool ok=true;for(size_t i=0;i<enc.runs.size();i+=TerrainRunBatch)ok=c.runs(run_batch(i));
         CHECK(!ok&&!c.ready(3));}                                              // wrong digest never completes
        {TerrainCache c;c.reset(0);TerrainHead h=enc.head;
         h.width=0;CHECK(!c.head(h));h=enc.head;h.height=513;CHECK(!c.head(h));h=enc.head;h.cells=0;CHECK(!c.head(h));
         h=enc.head;h.runs=uint32_t(W)*H+1;CHECK(!c.head(h));h=enc.head;h.room=TerrainRooms;CHECK(!c.head(h));}
        {TerrainCache c;c.reset(0);CHECK(load(c));TerrainHead h=enc.head;h.epoch=8;CHECK(c.head(h)&&c.epoch==8&&!c.ready(3)&&c.completed==0);}
        {TerrainCache c;c.reset(7);c.tiles=TerrainCacheTiles-10;CHECK(c.head(enc.head)&&!c.rooms[3].loading);  // over the cap: stays uncached
         CHECK(c.dict(dict_batch(0),sprites)&&!c.ready(3));}
        // Stream 2: host to guest only, its own sequence, never mixed with stream 0.
        uint8_t base[16]={9,8,7};Session host{},guest{};host.host=true;
        guest.phase=host.phase=Phase::Ready;memcpy(guest.nonce,base,16);memcpy(host.nonce,base,16);
        static uint8_t bytes[MaxPacketBytes];Packet packet{};
        auto n=encode(bytes,Type::TerrainHead,1,base,&enc.head,sizeof(enc.head));
        CHECK(n&&bytes[5]==2&&decode(bytes,n,packet)&&packet.stream==2&&guest.accept(packet)&&guest.rx2==1&&guest.rx==0);
        CHECK(!guest.accept(packet));                                          // replay
        CHECK(!host.accept(packet));                                           // guests never send terrain
        {auto d=dict_batch(0);n=encode(bytes,Type::TerrainDict,3,base,&d,sizeof(d));CHECK(decode(bytes,n,packet)&&!guest.accept(packet));
         n=encode(bytes,Type::TerrainDict,2,base,&d,sizeof(d));CHECK(decode(bytes,n,packet)&&guest.accept(packet));
         bytes[5]=0;CHECK(!decode(bytes,n,packet));
         CHECK(!encode(bytes,Type::TerrainDict,4,base,&d,sizeof(d)-1));}
        {auto u=run_batch(0);n=encode(bytes,Type::TerrainRuns,3,base,&u,sizeof(u));bytes[16]^=1;CHECK(decode(bytes,n,packet)&&!guest.accept(packet));}
        {Packet forged=packet;forged.stream=0;CHECK(!guest.accept(forged));}
        {Session early=guest;early.phase=Phase::AwaitReady;auto u=run_batch(0);n=encode(bytes,Type::TerrainRuns,3,base,&u,sizeof(u));
         CHECK(decode(bytes,n,packet)&&!early.accept(packet));}
        n=encode(bytes,Type::Ping,1,base,"\0\0\0\0\0\0\0\0",8);
        if(n){bytes[5]=2;CHECK(!decode(bytes,n,packet));}
    }
    printf("PASS: %d protocol/access/content/mission/vote checks; 100000 malformed packets; 10000 structured hostile payloads\n",checks);return 0;
}
