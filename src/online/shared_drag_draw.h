namespace shared_drag {
static void icon(int item,float x,float y,float scale,float alpha){
    if(item<=0||item>=weapon_limit)return;
    auto def=FN(0x4be5e0,const uint8_t*,int)(item);
    if(!def)return;
    int id=*(const int*)(def+0x5c);
    if(id<=0||id>=mission::sprites())return;
    const auto *atlas=*(uint8_t**)0x86ca3c;
    if(!atlas)return;
    const auto *sprite=atlas+32*id;
    if(!*(void*const*)(sprite+0x1c))return;
    // Match the native Equip icon transform and atlas pivot (0x4b5b24).
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    mission::set_position(x,y,scale);
    FN(0x409bb0,void,double)(90.);
    FN(0x409f60,void,double)(double(*(const int16_t*)(sprite+0x16)));
    FN(0x409d20,void,float,float,float,float)(0,0,0,alpha);
    mission::draw_sprite_placed(id,0);
    FN(0x409f10,void,double,double)(-1.,-1.);
    FN(0x409d20,void,float,float,float,float)(1,1,1,alpha);
    mission::draw_sprite_placed(id,0);
    memcpy((void*)0x4d10c0,saved,sizeof(saved));
}
static void pip(int seat,float x,float y,float s){
    if(unsigned(seat)>=4)return;
    float rgb[4]{};FN(0x4319c0,void,float*,int)(rgb,seat);
    title_run::rectangle(x-s,y-s,6*s,6*s,0,0,0,1);
    title_run::rectangle(x,y,4*s,4*s,rgb[0],rgb[1],rgb[2],1);
}
static void draw(){
    if(!lobby_id||!party_active||hold_since||run_ending||vote_showing())return;
    bool watching_trunk=!hosting&&board.menu==Trunk&&!screen&&!mission::panel::view.deployed;
    if(!screen&&!watching_trunk)return;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),s=std::max(1.f,std::floor(*(float*)0x4d14ac));
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    using title_run::rectangle;
    if(watching_trunk){
        rectangle(0,0,w,h,.03f,.025f,.04f,1.f);
        rectangle(.164f*w,.135f*h,.814f*w,.74f*h,.075f,.06f,.085f,1.f);
        rectangle(.18f*w,.16f*h,.782f*w,.09f*h,.075f,.18f,.34f,1);
        eventvote::settle_text("EQUIP   -   P1'S TRUNK",.57f*w,.205f*h,s,1,1,1);
        for(int k=0;k<14;k++){
            auto c=board.trunk[k];
            float x=w*(.267f+.155f*(k%5)),y=h*(.37f+.18f*(k/5));
            rectangle(x-.072f*w,y-.08f*h,.144f*w,.16f*h,.33f,.3f,.33f,1);
            rectangle(x-.072f*w,y-.08f*h,.13f*w,.14f*h,.24f,.16f,.17f,1);
            if(c.item)icon(c.item,x,y,s,board.held[0].token&&board.held[0].key==k?.5f:1.f);
            if(c.count>1){char text[8];snprintf(text,sizeof(text),"%d",c.count);
                eventvote::settle_text(text,x,y+.045f*h,s,1,1,1);}
        }
    }
    static struct Motion {uint32_t token;float x,y;} motion[4];
    int me=hosting?0:local_slot();
    for(int i=0;i<4;i++){
        auto g=i==me?mine:board.held[i];
        if(!g.token||(!watching_trunk&&board.menu!=screen&&i!=me)){motion[i]={};continue;}
        if(!watching_trunk){
            auto b=button(g.key,screen);
            if(!b)continue;
            float x=*(float*)(b+16),y=*(float*)(b+20);
            float bw=*(float*)(b+32),bh=*(float*)(b+36);
            rectangle(x-bw*.5f,y-bh*.5f,bw,bh,.055f,.03f,.05f,.5f);
        }
        float x=g.x*w/Extent,y=g.y*h/Extent;
        auto &m=motion[i];
        if(m.token!=g.token||i==me)m={g.token,x,y};
        else{m.x+=(x-m.x)*.38f;m.y+=(y-m.y)*.38f;}
        icon(g.item,m.x,m.y,s,1);
        pip(i,m.x+8*s,m.y-8*s,s);
    }
    if(GetTickCount64()<notice_until){
        rectangle(w*.5f-22*s,h*.5f-7*s,44*s,14*s,.05f,.015f,.015f,.94f);
        eventvote::settle_text("CAN'T",w*.5f,h*.5f,s,1,.48f,.32f);
    }
    memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
}
}
