// Inside journal. Signals are short-lived presentation state. Only the host
// samples rooms. A client's request contains no seat, actor or action ID.
namespace field_ui {
using namespace drjournal;

static uint64_t expire[4],next;
static bool wheel,map;
static int highlighted;
// Retain across missions and held-seat reconnects. Reset with the run.
static struct Speaker {uint64_t owner;RecentCalls recent;} speakers[4];
static void reset_calls(){for(auto &speaker:speakers)speaker={};}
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
    auto &speaker=speakers[seat];
    if(speaker.owner!=seats[seat].id)speaker={seats[seat].id,{}};
    uint32_t roll=0;
    // Keep presentation randomness independent of game events and dice.
    if(variants(s.kind)&&BCryptGenRandom(nullptr,(PUCHAR)&roll,sizeof(roll),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
        roll=uint32_t(now)*2654435761u;
    book.atlas.calls[seat]=speaker.recent.resolve(s.kind,roll);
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
    int i=local_slot();if(i<0||i>=4||!requestable(kind)||now<next)return;
    Signal s{book.epoch,on_player(kind)?book.atlas.players[i]:anchor,uint8_t(kind)};
    if(!s.valid())return;
    next=now+1050;
    if(hosting)accept(i,s);
    else if(peers[0].session.phase==drnet::Phase::Ready)send_packet(peers[0],Type::Signal,&s,sizeof(s));
}
static constexpr float wheel_scale=.75f;
static int sector(int x,int y){
    Layout l(wheel_scale);
    // Invert the rounded edges used by the ring at fractional pixel scales.
    auto cell=[&](int p,float extent){return int(std::ceil((p+.5f-extent*.5f)/l.u))-1;};
    return wedge(cell(x,l.w),cell(y,l.h));
}
// Each horizontal run has a flat color. Cache once so frame cost is
// independent of resolution and no trig is needed per pixel during play.
struct Band {int x,y,width,part,tone;};
static std::vector<Band> make_ring(){
    std::vector<Band> runs;
    int top[11],bottom[11]{};
    std::fill_n(top,11,93);
    auto part_at=[](int x,int y){
        if((2*x+1)*(2*x+1)+(2*y+1)*(2*y+1)<4*40*40)return 11;
        return wedge(x,y);
    };
    uint8_t grid[192][192]{};
    for(int y=-92;y<92;y++)for(int x=-92;x<92;x++){
        int k=part_at(x,y);
        grid[y+96][x+96]=uint8_t(k);
        if(k&&k<=10){top[k]=std::min(top[k],y);bottom[k]=std::max(bottom[k],y);}
    }
    for(int y=-93;y<93;y++)for(int x=-93;x<93;x++){
        if((2*x+1)*(2*x+1)+(2*y+1)*(2*y+1)>=4*93*93)continue;
        const int a=x+96,b=y+96,k=grid[b][a];
        int tone=0;
        if(k){
            // Trace the bevel along both the circular edges and the spokes.
            if(grid[b-1][a]!=k||grid[b][a-1]!=k)tone=1;
            else if(grid[b+1][a]!=k||grid[b][a+1]!=k)tone=2;
            else if(grid[b-2][a]!=k||grid[b][a-2]!=k||grid[b+2][a]!=k||grid[b][a+2]!=k)tone=3;
            else if(k!=11)tone=4+(y-top[k])*7/(bottom[k]-top[k]+1);
        }
        int part=k==11?0:k;
        if(!runs.empty()){
            auto &last=runs.back();
            if(last.y==y&&last.part==part&&last.tone==tone){last.width++;continue;}
        }
        runs.push_back({x,y,1,part,tone});
    }
    return runs;
}
// One small pixel sign per action, with a dark edge like the HUD icons.
static void icon(Layout &l,int id,int x,int y){
    // Highlights, base color, shade and ink. Trace a black edge first.
    struct Art {unsigned body,shade;const char *pixels[9];};
    static constexpr Art signs[]={
        {0xffe320,0xf48c15,{"..wwbbb..",".wbbbbbs.","bwbbbbbbs","bbxbbbxbs","bbbbbbbbs",
                            "bbxbbbxbs","bbsxxxsbs",".bbbbbbs.","..sssss.."}},
        {0x4fe5ff,0x167bea,{".........","w...w....","bb..bb...","sbb.sbb..",".sbb.sbb.",
                            "sbb.sbb..","bb..bb...","s...s....","........."}},
        {0xff8249,0xd12b21,{".........","....w...w","...bb..bb","..bbs.bbs",".bbs.bbs.",
                            "..bbs.bbs","...bb..bb","....s...s","........."}},
        {0xffdd63,0xe98820,{"..w......",".wbb..w..",".wbs.wbb.",".sss.wbs.",".wbs.sss.",
                            ".wbs.wbs.",".wbs.wbs.",".sss.sss.",".bbb.bbb."}},
        {0x4fff50,0x009942,{".......w.","......wb.",".....wbs.","....wbs..","wb.wbs...",
                            "sbbbbs...",".sbbs....","..ss.....","........."}},
        {0xc3cce1,0x6d7097,{".........",".w....w..","bwwwwwwww","bsbbbbbbb","bbsssssss",
                            "bbs..s...","bs.ss....","bs.......","ss......."}},
        {0xff3b42,0xb60428,{"...wwb...","...wbs...","...wbs...","wwwwbbbbs","wbbbbbbbs",
                            "sssbbbsss","...bbs...","...bbs...","...sss..."}},
        {0x62fa61,0x169e55,{"wwbbb....","b...s....","b...s.b..","b...s.bb.","b..bbbbbb",
                            "b...s.bs.","b...s.s..","b...s....","sssss...."}},
        {0xffe32e,0xf18314,{"....w....","...wbb...","...bxb...","..wbxbs..","..bbxbs..",
                            ".wbbxbbs.",".bbbbbbs.","wbbbxbbbs","sssssssss"}},
        {0xff6236,0xd51d24,{"..wwbbb..",".wbbbbbs.","bxbbbbbxs","bbxbbbxbs","bbbxbxbbs",
                            "bbbbbbbbs","bbbxxxbbs",".bxbbbxs.","..sssss.."}}
    };
    auto &art=signs[id-1];
    for(int pass=0;pass<2;pass++)for(int row=0;row<9;row++){
        auto pixels=art.pixels[row];
        for(int col=0;col<9;){
            char c=pixels[col];
            if(c=='.'){col++;continue;}
            int left=col++;
            while(col<9&&pixels[col]==c)col++;
            unsigned color=c=='w'?menu::white:c=='s'?art.shade:c=='b'?art.body:menu::black;
            if(!pass)l.box(x-5+left,y-5+row,col-left+2,3,menu::black);
            else l.box(x-4+left,y-4+row,col-left,1,color);
        }
    }
}
static void draw_ring(){
    Layout l(wheel_scale);
    static const auto runs=make_ring();
    const unsigned accent=menu::player(local_slot());
    constexpr unsigned normal[]={0x060d18,0x67b2ad,0x347d82,0x152f40,0x255b78,0x215270,
                                 0x1c4865,0x193f59,0x173952,0x15334d,0x142e48};
    constexpr unsigned active[]={0,gold,0xe19a33,0x562f18,0xb66a24,0xab6022,0x9c551e,
                                 0x924a1b,0x894218,0x803c17,0x763715};
    for(auto b:runs){
        unsigned color=b.part&&b.part==highlighted?active[b.tone]:normal[b.tone];
        float x=std::round(l.w*.5f+b.x*l.u),y=std::round(l.h*.5f+b.y*l.u);
        float right=std::round(l.w*.5f+(b.x+b.width)*l.u),bottom=std::round(l.h*.5f+(b.y+1)*l.u);
        const float opacity=b.tone==0?.81f:b.tone>=4?.96f:1.f;
        rect(x,y,right-x,bottom-y,color,opacity);
    }
    for(int i=0;i<10;i++){
        float t=i*.62831853f;
        int x=int(std::round(153+67*std::sin(t))),y=int(std::round(89-67*std::cos(t)));
        if(i==0)y-=3;
        bool hi=highlighted==i+1;
        char digit[]={char('0'+(i+1)%10),0};
        icon(l,i+1,x-4,y-6);
        l.box(x+2,y-11,8,10,hi?gold:0x081b29,.93f);
        l.line(digit,x+6,y-6,.88f,hi?menu::black:0x94efdc);
        l.line(label(i+1),x,y+6,i==0?.72f:.78f,hi?paper:menu::white);
        if(hi){
            const int shift=int(GetTickCount64()/240%2);
            for(int dx:{-1,1})for(int dy:{-1,1})
                menu::cursor(l,x+dx*(13+shift),y-6+dy*7,-dx,-dy,accent);
        }
    }
    if(!menu::head(l,local_slot(),153,73,1.15f))icon(l,highlighted?highlighted:Greetings,153,74);
    l.line(highlighted?label(highlighted):"TEAM CALL",153,91,1.18f,gold);
    l.line("V  CLOSE",153,106,.81f,0x94efdc);
}
static bool input(uint32_t type,uint32_t scan,uint8_t *e){
    if(!book.epoch||opened||run_ending||vote_showing()||mission::panel::opened){
        wheel=map=false;return false;
    }
    bool key=type==0x300&&!e[13];
    if(key&&scan==16){map=!map;wheel=false;return true;}
    if(key&&scan==25){
        map=false;wheel=!wheel;highlighted=0;anchor=target(lobby_mouse_x,lobby_mouse_y);return true;
    }
    if(key&&scan==41&&(map||wheel)){map=wheel=false;return true;}
    if(wheel&&key&&scan>=30&&scan<=39){send_call(scan-29);return true;}
    if(type==0x401||type==0x400){
        int x,y;memcpy(&x,e+20,4);memcpy(&y,e+24,4);
        if(wheel){
            highlighted=sector(x,y);
            if(type==0x401){
                if(e[16]==1&&highlighted)send_call(highlighted);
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
        for(int j=0;j<5;j++)rect(px+(j-2.5f)*u,py-(5-std::abs(j-2))*u,u,(5-std::abs(j-2))*u,menu::player(i));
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
        rect(tx-half*u,ty-5*u,2*half*u,10*u,menu::black,.81f);
        text(tag,tx,ty,std::min(.75f,30.f/strlen(tag))*u,menu::player(i));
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
            l.box(2,24+12*row,112,11,menu::black,.82f);l.line(line,58,30+12*row,std::min(.81f,20.f/strlen(line)),menu::player(i));row++;
        }
        return false;
    }
    rect(0,0,l.w,l.h,0,.43f);
    if(wheel){
        draw_ring();
    }else{
        menu::panel(l,0,0,306,178);
        menu::button(l,2,2,170,20);menu::button(l,172,2,132,20);
        l.line("ROOM MAP",85,12,1.1f,menu::white);
        l.line("CREW",238,12,1.1f,menu::white);
        int ids[200],count=0;
        for(int i=1;i<=200;i++)if(a.seen(i))ids[count++]=i;
        // A schematic of the rooms actually explored. Never reveal unseen exits.
        const int local=local_slot();
        const bool nearby=count<=10&&local>=0&&local<4&&a.players[local].room;
        int per=count<=24?5:count<=70?9:15;
        float cell=std::min(27.f,std::min(158.f/per,(nearby?57.f:120.f)/std::max(1,(count+per-1)/per)));
        auto pos=[&](int id,bool y){
            int i=int(std::find(ids,ids+count,id)-ids);
            int rows=(count+per-1)/per;
            return y?(nearby?47.f:88.f)+cell*((i/per)-(rows-1)*.5f):
                     85.f+cell*((i%per)-(std::min(per,count)-1)*.5f);
        };
        for(auto e:a.links)if(e.from){
            float x=pos(e.from,false),y=pos(e.from,true),dx=pos(e.to,false)-x,dy=pos(e.to,true)-y;
            int steps=int(std::max(std::abs(dx),std::abs(dy))/2);
            for(int i=0;i<steps;i++)l.box(x+dx*i/steps,y+dy*i/steps,2,2,0x739399);
        }
        for(int i=0;i<count;i++){
            int id=ids[i];float x=pos(id,false),y=pos(id,true);
            unsigned color=0x09366e;
            for(int k=0;k<4;k++)if(a.players[k].room==id)color=0x095ba5;
            l.box(x-cell*.41f,y-cell*.35f,.82f*cell,.7f*cell,color);
            char n[5];snprintf(n,sizeof(n),"%d",id);
            l.line(n,x,y,std::min(.87f,cell/19.f),menu::white);
            for(int k=0;k<4;k++)if(a.players[k].room==id||a.pins[k].room==id)
                l.box(x+cell*(-.4f+k*.2f),y+cell*.31f,cell*.19f,2,menu::player(k));
        }
        if(nearby){
            // Relative positions in the local room. World coordinates never
            // come from guessed walls or unloaded rooms.
            auto center=a.players[local];float scale=.73f;
            for(auto p:a.players)if(p.room==center.room)
                scale=std::min(scale,std::min(64.f/(1+std::abs(p.x-center.x)),24.f/(1+std::abs(p.y-center.y))));
            l.box(10,84,151,64,menu::blue);
            for(int x=25;x<160;x+=15)l.box(x,85,.5f,62,0x23354b);
            for(int y=100;y<145;y+=16)l.box(11,y,149,.5f,0x23354b);
            menu::frame(l,9,83,153,66);
            l.line("YOUR ROOM",85,76,.82f,menu::cyan);
            // Pin positions stay exact. Pick a free side for each number
            // after computing all four dots, including a shared spawn point.
            struct Marker {float x,y;};
            Marker dots[4]{},tags[4]{};
            for(int i=0;i<4;i++)if(a.players[i].room==center.room){
                auto p=a.players[i];
                dots[i]={85+(p.x-center.x)*scale,116+(p.y-center.y)*scale};
                l.box(dots[i].x-3,dots[i].y-3,6,6,menu::black);
                l.box(dots[i].x-2,dots[i].y-2,4,4,menu::player(i));
            }
            for(int i=0;i<4;i++){
                if(dots[i].x){
                    auto dot=dots[i];
                    constexpr Marker offsets[]={{-7,-7},{7,-7},{-7,7},{7,7},{0,-11},{0,11},{-12,0},{12,0}};
                    float best=-1;
                    for(int k=0;k<8;k++){
                        auto dir=offsets[(k+i)%8];
                        float x=dot.x+dir.x,y=dot.y+dir.y;
                        if(x<15||x>155||y<90||y>142)continue;
                        float space=1.f;
                        auto check=[&](Marker other,float w,float h){
                            if(other.x)space=std::min(space,std::max(std::abs(x-other.x)/w,std::abs(y-other.y)/h));
                        };
                        for(auto d:dots)check(d,6,7);
                        for(auto t:tags)check(t,8,10);
                        if(space>best){tags[i]={x,y};best=space;}
                        if(best==1.f)break;
                    }
                    char tag[]={char('1'+i),0};
                    l.line(tag,tags[i].x,tags[i].y,.88f,menu::player(i));
                }
                auto p=a.pins[i];
                if(p.room==center.room){
                    float x=85+std::clamp((p.x-center.x)*scale,-70.f,70.f);
                    float y=116+std::clamp((p.y-center.y)*scale,-26.f,26.f);
                    l.line("!",x,y,1.1f,menu::player(i));
                }
            }
        }
        for(int i=0;i<4;i++)if(a.players[i].room||a.calls[i]){
            char b[48];auto p=a.players[i];
            menu::button(l,173,23+i*32,130,31,i);
            menu::head(l,i,188,38+i*32,.86f);
            snprintf(b,sizeof(b),"P%d %.12s   R%u",i+1,book.score[i].name,p.room);
            l.line(b,248,33+i*32,.88f,menu::white);
            if(a.calls[i])snprintf(b,sizeof(b),"%s   R%u",label(a.calls[i]),a.pins[i].room);
            else snprintf(b,sizeof(b),"x %d   y %d",p.x,p.y);
            l.line(b,248,44+i*32,std::min(.79f,18.f/strlen(b)),menu::white);
        }
        l.line("M  CLOSE     V  CALL     MIDDLE MOUSE  PING",153,165,.84f,menu::white);
    }
    return true;
}
}
static bool signal(int i,const drnet::Packet &p){
    return field_ui::accept(i,mission_value<drjournal::Signal>(p));
}
static void pins(int room,float x,float y,float u){field_ui::pins(room,x,y,u);}
