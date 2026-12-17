// Recovery runs on the main thread. Keep the transport pumping while the
// native state keeps its renderer and skips its simulation update.
namespace recovery {
using namespace drnet::recovery_wire;
using Handler=void(*)();
static Handler *slots,update,render;

static unsigned confirmed;
static void idle(){}
static void draw(){
    if(render)render();
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    const float scale=*(float*)0x4d14ac;
    if(resume_countdown.active()){
        const float x=FN(0x404e00,float,void)()*.5f,y=FN(0x404e20,float,void)()*.42f;
        const unsigned seconds=resume_countdown.seconds(GetTickCount64());
        char digit[2]={char('0'+seconds),0};
        static const float gold[3]={1.f,.85f,.25f},white[3]={1.f,1.f,1.f};
        if(seconds)start_countdown::text_at(digit,x,y,scale*6.f,gold,scale*1.5f);
        start_countdown::text_at(seconds?"RESUMING IN":"RESUMING...",x,y+(seconds?31.f*scale:0.f),
                                 scale*1.3f,white,scale*.65f);
        memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
        return;
    }
    // Leave the first line of the modal clear, including at 2x UI scale.
    const float top=eventvote::modal()?6.f:24.f;
    mission::set_position(20*scale,top*scale,scale);
    if((GetTickCount64()/450)%2)FN(0x409d20,void,float,float,float,float)(1,.2f,.2f,1);
    char who[96];journal::waiting(who,sizeof(who),hosting?waiting_seats:host_missing?1:journal::book.waiting);
    FN(0x474b80,void,const char*,int)(who,0);
    char line[96];auto elapsed=(GetTickCount64()-hold_since)/1000;
    if(hold_limit)snprintf(line,sizeof(line),"Reconnect: %u s   Esc: Skip wait",elapsed<unsigned(hold_limit)?unsigned(hold_limit-elapsed):0);
    else strcpy(line,"Waiting for reconnect   Esc: Skip wait");
    mission::set_position(20*scale,(top+13)*scale,scale);
    FN(0x474b80,void,const char*,int)(line,0);
    memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
}
static void unfreeze(){
    if(!slots)return;
    DWORD old;
    if(VirtualProtect(slots,2*sizeof(Handler),PAGE_READWRITE,&old)){
        slots[0]=update;slots[1]=render;DWORD unused;VirtualProtect(slots,2*sizeof(Handler),old,&unused);
        slots=nullptr;
    }
}
static void freeze(){
    auto current=state();if(!current)return;
    auto next=reinterpret_cast<Handler*>(uintptr_t(current))+1;
    if(next==slots)return;
    unfreeze();
    DWORD old;
    if(!VirtualProtect(next,2*sizeof(Handler),PAGE_READWRITE,&old))return;
    update=next[0];render=next[1];slots=next;next[0]=idle;next[1]=draw;
    DWORD unused;VirtualProtect(next,2*sizeof(Handler),old,&unused);
}
static bool send(Peer &p,Record op,uint32_t value){
    uint8_t wire[5]={uint8_t(op)};drnet::wr32(wire+1,value);
    return send_packet(p,Type::Recovery,wire,sizeof(wire));
}
static void notify(Record op,uint32_t value){
    for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready)send(p,op,value);
}
}
static int wait_option(int action){
    if(lobby_id&&!hosting)return remote_wait;
    eventvote::settings();auto path=eventvote::config;
    int seconds=std::clamp<int>(GetPrivateProfileIntA("Recovery","Seconds",120,path),120,300);
    bool unlimited=GetPrivateProfileIntA("Recovery","Indefinite",0,path)==1;
    if(!party_active&&action==1){
        char value[8];snprintf(value,sizeof(value),"%d",seconds>=300?120:std::min(300,seconds+30));
        if(WritePrivateProfileStringA("Recovery","Seconds",value,path))seconds=atoi(value);
    }
    if(!party_active&&action==2&&WritePrivateProfileStringA("Recovery","Indefinite",unlimited?"0":"1",path))unlimited=!unlimited;
    int selected=unlimited?0:seconds;
    if(hosting&&action&&!party_active)recovery::notify(recovery::Policy,selected);
    return selected;
}
static void announce_run(){
    if(!party_active){run_announced=false;return;}
    if(run_announced)return;
    if(!++run_serial)++run_serial;
    run_announced=true;recovery::notify(recovery::Run,run_serial);
}
static bool send_wait_policy(Peer &p){
    announce_run();
    return recovery::send(p,recovery::Run,party_active?run_serial:0)&&recovery::send(p,recovery::Policy,wait_option(0));
}
static const char *wait_label(){
    static char text[40];int seconds=wait_option(0);
    if(seconds)snprintf(text,sizeof(text),"Reconnect wait: %d seconds",seconds);
    else strcpy(text,"Reconnect wait: indefinite");
    return text;
}
static bool recovery_expired(){return drnet::recovery_wire::expired(hold_since,hold_limit,GetTickCount64());}
static void begin_hold(){
    if(hold_since)return;
    hold_limit=hosting?wait_option(0):remote_wait;hold_since=GetTickCount64();
    if(!hosting)mission::hold_view.begin(mission::own_prediction,mission::monotonic_us(),host_missing);
    // Invalidate every pending page, including those on still-connected seats.
    // An old reliable pick arriving after resume must have no session to mutate.
    if(game_mode&&mission::active)npcdlg::close_all();
    recovery::freeze();
}
static void end_hold(){
    if(!hosting&&eventvote::held_panel.prior.id)eventvote::end_linger();
    if(hold_since&&hosting&&eventvote::ballot.id)eventvote::ballot.deadline+=GetTickCount64()-hold_since;
    if(hold_since&&!hosting)eventvote::vote_deadline.resume(hold_since,GetTickCount64());
    if(hold_since&&eventvote::dice::roll.id)eventvote::dice::started+=GetTickCount64()-hold_since;
#ifdef DRTC_ROAD_BENCH
    if(hold_since&&animlog::enabled()){
        char l[96];snprintf(l,sizeof(l),"test: recovery hold ended after %llu ms",
                            (unsigned long long)(GetTickCount64()-hold_since));
        log_line(l);
    }
#endif
    mission::hold_view={};
    recovery::unfreeze();hold_since=0;waiting_seats=0;skip_wait=false;
    recovery::confirmed=0;resume_countdown={};restored_connection=false;
    mission::invalidate_char_cache();
}
static void hold_peer(int seat){
    if(!game_mode||!hosting||!party_active||!seats[seat].id)return;
    if(!hold_since||resume_countdown.active()){
        // Another drop during the countdown cancels that resume on all
        // seats. Keep the original hold time for paused ballot deadlines.
        begin_hold();if(!++hold_generation)++hold_generation;
        resume_countdown={};restored_connection=false;
        waiting_seats=recovery::confirmed=0;skip_wait=false;
    }
    unsigned bit=1u<<seat;
    if(!(waiting_seats&bit)){
        waiting_seats|=bit;
        for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready){
            p.playback={};p.seen_delay_ms=0;p.input_barrier=hold_generation;
            recovery::send(p,recovery::Hold,hold_generation);
            recovery::send(p,recovery::Barrier,hold_generation);
        }
    }
    recovery::confirmed&=~bit;
}
#ifdef DRTC_ROAD_BENCH
static bool trace_recovered_scene;
#endif
static void lose_host(){
    if(!host_missing){
#ifdef DRTC_ROAD_BENCH
        trace_recovered_scene=animlog::enabled();
#endif
        // Connection callbacks have finished by recovery_tick. Try there
        // immediately and back off only if the attempt actually fails.
        host_missing=true;recovery_retry={};resume_countdown={};remote_generation=0;present_guests=0;
        for(int i=1;i<4;i++)if(seats[i].id&&seats[i].id!=self_id)present_guests|=1u<<i;
    }
    begin_hold();
}
// An ordered check compares the committed frame on the guest with the
// exact scene sent for that seat. This checksum is diagnostic, not authority.
static uint32_t scene_digest(const drmission::Frame &frame,const drmission::TileRow *rows,const drmission::Actor *actors){
    if(!frame.number||frame.count>drmission::Capacity)return 0;
    uint32_t hash=2166136261u;
    auto add=[&](const void *data,size_t size){
        const auto *bytes=static_cast<const uint8_t*>(data);
        for(size_t i=0;i<size;i++)hash=(hash^bytes[i])*16777619u;
    };
    add(&frame,sizeof(frame));
    for(int i=0;i<drmission::Rows;i++){add(rows[i].sprite,sizeof(rows[i].sprite));add(&rows[i].solid,sizeof(rows[i].solid));}
    add(actors,frame.count*sizeof(*actors));
    return hash?hash:1;
}
static bool check_scene(Peer &p,const drmission::Frame &frame,const drmission::TileRow *rows,const drmission::Actor *actors){
    auto now=GetTickCount64();
    if(p.scene_probe||(!p.repairing_scene&&now<p.scene_probe_at+1000))return true;
    p.scene_probe=scene_digest(frame,rows,actors);p.scene_probe_at=now;
    return recovery::send(p,recovery::SceneCheck,p.scene_probe);
}
static bool recovery_record(Peer &p,const drnet::Packet &packet){
    using namespace recovery;
    uint32_t value=drnet::rd32(packet.body+1);
    switch(packet.body[0]){
    case SceneCheck:{
        const auto &s=mission::replica.shown;
        const bool match=scene_digest(s.header,s.tiles,s.actors)==value;
#ifdef DRTC_ROAD_BENCH
        if(trace_recovered_scene){
            if(match)trace_recovered_scene=false;
            char line[128];snprintf(line,sizeof(line),"test: recovery scene %s frame %u room %u actors %u",
                                    match?"matched":"differed",s.header.number,s.header.room,s.header.count);
            log_line(line);
        }
#endif
        return send(p,match?SceneOK:SceneMismatch,value);
    }
    case SceneOK:case SceneMismatch:{
        if(!p.scene_probe||p.scene_probe!=value)return true; // Superseded check.
        p.scene_probe=0;
        if(packet.body[0]==SceneOK){p.repairing_scene=false;return true;}
        if(!mission::active||vote_showing()||!mission::panel::in_mission())return true;
        if(p.repairing_scene)return false;
        p.repairing_scene=true;p.has_view=false;
        mission::published_actors[1+int(&p-peers)]={};
        mission::invalidate_char_cache();
        hold_peer(1+int(&p-peers));
        return recovery_snapshot(p);
    }
    case Run:
        if(hosting)return false;
        if(verify_returning_run&&(!remote_run||value!=remote_run)){
            leave(true);set_status("The interrupted run has ended. Join a new lobby to continue.");return true;
        }
        verify_returning_run=false;remote_run=value;return true;
    case Policy:
        if(hosting||(value&&(value<120||value>300)))return false;
        remote_wait=int(value);return true;
    case Hold:
        if(hosting||!party_active||!value)return false;
        if(value!=remote_generation)resume_countdown={};
        remote_generation=value;mission::invalidate_char_cache();begin_hold();return true;
    case ResumeInFive:
        if(hosting)return false;
        if(hold_since&&!host_missing&&resume_countdown.begin(value,remote_generation,GetTickCount64())){
            skip_wait=false;
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())log_line("test: resume countdown started");
#endif
        }
        return true;
    case Continue:
        if(hosting)return false;
        if(value==remote_generation&&!host_missing){
            // Only the first matching Continue ends this hold. A duplicate
            // must not erase fresh inputs that were sent after resuming.
            if(hold_since&&mission::replica.shown.header.number){
#ifdef DRTC_ROAD_BENCH
                if(animlog::enabled())animlog::event(animlog::open(save_dir),mission::monotonic_us(),
                    "resume-rebase",int(mission::own_prediction.count),int(mission::own_prediction.valid),
                    int(mission::replica.shown.header.tick));
#endif
                mission::own_prediction.resume_after_hold();
                mission::own_clock3=0;
            }
            end_hold();
            // A road or ballot recovery can have no mission snapshot.
            if(state()==(int)(uintptr_t)mission::guest_state&&!mission::replica.shown.header.number)
                mission::clear_view();
        }
        return true;
    case Skip:
        if(!hosting)return false;
        if(hold_since&&!resume_countdown.active()&&value==hold_generation)skip_wait=true;
        return true;
    case Barrier:
        if(hosting||!hold_since||value!=remote_generation)return false;
        return send(p,Applied,value);
    case Applied:
        if(!hosting)return false;
        if(p.repairing_scene)return true;
        if(p.input_barrier==value)p.input_barrier=0;
        if(hold_since&&value==hold_generation)confirmed|=1u<<(1+int(&p-peers));
        return true;
    default:return false;
    }
}
static bool recovery_snapshot(Peer &p){
    using namespace mission;
    if(!hold_since)return true;
    int seat=1+int(&p-peers);
    for(int i=0;i<8;i++){
        auto entry=read_crew(i);
        if(!send_packet(p,Type::CrewEntry,&entry,sizeof(entry)))return false;
        p.last_crew[i]=entry;
    }
    if(active&&!vote_showing()){
        ++frame;int n=collect();
        if(!publish(p,seat,n))return false;
    }
    p.playback={};p.seen_delay_ms=0;p.input_barrier=hold_generation;
    return recovery::send(p,recovery::Hold,hold_generation)&&recovery::send(p,recovery::Barrier,hold_generation);
}
static void recovery_tick(){
    using namespace recovery;
    auto now=GetTickCount64();
    if(hosting&&lobby_id)announce_run();
    if(!party_active||!lobby_id){if(hold_since)end_hold();return;}
    if(hosting){
        for(int i=0;i<3;i++){
            auto &p=peers[i];if(p.session.phase!=drnet::Phase::Ready)continue;
            auto applied=p.last_applied?p.last_applied:p.connected_at;
            if(!(waiting_seats&(1u<<(i+1)))&&(now>applied+6000||(p.scene_probe&&now>p.scene_probe_at+6000))){
                hold_peer(i+1);
            }
        }
    }
    if(!hold_since)return;
    freeze();
    bool expired=drnet::recovery_wire::expired(hold_since,hold_limit,now);
    if(!hosting){
        if(host_missing){
            bool online=p_SteamAPI_ISteamUser_BLoggedOn(user)&&member(self_id);
            bool departed=false;
            if(online)for(int i=1;i<4;i++)if((present_guests&(1u<<i))&&!member(seats[i].id))departed=true;
            if(expired||skip_wait||departed){leave(true);set_status("Host recovery ended. Continue from the host's saved game in a new lobby.");return;}
            if(recovery_retry.poll(now,peers[0].connection!=0)){
                if(p_SteamAPI_ISteamUser_BLoggedOn(user)&&member(self_id)&&
                   p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id)==host_id&&
                   lobby_pack_matches()&&allowed(host_id,true))reconnect_owner();
            }
        }else if(skip_wait&&remote_generation){send(peers[0],Skip,remote_generation);skip_wait=false;}
        return;
    }
    for(int seat=1;seat<4;seat++)if(!seats[seat].id)waiting_seats&=~(1u<<seat);
    if(!expired&&!skip_wait&&(authority_lost||(waiting_seats&~confirmed)))return;
    if(authority_lost||session_abandoned){
        end_hold();eval_local("quit-to-title");leave(true);set_status("Session ended. Continue from the host's saved checkpoint.");return;
    }
    if(resume_countdown.active()){
        if(resume_countdown.seconds(now))return;
    }else if(restored_connection&&!expired&&!skip_wait&&!(waiting_seats&~confirmed)){
        resume_countdown.begin(hold_generation,hold_generation,now);
        notify(ResumeInFive,hold_generation);
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())log_line("test: resume countdown started");
#endif
        return;
    }else if(expired||skip_wait){
        for(int i=0;i<3;i++)if((waiting_seats&~confirmed)&(1u<<(i+1))){
            skipped_members[i]=seats[i+1].id;
            if(peers[i].connection)close_connection(peers[i],"Recovery wait ended",1004);
            seats[i+1]={};
        }
        push_roster();
    }
    notify(Continue,hold_generation);end_hold();
}

// This account-local hint contains no campaign data. Native Continue Game
// remains the only path that loads the original host's checkpoint.
static void checkpoint_notice_tick(){
    static bool checked,marked;
    if(!self_id||!config_dir[0])return;
    char path[MAX_PATH];
    if(snprintf(path,sizeof(path),"%s\\recovery-%llu.ini",config_dir,(unsigned long long)self_id)>=int(sizeof(path)))return;
    if(!checked&&at_title()){
        checked=true;
        if(GetPrivateProfileIntA("Session","Hosting",0,path)){
            show_invite_status("Previous host session ended. Host a new lobby and use Continue Game for your last checkpoint.");
            WritePrivateProfileStringA("Session","Hosting","0",path);
        }
    }
    bool active=hosting&&party_active&&in_shared_run;
    if(active!=marked&&WritePrivateProfileStringA("Session","Hosting",active?"1":"0",path))marked=active;
}
