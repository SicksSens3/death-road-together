// Inside journal. Signals are short-lived presentation state. Only the host
// samples rooms. A client's request contains no seat, actor or action ID.
namespace field_ui {
using namespace drjournal;
static constexpr unsigned colors[]={0x7ee4ff,0xffc554,0xc0ef90,0xff9796};
static uint64_t expire[4],next;
static bool wheel,map;
static int highlighted,picker,page;
static constexpr int page_size=6;
static float ox,oy,unit;
static int room=-1;
static Spot anchor;
static uint64_t rendered;
static void clear(){
    wheel=map=false;room=-1;rendered=next=0;
    for(auto &e:expire)e=0;
}
static void sample(){
    if(!hosting)return;
    uint32_t epoch=mission::active?mission::epoch:0;
    if(!epoch||epoch!=book.epoch){book.atlas={};clear();}
    book.epoch=epoch;
    if(!epoch)return;
    auto &a=book.atlas;
    for(int i=0;i<4;i++){
        auto t=mission::survivor[i];
        Spot p{};
        if(t&&seats[i].id&&t[2]==1&&t[4]<200&&!field(t,0x54)){
            float x=*(float*)(t+0x2c),y=*(float*)(t+0x30);
            if(x>=-8192&&x<=8192&&y>=-8192&&y<=8192)
                p={int16_t(std::round(x)),int16_t(std::round(y)),uint8_t(t[4]+1)};
        }
        a.move(i,p);
        if(GetTickCount64()>=expire[i]){a.calls[i]=0;a.pins[i]={};}
    }
}
static bool accept(int seat,const Signal &s){
    if(!s.valid()||seat<0||seat>=4)return false;
    auto now=GetTickCount64();
    if(!hosting||!party_active||!mission::active||hold_since||run_ending||
       s.epoch!=mission::epoch||s.epoch!=book.epoch||!book.atlas.accepts(seat,s)||
       now+4000<expire[seat])return true;
    book.atlas.calls[seat]=s.kind;
    book.atlas.pins[seat]=on_player(s.kind)?book.atlas.players[seat]:s.point;
    expire[seat]=now+5000;sampled=0;
    return true;
}
static Spot target(int x,int y){
    int i=local_slot();if(i<0||i>=4)return {};
    auto here=book.atlas.players[i];
    if(here.room&&here.room==room+1&&unit>0&&x>=0&&y>=0&&GetTickCount64()-rendered<350){
        here.x=int16_t(std::clamp(std::round((x-ox)/unit),-8192.f,8192.f));
        here.y=int16_t(std::clamp(std::round((y-oy)/unit),-8192.f,8192.f));
    }
    return here;
}
static void send_call(int kind){
    wheel=false;
    const auto now=GetTickCount64();
    int i=local_slot();if(i<0||i>=4||!sendable(kind)||now<next)return;
    Signal s{book.epoch,on_player(kind)?book.atlas.players[i]:anchor,uint8_t(kind)};
    if(!s.valid())return;
    next=now+1050;
    if(hosting)accept(i,s);
    else if(peers[0].session.phase==drnet::Phase::Ready)send_packet(peers[0],Type::Signal,&s,sizeof(s));
}
static int sector(int x,int y){
    Layout l;
    return wedge(int(std::floor((x-l.w*.5f)/l.u)),int(std::floor((y-l.h*.5f)/l.u)));
}
// Each horizontal run has a flat color. Cache once so frame cost is
// independent of resolution and no trig is needed per pixel during play.
struct Band {int x,y,width,part,tone;};
static std::vector<Band> make_ring(){
    std::vector<Band> runs;
    for(int y=-93;y<93;y++){
        for(int x=-93;x<93;x++){
            int rr=(2*x+1)*(2*x+1)+(2*y+1)*(2*y+1);
            if(rr>=4*93*93)continue;
            int part=wedge(x,y);
            int tone=part?(rr>=4*88*88||rr<4*45*45?1:rr>4*67*67?2:3):
                     rr<4*38*38?4:rr<4*40*40?5:0;
            if(!runs.empty()){
                auto &b=runs.back();
                if(b.y==y&&b.part==part&&b.tone==tone){b.width++;continue;}
            }
            runs.push_back({x,y,1,part,tone});
        }
    }
    return runs;
}
static void draw_ring(Layout &l){
    static const auto runs=make_ring();
    constexpr unsigned normal[]={0x0b101d,0x48978f,0x23475a,0x203e50,0x192336,0x48978f};
    constexpr unsigned active[]={0x0b101d,gold,0x965522,0x824224};
    for(auto b:runs){
        unsigned color=b.part&&b.part==highlighted?active[b.tone]:normal[b.tone];
        float x=std::round(l.w*.5f+b.x*l.u),y=std::round(l.h*.5f+b.y*l.u);
        float right=std::round(l.w*.5f+(b.x+b.width)*l.u),bottom=std::round(l.h*.5f+(b.y+1)*l.u);
        rect(x,y,right-x,bottom-y,color);
    }
    // Small pixel keycaps keep the entire label readable on the narrow spokes.
    for(int i=0;i<10;i++){
        float t=i*.62831853f,x=153+67*std::sin(t),y=89-67*std::cos(t);
        bool hi=highlighted==i+1;
        char digit[]={char('0'+(i+1)%10),0};
        l.box(x-5,y-10,10,10,hi?gold:0x132233);
        l.line(digit,x,y-5,.86f,hi?navy:0x8ce3cc);
        l.line(label(i+1),x,y+6,i==0?.72f:.78f,hi?0xffe38f:paper);
    }
    l.line("TEAM CALL",153,72,.92f,0x8ce3cc);
    l.box(130,79,46,1,teal);
    l.line(highlighted?label(highlighted):"CHOOSE",153,89,1.22f,gold);
    l.line(variants(highlighted)?"PICK A LINE":"V  CLOSE",153,105,.8f,paper);
}
static void select_slot(int slot){
    if(!picker&&variants(slot)){picker=slot;page=highlighted=0;return;}
    if(picker){
        if(slot<1||slot>page_size)return;
        slot=choice(picker,page*page_size+slot-1);
        if(!slot)return;
    }
    send_call(slot);
}
static int rows(){return std::min(page_size,variants(picker)-page_size*page);}
static int top(){return 89-rows()*10;}
static void step(int delta){
    page=std::clamp(page+delta,0,(variants(picker)-1)/page_size);
    highlighted=0;
}
static int hit_line(int x,int y){
    Layout l;float a=(x-l.x)/l.u,b=(y-l.y)/l.u;
    if(a<60||a>=246)return 0;
    if(b>=top()&&b<top()+rows()*20)return 1+int((b-top())/20);
    if(b>=top()+rows()*20&&b<top()+rows()*20+20){
        if(a<96&&page)return -1;
        if(a>210&&(page+1)*page_size<variants(picker))return -2;
        if(a>126&&a<180)return -3;
    }
    return 0;
}
static void draw_picker(Layout &l){
    int start=top(),end=start+rows()*20;
    l.box(56,start-24,194,end-start+46,0x0b101d);
    l.box(58,start-22,190,end-start+42,navy);
    l.box(58,start-22,190,2,gold);
    l.line(label(picker),153,start-11,1.17f,gold);
    for(int i=0;i<rows();i++){
        bool hi=i+1==highlighted;
        int y=start+i*20;
        l.box(61,y,184,18,hi?gold:teal);
        l.box(62,y+1,182,16,hi?0x824224:0x203e50);
        char digit[]={char('1'+i),0};
        l.line(digit,72,y+9,.9f,hi?gold:0x8ce3cc);
        auto line=label(choice(picker,page*page_size+i));
        l.line(line,158,y+9,std::min(1.f,29.f/strlen(line)),paper);
    }
    if(page)l.line("< PREV",80,end+10,.8f,gold);
    l.line("ESC  BACK",153,end+10,.83f,highlighted==-3?gold:paper);
    if((page+1)*page_size<variants(picker))l.line("NEXT >",226,end+10,.8f,gold);
}
static bool input(uint32_t type,uint32_t scan,uint8_t *e){
    if(!book.epoch||opened||run_ending||vote_showing()||mission::panel::opened){
        wheel=map=false;return false;
    }
    bool key=type==0x300&&!e[13];
    if(key&&scan==16){map=!map;wheel=false;return true;}
    if(key&&scan==25){
        map=false;wheel=!wheel;picker=page=highlighted=0;anchor=target(lobby_mouse_x,lobby_mouse_y);return true;
    }
    if(key&&scan==41&&(map||wheel)){
        if(wheel&&picker)picker=highlighted=0;else map=wheel=false;
        return true;
    }
    if(wheel&&picker&&key&&(scan==79||scan==80)){step(scan==79?1:-1);return true;}
    if(wheel&&picker&&type==0x403){
        int dy;memcpy(&dy,e+20,4);if(dy)step(dy>0?-1:1);return true;
    }
    if(wheel&&key&&scan>=30&&scan<=39){select_slot(scan-29);return true;}
    if(type==0x401||type==0x400){
        int x,y;memcpy(&x,e+20,4);memcpy(&y,e+24,4);
        if(wheel){
            highlighted=picker?hit_line(x,y):sector(x,y);
            if(type==0x401){
                if(e[16]!=1||highlighted==-3){
                    if(picker)picker=highlighted=0;else wheel=false;
                }else if(highlighted<0)step(highlighted==-1?-1:1);
                else if(highlighted)select_slot(highlighted);
                else wheel=false;
                return true;
            }
        }else if(type==0x401&&e[16]==2&&!map){anchor=target(x,y);send_call(Here);return true;}
        else if(type==0x401&&map){map=false;return true;}
    }
    return false;
}
static void pins(int current,float x,float y,float u){
    room=current;ox=x;oy=y;unit=u;rendered=GetTickCount64();
    if(!book.epoch||u<=0)return;
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    struct Tag {float x,y,half;} placed[4];
    int used=0;
    for(int i=0;i<4;i++){
        auto &a=book.atlas;auto p=a.pins[i];int k=a.calls[i];
        if(!k||p.room!=current+1)continue;
        float px=x+p.x*u,py=y+p.y*u;
        if(px<0||py<0||px>=w||py>=h)continue;
        for(int j=0;j<5;j++)rect(px+(j-2.5f)*u,py-(5-std::abs(j-2))*u,u,(5-std::abs(j-2))*u,colors[i]);
        char tag[64];snprintf(tag,sizeof(tag),"P%d %s",i+1,drjournal::label(k));
        float half=std::min(92.f,std::max(30.f,2.2f*strlen(tag)+4));
        float tx=std::clamp(px,half*u,std::max(half*u,w-half*u));
        float ty=std::max(6*u,py-(on_player(k)?31:12)*u);
        // Try lanes above, then below. Nearby speakers can share a position.
        const auto fits=[&](float y){
            if(y<6*u||y>h-6*u)return false;
            for(int j=0;j<used;j++)if(std::abs(tx-placed[j].x)<(half+placed[j].half+1)*u&&
                                        std::abs(y-placed[j].y)<11*u)return false;
            return true;
        };
        const float base=ty;
        for(int lane=1;lane<=used&&!fits(ty);lane++)if(fits(base-lane*12*u))ty=base-lane*12*u;
        for(int lane=1;lane<=used&&!fits(ty);lane++)if(fits(base+lane*12*u))ty=base+lane*12*u;
        placed[used++]={tx,ty,half};
        rect(tx-half*u,ty-5*u,2*half*u,10*u,navy,.92f);
        text(tag,tx,ty,std::min(.75f,30.f/strlen(tag))*u,colors[i]);
    }
    memcpy((void*)0x4d10c0,saved,96);
}
static bool draw(Layout &l){
    if(!book.epoch||opened||run_ending||vote_showing()||mission::panel::opened){wheel=map=false;return false;}
    auto &a=book.atlas;
    if(!wheel&&!map){
        int row=0;
        for(int i=0;i<4;i++)if(a.calls[i]){
            char line[40];snprintf(line,sizeof(line),"P%d  %s  R%u",i+1,label(a.calls[i]),a.pins[i].room);
            l.box(2,24+12*row,112,11,navy);l.line(line,58,30+12*row,std::min(.81f,20.f/strlen(line)),colors[i]);row++;
        }
        return false;
    }
    rect(0,0,l.w,l.h,0x101223,.68f);
    if(wheel){
        if(picker)draw_picker(l);else draw_ring(l);
    }else{
        l.box(0,0,306,178,navy);
        l.line("ROOM MAP",85,13,1.2f,gold);
        l.line("CREW",238,13,1.2f,gold);
        int ids[200],count=0;
        for(int i=1;i<=200;i++)if(a.seen(i))ids[count++]=i;
        // A schematic of the rooms actually explored. Never reveal unseen exits.
        const int local=local_slot();
        const bool nearby=count<=10&&local>=0&&local<4&&a.players[local].room;
        int per=count<=24?5:count<=70?9:15;
        float cell=std::min(27.f,std::min(158.f/per,(nearby?57.f:120.f)/std::max(1,(count+per-1)/per)));
        auto pos=[&](int id,bool y){
            int i=int(std::find(ids,ids+count,id)-ids);
            return y?32+cell*(i/per):12+cell*(i%per)+cell*.5f;
        };
        for(auto e:a.links)if(e.from){
            float x=pos(e.from,false),y=pos(e.from,true),dx=pos(e.to,false)-x,dy=pos(e.to,true)-y;
            int steps=int(std::max(std::abs(dx),std::abs(dy))/2);
            for(int i=0;i<steps;i++)l.box(x+dx*i/steps,y+dy*i/steps,2,2,0x739399);
        }
        for(int i=0;i<count;i++){
            int id=ids[i];float x=pos(id,false),y=pos(id,true);
            unsigned color=teal;
            for(int k=0;k<4;k++)if(a.players[k].room==id)color=0x8a4d24;
            l.box(x-cell*.41f,y-cell*.35f,.82f*cell,.7f*cell,color);
            char n[5];snprintf(n,sizeof(n),"%d",id);
            l.line(n,x,y,std::min(.87f,cell/19.f),paper);
            for(int k=0;k<4;k++)if(a.players[k].room==id||a.pins[k].room==id)
                l.box(x+cell*(-.4f+k*.2f),y+cell*.31f,cell*.19f,2,colors[k]);
        }
        if(nearby){
            // Relative positions in the local room. World coordinates never
            // come from guessed walls or unloaded rooms.
            auto center=a.players[local];float scale=.73f;
            for(auto p:a.players)if(p.room==center.room)
                scale=std::min(scale,std::min(64.f/(1+std::abs(p.x-center.x)),24.f/(1+std::abs(p.y-center.y))));
            l.box(10,84,151,64,0x12192b);
            for(int x=25;x<160;x+=15)l.box(x,85,.5f,62,0x23354b);
            for(int y=100;y<145;y+=16)l.box(11,y,149,.5f,0x23354b);
            l.line("YOUR ROOM",85,77,.74f,paper);
            for(int i=0;i<4;i++){
                auto p=a.players[i];
                if(p.room==center.room){
                    float x=85+(p.x-center.x)*scale,y=116+(p.y-center.y)*scale;
                    l.box(x-2,y-2,5,5,colors[i]);
                    char tag[]={char('1'+i),0};
                    l.line(tag,x+(i%2?5:-5),y+(i<2?-4:4),.74f,colors[i]);
                }
                p=a.pins[i];
                if(p.room==center.room){
                    float x=85+std::clamp((p.x-center.x)*scale,-70.f,70.f);
                    float y=116+std::clamp((p.y-center.y)*scale,-26.f,26.f);
                    l.line("!",x,y,1.1f,colors[i]);
                }
            }
        }
        for(int i=0;i<4;i++)if(a.players[i].room||a.calls[i]){
            char b[48];auto p=a.players[i];
            snprintf(b,sizeof(b),"P%d %.12s   R%u",i+1,book.score[i].name,p.room);
            l.line(b,237,34+i*30,.9f,colors[i]);
            if(a.calls[i])snprintf(b,sizeof(b),"%s   R%u",label(a.calls[i]),a.pins[i].room);
            else snprintf(b,sizeof(b),"x %d   y %d",p.x,p.y);
            l.line(b,237,46+i*30,std::min(.79f,22.f/strlen(b)),paper);
        }
        l.line("M  CLOSE     V  CALL     MIDDLE MOUSE  PING",153,165,.84f,gold);
    }
    return true;
}
}
static bool signal(int i,const drnet::Packet &p){
    return field_ui::accept(i,mission_value<drjournal::Signal>(p));
}
static void pins(int room,float x,float y,float u){field_ui::pins(room,x,y,u);}
