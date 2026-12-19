#include <array>
#include "../src/online/protocol.h"
#include "../src/online/outcome.h"
#include "../src/online/story.h"
#include "../src/online/notebook.h"
#include "../src/online/campaign.h"
#include "../src/online/team_result.h"
#include "../src/online/locked_characters.h"
#include "../src/online/fair_play.h"
#include "../src/online/join_details.h"
#include "../src/online/light_governor.h"
#include "../src/online/trunk_layout.h"
#include "../src/online/content.h"
#include "../src/online/own_prediction.h"
#include "../src/online/action_feedback.h"
#include "../src/online/speculative_room.h"
#include "../src/online/room_wait.h"
#include "../src/online/road_bench_gate.h"
#include "../src/online/local_presentation.h"
#include "../src/online/remote_interpolation.h"
#include "../src/online/hiccup.h"
#include "../src/online/line_vary.h"
#include "../src/online/invite_code_format.h"
#include "../src/online/private_status.h"
#include "../src/online/release_tag.h"
#include "../src/online/title_exit.h"
#include "../src/online/vote_paint_math.h"
#include "../src/online/vote_splat_sfx.h"
#include <limits>
#define DRTC_RESIDENT_TILE_UNIT_TEST 1
#include "../src/online/resident_room_study.h"
#undef DRTC_RESIDENT_TILE_UNIT_TEST
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include <vector>
#include <string>
constexpr uint64_t fixture_id(unsigned seat){return (uint64_t(1)<<56) | (uint64_t(1)<<52) | (uint64_t(1)<<32) | seat;}
using namespace drnet;
static int checks;
#define CHECK(x) do{checks++;if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(int argc,char **argv){
    {
        using namespace drnotes;
        {
            drnet::Character src{};
            strcpy(src.name,"Horse");src.special=34;src.rare=1;src.hasEvent=1;src.gear[0]=3;
            drmission::CrewEntry member{};member.slots=2;member.health=3;
            memcpy(member.look,&src,sizeof(member.look));
            auto portrait=drmission::crew_look(member);
            CHECK(portrait.special==34&&portrait.rare&&portrait.slots==2&&portrait.health==3);
            CHECK(!portrait.hasEvent&&!portrait.gear[0]&&drnet::valid_character(portrait));
            member.slots=0;member.health=255;
            portrait=drmission::crew_look(member);
            CHECK(portrait.slots==1&&portrait.health==64);
            drroad::Hud hud{};memcpy(hud.special_look,&src.female,sizeof(hud.special_look));
            auto walker=drroad::road_special_look(hud);
            CHECK(walker.special==34&&walker.rare&&walker.slots&&walker.health&&!walker.hasEvent);
            src.special=0;src.specialHead=34;memcpy(member.look,&src,sizeof(member.look));
            CHECK(!drmission::crew_look(member).rare);
            memcpy(hud.special_look,&src.female,sizeof(hud.special_look));
            CHECK(!drroad::road_special_look(hud).rare);
        }
        const Key mona{11,200},sam{11,201};
        Roster empty{},one{},moved{},reused{};
        CHECK(failed(mona,mona,false,false));
        CHECK(!failed(mona,sam,false,false));
        CHECK(!failed(mona,mona,true,false));
        CHECK(!failed(mona,mona,false,true));
        CHECK(!failed({},{},false,false));
        one.members[0]=mona;moved.members[5]=mona;reused.members[0]=sam;
        const Person regular{},rare{false,true,false,63},animal{true,true,false,63},known{false,false,true,63};
        CHECK(confirm(mona,empty,one,regular,Kind::Rescue,true,true,false)==Kind::Rescue);
        CHECK(confirm(mona,empty,one,regular,Kind::None,true,true,false)==Kind::None);
        CHECK(confirm(mona,empty,empty,regular,Kind::Hire,true,true,false)==Kind::None);
        CHECK(confirm(mona,empty,reused,regular,Kind::Road,true,true,false)==Kind::None);
        CHECK(confirm(mona,one,moved,regular,Kind::Road,true,true,false)==Kind::None);
        CHECK(confirm(mona,one,empty,regular,Kind::None,true,false,true)==Kind::Leave);
        CHECK(confirm(mona,one,empty,regular,Kind::None,false,false,true)==Kind::None);
        CHECK(confirm(mona,one,empty,regular,Kind::None,true,false,false)==Kind::None);
        CHECK(confirm(mona,empty,one,regular,Kind::Hire,true,false,false)==Kind::None);
        CHECK(joined(Kind::Hire,animal)==Kind::Animal);
        CHECK(joined(Kind::Road,known)==Kind::Familiar);
        CHECK(joined(Kind::Rescue,rare)==Kind::Special);
        unsigned roll=0;
        auto draw=[&](unsigned bound){return roll%bound;};
        for(auto who:{animal,rare,known})CHECK(group(Kind::Leave,who,draw)==6);
        const Kind eligible[]={Kind::Rescue,Kind::Road,Kind::Hire,Kind::Leave};
        for(int t=0;t<6;t++)for(int c=0;c<4;c++){
            Person who{false,false,false,1u<<t};
            CHECK(group(eligible[c],who,draw)==8+4*t+c);
            roll=t;who.traits=63;
            CHECK(group(eligible[c],who,draw)==8+4*t+c);
        }
        drjournal::Page p{};
        {
            auto lookup=[](unsigned id){return rare_set(0,id,0,0,"","");};
            CHECK(!lookup(0)&&!lookup(50)&&!lookup(75)&&!lookup(125));
            CHECK(!lookup(116)&&!lookup(120)&&!lookup(167));
            CHECK(lookup(36)&&lookup(36)==lookup(37));
            CHECK(lookup(62)&&lookup(62)==lookup(63)&&lookup(63)==lookup(64));
            CHECK(lookup(115)&&!strcmp(lookup(115)->key,"liver"));
            CHECK(lookup(119)&&!strcmp(lookup(119)->key,"mandible"));
            CHECK(lookup(124)&&!strcmp(lookup(124)->key,"omentum"));
            CHECK(rare_set(0,0,0,124,"Programmer","Gourmand")==lookup(124));
            CHECK(rare_set(0,0,87,0,"Skeleton Queen","One Foot in Grave")==lookup(87));
            CHECK(!rare_set(0,0,87,124,"",""));
            CHECK(!rare_set(0,0,87|0x4000,0,"Skeleton Queen","One Foot in Grave"));
            CHECK(!rare_set(0,0,0,0,"Programmer","Gourmand"));
            unsigned total=0,large=0;
            for(const auto &set:rareSets){
                CHECK(lookup(set.row)==&set);
                CHECK(!rare_set(1,set.row,0,0,"",""));
                CHECK(set.count==10||set.count==20);
                large+=set.count==20;
                const Person named{false,true,false,63,&set};
                for(auto route:{Kind::Rescue,Kind::Road,Kind::Hire,Kind::Familiar,Kind::None})
                    CHECK(confirm(mona,empty,one,named,route,true,true,false)==Kind::Special);
                for(auto kind:{Kind::Special,Kind::Leave})for(roll=0;roll<set.count;roll++){
                    unsigned bound=0,calls=0;
                    auto pick=[&](unsigned n){++calls;bound=n;return roll%n;};
                    CHECK(compose(p,kind,named,"Roadside","Real Name",pick));
                    CHECK(bound==set.count&&calls==1);
                    const auto *expected=(kind==Kind::Leave?set.leaving:set.joining)[roll];
                    CHECK(expected&&expected[0]&&!strcmp(p.text,expected));
                    CHECK(!strcmp(p.result.choice,kind==Kind::Leave?"Real Name left the group":"Real Name joined the group"));
                    p.id=p.result.id=42;
                    drjournal::Replay sender{};sender.begin(9,&p,1,0);
                    drjournal::HistoryChunk part{};drjournal::Reader copy{};
                    CHECK(sender.make(p,part)&&copy.accept(part,9)&&copy.complete());
                    CHECK(!strcmp(copy.page.text,expected)&&outcome_page(copy.page));
                    ++total;
                }
            }
            CHECK(total==940&&large==9);
            roll=0;
            CHECK(compose(p,Kind::Special,rare,"Event","Horse",draw)&&!strcmp(p.text,lines[3][0]));
            CHECK(compose(p,Kind::Leave,rare,"Event","Horse",draw)&&!strcmp(p.text,lines[6][0]));
            CHECK(compose(p,Kind::Failed,{false,true,false,0,lookup(34)},"Event","",draw));
            CHECK(!strcmp(p.text,lines[7][0]));
        }
        for(unsigned k=0;k<8;k++)for(roll=0;roll<10;roll++){
            CHECK(compose(p,Kind(k),regular,"Sewer Rescue","Mona",draw));
            CHECK(!strcmp(p.text,lines[k][roll]));
            p.id=p.result.id=1;
            CHECK(!strcmp(p.title,"Sewer Rescue"));
            CHECK(outcome_page(p));
            if(k==2)CHECK(!strcmp(p.result.choice,"Mona rejoined the group"));
            else if(k==6)CHECK(!strcmp(p.result.choice,"Mona left the group"));
            else if(k==7)CHECK(!strcmp(p.result.choice,"the rescue failed"));
            else CHECK(!strcmp(p.result.choice,"Mona joined the group"));
        }
        strcpy(p.text,"A regular choice");
        CHECK(!outcome_page(p));
        CHECK(!compose(p,Kind::Rescue,regular,"","Mona",draw));
        CHECK(!compose(p,Kind::Rescue,regular,"Event","",draw));
        for(unsigned t=0;t<6;t++)for(unsigned c=0;c<4;c++)for(roll=0;roll<10;roll++){
            CHECK(compose(p,eligible[c],{false,false,false,1u<<t},
                "A longer title for a recruitment event","A character with a long full name",draw));
            CHECK(strstr(p.result.choice,"A character with a long full name"));
            CHECK(strstr(p.text,lines[8+t*4+c][roll]));
            p.id=p.result.id=42;
            drjournal::Replay replay{};replay.begin(3,&p,1,0);
            drjournal::HistoryChunk part{};drjournal::Reader copy{};
            CHECK(replay.make(p,part)&&copy.accept(part,3)&&copy.complete());
            CHECK(!strcmp(copy.page.text,p.text));
            CHECK(!strcmp(copy.page.result.choice,p.result.choice)&&outcome_page(copy.page));
        }
    }
    {
        using namespace drfair;
        Owned rookie{},veteran{};
        for(int i=0;i<14;i++)rookie.shop[i]=1;
        rookie.shop[Cap]=10;
        for(auto &x:veteran.shop)x=1;
        veteran.shop[Cap]=99;veteran.shop[Extra]=4;
        Wallet fresh{},full{};unsigned value=0;
        CHECK(fresh.pay({Result::Base,4},0,rookie,56,10,value)&&value==5);
        CHECK(fresh.pay({Result::Sale,1},5,rookie,56,10,value)&&value==0);
        CHECK(full.pay({Result::Sale,1},0,veteran,15,10,value)&&value==1&&!full.bonus);
        CHECK(fresh.pay({Result::Base,4},9,rookie,56,10,value)&&value==1&&fresh.denied==4);
        CHECK(!fresh.pay({Result::Base,99},0,rookie,56,10,value));
        CHECK(!fresh.pay({Result(7),1},0,rookie,56,10,value));
        CHECK(fresh.pay({Result::Endless,1},0,rookie,56,10,value)&&value==10);
        CHECK(!fresh.pay({Result::Endless,1},0,rookie,56,10,value));
        Wallet split{};
        for(int i=0;i<4;i++)CHECK(split.pay({Result::Skull,1},i,rookie,56,0,value));
        CHECK(split.bonus==1&&split.credit==4);
        CHECK(!split.pay({Result::Base,2},0,rookie,57,0,value));
        for(int i=0;i<28;i++)CHECK(split.pay({Result::Death,1},0,rookie,56,0,value));
        CHECK(!split.pay({Result::Death,1},0,rookie,56,0,value));
    }
    {
        drfair::File f{};
        drnet::Character c{};strcpy(c.name,"Keeper");
        f.shelf.original[7]=c;
        CHECK(f.shelf.grandfathered(c));
        c.parts[0]++;
        CHECK(!f.shelf.grandfathered(c));
        CHECK(f.shelf.add(c)==0&&f.shelf.add(c)==0);
        auto changed=c;changed.parts[1]++;
        CHECK(!f.shelf.replace(0,changed));
        CHECK(f.shelf.replace(0,c,changed)&&!f.shelf.replace(0,c));
        CHECK(f.shelf.replace(0,changed));
        c.rare=1;CHECK(f.shelf.add(c)<0);c.rare=0;
        for(unsigned i=0;i<96;i++){c.parts[0]=uint8_t(i);CHECK(f.shelf.add(c)==int(i));}
        CHECK(!f.shelf.replace(96,c));
        c.parts[1]=15;CHECK(f.shelf.add(c)<0);
        f.digest=f.checksum();
        CHECK(f.valid());f.version++;CHECK(!f.valid());f.version--;
        f.capacity++;CHECK(!f.valid());f.capacity--;
        f.shelf.saved[3].name[0]='Z';CHECK(!f.valid());
        f.shelf.saved[4].name[1]='\\';f.digest=f.checksum();CHECK(!f.valid());
    }
    {
        using namespace drfair;
        Owned host{},guest{},other{};
        guest.shop[1]=1;guest.shop[52]=2;guest.shop[56]=15;
        host.shop[57]=2;host.shop[14]=1;host.shop[52]=4;host.shop[56]=99;
        host.parts.add(8);host.characters.add(8);
        other.parts.add(10);other.shop[15]=1;
        Party party{};
        CHECK(party.update(0,11,host)&&party.update(1,12,guest)&&party.update(2,13,other));
        Owned allowed=party.available(1);
        CHECK(allowed.shop[14]&&allowed.shop[1]&&!allowed.shop[15]&&!allowed.parts.has(10));
        CHECK(allowed.shop[52]==2&&allowed.shop[56]==15&&allowed.shop[57]==2);
        CHECK(!party.available(0).shop[1]&&party.available(3).shop[14]);
        CHECK(party.update(0,0,{})&&!party.available(1).shop[14]);
        CHECK(party.update(0,14,host));party.frozen=true;
        CHECK(!party.update(0,0,{})&&party.available(1).shop[14]);
        Abilities catalog{};
        catalog.perks[8]=key("Tree climbing");catalog.traits[8]=key("Early bird");
        Character c{};strcpy(c.name,"QA");strcpy(c.perk,"Mechanic");
        auto review=[&](bool legacy=false){return drfair::inspect(c,guest,allowed,catalog,legacy,51,36);};
        CHECK(review().permanent);
        strcpy(c.perk,"Pathfinder");
        CHECK(review().playable&&!review().permanent);
        strcpy(c.trait,"Early bird");strcpy(c.perk,"Tree climbing");c.specialHead=8;
        c.parts[2]=66;c.parts[3]=44;
        CHECK(review().count==5&&review().playable);
        c.specialBody=10;
        CHECK(!review().playable&&review(true).permanent);
        Character replacement{};strcpy(replacement.perk,"Mechanic");
        auto edited=use_own(c,review(),replacement);
        CHECK(!strcmp(edited.name,"QA")&&edited.parts[2]==0&&!edited.specialBody&&c.specialBody==10);
        c={};strcpy(c.name,"QA");c.rare=1;c.special=8;
        CHECK(!review().playable);guest.characters.add(8);CHECK(review().permanent);
        c={};strcpy(c.name,"QA");strcpy(c.perk,"Unlisted");
        CHECK(!review().playable);
        Owned all{};memset(all.shop,1,sizeof(all.shop));CHECK(all.count()==56);
    }
    {
        using namespace drtrunk;
        Grid want{};
        want.slots[0]={94,1};want.slots[5]={95,3};want.slots[12]={94,1};want.slots[13]={43,2};
        const auto note=encode(want);
        CHECK(strlen(note.text)==Length);
        std::string save=std::string("other data\r\n")+note.text+"\r\n// other comment";
        Grid packed{{{43,2},{94,1},{94,1},{95,3}}};
        auto g=packed;
        CHECK(restore(save.c_str(),g)&&!memcmp(&g,&want,sizeof(g)));
        CHECK(restore(note.text,g)&&!memcmp(&g,&want,sizeof(g)));
        auto unchanged=[&](const std::string &text,Grid grid){
            auto original=grid;
            return !restore(text.c_str(),grid)&&!memcmp(&grid,&original,sizeof(grid));
        };
        CHECK(unchanged("// legacy",packed)&&unchanged(std::string("prefix ")+note.text,packed));
        CHECK(unchanged(save+"\n"+note.text,packed));
        CHECK(unchanged(std::string(note.text)+"x",packed));
        for(unsigned n=0;n<Length;n++)CHECK(unchanged(std::string(note.text,n),packed));
        for(unsigned i=Prefix;i<Length;i++){
            auto bad=note;bad.text[i]='Q';CHECK(unchanged(bad.text,packed));
        }
        g=packed;g.slots[0].count=1;CHECK(unchanged(save,g));
        g=packed;g.slots[2]={};CHECK(unchanged(save,g));
        g=packed;g.slots[4]={95,1};CHECK(unchanged(save,g));
        g=packed;g.slots[0]={1026,1};CHECK(!*encode(g).text);
        g.slots[0]={0,1};CHECK(!*encode(g).text);
        g.slots[0]={43,256};CHECK(!*encode(g).text);
        for(int i=0;i<Slots;i++)g.slots[i]={1025-i,255-i};
        auto full=encode(g);
        for(int i=0;i<Slots;i++){
            auto rotated=g;
            std::rotate(rotated.slots,rotated.slots+i,rotated.slots+Slots);
            CHECK(restore(full.text,rotated)&&!memcmp(&rotated,&g,sizeof(g)));
        }
    }
    {
        CHECK(road_bench::summary_driver("1",1,"MISSION SUMMARY"));
        CHECK(road_bench::summary_driver("observe",1,"MISSION SUMMARY"));
        CHECK(!road_bench::summary_driver(nullptr,1,"MISSION SUMMARY"));
        CHECK(!road_bench::summary_driver("1",1,nullptr));
        CHECK(!road_bench::summary_driver("1",2,"MISSION SUMMARY"));
        CHECK(!road_bench::summary_driver("1",1,"The Way Out"));
        using Case=road_bench::ExitCase;
        using Exit=road_bench::SplitExit;
        CHECK(road_bench::exit_case(nullptr)==Case::Default);
        CHECK(road_bench::exit_case("1")==Case::Default);
        CHECK(road_bench::exit_case("stay")==Case::Stay);
        CHECK(road_bench::exit_case("split")==Case::Split);
        CHECK(road_bench::exit_case("spare")==Case::Spare);
        for(bool host:{true,false}){
            CHECK(road_bench::scripted_pick(Case::Stay,Exit::Garage,"OH NO!",host)==0);
            CHECK(road_bench::scripted_pick(Case::Split,Exit::Garage,"OH NO!",host)==int(host));
            CHECK(road_bench::scripted_pick(Case::Stay,Exit::Garage,"The Way Out",host)==1);
            CHECK(road_bench::scripted_pick(Case::Stay,Exit::Sewer,"The Way Out",host)==0);
            CHECK(road_bench::scripted_pick(Case::Spare,Exit::Garage,"Let's Roll!",host)==0);
            CHECK(road_bench::scripted_pick(Case::Default,Exit::Garage,"Let's Roll!",host)==-1);
            CHECK(road_bench::scripted_pick(Case::Spare,Exit::Sewer,"Let's Roll!",host)==-1);
            CHECK(road_bench::scripted_pick(Case::Stay,Exit::Off,"OH NO!",host)==-1);
            CHECK(road_bench::scripted_pick(Case::Default,Exit::Garage,"OH NO!",host)==1);
        }
        road_bench::Trail trail;
        road_bench::Trail::Point point{};
        CHECK(!trail.target({0,0},point));
        trail.observe({0,0});trail.observe({3,0});
        CHECK(trail.count==1&&!trail.target({5,0},point));
        trail.observe({12,0});trail.observe({12,18});
        CHECK(trail.target({1,0},point)&&point.x==12&&point.y==0);
        CHECK(trail.target({12,0},point)&&point.y==18);
        CHECK(!trail.target({12,12},point));
        for(int i=1;i<=40;++i)trail.observe({float(i*8),0});
        CHECK(trail.count==32&&trail.target({0,0},point)&&point.x==72);
        CHECK(road_bench::guard_pair(1,1,true,1));
        CHECK(road_bench::guard_pair(1,1,true,5));
        CHECK(!road_bench::guard_pair(1,1,true,6));
        CHECK(!road_bench::guard_pair(1,1,true,0));
        CHECK(!road_bench::guard_pair(1,1,true,-1));
        CHECK(!road_bench::guard_pair(1,2,true,1));
        CHECK(!road_bench::guard_pair(0,0,true,1));
        CHECK(!road_bench::guard_pair(1,1,false,1));
        using Gate=road_bench::Admission;
        Gate cold{1000};
        CHECK(cold.poll(36031,false,4,3,true)==Gate::Waiting);
        CHECK(cold.poll(42281,true,4,3,true)==Gate::Waiting);
        CHECK(cold.poll(42578,true,4,4,true)==Gate::Ready);
        Gate absent{1000};
        CHECK(absent.poll(18000,true,4,3,true)==Gate::Waiting);
        CHECK(absent.poll(53001,true,4,4,true)==Gate::Failed);
        CHECK(absent.poll(53002,true,4,4,true)==Gate::Failed);
        Gate crashed{1000};
        CHECK(crashed.poll(181001,false,4,4,true)==Gate::Failed);
        Gate warm{1000};
        CHECK(warm.poll(3000,true,2,2,true)==Gate::Waiting);
        CHECK(warm.poll(17000,true,2,2,false)==Gate::Waiting);
        CHECK(warm.poll(17100,true,2,2,true)==Gate::Ready);
        Gate wrong{1000};
        CHECK(wrong.poll(18000,true,5,5,true)==Gate::Failed);
    }
    {
        using namespace drmission;
        AttackPollWindow wait{};
        CHECK(!wait.expired(70,1000));
        for(int i=1;i<=30;++i)CHECK(!wait.expired(70,1000+i));
        CHECK(!wait.expired(71,1040));
        CHECK(wait.expired(72,1050));
        wait={};
        CHECK(!wait.expired(0xffffffffu,0));
        CHECK(!wait.expired(0,30));
        CHECK(wait.expired(1,31));
        wait={};
        CHECK(!wait.expired(25,0));
        CHECK(wait.expired(25,100));
        wait={};
        CHECK(!wait.expired(90,300,4,5));
        for(unsigned i=1;i<=5;++i)CHECK(!wait.expired(90+i,300+i*16,3,5-i));
        CHECK(wait.expired(96,396,3,5));
        wait={};
        CHECK(!wait.expired(100,500,2,4));
        CHECK(!wait.expired(104,566,2,0));
        CHECK(wait.expired(105,583,1,0));
        wait={};
        CHECK(!wait.expired(100,500,2,6));
        CHECK(wait.expired(102,532,2,6));
        for(unsigned i=0;i<4;++i){
            wait={};
            CHECK(!wait.expired(10,200,3,i==0?0:4));
            CHECK(wait.expired(12,i==3?300:232,i==1?8:3,0,i==2));
        }
        using A=AttackEvaluation;
        A window{1,1,662,410,3,34,1,1000};
        auto decision=[&](unsigned elapsed,int cooldown,int swing,bool held=true,bool owner=true,bool blocked=false){
            return window.check(662+elapsed,410+elapsed,1000+elapsed*16,cooldown,0,swing,owner,held,blocked);
        };
        // A real P2 trace had two ticks left at the edge, then started on tick 664.
        CHECK(decision(0,2,0)==A::Await);
        CHECK(decision(1,2,0)==A::Await);
        CHECK(decision(2,2,14)==A::Accept);
        CHECK(decision(2,2,14,false)==A::Reject);
        CHECK(decision(2,2,14,true,false)==A::Reject);
        CHECK(decision(2,2,14,true,true,true)==A::Reject);
        CHECK(decision(3,2,0)==A::Reject);
        CHECK(decision(4,2,14)==A::Reject);
        CHECK(decision(0,0,14,false)==A::Accept);
        CHECK(decision(0,0,0)==A::Reject);
        CHECK(decision(0,47,0)==A::Reject);
        CHECK(decision(0,1,0,false)==A::Reject);
        CHECK(decision(0,6,0)==A::Await);
        CHECK(decision(0,7,0)==A::Reject);
        CHECK(window.check(662,410,1000,0,14,14,true,true,false)==A::Reject);
        CHECK(window.check(664,412,1151,2,0,14,true,true,false)==A::Reject);
        CHECK(window.check(664,412,999,2,0,14,true,true,false)==A::Reject);
        CHECK(window.check(662,415,1016,2,0,14,true,true,false)==A::Reject);
        window.world=window.step=0xffffffffu;
        CHECK(window.check(1,1,1032,2,0,14,true,true,false)==A::Accept);
        CHECK(cue_ready(true,true,0,0,false));
        CHECK(!cue_ready(true,true,0,1,false)&&!cue_ready(true,true,0,55,false));
        CHECK(!cue_ready(true,true,4,0,false)&&!cue_ready(true,false,0,0,false)&&!cue_ready(false,true,0,0,false));
        CHECK(!cue_ready(true,true,0,0,true));
        CHECK(!cue_ready(true,true,0,0,false,true));
        CHECK(cue_ready(true,true,0,0,false,false));
        CHECK(!cue_ready(true,false,0,0,true));
        // scope-vote100. First motion after leave ballot, native 333,
        // ack 282. Inputs 304 and 305 have yet to be consumed.
        VoteReturn resume;
        CHECK(!resume.waiting(1000,1,0,1,3,1));
        resume.pause(1000,1,0,1);
        CHECK(resume.waiting(1200,1,0,1,3,1));
        resume.sent(304);resume.sent(305);
        resume.observe(17000,1,0,1,3,1,333,282);
        CHECK(resume.waiting(17264,1,0,1,3,1));
        CHECK(!resume.waiting(17264,1,0,1,3,2)&&!resume.waiting(17264,1,0,2,3,1));
        CHECK(!resume.waiting(17264,2,0,1,3,1)&&!resume.waiting(17264,1,1,1,3,1));
        CHECK(!resume.waiting(501001,1,0,1,3,1));
        auto acked=resume;
        acked.observe(19000,1,0,1,3,1,333,304);
        CHECK(!acked.waiting(19001,1,0,1,3,1));
        resume.observe(33667,1,0,1,3,1,333,282);
        CHECK(resume.waiting(33670,1,0,1,3,1));
        resume.observe(50334,1,0,1,3,1,334,282);
        CHECK(!resume.waiting(50335,1,0,1,3,1));
        resume.pause(60000,1,0,1);
        resume.sent(0xfffffffeu);
        resume.observe(65000,1,0,1,3,1,333,1);
        CHECK(!resume.waiting(65001,1,0,1,3,1));
        ObservedSwing seen{12,4,7,10,3,12,44,1000};
        CHECK(seen.phase(12,4,7,10,3,1000,0,-1)==2);
        CHECK(seen.phase(12,4,7,10,3,1010,44,16)==-1);
        CHECK(seen.phase(12,4,7,10,3,1010,45,6)==-1);
        CHECK(seen.phase(12,4,7,10,3,1010,42,35)==2);
        CHECK(seen.phase(12,4,7,10,3,1101,0,-1)==-1);
        CHECK(seen.phase(13,4,7,10,3,1010,0,-1)==-1);
        CHECK(seen.phase(12,5,7,10,3,1010,0,-1)==-1);
        CHECK(seen.phase(12,4,8,10,3,1010,0,-1)==-1);
        CHECK(seen.phase(12,4,65543,10,3,1010,0,-1)==-1);
        CHECK(seen.phase(12,4,7,11,3,1010,0,-1)==-1);
        CHECK(seen.phase(12,4,7,10,4,1010,0,-1)==-1);
        ActionFeedback q{};
        int closed=0;auto close=[&](const auto &,auto result){closed+=1+int(result);};
        q.begin(1,9,2,255,100);q.begin(1,9,2,1,120);
        q.observe(1,9,2,255,true,130,close);q.observe(1,9,2,255,true,140,close);
        CHECK(closed==2);
        q.observe(1,9,3,1,true,150,close);CHECK(closed==5);
        q.begin(1,9,3,2,160);q.observe(1,9,3,2,false,200,close);CHECK(closed==6);
        q.begin(1,9,3,85,210);
        int interrupted=0;
        auto stop=[&](const auto &entry){interrupted+=entry.press==85&&!entry.pending?1:10;};
        q.interrupt(stop);q.interrupt(stop);
        q.observe(1,9,3,85,true,215,close);CHECK(interrupted==1&&closed==6);
        q.begin(1,11,4,86,216);q.observe(1,11,4,86,true,217,close);CHECK(closed==8);
        q.interaction.sent(1,2,10,220);
        CHECK(q.interaction.amount(1,2,230)>0&&q.interaction.amount(1,3,230)==0);
        q.interaction.acknowledge(1,2,9,250);CHECK(!q.interaction.echo);
        q.interaction.acknowledge(1,2,11,270);CHECK(!q.interaction.amount(1,2,350));
        VehicleView view{};
        float vx=192,vy=257.5f;
        auto step=[&](uint64_t us,VehicleView::Mode mode,float y){
            vy=y;view.update(1,2,3,4,us,mode,vx,vy);return vy;
        };
        CHECK(step(1000,VehicleView::Walking,257.5f)==257.5f);
        CHECK(step(17000,VehicleView::Riding,286.75f)>257.5f&&vy<260.5f);
        CHECK(step(33000,VehicleView::Shared,224.f)>257.f&&vy<258.f);
        CHECK(!view.aim_y);
        for(int i=1;i<=16;++i)step(33000+i*16000,VehicleView::Shared,224.f);
        CHECK(vy==224.f&&!view.changed);
        CHECK(step(303000,VehicleView::Shared,236.f)==236.f);
        CHECK(step(319000,VehicleView::Walking,274.f)>236.f&&vy<239.f);
        CHECK(std::abs(274.f+view.aim_y-vy)<.001f);
        CHECK(step(336000,VehicleView::Shared,236.f)==236.f&&!view.aim_y);
        CHECK(step(351000,VehicleView::Walking,400.f)==400.f);
        CHECK(step(651000,VehicleView::Shared,350.f)==350.f);
        CHECK(step(640000,VehicleView::Walking,310.f)==310.f);
        for(unsigned i=0;i<4;++i){
            step(700000+i*20000,VehicleView::Walking,260.f);
            vy=224.f;view.update(1+(i==0),2+(i==1),3+(i==2),4+(i==3),
                710000+i*20000,VehicleView::Shared,vx,vy);
            CHECK(vy==224.f&&!view.changed&&!view.aim_y);
        }
        CameraOffset c{};c.update(1,2,3,4,50,0,0);c.update(1,2,3,4,66,8,-8);
        CHECK(c.x>0&&c.x<=1.25f&&c.y<0);c.update(1,3,3,4,82,2,2);CHECK(!c.x&&!c.y);
    }
    {
        using namespace drmission;
        static Scene world{};world.header.count=1;
        Actor &z=world.actors[0];z.kind=2;z.id=9;z.generation=2;z.x=100;z.y=100;
        ContactHistory h{};world.header.tick=30;h.observe(world,{25,25});
        z.x=120;world.header.tick=34;h.observe(world,{25,25});
        CHECK(h.at(31)&&h.at(31)->find(z)->x==100&&h.at(34)->find(z)->x==120);
        CHECK(!h.at(38)&&!h.at(29));
        ++z.generation;CHECK(!h.at(31)->find(z));
        world.header.room_columns=world.header.room_rows=16;
        world.tiles[1].solid=1ull<<2;
        OwnPrediction p{};p.valid=true;p.id=z.id;p.generation=z.generation;
        p.params.flags=OwnPresent;p.state={31,25};p.err_x=6.f;
        CHECK(p.draw_position(z,0,&world).x<32.f);
        p.reconcile(world,z,{20,25},{1,.9f,OwnPresent},0,1,100,true,34,4,5);
        CHECK(p.state.swing==9);
        p.reconcile(world,z,{20,25},{1,.9f,OwnPresent},0,2,101,true,35,3,0);
        CHECK(p.state.swing==3);
    }
    { // Burning things (fire.h): the fire byte, the spread, and the flames _thing_burn_effect makes.
        CHECK(drfire::encode_fire(0,50,0,0)==0&&drfire::encode_fire(-3,50,0,0)==0);
        CHECK(drfire::encode_fire(1,0,0,0)==1&&drfire::encode_fire(1,-20,0,0)==1&&drfire::encode_fire(1,127,0,0)==127);
        CHECK(drfire::encode_fire(1,50,16.f,16.f)==51&&drfire::encode_fire(1,50,16.5f,0)==(51|drfire::FireTwice));
        CHECK(drfire::encode_fire(1,50,0,17.f)==(51|drfire::FireTwice)&&drfire::encode_fire(1,50,NAN,NAN)==51);
        CHECK(drfire::spawns(0)==0&&drfire::spawns(51)==1&&drfire::spawns(51|drfire::FireTwice)==2&&drfire::level(51)==.5f);
        CHECK(drfire::valid_fire(0,0,0)&&!drfire::valid_fire(0,1,0)&&!drfire::valid_fire(0x80,0,0)&&drfire::valid_fire(1,0,0));
        CHECK(drfire::spread(2.f,6.5f)==6.5f&&drfire::spread(16.f,6.5f)==16.f&&drfire::spread(NAN,3.f)==3.f);
        CHECK(drfire::encode_spread(300.f)==255&&drfire::encode_spread(-1.f)==0&&drfire::encode_spread(7.6f)==8);
        // Stub random numbers: rnd gives its top, frnd its bottom, the coin alternates heads and tails.
        int flips=0;auto rnd=[](int,int hi){return hi;};auto frnd=[](float lo,float){return lo;};
        auto coin=[&flips]{return (flips++)&1;};auto angle=[](float dx,float dy){return dx*100.f+dy;};
        drfire::Sim sim;sim.place(1,2);
        const drfire::Source s{5,uint8_t(drfire::encode_fire(10,50,8.f,0)),8,0,100.f,200.f,2.f,0.f};
        // id 5: 5 * 0x1e240 = 0x96b40, bit 1 clear, so tick 0 is a flame or lick and tick 2 an ember.
        sim.burn(s,0,0,rnd,frnd,coin,angle); // coin 0: a lick
        CHECK(sim.count==1);
        {const auto &p=sim.parts[0];
         CHECK(p.sprite==0x2e&&p.life==15&&p.vx==1.f&&p.vy==-.5f&&p.g==.05f&&p.b==.005f&&p.r==1.f);
         CHECK(p.x==100.f&&p.y==200.f&&p.sx==.75f&&p.sy==.75f&&p.gx==1.f&&p.gy==1.f&&p.angle==50.f-.5f);}
        coin();sim.burn(s,0,0,rnd,frnd,coin,angle); // coin 1: a flame
        CHECK(sim.count==2&&sim.parts[1].sprite==0x2f&&sim.parts[1].gx==.98f&&sim.parts[1].gy==1.02f);
        sim.burn(s,2,0,rnd,frnd,coin,angle); // an ember: 15 more ticks, its sprite, a quarter of -1 across
        CHECK(sim.count==3&&sim.parts[2].sprite==0xf&&sim.parts[2].life==30&&sim.parts[2].vx==.75f);
        sim.burn(s,1,64,rnd,frnd,coin,angle); // 64 alive: (key & 1) skips this one
        CHECK(sim.count==3);
        // Fading: in over 4 ticks, out over the last 10.
        sim.step(coin);
        {const auto &p=sim.parts[0];CHECK(p.start==15&&p.life==14&&p.x==101.f&&p.y==199.5f);
         CHECK(std::fabs(drfire::Sim::alpha(p)-.25f)<1e-6f);}
        for(int i=0;i<4;i++)sim.step(coin);
        CHECK(sim.parts[0].life==10&&drfire::Sim::alpha(sim.parts[0])==1.f);
        CHECK(std::fabs(sim.parts[1].sx-.75f*std::pow(.98f,5.f))<1e-5f);
        for(int i=0;i<5;i++)sim.step(coin);
        CHECK(sim.parts[0].life==5&&std::fabs(drfire::Sim::alpha(sim.parts[0])-.6f)<1e-6f);
        for(int i=0;i<5;i++)sim.step(coin);
        CHECK(sim.count==3&&sim.parts[0].life==0); // drawn once more at 0, as _particles_update keeps it
        sim.step(coin);
        CHECK(sim.count==1&&sim.parts[0].sprite==0xf); // the lick and the flame are gone; the ember lasts longer
        drfire::Source cold=s;cold.fire=0;sim.burn(cold,0,0,rnd,frnd,coin,angle);CHECK(sim.count==1);
        sim.place(1,3);CHECK(sim.count==0); // another room starts empty
        for(unsigned i=0;i<drfire::FlameCap+5;i++)sim.burn(s,0,0,rnd,frnd,coin,angle);
        CHECK(sim.count==drfire::FlameCap);
    }
    { // Varied lines (line_vary.h): a line said lately is not fresh; another, an old one, or an empty one is.
        drlines::Memory m;
        CHECK(m.fresh("Ow my spleen",1000)&&!m.fresh("Ow my spleen",2000)&&m.fresh("ZOINKS!",2000));
        CHECK(!m.fresh("Ow my spleen",1000+drlines::KeepMs)&&m.fresh("Ow my spleen",1001+drlines::KeepMs));
        CHECK(m.fresh("",5)&&m.fresh(nullptr,5)&&m.fresh("",6));
        drlines::Memory r;char line[8]="line 0";
        for(int i=0;i<int(drlines::Recent)+1;i++){line[5]=char('0'+i);CHECK(r.fresh(line,10));} // 9 lines, 8 kept
        CHECK(r.fresh("line 0",10)&&!r.fresh("line 8",10));
        std::string longer(200,'a'),other=longer;other[150]='b';
        CHECK(r.fresh(longer.c_str(),20)&&!r.fresh(other.c_str(),20)); // compared on the first 95 letters
    }
    {
        using namespace drmission;
        CHECK(Version==98);
        {
            using namespace drnotebook;
            for(int screen:{0x4d1364,0x4d1374,0x4d147c,0x4d145c,0x4d13f0,0x4d1400,0x4d14ec,0x4d1344,0x4d1354}){
                CHECK(road(false,screen,false,false)==(screen==0x4d1364||screen==0x4d1374));
                CHECK(road(true,screen,true,false)==(screen==0x4d147c||screen==0x4d145c));
                CHECK(!road(true,screen,false,false));
                for(bool guest:{true,false}){
                    CHECK(!road(guest,screen,true,true));
                    CHECK(!road(guest,screen,true,false,4));
                    CHECK(road(guest,screen,true,false,3)==road(guest,screen,true,false));
                }
            }
            for(float w:{1024.f,1280.f,1920.f,2560.f}){
                const float h=w*9/16,native=w<=1280?2:w<=1920?3:4;
                drroad::Dashboard dash(w,h,native);
                Button b(w,h,native);
                CHECK(dash.fuel()+dash.speed()==2*dash.left&&b.x==w-dash.left);
                CHECK(b.hit(b.x,h-32*native)&&b.y+11*b.u<=h);
                if(w==1280)CHECK(dash.left==120&&b.x==1160&&b.y==656);
            }
            for(float w:{640.f,1024.f,1920.f,2560.f}){
                Button b(w,576.f);
                drroad::Dashboard dash(w,576.f);
                CHECK(dash.fuel()+dash.speed()==2*dash.left&&dash.fuel()<dash.speed());
                CHECK(dash.fuel()>0&&dash.speed()<.18f*w);
                CHECK(b.hit(dash.right,dash.y)&&!b.hit(w-24,32)&&!b.hit(.963f*w,b.y));
                CHECK(!b.hit(dash.fuel(),dash.y)&&!b.hit(dash.speed(),dash.y));
                if(w==1024.f)CHECK(dash.left==99&&dash.right==925&&dash.y==512);
                CHECK(b.x+10*b.u<w&&b.y+11*b.u<576.f);
            }
            for(int dir:{0,1,-1}){
                Motion m{200,dir,{}};
                CHECK(m.progress(200)==0&&m.progress(1000)==1);
                for(unsigned k=201;k<580;k++)CHECK(m.progress(k)>=m.progress(k-1));
            }
        }
        {
            using namespace drteam;
            CHECK(focus_change(Signal{0,2,0,0,0})&&!focus_change(Signal{0,3,0,0,0}));
            drjoin::Details d{};
            CHECK(d.parse("8,3,5,2,1,15,0,1,1,0,5,1,0")&&d.features==8&&d.day==5&&d.drop);
            CHECK(!d.parse("1024,3,5,2,1,15,0,1")&&!d.parse("8,3,5,0,1,15,0,1"));
            CHECK(!d.parse("0,0,5,2,1,15,0,1x")&&!d.parse("8,3,5,2,1,15,0,"));
            auto review=d;review.players=3;CHECK(review.same(d));review.deploy=7;CHECK(!review.same(d));
            CHECK(!d.parse("8,3,5,2,1,15,0,1,1,0,9,1,0")&&!d.parse("8,3,5,2,1,15,0,1,1,0,5,1,0!"));
            uint64_t cid=0;
            CHECK(drjoin::connect_id("+connect_lobby 42",18,cid)&&cid==42);
            CHECK(!drjoin::connect_id("+connect_lobby 42",17,cid));
            CHECK(!drjoin::connect_id("+connect_lobby 42 --",21,cid));
            CHECK(!drjoin::connect_id("+connect_lobby 18446744073709551616",36,cid));
            Signal sig{42,10,20,1,Look};CHECK(valid(sig)&&in_range(10,30,sig));
            CHECK(!in_range(800,30,sig));sig.room=200;CHECK(!valid(sig));sig.room=0;
            sig.phrase=Wait+1;CHECK(!valid(sig));sig.phrase=Loot;
            Pulse data{};data.mark=sig;data.serial=1;CHECK(!valid(data));data.epoch=42;CHECK(valid(data));
            data.notes[0].seat=4;CHECK(!valid(data));data.notes[0]={1026,0,0};CHECK(!valid(data));
            CHECK(wheel(1,1,10)==Look&&wheel(0,-40,10)==Help&&wheel(-100,0,10)==Wait);
            CHECK(edge(100,90,200,180,10).arrow==0&&edge(220,90,200,180,10).x==190);
            uint16_t a[3]={2,1,0},b[3]={1,2,1};
            CHECK(!gained(a,b,0)&&!gained(a,b,1)&&gained(a,b,2));
            CHECK(body_size_ok(Type::TeamPulse,sizeof(Pulse))&&!body_size_ok(Type::TeamSignal,sizeof(Signal)+1));
            uint8_t wire[HeaderBytes+sizeof(Pulse)]{},session[16]={1};
            data.notes[0]={2,2,1};
            for(Type kind:{Type::TeamSignal,Type::TeamPulse}){
                const void *body=kind==Type::TeamPulse?(const void*)&data:(const void*)&sig;
                const size_t bytes=kind==Type::TeamPulse?sizeof(data):sizeof(sig);
                auto size=drnet::encode(wire,kind,32,session,body,bytes);
                drnet::Packet packet{};
                CHECK(size==HeaderBytes+bytes&&drnet::decode(wire,size,packet)&&packet.type==kind);
                CHECK(packet.size==bytes&&!memcmp(packet.body,body,bytes));
                CHECK(!drnet::decode(wire,size-1,packet));
            }
        }
        CHECK(drmission::valid_default_action(0,0));
        CHECK(drmission::valid_default_action(1025,1026));
        CHECK(!drmission::valid_default_action(1025,1025));
        CHECK(!drmission::valid_default_action(1026,2048));
        {
            drlight::PreviewPressure a,b;drlight::LinkSample sample{};
            sample.available=true;sample.queue_us=20000;
            a.observe(100,sample);CHECK(!a.allow(349)&&a.skipped==1&&b.allow(100));
            sample.queue_us=0;a.observe(200,sample);CHECK(!a.allow(300)&&a.allow(350));
            sample.pending_bytes=16384;a.observe(400,sample);CHECK(!a.allow(420));
        }
        for(auto t:{Type::MenuCommand,Type::DragInput,Type::RosterInput,Type::VotePick,Type::RoadPause,Type::ReturnLobby,Type::NpcAction}){
            CHECK(blocked_command(t,true,false)&&blocked_command(t,false,true));
            CHECK(!blocked_command(t,false,false));
        }
        CHECK(!blocked_command(Type::Recovery,true,true));
        {
            RewardLedger g{};uint8_t id[8]{};wr32(id,5);wr32(id+4,1);
            CHECK(!g.take(4,id)&&g.take(5,id)&&!g.take(5,id));
            wr32(id+4,2);CHECK(g.take(5,id));
            CHECK(!(drfair::Event{drfair::Result::Base,100}.valid()));
            CHECK(g.stat(64,1)&&!g.stat(64,1)&&!g.stat(114,1));
            CHECK(g.stat(10,1)&&!g.stat(10,1)&&!g.stat(11,2));
            CHECK(g.stat(34,300)&&!g.stat(34,299)&&!g.stat(34,1000001));
            CHECK(!g.stat(0,1000000,0)&&g.stat(0,512,0)&&!g.stat(0,1,0));
            CHECK(g.stat(0,128,1)&&!g.stat(0,1,1));
            CHECK(g.stat(8,1,0)&&!g.stat(8,1,1));
            CHECK(g.stat(2,9999)&&!g.stat(2,2));
            wr32(id,6);wr32(id+4,1);CHECK(g.take(6,id)&&g.stat(64,1));
            wr32(id,5);CHECK(!g.take(5,id));
        }
        {
            guestanim::LocalAction pred;
            pred.begin(7,500);
            CHECK(pred.windup(500,6)>0&&pred.windup(600,6)==0&&pred.windup(500,7)==0);
            const auto before=pred.elapsed(699,0);
            CHECK(pred.elapsed(700,5)>=before&&pred.elapsed(820,5)>before);
            ActionSource src{};
            auto a=src.capture(1,1,200,55,0,true);
            CHECK(a.start==195&&a.serial&&valid_stamp(a,200,55,true));
            auto b=src.capture(1,1,206,49,0,true);
            CHECK(b.start==a.start&&b.serial==a.serial);
            CHECK(!valid_stamp(b,209,49,true)&&!valid_stamp(b,206,0,true));
            CHECK(src.capture(1,1,207,60,0,true).serial!=b.serial);
            CHECK(src.capture(1,1,208,0,0,true).serial==0);
            auto held=src.capture(2,9,3,4,3,false);
            CHECK(3-held.start==12&&valid_stamp(held,3,4,false));
            guestanim::ZombieAttack clock;
            clock.host_sample(55,10,a.serial,5,1000.);
            clock.host_sample(49,10,b.serial,11,1100.);
            CHECK(clock.value(1100.)==49&&clock.aim_at(1100.)==10);
            clock.host_sample(60,28,2,0,1150.);
            CHECK(clock.value(1150.)==60&&clock.aim_at(1110.)==10);
            const auto first=clock.previous.start;
            clock.host_sample(59,28,2,1,1220.);
            CHECK(clock.previous.start==first&&clock.aim_at(1140.)==10);
            CHECK(clock.current.start<=1162.51&&clock.current.start>=1150.);
            clock.host_sample(60,42,3,0,1600.);
            CHECK(clock.aim_at(1450.)==0&&clock.aim_at(1600.)==42);
            guestanim::ZombieAttack contact;
            contact.host_sample(46,30,1,14,1000.);
            contact.host_sample(18,30,1,42,1100.);
            CHECK(contact.value(1050.)==43&&contact.value(1100.)==18);
            CHECK(contact.value(1070.)==20&&contact.aim_at(1070.)==30);
            contact.host_sample(15,30,1,45,1150.);
            CHECK(contact.value(1050.)==43&&contact.value(1150.)==15);
            contact.host_sample(6,30,1,54,1167.);
            CHECK(contact.value(1150.)==15&&contact.value(1167.)==6);
            contact.host_sample(60,12,2,0,1200.);
            CHECK(contact.aim_at(1190.)==30&&contact.aim_at(1200.)==12);
            PlayerMotion motion{};motion.epoch=1;motion.frame=1;motion.tick=3;motion.mask=1;
            motion.attack_state[0]=AttackSwinging|AttackHitPause;
            motion.actions[0]={held,300,4,3};
            CHECK(valid_motion_wire(motion));
            motion.actions[0].aim=3601;CHECK(!valid_motion_wire(motion));
            motion.actions[0].aim=300;motion.actions[0].pause=6;CHECK(!valid_motion_wire(motion));
            Interaction hint{23,8,1,2,1,15};CHECK(hint.valid());
            hint.menu=5;CHECK(!hint.valid());hint.board=0;CHECK(hint.valid());
            hint.menu=7;CHECK(!hint.valid());hint.menu=0;
            hint.riders=3;CHECK(!hint.valid());hint.riders=0;
            hint.car=0;CHECK(!hint.valid());hint={};hint.edges=16;CHECK(!hint.valid());
        }
        CHECK(drtile::glint_index(0,0,0)==5461);
        CHECK(drtile::glint_index(40,0,0)==0);
        CHECK(drtile::glint_strength(-1.f)==0.f&&drtile::glint_strength(1.f)==1.f);
        CHECK(drtile::glint_strength(.98f)>.35f&&drtile::glint_strength(.98f)<.37f);
        drtile::TileColours colours{};
        for(unsigned v=0;v<4;++v)for(unsigned c=0;c<3;++c)colours.rgb[v][c]=uint8_t(10*v+c+1);
        for(unsigned flip=0;flip<2;++flip)for(unsigned mask=0;mask<16;++mask){
            uint8_t quad[128];memset(quad,222,sizeof(quad));
            colours.apply(quad,{0,0,uint8_t((mask<<4)|flip)});
            for(unsigned v=0;v<4;++v){
                unsigned source=v^(flip*2);
                for(unsigned c=0;c<3;++c)CHECK(quad[v*32+16+c]==((mask&(1u<<source))?0:colours.rgb[source][c]));
                CHECK(quad[v*32+19]==222);
            }
        }
        auto grid=drtile::grid_origin(960,640,184,120,2);
        CHECK(grid.column==-9&&grid.row==-5&&grid.x==-160&&grid.y==-64&&grid.columns==40&&grid.rows==24);
        CHECK(drtile::grid_origin(968,608,184,120,2).columns==40&&drtile::grid_origin(960,608,184,120,2).rows==24&&
              drtile::grid_origin(960,672,184,120,2).rows==26);
        grid=drtile::grid_origin(960,640,184.3f,120.3f,2);
        CHECK(grid.column==-9&&grid.row==-5&&grid.x==-161&&grid.y==-65);
        grid=drtile::grid_origin(960,608,-1,-2,2);
        CHECK(grid.column==-21&&grid.row==-13&&grid.x==-174&&grid.y==-92);
        uint8_t tile[0x110]{};tile[0]=2;
        tile[2]=12;tile[4]=4;tile[5]=15;tile[7]=uint8_t(-3);tile[8]=5;tile[9]=1;tile[10]=3;
        CHECK(drtile::sprite_id(tile,20,100)==36);
        tile[2]=255;tile[3]=255;CHECK(drtile::sprite_id(tile,20,100)==23);
        tile[2]=tile[3]=0;CHECK(!drtile::sprite_id(tile,20,100));tile[2]=12;
        tile[0x34]=9;tile[0x36]=230;tile[0x37]=3;tile[0x38]=1;tile[0x39]=1;
        float rgb[]={1.f,.5f,-1.f};memcpy(tile+0x3c,rgb,12);
        auto a=drtile::read_art(tile,100,false,false,false);
        CHECK(drtile::valid(a,100)&&a.layers[0].dx==-3&&a.layers[0].dy==5&&a.layers[0].transform==7);
        CHECK(a.debris[0].sprite==9&&a.debris[0].dx==-26&&a.debris[0].dy==3&&a.debris[0].transform==3);
        CHECK(a.debris[0].red==255&&a.debris[0].green==128&&a.debris[0].blue==0);
        tile[0xfb]=2;tile[0xfc]=1;tile[0xe8]=1;tile[0x10a]=1;
        auto door=drtile::read_art(tile,100,true,false,false);
        CHECK(door.features==(drtile::DoorPanel|drtile::ExitLabel) && door.panel_y_eighths==-14);
        tile[0xfa]=2;CHECK(drtile::read_art(tile,100,true,false,false).features==(drtile::DoorPanel|drtile::UnvisitedMarker));
        CHECK(drtile::read_art(tile,100,true,false,true).features==drtile::DoorPanel);
        {
            // A linked door's non-floor layer keeps only its corner bits (the callback lights it per layer).
            uint8_t link[0x110];memcpy(link,tile,sizeof(link));
            link[22]=40;link[25]=3;link[27]=5;link[28]=uint8_t(-2);link[29]=1;
            auto l=drtile::read_art(link,100,true,false,false).layers[2];
            CHECK(l.dx==0&&l.dy==0&&l.transform==0xc0&&drtile::valid(drtile::read_art(link,100,true,false,false),100));
            CHECK(drtile::read_art(link,100,false,true,false).layers[2].transform==0);  // the shelf callback: unchanged
            link[25]=15;CHECK(drtile::read_art(link,100,true,false,false).layers[2].transform==0);
        }
        // Wreckage: offset and flip applied twice (flip cancels; the second x offset is taken in the flipped frame).
        auto wreck=drtile::read_art(tile,100,false,false,false,true).layers[0];
        CHECK(wreck.dx==0&&wreck.dy==10&&wreck.transform==6);
        tile[9]=0;wreck=drtile::read_art(tile,100,false,false,false,true).layers[0];
        CHECK(wreck.dx==-6&&wreck.dy==10&&wreck.transform==6);
        tile[7]=uint8_t(-100);tile[8]=100;wreck=drtile::read_art(tile,100,false,false,false,true).layers[0];
        CHECK(wreck.dx==-128&&wreck.dy==127);
        tile[7]=uint8_t(-3);tile[8]=5;tile[9]=1;
        auto bad=a;bad.layers[0].transform=8;CHECK(!drtile::valid(bad,100));
        for(unsigned mask=0;mask<16;++mask)for(unsigned flip=0;flip<2;++flip){
            tile[5]=uint8_t(0xa0|mask);tile[9]=uint8_t(flip);
            auto pose=drtile::read_art(tile,100,false,false,false).layers[0];
            CHECK((pose.transform>>4)==(15u^mask));
            uint8_t vertices[128];memset(vertices,173,sizeof(vertices));
            drtile::shade_corners(vertices,pose);
            for(unsigned v=0;v<4;++v)for(unsigned b=0;b<32;++b){
                bool lit=mask & (1u<<(flip?(v^2):v));
                CHECK(vertices[v*32+b]==((!lit && b>=16 && b<19)?0:173));
            }
        }
        tile[5]=15;tile[9]=1;
        bad=a;bad.layers[0].transform=0x12;CHECK(!drtile::valid(bad,100));
        bad=a;bad.features=32;CHECK(!drtile::valid(bad,100));
        bad=a;bad.debris[0].sprite=100;CHECK(!drtile::valid(bad,100));
        bad=a;bad.debris[1].red=1;CHECK(!drtile::valid(bad,100));
        bad=door;bad.panel_x_eighths=127;CHECK(!drtile::valid(bad,100));
        {
            // Wet tiles (+0xe9): every layer is tinted for types up to 5, else layers 0 and 1; the ripple bit comes
            // from the caller's native solidity test and needs a wet tile.
            uint8_t wet[0x110]{};wet[0]=2;wet[2]=12;wet[5]=15;
            CHECK(drtile::read_art(wet,100,false,false,false,false,true).features==0);
            wet[0xe9]=3;
            auto w=drtile::read_art(wet,100,false,false,false);
            CHECK(w.features==(drtile::Wet|drtile::WetAll)&&drtile::valid(w,100));
            CHECK(drtile::read_art(wet,100,false,false,false,false,true).features==(drtile::Wet|drtile::WetAll|drtile::WetOverlay));
            wet[0]=5;CHECK(drtile::read_art(wet,100,false,false,false).features&drtile::WetAll);
            wet[0]=6;CHECK(drtile::read_art(wet,100,false,false,false).features==drtile::Wet);
            {
                // An empty floor layer keeps its corner bits for the overlay only (zero bits: all corners black).
                uint8_t bare[0x110]{};bare[0]=6;bare[0xe9]=3;bare[12]=7;bare[15]=15;
                auto o=drtile::read_art(bare,100,false,false,false,false,true);
                CHECK(o.layers[0].transform==0xf0&&o.layers[1].transform==0&&drtile::valid(o,100));
                bare[5]=5;CHECK(drtile::read_art(bare,100,false,false,false,false,true).layers[0].transform==0xa0);
                CHECK(drtile::read_art(bare,100,false,false,false).layers[0].transform==0);
                bare[0xe9]=0;CHECK(drtile::read_art(bare,100,false,false,false,false,true).layers[0].transform==0);
            }
            wet[0]=0;CHECK(drtile::read_art(wet,100,false,false,false,false,true).features==0);
            CHECK(drtile::wet_tinted(drtile::Wet,0)&&drtile::wet_tinted(drtile::Wet,1)&&!drtile::wet_tinted(drtile::Wet,2));
            CHECK(drtile::wet_tinted(drtile::Wet|drtile::WetAll,4)&&!drtile::wet_tinted(drtile::WetAll,0)&&!drtile::wet_tinted(0,1));
            bad=w;bad.features=drtile::WetOverlay;CHECK(!drtile::valid(bad,100));
            bad.features=drtile::Wet|drtile::WetOverlay;CHECK(drtile::valid(bad,100));
            bad.features=128;CHECK(!drtile::valid(bad,100));
            bad.features=drtile::Wet|drtile::WetAll|drtile::WetOverlay|drtile::ShelfItem;CHECK(drtile::valid(bad,100));
            // Lit colours: the water set only when asked for and computed.
            drtile::TileColours colours{};colours.rgb[0][0]=10;colours.wet[0][0]=20;
            uint8_t quad[128]{};
            colours.apply(quad,{},true);CHECK(quad[16]==10);
            colours.has_wet=true;colours.apply(quad,{},true);CHECK(quad[16]==20);
            colours.apply(quad,{},false);CHECK(quad[16]==10);
            // The ripple: 32-bit phases from the tile centre and the tick, 8192/360 per degree, 1.5 x global scale.
            static float sine[8192];for(int i=0;i<8192;++i)sine[i]=float(i);
            auto r=drtile::wet_ripple(24,40,600,2.f,sine);
            CHECK(r.dx==4551.f*3.f&&r.dy==7509.f*3.f);
            r=drtile::wet_ripple(24,40,0xffffffffu,1.f,sine);
            const uint32_t p1=65u*40+15*24+5u*0xffffffffu,p2=15u*40+15*24+90+6u*0xffffffffu;
            CHECK(r.dx==float(unsigned(int64_t(double(p1)*22.755556106567383))&8191u)*1.5f&&
                  r.dy==float(unsigned(int64_t(double(p2)*22.755556106567383))&8191u)*1.5f);
            // Sums at or above 2^31 stay positive (the native loads them zero-extended).
            r=drtile::wet_ripple(24,40,0x1a000000u,1.f,sine);
            const uint32_t p3=65u*40+15*24+5u*0x1a000000u,p4=15u*40+15*24+90+6u*0x1a000000u;
            CHECK(p3>=0x80000000u&&p4>=0x80000000u);
            CHECK(r.dx==float(unsigned(int64_t(double(p3)*22.755556106567383))&8191u)*1.5f&&
                  r.dy==float(unsigned(int64_t(double(p4)*22.755556106567383))&8191u)*1.5f);
            // The offsets keep the exact product (no float rounding before the vertex add), as on the x87 stack.
            static float fine[8192];for(int i=0;i<8192;++i)fine[i]=.1f+float(i)*1e-4f;
            r=drtile::wet_ripple(24,40,600,1.3f,fine);
            CHECK(r.dx==double(fine[4551])*1.3f*1.5&&r.dy==double(1.3f)*fine[7509]*1.5);
            CHECK(r.dx!=double(float(r.dx)));
        }
        bad=door;bad.features=0;CHECK(!drtile::valid(bad,100));
        bad=door;bad.features|=drtile::UnvisitedMarker;CHECK(!drtile::valid(bad,100));
        Frame f{};f.left=9;f.top=8;f.room_columns=11;f.room_rows=10;
        ArtEdit edits[2]={{0,0,a},{1,1,door}};
        CHECK(valid_art_edits(f,edits,2,100)&&!valid_art_edits(f,edits,ArtChangeCap+1,100));
        edits[1].col=2;CHECK(!valid_art_edits(f,edits,2,100));
        edits[1].col=edits[1].row=0;CHECK(!valid_art_edits(f,edits,2,100));
        edits[1].col=1;edits[1].row=2;CHECK(!valid_art_edits(f,edits,2,100));
        CHECK(body_size_ok(Type::MissionFrame,sizeof(Frame)+sizeof(ArtEdit)));
        uint8_t packet_bytes[MaxPacketBytes]{},test_nonce[16]={1};Packet decoded{};ArtFrame bundle{};
        f.tick=200;f.interaction={3,12,1,2,0,9,5};f.precipitation=700;
        bundle.frame=f;bundle.edits[0]=edits[0];const size_t body=sizeof(Frame)+sizeof(ArtEdit);
        const size_t n=encode(packet_bytes,Type::MissionFrame,1,test_nonce,&bundle,body);
        CHECK(n==HeaderBytes+body && decode(packet_bytes,n,decoded) && decoded.size==body);
        CHECK(memcmp(decoded.body,&bundle,body)==0);
        CHECK(!encode(packet_bytes,Type::MissionFrame,1,test_nonce,&bundle,body-1));
        packet_bytes[4]=74;CHECK(!decode(packet_bytes,n,decoded));packet_bytes[4]=75;
        {
            PlayerMotion moving{};moving.epoch=9;moving.frame=4;moving.room=2;
            moving.mask=1;moving.attack_state[0]=AttackSwinging;moving.tick=200;
            moving.actions[0]={{195,30},1960,9,0};
            auto bytes=encode_unreliable(packet_bytes,Type::PlayerMotion,1,test_nonce,&moving,sizeof(moving));
            CHECK(bytes&&decode(packet_bytes,bytes,decoded)&&decoded.size==sizeof(moving));
            PlayerMotion received{};memcpy(&received,decoded.body,sizeof(received));
            CHECK(valid_motion_wire(received)&&received.actions[0].stamp.start==195&&received.tick==200);
            received.actions[0].stamp.start=201;CHECK(!valid_motion_wire(received));
        }
        CHECK(!body_size_ok(Type::MissionFrame,sizeof(Frame)+1));
        CHECK(!body_size_ok(Type::MissionFrame,sizeof(ArtFrame)+sizeof(ArtEdit)));
        std::vector<TerrainCell> cells(2);cells[0].art=a;cells[1].art=door;
        TerrainEncoded encoded;CHECK(encode_terrain(1,0,2,1,cells,encoded));
        ArtHistory history;history.start(encoded);CHECK(history.ready(2,1)&&!history.differs(1,door));
        CHECK(history.differs(1,a));history.saved(1,a);CHECK(!history.differs(1,a));
        history.saved(1,door);CHECK(history.changed.empty());
        TerrainCache cache;CHECK(cache.head(encoded.head));TerrainDict dict{};
        dict.epoch=1;dict.count=2;dict.cells[0]=cells[0];dict.cells[1]=cells[1];dict.cells[1].art=bad;
        CHECK(!cache.dict(dict,100));dict.cells[1].art=door;CHECK(cache.dict(dict,100));
    }
    {
        using drlight::Governor;
        const drlight::LinkSample clean{40,1.f,0,0,true};
        Governor base;uint64_t now=100;
        // No backlog of burst credit, even after a pause.
        CHECK(!base.admit(now,1));
        for(;now<34000;now+=100)base.observe(now,clean);
        CHECK(base.rate==Governor::Cap);
        unsigned sum=0;
        for(unsigned elapsed=0;elapsed<2000;++elapsed){
            if(base.admit(now+elapsed,512))sum+=512;
            CHECK(sum<=Governor::MaxPacket+elapsed*Governor::Cap/1000);
        }
        CHECK(sum>Governor::Cap);
        now+=2000;
        for(auto sample:{drlight::LinkSample{61,1.f,0,0,true},
                         drlight::LinkSample{40,.95f,0,0,true},
                         drlight::LinkSample{40,1.f,3000,0,true},
                         drlight::LinkSample{40,1.f,0,1500,true},
                         drlight::LinkSample{40,1.f,0,0,false}}){
            Governor seat=base;
            seat.observe(now,sample);
            CHECK(seat.rate==Governor::Cap/2);
            seat.observe(now,sample);
            CHECK(seat.rate==Governor::Cap/2);
            CHECK(base.rate==Governor::Cap);
        }
        Governor unstable=base;
        auto bad=clean;bad.delivery=.70f;
        for(int i=0;i<4;i++){unstable.observe(now,bad);now+=100;}
        CHECK(!unstable.rate && !unstable.admit(now,1));
        const auto start=now;
        for(;now<start+Governor::ResumeMs;now+=100){unstable.observe(now,clean);CHECK(!unstable.rate);}
        unstable.observe(now,clean);
        CHECK(unstable.rate==Governor::Minimum);
        CHECK(!unstable.admit(now,Governor::MaxPacket+1));
    }

    {
        using drlight::Cell;using drlight::Fragment;
        std::vector<Cell> original;
        for(unsigned i=0;i<2049;++i){Cell c{};c.index=i;c.value.rgb[0][0]=float(1+i%16)/16;original.push_back(c);}
        bool merged=false;
        for(unsigned count:{512u,513u,624u,2048u,2049u}){
            std::vector<Cell> cells(original.begin(),original.begin()+count);
            CHECK(drlight::pack_window(cells,64,33,merged));
            CHECK(merged==(count>2048));
            if(!merged)CHECK(cells.size()==count&&!memcmp(cells.data(),original.data(),count*sizeof(Cell)));
            CHECK(cells.size()<=2048);
        }
        auto fragment=[&](unsigned seq,unsigned first,unsigned total){
            Fragment f{};f.epoch=1;f.seq=seq;f.room=2;f.width=64;f.height=33;f.sources=3;
            f.total=uint16_t(total);f.first=uint16_t(first);f.count=uint8_t(drlight::fragment_count(first,total));
            std::copy_n(original.begin()+first,f.count,f.cells);return f;
        };
        drlight::Receiver receiver;auto seed=fragment(1,0,1);CHECK(receiver.accept(seed,1,2));
        auto bulk=fragment(2,0,624);CHECK(receiver.accept(bulk,1,2));
        CHECK(receiver.shown.head.seq==1&&receiver.pending.head.seq==2);
        auto replacement=fragment(3,0,2048);CHECK(receiver.accept(replacement,1,2));
        CHECK(receiver.accept(bulk,1,2)&&receiver.pending.head.seq==3&&receiver.shown.head.seq==1);
        std::vector<unsigned> starts;
        for(unsigned first=0;first<2048;first+=drlight::fragment_count(first,2048))starts.push_back(first);
        for(auto it=starts.rbegin();it!=starts.rend();++it){
            if(*it==0||*it==512)continue;
            auto part=fragment(3,*it,2048);CHECK(receiver.accept(part,1,2));
        }
        CHECK(receiver.shown.head.seq==1);
        auto last=fragment(3,512,2048);CHECK(receiver.accept(last,1,2));
        CHECK(receiver.shown.head.seq==3&&receiver.shown.cells.size()==2048&&
              !memcmp(receiver.shown.cells.data(),original.data(),2048*sizeof(Cell)));
        auto other=fragment(4,0,12);CHECK(receiver.accept(other,2,2)&&receiver.accept(other,1,3)&&receiver.shown.head.seq==3);
        auto bad=other;bad.first=1;CHECK(!receiver.accept(bad,1,2));
        bad=other;bad.total=2049;CHECK(!receiver.accept(bad,1,2));
        bad=other;bad.cells[0].index=2112;CHECK(!receiver.accept(bad,1,2));
        bad=other;bad.cells[0].value.rgb[0][0]=NAN;CHECK(!receiver.accept(bad,1,2));
        bad=other;bad.cells[1].index=bad.cells[0].index;CHECK(!receiver.accept(bad,1,2));
        bad=fragment(4,0,13);CHECK(receiver.accept(bad,1,2));bad.cells[0].value.rgb[0][0]=.7f;
        CHECK(!receiver.accept(bad,1,2));CHECK(receiver.shown.head.seq==3);
        auto clear=fragment(5,0,0);clear.sources=0;CHECK(receiver.accept(clear,1,2)&&receiver.shown.cells.empty());
        {
            float patch[3][3][3]{};
            const float cx=23.25f,cy=18.125f,radius=105.5f;
            for(int x=0;x<3;x++)for(int y=0;y<3;y++){
                float dx=(22+x-cx)*16,dy=(17+y-cy)*16;
                float falloff=std::pow(radius*radius/(radius*radius+dx*dx+dy*dy),5.f);
                for(int c=0;c<3;c++)patch[x][y][c]=falloff*(.93f-c*.28f);
            }
            CHECK(drlight::lamp_in_reach(-35.6f,292.9f,32,20));
            CHECK(drlight::lamp_in_reach(540,280,32,20));
            CHECK(!drlight::lamp_in_reach(-100,280,32,20));
            CHECK(!drlight::lamp_in_reach(612,280,32,20));
            CHECK(!drlight::lamp_in_reach(40,0,0,20));
            CHECK(drlight::vehicle_visible(0,0,0,0));
            CHECK(drlight::vehicle_visible(6,6,-43,25));
            CHECK(!drlight::vehicle_visible(6,0,-43,25));
            CHECK(!drlight::vehicle_visible(0,6,0,0));
            CHECK(!drlight::vehicle_visible(200,200,0,0));
            CHECK(!drlight::vehicle_visible(6,6,400,0));
            CHECK(!drlight::vehicle_visible(6,6,0,-300));
            drlight::Emitter lamp{};
            CHECK(drlight::single_light(patch,23,18,lamp));
            CHECK(std::abs(lamp.x-cx*16)<.01f&&std::abs(lamp.y-cy*16)<.01f);
            CHECK(std::abs(lamp.radius-radius)<.01f&&std::abs(lamp.rgb[0]-.93f)<.001f);
            // Half-tile alignment on a compact car used to make the
            // combined red profile fall outside the single-light fit.
            float compact[3][3][3]{};
            for(int x=0;x<3;x++)for(int y=0;y<3;y++){
                float u=(20+x)*16-343.4f,v=(15+y)*16-264.f;
                float p=.93f*std::pow(1+(u*u+v*v)/(105.f*105.f),-5.f);
                u+=78.f;
                compact[x][y][0]=p+.5f*std::pow(1+(u*u+v*v)/2500,-5.f);
                compact[x][y][1]=.7f*p;compact[x][y][2]=.4f*p;
            }
            drlight::Emitter beam{};
            CHECK(drlight::vehicle_beam(compact,21,16,beam));
            CHECK(std::abs(beam.x-343.4f)<.01f&&std::abs(beam.radius-105.f)<.01f);
            compact[0][1][0]=NAN;
            CHECK(!drlight::vehicle_beam(compact,21,16,beam));
            float shake[3][3][3]={
                {{.71651f,.50049f,.286f},{.88064f,.61497f,.35141f},{.88064f,.61497f,.35141f}},
                {{.71616f,.50104f,.28631f},{.88001f,.61566f,.35181f},{.88001f,.61566f,.35181f}},
                {{.56607f,.39625f,.22643f},{.69002f,.48301f,.27601f},{.69002f,.48301f,.27601f}}
            };
            CHECK(!drlight::single_light(shake,22,16,beam));
            CHECK(drlight::vehicle_beam(shake,22,16,beam)&&std::abs(beam.x-343.39f)<.05f);
            auto front=lamp;
            front.x=258;front.y=432;front.id=17;
            float separation=-84.f,red_peak=.5f,car_x=front.x-50.f;
            auto measured=[&](int x,int y,float (&rgb)[3]){
                float u=x*16-front.x,v=y*16-front.y;
                float intensity=std::pow(1+(u*u+v*v)/(105.f*105.f),-5.f);
                for(int c=0;c<3;c++)rgb[c]=front.rgb[c]*intensity;
                u-=separation;
                rgb[0]+=red_peak*std::pow(1+(u*u+v*v)/2500,-5.f);
                return true;
            };
            drlight::Emitters pair{};
            pair.epoch=pair.seq=1;pair.count=2;pair.lights[0]=front;
            auto &rear=pair.lights[1];
            CHECK(drlight::rear_light(front,car_x,measured,rear));
            CHECK(drlight::valid(pair)&&std::abs(rear.x-174)<.02f&&std::abs(rear.radius-50)<.02f);
            separation=84.f;car_x=front.x+50.f;
            CHECK(drlight::rear_light(front,car_x,measured,rear)&&std::abs(rear.x-342)<.02f);
            for(float spacing:{-122.f,-106.f,-104.f,-95.f,95.f,104.f,106.f,122.f}){
                separation=spacing;
                car_x=front.x+spacing*.5f+std::copysign(8.f,spacing);
                CHECK(drlight::rear_light(front,car_x,measured,rear));
                CHECK(std::abs(rear.x-front.x-spacing)<.02f);
            }
            red_peak=.278f;
            CHECK(drlight::rear_light(front,car_x,measured,rear)&&std::abs(rear.rgb[0]-red_peak)<.001f);
            red_peak=.61f;
            CHECK(!drlight::rear_light(front,car_x,measured,rear));
            red_peak=.5f;
            CHECK(!drlight::rear_light(front,NAN,measured,rear));
            car_x=front.x+50.f;
            separation=116.f;
            CHECK(!drlight::rear_light(front,car_x,measured,rear));
            separation=65.f;
            CHECK(!drlight::rear_light(front,car_x,measured,rear));
            CHECK(!drlight::rear_light(front,car_x,[](int,int,float (&)[3]){return false;},rear));
            patch[0][0][2]=3;
            CHECK(!drlight::single_light(patch,23,18,lamp));
            patch[0][0][2]=NAN;
            CHECK(!drlight::single_light(patch,23,18,lamp));
            patch[1][1][0]=NAN;
            CHECK(!drlight::single_light(patch,23,18,lamp));
            for(auto &row:patch)for(auto &v:row)for(auto &f:v)f=.5f;
            CHECK(!drlight::single_light(patch,23,18,lamp));
            memset(patch,0,sizeof(patch));
            CHECK(!drlight::single_light(patch,23,18,lamp));
        }
        drlight::Emitters e{};e.epoch=e.seq=1;e.count=1;e.lights[0].id=1;e.lights[0].radius=4;
        CHECK(drlight::valid(e));e.count=2;e.lights[1]=e.lights[0];CHECK(!drlight::valid(e));
        e.count=1;e.lights[0].radius=NAN;CHECK(!drlight::valid(e));e.count=17;CHECK(!drlight::valid(e));
        const uint8_t exits[]={1,0,2,1,0,0,4,0};
        CHECK(drlight::exit_edges(exits)==9);
        CHECK(drlight::exit_direction(drlight::exit_edges(exits),true,18,100,20,20)==3);
        CHECK(drlight::exit_direction(drlight::exit_edges(exits),true,120,100,20,20)==-1);
        CHECK(drlight::exit_direction(15,true,1,1,10,10)==0);
        CHECK(drlight::exit_direction(15,true,150,150,10,10)==2);
        CHECK(drlight::exit_direction(15,true,23,27,10,10)==3);
        CHECK(drlight::exit_direction(2,true,136,40,10,10)==1);
        CHECK(drlight::exit_direction(2,true,135,40,10,10)==-1);
        CHECK(drlight::exit_direction(15,true,24,24,10,10)==-1);
        CHECK(drlight::exit_direction(15,false,0,0,10,10)==-1);
        CHECK(drlight::exit_direction(0,true,0,0,10,10)==-1);
        {
            // EXIT marker as _human_update builds it: +16, -6 in y, then 4 + 4 sin along the edge (float, in that
            // order); the arrow 6 px out on side edges and 4 on top and bottom; the label blinks on frame bit 4.
            static float ramp[8192];for(int i=0;i<8192;++i)ramp[i]=float(i)/8192.f;
            auto m=drlight::exit_marker(3,18.5f,100.25f,0,0,ramp);
            CHECK(m.x==-1.5f&&m.y==94.25f&&m.arrow_x==-6.f&&m.arrow_y==0.f&&m.label==0x72);
            m=drlight::exit_marker(0,100.f,18.f,0,16,ramp);
            CHECK(m.x==100.f&&m.y==-8.f&&m.arrow_x==0.f&&m.arrow_y==-4.f&&m.label==0x73);
            m=drlight::exit_marker(1,150.f,40.f,5062,15,ramp);
            CHECK(m.x==150.f+16.f+float(double(ramp[4005])*4.0+4.0)&&m.y==34.f&&m.arrow_x==6.f&&m.arrow_y==0.f&&m.label==0x72);
            m=drlight::exit_marker(2,40.f,150.f,1,31,ramp);
            CHECK(m.x==40.f&&m.y==160.f+float(double(ramp[182])*4.0+4.0)&&m.arrow_y==4.f&&m.label==0x73);
            // The phase keeps the whole counter: 45 ticks is not exactly one turn (tick 5062 above reads index 4005,
            // not 4004). Past 2^31 the native fistp stores 0x80000000, so the index stays 0.
            m=drlight::exit_marker(1,150.f,40.f,45,0,ramp);CHECK(m.x==170.f);
            m=drlight::exit_marker(1,150.f,40.f,11796479,0,ramp);CHECK(m.x==166.f+float(double(ramp[8061])*4.0+4.0));
            m=drlight::exit_marker(1,150.f,40.f,11796480,0,ramp);CHECK(m.x==170.f);
            m=drlight::exit_marker(1,150.f,40.f,536870911,0,ramp);CHECK(m.x==170.f);
            m=drlight::exit_marker(1,150.f,40.f,536870912,0,ramp);CHECK(m.x==170.f);
            static float flat[8192];for(auto& v:flat)v=.7119709849357605f;
            m=drlight::exit_marker(3,17.074913024902344f,60.f,7,0,flat);
            CHECK(m.x==-5.772971153259277f && m.x!=17.074913024902344f-(20.f+4.f*.7119709849357605f));
            CHECK(drlight::exit_marker(-1,1,1,0,0,ramp).label==0&&drlight::exit_marker(4,1,1,0,0,ramp).label==0&&
                  drlight::exit_marker(1,1,1,0,0,nullptr).label==0);
        }
        drlight::GloomBridge bridge;
        CHECK(bridge.sample(4,10,true,false,.9f)==.9f);
        for(unsigned tick=11;tick<31;tick++)CHECK(bridge.sample(4,tick,true,true,tick%2?5.f:.9f)==.9f);
        CHECK(bridge.sample(4,33,true,true,5.f)==.9f);
        CHECK(bridge.sample(4,34,true,false,5.f)==.9f);
        CHECK(bridge.sample(4,36,true,false,5.f)==5.f);
        bridge={};
        CHECK(bridge.sample(4,34,true,false,.25f)==.25f);
        CHECK(bridge.sample(4,35,true,false,5.f)==5.f);
        CHECK(bridge.sample(5,35,true,true,5.f)==5.f);
        CHECK(bridge.sample(5,36,true,true,.9f)==.9f);
        CHECK(bridge.sample(5,37,false,true,5.f)==5.f);
        CHECK(bridge.sample(5,38,true,true,5.f)==5.f);
        CHECK(bridge.sample(5,39,true,true,1.f)==1.f);
        CHECK(std::isnan(bridge.sample(5,40,true,true,NAN)));
        drlight::RoomTint tint{};
        tint.epoch=9;tint.room=2;tint.size=100;tint.gloom=1;tint.second=86399;
        tint.tile_near[0]=1;tint.tile_far[1]=1;tint.actor_near[2]=.5f;
        CHECK(drlight::valid(tint));
        float rgb[3]{};
        {
            drlight::Corners lit{};
            for(unsigned i=0;i<4;i++){
                lit.rgb[i][0]=float(i);
                auto p=drlight::prop_corner(64,32,false,i,1,0);
                auto mirror=drlight::prop_corner(64,32,true,i,1,0);
                auto turned=drlight::prop_corner(64,32,false,i,0,1);
                CHECK(p.x==(i<2?-32:32)&&p.y==((i&1)?16:-16));
                CHECK(mirror.x==-p.x&&mirror.y==p.y);
                auto other=drlight::prop_corner(64,32,false,i,0,-1);
                auto mirrored=drlight::prop_corner(64,32,true,i,0,1);
                CHECK(turned.x==-p.y&&turned.y==p.x);
                CHECK(other.x==p.y&&other.y==-p.x);
                CHECK(mirrored.x==-p.y&&mirrored.y==-p.x);
                auto diagonal=drlight::prop_corner(64,32,false,i,.6f,.8f);
                CHECK(std::abs(diagonal.x-(.6f*p.x-.8f*p.y))<.001f);
                CHECK(std::abs(diagonal.y-(.6f*p.y+.8f*p.x))<.001f);
                CHECK(drlight::corner_light(lit,0,i/2,i%2)==i);
            }
            CHECK(drlight::corner_light(lit,0,.5f,.5f)==1.5f);
            CHECK(drlight::corner_light(lit,1,.5f,.5f)==0);
        }
        drlight::ambient_rgb(tint,0,0,false,rgb);CHECK(rgb[0]==1&&rgb[1]==0);
        drlight::ambient_rgb(tint,10,0,false,rgb);CHECK(std::abs(rgb[0]-1.f/6)<.00001f&&std::abs(rgb[1]-1.f/6)<.00001f);
        drlight::ambient_rgb(tint,0,0,true,rgb);CHECK(rgb[2]==.5f);
        auto close3=[](const float *a,float r,float g,float b){return std::abs(a[0]-r)<.00001f&&std::abs(a[1]-g)<.00001f&&std::abs(a[2]-b)<.00001f;};
        drlight::ambient_rgb_ex(tint,10,0,false,0,.5f,rgb);CHECK(close3(rgb,.25f,.25f,1.f/6));
        drlight::ambient_rgb_ex(tint,10,0,false,.5f,0,rgb);CHECK(close3(rgb,1.f/3,1.f/3,0));
        drlight::ambient_rgb_ex(tint,10,0,false,-1,2,rgb);CHECK(close3(rgb,1.f/3,1.f/3,1.f/3));
        drlight::ambient_rgb_ex(tint,10,0,false,0,0,rgb);CHECK(close3(rgb,1.f/6,1.f/6,0));
        auto wrong=tint;wrong.size=0;drlight::ambient_rgb(wrong,4,12,false,rgb);CHECK(rgb[0]==1&&rgb[1]==1&&rgb[2]==1);
        drlight::ambient_rgb_ex(wrong,4,12,false,0,.5f,rgb);CHECK(rgb[0]==1&&rgb[1]==1&&rgb[2]==1);
        {
            drlight::Corners local{};
            local.rgb[3][2]=1;
            drlight::actor_rgb(tint,0,0,&local,.25f,.5f,rgb);CHECK(rgb[2]==.625f);
            drlight::actor_rgb(tint,0,0,&local,1,1,rgb);CHECK(rgb[2]==1);
            drlight::actor_rgb(tint,0,0,nullptr,.5f,.5f,rgb);CHECK(rgb[2]==.5f);
            drlight::actor_rgb(wrong,0,0,&local,0,0,rgb);CHECK(close3(rgb,1,1,1));
        }
        drmission::TerrainCache cache;cache.reset(9);cache.rooms[2].complete=true;
        CHECK(cache.set_tint(tint)&&cache.rooms[2].tint.second==86399);
        {
            static drmission::TerrainOut out;
            out.reset(tint.epoch);CHECK(out.pending_palette==-1);
            out.pending_palette=2;
            auto other=tint;other.room=1;out.finish_palette(other);CHECK(out.pending_palette==2);
            other=tint;other.epoch++;out.finish_palette(other);CHECK(out.pending_palette==2);
            out.finish_palette(tint);CHECK(out.pending_palette==-1&&!out.last_tint.epoch);
            out.pending_palette=2;out.reset(tint.epoch+1);CHECK(out.pending_palette==-1);
        }
        {
            drmission::Frame f{};f.epoch=9;f.room=2;f.number=12;f.seat=1;f.room_columns=20;f.room_rows=22;
            auto &room=cache.rooms[2];room.width=20;room.height=22;
            drlight::Snapshot grid;grid.head.epoch=9;grid.head.room=2;
            drlight::Emitters sources{};sources.epoch=9;sources.room=2;
            drmission::RecoveryLighting kept;
            kept.capture(f,room,grid,sources,{950,980},1000);
            CHECK(kept.use(f,false,6400)&&kept.room.tint.second==86399);
            CHECK(!kept.room.complete&&kept.room.index.empty()&&kept.room.dict.empty());
            CHECK(kept.grid.head.epoch==9&&kept.sources.epoch==9);
            CHECK(!kept.use(f,true,6500)&&!kept.use(f,false,6600));
            for(int i=0;i<5;i++){
                kept.capture(f,room,grid,sources,{},1000);
                CHECK(!kept.grid.head.epoch&&!kept.sources.epoch);
                auto other=f;
                if(i==0)other.epoch++;if(i==1)other.room++;if(i==2)other.seat++;
                if(i==3)other.room_rows++;
                CHECK(!kept.use(other,false,i==4?11000:1300)&&!kept.until);
            }
        }
        wrong=tint;wrong.epoch=8;wrong.second=20;CHECK(cache.set_tint(wrong)&&cache.rooms[2].tint.second==86399);
        wrong=tint;wrong.room=3;CHECK(cache.set_tint(wrong)&&!cache.rooms[3].tint.epoch);
        {
            drmission::ArrivalLight start;
            drmission::Frame first{};first.epoch=tint.epoch;first.room=tint.room;first.number=1;
            CHECK(!start.match(first,100));
            auto bad=tint;bad.gloom=NAN;start.remember(bad,100);
            CHECK(!start.match(first,100));
            start.remember(tint,100);
            CHECK(start.match(first,101)&&!start.room.complete&&!start.room.loading);
            CHECK(!start.match(first,850));
            first.room++;CHECK(!start.match(first,101));
            first.room--;first.epoch++;CHECK(!start.match(first,101));
            first.epoch--;first.number=0;CHECK(!start.match(first,101));
            drmission::TerrainCache pending;pending.reset(tint.epoch);
            drmission::TerrainHead h{};h.epoch=tint.epoch;h.room=2;h.width=h.height=h.cells=h.runs=1;
            CHECK(pending.head(h)&&pending.set_tint(tint)&&!pending.ready(2));
            CHECK(pending.rooms[2].tint.epoch==tint.epoch);
            ++h.epoch;CHECK(pending.head(h)&&!pending.rooms[2].tint.epoch);
            CHECK(pending.set_tint(tint)&&!pending.rooms[2].tint.epoch);
        }
        wrong=tint;wrong.epoch=0;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.room=200;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.water[1]=-.01f;CHECK(!drlight::valid(wrong));wrong.water[1]=16.01f;CHECK(!drlight::valid(wrong));
        wrong.water[1]=std::nanf("");CHECK(!drlight::valid(wrong));wrong.water[1]=.75f;CHECK(drlight::valid(wrong));
        wrong=tint;wrong.reserved=255;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.precipitation=4000;CHECK(!cache.set_tint(wrong)); // indoors
        wrong.room=0;CHECK(drlight::valid(wrong));
        wrong.precipitation=10001;CHECK(!drlight::valid(wrong));
        wrong.precipitation=-10001;CHECK(!drlight::valid(wrong));
        wrong=tint;wrong.second=86400;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.size=16777217;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.gloom=NAN;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.actor_far[2]=INFINITY;CHECK(!cache.set_tint(wrong));
        wrong=tint;wrong.tile_near[0]=-.01f;CHECK(!cache.set_tint(wrong));
        {
            // Resend rule: the clock alone does not resend a tint; every drawn field and the epoch/room/size do.
            auto other=tint;other.second=12;CHECK(!drlight::tint_changed(tint,other)&&!drlight::tint_changed(other,tint));
            CHECK(!drlight::tint_changed(tint,tint));
            other=tint;other.epoch=10;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.room=3;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.size=101;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.gloom=1.0001f;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.tile_near[2]=1e-7f;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.tile_far[0]=.5f;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.actor_near[0]=.5f;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.actor_far[1]=.5f;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.water[2]=.5f;other.second=0;CHECK(drlight::tint_changed(tint,other));
            other=tint;other.reserved=1;CHECK(drlight::tint_changed(tint,other));
            auto outdoors=tint;outdoors.room=0;other=outdoors;other.precipitation=4000;
            CHECK(drlight::tint_changed(outdoors,other));
            CHECK(drlight::tint_changed(tint,drlight::RoomTint{})); // a guest's first tint always goes out
            auto copy=tint;CHECK(!drlight::tint_changed(tint,copy)&&copy.second==86399&&tint.second==86399); // inputs untouched
        }
        {
            // Wire round trip: the water colour crosses with the rest of the tint and a short body is refused.
            auto wet=tint;wet.room=0;wet.precipitation=4000;
            wet.water[0]=.25f;wet.water[1]=.5f;wet.water[2]=1.5f;CHECK(drlight::valid(wet));
            uint8_t bytes[drnet::MaxPacketBytes]{},fp[32]{},base[16]{3};
            drnet::Session guest{};guest.begin(false,fp,base);guest.phase=drnet::Phase::Ready;memcpy(guest.nonce,base,16);
            drnet::Packet packet{};
            CHECK(!drnet::encode(bytes,drnet::Type::RoomTint,1,base,&wet,sizeof(wet)-1));
            auto n=drnet::encode(bytes,drnet::Type::RoomTint,1,base,&wet,sizeof(wet));
            CHECK(n&&drnet::decode(bytes,n,packet)&&guest.accept(packet)&&packet.size==sizeof(wet));
            drlight::RoomTint back{};if(packet.body)memcpy(&back,packet.body,sizeof(back));
            CHECK(drlight::valid(back)&&!memcmp(&back,&wet,sizeof(back))&&back.water[2]==1.5f&&back.precipitation==4000);
            drmission::TerrainCache wet_cache;wet_cache.reset(9);wet_cache.rooms[0].complete=true;
            CHECK(wet_cache.set_tint(back)&&wet_cache.rooms[0].tint.water[1]==.5f&&wet_cache.rooms[0].tint.precipitation==4000);
        }
        {
            // Shop signs: the location record's fields, one sign's bounds, lookup and the ordered terrain stream.
            uint8_t rec[0x19c]{};
            rec[4]=1;rec[0x98]=3;
            const float border[3]={.5f,1.f,20.f},back[3]={.25f,0,1},text_rgb[3]={1,.75f,-1};
            memcpy(rec+0x74,border,12);memcpy(rec+0x80,back,12);memcpy(rec+0x8c,text_rgb,12);
            memcpy(rec+0x18,"Bob's\x01Shop",10);
            auto loc=drtile::read_sign_location(rec);
            CHECK(loc.flags==(drtile::SignShift|drtile::SignGlow)&&loc.border[1]==1.f&&loc.border[2]==16.f&&loc.back[0]==.25f);
            CHECK(loc.text_rgb[1]==.75f&&loc.text_rgb[2]==0.f&&!strcmp(loc.text,"Bob's?Shop")&&drtile::valid(loc));
            rec[4]=2;rec[0x98]=0;memset(rec+0x18,'A',0x60);
            loc=drtile::read_sign_location(rec);
            CHECK(loc.flags==0&&strlen(loc.text)==39&&drtile::sign_text_ok(loc.text));
            drtile::Sign s{};s.epoch=9;s.room=2;s.index=0;s.count=2;s.x=3;s.y=1;s.width=40;s.look=loc;
            auto s2=s;s2.index=1;s2.x=1;s2.y=2;s2.width=0;
            CHECK(drtile::valid(s)&&drtile::valid(s2)&&drtile::sign_key(s2)>drtile::sign_key(s));
            std::vector<drtile::Sign> list{s,s2};
            CHECK(drtile::sign_at(list,1,2)==&list[1]&&drtile::sign_at(list,3,1)==&list[0]);
            CHECK(!drtile::sign_at(list,1,1)&&!drtile::sign_at(list,-1,2)&&!drtile::sign_at(list,3,-1));
            auto bad=s;bad.epoch=0;CHECK(!drtile::valid(bad));
            bad=s;bad.room=200;CHECK(!drtile::valid(bad));
            bad=s;bad.reserved=1;CHECK(!drtile::valid(bad));
            bad=s;bad.spare=1;CHECK(!drtile::valid(bad));
            bad=s;bad.count=0;CHECK(!drtile::valid(bad));
            bad=s;bad.count=65;CHECK(!drtile::valid(bad));
            bad=s;bad.count=64;bad.index=63;CHECK(drtile::valid(bad));
            bad=s2;bad.index=2;CHECK(!drtile::valid(bad));
            bad=s;bad.x=512;CHECK(!drtile::valid(bad));
            bad=s;bad.y=512;CHECK(!drtile::valid(bad));
            bad=s;bad.x=511;bad.y=511;CHECK(drtile::valid(bad));
            bad=s;bad.width=-1;CHECK(!drtile::valid(bad));
            bad=s;bad.width=drtile::SignWidthMax+1;CHECK(!drtile::valid(bad));
            bad=s;bad.width=drtile::SignWidthMax;CHECK(drtile::valid(bad));
            bad=s;bad.look.flags=4;CHECK(!drtile::valid(bad));
            bad=s;bad.look.reserved[2]=1;CHECK(!drtile::valid(bad));
            bad=s;bad.look.back[1]=16.01f;CHECK(!drtile::valid(bad));
            bad=s;bad.look.text_rgb[0]=-.01f;CHECK(!drtile::valid(bad));
            bad=s;bad.look.border[2]=std::nanf("");CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[39]='A';CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[3]='\x7f';CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[3]='\x1f';CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[3]='\x80';CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[3]='\xef';CHECK(!drtile::valid(bad));
            bad=s;bad.look.text[0]='\xf0';bad.look.text[3]='\xff';CHECK(drtile::valid(bad)); // native text codes
            {
                uint8_t coded[0x19c]{};memcpy(coded+0x18,"\xf1" "SHOP\x80!",7);
                const auto l=drtile::read_sign_location(coded);
                CHECK(!strcmp(l.text,"\xf1" "SHOP?!")&&drtile::valid(l));
            }
            bad=s;bad.look.text[3]=0;CHECK(!drtile::valid(bad)); // bytes after the end must be zero
            bad=s;memset(bad.look.text,0,sizeof(bad.look.text));CHECK(drtile::valid(bad));
            CHECK(drnet::terrain_type(drnet::Type::RoomSigns)&&!drnet::unreliable_type(drnet::Type::RoomSigns));
            CHECK(drnet::body_bytes(drnet::Type::RoomSigns)==96&&drnet::type_valid(drnet::Type::RoomSigns));
            uint8_t bytes[drnet::MaxPacketBytes]{},fp[32]{},base[16]{4};
            drnet::Session guest{};guest.begin(false,fp,base);guest.phase=drnet::Phase::Ready;memcpy(guest.nonce,base,16);
            drnet::Packet packet{};
            CHECK(!drnet::encode(bytes,drnet::Type::RoomSigns,1,base,&s,sizeof(s)-1));
            CHECK(!drnet::encode_unreliable(bytes,drnet::Type::RoomSigns,1,base,&s,sizeof(s)));
            auto n=drnet::encode(bytes,drnet::Type::RoomSigns,1,base,&s,sizeof(s));
            CHECK(n&&drnet::decode(bytes,n,packet)&&guest.accept(packet)&&packet.size==sizeof(s));
            drtile::Sign back_sign{};if(packet.body)memcpy(&back_sign,packet.body,sizeof(back_sign));
            CHECK(!memcmp(&back_sign,&s,sizeof(s)));
            {
                drnet::Session host{};host.begin(true,fp,base);host.phase=drnet::Phase::Ready;memcpy(host.nonce,base,16);
                CHECK(!drnet::decode(bytes,n,packet)||!host.accept(packet)); // guests never send terrain
            }
            drmission::TerrainCache signs_cache;signs_cache.reset(9);
            auto& sroom=signs_cache.rooms[2];
            sroom.width=4;sroom.height=3;
            CHECK(signs_cache.set_sign(s)&&sroom.signs.empty()&&sroom.sign_pending.empty()); // room not loaded: dropped
            sroom.complete=true;
            CHECK(signs_cache.set_sign(s)&&sroom.signs.empty()&&sroom.sign_pending.size()==1); // shown only when complete
            CHECK(signs_cache.set_sign(s2)&&sroom.signs.size()==2&&sroom.sign_pending.empty());
            CHECK(signs_cache.set_sign(s2)&&sroom.signs.size()==2&&sroom.sign_pending.empty()); // repeated index: dropped
            CHECK(signs_cache.set_sign(s)&&sroom.sign_pending.size()==1&&sroom.signs.size()==2); // index 0 restarts aside
            {
                // A new list mid-list replaces the one arriving (the host restarted it).
                auto n0=s;n0.x=0;n0.y=0;auto n1=s2;n1.x=2;n1.y=2;
                CHECK(signs_cache.set_sign(n0)&&signs_cache.set_sign(n1)&&sroom.signs.size()==2&&
                      !memcmp(&sroom.signs[0],&n0,sizeof(n0))&&sroom.sign_pending.empty());
                CHECK(signs_cache.set_sign(s)&&sroom.sign_pending.size()==1);
            }
            auto skip=s2;skip.index=1;skip.x=2;skip.y=0;                              // before s in row order
            CHECK(signs_cache.set_sign(skip)&&sroom.sign_pending.size()==1);
            skip=s2;skip.count=3;CHECK(signs_cache.set_sign(skip)&&sroom.sign_pending.size()==1); // count changed mid-list
            skip=s2;skip.x=4;CHECK(signs_cache.set_sign(skip)&&sroom.sign_pending.size()==1);     // x 4 outside a 4-wide room
            skip=s2;skip.y=3;CHECK(signs_cache.set_sign(skip)&&sroom.sign_pending.size()==1);     // y 3 outside a 3-high room
            {
                auto restyled=s2;restyled.look.border[0]=.25f;                        // a script restyled the sign
                CHECK(signs_cache.set_sign(restyled)&&sroom.signs.size()==2&&sroom.sign_pending.empty()&&
                      sroom.signs[1].look.border[0]==.25f&&!memcmp(&sroom.signs[0],&s,sizeof(s)));
                std::vector<drtile::Sign> a{s,s2},b{s,restyled},none;
                CHECK(drtile::sign_digest(a)==drtile::sign_digest(std::vector<drtile::Sign>{s,s2})&&
                      drtile::sign_digest(a)!=drtile::sign_digest(b)&&drtile::sign_digest(none)==2166136261u);
            }
            CHECK(signs_cache.set_sign(s)&&signs_cache.set_sign(s2)&&sroom.signs.size()==2&&!memcmp(&sroom.signs[1],&s2,sizeof(s2)));
            auto other=s;other.epoch=8;
            CHECK(signs_cache.set_sign(other)&&sroom.signs.size()==2&&sroom.sign_pending.empty()); // another location's record
            other=s;other.room=3;CHECK(signs_cache.set_sign(other)&&signs_cache.rooms[3].signs.empty());
            other=s;other.x=4;CHECK(signs_cache.set_sign(other)&&sroom.sign_pending.empty()&&sroom.signs.size()==2); // bad first sign
            {
                auto t0=s;t0.count=3;t0.x=0;t0.y=0;auto t2=s;t2.count=3;t2.index=2;t2.x=1;t2.y=2;
                CHECK(signs_cache.set_sign(t0)&&signs_cache.set_sign(t2)&&sroom.sign_pending.size()==1); // index 1 skipped
                auto t1=t0;t1.index=1;                                                            // same tile again
                CHECK(signs_cache.set_sign(t1)&&sroom.sign_pending.size()==1);
                t1.x=1;CHECK(signs_cache.set_sign(t1)&&sroom.sign_pending.size()==2&&sroom.signs.size()==2);
                CHECK(signs_cache.set_sign(t2)&&sroom.signs.size()==3&&sroom.sign_pending.empty());
            }
            other=s;other.spare=7;CHECK(!signs_cache.set_sign(other));               // malformed: closes the peer
            other=s;other.room=drmission::TerrainRooms;CHECK(!signs_cache.set_sign(other));
        }
        {
            // _game_update_lighting's size by room class, exact and truncated like the native x87 fistp.
            CHECK(drlight::light_size(false,0.f)==2000&&drlight::light_size(true,0.f)==1500);
            CHECK(drlight::light_size(false,1.f)==10000&&drlight::light_size(true,1.f)==4500);
            CHECK(drlight::light_size(false,.5f)==6000&&drlight::light_size(true,.5f)==3000);
            float day;const uint32_t bits=0x3a23d70au;memcpy(&day,&bits,4); // 0.000625 - 1 ulp: float math gives 2005
            CHECK(drlight::light_size(false,day)==2004&&drlight::light_size(true,day)==1501);
            CHECK(drlight::light_size(true,.0013f)==1503); // (2000 + 5.2)*0.75 = 1503.9, truncated
        }
        drlight::LiveActivity activity{};
        activity.grid_ms=3000;activity.emitters_ms=100;
        CHECK(activity.grid(3100)&&!activity.emitters(3100));
        activity.emitters_ms=5500;
        CHECK(!activity.grid(5500)&&activity.emitters(5500));
        drlight::StaticFragment st{};st.epoch=1;st.room=2;st.terrain_digest=123;st.count=12;st.total=13;
        std::vector<drlight::StaticCell> fixed;
        for(unsigned i=0;i<13;i++)fixed.push_back({i,original[i].value});
        st.exit_edges=9;
        st.digest=drlight::static_digest(123,fixed,st.exit_edges);
        CHECK(st.digest!=drlight::static_digest(123,fixed,8));std::copy_n(fixed.begin(),12,st.cells);
        drlight::Room room;CHECK(!room.accept(st,12,123)&&!room.accept(st,13,321));
        auto invalid_edges=st;invalid_edges.exit_edges=16;
        CHECK(!room.accept(invalid_edges,13,123));
        CHECK(room.accept(st,13,123)&&!room.at(0));
        st.first=12;st.count=1;st.cells[0]=fixed[12];
        auto corrupt=st;corrupt.digest++;CHECK(!room.accept(corrupt,13,123));
        auto changed_edges=st;changed_edges.exit_edges=1;
        CHECK(!room.accept(changed_edges,13,123));
        CHECK(room.accept(st,13,123)&&room.at(12)&&!room.at(13)&&room.exit_edges==9);
        Session guest{},host{};uint8_t base[16]{9},fp[32]{},nonce[16]{};
        guest.begin(false,fp,base);host.begin(true,fp,base);guest.phase=host.phase=Phase::Ready;
        memcpy(guest.nonce,base,16);Session::derive_unreliable_nonce(base,true,nonce);
        Packet p{Type::LiveLight,0,{},nullptr,0,true,400};memcpy(p.nonce,nonce,16);
        CHECK(host.accept_unreliable(p)==UnreliableStatus::Invalid);
        p.nonce[0]^=1;CHECK(guest.accept_unreliable(p)==UnreliableStatus::Invalid);p.nonce[0]^=1;
        CHECK(guest.accept_unreliable(p)==UnreliableStatus::Accepted);
        p.useq=399;CHECK(guest.accept_unreliable(p)==UnreliableStatus::Accepted);
        CHECK(guest.accept_unreliable(p)==UnreliableStatus::Stale);
        p.useq=144;CHECK(guest.accept_unreliable(p)==UnreliableStatus::Stale);
        p.type=Type::PlayerMotion;p.useq=1;CHECK(guest.accept_unreliable(p)==UnreliableStatus::Accepted);
    }
    char version_text[6];
    snprintf(version_text,sizeof(version_text),"%u",unsigned(Version));
    CHECK(strcmp(version_text,VersionText)==0);
    {
        CHECK(drlocal::spectator_header(false,false,false));
        const drlocal::FinalCamera final_view{100,3,12};
        CHECK(final_view.bridge(100,3,12,true,true));
        CHECK(final_view.bridge(164,3,12,true,true));
        CHECK(!final_view.bridge(165,3,12,true,true));
        CHECK(!final_view.bridge(99,3,12,true,true));
        CHECK(!final_view.bridge(150,3,12,true,false));
        CHECK(!final_view.bridge(150,3,12,false,true));
        CHECK(!final_view.bridge(150,4,12,true,true));
        CHECK(!final_view.bridge(150,3,13,true,true));
        const drlocal::FinalCamera wrapped{0xfffffff0u,9,4};
        CHECK(wrapped.bridge(44,9,4,true,true));
        CHECK(!wrapped.bridge(49,9,4,true,true));
        const drlocal::FinalCamera empty_view{};
        CHECK(!empty_view.bridge(0,0,0,true,true));
        const drlocal::FinalCamera invalid_view{10,2,256};
        CHECK(!invalid_view.bridge(12,2,256,true,true));
        CHECK(!final_view.bridge(100,3,12,false,false));
        CHECK(final_view.tick==100);
        CHECK(drlocal::spectator_row(2,2,true)==56&&drlocal::spectator_row(2,1,true)==56);
        CHECK(drlocal::spectator_row(2,2,false)==32&&drlocal::spectator_row(2,4,true)==64);
        CHECK(!drlocal::spectator_header(true,false,false));
        CHECK(!drlocal::spectator_header(false,true,false));
        CHECK(!drlocal::spectator_header(false,false,true));
        CHECK(drlocal::departure_title("LEAVING") && drlocal::departure_title("EXITING ZOMBO TOWN"));
        CHECK(!drlocal::departure_title(nullptr) && !drlocal::departure_title("LEAVING now"));
        using namespace road_bench;
        CHECK(enabled("1") && !enabled(nullptr) && !enabled("") && !enabled("0") && !enabled("1extra"));
        CHECK(split_exit(nullptr)==SplitExit::Off&&split_exit("0")==SplitExit::Off);
        CHECK(split_exit("sewerX")==SplitExit::Off&&split_exit("garage ")==SplitExit::Off);
        CHECK(exit_pick(split_exit("1"),"LEAVING")==1);
        CHECK(exit_pick(split_exit("garage"),"The Way Out")==1);
        CHECK(exit_pick(split_exit("sewer"),"The Way Out")==0);
        CHECK(exit_pick(split_exit("sewer"),"OH NO!")==1);
        CHECK(exit_pick(SplitExit::Off,"OH NO!")==-1);
        CHECK(exit_pick(SplitExit::Garage,"The Way Out of the Tutorial")==-1);
        CHECK(exit_pick(SplitExit::Indoor,nullptr)==-1);
        CHECK(exit_pick(SplitExit::Indoor,"The Way Out")==-1);
        Route route;
        CHECK(!route.ready(false,false,true,false) && !route.ready(true,false,false,false));
        CHECK(!route.ready(true,false,true,true) && route.ready(true,false,true,false));
        CHECK(!route.equipment(0x4d14fc,0x4d1364));
        route.picked=true;
        CHECK(route.equipment(0x4d14fc,0x4d1364) && route.equipment(0x4d14fc,0x4d1374));
        CHECK(!route.equipment(0x4d14fc,0x4d1400) && !route.equipment(0x4d14bc,0x4d1364));
        route.submitted=true;CHECK(!route.equipment(0x4d14fc,0x4d1364));
        CHECK(!route.ready(true,true,true,false) && !route.ready(true,false,true,false));
        CHECK(!route.ready(false,false,true,false) && !route.picked && !route.submitted);
        CHECK(route.ready(true,false,true,false));
    }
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
        // Packets may arrive in pairs. Their host ticks still span separate render intervals.
        for(unsigned k=0;k<8;++k)
            r.push(5,3,1,int16_t(4*k),0,0,1000+((k+1)/2)*33,100+k,true);
        const int pos=r.draw(p2,5,true,1100).x;
        CHECK(pos>=10 && pos<=14 && r.draw(p2,5,true,1117).x>pos);
        r.push(5,3,1,500,0,0,1135); // a late scene cannot displace current motion
        CHECK(r.draw(p2,5,true,1135).x<32);
        CHECK(r.draw(p2,5,false,1135).x==p2.x);
        r.push(5,3,1,900,0,0,1150,109,true);
        CHECK(r.draw(p2,5,true,1150).x==900);
        r.push(5,3,1,907,0,0,2000,160,true);
        drmission::RenderPose exact{};
        CHECK(r.draw(p2,5,true,2000).x==900);
        CHECK(r.draw(p2,5,true,2025,&exact).x==904 && exact.blended && exact.x==225.875f);
        CHECK(r.draw(p2,5,true,2050).x==907);
        r.push(6,3,1,915,0,0,3000,200,true);
        CHECK(r.draw(p2,6,true,3000).x==915);
        r.reset();
        for(unsigned k=0;k<160;++k)
            r.push(5,3,1,int16_t(4*k),0,0,3500,200+k,true);
        const auto &batch=r.slots[1];
        CHECK(batch.poses[batch.count-1].at<=3500+batch.period+.001);
        CHECK(r.draw(p2,5,true,3500).x>600 && r.draw(p2,5,true,3580).x==636);
        r.reset();
        drmission::PlayerAnim swing{0,0,drmission::AttackSwinging};
        r.push(7,3,1,0,0,0,1000,0,true,&swing);
        swing.attack|=drmission::AttackHitPause;
        r.push(7,3,1,0,0,0,1167,0,true,&swing);
        r.draw(p2,7,true,1250,&exact);
        CHECK(std::abs(exact.swing_ms-10*guestanim::TickMs)<.001);
        r.draw(p2,7,true,1300,&exact);
        CHECK(std::abs(exact.swing_ms-10*guestanim::TickMs)<.001);
        r.draw(p2,7,true,1326,&exact);
        CHECK(exact.swing_ms>11*guestanim::TickMs);
        r.reset();
        for(unsigned k=0;k<12;++k)r.push(5,3,1,int16_t(4*k),0,0,4000+17*k,100+k,true);
        CHECK(r.draw(p2,5,true,4187).x>=37); // stable motion is drawn about 25 ms behind
        guestanim::HitTarget dense[drmission::Capacity+1]{};
        for(auto &z:dense)z={300,300,6,0};
        const auto clear=[](float,float){return false;};
        CHECK(!guestanim::swing_lands(10,10,1,0,24,dense,drmission::Capacity,clear));
        dense[drmission::Capacity-1]={22,10,6,0};
        CHECK(guestanim::swing_lands(10,10,1,0,24,dense,drmission::Capacity,clear));
        {
            using guestanim::attack_sample_ms;
            CHECK(attack_sample_ms(1000,993)==993);
            CHECK(attack_sample_ms(1000,1001)==1000);
            CHECK(std::fabs(attack_sample_ms(1000,980)-(1020-2*guestanim::TickMs))<.001);
            CHECK(attack_sample_ms(1000,960)==1000);
            CHECK(attack_sample_ms(1000,980,false)==1000);
            CHECK(attack_sample_ms(1000,990,false)==990);
            CHECK(attack_sample_ms(1000,940)==1000);
            guestanim::ZombieAttack arm;
            arm.observe(60,1000,123);
            arm.observe(49,1183,123);
            arm.observe(37,1383,123);
            arm.observe(60,1500,456);
            CHECK(arm.aim_at(999)==0&&arm.aim_at(1499)==123&&arm.aim_at(1500)==456);
            arm.observe(0,1580);
            CHECK(arm.aim_at(1579)==456&&arm.aim_at(1580)==0);
            arm.observe(60,1900,321);
            CHECK(arm.aim_at(1579)==0&&arm.aim_at(1900)==321);
            CHECK(attack_sample_ms(1000,0)==1000);
            guestanim::ZombieAttack z;
            const auto value=[&](double t){return z.value(t);};
            z.observe(60,1000);
            CHECK(value(999)==0&&value(1000)==60&&value(1034)==58);
            z.observe(57,1050);
            z.observe(0,1100);
            CHECK(value(1099)>0&&value(1100)==0);
            z.observe(60,1130);
            CHECK(value(1099)>0&&value(1120)==0&&value(1130)==60);
            z.observe(0,1100);
            CHECK(value(1148)==59);
            z.observe(48,1330);
            z.observe(36,1530);
            z.observe(60,1630);
            CHECK(value(1613)==31&&value(1629)==30&&value(1630)==60);
            z.observe(59,1647);
            CHECK(value(1613)==31&&value(1647)==59);
            z.observe(42,1800);
            CHECK(value(1148)==0&&value(1801)==42);
            z.observe(39,1840);
            CHECK(value(1849)==39);
            z.observe(39,1840);
            CHECK(value(1850)==39);
            z.observe(0,1900);
            CHECK(value(1900)==0);
        }
        guestanim::HumanSwing npc;
        constexpr double tick=guestanim::TickMs;
        npc.observe(14,0,1000);
        npc.observe(4,3,1000+12*tick);
        CHECK(std::abs(npc.elapsed(1000+13*tick)-10)<.001);
        npc.observe(4,0,1000+15*tick);
        npc.observe(2,0,1000+17*tick);
        CHECK(std::abs(npc.elapsed(1000+17*tick)-12)<.001);
        npc.observe(0,0,1000+19*tick);
        npc.observe(14,0,1600);
        CHECK(std::abs(npc.elapsed(1600+12*tick)-12)<.001);
        r.reset();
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
        drlocal::MenuFocus focus;
        auto selected=[&](int player,bool valid,bool hit,int screen=1){
            return focus.show(player,focus.navigating(screen),valid,hit);
        };
        CHECK(!selected(0,true,false));
        CHECK(selected(0,false,true)&&!selected(1,true,true));
        focus.input(0x300,40,0,0,1,true);CHECK(!selected(0,true,false));
        focus.input(0x300,80,0,0,1,true);CHECK(selected(0,true,false)&&!selected(0,false,true));
        CHECK(!selected(0,true,false,2));
        focus.input(0x300,26,0,0,1,false);CHECK(!selected(0,true,false));
        focus.input(0x300,22,0,0,1,true);CHECK(selected(0,true,false));
        focus.input(0x400,0,0,0,1,true);CHECK(!selected(0,true,false)&&selected(0,true,true));
        focus.input(0x200,0,11,0,1,true);CHECK(!selected(0,true,true));
        focus.input(0x650,0,1,1200,1,true);CHECK(!selected(0,true,false));
        focus.input(0x650,0,0,-22000,1,true);CHECK(selected(0,true,false,2));
        focus.input(0x401,0,0,0,1,true);CHECK(!selected(0,true,false));
        focus.input(0x651,0,0,0,1,true);CHECK(selected(1,true,false));
        focus.input(0x654,0,0,0,1,true);CHECK(!selected(1,true,false));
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
        // Part D blood: event validation, host log, guest dedup, native RNG replay and the bit simulation.
        using namespace drblood;
        CHECK(sizeof(Event)==36&&EventsHeader==8&&sizeof(Events)==8+36*EventCap);
        Event v{};v.seq=1;v.rng=0x12345678;v.x=100;v.y=200;v.z=-4;v.vx=2;v.vy=-1;v.kind=Spray;v.count=5;v.red=1;
        CHECK(valid(v));
        {Event b=v;b.seq=0;CHECK(!valid(b));}
        {Event b=v;b.kind=Casing;CHECK(!valid(b));b.count=1;b.casing_vz=-768;b.casing_spin=512;CHECK(valid(b));
         b.variant=3;CHECK(!valid(b));b.variant=2;b.casing_spin=2561;CHECK(!valid(b));b.kind=255;CHECK(!valid(b));}
        // Sweat (Protocol 33): one drop, red holds the facing.
        {Event b=v;b.kind=Sweat;CHECK(!valid(b));b.count=1;CHECK(valid(b));b.red=0;CHECK(valid(b));b.red=2;CHECK(!valid(b));}
        {Event b=v;b.red=2;CHECK(!valid(b));}
        {Event b=v;b.variant=1;CHECK(!valid(b));}
        {Event b=v;b.count=0;CHECK(!valid(b));b.count=SprayMax;CHECK(valid(b));b.count=SprayMax+1;CHECK(!valid(b));}
        {Event b=v;b.kind=Drop;CHECK(!valid(b));b.count=1;CHECK(valid(b));}
        {Event b=v;b.x=std::nanf("");CHECK(!valid(b));b.x=8705;CHECK(!valid(b));b.x=-513;CHECK(!valid(b));b.x=8704;CHECK(valid(b));}
        {Event b=v;b.y=INFINITY;CHECK(!valid(b));b.y=-512;CHECK(valid(b));}
        {Event b=v;b.z=1025;CHECK(!valid(b));b.z=-1024;CHECK(valid(b));}
        {Event b=v;b.vx=64.5f;CHECK(!valid(b));b.vx=0;b.vy=-65;CHECK(!valid(b));}
        Events e{};e.epoch=7;e.room=3;e.count=2;e.events[0]=v;e.events[1]=v;e.events[1].seq=2;
        {Event shell{};shell.seq=2;shell.kind=Casing;shell.count=1;shell.variant=2;shell.vx=1;shell.casing_vz=-256;shell.casing_spin=512;
         Events packet=e;packet.events[1]=shell;CHECK(valid(packet,EventsHeader+2*sizeof(Event)));
         Sim sim{};sim.spawn(packet.events[1],[](float,float){return 0.f;},[](float,float,float*,float*){});
         CHECK(sim.count==1&&sim.bits[0].variant==42&&sim.bits[0].spin==2);
         sim.step([](float,float){return Surface{true,false,false};},[]{return 0;},[](int lo,int){return lo;});
         CHECK(sim.bits[0].x==1&&sim.bits[0].z<0&&sim.bits[0].angle==2);
         sim.step([](float,float){return Surface{false,false,false};},[]{return 0;},[](int lo,int){return lo;});
         CHECK(sim.count==1&&sim.bits[0].vx==-1&&sim.bits[0].x==2);}
        const size_t two=EventsHeader+2*sizeof(Event);
        CHECK(valid(e,two)&&!valid(e,two-1)&&!valid(e,two+sizeof(Event)));
        {Events b=e;b.epoch=0;CHECK(!valid(b,two));}
        {Events b=e;b.room=200;CHECK(!valid(b,two));b.room=199;CHECK(valid(b,two));}
        {Events b=e;b.reserved=1;CHECK(!valid(b,two));}
        {Events b=e;b.count=0;CHECK(!valid(b,EventsHeader));}
        {
            // A ninth event, otherwise valid, directly after a full record: the count cap alone rejects it.
            struct {Events e;Event extra;} big{};
            big.e=e;big.e.count=EventCap;
            for(unsigned i=0;i<EventCap;i++){big.e.events[i]=v;big.e.events[i].seq=i+1;}
            CHECK(valid(big.e,sizeof(Events)));
            big.extra=v;big.extra.seq=EventCap+1;big.e.count=EventCap+1;
            CHECK(!valid(big.e,sizeof(Events)+sizeof(Event)));
        }
        {Events b=e;b.events[1].seq=1;CHECK(!valid(b,two));b.events[1].seq=0;CHECK(!valid(b,two));}
        {Events b=e;b.events[0].seq=0xffffffffu;b.events[1].seq=1;CHECK(valid(b,two));}
        {Events b=e;b.events[1].kind=4;CHECK(!valid(b,two));}
        // Wire: unreliable, host to guest only, whole events only, a replayed counter is stale.
        CHECK(drnet::type_valid(drnet::Type::BloodEvents)&&drnet::unreliable_type(drnet::Type::BloodEvents));
        CHECK(drnet::body_size_ok(drnet::Type::BloodEvents,two)&&drnet::body_size_ok(drnet::Type::BloodEvents,sizeof(Events)));
        CHECK(!drnet::body_size_ok(drnet::Type::BloodEvents,EventsHeader)&&!drnet::body_size_ok(drnet::Type::BloodEvents,two+1)&&
              !drnet::body_size_ok(drnet::Type::BloodEvents,sizeof(Events)+sizeof(Event))&&!drnet::body_size_ok(drnet::Type::BloodEvents,7));
        {
            uint8_t bytes[drnet::MaxPacketBytes]{},fp[32]{},base[16]{3},nonce[16]{},reverse[16]{};
            drnet::Session guest{},host{};guest.begin(false,fp,base);host.begin(true,fp,base);
            guest.phase=host.phase=drnet::Phase::Ready;memcpy(guest.nonce,base,16);memcpy(host.nonce,base,16);
            drnet::Session::derive_unreliable_nonce(base,true,nonce);drnet::Session::derive_unreliable_nonce(base,false,reverse);
            drnet::Packet packet{};
            auto n=drnet::encode_unreliable(bytes,drnet::Type::BloodEvents,40,nonce,&e,two);
            CHECK(n==drnet::UnreliableHeaderBytes+two&&drnet::decode(bytes,n,packet)&&packet.unreliable&&packet.size==two);
            Events back{};memcpy(&back,packet.body,packet.size);
            CHECK(!memcmp(&back,&e,two)&&valid(back,packet.size));
            CHECK(guest.accept_unreliable(packet)==drnet::UnreliableStatus::Accepted);
            CHECK(guest.accept_unreliable(packet)==drnet::UnreliableStatus::Stale);
            CHECK(host.accept_unreliable(packet)==drnet::UnreliableStatus::Invalid);
            // Its own window: a newer PlayerMotion counter does not make blood stale.
            drmission::PlayerMotion pm{};
            n=drnet::encode_unreliable(bytes,drnet::Type::PlayerMotion,90,nonce,&pm,sizeof(pm));
            CHECK(drnet::decode(bytes,n,packet)&&guest.accept_unreliable(packet)==drnet::UnreliableStatus::Accepted);
            n=drnet::encode_unreliable(bytes,drnet::Type::BloodEvents,41,nonce,&e,two);
            CHECK(drnet::decode(bytes,n,packet)&&guest.accept_unreliable(packet)==drnet::UnreliableStatus::Accepted);
            n=drnet::encode_unreliable(bytes,drnet::Type::BloodEvents,42,reverse,&e,two);
            CHECK(drnet::decode(bytes,n,packet)&&guest.accept_unreliable(packet)==drnet::UnreliableStatus::Invalid);
            CHECK(!drnet::encode_unreliable(bytes,drnet::Type::BloodEvents,43,nonce,&e,two+1));
            n=drnet::encode(bytes,drnet::Type::BloodEvents,1,base,&e,two);
            CHECK(!n||!drnet::decode(bytes,n,packet)||!guest.accept(packet));
        }
        // Host log: per room, within RepeatMs, newest EventCap, oldest first; a new epoch restarts the numbers.
        HostLog log{};
        CHECK(log.record(7,2,v,1000)==1&&log.record(7,2,v,1010)==2&&log.record(7,3,v,1020)==3&&log.record(7,2,v,1030)==4);
        Events out{};
        CHECK(log.collect(7,2,1050,out)==3&&out.epoch==7&&out.room==2&&out.events[0].seq==1&&out.events[2].seq==4);
        CHECK(valid(out,EventsHeader+out.count*sizeof(Event)));
        CHECK(log.collect(7,2,1101,out)==2&&out.events[0].seq==2);
        CHECK(log.collect(7,2,1131,out)==0&&out.count==0);
        CHECK(log.collect(7,3,1050,out)==1&&out.events[0].seq==3);
        CHECK(log.collect(8,2,1050,out)==0&&log.collect(0,2,1050,out)==0);
        CHECK(log.collect(7,2,999,out)==0);
        for(int i=0;i<12;i++)log.record(7,5,v,2000);
        CHECK(log.collect(7,5,2000,out)==EventCap&&out.events[0].seq==9&&out.events[EventCap-1].seq==16);
        for(int i=0;i<40;i++)log.record(7,6,v,3000);
        CHECK(log.size==LogCap&&log.collect(7,6,3000,out)==EventCap&&out.events[EventCap-1].seq==56);
        CHECK(log.record(9,2,v,4000)==1&&log.size==1&&log.collect(7,2,4000,out)==0);
        // Guest dedup: each sequence plays once in a 64-wide window; a new epoch starts over.
        Seen seen{};
        CHECK(seen.fresh(1,5)&&!seen.fresh(1,5)&&seen.fresh(1,3)&&!seen.fresh(1,3)&&seen.fresh(1,4));
        CHECK(seen.fresh(1,68)&&!seen.fresh(1,4)&&seen.fresh(1,6)&&!seen.fresh(1,6)&&!seen.fresh(1,0));
        CHECK(seen.fresh(1,1000)&&!seen.fresh(1,68)&&seen.fresh(2,5)&&!seen.fresh(2,5));
        // The native draw RNG, reference values from the disassembly of _rnd, _frnd and _rnd5050.
        Mrand r{1};
        // Reference words from the native step (0x405cd3..0x405cfb). The live host registration
        // confirmed it: a 6-bit spray moved the game's word exactly 18 steps, a drop 2.
        CHECK(r.next()==24869&&r.seed==0x612541f5u&&r.next()==39114&&r.next()==13015&&r.seed==0x32d7bd32u&&r.next()==35898);
        r.seed=0x12345678u;
        CHECK(std::abs(r.frnd(0,360)-313.296417f)<.0001f&&r.seed==0xdec959f8u);
        {Mrand w{0x1c6da6cfu};for(int i=0;i<18;i++)w.next();CHECK(w.seed==0xadde4c65u);}
        {Mrand w{0xb59c7cffu};w.next();w.next();CHECK(w.seed==0xe5a44857u);}
        CHECK(r.rnd(3,0)==3&&r.seed==0x738f89b8u&&r.coin()==0&&r.seed==0xea521258u);
        {Mrand q{77};for(int i=0;i<200;i++){const int k=q.rnd(2,5);CHECK(k>=2&&k<=5);const float f=q.frnd(2,3);CHECK(f>=2&&f<=3);}}
        // Spawn replays the native order: angle, speed, then (spray) the upward speed.
        auto fake_xy=[](float angle,float speed,float *x,float *y){*x=speed;*y=angle/360.f;};
        Sim sim{};sim.place(7,3);
        {
            Mrand a{v.rng};Mrand expect{v.rng};
            sim.spawn(v,[&](float lo,float hi){return a.frnd(lo,hi);},fake_xy);
            CHECK(sim.count==5&&a.seed!=v.rng);
            const float angle=expect.frnd(0,360),speed=expect.frnd(0,1),up=expect.frnd(2,3);
            const Bit &b=sim.bits[0];
            CHECK(b.x==100&&b.y==200&&b.z==-4&&b.state==2&&b.life==180&&b.fade==45&&b.scale==1&&b.layer==0);
            CHECK(std::abs(b.vx-(speed+.5f))<1e-6f&&std::abs(b.vy-(angle/360.f-.25f))<1e-6f&&std::abs(b.vz+up)<1e-6f);
            CHECK(std::abs(b.r-.894f)<1e-6f&&std::abs(b.g-.109f)<1e-6f);
        }
        {
            Event d=v;d.kind=Drop;d.count=1;d.red=0;
            Mrand a{9};Mrand expect{9};
            sim.spawn(d,[&](float lo,float hi){return a.frnd(lo,hi);},fake_xy);
            const float angle=expect.frnd(0,360),speed=expect.frnd(0,.25f);
            const Bit &b=sim.bits[5];
            CHECK(sim.count==6&&a.seed==expect.seed&&b.y==208&&b.z==-8&&std::abs(b.vz+.3f)<1e-6f&&b.state==1&&b.scale==.5f);
            CHECK(std::abs(b.vx-(speed+1))<1e-6f&&std::abs(b.vy-(angle/360.f-.5f))<1e-6f&&b.r==.1f);
        }
        {
            // Sweat: the drop, then white, 4 up, 4 to the facing side, 0.5 more upward, the sweat sprite, state -1,
            // flipped when facing left; it lands as a cyan splat for 30 ticks from the particle base, no stain state.
            Sim w{};w.place(7,3);
            Event d=v;d.kind=Sweat;d.count=1;d.red=1;
            Mrand a{9};Mrand expect{9};
            w.spawn(d,[&](float lo,float hi){return a.frnd(lo,hi);},fake_xy);
            const float angle=expect.frnd(0,360),speed=expect.frnd(0,.25f);(void)angle;
            const Bit &b=w.bits[0];
            CHECK(w.count==1&&a.seed==expect.seed&&b.x==104&&b.y==208&&b.z==-12&&std::abs(b.vz+.8f)<1e-6f&&b.state==-1);
            CHECK(b.r==1&&b.g==1&&b.b==1&&b.sweat_sprite==1&&b.variant==0x9b&&b.flip==0&&std::abs(b.vx-(speed+1))<1e-6f);
            d.red=0;w.spawn(d,[&](float lo,float hi){return a.frnd(lo,hi);},fake_xy);
            CHECK(w.count==2&&w.bits[1].x==96&&w.bits[1].flip==1);
            Mrand l{5};
            for(int t=0;t<40&&w.bits[0].state==-1;t++)
                w.step([](float,float){return Surface{true,false,false};},[&]{return l.coin();},[&](int lo,int hi){return l.rnd(lo,hi);});
            const Bit &s=w.bits[0];
            CHECK(s.state==-2&&s.layer==3&&s.r==0&&s.g==1&&s.b==1&&s.life==30&&s.fade==30&&s.sweat_sprite==0&&
                  s.variant>=0x10&&s.variant<=0x13&&s.z==0&&s.vz==0);
            for(int t=0;t<31;t++)w.step([](float,float){return Surface{true,false,false};},[&]{return l.coin();},[&](int lo,int hi){return l.rnd(lo,hi);});
            CHECK(w.count==0);
        }
        // Flight, landing, the brief surface, a missing tile and expiry.
        Mrand land{5};
        auto coin=[&]{return land.coin();};auto rnd=[&](int lo,int hi){return land.rnd(lo,hi);};
        auto open=[](float,float){return Surface{true,false,false};};
        {
            Sim s=sim;
            for(int t=0;t<60;t++)s.step(open,coin,rnd);
            CHECK(s.count==6);
            for(unsigned i=0;i<s.count;i++){
                const Bit &b=s.bits[i];
                CHECK(b.state==0&&b.layer==3&&b.z==0&&b.vx==0&&b.vz==0&&b.life<=300&&b.fade==180&&b.start==300&&b.scale<=1.f);
                CHECK(i<5?(b.variant>=0x14&&b.variant<=0x17):(b.variant>=0x10&&b.variant<=0x13));
            }
            CHECK(Sim::alpha(s.bits[0])==1.f);
            for(int t=0;t<300;t++)s.step(open,coin,rnd);
            CHECK(s.count==0);
        }
        {
            Sim s=sim;s.step([](float,float){return Surface{true,true,true};},coin,rnd);
            CHECK(s.count==6&&s.bits[0].state==0&&s.bits[0].life==30&&s.bits[0].fade==30);
            Bit b=s.bits[0];b.life=9;CHECK(std::abs(Sim::alpha(b)-10.f/30.f)<1e-6f);
            Sim gone=sim;gone.step([](float,float){return Surface{false,false,false};},coin,rnd);
            CHECK(gone.count==0);
        }
        {
            Sim s=sim;
            const float before=s.bits[0].vz;
            s.step(open,coin,rnd);
            CHECK(s.bits[0].life==179&&s.bits[0].start==180&&std::abs(s.bits[0].vz-(before+.15f))<1e-6f&&std::abs(s.bits[0].scale-.99f)<1e-6f);
            CHECK(s.bits[5].scale>.5f&&s.bits[5].scale<=1.f);
            for(int t=0;t<8;t++)s.step([](float,float){return Surface{true,false,false};},coin,rnd);
        }
        {
            Sim s{};s.place(7,3);Event full=v;full.count=SprayMax;
            for(int i=0;i<13;i++){Mrand a{unsigned(i+1)};s.spawn(full,[&](float lo,float hi){return a.frnd(lo,hi);},fake_xy);}
            CHECK(s.count==BitCap);
            s.place(7,3);CHECK(s.count==BitCap);s.place(7,4);CHECK(s.count==0);
            s.spawn(v,[&](float lo,float hi){return land.frnd(lo,hi);},fake_xy);s.place(8,4);CHECK(s.count==0);
        }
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
        {
            DoorFollow wait{};
            for(unsigned j=0;j<30;j++)CHECK(!wait.waiting(4,2,2,3,100+j));
            CHECK(wait.waiting(4,2,2,3,130));
            CHECK(!wait.waiting(4,1,2,3,131)&&!wait.waiting(4,1,2,3,170));
            CHECK(!wait.waiting(4,1,2,2,171)&&!wait.waiting(4,4,2,3,172));
            CHECK(follower_at_door(50,38,56,24,3,1,0));
            CHECK(!follower_at_door(47,38,56,24,3,1,0)&&!follower_at_door(56,43,56,24,3,1,0));
            CHECK(!follower_at_door(50,38,55,24,3,1,0)&&!follower_at_door(50,38,56,24,3,1,2));
            CHECK(!follower_at_door(NAN,38,56,24,3,1,0));
        }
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
        {
            // A door packet replaced before any tick applied it still drives one tick, then the newer packet.
            DoorTap tap;const DoorIntent none{};
            tap.replace(d,101,0,127,40,39,none,-127,0);
            CHECK(tap.active(10) && tap.useq==40 && tap.ack==101 && tap.y==127 && same_door(tap.door,d));
            tap.replace(none,0,-127,0,41,39,none,-127,0);   // a third packet: the oldest tap keeps its tick
            CHECK(tap.useq==40);
            CHECK(tap.take(11) && tap.take(11) && tap.active(11) && !tap.active(12));
            CHECK(!tap.take(12) && !tap.useq);
            tap.replace(d,101,0,127,40,40,none,-127,0);     // already applied by a tick
            CHECK(!tap.useq);
            tap.replace(d,101,0,127,40,39,d,0,127);         // the newer packet drives the same crossing
            CHECK(!tap.useq);
            tap.replace(d,101,0,127,40,39,d,-127,0);        // same intent, new direction
            CHECK(tap.useq==40);tap={};
            tap.replace(none,101,0,127,40,39,none,-127,0);  // no intent
            CHECK(!tap.useq);
            tap.replace(d,101,0,0,40,39,none,-127,0);       // no direction
            CHECK(!tap.useq);
            tap.replace(d,101,0,127,0,0,none,-127,0);       // no packet
            CHECK(!tap.useq);
            auto other=d;++other.x;CHECK(!same_door(d,other));other=d;++other.room;CHECK(!same_door(d,other));
            other=d;++other.generation;CHECK(!same_door(d,other));other=d;++other.y;CHECK(!same_door(d,other));
            other=d;++other.id;CHECK(!same_door(d,other) && same_door(d,d));
            tap.replace(d,101,0,127,40,39,none,0,0);CHECK(tap.take(5));
            tap.replace(d,101,0,127,42,40,none,0,0);        // after its tick a new tap can start
            CHECK(tap.useq==42 && !tap.used);
        }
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
            {OwnMotion o{};o.flags=OwnPresent|OwnChainsaw;o.gain=1.f;o.damp=.5f;CHECK(valid_own_motion(o));o.flags=OwnPresent|OwnCarrying|OwnDoorReady;CHECK(!valid_own_motion(o));}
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
            CHECK(OwnPrediction::correction_ms(4,true)==65.f&&OwnPrediction::correction_ms(4,false)==100.f);
            CHECK(OwnPrediction::correction_ms(8,true)==80.f&&OwnPrediction::correction_ms(25,true)==100.f);
            auto burst=stopped;
            burst.reconcile(s,self,host,walk,2,35050);
            CHECK(burst.still_anchors==2 && burst.blend_ms==OwnPrediction::RestBlendMs);
            burst.reconcile(s,self,host,walk,2,35100);
            CHECK(burst.still_anchors==2 && burst.blend_ms==OwnPrediction::RestBlendMs);
            burst.reconcile(s,self,{101,100,0,0},walk,2,35110);
            CHECK(!burst.still_anchors && burst.blend_ms==OwnPrediction::BlendMs);
            burst.reconcile(s,self,host,walk,2,35120);
            CHECK(burst.still_anchors==2);
            burst.reconcile(s,self,host,walk,2,200000);
            burst.reconcile(s,self,host,walk,2,200050);
            CHECK(!burst.still_anchors && burst.blend_ms==OwnPrediction::BlendMs);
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
        // A solid prop occupies a rectangle, with a rounded contact at each corner.
        // Its native collision center can differ from the drawn sprite's X.
        {
            Scene furniture=s;
            furniture.header.count=1;
            Actor &rack=furniture.actors[0];
            rack.kind=3;rack.room=furniture.header.room;rack.x=84*4;rack.y=100*4;
            rack.pose=PropBlocker|PropNotMelee;rack.upper=uint8_t(-16);encode_hit_box(rack,16.f,8.f);
            CHECK(prop_blocks(rack)&&!has_hit_box(rack));
            MoveParams walk_with_radius=walk;walk_with_radius.radius=6.f;
            {
                OwnPrediction p{};p.valid=true;p.params=walk_with_radius;
                p.epoch=furniture.header.epoch;p.room=furniture.header.room;p.id=9;p.generation=2;
                p.last_draw={124.f,100.f};p.last_draw_us=100000;
                Actor hero{};hero.id=9;hero.generation=2;hero.room=p.room;hero.kind=1;
                HoldView hold{};hold.begin(p,110000);
                CHECK(hold.settle(furniture,hero,{112,100},116667).x>122.f);
                CHECK(hold.shown.x<123.f&&hold.shown.y==100.f);
                for(int j=2;j<=9;j++)hold.settle(furniture,hero,{112,100},100000+16667*j);
                CHECK(hold.since&&hold.settle(furniture,hero,{112,100},270000).x==112.f);
                CHECK(hold.settle(furniture,hero,{118,100},286667).x<114.f);
                hold.begin(p,110000,true);
                for(int j=1;j<=34;j++)
                    CHECK(hold.settle(furniture,hero,{112,100},100000+16667*j).x==124.f);
                hold.wait_until=0;
                auto restored=hold.settle(furniture,hero,{117,100},700000);
                CHECK(restored.x>122.f&&restored.x<124.f);
                for(int j=1;j<=5;j++)hold.settle(furniture,hero,{117,100},700000+j*16667);
                CHECK(hold.shown.x==117.f);
                hold.begin(p,110000,true);
                for(int j=1;j<=62;j++)hold.settle(furniture,hero,{112,100},100000+16667*j);
                CHECK(hold.shown.x<124.f&&hold.shown.x>120.f);
                CHECK(p.last_draw.x==124.f&&p.last_draw_us==100000);
                hold.begin(p,110000);++hero.generation;
                CHECK(hold.settle(furniture,hero,{112,100},116667).x==112.f&&!hold.since);
                --hero.generation;
                hold.begin(p,110000);CHECK(hold.settle(furniture,hero,{165,100},116667).x==165.f);
                hold.begin(p,110000);CHECK(hold.settle(furniture,hero,{101,100},116667).x==101.f);
                hold.begin(p,110000);CHECK(hold.settle(furniture,hero,{112,100},155000).x==112.f);
                hold.begin(p,160000);CHECK(!hold.since);
                hold.begin(p,110000);furniture.tiles[6].solid|=1ull<<7;
                CHECK(hold.settle(furniture,hero,{112,100},116667).x==112.f);
                furniture.tiles[6].solid&=~(1ull<<7);
            }
            MoveState approach{44.f,100.f};
            for(int i=0;i<80;i++)native_step(furniture,approach,walk_with_radius,127,0);
            CHECK(approach.x==58.f&&approach.y==100.f&&approach.vx==0.f);
            for(int i=0;i<15;i++)native_step(furniture,approach,walk_with_radius,-127,0);
            CHECK(approach.x<58.f);
            MoveState elsewhere{44.f,100.f};++rack.room;
            for(int i=0;i<80;i++)native_step(furniture,elsewhere,walk_with_radius,127,0);
            CHECK(elsewhere.x>70.f);--rack.room;
            auto noclip=walk_with_radius;noclip.flags|=OwnNoCollide;
            MoveState through{44.f,100.f};
            for(int i=0;i<80;i++)native_step(furniture,through,noclip,127,0);
            CHECK(through.x>70.f);
            float px=62.f,py=91.f;
            clip_prop_overlap(furniture,6.f,px,py);
            CHECK(px<62.f&&py<91.f);
            OwnPrediction draw{};Actor own{};
            own.id=1;own.generation=5;own.room=furniture.header.room;
            draw.valid=true;draw.id=1;draw.generation=5;draw.room=own.room;draw.params=walk_with_radius;
            draw.state={58.f,100.f};draw.err_x=4.f;
            CHECK(draw.draw_position(own,0,&furniture).x==58.f);
            // A grounded prop can briefly overlap the authoritative footprint.
            // Reproduce the 3.75 px projection at input 978 from send-control10.
            {
                const MoveState anchor{61.75f,100.f};
                const ReplayContacts contact{nullptr,0,&anchor};
                MoveState body=anchor;
                native_thing_move(furniture,body,walk_with_radius,contact);
                CHECK(body.x==anchor.x);
                body.vx=-.5f;
                native_thing_move(furniture,body,walk_with_radius,contact);
                CHECK(body.x==61.25f&&body.vx==-.5f);
                body.vx=1.f;
                native_thing_move(furniture,body,walk_with_radius,contact);
                CHECK(body.x==61.25f&&body.vx==0.f);
                body={58.f,100.f,1.f};
                native_thing_move(furniture,body,walk_with_radius,contact);
                CHECK(body.x==58.f);
                // Two recorded contacts from the corner and boundary stress cases.
                const MoveState corner{188.4762f,414.2917f};
                float tx=188.1f,ty=414.9f;
                CHECK(anchored_face(tx,ty,193.5f,422.5f,5.f,6.8f,5.f,corner,nullptr));
                CHECK(ty<=414.31f&&tx<188.1f);
                const MoveState edge{53.426f,.9124f};
                tx=54.41f;ty=2.23f;
                CHECK(anchored_face(tx,ty,52.25f,11.25f,5.f,6.8f,5.f,edge,nullptr));
                CHECK(anchored_face(tx,ty,49.f,0.f,5.f,7.5f,5.f,edge,nullptr));
                CHECK(tx==54.41f&&std::abs(ty-edge.y)<.001f);
                CHECK(!anchored_face(tx,ty,49.f,0.f,5.f,7.5f,5.f,{49.f,0.f},nullptr));
                CHECK(!anchored_face(tx,ty,49.f,0.f,5.f,7.5f,5.f,{53.5f,7.f},nullptr));
                auto landing=draw;
                landing.state=anchor;landing.err_x=0.f;
                landing.epoch=furniture.header.epoch;
                landing.last_host_us=100;landing.last_host_x=anchor.x;landing.last_host_y=anchor.y;
                CHECK(landing.draw_position(own,101,&furniture).x==anchor.x);
                CHECK(landing.draw_position(own,75101,&furniture).x==58.f);
                ++landing.epoch;
                CHECK(landing.draw_position(own,101,&furniture).x==58.f);
                for(float side:{-1.f,1.f}){
                    MoveState top{80.f,100.f+side*10.f},v=top;
                    v.vy=-side;
                    native_thing_move(furniture,v,walk_with_radius,{nullptr,0,&top});
                    CHECK(v.y==top.y&&v.vy==0.f);
                    MoveState deep{80.f+side*14.f,100.f},d=deep;
                    native_thing_move(furniture,d,walk_with_radius,{nullptr,0,&deep});
                    CHECK(d.x==80.f+side*22.f);
                }
            }
            // Cross the bisector of all four corners with the same tiny
            // blend step. Native replay must still select the nearest face.
            for(float sx:{-1.f,1.f})for(float sy:{-1.f,1.f}){
                const float cx=80.f+sx*16.f,cy=100.f+sy*8.f;
                draw.state={cx+sx*6.f,cy};
                DrawPosition last{};
                for(int j=-24;j<=24;++j){
                    draw.err_x=sx*(-6.f+j*.25f);
                    draw.err_y=sy*(-j*.25f);
                    const auto pos=draw.draw_position(own,0,&furniture);
                    const float gx=std::max(0.f,(pos.x-cx)*sx),gy=std::max(0.f,(pos.y-cy)*sy);
                    CHECK(std::abs(std::hypot(gx,gy)-6.f)<.001f);
                    if(j>-24)CHECK(std::hypot(pos.x-last.x,pos.y-last.y)<.6f);
                    last=pos;
                }
                float x=cx+sx*.01f,y=cy;
                clip_prop_overlap(furniture,6.f,x,y);
                CHECK(std::abs(x-cx-sx*6.f)<.001f&&y==cy);
                draw.params=noclip;draw.err_x=-sx*6.f;draw.err_y=0;
                const auto free=draw.draw_position(own,0,&furniture);
                CHECK(free.x==cx&&free.y==cy);
                draw.params=walk_with_radius;
            }
            draw.state={58.f,92.f};draw.err_x=6.f;draw.err_y=0.f;
            const auto corner=draw.draw_position(own,0,&furniture);
            CHECK(corner.x<64.f&&corner.y<92.f);
            // A new prop requires a push but the alternative corner
            // must not make that push larger than nearest-face clipping.
            draw.last_draw={64,86};draw.last_draw_us=1000;draw.err_at_us=18000;
            const auto blocked=draw.draw_position(own,18000,&furniture);
            CHECK(blocked.x==64.f&&blocked.y==86.f);
            draw.last_draw={corner.x-.5f,corner.y};
            const auto along=draw.draw_position(own,18000,&furniture);
            CHECK(along.x==corner.x&&along.y==corner.y);
            draw.last_draw_us=0;
            furniture.tiles[5].solid|=1ull<<3;
            CHECK(!move_solid(furniture,64.f,86.f));
            const auto safe=draw.draw_position(own,0,&furniture);
            CHECK(!move_solid(furniture,safe.x,safe.y));
        }

        // _resolve_pos_dir from inside the wall points out of it, toward the nearer side.
        float rx=0,ry=0;resolve_pos_dir(s,322.f,100.f,rx,ry);
        CHECK(rx<0.f&&ry==0.f&&!move_solid(s,322.f+2.f*rx,100.f));
        resolve_pos_dir(s,334.f,100.f,rx,ry);
        CHECK(rx>0.f&&ry==0.f&&!move_solid(s,334.f+2.f*rx,100.f));
        // Outside the room and outside the published window are solid.
        CHECK(move_solid(s,-0.1f,5.f)&&move_solid(s,5.f,32*16.f)&&!move_solid(s,5.f,5.f)&&move_solid(s,8192.f,5.f));

        {
            // C4 return to room 0. Native poses after entering the upper wall.
            Scene landing=s;
            const auto band=uint64_t(7)<<14;
            landing.tiles[10].solid|=band;
            landing.tiles[11].solid|=band;
            MoveState spawn{248.f,184.f,0.f,0.f};
            MoveParams local{1.f,.9f,0,preview_entry(landing,spawn)};
            CHECK(local.entry.x<0);
            CHECK(EntryTile::from_host(landing,spawn).contains(248.f,184.f));
            const float y[]={186.32f,188.04f,189.34f,190.31f,191.04f,191.58f};
            for(float expected:y){
                native_step(landing,spawn,local,0,127);
                CHECK(std::abs(spawn.y-expected)<.015f&&spawn.x==248.f);
            }
            landing.tiles[12].solid|=band;
            CHECK(preview_entry(landing,{248.f,184.f}).x==15);
            landing.tiles[11].solid&=~(uint64_t(1)<<14);
            landing.tiles[11].solid&=~(uint64_t(1)<<16);
            CHECK(preview_entry(landing,{248.f,184.f}).x==15);
            CHECK(preview_entry(landing,{232.f,184.f}).x<0);
        }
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
        {
            // The recorded inputs of a packet and newer ones, oldest first.
            OwnPrediction rec;
            rec.step(s,1,2,10);rec.step(s,3,4,10);rec.step(s,5,6,11);
            int sum=0,visits=0;
            CHECK(rec.inputs_from(11,[&](int8_t x,int8_t y){sum+=x*10+y;++visits;}) && visits==1 && sum==56);
            sum=visits=0;CHECK(rec.inputs_from(10,[&](int8_t x,int8_t y){sum=sum*100+x*10+y;++visits;}) && visits==3 && sum==123456);
            visits=0;CHECK(!rec.inputs_from(12,[&](int8_t,int8_t){++visits;}) && !visits);
        }
        {
            OwnPrediction phase;
            MoveParams coast{0.f,1.f,OwnPresent|OwnNoCollide};
            phase.reconcile(s,self,{100.f,90.f,1.f,0.f},coast,0,9000);
            phase.step(s,0,0,1,10600,false,false,30000);
            CHECK(phase.draw_position(self,10000).x==100.f);
            CHECK(std::abs(phase.draw_position(self,12000).x-100.12f)<.0001f);
            CHECK(phase.draw_position(self,26667).x==101.f);
            phase.step(s,0,0,2,28300,false,false,80000);
            CHECK(phase.draw_position(self,26667).x>=101.f);
            CHECK(phase.draw_position(self,35000).x<phase.draw_position(self,40000).x);
            phase.reconcile(s,self,{200.f,90.f,0.f,0.f},coast,2,41000);
            CHECK(phase.draw_position(self,41000).x==200.f && !phase.boundary3);
            phase.reset();CHECK(!phase.boundary3 && phase.draw_position(self,42000).x==self.x*.25f);
            for(unsigned fps:{30u,60u,144u}){
                phase.reset();
                phase.reconcile(s,self,{100.f,90.f,1.f,0.f},coast,0,10000);
                uint64_t next=30000;uint32_t seq=0;
                for(unsigned frame=0;frame<fps/4;++frame){
                    const uint64_t time=10000+1000000ull*frame/fps;
                    while(next<=time*3){
                        phase.step(s,0,0,++seq,time,false,false,next);
                        next+=50000;
                    }
                    const float expected=100.f+float(time-10000)*.00006f;
                    CHECK(std::abs(phase.draw_position(self,time).x-expected)<.0001f);
                }
            }
        }
        {
            // Startup blocks input for many world ticks. Keep commands for
            // acknowledgements without predicting a burst on the first read.
            OwnPrediction g{};
            MoveParams locked=walk;locked.flags|=OwnInputBlocked;
            MoveState h{200.f,100.f,0.f,-1.f};
            uint64_t at=100000;
            g.reconcile(s,self,h,locked,0,at,0,false,70);
            {
                auto attached=g;
                attached.step(s,127,0,1,at+1000);
                CHECK(attached.state.y==h.y&&attached.count==1);
                attached.reconcile(s,self,h,locked,0,at+16667,0,false,71);
                CHECK(attached.entry_hold.stopped&&attached.last_error_px==0.f);
                auto moved=h;moved.y-=1;
                attached.reconcile(s,self,moved,locked,0,at+33334,0,false,72);
                CHECK(!attached.entry_hold.stopped&&attached.state.y==moved.y);
            }
            for(unsigned i=1;i<=24;i++){
                at+=16667;
                g.step(s,0,127,i,at);
                h.y+=h.vy;h.vy*=.9f;
                g.reconcile(s,self,h,locked,0,at,0,false,70+i);
                CHECK(g.state.y==h.y&&g.count==i&&!g.entry_hold.limit);
            }
            g.reconcile(s,self,h,walk,3,at+=16667,1,false,95);
            CHECK(g.count==21&&g.entry_hold.limit==1&&std::abs(g.state.y-h.y)<1.f);
            g.step(s,127,0,25,at);
            CHECK(g.state.vx>0.f);
            g.reconcile(s,self,h,walk,24,at+=16667,2,false,96);
            CHECK(g.count==1&&g.entry_hold.limit==OwnPrediction::Ring);
            // cue-vote100. Ticks 635 and 636 arrived 28 us apart on
            // local step 15. Keep the target tick while replacing the base.
            {
                OwnPrediction::EntryHold gate;
                gate.observe(500,632,361,360,false,true,true,11,11,true);
                gate.observe(1000,633,361,360,false,true,true,12,12,true);
                CHECK(gate.stopped&&gate.resume);
                gate.observe(32467,634,362,372,false,false,false,9,14,true);
                CHECK(gate.limit==1&&!gate.stopped);
                gate.observe(49619,635,363,374,false,false,false,9,15,true);
                CHECK(gate.limit==2);
                auto prior=gate,normal=gate,small=gate,stale=gate;
                gate.observe(49647,636,364,374,false,false,false,8,15,true);
                prior.observe(49647,636,364,374,false,false,false,8,15,false);
                CHECK(gate.limit==1&&prior.limit==3&&gate.deferred==2);
                normal.observe(49647,636,364,374,false,false,false,8,16,true);
                CHECK(normal.limit==3);
                small.observe(49647,636,364,374,false,false,false,3,15,true);
                CHECK(small.limit==OwnPrediction::Ring);
                stale.observe(130000,636,364,374,false,false,false,8,15,true);
                CHECK(stale.limit==OwnPrediction::Ring);
                gate.observe(49680,637,365,375,false,false,false,8,15,true);
                CHECK(gate.limit==2);
                for(unsigned j=1;j<=8;j++)
                    gate.observe(49680+16667*j,637+j,365+j,375+j,false,false,false,11,15+j,true);
                CHECK(gate.limit==OwnPrediction::Ring);
                gate.observe(190000,646,373,383,true,true,true,11,24,true);
                CHECK(!gate.limit&&!gate.deferred&&!gate.resume);
                // swing-vote100 at spawn. The same 28 us separation
                // must preserve the old lead after a moving input lock.
                OwnPrediction::EntryHold launch;
                launch.observe(1000,257,0,0,true,true,false,41,41,true);
                launch.observe(34748,258,1,33,false,false,false,6,42,true);
                launch.observe(51420,259,2,33,false,false,false,7,43,true);
                launch.observe(51448,260,3,34,false,false,false,6,43,true);
                CHECK(launch.limit==3&&!launch.deferred&&!launch.resume);
            }
            // C3 house, 450 ms. Starting at tick 103 the long queue
            // was released in one go even though the actor had barely moved.
            {
                OwnPrediction::EntryHold gate;
                gate.observe(1000,91,0,0,true,true,false,30,27,true);
                auto legacy=gate,huge=gate;
                for(unsigned k=1;k<=36;k++){
                    const uint64_t us=1000+k*16667;
                    gate.observe(us,91+k,k,k,false,false,false,30,27+k,true);
                    legacy.observe(us,91+k,k,k,false,false,false,30,27+k,false);
                    huge.observe(us,91+k,k,k,false,false,false,80,27+k,true);
                    CHECK(gate.limit==(k<30?k:unsigned(OwnPrediction::Ring)));
                    CHECK(legacy.limit==(k<12?k:unsigned(OwnPrediction::Ring)));
                    CHECK(huge.limit==(k<36?k:unsigned(OwnPrediction::Ring)));
                    if(k==12){
                        auto quiet=gate,drop=gate,stale=gate;
                        quiet.observe(us+16667,104,12,12,false,false,false,30,40,true);
                        drop.observe(us+16667,104,13,14,false,false,false,11,40,true);
                        stale.observe(us+80000,104,13,14,false,false,false,30,40,true);
                        CHECK(quiet.limit==OwnPrediction::Ring);
                        CHECK(drop.limit==OwnPrediction::Ring);
                        CHECK(stale.limit==OwnPrediction::Ring);
                    }
                }
            }
            // batch-vote10. A swing clock held at 12 across the vote
            // must not let the guest replay movement through the freeze.
            {
                OwnPrediction paused;
                const MoveState held{130.9007f,175.9902f,-.2013f,.0359f};
                const MoveParams native{1.f,.9f,0};
                paused.step(s,0,-127,372,100000);
                paused.reconcile(s,self,held,native,369,116000,341,true,605,12);
                paused.reconcile(s,self,held,native,369,132000,341,true,606,12);
                CHECK(paused.entry_hold.stopped&&paused.state.x==held.x&&paused.state.y==held.y);
                for(unsigned k=0;k<12;k++){
                    paused.step(s,127,0,373+k,133000+16667*k,false,true);
                    paused.reconcile(s,self,held,native,369,148667+16667*k,341,true,607+k,12);
                }
                CHECK(paused.state.y==held.y&&paused.count==13);
                auto impact=paused;
                impact.reconcile(s,self,held,native,369,352000,341,true,619,4,3);
                CHECK(!impact.entry_hold.stopped&&impact.entry_hold.limit==OwnPrediction::Ring);
                paused.reconcile(s,self,{130.8276f,175.7645f,-.0731f,-.0073f},native,378,352000,342,true,619,11);
                CHECK(!paused.entry_hold.stopped&&paused.entry_hold.limit==1);
                CHECK(paused.state.x>130.8276f&&paused.last_error_px<.5f);
            }
            // The vote has closed but a survivor with residual velocity
            // stays fixed until its input clock starts again.
            g.reset();h={200.f,100.f,-.66f,-.45f};
            g.reconcile(s,self,h,walk,19,at,1,false,245);
            for(unsigned i=1;i<=13;i++){
                at+=16667;
                g.step(s,0,-127,25+i,at);
                g.reconcile(s,self,h,walk,19,at,1,false,245+i);
                CHECK(g.entry_hold.stopped&&g.state.x==h.x&&g.state.y==h.y);
            }
            CHECK(g.waiting_for_control(s.header.epoch,self,at));
            CHECK(!g.waiting_for_control(s.header.epoch+1,self,at));
            CHECK(!g.waiting_for_control(s.header.epoch,self,at+75001));
            auto moved=self;++moved.room;
            CHECK(!g.waiting_for_control(s.header.epoch,moved,at));
            auto held=g;
            held.step(s,127,0,39,at+1000,false,true);
            CHECK(held.count==g.count+1&&held.state.x==h.x&&held.state.y==h.y);
            auto gap=g;gap.step(s,127,0,39,at+75001);
            CHECK(gap.state.x!=h.x);
            auto other=g;auto replacement=self;replacement.generation++;
            CHECK(!g.waiting_for_control(s.header.epoch,replacement,at));
            other.reconcile(s,replacement,h,walk,19,at+1,1,false,259);
            CHECK(!other.entry_hold.stopped&&other.entry_hold.limit==OwnPrediction::Ring);
            auto attack=g;attack.step(s,0,0,39,at+1000,true,true);
            CHECK(attack.state.swing==SwingTicks-1);
            g.step(s,-127,0,39,at);
            CHECK(g.state.x==h.x&&g.count==14);
            h.x-=.6f;h.y-=.4f;
            g.reconcile(s,self,h,walk,19,at+=16667,2,false,259);
            CHECK(!g.entry_hold.stopped&&g.entry_hold.limit==1&&g.state.x<h.x);
            CHECK(!g.waiting_for_control(s.header.epoch,self,at));
            g.reconcile(s,self,h,walk,38,at+=16667,3,false,260);
            CHECK(g.count==1&&g.entry_hold.limit==OwnPrediction::Ring);
            // A fresh native tick or normal acknowledged movement is not a pause.
            g.reconcile(s,self,h,walk,38,at+=16667,4,false,261);
            CHECK(!g.entry_hold.stopped);
            g.reconcile(s,self,h,walk,38,at+=16667,4,false,262);
            CHECK(!g.entry_hold.stopped);
        }
        {
            // Two consecutive pauses from impact-two50. The second native
            // freeze at countdown 3 has no separate wire pause field.
            const MoveState stop{200.f,100.f,0.f,0.f};
            OwnPrediction g{};
            g.reconcile(s,self,stop,walk,0,1000,318,false,570);
            for(unsigned i=1;i<=5;i++)g.step(s,127,0,i,11000);
            g.reconcile(s,self,stop,walk,1,20000,319,true,571,4,5);
            CHECK(g.pause_lead.limit==4&&g.count==4);
            auto contact=g;
            auto turn=g;
            turn.step(s,-127,0,6,30000);
            CHECK(turn.state.vx<g.state.vx);
            turn.reconcile(s,self,stop,walk,1,36667,319,true,572,4,4);
            CHECK(turn.state.x<g.state.x&&turn.count==5);
            auto pressed=g;
            pressed.step(s,127,0,6,30000,true,true);
            CHECK(pressed.state.swing==SwingTicks-1);
            for(uint32_t i=1;i<=12;i++){
                const uint64_t at=20000+16667*i;
                float before=g.state.x;
                g.step(s,127,0,5+i,at);
                CHECK(g.state.x==before);
                g.reconcile(s,self,stop,walk,1,at,319+(i>=6)+(i>=12),true,571+i,
                            i<6?4:i<12?3:2,i<5?5-i:0);
                CHECK(g.pause_lead.limit==4&&g.count==4+i&&g.state.x<201.f);
            }
            unsigned buffered=0;
            CHECK(g.inputs_from(2,[&](int8_t,int8_t){++buffered;})&&buffered==16);
            float correction=g.reconcile(s,self,stop,walk,13,237000,322,true,584,1,0);
            CHECK(!g.pause_lead.limit&&g.count==4&&correction<1.f);
            const float resumed=g.state.x;
            g.step(s,127,0,18,250000);
            CHECK(g.state.x>resumed);
            auto gap=contact;
            gap.step(s,127,0,6,100001);
            CHECK(gap.state.x>contact.state.x);
            gap.reconcile(s,self,stop,walk,1,100002,319,true,574,4,2);
            CHECK(!gap.pause_lead.limit);
            auto burst=contact;
            burst.reconcile(s,self,stop,walk,1,20001,319,true,575,4,1);
            CHECK(burst.pause_lead.limit==4);
            burst.reconcile(s,self,stop,walk,1,20002,320,true,574,4,2);
            CHECK(!burst.pause_lead.limit);
            auto ordinary=contact;
            ordinary.reconcile(s,self,stop,walk,1,36667,320,true,572,4,0);
            CHECK(!ordinary.pause_lead.limit);
            auto blocked=contact;
            auto inhibit=walk;inhibit.flags|=OwnInputBlocked;
            blocked.reconcile(s,self,stop,inhibit,1,36667,319,true,572,4,4);
            CHECK(!blocked.pause_lead.limit);
            Actor replaced=self;replaced.generation++;
            contact.reconcile(s,replaced,stop,walk,1,36667,319,true,572,4,4);
            CHECK(!contact.pause_lead.limit);
            OwnPrediction::PauseLead budget{};
            budget.observe(1,10,20,30,true,19);
            CHECK(!budget.limit);
            budget.observe(1,10,20,30,true,7);
            budget.observe(50000,12,20,30,false,9);
            budget.observe(100000,16,20,30,false,13);
            budget.observe(170000,20,20,30,false,17);
            budget.observe(240000,24,20,30,false,21);
            CHECK(budget.limit==7&&!budget.fresh(275002));
            budget.observe(250000,27,20,30,false,24);
            CHECK(!budget.limit);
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
        // A ballot and a transport stall may both outlast the coast timer.
        // Only commands sent since the ballot belong to the new replay.
        {
            // Timing regression from the 300 ms guest trace, worlds 603-625.
            // Model a stationary body with 23 pending steps before the vote.
            // World 603 echoes 364, world 625 finally echoes command 387.
            OwnPrediction stalled{};
            stalled.reconcile(next,self,h,walk,363,1000000,355,false,602);
            for(unsigned i=364;i<=386;++i)stalled.step(next,0,0,i);
            auto resumed=stalled;
            resumed.pause_for_vote();
            constexpr unsigned elapsed[]={0,14,16315,34256,50048,50064,66108,100472,100490,150743,
                150774,165860,184438,215648,232569,232584,232608,249928,282351,315657,332567,349395,365426};
            constexpr unsigned pending[]={1,1,1,2,4,4,4,6,6,9,9,11,11,14,14,14,14,15,17,20,20,21,22};
            unsigned sent=0;
            for(unsigned i=0;i<23;++i){
                const uint64_t at=16050597ull+elapsed[i];
                while(sent<pending[i]){
                    const auto seq=387+sent++;
                    stalled.step(next,0,0,seq,at);
                    resumed.step(next,0,0,seq,at);
                }
                const auto ack=i==22?387u:364u;
                const auto ticks=356u+(i>15?i-15:0u);
                const auto old=stalled.reconcile(next,self,h,walk,ack,at,ticks,false,603+i);
                CHECK((old<0)==(i<22));
                CHECK(resumed.reconcile(next,self,h,walk,ack,at,ticks,false,603+i)==0.f);
                CHECK(resumed.count==pending[i]-(i==22?1:0));
            }
            CHECK(resumed.have_acked&&resumed.replays==stalled.replays+22&&!resumed.snaps);
        }
        {
            // Still-connected guest with nine unacknowledged inputs when
            // another seat drops. The held position wins at the barrier.
            OwnPrediction held{};
            held.reconcile(next,self,h,walk,1531,1000000,1634,false,1680);
            auto prior=h;
            for(uint32_t i=1532;i<=1540;i++){
                held.step(next,127,0,i,1000000+(i-1531)*16667);
                native_step(next,prior,walk,127,0);
            }
            CHECK(held.count==9&&held.state.x==prior.x&&prior.x>h.x);
            held.snaps=2;held.max_blend_px=3.f;
            held.resume_after_hold();
            CHECK(!held.count&&!held.active()&&!held.have_acked&&!held.wait_started_us);
            CHECK(held.snaps==2&&held.max_blend_px==3.f&&held.replays==1);
            Actor raw=self;raw.x=400;raw.y=400;
            CHECK(held.draw_position(raw,6300000).x==100.f);
            held.step(next,-127,0,1541,6300000);
            CHECK(held.count==1&&!held.active());
            CHECK(held.reconcile(next,self,h,walk,1531,6310000,1634,false,1680)==0.f);
            CHECK(held.active()&&held.state.x<h.x&&held.state.vx<0&&held.count==1);
            CHECK(held.reconcile(next,self,h,walk,1541,6430000,1642,false,1688)>=0);
            CHECK(held.have_acked&&!held.count&&held.snaps==2);
        }
        auto vote=g;
        const auto before=vote.state;
        vote.pause_for_vote();
        CHECK(!vote.count&&vote.steps==g.steps&&vote.active()&&!vote.have_acked&&!vote.have_base);
        vote.step(next,-127,0,166,3100000);
        CHECK(vote.count==1&&vote.state.x==before.x&&vote.state.vx==before.vx);
        auto lost=vote;
        for(uint32_t i=167;i<=186;++i)lost.step(next,-127,0,i,3100000ull+(i-166)*16667ull);
        CHECK(lost.reconcile(next,self,h,walk,4,3450000)<0&&lost.resume_seq==186);
        CHECK(lost.reconcile(next,self,h,walk,186,3460000)>=0&&!lost.count&&!lost.awaiting_vote_pose);
        CHECK(vote.reconcile(next,self,h,walk,4,3110000)>=0&&!vote.wait_started_us);
        CHECK(vote.count==1&&vote.state.vx<0&&vote.replays==replays+1&&!vote.awaiting_vote_pose);
        const float velocity=vote.state.vx;
        vote.step(next,-127,0,167,3120000);
        CHECK(vote.state.vx<velocity&&vote.count==2);
        CHECK(vote.reconcile(next,self,h,walk,167,3130000)>=0&&!vote.count&&vote.have_acked);
        vote.pause_for_vote();vote.pause_for_vote();
        CHECK(!vote.count&&vote.awaiting_vote_pose&&!vote.have_acked);
        vote.enter_scene(s);
        CHECK(!vote.awaiting_vote_pose);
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
        {
            auto pose=m;
            pose.input_ack=48;pose.tick=600;pose.attack_ack[1]=8;pose.attack_state[1]=4;
            auto decline=[&](unsigned seat,uint32_t ep,uint8_t rm,uint8_t press,uint64_t last,uint64_t now){
                return ballot_decline(pose,seat,ep,rm,press,2000000,last,now);
            };
            CHECK(!decline(1,1,0,9,0,2030000)); // partial scene anchor
            pose.own.flags=OwnPresent;
            CHECK(!decline(1,1,0,9,0,2030000)); // invalid gain
            pose.own.gain=1.f;pose.own.damp=.9f;
            CHECK(!decline(1,2,0,9,0,2030000)&&!decline(1,1,1,9,0,2030000));
            CHECK(!decline(0,1,0,9,0,2030000)&&!decline(4,1,0,9,0,2030000)&&!decline(2,1,0,9,0,2030000));
            CHECK(!decline(1,1,0,0,0,2030000)&&!decline(1,1,0,8,0,2030000));
            CHECK(!decline(1,1,0,9,0,1999999)&&!decline(1,1,0,9,0,3000001));
            CHECK(!decline(1,1,0,9,2010000,2059999));
            CHECK(pose.attack_ack[1]==8&&pose.attack_state[1]==4);
            CHECK(decline(1,1,0,9,2010000,2060000));
            CHECK(pose.attack_ack[1]==9&&!pose.attack_state[1]&&pose.input_ack==48&&pose.tick==600);
            CHECK(valid_motion_wire(pose)&&own_motion_matches(pose,1));
            CHECK(!decline(1,1,0,9,0,2100000));
        }
        {
            PlayerMotion arrival=m;
            arrival.arrival_car={1,4,-640,1280,0,5};
            arrival.arrival_wheels={18,5,3};
            arrival.weapon[1]=23;arrival.wield[1]={-15,0,-40,0,0xe3,1};
            uint8_t bytes[MaxPacketBytes]{},nonce[16]{1};Packet packet{};
            const auto size=encode_unreliable(bytes,Type::PlayerMotion,1,nonce,&arrival,sizeof(arrival));
            CHECK(size&&decode(bytes,size,packet));
            PlayerMotion decoded{};
            if(packet.body)memcpy(&decoded,packet.body,sizeof(decoded));
            CHECK(valid_motion_wire(decoded)&&decoded.arrival_car.x==-640&&decoded.arrival_car.anim==5);
            CHECK(decoded.arrival_wheels.tick==18&&decoded.arrival_wheels.bits==5&&decoded.arrival_wheels.count==3);
            CHECK(decoded.wield[1].flags==0xe3&&decoded.wield[1].sprite_frame==1&&decoded.wield[1].recoil==-40);
            {auto scripted=decoded;scripted.wield[1]={0,0,0,0,2,3};CHECK(valid_motion_wire(scripted));
             scripted.weapon[1]=0;CHECK(!valid_motion_wire(scripted));}
            decoded.wield[1].flags|=8;CHECK(!valid_motion_wire(decoded));decoded=arrival;
            decoded.arrival_wheels.count=2;CHECK(!valid_motion_wire(decoded));
            decoded=arrival;decoded.arrival_wheels.bits=4;CHECK(!valid_motion_wire(decoded));
            decoded=arrival;
            decoded.arrival_car.anim=1;CHECK(!valid_motion_wire(decoded));
            decoded=arrival;decoded.arrival_car.id=0;CHECK(!valid_motion_wire(decoded));
        }
        auto bad=m;bad.own.vx=1.f;CHECK(!valid_motion_wire(bad));        // absent block must be all zero
        bad=m;bad.own.flags=OwnFrozen;CHECK(!valid_motion_wire(bad));
        PlayerMotion ok=m;ok.own={100.5f,40.25f,1.5f,-2.f,1.3f,0.82f,uint8_t(OwnPresent|OwnFrozen)};
        ok.positions[1]={int16_t(100.5f*4.f),int16_t(40.25f*4.f),0};
        CHECK(valid_motion_wire(ok)&&own_motion_matches(ok,1));
        CHECK(!own_motion_matches(ok,0)&&!own_motion_matches(ok,2)&&!own_motion_matches(ok,4)&&!own_motion_matches(ok,~0u));
        bad=ok;bad.positions[0]=ok.positions[1];CHECK(!own_motion_matches(bad,0)); // unmasked seat, same position
        bad=ok;bad.positions[1].x++;CHECK(!own_motion_matches(bad,1));
        bad=ok;bad.positions[1].y--;CHECK(!own_motion_matches(bad,1));
        bad=ok;bad.own.flags=uint8_t(OwnPresent|OwnCarrying);CHECK(valid_motion_wire(bad));
        bad.own.flags|=OwnDoorReady;CHECK(!valid_motion_wire(bad));
        bad=ok;bad.own.flags=uint8_t(OwnPresent|OwnDoorReady);CHECK(valid_motion_wire(bad));
        for(auto reason:{OwnFrozen,OwnNoCollide,OwnInputBlocked,OwnUnsupported}){
            bad.own.flags=uint8_t(OwnPresent|OwnDoorReady|reason);CHECK(!valid_motion_wire(bad));
        }
        bad=ok;bad.own.flags=OwnFlagsMask&~OwnDoorReady;CHECK(valid_motion_wire(bad));
        const float nan=std::nanf(""),inf=INFINITY;
        for(float v:{nan,inf,-inf,-0.01f,8192.f}){bad=ok;bad.own.x=v;CHECK(!valid_motion_wire(bad));bad=ok;bad.own.y=v;CHECK(!valid_motion_wire(bad));}
        for(float v:{nan,inf,-inf,64.01f,-64.01f}){bad=ok;bad.own.vx=v;CHECK(!valid_motion_wire(bad));bad=ok;bad.own.vy=v;CHECK(!valid_motion_wire(bad));}
        bad=ok;bad.own.radius=24;CHECK(valid_motion_wire(bad));
        bad.own.radius=129;CHECK(!valid_motion_wire(bad));
        for(float v:{nan,inf,0.09f,4.01f,0.f}){bad=ok;bad.own.gain=v;CHECK(!valid_motion_wire(bad));}
        for(float v:{nan,inf,-0.01f,1.01f}){bad=ok;bad.own.damp=v;CHECK(!valid_motion_wire(bad));}
        bad=ok;bad.own.x=8191.99f;bad.own.vx=64.f;bad.own.vy=-64.f;bad.own.gain=4.f;bad.own.damp=1.f;CHECK(valid_motion_wire(bad));
        bad.own.gain=0.1f;bad.own.damp=0.f;bad.own.x=0.f;CHECK(valid_motion_wire(bad));
        CHECK(UnreliableHeaderBytes+sizeof(PlayerMotion)==223&&sizeof(OwnMotion)==30);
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
        m.attack_state[1]=AttackHitPause;CHECK(!valid_motion(m,r)); // a pause belongs to an active swing
        m.attack_state[1]=AttackSwinging|AttackHitPause;CHECK(valid_motion(m,r));
        m.attack_state[1]=32;CHECK(!valid_motion(m,r)); // remaining upper bits rejected
        m.attack_ack[1]=0;m.attack_state[1]=4;CHECK(!valid_motion(m,r)); // accepted bit requires non-zero ack
        m.attack_state[1]=1;CHECK(valid_motion(m,r));
        m.attack_state[0]=1;CHECK(!valid_motion(m,r));m.attack_state[0]=0;
        m.attack_ack[0]=1;CHECK(!valid_motion(m,r));m.attack_ack[0]=0;
        CHECK(UnreliableHeaderBytes+sizeof(m)==223&&UnreliableHeaderBytes+sizeof(m)<1100);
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
        CHECK(bad_nonce_n==UnreliableHeaderBytes+sizeof(pm)&&decode(ubuf,bad_nonce_n,up)&&up.unreliable);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Reverse direction nonce also rejected.
        size_t rev_n=encode_unreliable(ubuf,Type::PlayerMotion,1,g2h,&pm,sizeof(pm));
        CHECK(rev_n==UnreliableHeaderBytes+sizeof(pm)&&decode(ubuf,rev_n,up)&&guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Valid 64-bit monotonic counter accepted; host must reject unreliable from guest.
        size_t n1=encode_unreliable(ubuf,Type::PlayerMotion,100,h2g,&pm,sizeof(pm));
        CHECK(n1==UnreliableHeaderBytes+sizeof(pm)&&decode(ubuf,n1,up)&&up.useq==100);
        CHECK(host.accept_unreliable(up)==UnreliableStatus::Invalid);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==100);
        // Replay (same counter 100) and out-of-order older (99) are Stale (not Accepted!).
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Stale);
        size_t n0=encode_unreliable(ubuf,Type::PlayerMotion,99,h2g,&pm,sizeof(pm));
        CHECK(n0==UnreliableHeaderBytes+sizeof(pm)&&decode(ubuf,n0,up)&&guest.accept_unreliable(up)==UnreliableStatus::Stale);
        // Large 64-bit counter (> 32-bit) works cleanly.
        uint64_t big=(uint64_t(5)<<32)|77ull;
        size_t n2=encode_unreliable(ubuf,Type::PlayerMotion,big,h2g,&pm,sizeof(pm));
        CHECK(n2==UnreliableHeaderBytes+sizeof(pm)&&decode(ubuf,n2,up)&&up.useq==big);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==big);
        // Reliable PlayerMotion is rejected on reliable stream (strict separation).
        size_t rel_pm=encode(ubuf,Type::PlayerMotion,1,seed,&pm,sizeof(pm));
        CHECK(rel_pm==HeaderBytes+sizeof(pm)&&decode(ubuf,rel_pm,up)&&!up.unreliable&&!guest.accept(up));
        // Protocol 24: guest->host MissionInput uses the guest->host nonce and its own counter; only a host takes it.
        {
            drmission::InputState in{};in.epoch=1;
            in.step=52;in.prior=1;in.history[0]={-127,42,1,1};in.delay_ms=46;
            Session g2{},h2{};g2.begin(false,fp,seed);g2.phase=Phase::Ready;memcpy(g2.nonce,seed,16);
            h2.begin(true,fp,seed);h2.phase=Phase::Ready;memcpy(h2.nonce,seed,16);
            size_t ni=encode_unreliable(ubuf,Type::MissionInput,7,g2h,&in,sizeof(in));
            CHECK(ni==88&&decode(ubuf,ni,up)&&up.unreliable&&up.type==Type::MissionInput&&up.useq==7);
            CHECK(!memcmp(up.body,&in,sizeof(in))&&drmission::valid_input_state(in));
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
        Scene s{};s.header.epoch=1;s.header.number=10;s.header.room=2;s.header.seat=1;s.header.count=3;
        s.actors[0]={1,1,100,100,0,2,1,1,0,0,0,0,0}; // player
        s.actors[1]={9,5,200,300,0,2,2,0,1,12,1,1,2}; // zombie
        auto &car=s.actors[2];car.id=10;car.generation=1;car.room=2;car.kind=3;car.step=1;car.x=-640;
        CHECK(interp.draw(s.actors[1],s,true,1000).x==200);
        CHECK(interp.current_delay_ms()==75); // 1.5x 50ms + 0 jitter
        const ActorPose car_motion{10,1,-620,0,0,4};
        CHECK(!interp.push_motion(1,2,10,car_motion,1016));
        CHECK(interp.push_motion(1,2,10,car_motion,1016,true));
        CHECK(interp.sample(car,1091,75).step==2&&interp.sample(car,1091,75).x==-620);
        CarWheelHistory wheels{};
        wheels.record(60,0);wheels.record(61,1);wheels.record(62,0);
        CHECK(wheels.count==3&&wheels.bits==2);
        interp.arrival_wheels.push(1,car.generation,car_motion,wheels,1040);
        uint32_t native_tick=0;
        CHECK(interp.arrival_wheels.frame(car,1,1008,90,native_tick)==1&&native_tick==60);
        CHECK(interp.arrival_wheels.frame(car,1,1016,91,native_tick)==2&&native_tick==61);
        CHECK(interp.arrival_wheels.frame(car,1,1040,92,native_tick)==1&&native_tick==62);
        wheels.record(66,1);
        CHECK(wheels.count==1&&wheels.bits==1); // a missed native tick leaves a gap
        interp.arrival_wheels.push(1,car.generation,car_motion,wheels,1140);
        CHECK(interp.arrival_wheels.frame(car,1,1107,96,native_tick)==2&&interp.arrival_wheels.frame(car,2,1107,96,native_tick)==car.step);
        // Scene 11 at +50 ms (1050): zombie moved +20 qpx in x, +8 qpx in z.
        s.header.number=11;s.actors[1].x=220;s.actors[1].z=8;s.actors[1].facing=0;s.actors[1].step=0;
        s.header.arrival_camera={480,1024};
        auto mid0=interp.draw(s.actors[1],s,true,1050); // render_at=975 <= 1000 -> 200
        auto mid1=interp.draw(s.actors[1],s,true,1090); // render_at=1015 -> 206
        // Scene 12 at +50 ms (1100): zombie moved to 240, z=16.
        s.header.number=12;s.actors[1].x=240;s.actors[1].z=16;
        s.header.arrival_camera={512,1008};
        interp.commit(s,1100);
        auto mid2=interp.draw(s.actors[1],s,true,1110); // render_at=1035 -> 214
        // Even if scene 13 is 25 ms late (doesn't arrive by 1165), the 3-pose buffer smoothly bridges!
        auto bridge1=interp.draw(s.actors[1],s,true,1140); // render_at=1065 -> 226
        auto bridge2=interp.draw(s.actors[1],s,true,1165); // render_at=1090 -> 236
        auto end=interp.draw(s.actors[1],s,true,1175);     // render_at=1100 -> 240
        auto held=interp.draw(s.actors[1],s,true,1220);    // never extrapolates past 240
        CHECK(mid0.x==200&&mid1.x>200&&mid1.x<mid2.x&&mid2.x<220);
        CHECK(bridge1.x>220&&bridge1.x<bridge2.x&&bridge2.x<240&&end.x==240&&held.x==240);
        CHECK(mid1.z>0&&mid1.z<8&&bridge1.z>8&&bridge1.z<16&&end.z==16&&mid1.facing==1&&mid1.step==1&&mid1.pose==2&&bridge1.facing==0&&bridge1.step==0);
        float cx=0,cy=0;
        interp.sample_arrival_camera(1150,cx,cy); // render_at=1075, halfway between the car camera samples
        CHECK(cx==124.f&&cy==254.f);
        s.header.arrival_camera={};
        // Adaptive delay increases cleanly under 10 Hz / jittery arrivals and clamps to [40, 150] ms.
        uint64_t t=1220;
        for(int k=0;k<8;k++){
            t+=(k%2==0)?140:80;
            s.header.number++;s.actors[1].x=int16_t(240+(k+1)*10);
            interp.commit(s,t);
        }
        CHECK(interp.current_delay_ms()>=110&&interp.current_delay_ms()<=150);
        cx=cy=0;
        interp.sample_arrival_camera(t,cx,cy);CHECK(cx==0.f&&cy==0.f);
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
            for(unsigned i=0;i<MotionNearest;i++)CHECK(sent[i]==tick);
            if(tick>=5)for(auto t:sent)CHECK(t && tick-t<5);
        }
    }
    // Protocol 24 Step 4: unreliable nearby-actor positions (ActorMotion), variable size, own newest counter.
    {
        using namespace drmission;
        ActorMotion am{};am.epoch=3;am.frame=40;am.tick=0xfffffff0;am.room=2;am.count=3;
        am.poses[0]={9,5,200,300,0,uint8_t(1|(1<<1)|(2<<3))};
        am.poses[1]={12,1,10,20,4,0};
        am.poses[2]={Capacity,7,-4,8,0,uint8_t(2<<1)};
        Actor zombie{};zombie.kind=2;zombie.step=1;zombie.zombie_gait=zombie_gait(2,7);
        am.poses[0].anim=actor_anim(zombie);
        Actor replay{};replay.kind=2;
        RemoteInterpolation::apply(replay,{0,0,0,am.poses[0].anim,1});
        CHECK(replay.step==1&&replay.zombie_gait==6);
        const size_t body3=ActorMotionHeader+3*sizeof(ActorPose);
        am.poses[0].phase=attack_phase(60);
        CHECK(body3==50&&valid_actor_motion(am,body3));
        {auto bad=am;bad.poses[0].phase=62;CHECK(!valid_actor_motion(bad,body3));}
        CHECK(attack_phase(0)==1&&attack_phase(61)==0&&attack_phase(-1)==0);
        {
            CarrierHistory history;
            Actor hero{};hero.kind=1;hero.id=7;hero.seat=1;hero.room=2;hero.generation=9;
            PlayerMotion m{};m.epoch=1;m.room=2;m.mask=2;m.own.flags=OwnPresent|OwnCarrying;
            RenderPose pose{};pose.prop_left=10;pose.prop_right=12;pose.prop_alpha=.25f;
            float x=14,y=18;
            auto push=[&](uint32_t tick,int x,uint64_t us){
                m.tick=tick;m.positions[1]={int16_t(x),80,0};history.observe(m,&hero,us);
            };
            push(10,40,100);push(12,48,33100);push(13,56,50100);
            CHECK(history.sample(1,hero,pose,x,y)&&x==10.5f&&y==20.f);
            CHECK(!history.sample(2,hero,pose,x,y));
            ++hero.generation;CHECK(!history.sample(1,hero,pose,x,y));--hero.generation;
            pose.prop_right=11;CHECK(!history.sample(1,hero,pose,x,y)&&x==10.5f);
            pose.prop_right=12;push(13,56,52000);CHECK(history.count==3);
            push(17,56,97000);CHECK(!history.sample(1,hero,pose,x,y));
            push(18,80,198000);CHECK(history.count==1);
            m.own.flags=OwnPresent;push(19,80,210000);CHECK(!history.count);
            CHECK(history.released&&history.released_tick==19);
            push(20,80,220000);CHECK(history.released&&history.released_tick==19);
            // Stream has a held sample then three airborne ticks. The
            // reliable scene first describes the second airborne tick.
            Scene scene{};auto &h=scene.header;
            h.epoch=1;h.room=2;h.number=12;h.seat=1;h.count=1;h.tick=20;
            auto &prop=scene.actors[0];prop.kind=3;prop.room=2;prop.id=42;prop.generation=4;
            prop.x=200;prop.y=312;prop.z=-73;
            RemoteInterpolation::Entry held{};
            held.carrier=7;held.carrier_generation=9;held.kind=3;held.generation=4;held.room=2;
            held.motion_at=249;held.motion_frame=12;
            for(int k=-2;k<=1;++k)
                RemoteInterpolation::add_pose(held,{200,int16_t(312-4*k),int16_t(-73-k),
                    RemoteInterpolation::NoAnim,uint64_t(232+17*k),uint32_t(20+k)});
            static RemoteInterpolation clock;
            clock.reset();clock.last_frame=11;clock.room=2;clock.epoch=1;clock.seat=1;clock.spectator=h.spectator;
            clock.entries[42]=held;clock.commit(scene,245,&history);
            auto &entry=clock.entries[42];
            CHECK(!entry.carrier&&!entry.carrier_generation&&entry.count==3&&entry.poses[0].tick==19);
            CHECK(clock.sample(prop,245,30).y==316&&clock.sample(prop,262,30).y==312);
            CHECK(clock.sample(prop,279,30).y==308);
            auto keep=[&](RemoteInterpolation::Entry &e){return RemoteInterpolation::keep_release(e,prop,h,245,&history);};
            auto trial=held;trial.poses[2].x++;CHECK(!keep(trial));
            trial=held;trial.generation++;CHECK(!keep(trial));
            trial=held;trial.poses[3].z=0;CHECK(!keep(trial));
            trial=held;trial.poses[3].tick++;CHECK(!keep(trial));
            trial=held;trial.motion_frame--;CHECK(!keep(trial));
            trial=held;CHECK(!RemoteInterpolation::keep_release(trial,prop,h,350,&history));
            trial=held;trial.carrier_generation++;CHECK(keep(trial)&&trial.count==2&&trial.poses[0].tick==20);
            trial=held;trial.poses[1].z=0;CHECK(keep(trial)&&trial.count==2);
            trial=held;CHECK(RemoteInterpolation::keep_release(trial,prop,h,245,nullptr)&&trial.count==2);
            trial=held;prop.z=0;CHECK(!keep(trial));prop.z=-73;
            m.own.flags|=OwnCarrying;push(0xffffffffu,40,220000);push(0,44,236667);
            CHECK(!history.released);
            pose.prop_left=0xffffffffu;pose.prop_right=0;
            CHECK(history.sample(1,hero,pose,x,y)&&x==10.25f);
            x=60;CHECK(!history.sample(1,hero,pose,x,y)&&x==60);
            history.observe(m,nullptr,237000);CHECK(!history.count);
        }
        RemoteInterpolation::Pose a{},b{};
        a.tick=0xfffffffeu;b.tick=1;a.phase=41;b.phase=38;
        CHECK(RemoteInterpolation::phase_at(a,b,0)==39);
        b.phase=21;CHECK(!RemoteInterpolation::phase_at(a,b,0));
        CHECK(RemoteInterpolation::phase_at(a,b,1)==21);
        {
            auto older=a,left=a,right=b;
            older.tick=19;older.at=100;older.phase=attack_phase(4);
            left.tick=21;left.at=133;left.phase=attack_phase(2);
            right.tick=23;right.at=166;right.phase=attack_phase(0);
            CHECK(RemoteInterpolation::tail_phase(older,left,right,22)==attack_phase(1));
            CHECK(!RemoteInterpolation::tail_phase(older,left,right,21));
            older.phase=attack_phase(13);CHECK(!RemoteInterpolation::tail_phase(older,left,right,22));
            older.tick=20;older.phase=attack_phase(3);CHECK(RemoteInterpolation::tail_phase(older,left,right,22)==attack_phase(1));
            right.at=190;CHECK(!RemoteInterpolation::tail_phase(older,left,right,22));
        }
        // P77 100 ms jitter trace. A reliable sample of the drawn tick
        // overrides a late cut, including a confirmed return to idle.
        a.tick=3521;b.tick=3523;a.at=500;b.at=533;
        a.phase=attack_phase(40);b.phase=attack_phase(19);
        CHECK(!RemoteInterpolation::phase_at(a,b,3522));
        CHECK(RemoteInterpolation::gap_phase(a,b,3522,3522,20)==attack_phase(20));
        CHECK(!RemoteInterpolation::gap_phase(a,b,3522,3523,19));
        CHECK(RemoteInterpolation::gap_phase(a,b,3522,3522,0)==attack_phase(0));
        a.phase=attack_phase(0);b.phase=attack_phase(58);
        CHECK(RemoteInterpolation::gap_phase(a,b,3522,3521,0)==attack_phase(59));
        CHECK(RemoteInterpolation::gap_phase(a,b,3522,3522,60)==attack_phase(60));
        a.phase=attack_phase(59);b.phase=attack_phase(20);
        CHECK(RemoteInterpolation::gap_phase(a,b,3522,3523,20)==attack_phase(58));
        // A restart is a new countdown. The previous swing's last pose
        // and the first of the next one must each be shown on their tick.
        {
            auto bridge=[&](int left,int right,uint32_t scene=3523,unsigned value=0){
                auto first=a,last=b;first.phase=attack_phase(left);last.phase=attack_phase(right);
                return RemoteInterpolation::gap_phase(first,last,3522,scene,value);
            };
            CHECK(bridge(32,60)==attack_phase(31));
            CHECK(bridge(31,59)==attack_phase(60));
            CHECK(bridge(1,0)==attack_phase(0));
            CHECK(bridge(1,59)==attack_phase(0));
            CHECK(bridge(1,59,3522,60)==attack_phase(60));
            CHECK(!bridge(1,60)&&!bridge(2,59));
            CHECK(bridge(31,59,3522,0)==attack_phase(0)); // reliable scene wins
            CHECK(bridge(1,0,3522,5)==attack_phase(5));
            CHECK(!bridge(2,0)&&!bridge(0,59)&&!bridge(32,59)&&!bridge(31,60));
            CHECK(!bridge(9,0)&&!bridge(4,0));
            b.at=551;CHECK(!bridge(32,60)&&!bridge(31,59)&&!bridge(1,0));
            b.at=500;CHECK(!bridge(31,59));
            b.at=533;
        }
        b.at=580;CHECK(!RemoteInterpolation::gap_phase(a,b,3522,3523,20));
        b.at=533;b.tick=3524;CHECK(!RemoteInterpolation::gap_phase(a,b,3522,3524,20));
        a.tick=0xffffffffu;b.tick=1;
        CHECK(RemoteInterpolation::gap_phase(a,b,0,1,20)==attack_phase(58));
        CHECK(!RemoteInterpolation::gap_phase(a,b,2,1,20));
        {
            static RemoteInterpolation gap_clock;
            static Scene exact;
            exact.header.epoch=1;exact.header.number=2;exact.header.room=1;exact.header.tick=3522;
            exact.header.count=1;
            Actor &z=exact.actors[0];z.id=9;z.kind=2;z.room=1;z.generation=7;z.weapon=20;
            gap_clock.commit(exact,500);
            auto &entry=gap_clock.entries[9];
            entry.count=2;a.tick=3521;b.tick=3523;
            a.phase=attack_phase(40);b.phase=attack_phase(19);
            entry.poses[0]=a;entry.poses[1]=b;
            RenderPose pose{};
            gap_clock.sample(z,550,34,&pose,&exact.header);
            CHECK(pose.tick_valid&&pose.pose_tick==3522&&pose.phase==attack_phase(20));
            // Host Rest Stop trace: countdown 6 stayed fixed on ticks
            // 567 through 582. The guest's free clock fell as far as 0.
            a.tick=570;b.tick=573;a.at=500;b.at=550;
            a.phase=b.phase=attack_phase(6);
            entry.poses[0]=a;entry.poses[1]=b;
            gap_clock.sample(z,567,34,&pose,&exact.header);
            CHECK(pose.tick_valid&&pose.pose_tick==572&&pose.phase==attack_phase(6));
            exact.header.tick=572;z.weapon=4;
            gap_clock.sample(z,567,34,&pose,&exact.header);
            CHECK(pose.phase==attack_phase(4));
            exact.header.tick=3522;z.weapon=20;
            for(unsigned span=2;span<=6;++span){
                a.tick=0xfffffffeu;b.tick=a.tick+span;b.at=500+span*16;
                for(unsigned offset=1;offset<span;++offset){
                    auto held=[&]{return RemoteInterpolation::gap_phase(a,b,a.tick+offset,b.tick,0);};
                    CHECK(held()==attack_phase(6));
                    b.phase=attack_phase(5);CHECK(!held());b.phase=a.phase;
                    b.at=500;CHECK(!held());
                    b.at=601;CHECK(!held());b.at=500+span*16;
                }
            }
            // The countdown is held through 859, then falls again.
            RemoteInterpolation::Pose prev{},next{};
            auto set=[](auto &p,unsigned tick,int phase){
                p.tick=tick;p.at=tick*16;p.phase=attack_phase(phase);
            };
            set(prev,853,13);set(a,856,13);set(b,860,12);set(next,861,11);
            auto release=[&]{return RemoteInterpolation::release_phase(prev,a,b,next,858);};
            CHECK(release()==attack_phase(13));
            set(next,861,12);CHECK(!release());
            set(next,861,0);CHECK(!release());
            set(next,861,11);set(prev,853,14);CHECK(!release());
            set(prev,853,13);next.at=b.at+101;CHECK(!release());
            set(next,861,11);set(b,860,10);set(next,861,9);
            CHECK(release()==attack_phase(12));
            entry.count=4;entry.poses[0]=prev;entry.poses[1]=a;entry.poses[2]=b;entry.poses[3]=next;
            gap_clock.sample(z,858*16+34,34,&pose,&exact.header);
            CHECK(pose.tick_valid&&pose.phase==attack_phase(12));
            exact.header.tick=858;z.weapon=8;
            gap_clock.sample(z,858*16+34,34,&pose,&exact.header);
            CHECK(pose.phase==attack_phase(8));
            exact.header.tick=3522;z.weapon=20;
            entry.count=2;
            a.at=500;b.at=580;a.phase=b.phase=attack_phase(6);
            a.tick=570;b.tick=577;
            CHECK(!RemoteInterpolation::gap_phase(a,b,572,577,6));
            b.tick=573;
            CHECK(!RemoteInterpolation::gap_phase(a,b,574,573,6));
            a.phase=b.phase=0;CHECK(!RemoteInterpolation::gap_phase(a,b,572,573,0));
            a.phase=b.phase=62;CHECK(!RemoteInterpolation::gap_phase(a,b,572,573,0));
            a.tick=3521;b.tick=3523;a.at=500;b.at=533;
            a.phase=attack_phase(40);b.phase=attack_phase(19);
            entry.poses[0]=a;entry.poses[1]=b;
            ++exact.header.number;
            gap_clock.sample(z,550,34,&pose,&exact.header);
            CHECK(pose.tick_valid&&!pose.phase);
            ++z.generation;pose={};
            gap_clock.sample(z,550,34,&pose,&exact.header);
            CHECK(!pose.tick_valid);
        }
        {
            // A stationary zombie wakes up after a sparse motion interval.
            RemoteInterpolation::Pose idle{},wind{};
            idle.at=1000;idle.tick=905;idle.phase=attack_phase(0);
            wind.at=1133;wind.tick=913;wind.phase=attack_phase(58);
            CHECK(RemoteInterpolation::windup_phase(idle,wind,912)==attack_phase(59));
            CHECK(RemoteInterpolation::windup_phase(idle,wind,913)==attack_phase(58));
            CHECK(!RemoteInterpolation::windup_phase(idle,wind,911));
            CHECK(!RemoteInterpolation::windup_phase(idle,wind,914));
            CHECK(!RemoteInterpolation::windup_phase(idle,wind,904));
            static RemoteInterpolation sparse;
            static Scene scene;
            scene.header.epoch=4;scene.header.number=7;scene.header.room=1;scene.header.tick=913;
            scene.header.count=1;
            Actor &z=scene.actors[0];z.id=13;z.kind=2;z.room=1;z.generation=1;z.weapon=58;
            sparse.commit(scene,1133);
            auto &e=sparse.entries[13];e.count=2;e.poses[0]=idle;e.poses[1]=wind;
            RenderPose r{};
            sparse.sample(z,1150,34,&r,&scene.header);
            CHECK(r.tick_valid&&r.pose_tick==912&&r.phase==attack_phase(59));
            r={};sparse.sample(z,1150,50,&r,&scene.header);
            CHECK(!r.tick_valid&&!r.phase);
            scene.header.tick=911;z.weapon=0;r={};
            sparse.sample(z,1150,50,&r,&scene.header);
            CHECK(r.tick_valid&&r.phase==attack_phase(0));
            z.weapon=60;r={};sparse.sample(z,1150,50,&r,&scene.header);
            CHECK(r.tick_valid&&r.phase==attack_phase(60));
            scene.header.tick=912;z.weapon=20;r={};
            sparse.sample(z,1150,34,&r,&scene.header);
            CHECK(r.tick_valid&&r.phase==attack_phase(20));
            wind.at=1201;CHECK(!RemoteInterpolation::windup_pair(idle,wind));
            wind.at=1079;CHECK(!RemoteInterpolation::windup_pair(idle,wind));
            wind.at=1133;wind.tick=918;CHECK(!RemoteInterpolation::windup_pair(idle,wind));
            wind.tick=913;wind.phase=attack_phase(53);CHECK(!RemoteInterpolation::windup_pair(idle,wind));
            wind.phase=attack_phase(58);idle.phase=attack_phase(1);
            CHECK(!RemoteInterpolation::windup_pair(idle,wind));
            idle.phase=attack_phase(0);idle.tick=0xfffffffbu;wind.tick=3;
            CHECK(RemoteInterpolation::windup_phase(idle,wind,2)==attack_phase(59));
            wind.at=900;CHECK(!RemoteInterpolation::windup_pair(idle,wind));
        }
        static RemoteInterpolation cadence{};
        cadence.timestamp(1,1000);cadence.timestamp(2,1060);
        CHECK(cadence.reserve>0&&cadence.reserve<=16);
        cadence.timestamp(3,1450);CHECK(cadence.reserve==0);
        CHECK(!valid_actor_motion(am,body3+1)&&!valid_actor_motion(am,body3-sizeof(ActorPose))&&!valid_actor_motion(am,sizeof(am)));
        {auto b=am;b.epoch=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.frame=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.room=200;CHECK(!valid_actor_motion(b,body3));b.room=199;CHECK(valid_actor_motion(b,body3));}
        {auto b=am;b.count=0;CHECK(!valid_actor_motion(b,ActorMotionHeader));}
        {auto b=am;b.poses[0].id=0;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.poses[2].id=Capacity+1;CHECK(!valid_actor_motion(b,body3));}
        {auto b=am;b.poses[1].id=9;CHECK(!valid_actor_motion(b,body3));}  // repeated id
        {auto b=am;b.poses[1].id=8;CHECK(!valid_actor_motion(b,body3));}  // descending id
        {auto b=am;b.poses[1].anim=96;CHECK(!valid_actor_motion(b,body3));} // invalid zombie leg frame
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
            CHECK(UnreliableHeaderBytes+sizeof(full)==698&&UnreliableHeaderBytes+sizeof(full)<1100);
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
        CHECK(!memcmp(up.body,&am,body3));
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
    // Protocol 74. Recover three missing samples without replaying a press or permitting
    // multiple native moves per poll. Include step wrap and slow guest catch-up frames.
    {
        using namespace drmission;
        InputHistory tx{};InputPlayback rx{};Input v{};uint32_t ack=0,dir=0;
        tx.step=UINT32_MAX-2;
        InputState wire{};wire.epoch=2;
        for(unsigned n=1;n<=5;n++){
            wire.x=int8_t(10*n);wire.held=1;
            tx.stamp(wire,1,200);CHECK(valid_input_state(wire)&&wire.delay_ms==150);
            if(n==1||n==5)rx.receive(wire,n,n);
            if(n==1){rx.poll(v,ack,dir,0);CHECK(!ack&&!v.x);rx.poll(v,ack,dir,0);CHECK(ack==1&&v.x==10);}
        }
        for(unsigned n=2;n<=5;n++){
            v.buttons=7;rx.poll(v,ack,dir,0);
            CHECK(ack==n&&dir==n&&v.x==int(n*10)&&v.buttons==0);
        }
        rx.receive(wire,5,5);CHECK(!rx.count);
        tx.stamp(wire,4,40);rx.receive(wire,6,6);
        CHECK(rx.count==4&&wire.prior==3&&!wire.history[2].back);
        auto bad=wire;bad.history[2].x=-128;CHECK(!valid_input_state(bad));
        bad=wire;bad.history[1].held=8;CHECK(!valid_input_state(bad));
        bad=wire;bad.history[0].back=2;CHECK(!valid_input_state(bad));
        bad=wire;bad.prior=4;CHECK(!valid_input_state(bad));
        bad=wire;bad.delay_ms=151;CHECK(!valid_input_state(bad));
        bad=wire;bad.prior=1;CHECK(!valid_input_state(bad));
        wire.epoch++;rx.receive(wire,7,7);CHECK(rx.count==1);
        rx.bypass(wire,7);tx.stamp(wire,1,40);
        CHECK(!valid_input_state(wire,1)&&valid_input_state(wire,8));
        rx.receive(wire,8,8);rx.poll(v,ack,dir,0);CHECK(ack==8&&v.x==wire.x);
        tx.stamp(wire,1,40);tx.stamp(wire,1,40);
        CHECK(rx.receive(wire,9,9)==0&&rx.count==1);
        CHECK(rx.queue[0].seq==9);
        {
            InputPlayback idle{};InputState sample{};sample.epoch=1;
            for(unsigned i=1;i<=4;i++){sample.step=i;idle.receive(sample,i,i);}
            sample.x=127;sample.step=5;idle.receive(sample,5,5);
            idle.poll(v,ack,dir,0);CHECK(ack==4&&idle.count==1&&v.x==0);
            idle.poll(v,ack,dir,0);CHECK(ack==5&&v.x==127);
            for(unsigned i=6;i<=8;i++){sample.step=i;idle.receive(sample,i,i);}
            idle.poll(v,ack,dir,0);CHECK(ack==7&&idle.count==1);
            sample.step=9;sample.x=-127;idle.receive(sample,9,9);
            idle.poll(v,ack,dir,0);CHECK(ack==8&&v.x==127);
            idle.poll(v,ack,dir,0);CHECK(ack==9&&v.x==-127);
            sample.held=1;sample.x=0;
            for(unsigned i=10;i<=12;i++){sample.step=i;idle.receive(sample,i,i);}
            idle.poll(v,ack,dir,1);CHECK(ack==10&&idle.count==2);
        }
        ZombieTrail trail{};ZombieTrail::Point hit{};
        for(unsigned i=0;i<=30;i++)trail.record(1,4,2,{100+i*16,100.f+i,100,5});
        CHECK(trail.sample(1,4,2,580,200,hit)&&hit.x==117.5f);
        CHECK(!trail.sample(1,4,2,580,201,hit)&&!trail.sample(1,4,2,580,0,hit));
        CHECK(!trail.sample(1,5,2,580,40,hit)&&!trail.sample(1,4,1,580,40,hit)&&!trail.sample(2,4,2,580,40,hit));
        trail.record(1,4,2,{596,201,100,5});CHECK(!trail.sample(1,4,2,596,32,hit));
        RemoteInterpolation render{};Scene view{};view.header.epoch=1;view.header.number=1;
        view.header.count=1;auto &prop=view.actors[0];prop.kind=3;prop.id=2;prop.generation=1;
        render.commit(view,1000);
        auto t0=render.timestamp(UINT32_MAX-1,1001),t1=render.timestamp(UINT32_MAX,1035),t2=render.timestamp(0,1035);
        CHECK(t0==1001&&t1>=1017&&t1<=1019&&t2>=1033&&t2<=1036);
        CHECK(render.push_motion(1,0,1,{2,1,30,20,40,0},t2));
        CHECK(!render.push_motion(1,0,1,{2,1,30,20,40,1},t2));
        view.header.number++;render.commit(view,1050);
        CHECK(render.entries[2].poses[render.entries[2].count-1].z==40);
        auto changed=prop;changed.z=50;CHECK(streamed_change(prop,changed));
        {
            Actor box=prop;box.pose=PropBlocker;box.x=882;box.y=754;encode_hit_box(box,6.f,7.5f);
            Actor next=box;
            next.x+=2;
            CHECK(streamed_change(box,next)&&!refresh_blocker(box,next,0,220,188));
            next.y++;
            CHECK(refresh_blocker(box,next,0,220,188));
            // Before the fix a pushed chair stayed at x=220.5 while the
            // native centre reached 230.63. At tick 579, replay flipped sides.
            next.x=922;next.y=754;
            CHECK(streamed_change(box,next)&&refresh_blocker(box,next,0,220,188));
            CHECK(!refresh_blocker(box,next,1,220,188));
            CHECK(refresh_blocker(box,next,0,220,228)); // 32 px from the lower edge
            CHECK(!refresh_blocker(box,next,0,220,228.25f));
            CHECK(refresh_blocker(box,next,0,183,188));
            CHECK(refresh_blocker(next,box,0,183,188));
            CHECK(!refresh_blocker(box,next,0,180,188));
            box.upper=next.upper=uint8_t(-16);
            CHECK(refresh_blocker(box,next,0,180,188));
            next.pose=0;
            CHECK(!refresh_blocker(box,next,0,220,188));
            next.pose=PropBlocker|PropNotMelee;
            CHECK(refresh_blocker(box,next,0,220,188));
            next.kind=2;
            CHECK(!refresh_blocker(box,next,0,220,188));
        }
        {
            auto airborne=prop;airborne.z=-4;
            CHECK(!streamed_change(prop,airborne)&&!streamed_change(airborne,prop));
            CHECK(render.push_motion(1,0,2,{2,1,30,20,-28,0},1060));
            CHECK(render.push_motion(1,0,2,{2,1,30,20,-16,0},1076));
            prop.x=30;prop.y=20;view.header.number=3;render.commit(view,1092);
            RenderPose shown{};
            render.sample(prop,1092,8,&shown);
            CHECK(shown.blended&&shown.z<-2.f&&shown.z>=-4.f);
            CHECK(render.sample(prop,1092,0).z==0);
            CHECK(!render.push_motion(1,0,2,{2,1,30,20,-5,0},1100));
        }
        changed.weapon=1;CHECK(!streamed_change(prop,changed));
        changed=prop;changed.generation++;CHECK(!streamed_change(prop,changed));
        changed=prop;changed.step=1;CHECK(!streamed_change(prop,changed));
        changed=prop;changed.fire=1;CHECK(!streamed_change(prop,changed));
        view.header.room=1;render.commit(view,1060);CHECK(!render.stream_live(1060));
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
        // Delay changes cannot rewind time, advance it twice on a single
        // render, or carry old buffering into another room.
        {
            static RemoteInterpolation paced;
            paced.reset();paced.commit(s,5000);
            paced.motion_interval_ms=20;paced.motion_jitter_ms=15;paced.last_motion_at=5000;
            CHECK(paced.target_delay_ms(5010)==40);
            paced.phase_ms=5000;paced.base_ms=5000;paced.motion_tick=101;paced.period_ms=1000./60.;
            auto timed=s.header;timed.tick=99;
            CHECK(std::abs(paced.scene_time(timed,5024)-4979.16667)<.01);
            CHECK(paced.scene_time(timed,5090)==5040);
            ++timed.epoch;CHECK(paced.scene_time(timed,5090)==5090);
            paced.reset();paced.commit(s,5000);
            paced.begin_render(5000);
            CHECK(paced.current_delay_ms(5000)==75);
            paced.motion_interval_ms=16;paced.last_motion_at=5016;
            paced.begin_render(5016);
            CHECK(paced.current_delay_ms(5016)==59);
            paced.motion_jitter_ms=130;paced.begin_render(5016);
            CHECK(paced.current_delay_ms(5016)==59);
            paced.begin_render(5032);
            CHECK(paced.current_delay_ms(5032)==63);
            static Scene switched;switched=s;
            ++switched.header.number;switched.header.spectator=!s.header.spectator;
            paced.commit(switched,5048);
            CHECK(paced.rendered_at==5032);
            paced.begin_render(5048);
            CHECK(paced.current_delay_ms(5048)<=67);
            paced.begin_render(5400);
            CHECK(paced.current_delay_ms(5400)==paced.target_delay_ms(5400));
            paced.reset();CHECK(!paced.rendered_at);
        }
        {
            static RemoteInterpolation handoff;
            handoff.commit(s,5000);
            handoff.motion_interval_ms=20;handoff.last_motion_at=5010;
            handoff.begin_render(5010);
            handoff.base_ms=5000;handoff.phase_ms=5010.;handoff.motion_tick=40;
            CHECK(handoff.effect_ready(s.header.epoch,s.header.room,39,5010));
            CHECK(!handoff.effect_ready(s.header.epoch,s.header.room,40,5010));
            CHECK(!handoff.effect_ready(s.header.epoch,s.header.room,41,5040));
            CHECK(!handoff.effect_ready(s.header.epoch+1,s.header.room,39,5040));
            CHECK(!handoff.effect_ready(s.header.epoch,s.header.room+1,39,5040));
            CHECK(!handoff.effect_ready(s.header.epoch,s.header.room,39,5400));
            handoff.preview_reset(s.header.epoch,5020);
            CHECK(!handoff.last_frame&&!handoff.base_ms&&!handoff.rendered_at);
            handoff.preview_reset(s.header.epoch,5100);
            CHECK(handoff.warm(s.header.epoch,5200)&&!handoff.warm(s.header.epoch+1,5200));
            CHECK(!handoff.warm(s.header.epoch,5000)&&!handoff.warm(s.header.epoch,6300));
            handoff.commit(s,5250);handoff.begin_render(5250);
            CHECK(handoff.current_delay_ms(5250)==25);
            CHECK(handoff.attack_entry(s.header.epoch,5250));
            CHECK(handoff.attack_entry(s.header.epoch,5399));
            CHECK(!handoff.attack_entry(s.header.epoch,5400));
            CHECK(!handoff.attack_entry(s.header.epoch+1,5250));
            CHECK(!handoff.attack_entry(s.header.epoch,5249));
            CHECK(handoff.target_delay_ms(5351)==75);
            handoff.reset();CHECK(!handoff.warm(s.header.epoch,5300));
            CHECK(!handoff.attack_entry(s.header.epoch,5300));
            handoff.commit(s,6000);handoff.motion_interval_ms=20;handoff.last_motion_at=6410;
            handoff.begin_render(6410);handoff.preview_reset(s.header.epoch,6420);
            handoff.commit(s,6520);
            CHECK(handoff.warm(s.header.epoch,6520)&&handoff.attack_entry(s.header.epoch,6520));
            handoff.preview_reset(s.header.epoch,6680);
            handoff.commit(s,7200);
            CHECK(!handoff.warm(s.header.epoch,7200)&&handoff.attack_entry(s.header.epoch,7200));
            handoff.preview_reset(s.header.epoch,7310);
            handoff.commit(s,8600);
            CHECK(handoff.attack_entry(s.header.epoch,8600));
            CHECK(!handoff.attack_entry(s.header.epoch,8750));
            handoff.spectator=1;
            CHECK(!handoff.attack_entry(s.header.epoch,8601));
            guestanim::LocalAction press;
            press.begin(8,100,2701);
            CHECK(press.pending_direction(100,8,7)==2701);
            CHECK(press.press_cue(100,8,7,true)&&press.press_cue(165,8,7,false));
            CHECK(!press.press_cue(142,8,7,true)&&!press.press_cue(166,8,7,false));
            CHECK(!press.press_cue(99,8,7,true)&&!press.press_cue(100,8,8,true));
            CHECK(!press.press_cue(100,9,7,false)&&!press.press_cue(100,0,7,true));
            CHECK(!press.pending_direction(99,8,7)&&!press.pending_direction(200,8,7));
            CHECK(!press.pending_direction(130,8,8)&&!press.pending_direction(130,0,7));
            press.begin(9,200,3601);CHECK(!press.pending_direction(210,9,8));
            guestanim::ZombieAttack pose;
            pose.host_sample(40,20,8,20,5000.);
            CHECK(pose.preview_value(40,8,5000.,20)==41);
            CHECK(pose.preview_value(40,8,5050.,16)==39);
            CHECK(pose.preview_value(40,8,5000.,50)==41);
            CHECK(pose.preview_value(40,8,5050.,0)==39);
            CHECK(pose.preview_value(40,8,5099.,0)==40);
            CHECK(pose.preview_value(40,7,5050.,16)==40);
            CHECK(pose.preview_value(39,8,5050.,16)==39);
            CHECK(pose.preview_value(40,8,5101.,16)==40);
            CHECK(pose.preview_value(0,0,5060.,16)==0);
            guestanim::ZombieAttack buffered;
            buffered.host_sample(46,20,8,14,4900.);
            buffered.host_sample(43,20,8,17,4950.);
            CHECK(buffered.tracked_value(4950.,43,43,8,100,103)==41);
            CHECK(buffered.tracked_value(4950.,43,43,7,100,103)==43);
            CHECK(buffered.aligned_value(4950.,43,43,8,100,101)==42);
            CHECK(buffered.aligned_value(4950.,43,43,8,100,99)==44);
            CHECK(buffered.aligned_value(4950.,43,43,7,100,101)==43);
            CHECK(buffered.aligned_value(4950.,0,43,8,100,101)==0);
            CHECK(buffered.aligned_value(5050.,43,43,8,100,101)==43);
            CHECK(buffered.aligned_value(4950.,43,43,8,100,106)==43);
            CHECK(buffered.aligned_value(4950.,40,43,8,100,100)==40);
            buffered.host_sample(20,20,8,40,5000.);
            CHECK(buffered.aligned_value(5000.,21,20,8,100,100)==21);
            CHECK(buffered.tracked_value(5000.,20,20,8,103,106)==19);
            CHECK(pose.body_value(5000.,40,40,8,101,102)==40);
            CHECK(pose.body_value(5000.,40,40,8,101,103)==39);
            CHECK(pose.body_value(5000.,40,40,8,0xffffffffu,1)==39);
            CHECK(pose.body_value(5000.,40,40,8,101,101)==40);
            CHECK(pose.body_value(5000.,40,40,7,101,102)==40);
            CHECK(pose.body_value(5000.,40,40,8,101,109)==40);
            CHECK(pose.body_value(5200.,40,40,8,101,102)==40);
            CHECK(pose.body_value(5000.,0,40,8,101,102)==0);
            pose.host_sample(21,20,8,39,5316.);
            CHECK(pose.body_value(5316.,21,21,8,121,123)==21);
            // Identical action playback with a one-frame delay and a contact
            // cut. The pose may catch up but cannot invent an attack.
            for(unsigned step:{1u,2u}){
                guestanim::ZombieAttack replay;
                bool safe=true;
                for(unsigned i=0;i<48;i+=step){
                    const unsigned raw=i<30?60-i:50-i;
                    const double time=1000.+i*guestanim::TickMs;
                    replay.host_sample(raw,400,3,60-raw,time);
                    const int v=replay.value(time);
                    const int corrected=replay.body_value(time,v,raw,3,100+i,101+i);
                    safe&=corrected<=v&&corrected>=v-1&&corrected>0;
                    if(v==21)safe&=corrected==21;
                }
                CHECK(safe);
            }
        }
        // Deterministic delivery traces. Exercise the production timeline
        // under bursts, missing motion and room previews at both render rates.
        // This is a clock invariant test, not a simulation of Steam queues.
        {
            static RemoteInterpolation clock;
            static Scene visit;
            visit=s;
            bool monotone=true,bounded=true,isolated=true;
            for(unsigned seed:{1u,7u,917u})for(unsigned base:{0u,40u,75u,150u})
            for(unsigned jitter:{0u,60u})for(unsigned loss:{0u,12u})
            for(unsigned cadence:{1u,2u})for(unsigned doors:{0u,1u}){
                clock.reset();
                unsigned random=seed;
                auto draw_random=[&](){random=random*1664525u+1013904223u;return random>>8;};
                uint64_t due[240]{},last=0,play=0;
                for(unsigned k=0;k<240;k++){
                    const auto arrival=uint64_t(1000+k*1000/60+base+draw_random()%(jitter+1));
                    last=std::max(last,arrival);
                    due[k]=draw_random()%100<loss?0:last;
                }
                unsigned next=0,room=0;
                for(unsigned render=0;render<256;render+=cadence){
                    const uint64_t now=1000+render*1000/60;
                    const unsigned turn=doors?render%60:0;
                    if(turn>=44){
                        clock.preview_reset(visit.header.epoch,now);
                        isolated&=!clock.last_frame&&!clock.base_ms&&!clock.entries[9].count;
                        play=0;continue;
                    }
                    room=doors?(render/60)%2:0;
                    visit.header.number=render+1;
                    visit.header.room=uint8_t(room);
                    for(unsigned i=0;i<visit.header.count;i++)visit.actors[i].room=uint8_t(room);
                    clock.commit(visit,now);
                    while(next<240&&due[next]<=now){
                        if(due[next]&&(!doors||next/60==render/60))clock.timestamp(next+1,now);
                        ++next;
                    }
                    clock.begin_render(now);
                    const auto wait=clock.current_delay_ms(now);
                    bounded&=wait>=25&&wait<=150;
                    monotone&=now-wait>=play;
                    play=now-wait;
                }
            }
            CHECK(isolated);CHECK(bounded);CHECK(monotone);
        }
        RemoteInterpolation fast{};fast.commit(s,5000);
        for(uint64_t k=1;k<=20;k++)fast.note_motion_packet(5000+10*k);
        CHECK(fast.current_delay_ms(5200)==25);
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
    {
        ResumeCountdown clock{};
        CHECK(!clock.begin(0,0,1)&&!clock.begin(42,43,1));
        CHECK(!clock.active()&&clock.seconds(0)==0);
        CHECK(clock.begin(43,43,8000)&&clock.active());
        CHECK(!clock.begin(43,43,8500));
        for(unsigned i=0;i<5;i++){
            CHECK(clock.seconds(8000+1000*i)==5-i);
            CHECK(clock.seconds(8999+1000*i)==5-i);
        }
        CHECK(clock.seconds(13000)==0&&clock.active());
        clock={};
        CHECK(!clock.begin(43,44,9000)&&clock.begin(44,44,9001));
        CHECK(clock.seconds(14000)==1&&clock.seconds(14001)==0);
        RecoveryRetry retry{};
        CHECK(!retry.poll(1000,true));
        CHECK(retry.poll(1000,false));
        for(uint64_t t:{1250ull,1750ull,2750ull,4750ull,6750ull}){
            CHECK(!retry.poll(t-1,false));
            CHECK(!retry.poll(t,true));
            CHECK(retry.poll(t,false));
            CHECK(!retry.poll(t,false));
        }
        retry={};
        CHECK(retry.poll(6751,false)&&retry.due==7001);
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
            CHECK(recovery_wire::valid(false,wire,5)==(op==6||(op==0&&(!value||(value>=120&&value<=300)))||((op==1||op==2||op==4||op==7||op==10)&&value)));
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
        drfair::Owned owner{};
        owner.shop[15]=2;owner.shop[57]=4;owner.shop[56]=99;
        owner.characters.add(7);owner.parts.add(256+4);
        auto claim=drfair::Options::claim(owner,99);
        drfair::LobbyOptions offer{claim,{},1};
        CHECK(claim.valid()&&offer.valid()&&claim.read().shop[15]==1&&!claim.read().shop[56]);
        CHECK(deliver(guest,host,Type::Options,&claim,sizeof(claim)));
        CHECK(!deliver(host,guest,Type::Options,&claim,sizeof(claim)));host.tx--;
        CHECK(deliver(host,guest,Type::LobbyOptions,&offer,sizeof(offer)));
        CHECK(!deliver(guest,host,Type::LobbyOptions,&offer,sizeof(offer)));guest.tx--;
        auto mutate=[&](auto sample){
            auto output=sample;
            CHECK(!drfair::decode_options(&sample,sizeof(sample)-1,output));
            CHECK(!drfair::decode_options(&sample,sizeof(sample)+1,output));
            CHECK(drfair::decode_options(&sample,sizeof(sample),output));
            for(size_t n=0;n<sizeof(sample);n++){
                auto bad=sample;reinterpret_cast<uint8_t*>(&bad)[n]^=255;
                CHECK(drfair::decode_options(&bad,sizeof(bad),output)==bad.valid());
            }
            return 0;
        };
        CHECK(!mutate(claim));CHECK(!mutate(offer));
        drfair::LoanPage page{1,{{2,0,"Mona","Training","Nature"}}};
        CHECK(deliver(host,guest,Type::LoanPage,&page,sizeof(page)));
        CHECK(!deliver(guest,host,Type::LoanPage,&page,sizeof(page)));guest.tx--;
        CHECK(!mutate(page));
        {
            auto last=[](unsigned n){return n-1;};
            auto n=drstories::select(5,13,"Sparse\nHunting\nNightfall",last);
            CHECK(n.valid()&&n.condition==3&&n.forecast==73&&n.story==9&&n.line==9);
            CHECK(drstories::select(5,1,"Sparse",last).condition==1);
            CHECK(drstories::select(5,8,"Midnight",last).condition==4);
            CHECK(drstories::select(1,0,"",last).condition==0);
            CHECK(drstories::select(6,0,"Hunting",last).condition==0);
            CHECK(drstories::select(93,2,"Massive!",last).condition==drstories::Siege);
            CHECK(drstories::select(93,6,"Massive! Hunting",last).condition==drstories::Hunted);
            CHECK(drstories::select(757,9,"Death Swarm! Midnight",last).condition==drstories::Swarm);
            CHECK(drstories::select(757,3,"Sparse Massive!",last).forecast==36);
            unsigned seen=0;
            for(unsigned stop=1;stop<=drstories::StopCount;stop++){
                const auto &entry=drstories::entries[stop-1];
                CHECK(entry.offset==seen&&*entry.title);
                for(unsigned condition:{0u,1u,2u,5u,3u,4u}){
                    drvote::Note note{uint16_t(stop),uint8_t(condition),0,0,0};
                    bool supported=entry.siege?(condition!=1&&condition!=2):condition!=5;
                    CHECK(note.valid()==supported);
                    if(!supported)continue;
                    for(note.story=0;note.story<10;note.story++){
                        CHECK(drstories::line_index(note)==seen);
                        char rendered[200]{};
                        drstories::apply(rendered,sizeof(rendered),note);
                        CHECK(*rendered&&strlen(rendered)<=124&&!strcmp(rendered,drstories::stories[seen]));
                        ++seen;
                    }
                }
            }
            CHECK(seen==37620&&seen==sizeof(drstories::stories)/sizeof(*drstories::stories));
            drvote::Open panel{7,1,drvote::Timed,15,1,3,"Road",drstories::select(757,4,"Hunting",last)};
            CHECK(deliver(host,guest,Type::VoteOpen,&panel,sizeof(panel)));
            drvote::Open received{};memcpy(&received,p.body,sizeof(received));
            CHECK(received.note.valid()&&received.note.stop==757&&received.note.story==9);
            char rendered[200]{};drstories::apply(rendered,sizeof(rendered),received.note);
            CHECK(strstr(rendered,"\n\n")&&strstr(rendered,drstories::forecasts[72].lines[9]));
            n.stop=758;CHECK(!n.valid());
            n.stop=65535;CHECK(!n.valid());
            for(int k=0;k<89;k++){
                auto &f=drstories::forecasts[k];
                CHECK(drstories::label(f.label,f.channel)==k+1);
                for(auto line:f.lines)CHECK(line&&*line&&strlen(line)<=43);
            }
        }
        {
            static drjournal::Campaign saved{};memset(&saved,0,sizeof(saved));
            saved.key=22;saved.owner[0]=100;saved.owner[1]=101;saved.owner[3]=104;
            uint64_t current[4]={100,104,101,0};
            CHECK(saved.valid(22,current)&&saved.previous(101)==1&&saved.previous(104)==3);
            CHECK(!saved.valid(23,current));current[3]=99;CHECK(!saved.valid(22,current));current[3]=0;
            current[2]=104;CHECK(!saved.valid(22,current));current[2]=0;
            saved.owner[2]=101;CHECK(!saved.valid(22,current));saved.owner[2]=0;
            saved.count=1;auto &p=saved.pages[0];p.id=p.result.id=7;strcpy(p.text,"Story");
            CHECK(saved.valid(22,current));p.text[1]='$';CHECK(!saved.valid(22,current));
            saved.count=33;CHECK(!saved.valid(22,current));
        }
        drjournal::Snapshot book{};
        {
            using namespace drjournal;
            CHECK(!wedge(0,0)&&!wedge(0,-42)&&!wedge(0,92)&&!wedge(66,0));
            for(int i=0;i<10;i++){
                double angle=i*.62831853;
                CHECK(wedge(int(67*std::sin(angle)),int(-67*std::cos(angle)))==1+i);
            }
            Cast cast{};
            Character actor{};strcpy(actor.name,"Morgan");actor.special=4;actor.parts[2]=3;
            cast.member[2].remember(actor);
            auto recalled=cast.member[2].model();
            CHECK(cast.valid()&&recalled.rare&&recalled.special==4&&recalled.parts[2]==3);
            {
                using namespace drjournal;
                for(auto id:{FoodPin,AmmoPin}){
                    CHECK(!requestable(id)&&displayable(id)&&!on_player(id)&&duration(id)==10000);
                    Signal forged{1,{1,2,1},uint8_t(id)};
                    CHECK(!forged.valid());
                    Snapshot hostPin{};hostPin.atlas.move(0,forged.point);
                    hostPin.atlas.pins[0]=forged.point;hostPin.atlas.calls[0]=id;
                    hostPin.remaining[0]=10000;
                    CHECK(hostPin.valid()&&deliver(host,guest,Type::Journal,&hostPin,sizeof(hostPin)));
                }
                PingTarget at({10,20,1},false);
                at.consider(1,10,20,2,42,1);at.consider(0,10,20,0,1,9);
                at.consider(0,40,20,1,1,1);at.consider(0,10,20,1,5,0);
                CHECK(at.kind==Here);
                at.consider(0,19,20,2,42,1);CHECK(at.kind==Weapon);
                at.consider(0,14,20,1,1,4);CHECK(at.kind==FoodPin);
                for(unsigned k:{4,5,6}){
                    PingTarget edge({10,20,1},true);CHECK(edge.kind==Exit);
                    edge.consider(0,10,20,1,k,9);CHECK(edge.kind==AmmoPin);
                }
                WatchCamera watch{};
                float x=0,y=10;watch.update(1,1,0,1,x,y);
                x=80;watch.update(1,1,1,5,x,y);CHECK(x==0);
                x=80;watch.update(1,1,1,100,x,y);CHECK(x==40);
                x=80;watch.update(1,1,1,195,x,y);CHECK(x==80);
                x=50;watch.update(1,2,2,196,x,y);CHECK(x==50);
                x=90;watch.update(2,2,3,197,x,y);CHECK(x==90);
                x=500;watch.update(2,2,0,199,x,y);CHECK(x==500);
                CHECK(duration(Here)==10000&&duration(Weapon)==PinMs&&duration(Help)==5000);
                CHECK(opacity(Here,2000)==1&&opacity(Here,1000)==.5f&&!opacity(Danger,0));
                CHECK(cycle(0,5,1)==2&&cycle(0,5,-1)==2&&cycle(3,0,1)==4);
                int a=2,b=0;
                CHECK(hand_one(a,b)&&a==1&&b==1&&!hand_one(a,a));
                b=65535;CHECK(!hand_one(a,b)&&a==1);
                uint16_t w[3]={19,0,0};
                CHECK(free_slot(3,w,2)==2&&free_slot(2,w,2)==-1);
                drjournal::TeamAction act{8,0,WatchNext,0};
                CHECK(act.valid()&&deliver(guest,host,Type::TeamAction,&act,sizeof(act)));
                CHECK(!deliver(host,guest,Type::TeamAction,&act,sizeof(act)));host.tx--;
                CHECK(blocked_command(Type::TeamAction,true,false)&&blocked_command(Type::TeamAction,false,true));
                act.target=3;CHECK(!act.valid());act.action=GiveFood;CHECK(act.valid());
                act.action=GiveFirst;CHECK(!act.valid());act.revision=1;CHECK(act.valid());
                act.target=4;CHECK(!act.valid());act.target=2;act.action=255;CHECK(!act.valid());
            }
            CHECK(deliver(host,guest,Type::Cast,&cast,sizeof(cast)));
            CHECK(!deliver(guest,host,Type::Cast,&cast,sizeof(cast)));guest.tx--;
            cast.member[2].pet=255;CHECK(!cast.valid());
            cast.member[2].pet=0;cast.member[2].name[1]='$';CHECK(!cast.valid());
            Signal pin{123,{21,20,200},Weapon};
            CHECK(deliver(guest,host,Type::Signal,&pin,sizeof(pin)));
            CHECK(!deliver(host,guest,Type::Signal,&pin,sizeof(pin)));host.tx--;
            CHECK(blocked_command(Type::Signal,true,false)&&blocked_command(Type::Signal,false,true));
            Atlas a{};a.move(0,{10,20,1});a.move(0,{10,30,200});
            CHECK(a.valid()&&a.seen(200)&&a.seen(1)&&a.links[0].from==1&&a.accepts(0,pin));
            CHECK(!a.accepts(1,pin));pin.point.x=700;CHECK(!a.accepts(0,pin));pin.point.x=21;
            pin.kind=Quiet;CHECK(!pin.valid());a.calls[0]=Help;CHECK(!a.valid());
            CHECK(!displayable(Greetings)&&!displayable(Taunt)&&!displayable(255)&&on_player(Help));
            CHECK(Help==7&&Greetings==1&&Taunt==10&&displayable(Here)&&!on_player(Here));
            for(int kind:{Greetings,Taunt}){
                pin.kind=uint8_t(kind);
                CHECK(requestable(kind)&&on_player(kind)&&a.accepts(0,pin));
                CHECK(deliver(guest,host,Type::Signal,&pin,sizeof(pin)));
                CHECK(!choice(kind,-1)&&!choice(kind,variants(kind)));
                for(int n=0;n<variants(kind);n++){
                    int id=choice(kind,n);
                    CHECK(displayable(id)&&on_player(id)&&*drjournal::label(id));
                    for(int k=0;k<n;k++)CHECK(strcmp(drjournal::label(id),drjournal::label(choice(kind,k))));
                    pin.kind=uint8_t(id);CHECK(!a.accepts(0,pin));
                    auto copy=a;copy.pins[0]=copy.players[0];copy.calls[0]=pin.kind;
                    CHECK(copy.valid());copy.calls[0]=uint8_t(kind);CHECK(!copy.valid());
                }
            }
            RecentCalls speaker{},other{};
            CHECK(speaker.resolve(Greetings,0)==FirstGreeting);
            CHECK(speaker.resolve(Taunt,0)==FirstTaunt);
            CHECK(other.resolve(Greetings,0)==FirstGreeting);
            CHECK(speaker.resolve(Help,0)==Help&&speaker.resolve(255,0)==Quiet);
            CHECK(speaker.resolve(Greetings,0)==FirstGreeting+1);
            CHECK(speaker.resolve(Greetings,0)==FirstGreeting+2);
            CHECK(speaker.resolve(Greetings,0)==FirstGreeting+3);
            CHECK(speaker.resolve(Greetings,0)==FirstGreeting);
            CHECK(speaker.resolve(Taunt,0)==FirstTaunt+1);
            CHECK(other.resolve(Taunt,UINT32_MAX)==choice(Taunt,taunt_count-1));
            for(int kind:{Greetings,Taunt}){
                RecentCalls calls{};uint8_t prior[3]{};uint32_t roll=5;
                for(int n=0;n<1000;n++){
                    roll=1664525u*roll+1013904223u;
                    auto id=calls.resolve(uint8_t(kind),roll);
                    CHECK(displayable(id)&&id>=choice(kind,0)&&id<=choice(kind,variants(kind)-1));
                    CHECK(id!=prior[0]&&id!=prior[1]&&id!=prior[2]);
                    prior[2]=prior[1];prior[1]=prior[0];prior[0]=id;
                }
            }
            a.pins[0]=a.players[0];CHECK(a.valid());a.move(1,{0,0,201});CHECK(!a.players[1].room);
            Score team[4]{};
            for(auto &v:team){strcpy(v.name,"Player");v.alive=1;v.observe_hp(3);}
            team[0].kills=8;team[1].items=5;team[2].gifts=3;team[3].observe_hp(1);team[3].observe_hp(0);
            CHECK(prize(team,0)==Slayer&&prize(team,1)==Scavenger);
            CHECK(prize(team,2)==Helper&&prize(team,3)==Close);
            team[3].alive=0;CHECK(prize(team,3)==Team);
        }
        drjournal::Result result{1,"Leave","-2 fuel"};
        for(auto kind:{Type::Journal,Type::Result}){
            const void *data=kind==Type::Journal?(void*)&book:(void*)&result;
            size_t size=kind==Type::Journal?sizeof(book):sizeof(result);
            CHECK(deliver(host,guest,kind,data,size));
            CHECK(!deliver(guest,host,kind,data,size));guest.tx--;
        }
        CHECK(!mutate(book));CHECK(!mutate(result));
        {
            using namespace drjournal;
            {
                drjournal::Result changes{1};
                int a[]={0,11,10,1,0,0,10},b[]={9,8,8,2,15,9,0};
                changes.supplies(a,b);
                CHECK(!strcmp(changes.changes,"-3 food / -2 fuel / +1 meds / +15 bullets / +9 rifle ammo / -10 shells"));
                changes={1};changes.supplies(a,a);CHECK(!*changes.changes);
                int invalid[]={0,-1,10,1,0,0,INT32_MAX};
                changes.supplies(a,invalid);CHECK(!*changes.changes);
                int low[7]{},high[]={0,99999,99999,99999,99999,99999,99999};
                changes.supplies(low,high);
                for(int i=0;i<8;i++)changes.add("ABCDEFGHIJKLMNO -255 HP");
                CHECK(changes.valid()&&strlen(changes.changes)>270);
                CHECK(!strcmp(changes.changes+strlen(changes.changes)-7,"-255 HP"));
            }
            static Page hostPages[PageLimit]{}, restored[PageLimit]{};
            auto &page=hostPages[1];
            hostPages[0].id=51;page.id=page.result.id=50;
            strcpy(page.title,"Rail yard");strcpy(page.result.choice,"Leave");
            strcpy(page.result.changes,"-2 fuel");
            hostPages[2].id=hostPages[2].result.id=47;
            strcpy(hostPages[2].text,"Short page");
            Replay cursor{};Reader reader{};HistoryChunk chunk{};
            int num=0,selected=0;
            for(unsigned length:{1u,199u,200u,201u,400u,4999u}){
                memset(page.text,'a',length);page.text[length]=0;page.text[0]='\n';
                cursor.begin(8,hostPages,3,51);
                CHECK(cursor.id==50&&cursor.run==8);
                unsigned parts=0;
                while(cursor.id==50){
                    CHECK(cursor.make(page,chunk));
                    CHECK(deliver(host,guest,Type::History,&chunk,sizeof(chunk)));
                    CHECK(!deliver(guest,host,Type::History,&chunk,sizeof(chunk)));guest.tx--;
                    CHECK(!reader.accept(chunk,9));
                    CHECK(reader.accept(chunk,8));
                    cursor.advance(hostPages,3,chunk);
                    CHECK(reader.complete()==(cursor.id==47));++parts;
                }
                CHECK(parts==(length+ChunkBytes-1)/ChunkBytes);
                CHECK(!strcmp(reader.page.text,page.text)&&!strcmp(reader.page.result.changes,"-2 fuel"));
                CHECK(cursor.id==47&&cursor.offset==0);
            }
            CHECK(!mutate(chunk));
            auto bad=chunk;bad.text[0]='$';CHECK(!bad.valid());
            bad=chunk;bad.text[1]=0;CHECK(!bad.valid());
            bad=chunk;bad.text[ChunkBytes-1]='x';CHECK(!bad.valid());
            bad=chunk;bad.result.id=0;CHECK(!bad.valid());
            bad=chunk;bad.title[0]='\r';CHECK(!bad.valid());
            bad=chunk;bad.offset=2;CHECK(!bad.valid());
            bad=chunk;bad.length=5000;CHECK(!bad.valid());
            bad=chunk;bad.run=0;CHECK(!bad.valid());
            reader.merge(restored,num,selected,true);
            reader.merge(restored,num,selected,true);
            CHECK(num==1&&selected==0&&restored[0].id==50);
            CHECK(cursor.make(hostPages[2],chunk)&&reader.accept(chunk,8));
            reader.merge(restored,num,selected,true);
            CHECK(num==2&&restored[1].id==47&&selected==0);
            cursor.advance(hostPages,3,chunk);CHECK(!cursor.id);
            page.id=page.result.id=53;cursor.begin(8,hostPages+1,1,0);
            CHECK(cursor.make(page,chunk)&&reader.accept(chunk,8)&&!reader.complete());
            reader.merge(restored,num,selected,true);CHECK(num==2);
            cursor.advance(hostPages+1,1,chunk);
            CHECK(cursor.make(page,chunk));
            bad=chunk;bad.result.id=54;CHECK(!reader.accept(bad,8));
            bad=chunk;bad.run=9;CHECK(!reader.accept(bad,9));
            bad=chunk;bad.result.choice[0]='X';CHECK(!reader.accept(bad,8));
            bad=chunk;bad.offset+=ChunkBytes;CHECK(!reader.accept(bad,8));
            Reader fresh{};CHECK(!fresh.accept(chunk,8));
            while(cursor.id){
                CHECK(cursor.make(page,chunk)&&reader.accept(chunk,8));
                cursor.advance(hostPages+1,1,chunk);
            }
            reader.merge(restored,num,selected,true);
            CHECK(num==3&&selected==1&&restored[1].id==50);
            for(unsigned i=0;i<40;i++){
                reader.page.id=100+i;reader.merge(restored,num,selected,true);
            }
            CHECK(num==32&&selected==31&&restored[31].id==108);
            reader.page.id=1;reader.merge(restored,num,selected,true);CHECK(restored[31].id==108);
            // A new event arrives during the transfer. Continue the pinned event even
            // when it has moved a slot, then stop at the oldest remaining entry.
            cursor.begin(8,hostPages+1,1,0);
            CHECK(cursor.find(hostPages,3)==hostPages+1);
            CHECK(!cursor.find(hostPages+2,1));
            cursor.begin(8,hostPages,1,51);CHECK(!cursor.id);
            // A missed live result can be repaired without overwriting a newer result.
            num=1;selected=0;restored[0]={};restored[0].id=reader.page.id;
            reader.page.result.id=reader.page.id;strcpy(reader.page.result.choice,"repaired");
            reader.merge(restored,num,selected,false);
            CHECK(!strcmp(restored[0].result.choice,"repaired")&&num==1);
            strcpy(reader.page.result.choice,"stale");reader.merge(restored,num,selected,false);
            CHECK(!strcmp(restored[0].result.choice,"repaired")&&num==1);
        }
        {
            auto bad=book;bad.score[1].alive=2;CHECK(!bad.valid());
            bad=book;bad.score[1].outcome=6;CHECK(!bad.valid());
            bad=book;memset(bad.score[0].last,'a',16);CHECK(!bad.valid());
            drjournal::Search dialog{};
            drjournal::Prop usable{17,0,0,0,false,false,false,false,true},done=usable;
            done.dialogue=false;
            CHECK(!dialog.sample(usable,true)&&!dialog.sample(usable,true));
            CHECK(dialog.sample(done,true)&&dialog.searched);
            CHECK(!dialog.sample(usable,false)&&!dialog.searched);
            CHECK(!dialog.sample(done,false)&&!dialog.searched);
            drjournal::Prop cabinet{12,4,0,4,false,true,false,true,false};
            auto locked=cabinet;locked.locked=true;
            drjournal::Search search{},other{};
            CHECK(!search.sample(locked,true)&&!search.sample(locked,true));
            CHECK(!search.sample(cabinet,true)&&!search.searched);
            CHECK(!other.sample(cabinet,false));
            auto spent=cabinet;spent.open=true;spent.amount=0;
            CHECK(search.sample(spent,false)&&search.searched&&!other.searched);
            CHECK(!search.sample(spent,true)&&search.searched); // no duplicate
            CHECK(!search.sample(cabinet,false)&&!search.searched); // restocked
            auto empty=cabinet;empty.loot=0;empty.amount=0;
            CHECK(!search.sample(empty,false));empty.open=true;
            CHECK(search.sample(empty,false));
            empty.generation++;CHECK(!search.sample(empty,false)&&!search.searched);
            auto script=cabinet;script.openable=false;script.charges=2;
            drjournal::Search box{};
            CHECK(!box.sample(script,true)&&!box.sample(script,true)); // cancelled
            script.charges--;script.amount=2;CHECK(!box.sample(script,true)&&!box.searched);
            script.charges=0;script.amount=0;
            CHECK(box.sample(script,true)&&box.searched);
            script.charges=1;CHECK(!box.sample(script,false)&&!box.searched);
            script.charges=0;script.action=false;CHECK(box.sample(script,false));
            auto half=cabinet;half.open=true;half.amount=2;
            drjournal::Search partial{};partial.sample(cabinet,true);
            CHECK(!partial.sample(half,true)&&!partial.searched);
            CHECK(partial.sample(spent,true));
            drjournal::Search quiet{};
            empty.open=false;empty.action=false;quiet.sample(empty,true);
            empty.openable=false;CHECK(quiet.sample(empty,true));
            empty.openable=true;empty.amount=6;empty.loot=4;
            CHECK(!quiet.sample(empty,false)&&!quiet.searched);
            drjournal::Search slow{};
            auto lid=cabinet;slow.sample(lid,false);
            lid.open=true;CHECK(!slow.sample(lid,true)&&!slow.searched);
            lid.amount=0;CHECK(slow.sample(lid,true)&&slow.searched);
            auto special=usable;special.dialogue=false;special.action=true;
            drjournal::Search custom{};custom.sample(special,true);
            special.action=false;CHECK(custom.sample(special,true));
            special.action=true;special.charges=3;CHECK(!custom.sample(special,true)&&!custom.searched);
            special.action=false;special.charges=2;CHECK(!custom.sample(special,true)&&!custom.searched);
            special.charges=0;CHECK(custom.sample(special,true));
            drjournal::KillCredit victim{};
            CHECK(victim.claim(0)&&!victim.claim(0)&&victim.claim(1)&&!victim.claim(1));
            drjournal::Gains gain{};
            gain.before.supply[4]=3;gain.after.supply[4]=9;
            CHECK(!gain.take(0,1)&&!gain.take(3,1)&&!gain.take(8,1)&&!gain.take(4,0));
            CHECK(gain.take(4,4)&&gain.take(4,2)&&!gain.take(4,1));
            gain.before.gear[1]=3;gain.after.gear[0]=3;
            CHECK(!gain.weapon(3)); // same weapon in another slot
            gain.after.gear[1]=gain.after.gear[2]=3;
            CHECK(gain.weapon(3)&&gain.weapon(3)&&!gain.weapon(3));
            drjournal::Life life{};
            CHECK(!life.died(0)&&!life.bind(3,100)&&!life.died(1));
            CHECK(life.died(0)&&!life.died(-1)&&!life.bind(3,101));
            CHECK(life.died(0)&&!life.bind(4,101));
            CHECK(life.died(0)&&life.bind(4,101)&&!life.bind(4,101));
            drjournal::Road trip{};
            trip.advance(1,9000,true);trip.advance(1,8997.5f,true);
            trip.advance(1,8997.5f,true);trip.advance(1,9000,true);
            trip.advance(1,8997.5f,true);CHECK(trip.total==2.5);
            trip.advance(1,3000,true);trip.advance(2,2500,true);
            trip.advance(2,2300,false);trip.advance(2,2100,true);trip.advance(2,2099,true);
            CHECK(trip.total==3.5);
        }
        book.dry=16;CHECK(!book.valid());
        CHECK(drjournal::current(100,220,120)&&!drjournal::current(100,221,120));
        CHECK(!drjournal::current(100,99,120)&&!drjournal::current(1,20,0));
        CHECK(!drjournal::share(-1)&&!drjournal::share(0));
        for(int i=1;i<=999;i++)CHECK(drjournal::share(i)==unsigned(i+3)/4);
        page.size=2;page.items[1]=page.items[0];CHECK(!page.valid());
        page.items[1].row=3;CHECK(page.valid());
        page.items[0].name[0]='$';CHECK(!page.valid());
        auto k=drfair::pick_key(pick);
        memcpy(claim.pick.key,&k,8);claim.pick.legacy=1;
        CHECK(claim.pick.matches(pick));
        auto edited=pick;edited.female^=1;CHECK(!claim.pick.matches(edited));
        claim.pick.perk=2;claim.parts={};CHECK(!claim.valid());
        claim.parts.bytes[32]|=1;CHECK(!claim.valid());
        offer.locked=2;CHECK(!offer.valid());
        offer.locked=0;offer.host.unlocked[3]|=1;CHECK(!offer.valid());
        uint8_t wire[SeatBytes];Seat slot{fixture_id(10)+unsigned(i),pick},copy{};
        write_seat(wire,i+1,slot);CHECK(deliver(host,guest,Type::SeatUpdate,wire,sizeof(wire)));
        CHECK(read_seat(p.body,copy));CHECK(copy.id==slot.id);CHECK(!strcmp(copy.character.name,"Buddy"));
        CHECK(!deliver(guest,host,Type::SeatUpdate,wire,sizeof(wire)));guest.tx--;
        uint8_t award[10]={1,0,0,0,1,0,0,0,1,2};CHECK(!deliver(guest,host,Type::Award,award,sizeof(award)));guest.tx--;
        CHECK(deliver(host,guest,Type::Award,award,sizeof(award)));
        uint8_t collection[RewardHeader+sizeof(pick)]{1,0,0,0,2};
        memcpy(collection+RewardHeader,&pick,sizeof(pick));
        CHECK(!deliver(guest,host,Type::Collect,collection,sizeof(collection)));guest.tx--;
        CHECK(deliver(host,guest,Type::Collect,collection,sizeof(collection)));
        CHECK(!deliver(guest,host,Type::Recruit,collection,sizeof(collection)));guest.tx--;
        CHECK(deliver(host,guest,Type::Recruit,collection,sizeof(collection)));
        uint8_t town=1;CHECK(deliver(host,guest,Type::Activity,&town,1));
        CHECK(!deliver(guest,host,Type::Activity,&town,1));guest.tx--;
        // Only the host starts or clears the countdown.
        const uint8_t countdown=StartCountdownSeconds,clear=0,invalid=countdown+1;
        CHECK(deliver(host,guest,Type::StartCountdown,&countdown,1));
        CHECK(p.type==Type::StartCountdown&&p.size==1&&p.body[0]==countdown);
        CHECK(!deliver(guest,host,Type::StartCountdown,&countdown,1));guest.tx--;
        CHECK(!deliver(host,guest,Type::StartCountdown,&invalid,1));host.tx--;
        CHECK(deliver(host,guest,Type::StartCountdown,&clear,1));
        CHECK(!encode(buf,Type::ReservedReadyUp,1,seed,&clear,1));
        // The event's picture (Protocol 35) goes from the host only.
        drvote::Icon event_icon{9,drvote::CardIcon,0,0,{255,128,0},0,12,{}};
        CHECK(deliver(host,guest,Type::VoteIcon,&event_icon,sizeof(event_icon)));
        CHECK(p.type==Type::VoteIcon&&p.size==sizeof(drvote::Icon));
        CHECK(!deliver(guest,host,Type::VoteIcon,&event_icon,sizeof(event_icon)));guest.tx--;
        uint64_t fxSeq=1000;
        auto test_effect=[&](Type type,auto value){
            Repeats<decltype(value)> q{};
            q.add(value,10);q.add(value,20);
            const auto bytes=q.due(value.epoch,value.room,20);
            CHECK(bytes==body_bytes(type)*2&&q.due(value.epoch,value.room,21)==0);
            CHECK(!encode(buf,type,1,seed,q.events,body_bytes(type)));
            uint8_t domain[16];Session::derive_unreliable_nonce(host.nonce,true,domain);
            CHECK(!encode_unreliable(buf,type,fxSeq,domain,q.events,bytes-1));
            auto size=encode_unreliable(buf,type,++fxSeq,domain,q.events,bytes);
            CHECK(size&&decode(buf,size,p)&&p.type==type&&p.size==bytes);
            CHECK(guest.accept_unreliable(p)==UnreliableStatus::Accepted);
            CHECK(guest.accept_unreliable(p)==UnreliableStatus::Stale);
            Session::derive_unreliable_nonce(host.nonce,false,domain);
            size=encode_unreliable(buf,type,++fxSeq,domain,q.events,bytes);
            CHECK(size&&decode(buf,size,p)&&host.accept_unreliable(p)==UnreliableStatus::Invalid);
            CHECK(!memcmp(p.body+8,&value,sizeof(value)));
            CHECK(q.due(value.epoch,value.room,211)==body_bytes(type));
            CHECK(!q.due(value.epoch,value.room,221));
            return 0;
        };
        // A line over a thing (Protocol 42) goes from the host only, checked whole.
        {
            drfloat::Text line{};line.epoch=3;line.id=12;line.generation=2;line.room=1;line.lift=20;line.duration=90;
            line.rgb[0]=255;CHECK(drfloat::copy_text(line,"BUAF!\x01",10)==5&&!memcmp(line.text,"BUAF!",5));
            CHECK(drfloat::valid(line));
            CHECK(test_effect(Type::FloatText,line)==0);
            {
                drfloat::ReportOrder order;
                auto icon=line;memset(icon.text,0,sizeof(icon.text));icon.text[0]=char(0xbb);icon.length=1;
                CHECK(drfloat::refresh_trader(icon,3,2,1,250));
                CHECK(!drfloat::refresh_trader(icon,3,2,1,249));
                CHECK(!drfloat::refresh_trader(icon,3,2,1,751));
                CHECK(!drfloat::refresh_trader(icon,3,2,2,260));
                CHECK(!drfloat::refresh_trader(icon,3,3,1,260));
                CHECK(!drfloat::refresh_trader(icon,4,2,1,260));
                drfloat::blank(icon);CHECK(!drfloat::refresh_trader(icon,3,2,1,300));
                CHECK(!order.accept(0,1)&&!order.accept(600,1)&&!order.accept(12,0));
                CHECK(order.accept(12,91)&&!order.accept(12,90)&&!order.accept(12,91));
                CHECK(order.accept(11,89)&&order.accept(12,92));
                order={};CHECK(order.accept(12,1));
                auto clear=line;drfloat::blank(clear);
                CHECK(drfloat::valid(clear)&&drfloat::blank_label(clear));
                CHECK(test_effect(Type::FloatText,clear)==0);
                clear.text[1]='X';CHECK(!drfloat::valid(clear));
            }
            {auto sign=line;
             for(unsigned i=128;i<=255;i++){
                 const char glyph=char(i);
                 const bool allowed=(i>=0xb6&&i<=0xbc)||i==0xe7;
                 CHECK(bool(drfloat::copy_text(sign,&glyph,1))==allowed);
                 CHECK(drfloat::valid(sign)==allowed);
             }
             const char skull[]={char(0xe7),'+','3'};
             CHECK(!drfloat::trader_label(skull,1)&&!drfloat::loot_count(skull,3));
             CHECK(drfloat::copy_text(sign,skull,1)==1&&drfloat::valid(sign));
             CHECK(uint8_t(sign.text[0])==0xe7&&sign.text[1]==0);
             sign.instant=1;
             CHECK(test_effect(Type::FloatText,sign)==0);
             sign.text[1]='+';CHECK(!drfloat::valid(sign));
             sign.length=3;sign.text[2]='3';CHECK(!drfloat::valid(sign));
             sign.length=2;sign.text[2]=0;sign.text[1]=char(0xe7);CHECK(!drfloat::valid(sign));
             sign.text[0]='X';CHECK(!drfloat::valid(sign));
             CHECK(drfloat::copy_text(sign,skull,3)==2&&!memcmp(sign.text,"+3",2));
             const char fuel[]={char(0xf0),char(0xb9),' ',char(0xf2),'+','1','3'};
             CHECK(drfloat::copy_text(sign,fuel,sizeof(fuel))==5&&drfloat::valid(sign));
             CHECK(uint8_t(sign.text[0])==0xb9&&!memcmp(sign.text+1," +13",4));
             CHECK(test_effect(Type::FloatText,sign)==0);
             sign.text[4]=char(0xf0);CHECK(!drfloat::valid(sign));
             sign.text[4]='3';sign.text[2]=' ';CHECK(!drfloat::valid(sign));
             sign.text[2]='-';sign.length=3;sign.text[3]=sign.text[4]=0;CHECK(!drfloat::valid(sign));
             const char money[]={char(0xf2),'$'};
             CHECK(drfloat::copy_text(sign,money,2)==2&&drfloat::valid(sign));
             CHECK(test_effect(Type::FloatText,sign)==0);
             sign.text[2]='X';CHECK(!drfloat::valid(sign));
             sign.length=3;CHECK(!drfloat::valid(sign));
             sign.text[2]=0;sign.length=2;sign.text[1]='!';CHECK(!drfloat::valid(sign));}
            {auto b=line;b.id=0;CHECK(!drfloat::valid(b));b.id=600;CHECK(!drfloat::valid(b));}
            {auto b=line;b.generation=0;CHECK(!drfloat::valid(b));}
            {auto b=line;b.room=200;CHECK(!drfloat::valid(b));}
            {auto b=line;b.instant=2;CHECK(!drfloat::valid(b));b.instant=1;CHECK(drfloat::valid(b));}
            {auto b=line;b.lift=0;CHECK(!drfloat::valid(b));b.lift=65;CHECK(!drfloat::valid(b));}
            {auto b=line;b.duration=0;CHECK(!drfloat::valid(b));b.duration=601;CHECK(!drfloat::valid(b));}
            {auto b=line;b.length=0;CHECK(!drfloat::valid(b));b.length=48;CHECK(!drfloat::valid(b));}
            {auto b=line;b.text[1]='\n';CHECK(!drfloat::valid(b));}
            {auto b=line;b.text[20]='x';CHECK(!drfloat::valid(b));} // past its length: zeros only
            {auto b=line;b.epoch=0;CHECK(!drfloat::valid(b));}
            {drfloat::Text b=line;char longer[80];memset(longer,'a',79);longer[79]=0;
             CHECK(drfloat::copy_text(b,longer,200)==drfloat::MaxText&&drfloat::valid(b));
             CHECK(!drfloat::copy_text(b,"\x02\x03",5)&&!drfloat::valid(b));}
            // A hurt survivor's pain glyph (Protocol 45) goes from the host only, checked whole.
            drfloat::Glyph glyph{};glyph.epoch=3;glyph.id=12;glyph.generation=2;glyph.room=1;glyph.glyph=0x92;
            glyph.push=drfloat::glyph_push(.5f);glyph.x=120.f;glyph.y=80.f;
            CHECK(glyph.push==127&&drfloat::glyph_push(-.5f)==-127&&drfloat::glyph_push(0.f)==0&&drfloat::glyph_push(9.f)==127);
            CHECK(drfloat::valid(glyph));
            CHECK(test_effect(Type::PainGlyph,glyph)==0);
            {auto b=glyph;b.glyph=0x93;CHECK(drfloat::valid(b));b.glyph='A';CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.push=-128;CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.id=600;CHECK(!drfloat::valid(b));b.id=0;CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.generation=0;CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.room=200;CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.epoch=0;CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.x=std::numeric_limits<float>::quiet_NaN();CHECK(!drfloat::valid(b));}
            {auto b=glyph;b.y=1e9f;CHECK(!drfloat::valid(b));}
            // A fire's hurt smoked: from the host only, checked whole.
            drfire::Smoke smoke{};smoke.epoch=3;smoke.id=12;smoke.generation=2;smoke.room=1;smoke.w=5;smoke.h=7;
            smoke.x=120.f;smoke.y=72.f;smoke.drift=drfire::encode_smoke_drift(-2.f);
            CHECK(smoke.drift==-128&&drfire::encode_smoke_drift(2.f)==128);
            CHECK(drfire::encode_smoke_drift(100.f)==drfire::SmokeDriftLimit);
            CHECK(drfire::encode_smoke_drift(-100.f)==-drfire::SmokeDriftLimit);
            CHECK(drfire::encode_smoke_drift(std::numeric_limits<float>::infinity())==0);
            CHECK(drfire::encode_smoke_drift(std::numeric_limits<float>::quiet_NaN())==0);
            CHECK(drfire::valid(smoke));
            CHECK(test_effect(Type::FireSmoke,smoke)==0);
            {auto b=smoke;b.id=600;CHECK(!drfire::valid(b));b.id=0;CHECK(!drfire::valid(b));}
            {auto b=smoke;b.generation=0;CHECK(!drfire::valid(b));}
            {auto b=smoke;b.room=200;CHECK(!drfire::valid(b));}
            {auto b=smoke;b.epoch=0;CHECK(!drfire::valid(b));}
            {auto b=smoke;b.x=std::numeric_limits<float>::quiet_NaN();CHECK(!drfire::valid(b));}
            {auto b=smoke;b.y=-2000.f;CHECK(!drfire::valid(b));}
            {auto b=smoke;b.w=255;b.h=0;CHECK(drfire::valid(b));}
            for(int sign:{-1,1}){
                auto b=smoke;b.drift=int16_t(sign*drfire::SmokeDriftLimit);
                CHECK(drfire::valid(b));
                b.drift+=sign;CHECK(!drfire::valid(b));
            }
            // Its three puffs: 90 ticks each, the second and third waiting 5 and 10 ticks, unseen while they wait,
            // fading in over 15 ticks.
            {
                drfire::SmokeSim sim;unsigned calls=0;
                sim.puff(100.f,50.f,smoke,[&](float lo,float hi){++calls;return (lo+hi)*.5f;},[]{return 1;});
                CHECK(sim.count==3&&calls==3*6);
                CHECK(sim.parts[0].delay==0&&sim.parts[1].delay==5&&sim.parts[2].delay==10);
                CHECK(sim.parts[0].y==42.f&&sim.parts[0].x==100.f); // 8 px up, no spread at rnd 0
                CHECK(sim.parts[0].spin<0.f&&sim.parts[1].spin>0.f&&sim.parts[2].spin<0.f);
                sim.step();
                CHECK(sim.parts[0].life==89&&sim.parts[0].start==90&&sim.parts[1].life==90&&sim.parts[1].delay==4);
                CHECK(sim.parts[0].x==99.5f&&sim.parts[0].y==41.3125f);
                CHECK(sim.parts[1].x==100.f&&sim.parts[1].y==42.f);
                CHECK(drfire::SmokeSim::alpha(sim.parts[1])==0.f);
                CHECK(drfire::SmokeSim::alpha(sim.parts[0])>0.f&&drfire::SmokeSim::alpha(sim.parts[0])<.1f);
                for(int t=0;t<14;t++)sim.step();
                CHECK(drfire::SmokeSim::alpha(sim.parts[0])>.8f);
                for(int t=0;t<200;t++)sim.step();
                CHECK(sim.count==0);
                smoke.drift=drfire::encode_smoke_drift(2.f);
                sim.puff(100.f,50.f,smoke,[](float lo,float hi){return (lo+hi)*.5f;},[]{return 1;});
                sim.step();
                CHECK(sim.parts[0].x==100.5f&&sim.parts[0].y==42.3125f);
            }
            CHECK(drfloat::shown(line,0)==1&&drfloat::shown(line,4)==3&&drfloat::shown(line,100)==5);
            {auto b=line;b.instant=1;CHECK(drfloat::shown(b,0)==5);}
            CHECK(drfloat::rise(0)==16.f&&drfloat::rise(30)<.26f);
        }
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
    {
        Character preview{};
        CHECK(checkpoint_part(preview,".hattype!",39));
        CHECK(checkpoint_part(preview,".hairtype!",11));
        CHECK(checkpoint_part(preview,".glassestype!",4));
        CHECK(checkpoint_part(preview,".facetype!",1));
        CHECK(checkpoint_part(preview,".headtype!",27));
        CHECK(checkpoint_part(preview,".legstype!",43));
        CHECK(checkpoint_part(preview,".torsotype!",52));
        CHECK(!checkpoint_part(preview,".haircolour!",9));
        CHECK(!checkpoint_part(preview,".hairtype!",256));
        const uint8_t expected[]={27,11,39,4,1,52,43};
        CHECK(!memcmp(preview.parts,expected,sizeof(expected)));
    }
    bad=pick;bad.female=1;bad.parts[4]=1;bad.parts[0]=2;
    CHECK(!content.appearance(bad));CHECK(content.resident_defaults(bad)==16);
    CHECK(content.appearance(bad)&&bad.parts[4]==0&&bad.parts[0]==2);
    CHECK(!content.resident_defaults(bad));
    bad.skin=27;bad.hair=24;bad.parts[5]=3;
    CHECK(content.resident_defaults(bad)==(128|256|32)&&content.appearance(bad));
    bad.female=2;CHECK(!content.resident_defaults(bad)&&!content.appearance(bad));
    bad=pick;bad.specialHead=255;CHECK(!content.resident_defaults(bad)&&!content.appearance(bad));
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
    static_assert(drnet::protocol_fits(255) && !drnet::protocol_fits(0));
    static_assert(!drnet::protocol_fits(256) && !drnet::protocol_fits(65537));
    static_assert(release_compare("v3.0.0","3.0.0-rc1")>0);
    static_assert(release_compare("3.0.0-rc1+build.99","v3.0.0")<0);
    static_assert(release_compare("v2.9.1","3.0.0-rc1")<0);
    CHECK(!release_tag_valid("v3.0.0-rc1"));
    CHECK(release_compare("v2.9.0","2.9.0-field98")>0);
    CHECK(release_compare("2.9.0-rc.12","v2.9.0")<0);
    CHECK(release_compare("v2.9.0","2.9.0-dev")>0);
    CHECK(release_compare("2.9.1","v2.9.0-field98")>0);
    CHECK(release_compare("v2.9.0","2.9.1-rc.1")<0);
    CHECK(release_compare("v2.9.0","2.9.0+build.512")==0);
    CHECK(release_compare("v2.10.0","2.9.9999999")>0);
    CHECK(release_compare("2.9.0","v2.009.00")==0);
    CHECK(release_compare("v3.0.0","999999999999999999999999.0.0")<0);
    CHECK(!release_tag_valid("v2.9.0-field98"));
    CHECK(release_tag_valid("v2.8.0")&&release_tag_valid("2.8.0"));
    for(auto tag:{"","v","v1.2.3\\","v1.2.3\n","v1.2.3 ","v1..2","V1.2.3","v1.2.3.4","1.12345678.3","1.2.3\""})
        CHECK(!release_tag_valid(tag));
    // Exercise every declared message on every supported stream. Generate
    // bounded round trips and truncated records without opening a socket.
    {
        unsigned types=0,cases=0;
        uint8_t bytes[MaxPacketBytes]{},body[MaxPacketBytes]{},seed[16]={7};
        uint32_t state=12345;
        for(unsigned value=0;value<256;++value){
            const Type type=Type(value);
            if(!type_valid(type))continue;
            ++types;unsigned tested=0;
            for(int stream=0;stream<2;++stream){
                if(stream&&!unreliable_type(type))continue;
                const size_t header=stream?UnreliableHeaderBytes:HeaderBytes;
                for(size_t size=0;size<=MaxPacketBytes-header;++size){
                    if(!(stream?body_size_ok(type,size):reliable_body_size_ok(type,size)))continue;
                    for(unsigned k=0;k<16;++k){
                        for(size_t j=0;j<size;++j){state=1664525u*state+1013904223u;body[j]=uint8_t(state>>24);}
                        size_t n=stream?encode_unreliable(bytes,type,1,seed,body,size):encode(bytes,type,1,seed,body,size);
                        Packet q{};
                        CHECK(n==header+size&&decode(bytes,n,q)&&q.type==type&&q.size==size&&
                              q.unreliable==bool(stream)&&!memcmp(q.body,body,size));
                        CHECK(!decode(bytes,state%n,q));
                        for(bool receiving_host:{false,true}){
                            Session trial{};trial.begin(receiving_host,body,seed);trial.phase=Phase::Ready;
                            if(decode(bytes,n,q)&&trial.accept(q))CHECK(!trial.accept(q));
                        }
                        ++tested;++cases;
                    }
                }
            }
            CHECK(tested);
        }
        printf("Message property tests: %u types, %u generated records\n",types,cases);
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
        if(type==Type::Pick||type==Type::Collect||type==Type::Recruit){
            Character fuzz{};memcpy(&fuzz,p.body+(type==Type::Pick?0:RewardHeader),sizeof(fuzz));
            if(!valid_character(fuzz))semantic_rejections++;
        }else if(type==Type::SeatUpdate){
            Seat fuzz{};if(!read_seat(p.body,fuzz))semantic_rejections++;
        }
    }
    CHECK(semantic_rejections==3000);
    {
        using namespace drmission;
        Receiver r;Frame f{1,1,0,0,2,1,1,0,24,32};TileRow row{};row.number=1;
        Frame invalid_exit=f;invalid_exit.exit_marker_eligible=2;CHECK(!r.begin(invalid_exit,1));
        Frame invalid_siege=f;invalid_siege.siege_label=2;CHECK(!r.begin(invalid_siege,1));
        Frame invalid_camera=f;invalid_camera.arrival_camera={4000,100};
        CHECK(!r.begin(invalid_camera,1));
        invalid_camera.arrival_camera={INT16_MIN,1};
        CHECK(!r.begin(invalid_camera,1));
        {
            Frame siege=f;siege.siege_label=1;siege.arrival_camera={480,1024};
            uint8_t bytes[MaxPacketBytes]{},nonce[16]{1};Packet packet{};
            const auto size=encode(bytes,Type::MissionFrame,1,nonce,&siege,sizeof(siege));
            CHECK(size&&decode(bytes,size,packet));
            Frame received{};if(packet.body)memcpy(&received,packet.body,sizeof(received));
            Receiver staged{};CHECK(staged.begin(received,1)&&staged.staging.header.siege_label==1);
            CHECK(staged.staging.header.arrival_camera.x==480&&staged.staging.header.arrival_camera.y==1024);
            const uint8_t defeat=DefeatWithSiegeCaption;
            const auto defeat_size=encode(bytes,Type::Activity,2,nonce,&defeat,sizeof(defeat));
            CHECK(defeat_size&&decode(bytes,defeat_size,packet)&&packet.body[0]==DefeatWithSiegeCaption);
        }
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
            // A survivor's pose is only the in-vehicle bit; it round-trips and hides the survivor.
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=InVehicle;CHECK(tmp.actors(ba,33));
             CHECK(in_vehicle(tmp.shown.actors[0])&&!in_vehicle(tmp.shown.actors[1]));}
            // Protocol 51: out of the car, the other bits are its body (knocked down, dead or falling).
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=encode_body(-90.f,true);CHECK(tmp.actors(ba,33));
             const auto &b=tmp.shown.actors[0];CHECK(body_down(b)&&body_lying(b)&&body_tilt(b)==-90.f&&!in_vehicle(b));
             CHECK(!body_down(tmp.shown.actors[1]));}
            {
                Actors dead=ba;auto &a=dead.values[0];a.visual=DeadHuman;a.pose=encode_body(-6.f,false,true);
                Receiver tmp=r;CHECK(tmp.begin(bf,1));CHECK(tmp.actors(dead,33));
                CHECK(dead_human(tmp.shown.actors[0])&&body_tilt(tmp.shown.actors[0])==-6.f);
                a.kind=4;CHECK(dead_human(a));a.upper=1;CHECK(!dead_human(a));a.upper=0;a.kind=1;
                for(uint8_t pose:{uint8_t(0),uint8_t(InVehicle),encode_body(-90.f,true)}){
                    Receiver invalid=r;CHECK(invalid.begin(bf,1));a.pose=pose;CHECK(!invalid.actors(dead,33));
                }
                a.visual=DeadHuman+1;a.pose=encode_body(-90.f,false);
                Receiver other=r;CHECK(other.begin(bf,1));CHECK(!other.actors(dead,33));
            }
            CHECK(encode_body(10.f,false)==0&&encode_body(-29.f,false)==0&&encode_body(NAN,false)==0);
            CHECK(encode_body(45.f,false)==uint8_t((15+32)<<1)&&body_tilt(Actor{1,1,0,0,0,0,1,0,0,0,0,0,uint8_t((15+32)<<1)})==45.f);
            CHECK(encode_body(0.f,true)==uint8_t(Lying|(32<<1))&&encode_body(500.f,false)==uint8_t(63<<1)&&encode_body(-500.f,true)==uint8_t(Lying|2));
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=Lying;CHECK(!tmp.actors(ba,33));} // lying with no tilt code
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=encode_body(60.f,false);CHECK(tmp.actors(ba,33));
             CHECK(!body_lying(tmp.shown.actors[0])&&body_tilt(tmp.shown.actors[0])==60.f);}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=InVehicle|Lying;CHECK(!tmp.actors(ba,33));
             Actor in_car{};in_car.kind=1;in_car.pose=InVehicle|CarReady;CHECK(!body_down(in_car));}
            // Protocol 52: a pet's foot offset rides in aim_angle (1..2048); an aim past that is a survivor's only.
            ba.values[0].pose=0;
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].upper=1;ba.values[0].aim_angle=encode_pet_foot(0.f,6.f);CHECK(tmp.actors(ba,33));
             const auto foot=pet_foot(tmp.shown.actors[0]);CHECK(foot.x==0.f&&foot.y==6.f);}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].upper=1;ba.values[0].aim_angle=PetFootMax+1;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].upper=0;ba.values[0].aim_angle=PetFootMax+1;CHECK(tmp.actors(ba,33));
             const auto foot=pet_foot(tmp.shown.actors[0]);CHECK(foot.x==0.f&&foot.y==0.f);}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].upper=3;ba.values[0].aim_angle=encode_pet_foot(4.f,18.f);CHECK(tmp.actors(ba,33));
             const auto &pet=tmp.shown.actors[0];const auto foot=pet_foot(pet);CHECK(pet.upper==3&&foot.x==4.f&&foot.y==18.f);}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].upper=4;CHECK(!tmp.actors(ba,33));}
            ba.values[0].upper=0;ba.values[0].aim_angle=900;
            {Actor p{};p.upper=2;p.aim_angle=encode_pet_foot(4.f,18.f);auto f=pet_foot(p);CHECK(f.x==4.f&&f.y==18.f);
             p.aim_angle=encode_pet_foot(-99.f,99.f);f=pet_foot(p);CHECK(f.x==-16.f&&f.y==31.f);
             CHECK(encode_pet_foot(NAN,INFINITY)==encode_pet_foot(0.f,0.f)&&encode_pet_foot(15.f,31.f)==PetFootMax);
             p.aim_angle=0;f=pet_foot(p);CHECK(f.x==0.f&&f.y==0.f);}
            // The in-car bit carries the car's state for the guest's own car menu (Death Road Together).
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=InVehicle|CarArriving|CarStopped|CarReady;CHECK(tmp.actors(ba,33));
             CHECK(tmp.shown.actors[0].pose==15);}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].pose=16|InVehicle;CHECK(!tmp.actors(ba,33));}
            ba.values[0].pose=0;
            {int word[CarWords];const char *label[CarWords];
             CHECK(car_menu_items(0,word,label)==0);
             CarButton button;
             CHECK(!button.poll(1,1,false,10)&&!button.poll(1,1,false,500));
             CHECK(!button.poll(1,0,false,550)&&button.poll(1,1,false,580));
             CHECK(!button.poll(1,1,false,629)&&button.drive==1);
             CHECK(!button.poll(2,1,false,630)&&button.drive==2);
             CHECK(button.suspended(InVehicle,1,700)&&!button.suspended(InVehicle,0,700));
             CHECK(!button.suspended(0,1,700)&&!button.suspended(InVehicle,1,1000));
             CHECK(!button.suspended(InVehicle|CarArriving,1,700));
             CHECK(!button.poll(3,1,true,700)&&!button.poll(2,1,false,800)&&button.drive==0);
             CHECK(!button.poll(3,0,false,820)&&button.poll(3,1,false,850));
             CHECK(!button.poll(3,1,false,950)&&!button.poll(0,1,false,1000));
             CHECK(car_selection(0,0,4,0)==0);
             CHECK(car_selection(4,0,3,0)==0);
             for(int index=0;index<3;++index){
                 CHECK(car_selection(4,index+1,3,0)==index);
                 CHECK(car_selection(3,index,4,0)==index+1);
             }
             CHECK(car_selection(0,0,4,2)==1&&car_selection(4,0,3,1)==0);
             CHECK(car_selection(3,2,0,2)==0);
             CarButton gas;
             gas.poll(1,0,false,100);
             CHECK(gas.poll(1,1,false,130));
             CHECK(car_selection(4,1,4,gas.drive)==1);
             CHECK(!gas.poll(2,1,false,155)&&gas.drive==2);
             CHECK(car_selection(4,1,3,gas.drive)==0);
             CHECK(!gas.poll(3,1,true,165)&&!gas.drive);
             const auto ignition=vehicle_menu_pose(3,true),running=vehicle_menu_pose(1,true);
             CHECK(car_menu_items(ignition,word,label)==3&&word[0]==1);
             CHECK(car_choice_allowed(ignition,1)&&!car_choice_allowed(ignition,2));
             CHECK(car_choice_allowed(running,2)&&!car_choice_allowed(running,1));
             CHECK(!car_choice_allowed(vehicle_menu_pose(3,false),1));
             CHECK(!driver_can_depart(true,false));
             CHECK(driver_can_depart(true,true));
             CHECK(driver_can_depart(false,false));
             CHECK(!use_vehicle_camera({},false,true));
             CHECK(!use_vehicle_camera({64,128},true,true));
             CHECK(!use_vehicle_camera({64,128},false,false));
             CHECK(use_vehicle_camera({64,128},false,true));
             // P2's follower is last in the roster. P1 must not take it,
             // even when both players die in a single host tick.
             {
                 int team[8]={1,2,3,4,5,0,0,0},owners[4]={1,0,0,0};
                 uint64_t players[4]={11,22,0,0},orders[256]={};
                 unsigned live=(1u<<1)|(1u<<3)|(1u<<4);
                 auto pick=[&](unsigned lost){
                     fill_survivors(owners,team,players,orders,lost,[&](int id){return id<8&&(live&(1u<<id));});
                 };
                 orders[4]=22;pick(2);CHECK(owners[0]==1&&owners[1]==4);
                 owners[0]=owners[1]=0;live&=~(1u<<1);orders[3]=22;orders[4]=11;
                 pick(3);CHECK(owners[0]==4&&owners[1]==3);
                 owners[0]=owners[1]=0;orders[4]=0;pick(3);CHECK(owners[0]==4&&owners[1]==3);
                 owners[0]=owners[1]=0;live=1u<<3;pick(3);CHECK(!owners[0]&&owners[1]==3);
                 owners[1]=0;orders[3]=11;pick(2);CHECK(!owners[0]&&owners[1]==3);
                 owners[1]=0;orders[3]=0;live|=1u<<4;orders[4]=11;
                 pick(2);CHECK(owners[1]==3&&owners[0]==4);
                 owners[1]=0;live=0;pick(2);CHECK(!owners[1]);
                 owners[0]=0;orders[3]=22;team[0]=-1;team[1]=256;team[2]=3;team[3]=3;
                 live=1u<<3;pick(3);CHECK(!owners[0]&&owners[1]==3);
             }
             RideFollow ride{};
             for(unsigned tick=0;tick<10;tick++)CHECK(!ride.due(4,2,1,false,tick));
             CHECK(!ride.due(4,2,1,false,9)); // no progress while paused
             CHECK(!ride.due(4,3,1,false,10)); // reassigned on the last tick
             for(unsigned tick=11;tick<20;tick++)CHECK(!ride.due(4,3,1,false,tick));
             CHECK(ride.due(4,3,1,false,20));
             for(unsigned tick=21;tick<51;tick++)CHECK(!ride.due(4,3,1,true,tick));
             CHECK(ride.due(4,3,1,true,51));
             CHECK(!ride.due(4,4,1,false,52)&&!ride.due(4,0,1,false,53));
             CHECK(!ride.due(4,2,0,false,54));
             for(unsigned tick=55;tick<65;tick++)CHECK(!ride.due(4,2,1,false,tick));
             CHECK(!ride.due(4,2,1,false,70)&&!ride.due(4,2,6,false,71));
             ArrivalMenu arrival{};
             const auto driving=vehicle_menu_pose(1,true);
             CHECK(arrival.project(driving)==driving);
             arrival.observe(12,2,-2);
             CHECK(arrival.project(InVehicle)==InVehicle);
             CHECK(arrival.project(0)==0);
             arrival.observe(12,2,1);
             CHECK(arrival.project(driving)==(InVehicle|CarReady|CarArriving));
             CHECK(arrival.project(vehicle_menu_pose(0,true))==vehicle_menu_pose(0,true));
             int words[CarWords];const char *labels[CarWords];
             CHECK(car_menu_items(arrival.project(driving),words,labels)==4&&words[0]==0);
             CHECK(!strcmp(labels[0],"LET'S BOOGIE"));
             CHECK(car_choice_allowed(driving,words[0]));
             arrival.observe(0,2,0);
             arrival.observe(12,2,1);
             CHECK(car_menu_items(arrival.project(driving),words,labels)==3&&words[0]==2);
             for(int state:{0,2,3}){
                 arrival={};arrival.observe(12,2,-2);arrival.observe(12,2,state);
                 CHECK(arrival.project(driving)==driving);
             }
             arrival={};arrival.observe(12,2,-2);arrival.observe(13,2,1);
             CHECK(arrival.project(driving)==driving);
             arrival={};arrival.observe(12,2,-2);arrival.observe(12,3,1);
             CHECK(arrival.project(driving)==driving);
             arrival={};arrival.observe(12,2,-2);arrival.observe(12,0,-2);
             CHECK(arrival.project(driving)==driving);
             DriveSample accelerator{};
             auto holding=[&](uint64_t now){return accelerator.live(now,7,21,3,4,true);};
             for(unsigned word:{0u,1u,3u,4u,255u}){
                 accelerator.receive(word,100,7,21,3,4);CHECK(!holding(100));
             }
             auto pedal=[&](){accelerator.receive(2,100,7,21,3,4);};
             pedal();CHECK(holding(100)&&holding(183)&&!holding(184)&&!holding(185));
             pedal();CHECK(!holding(99)&&!holding(100));
             pedal();accelerator.receive(0,101,7,21,3,4);CHECK(!holding(101));
             pedal();CHECK(!accelerator.live(101,8,21,3,4,true)&&!holding(102));
             pedal();CHECK(!accelerator.live(101,7,22,3,4,true)&&!holding(102));
             pedal();CHECK(!accelerator.live(101,7,21,4,4,true)&&!holding(102));
             pedal();CHECK(!accelerator.live(101,7,21,3,2,true)&&!holding(102));
             pedal();CHECK(!accelerator.live(101,7,21,3,4,false)&&!holding(102));
             DepartureHold gate{};
             CHECK(!gate.suppress(7,0));
             gate.stay(7,1);
             for(uint32_t tick=2;tick<162;tick++){
                 gate.advance(7,tick);
                 if(tick%3==0)CHECK(gate.suppress(7,tick));
             }
             gate.stay(7,162);
             for(int i=0;i<20;++i)gate.advance(7,162);
             gate.advance(7,10000);
             CHECK(gate.suppress(7,10000));
             for(int i=1;i<=7;++i)gate.advance(7,10000+i);
             CHECK(gate.blocked);
             gate.advance(7,10008);CHECK(!gate.suppress(7,10008));
             gate.stay(7,0xffffffffu);
             gate.advance(7,0);CHECK(gate.suppress(7,0));
             gate.advance(8,1);CHECK(!gate.suppress(8,1));
             CHECK(vehicle_menu_pose(2,true)==InVehicle);
             CHECK(!car_choice_allowed(vehicle_menu_pose(2,true),2));
             CHECK(!car_choice_allowed(0,0)&&!car_choice_allowed(running,4));
             CHECK(car_choice_allowed(vehicle_menu_pose(-2,true),0)&&car_choice_allowed(ignition,3));
             CHECK(car_menu_items(InVehicle|CarStopped,word,label)==0); // not ready: the car is still moving
             CHECK(car_menu_items(InVehicle|CarArriving|CarReady,word,label)==4&&word[0]==0&&word[1]==2&&word[2]==3&&word[3]==0);
             CHECK(!strcmp(label[0],"LET'S BOOGIE")&&!strcmp(label[3],"GET OUT"));
             CHECK(car_menu_items(InVehicle|CarStopped|CarReady,word,label)==3&&word[0]==1&&word[1]==3&&word[2]==0);
             CHECK(car_menu_items(InVehicle|CarReady,word,label)==3&&word[0]==2&&!strcmp(label[0],"FLOOR IT!"));}
            {CrewEntry members[8]{};Actor riders[4]{};
             for(unsigned i=0;i<2;++i){
                 members[i].id=members[i].owner=uint8_t(i+1);
                 members[i].fielded=members[i].health=1;
                 riders[i].kind=1;riders[i].seat=uint8_t(i);riders[i].pose=InVehicle;
             }
             riders[2].kind=4;riders[2].pose=InVehicle;
             for(unsigned total=0;total<=8;++total)for(unsigned n=0;n<=9;++n){
                 const CarOccupancy c{n,total};
                 CHECK(c.show_count()==(n>0&&n<=total));
                 CHECK(c.full()==(total>0&&n==total));
             }
             auto count=[&]{return car_occupancy(riders,4,0,members);};
             CHECK(count().boarded==2&&count().total==2);
             riders[1].room=1;riders[3]=riders[0];
             CHECK(count().boarded==1&&count().total==2);
             members[2].id=3;members[2].fielded=members[2].health=1;
             CHECK(count().boarded==2&&count().total==3);
             members[2].health=0;members[0].fielded=0;
             CHECK(count().boarded==0&&count().total==1);}
            {MenuCommand c{5,0,CarMenu,3,0,0};CHECK(valid_menu_command(c));
             c.target=4;CHECK(!valid_menu_command(c));c.target=0;c.revision=1;CHECK(!valid_menu_command(c));
             c.revision=0;c.from=1;CHECK(!valid_menu_command(c));c.from=0;c.target_id=2;CHECK(!valid_menu_command(c));
             c.target_id=0;c.epoch=0;CHECK(!valid_menu_command(c));}
            // Props must have 0 weapon/aim/swing_ticks. Zombies carry their look in them (Protocol 31): tilt in
            // seat, attack timer in weapon (<= 1023), arm angle in aim_angle, hit flash in swing_ticks, pose <= 63.
            bf.count=3;Actors bz=batch;bz.number=2;bz.count=3;
            bz.values[2]={3,1,50,60,0,1,3,0,0,1,0,0,0,5,0,0};
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=0;bz.values[2].swing_ticks=1;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].swing_ticks=0;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
            bz.values[2].kind=2;bz.values[2].seat=encode_zombie_tilt(-90.f);bz.values[2].weapon=37;
            bz.values[2].aim_angle=encode_zombie_arm(245.4f);bz.values[2].swing_ticks=6;bz.values[2].pose=1|(3<<2)|16;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));
             const auto &z=tmp2.shown.actors[2];
             CHECK(zombie_tilt(z)==-90.f&&z.weapon==37&&std::fabs(zombie_arm(z)-245.4f)<.06f&&z.swing_ticks==6&&z.pose==29);}
            bz.values[2].weapon=1024;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=37;bz.values[2].pose=64;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].pose=0;
            // A car prop carries its wheel frame in step (0 none, 1-2).
            bz.values[2]={3,1,50,60,0,1,3,0,0,1,0,2,0,0,0,0};{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
            bz.values[2].step=3;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            // Protocol 33: the car's shake (angle in seat, speed in aim_angle, flash), only on a car with wheels.
            bz.values[2]={3,1,50,60,0,1,3,0,0,1,0,2,0,0,0,0};
            bz.values[2].seat=encode_zombie_tilt(-12.f);bz.values[2].aim_angle=encode_car_speed(3.f,4.f);bz.values[2].flash=-30;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));
             const auto &c=tmp2.shown.actors[2];
             CHECK(zombie_tilt(c)==-12.f&&c.aim_angle==500&&car_speed(c)==5.f&&c.flash==-30&&c.fatigue==0);}
            bz.values[2].flash=-65;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].flash=-30;bz.values[2].fatigue=1;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].fatigue=0;bz.values[2].step=0; // a prop without wheels sends no flash
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            // Protocol 50: in seat and aim_angle it sends its hit box instead (seat 0: none).
            bz.values[2].flash=0;encode_hit_box(bz.values[2],16.f,12.f);
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));
             const auto b=hit_box(tmp2.shown.actors[2]);CHECK(has_hit_box(tmp2.shown.actors[2])&&b.w==16.f&&b.h==12.f);}
            encode_hit_box(bz.values[2],6.f,0.f);CHECK(bz.values[2].seat==12&&bz.values[2].aim_angle==0);
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));CHECK(hit_box(tmp2.shown.actors[2]).w==6.f);}
            encode_hit_box(bz.values[2],8.f,8.2f);CHECK(bz.values[2].seat==16&&bz.values[2].aim_angle==82);
            encode_hit_box(bz.values[2],500.f,1000.f);CHECK(bz.values[2].seat==255&&bz.values[2].aim_angle==3600);
            encode_hit_box(bz.values[2],0.f,3.f);CHECK(!bz.values[2].seat&&!bz.values[2].aim_angle);
            encode_hit_box(bz.values[2],NAN,3.f);CHECK(!bz.values[2].seat&&!bz.values[2].aim_angle);
            bz.values[2].aim_angle=40;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));} // a height needs a width
            bz.values[2].aim_angle=0;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));CHECK(!has_hit_box(tmp2.shown.actors[2]));}
            // Lying weapons send none (their pose is set).
            bz.values[2].pose=LyingWeapon;bz.values[2].seat=12;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].pose=0;bz.values[2].seat=0;
            // Protocol 41: a lying weapon carries its weapon type for the guest's pickup prompt; no other prop does.
            bz.values[2]={3,1,50,60,0,1,3,0,0,1,0,0,0,0,0,0};bz.values[2].pose=LyingWeapon;bz.values[2].upper=64;
            bz.values[2].weapon=37;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));CHECK(tmp2.shown.actors[2].weapon==37);}
            bz.values[2].weapon=1025;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
            bz.values[2].weapon=1026;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=37;bz.values[2].pose=0;bz.values[2].upper=0;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=0;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
            CHECK(encode_car_speed(0,0)==0&&encode_car_speed(100.f,0)==3600&&encode_car_speed(NAN,1)==0);
            // Same reliable image on first sync and on a change of state.
            {
                auto &cabinet=bz.values[2];const Actor saved=cabinet;
                cabinet.prop_flags=PropSearched;
                CHECK(!streamed_change(saved,cabinet)&&!streamed_change(cabinet,saved));
                auto moved=cabinet;moved.x+=4;CHECK(streamed_change(cabinet,moved));
                CHECK(!parked_frame(cabinet)&&searched_prop(cabinet));
                uint8_t wire[drnet::MaxPacketBytes]{};drnet::Packet packet{};
                const size_t bytes=drnet::encode(wire,drnet::Type::MissionActors,1,seed,&bz,sizeof(bz));
                CHECK(bytes>0&&drnet::decode(wire,bytes,packet));
                Actors copy{};memcpy(&copy,packet.body,sizeof(copy));
                Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(copy,33));
                CHECK(searched_prop(tmp2.shown.actors[2]));
                cabinet.prop_flags|=2;CHECK(!prop_style_valid(cabinet));
                cabinet.prop_flags=PropSearched;cabinet.pose=LyingWeapon;CHECK(!prop_style_valid(cabinet));
                cabinet.pose=PropBlocker;CHECK(prop_style_valid(cabinet));
                cabinet.prop_flags|=16;CHECK(!prop_style_valid(cabinet));
                cabinet=saved;
            }
            // A dropped ember uses the existing actor record and keeps the host's randomized green.
            {
                const Actor prop=bz.values[2];
                auto &ember=bz.values[2];ember.pose=DroppedEmber;ember.upper=encode_ember_green(.35f);
                uint8_t wire[drnet::MaxPacketBytes]{};drnet::Packet packet{};
                const size_t bytes=drnet::encode(wire,drnet::Type::MissionActors,1,seed,&bz,sizeof(bz));
                CHECK(bytes>0&&drnet::decode(wire,bytes,packet));
                Actors copy{};memcpy(&copy,packet.body,sizeof(copy));
                Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(copy,33));
                const auto &shown=tmp2.shown.actors[2];
                CHECK(dropped_ember(shown)&&shown.id==ember.id&&shown.upper==ember.upper);
                CHECK(std::fabs(ember_green(shown)-.35f)<.001f);
                CHECK(encode_ember_green(-1.f)==0&&encode_ember_green(1.f)==255&&encode_ember_green(NAN)==0);
                ember.step=1;{Receiver other=r;CHECK(other.begin(bf,1));CHECK(!other.actors(bz,33));}
                ember.step=0;ember.visual=0;{Receiver other=r;CHECK(other.begin(bf,1));CHECK(!other.actors(bz,33));}
                ember.visual=1;ember.pose=DroppedEmber|LyingWeapon;
                {Receiver other=r;CHECK(other.begin(bf,1));CHECK(!other.actors(bz,33));}
                ember=prop;
            }
            {
                // At rest the car only sits 8 up; moving it bounces, and a crash turns it with the flash.
                const auto rest=car_shake(0.f,0.f,-30,.3f);CHECK(rest.lift==8.f&&rest.turn==0.f);
                const auto still=car_shake(3.f,0.f,0,.9f);CHECK(still.lift>8.f&&still.turn==0.f);
                const float k=9.f/10.f,a=.9f*k-.5f;
                const auto hit=car_shake(3.f,2.f,-30,.9f);
                CHECK(std::abs(hit.lift-(8.f+3.f*std::fabs(a)*k))<1e-5f&&std::abs(hit.turn-(2.f+3.f*a*k*-15.f))<1e-4f);
            }
            // A zombie keeps its flash in swing_ticks: flash and fatigue must be 0.
            bz.values[2]={3,1,50,60,0,1,2,0,0,1,0,0,0,0,0,0};
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
            bz.values[2].flash=3;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].flash=0;bz.values[2].fatigue=3;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            // Survivor shudder, head motion and fatigue survive a scene round trip.
            {Frame b2=bf;b2.count=2;Actors bs=batch;bs.number=2;bs.values[1].flash=30;bs.values[1].fatigue=62;
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(tmp2.actors(bs,33));
              CHECK(tmp2.shown.header.number==2&&tmp2.shown.actors[1].flash==30&&tmp2.shown.actors[1].fatigue==62);}
             bs.values[1].flash=-8;bs.values[1].head_ticks=35;bs.values[1].shake_x=-16;
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(tmp2.actors(bs,33));CHECK(tmp2.shown.actors[1].head_ticks==35&&tmp2.shown.actors[1].shake_x==-16);}
             bs.values[1].shake_x=65;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}
             bs.values[1].shake_x=0;
             bs.values[1].flash=65;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}
             bs.values[1].flash=64;bs.values[1].fatigue=101;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}
             bs.values[1].fatigue=100;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(tmp2.actors(bs,33));}
             // Protocol 43: a burning survivor's fire and spread; spread without a fire is refused.
             bs.values[1].fire=drfire::encode_fire(120,90,8.f,0.f);bs.values[1].fire_w=8;bs.values[1].fire_h=12;
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(tmp2.actors(bs,33));
              const auto &v=tmp2.shown.actors[1];CHECK(v.fire==91&&v.fire_w==8&&v.fire_h==12&&drfire::level(v.fire)==.9f);}
             bs.values[1].fire=0;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}
             bs.values[1].fire=drfire::FireTwice;bs.values[1].fire_w=bs.values[1].fire_h=0; // bit 7 alone isn't a fire
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}}
            CHECK(sizeof(Actor)==72&&sizeof(Actors)==581);
            {Actor prop{};prop.kind=3;
             float style[6]={.8f,.25f,1.f,.5f,1.f,.5f};
             capture_prop_style(prop,style);
             CHECK(prop_style_valid(prop)&&prop.dim[0]==51&&prop.dim[1]==191&&prop.dim[2]==0&&prop.dim[3]==127);
             CHECK(prop.size_x==0&&prop.size_y==-16);
             prop.kind=1;CHECK(!prop_style_valid(prop));
             prop.kind=3;prop.size_x=-32;CHECK(!prop_style_valid(prop));
             prop.size_x=97;CHECK(!prop_style_valid(prop));
             prop={};prop.prop_flags=1;CHECK(!prop_style_valid(prop));
             prop.kind=3;CHECK(prop_style_valid(prop));
             prop.prop_flags=5;CHECK(prop_style_valid(prop));
             prop.step=1;CHECK(!prop_style_valid(prop));prop.step=0;
             prop.prop_flags=6;CHECK(!prop_style_valid(prop));}
            {
                CHECK(hidden_prop(1,1.f)&&hidden_prop(255,.5f));
                CHECK(hidden_prop(0,0.f)&&hidden_prop(0,NAN));
                CHECK(!hidden_prop(0,1.f)&&!hidden_prop(0,.1f));
                Actor prop{};prop.kind=3;prop.visual=7;
                CHECK(scenery_shadow(prop)==.75f);
                prop.prop_flags=4;CHECK(scenery_shadow(prop)==.75f);
                prop.dim[3]=170;CHECK(std::abs(scenery_shadow(prop)-.25f)<.001f);
                prop.dim[3]=255;CHECK(!scenery_shadow(prop));prop.dim[3]=0;
                prop.prop_flags=1;CHECK(!scenery_shadow(prop));prop.prop_flags=0;
                for(auto pose:{FireOnly,DroppedEmber,LyingWeapon}){
                    prop.pose=pose;CHECK(!scenery_shadow(prop));
                }
                prop.pose=0;prop.step=1;CHECK(!scenery_shadow(prop));
                prop.step=0;prop.kind=1;CHECK(!scenery_shadow(prop));
            }
            {
                Actor chair{},parent{};chair.kind=3;chair.id=6;chair.carrier=1;chair.carrier_generation=33;
                parent.kind=1;parent.id=1;parent.generation=33;
                CHECK(follows(chair,parent));parent.generation++;
                CHECK(!follows(chair,parent));parent.generation=33;parent.room=1;
                CHECK(!follows(chair,parent));chair.carrier=6;
                CHECK(!valid_attachment(chair));chair.carrier=0;CHECK(!valid_attachment(chair));
                chair.carrier=1;chair.pose=PropBlocker;CHECK(!valid_attachment(chair));
            }
            {Frame b2=bf;b2.count=2;Actors bs=batch;bs.number=2;
             auto &pet=bs.values[1];pet.upper=1;pet.pet_pose=7;pet.pet_tilt=-29;
             {Receiver tmp=r;CHECK(tmp.begin(b2,1));CHECK(tmp.actors(bs,33));
              CHECK(tmp.shown.actors[1].pet_pose==7&&tmp.shown.actors[1].pet_tilt==-29);}
             pet.pet_pose=16;{Receiver tmp=r;CHECK(tmp.begin(b2,1));CHECK(!tmp.actors(bs,33));}
             pet.pet_pose=0;pet.upper=0;{Receiver tmp=r;CHECK(tmp.begin(b2,1));CHECK(!tmp.actors(bs,33));}}
            {Frame b2=bf;b2.count=2;Actors bs=batch;bs.number=2;
             bs.values[1].swing_ticks=4;bs.values[1].hit_pause=5;bs.values[1].draw_layer=-4;
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(tmp2.actors(bs,33));
              CHECK(tmp2.shown.actors[1].hit_pause==5&&tmp2.shown.actors[1].draw_layer==-4);}
             bs.values[1].hit_pause=6;{Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}
             bs.values[1].hit_pause=2;bs.values[1].swing_ticks=5;
             {Receiver tmp2=r;CHECK(tmp2.begin(b2,1));CHECK(!tmp2.actors(bs,33));}}
            // A fire patch the game draws invisible: flames only, nothing else of a prop.
            bz.values[2]={3,1,50,60,0,1,3,0,0,1,0,0,0,0,0,0};bz.values[2].pose=FireOnly;bz.values[2].visual=0;
            bz.values[2].fire=drfire::encode_fire(1,100,16.f,0.f);bz.values[2].fire_w=16;bz.values[2].fire_h=16;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));CHECK(fire_only(tmp2.shown.actors[2]));}
            bz.values[2].fire=0;bz.values[2].fire_w=bz.values[2].fire_h=0;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].fire=101;bz.values[2].visual=1;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].visual=0;bz.values[2].upper=3;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].upper=0;bz.values[2].pose=FireOnly|LyingWeapon;{Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].pose=0;bz.values[2].visual=1; // a visible prop may burn too
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));CHECK(!fire_only(tmp2.shown.actors[2]));}
            bz.values[2].fire=0;bz.values[2].fire_w=bz.values[2].fire_h=0;
            bz.values[2].pose=PropBlocker|PropNotMelee;bz.values[2].upper=uint8_t(-6);encode_hit_box(bz.values[2],16,8);
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));
             CHECK(prop_blocks(tmp2.shown.actors[2])&&!has_hit_box(tmp2.shown.actors[2]));}
            bz.values[2].item_dx=-21;bz.values[2].item_dy=15;bz.values[2].item_turn=64;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));const auto &item=tmp2.shown.actors[2];
             CHECK(item.item_dx==-21&&item.item_dy==15&&item.item_turn==64);}
            {auto wrong=bz;wrong.values[1].item_turn=1;Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(wrong,33));}
            bz.values[2].aim_angle=0;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            CHECK(car_wheel_frame(0.f,0)==1&&car_wheel_frame(0.f,1)==1&&car_wheel_frame(.1f,0)==0&&car_wheel_frame(NAN,3)==0);
            CHECK(projected_y(100.f,-13.25f)==86.75f&&projected_y(100.f,4.f)==104.f&&projected_y(100.f,0.f)==100.f);
            CHECK(item_offset(-3.5f)==-14&&item_offset(99999.f)==32767&&item_offset(-99999.f)==-32768);
            CHECK(item_sprite(10848,1,1,12000)==10849&&item_sprite(10848,-2,3,12000)==10842);
            CHECK(item_sprite(1,-2,1,12000)==0&&item_sprite(10848,1,2,10850)==0);
            CHECK(shake_coefficient(.125f)==8&&shake_coefficient(-.25f)==-16&&shake_coefficient(8.f)==64);
            CHECK(encode_zombie_tilt(500.f)==127&&int8_t(encode_zombie_tilt(-500.f))==-127&&encode_zombie_tilt(NAN)==0);
            CHECK(encode_zombie_arm(0.f)==1&&encode_zombie_arm(-90.f)==2701&&encode_zombie_arm(359.99f)==1&&encode_zombie_arm(NAN)==0);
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
            CHECK(sizeof(InputState)==52&&UnreliableHeaderBytes+sizeof(InputState)==88);
            {InputState v{};v.epoch=1;v.drive=2;CHECK(valid_input_state(v));
             v.drive=3;CHECK(!valid_input_state(v));v.drive=1;v.held=1;CHECK(!valid_input_state(v));
             v.held=0;v.door.id=1;CHECK(!valid_input_state(v));
             v.door.id=0;v.x=1;CHECK(!valid_input_state(v));v.x=0;
             uint8_t drive_wire[drnet::MaxPacketBytes]{},drive_nonce[16]={1};
             auto bytes=drnet::encode_unreliable(drive_wire,drnet::Type::MissionInput,3,drive_nonce,&v,sizeof(v));
             drnet::Packet received{};CHECK(bytes&&drnet::decode(drive_wire,bytes,received)&&received.size==sizeof(v)&&
                 memcmp(received.body,&v,sizeof(v))==0);}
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
                HostInputLatch waiting{};InputCounters totals{};uint32_t direction=0;
                InputState press=v;press.held=5;press.presses[PressAttack]=1;press.attack_seq=255;
                waiting.receive(press,totals,0,false,21,direction);
                auto current=waiting.input;
                CHECK(waiting.cancel_ballot_queue(current)==255&&current.buttons==4&&waiting.input.buttons==4);
                CHECK(waiting.cancel_ballot_queue(current)==0&&waiting.consume_tab());
                CHECK(waiting.poll_tick_buttons()==4&&waiting.consume_attack_seq()==0);
                press.held=0;waiting.receive(press,totals,0,false,22,direction);
                CHECK(waiting.poll_tick_buttons()==0); // no duplicate from repeated totals
                press.presses[PressAttack]++;press.attack_seq=1;
                waiting.receive(press,totals,0,false,23,direction);
                CHECK(waiting.poll_tick_buttons()==1&&waiting.cancel_ballot_queue(current)==0);
                CHECK(waiting.consume_attack_seq()==1); // already polled
                press.presses[PressAttack]+=3;press.attack_seq=4;
                waiting.receive(press,totals,0,false,24,direction);
                CHECK(waiting.poll_tick_buttons()==0&&waiting.poll_tick_buttons()==1);
                CHECK(waiting.cancel_ballot_queue(current)==4&&waiting.consume_attack_seq()==2);
                CHECK(!waiting.queued[PressAttack]&&waiting.poll_tick_buttons()==0);
            }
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
            // A fresh press after the road is valid. Do not carry that
            // exception into a same-stop outage or a delayed packet.
            CHECK(!stale_input(1,2,1000,22500,35));
            CHECK(stale_input(1,2,1000,22500,501));
            CHECK(stale_input(2,2,22500,23000,0));
            CHECK(!stale_input(2,2,22500,22999,500));
            CHECK(!stale_input(0,1,0,60000,0));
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
            // A room change is a keyframe of the new room: it is not held behind the previous room's keyframe,
            // but a real backlog or a stop still holds it.
            HiccupGate rooms{};rooms.sent_keyframe(5);
            CHECK(rooms.step(60000,1000,9000)==HiccupGate::Skip);
            CHECK(rooms.step(60000,2000,9000,true)==HiccupGate::Publish && rooms.keyframe_in_flight);
            rooms.sent_keyframe(6);CHECK(rooms.recovery_frame==6 && rooms.step(60000,3000,9000)==HiccupGate::Skip);
            CHECK(rooms.step(349999,4000,9000,true)==HiccupGate::Publish);
            CHECK(rooms.step(350000,5000,9000,true)==HiccupGate::Skip && !rooms.stopped && rooms.episodes==0);
            HiccupGate halted{};
            CHECK(halted.step(350000,1,8000)==HiccupGate::Skip && halted.stopped);
            CHECK(halted.step(200000,2,8000,true)==HiccupGate::Skip);
            CHECK(halted.step(200000,3,7000,true)==HiccupGate::Keyframe);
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
        char label[80]="BACK",description[5000]="Description  ZOMBO POINTS: 9 / 10";
        CHECK(upgrade_exit(label,description,2));
        strcpy(label,"Leave for now");CHECK(upgrade_exit(label,description,8));
        strcpy(label,"Leave this thing be");CHECK(upgrade_exit(label,description,1));
        CHECK(!upgrade_exit(label,description,9)&&!upgrade_exit(label,description,0));
        strcpy(label,"Unlock");CHECK(!upgrade_exit(label,description,2));
        strcpy(label,"BACK");strcpy(description,"Other dialogue");CHECK(!upgrade_exit(label,description,2));
        memset(description,'a',sizeof(description));CHECK(!upgrade_exit(label,description,2));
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
        Open o{5,3,Timed,15,1,7,"Vote"};
        {
            HeldPanel held{};held.prior=o;held.image.id=o.id;
            strcpy(held.text,"Leave?");strcpy(held.choices[0],"Stay");
            char names[8][80]={"Stay"};
            auto next=o;next.seconds=3;
            CHECK(held.matches(next,held.image,"Leave?",names));
            CHECK(!held.matches(next,held.image,"New?",names));
            auto icon=held.image;icon.hint=1;
            CHECK(!held.matches(next,icon,"Leave?",names));
            names[0][0]='X';CHECK(!held.matches(next,held.image,"Leave?",names));names[0][0]='S';
            for(int j=0;j<7;j++){
                next=o;
                switch(j){
                    case 0:next.id++;break;case 1:next.count=9;break;
                    case 2:next.members=1;break;case 3:next.title[0]='X';break;
                    case 4:next.mode=Host;break;case 5:next.lines++;break;
                    case 6:next.count=2;break;
                }
                CHECK(!held.matches(next,held.image,"Leave?",names));
            }
            held.prior.id=0;CHECK(!held.matches(o,held.image,"Leave?",names));
        }
        {
            Ballot b{};b.id=5;b.count=3;b.members=7;b.mode=Timed;b.deadline=18000;
            auto state=snapshot(b,4000);CHECK(valid_marks(state,o)&&state.left_ms==14000);
            Deadline d;d.sync(state,2000,160);CHECK(d.end==15920);
            d.sync(state,3000,160);CHECK(d.end==15920);
            state.left_ms=1200;d.sync(state,3000,160);CHECK(d.end==4120);
            d.resume(3400,8400);CHECK(d.end==9120);
            d.resume(9500,10500);CHECK(d.end==9120);
            state.voters=16;CHECK(!valid_marks(state,o));state.voters=1;
            state.picks[2]=0;CHECK(!valid_marks(state,o));
        }
        Marks marks{5,{1,2,-1,-1}};
        Roll r{5,{0,15,17},2,0};CHECK(valid_roll(r,o,marks));
        {   // The event's picture: a card in the installed sprites, a pet body in banks 1-3, or a valid character.
            Icon i{5,NoIcon,0,0,{0,0,0},0,0,{}};CHECK(valid_icon(i,100));
            i.id=0;CHECK(!valid_icon(i,100));i.id=5;i.image=3;CHECK(!valid_icon(i,100));
            i.kind=CardIcon;CHECK(valid_icon(i,100));i.crew_id=1;CHECK(!valid_icon(i,100));i.crew_id=0;i.image=100;CHECK(!valid_icon(i,100));i.image=0;CHECK(!valid_icon(i,100));
            i.image=3;i.upper=1;CHECK(!valid_icon(i,100));i.upper=0;
            i.kind=4;CHECK(!valid_icon(i,100));
            i={5,PetIcon,1,2,{0,0,0},3,0,{}};CHECK(!valid_icon(i,100));i.crew_id=255;CHECK(valid_icon(i,100));i.upper=3;CHECK(valid_icon(i,100));i.upper=4;CHECK(!valid_icon(i,100));
            i.upper=0;CHECK(!valid_icon(i,100));i.upper=1;i.image=2;CHECK(!valid_icon(i,100));
            i={5,CharacterIcon,0,0,{0,0,0},0,0,{}};CHECK(!valid_icon(i,100));
            strcpy(i.look.name,"Buddy");CHECK(!valid_icon(i,100));i.crew_id=1;CHECK(valid_icon(i,100));i.upper=1;CHECK(!valid_icon(i,100));i.upper=0;
            i.look.name[0]=34;CHECK(!valid_icon(i,100));
        }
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
        // Everyone has picked: the vote is decided SettleMs (3 s) after the first tick that saw it, not at once.
        CHECK(b.pick(1,2)&&b.pick(2,2)&&b.result(100)==-1);
        b.settle(100);CHECK(b.deadline==100+SettleMs);
        b.settle(2000);CHECK(b.deadline==100+SettleMs); // later ticks keep the first countdown
        CHECK(b.result(99+SettleMs)==-1&&b.result(100+SettleMs)==2);
        CHECK(b.pick(0,1)&&b.pick(1,1)&&b.result(100+SettleMs)==1); // picks can change in the countdown
        CHECK(b.pick(0,2)&&b.pick(1,2));
        b.mode=Host;CHECK(!b.pick(1,2));CHECK(b.result(0)==2);
        b.mode=First;CHECK(b.result(0)==2);
        Ballot four;four.members=15;four.count=2;four.deadline=10000;
        for(int seat:{0,1,3})CHECK(four.pick(seat,1));
        CHECK(four.picks[2]==-1&&four.result(100)==-1&&!all_picked(four.members,four.picks));
        four.settle(100);CHECK(four.deadline==10000); // someone hasn't picked: no countdown
        CHECK(four.pick(2,1)&&all_picked(four.members,four.picks)&&four.result(100)==-1);
        four.settle(9000);CHECK(four.deadline==10000); // less than 3 s left: the vote's own timer ends it
        CHECK(four.result(9999)==-1&&four.result(10000)==1);
        {Ballot host=four;host.mode=Host;host.settle(100);CHECK(host.deadline==10000);} // only timed votes count down
        {int8_t none[4]{-1,-1,-1,-1};CHECK(!all_picked(0,none));}
        char badText[]={'a',0,'b',0};CHECK(!plain(badText));CHECK(plain("Food\nfound"));CHECK(!plain("bad\ttext"));
        CHECK(plain("To start the \x9c\xd6 road"));CHECK(!plain("del\x7f"));CHECK(!plain("bell\x07"));
        {
            // Road scenery uses one bounded layer per reliable packet and a separate
            // newest-wins position sample. The guest never consumes a native pointer.
            CHECK(drroad::portrait_mask(0,3,0x23)==3);
            CHECK(drroad::portrait_mask(0,0,3)==0);
            CHECK(drroad::portrait_mask(4,3,3)==4);
            drroad::Rain rain;drblood::Mrand rain_rng{123};
            for(unsigned t=1;t<=600;++t)rain.advance(1,t,10000,320,70,-2,rain_rng);
            CHECK(rain.count>0&&rain.count<=drroad::Rain::Capacity);
            const auto seed=rain_rng.seed;
            rain.advance(1,600,1000,320,70,-2,rain_rng);
            CHECK(rain_rng.seed==seed);
            for(unsigned t=601;t<=630;++t)rain.advance(1,t,0,320,70,-2,rain_rng);
            CHECK(!rain.count);
            rain.advance(1,631,1000,320,70,-2,rain_rng);
            CHECK(rain.count==15);
            rain.advance(2,632,0,320,70,-2,rain_rng);
            CHECK(!rain.count);
            rain.advance(2,633,1000,NAN,70,-2,rain_rng);
            CHECK(!rain.count);
            drroad::SceneryLayer layer{};
            layer.generation=5;layer.index=3;layer.base=100;layer.stride=16;layer.theme=2;layer.parallax=.5f;
            layer.tiles[3]={10,4.f,6.f,10.f,1};
            CHECK(drroad::valid(layer,200));
            auto bad=layer;bad.index=drroad::Layers;CHECK(!drroad::valid(bad,200));
            bad=layer;bad.tiles[3].x=NAN;CHECK(!drroad::valid(bad,200));
            bad=layer;bad.tiles[3].sprite=200;CHECK(!drroad::valid(bad,200));
            bad=layer;bad.tiles[3].flip=4;CHECK(!drroad::valid(bad,200));
            bad=layer;bad.parallax=INFINITY;CHECK(!drroad::valid(bad,200));
            drroad::Motion motion{5,100,-1456.f,-.85f};
            drroad::WeatherClock weather;
            CHECK(weather.advance(1,42,1000)==42&&weather.advance(1,42,1100)==48);
            CHECK(weather.advance(1,45,1100)==48&&weather.advance(1,45,1400)==57);
            CHECK(weather.advance(1,45,2900)==57&&weather.advance(1,45,7500)==57);
            CHECK(weather.advance(1,46,7516)==57&&weather.advance(1,59,7730)==59);
            CHECK(weather.advance(2,1,7800)==1);
            CHECK(weather.advance(3,UINT32_MAX,7801)==UINT32_MAX&&weather.advance(3,1,7835)==1);
            CHECK(drroad::new_trip({},0.f,100));
            CHECK(!drroad::new_trip({1,1,8000.f,.125f},8012.5f,100));
            CHECK(drroad::new_trip({1,1,861560.f,-.125f},864000.f,106));
            CHECK(drroad::new_trip({1,1,864000.f,0.f},861560.f,118));
            CHECK(drroad::new_trip({1,1,123.f,0.f},123.f,501));
            drroad::TripClock trip;
            trip.accept({1,0,100.f,.125f},1000,240);
            CHECK(trip.at(1000)==100.f&&trip.at(900)==100.f);
            trip.accept({1,6,112.5f,.125f},1100,240);
            CHECK(trip.at(1100)==112.5f&&trip.at(1200)==140.f);
            CHECK(trip.at(9999)==165.f);
            trip.accept({2,1,-50.f,0.f},1200,1000);
            CHECK(trip.at(1200)==-50.f);
            trip.accept({2,2,0.f,4.f},1300,1000);
            CHECK(trip.position==32.f);
            trip.accept({2,3,0.f,-4.f},1400,1000);
            CHECK(trip.position==-32.f);
            trip.accept({2,4,0.f,.125f},3000,1000);
            CHECK(trip.position==0.f&&trip.error==0.f);
            CHECK(drroad::valid(motion));auto impossible=motion;impossible.trip=INFINITY;CHECK(!drroad::valid(impossible));
            drnet::Session guest{};uint8_t nonce[16]={1},fp[32]{},wire[drnet::MaxPacketBytes],domain[16];
            guest.begin(false,fp,nonce);guest.phase=drnet::Phase::Ready;memcpy(guest.nonce,nonce,16);
            drnet::Session::derive_unreliable_nonce(nonce,true,domain);
            drnet::Packet packet{};
            size_t n=drnet::encode(wire,drnet::Type::RoadScenery,1,nonce,&layer,sizeof(layer));
            CHECK(n&&drnet::decode(wire,n,packet)&&guest.accept(packet));
            drroad::SceneryLayer copy{};if(packet.body)memcpy(&copy,packet.body,sizeof(copy));
            CHECK(drroad::valid(copy,200)&&copy.tiles[3].sprite==10&&copy.tiles[3].y==6.f);
            n=drnet::encode_unreliable(wire,drnet::Type::RoadMotion,12,domain,&motion,sizeof(motion));
            CHECK(n&&drnet::decode(wire,n,packet)&&guest.accept_unreliable(packet)==drnet::UnreliableStatus::Accepted);
            CHECK(guest.accept_unreliable(packet)==drnet::UnreliableStatus::Stale);
        }
        {
            // Protocol 73 CombatFx: packed flags, cropped debris sub-rects, multi-chunk validation, layer mapping & playout buffer.
            CHECK(drfx::map_pass_to_particle_layer(1)==3 && drfx::map_pass_to_particle_layer(2)==2 &&
                  drfx::map_pass_to_particle_layer(3)==1 && drfx::map_pass_to_particle_layer(0)==0);
            CHECK(drfx::kind_priority(drfx::Swoosh)<drfx::kind_priority(drfx::Smoke) &&
                  drfx::kind_priority(drfx::Smoke)<drfx::kind_priority(drfx::Gib) &&
                  drfx::kind_priority(drfx::Gib)<drfx::kind_priority(drfx::Debris));
            drfx::Frame empty{};empty.epoch=8;empty.seq=1;empty.room=4;empty.part=0;empty.parts=1;empty.count=0;
            CHECK(drfx::valid(empty,drfx::Header,16000));
            empty.parts=2;CHECK(!drfx::valid(empty,drfx::Header,16000)); // multi-part chunk must be non-empty
            drfx::Frame f{};f.epoch=8;f.seq=2;f.room=4;f.part=0;f.parts=1;f.count=1;
            auto &s=f.sprites[0];s.event=411;s.id=5800;s.kind=drfx::Swoosh;s.sx=256;s.sy=256;s.set_flags(1,0,1,false);
            const auto bytes=drfx::Header+sizeof(drfx::Sprite);
            CHECK(drfx::valid(f,bytes,16000));
            s.event=0;CHECK(!drfx::valid(f,bytes,16000));s.event=411;
            {
                drfx::Buffer ring{};
                drfx::Emitters pool{};
                auto burst=f;burst.tick=50;burst.sprites[0].kind=drfx::Smoke;
                ring.push(burst,1000);
                auto frame=ring.sample(8,4,1000,1000);
                pool.advance(8,4,frame,1000,1000);pool.advance(8,4,frame,1000,1000);
                CHECK(pool.count==1);
                ++burst.seq;++burst.tick;burst.sprites[0].x=8;
                ring.push(burst,1017);
                pool.advance(8,4,ring.sample(8,4,1017,1017),1017,1017);
                int x=-1;
                pool.render(1034,1,[&](auto &v,auto &,unsigned){x=v.x;});
                CHECK(x==16&&pool.count==1);
                pool.advance(8,4,nullptr,1038,1048,180);CHECK(!pool.count);
                pool.advance(8,4,nullptr,1052,1052);CHECK(!pool.count);
                pool.advance(8,5,frame,1052,1052);CHECK(!pool.count);
                for(auto kind:{drfx::Gib,drfx::Debris}){
                    drfx::Buffer fragments{};
                    burst.sprites[0].kind=kind;burst.sprites[0].rgba[3]=119;
                    fragments.push(burst,2000);
                    pool.advance(8,4,fragments.sample(8,4,2000,2000),2000,2000);
                    auto opacity=[&](unsigned at){
                        int alpha=-1;
                        pool.advance(8,4,nullptr,at,at+8,300);
                        pool.render(at,1,[&](auto &v,auto &,unsigned){alpha=v.rgba[3];});
                        return alpha;
                    };
                    CHECK(opacity(2033)==119&&opacity(2050)==119);
                    CHECK(opacity(2060)==63&&opacity(2069)==-1);
                    pool.reset();
                    pool.advance(8,4,fragments.sample(8,4,2000,2000),2000,2000);
                    pool.advance(8,5,nullptr,2020,2020);CHECK(!pool.count);
                }
            }
            CHECK(!drfx::valid(f,bytes-1,16000));
            s.flags=0x40;CHECK(!drfx::valid(f,bytes,16000)); // reserved flag bit
            s.set_flags(1,0,1,false,true);CHECK(!drfx::valid(f,bytes,16000)); // ShadowBit requires CropBit
            s.set_flags(1,0,1,false,false);
            s.cx=2;CHECK(!drfx::valid(f,bytes,16000));s.cx=0; // non-zero crop fields without CropBit
            s.kind=drfx::Debris;s.set_flags(2,1,0,true,true);s.cx=4;s.cy=6;s.cw=8;s.ch=8;
            CHECK(drfx::valid(f,bytes,16000)&&s.shadow());
            s.cw=0;CHECK(!drfx::valid(f,bytes,16000));s.cw=8;
            s.cx=250;s.cw=10;CHECK(!drfx::valid(f,bytes,16000));s.cx=4;s.cw=8; // cx+cw > 255
            s.id=16000;CHECK(!drfx::valid(f,bytes,16000));s.id=5800;
            s.kind=uint8_t(drfx::Debris+1);CHECK(!drfx::valid(f,bytes,16000));s.kind=drfx::Debris;
            s.sx=0;CHECK(!drfx::valid(f,bytes,16000));s.sx=256;
            f.parts=0;CHECK(!drfx::valid(f,bytes,16000));f.parts=drfx::MaxParts+1;CHECK(!drfx::valid(f,bytes,16000));
            f.parts=2;f.part=2;CHECK(!drfx::valid(f,bytes,16000));f.parts=1;f.part=0;
            f.count=drfx::Cap+1;CHECK(!drfx::valid(f,sizeof(f),16000));
            f.count=1;
            {
                auto test=f;auto &sprite=test.sprites[0];
                auto older=sprite;older.x-=12;older.y+=4;
                sprite.track(older,1);CHECK(sprite.vx==12&&sprite.vy==-4);
                CHECK(drfx::valid(test,bytes,16000));
                sprite.vx=-33;CHECK(!drfx::valid(test,bytes,16000));
                sprite.vx=1;sprite.kind=drfx::Impact;CHECK(!drfx::valid(test,bytes,16000));
                sprite.track(older,1);CHECK(!sprite.vx&&!sprite.vy);
                sprite.kind=drfx::Debris;older.event++;sprite.track(older,1);
                CHECK(!sprite.vx&&!sprite.vy);
            }
            {
                static drfx::Buffer mixed;mixed.reset();
                auto a=f;a.seq=870;a.tick=1230;a.sprites[0].kind=drfx::Impact;
                auto b=a;b.seq++;b.tick+=2;b.parts=2;b.part=1;b.sprites[0].event++;
                auto c=b;c.seq++;c.tick+=2;c.part=0;c.sprites[0].event++;
                CHECK(mixed.push(a,700)&&mixed.push(b,700)&&mixed.push(c,701));
                const auto *last=mixed.sample(f.epoch,f.room,701,701);
                const auto *mid=mixed.burst_start(last,869,701);
                CHECK(mid&&mid->seq==871);
                const auto *old=mixed.skipped_before(*mid,869,701);
                CHECK(old&&old->seq==870);
                drfx::Emitters stream;stream.consume(*mid);
                CHECK(stream.rescue(*old,701)==1&&!stream.rescue(*old,701));
                CHECK(mixed.burst_start(last,871,702)==last&&mixed.burst_start(last,869,718)==last);
                c.part=1;c.sprites[0].event++;CHECK(mixed.push(c,702));
                CHECK(mixed.burst_start(last,869,702)==mid);
                c.part=0;c.parts=1;c.count=0;c.seq++;c.tick++;
                CHECK(mixed.push(c,702));
                const auto *clear=mixed.sample(f.epoch,f.room,702,702);
                CHECK(clear&&!clear->count&&mixed.burst_start(clear,869,702)==clear);
            }
            {
                static drfx::Buffer pair;pair.reset();
                auto prior=f;prior.seq=824;prior.tick=100;prior.sprites[0].kind=drfx::Impact;
                auto later=prior;later.seq++;later.tick+=3;later.parts=2;
                CHECK(pair.push(prior,700)&&pair.push(later,701));
                const auto *part=pair.sample(f.epoch,f.room,702,702);
                CHECK(part&&part->seq==825);
                CHECK(pair.burst_start(part,823,702)->seq==824);
                CHECK(pair.burst_start(part,824,702)==part&&pair.burst_start(part,823,720)==part);
                later.part=1;later.sprites[0].event++;
                CHECK(pair.push(later,703)&&pair.burst_start(part,823,703)==part);
            }
            {
                static drfx::Buffer partial;partial.reset();
                auto part=f;part.parts=3;part.seq=1172;part.tick=50;part.sprites[0].kind=drfx::Impact;
                CHECK(partial.push(part,1000));part.part=1;CHECK(!partial.push(part,1000));
                part.seq++;part.tick+=2;part.sprites[0].event++;CHECK(partial.push(part,1000));
                part.seq++;part.tick++;part.sprites[0].event++;CHECK(partial.push(part,1000));
                const auto *last=partial.sample(f.epoch,f.room,1001,1001);
                const auto *middle=partial.burst_start(last,1171,1001);
                CHECK(middle&&middle->seq==1173);
                const auto *earlier=partial.partial_events(*middle,1171,1001);
                CHECK(earlier&&earlier->seq==1172&&!partial.partial_events(*middle,1172,1001));
                CHECK(!partial.partial_events(*middle,1171,1020));
                drfx::Emitters e;e.consume(*middle);CHECK(e.rescue(*earlier,1001)==1);
                CHECK(!e.rescue(*earlier,1001)&&e.count==2);
                e.advance(part.epoch,part.room,last,1016,1016);CHECK(e.count==2);
            }
            // Wire round-trip + Session unreliable stream acceptance
            {
                drnet::Session guest{};uint8_t nonce[16]={3},fp[32]{},wire[drnet::MaxPacketBytes],domain[16];
                guest.begin(false,fp,nonce);guest.phase=drnet::Phase::Ready;memcpy(guest.nonce,nonce,16);
                drnet::Session::derive_unreliable_nonce(nonce,true,domain);
                drnet::Packet pkt{};
                const size_t n=drnet::encode_unreliable(wire,drnet::Type::CombatFx,5,domain,&f,bytes);
                CHECK(n&&drnet::decode(wire,n,pkt)&&guest.accept_unreliable(pkt)==drnet::UnreliableStatus::Accepted);
                CHECK(guest.accept_unreliable(pkt)==drnet::UnreliableStatus::Stale);
                drfx::Frame back{};memcpy(&back,pkt.body,pkt.size);
                const size_t earlier=drnet::encode_unreliable(wire,drnet::Type::CombatFx,4,domain,&f,bytes);
                CHECK(earlier&&drnet::decode(wire,earlier,pkt));
                CHECK(guest.accept_unreliable(pkt)==drnet::UnreliableStatus::Accepted);
                CHECK(guest.accept_unreliable(pkt)==drnet::UnreliableStatus::Stale);
                CHECK(drfx::valid(back,pkt.size,16000)&&back.sprites[0].cropped()&&back.sprites[0].cw==8&&back.sprites[0].layer()==2);
            }
            // Late chunks can complete a queued frame but cannot resurrect a superseded frame.
            {
                drfx::Buffer queue{};
                drfx::Frame chunk{};
                chunk.epoch=10;chunk.room=2;chunk.seq=0xffff;chunk.part=1;chunk.parts=2;chunk.count=1;
                queue.push(chunk,100);
                chunk.seq=0;chunk.part=0;
                queue.push(chunk,116);
                chunk.seq=0xffff;
                queue.push(chunk,117);
                chunk.seq=0xfffe;
                queue.push(chunk,118);
                const auto *old=queue.sample(10,2,110,118);
                CHECK(old&&old->seq==0xffff&&old->count==2);
                const auto *latest=queue.sample(10,2,118,118);
                CHECK(latest&&latest->seq==0&&queue.size==2);
            }
            // Playout ring: delayed alignment, drop bridging, multi-chunk assembly, clear frame, expiry, room reset.
            {
                drfx::Buffer buf{};
                drfx::Frame p0{},p1{},clr{};
                p0.epoch=10;p0.seq=1;p0.room=2;p0.part=0;p0.parts=2;p0.count=1;
                p0.sprites[0].id=100;p0.sprites[0].kind=drfx::Swoosh;p0.sprites[0].sx=256;p0.sprites[0].sy=256;
                p1.epoch=10;p1.seq=1;p1.room=2;p1.part=1;p1.parts=2;p1.count=1;
                p1.sprites[0].id=200;p1.sprites[0].kind=drfx::Debris;p1.sprites[0].sx=256;p1.sprites[0].sy=256;
                p1.sprites[0].set_flags(3,0,0,true);p1.sprites[0].cw=4;p1.sprites[0].ch=4;
                buf.push(p0,1000);
                // Delayed playout: target_ms=940 < 1000 does not draw early; target_ms=1000 draws chunk 0 provisionally.
                CHECK(buf.sample(10,2,940,1000)==nullptr);
                const auto *v0=buf.sample(10,2,1000,1040);
                CHECK(v0&&v0->count==1);
                // Chunk 1 merges in place into seq=1.
                buf.push(p1,1002);
                CHECK(drfx::playback_delay(0)==0&&drfx::playback_delay(17)==0);
                CHECK(drfx::playback_delay(25)==8&&drfx::playback_delay(50)==17);
                CHECK(drfx::playback_delay(150)==17);
                CHECK(drfx::playback_delay(150,140)==12);
                CHECK(drfx::playback_delay(150,180)==8);
                CHECK(drfx::playback_delay(19,300)==0);
                CHECK(drfx::playback_delay(90,220)==4&&drfx::playback_delay(90,268)==0);
                for(unsigned ms=1;ms<350;++ms)
                    CHECK(drfx::playback_delay(90,ms)<=drfx::playback_delay(90,ms-1));
                CHECK(drfx::playback_delay(17,180)==0);
                const auto *v1=buf.sample(10,2,1016,1040);
                CHECK(v1&&v1->count==2);
                CHECK(buf.sample(10,2,1034,1040)==v1);
                CHECK(!buf.sample(10,2,1030,1041));
                CHECK(!buf.sample(10,2,1035,1040));
                CHECK(!buf.sample(10,2,1200,1260));
                CHECK(!buf.sample(10,2,1000,999));
                // Stale room never returns room 2's FX.
                CHECK(buf.sample(10,3,1016,1076)==nullptr);
                // A new arrival must not make the old frame young again.
                clr.epoch=10;clr.seq=2;clr.room=2;clr.parts=1;
                auto stalled=buf;
                stalled.push(clr,1170);
                CHECK(!stalled.sample(10,2,1030,1176));
                {
                    uint64_t target=1168;
                    CHECK(!stalled.for_draw(10,2,target,1176,250)&&target==1168); // clear
                    auto burst=buf;
                    auto late=p0;late.seq=2;late.parts=1;
                    burst.push(late,1175);
                    CHECK(!burst.for_draw(10,2,target,1176,120)&&target==1168);
                    CHECK(!burst.for_draw(10,1,target,1176,250)&&target==1168);
                    CHECK(!burst.for_draw(11,2,target,1176,250)&&target==1168);
                    CHECK(!burst.for_draw(10,2,target,1174,250)&&target==1168);
                    auto f=burst.for_draw(10,2,target,1176,250);
                    CHECK(f&&f->seq==2&&target==1175);
                    target=1210;
                    CHECK(!burst.for_draw(10,2,target,1218,250)&&target==1210);
                    auto steady=buf;
                    steady.push(late,1015);target=1008;
                    f=steady.for_draw(10,2,target,1016,250);
                    CHECK(f&&f->seq==1&&target==1008);
                }
                {
                    drfx::Emitters e;
                    drfx::Frame candidate{};candidate.epoch=4;candidate.room=2;candidate.tick=50;
                    CHECK(drfx::in_prefix(candidate,4,2,50,true));
                    CHECK(!drfx::in_prefix(candidate,4,2,50,false));
                    CHECK(!drfx::in_prefix(candidate,4,2,51,true));
                    CHECK(!drfx::in_prefix(candidate,4,2,37,true));
                    CHECK(!drfx::in_prefix(candidate,5,2,50,true));
                    CHECK(!drfx::in_prefix(candidate,4,3,50,true));
                    drfx::Assembled prev{},now{};
                    prev.epoch=now.epoch=10;prev.room=now.room=2;prev.seq=65535;now.seq=0;
                    prev.parts=prev.part_mask=now.parts=now.part_mask=1;
                    now.at_ms=1015;now.tick=57;now.count=now.part_count[0]=2;
                    auto &first=now.part_sprites[0][0];first.event=1;first.kind=drfx::Impact;
                    auto &smoke=now.part_sprites[0][1];smoke.event=2;smoke.kind=drfx::Smoke;
                    CHECK(!e.present_new(now,10,2,57,1008,1016));
                    e.consume(prev);
                    CHECK(!e.present_new(now,11,2,57,1008,1016));
                    CHECK(!e.present_new(now,10,1,57,1008,1016));
                    CHECK(!e.present_new(now,10,2,56,1008,1016));
                    CHECK(!e.present_new(now,10,2,60,1008,1016));
                    CHECK(!e.present_new(now,10,2,57,1016,1016));
                    CHECK(!e.present_new(now,10,2,57,1008,1014));
                    now.parts=2;CHECK(!e.present_new(now,10,2,57,1008,1016));now.parts=1;
                    CHECK(e.present_new(now,10,2,57,1008,1016)==1&&e.count==1);
                    CHECK(!e.present_new(now,10,2,57,1008,1016)&&e.count==1);
                    CHECK(e.live[0].source.kind==drfx::Impact);
                    e.consume(now);CHECK(e.count==2&&e.live[1].source.kind==drfx::Smoke);
                    e.advance(10,1,nullptr,1025,1033);CHECK(!e.count);
                }
                {
                    static drfx::Buffer recovery;
                    recovery.reset();
                    drfx::Frame puff{};puff.epoch=5;puff.room=1;puff.parts=2;puff.count=1;
                    puff.seq=65535;puff.tick=30;
                    auto &sprite=puff.sprites[0];
                    sprite.kind=drfx::Smoke;sprite.event=1;sprite.rgba[3]=255;sprite.vx=3;
                    CHECK(recovery.push(puff,100));
                    drfx::Emitters clouds;
                    clouds.consume(*recovery.sample(5,1,100,100));
                    puff.part=1;sprite.event=2;CHECK(recovery.push(puff,117));
                    puff.part=0;puff.parts=1;puff.seq=0;puff.tick=31;sprite.event=3;
                    CHECK(recovery.push(puff,117));
                    auto &selected=*recovery.sample(5,1,117,117);
                    clouds.consume(selected);
                    CHECK(!clouds.recover_motion(recovery,selected,65535,3,117,117));
                    CHECK(!clouds.recover_motion(recovery,selected,65535,1,117,140));
                    CHECK(clouds.recover_motion(recovery,selected,65535,1,117,117)==1);
                    CHECK(!clouds.recover_motion(recovery,selected,65535,1,117,117));
                    CHECK(clouds.count==3&&clouds.live[2].source.event==2&&clouds.live[2].once);
                    clouds.advance(5,1,&selected,118,118);
                    CHECK(clouds.count==2);
                    clouds.reset();clouds.consume(selected);
                    CHECK(clouds.recover_motion(recovery,selected,65534,1,117,117)==2);
                    puff.seq=1;puff.tick=32;puff.count=0;CHECK(recovery.push(puff,118));
                    puff.seq=2;puff.tick=33;puff.count=1;sprite.event=4;CHECK(recovery.push(puff,119));
                    const auto &cleared=*recovery.sample(5,1,119,119);
                    clouds.reset();clouds.consume(cleared);
                    CHECK(!clouds.recover_motion(recovery,cleared,65535,1,119,119));
                    clouds.advance(6,2,nullptr,119,119);
                    CHECK(!clouds.recover_motion(recovery,cleared,65535,1,119,119));
                    // A correction in the newest frame wins over both older
                    // copies. A lost sequence could conceal a clear.
                    for(uint8_t k:{drfx::Smoke,drfx::Trail,drfx::Gib,drfx::Debris}){
                        recovery.reset();
                        puff.seq=10;puff.tick=48;sprite.kind=k;sprite.event=8;sprite.x=10;
                        CHECK(recovery.push(puff,210));
                        puff.seq=11;puff.tick=49;sprite.x=20;CHECK(recovery.push(puff,210));
                        puff.seq=12;puff.tick=50;sprite.event=9;CHECK(recovery.push(puff,210));
                        const auto &last=*recovery.sample(5,1,210,210);
                        clouds.reset();clouds.consume(last);
                        CHECK(clouds.recover_motion(recovery,last,9,1,210,210)==1);
                        CHECK(clouds.live[1].source.x==20&&clouds.live[1].seq==11);
                        clouds.advance(5,1,&last,211,211);
                        CHECK(clouds.count==1&&!clouds.recover_motion(recovery,last,9,1,211,211));
                        puff.seq=14;puff.tick=51;sprite.event=10;CHECK(recovery.push(puff,211));
                        const auto &gap=*recovery.sample(5,1,211,211);
                        clouds.reset();clouds.consume(gap);
                        CHECK(!clouds.recover_motion(recovery,gap,11,1,211,211));
                    }
                    // B2: two complete arrivals straddled a lost update.
                    // One burst allocation was still active in both.
                    recovery.reset();
                    puff.seq=3051;puff.tick=3264;puff.count=2;sprite.kind=drfx::Burst;sprite.event=14;
                    puff.sprites[1].event=15;puff.sprites[1].kind=drfx::Smoke;puff.sprites[1].rgba[3]=230;
                    CHECK(recovery.push(puff,300));
                    puff.seq=3053;puff.tick=3266;puff.count=1;
                    CHECK(recovery.push(puff,301));
                    const auto &joined=*recovery.sample(5,1,301,301);
                    clouds.reset();clouds.consume(joined);
                    CHECK(clouds.recover_motion(recovery,joined,3050,1,301,301)==1);
                    CHECK(clouds.live[1].source.event==15&&clouds.live[1].source.rgba[3]==230);
                    auto &prior=recovery.entries[0];
                    for(int variant=0;variant<4;variant++){
                        clouds.reset();clouds.consume(joined);
                        auto save=prior;
                        if(variant==0)prior.parts=2;
                        if(variant==1)prior.at_ms=295;
                        if(variant==2)prior.part_sprites[0][0].kind=drfx::Impact;
                        if(variant==3)prior.room=2;
                        CHECK(!clouds.recover_motion(recovery,joined,3050,1,301,301));
                        prior=save;
                    }
                    // A terminal puff and its clear arrived before the same
                    // render on a high RTT guest. No previous smoke survives.
                    recovery.reset();
                    puff.seq=51;puff.tick=80;puff.count=1;
                    sprite.kind=drfx::Smoke;sprite.event=20;
                    CHECK(recovery.push(puff,400));
                    puff.seq=52;puff.tick=81;sprite.event=21;
                    CHECK(recovery.push(puff,416));
                    puff.seq=53;puff.tick=82;puff.count=0;
                    CHECK(recovery.push(puff,416));
                    const auto &end=*recovery.sample(5,1,416,416);
                    clouds.reset();clouds.consume(*recovery.sample(5,1,400,400));
                    clouds.advance(5,1,&end,416,416);
                    CHECK(!clouds.count&&!clouds.recover_motion(recovery,end,51,1,420,420));
                    CHECK(!clouds.recover_motion(recovery,end,51,1,416,417));
                    CHECK(clouds.recover_motion(recovery,end,51,1,416,416)==1);
                    CHECK(clouds.count==1&&clouds.live[0].source.event==21&&clouds.live[0].once);
                    clouds.advance(5,1,&end,417,417);
                    CHECK(!clouds.count&&!clouds.recover_motion(recovery,end,53,1,417,417));
                    static drfx::Buffer burst;
                    burst.reset();
                    drfx::Frame a{};
                    a.epoch=10;a.room=1;a.seq=65535;a.tick=10;a.count=3;
                    a.sprites[0].kind=drfx::Burst;a.sprites[0].event=1;
                    a.sprites[1].kind=drfx::Smoke;a.sprites[1].event=2;
                    a.sprites[2].kind=drfx::Impact;a.sprites[2].event=3;
                    CHECK(burst.push(a,1100));
                    a.seq=0;a.tick=12;a.count=1;
                    CHECK(burst.push(a,1116));
                    const auto *f=burst.sample(10,1,1116,1120);
                    CHECK(f&&f->seq==0);
                    const auto *miss=burst.skipped_before(*f,65534,1120);
                    CHECK(miss&&miss->seq==65535);
                    CHECK(!burst.skipped_before(*f,65535,1120));
                    CHECK(!burst.skipped_before(*f,0,1120));
                    CHECK(!burst.skipped_before(*f,65534,1135));
                    drfx::Emitters repair;
                    repair.consume(*f);
                    CHECK(repair.rescue(*miss,1116)==1&&repair.count==2);
                    CHECK(repair.live[1].source.event==3&&!repair.rescue(*miss,1116));
                    repair.advance(10,1,f,1120,1121);
                    CHECK(repair.count==1&&repair.live[0].source.event==1);
                    // The recovered sprite expired. An update carrying that
                    // same identity may never replay it via a second rescue.
                    CHECK(!repair.rescue(*miss,1120));
                    repair.advance(10,1,nullptr,1155,1160);
                    CHECK(repair.count==0&&repair.familiar(miss->part_sprites[0][2]));
                    repair.reset();
                    CHECK(!repair.familiar(miss->part_sprites[0][2]));
                    a.seq=1;a.tick=13;a.count=0;
                    CHECK(burst.push(a,1122));
                    CHECK(!burst.skipped_before(*burst.sample(10,1,1122,1123),65534,1123));
                    a.seq=2;a.tick=14;a.count=1;
                    CHECK(burst.push(a,1125));
                    CHECK(!burst.skipped_before(*burst.sample(10,1,1125,1126),0,1126));
                    a.seq=3;a.tick=15;a.parts=2;
                    CHECK(burst.push(a,1126));
                    const auto *partial=burst.sample(10,1,1126,1127);
                    const auto *intact=burst.skipped_before(*partial,1,1127);
                    CHECK(intact&&intact->seq==2);
                    CHECK(!burst.skipped_pair(*partial,*intact,0,1127));
                    CHECK(!burst.skipped_before(*partial,2,1127));
                    a.seq=4;a.parts=1;a.tick=16;CHECK(burst.push(a,1128));
                    CHECK(!burst.skipped_before(*burst.sample(10,1,1128,1129),1,1129));
                    a.seq=6;a.tick=17;CHECK(burst.push(a,1129));
                    CHECK(!burst.skipped_before(*burst.sample(10,1,1129,1130),2,1130));
                    burst.reset();
                    a.parts=1;a.seq=65535;a.tick=20;a.sprites[0].event=4;
                    CHECK(burst.push(a,1200));
                    a.seq=0;a.tick=21;a.sprites[0].event=5;
                    CHECK(burst.push(a,1201));
                    a.seq=1;a.tick=22;a.sprites[0].event=6;
                    CHECK(burst.push(a,1202));
                    const auto *now=burst.sample(10,1,1202,1203);
                    const auto *middle=burst.skipped_before(*now,65534,1203);
                    CHECK(middle&&middle->seq==0);
                    const auto *first=burst.skipped_pair(*now,*middle,65534,1203);
                    CHECK(first&&first->seq==65535);
                    CHECK(burst.first_burst(*now,1203)==middle);
                    CHECK(burst.first_burst(*now,1203,true)==first);
                    CHECK(!burst.first_burst(*now,1220));
                    CHECK(!burst.first_burst(*now,1201));
                    CHECK(!burst.first_burst(*now,1220,true));
                    CHECK(!burst.skipped_pair(*now,*middle,65535,1203));
                    CHECK(!burst.skipped_pair(*now,*middle,65534,1235));
                    repair.reset();repair.consume(*now);
                    CHECK(repair.rescue(*middle,1202)==1&&repair.rescue(*first,1202)==1&&repair.count==3);
                    CHECK(!repair.rescue(*first,1202));
                    repair.advance(10,1,now,1203,1203);
                    CHECK(repair.count==1&&repair.live[0].source.event==6);
                    auto changed=*now;
                    ++changed.tick;CHECK(!burst.skipped_pair(changed,*middle,65534,1203));
                    changed=*now;++changed.seq;CHECK(!burst.skipped_pair(changed,*middle,65534,1203));
                    a.seq=2;a.tick=23;a.count=0;CHECK(burst.push(a,1203));
                    a.seq=3;a.tick=24;a.count=1;CHECK(burst.push(a,1204));
                    a.seq=4;a.tick=25;CHECK(burst.push(a,1205));
                    now=burst.sample(10,1,1205,1205);
                    middle=burst.skipped_before(*now,1,1205);
                    CHECK(middle&&!burst.skipped_pair(*now,*middle,1,1205));
                    CHECK(!burst.first_burst(*now,1205,true));
                    a.seq=5;a.tick=26;CHECK(burst.push(a,1210));
                    CHECK(!burst.first_burst(*burst.sample(10,1,1210,1210),1210));
                    a.room=2;a.seq=6;a.tick=27;CHECK(burst.push(a,1211));
                    CHECK(!burst.first_burst(*burst.sample(10,2,1211,1211),1211));
                }
                {
                    static drfx::Buffer queue;
                    queue.reset();
                    drfx::Frame q{};
                    q.epoch=2;q.room=1;q.seq=12;q.tick=6;
                    CHECK(queue.push(q,100));
                    drfx::Emitters live;
                    live.advance(2,1,queue.sample(2,1,100,100),100,100);
                    q.count=1;q.sprites[0].event=9;q.sprites[0].kind=drfx::Impact;
                    ++q.seq;++q.tick;CHECK(queue.push(q,116));
                    ++q.seq;++q.tick;q.count=0;CHECK(queue.push(q,116));
                    CHECK(!live.present_pending(queue,2,2,8,108,116));
                    CHECK(!live.present_pending(queue,2,1,6,108,116));
                    CHECK(live.present_pending(queue,2,1,8,108,116)==1);
                    CHECK(live.present_pending(queue,2,1,8,108,116)==0);
                    live.advance(2,1,queue.sample(2,1,116,130),116,130);
                    CHECK(!live.count&&!live.present_pending(queue,2,1,8,116,130));
                }
                // Clear frame stops cleanly on schedule.
                clr.epoch=10;clr.seq=2;clr.room=2;clr.part=0;clr.parts=1;clr.count=0;
                buf.push(clr,1050);
                const auto *vc=buf.sample(10,2,1050,1090);
                CHECK(vc&&vc->count==0);
                // Expiry past MaxPlaybackAgeMs returns nullptr.
                CHECK(buf.sample(10,2,1400,1460)==nullptr);
                // Room change resets buffer immediately.
                drfx::Frame r3=p0;r3.room=3;r3.parts=1;buf.push(r3,1500);
                CHECK(buf.sample(10,2,1500,1500)==nullptr);
                const auto *v3=buf.sample(10,3,1500,1500);
                CHECK(v3&&v3->count==1);
            }
            // Split-room & off-camera host CombatFx routing helpers (no wire change).
            drfx::ViewerBox boxes[2]={{0,100.f,100.f,180.f,120.f},{3,500.f,200.f,240.f,160.f}};
            CHECK(drfx::in_any_view(0,250.f,180.f,true,boxes,2));
            CHECK(!drfx::in_any_view(0,400.f,180.f,true,boxes,2));
            CHECK(drfx::in_any_view(0,400.f,180.f,false,boxes,2));
            CHECK(drfx::in_any_view(3,650.f,250.f,true,boxes,2));
            CHECK(!drfx::in_any_view(3,900.f,250.f,true,boxes,2));
            CHECK(!drfx::in_any_view(5,100.f,100.f,false,boxes,2));
            CHECK(!drfx::in_any_view(0,NAN,100.f,true,boxes,2));
            drfx::RoomTable rt{};
            auto *r0=rt.begin_room(8,0);auto *r3=rt.begin_room(8,3);auto *r7=rt.begin_room(8,7);auto *r9=rt.begin_room(8,9);
            CHECK(r0&&r3&&r7&&r9&&rt.count==drfx::MaxRooms);
            CHECK(!rt.begin_room(8,10)); // capped at 4 distinct rooms
            CHECK(!rt.begin_room(0,1)&&!rt.begin_room(8,200));
            r0->count=2;r3->count=5;
            CHECK(rt.find_room(8,0)==r0&&rt.find_room(8,3)==r3&&rt.find_room(8,3)->count==5);
            CHECK(!rt.find_room(7,3)&&!rt.find_room(8,4));
            CHECK(rt.begin_room(8,3)==r3&&r3->count==0); // reusing room slot clears count
            rt.reset();CHECK(rt.count==0&&!rt.find_room(8,0));
        }
        // The host's road HUD for guests (Protocol 32): round trip, then the rejections.
        {
            drroad::Hud good{};drroad::Hud hud{};hud.seq=7;hud.gas=73;hud.gas_max=100;hud.speed=0x42480000u;hud.supplies_y=866;hud.count=2;
            strcpy(hud.supplies,"\x9c" "8 \x9d" "100 ");
            hud.lines[0].y=255;hud.lines[0].kind=drroad::Reveal;strcpy(hud.lines[0].text,"\x9e Matias's composure revealed");
            hud.lines[1].y=410;hud.lines[1].kind=drroad::Loot;strcpy(hud.lines[1].text,"\x9f GET food +8");
            CHECK(drroad::valid(hud));
            uint8_t nonce[16]={1},wire[MaxPacketBytes];const size_t n=encode(wire,Type::RoadHud,3,nonce,&hud,sizeof(hud));
            Packet p{};CHECK(n&&decode(wire,n,p)&&p.type==Type::RoadHud&&p.size==sizeof(hud));
            drroad::Hud back{};memcpy(&back,p.body,sizeof(back));CHECK(!memcmp(&back,&hud,sizeof(hud))&&drroad::valid(back));
            auto bad=hud;bad.seq=0;CHECK(!drroad::valid(bad));
            bad=hud;bad.count=6;CHECK(!drroad::valid(bad));
            bad=hud;bad.lines[0].kind=4;CHECK(!drroad::valid(bad));
        good=hud;good.lines[0].kind=drroad::Face;good.lines[0].icon=200;good.lines[0].chara=7;good.lines[0].rgb[1]=240;good.colour_phase=359;CHECK(drroad::valid(good));
        {auto walk=good;walk.car=0;walk.on_foot=1;walk.walkers[0]=1;walk.special_id=7;walk.special_look[0]=1;CHECK(drroad::valid(walk));
         walk.gauges=4;CHECK(!drroad::valid(walk));walk.gauges=0;
         walk.car=1;CHECK(!drroad::valid(walk));walk.car=0;walk.special_id=0;CHECK(!drroad::valid(walk));}
        good.car=30;good.car_variant=3;good.tint[0]=1500;good.tint[8]=4000;CHECK(drroad::valid(good));
        bad=good;bad.car=31;CHECK(!drroad::valid(bad));bad=good;bad.car_variant=4;CHECK(!drroad::valid(bad));bad=good;bad.tint[4]=4001;CHECK(!drroad::valid(bad));
        good.backdrop=1;CHECK(drroad::valid(good));bad=good;bad.backdrop=2;CHECK(!drroad::valid(bad));
        good.theme=15;CHECK(drroad::valid(good));bad=good;bad.theme=16;CHECK(!drroad::valid(bad));
        good.weather=-10000;CHECK(drroad::valid(good));good.weather=10000;CHECK(drroad::valid(good));bad=good;bad.weather=10001;CHECK(!drroad::valid(bad));bad.weather=-10001;CHECK(!drroad::valid(bad));
        good.away=1;CHECK(drroad::valid(good));bad=good;bad.colour_phase=360;CHECK(!drroad::valid(bad));bad=good;bad.away=2;CHECK(!drroad::valid(bad));
        bad=good;bad.lines[0].picture_x=2001;CHECK(!drroad::valid(bad));bad=good;bad.colour_phase=360;CHECK(!drroad::valid(bad));
            bad=hud;bad.lines[1].text[2]='\x07';CHECK(!drroad::valid(bad));
            bad=hud;memset(bad.lines[0].text,'a',sizeof(bad.lines[0].text));CHECK(!drroad::valid(bad)); // unterminated
            bad=hud;bad.lines[3].y=5;CHECK(!drroad::valid(bad)); // an unused line must be empty
            bad=hud;bad.supplies_y=1001;CHECK(!drroad::valid(bad));
            good=hud;good.lines[0].x=-300;good.morale[2]=-5;good.morale_known[2]=1;CHECK(drroad::valid(good));
            bad=hud;bad.lines[1].x=2001;CHECK(!drroad::valid(bad));
            bad=hud;bad.morale_known[0]=2;CHECK(!drroad::valid(bad));
        }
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
        {
            auto staged=cache;
            auto &a=staged.rooms[1],&b=staged.rooms[2];
            a.complete=b.complete=true;
            b.index.resize(80*48);b.dict.resize(1);b.dict[0].sprite[1]=13;
            static DoorWindows windows{};
            Frame view{};view.epoch=12;view.room=1;view.door_count=1;
            view.doors[0]={3,4,1,DoorEnterable};view.links_digest=table.digest;
            windows.warm(staged,view);
            auto w=windows.find(staged,2,0,0);
            CHECK(w&&w->tiles[0].sprite[0][1]==13);
            CHECK(!windows.find(staged,2,1,0));
            windows.invalidate(2);CHECK(!windows.find(staged,2,0,0));
            view.links_digest^=1;windows.warm(staged,view);CHECK(!windows.find(staged,2,0,0));
        }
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
        for(unsigned incompatible:{27u,48u,72u,73u,74u,75u,76u,77u,78u,79u,80u,81u,82u,83u,84u,85u,unsigned(Version)+1u}){
            bytes[4]=uint8_t(incompatible);
            CHECK(!decode(bytes,size,packet));
        }
        bytes[4]=Version;
        CHECK(decode(bytes,size,packet));
        bytes[5]=0;CHECK(!decode(bytes,size,packet));
    }
    {
        using namespace drmission;
        Frame f{};f.epoch=4;f.number=90;f.room=1;f.seat=1;f.links_digest=123;
        f.door_count=1;f.doors[0]={10,12,1,DoorEnterable};
        const DoorIntent door{7,9,10,12,1};
        {
            OwnMotion host{};host.x=173.5f;host.y=197.f;
            const DoorIntent north{7,9,10,11,1};
            CHECK(!door_preview_aligned(north,0,171.f,202.f,0,-127,host,453));
            CHECK(door_preview_aligned(north,0,171.f,202.f,0,-127,host,100));
            CHECK(door_preview_aligned(north,0,171.f,202.f,-64,-127,host,453));
            host.x=176.6f;
            CHECK(!door_preview_aligned(north,0,168.f,198.f,0,-127,host,453));
            host.x=168;CHECK(door_preview_aligned(north,0,168.f,198.f,0,-127,host,453));
            CHECK(!door_preview_aligned(door,1,153.f,197.f,127,0,host,450));
            host.y=200;CHECK(door_preview_aligned(door,1,153.f,200.f,127,0,host,450));
            // C3. An early turn to a second door and a crowd-blocked return.
            DoorIntent west{7,9,0,2,1},south{7,9,2,7,3};
            host.x=35;host.y=45;
            CHECK(!door_preview_aligned(west,3,29.f,44.f,-115,-53,host,515));
            CHECK(door_preview_aligned(west,3,26.f,44.f,-115,-53,host,515));
            CHECK(door_preview_aligned(west,3,29.f,44.f,-115,-53,host,250));
            host.x=47;host.y=105;
            CHECK(!door_preview_aligned(south,2,47.6f,101.2f,-40,120,host,500));
            CHECK(door_preview_aligned(south,2,46.f,103.f,-40,120,host,500));
            host.x=49;CHECK(door_preview_aligned(south,2,46.f,103.f,-40,120,host,500));
            CHECK(!door_preview_aligned(south,2,46.f,103.f,40,120,host,500));
            CHECK(!door_preview_aligned(south,2,39.f,103.f,-40,120,host,500));
            // P2 was already within the tile laterally. The delayed sample
            // was still approaching from the same side.
            const DoorIntent east{7,9,16,8,1};
            host.x=245.63f;host.y=155.87f;
            CHECK(door_preview_aligned(east,1,255.84f,139.73f,95,-83,host,500));
            CHECK(!door_preview_aligned(east,1,245.f,139.73f,95,-83,host,500));
            host.y=168.f;
            CHECK(!door_preview_aligned(east,1,255.84f,139.73f,95,-83,host,500));
            host.x=168;host.y=201;
            CHECK(!door_preview_aligned(door,1,149.f,201.f,115,-53,host,480));
            CHECK(door_preview_aligned(door,1,149.f,201.f,127,0,host,480));
            host.x=173;CHECK(!door_preview_aligned(north,0,171.f,203.f,-64,-127,host,480));
        }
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
        // At the door, but neither the input the host applies nor a newer one points into it: the host cannot cross.
        CHECK(lease.facing==1 && lease.observe(m,1,70000,false)==DoorDecision::Refused);
        m.input_ack=82;CHECK(lease.observe(m,1,70000,false)==DoorDecision::Wait);m.input_ack=83; // within the grace
        CHECK(lease.toward(127,0) && !lease.toward(-127,0) && !lease.toward(0,127) && lease.toward(127,127));
        CHECK(lease.toward(90,-127) && !lease.toward(60,127) && !lease.toward(0,0) && !lease.toward(70,-127)); // clamped
        // A double door: beside the predicted tile, across the doorway, the host may still cross (its own
        // crossing then decides). Two tiles away is off the door.
        m.own.x=150;m.own.y=11*16+8;CHECK(lease.observe(m,1,70000)==DoorDecision::Wait);
        m.own.y=13*16+8;CHECK(lease.observe(m,1,70000)==DoorDecision::Wait);
        m.own.y=14*16+8;CHECK(lease.observe(m,1,70000)==DoorDecision::Refused);
        m.own.x=145;m.own.y=198;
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

        // At 150 ms each way the host can confirm only after the old 300 ms lease would expire.
        // Replay two delayed crossings that expired just before the actual scene.
        DoorTiming timing{};
        CHECK(timing.estimate(f.epoch,1000000,406)==406);
        CHECK(timing.estimate(f.epoch,2000000,468)==518);
        CHECK(timing.estimate(f.epoch,3000000,406)==518);
        SpeculativeRoom crowded{};
        CHECK(crowded.start(f,door,links.entries[0],1346,4000000,127,0,
                            timing.estimate(f.epoch,4000000,360)));
        CHECK(!crowded.expired(4728000)&&crowded.expired(4768000));
        CHECK(crowded.observe(m,1,4728000)==DoorDecision::Confirm);
        CHECK(timing.estimate(f.epoch,5000000,421)+250>703);
        CHECK(timing.estimate(f.epoch,6000000,150)==150);
        CHECK(timing.estimate(f.epoch,11000000,360)==360);
        CHECK(timing.estimate(f.epoch,12000000,999)==1049);
        CHECK(timing.estimate(f.epoch,13000000,360)==510);
        CHECK(timing.estimate(f.epoch+1,14000000,360)==360);
        SpeculativeRoom delayed{};
        CHECK(delayed.start(f,door,links.entries[0],83,10000,127,0,300));
        CHECK(!delayed.expired(559999)&&delayed.expired(560000));
        CHECK(delayed.observe(m,1,520000)==DoorDecision::Confirm);
        CHECK(!delayed.expired(900000));
        // A roster death preceded its spectator scene by 32 ms. Only
        // preserve the last camera for this gap, capped by the old lease.
        SpeculativeRoom retire{};
        CHECK(retire.start(f,door,links.entries[0],2344,10000,127,0,438));
        CHECK(!retire.final_retirement(f.epoch,-1)); // initial mask is unknown
        CHECK(!retire.final_retirement(f.epoch,1));  // teammate still alive
        CHECK(!retire.final_retirement(f.epoch+1,0));
        CHECK(retire.final_retirement(f.epoch,0));
        auto after_death=retire;
        after_death={};
        CHECK(!after_death.final_retirement(f.epoch,0));
        CHECK(!after_death.spectator_gap(f.epoch,true,true,290000));
        CHECK(!retire.spectator_gap(f.epoch,true,false,290000));
        CHECK(!retire.spectator_gap(f.epoch,false,true,290000));
        CHECK(!retire.spectator_gap(f.epoch+1,true,true,290000));
        CHECK(retire.spectator_gap(f.epoch,true,true,291000));
        CHECK(retire.spectator_gap(f.epoch,true,true,323000));
        CHECK(!retire.spectator_gap(f.epoch,true,true,341000));
        CHECK(retire.limit_us==688000&&retire.expired(698000));
        retire={};
        CHECK(!retire.spectator_gap(f.epoch,true,true,323000));
        SpeculativeRoom no_reply{};
        CHECK(no_reply.start(f,door,links.entries[0],84,10000,127,0,9000));
        CHECK(!no_reply.expired(1009999)&&no_reply.expired(1010000));
        m.room=1;m.input_ack=87;
        CHECK(no_reply.observe(m,1,400000,false)==DoorDecision::Refused);

        {
            SpeculativeRoom pending{};
            CHECK(pending.start(f,door,links.entries[0],1518,10000,127,0,63));
            auto reply=m;reply.room=1;reply.frame=91;reply.input_ack=1516;
            reply.own.x=145;reply.own.y=198;
            auto off=pending;
            CHECK(off.observe(reply,1,280000,false)==DoorDecision::Wait&&off.expired(323000));
            reply.input_ack=1500;
            CHECK(off.observe(reply,1,290000)==DoorDecision::Wait&&off.expired(323000));
            reply.input_ack=1516;reply.frame=90;
            CHECK(off.observe(reply,1,290000)==DoorDecision::Wait&&off.expired(323000));
            reply.frame=91;reply.own.x=60;
            CHECK(off.observe(reply,1,290000)==DoorDecision::Wait&&off.expired(323000));
            reply.own.x=145;
            CHECK(off.observe(reply,1,344000)==DoorDecision::Timeout);
            CHECK(pending.observe(reply,1,275000)==DoorDecision::Wait&&pending.limit_us==438000);
            CHECK(pending.observe(reply,1,344000)==DoorDecision::Wait&&pending.expired(448000));
            reply.frame=92;reply.room=2;
            CHECK(pending.observe(reply,1,378000)==DoorDecision::Confirm);
        }
        SpeculativeRoom late{};
        CHECK(late.start(f,door,links.entries[0],84,10000,127,0,203));
        auto silent=late;
        m.own.x=145;m.own.y=198;
        CHECK(late.observe(m,1,380000)==DoorDecision::Wait);
        CHECK(late.limit_us==653000&&silent.expired(463000));
        CHECK(late.observe(m,1,590000)==DoorDecision::Wait&&late.limit_us==653000);
        // Two live high-loss reversals reached the right room at 1187 and
        // 1203 ms. Require new proof, preserve turn-away and bound silence.
        SpeculativeRoom slow{};
        CHECK(slow.start(f,door,links.entries[0],84,10000,127,0,550));
        CHECK(slow.observe(m,1,750000)==DoorDecision::Wait&&slow.limit_us==1000000);
        CHECK(slow.observe(m,1,960000)==DoorDecision::Wait&&slow.limit_us==1000000);
        auto proof=m;proof.input_ack++;
        auto reverse=slow;
        CHECK(reverse.observe(proof,1,970000,false)==DoorDecision::Refused);
        CHECK(slow.observe(proof,1,970000)==DoorDecision::Wait&&slow.limit_us==1300000);
        proof.input_ack++;
        CHECK(slow.observe(proof,1,1190000)==DoorDecision::Wait&&slow.expired(1310000));
        proof.room=2;
        CHECK(slow.observe(proof,1,1213000)==DoorDecision::Confirm);
        SpeculativeRoom seam{};
        CHECK(seam.start(f,door,links.entries[0],84,10000,127,0,613));
        auto near_tile=m;near_tile.own.x=138;
        CHECK(!seam.at_door(near_tile)&&seam.observe(near_tile,1,650000)==DoorDecision::Wait);
        auto stuck=seam;
        CHECK(stuck.observe(near_tile,1,800000)==DoorDecision::Wait&&stuck.expired(873000));
        ++near_tile.input_ack;
        CHECK(seam.observe(near_tile,1,800000)==DoorDecision::Wait&&seam.limit_us==1300000);
        auto away=near_tile;away.own.x=100;
        CHECK(seam.observe(away,1,900000)==DoorDecision::Refused);
        CHECK(seam.observe(near_tile,1,900000,false)==DoorDecision::Refused);
        near_tile.room=2;
        CHECK(seam.observe(near_tile,1,1260000)==DoorDecision::Confirm);
        auto turn=late;
        CHECK(turn.observe(m,1,595000,false)==DoorDecision::Refused);
        m.room=2;
        CHECK(late.observe(m,1,600000)==DoorDecision::Confirm);
        m.room=1;
        SpeculativeRoom approaching{};
        CHECK(approaching.start(f,door,links.entries[0],84,10000,127,0,422));
        m.own.x=100;
        CHECK(approaching.observe(m,1,492000)==DoorDecision::Wait); // approaching the entrance, not there yet
        auto stalled=approaching;
        CHECK(stalled.observe(m,1,582000)==DoorDecision::Wait);
        CHECK(stalled.observe(m,1,682000)==DoorDecision::Timeout); // never extend an off-door source
        // Captured delayed crossing. An ack in the final 100 ms preceded
        // destination motion by 63 ms. No lease extension was needed.
        SpeculativeRoom lagged{};
        CHECK(lagged.start(f,door,links.entries[0],2022,10000,127,0,437));
        auto old=m;old.input_ack=2029;old.frame=734;
        CHECK(lagged.observe(old,1,597000)==DoorDecision::Wait);
        CHECK(lagged.limit_us==687000&&!lagged.extended);
        auto reversal=lagged;
        CHECK(reversal.observe(old,1,598000,false)==DoorDecision::Refused);
        old.room=2;old.input_ack=2034;old.frame=736;
        CHECK(lagged.observe(old,1,661000)==DoorDecision::Confirm);
        CHECK(lagged.confirmed_frame==736&&!lagged.expired(800000));
        m.room=2;
        CHECK(approaching.observe(m,1,570000)==DoorDecision::Confirm);
    }
    {
        // Rapid return (A -> B -> A -> B) while the destination scene is late: the guest takes back the door it
        // just crossed on exactly the tile the host's door test picks, and only once the visit is confirmed.
        using namespace drmission;
        TerrainCache cache;cache.epoch=4;cache.rooms[1].complete=cache.rooms[2].complete=cache.rooms[3].complete=true;
        auto &a_links=cache.rooms[1].links;a_links.epoch=4;a_links.room=1;a_links.digest=123;a_links.count=1;
        a_links.entries[0]={10,12,2,3,2,1,1};             // room 1 east door (10,12) -> room 2 arrival (2,3)
        auto &b_links=cache.rooms[2].links;b_links.epoch=4;b_links.room=2;b_links.digest=456;b_links.count=1;
        b_links.entries[0]={1,3,9,12,1,3,1};              // room 2 west door (1,3) -> room 1 arrival (9,12)
        Frame f{};f.epoch=4;f.number=90;f.room=1;f.seat=1;f.links_digest=123;
        const DoorIntent forward{7,9,10,12,1};
        SpeculativeRoom go{};DoorIntent back{};
        CHECK(go.start(f,forward,a_links.entries[0],80,10000,127,0));
        const float ax=2*16+8,ay=3*16+8;                  // arrival tile centre in room 2
        CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,4,back)); // in flight, within the native lockout
        CHECK(return_link(cache,go,2,3,ax,ay,-127,0,5,back)==b_links.entries); // in flight, lockout passed
        CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,0,back));
        PlayerMotion m{};m.epoch=4;m.frame=91;m.room=2;m.mask=2;m.own.flags=OwnPresent;
        CHECK(go.observe(m,1,60000)==DoorDecision::Confirm);
        CHECK(return_link(cache,go,2,3,ax,ay,-127,0,5,back)==b_links.entries);
        CHECK(back.id==7&&back.generation==9&&back.x==1&&back.y==3&&back.room==2);
        CHECK(!return_link(cache,go,2,3,ax+3,ay,-127,0,5,back)); // 10 px ahead is still tile 2: the host waits too
        CHECK(!return_link(cache,go,2,3,ax,ay,127,0,5,back));    // away from the door
        CHECK(!return_link(cache,go,2,3,ax,ay,0,-127,5,back));   // perpendicular
        CHECK(!return_link(cache,go,2,3,ax,ay,0,0,5,back));      // no input
        CHECK(!return_link(cache,go,2,3,ax,ay,-127,-127,5,back));          // clamped diagonal: 7.07 px ahead
        CHECK(return_link(cache,go,2,3,ax-4,ay,-127,-127,5,back)==b_links.entries);
        CHECK(!return_link(cache,go,2,3,20,60,-40,-127,5,back));  // door tile ahead, but mostly north: not toward it
        CHECK(!return_link(cache,go,6,3,ax,ay,-127,0,5,back));   // arrival tile far from the return door
        CHECK(!return_link(cache,go,2,3,-1,ay,-127,0,5,back));   // off the map
        b_links.entries[0].entry_column=14;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.entries[0].entry_column=9;
        b_links.entries[0].destination=3;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.entries[0].destination=1;
        b_links.entries[0].resolved=0;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.entries[0].resolved=1;
        b_links.entries[0].facing=1;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.entries[0].facing=3;
        b_links.epoch=5;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.epoch=4;
        b_links.digest=0;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));b_links.digest=456;
        cache.rooms[1].complete=false;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));cache.rooms[1].complete=true;
        cache.epoch=5;CHECK(!return_link(cache,go,2,3,ax,ay,-127,0,5,back));cache.epoch=4;
        // Late reliable scenes from before the crossing decide nothing; newer ones do.
        Frame late=f;late.number=90;late.room=2;CHECK(go.predates(late));
        late.number=91;CHECK(!go.predates(late));late.number=89;late.epoch=5;CHECK(!go.predates(late));
        // Chain: the confirmed visit is the source of the return, and the return of that return.
        Frame bsrc{};bsrc.epoch=4;bsrc.number=95;bsrc.room=2;bsrc.seat=1;bsrc.links_digest=456;
        SpeculativeRoom ret{};
        CHECK(return_link(cache,go,2,3,ax,ay,-127,0,5,back) && ret.start(bsrc,back,b_links.entries[0],84,70000,-127,0));
        CHECK(ret.destination==1 && ret.intent.room==2 && ret.source_frame==95);
        late=bsrc;late.number=93;late.room=1;CHECK(ret.predates(late)); // the room 1 scene sent before leaving it
        const float rx=9*16+8,ry=12*16+8;
        CHECK(!return_link(cache,ret,9,12,rx,ry,127,0,4,back));     // within the lockout of the return
        m.frame=95;m.room=1;CHECK(ret.observe(m,1,80000)==DoorDecision::Wait); // same frame as the source
        m.frame=96;CHECK(ret.observe(m,1,80000)==DoorDecision::Confirm);
        CHECK(return_link(cache,ret,9,12,rx,ry,127,0,5,back)==a_links.entries && back.x==10 && back.y==12 && back.room==1);
    }
    {
        // Chained rapid return (A -> B -> A while the A -> B crossing is still in flight). Native rule: the host
        // crosses forward on the tick that applies the crossing input and skips door checks for the next 4 ticks
        // (byte +0x64 = 5), so its first possible return is on step 5. The guest predicts exactly that step for
        // each reversal spacing.
        using namespace drmission;
        TerrainCache cache;cache.epoch=4;cache.rooms[1].complete=cache.rooms[2].complete=true;
        auto &a_links=cache.rooms[1].links;a_links.epoch=4;a_links.room=1;a_links.digest=123;a_links.count=1;
        a_links.entries[0]={10,12,2,3,2,1,1};
        auto &b_links=cache.rooms[2].links;b_links.epoch=4;b_links.room=2;b_links.digest=456;b_links.count=1;
        b_links.entries[0]={1,3,9,12,1,3,1};
        Frame f{};f.epoch=4;f.number=90;f.room=1;f.seat=1;f.links_digest=123;
        const DoorIntent forward{7,9,10,12,1};
        const float ax=2*16+8,ay=3*16+8;
        for(unsigned spacing_ms:{0u,50u,100u,150u,200u,300u}){
            SpeculativeRoom go{};DoorIntent back{};
            CHECK(go.start(f,forward,a_links.entries[0],80,10000,127,0));
            const unsigned reverse=std::max(1u,(spacing_ms*60+999)/1000); // the step the player turns back on
            unsigned guest=0,host=0;
            for(unsigned step=0;step<40 && (!guest||!host);++step){
                const int8_t vx=step<reverse?127:-127;
                if(!host && step>=5 && vx<0)host=step;
                if(!guest && return_link(cache,go,2,3,ax,ay,vx,0,step,back))guest=step;
            }
            CHECK(guest && guest==host && guest==std::max(reverse,ReturnLockoutSteps));
        }
        PlayerMotion m{};m.epoch=4;m.mask=2;m.own.flags=OwnPresent;
        Frame bsrc=f;bsrc.room=2;bsrc.links_digest=456; // the in-flight visit keeps the source frame number
        DoorIntent back{};
        auto chained=[&](SpeculativeRoom &ret){
            SpeculativeRoom go{};ret={};
            return go.start(f,forward,a_links.entries[0],80,10000,127,0) &&
                   return_link(cache,go,2,3,ax,ay,-127,0,5,back) && ret.start(bsrc,back,b_links.entries[0],85,20000,-127,0) &&
                   ret.destination==1 && ret.intent.room==2 && ret.waiting();
        };
        // Room 1 motion from before the host crossed forward is not the return.
        SpeculativeRoom ret{};CHECK(chained(ret));
        m.room=1;m.frame=91;m.input_ack=81;CHECK(ret.observe_chained(m,1,30000,false,0)==DoorDecision::Wait);
        m.input_ack=84;CHECK(ret.observe_chained(m,1,30000,false,0)==DoorDecision::Wait && ret.waiting());
        // The host applied the return's own input and reports room 1: the survivor is back.
        m.input_ack=85;CHECK(ret.observe_chained(m,1,30000,false,0)==DoorDecision::Confirm && ret.confirmed_frame==91);
        // After the forward confirmation (frame 92), newer room 1 motion proves the return without that ack.
        CHECK(chained(ret));m.input_ack=83;m.frame=92;
        CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait);
        m.frame=93;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Confirm);
        m.mask=1;CHECK(chained(ret));CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait);m.mask=2;
        m.own.flags=0;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait);m.own.flags=OwnPresent;
        m.epoch=5;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait);m.epoch=4;
        // Room 2 (the room crossed into): refused only once the host applied the return's input and the survivor
        // is off the return door.
        m.room=2;m.frame=94;m.own.x=ax+40;m.own.y=ay;
        m.input_ack=87;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait);
        m.input_ack=88;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Refused);
        m.own.x=ax;CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::Wait); // still at the door
        CHECK(ret.observe_chained(m,1,30000,true,92,false)==DoorDecision::Refused);   // ... but turned away
        m.input_ack=87;CHECK(ret.observe_chained(m,1,30000,true,92,false)==DoorDecision::Wait);m.input_ack=88;
        CHECK(ret.facing==b_links.entries[0].facing && ret.toward(-127,0) && !ret.toward(127,0));
        // Another room ends the chain once the forward crossing is known; before that the forward lease decides.
        m.room=3;CHECK(ret.observe_chained(m,1,30000,false,0)==DoorDecision::Wait);
        CHECK(ret.observe_chained(m,1,30000,true,92)==DoorDecision::OtherRoom);
        CHECK(!ret.expired(319999) && ret.observe_chained(m,1,320000,true,92)==DoorDecision::Timeout);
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
    unsigned p29_hostile=0;
    {
        // Protocol 29 structured hostile payloads: valid BloodEvents, RoomTint, LiveEmitters, LiveLight and RoomSigns
        // records with 1 to 4 random bytes changed. Whatever a validator accepts keeps its documented ranges, and the
        // guest code that consumes it stays bounded and finite.
        uint32_t hr=0x2545f491u;
        auto next=[&]{hr=hr*1664525u+1013904223u;return hr>>8;};
        auto mutate=[&](void* p,size_t n){auto* b=(uint8_t*)p;const unsigned k=1+next()%4;for(unsigned i=0;i<k;i++)b[next()%n]=uint8_t(next());};
        unsigned accepted[5]{};bool ok[5]={true,true,true,true,true};
        drblood::Events eb{};eb.epoch=5;eb.room=2;eb.count=3;
        for(unsigned i=0;i<3;i++){
            auto& v=eb.events[i];v.seq=10+i;v.rng=77+i;v.x=40;v.y=60;v.z=-4;v.vx=1;v.vy=-1;
            v.kind=i==1?drblood::Drop:drblood::Spray;v.count=i==1?1:12;
        }
        const size_t eb_bytes=drblood::EventsHeader+3*sizeof(drblood::Event);
        CHECK(drblood::valid(eb,eb_bytes));
        static drblood::Sim hsim;
        for(int t=0;t<2000;t++,++p29_hostile){
            auto b=eb;mutate(&b,eb_bytes);
            if(!drblood::valid(b,eb_bytes))continue;
            ++accepted[0];ok[0]=ok[0]&&b.count<=drblood::EventCap&&b.room<200;
            hsim.reset();
            for(unsigned i=0;i<b.count;i++){
                const auto& v=b.events[i];
                ok[0]=ok[0]&&std::isfinite(v.x)&&std::isfinite(v.vy)&&(v.kind==drblood::Spray?v.count<=drblood::SprayMax:v.count==1);
                drblood::Mrand r{v.rng};
                hsim.spawn(v,[&](float lo,float hi){return r.frnd(lo,hi);},
                    [](float a,float s,float* x,float* y){*x=s*std::cos(a);*y=s*std::sin(a);});
            }
            ok[0]=ok[0]&&hsim.count<=drblood::BitCap;
            drblood::Mrand land{3};
            for(int s=0;s<400&&hsim.count;s++)hsim.step([](float,float){return drblood::Surface{true,false,false};},
                [&]{return land.coin();},[&](int lo,int hi){return land.rnd(lo,hi);});
            for(unsigned i=0;i<hsim.count;i++)ok[0]=ok[0]&&std::isfinite(hsim.bits[i].x)&&std::isfinite(hsim.bits[i].z)&&(hsim.bits[i].casing?(hsim.bits[i].variant>=drblood::CasingBase&&hsim.bits[i].variant<drblood::CasingBase+drblood::CasingVariants):hsim.bits[i].variant<0x20);
        }
        drlight::RoomTint tb{};tb.epoch=3;tb.room=1;tb.second=43200;tb.size=4000;tb.gloom=1;
        for(float* c:{tb.tile_near,tb.tile_far,tb.actor_near,tb.actor_far,tb.water})for(int i=0;i<3;i++)c[i]=.5f;
        CHECK(drlight::valid(tb));
        for(int t=0;t<2000;t++,++p29_hostile){
            auto b=tb;mutate(&b,sizeof(b));
            if(!drlight::valid(b))continue;
            ++accepted[1];
            for(float d:{0.f,16.f,900.f,1e6f}){
                float rgb[3];drlight::ambient_rgb(b,d,-d,t&1,rgb);
                for(float c:rgb)ok[1]=ok[1]&&c>=0.f&&c<=1.f;
            }
            ok[1]=ok[1]&&b.room<200&&b.second<86400&&drlight::light_size(b.room!=0,.5f)>0;
        }
        drlight::Emitters lb{};lb.epoch=2;lb.seq=4;lb.room=1;lb.count=2;
        for(unsigned i=0;i<2;i++){auto& v=lb.lights[i];v.id=uint16_t(i+1);v.slot=uint8_t(i);v.x=100;v.y=120;v.radius=40;v.rgb[0]=v.rgb[1]=v.rgb[2]=.5f;}
        CHECK(drlight::valid(lb));
        for(int t=0;t<2000;t++,++p29_hostile){
            auto b=lb;mutate(&b,sizeof(b));
            if(!drlight::valid(b))continue;
            ++accepted[2];unsigned slots=0;
            ok[2]=ok[2]&&b.count<=16;
            for(unsigned i=0;i<b.count&&i<16;i++){
                ok[2]=ok[2]&&b.lights[i].slot<16&&!(slots&(1u<<b.lights[i].slot))&&b.lights[i].radius>0&&b.lights[i].radius<=1024;
                slots|=1u<<(b.lights[i].slot&15);
            }
        }
        drlight::Fragment fb{};fb.epoch=1;fb.seq=2;fb.width=4;fb.height=4;fb.room=1;fb.total=2;fb.sources=1;
        fb.count=uint8_t(drlight::fragment_count(0,2));fb.cells[0].index=1;fb.cells[1].index=5;
        for(auto& cell:fb.cells)for(auto& corner:cell.value.rgb)for(float& v:corner)v=.5f;
        CHECK(drlight::valid_fragment(fb));
        for(int t=0;t<2000;t++,++p29_hostile){
            auto b=fb;mutate(&b,sizeof(b));
            if(!drlight::valid_fragment(b))continue;
            ++accepted[3];
            const unsigned step=1+b.merged,area=((b.width+step-1)/step)*((b.height+step-1)/step);
            ok[3]=ok[3]&&b.count<=drlight::FragmentCells&&b.total<=area&&unsigned(b.left)+b.width<=512&&unsigned(b.top)+b.height<=512;
            for(unsigned i=0;i<b.count&&i<drlight::FragmentCells;i++)ok[3]=ok[3]&&b.cells[i].index<area;
        }
        drtile::Sign sb{};sb.epoch=9;sb.room=2;sb.count=2;sb.x=1;sb.y=1;sb.width=40;memcpy(sb.look.text,"\xf1" "SHOP",5);
        for(float* c:{sb.look.border,sb.look.back,sb.look.text_rgb})for(int i=0;i<3;i++)c[i]=.5f;
        CHECK(drtile::valid(sb));
        static drmission::TerrainCache hcache;hcache.reset(9);
        for(auto& room:hcache.rooms){room.width=6;room.height=5;room.complete=true;}
        for(int t=0;t<2000;t++,++p29_hostile){
            auto b=sb;mutate(&b,sizeof(b));
            if(!drtile::valid(b))continue;
            ++accepted[4];
            ok[4]=ok[4]&&b.x<512&&b.y<512&&b.count<=drtile::SignCap&&b.index<b.count&&drtile::sign_text_ok(b.look.text);
            ok[4]=ok[4]&&hcache.set_sign(b);
            if(b.room<drmission::TerrainRooms){
                const auto& room=hcache.rooms[b.room];
                ok[4]=ok[4]&&room.signs.size()<=drtile::SignCap&&room.sign_pending.size()<=drtile::SignCap;
                for(const auto& s:room.signs)ok[4]=ok[4]&&s.x<room.width&&s.y<room.height;
            }
        }
        for(int i=0;i<5;i++)CHECK(ok[i]);
        CHECK(accepted[0]&&accepted[1]&&accepted[2]&&accepted[3]&&accepted[4]); // the mutations reach the consumers
    }
    {
        drinvite::ProofBudget b;
        CHECK(!b.allowed(0,1));
        for(int j=0;j<3;j++){CHECK(b.allowed(1,100));b.failed(1,100);}
        CHECK(!b.allowed(1,60099)&&b.allowed(2,101));
        for(int j=2;j<=10;j++)b.failed(j,101);
        CHECK(!b.allowed(11,102));
        CHECK(b.allowed(1,60100)&&b.allowed(11,60100));
        CHECK(drinvite::LobbyCapacity>4);
    }
    { // Friend codes (invite_code_format.h): strict bounded formatting, parsing, overflow guards, secret comparison.
        char code[48]{};
        const uint64_t sample_lobby=109775241000000001ULL;
        CHECK(drinvite::format_code(sample_lobby,"ABCDEF",code,sizeof(code)));
        CHECK(private_status(code)&&private_status("test DrT-")&&private_status("path X:/temp"));
        CHECK(private_status("local\\dir")&&!private_status("D")&&!private_status("connected"));
        uint64_t parsed_lobby=0;char parsed_secret[drinvite::MaxSecretLen+1]{};
        CHECK(drinvite::parse_code(code,parsed_lobby,parsed_secret));
        CHECK(parsed_lobby==sample_lobby&&!strcmp(parsed_secret,"ABCDEF"));
        // Lowercase and surrounding whitespace are accepted and normalized to uppercase.
        char padded[64]{};snprintf(padded,sizeof(padded),"  \t%s\r\n ",code);
        for(char *c=padded;*c;++c)if(*c>='A'&&*c<='Z')*c=char(*c-'A'+'a');
        CHECK(drinvite::parse_code(padded,parsed_lobby,parsed_secret));
        CHECK(parsed_lobby==sample_lobby&&!strcmp(parsed_secret,"ABCDEF"));
        // Max uint64_t round-trip.
        CHECK(drinvite::format_code(UINT64_MAX,"23456789",code,sizeof(code)));
        CHECK(drinvite::parse_code(code,parsed_lobby,parsed_secret));
        CHECK(parsed_lobby==UINT64_MAX&&!strcmp(parsed_secret,"23456789"));
        // Reject malformed, empty, overflow, extra dashes, bad lengths, punctuation, oversized strings.
        CHECK(!drinvite::parse_code(nullptr,parsed_lobby,parsed_secret));
        CHECK(!drinvite::parse_code("",parsed_lobby,parsed_secret));
        CHECK(!drinvite::parse_code("DRT-0-ABCDEF",parsed_lobby,parsed_secret));       // zero lobby ID
        CHECK(!drinvite::parse_code("XYZ-1234-ABCDEF",parsed_lobby,parsed_secret));    // wrong prefix
        CHECK(!drinvite::parse_code("DRT-1234-ABC",parsed_lobby,parsed_secret));       // secret too short (<4)
        CHECK(!drinvite::parse_code("DRT-1234-ABCDEFGHIJKLMNOPQRSTUVWXYZ9",parsed_lobby,parsed_secret)); // too long
        CHECK(!drinvite::parse_code("DRT--ABCDEF",parsed_lobby,parsed_secret));        // empty lobby
        CHECK(!drinvite::parse_code("DRT-1234-AB-CDEF",parsed_lobby,parsed_secret));   // extra dash
        CHECK(!drinvite::parse_code("DRT-1234-ABC!EF",parsed_lobby,parsed_secret));    // punctuation
        CHECK(!drinvite::parse_code("DRT-ZZZZZZZZZZZZZZ-ABCDEF",parsed_lobby,parsed_secret)); // uint64 overflow
        std::string huge(300,'A');
        CHECK(!drinvite::parse_code(huge.c_str(),parsed_lobby,parsed_secret));
        CHECK(!drinvite::format_code(0,"ABCDEF",code,sizeof(code)));
        CHECK(!drinvite::format_code(sample_lobby,"ABC",code,sizeof(code)));
        CHECK(!drinvite::format_code(sample_lobby,"abcdef",code,sizeof(code)));
        CHECK(drinvite::format_code(UINT64_MAX,"ABCDEFGHIJKLMNOPQRSTUVWXYZ",code,sizeof(code)));
        CHECK(drinvite::parse_code(code,parsed_lobby,parsed_secret));
        CHECK(!strcmp(parsed_secret,"ABCDEFGHIJKLMNOPQRSTUVWXYZ"));
        CHECK(!drinvite::code_live(0,1)&&drinvite::code_live(1,600000)&&!drinvite::code_live(1,600001));
        CHECK(body_size_ok(Type::CodeHello,32)&&!body_size_ok(Type::CodeHello,31)&&!body_size_ok(Type::CodeHello,33));
        uint8_t proof[32]{},other[32]{};
        CHECK(drinvite::same_proof(proof,other));
        for(auto &b:other){b=1;CHECK(!drinvite::same_proof(proof,other));b=0;}
        // Constant-time secret equality.
        CHECK(drinvite::secrets_equal("ABCDEF","ABCDEF"));
        CHECK(!drinvite::secrets_equal("ABCDEF","ABCDEG"));
        CHECK(!drinvite::secrets_equal("ABCDEF","ABCDE"));
        CHECK(!drinvite::secrets_equal("",""));
        CHECK(!drinvite::secrets_equal(nullptr,"ABCDEF"));
        // Steam refusal reasons.
        CHECK(strcmp(drinvite::join_refusal_reason(2),"it no longer exists")==0);
        CHECK(strcmp(drinvite::join_refusal_reason(3),"not allowed (needs an invite or friend)")==0);
        CHECK(strcmp(drinvite::join_refusal_reason(4),"it's full")==0);
        CHECK(strcmp(drinvite::join_refusal_reason(-1),"no answer")==0);
        CHECK(strcmp(drinvite::join_refusal_reason(99),"error")==0);
    }
    { // Title EXIT sign roadside placement and vote paint splat animation curves.
        const auto bad=drexit::layout(0.f,427.f,2.f);
        CHECK(bad.box_w==0.f&&bad.box_h==0.f);
        const auto g640=drexit::layout(640.f,427.f,2.f);
        CHECK(g640.sign_scale==1.5f&&g640.box_x>.80f&&g640.box_x<.98f&&g640.box_y>.58f&&g640.box_y<.82f);
        CHECK(g640.box_w>.08f&&g640.box_w<.25f&&g640.box_h>.06f&&g640.box_h<.20f);
        const auto g1080=drexit::layout(1920.f,1080.f,4.f);
        CHECK(g1080.box_x>.85f&&g1080.box_x<.98f&&g1080.box_y>.665f&&g1080.box_y<.85f);
        const auto g_ovr=drexit::layout(640.f,427.f,2.f,110.f);
        CHECK(g_ovr.scene_y==143.f);
        for(auto whs:{std::array<float,3>{640,427,2},{1024,576,2},{1280,720,3},{1920,1080,4},{3440,1440,5}}){
            const float w=whs[0],h=whs[1],native=whs[2],road=native*1.05f;
            const auto g=drexit::layout(w,h,native);
            CHECK(std::abs(g.box_w*w-48.f*road)<.001f);
            CHECK(std::abs(g.box_h*h-33.f*road)<.001f);
            CHECK(std::abs((1.f-g.box_x-g.box_w*.5f)*w-8.f*road)<.001f);
            CHECK(std::abs(g.box_y*h+drexit::board_offset*road-g.scene_y*road)<.001f);
            CHECK(g.box_x+g.box_w*drexit::hover_scale*.5f<1.f);
            CHECK(g.box_y-g.box_h*.5f>.5f&&g.box_y+g.box_h*.5f<1.f);
        }
        CHECK(drpaint::flight_u(0.f)==0.f&&drpaint::flight_u(1.f)==1.f&&drpaint::flight_u(.5f)<.5f);
        const auto s0=drpaint::sample_flight(100.f,200.f,300.f,200.f,40.f,0.f);
        const auto sm=drpaint::sample_flight(100.f,200.f,300.f,200.f,40.f,.5f);
        const auto s1=drpaint::sample_flight(100.f,200.f,300.f,200.f,40.f,1.f);
        CHECK(s0.x==100.f&&s0.y==200.f&&sm.x==200.f&&sm.y==160.f&&s1.x==300.f&&s1.y==200.f&&s0.vy<0.f&&s1.vy>0.f);
        const auto i0=drpaint::sample_impact(0);
        const auto im=drpaint::sample_impact(drpaint::ImpactMs/2);
        const auto i1=drpaint::sample_impact(drpaint::ImpactMs);
        const auto id=drpaint::sample_impact(drpaint::DripMs);
        CHECK(i0.sx>1.4f&&i0.sy<.8f&&i0.flash==1.f&&i0.burst==0.f&&i0.drip==0.f);
        CHECK(im.burst>.45f&&im.burst<.55f&&im.drip>0.f&&im.drip<1.f);
        CHECK(i1.sx==1.f&&i1.sy==1.f&&i1.flash==0.f&&i1.burst==1.f&&id.drip==1.f);
        CHECK(drpaint::SplatSfxRate==22050&&drpaint::SplatSfxFrames>10000);
        int peak_pcm=0;
        for(int32_t k=0;k<drpaint::SplatSfxFrames;k++)peak_pcm=std::max(peak_pcm,std::abs(int(drpaint::SplatSfxPcm[k])));
        CHECK(peak_pcm>10000&&std::abs(int(drpaint::SplatSfxPcm[0]))<200);
    }
    {
        // Protocol 73: safe-area unpaused per-NPC dialogue wire round-trips, directional enforcement,
        // boundary/hostile rejections, and drnpc::Table session-routing invariants.
        drnpc::Open o{};o.epoch=4;o.session=7;o.rev=2;o.npc_id=42;o.npc_gen=9;o.count=3;o.lines=2;o.flags=0;
        strcpy(o.title,"GAS TRADER");
        CHECK(drnpc::valid_open(o));
        {
            drnpc::Page page{};
            CHECK(page.begin(o)&&!page.ready());
            drnpc::Icon picture{};picture.session=o.session;picture.rev=o.rev;picture.icon.id=o.session;
            CHECK(page.attach(picture,100)&&!page.ready()&&!page.attach(picture,100));
            drnpc::Text part{o.session,o.rev,1,"ok"};
            CHECK(!page.append(part));
            for(unsigned j=0;j<5;++j){
                part.index=uint8_t(j);CHECK(page.append(part)&&page.ready()==(j==4));
            }
            CHECK(!strcmp(page.body,"okok")&&!strcmp(page.labels[2],"ok")&&!page.append(part));
            auto next=o;++next.rev;CHECK(page.begin(next)&&!page.ready()&&!page.append(part));
        }
        {auto b=o;b.epoch=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.session=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.rev=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.npc_id=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.npc_id=600;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.npc_gen=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.count=0;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.count=9;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.lines=27;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.flags=2;CHECK(!drnpc::valid_open(b));}
        {auto b=o;b.flags=drnpc::FlagTerminal;CHECK(drnpc::valid_open(b));}
        {auto b=o;b.title[0]='\t';CHECK(!drnpc::valid_open(b));}
        drnpc::Text t{};t.session=7;t.rev=2;t.index=0;strcpy(t.text,"Trade 10 food for 50 gas?");
        CHECK(drnpc::valid_text(t));
        {auto b=t;b.session=0;CHECK(!drnpc::valid_text(b));}
        {auto b=t;b.rev=0;CHECK(!drnpc::valid_text(b));}
        {auto b=t;b.index=drnpc::MaxLines+drnpc::MaxChoices;CHECK(!drnpc::valid_text(b));}
        {auto b=t;b.text[3]='\x07';CHECK(!drnpc::valid_text(b));}
        drnpc::Icon ic{};ic.session=7;ic.rev=2;ic.icon.id=7;ic.icon.kind=drvote::CardIcon;ic.icon.image=55;
        CHECK(drnpc::valid_icon(ic,200));
        {auto b=ic;b.session=0;CHECK(!drnpc::valid_icon(b,200));}
        {auto b=ic;b.rev=0;CHECK(!drnpc::valid_icon(b,200));}
        {auto b=ic;b.icon.image=200;CHECK(!drnpc::valid_icon(b,200));}
        drnpc::Close cl{};cl.epoch=4;cl.session=7;CHECK(drnpc::valid_close(cl));
        {auto b=cl;b.session=0;CHECK(drnpc::valid_close(b));b.epoch=0;CHECK(!drnpc::valid_close(b));}
        drnpc::Action act{};act.epoch=4;act.session=7;act.rev=2;act.kind=drnpc::Pick;act.choice=1;
        CHECK(drnpc::valid_action(act));
        {auto b=act;b.epoch=0;CHECK(!drnpc::valid_action(b));}
        {auto b=act;b.session=0;CHECK(!drnpc::valid_action(b));}
        {auto b=act;b.rev=0;CHECK(!drnpc::valid_action(b));}
        {auto b=act;b.choice=drnpc::MaxChoices;CHECK(!drnpc::valid_action(b));}
        {auto b=act;b.kind=0;CHECK(!drnpc::valid_action(b));b.kind=3;CHECK(!drnpc::valid_action(b));}
        {auto b=act;b.kind=drnpc::Leave;b.rev=0;b.choice=0;CHECK(drnpc::valid_action(b));b.choice=1;CHECK(!drnpc::valid_action(b));}
        // Directional Session::accept checks: NpcOpen/Text/Icon/Close host->guest only; NpcAction guest->host only.
        Session host{},guest{};uint8_t nonce[16]={7},fp[32]{},wire[MaxPacketBytes];Packet p{};
        host.begin(true,fp,nonce);host.phase=Phase::Ready;memcpy(host.nonce,nonce,16);
        guest.begin(false,fp,nonce);guest.phase=Phase::Ready;memcpy(guest.nonce,nonce,16);
        auto send_ok=[&](Session &dst,Type ty,const void *body,size_t len,uint32_t seq){
            size_t n=encode(wire,ty,seq,nonce,body,len);
            return n&&decode(wire,n,p)&&dst.accept(p)&&p.type==ty&&p.size==len&&!memcmp(p.body,body,len);
        };
        auto send_bad=[&](Session &dst,Type ty,const void *body,size_t len,uint32_t seq){
            size_t n=encode(wire,ty,seq,nonce,body,len);
            return n&&decode(wire,n,p)&&!dst.accept(p);
        };
        CHECK(send_ok(guest,Type::NpcOpen,&o,sizeof(o),1));
        CHECK(send_ok(guest,Type::NpcText,&t,sizeof(t),2));
        CHECK(send_ok(guest,Type::NpcIcon,&ic,sizeof(ic),3));
        CHECK(send_ok(guest,Type::NpcClose,&cl,sizeof(cl),4));
        CHECK(send_bad(guest,Type::NpcAction,&act,sizeof(act),5));
        CHECK(send_ok(host,Type::NpcAction,&act,sizeof(act),1));
        CHECK(send_bad(host,Type::NpcOpen,&o,sizeof(o),2));
        CHECK(send_bad(host,Type::NpcText,&t,sizeof(t),2));
        CHECK(send_bad(host,Type::NpcIcon,&ic,sizeof(ic),2));
        CHECK(send_bad(host,Type::NpcClose,&cl,sizeof(cl),2));
        {
            using namespace drdrag;
            Grip g{1,1025,4095,0,35};
            drdrag::Input pick{1,2,Gear,1,Take,g};
            drdrag::View snapshot{1,2,1,Gear,Granted};
            snapshot.held[1]=g;
            CHECK(valid(pick)&&valid(snapshot));
            CHECK(send_ok(host,Type::DragInput,&pick,sizeof(pick),2));
            CHECK(send_bad(guest,Type::DragInput,&pick,sizeof(pick),5));
            CHECK(send_ok(guest,Type::DragView,&snapshot,sizeof(snapshot),5));
            CHECK(send_bad(host,Type::DragView,&snapshot,sizeof(snapshot),3));
            for(int i=0;i<12;i++){
                auto v=pick;
                switch(i){
                case 0:v.epoch=0;break;case 1:v.revision=0;break;case 2:v.menu=Trunk;break;
                case 3:v.seat=4;break;case 4:v.op=6;break;case 5:v.grip.token=0;break;
                case 6:v.grip.x=4096;break;case 7:v.grip.y=4096;break;case 8:v.grip.key=36;break;
                case 9:v.grip.item=1026;break;case 10:v.grip.item=0;break;case 11:v.op=Watch;break;
                }
                CHECK(!valid(v));
            }
            for(int i=0;i<10;i++){
                auto v=snapshot;
                switch(i){
                case 0:v.epoch=0;break;case 1:v.revision=0;break;case 2:v.menu=0;break;
                case 3:v.reply=4;break;case 4:v.ack=0;break;case 5:v.held[0]=g;break;
                case 6:v.trunk[1]={12,1};break;case 7:v.held[1].item=1026;break;
                case 8:v.held[1].key=36;break;case 9:v.held[1].y=4096;break;
                }
                CHECK(!valid(v));
            }
            drdrag::View grid{1,1,0,Trunk,Update};
            grid.held[0]={9,94,1,2,13};grid.trunk[13]={94,2};CHECK(valid(grid));
            grid.trunk[13].item=95;CHECK(!valid(grid));grid.trunk[13].item=94;
            grid.held[0].key=14;CHECK(!valid(grid));grid.held[0]={};
            grid.trunk[13].count=0;CHECK(!valid(grid));
            for(int i=0;i<4;i++){
                Holds h{};
                CHECK(h.apply(i,Take,g,Gear,100));
                CHECK(!h.apply(i^1,Take,g,Gear,100));
                CHECK(h.busy(35,i^1)&&!h.busy(35,i));
                CHECK(!h.apply(i,Move,g,Gear,149)&&h.apply(i,Move,g,Gear,150));
                h.expire(10149,15);CHECK(h.busy(35));
                h.expire(10150,15);CHECK(!h.busy(35));
                CHECK(h.apply(i,Take,g,Gear,10151));
                h.expire(10152,15^(1<<i));CHECK(!h.busy(35));
                CHECK(h.apply(i,Take,g,Gear,10153));
                auto stale=g;stale.token++;CHECK(!h.apply(i,Release,stale,Gear,10154));
                CHECK(h.apply(i,Release,g,Gear,10155)&&!h.busy(35));
            }
            uint32_t seed=0x7921;
            for(int i=0;i<4096;i++){
                auto v=snapshot;seed=1664525u*seed+1013904223u;
                ((uint8_t*)&v)[seed%sizeof(v)]^=uint8_t(1u<<(i%8));
                if(valid(v))for(auto &slot:v.held)if(slot.token)CHECK(slot.key<36&&slot.item<=1025);
                auto q=pick;((uint8_t*)&q)[seed%sizeof(q)]^=uint8_t(1u<<(i%8));
                if(valid(q))CHECK(q.seat<4&&q.grip.key<36&&q.grip.item<=1025);
            }
        }
        {
            drorder::Snapshot v{9,5,0,{{1,2,3,4,5,6,7,8},{2,1,0,0,0,0,0,0}}};
            drorder::Action a{9,5,{13,1,1,2,0},1,drorder::Drop,1,2};
            v.held[1]=a.source;
            CHECK(send_ok(host,Type::RosterInput,&a,sizeof(a),3));
            CHECK(send_bad(guest,Type::RosterInput,&a,sizeof(a),6));
            CHECK(send_ok(guest,Type::RosterView,&v,sizeof(v),6));
            CHECK(send_bad(host,Type::RosterView,&v,sizeof(v),4));
            drorder::Team out{};
            CHECK(drorder::proposed(v,a,out)&&out.owner[1]==2&&out.owner[0]==1);
            for(unsigned from=0;from<8;from++)for(unsigned to=0;to<8;to++){
                auto b=v;auto q=a;
                b.held[1].key=q.source.key=from;b.held[1].item=q.source.item=from+1;
                q.to=to;q.target=to+1;
                bool permitted=from!=to&&!(from<2&&to>=4)&&!(to<2&&from>=4);
                CHECK(drorder::proposed(b,q,out)==permitted);
                if(permitted)CHECK(out.id[from]==to+1&&out.id[to]==from+1&&out.owner[from]==b.team.owner[to]);
            }
            auto b=v;b.held[2]={3,2,0,0,1};CHECK(!drorder::proposed(b,a,out));
            b=v;b.team.owner[2]=1;CHECK(!drorder::valid(b));
            b=v;b.team.id[7]=1;CHECK(!drorder::valid(b));
            b=v;b.team.owner[2]=5;CHECK(!drorder::valid(b));
            b=v;b.revision++;CHECK(!drorder::proposed(b,a,out));
            for(int i=0;i<11;i++){
                auto q=a;
                switch(i){
                case 0:q.scene++;break;case 1:q.revision++;break;case 2:q.seat=4;break;case 3:q.source.x=4096;break;
                case 4:q.source.y=4096;break;case 5:q.source.token++;break;case 6:q.source.key=8;break;
                case 7:q.source.item=256;break;case 8:q.to=8;break;case 9:q.target=4;break;case 10:q.op=7;break;
                }
                CHECK(!drorder::proposed(v,q,out));
            }
        }
        // drnpc::Table per-NPC routing, latecomer state retention, Esc leave, and OK finish.
        drnpc::Table tbl{};
        int sA=tbl.allocate(1,10,100),sB=tbl.allocate(1,20,200);
        CHECK(sA>=0&&sB>=0&&sA!=sB);
        tbl.slots[sA].count=3;tbl.slots[sB].count=2;
        CHECK(tbl.join_seat(1,sA)&&tbl.join_seat(2,sB));
        CHECK(tbl.seat_viewing(1)&&tbl.seat_viewing(2)&&!tbl.seat_viewing(0));
        CHECK(tbl.slots[sA].viewers==2&&tbl.slots[sB].viewers==4);
        CHECK(tbl.occupied(1,10,100)&&!tbl.occupied(1,10,101)&&!tbl.occupied(2,10,100));
        // Seat 1 picks on NPC A, advancing it to rev=2.
        CHECK(tbl.validate_pick(1,1,tbl.slots[sA].session,1,2)==sA);
        CHECK(tbl.validate_pick(2,1,tbl.slots[sA].session,1,0)<0); // seat 2 is watching NPC B, not A
        tbl.slots[sA].rev=2;tbl.slots[sA].count=2;
        CHECK(tbl.validate_pick(1,1,tbl.slots[sA].session,1,0)<0); // stale rev rejected
        CHECK(tbl.validate_pick(1,1,tbl.slots[sA].session,2,1)==sA);
        // Seat 1 presses Esc: NPC A has rev>=2 so its screen stays saved!
        CHECK(tbl.leave_seat(1)&&!tbl.seat_viewing(1)&&tbl.slots[sA].active&&tbl.slots[sA].viewers==0&&tbl.slots[sA].rev==2);
        // Seat 2 presses Esc on untouched NPC B (rev==1): slot clears cleanly so dynamic state refreshes next time.
        CHECK(tbl.leave_seat(2)&&!tbl.seat_viewing(2)&&!tbl.slots[sB].active);
        CHECK(!tbl.occupied(1,10,100)&&!tbl.occupied(1,20,200));
        // Latecomer seat 0 approaches NPC A -> gets the exact saved rev==2 session!
        int foundA=tbl.allocate(1,10,100);
        CHECK(foundA==sA&&tbl.slots[foundA].rev==2&&tbl.join_seat(0,foundA)&&tbl.join_seat(1,foundA));
        CHECK(tbl.slots[sA].viewers==3);
        // Terminal OK finishes NPC A for both viewers (seats 0 and 1).
        CHECK(tbl.finish_session(sA)==3&&!tbl.slots[sA].active&&!tbl.seat_viewing(0)&&!tbl.seat_viewing(1));
        // Eviction: fill all 16 slots with idle saved rev=2 sessions except slot 0 (active viewer); 17th evicts oldest idle, never slot 0.
        tbl.reset();
        for(unsigned i=0;i<drnpc::MaxSessions;i++){
            int idx=tbl.allocate(2,uint16_t(100+i),1);CHECK(idx==int(i));
            tbl.slots[idx].rev=2;tbl.slots[idx].count=2;
        }
        CHECK(tbl.join_seat(0,0));
        int ev=tbl.allocate(2,250,1);
        CHECK(ev==1&&tbl.slots[0].active&&tbl.slots[0].npc_id==100&&tbl.slots[ev].npc_id==250);
        // Hostile mutations across drnpc wire structs.
        uint64_t rng=0x9e3779b97f4a7c15ull;
        auto next64=[&]{rng^=rng>>12;rng^=rng<<25;rng^=rng>>27;return rng*0x2545f4914f6cdd1dull;};
        auto mut=[&](void *buf,size_t n){
            uint8_t *p=static_cast<uint8_t*>(buf);
            for(unsigned k=1+unsigned(next64()%4);k--;)p[next64()%n]^=uint8_t(1u<<(next64()&7));
        };
        for(int k=0;k<500;k++){
            auto bo=o;mut(&bo,sizeof(bo));
            if(drnpc::valid_open(bo))CHECK(bo.epoch&&bo.session&&bo.rev&&bo.npc_id>=1&&bo.npc_id<=599&&bo.count>=1&&bo.count<=8&&bo.lines<=26);
            auto bt=t;mut(&bt,sizeof(bt));
            if(drnpc::valid_text(bt))CHECK(bt.session&&bt.rev&&bt.index<drnpc::MaxLines+drnpc::MaxChoices);
            auto bi=ic;mut(&bi,sizeof(bi));
            if(drnpc::valid_icon(bi,200))CHECK(bi.session&&bi.rev);
            auto ba=act;mut(&ba,sizeof(ba));
            if(drnpc::valid_action(ba))CHECK(ba.epoch&&ba.session&&((ba.kind==drnpc::Pick&&ba.rev&&ba.choice<8)||(ba.kind==drnpc::Leave&&ba.choice==0)));
        }
    }
    printf("PASS: %d protocol/access/content/mission/vote checks; 100000 malformed packets; %u structured hostile payloads\n",
           checks,10000u+p29_hostile);return 0;
}
