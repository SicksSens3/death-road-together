// The closed book takes the former speed gauge slot. Each row is a native
// pixel silhouette, including the rings and ribbon, with no button tile.
static void notebook_icon(Layout &l){
    drnotebook::Button b(l.w,l.h,*(float*)0x4d14ac);
    bool hover=b.hit(float(lobby_mouse_x),float(lobby_mouse_y));
    const float px=std::round(b.x-8*b.u),py=std::round(b.y-(hover?10:9)*b.u);
    auto block=[&](int x,int y,int w,int h,unsigned color){
        float left=std::round(x*b.u),top=std::round(y*b.u);
        rect(px+left,py+top,std::round((x+w)*b.u)-left,std::round((y+h)*b.u)-top,color);
    };
    constexpr unsigned edge=0x1b1018;
    block(2,0,13,17,edge);block(15,1,1,15,edge);
    block(3,1,12,15,0x762b34);block(4,13,11,2,0xd49359);
    block(5,13,10,1,paper);
    block(3,1,12,12,red);block(4,1,11,1,hover?gold:0xea7452);
    block(5,2,9,10,hover?0xe75f39:0xbc4531);
    block(6,3,8,7,hover?0xfffcdd:paper);
    block(7,5,6,1,teal);block(7,7,4,1,teal);
    block(10,13,3,5,edge);block(10,13,3,3,teal);
    block(10,13,1,4,0x50c8af);block(12,16,1,1,teal);
    for(int y:{3,7,11}){
        block(0,y-1,5,4,edge);block(1,y,4,2,0xc67c31);
        block(1,y,4,1,hover?0xffefa5:gold);
    }
}
static void cover(Layout &l,float t){
    const drnotebook::Button b(l.w,l.h,*(float*)0x4d14ac);
    // Raise the book from the dashboard, then swing its cover about the spine.
    float rise=std::min(1.f,t/.42f),swing=std::max(0.f,(t-.42f)/.58f);
    float width=16*b.u+(306*l.u-16*b.u)*rise;
    float height=17*b.u+(178*l.u-17*b.u)*rise;
    float x=b.x+(l.w*.5f-b.x)*rise-width*.5f;
    float y=b.y+(l.h*.5f-b.y)*rise-height*.5f-14*l.u*rise*(1-rise);
    float lift=std::sin(swing*3.141593f);
    width*=std::cos(swing*1.570796f);
    if(width<1)return;
    auto part=[&](float a,float c,float w,float h,unsigned color){
        rect(x+width*a/306,y+height*c/178,width*w/306,height*h/178,color);
    };
    if(swing>0)l.box(0,0,306,178,0x38181b,.28f*(1-swing));
    height+=lift*12*l.u;y-=lift*6*l.u;
    part(0,0,306,178,0x421e26);part(2,2,302,174,red);
    part(5,4,296,3,0xe7744b);part(14,8,286,157,0xb94733);
    part(18,166,282,5,paper);part(18,171,282,2,0xc78754);
    part(217,166,15,18,teal);part(217,166,3,18,0x50c8af);
    part(86,42,146,68,ringShadow);part(84,40,146,68,paper);
    part(96,54,122,4,teal);part(96,71,122,4,teal);part(96,88,83,4,teal);
    part(16,8,3,156,0x772b30);
    if(swing>0)part(295,8,5,156,0xf3945e);
    for(int i=0;i<8;i++){
        part(0,32+15*i,10,5,ringShadow);part(0,32+15*i,10,3,gold);
    }
}
static void leaf(Layout &l,drnotebook::Sheet view,bool current){
    l.box(4,25,298,128,paper);l.box(16,25,1,128,0xda8f72);
    if(!view.tab)events(l,view,current);
    else if(view.tab==1)crew(l,view.member);
    else scores(l);
}
// Only the paper moves. The tabs, rings and navigation stay fixed. Clip
// the outgoing text as the fold passes instead of shrinking the glyphs.
static void flip(Layout &l,float progress){
    float t=motion.direction>0?progress:1-progress;
    const float edge=std::round(302-298*t);
    const float lift=std::sin(t*3.141593f);
    const float curl=std::min(edge-4,68*lift);
    const float fold=edge-curl;
    bool forward=motion.direction>0;
    leaf(l,forward?sheet():motion.from,forward);
    FN(0x47c7d0,void,void)();
    GLint viewport[4],prior[4];
    glGetIntegerv(GL_VIEWPORT,viewport);
    glGetIntegerv(GL_SCISSOR_BOX,prior);
    const bool testing=glIsEnabled(GL_SCISSOR_TEST);
    auto px=[&](float x){return viewport[0]+int(std::round((l.x+x*l.u)*viewport[2]/l.w));};
    auto py=[&](float y){return viewport[1]+int(std::round((l.h-l.y-y*l.u)*viewport[3]/l.h));};
    glEnable(GL_SCISSOR_TEST);
    glScissor(px(4),py(153),px(fold)-px(4),py(25)-py(153));
    leaf(l,forward?motion.from:sheet(),!forward);
    FN(0x47c7d0,void,void)();
    glScissor(prior[0],prior[1],prior[2],prior[3]);
    if(!testing)glDisable(GL_SCISSOR_TEST);
    if(curl<1)return;
    for(int i=0;i<6;i++){
        float shadow=std::min(302-edge,(6-i)*2.f*lift);
        if(shadow>0)l.box(edge,25,shadow,128,0x612516,.075f);
    }
    // Curved underside of a sheet, with stepped highlights along its rim.
    constexpr unsigned shade[]={0xad7545,0xca965e,0xe7b976,0xf3cc89,0xf8da9c,0xffe3ad,
        0xffeabc,0xffefc3,0xfff5d4,0xfff8db,0xfff4cf,0xffeab5,0xf6d693,0xd9aa65};
    int bands=std::min(14,int(curl));
    for(int i=0;i<bands;i++){
        float a=fold+std::round(curl*i/bands),b=fold+std::round(curl*(i+1)/bands);
        float bump=std::round(5*lift*std::sin(3.141593f*(i+.5f)/bands));
        l.box(a,25-bump,b-a,128+2*bump,shade[i*14/bands]);
    }
    l.box(fold,25,1,128,0xb67c50);
}
static void draw_book(Layout &l){
    float t=motion.progress(GetTickCount64());
    if(t>=1)motion={};
    if(!motion.direction&&t<.42f){cover(l,t);return;}
    if(tab==1&&!mission::crew[member_index].id){
        for(int i=0;i<8;i++)if(mission::crew[i].id){member_index=i;break;}
    }
    l.box(3,4,306,178,0x0f0f18);l.box(0,0,306,178,navy);
    const char *names[]={"1  EVENTS","2  CREW","3  REPORT"};
    for(int i=0;i<3;i++){
        l.box(8+i*92,4,89,22,tab==i?paper:teal);
        l.line(names[i],52+i*92,15,.95f,i==tab?ink:paper);
    }
    l.line("X",293,14,1.f,gold);
    footer(l);
    if(motion.direction)flip(l,t);else leaf(l,sheet(),true);
    for(int i=0;i<8;i++){l.box(3,32+15*i,9,5,ringShadow);l.box(0,32+15*i,10,3,gold);}
    if(!motion.direction&&t<1)cover(l,t);
}
