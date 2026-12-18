// Main-thread journal. Never execute history strings or use them for gameplay.
#include "outcome.h"
#include "story.h"
#include "notebook.h"
#include "campaign.h"
namespace journal {
using drjournal::Page;
static Page pages[drjournal::PageLimit];
static drjournal::Reader incoming;
static int count,index,tab,scroll,member_index;
static bool opened,ended,playing,final_report;
static drnotebook::Motion motion;
static void close_book(){opened=false;motion={};}
static bool on_road(){
    const bool guest=lobby_id&&!hosting;
    const bool blocked=!party_active||(!in_shared_run&&!guest)||town_session||hold_since||run_ending||ended||
        vote_showing()||room_loading||mission::active||road_order::expanded||road_order::hand.token||
        (guest&&mission::replica.shown.header.number);
    const unsigned theme=guest?road_hud.theme:*(const uint32_t*)0x9d62ac;
    return drnotebook::road(guest,state(),guest_on_road&&road_state==RoadDriving,blocked,theme);
}
static uint64_t reveal;
static void start_awards();
namespace field_ui {static void sample(),clear(),reset_calls(),receive_times(const drjournal::Snapshot &),stamp(drjournal::Snapshot &,uint64_t);}
static uint32_t area;
static int supplies[7],hp[8],ids[8];
static uint32_t seeds[8];
static uint8_t *person(int);
static uint32_t identity(uint8_t *);
static uint32_t pending,chosen,settling;
static uint64_t settle_until;
static uint64_t sampled;
// The local player keeps one report when switching bodies. The other
// field slots are nearby AI companions, never network seats or voters.
static struct LocalTeam {
    int ids[4]{};
    uint32_t epoch=0;
    bool field=false;
    uint64_t refresh=0;
    bool dialogue=false;
    uint64_t talk_until=0;
    uint32_t text_hash=0;
    char title[40]{},choices[8][80]{};
    int count=0;
    drroad::Motion road{};
    uint64_t motion_at=0;
} local_team;
static bool in_field(){return lobby_id?mission::active:solo()&&local_team.field;}
static uint32_t field_epoch(){return lobby_id?mission::epoch:local_team.epoch;}
static int controlled(int slot){return lobby_id?mission::character[slot]:local_team.ids[slot];}
static uint8_t *actor(int slot){
    if(slot<0||slot>3)return nullptr;
    if(lobby_id)return mission::survivor[slot];
    if(!in_field())return nullptr;
    auto t=mission::crew_body(local_team.ids[slot]);
    if(!t||t[0x64]||(!slot&&t!=*(uint8_t**)0x9e20e8))return nullptr;
    return t;
}
static int player_slot(uint8_t *t){
    if(lobby_id)return mission::seat_of(t);
    return t&&t==actor(0)?0:-1;
}
static void local_roster(uint64_t now){
    auto &team=local_team;
    bool live=state()==0x4d1400&&!run_ending;
    if(!live&&team.field&&!run_ending&&(eventvote::modal()||mission::panel::native_menu()||state()==0x4d14ec))
        live=*(uint8_t*)0x9e20e4==1;
    auto hero=live?*(uint8_t**)0x9e20e8:nullptr;
    int current=hero&&hero[2]==1?*(int*)(hero+0x148):0;
    if(team.field==live&&(!live||current==team.ids[0])&&now<team.refresh)return;
    if(live!=team.field){
        if(live&&!++team.epoch)++team.epoch;
        team.field=live;
        sampled=0;
    }
    team.refresh=now+100;
    mission::read_team();
    if(!live)current=team.ids[0];
    if(!mission::alive_on_team(current)){
        current=0;
        if(!live)for(int id:mission::road_team)if(mission::alive_on_team(id)){current=id;break;}
    }
#ifdef DRTC_ROAD_BENCH
    if(current&&team.ids[0]&&current!=team.ids[0]&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SOLO_JOURNAL"))
        log_line("journal QA switched");
#endif
    team.ids[0]=current;
    int n=1;
    for(int id:mission::road_team)
        if(live&&n<4&&id!=current&&mission::alive_on_team(id)&&mission::crew_body(id))team.ids[n++]=id;
    while(n<4)team.ids[n++]=0;
    for(int k=0;k<8;k++){
        auto &v=mission::crew[k];v=mission::read_crew(k);v.owner=0;
        if(!v.id)continue;
        for(int i=0;i<4;i++)if(v.id==team.ids[i])v.owner=uint8_t(i+1);
        v.fielded=live&&mission::crew_body(v.id);
    }
}

#include "outcome_game.h"
static drjournal::Road roads[4];
static drjournal::Cast cast;
#include "campaign_game.h"
static unsigned stop_hint,channels;
static uint64_t hint_time;
static void story_hint(int op,int value){
    auto now=GetTickCount64();
    if(now-hint_time>3000)stop_hint=channels=0;
    if(op==145&&value>0&&unsigned(value)<=drstories::StopCount){
        // Explicit map wrappers can run before their generic city panel
        // or after the panel has already evaluated its forecast.
        const bool area=drstories::entries[value-1].area;
        if(!area&&stop_hint&&drstories::entries[stop_hint-1].area)return;
        if(!area)channels=0;
        stop_hint=value;
    }
    if(op==146&&value>=0&&value<4)channels|=1u<<value;
    hint_time=now;
}
static drvote::Note select_note(const char *text){
    auto result=GetTickCount64()-hint_time<=3000?
        drstories::select(stop_hint,channels,text,notes::draw):drvote::Note{};
    stop_hint=channels=0;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_OUTCOMES")){
        char l[90];snprintf(l,sizeof(l),"journal QA story stop=%u condition=%u forecast=%u",
            result.stop,result.condition,result.forecast);log_line(l);
    }
#endif
    return result;
}
static void standalone_story(const char *text){
    if(!stop_hint||!authority())return;
    const auto note=select_note(text);
    if(!note.stop)return;
    Page p{};
    portable_text(p.title,sizeof(p.title),drstories::entries[note.stop-1].title);
    drstories::apply(p.text,sizeof(p.text),note);
    notes::share_page(p);
}
static void reset(){
    stop_hint=channels=0;
    campaign::clear();reveal=0;field_ui::clear();field_ui::reset_calls();
    notes::clear();
    incoming={};
    for(auto &peer:peers)peer.history={};
    book={};cast={};count=index=scroll=tab=member_index=0;area=pending=chosen=settling=0;
    close_book();final_report=ended=playing=false;sampled=0;
    road_pauser=0;local_team={};
}
static void sample_party(){
    // Same six shared supply slots as the host inventory panel. Take the
    // health baseline from live characters, not a delayed roster refresh.
    memcpy(supplies,(const void*)0x9e2260,sizeof(supplies));
    for(int i=0;i<8;i++){
        ids[i]=mission::crew[i].id;
        auto c=person(ids[i]);
        if(!c)continue;
        seeds[i]=identity(c);
        hp[i]=std::clamp(*(int*)(c+320),0,255);
    }
}
static void page(uint32_t id,const char *title,const char *text,drvote::Note note){
    if(!party_active||!id||(!text[0]&&!note.stop)||(count&&pages[0].id==id))return;
    if(opened&&tab==0&&count)index=std::min(index+1,int(drjournal::PageLimit)-1);
    if(count<int(drjournal::PageLimit))++count;
    memmove(pages+1,pages,sizeof(Page)*(count-1));
    auto &p=pages[0];p={};p.id=id;
    const auto *entry=note.stop?&drstories::entries[note.stop-1]:nullptr;
    portable_text(p.title,sizeof(p.title),entry&&(entry->area||!title[0])?entry->title:
        title[0]?title:"Road event");
    for(unsigned i=0;i+1<sizeof(p.text)&&text[i];i++)p.text[i]=text[i]=='\n'?'\n':
        (text[i]>=32&&text[i]<=126&&text[i]!='$'?text[i]:' ');
    drstories::apply(p.text,sizeof(p.text),note);
    if(!authority())return;
    pending=p.result.id=id;chosen=0;
}
static void pick(int i){
    if(!pending||pending!=eventvote::host_prompt.id||chosen||i<0||i>=eventvote::host_prompt.count)return;
    settling=0;chosen=pending;
    // A new native panel can supersede a ballot while its dice are settling.
    char title[40];
    eventvote::clean(title,sizeof(title),(const char*)eventvote::data(),40);
    begin_outcome(title);
    sample_party(); // exclude changes made during the vote itself
    portable_text(pages[0].result.choice,80,eventvote::host_parts[eventvote::host_prompt.lines+i].text);
}
static void measured(drjournal::Result &r,bool initial){
    const auto prior=r;
    memset(r.changes,0,sizeof(r.changes));
    r.supplies(supplies,(const int*)0x9e2260);
    char part[48];
    for(int i=0;i<8;i++)if(ids[i]){
        auto c=person(ids[i]);
        if(!c||identity(c)!=seeds[i])continue;
        int health=std::clamp(*(int*)(c+320),0,255);
        if(hp[i]==health)continue;
        char name[16];portable_text(name,sizeof(name),(char*)c+28);
        snprintf(part,sizeof(part),"%s %+d HP",name,health-hp[i]);r.add(part);
    }
    if(hosting&&(initial||memcmp(&prior,&r,sizeof(r))))broadcast(Type::Result,(uint8_t*)&r,sizeof(r));
}
static void result(){
    if(!pending||!authority()||!count||pages[0].id!=pending)return;
    pending=0;
    if(chosen!=pages[0].id)return;
    chosen=0;
    measured(pages[0].result,true);
    // Continue measuring only while the resulting road dialogue is visible.
    settling=in_field()?0:pages[0].id;
    settle_until=GetTickCount64()+1200;
    finish_outcome();
}
// Observe native solo choices without installing a ballot or delaying OK.
static void local_pick(){
    auto &t=local_team;
    if(!pending||chosen||!t.dialogue||count==0)return;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SOLO_JOURNAL"))log_line("journal QA local choice");
#endif
    int pick=eventvote::num(0x179c);
    if(pick<0||pick>=t.count)pick=0;
    chosen=pending;settling=0;
    begin_outcome(t.title);
    sample_party();
    portable_text(pages[0].result.choice,80,t.choices[pick]);
}
static void local_event(){
    auto &t=local_team;
    const bool modal=eventvote::modal();
    if(!modal){eventvote::local_menu=eventvote::administrative=false;}
    if(!modal||eventvote::local_menu||eventvote::administrative||run_ending){
        if(t.dialogue)result();
        t.dialogue=false;return;
    }
    char title[40]{},body[5000]{};
    auto data=eventvote::data();
    eventvote::clean(title,sizeof(title),(const char*)data,40);
    eventvote::clean(body,sizeof(body),(const char*)data+0x5c,4999);
    int options=eventvote::num(0x13fc);
    if((!body[0]&&!stop_hint&&!t.dialogue)||options<0||options>8)return;
    uint32_t hash=2166136261u;
    for(const char *p=body;*p;p++)hash=(hash^uint8_t(*p))*16777619u;
    if(t.dialogue&&(strcmp(t.title,title)||t.text_hash!=hash)){
        result();t.dialogue=false;
    }
    if(!t.dialogue){
        t.dialogue=true;t.text_hash=hash;
        memcpy(t.title,title,sizeof(title));t.count=std::max(1,options);
        for(int i=0;i<t.count;i++){
            if(options)eventvote::clean(t.choices[i],80,(const char*)data+0x1404+0x70*i,79);
            else strcpy(t.choices[i],"OK");
        }
        auto &seq=eventvote::sequence;
        if(!++seq)++seq;
        page(seq,title,body,select_note(body));
    }
    if(eventvote::num(0x17a0))local_pick();
}
static void replay(Peer &peer){
    // The current prompt already arrives through the normal vote snapshot.
    peer.history.begin(run_serial,pages,count,pending);
}
static void send_history(Peer &peer,uint64_t now){
    auto &cursor=peer.history;
    if(!cursor.id||now<cursor.due)return;
    if(cursor.run!=run_serial||!party_active){cursor={};return;}
    cursor.due=now+100;
    // Keep history behind the recovery barrier and regular game updates.
    for(int n=0;n<4&&cursor.id;n++){
        const auto *page=cursor.find(pages,count);
        drjournal::HistoryChunk part{};
        if(!page||!cursor.make(*page,part)){cursor={};return;}
        if(!send_packet(peer,Type::History,&part,sizeof(part)))return;
        cursor.advance(pages,count,part);
    }
}
static bool receive(const drnet::Packet &p){
    if(p.type==Type::History){
        const auto part=mission_value<drjournal::HistoryChunk>(p);
        if(!party_active||verify_returning_run)return false;
        // A live one-part entry can arrive in the middle of a long replay.
        if(!part.offset&&part.length<=drjournal::ChunkBytes&&incoming.used&&!incoming.complete()){
            drjournal::Reader live{};
            if(!live.accept(part,remote_run))return false;
            live.merge(pages,count,index,opened&&tab==0);
            return true;
        }
        if(!incoming.accept(part,remote_run))return false;
        if(incoming.complete()){
            incoming.merge(pages,count,index,opened&&tab==0);
#ifdef DRTC_ROAD_BENCH
            if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_OUTCOMES")){
                char line[72];snprintf(line,sizeof(line),"journal QA received id=%u",incoming.page.id);log_line(line);
                opened=true;tab=index=scroll=0;
            }
            if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_RESTART")){
                char line[96];snprintf(line,sizeof(line),"journal QA replay pages=%d choice=%d changes=%d",
                    count,int(incoming.page.result.choice[0]!=0),int(incoming.page.result.changes[0]!=0));
                log_line(line);
            }
#endif
        }
        return true;
    }
    if(p.type==Type::Cast){
        auto v=mission_value<drjournal::Cast>(p);
        if(!v.valid())return false;
        cast=v;return true;
    }
    if(p.type==Type::Journal){
        auto v=mission_value<drjournal::Snapshot>(p);if(!v.valid())return false;
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS")&&v.score[1].items!=book.score[1].items){
            char line[60];snprintf(line,sizeof(line),"journal QA received P2=%u",v.score[1].items);log_line(line);
        }
#endif
        field_ui::receive_times(v);book=v;return true;
    }
    auto r=mission_value<drjournal::Result>(p);if(!r.valid())return false;
    for(int i=0;i<count;i++)if(pages[i].id==r.id){pages[i].result=r;break;}
    return true;
}
// These observations are local to the host. Only the totals and the
// searched bit on an existing actor enter the replication stream.
struct Object {
    drjournal::Search search;
    uint32_t taken,targeted;
    drjournal::KillCredit lethal;
    uint64_t targeted_until;
};
static Object objects[drmission::Capacity+1];
static drjournal::Life lives[4];

static uint32_t generation(unsigned id){return mission::life[id]?mission::life[id]:1;}
static void scene(){
    if(area==field_epoch())return;
    area=field_epoch();
    for(auto &o:objects)o={};
}
static bool checked(unsigned id,unsigned gen){
    if(area!=field_epoch()||!id||id>drmission::Capacity)return false;
    auto &s=objects[id].search;
    return s.searched&&s.prior.generation==gen;
}
static void kill(unsigned seat,unsigned id,unsigned gen){
    if(!authority()||!playing||!in_field()||!id||id>drmission::Capacity||seat>=4)return;
    scene();
    if(objects[id].lethal.claim(gen)&&book.score[seat].kills!=UINT32_MAX)++book.score[seat].kills;
}
static drjournal::Prop prop(uint8_t *t,unsigned gen){
    return {gen,*(int*)(t+0xe4),*(int*)(t+0xf0),t[0xe8],bool(t[0xdf]),bool(t[0xde]),
        bool(t[0xe0]),bool(*(int*)(t+0x9c)),bool(*(int*)(t+0x94))};
}
struct ChoiceSearch {
    uint32_t epoch,gen,seed;
    unsigned id;
    int seat,character;
    uint64_t deadline;
    drjournal::Inventory before;
    bool sampling;
};
static ChoiceSearch choice_search;
static void targeted(uint8_t *t,uint8_t *hero){
    choice_search={};
    if(solo()&&in_field()&&t&&t[2]==1&&hero==actor(0))
        local_team.talk_until=GetTickCount64()+1200;
    if(!authority()||!playing||!in_field()||!t||t[2]!=3||t[3]!=0)return;
    unsigned id=field(t,0);
    if(!id||id>drmission::Capacity||mission::thing(id)!=t)return;
    scene();auto &o=objects[id];
    o.targeted=generation(id);o.targeted_until=GetTickCount64()+30000;
    if(o.search.prior.generation!=o.targeted)o.search.sample(prop(t,o.targeted),true);
    int i=hero?player_slot(hero):-1;
    if(i>=0&&i<4&&actor(i)==hero&&!o.search.searched){
        int who=controlled(i);
        if(auto c=person(who))choice_search={field_epoch(),o.targeted,identity(c),id,i,who,o.targeted_until};
    }
}
static bool sample_prop(unsigned id,uint8_t *t,bool touched){
    auto &o=objects[id];unsigned gen=generation(id);
    if(touched){o.targeted=gen;o.targeted_until=GetTickCount64()+30000;}
    if(o.targeted&&GetTickCount64()>o.targeted_until)o.targeted=0;
    bool marked=o.search.searched;
    bool found=o.search.sample(prop(t,gen),o.targeted==gen);
    if(marked&&!o.search.searched)o.taken=0;
    if(o.search.searched||t[0xe0])o.targeted=0;
#ifdef DRTC_ROAD_BENCH
    if(found&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS"))log_line("journal QA searched");
#endif
    return found;
}
static void world(){
    if(!authority()||!playing||!in_field())return;
    scene();
    // A script can resolve after the player's input event has returned.
    // Observe every resident room even when no network frame is due.
    for(int id=1;id<=drmission::Capacity;id++){
        auto t=mission::thing(id);
        if(field(t,0)==id&&t[2]==3&&t[3]==0&&t[4]<200)sample_prop(id,t,false);
    }
}
static uint8_t *person(int id){return id>0&&id<=255?FN(0x428ae0,uint8_t*,int)(id):nullptr;}
static uint32_t identity(uint8_t *c){return *(uint32_t*)(c+8);}
static void died(int i,int cause){
    auto &l=lives[i];auto c=person(l.id);
    if(!c||identity(c)!=l.seed||!l.died(*(int*)(c+320)))return;
    auto &s=book.score[i];s.alive=0;s.outcome=uint8_t(cause);
    if(s.deaths<65535)++s.deaths;
    portable_text(s.last,sizeof(s.last),(char*)c+28);
}
static void on_death(){
    if(!authority()||!playing||ended)return;
    for(int i=0;i<4;i++){
        auto &l=lives[i];
        if(!l.id||l.down)continue;
        int cause=pending?5:in_field()?1:2;
        if(in_field()){
            auto t=actor(i);
            if(t&&t[2]==1&&*(int*)(t+0x148)==l.id&&*(int*)(t+0x68)>0)cause=3;
        }
        died(i,cause);
    }
}
static void remember_actor(int i,uint8_t *c){
    auto &avatar=cast.member[i];
    unsigned bank=field(c,0x96);
    Character look{};
    if(bank){
        unsigned bodies=mission::pet_bank_bodies(bank);
        if(!bodies||field(c,0xbc)%bodies>255)return;
        look.body=uint8_t(field(c,0xbc)%bodies);
        portable_text(look.name,sizeof(look.name),(const char*)c+28);
    }else look=describe_world(c);
    if(look.name[0]&&drnet::valid_character(look))avatar.remember(look,uint8_t(bank));
}
static void bind(int i,int id){
    auto c=person(id);if(!c||*(int*)(c+320)<=0)return;
    auto &s=book.score[i];
    if(lives[i].id!=id||lives[i].seed!=identity(c)){
        // A replacement can take over between two periodic roster samples.
        // Record the outgoing death before replacing its identity.
        if(lives[i].id&&!lives[i].down)died(i,pending?5:in_field()?1:2);
        cast.member[i]={};
    }
    if(!cast.member[i].name[0])remember_actor(i,c);
    if(lives[i].bind(id,identity(c)))++s.revives;
    s.observe_hp(*(int*)(c+320));
    s.alive=1;
}
static drjournal::Inventory inventory(uint8_t *c){
    drjournal::Inventory v{};
    memcpy(v.supply,c+0x288,sizeof(v.supply));
    int slots=std::clamp(FN(0x429b50,int,void*)(c),0,3);
    for(int i=0;i<slots;i++){
        int w=FN(0x429b80,int,void*,int)(c,i);
        if(w>0&&w<weapon_limit)v.gear[i]=uint16_t(w);
    }
    return v;
}
// Dialogue choices resolve outside the actor's Use frame. Count a find only
// for the same player, same generation, an exhausted search and a real gain.
static uint8_t *choice_actor(){
    auto &q=choice_search;
    if(!q.id||!playing||!authority()||!in_field()||field_epoch()!=q.epoch||
       generation(q.id)!=q.gen||controlled(q.seat)!=q.character||GetTickCount64()>q.deadline)return nullptr;
    auto c=person(q.character);
    auto t=mission::thing(q.id);
    return c&&identity(c)==q.seed&&field(t,0)==q.id&&t[2]==3&&!t[3]?c:nullptr;
}
static void choice_start(){
    if(local_team.dialogue)local_pick();
    auto &q=choice_search;q.sampling=false;
    if(auto c=choice_actor()){
        q.before=inventory(c);q.sampling=!objects[q.id].search.searched;
    }
}
static void choice_end(){
    if(local_team.dialogue){result();local_team.dialogue=false;}
    auto &q=choice_search;
    if(!q.sampling)return;
    q.sampling=false;
    auto c=choice_actor();if(!c)return;
    auto &o=objects[q.id];
    if(o.taken==q.gen||!sample_prop(q.id,mission::thing(q.id),true))return;
    drjournal::Gains gain{q.before,inventory(c)};
    bool found=false;
    for(int k=1;k<=6;k++)if(gain.take(k,1))found=true;
    for(auto w:gain.after.gear)if(gain.weapon(w))found=true;
    if(found){
        o.taken=q.gen;
        if(book.score[q.seat].items!=UINT32_MAX)++book.score[q.seat].items;
    }
    q={};
}
struct Candidate { uint32_t gen;int amount;uint16_t id,kind;uint8_t sub; };
struct Nearby { Candidate items[drmission::Capacity];int n; };
static Nearby nearby[4];
static drjournal::Observation before_actor(uint8_t *t,int event){
    drjournal::Observation v;
    if(event!=4||!playing||!authority()||!in_field()||!t||hold_since||t[4]>=200)return v;
    if(t[2]==2){
        // Only the target of this actual zombie update can get this cause.
        unsigned id=field(t,0x1ec);
        if(!id||id>drmission::Capacity)return v;
        auto victim=mission::thing(id);
        if(field(victim,0)!=id||victim[2]!=1||victim[4]!=t[4])return v;
        v.seat=player_slot(victim);v.zombie=true;t=victim;
    }else if(t[2]==1)v.seat=player_slot(t);
    if(v.seat<0||v.seat>=4||!occupied(v.seat))return {};
    v.character=*(int*)(t+0x148);auto c=person(v.character);
    if(!c||controlled(v.seat)!=v.character||*(int*)(c+320)<=0)return {};
    v.epoch=field_epoch();
    if(v.zombie)return v;
    scene();bind(v.seat,v.character);v.before=inventory(c);
    auto &list=nearby[v.seat];list.n=0;
    for(int id=1;id<=drmission::Capacity;id++){
        auto a=mission::thing(id);
        if(field(a,0)!=id||a[2]!=3||a[3]>2||a[4]!=t[4])continue;
        float dx=*(float*)(a+0x2c)-*(float*)(t+0x2c),dy=*(float*)(a+0x30)-*(float*)(t+0x30);
        if(!(dx*dx+dy*dy<=48.f*48.f))continue;
        auto gen=generation(id);
        if(!a[3])sample_prop(id,a,field(t,0x52)==id);
        if(a[0xe0]||a[0x11]||field(a,0x25e)||objects[id].taken==gen)continue;
        unsigned kind=a[3]==2?field(a,0xdc):a[0xe8];
        if(!kind||(a[3]!=2&&kind>=8))continue;
        list.items[list.n++]={gen,*(int*)(a+0xe4),uint16_t(id),uint16_t(kind),a[3]};
    }
    return v;
}
static void after_actor(const drjournal::Observation &v){
    if(v.seat<0||!in_field()||v.epoch!=field_epoch()||controlled(v.seat)!=v.character)return;
    if(v.zombie){if(lives[v.seat].id==v.character)died(v.seat,4);return;}
    auto c=person(v.character);auto hero=actor(v.seat);
    if(!hero||!c||*(int*)(c+320)<=0)return;
    auto &list=nearby[v.seat];if(!list.n)return;
    drjournal::Gains gains{v.before,inventory(c)};
    for(int k=0;k<list.n;k++){
        auto p=list.items[k];auto a=mission::thing(p.id);
        if(generation(p.id)!=p.gen||objects[p.id].taken==p.gen)continue;
        bool same=field(a,0)==p.id&&a[2]==3&&a[3]==p.sub;
        bool consumed=false;
        if(!p.sub){
            if(!same)continue;
            consumed=sample_prop(p.id,a,field(hero,0x52)==p.id);
        }else consumed=!same||a[0xe0]||(p.sub==1&&!a[0xe8]);
        if(!consumed)continue;
        if(!(p.sub==2?gains.weapon(p.kind):gains.take(p.kind,p.amount)))continue;
        objects[p.id].taken=p.gen;if(book.score[v.seat].items!=UINT32_MAX)++book.score[v.seat].items;
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS")){
            char line[100];snprintf(line,sizeof(line),"journal QA item seat=%d sub=%d total=%u",
                v.seat+1,p.sub,book.score[v.seat].items);log_line(line);
        }
#endif
    }
}
static void score(){
    const bool moving=solo()?(state()==0x4d1364||state()==0x4d1374):host_road_state()==RoadDriving;
    const bool driving=moving&&*(int*)0xa102f8!=0&&*(float*)0xa10308>0;
    auto &motion=solo()?local_team.road:road_motion_sent;
    if(solo()&&driving){
        float trip=*(float*)0x79db70;auto now=GetTickCount64();
        if(trip>=-10000000.f&&trip<=10000000.f){
            if(drroad::new_trip(motion,trip,now-local_team.motion_at)&&!++motion.generation)++motion.generation;
            motion.trip=trip;local_team.motion_at=now;
        }
    }
    for(int i=0;i<4;i++){
        auto &s=book.score[i];int id=controlled(i);
        if(!occupied(i)){s.alive=0;lives[i]={};roads[i].moving=false;continue;}
        if(!s.name[0])portable_text(s.name,sizeof(s.name),solo()?"You":persona(seats[i].id));
        if(mission::alive_on_team(id)){bind(i,id);remember_actor(i,person(id));}else s.alive=0;
        roads[i].advance(motion.generation,motion.trip,driving&&s.alive);
        s.travel=uint32_t(std::min(roads[i].total,4294967295.));
    }
}
static void tick(){
    if(playing&&!party_active)reset();
    if(opened&&!on_road())close_book();
    if(!lobby_id&&!solo())return;
    if(party_active&&!playing){
        playing=true;area=0;
        for(auto &l:lives)l={};
        for(auto &r:roads)r={};
        if(authority()){book.final=0;for(auto &s:book.score)s={};campaign::restore();}
    }
    if(solo()){
        local_roster(GetTickCount64());
        if(in_field()&&state()==0x4d1400)world();
    }
    // A host playing alone also uses native choices, with no vote snapshot.
    if(solo()||(hosting&&playing&&!seats[1].id&&!seats[2].id&&!seats[3].id&&!eventvote::ballot.id))
        local_event();
    // Direct trading camp visits can enter the map without a ballot.
    if(playing&&stop_hint&&drstories::entries[stop_hint-1].area&&in_field()&&!eventvote::modal())
        standalone_story("");
    if(hosting&&playing&&campaign::share&&run_announced){
        for(auto &peer:peers)if(peer.session.phase==drnet::Phase::Ready)replay(peer);
        campaign::share=false;
    }
    if(run_ending&&!ended&&party_active&&(authority()||book.final)){
        if(authority()){
            on_death();
            // Refresh names, distance, life state and the last occupied look
            // before freezing the same final snapshot for every seat.
            score();
#ifdef DRTC_ROAD_BENCH
            if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_AWARD_OUTCOME")){
                for(int i=0;i<4;i++)if(seats[i].id){
                    auto &s=book.score[i];
                    if(!cast.member[i].name[0])cast.member[i].remember(seats[i].character);
                    s.alive=i!=1;s.deaths=i==1;
                }
                book.score[0].kills=19;book.score[1].items=12;book.score[2].gifts=2;
            }
#endif
            book.final=1;
        }
        close_book();ended=final_report=true;start_awards();
    }
#ifdef DRTC_ROAD_BENCH
    if(playing&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS")){
        static uint64_t start;
        if(!start)start=GetTickCount64();
        if(GetTickCount64()-start>33500&&!opened){
            opened=true;tab=2;
            char l[100];snprintf(l,sizeof(l),"journal QA totals P1=%u P2=%u road=%u",
                book.score[0].items,book.score[1].items,book.score[1].travel);log_line(l);
        }
    }
    if(hosting&&playing&&count>=2&&!campaign::loaded&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_RESTART")){
        static bool verified;
        if(!verified){
            verified=true;
            char ref[96]{};save_campaign(ref,sizeof(ref));load_campaign(ref);
            if(campaign::loaded&&campaign::copy.count&&
               !memcmp(campaign::copy.score,book.score,sizeof(book.score))&&
               !memcmp(&campaign::copy.cast,&cast,sizeof(cast))){
                log_line("journal QA campaign checkpoint verified");
            }
            campaign::clear();
        }
    }
    if(playing&&!hosting&&incoming.complete()&&!hold_since&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_RESTART")){
        opened=true;tab=0;
    }
    if(playing&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_NOTEBOOK")){
        static uint64_t since;
        if(!since)since=GetTickCount64();
        auto elapsed=GetTickCount64()-since;
        if(elapsed>1200){opened=true;tab=elapsed<6500?1:elapsed<11500?2:0;}
        static bool demo;
        if(!demo&&elapsed>27000&&getenv("DRTC_TEST_AWARDS")){
            demo=true;start_awards();
        }
    }
#endif
#ifdef DRTC_ROAD_BENCH
    if(playing&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_COMBAT")){
        static drjournal::Score last[4]{};
        for(int i=0;i<4;i++){
            auto &s=book.score[i];
            if(s.kills==last[i].kills&&s.deaths==last[i].deaths&&s.revives==last[i].revives)continue;
            last[i]=s;
            char line[100];snprintf(line,sizeof(line),"journal QA seat=%d kills=%u deaths=%u rev=%u cause=%u",
                i+1,s.kills,s.deaths,s.revives,s.outcome);log_line(line);
        }
    }
#endif
    if(!authority())return;
    auto now=GetTickCount64();if(now<sampled&&!hold_since&&!run_ending)return;sampled=now+120;
    if(settling){
        if(now>settle_until||in_field()||hold_since||ended||!eventvote::modal())settling=0;
        else for(int i=0;i<count;i++)if(pages[i].id==settling){measured(pages[i].result,false);break;}
    }
    book.checked=1;book.waiting=uint8_t(waiting_seats);
    book.dry=book.loading=book.menus=0;
    memset(book.trading,0,sizeof(book.trading));
    field_ui::sample();
    for(int i=1;i<4;i++)if(peers[i-1].session.phase==drnet::Phase::Ready){
        book.checked|=1<<i;
        if(mission::active&&!peers[i-1].has_view)book.loading|=1<<i;
    }
    if(playing&&!hold_since){
        if(in_field()){
            if(lobby_id&&mission::panel::freeze())book.menus=mission::panel::view.opened;
            for(int i=0;i<4;i++){
                if(mission::dry_gun(actor(i)))book.dry|=1<<i;
                if(solo()){
                    if(!i&&local_team.talk_until&&local_team.dialogue&&now<=local_team.talk_until){
                        portable_text(book.trading[0],32,local_team.title[0]?local_team.title:"Trader");
                        local_team.talk_until=now+200;
                    }
                    continue;
                }
                unsigned k=npcdlg::table.seat_slot[i];
                if(k<drnpc::MaxSessions&&npcdlg::table.slots[k].active){
                    auto title=npcdlg::host_slots[k].open.title;
                    portable_text(book.trading[i],32,title[0]?title:"Trader");
                }
            }
        }else if(host_road_state()==RoadPaused)book.menus=1<<road_pauser;
        else road_pauser=0;
        for(int i=0;i<8;i++){
            auto &s=book.sheet[i];s={};s.id=mission::crew[i].id;if(!s.id)continue;
            auto c=(int8_t*)FN(0x428ae0,uint8_t*,int)(s.id);
            for(int k=0;k<13;k++)s.stats[k]=int8_t(std::clamp(int(c[457+k])+c[470+k]+c[483+k],-64,99));
        }
        if(!ended){on_death();score();}
    }
    if(!hosting)return;
    for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready){
        if(memcmp(&p.last_book,&book,sizeof(book))){
            if(book.final&&!p.last_book.final&&!send_packet(p,Type::Cast,&cast,sizeof(cast)))continue;
            auto snapshot=book;
            field_ui::stamp(snapshot,now);
            if(!send_packet(p,Type::Journal,&snapshot,sizeof(snapshot)))continue;
            p.last_book=book;
        }
        send_history(p,now);
    }
}

static constexpr unsigned navy=0x202637,paper=0xffedbe,ink=0xd99b2b,ringShadow=0x382b2b,red=0xa03b32,teal=0x216560,gold=0xffc554;
static void rect(float x,float y,float w,float h,unsigned color,float alpha=1.f){
    const int base=*(int*)0x86c88c;
    if(base<=0||base+63>=mission::sprites())return;
    FN(0x409c60,void,double)(0);
    eventvote::dice::solid=base+63;
    eventvote::dice::rect(x,y,w,h,((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f,alpha);
}
static void text(const char *s,float x,float y,float scale,unsigned color,bool shadow=false,float alpha=1.f){
    float rgb[]={((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f};
    start_countdown::text_at(s,x,y,scale/card_text_factor(),rgb,shadow?scale*.7f:0.f,alpha);
}
static void badge(float x,float y,float u,bool ok){
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    u=std::max(u,1.f);
    rect(x-6*u,y-6*u,13*u,13*u,navy);
    for(int i=0;i<8;i++){
        if(ok)rect(x+(i-4)*u,y+(i<3?i:6-i)*u,2*u,2*u,0x82f7ad);
        else for(int j:{i,7-i})rect(x+(i-4)*u,y+(j-4)*u,2*u,2*u,0xff7560);
    }
    memcpy((void*)0x4d10c0,saved,96);
}
static void head(int seat,float x,float y,float u){
    if(seat<0||seat>3||!party_active||!book.epoch)return;
    auto time=GetTickCount64();
    if(book.trading[seat][0]){
        y=std::max(y,61*u);
        x=std::clamp(x,60*u,std::max(60*u,FN(0x404e00,float,void)()-60*u));
        const char *dots=&"..."[2-(time/340)%3];
        text(dots,x,y-41*u,u*1.25f,0xffffff,true);
        char who[28];snprintf(who,sizeof(who),"P%d %.19s",seat+1,book.trading[seat]);
        text(who,x,y-49*u,u*.74f,gold,true);
    }else if((book.dry&(1<<seat))&&(solo()||int(seat)!=local_slot()))
        text("OUT OF AMMO",x,std::max(y-34*u,12*u),u*.83f,time/380%2?0xffea38:0xffb921,true);
}
static void marker(float x,float y,float u){
    y-=17*u;
    if(x<0||y<0||x>=FN(0x404e00,float,void)()||y>=FN(0x404e20,float,void)())return;
    badge(x,y,u*.62f,true);
#ifdef DRTC_ROAD_BENCH
    static bool seen;
    if(!seen&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FINDS")){
        log_line(hosting?"journal QA host check":"journal QA guest check");seen=true;
    }
#endif
}
static void marks(int room,float x,float y,float u){
    if(!authority()||area!=field_epoch())return;
    for(int id=1;id<=drmission::Capacity;id++)if(checked(id,generation(id))){
        auto t=mission::thing(id);
        if(field(t,0)!=id||t[2]!=3||t[3]||t[4]!=room||field(t,0x202)||
           drmission::hidden_prop(t[0x13],*(float*)(t+0xcc)))continue;
        marker(x+*(float*)(t+0x2c)*u,y+*(float*)(t+0x30)*u,u);
    }
}
static void waiting(char *out,size_t cap,unsigned mask){
    snprintf(out,cap,"Waiting for ");
    for(int i=0;i<4;i++)if(mask&(1u<<i)){
        char name[14];portable_text(name,sizeof(name),persona(seats[i].id));
        size_t n=strlen(out);
        if(n<cap)snprintf(out+n,cap-n,"%s%s",n>12?", ":"",name);
    }
    if(strlen(out)==12)snprintf(out,cap,"Waiting for the party");
}
static void banner(float w,float u){
    using namespace eventvote;
    unsigned mask=room_loading?1:book.loading|book.menus;
    if(vote_showing()&&!dice::roll.id){
        auto &o=hosting?host_prompt:prompt;
        mask=o.mode==drvote::Host?1:o.members;
        if(o.mode==drvote::Timed&&eventvote::marks.id==o.id){
            mask=eventvote::marks.voters;
            for(int i=0;i<4;i++)if(eventvote::marks.picks[i]>=0)mask&=~(1<<i);
        }
    }
    if(!mask||hold_since||run_ending)return;
    char line[96];waiting(line,sizeof(line),mask);
    float scale=std::min(.78f,155.f/(6.f*strlen(line)));
    float half=std::min(81.f,4.f+strlen(line)*scale*3.f);
    rect(w*.42f-half*u,0,2*half*u,9*u,navy,.95f);
    text(line,w*.42f,4.5f*u,u*scale,gold);
}
struct Layout {
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    float u,x,y;
    explicit Layout(float scale=1.f):u(scale*std::min(w/330.f,h/205.f)),x((w-306*u)*.5f),y((h-178*u)*.5f){}
    void box(float a,float b,float c,float d,unsigned color,float alpha=1.f){
        rect(x+a*u,y+b*u,c*u,d*u,color,alpha);
    }
    void line(const char *s,float a,float b,float size=1.f,unsigned color=ink,float alpha=1.f){
        // Use the plain sign font for both passes. Menu labels add their own
        // shadow and apply the menu slider. Snap once so the two masks align.
        const float px=std::round(x+a*u),py=std::round(y+b*u);
        const float offset=std::max(1.f,std::round(u*.36f));
        auto layer=[&](float shift,unsigned rgb){
            mission::set_position(px+shift,py+shift,size*u);
            FN(0x409d20,void,float,float,float,float)(((rgb>>16)&255)/255.f,
                ((rgb>>8)&255)/255.f,(rgb&255)/255.f,alpha);
            FN(0x474bb0,void,const char*,int)(s,1);
        };
        layer(offset,0x000000);
        layer(0,color);
    }
};
// In-game menus use the same fill, bevel and player colors as the title
// and lobby. Keep this separate from the notebook's paper and ink palette.
namespace menu {
constexpr unsigned white=0xffffff,cyan=0x48daff,yellow=0xffec15,black=0x000000,blue=0x08153b;
static unsigned player(int i){
    if(i<0||i>=4)return yellow;
    float rgb[4]{};FN(0x4319c0,void,float*,int)(rgb,i);
    unsigned color=0;
    for(int k=0;k<3;k++)color=(color<<8)|unsigned(std::clamp(rgb[k]*255.f+.5f,0.f,255.f));
    return color;
}
static void frame(Layout &l,float x,float y,float w,float h,int seat=-1){
    const int old=frame_seat;
    frame_seat=seat;
    title_run::frame(l.x+(x+w*.5f)*l.u,l.y+(y+h*.5f)*l.u,w*l.u,h*l.u);
    frame_seat=old;
}
static void button(Layout &l,float x,float y,float w,float h,int seat=-1){
    // Standalone gameplay draws must not read the title screen's control tree.
    constexpr int fill=0x80;
    l.box(x+1,y+1,w-2,h-2,blue);
    if(fill<mission::sprites()){
        auto sprite=*(const uint8_t**)0x86ca3c+32*fill;
        int sw=*(const int16_t*)(sprite+4),sh=*(const int16_t*)(sprite+6);
        if(sw>0&&sh>0){
            mission::set_position(l.x+(x+w*.5f)*l.u,l.y+(y+h*.5f)*l.u,1.);
            FN(0x409d00,void,double)((w-2)*l.u/sw);
            FN(0x409d10,void,double)((h-2)*l.u/sh);
            if(seat>=0)FN(0x409d20,void,float,float,float,float)(.05f,.42f,.82f,1.f);
            else FN(0x409d20,void,float,float,float,float)(0.f,.25f,.5f,1.f);
            mission::draw_sprite(fill,0);
        }
    }
    frame(l,x,y,w,h,seat);
}
static void panel(Layout &l,float x,float y,float w,float h){
    l.box(x,y,w,h,black,.83f);
    frame(l,x,y,w,h);
}
static void cursor(Layout &l,float x,float y,int sx,int sy,unsigned color){
    // Mirrored tips leave the lettering and the icon visible.
    unsigned shadow=(color>>1)&0x7f7f7f;
    for(int i=0;i<4;i++){
        l.box(x+sx*i-1,y-1,3,3,black);
        l.box(x-1,y+sy*i-1,3,3,black);
    }
    for(int i=0;i<4;i++){
        unsigned c=i==0?white:i==3?shadow:color;
        l.box(x+sx*i,y,1,1,c);
        l.box(x,y+sy*i,1,1,c);
    }
    l.box(x+sx,y+sy,1,1,color);
}
static void focus(Layout &l,float x,float y,float w,float h,unsigned color){
    int d=int(GetTickCount64()/240%2);
    for(int dx:{-1,1})for(int dy:{-1,1})
        cursor(l,x+(dx>0?w-2:0)+dx*d,y+(dy>0?h-2:0)+dy*d,-dx,-dy,color);
}
static bool head(Layout &l,int seat,float x,float y,float scale){
    if(seat<0||seat>=4)return false;
    for(auto &v:mission::crew)if(v.id&&v.owner==seat+1){
        auto model=mission::crew_look(v);
        if(v.pet){
            if(!mission::pet_valid(v.pet,v.pet_body))return false;
            title_run::Member pet;pet.pet=v.pet;pet.look.body=v.pet_body;
            title_run::portrait(pet,l.x+x*l.u,l.y+(y+10*scale)*l.u,scale*l.u*.74f);
        }else{
            if(!model.name[0]||!engine_valid(model))return false;
            draw_head(model,seat,l.x+x*l.u,l.y+y*l.u,l.u*scale);
        }
        return true;
    }
    return false;
}
}
#include "awards_game.h"
#include "field_game.h"
static int max_scroll;
static drnotebook::Sheet sheet(){return {tab,index,member_index,scroll};}
static void changed(drnotebook::Sheet before,int direction){
    if(before.tab==tab&&before.page==index&&before.member==member_index)return;
    motion={GetTickCount64(),direction,before};
    max_scroll=0;
}
static void show_tab(int next){
    auto before=sheet();
    tab=next;
    changed(before,next>before.tab?1:-1);
}
static void page_move(int dir){
    auto before=sheet();
    if(tab==0&&count){
        index=std::clamp(index+dir,0,count-1);
        if(index!=before.page)scroll=0;
    }
    if(tab==1)for(int k=0;k<8;k++){
        member_index=(member_index+dir+8)%8;
        if(mission::crew[member_index].id)break;
    }
    changed(before,dir);
}
static void turn(int dir){
    if(tab||!max_scroll||(dir>0&&scroll==max_scroll)||(dir<0&&!scroll))page_move(dir);
    else scroll=std::clamp(scroll+dir*3,0,max_scroll);
}
static void toggle_book(){
    opened=!opened;
    motion={};
    if(opened)motion.start=GetTickCount64();
}
static bool input(uint32_t type,uint32_t scan,uint8_t *e){
    if(!party_active||hold_since||(!lobby_id&&!solo()))return false;
    const bool road=on_road();
    if(!road)close_book();
    bool click=type==0x401&&e[16]==1;
    const bool key=type==0x300&&!e[13];
    if(reveal){
        if(key&&scan==41)reveal=0;
        else if(click||(key&&scan==40)){
            auto now=GetTickCount64();reveal=now-((now-reveal)/3400+1)*3400;
        }
        return type==0x300||type==0x401;
    }
    if(final_report){
        if(key&&scan==21)start_awards();
        if(key&&(scan==41||scan==40))final_report=false;
        if(click){
            Layout l;int x,y;memcpy(&x,e+20,4);memcpy(&y,e+24,4);
            const float a=(x-l.x)/l.u,b=(y-l.y)/l.u;
            if(a<0||a>306||b<0||b>178||(a>284&&b<25)||b>150)final_report=false;
        }
        return type==0x300||type==0x401||type==0x403;
    }
    if(!road)return field_ui::input(type,scan,e);
    if(key&&scan==13){toggle_book();return true;}
    if(click){
        Layout l;int x,y;memcpy(&x,e+20,4);memcpy(&y,e+24,4);
        if(!opened){
            if(!drnotebook::Button(l.w,l.h,*(float*)0x4d14ac).hit(x,y))return false;
            toggle_book();
        }else{
            float a=(x-l.x)/l.u,b=(y-l.y)/l.u;
            if(a<0||a>306||b<0||b>178)close_book();
            else if(b<25){if(a>284)close_book();else show_tab(std::clamp(int((a-8)/92),0,2));}
            else if(b>150)page_move(a<153?-1:1);
        }
        return true;
    }
    if(!opened)return false;
    if(type==0x403){int wheel;memcpy(&wheel,e+20,4);if(wheel)turn(wheel<0?1:-1);return true;}
    if(type==0x300){
        if(scan==41)close_book();
        else if(scan==43&&!e[13])show_tab((tab+1)%3);
        else if(scan>=30&&scan<=32)show_tab(scan-30);
        else if(scan==79||scan==80)page_move(scan==79?1:-1);
        else if(scan==75||scan==78||scan==81||scan==82)turn(scan==81||scan==78?1:-1);
        return true;
    }
    return type==0x401;
}
static void events(Layout &l,drnotebook::Sheet view,bool current){
    if(!count){l.line("No road events yet",159,86,1.1f);return;}
    auto &p=pages[view.page];
    l.line(p.title,159,40,1.f,red);
    std::vector<std::string> lines;
    auto wrap=[&](const char *s){
        while(*s){
            int n=0,space=0;
            while(s[n]&&s[n]!='\n'&&n<46){if(s[n]==' ')space=n;++n;}
            if(n==46&&s[n]&&s[n]!='\n'&&space)n=space;
            lines.emplace_back(s,size_t(n));s+=n;
            if(*s=='\n')++s;else while(*s==' ')++s;
        }
    };
    const bool outcome=drnotes::outcome_page(p);
    if(outcome){wrap(p.result.choice);lines.emplace_back();}
    const int storyStart=int(lines.size());
    wrap(p.text);
    const int storyEnd=int(lines.size());
    if(!outcome)wrap(p.result.choice);
    wrap(p.result.changes);
    const int limit=std::max(0,int(lines.size())-8);
    const int offset=std::min(view.offset,limit);
    if(current){scroll=offset;max_scroll=limit;}
    for(int k=0;k<8&&k+offset<int(lines.size());k++)
        l.line(lines[k+offset].c_str(),159,57+12*k,.91f,k+offset>=storyStart&&k+offset<storyEnd?ink:teal);
    if(limit){l.box(296,52,2,92,0xd4be8a);l.box(295,52+offset*77.f/limit,4,15,red);}
}
static void crew(Layout &l,int member){
    auto &v=mission::crew[member];
    if(!v.id){l.line("Waiting for the roster",159,86);return;}
    auto who=mission::crew_look(v);
    char line[112];snprintf(line,sizeof(line),"%.24s    /    HP %u",who.name,v.health);
    l.line(line,159,39,1.1f,red);
    snprintf(line,sizeof(line),"%.21s   /   %.21s",who.perk[0]?who.perk:"No perk",who.trait[0]?who.trait:"No trait");
    l.line(line,159,53,.85f,teal);
    auto &s=book.sheet[member];
    const char *labels[]={"Morale","Attitude","Composure","Charm","Wits","Loyalty","Medical","Mechanical","Shooting","Strength","Dexterity","Fitness","Vitality"};
    for(int i=0;i<13;i++){
        int k=i==0?0:i<8?i+5:i-7;
        snprintf(line,sizeof(line),"%s   %d",labels[k],int(v.id==s.id?s.stats[k]:v.stats[k]));
        l.line(line,i<7?91:223,69+(i%7)*12,.91f);
    }
}
static void footer(Layout &l){
    if(!tab){
        if(!count)return;
        char pos[80];snprintf(pos,sizeof(pos),"<  NEWER       %02d / %02d       OLDER  >",index+1,count);
        l.line(pos,159,164,.83f,paper);
    }else if(tab==1){
        auto &v=mission::crew[member_index];
        if(v.owner&&v.owner<=4&&book.trading[v.owner-1][0]){
            char line[64];snprintf(line,sizeof(line),"<   P%u at %.26s   >",v.owner,book.trading[v.owner-1]);
            l.line(line,159,164,.84f,gold);
        }else l.line("<   PREV       PARTY MEMBER       NEXT   >",159,164,.84f,paper);
    }else l.line("RUN REPORT",159,164,.85f,paper);
}
static void scores(Layout &l){
    const int col[]={53,105,137,167,204,259};
    const char *labels[]={"PLAYER","KILLS","FINDS","REV","ROAD PX","LAST LOSS"};
    for(int i=0;i<6;i++)l.line(labels[i],col[i],38,.76f,red);
    const char *cause[]={"","In field","Road event","Burning","Zombie","Event"};
    for(int i=0;i<4;i++){
        auto &s=book.score[i];if(!s.name[0])continue;
        char line[48];int y=53+i*23;
        snprintf(line,sizeof(line),"P%d %.10s",i+1,s.name);l.line(line,col[0],y,.81f,teal);
        const char *status=s.alive?(book.final?"Survived":"Playing"):s.deaths?"Fallen":"Watching";
        if(s.deaths)snprintf(line,sizeof(line),"%s / %u lost",status,s.deaths);
        else snprintf(line,sizeof(line),"%s",status);
        l.line(line,col[0],y+8,.68f);
        uint32_t values[]={s.kills,s.items,s.revives,s.travel};
        for(int j=0;j<4;j++){
            snprintf(line,sizeof(line),"%u",values[j]);l.line(line,col[j+1],y+3,values[j]>=100000?.66f:.8f);
        }
        l.line(s.deaths?cause[s.outcome]:"-",col[5],y,.8f,s.deaths?red:ink);
        if(s.deaths){
            l.line(s.last,col[5],y+9,.67f);
        }
    }
    l.line("FINDS = pickups    /    REV = revivals",159,145,.72f,teal);
}
#include "notebook_game.h"
#ifdef DRTC_ROAD_BENCH
// Send the same down/up pair as SDL, through the game's normal event queue.
static void test_input(int button,int x=0,int y=0,int key=20){
    auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent");
    if(!push)return;
    for(int up=0;up<=1;up++){
        alignas(8) uint8_t e[56]{};
        uint32_t type=(button?0x401:0x300)+up;memcpy(e,&type,4);
        if(button){
            e[16]=uint8_t(button);e[17]=uint8_t(!up);e[18]=1;
            memcpy(e+20,&x,4);memcpy(e+24,&y,4);
        }else{e[12]=uint8_t(!up);e[16]=uint8_t(key);e[20]=key==20?'q':0;}
        if(push(e)!=1)log_line("journal QA SDL input failed");
    }
}
static void test_road_book(){
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_ROAD_BOOK")||!party_active)return;
    static bool resized;
    if(!resized&&getenv("DRTC_TEST_BOOK_SIZE")){
        auto lib=GetModuleHandleA("SDL2.dll");
        auto current=resolve<void*(__cdecl*)()>(lib,"SDL_GL_GetCurrentWindow");
        auto resize=resolve<void(__cdecl*)(void*,int,int)>(lib,"SDL_SetWindowSize");
        int width=atoi(getenv("DRTC_TEST_BOOK_SIZE"));
        if(current&&resize&&current()&&(width==1280||width==1920||width==2560)){
            resize(current(),width,width*9/16);
            resized=true;
            return;
        }
    }
    static uint64_t since;
    static int step;
    static bool checked_field,checked_vote;
    auto now=GetTickCount64();
    if(!on_road()){
        if(!step)since=0;
        const bool field=in_field()||state()==0x4d1400||town_session||mission::replica.shown.header.number;
        if((field&&!checked_field)||(vote_showing()&&!checked_vote)){
            if(field)checked_field=true;else checked_vote=true;
            uint8_t e[56]{};input(0x300,13,e);
            log_line(opened?"book QA unexpected open":field?"book QA field blocked":"book QA vote blocked");
        }
        return;
    }
    if(!count)return;
    if(!since)since=now;
    constexpr unsigned at[]={170,640,980,1310,1440,1840,1950,2010};
    if(step>=int(sizeof(at)/sizeof(*at))||now-since<at[step])return;
    Layout l;drnotebook::Button b(l.w,l.h,*(float*)0x4d14ac);
    if(!step){
        char msg[100];snprintf(msg,sizeof(msg),"book QA anchor %.0f %.0f scale %.2f",b.x,b.y,*(float*)0x4d14ac);
        log_line(msg);
    }
    char trace[128];snprintf(trace,sizeof(trace),"book QA step=%d open=%d tab=%d state=%x pages=%d %dx%d",step,opened,tab,state(),count,int(l.w),int(l.h));log_line(trace);
    if(opened!=(step!=0&&step!=4&&step!=6)||(opened&&tab!=(step==2?1:0)))
        log_line("book QA unexpected step");
    switch(step++){
        case 0:
            if(lobby_id&&!hosting)test_input(0,0,0,13);
            else test_input(1,int(b.x),int(b.y));
            break;
        case 1:test_input(0,0,0,31);break;
        case 2:test_input(0,0,0,30);break;
        case 3:case 4:test_input(0,0,0,13);break;
        case 5:test_input(0,0,0,41);break;
        case 6:test_input(1,int(b.x),int(b.y));break;
    }
}
static void test_solo(){
    if(!solo()||!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_SOLO_JOURNAL"))return;
    static uint64_t start=GetTickCount64(),due;
    static int phase;
    auto now=GetTickCount64();if(now<due)return;due=now+1000;
    int members=0;for(auto &v:mission::crew)members+=v.id!=0;
    char trace[230];snprintf(trace,sizeof(trace),
        "journal QA solo ms=%u field=%u roster=%d actor=%d mates=%d pages=%d result=%d tab=%d open=%d map=%d wheel=%d pin=%d give=%d dist=%u end=%u",
        unsigned(now-start),book.epoch,members,!!actor(0),!!actor(1),count,count&&!!pages[0].result.choice[0],
        tab,opened,field_ui::map,field_ui::wheel,book.atlas.calls[0],book.receipt[0],book.score[0].travel,run_ending);
    log_line(trace);
    if(!in_field()&&eventvote::modal()&&local_team.dialogue&&!run_ending&&now-start>2000&&now-start<9500){
        // Confirm a native choice as the host would, without a ballot.
        eventvote::num(0x13e8)=eventvote::num(0x13ec);
        eventvote::num(0x179c)=eventvote::num(0x17a4)=0;eventvote::num(0x17a0)=1;
    }
    if(!in_field()||state()!=0x4d1400||run_ending||phase>=18)return;
    if(getenv("DRTC_TEST_SOLO_SEARCH")&&actor(0)){
        auto inv=inventory(person(controlled(0)));
        char l[108];snprintf(l,sizeof(l),"journal QA supplies phase=%d bullets=%d finds=%u gifts=%u",phase,
            inv.supply[4],book.score[0].items,book.score[0].gifts);log_line(l);
    }
    auto key=[](int scan){test_input(0,0,0,scan);};
    switch(phase++){
    case 0:key(20);break;
    case 2:key(20);break;
    case 3:{Layout l;test_input(2,int(l.w*.32f),int(l.h*.64f));break;}
    case 4:key(16);break;
    case 6:key(16);break;
    case 7:
        if(actor(0)&&actor(1)&&actor(0)[4]==actor(1)[4]){
            // Place the test companion in reach before the AI walks away.
            memcpy(actor(1)+0x2c,actor(0)+0x2c,8);
            ((int*)(person(controlled(0))+0x288))[1]=2;
            field_ui::sample();key(10);key(30);
        }
        break;
    case 8:
        if(book.receipt[0]!=drjournal::Delivered||book.score[0].gifts!=1)
            log_line("journal QA solo handoff failed");
        if(getenv("DRTC_TEST_SOLO_GEAR")&&actor(0)&&actor(1)){
            memcpy(actor(1)+0x2c,actor(0)+0x2c,8);
            int k=mission::dry_gun(actor(1));
            if(k){
                int &reserve=((int*)(person(controlled(0))+0x288))[k];
                int &received=((int*)(person(controlled(1))+0x288))[k];
                reserve=9;
                if(mission::give_ammo(0,actor(0))&&reserve==6&&received==3&&!mission::give_ammo(0,actor(0)))
                    log_line("journal QA solo ammo confirmed");
            }
            field_ui::sample();key(10);key(32);
        }
        break;
    case 9:
        if(getenv("DRTC_TEST_SOLO_GEAR")&&book.receipt[0]==drjournal::Delivered)
            log_line("journal QA solo weapon confirmed");
        key(13);break;
    case 11:key(31);break;
    case 13:key(32);break;
    case 14:key(13);break;
    case 15:if(actor(1))key(43);break;
    case 17:if(actor(1))key(43);break;
    }
}
static void test_town(){
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_TEAM_TOWN")||!town_session)return;
    static uint64_t start=GetTickCount64();
    auto age=GetTickCount64()-start;
    static unsigned phase;
    if(phase>5||age<2500+phase*3000||(phase==5&&age<19500))return;
    Layout l;
    int me=local_slot();
    if(me<0||me>=4)return;
    const auto &a=book.atlas;
    char line[190];snprintf(line,sizeof(line),
        "journal QA town step=%u epoch=%u wheel=%d room=%d seat=%d pos=%d,%d,%u pins=%d,%d,%u / %d,%d,%u",
        phase,book.epoch,field_ui::wheel,field_ui::room,me,a.players[me].x,a.players[me].y,a.players[me].room,
        a.pins[0].x,a.pins[0].y,a.calls[0],a.pins[1].x,a.pins[1].y,a.calls[1]);log_line(line);
    if(field_ui::wheel!=(phase==1))log_line("journal QA wrong wheel state");
    if(phase>=3){
        for(int i=0;i<(lobby_id?2:1);i++){
            bool marked=a.calls[i]==drjournal::Here&&a.pins[i].room==a.players[i].room&&
                std::abs(a.pins[i].x-a.players[i].x)>20&&field_ui::alpha(i)>0;
            if(marked!=(phase<5))log_line("journal QA wrong town marker");
        }
    }
    if(phase<2)test_input(0);
    if(phase==2)test_input(2,int(l.w*(me?.68f:.32f)),int(l.h*.64f));
    ++phase;
}
#endif
static void draw(){
#ifdef DRTC_ROAD_BENCH
    test_solo();test_town();test_road_book();
#endif
    if(hold_since||console_captures())return;
    if(!lobby_id&&!solo())return;
    if(solo()&&state()==0x4d1400&&in_field()){
        const float scale=*(float*)0x4d14ac;
        const float x=FN(0x404e00,float,void)()*.5f-*(float*)0xa10340*scale;
        const float y=FN(0x404e20,float,void)()*.5f-*(float*)0xa10344*scale;
        int room=*(int*)0x9d6294;
        marks(room,x,y,scale);pins(room,x,y,scale);
        for(int i=0;i<4;i++){
            auto t=actor(i);
            if(t&&t[4]==room&&!field(t,0x54))head(i,x+*(float*)(t+0x2c)*scale,y+*(float*)(t+0x30)*scale,scale);
        }
    }
    if(!party_active){
        if(host_setting_up&&!hosting){
            uint8_t state[96];memcpy(state,(void*)0x4d10c0,96);
            char line[60];waiting(line,sizeof(line),1);
            float w=FN(0x404e00,float,void)();
            text(line,w*.5f,w*.024f,w/400.f,gold,true);
            memcpy((void*)0x4d10c0,state,96);FN(0x47c7d0,void,void)();
        }
        return;
    }
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    Layout l;float u=l.u,w=l.w;
#ifdef DRTC_ROAD_BENCH
    if(book.epoch&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CONTEXT_PING")){
        // The fixture supplies loose items. Aim at their observed floor
        // position, then exercise ordinary placement and snapshot delivery.
        static unsigned tested,serial;
        static uint64_t due;
        auto &a=book.atlas;
        if(hosting&&a.players[0].room&&GetTickCount64()>=due){
            for(int id=1;id<=drmission::Capacity;id++){
                auto t=mission::thing(id);
                if(field(t,0)!=id||t[2]!=3||t[4]+1!=a.players[0].room||t[0x11]||t[0xe0])continue;
                int expected=t[3]==2?drjournal::Weapon:t[3]!=1?0:t[0xe8]==1?drjournal::FoodPin:
                             t[0xe8]>=4&&t[0xe8]<=6?drjournal::AmmoPin:0;
                if(!expected||(tested&(1u<<expected)))continue;
                drjournal::Spot p{int16_t(std::round(*(float*)(t+0x2c))),int16_t(std::round(*(float*)(t+0x30))),a.players[0].room};
                drjournal::Signal request{book.epoch,p,drjournal::Here};
                if(!a.accepts(0,request))continue;
                field_ui::place(0,request,GetTickCount64());
                if(a.calls[0]!=expected)log_line("journal QA wrong context");
                tested|=1u<<expected;due=GetTickCount64()+2700;break;
            }
        }
        if(serial!=book.serial[0]){
            serial=book.serial[0];
            char line[80];snprintf(line,sizeof(line),"journal QA pin %u %s",serial,drjournal::label(a.calls[0]));log_line(line);
        }
    }
    if(book.epoch&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TEAM_WATCH")){
        const int me=local_slot();
        if(me>=0&&me<4&&(hosting?!mission::survivor[me]:mission::replica.shown.header.spectator!=0)){
            int watch=hosting?mission::watched_survivor(me):int(mission::replica.shown.header.seat);
            const int alive=hosting?int(living_seats()):mission::remote_living;
            static uint64_t due;
            static int phase,first;
            if(!due){first=watch;due=GetTickCount64()+1500;}
            if(phase<3&&GetTickCount64()>=due){
                char line[90];snprintf(line,sizeof(line),"journal QA camera step=%d P%d living=%d",phase,watch<4?watch+1:0,alive);log_line(line);
                if(alive>0&&(watch>=4||!(alive&(1<<watch))))log_line("journal QA camera invalid seat");
                if(phase==1&&watch==first&&alive>0&&(alive&(alive-1)))log_line("journal QA camera unchanged");
                if(phase==2&&watch!=first&&first<4&&(alive&(1<<first)))log_line("journal QA camera did not return");
                if(phase<2)test_input(phase?3:1);
                ++phase;due=GetTickCount64()+4000;
            }
        }
    }
    if(book.epoch&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TEAM_GIVE")){
        static uint64_t start;
        if(!start)start=GetTickCount64();
        auto age=GetTickCount64()-start;
        static int step;
        if(hosting&&mission::survivor[0]&&mission::survivor[1]){
            auto a=person(mission::character[0]),b=person(mission::character[1]);
            if(a&&b&&!step){
                ((int*)(b+0x288))[1]=3;((int*)(b+0x288))[3]=2;
                step=1;
            }
            if(a&&b&&book.score[1].gifts&&step<=int(book.score[1].gifts)){
                char line[100];snprintf(line,sizeof(line),"journal QA gifts=%u food=%d meds=%d",book.score[1].gifts,
                    ((int*)(b+0x288))[1],((int*)(b+0x288))[3]);log_line(line);++step;
            }
        }
        if(!hosting&&local_slot()==1){
            uint8_t ev[32]{};
            if(step==0&&age>900&&book.atlas.players[1].room){
                field_ui::anchor=book.atlas.players[1];field_ui::send_call(drjournal::Here);++step;
            }
            if(step==1&&age>2000&&field_ui::nearest(1)==0){field_ui::input(0x300,10,ev);++step;}
            if(step==2&&age>3900){field_ui::input(0x300,30,ev);++step;}
            if(step==3&&age>5400){field_ui::input(0x300,10,ev);field_ui::input(0x300,31,ev);++step;}
            if(step==4&&age>6900){
                auto &v=mission::panel::view;
                for(int k=0;k<3;k++)if(v.weapons[1][k]&&!(v.bound[1]&(1<<k))){
                    field_ui::input(0x300,10,ev);field_ui::input(0x300,32+k,ev);break;
                }
                ++step;
            }
        }
        static bool faded;
        float alpha=field_ui::alpha(1);
        if(!faded&&alpha>.1f&&alpha<.9f){faded=true;log_line("journal QA fading");}
    }
    if(book.epoch&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SIGNALS")){
        static uint64_t since;
        static bool sent;
        if(!since)since=GetTickCount64();
        auto age=GetTickCount64()-since;
        if(!hosting&&!sent&&age>3000&&local_slot()>0&&book.atlas.players[local_slot()].room){
            field_ui::send_call(drjournal::Help);sent=true;
        }
        static int phase;
        if(age>8500&&phase==0){
            field_ui::wheel=true;
            const float r=field_ui::wheel_scale*u;
            field_ui::highlighted=hosting?field_ui::sector(int(w*.5f),int(l.h*.5f-67*r)):
                field_ui::sector(int(w*.5f-40*r),int(l.h*.5f-54*r));
            phase=1;
        }
        // Exercise mouse and number key input. Log only display IDs in the snapshot.
        static uint64_t due;
        if(phase>=1&&phase<=8&&age>13000&&age>=due){
            uint8_t event[32]{};
            if(phase!=1)field_ui::input(0x300,20,event);
            if(hosting){
                // Click close to the inner edge, inside the old dead zone.
                int x=int(w*.5f),y=int(l.h*.5f-50*field_ui::wheel_scale*u);
                memcpy(event+20,&x,4);memcpy(event+24,&y,4);event[16]=1;
                field_ui::input(0x401,0,event);
            }else field_ui::input(0x300,39,event);
            due=age+1450;++phase;
        }
        static uint8_t prior[4];
        for(int i=0;i<4;i++){
            auto id=book.atlas.calls[i];
            if(id>=drjournal::FirstGreeting&&id!=prior[i]){
                char line[96];snprintf(line,sizeof(line),"journal QA phrase seat=%d id=%u wheel=%d",i+1,id,field_ui::wheel);
                log_line(line);
            }
            prior[i]=id;
        }
        if(age>26500&&phase==9){field_ui::map=true;++phase;}
        if(age>=31000)field_ui::map=false;
        static bool logged;
        if(!logged&&book.atlas.calls[1]==drjournal::Help){log_line("journal QA signal P2");logged=true;}
    }
#endif
    const bool road=on_road();
    if(!road)close_book();
    if(!award_screen()&&!field_ui::draw(l)){
        if(final_report){
            l.box(0,0,306,178,navy);l.box(4,25,298,128,paper);
            l.line("RUN REPORT",153,14,1.f,paper);l.line("X",293,14,1.f,gold);
            scores(l);l.line("R  REPLAY AWARDS     /     ESC  CLOSE",153,164,.85f,paper);
        }else if(opened)draw_book(l);
        else{
            banner(w,u);
            if(road)notebook_icon(l);
        }
    }
    memcpy((void*)0x4d10c0,saved,96);FN(0x47c7d0,void,void)();
}
}
