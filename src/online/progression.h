namespace progression {
// Published only while the host is accepting joins. These are shop levels,
// never currency, stats, rare IDs, achievements, or a serialized save.
struct Shop { uint8_t level[58]{}; };
static constexpr char metadata[]="drtc-online-shop";
static Shop sampled,offer;
static uint64_t target,deadline;
enum Stage {Idle,Reading,Confirming,Joining};
static Stage stage;
static int mode=-1;
static bool earn(bool on){
    eventvote::settings();
    return WritePrivateProfileStringA("Progress","EarnProgress",on?"1":"0",eventvote::config)!=0;
}
static Shop local_shop(){
    sampled={};eval_local("dr-read-shop");return sampled;
}
static void encode_shop(const Shop &values,char (&digits)[2*sizeof(Shop)+1]){
    for(size_t i=0;i<sizeof(Shop);i++)snprintf(digits+2*i,3,"%02u",unsigned(values.level[i]));
}
static bool decode_shop(const char *s,Shop &out){
    if(!s||strlen(s)!=2*sizeof(Shop))return false;
    Shop draft{};
    for(size_t i=0;i<sizeof(Shop);i++){
        int a=s[i*2]-'0',b=s[i*2+1]-'0';
        if(a<0||a>9||b<0||b>9)return false;
        draft.level[i]=uint8_t(10*a+b);
    }
    out=draft;return true;
}
static void join(){
    if(!target||lobby_id||pending_call)return;
    stage=Joining;
    pending_kind=2;pending_call=p_SteamAPI_ISteamMatchmaking_JoinLobby(matchmaking,target);
    if(!pending_call){clear_preview();invite_code::clear_joining();set_status("Steam could not start the join.");}
}
static void compare(const Shop &remote){
    offer=remote;
    if(relaunch::pending(target)){
        if(relaunch::match(target))join();
        return;
    }
    auto value=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,target,"drtc-online-mode");
    mode=value&&strlen(value)==2&&strspn(value,"0123456789")==2?atoi(value):-1;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&!getenv("DRTC_TEST_CONFIRM_JOIN")){join();return;}
#endif
    stage=Confirming;dismiss_local_panel();eval_local("dr-world-preview");
}
static int64_t previous[34];
static bool tracking;
static uint64_t sample_at;
static bool report_deltas;
static uint32_t rewarded_epoch[4];
}
static bool preview_busy(){return progression::stage!=progression::Idle;}
static void clear_preview(){
    using namespace progression;
    stage=Idle;target=deadline=0;offer={};mode=-1;
    relaunch::owner=0;
}
static bool publish_shop(){
    using namespace progression;
    char mode_text[8];snprintf(mode_text,sizeof(mode_text),"%02d",std::clamp(selected_game_mode(),0,35));
    auto current=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-online-mode");
    if((!current||strcmp(current,mode_text))&&!p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,"drtc-online-mode",mode_text))return false;
    char digits[2*sizeof(Shop)+1];encode_shop(local_shop(),digits);
    auto old=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,metadata);
    return (old&&!strcmp(old,digits))||p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,metadata,digits);
}
static void preview_join(uint64_t id){
    using namespace progression;
    clear_preview();
    if(!p_SteamAPI_ISteamMatchmaking_RequestLobbyData(matchmaking,id)){invite_code::clear_joining();show_invite_status("Cannot read the host world.");return;}
    target=id;deadline=GetTickCount64()+12000;stage=Reading;
    set_status("Checking the host world before joining...");
}
static void preview_tick(){
    using namespace progression;
    if(stage!=Reading)return;
    if(GetTickCount64()>deadline){clear_preview();invite_code::clear_joining();show_invite_status("Cannot verify the host world. Check the host's online version.");return;}
    auto data=[&](const char *key){return p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,target,key);};
    auto version=data("drtc-online-protocol");auto pack=data("drtc-online-pack");
    if(!version||!*version||!pack||!*pack)return;
    if(strcmp(version,drnet::VersionText)||strcmp(pack,dr_content_fingerprint_hex)){
        bool wrong_version=strcmp(version,drnet::VersionText)!=0;
        clear_preview();invite_code::clear_joining();
        show_invite_status(wrong_version?"X  Mod version mismatch. Update before joining.":"X  Content mismatch. Check your installed mods.");
        return;
    }
    Shop remote{};if(decode_shop(data(metadata),remote))compare(remote);
}
static bool preview_matches(uint64_t id){
    using namespace progression;
    Shop remote{};
    return stage==Joining&&id==target&&decode_shop(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,id,metadata),remote)&&
        !memcmp(&offer,&remote,sizeof(Shop));
}
static void finish_join(){
    using namespace progression;
    if(stage!=Joining||target!=lobby_id||hosting)return;
    fair::mine=fair::read_local();
    auto value=drfair::Options::claim(fair::mine,fair::best);
    send_packet(peers[0],Type::Options,&value,sizeof(value));
    clear_preview();
}
static bool rewards_allowed(){
    eventvote::settings();
    int choice=GetPrivateProfileIntA("Progress","EarnProgress",2,eventvote::config);
    if(choice==2){
        choice=GetPrivateProfileIntA("Progress","ReceiveRewards",1,eventvote::config)==1;
        if(progression::earn(choice!=0))
            WritePrivateProfileStringA("Progress","ReceiveRewards",nullptr,eventvote::config);
    }
    return choice==1;
}
static const char *warning_label(){
    return rewards_allowed()?"Earn progress in friends' games: ON":"Earn progress in friends' games: OFF";
}
static drfair::Owned fair::read_local(){
    drfair::Owned local{};
    auto values=progression::local_shop();
    memcpy(local.shop,values.level,sizeof(local.shop));
    catalog={};
    for(unsigned id=1;id<512;++id){
        local_parts[id]={};
        if(!hosting&&lobby_id&&lent_parts[id].row){
            catalog.perks[id]=drfair::key(lent_parts[id].perk);
            catalog.traits[id]=drfair::key(lent_parts[id].trait);
        }
    }
    int n=library_size();
    for(int i=0;i<n;i++){
        auto c=library_character(i);
        if(!c.rare||!c.special||!engine_valid(c))continue;
        unsigned id=c.special+c.large*256u;
        local.parts.add(id);if(store.loaded&&!store.current.recruitOnly.has(id))local.characters.add(id);
        auto &label=local_parts[id];
        label.row=c.special;label.large=c.large;
        portable_text(label.name,40,c.name);
        snprintf(label.perk,40,"%.24s Training",c.name);
        snprintf(label.trait,40,"%.24s Nature",c.name);
        if(*c.perk)portable_text(label.perk,40,c.perk);
        if(*c.trait)portable_text(label.trait,40,c.trait);
        catalog.perks[id]=drfair::key(label.perk);
        catalog.traits[id]=drfair::key(label.trait);
    }
    return local;
}
static constexpr int run_achievements=50;
static bool shared_progress(const drnet::Packet &packet){
    int key=packet.body[0];auto delta=drnet::rd32(packet.body+1);
    if(hosting||!delta||delta>1000000||!(key<=34||(key>=64&&key<114&&delta==1)))return false;
    if(!rewards.stat(key,delta,uint32_t((GetTickCount64()-fair::began)/1000)))return true;
    if(key>=64&&key<64+run_achievements&&delta==1){
        if(party_active&&guest_on_road){++fair::earned_achievements;char cmd[54];snprintf(cmd,sizeof(cmd),"%d dr-earned-achievement",key-64);eval_local(cmd);}
        return true;
    }
    if(key==34){
        if(party_active&&guest_on_road){char cmd[80];snprintf(cmd,sizeof(cmd),"gstats{ %u best-endless max to best-endless save }",delta);eval_local(cmd);}
        return true;
    }
    if(key>=34)return false;
    if(game_mode&&party_active){char cmd[64];snprintf(cmd,sizeof(cmd),"%d %u dr-add-counter",key,delta);eval_local(cmd);}
    return true;
}
static int progress_action(int op,int arg){
    using namespace progression;
    if(op==35&&arg>=0&&arg/128<int(sizeof(Shop))&&arg%128<=99)sampled.level[arg/128]=arg%128;
#ifdef DRTC_ROAD_BENCH
    if(op==35&&arg/128==17&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_PERK"))log_line(arg%128?"test: fair paid":"test: fair locked");
#endif
    if(op==36&&stage==Confirming&&arg>=0&&arg<int(sizeof(Shop)))return offer.level[arg];
    if(op==37&&stage==Confirming){
        if(!arg){clear_preview();invite_code::clear_joining();set_status("Join cancelled.");}
        else if(arg==1)join();
    }
    if(op==38)return earn(!rewards_allowed());
    if(op==121&&arg>=1&&arg<=5&&hosting&&party_active&&in_shared_run&&!town_session&&!fair::practice){
        earned(arg,1);
        fair::ignore_upgrade=arg<=4&&fair::mine.shop[drfair::Extra]>=arg;
    }
    if(op==123)fair::balance=std::clamp(arg,0,99);
    if(op==124)return lobby_id&&fair::practice;
    if(op==111)fair::best=std::clamp(arg,0,65535);
    if(op==47){if(journal::authority()&&party_active&&in_shared_run)run_ending=3;return run_ending==3;}
    if(op==48){
        if(run_ending){if(journal::authority())return_requested=true;else{uint8_t done=1;send_packet(peers[0],Type::ReturnLobby,&done,1);}}
        else if(!hosting&&party_active){uint8_t request=2;send_packet(peers[0],Type::ReturnLobby,&request,1);}
        return 0;
    }
    if(op==49)return run_ending!=0;
    if(op==50){if(journal::authority()&&party_active&&in_shared_run)run_ending=4;return run_ending==4;}
    if(op==46)return arg>=0&&arg<4&&may_copy_pick(seats[arg].character);
    if(op==39)extract_survivor(arg);
    if(op==43)return hosting&&in_shared_run&&party_active;
    if(op==44){
        return getenv("DRTC_RARE_QA_FILE")!=nullptr;
    }
    if(op==42&&hosting&&party_active&&in_shared_run&&arg>=0&&arg<run_achievements){
        if(!fair::practice)++fair::earned_achievements;
        uint8_t msg[5]{uint8_t(64+arg),1,0,0,0};broadcast(Type::StatGain,msg,sizeof(msg));
    }
    // Suppress the feature mod's automatic recruitment award only during
    // starting-party construction. Restore its cosmetic marker immediately.
    static int marked_start;
    if((op==40||op==41)&&hosting&&in_shared_run&&arg>0&&arg<256){
        auto c=FN(0x428ae0,uint8_t*,int)(arg);
        if(c){
            auto &flags=*reinterpret_cast<uint32_t*>(c+0x1fc);
            if(op==40&&!(flags&0x80000000u)){flags|=0x80000000u;marked_start=arg;}
            if(op==41&&marked_start==arg){flags&=0x7fffffffu;marked_start=0;}
        }
    }
    if(op==45&&hosting&&party_active&&in_shared_run&&arg>0&&arg<=1000000){
        uint8_t msg[5]{34};drnet::wr32(msg+1,uint32_t(arg));broadcast(Type::StatGain,msg,sizeof(msg));
    }
    if(op>=64&&op<98&&hosting&&party_active){
        int k=op-64;int64_t delta=int64_t(arg)-previous[k];previous[k]=arg;
        if(report_deltas&&delta>0&&delta<=1000000){
            uint8_t msg[5]{uint8_t(k)};drnet::wr32(msg+1,uint32_t(delta));broadcast(Type::StatGain,msg,sizeof(msg));
        }
    }
    return 0;
}
static void progression_tick(){
    using namespace progression;
    if(!hosting||!party_active){tracking=false;return;}
    auto now=GetTickCount64();
    if(!tracking||now>=sample_at||at_title()){
        report_deltas=tracking;eval_local("dr-read-counters");report_deltas=false;
        tracking=true;sample_at=now+500;
    }
}
static void extract_survivor(int id){
    using namespace mission;
    if(!hosting||!in_shared_run||town_session||!active||id<=0||id>255||fair::practice)return;
    for(int i=0;i<4;i++)if(character[i]==id&&(!i||peers[i-1].session.phase==drnet::Phase::Ready)&&
            progression::rewarded_epoch[i]!=epoch){
        auto c=FN(0x428ae0,uint8_t*,int)(id);
        if(!c||*(int*)(c+320)<=0||!field(c,0xd2))return;
        auto look=describe(c,true);
        if(!look.rare||!engine_valid(look))return;
        // Bringing a previously extracted survivor is never an award.
        for(const auto &s:seats)if(s.character.rare&&s.character.special==look.special&&s.character.large==look.large)return;
        broadcast(Type::Collect,(const uint8_t*)&look,sizeof(look));
        award_rare(look,false);progression::rewarded_epoch[i]=epoch;
    }
}

static const char *world_mode(){
    static char label[64];
    game_mode_name(progression::mode,label,sizeof(label));
    if(auto lock=strstr(label," (LOCKED)"))*lock=0;
    return *label?label:"Host selects before starting";
}
