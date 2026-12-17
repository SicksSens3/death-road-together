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
static void qa_title_logo(){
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
