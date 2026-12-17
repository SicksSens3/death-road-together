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
