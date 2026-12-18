namespace lobbytools {
using namespace drjoin;
static bool allow_drop,changed,news_checked;
static unsigned local,day;
static uint64_t next_pub,live_lobby;
static Details offer;
static char summary[1024],previous[170],presence[110],cached_connect[64];
static bool compatible;
#ifdef DRTC_ROAD_BENCH
static bool mismatch_checked;
#endif
static bool can_drop(uint64_t pending=0){
    if(!hosting||!party_active||!in_shared_run||!open_lobby||!allow_drop||run_ending||
       hold_since||recovery_lobby||vote_showing()||mission::panel::opened||eventvote::modal())return false;
    int free=0,bots=0;
    for(int i=1;i<4;i++){
        if(peers[i-1].connection&&!seats[i].id&&peers[i-1].peer_id!=pending)return false;
        if(!seats[i].id)++free;
    }
    for(int i=0;i<(mission::active?4:8);i++){
        int ch=mission::road_team[i];
        if(mission::field_npc(ch)&&(!mission::active||mission::crew_body(ch)))++bots;
    }
    return free&&bots;
}
static void assign_bot(int seat){
    mission::assign_living();
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_LATE_FRIEND"))
        log_line(mission::alive_on_team(mission::character[seat])?"test: late friend took live NPC":"test: late friend unassigned");
#else
    (void)seat;
#endif
}
static void closed(){changed=false;}
static bool permitted(uint64_t id){return can_drop(id)&&friend_and_allowed(id)&&!removed(id);}
static void rich(const char *key,const char *value){
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM"))return;
#endif
    static auto set=resolve<bool(__cdecl*)(void*,const char*,const char*)>(api,"SteamAPI_ISteamFriends_SetRichPresence");
    if(set&&friends_api)set(friends_api,key,value);
}
static void clear(){
    if(live_lobby){rich("connect",nullptr);rich("status",nullptr);}
    presence[0]=cached_connect[0]=previous[0]=0;
    live_lobby=next_pub=0;day=0;changed=false;
}
static unsigned feature_set(){
    char path[MAX_PATH];
    auto has=[&](const char *key){
        int n=snprintf(path,sizeof(path),"%s\\deathforth\\mods\\%s.df",game_dir,key);
        return n>0&&size_t(n)<sizeof(path)&&GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES;
    };
    // Legacy all-in-one installs omit the marker loader.
    if(!has("modular")&&has("vehicle-seats")&&has("cheats"))return All;
    unsigned result=0;
    for(unsigned i=0;i<Count;i++){
        char p[MAX_PATH];
        int n=snprintf(p,sizeof(p),"%s\\deathforth\\mods\\features\\%s.df",game_dir,file[i]);
        if(n>0&&size_t(n)<sizeof(p)&&GetFileAttributesA(p)!=INVALID_FILE_ATTRIBUTES)result|=1u<<i;
    }
    return result;
}
static void remember(){
    if(!hosting&&lobby_id&&host_id&&friend_and_allowed(host_id)){
        // Local account profile only. No Steam account IDs, friend codes or keys.
        char id[32];snprintf(id,sizeof(id),"%llu",(unsigned long long)lobby_id);
        WritePrivateProfileStringA("Session","LastLobby",id,presentation_path);
    }
}
static void tick(uint64_t now){
    if(!lobby_id||!available||!matchmaking||now<next_pub)return;
    next_pub=now+1000;
    if(!live_lobby){live_lobby=lobby_id;local=feature_set();}
    if(hosting&&party_active&&open_lobby&&recovery_lobby&&!hold_since&&!authority_lost){
        bool complete=true;
        for(int i=1;i<4;i++)if(seats[i].id&&peers[i-1].session.phase!=drnet::Phase::Ready)complete=false;
        if(complete&&allow_drop&&p_SteamAPI_ISteamMatchmaking_SetLobbyType(matchmaking,lobby_id,k_ELobbyTypeFriendsOnly)){
            changed=false;recovery_lobby=false;
        }
    }
    unsigned n=0;for(auto &s:seats)if(s.id)n++;
    if(!n)return;
    bool drop=can_drop();
    if(hosting){
        if(party_active&&in_shared_run&&!hold_since){
            eval_local("road{ road-trip-days }");
            day=unsigned(std::clamp(eventvote::rule_pop(),1,255));
        }else if(!party_active)day=0;
        if(!hold_since&&drop!=changed&&(!recovery_lobby||!drop)){
            if(party_active){if(joinable(drop))changed=drop;}else changed=false;
        }
        eventvote::settings();
        static unsigned flags,car,season,deploy,fit,rare;
        if(!hold_since){
            eval_local("dr-online-read-rules");
            season=unsigned(std::clamp(eventvote::rule_pop(),0,6));
            car=unsigned(std::clamp(eventvote::rule_pop(),1,30));
            flags=unsigned(eventvote::rule_pop())&63;
            eval_local("dr-preview-options");
            rare=eventvote::rule_pop()!=0;fit=eventvote::rule_pop()!=0;
            deploy=unsigned(std::clamp(eventvote::rule_pop(),0,8));
        }
        char text[120];snprintf(text,sizeof(text),"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",local,
            unsigned(std::clamp(selected_game_mode(),0,255)),day,n,unsigned(eventvote::mode),
            unsigned(eventvote::seconds),flags,unsigned(drop),car,season,deploy,fit,rare);
        if(strcmp(previous,text)){
            auto set=[&](const char *key,const char *v){return p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,key,v);};
            if(set("drtc-version",release_tag_valid(update::installed)?update::installed:"0.0.0")&&set("drtc-details",text))
                strcpy(previous,text);
        }
    }else{
        Details data{};
        if(data.parse(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-details")))day=data.day;
    }
    char status[110],link[64]{};
    if(day)snprintf(status,sizeof(status),"Death Road Together: Day %u, %u/4 players",day,n);
    else snprintf(status,sizeof(status),"Death Road Together: %s, %u/4 players",town_session?"Zombo Town":"Lobby",n);
    if(hosting&&open_lobby&&(!party_active||drop)&&!hold_since&&n<4)
        snprintf(link,sizeof(link),"+connect_lobby %llu",(unsigned long long)lobby_id);
    if(strcmp(status,presence)){rich("status",status);strcpy(presence,status);}
    if(strcmp(link,cached_connect)){rich("connect",link[0]?link:nullptr);strcpy(cached_connect,link);}
}
static void format(const Details &data){
    char mode[64]{};game_mode_name(int(data.mode),mode,sizeof(mode));
    char when[18]="Lobby";if(data.day)snprintf(when,sizeof(when),"Day %u",data.day);
    int len=snprintf(summary,sizeof(summary),"%s / %s / %u of 4%s\nVote %s, %us / Cheats %s\n",
        mode[0]?mode:"Game",when,data.players,data.drop?" / Drop-in":"",data.vote==0?"Timed":data.vote==1?"Host":"First",data.seconds,data.flags?"ON":"OFF");
    const char *names[]={"God mode","Stamina","Freeze","Car","Prechoice","Recruitment"};
    for(unsigned i=0;i<6;i++)if(data.flags&(1u<<i))len+=snprintf(summary+len,sizeof(summary)-len,"%s  ",names[i]);
    if(data.flags&8)len+=snprintf(summary+len,sizeof(summary)-len,"#%u ",data.car);
    if(data.season)len+=snprintf(summary+len,sizeof(summary)-len,"Season %u ",data.season);
    if(data.flags||data.season)summary[len++]='\n';
    if((data.features&8)&&data.deploy)len+=snprintf(summary+len,sizeof(summary)-len,"Raid limit %u / Fit car %s\n",data.deploy,data.fit?"ON":"OFF");
    if(data.features&16)len+=snprintf(summary+len,sizeof(summary)-len,"Rare recruitment %s\n",data.rare?"ON":"OFF");
    const unsigned diff=data.features^local;
    if(!diff)len+=snprintf(summary+len,sizeof(summary)-len,"Features: %s",local?"":"Standard game");
    for(unsigned i=0;i<Count;i++){
        const unsigned bit=1u<<i;
        if(!((diff?diff:local)&bit))continue;
        len+=snprintf(summary+len,sizeof(summary)-len,diff?(local&bit?"You have %s, host does not.\n":"Host has %s, you do not.\n"):"%s  ",name[i]);
    }
    if(!diff&&!compatible)snprintf(summary+len,sizeof(summary)-len,"\nFiles differ. Update both copies and check the pack version.");
}
static bool verified(uint64_t id){
    Details data{};
    return data.parse(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,id,"drtc-details"))&&
        data.same(offer);
}
static bool confirm(uint64_t id,const char *protocol,const char *pack){
    using namespace progression;
    auto get=[&](const char *key){return p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,id,key);};
    const char *remote=get("drtc-version");
    bool known=remote&&release_tag_valid(remote)&&strcmp(remote,"0.0.0");
    bool ours=release_tag_valid(update::installed);
    if(strcmp(protocol,drnet::VersionText)||(known&&ours&&update::compare(remote,update::installed)!=0)){
        char text[174];
        const char *action=known&&ours&&update::compare(remote,update::installed)<0?"Ask the host to press UPDATE.":"Check UPDATE on both games.";
        snprintf(text,sizeof(text),"Host %s (p%.3s), you %s (p%s). %s",known?remote:"older build",
            strspn(protocol,"0123456789")==strlen(protocol)?protocol:"?",ours?update::installed:"local build",drnet::VersionText,action);
        clear_preview();invite_code::clear_joining();show_invite_status(text);return false;
    }
    Details data{};
    if(!data.parse(get("drtc-details")))return false;
    if(stage==Reviewed&&!data.same(offer))stage=Reading;
    local=feature_set();
#ifdef DRTC_ROAD_BENCH
    if(!mismatch_checked&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_MISSING_SEATS"))local&=~8u;
#endif
    compatible=!strcmp(pack,dr_content_fingerprint_hex)&&local==data.features;
    lobbytools::offer=data;format(data);
    if(compatible&&(stage==Reviewed||relaunch::pending(id)))return true;
#ifdef DRTC_ROAD_BENCH
    if(compatible&&getenv("DRTC_FAKE_STEAM")&&!getenv("DRTC_TEST_JOIN_DETAILS"))return true;
#endif
    stage=DetailsOpen;dismiss_local_panel();eval_local("dr-join-details");return false;
}
static void prompt(){
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_JOIN_DETAILS")&&progression::stage==progression::DetailsOpen){
        static uint64_t until;
        if(!until){until=GetTickCount64()+(getenv("DRTC_TEST_MISSING_SEATS")?6000:1700);log_line("test: reviewing host settings");}
        // Exercise the real first choice in the 16:9 host settings panel.
        // Only address our own SDL queue, never the desktop cursor.
        if(getenv("DRTC_TEST_MATCH_CLICK")&&(compatible||local!=offer.features)){
            static unsigned step;
            static uint64_t due=GetTickCount64()+5000;
            if(step>=3||GetTickCount64()<due)return;
            auto lib=GetModuleHandleA("SDL2.dll");
            auto window=resolve<void*(__cdecl*)()>(lib,"SDL_GL_GetCurrentWindow");
            auto id=resolve<uint32_t(__cdecl*)(void*)>(lib,"SDL_GetWindowID");
            auto push=resolve<int(__cdecl*)(void*)>(lib,"SDL_PushEvent");
            void *win=window?window():nullptr;
            if(!win||!id||!push)return;
            uint32_t e[14]{};
            e[0]=0x400+step;e[2]=id(win);
            e[5]=uint32_t(FN(0x404e00,float,void)()*.25f);
            e[6]=uint32_t(FN(0x404e20,float,void)()*.89f);
            if(!step)e[7]=1;else e[4]=step==1?0x10101:0x10001;
            if(push(e)==1&&++step==3)log_line(compatible?"test: clicked CONTINUE":"test: clicked MATCH HOST");
            due=GetTickCount64()+150;return;
        }
        if(!compatible&&getenv("DRTC_TEST_MISSING_SEATS")&&GetTickCount64()>=until){
            log_line("test: feature mismatch blocked");
            mismatch_checked=true;
            dismiss_local_panel();progression::stage=progression::Reading;progression::deadline=GetTickCount64()+12000;until=0;return;
        }
        if(getenv("DRTC_TEST_LATE_FRIEND")){
            Details d{};
            if(!d.parse(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,progression::target,"drtc-details"))||!d.drop||!d.day)return;
        }
        if(compatible&&GetTickCount64()>=until){dismiss_local_panel();action(115,1);until=0;}
        return;
    }
#endif
    if(news_checked||!at_title()||!release_tag_valid(update::installed)||lobby_id||pending_call||preview_busy()||command)return;
    news_checked=true;
    char last[48]{};GetPrivateProfileStringA("Session","LastVersion","",last,sizeof(last),presentation_path);
    if(strcmp(last,update::installed)){
#ifdef DRTC_ROAD_BENCH
        if(!getenv("DRTC_FAKE_STEAM"))
#endif
        eval_local("dr-whats-new");
    }
    WritePrivateProfileStringA("Session","LastVersion",update::installed,presentation_path);
}
static int action(int op,int arg){
    using namespace progression;
    if(op==113){
        if(arg==1&&!party_active&&(hosting||!lobby_id))allow_drop=!allow_drop;
        return allow_drop;
    }
    if(op==114){
        char id[32]{};GetPrivateProfileStringA("Session","LastLobby","",id,sizeof(id),presentation_path);
        if(!*id||strspn(id,"0123456789")!=strlen(id)||strlen(id)>20)return 0;
        CSteamID lobby(strtoull(id,nullptr,10));if(!lobby.IsValid()||!lobby.IsLobby())return 0;
        if(arg==1&&!lobby_id&&!party_active)queue_invite(lobby,0);
        return 1;
    }
    if(op==115&&stage==DetailsOpen){
        if(arg==1&&compatible){stage=Reviewed;deadline=GetTickCount64()+12000;return 1;}
        if(arg==2&&!compatible&&local!=lobbytools::offer.features){
            char nonce[34]{},request[MAX_PATH]{};
            auto len=GetEnvironmentVariableA("DRTC_FEATURE_SWITCH",nonce,sizeof(nonce));
            int n=snprintf(request,sizeof(request),"%s\\%.32s.ini",save_dir,nonce);
            const char *path=len==32&&strspn(nonce,"0123456789abcdef")==32&&n>0&&n<int(sizeof(request))?request:nullptr;
            const char *hash=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,target,"drtc-online-pack");
            if(path&&hash&&strlen(hash)==64&&strspn(hash,"0123456789abcdef")==64){
                char line[96];snprintf(line,sizeof(line),"%u %s %llu",lobbytools::offer.features,hash,(unsigned long long)target);
                if(WritePrivateProfileStringA("Match","Selection",line,path)){
                    show_invite_status("Confirm quit to restart with the matching local features.");
                    if(auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent")){
                        uint32_t event[14]={0x100};push(event);
                    }
                }
            }else show_invite_status("Use the current Online launcher to switch features.");
        }
        clear_preview();invite_code::clear_joining();
    }
    if(op==116)return compatible?1:local!=lobbytools::offer.features?2:0;
    return 0;
}
}