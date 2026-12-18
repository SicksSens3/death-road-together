#pragma once
#include <stdint.h>
#include <cmath>
#include <stddef.h>
#include "party.h"
#include "call_lines.h"
#include <stdio.h>
#include <string.h>
namespace drjournal {
// Values displayed by the notebook never drive simulation or profile writes.
inline bool plain(const char *s,unsigned n){
    for(unsigned i=0;i<n;i++){
        if(!s[i])return true;
        if(s[i]<32||s[i]>126||s[i]=='$')return false;
    }
    return false;
}
inline unsigned share(int reserve){
    return reserve>0?1u+(unsigned(reserve)-1)/4:0;
}
inline bool current(uint64_t stamp,uint64_t now,unsigned limit){
    return stamp&&stamp<=now&&limit>=120&&limit<=300&&now-stamp<=limit;
}
#pragma pack(push,1)
// The final lineup contains only names and cosmetic fields, never gear,
// character stats or profile state. The host keeps the last occupied role.
struct Avatar {
    using Model=drnet::Character;
    char name[40];
    uint8_t art[offsetof(Model,rare)-offsetof(Model,female)],pet;
    void remember(const Model &look,uint8_t bank=0){
        memcpy(name,look.name,sizeof(name));
        memcpy(art,&look.female,sizeof(art));pet=bank;
    }
    Model model()const{
        Model look{};
        memcpy(look.name,name,sizeof(name));
        memcpy(&look.female,art,sizeof(art));
        if(look.special)look.rare=look.slots=look.health=1;
        return look;
    }
    bool valid()const{
        return pet<=drnet::MaxPetBank&&(!pet||name[0])&&drnet::valid_character(model());
    }
};
struct Cast {
    Avatar member[4];
    bool valid()const{
        for(auto &m:member)if(!m.valid())return false;
        return true;
    }
};
struct Score {
    uint32_t kills,items,revives,travel;
    uint16_t deaths;
    uint8_t outcome,alive;
    char last[16];
    char name[20];
    uint32_t gifts;
    uint8_t low;
    void observe_hp(int hp){
        if(hp>0&&hp<=255&&(!low||hp<low))low=uint8_t(hp);
    }
};
struct Sheet { uint8_t id;int8_t stats[13]; };
// P94. Display-only directions. Neither a seat nor a player identity comes from the sender.
// Pixel centers in the wheel's local grid. The renderer and hit test use
// the same boundaries, including the dividers and the cancel area.
inline int wedge(int x,int y){
    if(x< -91||x>=91||y< -91||y>=91)return 0;
    const float dx=x+.5f,dy=y+.5f,r=std::sqrt(dx*dx+dy*dy);
    if(r<43||r>=91)return 0;
    float i=std::atan2(dx,-dy)*1.59154943f;
    int nearest=int(std::round(i));
    if((.5f-std::abs(i-nearest))*r<1.55f)return 0;
    return 1+(nearest+10)%10;
}
struct Spot { int16_t x,y;uint8_t room; }; // one-based room, zero means absent
// Resolve only loose pickups. Closed containers must never reveal contents.
struct PingTarget {
    Spot point;
    uint8_t kind;
    float best;
    PingTarget(Spot clicked,bool exit):point(clicked),kind(exit?Exit:Here),best(14.f*14.f){}
    void consider(int room,float x,float y,unsigned sub,unsigned item,int amount){
        if(!point.room||room+1!=point.room||!(x>=-8192&&x<=8192&&y>=-8192&&y<=8192))return;
        const int found=sub==2&&item?Weapon:sub!=1||amount<=0?Quiet:
                        item==1?FoodPin:item>=4&&item<=6?AmmoPin:Quiet;
        if(!found)return;
        float dx=x-point.x,dy=y-point.y,d=dx*dx+dy*dy;
        if(d>=best)return;
        best=d;kind=uint8_t(found);
    }
};
struct Signal {
    uint32_t epoch;
    Spot point;
    uint8_t kind;
    bool valid()const{return epoch&&requestable(kind)&&point.room&&point.room<=200;}
};
constexpr unsigned PinMs=10000, SpeechMs=5000, FadeMs=2000;
inline unsigned duration(int id){return !id?0:on_player(id)?SpeechMs:PinMs;}
inline float opacity(int id,uint64_t left){
    if(!left||!id)return 0;
    if(on_player(id)||left>=FadeMs)return 1;
    const float t=float(left)/FadeMs;
    return t*t*(3-2*t);
}
enum Action : uint8_t { WatchPrev=1,WatchNext,GiveFood,GiveMeds,GiveFirst,GiveSecond,GiveThird };
enum Receipt : uint8_t { NoneGiven,Delivered,TooFar,Unavailable,Full };
struct TeamAction {
    uint32_t epoch,revision;
    uint8_t action,target;
    bool watching()const{return action==WatchPrev||action==WatchNext;}
    bool valid()const{
        if(!epoch)return false;
        if(watching())return !revision&&!target;
        return target<4&&action>=GiveFood&&action<=GiveThird&&
            (action<GiveFirst?!revision:revision!=0);
    }
};
inline int cycle(int current,unsigned alive,int dir){
    for(int n=1;n<=4;n++){
        int i=(current+n*dir+8)%4;
        if(alive&(1u<<i))return i;
    }
    return 4;
}
inline bool hand_one(int &from,int &to){
    if(&from==&to||from<=0||from>65535||to<0||to>=65535)return false;
    --from;++to;return true;
}
inline int free_slot(unsigned slots,const uint16_t *gear,unsigned bound){
    for(unsigned i=0;i<slots&&i<3;i++)if(!gear[i]&&!(bound&(1u<<i)))return int(i);
    return -1;
}
struct Atlas {
    Spot players[4],pins[4];
    uint8_t calls[4],visited[25];
    struct Link {uint8_t from,to;} links[32];
    bool seen(unsigned room)const{return room&&room<=200&&(visited[(room-1)/8]&(1u<<((room-1)%8)));}
    void move(unsigned seat,Spot next){
        if(seat>=4||next.room>200)return;
        const uint8_t prior=players[seat].room;
        players[seat]=next;
        if(!next.room)return;
        unsigned index=next.room-1;
        visited[index/8]|=uint8_t(1u<<(index%8));
        if(!prior||prior==next.room)return;
        for(auto e:links)if((e.from==prior&&e.to==next.room)||(e.from==next.room&&e.to==prior))return;
        memmove(links+1,links,sizeof(links)-sizeof(Link));
        links[0]={prior,next.room};
    }
    bool valid()const{
        for(int i=0;i<4;i++){
            if(players[i].room&&!seen(players[i].room))return false;
            if((calls[i]&&!displayable(calls[i]))||bool(calls[i])!=bool(pins[i].room)||(calls[i]&&!seen(pins[i].room)))return false;
        }
        for(auto e:links)if((e.from||e.to)&&(!seen(e.from)||!seen(e.to)||e.from==e.to))return false;
        return true;
    }
    bool accepts(int seat,const Signal &s)const{
        if(seat<0||seat>=4||!s.valid()||players[seat].room!=s.point.room)return false;
        int dx=int(s.point.x)-players[seat].x,dy=int(s.point.y)-players[seat].y;
        return dx>=-400&&dx<=400&&dy>=-300&&dy<=300;
    }
};
struct Snapshot {
    uint32_t epoch;
    uint8_t checked,waiting,menus,loading,dry;
    char trading[4][32];
    Sheet sheet[8];
    Score score[4];
    Atlas atlas;
    uint8_t final;
    // Relative lifetime is filled on send only. No timer-only traffic.
    uint16_t remaining[4];
    uint8_t receipt[4],serial[4];
    bool valid()const{
        for(int i=0;i<4;i++)if(remaining[i]>duration(atlas.calls[i])||receipt[i]>Full)return false;
        if(final>1||!atlas.valid())return false;
        if((checked|waiting|menus|loading|dry)>15)return false;
        for(auto &s:score)if(s.outcome>5||s.alive>1||!plain(s.name,sizeof(s.name))||!plain(s.last,sizeof(s.last)))return false;
        for(auto &s:trading)if(!plain(s,sizeof(s)))return false;
        for(auto &s:sheet)for(auto v:s.stats)if(v < -64||v>99)return false;
        return true;
    }
};
enum Prize { Slayer,Scavenger,Helper,Close,Survivor,Traveller,Fighter,Finder,Team };
inline Prize prize(const Score (&team)[4],int seat){
    auto &s=team[seat];
    bool kills=s.kills!=0,items=s.items!=0,gifts=s.gifts!=0,low=s.low!=0&&s.alive;
    for(auto &v:team)if(v.name[0]){
        kills&=v.kills<=s.kills;items&=v.items<=s.items;gifts&=v.gifts<=s.gifts;
        if(v.alive&&v.low&&v.low<s.low)low=false;
    }
    if(gifts)return Helper;
    if(kills)return Slayer;
    if(items)return Scavenger;
    if(low&&s.low==1)return Close;
    if(s.kills)return Fighter;
    if(s.items)return Finder;
    if(s.alive&&!s.deaths)return Survivor;
    return s.travel?Traveller:Team;
}
struct Result {
    uint32_t id;
    // Allow six supplies and a health change for each of eight crew.
    char choice[80],changes[320];
    void add(const char *part){
        const size_t used=strlen(changes);
        snprintf(changes+used,sizeof(changes)-used,"%s%s",used?" / ":"",part);
    }
    void supplies(const int *before,const int *after){
        static const char *const labels[]={"","food","fuel","meds","bullets","rifle ammo","shells"};
        for(int k=1;k<=6;k++){
            const auto delta=int64_t(after[k])-before[k];
            if(!delta||delta< -99999||delta>99999||before[k]<0||after[k]<0)continue;
            char part[32];snprintf(part,sizeof(part),"%+d %s",int(delta),labels[k]);add(part);
        }
    }
    bool valid()const{return id&&plain(choice,sizeof(choice))&&plain(changes,sizeof(changes));}
};
// P92. A returning guest can rebuild the display-only notebook from the
// host without saving text to a profile or sending a vote a second time.
constexpr unsigned PageLimit=32,TextLimit=5000,ChunkBytes=200;
struct HistoryChunk {
    uint32_t run;
    uint16_t offset,length;
    char title[40];
    Result result;
    char text[ChunkBytes];
    unsigned size()const{
        unsigned remaining=length>offset?length-offset:0;
        return remaining>ChunkBytes?ChunkBytes:remaining;
    }
    bool valid()const{
        if(!run||!length||length>=TextLimit||offset>=length||offset%ChunkBytes||
           !plain(title,sizeof(title))||!result.valid())return false;
        const unsigned n=size();
        for(unsigned i=0;i<n;i++)
            if(text[i]!='\n'&&(text[i]<32||text[i]>126||text[i]=='$'))return false;
        for(unsigned i=n;i<ChunkBytes;i++)if(text[i])return false;
        return true;
    }
};
#pragma pack(pop)

struct Page {
    uint32_t id;
    char title[40],text[TextLimit];
    Result result;
};
// Pin the next prompt ID rather than a slot. A live event might shift
// the entire list between two sends, or retire the oldest page.
struct Replay {
    uint32_t run,id;
    uint16_t offset;
    uint64_t due;
    void begin(uint32_t serial,const Page *pages,int count,uint32_t active){
        *this={};
        for(int i=0;i<count;i++)if(pages[i].id!=active){
            run=serial;id=pages[i].id;break;
        }
    }
    const Page *find(const Page *pages,int count)const{
        for(int i=0;i<count;i++)if(pages[i].id==id)return pages+i;
        return nullptr;
    }
    bool make(const Page &page,HistoryChunk &part)const{
        if(!run||!id||page.id!=id||page.result.id!=id)return false;
        part={};part.run=run;part.offset=offset;part.result=page.result;
        memcpy(part.title,page.title,sizeof(part.title));
        while(part.length<TextLimit&&page.text[part.length])++part.length;
        if(part.length>=TextLimit||part.offset>=part.length)return false;
        memcpy(part.text,page.text+offset,part.size());
        return part.valid();
    }
    void advance(const Page *pages,int count,const HistoryChunk &part){
        offset=uint16_t(offset+part.size());
        if(offset<part.length)return;
        const auto *current=find(pages,count);
        id=current&&current+1<pages+count?current[1].id:0;
        offset=0;
    }
};

struct Reader {
    Page page{};
    uint32_t serial=0;
    uint16_t length=0,used=0;
    bool accept(const HistoryChunk &part,uint32_t run){
        if(!part.valid()||part.run!=run)return false;
        if(!part.offset){
            page={};page.id=part.result.id;page.result=part.result;
            memcpy(page.title,part.title,sizeof(page.title));
            serial=run;length=part.length;used=0;
        }else if(serial!=run||!used||used!=part.offset||length!=part.length||
                 memcmp(&page.result,&part.result,sizeof(part.result))||
                 memcmp(page.title,part.title,sizeof(page.title)))return false;
        memcpy(page.text+used,part.text,part.size());
        used=uint16_t(used+part.size());
        return true;
    }
    bool complete()const{return used&&used==length;}
    // IDs follow the same increasing order as the host's vote sequence.
    // Keep newer live entries and preserve the page the guest is reading.
    void merge(Page *pages,int &count,int &index,bool reading)const{
        if(!complete())return;
        int at=0;
        while(at<count&&pages[at].id>page.id)++at;
        if(at<count&&pages[at].id==page.id){
            if(!pages[at].result.id)pages[at].result=page.result;
            return;
        }
        if(at==int(PageLimit))return;
        if(reading&&count&&at<=index&&index+1<int(PageLimit))++index;
        if(count<int(PageLimit))++count;
        memmove(pages+at+1,pages+at,(count-at-1)*sizeof(Page));
        pages[at]=page;
    }
};

// A search is tied to the native object, never to a grid square or to who
// happened to be nearest. Finishing the last charge is different from using
// one charge. Do not turn a failed lock attempt into an open container.
struct Prop {
    uint32_t generation;
    int amount,charges;
    uint8_t loot;
    bool open,openable,locked,action,dialogue;
    bool stocked()const{return loot>0&&loot<8&&amount>0;}
    bool useful()const{return action||dialogue;}
};
// The raw allocation counter starts at zero. Do not conflate it with
// allocation one, or a recycled zombie slot loses its first real kill.
struct KillCredit {
    uint32_t generation=0;
    bool resolved=false;
    bool claim(uint32_t gen){
        if(resolved&&generation==gen)return false;
        resolved=true;generation=gen;return true;
    }
};
// Ease only a change of watched player within the same room. Store the
// outgoing offset, so movement of the new target is never delayed.
struct WatchCamera {
    uint32_t epoch=0;
    int room=-1,seat=-1;
    uint64_t last=0,start=0;
    float x=0,y=0,dx=0,dy=0;
    void update(uint32_t scene,int area,int who,uint64_t now,float &cx,float &cy){
        if(!last||now<last||now-last>300||scene!=epoch||room!=area){
            start=0;dx=dy=0;
        }else if(who!=seat){
            dx=x-cx;dy=y-cy;start=now;
            if(dx*dx+dy*dy>180.f*180.f)dx=dy=0;
        }
        epoch=scene;room=area;seat=who;last=now;
        if(start&&now-start<190){
            const float t=float(now-start)/190.f,weight=1-t*t*(3-2*t);
            cx+=dx*weight;cy+=dy*weight;
        }
        x=cx;y=cy;
    }
};
struct Search {
    Prop prior{};
    bool searched=false;
    bool sample(Prop next,bool targeted){
        const auto p=prior;prior=next;
        if(!next.generation||p.generation!=next.generation){searched=false;return false;}
        const bool restored=!p.useful()&&next.useful()&&!next.open;
        const bool refilled=next.stocked()&&(!p.stocked()||p.loot!=next.loot||next.amount>p.amount);
        if(next.locked||restored||refilled||next.charges>p.charges||
           (next.useful()&&p.open&&!next.open)){searched=false;return false;}
        if(searched)return false;
        const bool opened=!p.open&&next.open&&(p.openable||p.stocked()||targeted);
        const bool drained=p.stocked()&&!next.stocked();
        const bool spent=p.charges>0&&next.charges==0;
        const bool retired=p.useful()&&!next.useful();
        // Some scripted searches keep the prompt, but retire the openable
        // flag on the last interaction. A partial stack is still usable.
        // A lid may animate before the script pays out. Stock and remaining
        // uses take precedence even if a dialogue was temporarily removed.
        if(next.charges>0||next.stocked())return false;
        const bool disabled=targeted&&p.openable&&!next.openable&&!next.stocked()&&
            !next.charges&&!next.useful()&&!p.locked;
        // Scripted containers can retire their dialogue without changing
        // the ordinary openable flag. Require an actual use and no stock.
        const bool exhausted=retired&&!p.locked;
        searched=opened||disabled||(targeted&&(drained||spent||exhausted))||
            (retired&&(drained||spent));
        return searched;
    }
};
struct Inventory {
    int supply[8]{};
    uint16_t gear[3]{};
    int copies(unsigned w)const{
        return (gear[0]==w)+(gear[1]==w)+(gear[2]==w);
    }
};
// Match each world stack to an increase inside one survivor's update.
// Two distinct stacks can share a type. One increase cannot pay twice.
struct Gains {
    Inventory before{},after{};
    bool take(unsigned kind,int amount){
        if(!kind||kind>=8||amount<=0||before.supply[kind]<0||
           after.supply[kind]<=before.supply[kind])return false;
        const int available=after.supply[kind]-before.supply[kind];
        before.supply[kind]+=amount<available?amount:available;
        return true;
    }
    bool weapon(unsigned w){
        if(!w||after.copies(w)<=before.copies(w))return false;
        for(auto &slot:after.gear)if(slot==w){slot=0;return true;}
        return false;
    }
};
struct Observation {
    int seat=-1,character=0;
    uint32_t epoch=0;
    Inventory before{};
    bool zombie=false;
};
struct Life {
    int id=0;
    uint32_t seed=0;
    bool down=false;
    bool died(int hp){
        if(!id||down||hp>0)return false;
        down=true;return true;
    }
    bool bind(int next,uint32_t identity){
        const bool revived=down&&next==id&&seed==identity;
        id=next;seed=identity;down=false;
        return revived;
    }
};
struct Road {
    uint32_t generation=0;
    float prior=0;
    bool moving=false;
    double total=0;
    void advance(unsigned trip,float now,bool driving){
        // The host's road counter runs down. Only count consecutive driving
        // samples, never a reset, backwards jitter or a menu-to-road jump.
        if(moving&&driving&&generation==trip&&trip){
            if(now>prior)return; // recovering from backwards jitter earns no distance
            if(prior-now<2048.f)total+=prior-now;
        }
        moving=driving;prior=now;generation=trip;
    }
};
}
