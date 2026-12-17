#pragma once
namespace fair {
static Character chosen;
static int chosen_index=-1;
static bool playable_only;
static drfair::Loan selected_loan;
static int loan_at(int index){
    if(!lobby_id||hosting||party_active||index<0)return 0;
    for(int i=1;i<512;++i)if(lent_parts[i].row&&claims[0].parts.has(i)&&!mine.parts.has(i)&&!index--)return i;
    return 0;
}
static int loan_menu(int op,int arg){
    if(!editable(selected_seat)||!lobby_id||hosting)return 0;
    if(op==125){
        int n=0;for(int i=1;i<512;++i)if(lent_parts[i].row&&claims[0].parts.has(i)&&!mine.parts.has(i))++n;
        return n;
    }
    if(op==126){selected_loan=lent_parts[loan_at(arg)];return selected_loan.row!=0;}
    if(op!=127||arg<0||arg>3||!selected_loan.row||!claims[0].parts.has(selected_loan.id()))return 0;
    auto c=draft_guard::active?describe(draft_guard::active):seats[selected_seat].character;
    if(c.rare)return 0;
    if(!c.name[0])c=roll();
    if(!arg)memcpy(c.perk,selected_loan.perk,40);
    if(arg==1)memcpy(c.trait,selected_loan.trait,40);
    if(arg==2){c.specialHead=selected_loan.row;c.headLarge=selected_loan.large;}
    if(arg==3){c.specialBody=selected_loan.row;c.large=selected_loan.large;}
    if(!engine_valid(c)||!inspect(c).playable)return 0;
    if(!draft_guard::active)return select_character(c);
    edit_source=c;edit_pending=selected_seat;return 1;
}
// Snapshot the displayed indexes once for this page. The final selection
// still reads and validates the native slot again through party action 4.
static int custom_index[96],custom_count;
static int index_custom(){
    custom_count=0;
    for(int i=0;i<96;++i){
        auto p=custom(i+2);
        if(!p||!p[28])continue;
        auto c=describe(p);
        if(!engine_valid(c)||(playable_only&&!legacy(c)&&!inspect(c).playable))continue;
        custom_index[custom_count++]=i;
    }
    return custom_count;
}
static int custom_at(int n){return n>=0&&n<custom_count?custom_index[n]:-1;}
static bool shown[96];
static int nth(int display){
    if(!store.loaded||display<0)return -1;
    for(int j=0;j<96;++j){
        auto &c=store.current.saved[j];
        if(!c.name[0]||(playable_only&&(!engine_valid(c)||!inspect(c).playable)))continue;
        if(!display--)return j;
    }
    return -1;
}
// Unlock prices referenced by the active town menus, perktrait.df.
static const char *shop_source(int index){
    static const uint8_t cost[]={6,8,8,8,6,6,10,10,8,10,0,0,10,10,10,10,10,10,10,10,
                                15,15,6,15,10,3,6,10,3,20,20,20,20,20};
    if(index<14||index>=48)return "Zombo Town";
    static char where[40];snprintf(where,sizeof(where),"Zombo Town, %u ZP",cost[index-14]);return where;
}
static unsigned new_parts,new_rares,earned_achievements;
static Character played;
static drfair::Review borrowed;
static void begin_totals(){
    int i=local_slot();
    played=i>=0&&i<4?seats[i].character:Character{};
    borrowed=inspect(played);
    wallet={};new_parts=new_rares=earned_achievements=0;began=GetTickCount64();
}
static const char *summary(int n){
    static char line[128];line[0]=0;
    if(n<2&&practice)return !n?"Cheats on: no progress earned.":"";
    if(n<2&&!hosting&&!rewards_allowed())return !n?"Earning progress in friends' games is off.":"";
    if(n==0)snprintf(line,sizeof(line),"ZP earned: %u base + %u catch-up. Wallet cap: %u. Capped: %u.",
        wallet.credit,wallet.bonus,mine.shop[drfair::Cap],wallet.denied);
    else if(n==1)snprintf(line,sizeof(line),"Unlocked: %u rare sets, %u survivors, %u achievements.",new_parts,new_rares,earned_achievements);
    else if(n>=2&&n<9){
        auto &c=played;auto &r=borrowed;
        int index=2;
        for(unsigned j=0;j<r.count;++j){
            auto need=r.list[j];if(need.access!=drfair::Access::Borrowed)continue;
            if(index++!=n)continue;
            if(need.rare&&need.rare<512&&lent_parts[need.rare].row)
                snprintf(line,sizeof(line),"%.38s - recruit %.39s",part_name(need.part,c),lent_parts[need.rare].name);
            else if(need.rare)snprintf(line,sizeof(line),"%.38s - recruit rare #%u",part_name(need.part,c),need.rare);
            else snprintf(line,sizeof(line),"%.38s - %s",part_name(need.part,c),
                 need.shop==drfair::Statue?"challenge statue":shop_source(need.shop));
        }
        if(index==2&&n==2)return "None";
    }
    return line;
}
static const char *label(int op,int arg){
    static char line[128];line[0]=0;
    if(op==12){
        int i=nth(arg);if(i<0)return "";
        auto &c=store.current.saved[i];auto result=inspect(c);
        bool ok=engine_valid(c)&&result.playable;
        snprintf(line,sizeof(line),"%s%.24s",ok?(result.permanent?"":"[HOST] "):"[LOCKED] ",c.name);
    }
    if(op==18)return lent_parts[loan_at(arg)].name;
    if(op==19)return !arg?selected_loan.name:arg==1?selected_loan.perk:selected_loan.trait;
    if(op==13)return chosen.name;
    if(op==14){
        auto result=inspect(chosen);
        if(!engine_valid(chosen))return !arg?"Needs this character's mod pack.":"";
        if(!result.count)return !arg?"All parts owned. Free a custom slot.":"";
        if(arg<0||unsigned(arg)>=result.count)return "";
        auto need=result.list[arg];
        const char *where=need.shop==drfair::Statue?"challenge statue":need.shop>=0?shop_source(need.shop):"rare recruit";
        char unlock[64];
        if(need.rare){
            snprintf(unlock,sizeof(unlock),"recruit rare #%u",need.rare);
            if(need.rare<512&&lent_parts[need.rare].row)
                snprintf(unlock,sizeof(unlock),"recruit %.32s",lent_parts[need.rare].name);
            for(int i=0;i<library_size();++i){
                auto r=library_character(i);if(r.special+256u*r.large!=need.rare)continue;
                snprintf(unlock,sizeof(unlock),"recruit %.32s",r.name);break;
            }
            where=unlock;
        }
        snprintf(line,sizeof(line),"Needs %.32s (%s)%s",part_name(need.part,chosen),where,
                 need.access==drfair::Access::Borrowed?" - covered by host":"");
    }
    if(op==15)return playable_only?"Show all characters":"Show only playable";
    if(op==16){snprintf(line,sizeof(line),"%.32s / %.32s",chosen.perk,chosen.trait);}
    return line;
}
static int menu(int op,int arg){
    if(!editable(selected_seat))return 0;
    if(op==112){
        if(!refresh_store())return 0;
        int n=0;while(nth(n)>=0)++n;
        return n;
    }
    if(op==113){
        chosen_index=nth(arg);
        if(chosen_index<0)return 0;
        chosen=store.current.saved[chosen_index];return 1;
    }
    if(op==114){playable_only=!playable_only;return playable_only;}
    if(chosen_index<0||chosen_index>=96||!store.loaded||!chosen.name[0])return 0;
    switch(op){
    case 115:return engine_valid(chosen)&&inspect(chosen).playable;
    case 116:return select_character(chosen);
    case 117:{
        if(!engine_valid(chosen))return 0;
        edit_source=chosen;
        if(arg){
            auto fallback=roll();
            if(!engine_valid(fallback)||!inspect(fallback).permanent)return 0;
            edit_source=drfair::use_own(chosen,inspect(chosen),fallback);
        }
        edit_pending=selected_seat;return 1;
    }
    case 118:{
        bool ok=store.transact(save_dir,initialize,[](auto &s,bool &dirty){
            dirty=true;return s.replace(chosen_index,chosen);
        });
        if(ok){shown[chosen_index]=false;chosen_index=-1;chosen={};}
        return ok;
    }
    }
    return 0;
}
// A slot promotion is acknowledged only after the character has been
// observed in a fresh native load. An interrupted write leaves the copy safe.
static void promote(bool fresh){
    if(!store.loaded||draft_guard::active||party_active||run_setup.prepared)return;
    for(int i=0;i<96;++i){
        auto c=store.current.saved[i];
        if(!c.name[0]||!engine_valid(c)||!inspect(c).permanent){shown[i]=false;continue;}
        bool found=false;
        for(int j=2;j<98&&!found;++j)if(custom(j)[28])found=drfair::Shelf::same(describe(custom(j)),c);
        if(found){
            if(fresh&&!store.transact(save_dir,initialize,[&](auto &s,bool &dirty){
                dirty=true;return s.replace(i,c);
            }))return;
            continue;
        }
        int result=save_copy(c);
        if(result>0||!shown[i]){
            char text[128];
            snprintf(text,sizeof(text),result>0?"Unlocked: %.39s is now playable in your own runs.":
                "Unlocked: %.39s. Free a custom slot to move this character.",c.name);
            set_status(text);eval_local("dr-unlocked");shown[i]=true;
            return;
        }
    }
}
}
