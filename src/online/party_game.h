// UVULA adapter, called only by the isolated game on its main thread.
#include <algorithm>
#include "fair_play.h"
using drnet::Character;
static void eval_local(const char *word){FN(0x48fb60,void,const char*)(word);}
static void open_friend_picker(){eval_local("dr-invite-friends");}
static int state(){return FN(0x4069e0,int,void)();}
static bool at_title(){int s=state();return s==0x4d147c||s==0x4d145c;}
static void portable_text(char *out,size_t n,const char *src){
    memset(out,0,n);
    if(src)for(size_t i=0;i+1<n&&src[i];i++){unsigned char c=src[i];out[i]=(c>=32&&c<=126&&c!=34&&c!=92&&c!=36)?c:'?';}
}
static uint16_t &field(uint8_t *p,int off){return *reinterpret_cast<uint16_t*>(p+off);}
static uint8_t *custom(int i){return FN(0x428bd0,uint8_t*,int)(i);}
static const int parts[]={0xbe,0xc6,0xc8,0xca,0xc4,0xc0,0xc2};
static int (*rare_count)();
static const char *(*option_name)(int,int);
static const uint8_t *(*rare_at)(int);
static void (*resolve_appearance)(uint8_t*);
static void (*collect_rare)(uint8_t*);
static void *rare_events[512];
static int weapon_limit;
static int progress_action(int,int);
static const char *warning_label();
static const char *world_mode();
static int (*restore_rare)(uint8_t*,int,int,const char*);
static int local_slot(){
    if(!lobby_id)return 0;
    for(int i=0;i<4;i++)if(seats[i].id==self_id)return i;
    return -1;
}
static bool occupied(int i){return i>=0&&i<4&&(seats[i].id||(!lobby_id&&i==0));}
static bool editable(int i){return occupied(i)&&!party_active&&(hosting||i==local_slot());}
static bool engine_valid(const Character &c){
    if(bool(c.special)!=bool(c.rare)||!content_catalog.appearance(c))return false;
    if(game_mode&&c.name[0]){
        if(c.rare){
            if(!c.special||!c.slots||!c.health)return false;
            for(int i=0;i<4;i++){unsigned id=c.gear[i*2]|unsigned(c.gear[i*2+1])<<8;
                if(id>=unsigned(weapon_limit))return false;}
        }
    }
    return true;
}
static Character unavailable_character(){Character c{};c.female=2;return c;}
static Character describe(const uint8_t *src,bool rare=false,unsigned *resident_mask=nullptr){
    Character c{};if(!src||!src[28])return c;
    uint8_t image[0x2e0];memcpy(image,src,sizeof(image));if(resolve_appearance)resolve_appearance(image);
    // Profile cosmetics use 16-bit values (including private collection references).
    // Resolve locally, then reject unsupported values BEFORE narrowing to wire IDs.
    if(field(image,0x94)>1||field(image,0xd0)>1||field(image,0xd2)>255||
       (field(image,0xd4)&0x3fff)>255||field(image,0xd6)>255||
       field(image,0xd8)>255||field(image,0xda)>255||field(image,0xbc)>3)return unavailable_character();
    for(int offset:parts)if(field(image,offset)>255)return unavailable_character();
    portable_text(c.name,40,(char*)image+28);portable_text(c.perk,40,(char*)image+68);portable_text(c.trait,40,(char*)image+108);
    c.female=field(image,0x94)!=0;c.body=field(image,0xbc);c.large=field(image,0xd0)!=0;
    c.special=field(image,0xd2);c.specialHead=field(image,0xd4)&0x3fff;c.specialBody=field(image,0xd6);
    c.headLarge=(field(image,0xd4)&0x4000)?(field(image,0xd4)&0x8000)!=0:c.large;
    c.skin=field(image,0xd8);c.hair=field(image,0xda);
    for(int i=0;i<7;i++)c.parts[i]=field(image,parts[i]);
    for(int i=0;i<12;i++){float v;memcpy(&v,image+220+4*i,4);c.tint[i]=v>=1?255:v>0?uint8_t(v*255+.5f):0;}
    if(c.special&&(rare||field(image,0xd2))){
        c.rare=1;c.hasEvent=*(void*const*)(src+0x2dc)!=nullptr||rare_events[c.special+256*c.large]!=nullptr;
        c.slots=std::clamp<int>(src[684],1,3);c.health=std::clamp<int>(*(const int*)(src+320),1,64);
        for(int i=0;i<13;i++){c.stats[i]=std::clamp<int>((int8_t)src[457+i],-32,63);c.bonus[i]=std::clamp<int>((int8_t)src[483+i],-32,63);}
        for(int i=0;i<4;i++){int id=*(const int*)(src+(i?680+i*12:680));unsigned v=id>0&&id<weapon_limit?id:0;
            c.gear[2*i]=uint8_t(v);c.gear[2*i+1]=uint8_t(v>>8);}
        for(int i=0;i<3;i++){unsigned v=std::clamp(*(const int*)(src+688+12*i),0,999);
            c.stacks[2*i]=uint8_t(v);c.stacks[2*i+1]=uint8_t(v>>8);c.bound[i]=*(const int*)(src+696+12*i)!=0;}
        memcpy(c.flags,src+504,16);
    }
    if(resident_mask)*resident_mask=content_catalog.resident_defaults(c);
    return engine_valid(c)?c:unavailable_character();
}
// Only game-owned models. Keep character selection, custom files, rare
// unlocks and received data on the strict path.
static Character describe_world(const uint8_t *src){
    unsigned defaults=0;
    return describe(src,false,&defaults);
}
static void apply_character(uint8_t *dest,const Character &c,bool full){
    if(!dest||!c.name[0]||!engine_valid(c))return;
    if(full&&c.rare){
        void *event=c.hasEvent?rare_events[c.special+c.large*256]:nullptr;
        if(event)*(void**)(dest+732)=event;
        else if(restore_rare)restore_rare(dest,c.large,c.special,c.name);
        dest[684]=c.slots;*(int*)(dest+320)=c.health;
        memcpy(dest+457,c.stats,13);memcpy(dest+483,c.bonus,13);
        for(int i=0;i<4;i++)*(int*)(dest+680+i*12)=c.gear[2*i]+256*c.gear[2*i+1];
        for(int i=0;i<3;i++){*(int*)(dest+688+12*i)=std::min(999,int(c.stacks[2*i])+256*c.stacks[2*i+1]);*(int*)(dest+696+12*i)=c.bound[i];}
        memcpy(dest+504,c.flags,16);
    }
    memcpy(dest+28,c.name,40);memcpy(dest+68,c.perk,40);memcpy(dest+108,c.trait,40);
    field(dest,0x94)=c.female;field(dest,0xbc)=c.body;field(dest,0xd0)=c.large;field(dest,0xd2)=c.special;
    field(dest,0xd4)=c.specialHead?c.specialHead|0x4000|(c.headLarge?0x8000:0):0;
    field(dest,0xd6)=c.specialBody;field(dest,0xd8)=c.skin;field(dest,0xda)=c.hair;
    for(int i=0;i<7;i++)field(dest,parts[i])=c.parts[i];
    for(int i=0;i<12;i++){float v=c.tint[i]/255.f;memcpy(dest+220+4*i,&v,4);}
}
#include "rare_library.h"
static bool receive_rare(const Character &c){
    if(!game_mode||!c.rare||!engine_valid(c)||!c.name[0])return false;
    if(collect_rare){
        uint8_t image[0x2e0]={};apply_character(image,c,true);collect_rare(image);
        if(native_owns(c))return true;
    }
    return local_rares::save(c);
}
static Character roll(){
    uint8_t *tmp=custom(255),saved[0x2e0];memcpy(saved,tmp,sizeof(saved));
    void *perk=*(void**)0x71e0f4,*trait=*(void**)0x71e0f0;
    FN(0x42c6b0,void,int)(255);Character c=describe(tmp);
    memcpy(tmp,saved,sizeof(saved));*(void**)0x71e0f4=perk;*(void**)0x71e0f0=trait;return c;
}
// The game's Leader and Buddy tabs preview these reserved custom-character slots.
static constexpr int run_draft_slots[]={255,254};
static auto &start_chars_created=*(int*)0x7d19a0;
static auto &solo_start=*(int*)0xa3f6b4;
static struct {
    bool prepared;
    uint64_t lobby;
    uint64_t players[2];
    int old_solo;
    uint8_t old_drafts[2][0x2e0];
} run_setup;

static void restore_run_setup(){
    if(!run_setup.prepared)return;
    for(int i=0;i<2;i++)memcpy(custom(run_draft_slots[i]),run_setup.old_drafts[i],sizeof(run_setup.old_drafts[i]));
    solo_start=run_setup.old_solo;
    run_setup.prepared=false;
}
static void prepare_run_setup(){
    restore_run_setup();
    if((lobby_id&&!hosting)||(!lobby_id&&!seats[0].character.name[0]))return;
    void *perk=*(void**)0x71e0f4,*trait=*(void**)0x71e0f0;
    if(!start_chars_created){
        for(int slot:run_draft_slots)FN(0x42c6b0,void,int)(slot);
        start_chars_created=1;
    }
    run_setup.prepared=true;
    run_setup.lobby=lobby_id;
    run_setup.old_solo=solo_start;
    for(int i=0;i<2;i++){
        run_setup.players[i]=seats[i].id;
        int slot=run_draft_slots[i];
        memcpy(run_setup.old_drafts[i],custom(slot),sizeof(run_setup.old_drafts[i]));
        if(occupied(i)&&seats[i].character.name[0]){
            FN(0x42c6b0,void,int)(slot);
            apply_character(custom(slot),seats[i].character,true);
        }
    }
    *(void**)0x71e0f4=perk;*(void**)0x71e0f0=trait;
    if(lobby_id||occupied(1))solo_start=!occupied(1);
}
static bool has_run_draft(int i){
    return i>=0&&i<2&&run_setup.prepared&&run_setup.lobby==lobby_id&&run_setup.players[i]==seats[i].id;
}
static bool starting_slot(int i){
    return occupied(i)||(i==1&&!lobby_id&&has_run_draft(i)&&!solo_start);
}
static int create_starting_character(int i){
    if(!starting_slot(i))return 0;
    if(has_run_draft(i)){
        // Clone the exact draft the player saw, including edits in the setup tabs.
        auto *draft=custom(run_draft_slots[i]);
        if(!draft[28]||!engine_valid(describe(draft)))return 0;
        int id=FN(0x429010,int,void)();
        if(id>0){
            auto *dest=FN(0x428ae0,uint8_t*,int)(id);
            memcpy(dest,draft,sizeof(run_setup.old_drafts[0]));
            auto special=field(dest,0xd2),mode=field(dest,0xd0);
            if(special&&*(void**)(dest+732))
                *(void**)(dest+732)=(special<=167&&mode<=1)?rare_events[special+mode*256]:nullptr;
        }
        return id;
    }
    int id=FN(0x429a10,int,void)();
    if(id>0)apply_character(FN(0x428ae0,uint8_t*,int)(id),seats[i].character,true);
    return id;
}
#include "draft_guard.h"
#include "fair_lobby.h"
static bool select_character(const Character &c){
    if(!editable(selected_seat))return false;
    if(!engine_valid(c)){set_status("Character unavailable: its cosmetics are not supported by this mod pack. No files will be transferred.");return false;}
    if(c.name[0]&&!fair::legacy(c)&&!fair::inspect(c).playable)return false;
    if(lobby_id&&!hosting){
        Peer &host=peers[0];auto claim=fair::claim_for(c);
        if(host.session.phase!=drnet::Phase::Ready||!send_packet(host,Type::Options,&claim,sizeof(claim)))return false;
        fair::claims[selected_seat]=claim;
        return send_packet(host,Type::Pick,&c,sizeof(c));
    }
    seats[selected_seat].character=c;if(hosting)push_roster();return true;
}
static void broadcast(Type type,const uint8_t *data,size_t size){
    for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready&&!send_packet(p,type,data,size))close_connection(p,"Party message failed");
}
static Character edit_source;
static int edit_pending=-1;
#include "locked_menu.h"
static bool record_rare(const Character &c,bool recruited){
    unsigned id=c.special+256u*c.large;
    if(!id||id>=512||!fair::store.loaded)return false;
    if(recruited&&fair::mine.characters.has(id))return true;
    return fair::store.transact(save_dir,fair::initialize,[&](auto &s,bool &dirty){
        if(s.recruitOnly.has(id)!=recruited){
            dirty=true;
            if(recruited)s.recruitOnly.add(id);
            else s.recruitOnly.bytes[id/8]&=uint8_t(~(1u<<(id%8)));
        }
        return true;
    });
}
static bool award_rare(const Character &c,bool recruited){
    if(!c.rare||!c.special||!engine_valid(c)||!c.name[0])return false;
    unsigned id=c.special+c.large*256u;
    if(!record_rare(c,recruited)||!receive_rare(c)){
        set_status("Rare reward could not be saved.");return true;
    }
    if(!fair::mine.parts.has(id)){++fair::new_parts;fair::mine.parts.add(id);}
    if(!recruited&&!fair::mine.characters.has(id)){++fair::new_rares;fair::mine.characters.add(id);}
    return true;
}
static int __cdecl team_recruit(const uint8_t *image){
    if(!lobby_id||!party_active||town_session)return 1;
    if(!hosting||!in_shared_run||fair::practice)return 0;
    if(!image)return 1;
    auto c=describe(image,true);
    if(!c.rare||!c.special||!engine_valid(c))return 0;
    for(const auto &s:seats)if(s.character.rare&&s.character.special==c.special&&s.character.large==c.large)return 0;
    broadcast(Type::Recruit,(const uint8_t*)&c,sizeof(c));
    bool ok=record_rare(c,true);
    unsigned id=c.special+c.large*256u;
    if(ok&&!fair::mine.parts.has(id)){++fair::new_parts;fair::mine.parts.add(id);}
    return ok;
}
static bool freeze_party(){
    // Validate every local/remote pick again before applying any of them to a run.
    for(int i=0;i<4;i++)if(occupied(i)){
        if(i<2&&has_run_draft(i)&&!engine_valid(describe(custom(run_draft_slots[i])))){
            set_status("The setup character uses cosmetics outside this mod pack. Choose a supported character.");return false;
        }
        if(!seats[i].character.name[0])seats[i].character=roll();
        if(hosting&&(!fair::check(i,seats[i].character)||
           (i<2&&has_run_draft(i)&&!fair::check(i,describe(custom(run_draft_slots[i])))))){
            eval_local("dr-online-status topmsg");return false;
        }
        if(!engine_valid(seats[i].character)){set_status("Choose a character supported by this mod pack before starting.");return false;}
    }
    if(hosting){
        if(!joinable(false))return false;
        for(auto &p:peers)if(p.connection&&p.session.phase!=drnet::Phase::Ready){joinable(true);return false;}
    }
    fair::decide();fair::begin_totals();party_active=true;
    if(hosting){fair::pool.frozen=true;push_roster();}
    return true;
}
static int draft_seat=-1, picker_pending=-1;
// START GAME lists the game's native modes. The host's choice starts the lobby countdown;
// solo setup begins as soon as the mode panel closes.
static int game_mode_count(){int n=*(int*)0x7d1980;return n<0?0:n>36?36:n;}
static uint8_t *game_mode_entry(int i){return i>=0&&i<game_mode_count()?(uint8_t*)0x7ceda0+i*0x138:nullptr;}
static void game_mode_name(int i,char *out,size_t cap){
    out[0]=0;auto e=game_mode_entry(i);if(!e)return;size_t n=0;
    for(int k=0;k<40&&e[k]&&n+1<cap;k++)if(e[k]>=32&&e[k]<127)out[n++]=char(e[k]); // (the colour codes left out)
    out[n]=0;
    if(*(int*)(e+0x130)&&n+10<cap)strcat(out," (LOCKED)");
}
static int selected_game_mode(){return *(int*)0xa3f6b8;}
static int pick_game_mode(int i){
    auto e=game_mode_entry(i);
    if(!e||party_active||(lobby_id&&!hosting))return 0;
    if(*(int*)(e+0x130)){set_status("That mode is locked: win the modes it needs first.");eval_local("dr-online-status topmsg");return 0;}
    *(int*)0xa3f6b8=i;
    char t[128],name[64];game_mode_name(i,name,sizeof(name));
    snprintf(t,sizeof(t),"Starting: %s",name);log_line(t);
    fair::decide();start_countdown::begin();
    return 1;
}
static bool in_lobby_picker;
static void clean_title_history(){
    if(!at_title())return;
    FN(0x474760,void,void)();
    if(!at_title())FN(0x474780,void,int)(0x4d147c);
}
static void load_lobby_draft(){
    if(!draft_guard::active){
        draft_guard::begin(edit_pending);
        if(draft_guard::bind)draft_guard::bind(fair::lent);
    }
    *(int*)0x71e248=1;
    auto *draft=custom(1);
    apply_character(draft,edit_source,true);
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_FAIR_SHELF")&&getenv("DRTC_FAKE_STEAM"))
        log_line(!strcmp((char*)draft+28,edit_source.name)?"test: fair editor applied":"test: fair editor failed");
#endif
    *(void**)0x71e0f4=FN(0x489410,void*,int,const char*)(0,(char*)draft+68);
    *(void**)0x71e0f0=FN(0x489410,void*,int,const char*)(1,(char*)draft+108);
    draft_seat=edit_pending;
    edit_pending=-1;
}
static void enter_town(){
    if(lobby_id&&!hosting)return;
    if(!freeze_party())return;
    clean_title_history();
    uint8_t mode=1;if(hosting)broadcast(Type::Activity,&mode,1);
    town_session=true;FN(0x472010,void,void)();
}
static void enter_run(){
    if(lobby_id&&!hosting)return;
    clean_title_history();
    if(lobby_id&&hosting){uint8_t setup=6;broadcast(Type::Activity,&setup,1);setup_announced=true;} // guests: waiting screen
    FN(0x471fe0,void,void)();
}
static void open_mode_screen(){
    if(hosting&&!party_active)fair::renew();
    if(lobby_id&&!hosting){set_status("The host chooses when to start the game.");eval_local("dr-online-status topmsg");return;}
    eval_local("dr-mode-screen");
}
static void received_award(unsigned key,unsigned amount){
    if(!game_mode||hosting||!party_active||!remote_run||fair::practice||!rewards_allowed())return;
    if(fair::paid_run!=remote_run){
        fair::paid_run=remote_run;fair::began=GetTickCount64();fair::wallet={};
    }
    drfair::Event event{drfair::Result(key),uint8_t(amount)};
    unsigned value=0;
    auto own=fair::read_local();
    if(!fair::wallet.pay(event,fair::balance,own,fair::cards[0].count,(GetTickCount64()-fair::began)/1000,value)||!value)return;
    char cmd[72];snprintf(cmd,sizeof(cmd),"0 %u dr-party-award",value);eval_local(cmd);
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_FAIR_GROUP")&&getenv("DRTC_FAKE_STEAM")){
        snprintf(cmd,sizeof(cmd),"test: fair paid %u bonus %u",fair::wallet.credit,fair::wallet.bonus);log_line(cmd);
    }
#endif
}
static void earned(int key,int amount){
    if(!hosting||!lobby_id||!party_active||!in_shared_run||town_session||fair::practice)return;
    if(!key&&fair::ignore_upgrade){fair::ignore_upgrade=false;return;}
    if(!key&&amount==999){key=int(drfair::Result::Endless);amount=1;}
    drfair::Event outcome{drfair::Result(key),uint8_t(amount)};
    if(amount<1||amount>255||!outcome.valid())return;
    unsigned value=0;
    if(fair::wallet.pay(outcome,fair::balance,fair::mine,fair::mine.count(),(GetTickCount64()-fair::began)/1000,value))
        fair::balance+=value;
    broadcast(Type::Award,(const uint8_t*)&outcome,sizeof(outcome));
}
extern "C" void *dr_make_invite_callback();
static_assert(sizeof(GameLobbyJoinRequested_t)==16,"Steam invite payload");
struct LobbyInvite { uint64_t lobby, sender, deadline; };
static SRWLOCK invite_lock=SRWLOCK_INIT;
static LobbyInvite queued_invite{};
static void queue_invite(CSteamID lobby,uint64_t sender){
    if(!lobby.IsValid()||!lobby.IsLobby()||(sender&&!drnet::individual_steam_id(sender)))return;
    AcquireSRWLockExclusive(&invite_lock);
    queued_invite={lobby.ConvertToUint64(),sender,GetTickCount64()+120000};
    ReleaseSRWLockExclusive(&invite_lock);
}
extern "C" void dr_on_steam_invite(void *v){
    if(!v)return;
    auto &e=*static_cast<GameLobbyJoinRequested_t*>(v);
    queue_invite(e.m_steamIDLobby,e.m_steamIDFriend.ConvertToUint64());
}
static void show_invite_status(const char *message){
    set_status(message);invite_notice=game_mode;
}
static void pump_invite(){
    if(invite_notice&&at_title()){invite_notice=false;eval_local("dr-online-status topmsg");}
    if(command||(!at_title()&&!in_lobby_picker))return;
    AcquireSRWLockExclusive(&invite_lock);
    auto invite=queued_invite;queued_invite={};
    ReleaseSRWLockExclusive(&invite_lock);
    if(!invite.lobby||relaunch::pending(invite.lobby))return;
    // In your own lobby with nobody else: leave it for the friend's (with others there, say so).
    if(lobby_id&&!pending_call&&!party_active&&invite.deadline>=GetTickCount64()){
        bool alone=hosting;for(int i=1;i<4;i++)if(seats[i].id)alone=false;
        if(!alone){show_invite_status("A friend invited you, but you're in a lobby with others. Leave it to join them.");return;}
        log_line("Invite accepted: leaving our own empty lobby for the friend's.");leave();
    }
    if(invite.deadline<GetTickCount64()||lobby_id||pending_call||preview_busy()){
        log_line("Steam invite expired or another lobby action is active.");
        show_invite_status("Couldn't accept the Steam invite (it expired or another lobby action was busy). Ask for a new one.");return;
    }
    if(invite.sender&&!friend_and_allowed(invite.sender)){show_invite_status("The inviting player is not a Steam friend.");return;}
    approved_host=invite.sender;accepted_lobby=owner_from_invite=invite.lobby;command=2;
    set_status("Accepted Steam invite. Checking the lobby...");
}
extern "C" void *dr_make_presence_callback();
static_assert(sizeof(GameRichPresenceJoinRequested_t)==264,"Steam presence callback");
extern "C" void dr_on_presence_invite(void *v){
    if(!v)return;
    auto &e=*static_cast<GameRichPresenceJoinRequested_t*>(v);
    uint64_t id=0;
    if(drjoin::connect_id(e.m_rgchConnect,sizeof(e.m_rgchConnect),id))
        queue_invite(CSteamID(id),e.m_steamIDFriend.ConvertToUint64());
}
static void register_invites(){
    p_SteamAPI_RegisterCallback(static_cast<CCallbackBase*>(dr_make_presence_callback()),GameRichPresenceJoinRequested_t::k_iCallback);
    char startup[24]{};
    DWORD size=GetEnvironmentVariableA("DRTC_CONNECT_LOBBY",startup,sizeof(startup));
    if(size&&size<=20&&strspn(startup,"0123456789")==size){
        char *end=nullptr;uint64_t id=strtoull(startup,&end,10);
        if(*end==0&&id!=UINT64_MAX)queue_invite(CSteamID(id),0);
    }
    auto *on_invite=static_cast<CCallbackBase*>(dr_make_invite_callback());
    p_SteamAPI_RegisterCallback(on_invite,GameLobbyJoinRequested_t::k_iCallback);
}

static uint64_t friend_page_ids[5];
static int friend_page;
static void party_number(void *vm){
    int op=FN(0x425560,int,void*)(vm);
    if(op==122){
        FN(0x425560,int,void*)(vm);
        FN(0x424b00,void,void*,int)(vm,hosting&&lobby_id&&fair::practice&&party_active&&!town_session);return;
    }
    if(op==110){
        draft_guard::serialize(FN(0x425560,int,void*)(vm));
        FN(0x424b00,void,void*,int)(vm,0);return;
    }
    if(!drlocal::guest_console_allows(op,lobby_id&&!hosting,console_captures())){
        if(op==53)FN(0x425670,const char*,void*)(vm);
        else FN(0x425560,int,void*)(vm);
        if(op==54)FN(0x424b80,void,void*,const char*)(vm,"");
        else FN(0x424b00,void,void*,int)(vm,0);
        return;
    }
    if(op==53){
        const char *save=FN(0x425670,const char*,void*)(vm);
        resume_saved_run(save);FN(0x424b00,void,void*,int)(vm,0);return;
    }
    int arg=FN(0x425560,int,void*)(vm),result=0;
    if(op==54){FN(0x424b80,void,void*,const char*)(vm,saved_owner(arg));return;}
    if(op==55){
        bool ready=!lobby_id||hosting;
        if(lobby_id&&hosting){
            for(const auto &p:peers)if(p.connection&&p.session.phase!=drnet::Phase::Ready)ready=false;
            ready=ready&&joinable(false);
        }
        FN(0x424b00,void,void*,int)(vm,ready);return;
    }
    if(op==56){FN(0x424b00,void,void*,int)(vm,wait_option(arg));return;}
    if(op==59){FN(0x424b00,void,void*,int)(vm,!fair::protected_run()&&local_cheats.effective(lobby_id&&!hosting));return;}
    if(op==drlocal::PingOption){FN(0x424b00,void,void*,int)(vm,ping_option(arg));return;}
    if(op==drlocal::ConsoleOption){FN(0x424b00,void,void*,int)(vm,console_option(arg));return;}
    if(op==52){
        char path[MAX_PATH];
        snprintf(path,sizeof(path),"%s\\cloud-%llu.ini",config_dir,self_id);
        bool enabled=self_id&&GetPrivateProfileIntA("Cloud","Enabled",0,path)!=0;
        if(arg==1&&self_id&&WritePrivateProfileStringA("Cloud","Enabled",enabled?"0":"1",path))enabled=!enabled;
        FN(0x424b00,void,void*,int)(vm,enabled);return;
    }
    if(op==51){FN(0x424b00,void,void*,int)(vm,arg>=0&&arg<16?guest_rule(9+arg):0);return;}
    if(op==60){FN(0x424b00,void,void*,int)(vm,pick_game_mode(arg));return;} // START GAME: pick mode arg
    if(op==61){FN(0x424b00,void,void*,int)(vm,game_mode_count());return;}    // GAME MODE: how many modes
    if(op>=100&&op<=103){ // inviting: Steam's overlay, copy / refresh friend code, join with a code (kept outside 64..97 stat counters)
        int r=op==100?invite_code::overlay():op==101?invite_code::copy(false):op==102?invite_code::copy(true):invite_code::join();
        FN(0x424b00,void,void*,int)(vm,r);return;
    }
#ifdef DRTC_ROAD_BENCH
    if(op==120&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_SHELF")){
        Character c=roll();memset(c.name,0,40);strcpy(c.name,"June");
        memset(c.perk,0,40);strcpy(c.perk,"Ex-Wrestler");
        c.parts[2]=c.parts[3]=0;
        if(arg==0){
            selected_seat=0;
            seats[0].character=c;
            int r=fair::save_copy(c);
            log_line(r==-1?"test: fair locked save":"test: fair unexpected save");
            eval_local("filesave{ save-custchars }");
        }
        FN(0x424b00,void,void*,int)(vm,0);return;
    }
    if(op==105&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_VM_TRACE")){
        log_line(arg?"test: saved vehicle present":"test: saved vehicle absent");
        FN(0x424b00,void,void*,int)(vm,0);return;
    }
#endif
    if(op==145||op==146){
        if(journal::authority()&&party_active&&in_shared_run)journal::story_hint(op,arg);
        FN(0x424b00,void,void*,int)(vm,0);return;
    }
    if(op>=140&&op<=144){
        if(journal::authority()&&party_active&&in_shared_run&&!town_session)journal::candidate(op,arg);
        FN(0x424b00,void,void*,int)(vm,0);return;
    }
    if(op==128||op==129){
        int value=op==128?fair::index_custom():fair::custom_at(arg);
        FN(0x424b00,void,void*,int)(vm,value);return;
    }
    if(op>=125&&op<=127){FN(0x424b00,void,void*,int)(vm,fair::loan_menu(op,arg));return;}
    if(op>=112&&op<=118){
        FN(0x424b00,void,void*,int)(vm,fair::menu(op,arg));return;
    }
    if(op==104){FN(0x424b00,void,void*,int)(vm,car_departure_hold(arg));return;}
    if(op==157){FN(0x424b00,void,void*,int)(vm,arg==1?lobbytools::report_copy():0);return;}
    if(op>=153&&op<=156){FN(0x424b00,void,void*,int)(vm,lobbytools::action(op-40,arg));return;}
    if(op==151){FN(0x424b00,void,void*,int)(vm,teamui::player_patterns(arg));return;}
    if(op>=35){FN(0x424b00,void,void*,int)(vm,progress_action(op,arg));return;}
    switch(op){
    case 0: result=local_slot();break;
    case 1: result=editable(arg);if(result)selected_seat=arg;break;
    case 2: result=select_character(fair::roll_pick());break;
    case 3: result=select_character({});break;
    case 4: if(arg>=0&&arg<96){auto c=custom(arg+2);if(c&&c[28])result=select_character(describe(c));}break;
    case 5: if(arg>=0&&arg<library_size()){
        auto c=library_character(arg);
        if(fair::mine.characters.has(c.special+256u*c.large))result=select_character(c);
    }break;
    case 6: result=library_size();break;
    case 7: result=selected_seat;break;
    case 8: if(editable(selected_seat)&&may_copy_pick(seats[selected_seat].character)){
        if(fair::local_survivor(seats[selected_seat].character,edit_source)){
            edit_pending=selected_seat;result=1;
        }
    }break;
    case 9: if(draft_seat==selected_seat)result=select_character(draft_guard::last);break;
    case 25: result=draft_seat==selected_seat;break;
    case 10: result=lobby_id?(hosting?1:2):0;break;
    case 11: result=open_lobby;break;
    case 12: result=starting_slot(arg);break;
    case 13: result=create_starting_character(arg);mission_character(arg,result);break;
    case 14:
        if(!lobby_id&&!seats[0].character.name[0]){
            // Keep the native starting party when no custom pick was made.
            party_active=in_shared_run=true;break;
        }
        if(!lobby_id||hosting){
        result=party_active||freeze_party();if(result&&!town_session&&!in_shared_run){
            in_shared_run=true;setup_announced=false;uint8_t activity=2;if(hosting)broadcast(Type::Activity,&activity,1);
        }
    }break;
    case 15: result=party_active;break;
    case 16: if(hosting&&arg>=0&&arg<5){auto id=friend_page_ids[arg];bool was_granted=granted(id);if(id&&friend_and_allowed(id)&&grant(id)){
        result=p_SteamAPI_ISteamMatchmaking_InviteUserToLobby(matchmaking,lobby_id,id);if(result)removed_guests.erase(std::remove(removed_guests.begin(),removed_guests.end(),id),removed_guests.end());if(!result&&!was_granted)for(auto &g:guests)if(g==id)g=0;set_status(result?"Steam invitation sent.":"Steam could not send the invitation.");}}break;
    case 17: if(available){int n=p_SteamAPI_ISteamFriends_GetFriendCount(friends_api,k_EFriendFlagImmediate);
        friend_page=std::clamp(arg,0,std::max(0,(n-1)/5));for(int i=0;i<5;i++){int offset=5*friend_page+i;friend_page_ids[i]=offset<n?p_SteamAPI_ISteamFriends_GetFriendByIndex(friends_api,offset,k_EFriendFlagImmediate):0;}result=n;}break;
    case 21: if(editable(selected_seat))result=fair::save_copy(seats[selected_seat].character);break;
    case 24: if(available&&!lobby_id&&!pending_call&&arg>=0&&arg<5){
        uint64_t id=friend_page_ids[arg];FriendGameInfo_t game{};
        if(id&&friend_and_allowed(id)&&p_SteamAPI_ISteamFriends_GetFriendGamePlayed(friends_api,id,&game)
              &&game.m_gameID.AppID()==252610&&game.m_steamIDLobby.IsValid()&&game.m_steamIDLobby.IsLobby()){
            owner_from_invite=0;approved_host=id;accepted_lobby=game.m_steamIDLobby.ConvertToUint64();command=2;result=1;
        }else set_status("This friend has no visible Death Road lobby.");
    }break;
    case 23: weapon_limit=arg;break;
    case 22: if(arg>=0&&arg<4)result=seats[arg].character.name[0]!=0;break;
    case 26: prepare_run_setup();break;
    case 27: restore_run_setup();break;
    case 31: result=mission_owned(arg);break;
    case 34: result=guest_rule(arg);break;
    case 32: result=lobby_id&&hosting&&town_session&&party_active;break;
    case 28: case 29: case 30: case 33: result=vote_setting(op,arg);break;
    case 18: earned(0,arg);break;
    }
    FN(0x424b00,void,void*,int)(vm,result);
}
static const char *persona(uint64_t id){return available&&id?(id==self_id?p_SteamAPI_ISteamFriends_GetPersonaName(friends_api):p_SteamAPI_ISteamFriends_GetFriendPersonaName(friends_api,id)):"You";}
static void party_label(void *vm){
    int op=FN(0x425560,int,void*)(vm),i=FN(0x425560,int,void*)(vm);const char *s="";
    if(console_captures()){
        static const char *labels[]={"P1","P2","P3","P4"};
        FN(0x424b80,void,void*,const char*)(vm,op==0&&i>=0&&i<4?labels[i]:"");return;
    }
    if(op==0&&i>=0&&i<4)s=occupied(i)?persona(seats[i].id):"Empty seat";
    char tag[48];
    if(op==0&&i>=0&&i<4&&lobby_id&&occupied(i)&&teamui::symbol(i)!=' '){
        snprintf(tag,sizeof(tag),"%c P%d %.30s",teamui::symbol(i),i+1,s);s=tag;
    }
    if(op==1&&i>=0&&i<4)s=seats[i].character.name[0]?seats[i].character.name:"?";
    char custom_label[64];
    if(op==2&&i>=0&&i<96){
        auto c=describe(custom(i+2));
        if(engine_valid(c)){
            auto r=fair::inspect(c);
            const char *prefix=fair::legacy(c)||r.permanent?"":r.playable?"[HOST] ":"[LOCKED] ";
            snprintf(custom_label,sizeof(custom_label),"%s%.39s",prefix,c.name);s=custom_label;
        }
    }
    Character entry{};if(op==3&&i>=0&&i<library_size()){entry=library_character(i);if(engine_valid(entry)&&fair::mine.characters.has(entry.special+256u*entry.large))s=entry.name;}
    if(op==4&&i>=0&&i<5&&friend_page_ids[i])s=persona(friend_page_ids[i]);
    if(op==20){FN(0x424b80,void,void*,const char*)(vm,lobbytools::details());return;}
    if(op==5)s=vote_setting_text();
    if(op==6)s=warning_label();
    if(op==7)s=road_crew_name(i);
    if(op==8)s=wait_label();
    char mode_name[64];if(op==9){game_mode_name(i,mode_name,sizeof(mode_name));s=mode_name;}
    if(op==10){game_mode_name(selected_game_mode(),mode_name,sizeof(mode_name));s=mode_name;}
    if(op==11)s=world_mode();
    if(op==17){
        char text[128];portable_text(text,sizeof(text),fair::summary(i));
        FN(0x424b80,void,void*,const char*)(vm,text);return;
    }
    if((op>=12&&op<=16)||op==18||op==19){
        char text[128];portable_text(text,sizeof(text),fair::label(op,i));
        FN(0x424b80,void,void*,const char*)(vm,text);return;
    }
    char safe[40];portable_text(safe,sizeof(safe),s);FN(0x424b80,void,void*,const char*)(vm,safe);
}
// The startup script runs before the first title tick loads the collection.
// Keep the read-only title check separate from the offline integration run.
enum class SmokeRequest { None, Title, Integration, Ready };
static SmokeRequest smoke_request;
static void observe_title_request(void *){
    if(!lobby_id&&!pending_call&&getenv("DRTC_RARE_QA_FILE"))smoke_request=SmokeRequest::Title;
}
static void request_integration_smoke(void *){
    if(!lobby_id&&!pending_call&&!party_active&&getenv("DRTC_RARE_QA_FILE"))
        smoke_request=SmokeRequest::Integration;
}
static void qa_seats(void *vm){
    if(lobby_id||pending_call||!getenv("DRTC_RARE_QA_FILE"))return;
    for(int i=1;i<4;i++){seats[i].id=(uint64_t(1)<<56) | (uint64_t(1)<<52) | (uint64_t(1)<<32) | unsigned(39734282+i);seats[i].character=i==3?Character{}:roll();}
}
static void qa_foreign_rare(void *vm){
    auto c=seats[0].character;portable_text(c.name,sizeof(c.name),"Guest Wrestler");
    int id=FN(0x429a10,int,void)();
    if(id>0)apply_character(FN(0x428ae0,uint8_t*,int)(id),c,true);
    FN(0x424b00,void,void*,int)(vm,id);
}
static void event_entry(void *vm){
    int id=FN(0x425560,int,void*)(vm);void *w=FN(0x425370,void*,void*)(vm);if(id>0&&id<512)rare_events[id]=w;
}
static void qa_content(void *vm){
    bool ok=content_catalog.ready;
    Character sample=roll(),bad=sample;ok&=sample.name[0]&&engine_valid(sample);
    bad.parts[0]=uint8_t(content_catalog.parts[sample.female][0]);ok&=!engine_valid(bad);
    bad=sample;bad.parts[0]=uint8_t(content_catalog.parts[sample.female][0]-1);ok&=engine_valid(bad);
    bad=sample;bad.specialHead=255;ok&=!engine_valid(bad);
    uint8_t image[0x2e0];memcpy(image,custom(253),sizeof(image));
    FN(0x42c6b0,void,int)(253);
    field(custom(253),parts[0])=0x7fff;ok&=!engine_valid(describe(custom(253)));
    field(custom(253),parts[0])=256+sample.parts[0];ok&=!engine_valid(describe(custom(253)));
    memcpy(custom(253),image,sizeof(image));
    // A large head on a normal body must retain its mode through serialization.
    sample.specialHead=1;sample.headLarge=1;
    if(engine_valid(sample)){
        memset(image,0,sizeof(image));apply_character(image,sample,false);
        auto copy=describe(image);ok&=engine_valid(copy)&&copy.headLarge==1&&copy.specialHead==1;
    }else ok=false;
    FN(0x424b00,void,void*,int)(vm,ok);
}
static void bind_party(){
    memset(rare_events,0,sizeof(rare_events));
    HMODULE mod=GetModuleHandleA("dr_rare_unlocks.dll");
    using RecruitHook=void (__cdecl *)(int (__cdecl *)(const uint8_t *));
    if(auto bind=resolve<RecruitHook>(mod,"dr_party_recruited"))bind(team_recruit);
    draft_guard::bind=resolve<decltype(draft_guard::bind)>(mod,"dr_party_maker");
    option_name=resolve<decltype(option_name)>(mod,"dr_party_option");
    collect_rare=resolve<decltype(collect_rare)>(mod,"dr_party_collect");
    rare_count=resolve<decltype(rare_count)>(mod,"dr_party_rare_count");rare_at=resolve<decltype(rare_at)>(mod,"dr_party_rare");
    restore_rare=resolve<decltype(restore_rare)>(mod,"dr_party_restore_rare");resolve_appearance=resolve<decltype(resolve_appearance)>(mod,"dr_party_appearance");
    void *vm=(void*)0xa3fb20;
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-party-action-native",(void*)party_number,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-party-label-native",(void*)party_label,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-party-import-event",(void*)event_entry,0);
    if(getenv("DRTC_RARE_QA_FILE"))FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-qa-title",(void*)observe_title_request,0);
    if(getenv("DRTC_RARE_QA_FILE"))FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-qa-smoke",(void*)request_integration_smoke,0);
    if(getenv("DRTC_RARE_QA_FILE"))FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-qa-seats",(void*)qa_seats,0);
    if(getenv("DRTC_RARE_QA_FILE"))FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-qa-foreign",(void*)qa_foreign_rare,0);
    if(getenv("DRTC_RARE_QA_FILE"))FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-qa-content",(void*)qa_content,0);
    eval_local("' dr-party-action-native to dr-party-action ' dr-party-label-native to dr-party-label");
    eval_local("weapondef{ WEAPON_COUNT } 23 dr-party-action drop ' dr-party-import-event dr-install-event-refs");
}
static uint8_t *btn(int i){return (uint8_t*)0x6ca300+0x150*i;}
static void position(uint8_t *b,float x,float y,float w,float h){
    if(!b)return;
    float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
    *(float*)(b+16)=sw*x;*(float*)(b+20)=sh*y;
    FN(0x41ca70,void,void*,float)(b,sw*w);FN(0x41caf0,void,void*,float)(b,sh*h);
}
static char name_labels[4][48],character_labels[4][32];
static void uppercase_title_label(char *label){
    for(;*label;label++){
        if(*label>='a'&&*label<='z')*label-=('a'-'A');
    }
}
static bool check_portrait_draws;
static unsigned drawn_portraits;
static int atlas_sprite_count(){
    int count=0;
    // Each native atlas has 16 independent draw batches.
    for(int atlas=0;atlas<16;atlas++)for(int group=0;group<16;group++)
        count+=*(int*)(0x50c020+atlas*0x1e4+group*0x1c+0x24);
    return count;
}
static void draw_head(const Character &character,int seat,double x,double y,double scale){
    // The head renderer converts its input into a current-roster character ID.
    // Borrow a roster entry for the draw and restore it before returning.
    auto *portrait=FN(0x428ae0,uint8_t*,int)(255);
    uint8_t saved_character[0x2e0],saved_turtle[96];
    memcpy(saved_character,portrait,sizeof(saved_character));
    memset(portrait,0,sizeof(saved_character));
    apply_character(portrait,character,false);
    for(int offset=268;offset<=280;offset+=4)*(float*)(portrait+offset)=1.f;

    auto *turtle=(void*)0x4d10c0;
    memcpy(saved_turtle,turtle,sizeof(saved_turtle));
    FN(0x409ca0,void,double,double)(x,y);
    FN(0x409ce0,void,double)(scale);
    int before=check_portrait_draws?atlas_sprite_count():0;
    FN(0x4b6880,void,void*)(portrait);
    if(check_portrait_draws&&atlas_sprite_count()>=before+2)drawn_portraits|=1u<<seat;
    memcpy(portrait,saved_character,sizeof(saved_character));
    memcpy(turtle,saved_turtle,sizeof(saved_turtle));
}
static void draw_character_card(uint8_t *button,const Character &character,int seat){
    const double x=*(float*)(button+0x10),y=*(float*)(button+0x14);
    const double height=FN(0x404e20,float,void)()*.1;
    draw_head(character,seat,lobby_id?x-*(float*)(button+32)*.396:x,y-height*.17,height/(lobby_id?44.:35.));
    // The button draws its name after the callback, below the portrait.
    FN(0x409ca0,void,double,double)(x,y+height*.25);
}
// Death Road Together: while a lobby is open, an occupied seat's buttons (character card and name plate) have their
// frame in that player's colour, the colour of their ring in the game (_cursor_colour 0x4319c0), in place of the
// grey. _main_btn_frame_draw_ex (0x47a950) plots the button's fill, sets the frame's grey (0.5, white when the cursor
// is on it) and plots the frame's 8 pieces: those 8 calls come here (mission_game.h's hook_sites), and while
// frame_seat is set the grey becomes the colour (halfway to white for the cursor). Out of a lobby, and for empty
// seats, the frame stays grey.
static int frame_seat=-1;
static void seat_frame_plot(void *sprite,int flip,int index){
    if(frame_seat>=0){
        auto *c=(float*)0x4d1110;const bool hover=c[0]>.75f;
        float rgb[4]{};FN(0x4319c0,void,float*,int)(rgb,frame_seat);
        for(int k=0;k<3;k++)c[k]=hover?.5f*(rgb[k]+1.f):rgb[k];
    }
    FN(0x47a720,void,void*,int,int)(sprite,flip,index);
}
static float card_text_factor();
static void progress_card(uint8_t *b,int i){
    if(!lobby_id||!occupied(i))return;
    float bx=*(float*)(b+16),by=*(float*)(b+20),bw=*(float*)(b+32),bh=*(float*)(b+36);
    bool checked=hosting?(i==0||peers[i-1].session.phase==drnet::Phase::Ready):(journal::book.checked&(1u<<i));
    journal::badge(bx+bw*.425f,by+bh*.20f,bh*.021f,checked);
    const auto &look=seats[i].character;
    const bool peek=look.name[0]&&engine_valid(look)&&FN(0x478f80,int,void*)(b);
    if(!peek&&!fair::cards[i].count)return;
    auto stats=fair::cards[i];char text[96];
    snprintf(text,sizeof(text),"%u/56   %u RARE   DAY %u",stats.count,stats.rares(),stats.day());
    float w=*(float*)(b+32),h=*(float*)(b+36),x=*(float*)(b+16),y=*(float*)(b+20);
    // Hover leaves the regular head, name and compatibility tick in place.
    if(peek){
        const char *perk=*look.perk?look.perk:look.rare?"Rare":"No perk";
        const char *trait=*look.trait?look.trait:"No trait";
        snprintf(text,sizeof(text),"%.18s / %.18s",perk,trait);
    }
    // Native button drawing multiplies the text by the menu preference.
    // Keep these secondary stats legible without overlapping the portrait.
    float factor=card_text_factor();
    float scale=std::min(h*.028f,w*.7f/(float(strlen(text))*5.45f))/factor;
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    FN(0x409ca0,void,double,double)(double(x+w*.074f),double(y-h*.20f));
    FN(0x409ce0,void,double)(double(scale));
    FN(0x409d20,void,float,float,float,float)(.76f,.9f,1.f,1.f);
    FN(0x474b80,void,const char*,int)(text,1);
    memcpy((void*)0x4d10c0,saved,sizeof(saved));
}
static int card(void *button,int event){
    auto *b=(uint8_t*)button;int tag=*(int*)(b+4);
    if(tag<0||tag>=8)return 0;
    int i=tag%4;
    if(event==3){
        FN(0x47acf0,int,void*,int)(b,event);
        if(editable(i))picker_pending=i;
        else if(!occupied(i)&&(!lobby_id||hosting))command=3;
        return 1;
    }
    if(event==7&&tag==0&&at_title()){version_label();start_countdown::draw();if(lobby_id&&!hosting&&host_setting_up&&!party_active)setup_waiting_label();}
    if(event==7&&tag<4){
        const auto &c=seats[i].character;
        progress_card(b,i);
        if(occupied(i)&&c.name[0]&&engine_valid(c))draw_character_card(b,c,i);
        else if(lobby_id&&occupied(i))FN(0x409ca0,void,double,double)(double(*(float*)(b+16)),double(*(float*)(b+20)+*(float*)(b+36)*.22f));
    }
    if(event==6&&lobby_id&&occupied(i)){frame_seat=i;const int r=FN(0x47acf0,int,void*,int)(b,event);frame_seat=-1;return r;}
    return FN(0x47acf0,int,void*,int)(b,event);
}
static void open_extra(){eval_local("dr-extra");}
static void invite(){if(guest_on_road&&!hosting){road_pause_key();return;}command=3;}
static void toggle(){
    if(!lobby_id||hosting)command=6;
    else if(guest_on_road)eval_local("dr-road-roster");
    else if(!pending_call)leave(true);
}
static const char *lobby_action_label(){
    if(lobby_id&&!hosting)return guest_on_road?"ROAD ROSTER":"LEAVE LOBBY";
    return open_lobby?"OPEN LOBBY: ON":"OPEN LOBBY: OFF";
}
static uint8_t *title_control(void *callback,int tag=-1){
    const int count=*(int*)0x6ca2e0;
    if(count<0||count>300)return nullptr;
    for(int i=0;i<count;i++){
        auto b=btn(i);
        if(*(void**)(b+0xe4)==callback&&(tag<0||*(int*)(b+4)==tag))return b;
        if(*(uintptr_t*)(b+0xe4)==0x47b960&&*(void**)(b+0xe8)==callback)return b;
    }
    return nullptr;
}
static void kick_selected();
static bool online_control(uint8_t *b){
    auto action=*(void**)(b+0xe8);
    return *(void**)(b+0xe4)==(void*)card||(*(uintptr_t*)(b+0xe4)==0x47b960&&
        (action==(void*)invite||action==(void*)toggle||action==(void*)kick_selected));
}
static bool free_area(float x,float y,float w,float h,const uint8_t *first=nullptr,const uint8_t *second=nullptr,bool include_online=false){
    float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);if(b==first||b==second||(!include_online&&online_control(b))||b[0xbd])continue;
        if(std::abs(*(float*)(b+16)-sw*x)<(*(float*)(b+0x20)+sw*w)*.5f&&
           std::abs(*(float*)(b+20)-sh*y)<(*(float*)(b+0x24)+sh*h)*.5f)return false;
    }
    return true;
}
#include "lobby_ui.h"
static float card_text_factor(){return text_size::scales[std::clamp(text_size::level,0,6)];}
// Use the feature pack's left column only when its three original rows and
// the destination are intact. Other title layouts keep EXTRA in a separate free area.
static bool place_extra_in_menu(uint8_t *button){
    const char *labels[]={"START GAME","CUSTOM CHARACTERS","UNLOCKS"};
    uint8_t *rows[3]={};
    constexpr float x=.201f,y=.541f,step=.05225f,w=.267f,h=.042f;
    float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);auto label=*(const char**)(b+0xc8);
        if(!label||b[0xbd])continue;
        for(int j=0;j<3;j++)if(!strcmp(label,labels[j])&&
            std::abs(*(float*)(b+16)-x*sw)<1&&std::abs(*(float*)(b+20)-(y+j*step)*sh)<1&&
            std::abs(*(float*)(b+32)-w*sw)<1&&std::abs(*(float*)(b+36)-h*sh)<1)rows[j]=b;
    }
    if(!rows[0]||!rows[1]||!rows[2])return false;
    if(free_area(x,y+3*step,w,h,button)){
        position(button,x,y+3*step,w,h);return true;
    }
    for(int j=0;j<3;j++)
        if(!free_area(x,y+j*step,w,h,button,rows[j]))return false;
    if(!free_area(x,y-step,w,h,button))return false;
    for(int j=0;j<3;j++)position(rows[j],x,y+(j-1)*step,w,h);
    position(button,x,y+2*step,w,h);return true;
}
#include "title_exit.h"
static uint8_t *title_exit_button;
static bool title_exit_behind_bushes;
static bool title_road_known();
// Use the foreground light on the board, ink and posts together. Focus
// lifts the sign without washing out its colour at sunset or at night.
static void draw_title_sign(const uint8_t *sign,float road_scale,bool extend){
    const float *light=nullptr;
    if(extend){
        // During the bush pass the renderer has installed the road's RGB.
        if(*(int*)0x9d62b4)light=(const float*)0x9d62d0;
    }else if(title_road_known()){
        // The fallback button draws after the title restores gameplay light.
        const auto row=*(const uint32_t*)0xab0c8c;
        if(row<3)light=(const float*)0xab1ca0+9*row;
    }
    if(light)FN(0x409d20,void,float,float,float,float)(light[0],light[1],light[2],1.f);
    else FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
    auto *t=(double*)0x4d10c0;
    const double x=t[0],y=t[1],scale=t[4];
    const unsigned height=*(const uint16_t*)(sign+6);
    const bool standard=*(const uint16_t*)(sign+4)==32&&height>=29&&height<=32;
    const int base=*(const int*)0x86c88c;
    if(standard&&base>0&&base<FN(0x406960,int,void)()-63){
        const auto *atlas=*(const uint8_t**)0x86ca3c;
        const auto *white=atlas+(base+63)*32;
        float tint[4];memcpy(tint,(void*)0x4d1110,sizeof(tint));
        // Base paint and dark post pixels from dr2c_particles32 tile 24.
        auto outline=[&](int r,int g,int b){
            constexpr float shade=.40f/255.f;
            FN(0x409d20,void,float,float,float,float)(
                r*shade*tint[0],g*shade*tint[1],b*shade*tint[2],tint[3]);
        };
        // The atlas trims two empty rows at the bottom, but UVULA still
        // anchors the sign at the centre of its original 32-pixel cell.
        const double top=y-16.*scale;
        auto fill=[&](double cx,double cy,double width,double depth){
            t[0]=cx;t[1]=cy;t[3]=width/16.;t[4]=depth/16.;
            FN(0x47a720,void,void*,int,int)((void*)white,0,0);
        };
        // Board rows 0..20 have clipped corners. Leave one road pixel
        // around them and around each three-pixel post, including the join.
        const double edge=road_scale,mid=top+10.5*scale;
        outline(0,112,84);
        fill(x,mid,32*scale+2*edge,19*scale);
        fill(x,mid,30*scale+2*edge,21*scale);
        fill(x,mid,30*scale,21*scale+2*edge);
        outline(51,51,51);
        const double post=(height-21+(extend?4:0))*scale+edge;
        for(int side:{-1,1})fill(x+side*12.5*scale,top+21*scale+post*.5,3*scale+2*edge,post);
        t[0]=x;t[1]=y;t[3]=t[4]=scale;
        memcpy((void*)0x4d1110,tint,sizeof(tint));
    }
    if(standard&&extend){
        alignas(4) uint8_t posts[32];memcpy(posts,sign,sizeof(posts));
        *(uint16_t*)(posts+2)+=uint16_t(height-6);
        *(uint16_t*)(posts+6)=6;
        t[1]=y+(height*.5+1.)*scale;
        FN(0x47a720,void,void*,int,int)(posts,0,0);
        t[1]=y;
    }
    FN(0x47a720,void,void*,int,int)((void*)sign,0,0);
}
static int title_exit_sign_button(void *ptr,int event){
    if(event==6)return 1; // no framed button box around the roadside sign
    if(event==7){
        if(title_exit_behind_bushes)return 1; // drawn behind foreground bushes in title_bushes_with_exit_sign
        auto *b=static_cast<uint8_t*>(ptr);
        const int id=*(const int*)(b+0xfc);
        const auto *atlas=*(const uint8_t**)0x86ca3c;
        if(!atlas||id<=0)return 1;
        uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
        const float native=*(const float*)0x4d14ac;
        const bool hovered=FN(0x478f80,int,void*)(b)!=0;
        const float road_scale=native*1.05f;
        const float scale=road_scale*drexit::sign_scale*(hovered?drexit::hover_scale:1.f);
        auto *t=(double*)0x4d10c0;
        t[0]=*(const float*)(b+16);
        t[1]=*(const float*)(b+20)+road_scale*(drexit::board_offset-(hovered?drexit::hover_lift:0.f));
        t[3]=t[4]=scale;
        FN(0x409c60,void,double)(0.);
        draw_title_sign(atlas+id*32,road_scale,false);
        memcpy((void*)0x4d10c0,saved,sizeof(saved));
        return 1;
    }
    return FN(0x47c050,int,void*,int)(ptr,event);
}
static uint8_t *find_title_exit_button(){
    const int n=*(int*)0x6ca2e0;
    for(int i=0;i<n;i++){
        auto *b=btn(i);
        if(*(const uintptr_t*)(b+0xe0)==0x4d146c)return b;
    }
    return nullptr;
}
static void configure_title_exit_button(uint8_t *b){
    if(!b)return;
    title_exit_button=b;
    const int base=*(const int*)0x86c888;
    if(base>0)*(int*)(b+0xfc)=base+0x18;
    *(int*)(b+8)=0;
    *(void**)(b+0xe4)=(void*)title_exit_sign_button;
}
static bool place_lower_title_menu(uint8_t *extra){
    if(!extra)return false;
    constexpr float x=.201f,w=.267f,old_y=.541f,old_step=.05225f,old_h=.042f;
    // Lower the stock column by a small amount, keeping the stock row spacing and height.
    // EXIT moves out of the left column to the restored roadside sign on the bottom right.
    constexpr float top_offset=.06775f,y=old_y+top_offset,last_y=y+4*old_step;
    const char *labels[]={"START GAME","CUSTOM CHARACTERS","UNLOCKS","EXTRA","OPTIONS","EXIT"};
    uint8_t *rows[6]={nullptr,nullptr,nullptr,extra,nullptr,nullptr};
    const int n=*(int*)0x6ca2e0;
    const float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
    for(int i=0;i<n;i++){
        auto b=btn(i);const auto label=*(const char**)(b+0xc8);
        if(!label||b[0xbd]||std::abs(*(float*)(b+16)-x*sw)>=1||std::abs(*(float*)(b+32)-w*sw)>=1)continue;
        for(int j=0;j<6;j++)if(j!=3&&!strcmp(label,labels[j])&&
            std::abs(*(float*)(b+20)-(old_y+j*old_step)*sh)<1&&std::abs(*(float*)(b+36)-old_h*sh)<1)rows[j]=b;
    }
    for(auto b:rows)if(!b)return false;
    const float center=(y+last_y)*.5f,height=last_y-y+old_h;
    for(int i=0;i<n;i++){
        const auto b=btn(i);
        if(b[0xbd]||online_control(b)||std::find(rows,rows+6,b)!=rows+6)continue;
        if(std::abs(*(const float*)(b+16)-sw*x)<(*(const float*)(b+32)+sw*w)*.5f&&
           std::abs(*(const float*)(b+20)-sh*center)<(*(const float*)(b+36)+sh*height)*.5f)return false;
    }
    for(int j=0;j<5;j++)position(rows[j],x,y+j*old_step,w,old_h);
    configure_title_exit_button(rows[5]);
    return true;
}
static int (*native_title_logo)(void*,int);
static float title_logo_road_left,title_logo_scale;
static int title_logo(void *button,int event){
    if(event!=7||!title_logo_scale)return native_title_logo(button,event);
    // Use the native hit target as the sprite origin, including after a resize.
    const auto *b=static_cast<const uint8_t*>(button);
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,sizeof(turtle));
    FN(0x409ca0,void,double,double)(*(const float*)(b+16),*(const float*)(b+20));
    FN(0x409ce0,void,double)(title_logo_scale);
    const int result=FN(0x47c050,int,void*,int)(button,event);
    memcpy((void*)0x4d10c0,turtle,sizeof(turtle));
    return result;
}
static void place_title_logo(float multiplayer_bottom){
    auto first=title_control((void*)open_mode_screen);
    const auto sprite=*(const uint8_t**)0x86c9f8;
    if(!first||first[0xbd]||!sprite)return;
    const int width=*(const int16_t*)(sprite+4),height=*(const int16_t*)(sprite+6);
    if(width<=0||height<=0)return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    if(w<=0||h<=0)return;
    const float x=*(const float*)(first+16)/w;
    const float top=*(const float*)(first+20)/h-*(const float*)(first+36)/h*.5f;
    const float gap=top-multiplayer_bottom;
    if(x>=.45f||gap<.06f)return;
    const float logo_w=std::min(*(const float*)(first+32)/w,(gap-.035f)*h/w*width/height);
    const int id=FN(0x406950,int,const void*)(sprite);
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);
        const uintptr_t callback=*(const uintptr_t*)(b+0xe4);
        if(*(const int*)(b+0xfc)!=id||(callback!=0x47c050&&callback!=0xab3010&&callback!=(uintptr_t)title_logo))continue;
        if(callback!=(uintptr_t)title_logo){
            // car_target() reads the original logo's left edge when placing
            // the car and roadside zombies. Save that edge before moving it.
            title_logo_road_left=(*(float*)(b+16)-*(float*)(b+0x28))/w;
            native_title_logo=(int(*)(void*,int))callback;
            *(void**)(b+0xe4)=(void*)title_logo;
        }
        title_logo_scale=logo_w*w/width;
        position(b,x,top-gap*.5f,logo_w,title_logo_scale*height/h);
        break;
    }
}
static void title_layout(){
    title_logo_scale=0.f;
    int n=*(int*)0x6ca2e0;
    if(n<2||n>300)return;
    for(int j=0;j<n;j++){
        auto b=btn(j);
        if(*(uintptr_t*)(b+0xe8)==0x471fe0){*(void**)(b+0xe8)=(void*)open_mode_screen;*(const char**)(b+0xc8)="START GAME";}
        if(*(uintptr_t*)(b+0xe8)==0x472010)*(void**)(b+0xe8)=(void*)enter_town;
    }
    static bool extra_in_menu;
    // The native title can be rebuilt while an invite is arriving. Resume a
    // partial allocation without duplicating cards or dereferencing a failed
    // allocation. The action helper reserves the last native button slot.
    auto extra=title_control((void*)open_extra);
    if(!title_control((void*)toggle)||!extra||!title_control((void*)invite)){
        int needed=int(!extra)+int(!title_control((void*)toggle))+int(!title_control((void*)invite));
        for(int i=0;i<8;i++)needed+=!title_control((void*)card,i);
        if(n+needed>299)return;
        for(int i=0;i<8;i++){
            if(title_control((void*)card,i))continue;
#ifdef DRTC_ROAD_BENCH
            static bool delayed;
            if(!delayed&&i==3&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TITLE_RETRY")){
                delayed=true;log_line("test: deferred title construction");return;
            }
#endif
            if(*(int*)0x6ca2e0>=299)return;
            auto b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,i,i<4?character_labels[i]:name_labels[i-4],(void*)card);
            if(!b)return;
            *(int*)(b+4)=i;*(int*)(b+8)=128;
        }
        if(!title_control((void*)invite)&&!action_button("INVITE FRIENDS",invite))return;
        if(!title_control((void*)toggle)&&!action_button(lobby_action_label(),toggle))return;
        if(!extra){
            extra=action_button("EXTRA",open_extra);
            if(!extra)return;
            extra_in_menu=place_lower_title_menu(extra)||place_extra_in_menu(extra);
        }
    }
    auto hide=[](uint8_t *b){
        b[0xbd]=1;
        *(float*)(b+24)=-4.f*FN(0x404e00,float,void)();
    };
    auto show=[](uint8_t *b,float x,float y,float w,float h){
        position(b,x,y,w,h);*(float*)(b+24)=0;b[0xbd]=0;
    };
    auto place_free=[&](uint8_t *b){
        for(int r=0;r<18;r++)for(int c=0;c<4;c++){
            float x=.14f+c*.24f,y=.04f+r*.054f;
            if(free_area(x,y,.21f,.045f,b,nullptr,true)){
                show(b,x,y,.21f,.045f);return;
            }
        }
    };
    if(!extra_in_menu)hide(extra);
    // While the host sets up the run, guests keep their character cards and Leave Lobby.
    const bool guest_setup=lobby_id&&!hosting&&host_setting_up&&!party_active;
    if(guest_setup){
        for(int j=0;j<n;j++){auto b=btn(j);
            if(*(void**)(b+0xe4)!=(void*)card&&b!=title_control((void*)toggle))hide(b);}
    }
    // Death Road Together: a guest on the road sees the road, not the title's menus (pause stays on Esc, Space or
    // the pad's Start), the same as the host while driving.
    if(lobby_id&&!hosting&&party_active&&guest_on_road&&!run_ending){
        for(int j=0;j<n;j++)hide(btn(j));
        return;
    }
    // Death Road Together: NEW UPDATE (a newer release on GitHub), its own button in the title's bottom-right
    // corner, pulsing gold, only while an update is waiting (and never for a guest on the road)
    {
        const bool guest_road=lobby_id&&!hosting&&party_active;
        auto update_button=title_control((void*)update::clicked);
        if(update::available()&&!update_button&&*(int*)0x6ca2e0<287)update_button=action_button("NEW UPDATE",update::clicked);
        if(update_button){
            if(update::available()&&!guest_road){
                show(update_button,.912f,.963f,.15f,.045f);
                float t=float(GetTickCount64()%1400)/1400.f,k=.5f-.5f*std::cos(t*6.2831853f);
                float *face=(float*)(update_button+0x30),*shade=(float*)(update_button+0x40);
                static float base_face[3],base_shade[3];static bool saved;
                if(!saved){memcpy(base_face,face,12);memcpy(base_shade,shade,12);saved=true;}
                const float gold[3]={1.f,.72f,.16f};
                for(int c=0;c<3;c++){face[c]=base_face[c]+(gold[c]-base_face[c])*k*.75f;shade[c]=base_shade[c]+(gold[c]*.55f-base_shade[c])*k*.75f;}
            }else hide(update_button);
        }
    }
    uint8_t *actions[]={title_control((void*)invite),title_control((void*)toggle)};
    for(auto b:actions)if(b)hide(b);
    if(actions[1])*(const char**)(actions[1]+0xc8)=lobby_action_label();
    float offset=0;
    while(offset<.72f&&!free_area(.5f,.18475f+offset,3*lobby_column_pitch+lobby_column_width,.21f))offset+=.035f;
    bool full=offset<.72f;
    for(int j=0;j<8;j++)if(auto b=title_control((void*)card,j)){
        if(full)show(b,lobby_column_center(j%4,4),(j<4?.18425f:.102f)+offset,lobby_column_width,j<4?.10f:.044f);
        else hide(b);
    }
    constexpr int count=2;
    constexpr float action_height=.045f;
    float action_y=.267f+offset;
    bool row_fits=full;
    if(!row_fits){
        const float row_width=(count-1)*lobby_column_pitch+lobby_column_width;
        for(int r=0;r<18;r++){
            action_y=.04f+r*.054f;
            if(free_area(.5f,action_y,row_width,action_height,nullptr,nullptr,true)){
                row_fits=true;break;
            }
        }
    }
    for(int i=0;i<count;i++){
        if(!actions[i]||(guest_setup&&i==0))continue;
        if(row_fits)show(actions[i],lobby_column_center(i,count),action_y,lobby_column_width,action_height);
        else place_free(actions[i]);
    }
    if(!extra_in_menu&&!guest_setup)place_free(extra);
    if(auto *exit_btn=find_title_exit_button()){
        configure_title_exit_button(exit_btn);
        if(!guest_setup){
            const float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
            const auto g=drexit::layout(sw,sh,*(const float*)0x4d14ac);
            if(g.box_w>0.f&&g.box_h>0.f)show(exit_btn,g.box_x,g.box_y,g.box_w,g.box_h);
        }
    }else title_exit_button=nullptr;
    if(row_fits)place_title_logo(action_y+action_height*.5f);
    layout_kick(full,offset);
    if(smoke_request!=SmokeRequest::None&&!lobby_id&&!pending_call&&!party_active&&at_title()){
        auto visible=[](uint8_t *b){
            return b&&!b[0xbd]&&*(float*)(b+32)>0&&*(float*)(b+36)>0;
        };
        bool ready=visible(actions[0])&&visible(actions[1])&&visible(extra)&&visible(title_exit_button);
        for(int k=0;k<8;k++)ready=ready&&title_control((void*)card,k);
        if(!ready)return;
        const float dx=std::fabs(*(float*)(actions[0]+16)-*(float*)(actions[1]+16));
        const float dy=std::fabs(*(float*)(actions[0]+20)-*(float*)(actions[1]+20));
        bool separate=dx+0.5f>=(*(float*)(actions[0]+32)+*(float*)(actions[1]+32))*.5f||
                      dy+0.5f>=(*(float*)(actions[0]+36)+*(float*)(actions[1]+36))*.5f;
        if(separate&&smoke_request==SmokeRequest::Integration){
            if(fair::store.loaded)smoke_request=SmokeRequest::Ready;
            return;
        }
        char path[MAX_PATH];
        int n=snprintf(path,sizeof(path),"%s\\%s",save_dir,separate?"online-title-passed.txt":"online-smoke-failed.txt");
        if(n>0&&n<int(sizeof(path)))if(FILE *f=fopen(path,"w")){
            fputs(separate?"PASS: title cards, EXTRA, EXIT and separate invite and lobby controls":"Title action buttons overlap",f);
            fclose(f);smoke_request=SmokeRequest::None;
        }
    }
}
#include "title_check.h"
#ifdef DRTC_ROAD_BENCH
static int __cdecl test_lent(const char *name,int t){return name&&drfair::stock(name,t)==17;}
static void test_picker(){
    static int step;
    static uint64_t due;
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_FAIR_PERK")||!draft_guard::bind||step>=6||GetTickCount64()<due)return;
    due=GetTickCount64()+510;
    if(!step){
        if(!at_title())return;
        eval_local("gstats{ load } filesave{ load-custchars }");
        eval_local("dr-read-shop");draft_guard::begin(0);draft_guard::bind(test_lent);
        clean_title_history();FN(0x4756e0,void,void)();step++;return;
    }
    if(step==5&&state()==0x4d1270){
        log_line(test_lent((char*)custom(1)+68,0)?"test: fair choice selected":"test: fair choice rejected");
        eval_local("filesave{ save-custchars } dr-read-shop");step++;return;
    }
    char s[96];snprintf(s,sizeof(s),"test: fair step %d state %x",step,state());log_line(s);
    for(int j=0;j<*(int*)0x6ca2e0;j++){
        auto b=(uint8_t*)0x6ca300+j*0x150;
        auto cb=*(uintptr_t*)(b+0xe4);int id=*(int*)(b+4);
        if((step==1&&state()==0x4d1270&&cb==0x42b9e0)||
           (step==2&&state()==0x4d14dc&&cb==0x488f20&&id>0)||
           (step==3&&state()==0x4d14dc&&cb==0x489120&&id==14)||
           (step>=4&&(state()==0x4d1354||state()==0x4d1344)&&cb&&*(const char**)(b+0xc8)&&!strcmp(*(const char**)(b+0xc8),"Good"))){
            if(step<5)++step;
            FN(cb,int,void*,int)(b,3);
            if(step==3)due+=1600;
            if(step==4)due+=900;
            return;
        }
    }
}
#endif
static void party_frame(){
#ifdef DRTC_ROAD_BENCH
    test_picker();
    if(!lobby_id&&at_title()&&!party_active&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SOLO_TOWN")){
        static uint64_t due=GetTickCount64()+3500;
        if(GetTickCount64()>=due){due=UINT64_MAX;enter_town();return;}
    }
#endif
    if(run_setup.prepared&&run_setup.lobby!=lobby_id)restore_run_setup();
    if(edit_pending>=0&&(state()==0x4d1354||state()==0x4d1344)){
        FN(0x4749f0,void,void)();return;
    }
    if(edit_pending>=0&&at_title()){
        if(!editable(edit_pending)){edit_pending=-1;return;}
        clean_title_history();
        draft_guard::begin(edit_pending);
        if(draft_guard::bind)draft_guard::bind(fair::lent);
        FN(0x4756e0,void,void)();
        // Wait until the editor has finished initializing its working slot.
        return;
    }
    if(edit_pending>=0&&(state()==0x4d1270||state()==0x4d1280))load_lobby_draft();
    fair::guard_button();
    if((state()==0x4d1270||state()==0x4d1280)&&!party_active&&fair::store.loaded){
        static auto open_saved=+[](){
            selected_seat=local_slot();if(editable(selected_seat))eval_local("dr-saved-library");
        };
        auto saved=title_control((void*)open_saved);
        if(!saved)saved=action_button("SAVED SURVIVORS",open_saved);
        if(saved){position(saved,.844f,.068f,.263f,.068f);*(float*)(saved+24)=0;}
        if(draft_guard::active&&fair::loan_at(0)){
            static auto open_loans=+[](){eval_local("dr-host-parts");};
            auto parts=title_control((void*)open_loans);
            if(!parts)parts=action_button("HOST PARTS",open_loans);
            if(parts){position(parts,.225f,.068f,.22f,.068f);*(float*)(parts+24)=0;}
        }
    }
    if(!at_title()){
        if(party_active)left_title=true;
        return;
    }
    draft_guard::finish();
    restore_run_setup();
    in_lobby_picker=false;
    if(hosting&&setup_announced&&!party_active&&state()==0x4d147c){fair::decided=false;setup_announced=false;uint8_t back=0;broadcast(Type::Activity,&back,1);} // backed out
    if(party_active&&left_title&&(!lobby_id||hosting)){if(hosting&&fair::practice&&!town_session)eval_local("gstats{ load }");
        fair::decided=false;fair::pool.frozen=false;party_active=town_session=in_shared_run=left_title=false;reset_run_navigation();
        if(hosting){uint8_t end=0;broadcast(Type::Activity,&end,1);
            for(int i=0;i<3;i++)if(!peers[i].connection)seats[i+1]={};
            if(recovery_lobby&&open_lobby)p_SteamAPI_ISteamMatchmaking_SetLobbyType(matchmaking,lobby_id,k_ELobbyTypeFriendsOnly);
            recovery_lobby=false;memset(skipped_members,0,sizeof(skipped_members));push_roster();joinable(true);}}
    static bool library_loaded;
    if(!library_loaded){
        library_loaded=true;eval_local("gstats{ load } filesave{ load-custchars }");
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_CHEATS")&&atoi(getenv("DRTC_FAKE_STEAM"))==1)
            local_cheats.unlocked=true;
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_GROUP")){
            int seat=atoi(getenv("DRTC_FAKE_STEAM"));
            if(seat==1||seat==4)eval_local("gstats{ 1 to perk-exwrestler 1 to ugnome-raretrader 1 to ugnome-rarelocs 4 to ugnome-extraZP save }");
            if(seat==4)eval_local("gstats{ 1 to perk-haggler 1 to perk-hiddenpotential 1 to perk-trademark 1 to perk-naturalshot 1 to perk-tstc 1 to perk-shieldofhope 1 to perk-archer 1 to perk-pyro 1 to perk-fierce 1 to perk-support 1 to perk-jackall 1 to perk-tavern 1 to perk-kensai 1 to perk-ranger 1 to perk-fencer 1 to perk-bigshot 1 to trait-specialist 1 to trait-animefan 1 to trait-travellight 1 to trait-grappler 1 to trait-herotype 1 to trait-soundsleep 1 to perk-pathfinder 20 to ZOMBOP_CAP save }");
            if(seat==3)eval_local("gstats{ 2 to ugnome-extraZP 1 to perk-pathfinder save }");
            text_size::level=seat%2?0:6;
        }
#endif
        fair::renew();
        if(!fair::refresh_store())set_status("Locked list unavailable. Check your save folder.");
        else {fair::renew();fair::promote(true);}
    }
    static uint64_t next_check;
    if(!party_active&&GetTickCount64()>=next_check){
        next_check=GetTickCount64()+2000;
        fair::renew();fair::promote(false);
    }
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_GROUP")&&lobby_id){
        static int stage;
        static uint64_t start;
        int i=local_slot();
        if(i>0&&i<4&&!stage&&fair::pool.slots[0].player==host_id){
            if(getenv("DRTC_TEST_FAIR_LENDER")){
                selected_seat=i;
                if(fair::menu(112,0)&&fair::menu(113,0)&&fair::menu(115,0)){
                    log_line("test: fair covered by second host");stage=1;
                    eval_local("dr-saved-detail");
                }
                return;
            }
            Character c=roll();memset(c.perk,0,40);strcpy(c.perk,"Ex-Wrestler");selected_seat=i;
            auto r=fair::inspect(c);
            if(select_character(c)){
                log_line(!r.permanent&&r.playable?"test: fair borrowed":"test: fair owned");stage=1;
                if(i==1)log_line(fair::save_copy(c)==-1?"test: fair sidecar":"test: fair missed save");
            }
        }
        if(hosting&&!stage&&seats[1].character.name[0]&&seats[2].character.name[0]&&seats[3].character.name[0]){
            auto good=seats[1].character;
            memset(seats[1].character.perk,0,40);strcpy(seats[1].character.perk,"Pathfinder");
            bool refused=!freeze_party();
            seats[1].character=good;
            log_line(refused&&fair::check(1,good)?"test: fair forged refused and valid accepted":"test: fair start failure");
            stage=1;start=GetTickCount64();
        }
        if(hosting&&stage==1&&GetTickCount64()>start+4300&&!getenv("DRTC_TEST_FAIR_ROAD")){
            eval_local("0 14 dr-party-action drop");
            log_line(party_active?"test: fair frozen":"test: fair start denied");stage++;
        }else if(hosting&&stage==2&&party_active&&run_announced&&GetTickCount64()>start+6100){
            eval_local("gstats{ 4 zombop+! 4 zombop+! 1 121 dr-party-action drop 1 zombop+! 2 121 dr-party-action drop 1 zombop+! save }");
            if(getenv("DRTC_TEST_FAIR_EVENTS")){
                auto c=roll();c.rare=1;c.special=8;c.large=0;c.slots=1;c.health=3;
                portable_text(c.name,40,"Sample");
                memset(c.perk,0,40);memset(c.trait,0,40);
                if(engine_valid(c)){
                    broadcast(Type::Recruit,(const uint8_t*)&c,sizeof(c));award_rare(c,true);
                    log_line(fair::mine.parts.has(8)&&!fair::mine.characters.has(8)?
                        "test: fair parts first":"test: fair parts failure");
                    broadcast(Type::Collect,(const uint8_t*)&c,sizeof(c));award_rare(c,false);
                    log_line(fair::mine.characters.has(8)?"test: fair extraction":"test: fair extraction failed");
                }
            }
            log_line("test: fair shared events");stage++;
        }else if(hosting&&stage==3&&GetTickCount64()>start+8200){
            run_ending=3;stage++;
        }
    }
#endif
    title_layout();
    if(smoke_request==SmokeRequest::Ready){
        // The suite opens menus and changes scenes. Consume the request first
        // and do not touch title widgets again on this tick.
        smoke_request=SmokeRequest::None;
        eval_local("online-smoke-test");
        return;
    }
#ifdef DRTC_ROAD_BENCH
    qa_title_resize();
    qa_title_logo();
    qa_menu_focus();
#endif
    if(picker_pending>=0){
        int seat=picker_pending;picker_pending=-1;
        if(editable(seat)){
            clean_title_history();
            in_lobby_picker=true;selected_seat=seat;eval_local("dr-party-picker");
            return;
        }
    }
    static uint64_t refresh;uint64_t now=GetTickCount64();if(now-refresh<100)return;refresh=now;
    for(int i=0;i<4;i++){
        char nick[20];portable_text(nick,sizeof(nick),occupied(i)?persona(seats[i].id):"EMPTY");
        if(lobby_id&&occupied(i)&&teamui::symbol(i)!=' ')
            snprintf(name_labels[i],sizeof(name_labels[i]),"%c P%d  %.15s",teamui::symbol(i),i+1,nick);
        else snprintf(name_labels[i],sizeof(name_labels[i]),"%s %d  %.15s",i?"BUDDY":"LEADER",i+1,nick);
        snprintf(character_labels[i],sizeof(character_labels[i]),"%.17s",seats[i].character.name[0]?seats[i].character.name:"?");
        if(lobby_id&&text_size::level>=5){
            snprintf(name_labels[i],sizeof(name_labels[i]),"P%d  %.10s",i+1,nick);
            character_labels[i][13]=0;
        }
        uppercase_title_label(name_labels[i]);
        uppercase_title_label(character_labels[i]);
    }
    if(auto b=title_control((void*)invite)){
        if(guest_on_road&&!hosting){
            *(const char**)(b+0xc8)=road_state==RoadPaused?"RESUME ROAD":"PAUSE ROAD";
            b[0xbe]=road_state==RoadUnavailable;
        }else{*(const char**)(b+0xc8)="INVITE FRIENDS";b[0xbe]=lobby_id&&!hosting;}
    }
}

