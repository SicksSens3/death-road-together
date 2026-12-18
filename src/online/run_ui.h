#if defined(DRTC_ROAD_BENCH) && defined(DRTC_PRODUCTION_BUILD)
#error "Select road bench or production."
#endif
// A terminal screen is navigation. Every participant, including a spectator,
// can return the finished party to its existing lobby.
static RoadState host_road_state(){
    if(!lobby_id||!party_active||!in_shared_run||run_ending||vote_showing())return RoadUnavailable;
    auto driving=[](int s){return s==0x4d1364||s==0x4d1374;};
    if(driving(state()))return RoadDriving;
    int depth=*(int*)0x86db90;
    if(state()==0x4d14ec&&*(int*)0x87b164==0x4b4420&&depth>0&&depth<=20&&
       driving(((int*)0x86db40)[depth-1]))return RoadPaused;
    return RoadUnavailable;
}
static void set_road_pause(RoadState desired){
    auto current=host_road_state();
    if(current==RoadDriving&&desired==RoadPaused)FN(0x48ae20,void,int)(0x4b4420);
    if(current==RoadPaused&&desired==RoadDriving)FN(0x4749f0,void,void)();
}
static bool receive_road_pause(unsigned value,int seat){
    if(value>RoadPaused||(hosting&&value==RoadUnavailable))return false;
    if(hosting){
        if(value==RoadPaused&&host_road_state()==RoadDriving)journal::road_pauser=seat;
        set_road_pause(RoadState(value));
    }
    else if(party_active&&guest_on_road&&!run_ending)road_state=RoadState(value);
    return true;
}
static bool road_pause_key(){
    RoadState current=hosting?host_road_state():road_state;
    if(current==RoadUnavailable)return false;
    RoadState desired=current==RoadDriving?RoadPaused:RoadDriving;
    if(hosting){journal::road_pauser=0;set_road_pause(desired);}
    else{
        if(!at_title()||!guest_on_road||run_ending||vote_showing())return false;
        send_packet(peers[0],Type::RoadPause,&desired,1);
    }
    return true;
}
static bool receive_return(unsigned action){
    if(!hosting||action<1||action>2)return false;
    if(!party_active)return true; // A second player may click as the party returns.
    if(run_ending)return_requested=true;
    else if(action==2&&!eventvote::modal())quit_requested=true;
    return true;
}
static bool receive_activity(unsigned activity){
    if(hosting||activity>drnet::DefeatWithSiegeCaption)return false;
    const bool siege_defeat=activity==drnet::DefeatWithSiegeCaption;
    if(siege_defeat)activity=4;
    if(activity==6){host_setting_up=!party_active;return true;} // the host is in the start menus
    // Protocol 44: the whole team is dead and the host's death fade began (0x9d62a4 from 300); the guest dims its view
    // the same way until the game-over screen (Activity 4).
    if(activity==7){if(party_active&&!mission::death_fade_at)mission::death_fade_at=GetTickCount64();return true;}
    host_setting_up=false;
    if(activity!=3&&activity!=4)mission::release_ending();
    if(activity==5){leave();set_status("The host removed you from the lobby.");return true;}
    if(activity==3||activity==4){
        if(!party_active||!guest_on_road)return false;
        eventvote::clear_prompt();run_ending=activity;
        // A loss over a location keeps the view for the game-over screen (run tick), as the host's game does.
        if(activity==4&&mission::ending_view_live()){
            mission::ending.hold=true;
            mission::defeat_siege_caption=siege_defeat;
        }
        else mission::clear_view();
        return true;
    }
    if(!activity)reset_road_scenery();
    if(!activity&&party_active){
        eventvote::clear_prompt();mission_reset();
        if(!at_title())eval_local("quit-to-title");
    }
    if(activity!=2)eventvote::end_linger(); // a location starts: the panel kept up since the vote goes first
    if(!party_active&&activity==2)fair::begin_totals();
    reset_run_navigation();party_active=activity!=0;guest_on_road=activity==2;town_session=activity==1;
    return true;
}
// Death Road Together (Protocol 32): the host's driving HUD for guests. The host reads its own HUD widgets (road
// messages 0x4b6c00, the supplies row) and the gauges' native words; guests draw them.
static drroad::Hud road_hud{},road_hud_sent{};
static uint64_t road_hud_at;
static void copy_text(char *dst,size_t n,const char *src){
    size_t i=0;
    for(;src&&src[i]&&i+1<n;++i){const auto u=uint8_t(src[i]);dst[i]=(u>=32&&u!=127)?src[i]:' ';}
    memset(dst+i,0,n-i);
}
static uint64_t road_drawn_at; // the host's last frame on a road screen
static uint8_t host_away(){const int s=state();return s!=0x4d1364&&s!=0x4d1374;} // Protocol 40
// The title and driving screens share the native layer renderer. The host's
// slots can change as they pass offscreen, so publish only layers that differ.
struct NativeRoadTile {drroad::SceneryTile tile;uint32_t unused;};
struct NativeRoadLayer {
    NativeRoadTile tiles[drroad::Tiles];
    int32_t base,stride;
    uint32_t unused;
    float parallax;
};
static_assert(sizeof(NativeRoadTile)==0x18&&sizeof(NativeRoadLayer)==0x190);
static_assert(offsetof(NativeRoadLayer,parallax)==0x18c);
static drroad::SceneryLayer road_layers[drroad::Layers],guest_road_layers[drroad::Layers];
static uint64_t road_layer_revision[drroad::Layers],next_road_revision;
static uint32_t road_generation,guest_road_generation;
static uint8_t guest_road_layers_ready;
static uint64_t road_scenery_at;
static drroad::Motion road_motion_sent,guest_road_motion;
static drroad::TripClock road_trip;
#ifdef DRTC_ROAD_BENCH
static drroad::TripClock unadjusted_trip;
#endif
static drroad::WeatherClock road_weather_clock;
static drroad::Rain road_rain;
static void reset_road_scenery(){
    road_weather_clock={};road_rain.count=0;road_rain.generation=0;
    guest_road_generation=0;guest_road_layers_ready=0;
    guest_road_motion={};road_trip={};
#ifdef DRTC_ROAD_BENCH
    unadjusted_trip={};
#endif
}
static bool receive_road_motion(const drnet::Packet &packet,uint64_t now,bool stale){
    drroad::Motion motion{};memcpy(&motion,packet.body,sizeof(motion));
    if(!drroad::valid(motion))return false;
    if(stale)return true;
    road_trip.accept(motion,now,peers[0].heartbeat_rtt_ms);
#ifdef DRTC_ROAD_BENCH
    unadjusted_trip.accept(motion,now,0);
#endif
    guest_road_motion=motion;
    return true;
}
static bool receive_road_scenery(const drnet::Packet &packet){
    drroad::SceneryLayer layer{};memcpy(&layer,packet.body,sizeof(layer));
    if(!drroad::valid(layer,mission::sprites()))return false;
    if(layer.generation!=guest_road_generation){
        guest_road_generation=layer.generation;guest_road_layers_ready=0;
    }
    guest_road_layers[layer.index]=layer;
    guest_road_layers_ready|=uint8_t(1u<<layer.index);
    return true;
}
static uint32_t road_scene_digest(const drroad::SceneryLayer (&layers)[drroad::Layers]){
    return drlight::hash_bytes(2166136261u,layers,sizeof(layers));
}
static void publish_road_scenery(uint64_t now){
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled()&&road_generation){
        float x=*(const float*)0x79db70;
        if(x>=-10000000.f&&x<=10000000.f)
            animlog::event(animlog::open(save_dir),mission::monotonic_us(),"road-trip",road_generation,int(std::round(x*100.f)),0);
    }
#endif
    const auto *native=*reinterpret_cast<const NativeRoadLayer* const*>(0x79db80);
    if(!native||now-road_scenery_at<100)return;
    const float trip=*(const float*)0x79db70;
    if(!(trip>=-10000000.f&&trip<=10000000.f))return;
    const bool fresh=drroad::new_trip(road_motion_sent,trip,now-road_scenery_at);
    if(fresh&&++road_generation==0)++road_generation;
    const float velocity=fresh?0.f:(trip-road_motion_sent.trip)/float(now-road_scenery_at);
    const drroad::Motion motion{road_generation,*(const uint32_t*)0x530320,trip,std::clamp(velocity,-4.f,4.f)};
    if(!drroad::valid(motion))return;
    // Sample motion at 10 Hz and scan the layer array on alternating samples.
    static bool scan_next;
    scan_next=!scan_next;
    road_scenery_at=now;road_motion_sent=motion;
    const uint32_t theme=*(const uint32_t*)0x9d62ac;
    if((fresh||scan_next)&&theme<=drroad::MaxTheme){
        const int sprites=mission::sprites();
        for(unsigned i=0;i<drroad::Layers;++i){
            const auto &src=native[i];
            drroad::SceneryLayer layer{};
            layer.generation=road_generation;layer.index=uint8_t(i);layer.theme=uint8_t(theme);
            layer.base=src.base;layer.stride=src.stride;layer.parallax=src.parallax;
            for(unsigned j=0;j<drroad::Tiles;++j)if(src.tiles[j].tile.sprite>=0)layer.tiles[j]=src.tiles[j].tile;
            if(!drroad::valid(layer,sprites)){
                if(static const bool test=getenv("DRTC_TEST_ROAD_SCENERY")!=nullptr;test&&fresh){
                    char line[180];snprintf(line,sizeof(line),"test: rejected native layer %u base %d stride %d parallax %.3f",i,src.base,src.stride,src.parallax);log_line(line);
                }
                continue;
            }
            if(!memcmp(&layer,&road_layers[i],sizeof(layer)))continue;
            road_layers[i]=layer;road_layer_revision[i]=++next_road_revision;
        }
    }
    if(static const bool test=getenv("DRTC_TEST_ROAD_SCENERY")!=nullptr;test){
        static uint64_t logged;
        if(now-logged>=1000){logged=now;char line[116];snprintf(line,sizeof(line),"test: native road scene %u trip %.2f layout %08x",
            road_generation,trip,road_scene_digest(road_layers));log_line(line);}
    }
    for(auto &peer:peers){
        if(peer.session.phase!=drnet::Phase::Ready)continue;
        send_unreliable(peer,Type::RoadMotion,&motion,sizeof(motion));
        for(unsigned i=0;i<drroad::Layers;++i){
            const auto &layer=road_layers[i];
            if(layer.generation==road_generation&&peer.road_layer_sent[i]!=road_layer_revision[i]&&
               send_packet(peer,Type::RoadScenery,&layer,sizeof(layer)))peer.road_layer_sent[i]=road_layer_revision[i];
        }
    }
}
struct RoadBlurbDraw {
    uint8_t *button=nullptr;
    double x=0,y=0,picture_x=0,picture_y=0;
    float rgb[3]{};
    char text[drroad::TextBytes]{};
};
static RoadBlurbDraw road_blurbs[drroad::MaxLines];
static RoadBlurbDraw *road_blurb;
static int (*road_picture)(void*,int);
static void road_blurb_text(const char *text,int font,int shadow,void *record){
    if(road_blurb&&!road_blurb->text[0]&&text&&*text){
        road_blurb->x=*(const double*)0x4d10c0;road_blurb->y=*(const double*)0x4d10c8;
        memcpy(road_blurb->rgb,(const void*)0x4d1110,12);
        copy_text(road_blurb->text,sizeof(road_blurb->text),text);
    }
    FN(0x474a80,void,const char*,int,int,void*)(text,font,shadow,record);
}
static int road_blurb_picture(void *button,int event){
    if(road_blurb&&event==7){
        road_blurb->picture_x=*(const double*)0x4d10c0;road_blurb->picture_y=*(const double*)0x4d10c8;
    }
    return road_picture(button,event);
}
static int host_road_blurb(uint8_t *button,int event){
    if(event!=7)return FN(0x4b6c00,int,void*,int)(button,event);
    for(auto &line:road_blurbs)if(line.button==button){
        const auto saved=*(uintptr_t*)(button+0xe8);
        road_blurb=&line;
        if(saved){
            road_picture=reinterpret_cast<decltype(road_picture)>(saved);
            *(uintptr_t*)(button+0xe8)=uintptr_t(road_blurb_picture);
        }
        const int result=FN(0x4b6c00,int,void*,int)(button,event);
        *(uintptr_t*)(button+0xe8)=saved;
        road_blurb=nullptr;
        return result;
    }
    return FN(0x4b6c00,int,void*,int)(button,event);
}
static void draw_local_road(void (*draw)(),bool share){
    unsigned count=0;
    if(share)for(auto &line:road_blurbs)line={};
    // The dials and their captions are four separate native controls.
    // Move them only for this frame, before the native renderer runs.
    const drroad::Dashboard dash(FN(0x404e00,float,void)(),FN(0x404e20,float,void)(),*(float*)0x4d14ac);
    uint8_t *gauge[4]{};
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto *b=btn(i);
        const auto handler=*(uintptr_t*)(b+0xe4);
        if(share&&handler==0x4b6c00&&count<drroad::MaxLines){
            road_blurbs[count++].button=b;
            *(uintptr_t*)(b+0xe4)=uintptr_t(host_road_blurb);
        }
        if(b[0xbd])continue;
        if(handler==0x4b15b0)gauge[0]=b;
        if(handler==0x4b13d0)gauge[1]=b;
        if(handler==0x47acf0){
            const auto label=*(const char**)(b+0xc8);
            if(label&&!strcmp(label,"fuel"))gauge[2]=b;
            if(label&&!strcmp(label,"speed"))gauge[3]=b;
        }
    }
    const bool paired=gauge[0]&&gauge[1];
    float prior[4]{};
    if(paired){
        const float center=*(float*)(gauge[0]+0x10);
        for(int i=0;i<4;i++)if(gauge[i]){
            auto &x=*(float*)(gauge[i]+0x10);
            prior[i]=x;
            x=center+(i%2?dash.spacing:-dash.spacing);
        }
    }
    draw();
    if(paired)for(int i=0;i<4;i++)if(gauge[i])*(float*)(gauge[i]+0x10)=prior[i];
    for(unsigned i=0;i<count;i++){
        auto *b=road_blurbs[i].button;
        if(*(uintptr_t*)(b+0xe4)==uintptr_t(host_road_blurb))*(uintptr_t*)(b+0xe4)=0x4b6c00;
    }
}
#ifdef DRTC_ROAD_BENCH
// Compare the exact rendered supply label without logging its text.
static void audit_road_label(const drroad::Hud &hud){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROAD_LABEL");
    if(!enabled||!hud.seq||!hud.supplies[0])return;
    static uint32_t previous;
    if(previous==hud.seq)return;
    previous=hud.seq;
    uint32_t hash=2166136261u;
    for(unsigned char c:hud.supplies){if(!c)break;hash=(hash^c)*16777619u;}
    char l[100];
    snprintf(l,sizeof(l),"test: road label seq=%u hash=%08x gas=%u portraits=%u",
             unsigned(hud.seq),unsigned(hash),unsigned(hud.gas),unsigned(hud.portraits));
    log_line(l);
}
#endif
static void host_road_hud(){
    const uint64_t now=GetTickCount64();road_drawn_at=now;publish_road_scenery(now);if(now-road_hud_at<32)return;road_hud_at=now;
    const float h=FN(0x404e20,float,void)(),sw=FN(0x404e00,float,void)();if(h<=0||sw<=0)return;
    drroad::Hud hud{};
    hud.gas=*(uint32_t*)0x9e2268;hud.gas_max=*(uint32_t*)0xa10310;hud.speed=*(uint32_t*)0xa10308;
    for(int slot=0;slot<8;slot++){ // effective morale: the base and both bonus stat arrays (stat 0)
        const int id=mission::road_team[slot];if(id<=0||id>255)continue;
        auto c=FN(0x428ae0,uint8_t*,int)(id);
        hud.morale[slot]=int8_t(std::clamp(int(int8_t(c[0x1c9]))+int8_t(c[0x1d6])+int8_t(c[0x1e3]),-127,127));
        hud.morale_known[slot]=c[0x1bc]!=0;
    }
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);if(b[0xbd])continue;
        const uint32_t handler=*(uint32_t*)(b+0xe4);const char *label=*(char**)(b+0xc8);
        const float y=*(float*)(b+0x14),wide=*(float*)(b+0x20);
        if(handler==0x4b15b0)hud.gauges|=1;
        if(handler==0x4b13d0)hud.gauges|=2;
        if(handler==0x4b1bb0){
            const int id=*(int*)(b+4);
            for(int slot=0;slot<8;slot++)if(id&&mission::road_team[slot]==id)hud.portraits|=uint8_t(1u<<slot);
        }
        if(handler==0x47acf0&&label&&label[0]&&wide>h&&y>h*.7f&&strcmp(label,"fuel")&&strcmp(label,"speed")){
            hud.supplies_y=int16_t(std::clamp(int(y/h*1000.f),0,1000));copy_text(hud.supplies,sizeof(hud.supplies),label);
        }
    }
    uint8_t active_mask=0;
    for(int i=0;i<4;++i){
        const int id=mission::road_team[i];
        if(id>0&&id<=255&&mission::alive_on_team(id))active_mask|=uint8_t(1u<<i);
    }
    hud.portraits=drroad::portrait_mask(hud.portraits,hud.gauges,active_mask);
    auto coordinate=[](double value,float size,int low,int high){
        return int16_t(std::clamp(value/size*1000.,double(low),double(high)));
    };
    for(const auto &draw:road_blurbs){
        if(!draw.button)continue;
        const auto *b=draw.button;
        const auto *label=*(const char*const*)(b+0xc8);
        if(!label||!*label||b[0xbd])continue;
        auto &l=hud.lines[hud.count++];
        l.x=coordinate(draw.x,sw,-1000,2000);l.y=coordinate(draw.y,h,-200,1200);
        const uint32_t kind=*(const uint32_t*)(b+0xe8);
        l.kind=kind==0x4b6a50?drroad::Reveal:kind==0x4b5150?drroad::Loot:kind==0x4b6a10?drroad::Face:drroad::Plain;
        l.picture_x=coordinate(draw.picture_x,sw,-1000,2000);l.picture_y=coordinate(draw.picture_y,h,-200,1200);
        const int blurb=*(const int*)(b+4);
        if(blurb>=0&&blurb<5){
            const auto *record=(const int*)(0x8ce8f8+blurb*0x110);
            const int chara=record[0],icon=record[0x108/4];
            l.chara=uint8_t(chara>0&&chara<256?chara:0);l.icon=uint8_t(icon>0&&icon<256?icon:0);
        }
        for(unsigned c=0;c<3;c++)l.rgb[c]=std::isfinite(draw.rgb[c])?uint8_t(std::clamp(draw.rgb[c],0.f,1.f)*255.f+.5f):255;
        if(draw.text[0])memcpy(l.text,draw.text,sizeof(l.text));
        else{
            // Some native road widgets bypass the wrapped text pass. Their
            // live label already contains the typed prefix and cursor.
            const float scale=*(const float*)0x4d14ac;
            const float left=*(const float*)(b+0x10)+*(const float*)(b+0x18)-*(const float*)(b+0x20)*.5f;
            const float y=*(const float*)(b+0x14)+*(const float*)(b+0x1c);
            const float indent=l.kind==drroad::Plain?0.f:16.f*scale;
            l.x=coordinate(left+16.f*scale+indent,sw,-1000,2000);l.y=coordinate(y,h,-200,1200);
            l.picture_x=coordinate(left+16.f*scale,sw,-1000,2000);l.picture_y=l.y;
            for(auto &c:l.rgb)c=255;
            copy_text(l.text,sizeof(l.text),label);
        }
    }
    const uint32_t car=*(uint32_t*)0xa102f8;
    if(car>=1&&car<=drroad::MaxCar){hud.car=uint8_t(car);hud.car_variant=uint8_t(*(uint32_t*)0xa102fc&3);}
    if(!car){
        hud.on_foot=1;
        for(int i=0;i<4;i++){
            const int id=((const int*)0x9e2250)[i];
            if(id>0&&id<=255)hud.walkers[i]=uint8_t(id);
        }
        const int id=*(const int*)0x79db78;
        if(id>0&&id<=255){
            const auto look=describe_world(FN(0x428ae0,uint8_t*,int)(id));
            if(look.name[0]&&engine_valid(look)){hud.special_id=uint8_t(id);memcpy(hud.special_look,&look.female,sizeof(hud.special_look));}
        }
    }
    // The road screen applies the scales only while 0x9d62b4 is set (0x434893); otherwise its colours are plain.
    const bool lit=*(uint32_t*)0x9d62b4!=0;
    for(int i=0;i<9;i++){const float t=((float*)0x9d62d0)[i];hud.tint[i]=!lit?1000:t>0.f&&t<4.f?uint16_t(t*1000.f+.5f):t>=4.f?drroad::MaxTint:0;}
    hud.backdrop=1;hud.away=host_away();
    if(const uint32_t theme=*(uint32_t*)0x9d62ac;theme<=drroad::MaxTheme)hud.theme=uint8_t(theme);
    hud.weather=mission::native_weather();
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROAD_RAIN")){
        *(float*)0x9d62b0=1.f;
        hud.weather=mission::native_weather();
    }
#endif
    hud.colour_phase=road_hud_sent.colour_phase;
    hud.seq=road_hud_sent.seq;
    if(!memcmp(&hud,&road_hud_sent,sizeof(hud)))return;
    hud.colour_phase=uint16_t(*(const uint32_t*)0x7cba3c%360);
    hud.seq=road_hud_sent.seq+1;if(!hud.seq)hud.seq=1;
    if(!road_hud_sent.backdrop&&getenv("DRTC_TEST_HUD_LOG")){char l[64];snprintf(l,sizeof(l),"test: backdrop on, state %x",state());log_line(l);} // tests only
#ifdef DRTC_ROAD_BENCH
    audit_road_label(hud);
#endif
    road_hud_sent=hud;broadcast(Type::RoadHud,(const uint8_t*)&hud,sizeof(hud));
}
// Protocol 38: once the host's screen leaves its road (the event screen draws black behind its panel), the guests
// hear it, so a guest's panel has the same backdrop.
// Protocol 40: also the moment the host's screen leaves its road or comes back to it (away), with no delay.
static void host_road_backdrop(){
    if(!hosting||!lobby_id||!party_active||!in_shared_run||!road_hud_sent.seq)return;
    auto hud=road_hud_sent;
    if(hud.backdrop&&GetTickCount64()-road_drawn_at>=300)hud.backdrop=0;
    hud.away=host_away();
    if(hud.backdrop==road_hud_sent.backdrop&&hud.away==road_hud_sent.away)return;
    hud.seq=road_hud_sent.seq+1;if(!hud.seq)hud.seq=1;
    if(getenv("DRTC_TEST_HUD_LOG")){char l[80];snprintf(l,sizeof(l),"test: backdrop %d away %d, state %x",hud.backdrop,hud.away,state());log_line(l);} // tests only
#ifdef DRTC_ROAD_BENCH
    audit_road_label(hud);
#endif
    road_hud_sent=hud;broadcast(Type::RoadHud,(const uint8_t*)&hud,sizeof(hud));
}
static uint32_t road_palette_tick;
static bool receive_road_hud(const drnet::Packet &p){
    if(hosting||p.size!=sizeof(drroad::Hud))return false;
    drroad::Hud hud;memcpy(&hud,p.body,sizeof(hud));
    if(!drroad::valid(hud)||(hud.special_id&&!engine_valid(road_special_look(hud))))return false;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_ROAD_LABEL")){
        char line[120];
        snprintf(line,sizeof(line),"test: road receipt seq=%u active=%d backdrop=%u away=%u weather=%d",
            unsigned(hud.seq),int(party_active&&guest_on_road),unsigned(hud.backdrop),unsigned(hud.away),int(hud.weather));
        log_line(line);
    }
#endif
    if(party_active&&guest_on_road){road_hud=hud;road_palette_tick=*(const uint32_t*)0x530320;eventvote::host_away=hud.away!=0;}
    return true;
}
// Protocol 36: a guest draws a road message's picture and colours its text as the host's game does. The line's
// character (from the road team's CrewEntry) goes in the same character slot as on the host, because the game's
// text colour for a character follows its slot; the line's blurb record (the game's, unused on a guest's title)
// holds the character and icon. Both are put back after. A character not on the road team: the icon only.
static void hud_line(const drroad::Line &l,unsigned index,float x,float y,float native){
    if(l.kind==drroad::Plain)return;
    const mission::CrewEntry *member=nullptr;
    for(const auto &e:mission::crew)if(e.id&&e.id==l.chara){member=&e;break;}
    const bool icon_ok=l.icon&&*(int*)0x86c884+l.icon<mission::sprites();
    uintptr_t handler=l.kind==drroad::Reveal?0x4b6a50:l.kind==drroad::Loot?0x4b5150:0x4b6a10;
    if(!member&&handler!=0x4b5150)handler=icon_ok?0x4b5150:0; // no face to draw
    if(handler==0x4b5150&&!icon_ok)handler=0;
    if(handler==0x4b6a50&&!icon_ok)handler=0x4b6a10;
    auto record=(uint8_t*)(0x8ce8f8+index*0x110);uint8_t keep_record[0x110];memcpy(keep_record,record,sizeof(keep_record));
    uint8_t *slot=member?FN(0x428ae0,uint8_t*,int)(member->id):nullptr;
    static uint8_t keep_slot[0x2e0];if(slot)memcpy(keep_slot,slot,sizeof(keep_slot));
    if(slot){
        const auto look=mission::crew_look(*member);
        memset(slot,0,0x2e0);
        if(member->pet){field(slot,0x96)=member->pet;field(slot,0xbc)=member->pet_body;}
        else if(engine_valid(look))apply_character(slot,look,false);
        slot[15]=2;*(int*)(slot+320)=member->health;
    }
    memset(record,0,sizeof(keep_record));
    *(int*)record=member?member->id:0;*(int*)(record+0x108)=icon_ok?l.icon:0;
    if(handler){
        alignas(4) uint8_t button[0x150]{};
        *(int*)(button+4)=int(index);*(float*)(button+0x10)=x;*(float*)(button+0x14)=y;
        mission::set_position(x,y,native);
        FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
        FN(handler,int,void*,int)(button,7);
    }
    memcpy(record,keep_record,sizeof(keep_record));
    if(slot)memcpy(slot,keep_slot,sizeof(keep_slot));
}
// The fuel and speed gauges, drawn by the game's own widget routines from the host's values.
static void hud_gauge(uintptr_t routine,const char *label,float x,float y,float w,float h,float native){
    alignas(4) uint8_t gauge[0x150]{};
    *(float*)(gauge+0x10)=x;*(float*)(gauge+0x14)=y;*(float*)(gauge+0x20)=w;*(float*)(gauge+0x24)=h;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    mission::set_position(x,y,native); // the routine draws at the cursor, as the widget pass would place it
    FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
    FN(routine,int,void*,int)(gauge,7);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
    mission::set_position(x,y+h,native*.75f);
    FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
    FN(0x474b80,void,const char*,int)(label,1);
}
// Death Road Together: a guest's road HUD, like the host's driving screen: the party's portraits in a centred
// row along the bottom with their names (from the host's road team, CrewEntry).
static void guest_road_hud(){
    {
        const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
        uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
        if(road_hud.seq){
            // The gauges read these native words; on a guest's title they're unused, so they carry the host's.
            *(uint32_t*)0x9e2268=road_hud.gas;*(uint32_t*)0xa10310=road_hud.gas_max;*(uint32_t*)0xa10308=road_hud.speed;
            if(road_hud.gas_max){
                const drroad::Dashboard dash(w,h,native);
                const float label=(h-dash.y)*.5f;
                const bool paired=(road_hud.gauges&3)==3;
                if(road_hud.gauges&1)hud_gauge(0x4b15b0,"fuel",paired?dash.fuel():dash.left,dash.y,w*.1625f,label,native);
                if(road_hud.gauges&2)hud_gauge(0x4b13d0,"speed",paired?dash.speed():dash.left,dash.y,w*.1625f,label,native);
            }
            if(road_hud.supplies[0]){
                mission::set_position(w*.5f,h*road_hud.supplies_y*.001f,native);FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
                FN(0x474b80,void,const char*,int)(road_hud.supplies,1);
#ifdef DRTC_ROAD_BENCH
                audit_road_label(road_hud);
#endif
            }
            // Only the rainbow glyph palette uses the remote clock. Keep the
            // guest's simulation tick and its other UI colours local.
            auto &ticks=*(uint32_t*)0x530320;
            const uint32_t saved_tick=ticks,saved_phase=*(uint32_t*)0x7cba3c;
            float saved_palette[48];memcpy(saved_palette,(void*)0x7cc1e0,sizeof(saved_palette));
            ticks=(road_hud.colour_phase+(saved_tick-road_palette_tick)%360)%360;
            FN(0x455dd0,void,void)();
            ticks=saved_tick;
            for(unsigned i=0;i<road_hud.count;i++){
                const auto &l=road_hud.lines[i];
                hud_line(l,i,w*l.picture_x*.001f,h*l.picture_y*.001f,native);
                mission::set_position(w*l.x*.001f,h*l.y*.001f,native);
                FN(0x409d20,void,float,float,float,float)(l.rgb[0]/255.f,l.rgb[1]/255.f,l.rgb[2]/255.f,1.f);
                FN(0x474b80,void,const char*,int)(l.text,0);
            }
            memcpy((void*)0x7cc1e0,saved_palette,sizeof(saved_palette));
            *(uint32_t*)0x7cba3c=saved_phase;
        }
        memcpy((void*)0x4d10c0,keep,sizeof(keep));
    }
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
    int members[8],n=0;
    for(int i=0;i<8;i++)if(mission::crew[i].id&&(road_hud.portraits&(1u<<i)))members[n++]=i;
    if(!n)return;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_HUD_LOG")){
        static uint32_t seen;
        if(seen!=guest_road_generation){
            seen=guest_road_generation;char msg[64];
            snprintf(msg,sizeof(msg),"test: guest road portraits %d",n);log_line(msg);
        }
    }
#endif
    // Each member is drawn by the game's own road portrait (0x4b1bb0: face, health heart, morale face, name), as
    // the host's widget draws it, from the spare character slot 255 filled with that member's look, health and
    // stats, then put back.
    const float spacing=.1625f*w,left=w*.5f-spacing*(n-1)*.5f,portrait_y=h*.929f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    auto ch=FN(0x428ae0,uint8_t*,int)(255);
    static uint8_t original[0x2e0];memcpy(original,ch,sizeof(original));
    for(int k=0;k<n;k++){
        const auto &e=mission::crew[members[k]];
        const auto look=mission::crew_look(e);
        memset(ch,0,sizeof(original));
        if(e.pet){field(ch,0x96)=e.pet;field(ch,0xbc)=e.pet_body;}
        else if(engine_valid(look))apply_character(ch,look,false);
        else continue;
        ch[15]=2;*(int*)(ch+320)=e.health;
        for(int s=0;s<13;s++)((int8_t*)ch)[0x1c9+s]=e.stats[s];
        if(road_hud.seq){((int8_t*)ch)[0x1c9]=road_hud.morale[members[k]];ch[0x1bc]=road_hud.morale_known[members[k]];}
        alignas(4) uint8_t portrait[0x150]{};
        const float x=left+spacing*k;
        *(int*)(portrait+4)=255;*(float*)(portrait+0x10)=x;*(float*)(portrait+0x14)=portrait_y;
        // The host's portrait widget geometry (1280-wide screen: 200 x 64, inner 98 x 30) and font flag (+0xc1).
        *(float*)(portrait+0x20)=w*(200.f/1280.f);*(float*)(portrait+0x24)=w*(64.f/1280.f);
        *(float*)(portrait+0x28)=w*(98.f/1280.f);*(float*)(portrait+0x2c)=w*(30.f/1280.f);portrait[0xc1]=1;
        mission::set_position(x,portrait_y,native);
        FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
        FN(0x4b1bb0,int,void*,int)(portrait,7);
        if(e.owner)shared_drag::pip(e.owner-1,x-w*.078125f+2*native,portrait_y+w*.025f-6*native,native);
        memcpy((void*)0x4d10c0,keep,sizeof(keep));
    }
    memcpy(ch,original,sizeof(original));
    memcpy((void*)0x4d10c0,keep,sizeof(keep));FN(0x47c7d0,void,void)();
}
// The game-over screen's button on a guest (relabelled QUIT TO MAIN MENU): its own action (to the title), and a
// request that the host return the party to the lobby, as the guests' defeat panel (dr-return-party) sends.
static int (*guest_game_over_native)(void*,int);
static int guest_game_over_quit(void *button,int event){
    if(event==3&&run_ending&&lobby_id&&!hosting&&peers[0].connection){uint8_t done=1;send_packet(peers[0],Type::ReturnLobby,&done,1);}
    return guest_game_over_native?guest_game_over_native(button,event):0;
}
static bool guest_road_view(){return !hosting&&party_active&&guest_on_road&&!run_ending;}
// The title screen's road scenery (_game_title_render 0x4512c0, called from the title render at 0x47c85a, before
// the title's particles and buttons). On a guest's road it stands in for the host's road, also under the guest's
// event panels (screen 0x4d1344 draws the same scenery). It used to be raised by a fixed share of the window height
// (right only near 1024x576), and only outside panels, so the road jumped at every panel.
// The road on the title is the online runtime's title road (0x4512c0 -> its own code at 0xab2d00): it draws with
// its own car (0xab0c80 type, 0xab0c84 variant) and light (row *0xab0c8c of the nine-scale table at 0xab1ca0).
// For a guest on the road it takes the host's for the moment it draws. Its code is checked first: other runtimes
// keep their own title car.
// Its road framing differs from the host's road screen (0x434800) in three places, which the guest puts back to the
// host's for the moment it draws, so the road sits where the host's does at any window size:
//  - it zooms in 5% (global scale x 1.05 at 0xab2e73; the scaled height follows);
//  - its road line is max(scaled_h - 150, 0) (0xab1d68, 0xab1d73) where the host's is max(scaled_h * .5 - 80, 0)
//    (the host's own constants 0x4d44d0, 0x4d44f0);
//  - the host's caps that line at 32 (0x434889), where the copy has ten nops (0xab1d99).
// The patched instructions read the host's constants instead of the copy's (which other code may share).
// Its drawing differs in three more places, also put back to the host's while the guest draws:
//  - where the host reads the car count (mov eax,[0xa102f8] at 0x4349d3), the copy calls its own helper (0xab26b0),
//    which first calls the runtime's title hook in mode 1. That hook draws the title scene's purple ground across the
//    bottom of the screen, before the front bushes. On the title, the bushes (lower there, on the title's road line)
//    cover it; on the guest's road, with the host's line, the bushes sit higher and the black no longer covers it,
//    so the background showed through as a strip under the bushes and under the event panels (the owner,
//    2026-12-09: "a patch where the bushes should be"). The host's road has no such ground: the guest reads the
//    count as the host does, and the screen there stays dark as on the host;
//  - the front bushes (layer 2, the last drawn) sit at the line + 0x30 on the host (0x434e7e), + 0x35 in the copy
//    (0xab238e);
//  - the sky (layer 3): the copy draws it through its own helper (0xab2670) at height 0, stretched by
//    (line + 26) / 64; the host draws it at line - 0x26, unstretched (0x4348e4). The call goes to the host's routine.
struct TitlePatch{uintptr_t at;uint8_t n;uint8_t stock[10],host[10];};
static const float one=1.f;
static TitlePatch title_patches[]={
    {0xab1d6a,4,{0x60,0x26,0xab,0x00},{0xd0,0x44,0x4d,0x00}},
    {0xab1d75,4,{0x74,0x1c,0xab,0x00},{0xf0,0x44,0x4d,0x00}},
    {0xab1d99,10,{0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90},{0x83,0xfb,0x20,0x7e,0x05,0xbb,0x20,0x00,0x00,0x00}},
    {0xab2e75,4,{0x70,0x1c,0xab,0x00},{}},
    {0xab1ee3,5,{0xe8,0xc8,0x07,0x00,0x00},{0xa1,0xf8,0x02,0xa1,0x00}}, // call 0xab26b0 -> mov eax,[0xa102f8]
    {0xab2390,1,{0x35},{0x30}},                                          // lea edx,[ebx+0x35] -> [ebx+0x30]
    {0xab1df5,4,{0x77,0x08,0x00,0x00},{0x37,0x26,0x98,0xff}},            // call 0xab2670 -> call 0x434430
};
static bool title_road_known(){
    static const int known=[]{
        const uint8_t car[]={0xa1,0x80,0x0c,0xab,0x00,0xa3,0xf8,0x02,0xa1,0x00,0xa1,0x84,0x0c,0xab,0x00,0xa3,0xfc,0x02,0xa1,0x00};
        const uint8_t light[]={0xa1,0x8c,0x0c,0xab,0x00,0x6b,0xc0,0x24,0x8d,0xb0,0xa0,0x1c,0xab,0x00};
        for(uintptr_t page:{0xab1d00u,0xab2d00u}){ // writable code (.drmod), as the title road's own saves need
            MEMORY_BASIC_INFORMATION m{};
            if(!VirtualQuery((void*)page,&m,sizeof(m))||m.State!=MEM_COMMIT||
               (m.Protect&0xff)!=PAGE_EXECUTE_READWRITE&&(m.Protect&0xff)!=PAGE_EXECUTE_WRITECOPY)return 0;
        }
        const uint8_t theme[]={0xa1,0x88,0x0c,0xab,0x00,0xa3,0xac,0x62,0x9d,0x00};
        if(memcmp((void*)0xab2def,car,sizeof(car))||memcmp((void*)0xab2e2b,light,sizeof(light))||
           memcmp((void*)0xab2e0d,theme,sizeof(theme)))return 0;
        if(memcmp((void*)0xab1d68,"\xd8\x0d",2)||memcmp((void*)0xab1d73,"\xd8\x25",2)||memcmp((void*)0xab2e73,"\xd8\x0d",2))return 0;
        if(memcmp((void*)0xab2e17,"\xc7\x05\xb0\x62\x9d\x00\x00\x00\x00\x00",10))return 0; // weather 0x9d62b0 = 0
        if(*(const float*)0x4d44d0!=.5f||*(const float*)0x4d44f0!=80.f)return 0;
        const auto address=uint32_t(reinterpret_cast<uintptr_t>(&one));
        memcpy(title_patches[3].host,&address,4);
        for(const auto &p:title_patches)if(memcmp((void*)p.at,p.stock,p.n))return 0;
        return 1;
    }();
    return known==1;
}
static void title_framing(bool host){
    for(const auto &p:title_patches)memcpy((void*)p.at,host?p.host:p.stock,p.n);
    FlushInstructionCache(GetCurrentProcess(),(void*)0xab1d60,0xab2e80-0xab1d60);
}
// The host's scenery set (theme, Protocol 38) goes in the title road's pick (0xab0c88, copied to 0x9d62ac) if every
// layer of the title road's own block (0xab0ca0: eight layers of 0x190 bytes, sixteen 0x18-byte tiles, the sprite base
// at +0x180 and the theme's stride at +0x184) still names an installed sprite with it.
static bool title_theme_fits(unsigned theme){
    const int sprites=mission::sprites();
    for(int layer=0;layer<8;layer++){
        const auto *block=(const uint8_t*)0xab0ca0+layer*0x190;
        const int base=*(const int*)(block+0x180),stride=*(const int*)(block+0x184);
        for(int tile=0;tile<16;tile++){
            const int t=*(const int*)(block+tile*0x18);
            if(t>=0&&(base<0||stride<0||int64_t(t)+base+int64_t(theme)*stride>=sprites))return false;
        }
    }
    return true;
}
// Install the cast only for the on-foot draw. The native walker phase includes
// the character ID, so keep the host's IDs and restore each local record in reverse.
static void draw_road_cast(void (*draw)()){
    if(!road_hud.on_foot){draw();return;}
    auto *team=(int*)0x9e2250;
    auto &special=*(int*)0x79db78;
    int saved_team[4],saved_special=special;
    memcpy(saved_team,team,sizeof(saved_team));
    struct Backup{uint8_t *slot;uint8_t bytes[0x2e0];} saved[5];
    unsigned used=0;
    auto install=[&](unsigned id,const Character &look,unsigned pet,unsigned body){
        if(!id||!engine_valid(look)||(!pet&&!look.name[0]))return 0;
        auto &b=saved[used++];
        b.slot=FN(0x428ae0,uint8_t*,int)(id);
        memcpy(b.bytes,b.slot,sizeof(b.bytes));memset(b.slot,0,sizeof(b.bytes));
        if(pet){field(b.slot,0x96)=pet;field(b.slot,0xbc)=body;}
        else apply_character(b.slot,look,false);
        for(int off=268;off<=280;off+=4)*(float*)(b.slot+off)=1.f;
        b.slot[15]=2;*(int*)(b.slot+320)=6;
        return int(id);
    };
    for(unsigned i=0;i<4;i++){
        team[i]=0;
        const auto &e=mission::crew[i];
        if(e.id&&e.id==road_hud.walkers[i])team[i]=install(e.id,mission::crew_look(e),e.pet,e.pet_body);
    }
    special=road_hud.special_id?install(road_hud.special_id,road_special_look(road_hud),0,0):0;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_ROAD_SCENERY")){
        static uint32_t last;static uint8_t last_id;static unsigned last_used=6;
        if(last!=guest_road_generation||last_id!=special||last_used!=used){
            last=guest_road_generation;last_id=uint8_t(special);last_used=used;
            char msg[140];snprintf(msg,sizeof(msg),"test: on-foot road team %d,%d,%d,%d special %d (host %u), portraits %u",
                                   team[0],team[1],team[2],team[3],special,road_hud.special_id,road_hud.portraits);log_line(msg);
        }
    }
#endif
    draw();
    while(used){const auto &b=saved[--used];memcpy(b.slot,b.bytes,sizeof(b.bytes));}
    memcpy(team,saved_team,sizeof(saved_team));special=saved_special;
}
static bool draw_remote_road;
static void __cdecl title_road_frame(){
    const auto draw=FN(0xab1d10,void,void);
    if(!draw_remote_road||guest_road_layers_ready!=0xff||guest_road_motion.generation!=guest_road_generation){
        if(draw_remote_road)draw_road_cast(draw);else draw();
        return;
    }
    const uint32_t theme=guest_road_layers[0].theme;
    for(const auto &layer:guest_road_layers)if(layer.theme!=theme){draw_road_cast(draw);return;}
    auto &parallax=*reinterpret_cast<const void**>(0x79db80);
    auto &trip=*reinterpret_cast<float*>(0x79db70);
    auto &theme_pick=*reinterpret_cast<uint32_t*>(0x9d62ac);
    NativeRoadLayer scene[drroad::Layers]{};
    for(unsigned i=0;i<drroad::Layers;++i){
        const auto &src=guest_road_layers[i];auto &dst=scene[i];
        dst.base=src.base;dst.stride=src.stride;dst.parallax=src.parallax;
        for(unsigned j=0;j<drroad::Tiles;++j)dst.tiles[j].tile=src.tiles[j];
    }
    // The title offsets the car from the moving road to centre it between
    // menu widgets. A guest watching gameplay needs the host's trip for both.
    static const bool separate_trip=!memcmp((void*)0xab1f05,"\xd9\x05\x90\x1c\xab\x00",6)&&
                                    !memcmp((void*)0xab2ecb,"\xd9\x1d\x90\x1c\xab\x00",6);
    auto *car_trip=separate_trip?reinterpret_cast<float*>(0xab1c90):nullptr;
    const float saved_car_trip=car_trip?*car_trip:0.f;
    const auto *saved_parallax=parallax;
    const float saved_trip=trip;const uint32_t saved_theme=theme_pick;
    const uint64_t draw_time=GetTickCount64();
    trip=road_trip.at(draw_time);theme_pick=theme;
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled())animlog::event(animlog::open(save_dir),mission::monotonic_us(),"road-trip",
        guest_road_generation,int(std::round(trip*100.f)),int(std::round(unadjusted_trip.at(draw_time)*100.f)));
#endif
    if(car_trip)*car_trip=trip;
    parallax=scene;
    if(static const bool test=getenv("DRTC_TEST_ROAD_SCENERY")!=nullptr;test){
        static uint64_t logged;const uint64_t now=GetTickCount64();
        if(now-logged>=1000){logged=now;char line[116];snprintf(line,sizeof(line),"test: remote road scene %u trip %.2f layout %08x",guest_road_generation,trip,road_scene_digest(guest_road_layers));log_line(line);}
    }
    draw_road_cast(draw);
    if(car_trip)*car_trip=saved_car_trip;
    parallax=saved_parallax;trip=saved_trip;theme_pick=saved_theme;
}
static void title_road_draw(){
    const auto &hud=road_hud;
    auto *pick=(uint32_t*)0xab0c80;const uint32_t row=pick[3];
    const bool car=(hud.car||hud.on_foot)&&row<64;
    float *light=(float*)(0xab1ca0+(car?row:0)*0x24);
    uint32_t saved[3]={pick[0],pick[1],pick[2]};float saved_light[9];memcpy(saved_light,light,sizeof(saved_light));
    if(car){
        pick[0]=hud.car;pick[1]=hud.car_variant;
        for(int i=0;i<9;i++)light[i]=hud.tint[i]*.001f;
        if(title_theme_fits(hud.theme))pick[2]=hud.theme;
    }
    // Protocol 39: the title road clears the weather (0x9d62b0) with an immediate at 0xab2e1d; with the host's, the
    // road screen darkens its colours as the host's does in rain.
    const float weather=hud.weather*.001f;
    title_framing(true);memcpy((void*)0xab2e1d,&weather,4);
    draw_remote_road=true;FN(0x4512c0,void,void)();draw_remote_road=false;
    title_framing(false);memset((void*)0xab2e1d,0,4);
    if(car){pick[0]=saved[0];pick[1]=saved[1];pick[2]=saved[2];memcpy(light,saved_light,sizeof(saved_light));}
}
// Render at the foreground layer, after the car and before bushes and HUD.
// Only the weather and motion come from the host. No native particle update
// runs on the guest title screen, including during disconnect and dry-out.
static void guest_rain(int bush_y){
    auto &rain=road_rain;
    static drblood::Mrand rng{0x2545f491u};
    const float scale=*(float*)0x4d14ac;
    if(!(scale>0.f)||!std::isfinite(scale))return;
    const float w=FN(0x404e00,float,void)()/scale;
    const float scroll=guest_road_motion.generation==guest_road_generation?
        std::clamp(guest_road_motion.velocity*16.67f,-10.f,10.f):0.f;
    auto &clock=road_weather_clock;
    if(!guest_road_generation||guest_road_motion.generation!=guest_road_generation)return;
    rain.advance(guest_road_generation,clock.advance(guest_road_generation,guest_road_motion.tick,GetTickCount64()),road_hud.weather,w,
                 std::max(0.f,float(bush_y)-48.f)+54.f,scroll,rng);
    if(!rain.count||!*(void**)0x86ca3c)return;
    const int base=*(const int*)0x86c88c;
    if(base<=0||base>=mission::sprites()-78)return;
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    for(unsigned i=0;i<rain.count;++i){
        const auto &d=rain.drops[i];
        if(d.x<-16.f||d.x>w+16.f)continue;
        const float size=d.splash?.25f+.08f*(5-d.splash):1.f;
        mission::set_position(d.x*scale,d.y*scale,size*scale);
        if(!d.splash)FN(0x409c60,void,double)(FN(0x41d4e0,float,float,float)(d.vx,10.f));
        FN(0x409d20,void,float,float,float,float)(.85f,.86f,1.f,d.splash?.10f*d.splash:.62f);
        mission::draw_sprite(base+(d.splash?78:8),0);
    }
    memcpy((void*)0x4d10c0,saved,sizeof(saved));
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_TEST_ROAD_RAIN")){
        static uint32_t last;
        if(last!=guest_road_generation){
            last=guest_road_generation;log_line("test: guest road rain drawing");
        }
    }
#endif
}
// Under a panel the host's road shows only while its screen is a road screen (Protocol 38 backdrop); the event
// screen is black behind its panel.
#include "title_run.h"
#include "shared_drag_draw.h"
#include "road_order_game.h"
#include "owner_mark.h"
static void __cdecl title_scenery(){
    // A safe trader opens a native event panel over the guest's mission.
    // The title road is still resident, but is not this panel's backdrop.
    if(npcdlg::guest_viewing()&&eventvote::modal())return;
    // The guest title road can still be resident behind the inventory tabs.
    if(!hosting&&party_active&&state()==0x4d14ec)return;
    const bool victory_road=!hosting&&party_active&&run_ending==3&&road_hud.seq;
    if(!guest_road_view()&&!victory_road){
        // Only the scenery needs the pre-layout edge. Restore the live
        // button before the run card, hover, controller and click processing.
        auto *logo=btn(0);
        const bool moved=title_logo_scale>0&&*(int*)0x6ca2e0>0&&*(void**)(logo+0xe4)==(void*)title_logo;
        if(moved){
            auto &x=*(float*)(logo+16);
            const float saved=x;
            x=title_logo_road_left*FN(0x404e00,float,void)()+*(float*)(logo+0x28);
            FN(0x4512c0,void,void)();
            x=saved;
        }else FN(0x4512c0,void,void)();
        title_run::draw();
        return;
    }
    if(!victory_road&&eventvote::panel_up()&&!road_hud.backdrop)return;
    if(title_road_known()){
        title_road_draw();return;
    }
    // Another runtime's title road: its own car, raised by a share of the height tuned at 1024x576.
    static const float road_shift=[]{const char *v=getenv("DRTC_TEST_ROAD_SHIFT");return v?float(atof(v)):.47f;}();
    glMatrixMode(GL_MODELVIEW);glPushMatrix();
    glTranslatef(0.f,-road_shift*FN(0x404e20,float,void)(),0.f);
    FN(0x4512c0,void,void)();
    FN(0x47c7d0,void,void)(); // the scenery's sprites are batched: draw them while the shift applies
    glMatrixMode(GL_MODELVIEW);glPopMatrix();
}
// The scenery callback can centre the vehicle again after preparing the
// title layers. Drop only this relative X translation on a guest road.
static void __cdecl title_car_offset(double x,double y){
#ifdef DRTC_ROAD_BENCH
    if(draw_remote_road&&getenv("DRTC_TEST_ROAD_SCENERY")){
        static uint64_t logged;
        const uint64_t now=GetTickCount64();
        if(now-logged>=1000){
            logged=now;
            const auto *t=reinterpret_cast<const double*>(0x4d10c0);
            char line[120];snprintf(line,sizeof(line),"test: road origin %.2f shift %.2f scale %.2f",t[0],x,t[3]);log_line(line);
        }
    }
#endif
    FN(0x409f10,void,double,double)(draw_remote_road?0.:x,y);
}
static void __cdecl title_car_position(double x,double y){
    FN(0x409c70,void,double,double)(x,y);
    if(at_title()&&!guest_road_view()&&run_ending!=3){
        // Shift the car's screen-space origin within the gap beside the left menu.
        const double shift=.0125*FN(0x404e00,float,void)();
        *reinterpret_cast<double*>(0x4d10c0)+=shift;
    }
}
// Runs right before _draw_road_layer draws the foreground bush silhouette (layer 2)
// inside the title road renderer (0xab2396), so the restored green EXIT signpost
// sits behind the scrolling bushes on the bottom right.
__attribute__((regparm(2))) static void title_bushes_with_exit_sign(int layer,int y_off){
    if(layer==2&&draw_remote_road)guest_rain(y_off);
    if(layer==2&&at_title()&&!guest_road_view()&&!draw_remote_road&&run_ending!=3&&
       title_exit_button&&!title_exit_button[0xbd]&&*(const float*)(title_exit_button+24)>=-100.f){
        const int id=*(const int*)(title_exit_button+0xfc);
        const auto *atlas=*(const uint8_t**)0x86ca3c;
        const float road_scale=*(const float*)0x4d14ac;
        if(atlas&&id>0&&id<mission::sprites()&&road_scale>0.f){
            uint8_t saved_turtle[96];memcpy(saved_turtle,(void*)0x4d10c0,sizeof(saved_turtle));
            float saved_color[4];memcpy(saved_color,(void*)0x4d1110,sizeof(saved_color));
            const float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
            const auto g=drexit::layout(sw,sh,road_scale/1.05f,float(y_off));
            const bool hovered=FN(0x478f80,int,void*)(title_exit_button)!=0;
            const float scale=road_scale*g.sign_scale*(hovered?drexit::hover_scale:1.f);
            const float lift=hovered?drexit::hover_lift*road_scale:0.f;
            auto *t=(double*)0x4d10c0;
            t[0]=g.scene_x*road_scale;
            t[1]=g.scene_y*road_scale-lift;
            t[3]=t[4]=scale;
            FN(0x409c60,void,double)(0.);
            draw_title_sign(atlas+id*32,road_scale,true);
            memcpy((void*)0x4d10c0,saved_turtle,sizeof(saved_turtle));
            memcpy((void*)0x4d1110,saved_color,sizeof(saved_color));
        }
    }
    reinterpret_cast<void(__attribute__((regparm(2))) *)(int,int)>(0x434430)(layer,y_off);
}
static bool replace_title_call(uintptr_t call,uintptr_t original,uintptr_t replacement){
    auto *site=reinterpret_cast<uint8_t*>(call);
    constexpr size_t call_size=5;
    const uint32_t stock_offset=uint32_t(original-call-call_size);
    if(site[0]!=0xe8||memcmp(site+1,&stock_offset,sizeof(stock_offset)))return false;
    DWORD protection;
    if(!VirtualProtect(site,call_size,PAGE_EXECUTE_READWRITE,&protection))return false;
    const uint32_t offset=uint32_t(replacement-call-call_size);
    memcpy(site+1,&offset,sizeof(offset));
    FlushInstructionCache(GetCurrentProcess(),site,call_size);
    DWORD previous;VirtualProtect(site,call_size,protection,&previous);
    return true;
}
static bool install_title_scenery(){
    if(!replace_title_call(0x47b08b,0x474a80,reinterpret_cast<uintptr_t>(road_blurb_text)))return false;
    if(!replace_title_call(0x47c85a,0x4512c0,reinterpret_cast<uintptr_t>(title_scenery)))return false;
    // The runtime's title renderer also backs the guest's road. The position hook checks both screens.
    if(title_road_known()){
        replace_title_call(0xab205e,0x409c70,reinterpret_cast<uintptr_t>(title_car_position));
        replace_title_call(0xab207b,0x409f10,reinterpret_cast<uintptr_t>(title_car_offset));
        title_exit_behind_bushes=replace_title_call(0xab2396,0x434430,reinterpret_cast<uintptr_t>(title_bushes_with_exit_sign));
        if(!replace_title_call(0xab2ef8,0xab1d10,reinterpret_cast<uintptr_t>(title_road_frame)))
            log_line("Guest road layer hook unavailable.");
    }
    return true;
}
namespace native_spectator {
template<uintptr_t State> static void (*original)();
template<uintptr_t State> static void render(){

    if(static const bool hl=getenv("DRTC_TEST_HUD_LOG")!=nullptr;hl&&hosting&&(State==0x4d1364||State==0x4d1374)){ // tests only
        static int logged;static uint64_t at;
        if(logged<10&&GetTickCount64()-at>1000){at=GetTickCount64();++logged;
            for(int i=0;i<*(int*)0x6ca2e0&&i<40;i++){auto b=btn(i);const char *label=*(char**)(b+0xc8);char l[200];
                snprintf(l,sizeof(l),"test: hud %d tag=%d e4=%08x e8=%08x at %.0f,%.0f size %.0f,%.0f hidden=%d '%.20s'",i,*(int*)(b+4),
                         *(uint32_t*)(b+0xe4),*(uint32_t*)(b+0xe8),*(float*)(b+0x10),*(float*)(b+0x14),*(float*)(b+0x20),*(float*)(b+0x24),
                         b[0xbd],label?label:"");log_line(l);
                if(*(uint32_t*)(b+0xe4)==0x4b1bb0&&logged>3){for(int o=0;o<0x150;o+=32){int n=snprintf(l,sizeof(l),"test: hudw %d +%03x",i,o);
                    for(int k=0;k<32&&n<190;k+=4)n+=snprintf(l+n,sizeof(l)-n," %08x",*(uint32_t*)(b+o+k));log_line(l);}}}}
    }
    // On the road a guest's screen is the title's road scenery (menus hidden); title_scenery puts it in place.
    // The event screen (0x4d1344) stays a moment after its panel closes; while the host drives, it shows the HUD too.
    if((State==0x4d147c||State==0x4d145c||(State==0x4d1344&&road_hud.backdrop))&&state()==int(State)&&guest_road_view()){
        original<State>();
        if(!eventvote::panel_up())guest_road_hud(); // until the host's panel is up (its picture sent), its HUD shows
    }else if((State==0x4d1364||State==0x4d1374)&&party_active&&in_shared_run&&(hosting||journal::solo())){
        const bool share=hosting&&lobby_id;
        draw_local_road(original<State>,share);
        if(share)host_road_hud();
    }else original<State>();
    if(state()==int(State)){owner_mark::native_cards();shared_drag::draw();road_order::draw();journal::draw();}
    if(State!=0x4d1400 && lobby_id){
        uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
        if(ping_enabled&&(!at_title()||party_active))mission::draw_ping_indicator(false);
        teamui::menu();
        memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
    }
    int seat=local_slot();if(!lobby_id||!party_active||run_ending||seat<0)return;
    int mask=hosting?int(living_seats()):mission::remote_living;
    if(mask<0||(mask&(1<<seat)))return;
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    mission::spectator_hud(mission::panel::freeze()||vote_showing());
    memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
}
template<uintptr_t State> static void install(){
    auto p=(void(**)())(State+8);if(!*p)return;
    DWORD old;if(!VirtualProtect(p,sizeof(*p),PAGE_READWRITE,&old))return;
    original<State> = *p;*p=render<State>;
    DWORD tmp;VirtualProtect(p,sizeof(*p),old,&tmp);
}
}
// The road keeps moving behind event panels on the host, as it does on guests (the owner, 2026-12-09: "on the road,
// i like the moving background"). The road screen's update (0x435720) moves it from 0x4358c0 to 0x435816: the light,
// the rain, the scroll (0x79db70), the scenery tiles that come into view, the car's sway and its exhaust. Only RNG,
// maths, particles and the light are called there. From 0x435816 on come its event countdown and keys, so the stretch
// ends there. Before it, the update moves the particles (0x47d180 -> _particles_update), called here too, or the rain
// would hang in the air. The event screens' update (0x433890) has none of it, so the road stood still under every panel.
// In a shared run the host runs that stretch after each event-screen tick: a stub builds the road update's frame
// (four registers, 0x3c bytes, the speed at +0x1c as 0x4357bf works it out, ebx 0 as when no event is counting
// down) and enters at 0x4358c0; for that call 0x435816 jumps to the update's own epilogue (0x43575f), which returns to
// the stub's caller. Locations are untouched: zombies stay paused there while a panel is up.
namespace road_motion {
static uint8_t at_end[5];static bool ready;
extern "C" float dr_road_speed;
float dr_road_speed;
__attribute__((naked)) static void scenery_stub(){
    __asm__ volatile(
        "push %ebp\n push %edi\n push %esi\n push %ebx\n sub $0x3c,%esp\n"
        "movl _dr_road_speed,%eax\n movl %eax,0x1c(%esp)\n xor %ebx,%ebx\n push $0x4358c0\n ret\n");
}
static void (*original)();
static bool road_ready(){return *(void**)0x79db80&&*(void**)0x79db84;}
static void update(){
    original();
    if(!ready||!hosting||!lobby_id||!party_active||!in_shared_run||!road_ready())return;
    if(state()!=0x4d1344&&state()!=0x4d1354)return;
    const float v=*(float*)0xa10308;
    dr_road_speed=*(int*)0xa102f8==0?.375f:v==0.f?0.f:v*.75f+.25f;
    auto *site=(uint8_t*)0x435816;uint8_t jump[5]={0xe9};
    const int32_t rel=int32_t(0x43575f-(0x435816+5));memcpy(jump+1,&rel,4);
    FN(0x47d180,void,void)(); // the particles (rain, exhaust), which the road update moves first (0x4357ba)
    memcpy(site,jump,5);FlushInstructionCache(GetCurrentProcess(),site,5);
    scenery_stub();
    memcpy(site,at_end,5);FlushInstructionCache(GetCurrentProcess(),site,5);
    publish_road_scenery(GetTickCount64());
}
static void install(){
    // the stretch's start, its end (call 0x44df40) and the epilogue it returns through
    static const uint8_t start[]={0xe8,0xdb,0x2f,0x01,0x00},end[]={0xe8,0x25,0x87,0x01,0x00},
        epilogue[]={0x83,0xc4,0x3c,0x5b,0x5e,0x5f,0x5d,0xc3};
    if(memcmp((void*)0x4358c0,start,5)||memcmp((void*)0x435816,end,5)||memcmp((void*)0x43575f,epilogue,8)){
        log_line("Road motion under event panels unavailable.");return;
    }
    DWORD old;if(!VirtualProtect((void*)0x435816,5,PAGE_EXECUTE_READWRITE,&old))return;
    memcpy(at_end,(void*)0x435816,5);
    for(uintptr_t screen:{0x4d1344u,0x4d1354u}){
        auto p=(void(**)())(screen+4);
        if((uintptr_t)*p!=0x433890)return;
    }
    original=*(void(**)())(0x4d1344+4);
    for(uintptr_t screen:{0x4d1344u,0x4d1354u}){
        auto p=(void(**)())(screen+4);
        if(!VirtualProtect(p,sizeof(*p),PAGE_READWRITE,&old))return;
        *p=update;DWORD tmp;VirtualProtect(p,sizeof(*p),old,&tmp);
    }
    ready=true;
}
}
namespace options_tabs {
static int tab_event(void *ptr,int event){
    auto button=static_cast<uint8_t*>(ptr);
    int result=FN(0x479050,int,void*,int)(ptr,event);
    if(event==3){
        bool multiplayer=*(int*)(button+4)!=0;
        if(multiplayer&&state()==0x4d14bc)eval_local("dr-multiplayer-settings");
        else if(!multiplayer&&!strcmp(eventvote::settings_page(),"MULTIPLAYER SETTINGS"))dismiss_local_panel();
        return 1;
    }
    return result;
}
static void layout(const char *title){
    if(title_control((void*)tab_event)||*(int*)0x6ca2e0>297)return;
    uint8_t *heading=qa_title_button(title);
    if(!heading)return;
    float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
    float y=*(float*)(heading+20)/sh,h=*(float*)(heading+36)/sh;
    if(y>.18f||h<=0)return;
    float left=0;
    // Leave the native back arrow and any other controls in the band accessible.
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);if(b==heading||b[0xbd]||b[0xbe])continue;
        if(std::abs(*(float*)(b+20)/sh-y)>h*.48f)continue;
        float end=(*(float*)(b+16)+*(float*)(b+32)*.5f)/sw;
        if(end<=.30f)left=std::max(left,end);
        else return;
    }
    // Retain the full-width purple backdrop. Each tab uses the same native
    // title renderer, flags and palette, with a narrow seam at screen center.
    *(const char**)(heading+0xc8)="";
    for(int i=0;i<2;i++){
        auto b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,i,i?"MULTIPLAYER":"SETTINGS",(void*)tab_event);
        *(int*)(b+4)=i;*(int*)(b+8)=*(int*)(heading+8);
        memcpy(b+0x30,heading+0x30,0x40);
        if(i==int(state()!=0x4d14bc)){
            for(int channel=0;channel<3;channel++)((float*)(b+0x40))[channel]*=1.18f;
        }
        float start=i?.5f:left,end=i?1.f:.5f;
        position(b,(start+end)*.5f,y,end-start-.003f,h);
    }
    for(int channel=0;channel<3;channel++)((float*)(heading+0x40))[channel]*=.55f;
}
}
#if defined(DRTC_ROAD_BENCH) && defined(DRTC_MISSION_QA)
#include "../../tests/road_autopick.h"
#endif
static void update_online_ui(){
    shared_drag::tick();road_order::tick();
#if defined(DRTC_ROAD_BENCH) && defined(DRTC_MISSION_QA)
    shared_drag::test();
    if(!road_order::bench())road_bench::tick();
#endif
    text_size::load();
    host_road_backdrop();
    if(refresh_cheat_menu && !console_captures()){
        refresh_cheat_menu=false;
        if(!strcmp(eventvote::settings_page(),"EXTRA"))eval_local("dr-extra");
        else if(!strcmp(eventvote::settings_page(),"MODS"))eval_local("dr-extra-mods"); // (CHEATS comes and goes)
        else if(!local_cheats.effective(lobby_id && !hosting) && eventvote::modal()){
            eval_local("dr-menu-active");
            if(FN(0x425560,int,void*)((void*)0xa3fb20)){
                eval_local("0 to dr-menu-active");
                dismiss_local_panel();
            }
        }
    }
    static bool hooked;
    if(!hooked){
        hooked=true;
        using namespace native_spectator;
        install<0x4d13f0>();install<0x4d14ec>();install<0x4d14fc>();
        install<0x4d1400>();install<0x4d1364>();install<0x4d1374>();
        install<0x4d1354>();install<0x4d1344>();install<0x4d147c>();install<0x4d145c>();
        if(!install_title_scenery())log_line("Guest road scenery hook unavailable.");
        road_motion::install();
    }
    if(state()==0x4d14bc){
        text_size::options();options_tabs::layout("SETTINGS");
    }else if(state()==0x4d153c){
        if(auto heading=qa_title_button("PLAYER 1 INPUT"))*(const char**)(heading+0xc8)="CONTROLS";
    }else if(!strcmp(eventvote::settings_page(),"MULTIPLAYER SETTINGS")){
        options_tabs::layout("MULTIPLAYER SETTINGS");
    }
    if(journal::solo()){
        if(in_shared_run&&state()==0x4d13f0)run_ending=4;
        if(run_ending==3&&!shown_ending){
            shown_ending=run_ending;
            eval_local("dr-solo-victory");
        }
        if(return_requested){return_requested=false;eval_local("quit-to-title");}
        return;
    }
    if(!lobby_id||!party_active)return;
    if(hosting){
        auto current=host_road_state();
        if(current!=road_state){road_state=current;uint8_t wire=current;broadcast(Type::RoadPause,&wire,1);}
    }
    if(hosting&&in_shared_run&&state()==0x4d13f0)run_ending=4;
    if(hosting&&in_shared_run){ // Protocol 44: tell guests when the death fade begins (Activity 7)
        static bool fade_sent;
        const int fade=*(const int*)0x9d62a4;
        if(fade>0&&!fade_sent&&!run_ending&&mission::active){fade_sent=true;uint8_t start=7;broadcast(Type::Activity,&start,1);}
        if(fade<=0&&state()!=0x4d13f0)fade_sent=false;
    }
    if(run_ending&&!shown_ending){
        shown_ending=run_ending;
        if(hosting){
            eventvote::close_host();
            // The result before the views end (both on the ordered reliable stream): a guest keeps its view
            // for the game-over screen instead of dropping it first.
            uint8_t result=run_ending==4&&mission::native_siege_caption_live()?
                drnet::DefeatWithSiegeCaption:uint8_t(run_ending);
            journal::on_death(); // preserve the final field context before ending the view
            broadcast(Type::Activity,&result,1);
            for(auto &p:peers)if(p.connection)mission::end_view(p);
            mission::active=false;mission::panel::reset();
        }
        if(run_ending==3)eval_local("dr-show-victory");
        else if(!hosting&&mission::ending.hold&&mission::ending_view_live())FN(0x474780,void,int)(0x4d13f0);
        else if(!hosting){mission::release_ending();eval_local("dr-show-defeat");}
    }
    if(!hosting&&mission::ending.hold){
        if(state()==0x4d13f0)mission::ending.shown=true;
        else if(mission::ending.shown)mission::release_ending(); // the screen was left
    }
    if(run_ending==4&&state()==0x4d13f0){
        static auto report=+[](){eval_local("dr-show-defeat");};
        auto button=title_control((void*)report);
        if(!button)button=action_button("TEAM RESULTS",report);
        if(button)position(button,.5f,.78f,.36f,.07f);
        for(int i=0;i<*(int*)0x6ca2e0;i++){
            auto b=btn(i);
            if(*(int*)(b+0xe0)!=0x4d147c)continue;
            *(const char**)(b+0xc8)="QUIT TO MAIN MENU";
            // A guest's quit also asks the host to bring the party back to the lobby, as dr-return-party does.
            if(!hosting&&*(void**)(b+0xe4)!=(void*)guest_game_over_quit){
                guest_game_over_native=*(int(**)(void*,int))(b+0xe4);*(void**)(b+0xe4)=(void*)guest_game_over_quit;
            }
            if(static const char *tq=getenv("DRTC_TEST_GUEST_QUIT");tq&&!hosting){ // tests only: press it after this many ms
                static uint64_t since;static bool pressed;const uint64_t now=GetTickCount64();if(!since)since=now;
                if(!pressed&&now-since>strtoull(tq,nullptr,10)){pressed=true;log_line("test: pressing QUIT TO MAIN MENU");guest_game_over_quit(b,3);break;}
            }
        }
    }
    if(hosting&&return_requested){
        return_requested=false;eval_local("quit-to-title");
    }else if(hosting&&quit_requested){
        quit_requested=false;
        if(!eventvote::modal())eval_local("mission{ handle-quit }");
    }
}
