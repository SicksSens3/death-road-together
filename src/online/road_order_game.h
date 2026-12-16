// Road cards use character IDs. Slots, owners and the leader are separate.
namespace road_order {
using namespace drorder;
static Snapshot view{},sent[4]{};
static drdrag::Holds locks;
static uint32_t scene,serial;
static uint64_t next_send,notice,updated;
static drdrag::Grip hand{};
static bool expanded,confirmed;
static uint64_t dropped;
static Team previous{};
// The vehicle feature replaces the two native portrait callbacks with
// its own. Identify visible team cards by tag, row and size on that layout.
static bool live_layout(){
    auto mode=host_road_state();
    return mode==RoadDriving||(mode==RoadPaused&&*(int*)0x86d9f4==0);
}
static bool road_card(uint8_t *b){
    if(!hosting||b[0xbd]||!live_layout())return false;
    auto fn=*(uintptr_t*)(b+0xe4);
    if(fn==0x4b1bb0||fn==0x4b1f20)return true;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    if(fn<0xab0000||*(float*)(b+20)<.8f*h||*(float*)(b+32)<.105f*w||
       *(float*)(b+32)>.22f*w||*(float*)(b+36)<.045f*h||*(float*)(b+36)>.19f*h)return false;
    int id=*(int*)(b+4);
    for(int k=0;k<8;k++)if(id&&view.team.id[k]==id)return true;
    return false;
}
static void on_drop(const Team &old,const Team &next){
    previous=old;dropped=GetTickCount64();
    if(!hosting)return;
    if(host_road_state()==RoadPaused){
        FN(0x478e70,void,void)();
        return;
    }
    // The active popup's native cards cache the ID in their tag. Only the
    // road and road-pause portrait handlers own these tags.
    for(int i=0;i<std::clamp(*(int*)0x6ca2e0,0,300);i++){
        auto b=btn(i);
        if(!road_card(b))continue;
        auto &id=*(int*)(b+4);if(!id)continue;
        for(int k=0;k<8;k++)if(old.id[k]==id&&next.id[k]){
            id=next.id[k];break;
        }
    }
}
static int me(){return hosting?0:local_slot();}
static bool live(){
    return lobby_id&&party_active&&!hold_since&&!run_ending&&!vote_showing()&&!mission::active&&
        (hosting?host_road_state()!=RoadUnavailable:
          guest_on_road&&road_state!=RoadUnavailable&&!mission::replica.shown.header.number);
}
static void refuse(){notice=GetTickCount64()+1250;shared_drag::reject();}
static void trace(){
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SHARED_DRAG")){
        auto &t=view.team;
        char line[176];snprintf(line,sizeof(line),"test: road order %u/%u %d:%d %d:%d %d:%d %d:%d held=%u/%u",
            unsigned(view.scene),unsigned(view.revision),t.id[0],t.owner[0],t.id[1],t.owner[1],
            t.id[2],t.owner[2],t.id[3],t.owner[3],unsigned(view.held[0].item),unsigned(view.held[1].item));
        log_line(line);
    }
#endif
}
static bool sample(Team &t){
    t={};
    for(int k=0;k<8;k++){
        int id=mission::road_team[k];if(!id)continue;
        if(!mission::alive_on_team(id))return false;
        auto e=mission::read_crew(k);
        if(e.id!=id)return false;
        t.id[k]=e.id;t.owner[k]=e.owner;
    }
    return valid(t)&&t.id[0];
}
static void cancel(){hand={};confirmed=false;}
static bool apply(const Action &a){
    if(!hosting||!live()||!valid(a)||!view.scene||a.scene!=view.scene||a.revision!=view.revision||
       !seats[a.seat].id||view.team.id[a.source.key]!=a.source.item)return false;
    Team current{};
    if(a.op==Drop)mission::read_team();
    if(!sample(current)||memcmp(&current,&view.team,sizeof(current)))return false;
    auto now=GetTickCount64();locks.expire(now,15);
    if(a.op!=Drop){
        bool ok=locks.apply(a.seat,drdrag::Op(a.op),a.source,drdrag::Roster,now);
        memcpy(view.held,locks.held,sizeof(view.held));
        if(a.op!=drdrag::Move)trace();
        return ok;
    }
    memcpy(view.held,locks.held,sizeof(view.held));Team next{};
    if(!proposed(view,a,next))return false;
    // Never evaluate peer text. Only the locally installed vehicle feature
    // knows how to change rider slots, the leader and the native save flag.
    if(!FN(0x4252c0,void*,void*,const char*)((void*)0xa3fb20,"dr-swap-road-seats"))return false;
    char command[56];snprintf(command,sizeof(command),"%d %d dr-swap-road-seats",int(a.source.key),int(a.to));
    eval_local(command);
    mission::read_team();
    if(!sample(current)||memcmp(&current,&next,sizeof(next)))return false;
    on_drop(view.team,next);
    locks={};memset(view.held,0,sizeof(view.held));view.team=next;
    if(!++view.revision)++view.revision;
    mission::next_crew=0;mission::publish_crew();next_send=0;trace();
    return true;
}
static bool receive(Peer &peer,const drnet::Packet &p){
    if(p.type==Type::RosterInput){
        Action a{};memcpy(&a,p.body,sizeof(a));
        if(!hosting||!valid(a)||a.seat!=1+int(&peer-peers))return false;
        bool ok=apply(a);
        if(!ok&&a.op==Drop)locks.apply(a.seat,drdrag::Release,a.source,drdrag::Roster,GetTickCount64());
        if((a.op==drdrag::Take||a.op==Drop)&&view.scene&&live()){
            auto answer=view;memcpy(answer.held,locks.held,sizeof(answer.held));
            answer.ack=a.source.token;answer.reply=ok?drdrag::Granted:drdrag::Refused;
            send_packet(peer,Type::RosterView,&answer,sizeof(answer));
        }
        return true;
    }
    Snapshot s{};memcpy(&s,p.body,sizeof(s));
    if(hosting||!valid(s))return false;
    if(!party_active||hold_since||s.scene<view.scene||(s.scene==view.scene&&s.revision<view.revision))return true;
    if(s.reply==drdrag::Closed){view={};cancel();expanded=false;return true;}
    int i=me();if(i<1||i>3)return false;
    if(hand.token&&(s.scene!=view.scene||s.revision!=view.revision))cancel();
    if(s.ack==serial&&s.reply==drdrag::Refused){cancel();refuse();}
    if(hand.token&&s.held[i].token==hand.token)confirmed=true;
    if(hand.token&&confirmed&&!s.held[i].token)cancel();
    bool changed=memcmp(&view.team,&s.team,sizeof(s.team))||view.scene!=s.scene;
    if(changed&&view.scene==s.scene&&permutation(view.team,s.team))on_drop(view.team,s.team);
    view=s;view.ack=0;view.reply=0;if(changed)trace();
    return true;
}
static bool send(uint8_t op,int to=-1){
    int i=me();if(unsigned(i)>=4||!hand.token)return false;
    Action a{view.scene,view.revision,hand,uint8_t(i),op};
    if(unsigned(to)<8){a.to=uint8_t(to);a.target=view.team.id[to];}
    if(!valid(a))return false;
    if(hosting)return apply(a);
    return peers[0].connection&&send_packet(peers[0],Type::RosterInput,&a,sizeof(a));
}
static void end(int target=-1){
    if(!hand.token)return;
    if(target<0||target==hand.key)send(drdrag::Release);
    else if(!send(Drop,target)){send(drdrag::Release);refuse();}
    cancel();
}
static void begin(int k,uint16_t x,uint16_t y){
    if(!live()||hand.token||unsigned(k)>=8||!view.team.id[k])return;
    if(!++serial)++serial;
    hand={serial,view.team.id[k],x,y,uint8_t(k)};
    if(!send(drdrag::Take)){cancel();refuse();}
    updated=GetTickCount64();
}
static void tick(){
    auto now=GetTickCount64();
    if(!live()){
        if(hosting&&view.scene){
            auto close=view;close.reply=drdrag::Closed;memset(close.held,0,sizeof(close.held));
            for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)
                send_packet(p,Type::RosterView,&close,sizeof(close));
        }
        if(hosting||!party_active||hold_since||run_ending)view={};
        locks={};cancel();expanded=false;return;
    }
    if(hosting){
        Team team{};
        if(!sample(team)){
            locks={};cancel();view={};return;
        }
        if(!view.scene||memcmp(&view.team,&team,sizeof(team))){
            if(!++scene)++scene;
            view={scene,1,0,team};locks={};cancel();next_send=0;trace();
        }
        unsigned members=1;
        for(int i=1;i<4;i++)if(seats[i].id&&peers[i-1].session.phase==drnet::Phase::Ready&&!peers[i-1].input_barrier)
            members|=1u<<i;
        locks.expire(now,members);memcpy(view.held,locks.held,sizeof(view.held));
        if(now>=next_send){
            next_send=now+50;
            for(int i=1;i<4;i++){
                if(!(members&(1u<<i))){sent[i]={};continue;}
                if(memcmp(&sent[i],&view,sizeof(view))&&send_packet(peers[i-1],Type::RosterView,&view,sizeof(view)))sent[i]=view;
            }
        }
    }
    if(hand.token&&now-updated>=50){send(drdrag::Move);updated=now;}
}
static bool full(){
    return expanded||(!hosting&&!strcmp(eventvote::settings_page(),"ROAD ROSTER"));
}
static int count(){
    int n=0;for(int i=0;i<(full()?8:4);i++)if(view.team.id[i])++n;return n;
}
static bool card(int k,float &x,float &y,float w,float h){
    if(!view.team.id[k])return false;
    if(full()){
        int first=(k/4)*4,n=0,rank=0;
        for(int j=first;j<first+4;j++)if(view.team.id[j]){++n;rank+=j<k;}
        x=w*(.5f+.169f*(rank-.5f*(n-1)));
        y=h*(.435f+.171f*(k/4));return true;
    }
    if(k>=4)return false;
    if(hosting){
        for(int j=0;j<std::clamp(*(int*)0x6ca2e0,0,300);j++){
            auto b=btn(j);
            if(road_card(b)&&*(int*)(b+4)==view.team.id[k]){
                x=*(float*)(b+16)+*(float*)(b+24);y=*(float*)(b+20)+*(float*)(b+28);return true;
            }
        }
        return false;
    }
    int rank=0;for(int i=0;i<k;i++)rank+=!!view.team.id[i];
    x=w*(.5f+.1625f*(rank-.5f*(count()-1)));y=h*.929f;return true;
}
static int hit(float x,float y,float w,float h){
    for(int k=0;k<8;k++){float cx,cy;
        if(card(k,cx,cy,w,h)&&std::abs(x-cx)<.078f*w&&std::abs(y-cy)<.041f*h)return k;
    }
    return -1;
}
static bool input(uint32_t type,uint32_t scan,uint8_t *event){
    if(type==0x200&&(event[12]==13||event[12]==7)){end();return false;}
    if(!live()||!view.scene)return false;
    if(type==0x300&&!event[13]&&scan==43){end();expanded=!expanded;return true;}
    if((type==0x300&&scan==41)||(type==0x401&&event[16]==3)||(type==0x651&&event[12]==6)){
        if(!hand.token&&!expanded)return false;
        end();expanded=false;return true;
    }
    if(type!=0x400&&type!=0x401&&type!=0x402)return false;
    if(type!=0x400&&event[16]!=1)return false;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    auto x=shared_drag::units(float(lobby_mouse_x),w),y=shared_drag::units(float(lobby_mouse_y),h);
    int k=hit(float(lobby_mouse_x),float(lobby_mouse_y),w,h);
    if(type==0x401&&k>=0){begin(k,x,y);return true;}
    if(!hand.token)return expanded&&type!=0x400;
    hand.x=x;hand.y=y;
    if(type==0x402)end(k);
    return true;
}
static void draw(){
    if(!live()||!view.scene)return;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),s=std::max(1.f,*(float*)0x4d14ac);
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    using title_run::rectangle;
    if(full()){
        rectangle(.139f*w-s,.23f*h-s,.722f*w+2*s,.486f*h+2*s,.34f,.34f,.39f,1);
        rectangle(.139f*w,.23f*h,.722f*w,.486f*h,.025f,.03f,.05f,1);
        title_run::header_gradient(.14f*w,.232f*h,.72f*w,.092f*h);
        eventvote::settle_text("ROAD ROSTER",.5f*w,.279f*h,s,1,1,1);
        eventvote::settle_text("DRAG TO SWAP",.5f*w,.677f*h,s,.83f,.86f,1);
    }
    auto paint=[&](int k,float x,float y){
        auto &e=mission::crew[k];if(!e.id||e.id!=view.team.id[k])return;
        auto look=mission::crew_look(e);
        rectangle(x-.077f*w-s,y-.045f*h-s,.154f*w+2*s,.09f*h+2*s,.42f,.42f,.45f,1);
        title_run::header_gradient(x-.077f*w,y-.045f*h,.154f*w,.09f*h);
        if(e.owner)shared_drag::pip(e.owner-1,x-.077f*w+2*s,y+.045f*h-6*s,s);
        if(!e.pet&&engine_valid(look))draw_head(look,0,x,y-4*s,s*.72f);
        char name[16];portable_text(name,sizeof(name),look.name);
        eventvote::settle_text(name,x,y+6*s,s*.82f,1,1,1);
    };
    for(int k=0;k<8;k++){
        float x,y;if(!card(k,x,y,w,h))continue;
        if(full()){
            auto age=GetTickCount64()-dropped;
            if(age<235&&previous.id[k]!=view.team.id[k])for(int j=0;j<8;j++)if(previous.id[j]==view.team.id[k]){
                float from_x,from_y;
                if(card(j,from_x,from_y,w,h)){
                    float t=float(age)/235.f,u=t*t*(3-2*t);
                    x=from_x+(x-from_x)*u;y=from_y+(y-from_y)*u+(j>k?-1:1)*h*.14f*t*(1-t);
                }
            }
            paint(k,x,y);
        }
        if(hand.token&&hit(hand.x*w/drdrag::Extent,hand.y*h/drdrag::Extent,w,h)==k)
            rectangle(x-.077f*w,y+.045f*h,.154f*w,2*s,1,.8f,.3f,1);
        for(int i=0;i<4;i++){
            auto &g=i==me()?hand:view.held[i];
            if(g.token&&g.key==k)rectangle(x-.077f*w,y-.041f*h,.154f*w,.082f*h,0,0,0,.5f);
        }
    }
    static struct {uint32_t token;float x,y;} motion[4];
    for(int i=0;i<4;i++){
        auto &g=i==me()?hand:view.held[i];if(!g.token){motion[i]={};continue;}
        float x=g.x*w/drdrag::Extent,y=g.y*h/drdrag::Extent;auto &m=motion[i];
        if(i==me()||m.token!=g.token)m={g.token,x,y};
        else{m.x+=(x-m.x)*.4f;m.y+=(y-m.y)*.4f;}
        paint(g.key,m.x,m.y);shared_drag::pip(i,m.x+.06f*w,m.y-.034f*h,s);
    }
    if(GetTickCount64()<notice)eventvote::settle_text("CAN'T",w*.5f,h*.5f,s,1,.48f,.32f);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));FN(0x47c7d0,void,void)();
}
#ifdef DRTC_ROAD_BENCH
static bool bench(){
    auto mode=getenv("DRTC_TEST_SHARED_DRAG");
    if(!mode||strncmp(mode,"roster",6)||!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_CLIPBOARD_FILE"))return false;
    static int step;static uint64_t start;
    if(step>=5||!live()||!view.scene||!view.team.id[1])return false;
    if(!start){
        start=GetTickCount64();
        if(hosting)set_road_pause(RoadPaused);
        log_line("test: order paused");trace();
    }
    auto ms=GetTickCount64()-start;
    expanded=true;
    bool race=!strcmp(mode,"roster-race");
    if(step==0&&ms>=1100){
        if((!hosting&&me()==1)||race)begin(race?0:1,2394,1781);
        trace();step++;
    }
    if(step==1&&hand.token){
        hand.x=uint16_t(2394-std::min<uint64_t>(692,(ms-1100)/3));
        hand.y=1990;
    }
    if(step==1&&ms>=3200){trace();step++;}
    if(step==2&&ms>=4000){end(race?1:0);trace();step++;}
    if(step==3&&ms>=5400){
        trace();
        if(hosting)for(int i=0;i<std::clamp(*(int*)0x6ca2e0,0,300);i++){
            auto b=btn(i);if(!road_card(b))continue;
            char line[96];snprintf(line,sizeof(line),"test: portrait x=%d id=%d",int(*(float*)(b+16)),*(int*)(b+4));log_line(line);
        }
        step++;
    }
    if(step==4&&ms>=7000){
        expanded=false;step++;if(hosting)set_road_pause(RoadDriving);
    }
    return true;
}
#endif
}
