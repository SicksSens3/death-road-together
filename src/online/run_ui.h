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
static bool receive_road_pause(unsigned value){
    if(value>RoadPaused||(hosting&&value==RoadUnavailable))return false;
    if(hosting)set_road_pause(RoadState(value));
    else if(party_active&&guest_on_road&&!run_ending)road_state=RoadState(value);
    return true;
}
static bool road_pause_key(){
    RoadState current=hosting?host_road_state():road_state;
    if(current==RoadUnavailable)return false;
    RoadState desired=current==RoadDriving?RoadPaused:RoadDriving;
    if(hosting)set_road_pause(desired);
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
    if(hosting||activity>6)return false;
    if(activity==6){host_setting_up=!party_active;return true;} // the host is in the start menus
    host_setting_up=false;
    if(activity==5){leave();set_status("The host removed you from the lobby.");return true;}
    if(activity==3||activity==4){
        if(!party_active||!guest_on_road)return false;
        eventvote::clear_prompt();mission::clear_view();run_ending=activity;return true;
    }
    if(!activity&&party_active){
        eventvote::clear_prompt();mission_reset();
        if(!at_title())eval_local("quit-to-title");
    }
    reset_run_navigation();party_active=activity!=0;guest_on_road=activity==2;town_session=activity==1;
    return true;
}
// Death Road Together: a guest's road HUD, like the host's driving screen: the party's portraits in a centred
// row along the bottom with their names (from the host's road team, CrewEntry).
static void guest_road_hud(){
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
    int members[8],n=0;
    for(int i=0;i<8;i++)if(mission::crew[i].id)members[n++]=i;
    if(!n)return;
    const float spacing=.1625f*w,left=w*.5f-spacing*(n-1)*.5f,portrait_y=h*.945f,name_y=h*.975f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    for(int k=0;k<n;k++){
        const auto &e=mission::crew[members[k]];
        const auto look=mission::crew_look(e);
        const float x=left+spacing*k;
        if(!e.pet&&engine_valid(look))draw_head(look,e.owner?e.owner-1:0,x,portrait_y,h*.1/35.);
        char name[24];snprintf(name,sizeof(name),"%.16s",look.name);
        mission::set_position(x,name_y,native*.75f);
        FN(0x409d20,void,float,float,float,float)(1.f,1.f,1.f,1.f);
        FN(0x474b80,void,const char*,int)(name,1);
    }
    memcpy((void*)0x4d10c0,keep,sizeof(keep));FN(0x47c7d0,void,void)();
}
namespace native_spectator {
template<uintptr_t State> static void (*original)();
template<uintptr_t State> static void render(){
    // On the road a guest's screen is the title's road scenery (menus hidden). The game frames its road higher
    // while driving; raise the scenery to the same line so both players see the road in the same place.
    static const float road_shift=[]{const char *v=getenv("DRTC_TEST_ROAD_SHIFT");return v?float(atof(v)):.47f;}();
    if((State==0x4d147c||State==0x4d145c)&&!hosting&&party_active&&guest_on_road&&!run_ending&&road_shift!=0.f){
        glMatrixMode(GL_MODELVIEW);glPushMatrix();
        glTranslatef(0.f,-road_shift*FN(0x404e20,float,void)(),0.f);
        original<State>();
        glMatrixMode(GL_MODELVIEW);glPopMatrix();
        if(!vote_showing())guest_road_hud();
    }else original<State>();
    if(State!=0x4d1400 && lobby_id && ping_enabled){
        uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
        mission::draw_ping_indicator(false);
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
#if defined(DRTC_ROAD_BENCH) && defined(DRTC_MISSION_QA)
    road_bench::tick();
#endif
    text_size::load();
    if(refresh_cheat_menu && !console_captures()){
        refresh_cheat_menu=false;
        if(!strcmp(eventvote::settings_page(),"EXTRA"))eval_local("dr-extra");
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
        install<0x4d1400>();install<0x4d1364>();install<0x4d1374>();
        install<0x4d1354>();install<0x4d1344>();install<0x4d147c>();install<0x4d145c>();
    }
    if(state()==0x4d14bc){
        text_size::options();options_tabs::layout("SETTINGS");
    }else if(state()==0x4d153c){
        if(auto heading=qa_title_button("PLAYER 1 INPUT"))*(const char**)(heading+0xc8)="CONTROLS";
    }else if(!strcmp(eventvote::settings_page(),"MULTIPLAYER SETTINGS")){
        options_tabs::layout("MULTIPLAYER SETTINGS");
    }
    if(!lobby_id||!party_active)return;
    if(hosting){
        auto current=host_road_state();
        if(current!=road_state){road_state=current;uint8_t wire=current;broadcast(Type::RoadPause,&wire,1);}
    }
    if(hosting&&in_shared_run&&state()==0x4d13f0)run_ending=4;
    if(run_ending&&!shown_ending){
        shown_ending=run_ending;
        if(hosting){
            eventvote::close_host();
            for(auto &p:peers)if(p.connection)mission::end_view(p);
            mission::active=false;mission::panel::reset();
            uint8_t result=uint8_t(run_ending);broadcast(Type::Activity,&result,1);
        }
        if(run_ending==3)eval_local("dr-show-victory");
        else if(!hosting)eval_local("dr-show-defeat");
    }
    if(hosting&&run_ending==4&&state()==0x4d13f0){
        for(int i=0;i<*(int*)0x6ca2e0;i++){
            auto b=btn(i);
            if(*(int*)(b+0xe0)==0x4d147c)*(const char**)(b+0xc8)="QUIT TO MAIN MENU";
        }
    }
    if(hosting&&return_requested){
        return_requested=false;eval_local("quit-to-title");
    }else if(hosting&&quit_requested){
        quit_requested=false;
        if(!eventvote::modal())eval_local("mission{ handle-quit }");
    }
}
