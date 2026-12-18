#pragma once
#include "locked_store.h"
namespace fair {
static drfair::Store store;
static drfair::Owned mine;
static drfair::Abilities catalog;
static drfair::Loan local_parts[512];
static bool receive_loans(Peer &peer,const drnet::Packet &p){
    drfair::LoanPage page{};
    if(peer.peer_id!=host_id||!drfair::decode_options(p.body,p.size,page))return false;
    for(int i=0;i<page.size;++i)if(!claims[0].parts.has(page.items[i].id()))return false;
    for(int i=0;i<page.size;++i){
        auto &l=page.items[i];auto id=l.id();
        if(lent_parts[id].row&&memcmp(&lent_parts[id],&l,sizeof(l)))return false;
        lent_parts[id]=l;
        if(!mine.parts.has(id)){catalog.perks[id]=drfair::key(l.perk);catalog.traits[id]=drfair::key(l.trait);}
    }
    return true;
}
static unsigned best,balance;
static drfair::Wallet wallet;
static uint64_t began;
static uint32_t paid_run;
static bool cheat_flags(){
    if(!lobby_id||!hosting)return practice;
    if(decided)return practice;
    eval_local("dr-online-read-rules");
    auto pop=[](){return FN(0x425560,int,void*)((void*)0xa3fb20);};
    pop();pop();return pop()!=0;
}
static void decide(){
    if(!hosting||!lobby_id||decided)return;
    // The main loop has already sampled the signed-in host. A start can
    // arrive inside the script interpreter, where nesting another query
    // and popping its results would consume the caller's stack.
    decided=true;ignore_upgrade=false;
    began=GetTickCount64();wallet={};push_roster();
}
static drfair::Owned read_local();
static bool initialize(drfair::Shelf &s){
    for(unsigned i=0;i<s.Capacity;i++){
        auto c=describe(custom(i+2));
        if(drnet::valid_character(c))s.original[i]=c;
    }
    return true;
}
static bool refresh_store(){
    return store.transact(save_dir,initialize,[](auto &,bool &){return true;});
}
static bool legacy(const Character &c){
    return store.loaded&&store.current.grandfathered(c);
}
static drfair::Owned available(){
    return lobby_id&&!hosting&&pool.slots[0].player==host_id?drfair::pool(mine,pool.slots[0].owned):mine;
}
static drfair::Review review(const Character &c,const drfair::Owned &local,const drfair::Owned &options,bool grandfather=false){
    auto &limits=content_catalog.parts[c.female==1];
    return drfair::inspect(c,local,options,catalog,grandfather,
        limits[2]>=45?limits[2]-45:0,limits[3]>=8?limits[3]-8:0);
}
static drfair::Review inspect(const Character &c){return review(c,mine,available());}
static const char *part_name(drfair::Part p,const Character &c){
    switch(p){
    case drfair::Part::Perk:return c.perk;
    case drfair::Part::Trait:return c.trait;
    case drfair::Part::Hat:return "hat";
    case drfair::Part::Glasses:return "glasses";
    case drfair::Part::Body:return "rare outfit";
    case drfair::Part::Head:return "rare head";
    default:return "rare survivor";
    }
}
static bool check(int i,const Character &c){
    if(!hosting&&!lobby_id)return !c.name[0]||legacy(c)||inspect(c).permanent;
    if(i<0||i>=4||!seats[i].id||pool.slots[i].player!=seats[i].id){
        set_status("Waiting for each player's character options.");return false;
    }
    const auto &claim=claims[i].pick;
    bool specific=i&&claim.matches(c);
    auto result=review(c,pool.slots[i].owned,pool.available(i),i?specific&&claim.legacy:legacy(c));
    for(unsigned j=0;j<result.count;j++)if(result.list[j].access==drfair::Access::Missing){
        if(specific&&((result.list[j].part==drfair::Part::Perk&&claim.perk)||
                      (result.list[j].part==drfair::Part::Trait&&claim.trait)))continue;
        char msg[128];snprintf(msg,sizeof(msg),"Seat %d needs %s. Choose another survivor.",i+1,part_name(result.list[j].part,c));
        set_status(msg);return false;
    }
    return true;
}
static bool send_options(Peer &peer){
    if(!hosting||!lobby_id)return false;
    drfair::LobbyOptions msg{claims[0],{},uint8_t(pool.frozen),uint8_t(practice)};
    for(int i=1;i<4;i++)if(seats[i].id&&seats[i].id==pool.slots[i].player)msg.guests[i-1]=cards[i];
    if(!send_packet(peer,Type::LobbyOptions,&msg,sizeof(msg)))return false;
    drfair::LoanPage page{};
    auto flush=[&](){
        if(!send_packet(peer,Type::LoanPage,&page,sizeof(page)))return false;
        page={};return true;
    };
    for(unsigned id=1;id<512;++id){
        if(!msg.host.parts.has(id)||peer.sent_parts.has(id)||!local_parts[id].valid())continue;
        page.items[page.size++]=local_parts[id];
        if(page.size==5&&!flush())return false;
    }
    peer.sent_parts=msg.host.parts;
    return !page.size||flush();
}
static bool receive(Peer &peer,const drnet::Packet &packet){
    if(hosting){
        drfair::Options value{};
        int i=int(&peer-peers)+1;
        if(packet.type!=Type::Options||!drfair::decode_options(packet.body,packet.size,value)||
           i<1||i>3||seats[i].id!=peer.peer_id)return false;
        if(!party_active&&pool.update(i,peer.peer_id,value.read())){
            claims[i]=value;cards[i]=value.info;push_roster();
        }
        return true;
    }
    drfair::LobbyOptions value{};
    if(packet.type!=Type::LobbyOptions||peer.peer_id!=host_id||!drfair::decode_options(packet.body,packet.size,value))return false;
    if(!party_active&&!value.locked)pool.frozen=false;
    if(!pool.frozen){
        for(unsigned i=1;i<512;i++)if(!value.host.parts.has(i))lent_parts[i]={};
        practice=value.practice;
        pool.update(0,host_id,value.host.read());claims[0]=value.host;cards[0]=value.host.info;
        for(int i=1;i<4;i++)cards[i]=value.guests[i-1];
        pool.frozen=value.locked!=0;
    }
    return true;
}
static drfair::Options claim_for(const Character &c){
    auto out=drfair::Options::claim(mine,best);
    if(!hosting&&lobby_id&&c.name[0]){
        auto &p=out.pick;
        auto h=drfair::pick_key(c);
        memcpy(p.key,&h,8);p.legacy=legacy(c);
        unsigned a=catalog.find(false,c.perk,mine.parts),b=catalog.find(true,c.trait,mine.parts);
        p.perk=a;p.perkLarge=a>>8;p.trait=b;p.traitLarge=b>>8;
    }
    return out;
}
static void renew(){
    if(party_active||!at_title())return;
    if(hosting)pool.frozen=false;
    if(hosting&&!decided){
        bool on=cheat_flags();
        if(practice!=on){practice=on;push_roster();}
    }
    int i=local_slot();
    mine=read_local();
    if(i<0||i>3||pool.frozen)return;
    auto claim=claim_for(seats[i].character);
    bool changed=pool.slots[i].player!=self_id||memcmp(&claim,&claims[i],sizeof(claim));
    if(!hosting&&lobby_id&&changed){
        if(peers[0].session.phase!=drnet::Phase::Ready||!send_packet(peers[0],Type::Options,&claim,sizeof(claim)))return;
    }
    claims[i]=claim;cards[i]=claim.info;pool.update(i,self_id,mine);
    if(hosting&&changed)push_roster();
}
static int __cdecl lent(const char *name,int trait){
    if(!draft_guard::active||!lobby_id||hosting)return 0;
    if(!name){
        static const int hats[]={0,9,15,27,45};
        unsigned own=std::min<unsigned>(4,mine.shop[drfair::Statue]);
        unsigned both=std::min<unsigned>(4,available().shop[drfair::Statue]);
        if(trait==2)return hats[both]-hats[own];
        if(trait==3)return both>=2&&own<2?8:0;
        return 0;
    }
    Character c{};c.name[0]='?';portable_text(trait?c.trait:c.perk,40,name);
    auto result=inspect(c);
    return result.playable&&!result.permanent;
}
static Character roll_pick(){
    auto c=roll();
    if(!lobby_id||hosting||!option_name||!engine_valid(c)||!c.name[0]||c.rare)return c;
    // Reservoir sampling over unique eligible labels keeps local, lent and
    // overlapping choices equally likely, regardless of collection size.
    uint64_t seed=GetTickCount64()^drfair::pick_key(c);
    auto allowed=available();
    for(int t=0;t<2;++t){
        unsigned n=0;uint64_t seen[1024];
        auto consider=[&](const char *name){
            if(!name||!*name)return;
            int index=drfair::stock(name,t);
            if(index!=drfair::Base&&!(index>=0&&allowed.shop[index])&&!catalog.find(t,name,allowed.parts))return;
            auto key=drfair::key(name);
            for(unsigned i=0;i<n;i++)if(seen[i]==key)return;
            seen[n++]=key;seed=seed*6364136223846793005ULL+1;
            if((seed>>32)%n==0)portable_text(t?c.trait:c.perk,40,name);
        };
        for(int i=0;i<512;++i){
            auto label=option_name(t,i);
            if(!label)break;
            consider(label);
        }
        for(const auto &l:lent_parts)if(l.row)consider(t?l.trait:l.perk);
    }
    return c;
}
static bool local_survivor(const Character &c,Character &out){
    out=c;
    if(!c.rare||!lobby_id)return true;
    // A matching ID permits the local survivor, never a visitor's loadout.
    if(!mine.characters.has(c.special+256u*c.large))return false;
    for(int j=0;j<library_size();++j){
        auto owned=library_character(j);
        if(owned.rare&&owned.special==c.special&&owned.large==c.large&&engine_valid(owned)){
            out=owned;return true;
        }
    }
    return false;
}
static int save_copy(const Character &pick){
    Character c{};
    if(!local_survivor(pick,c))return 0;
    if(!c.name[0]||!engine_valid(c)||!may_copy_pick(c))return 0;
    if(!inspect(c).permanent){
        if(c.rare)return 0;
        bool ok=store.transact(save_dir,initialize,[&](auto &s,bool &dirty){
            dirty=true;return s.add(c)>=0;
        });
        return ok?-1:-2;
    }
    for(int j=2;j<98;j++)if(!custom(j)[28]){
        FN(0x42c6b0,void,int)(j);apply_character(custom(j),c,true);
        eval_local("filesave{ save-custchars }");return j-1;
    }
    return 0;
}
using Action=int (__cdecl *)(void *,int);
static Action native_save;
static int maker_save(void *b,int event){
    if(event==3&&draft_guard::active){
        auto c=describe(draft_guard::active);
        if(!engine_valid(c)||!inspect(c).permanent){
            set_status(save_copy(c)==-1?"Saved in the locked list.":"Cannot save this character. Check the locked list.");
            eval_local("dr-online-status topmsg");
            return 1;
        }
    }
    return native_save?native_save(b,event):0;
}
static void guard_button(){
    if(!draft_guard::active||(state()!=0x4d1270&&state()!=0x4d1280))return;
    for(int j=0;j<*(int*)0x6ca2e0;j++){
        auto b=(uint8_t*)0x6ca300+j*0x150;
        auto label=*(const char**)(b+0xc8);
        auto &action=*(Action*)(b+0xe4);
        if(action&&action!=maker_save&&label&&strcmp(label,"SAVED SURVIVORS")&&
           (strstr(label,"Save")||strstr(label,"SAVE"))){
            native_save=action;action=maker_save;return;
        }
    }
}
}
