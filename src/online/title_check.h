static uint8_t *qa_title_button(const char *text){
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto *button=btn(i);
        const char *label=*(const char**)(button+0xc8);
        if(label&&!strcmp(label,text))return button;
    }
    return nullptr;
}
static void qa_title_click(uint8_t *button){
    if(button&&*(void**)(button+0xe4))FN(*(void**)(button+0xe4),int,void*,int)(button,3);
}
#ifdef DRTC_ROAD_BENCH
// A real resize and queued mouse events, confined to the fake-Steam window.
// No native click callback or cursor position is supplied by this test.
static void qa_title_resize(){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TITLE_RESIZE");
    if(!enabled||!at_title()||!title_exit_behind_bushes||native_title_logo!=(int(*)(void*,int))0xab3010)return;
    auto lib=GetModuleHandleA("SDL2.dll");
    static auto window=resolve<void*(__cdecl*)()>(lib,"SDL_GL_GetCurrentWindow");
    static auto resize=resolve<void(__cdecl*)(void*,int,int)>(lib,"SDL_SetWindowSize");
    static auto id=resolve<uint32_t(__cdecl*)(void*)>(lib,"SDL_GetWindowID");
    static auto push=resolve<int(__cdecl*)(void*)>(lib,"SDL_PushEvent");
    static auto pads=resolve<int(__cdecl*)()>(lib,"SDL_NumJoysticks");
    static const int sizes[][2]={{1024,576},{1280,720},{1920,1080},{2560,1440},{1024,576}};
    static unsigned index,step;
    static uint64_t due;
    static uint32_t seed;
    static bool geometry,old_clear,queued;
    const auto now=GetTickCount64();
    if(index>=sizeof(sizes)/sizeof(*sizes)||now<due||!window||!id||!push||!resize)return;
    auto win=window();if(!win)return;
    const int w=sizes[index][0],h=sizes[index][1];
    auto &pick=*(volatile uint32_t*)0xab0c98;
    auto hit=[](float x,float y){return FN(0x431460,uint8_t*,float,float)(x,y);};
    auto send=[&](int type,float x,float y){
        uint32_t e[14]{};e[0]=type;e[2]=id(win);e[5]=uint32_t(w*x);e[6]=uint32_t(h*y);
        if(type==0x400)e[7]=1;
        else e[4]=type==0x401?0x10101:0x10001;
        return push(e)==1;
    };
    due=now+140;
    switch(step++){
    case 0:
        if(!index)log_line(pads&&pads()>0?"test: input joystick detected":"test: input no joystick");
        resize(win,w,h);due=now+1250;break;
    case 1:{
        auto *logo=title_control((void*)title_logo);
        const auto g=drexit::layout(w,h,*(float*)0x4d14ac);
        geometry=int(FN(0x404e00,float,void)())==w&&int(FN(0x404e20,float,void)())==h&&
            logo&&title_logo_scale>0&&hit(w*.201f,h*.438f)==logo&&hit(w*.086f,h*.38f)==logo&&
            hit(w*.316f,h*.497f)==logo&&hit(w*.201f,h*.609f)==title_control((void*)open_mode_screen)&&
            title_exit_button&&hit(w*g.box_x,h*g.box_y)==title_exit_button;
        if(!geometry||hit(w*.72f,h*.615f)){
            char msg[128];snprintf(msg,sizeof(msg),"test: resize %dx%d invalid geometry actual=%.0fx%.0f",w,h,FN(0x404e00,float,void)(),FN(0x404e20,float,void)());
            log_line(msg);step=0;++index;break;
        }
        seed=pick;queued=send(0x400,.72f,.615f);break;
    }
    case 2:queued&=send(0x401,.72f,.615f);break;
    case 3:queued&=send(0x402,.72f,.615f);due=now+350;break;
    case 4:old_clear=seed==pick;seed=pick;queued&=send(0x400,.201f,.438f);break;
    case 5:queued&=send(0x401,.201f,.438f);break;
    case 6:queued&=send(0x402,.201f,.438f);due=now+550;break;
    case 7:{
        char msg[128];snprintf(msg,sizeof(msg),"test: resize %dx%d geometry=%d old_clear=%d click=%d queued=%d",w,h,geometry,old_clear,seed!=pick,queued);
        log_line(msg);send(0x400,.72f,.615f);step=0;++index;due=now+800;break;
    }
    }
}
// Exercise the normal SDL event path without moving the desktop pointer.
static void qa_menu_focus(){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_MENU_FOCUS");
    if(!enabled||!title_logo_scale)return;
    static auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent");
    static uint64_t start=GetTickCount64();
    static int previous=-1;
    int step=int((GetTickCount64()-start)/1550);
    if(step==previous||step>5||!push)return;
    previous=step;
    // SDL_PushEvent does not change the physical keyboard or pad state
    // polled by UVULA. Supply the corresponding native focus change too.
    if(step==3||step==4){
        const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
        FN(0x4326d0,void,int,float,float)(0,.201f*w,(step==3?.662f:.715f)*h);
    }
    uint8_t event[56]{};
    int32_t type=step==3?0x300:step==4?0x651:0x400;
    memcpy(event,&type,4);
    if(type==0x400){
        int x=int(FN(0x404e00,float,void)()*(step==1?.201f:.72f));
        int y=int(FN(0x404e20,float,void)()*(step==1?.609f:.615f));
        memcpy(event+20,&x,4);memcpy(event+24,&y,4);
        event[28]=1;
    }else if(type==0x300){
        event[12]=1;event[16]=81;
        int key=0x40000051;memcpy(event+20,&key,4);
    }else{event[12]=12;event[13]=1;}
    push(event);
    if(type!=0x400){
        event[0]++;event[type==0x300?12:13]=0;push(event);
    }
}
static void qa_title_logo(){
    // Show each theme by day, at sunset and at night. P2 hovers the
    // board through the game's own event queue, without moving the mouse.
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_GUARDRAIL")&&title_logo_scale&&
       native_title_logo==(int(*)(void*,int))0xab3010&&title_exit_behind_bushes){
        static const uint64_t start=GetTickCount64();
        const unsigned step=unsigned((GetTickCount64()-start)/2000%15);
        *(unsigned*)0xab0c88=step%5;
        *(unsigned*)0xab0c8c=step/5;
        static bool sent=false;
        if(!sent&&!getenv("DRTC_TEST_HOST")&&title_exit_button){
            if(auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent")){
                int32_t motion[14]{};motion[0]=0x400;
                motion[5]=int(*(float*)(title_exit_button+16));
                motion[6]=int(*(float*)(title_exit_button+20));motion[7]=1;
                sent=push(motion)==1;
            }
        }
        return;
    }
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_LOGO_HIT")||!title_logo_scale)return;
    static uint64_t start=GetTickCount64();
    static bool done=false;
    if(done||GetTickCount64()-start<3300)return;
    auto *logo=title_control((void*)title_logo);
    if(!logo||logo[0xbd]||native_title_logo!=(int(*)(void*,int))0xab3010)return;
    done=true;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    auto hit=[](float x,float y){return FN(0x431460,uint8_t*,float,float)(x,y);};
    // Independent screen coordinates from the reference 16:9 layout.
    bool moved=hit(.201f*w,.438f*h)==logo&&hit(.086f*w,.38f*h)==logo&&hit(.316f*w,.497f*h)==logo;
    bool cleared=hit(.72f*w,.615f*h)==nullptr&&hit(.76f*w,.7f*h)==nullptr;
    bool adjacent=hit(.201f*w,.609f*h)==title_control((void*)open_mode_screen);
    char info[144];snprintf(info,sizeof(info),"test: logo %.0fx%.0f moved=%d old_clear=%d start=%d road_edge=%.4f",w,h,moved,cleared,adjacent,title_logo_road_left);
    log_line(info);
    if(!moved||!cleared||!adjacent)return;
    auto &seed=*(volatile uint32_t*)0xab0c98;
    auto initial=seed;
    qa_title_click(hit(.201f*w,.438f*h));
    log_line(seed!=initial?"test: logo rerolled background":"test: logo reroll failed");
}
#endif
namespace eventvote {static int &num(int offset);}
static bool qa_choice_ready(uint8_t *button){
    return button&&!button[0xbe]&&eventvote::num(0x13e8)>=eventvote::num(0x13ec);
}
