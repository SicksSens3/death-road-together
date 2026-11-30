#include "../src/online/protocol.h"
#include "../src/online/content.h"
#include "../src/online/particle_frames.h"
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
using namespace drnet;
static int checks;
#define CHECK(x) do{checks++;if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(){
    {
        particles::ParticleFrames frames;
        Particles p{};p.frame=1;p.parts=1;p.count=1;p.recs[0].sprite=7;
        CHECK(frames.accept(p)&&frames.shown.size()==1);
        p.frame=2;p.parts=2;p.recs[0].sprite=9;
        CHECK(frames.accept(p)&&frames.shown[0].sprite==7);
        CHECK(!frames.accept(p)&&frames.pending.size()==1);
        p.part=1;p.parts=3;CHECK(!frames.accept(p));
        p.parts=2;p.recs[0].sprite=11;
        CHECK(frames.accept(p)&&frames.shown.size()==2&&frames.shown[0].sprite==9&&frames.shown[1].sprite==11);
        CHECK(!frames.accept(p)&&frames.pending.empty());
        p.frame=3;CHECK(!frames.accept(p));p.part=0;CHECK(frames.accept(p));
        p.frame=4;p.parts=1;p.count=0;CHECK(frames.accept(p)&&frames.shown.empty());
        p.frame=3;CHECK(frames.accept(p)&&frames.shown.empty());
        p.frame=5;p.parts=14;p.count=36;
        for(unsigned i=0;i<14;++i){p.part=uint8_t(i);CHECK(frames.accept(p));}
        CHECK(frames.shown.size()==504&&frames.pending.empty());
    }
    Access a;CHECK(a.parse(""));CHECK(!a.contains(76561198000000001ull));
    CHECK(a.parse("76561198000000001, 76561198000000002"));CHECK(a.count==2);
    CHECK(authorized(a,76561198000000009ull,76561198000000001ull,true,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,false,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,true,false,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,true,true,false));
    CHECK(!authorized(a,76561198000000001ull,76561198000000001ull,true,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000003ull,true,true,true));
    for(auto s:{"1","0","-1","76561198000000001x","18446744073709551616","76561198000000001,","76561198000000001,76561198000000001"})CHECK(!a.parse(s));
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
        uint8_t wire[SeatBytes];Seat slot{76561198000000010ull+unsigned(i),pick},copy{};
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
    Rate r;for(int i=0;i<60;i++)CHECK(r.take(1000));CHECK(!r.take(1000));CHECK(r.take(1034));CHECK(!r.take(1033));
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
        auto bad_room=f;bad_room.room_columns=0;CHECK(!r.begin(bad_room,1));
        bad_room=f;bad_room.room_rows=513;CHECK(!r.begin(bad_room,1));
        CHECK(!r.begin(f,2));CHECK(r.begin(f,1));CHECK(!r.begin(f,1));
        row.sprite[0][0]=33;CHECK(!r.tile(row,33));row.sprite[0][0]=32;
        for(int y=0;y<Rows;y++){row.row=y;CHECK(r.tile(row,33));}
        Actors batch{};batch.number=1;batch.count=2;
        batch.values[0]={1,1,10,20,0,0,1,0,0,0,0,0,0};
        batch.values[1]={2,1,30,40,0,1,1,1,1,0,0,0,0};
        CHECK(r.actors(batch,33));CHECK(r.shown.header.number==1);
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
        CHECK(valid_input({1,-127,127,8}));CHECK(!valid_input({0,0,0,1}));
        CHECK(valid_input({1,0,0,1,3600}));CHECK(!valid_input({1,0,0,1,3601}));
        CHECK(valid_input({1,0,0,0,0,-5}));CHECK(valid_input({1,0,0,0,0,5}));
        CHECK(!valid_input({1,0,0,0,0,-6}));CHECK(!valid_input({1,0,0,0,0,6}));
        CHECK(!valid_input({1,-128,5,0}));CHECK(!valid_input({1,1,1,16}));
        CHECK(valid_menu_command({1,0,OpenMenu,0,0,0}));
        CHECK(valid_menu_command({1,0,CarMenu,3,0,0}));CHECK(!valid_menu_command({1,0,CarMenu,4,0,0}));CHECK(!valid_menu_command({1,1,CarMenu,0,0,0}));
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
        for(auto t:{Type::MissionFrame,Type::MissionTiles,Type::MissionActors,Type::MissionInput,Type::MissionEnd,
                    Type::Appearance,Type::Resident,Type::CrewEntry,Type::MenuCommand,Type::MenuState,Type::VoteOpen,Type::VoteText,Type::VotePick,Type::VoteMarks,Type::VoteClose,Type::LobbyRules,Type::StatGain,Type::LivingSeats}){
            uint8_t body[MaxPacketBytes]{};size_t n=encode(buf,t,1,seed,body,body_bytes(t));CHECK(n&&decode(buf,n,p));
            for(bool host:{false,true}){
                Session s;s.begin(host,fp,seed);s.phase=Phase::Ready;memcpy(s.nonce,seed,16);
                CHECK(s.accept(p)==(host==(t==Type::MissionInput||t==Type::VotePick||t==Type::MenuCommand)));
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
        Ballot b;b.members=7;b.count=3;b.deadline=10000;
        CHECK(!b.pick(3,0));CHECK(!b.pick(0,3));CHECK(b.result(9999)==-1);
        CHECK(b.pick(0,2)&&b.pick(1,1));CHECK(b.result(10000)==Ballot::Tie);CHECK(b.tie_mask()==6);
        CHECK(b.pick(2,1));CHECK(b.result(100)==-1);CHECK(b.result(10000)==1);
        CHECK(b.pick(1,2)&&b.pick(2,2)&&b.result(100)==2);
        b.mode=Host;CHECK(!b.pick(1,2));CHECK(b.result(0)==2);
        b.mode=First;CHECK(b.result(0)==2);
        Ballot four;four.members=15;four.count=2;four.deadline=10000;
        for(int seat:{0,1,3})CHECK(four.pick(seat,1));
        CHECK(four.picks[2]==-1&&four.result(100)==-1);
        CHECK(four.pick(2,1)&&four.result(100)==1);
        Ballot none;none.members=3;none.count=2;none.deadline=10;CHECK(none.result(10)==0);
        Ballot split;split.members=15;split.count=4;split.deadline=10000;
        for(int seat=0;seat<4;seat++)CHECK(split.pick(seat,seat));
        CHECK(split.result(100)==-1);CHECK(split.result(10000)==Ballot::Tie);CHECK(split.tie_mask()==15);
        {   // the roll-off: the highest roll wins; a tie at the top rolls again among those only
            uint8_t rolls[8];int seq[]={7,15,15,3,9},k=0;
            CHECK(roll_off(0b1011,rolls,[&]{return seq[k++];})==3&&rolls[1]==3&&rolls[3]==9&&rolls[0]==7&&rolls[2]==0&&k==5);
            k=0;int one[]={20};CHECK(roll_off(0b100,rolls,[&]{return one[k++];})==2);
            unsigned seen=0;for(int i=0;i<2000;i++){int w=roll_off(0b11,rolls,[]{return rand()%20+1;});CHECK(w==0||w==1);seen|=1u<<w;CHECK(rolls[w]>rolls[1-w]);}
            CHECK(seen==3);
        }
        CHECK(body_bytes(Type::Sound)==160&&type_valid(Type::Sound)&&body_bytes(Type::Light)==0xb0&&type_valid(Type::Light)&&body_bytes(Type::ReadyUp)==1&&body_bytes(Type::ReadyState)==2&&body_bytes(Type::Particles)==656&&body_bytes(Type::World)==668&&type_valid(Type::World)&&!type_valid(Type(int(Type::World)+1)));
        char badText[]={'a',0,'b',0};CHECK(!plain(badText));CHECK(plain("Food\nfound"));CHECK(!plain("bad\ttext"));
    }
    printf("PASS: %d protocol/access/content/mission/vote checks; 100000 malformed packets; 10000 structured hostile payloads\n",checks);return 0;
}
