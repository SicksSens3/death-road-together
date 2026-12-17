constexpr float lobby_column_width=.21f,lobby_column_pitch=.23f;
static float lobby_column_center(int index,int count){
    return .5f+(index-(count-1)*.5f)*lobby_column_pitch;
}

// Keep the action inside the occupied name strip so other title controls keep their space.
static uint64_t kick_id;
static int kick_seat=-1;
static int lobby_mouse_x=-1,lobby_mouse_y=-1;
static void kick_selected(){
    int seat=kick_seat;auto id=kick_id;kick_id=0;kick_seat=-1;
    if(!hosting||!lobby_id||party_active||seat<1||seat>3||!id||id==self_id||seats[seat].id!=id)return;
    auto &p=peers[seat-1];if(!p.connection||p.peer_id!=id||p.session.phase!=drnet::Phase::Ready)return;
    if(!removed(id))removed_guests.push_back(id);
    for(auto &invitee:guests)if(invitee==id)invitee=0;
    uint8_t reason=5;send_packet(p,Type::Activity,&reason,1);
    close_connection(p,"Removed by the lobby host",1003);push_roster();
    set_status("Player removed from the lobby.");
}
static uint8_t *action_button(const char *label,void (*action)()){
    const int count=*(int*)0x6ca2e0;
    if(count<0||count>=299)return nullptr;
    auto b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,0,label,(void*)0x47b960);
    if(!b)return nullptr;
    *(void**)(b+0xe8)=(void*)action;*(int*)(b+8)=128;return b;
}
static void layout_kick(bool full,float offset){
    auto button=title_control((void*)kick_selected);
    auto hover=FN(0x431460,uint8_t*,float,float)(float(lobby_mouse_x),float(lobby_mouse_y));
    int slot=-1;
    if(hosting&&full&&!party_active){
        for(int i=1;i<4;i++)if(hover&&hover==title_control((void*)card,4+i))slot=i;
        if(button&&hover==button&&!button[0xbd]&&kick_seat>0&&kick_seat<4&&seats[kick_seat].id==kick_id)slot=kick_seat;
    }
    kick_seat=slot;kick_id=slot>0?seats[slot].id:0;
    if(!kick_id){
        if(button){button[0xbd]=1;*(float*)(button+24)=-4.f*FN(0x404e00,float,void)();}
        return;
    }
    if(!button)button=action_button("KICK",kick_selected);
    if(!button)return;
    constexpr float kick_width=.06f,name_width=lobby_column_width-kick_width;
    float x=lobby_column_center(slot,4),y=.102f+offset;
    position(title_control((void*)card,4+slot),x-kick_width*.5f,y,name_width,.044f);
    position(button,x+name_width*.5f,y,kick_width,.044f);*(float*)(button+24)=0;button[0xbd]=0;
}

static drlocal::MenuFocus menu_focus;
// Only the two menu brackets pass here. The pointer, focus, confirmation
// and the game's button navigation remain under native control.
static void menu_bracket(int player,float x,float y,float value,int shadow,int mode){
    if(player<0||player>3)return;
    auto *cursor=(uint8_t*)0x79da80+player*0x38;
    auto *selected=*(uint8_t**)(cursor+0x34);
    const uintptr_t offset=uintptr_t(selected)-uintptr_t(btn(0));
    const int count=*(int*)0x6ca2e0;
    if(count<=0||count>300)return;
    const bool valid=offset<uintptr_t(count)*0x150&&offset%0x150==0&&!selected[0xbd]&&!selected[0xbe];
    const bool nav=menu_focus.navigating(state());
    auto *hover=nav||player||!menu_focus.inside?nullptr:
        FN(0x431460,uint8_t*,float,float)(float(*(int*)0x9525a0),float(*(int*)0x9525a4));
    const bool visible=menu_focus.show(player,nav,valid,hover!=nullptr);
#ifdef DRTC_ROAD_BENCH
    static const bool trace=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_MENU_FOCUS");
    if(trace&&!player&&mode==1){
        static int last=-1;
        int key=menu_focus.device*8+(valid?4:0)+(hover?2:0)+int(visible);
        if(last!=key){
            char info[104];last=key;
            snprintf(info,sizeof(info),"test: menu input=%d selected=%d hover=%d visible=%d",int(menu_focus.device),valid,hover!=nullptr,visible);
            log_line(info);
        }
    }
#endif
    if(!visible)return;
    // Some R5 title bridges recheck WASD with a Windows poll and drop
    // gamepad focus. Use their original draw trampoline only on this exact
    // title layout. Keep the roster drag and other non-title hooks intact.
    uintptr_t draw=0x431b60;
    if(at_title()&&*(uint8_t*)draw==0xe9&&*(int32_t*)(draw+1)==0xab0710-0x431b65){
        static constexpr uint8_t original[]={0x55,0x57,0xb8,0x80,0xda,0x79,0,0xe9,0x5b,0x14,0x98,0xff};
        if(!memcmp((void*)0xab0700,original,sizeof(original)))draw=0xab0700;
    }
    if(nav){
        FN(draw,void,int,float,float,float,int,int)(player,x,y,value,shadow,mode);
        return;
    }
    // Mouse users get the current hit rectangle, never the last focused
    // button or a frame of interpolation from another menu.
    const float scale=*(float*)0x4d14ac;
    if(!(scale>0.f))return;
    float &w=*(float*)(cursor+0x18),&h=*(float*)(cursor+0x1c);
    const float old_w=w,old_h=h;
    w=*(float*)(hover+0x28)/scale;h=*(float*)(hover+0x2c)/scale;
    FN(draw,void,int,float,float,float,int,int)(player,*(float*)(hover+16),*(float*)(hover+20),value,shadow,mode);
    w=old_w;h=old_h;
}

namespace text_size {
#include "../menu_layout.h"
static int &level=menu_scale_level;
static const float scales[]={.7f,.8f,.9f,1.f,1.1f,1.2f,1.3f};
static void load(){menu_scale_load(save_dir,"online-ui.ini");}
static void options(){
    auto b=menu_slider_find();
    uint8_t *local=nullptr,*last=nullptr;
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto control=btn(i);
        switch(*(uintptr_t*)(control+0xe0)){
        case 0x4d153c:
            local=control;
            if(*(const char**)(control+0xc8)==(const char*)0x4d7158)
                *(const char**)(control+0xc8)="Controls";
            break;
        case 0x4d150c:last=control; [[fallthrough]];
        case 0x4d151c:case 0x4d152c:
            control[0xbd]=control[0xbe]=1;
            // UVULA still paints disabled controls. Move their visual origin
            // outside the viewport while keeping the native row geometry.
            *(float*)(control+24)=-4.f*FN(0x404e00,float,void)();break;
        }
    }
    if(b)return;
    // Reuse the native controls row when another mod has left it available.
    if(local&&last&&!local[0xbd]&&std::abs(*(float*)(local+20)-*(float*)(last+20))<1.f){
        float sw=FN(0x404e00,float,void)(),sh=FN(0x404e20,float,void)();
        float left=(*(float*)(local+16)-*(float*)(local+32)*.5f)/sw;
        float right=(*(float*)(last+16)+*(float*)(last+32)*.5f)/sw;
        float y=*(float*)(local+20)/sh,h=*(float*)(local+36)/sh;
        float half=(right-left)*.5f;
        // The stock heading's decorative frame overlaps the row border.
        if(half>.2f&&free_area(left+half,y,2*half,h*.88f,local,b)){
            if(!b)b=menu_slider_add();
            if(b){
                float width=half-.005f;
                position(local,left+width*.5f,y,width,h);
                position(b,right-width*.5f,y,width,h);return;
            }
        }
    }
    if(b)return;
    // Prefer any unused area of the stock Options page, including modded layouts.
    for(float y:{.94f,.06f,.87f,.13f,.80f,.20f,.73f,.27f,.66f,.34f,.59f,.41f,.52f}){
        for(float x:{.80f,.20f,.5f}){
            if(!free_area(x,y,.28f,.05f))continue;
            if(auto control=menu_slider_add())position(control,x,y,.28f,.05f);
            return;
        }
    }
    // A completely filled layout still has space on the existing Fast Text row.
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto row=btn(i);auto label=*(const char**)(row+0xc8);
        if(!label||strcmp(label,"Fast Text"))continue;
        auto extra=menu_slider_add();if(!extra)return;
        float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
        float x=*(float*)(row+16)/w,y=*(float*)(row+20)/h,width=*(float*)(row+32)/w,height=*(float*)(row+36)/h;
        position(row,x-width*.25f,y,width*.49f,height);position(extra,x+width*.25f,y,width*.49f,height);return;
    }
}
// Wrapped event bodies call back into the same text renderer. Apply the
// preference once, and restore the game's drawing state after each batch.
static bool drawing_scaled;
static bool drawing_console_buttons;
static int cursor_typing(){
    return drlocal::cursor_typing(drawing_console_buttons,FN(0x4343a0,int,void));
}
static void console_buttons(){
    drlocal::ScopedDrawFlag native_font(drawing_scaled);
    drlocal::ScopedDrawFlag text_entry(drawing_console_buttons);
    FN(0x475770,void,void)();
}
template<class Draw> static int scaled(Draw draw){
    if(drawing_scaled)return draw();
    auto scale=(double*)0x4d10d8;double x=scale[0],y=scale[1];
    drawing_scaled=true;scale[0]=x*scales[level];scale[1]=y*scales[level];
    int result=draw();
    scale[0]=x;scale[1]=y;drawing_scaled=false;return result;
}
static int label(void *font,const char *s,int align,int effect){
    return scaled([&]{return FN(0x4038b0,int,void*,const char*,int,int)(font,s,align,effect);});
}
static int span(void *font,const char *s,int len,int align,int effect){
    return scaled([&]{return FN(0x403630,int,void*,const char*,int,int,int)(font,s,len,align,effect);});
}
static int wrap(void *b,int event){
    // Event 6 paints the button face at its native hit-box size. Only the
    // label and its line wrapping use the player’s text preference.
    if(event!=7)return FN(0x47ad50,int,void*,int)(b,event);
    float &unit=*(float*)0x4d14ac,prior=unit;unit=prior*scales[level];
    int result=scaled([&]{return FN(0x47ad50,int,void*,int)(b,event);});
    unit=prior;return result;
}
}
