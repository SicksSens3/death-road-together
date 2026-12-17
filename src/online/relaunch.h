// A local, expiring hint. Steam membership, identity, lobby owner, content,
// reserved slot, Run and the existing recovery barrier remain authoritative.
namespace relaunch {
static uint64_t lobby,refresh,ready_at,reread_at;
static unsigned title_frames;
static bool written;
static uint64_t seconds(){
    FILETIME t;GetSystemTimeAsFileTime(&t);
    return (uint64_t(t.dwHighDateTime)<<32|t.dwLowDateTime)/10000000;
}
static bool path(char (&out)[MAX_PATH]){
    return self_id&&config_dir[0]&&snprintf(out,sizeof(out),"%s\\recovery-%llu.ini",config_dir,
        (unsigned long long)self_id)<int(sizeof(out));
}
static void forget(){
    char file[MAX_PATH];
    if(written&&path(file))WritePrivateProfileStringA("Session","Guest",nullptr,file);
    written=false;owner=lobby=refresh=0;run=seat=0;
}
static bool pending(uint64_t id){return owner&&id&&lobby==id;}
static const char *key(unsigned i){return i==1?"drtc-hold-1":i==2?"drtc-hold-2":"drtc-hold-3";}
static void publish(int i,bool held){
    if(!hosting||!lobby_id||i<1||i>3)return;
    char value[16];snprintf(value,sizeof(value),"%u",held?run_serial:0);
    p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,key(i),value);
}
static bool match(uint64_t id){
    if(!pending(id)||title_frames<90||GetTickCount64()<ready_at||seat<1||seat>3||!run||!friend_and_allowed(owner))return false;
    char value[16];snprintf(value,sizeof(value),"%u",run);
    auto remote=p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,id,key(seat));
    return remote&&!strcmp(remote,value);
}
static void tick(){
    char file[MAX_PATH];if(!path(file))return;
    static bool checked;
    auto now=seconds();
    // Entering the replica on the first title frame freezes the game's startup
    // fade over the new world. Keep pumping the title through the transition.
    if(owner&&!lobby_id&&at_title()){
        if(title_frames<90)++title_frames;
        // A fast restart can read the lobby before the host has detected
        // the loss. Refresh only the pending preview, with its original
        // deadline. Never join directly on a metadata callback.
        const auto ms=GetTickCount64();
        if(!pending_call&&progression::stage==progression::Reading&&
           pending(progression::target)&&ms>=reread_at&&ms<progression::deadline){
            reread_at=ms+2000;
            p_SteamAPI_ISteamMatchmaking_RequestLobbyData(matchmaking,lobby);
        }
    }
    if(!checked&&(at_title()||lobby_id)){
        checked=true;
        char line[160]{};
        GetPrivateProfileStringA("Session","Guest","",line,sizeof(line),file);
        if(line[0]){
            WritePrivateProfileStringA("Session","Guest",nullptr,file);
            unsigned v,i,r,limit;unsigned long long id,host,stamp;
            if(!lobby_id&&!command&&!pending_call&&!preview_busy()&&!accepted_lobby&&
                sscanf(line,"%u %llu %llu %u %u %llu %u",&v,&id,&host,&i,&r,&stamp,&limit)==7&&
                v==drnet::Version&&id&&CSteamID(id).IsLobby()&&drnet::individual_steam_id(host)&&
                host!=self_id&&friend_and_allowed(host)&&i>0&&i<4&&r&&drjournal::current(stamp,now,limit)){
                title_frames=0;ready_at=GetTickCount64()+2400;reread_at=ready_at;
                preview_join(id);
                if(preview_busy())progression::deadline=GetTickCount64()+30000;
                if(preview_busy()){owner=host;lobby=id;seat=i;run=r;set_status("Checking your held seat...");}
            }
        }
    }
    if(hosting||!party_active||!remote_run||!lobby_id||run_ending){
        if(written)forget();
        return;
    }
    int i=local_slot();
    if(i<1||now<refresh||host_missing||peers[0].session.phase!=drnet::Phase::Ready)return;
    char line[160];snprintf(line,sizeof(line),"%u %llu %llu %d %u %llu %u",drnet::Version,
        (unsigned long long)lobby_id,(unsigned long long)host_id,i,remote_run,
        (unsigned long long)now,remote_wait?remote_wait:180);
    if(WritePrivateProfileStringA("Session","Guest",line,file))written=true;
    refresh=now+3;
}
}
