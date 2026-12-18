#pragma once
#include "journal.h"
#include "outcome_text.h"
#include "outcome_rare_text.h"

namespace drnotes {
enum class Kind : uint8_t { Rescue, Road, Familiar, Special, Animal, Hire, Leave, Failed, None };
struct Key {
    int id;
    uint32_t seed;
    bool operator==(Key b)const{return id==b.id&&seed==b.seed;}
};
struct Roster {
    Key members[8]{};
    bool has(Key k)const{
        for(auto m:members)if(m==k)return true;
        return false;
    }
};
// A large sprite bank reuses ordinary row numbers. A name, borrowed
// head or outfit alone never identifies a recruit. Samedi and Arq use
// separate art fields with their own native character metadata.
inline const RareSet *rare_set(unsigned mode,unsigned type,unsigned head,unsigned body,
                               const char *perk,const char *trait){
    if(mode)return nullptr;
    if(!type){
        if(head==87&&!strncmp(perk,"Skeleton Queen",40)&&!strncmp(trait,"One Foot in Grave",40))type=87;
        else if(body==124&&!strncmp(perk,"Programmer",40)&&!strncmp(trait,"Gourmand",40))type=124;
        else return nullptr;
    }
    // Alternate stages from the native character dialogue table.
    if(type==37)type=36;                 // Alvis
    if(type==63||type==64)type=62;       // Anime
    for(const auto &set:rareSets)if(set.row==type)return &set;
    return nullptr;
}
struct Person {
    bool pet,rare,familiar;
    unsigned traits;
    const RareSet *named=nullptr;
    bool regular()const{return !pet&&!rare&&!familiar&&!named;}
};
// A candidate signal establishes provenance only. Never infer recruitment
// from a dialogue label, an offer, a price, or a changed player seat.
inline Kind joined(Kind source,Person who){
    if(who.named)return Kind::Special;
    if(who.pet)return Kind::Animal;
    if(who.familiar||source==Kind::Familiar)return Kind::Familiar;
    if(who.rare)return Kind::Special;
    return source==Kind::Hire||source==Kind::Road||source==Kind::Rescue?source:Kind::None;
}
inline bool failed(Key reported,Key current,bool alive,bool recruited){
    return reported.id>0&&reported==current&&!alive&&!recruited;
}
inline Kind confirm(Key k,const Roster &before,const Roster &after,Person who,
                    Kind source,bool alive,bool recruited,bool explicitlyLeft){
    if(k.id<=0||k.id>255||!alive||before.has(k)==after.has(k))return Kind::None;
    if(after.has(k))return recruited?joined(source,who):Kind::None;
    return explicitlyLeft&&!recruited?Kind::Leave:Kind::None;
}
template<class Draw>
inline int group(Kind k,Person who,Draw &draw){
    int column=k==Kind::Rescue?0:k==Kind::Road?1:k==Kind::Hire?2:k==Kind::Leave?3:-1;
    if(column<0||!who.regular())return int(k);
    int matches[6],n=0;
    for(int i=0;i<6;i++)if(who.traits&(1u<<i))matches[n++]=i;
    if(!n)return int(k);
    return 8+4*matches[n==1?0:draw(n)]+column;
}
// Outcome pages use the existing teal field. Only the authored notes
// place it above the story. Ordinary decisions stay below their prompts.
inline bool outcome_page(const drjournal::Page &p){
    if(!p.result.id||!p.result.choice[0]||p.result.changes[0])return false;
    const auto n=strlen(p.result.choice);
    if(strcmp(p.result.choice,"the rescue failed")&&
       (n<10||strcmp(p.result.choice+n-10," the group")))return false;
    for(auto &pool:lines)for(auto entry:pool)
        if(!strcmp(p.text,entry))return true;
    for(const auto &set:rareSets)for(unsigned i=0;i<set.count;i++)
        if(!strcmp(p.text,set.joining[i])||!strcmp(p.text,set.leaving[i]))return true;
    return false;
}
template<class Draw>
inline bool compose(drjournal::Page &p,Kind k,Person who,const char *title,const char *name,Draw &draw){
    if(k>=Kind::None||!title[0]||(k!=Kind::Failed&&!name[0]))return false;
    p={};
    snprintf(p.title,sizeof(p.title),"%s",title);
    auto &status=p.result.choice;
    if(k==Kind::Failed)strcpy(status,"the rescue failed");
    else snprintf(status,sizeof(status),"%s %s the group",name,
        k==Kind::Leave?"left":k==Kind::Familiar?"rejoined":"joined");
    const char *entry;
    if(who.named&&k!=Kind::Failed){
        const auto &set=*who.named;
        entry=(k==Kind::Leave?set.leaving:set.joining)[draw(set.count)];
    }else{
        const int pool=group(k,who,draw);
        entry=lines[pool][draw(10)];
    }
    snprintf(p.text,sizeof(p.text),"%s",entry);
    return strlen(p.text)<=drjournal::ChunkBytes;
}
}
