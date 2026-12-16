namespace progression {
// Published only while the host is accepting joins. These are shop levels,
// never currency, stats, rare IDs, achievements, or a serialized save.
struct Shop { uint8_t level[58]{}; };
static constexpr char metadata[]="drtc-online-shop";
static Shop sampled,offer;
static uint64_t target,deadline;
enum Stage {Idle,Reading,Confirming,Joining};
static Stage stage;
static bool remember_off;
static bool warnings(){
    eventvote::settings();
    return GetPrivateProfileIntA("Progress","WarnBeforeUpgradeMerge",1,eventvote::config)!=0;
}
static bool warning(bool on){
    eventvote::settings();
    return WritePrivateProfileStringA("Progress","WarnBeforeUpgradeMerge",on?"1":"0",eventvote::config)!=0;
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
    Shop own=local_shop();offer=remote;
    bool warn=rewards_allowed()&&warnings()&&memcmp(&own,&offer,sizeof(Shop));
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_CONFIRM_JOIN")&&getenv("DRTC_FAKE_STEAM"))warn=true;
#endif
    if(warn){
        stage=Confirming;dismiss_local_panel();eval_local("dr-upgrade-warning");
    }else join();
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
    stage=Idle;target=deadline=0;offer={};remember_off=false;
}
static bool publish_shop(){
    using namespace progression;
    char digits[2*sizeof(Shop)+1];encode_shop(local_shop(),digits);
    auto old=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,metadata);
    return (old&&!strcmp(old,digits))||p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,metadata,digits);
}
static void preview_join(uint64_t id){
    using namespace progression;
    clear_preview();
    if(!p_SteamAPI_ISteamMatchmaking_RequestLobbyData(matchmaking,id)){invite_code::clear_joining();show_invite_status("Cannot read this lobby's upgrades.");return;}
    target=id;deadline=GetTickCount64()+12000;stage=Reading;
    set_status("Checking lobby upgrades before joining...");
}
static void preview_tick(){
    using namespace progression;
    if(stage!=Reading)return;
    if(GetTickCount64()>deadline){clear_preview();invite_code::clear_joining();show_invite_status("Cannot verify lobby upgrades. Check the host's online version.");return;}
    auto data=[&](const char *key){return p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,target,key);};
    auto version=data("drtc-online-protocol");auto pack=data("drtc-online-pack");
    if(!version||!*version||!pack||!*pack)return;
    if(strcmp(version,drnet::VersionText)||strcmp(pack,dr_content_fingerprint_hex)){
        clear_preview();invite_code::clear_joining();show_invite_status("Different online version or installed mod pack.");return;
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
    auto own=local_shop();
    for(size_t i=0;i<sizeof(Shop);i++)if(offer.level[i]>own.level[i]&&rewards_allowed()){eval_local("dr-merge-shop");break;}
    if(remember_off)warning(false);
    clear_preview();
}
static const char *warning_label(){
    return progression::warnings()?"Upgrade warning: ON":"Upgrade warning: OFF";
}
static bool rewards_allowed(){
    eventvote::settings();
    return GetPrivateProfileIntA("Progress","ReceiveRewards",0,eventvote::config)==1;
}
static constexpr int run_achievements=50;
static bool shared_progress(const drnet::Packet &packet){
    int key=packet.body[0];auto delta=drnet::rd32(packet.body+1);
    if(hosting||!delta||delta>1000000||!(key<=34||(key>=64&&key<114&&delta==1)))return false;
    if(!rewards.stat(key,delta))return true;
    if(key>=64&&key<64+run_achievements&&delta==1){
        if(party_active&&guest_on_road){char cmd[54];snprintf(cmd,sizeof(cmd),"%d dr-earned-achievement",key-64);eval_local(cmd);}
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
    if(op==36&&stage==Joining&&arg>=0&&arg<int(sizeof(Shop)))return offer.level[arg];
    if(op==37&&stage==Confirming){
        if(!arg){clear_preview();invite_code::clear_joining();set_status("Join cancelled.");}
        else if(arg==1||arg==2){remember_off=arg==2;join();}
    }
    if(op==38)return warning(!warnings());
    if(op==47){if(hosting&&party_active&&in_shared_run)run_ending=3;return run_ending==3;}
    if(op==48){
        if(run_ending){if(hosting)return_requested=true;else{uint8_t done=1;send_packet(peers[0],Type::ReturnLobby,&done,1);}}
        else if(!hosting&&party_active){uint8_t request=2;send_packet(peers[0],Type::ReturnLobby,&request,1);}
        return 0;
    }
    if(op==49)return run_ending!=0;
    if(op==50){if(hosting&&party_active&&in_shared_run)run_ending=4;return run_ending==4;}
    if(op==46)return arg>=0&&arg<4&&may_copy_pick(seats[arg].character);
    if(op==39)extract_survivor(arg);
    if(op==43)return hosting&&in_shared_run&&party_active;
    if(op==44){
        return getenv("DRTC_RARE_QA_FILE")!=nullptr;
    }
    if(op==42&&hosting&&party_active&&in_shared_run&&arg>=0&&arg<run_achievements){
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
    if(!hosting||!in_shared_run||town_session||!active||id<=0||id>255)return;
    for(int i=0;i<4;i++)if(character[i]==id&&(!i||peers[i-1].session.phase==drnet::Phase::Ready)&&
            progression::rewarded_epoch[i]!=epoch){
        auto c=FN(0x428ae0,uint8_t*,int)(id);
        if(!c||*(int*)(c+320)<=0||!field(c,0xd2))return;
        auto look=describe(c,true);
        if(look.rare&&engine_valid(look)&&(i?send_packet(peers[i-1],Type::Collect,&look,sizeof(look)):receive_rare(look)))
            progression::rewarded_epoch[i]=epoch;
    }
}
