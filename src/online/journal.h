#pragma once
#include <stdint.h>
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
struct Score {
    uint32_t kills,items,revives,travel;
    uint16_t deaths;
    uint8_t outcome,alive;
    char last[16];
    char name[20];
};
struct Sheet { uint8_t id;int8_t stats[13]; };
struct Snapshot {
    uint32_t epoch;
    uint8_t checked,waiting,menus,loading,dry;
    char trading[4][32];
    Sheet sheet[8];
    Score score[4];
    bool valid()const{
        if((checked|waiting|menus|loading|dry)>15)return false;
        for(auto &s:score)if(s.outcome>5||s.alive>1||!plain(s.name,sizeof(s.name))||!plain(s.last,sizeof(s.last)))return false;
        for(auto &s:trading)if(!plain(s,sizeof(s)))return false;
        for(auto &s:sheet)for(auto v:s.stats)if(v < -64||v>99)return false;
        return true;
    }
};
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
struct Search {
    Prop prior{};
    bool searched=false;
    bool sample(Prop next,bool targeted){
        const auto p=prior;prior=next;
        if(!next.generation||p.generation!=next.generation){searched=false;return false;}
        if(next.locked||(!p.stocked()&&next.stocked())||next.charges>p.charges||
           (next.useful()&&p.open&&!next.open)){searched=false;return false;}
        if(searched)return false;
        const bool opened=!p.open&&next.open&&(p.openable||p.stocked()||targeted);
        const bool drained=p.stocked()&&!next.stocked();
        const bool spent=p.charges>0&&next.charges==0;
        const bool retired=p.useful()&&!next.useful();
        if(next.charges>0&&!retired)return false;
        searched=opened||(targeted&&((drained||spent)||(retired&&p.openable)))||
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
