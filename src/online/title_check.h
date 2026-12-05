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
namespace eventvote {static int &num(int offset);}
static bool qa_choice_ready(uint8_t *button){
    return button&&!button[0xbe]&&eventvote::num(0x13e8)>=eventvote::num(0x13ec);
}
