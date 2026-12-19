// Inside journal. Signals are short-lived presentation state. Only the host
// samples rooms. A client's request contains no seat, actor or action ID.
namespace field_ui {
using namespace drjournal;

static uint64_t expire[4],next,cooldown[4];
static void clear();

static bool wheel,map;
static int highlighted;
// Retain across missions and held-seat reconnects. Reset with the run.
static struct Speaker {uint64_t owner;RecentCalls recent;} speakers[4];
static void reset_calls(){for(auto &speaker:speakers)speaker={};}
static float ox,oy,unit;
static int room=-1;
static Spot anchor;
static uint64_t rendered;
// P95. The host derives the sender from the connection and checks the
// live actors again on commit. Opening the chooser reserves no gear.
static uint64_t action_at[4],receipt_until[4],give_until;
static int recipient=-1;
static uint32_t give_revision;
static void receive_times(const Snapshot &v){
    const auto now=GetTickCount64();
    if(v.epoch!=book.epoch)clear();
    for(int i=0;i<4;i++){
        auto end=now+v.remaining[i];
        if(v.epoch!=book.epoch||v.serial[i]!=book.serial[i]||!expire[i])expire[i]=end;
        else expire[i]=std::min<uint64_t>(expire[i],end);
    }
}
static void stamp(Snapshot &v,uint64_t now){
    for(int i=0;i<4;i++)v.remaining[i]=uint16_t(std::min<uint64_t>(
        duration(v.atlas.calls[i]),expire[i]>now?expire[i]-now:0));
}
static float alpha(int i){
    auto now=GetTickCount64();
    return opacity(book.atlas.calls[i],expire[i]>now?expire[i]-now:0);
}
// Freeze both identities and all three native slot records at the G press.
// AI companions can swap equipment or leave before the number key arrives.
struct Offer {
    int from,to;
    uint32_t owner,recipient;
    uint8_t gear[36];
    char name[16];
} offer;
static void local_offer(int j){
    offer={};
    if(j<=0||j>3)return;
    auto a=person(controlled(0)),b=person(controlled(j));
    if(!a||!b)return;
    offer.from=controlled(0);offer.to=controlled(j);
    offer.owner=identity(a);offer.recipient=identity(b);
    memcpy(offer.gear,a+0x2b0,sizeof(offer.gear));
    portable_text(offer.name,sizeof(offer.name),(char*)b+28);
}
static Receipt local_weapon(uint8_t *a,uint8_t *b,int src){
    if(src<0||src>=3||src>=FN(0x429b50,int,void*)(a)||memcmp(offer.gear,a+0x2b0,sizeof(offer.gear)))return Unavailable;
    int weapon=FN(0x429b80,int,void*,int)(a,src);
    if(weapon<=0||weapon>=weapon_limit||*(int*)(a+696+src*12)||FN(0x429c90,int,void*,int)(a,src))return Unavailable;
    int slots=std::clamp(FN(0x429b50,int,void*)(b),0,3);
    for(int dst=0;dst<slots;dst++){
        if(*(int*)(b+696+dst*12)||FN(0x429c90,int,void*,int)(b,dst)||FN(0x429b80,int,void*,int)(b,dst))continue;
        mission::panel::transfer_slot(a,b,src,dst);
        if(FN(0x429b80,int,void*,int)(b,dst)!=weapon||FN(0x429b80,int,void*,int)(a,src))return Unavailable;
        return Delivered;
    }
    return Full;
}
static Receipt give(int i,const TeamAction &q){
    const int j=q.target;
    if(i==j||j>=4||(!solo()&&!seats[j].id))return Unavailable;
    auto a=actor(i),b=actor(j);
    if(!a||!b||a==b||a[4]>=200||a[4]!=b[4])return TooFar;
    const float x=*(float*)(a+0x2c)-*(float*)(b+0x2c),y=*(float*)(a+0x30)-*(float*)(b+0x30);
    if(!(x*x+y*y<=mission::panel::TradeDistance*mission::panel::TradeDistance))return TooFar;
    for(int k:{i,j}){
        auto t=actor(k);
        if(t[2]!=1||t[0x64]||field(t,0x54)||field(t,0x25e)||field(t,0x200)||
           npcdlg::seat_viewing(k)||(!solo()&&k&&peers[k-1].session.phase!=drnet::Phase::Ready))return Unavailable;
    }
    if(!solo())mission::panel::sample();
    auto &v=mission::panel::view;
    if(!solo()&&(!(v.deployed&(1u<<i))||!(v.deployed&(1u<<j))||v.opened))return Unavailable;
    auto from=FN(0x45c500,uint8_t*,void*)(a),to=FN(0x45c500,uint8_t*,void*)(b);
    if(!from||!to||from==to)return Unavailable;
    if(solo()&&(state()!=0x4d1400||controlled(i)!=offer.from||controlled(j)!=offer.to||
       identity(from)!=offer.owner||identity(to)!=offer.recipient||!mission::alive_on_team(offer.from)||
       !mission::alive_on_team(offer.to)))return Unavailable;
    if(q.action<GiveFirst){
        int k=q.action==GiveFood?1:3;
        if(!hand_one(((int*)(from+0x288))[k],((int*)(to+0x288))[k]))return Unavailable;
        if(!solo())mission::panel::sample();
    }else if(solo()){
        auto status=local_weapon(from,to,q.action-GiveFirst);
        if(status!=Delivered)return status;
    }else{
        int src=q.action-GiveFirst;
        if(q.revision!=v.revision||src>=v.slots[i]||!v.weapons[i][src]||(v.bound[i]&(1<<src)))return Unavailable;
        int dst=free_slot(v.slots[j],v.weapons[j],v.bound[j]);
        if(dst<0)return Full;
        if(shared_drag::holds.busy(i*3+src)||shared_drag::holds.busy(j*3+dst)||
           FN(0x429c90,int,void*,int)(from,src)||FN(0x429c90,int,void*,int)(to,dst)||
           FN(0x429b80,int,void*,int)(to,dst)!=0)return Unavailable;
        int item=v.weapons[i][src];
        mission::panel::transfer_slot(from,to,src,dst);
        if(v.weapons[j][dst]!=item||v.weapons[i][src])return Unavailable;
    }
    if(book.score[i].gifts!=UINT32_MAX)++book.score[i].gifts;
    return Delivered;
}
static bool action(int i,const TeamAction &q){
    if(i<0||i>=4||!q.valid())return false;
    auto now=GetTickCount64();
    if(!hosting||!party_active||!mission::active||hold_since||run_ending||vote_showing()||
       q.epoch!=mission::epoch||!seats[i].id||now<action_at[i]||
       (i&&(!peers[i-1].has_view||peers[i-1].mission_epoch!=q.epoch)))return true;
    action_at[i]=now+(q.watching()?220:500);
    if(q.watching()){
        if(mission::survivor[i])return true;
        unsigned mask=0;
        for(int j=0;j<4;j++)if(mission::survivor[j])mask|=1u<<j;
        if(mask){
            int k=cycle(mission::watched_survivor(i),mask,q.action==WatchNext?1:-1);
            mission::watching[i]={q.epoch,seats[i].id,k};
        }
    }else{
        book.receipt[i]=give(i,q);receipt_until[i]=now+1700;sampled=0;
    }
    return true;
}
static void request(int i,int kind,int dest=0){
    TeamAction q{book.epoch,kind>=GiveFirst?give_revision:0u,uint8_t(kind),uint8_t(dest)};
    if(!q.valid())return;
    if(solo()){
        if(i||q.watching()||q.epoch!=field_epoch()||!in_field())return;
        book.receipt[0]=give(0,q);receipt_until[0]=GetTickCount64()+1700;sampled=0;
    }else if(hosting)action(i,q);
    else if(peers[0].session.phase==drnet::Phase::Ready)send_packet(peers[0],Type::TeamAction,&q,sizeof(q));
}
static int nearest(int i){
    int best=-1,dist=33*33;
    auto center=book.atlas.players[i];
    if(center.room)for(int j=0;j<4;j++){
        auto p=book.atlas.players[j];
        if(j==i||p.room!=center.room)continue;
        int x=p.x-center.x,y=p.y-center.y;
        if(std::abs(x)>32||std::abs(y)>32)continue;
        int d=x*x+y*y;if(d<dist){best=j;dist=d;}
    }
    return best;
}
static void share_hud(Layout &l){
    int i=local_slot();if(i<0||i>=4)return;
    auto now=GetTickCount64();
    if(now<give_until){
        char row[64];
        if(recipient<0)snprintf(row,sizeof(row),"MOVE CLOSER TO A TEAMMATE");
        else if(solo())snprintf(row,sizeof(row),"GIVE %.10s   1 FOOD   2 MEDS   3/4/5 WEAPON",offer.name);
        else snprintf(row,sizeof(row),"GIVE P%d    1 FOOD   2 MEDS   3/4/5 WEAPON SLOT 1/2/3",recipient+1);
        l.box(34,154,238,16,menu::black,.86f);
        l.line(row,153,162,.82f,recipient<0?gold:menu::player(recipient));
    }else if(book.receipt[i]){
        const char *feedback[]={"","HANDED OVER","OUT OF REACH","CAN'T GIVE THAT","THEIR PACK IS FULL"};
        if(book.receipt[i]!=Delivered)l.box(88,154,130,16,menu::black,.86f);
        l.line(feedback[book.receipt[i]],153,162,.92f,book.receipt[i]==Delivered?0x82f7ad:gold);
    }
}
static void clear(){
    give_until=0;recipient=-1;
    for(auto &v:cooldown)v=0;
    for(auto &v:action_at)v=0;
    for(auto &v:mission::watching)v={};
    for(auto &v:book.receipt)v=0;
    wheel=map=false;room=-1;rendered=next=0;
    for(auto &e:expire)e=0;
}
static void sample(){
    if(!authority())return;
    uint32_t epoch=in_field()?field_epoch():0;
    if(!epoch||epoch!=book.epoch){book.atlas={};clear();}
    book.epoch=epoch;
    if(!epoch)return;
    auto &a=book.atlas;
    for(int i=0;i<4;i++){
        auto t=actor(i);
        Spot p{};
        if(t&&(solo()||seats[i].id)&&t[2]==1&&t[4]<200&&!field(t,0x54)){
            float x=*(float*)(t+0x2c),y=*(float*)(t+0x30);
            if(x>=-8192&&x<=8192&&y>=-8192&&y<=8192)
                p={int16_t(std::round(x)),int16_t(std::round(y)),uint8_t(t[4]+1)};
        }
        a.move(i,p);
        if(GetTickCount64()>=receipt_until[i])book.receipt[i]=0;
        if(GetTickCount64()>=expire[i]){a.calls[i]=0;a.pins[i]={};}
    }
}
static uint8_t context(Spot p){
    const unsigned room=p.room-1;
    auto grid=mission::resident_grid(room);
    const auto *desc=grid.base?FN(0x4809e0,uint8_t*,int)(room):nullptr;
    bool exit=desc&&p.x>=0&&p.y>=0&&p.x<grid.w*16&&p.y<grid.h*16&&
        drlight::exit_direction(drlight::exit_edges(desc+0x44),true,p.x,p.y,grid.w,grid.h)>=0;
    PingTarget target(p,exit);
    for(int id=1;id<=drmission::Capacity;id++){
        auto t=mission::thing(id);
        if(field(t,0)!=id||t[2]!=3||t[4]!=room||(t[3]!=1&&t[3]!=2)||
           t[0xe0]||t[0x11]||field(t,0x25e)||drmission::hidden_prop(t[0x13],*(float*)(t+0xcc)))continue;
        unsigned item=t[3]==2?field(t,0xdc):t[0xe8];
        target.consider(t[4],*(float*)(t+0x2c),*(float*)(t+0x30),t[3],item,*(int*)(t+0xe4));
    }
    return target.kind;
}
static void place(int seat,const Signal &s,uint64_t now){
    if(!book.atlas.accepts(seat,s)||now<cooldown[seat])return;
    auto &speaker=speakers[seat];
    if(speaker.owner!=seats[seat].id)speaker={seats[seat].id,{}};
    uint32_t roll=0;
    // Keep presentation randomness independent of game events and dice.
    if(variants(s.kind)&&BCryptGenRandom(nullptr,(PUCHAR)&roll,sizeof(roll),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
        roll=uint32_t(now)*2654435761u;
    book.atlas.calls[seat]=s.kind==Here?context(s.point):speaker.recent.resolve(s.kind,roll);
    book.atlas.pins[seat]=on_player(s.kind)?book.atlas.players[seat]:s.point;
    expire[seat]=now+duration(s.kind);cooldown[seat]=now+1000;
    ++book.serial[seat];sampled=0;
}
static bool accept(int seat,const Signal &s){
    if(!s.valid()||seat<0||seat>=4)return false;
    if(hosting&&party_active&&mission::active&&!hold_since&&!run_ending&&
       s.epoch==mission::epoch&&s.epoch==book.epoch)place(seat,s,GetTickCount64());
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
    if(solo())place(0,s,now);
    else if(hosting)accept(i,s);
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
    constexpr unsigned normal[]={0,0x989898,0x656565,0x292929,0x0c4a88,0x0a407a,
                                0x09366e,0x082959,0x071f49,0x06183f,0x061536};
    const unsigned active[]={0,accent,accent,0x493a28,0x177ad9,0x106bc2,0x0e59ad,
                             0x0a478f,0x0c3675,0x082858,0x09224b};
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
        l.box(x+2,y-11,8,10,menu::blue,.93f);
        l.line(digit,x+6,y-6,.88f,menu::white);
        l.line(label(i+1),x,y+6,i==0?.72f:.78f,menu::white);
        if(hi){
            const int shift=int(GetTickCount64()/240%2);
            for(int dx:{-1,1})for(int dy:{-1,1})
                menu::cursor(l,x+dx*(13+shift),y-6+dy*7,-dx,-dy,accent);
        }
    }
    if(!menu::head(l,local_slot(),153,73,1.15f))icon(l,highlighted?highlighted:Greetings,153,74);
    l.line(highlighted?label(highlighted):"TEAM CALL",153,91,1.18f,menu::white);
    l.line("Q  CLOSE",153,106,.81f,accent);
}
static bool input(uint32_t type,uint32_t scan,uint8_t *e){
    if(!book.epoch||opened||run_ending||(solo()&&state()!=0x4d1400)||vote_showing()||mission::panel::opened){
        give_until=0;wheel=map=false;return false;
    }
    bool key=type==0x300&&!e[13];
    int me=local_slot();
    if(npcdlg::host_viewing()||npcdlg::guest_viewing()){give_until=0;return false;}
    const bool cycle_key=key&&(scan==47||scan==48);
    const bool cycle_click=type==0x401&&(e[16]==1||e[16]==3);
    if((cycle_key||cycle_click)&&lobby_id&&me>=0&&me<4&&!wheel&&!map&&!mission::panel::freeze()&&
       (hosting?mission::active&&!mission::survivor[0]:mission::replica.shown.header.spectator!=0)){
        request(me,(cycle_key?scan==48:e[16]==1)?WatchNext:WatchPrev);
        return true;
    }
    if(key&&me>=0&&me<4&&!wheel&&!map){
        if(scan==10){
            recipient=nearest(me);
            if(solo())local_offer(recipient);
            give_revision=solo()?field_epoch():mission::panel::view.revision;
            give_until=GetTickCount64()+(recipient<0?1500:4500);return true;
        }
        if(GetTickCount64()<give_until&&recipient>=0){
            if(scan>=30&&scan<=34){request(me,GiveFood+int(scan)-30,recipient);give_until=0;return true;}
            give_until=0;if(scan==41)return true;
        }
    }
    if(key&&scan==16){map=!map;wheel=false;return true;}
    if(key&&scan==20){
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
// Use the same small player-colored marker on the floor and the room map.
static void ping_icon(float x,float y,float u,int seat,float fade,int kind){
    // Player-colored pixel silhouettes, no label or backing panel.
    static constexpr uint8_t pixels[][7]={
        {1,3,6,76,56,24,36},        // blade
        {8,4,126,127,126,4,8},      // exit
        {34,119,119,119,119,0,119},// ammunition
        {4,8,54,127,127,62,20}      // apple
    };
    int icon=kind==Weapon?0:kind==Exit?1:kind==AmmoPin?2:kind==FoodPin?3:-1;
    if(icon>=0){
        for(int row=0;row<7;row++)for(int col=0;col<7;col++)
            if(pixels[icon][row]&(64>>col))rect(x+(col-3.5f)*u,y+(row-7)*u,u,u,menu::player(seat),fade);
        return;
    }
    for(int j=0;j<5;j++){
        float height=(5-std::abs(j-2))*u;
        rect(x+(j-2.5f)*u,y-height,u,height,menu::player(seat),fade);
    }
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
        float fade=alpha(i);if(!k||!fade||p.room!=current+1)continue;
        float px=x+p.x*u,py=y+p.y*u;
        if(px<0||py<0||px>=w||py>=h)continue;
        ping_icon(px,py,u,i,fade,k);
        if(!on_player(k))continue;
        char tag[64];snprintf(tag,sizeof(tag),"P%d %s",i+1,drjournal::label(k));
        float half=std::min(92.f,std::max(30.f,2.2f*strlen(tag)+4));
        float tx=std::clamp(px,half*u,std::max(half*u,w-half*u));
        float ty=std::max(6*u,py-31*u);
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
        rect(tx-half*u,ty-5*u,2*half*u,10*u,menu::black,.81f*fade);
        text(tag,tx,ty,std::min(.75f,30.f/strlen(tag))*u,menu::player(i),false,fade);
    }
    memcpy((void*)0x4d10c0,saved,96);
}
static bool draw(Layout &l){
    if(!book.epoch||opened||run_ending||(solo()&&state()!=0x4d1400)||vote_showing()||mission::panel::opened){wheel=map=false;return false;}
    auto &a=book.atlas;
    if(!wheel&&!map){
        share_hud(l);
        int row=0;
        for(int i=0;i<4;i++)if(a.calls[i]&&on_player(a.calls[i])&&alpha(i)>0){
            char line[40];snprintf(line,sizeof(line),"P%d  %s  R%u",i+1,label(a.calls[i]),a.pins[i].room);
            l.box(2,24+12*row,112,11,menu::black,.82f*alpha(i));l.line(line,58,30+12*row,std::min(.81f,20.f/strlen(line)),menu::player(i),alpha(i));row++;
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
                l.box(x+cell*(-.4f+k*.2f),y+cell*.31f,cell*.19f,2,menu::player(k),a.players[k].room==id?1.f:alpha(k));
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
                    if(on_player(a.calls[i]))l.line("!",x,y,1.1f,menu::player(i),alpha(i));
                    else ping_icon(l.x+x*l.u,l.y+(y+2.5f)*l.u,l.u,i,alpha(i),a.calls[i]);
                }
            }
        }
        for(int i=0;i<4;i++)if(a.players[i].room||a.calls[i]){
            char b[48];auto p=a.players[i];
            menu::button(l,173,23+i*32,130,31,i);
            menu::head(l,i,188,38+i*32,.86f);
            if(solo()&&i&&person(controlled(i))){
                char name[16];portable_text(name,sizeof(name),(char*)person(controlled(i))+28);
                snprintf(b,sizeof(b),"%.12s   R%u",name,p.room);
            }
            else snprintf(b,sizeof(b),"P%d %.12s   R%u",i+1,book.score[i].name,p.room);
            l.line(b,248,33+i*32,.88f,menu::white);
            const bool speaking=a.calls[i]&&on_player(a.calls[i])&&alpha(i)>0;
            if(speaking)snprintf(b,sizeof(b),"%s   R%u",label(a.calls[i]),a.pins[i].room);
            else snprintf(b,sizeof(b),"x %d   y %d",p.x,p.y);
            l.line(b,248,44+i*32,std::min(.79f,18.f/strlen(b)),menu::white,speaking?alpha(i):1.f);
        }
        l.line("M CLOSE   Q CALL   G GIVE   MIDDLE MOUSE PING",153,165,.84f,menu::white);
    }
    return true;
}
}
static bool signal(int i,const drnet::Packet &p){
    if(p.type==Type::TeamAction)return field_ui::action(i,mission_value<drjournal::TeamAction>(p));
    return field_ui::accept(i,mission_value<drjournal::Signal>(p));
}
static void pins(int room,float x,float y,float u){field_ui::pins(room,x,y,u);}
