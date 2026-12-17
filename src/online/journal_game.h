// Main-thread journal. Never execute history strings or use them for gameplay.
namespace journal {
using drjournal::Mark;
struct Page {
    uint32_t id;
    char title[40],text[5000];
    drjournal::Result result;
};
static Page pages[32];
static int count,index,tab,scroll,member_index;
static bool opened,ended,playing;
static std::vector<Mark> searched;
static uint32_t area;
static int before_gas,hp[8],ids[8];
static uint32_t pending;
static uint64_t sampled;
static void reset(){
    book={};count=index=scroll=tab=member_index=0;area=pending=0;
    searched.clear();opened=ended=playing=false;sampled=0;
    memset(handed,0,sizeof(handed));road_pauser=0;
}
static void page(uint32_t id,const char *title,const char *text){
    if(!party_active||!id||!text[0]||(count&&pages[0].id==id))return;
    if(opened&&tab==0&&count)index=std::min(index+1,31);
    if(count<32)++count;
    memmove(pages+1,pages,sizeof(Page)*(count-1));
    auto &p=pages[0];p={};p.id=id;
    portable_text(p.title,sizeof(p.title),title[0]?title:"Road event");
    for(int i=0;i<4999&&text[i];i++)p.text[i]=text[i]=='\n'?'\n':
        (text[i]>=32&&text[i]<=126&&text[i]!='$'?text[i]:' ');
    if(!hosting)return;
    pending=p.result.id=id;before_gas=*(int*)0x9e2268;
    for(int i=0;i<8;i++){ids[i]=mission::crew[i].id;hp[i]=mission::crew[i].health;}
}
static void pick(int i){
    if(!pending||i<0||i>=eventvote::host_prompt.count)return;
    portable_text(pages[0].result.choice,80,eventvote::host_parts[eventvote::host_prompt.lines+i].text);
}
static void result(){
    if(!pending||!hosting||!count||pages[0].id!=pending)return;
    pending=0;
    auto &r=pages[0].result;
    auto add=[&](const char *s){
        size_t n=strlen(r.changes);
        snprintf(r.changes+n,sizeof(r.changes)-n,"%s%s",n?"  /  ":"",s);
    };
    char part[48];
    auto delta=int64_t(*(int*)0x9e2268)-before_gas;
    if(delta&&delta>=-99999&&delta<=99999){
        snprintf(part,sizeof(part),"%+d fuel",int(delta));add(part);
    }
    for(int i=0;i<8;i++)if(ids[i]){
        auto c=FN(0x428ae0,uint8_t*,int)(ids[i]);
        int health=std::clamp(*(int*)(c+320),0,255);
        if(hp[i]==health)continue;
        char name[16];portable_text(name,sizeof(name),(char*)c+28);
        snprintf(part,sizeof(part),"%s %+d HP",name,health-hp[i]);add(part);
    }
    broadcast(Type::Result,(uint8_t*)&r,sizeof(r));
}
static void scene(uint32_t epoch){
    if(area==epoch)return;
    area=epoch;searched.clear();
    if(hosting)for(auto &p:peers)p.last_mark=0;
}
static void mark(Mark m){
    if(searched.size()>=512)return;
    for(auto a:searched)if(m.room==a.room&&a.x==m.x&&a.y==m.y)return;
    searched.push_back(m);
}
static bool receive(const drnet::Packet &p){
    if(p.type==Type::Journal){
        auto v=mission_value<drjournal::Snapshot>(p);if(!v.valid())return false;
        book=v;scene(v.epoch);return true;
    }
    if(p.type==Type::Searched){
        auto v=mission_value<Mark>(p);if(!v.valid())return false;
        if(v.epoch==area)mark(v);return true;
    }
    auto r=mission_value<drjournal::Result>(p);if(!r.valid())return false;
    for(int i=0;i<count;i++)if(pages[i].id==r.id){pages[i].result=r;break;}
    return true;
}
// Only an unopened -> opened transition of the same prop near a survivor.
// Never infer a search from a button press alone or from an empty room.
static void observe(uint8_t *t,unsigned id,unsigned gen){
    if(t[3]>=2||!t[0xde]||!mission::epoch||!hosting||!party_active)return;
    struct Last {unsigned epoch,gen;uint8_t phase;};
    static Last last[drmission::Capacity+1];
    auto old=last[id];last[id]={mission::epoch,gen,t[0xdf]};
    if(old.epoch!=mission::epoch||old.gen!=gen||old.phase||t[0xdf]!=1)return;
    float x=*(float*)(t+0x2c),y=*(float*)(t+0x30);
    if(!(x>=0&&x<8192&&y>=0&&y<8192))return;
    for(auto u:mission::survivor)if(u&&u[4]==t[4]&&
        std::hypot(*(float*)(u+0x2c)-x,*(float*)(u+0x30)-y)<=36.f){
        scene(mission::epoch);
        mark({area,uint16_t(x/16),uint16_t(y/16),t[4]});break;
    }
}
struct Track {
    int id,health;
    uint16_t gear[3],bags[8];
    unsigned epoch;
    double trip;
};
static Track tracks[4];
static drroad::Motion last_motion;
// Preserve death context before assign_living can move the seat to a recruit.
// A missing source stays unspecified. Never award a kill by proximity.
static void on_death(){
    if(!hosting||!playing||!mission::active)return;
    for(int i=0;i<4;i++){
        auto &prev=tracks[i];
        if(!prev.health||prev.epoch!=mission::epoch||prev.id<1||prev.id>255)continue;
        auto c=FN(0x428ae0,uint8_t*,int)(prev.id);
        if(*(int*)(c+320)>0)continue;
        auto t=mission::survivor[i];
        auto &s=book.score[i];s.outcome=1;prev.health=0;
        if(!t||t[2]!=1||*(int*)(t+0x148)!=prev.id)continue;
        if(*(int*)(t+0x68)>0)s.outcome=3;
        else if(auto id=field(t,0x56);id&&id<=drmission::Capacity){
            auto hit=mission::thing(id);
            if(field(hit,0)==id&&hit[2]==2&&hit[4]==t[4])s.outcome=4;
        }
    }
}
static void score(){
    float distance=0;
    if(road_motion_sent.generation&&last_motion.generation==road_motion_sent.generation&&host_road_state()==RoadDriving){
        distance=std::abs(road_motion_sent.trip-last_motion.trip);
        if(!(distance<2048.f))distance=0;
    }
    last_motion=road_motion_sent;
    for(int i=0;i<4;i++){
        if(!seats[i].id)continue;
        auto &s=book.score[i];auto &prev=tracks[i];
        if(!s.name[0])portable_text(s.name,sizeof(s.name),persona(seats[i].id));
        if(prev.id>0&&prev.id<256&&prev.health>0){
            auto c=FN(0x428ae0,uint8_t*,int)(prev.id);
            if(*(int*)(c+320)<=0){
                s.outcome=mission::active?1:2;prev.health=0;
            }
        }
        for(auto &v:mission::crew)if(v.id&&v.owner==i+1){
            bool same=prev.id==v.id;
            auto c=FN(0x428ae0,uint8_t*,int)(v.id);
            if(*(int*)(c+320)<=0)continue;
            if(same&&prev.health==0&&s.outcome&&v.health){++s.revives;s.outcome=0;}
            prev.trip+=distance;s.travel=uint32_t(prev.trip);
            if(same&&mission::active&&prev.epoch==mission::epoch){
                for(auto w:v.weapons)if(w&&std::find(prev.gear,prev.gear+3,w)==prev.gear+3)++s.items;
                for(int k=1;k<8;k++)if(v.carried[k]>prev.bags[k]+handed[i][k])++s.items;
            }
            memset(handed[i],0,sizeof(handed[i]));
            prev.id=v.id;prev.health=v.health;prev.epoch=mission::active?mission::epoch:0;
            memcpy(prev.gear,v.weapons,sizeof(prev.gear));memcpy(prev.bags,v.carried,sizeof(prev.bags));break;
        }
    }
}
static void tick(){
    if(!lobby_id)return;
    if(playing&&!party_active)reset();
    if(party_active&&!playing){
        playing=true;last_motion=road_motion_sent;
        for(auto &t:tracks)t={};
        if(hosting)for(auto &s:book.score)s={};
    }
    if(run_ending&&!ended&&party_active){ended=opened=true;tab=2;}
#ifdef DRTC_ROAD_BENCH
    if(playing&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAIR_NOTEBOOK")){
        static uint64_t since;
        if(!since)since=GetTickCount64();
        auto elapsed=GetTickCount64()-since;
        if(elapsed>1200){opened=true;tab=elapsed<6500?1:elapsed<11500?2:0;}
    }
#endif
    if(!hosting)return;
    auto now=GetTickCount64();if(now<sampled&&!hold_since)return;sampled=now+120;
    book.checked=1;book.waiting=uint8_t(waiting_seats);
    book.dry=book.loading=book.menus=0;
    memset(book.trading,0,sizeof(book.trading));
    book.epoch=mission::active?mission::epoch:0;scene(book.epoch);
    for(int i=1;i<4;i++)if(peers[i-1].session.phase==drnet::Phase::Ready){
        book.checked|=1<<i;
        if(mission::active&&!peers[i-1].has_view)book.loading|=1<<i;
    }
    if(playing&&!hold_since){
        if(mission::active){
            if(mission::panel::freeze())book.menus=mission::panel::view.opened;
            for(int i=0;i<4;i++){
                if(mission::dry_gun(mission::survivor[i]))book.dry|=1<<i;
                unsigned k=npcdlg::table.seat_slot[i];
                if(k<drnpc::MaxSessions&&npcdlg::table.slots[k].active){
                    auto title=npcdlg::host_slots[k].open.title;
                    portable_text(book.trading[i],32,title[0]?title:"Trader");
                }
            }
        }else if(host_road_state()==RoadPaused)book.menus=1<<road_pauser;
        else road_pauser=0;
        for(int i=0;i<8;i++){
            auto &s=book.sheet[i];s={};s.id=mission::crew[i].id;if(!s.id)continue;
            auto c=(int8_t*)FN(0x428ae0,uint8_t*,int)(s.id);
            for(int k=0;k<13;k++)s.stats[k]=int8_t(std::clamp(int(c[457+k])+c[470+k]+c[483+k],-64,99));
        }
        on_death();score();
    }
    for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready){
        if(memcmp(&p.last_book,&book,sizeof(book))){
            if(!send_packet(p,Type::Journal,&book,sizeof(book)))continue;
            p.last_book=book;
        }
        for(int n=0;n<4&&p.last_mark<searched.size();n++){
            if(!send_packet(p,Type::Searched,&searched[p.last_mark],sizeof(Mark)))break;
            ++p.last_mark;
        }
    }
}

static constexpr unsigned navy=0x202637,paper=0xffedbe,ink=0x382b2b,red=0xa03b32,teal=0x216560,gold=0xffc554;
static void rect(float x,float y,float w,float h,unsigned color,float alpha=1.f){
    const int base=*(int*)0x86c88c;
    if(base<=0||base+63>=mission::sprites())return;
    FN(0x409c60,void,double)(0);
    eventvote::dice::solid=base+63;
    eventvote::dice::rect(x,y,w,h,((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f,alpha);
}
static void text(const char *s,float x,float y,float scale,unsigned color,bool shadow=false){
    float rgb[]={((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f};
    start_countdown::text_at(s,x,y,scale/card_text_factor(),rgb,shadow?scale*.7f:0.f);
}
static void badge(float x,float y,float u,bool ok){
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    u=std::max(u,1.f);
    rect(x-6*u,y-6*u,13*u,13*u,navy);
    for(int i=0;i<8;i++){
        if(ok)rect(x+(i-4)*u,y+(i<3?i:6-i)*u,2*u,2*u,0x82f7ad);
        else for(int j:{i,7-i})rect(x+(i-4)*u,y+(j-4)*u,2*u,2*u,0xff7560);
    }
    memcpy((void*)0x4d10c0,saved,96);
}
static void head(int seat,float x,float y,float u){
    if(seat<0||seat>3||!party_active||!book.epoch)return;
    auto time=GetTickCount64();
    if(book.trading[seat][0]){
        y=std::max(y,61*u);
        x=std::clamp(x,60*u,std::max(60*u,FN(0x404e00,float,void)()-60*u));
        const char *dots=&"..."[2-(time/340)%3];
        text(dots,x,y-41*u,u*1.25f,0xffffff,true);
        char who[28];snprintf(who,sizeof(who),"P%d %.19s",seat+1,book.trading[seat]);
        text(who,x,y-49*u,u*.74f,gold,true);
    }else if((book.dry&(1<<seat))&&int(seat)!=local_slot())
        text("OUT OF AMMO",x,std::max(y-34*u,12*u),u*.83f,time/380%2?0xffea38:0xffb921,true);
}
static void marks(int room,float x,float y,float u){
    for(auto &m:searched)if(m.room==room){
        float px=x+(m.x*16+8)*u,py=y+(m.y*16-5)*u;
        if(px>=0&&py>=0&&px<FN(0x404e00,float,void)()&&py<FN(0x404e20,float,void)())
            badge(px,py,u*.62f,true);
    }
}
static void waiting(char *out,size_t cap,unsigned mask){
    snprintf(out,cap,"Waiting for ");
    for(int i=0;i<4;i++)if(mask&(1u<<i)){
        char name[14];portable_text(name,sizeof(name),persona(seats[i].id));
        size_t n=strlen(out);
        if(n<cap)snprintf(out+n,cap-n,"%s%s",n>12?", ":"",name);
    }
    if(strlen(out)==12)snprintf(out,cap,"Waiting for the party");
}
static void banner(float w,float u){
    using namespace eventvote;
    unsigned mask=room_loading?1:book.loading|book.menus;
    if(vote_showing()&&!dice::roll.id){
        auto &o=hosting?host_prompt:prompt;
        mask=o.mode==drvote::Host?1:o.members;
        if(o.mode==drvote::Timed&&eventvote::marks.id==o.id){
            mask=eventvote::marks.voters;
            for(int i=0;i<4;i++)if(eventvote::marks.picks[i]>=0)mask&=~(1<<i);
        }
    }
    if(!mask||hold_since||run_ending)return;
    char line[96];waiting(line,sizeof(line),mask);
    float scale=std::min(.78f,155.f/(6.f*strlen(line)));
    float half=std::min(81.f,4.f+strlen(line)*scale*3.f);
    rect(w*.42f-half*u,0,2*half*u,9*u,navy,.95f);
    text(line,w*.42f,4.5f*u,u*scale,gold);
}
struct Layout {
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    float u=std::min(w/330.f,h/205.f),x=(w-306*u)*.5f,y=(h-178*u)*.5f;
    void box(float a,float b,float c,float d,unsigned color){rect(x+a*u,y+b*u,c*u,d*u,color);}
    void line(const char *s,float a,float b,float size=1.f,unsigned color=ink){
        text(s,x+a*u,y+b*u,size*u,color);
    }
};
static int max_scroll;
static void page_move(int dir){
    if(tab==0&&count){index=std::clamp(index+dir,0,count-1);scroll=0;}
    if(tab==1)for(int k=0;k<8;k++){
        member_index=(member_index+dir+8)%8;
        if(mission::crew[member_index].id)break;
    }
}
static void turn(int dir){
    if(tab||!max_scroll||(dir>0&&scroll==max_scroll)||(dir<0&&!scroll))page_move(dir);
    else scroll=std::clamp(scroll+dir*3,0,max_scroll);
}
static bool input(uint32_t type,uint32_t scan,uint8_t *e){
    if(!party_active||!lobby_id||hold_since)return false;
    bool click=type==0x401&&e[16]==1;
    if(click){
        Layout l;int x,y;memcpy(&x,e+20,4);memcpy(&y,e+24,4);
        if(x>=l.w-37*l.u&&y<=23*l.u){opened=!opened;return true;}
        if(opened){
            float a=(x-l.x)/l.u,b=(y-l.y)/l.u;
            if(a<0||a>306||b<0||b>178)opened=false;
            else if(b<25){if(a>284)opened=false;else tab=std::clamp(int((a-8)/92),0,2);}
            else if(b>150)page_move(a<153?-1:1);
            return true;
        }
    }
    if(type==0x300&&!e[13]&&scan==13){opened=!opened;return true;}
    if(!opened)return false;
    if(type==0x403){int wheel;memcpy(&wheel,e+20,4);if(wheel)turn(wheel<0?1:-1);return true;}
    if(type==0x300){
        if(scan==41)opened=false;
        else if(scan==43&&!e[13])tab=(tab+1)%3;
        else if(scan>=30&&scan<=32)tab=scan-30;
        else if(scan==79||scan==80)page_move(scan==79?1:-1);
        else if(scan==75||scan==78||scan==81||scan==82)turn(scan==81||scan==78?1:-1);
        return true;
    }
    return type==0x401;
}
static void events(Layout &l){
    if(!count){l.line("No road events yet",159,86,1.1f);return;}
    auto &p=pages[index];
    l.line(p.title,159,40,1.f,red);
    std::vector<std::string> lines;
    auto wrap=[&](const char *s){
        while(*s){
            int n=0,space=0;
            while(s[n]&&s[n]!='\n'&&n<46){if(s[n]==' ')space=n;++n;}
            if(n==46&&s[n]&&s[n]!='\n'&&space)n=space;
            lines.emplace_back(s,size_t(n));s+=n;
            if(*s=='\n')++s;else while(*s==' ')++s;
        }
    };
    wrap(p.text);
    int end=int(lines.size());wrap(p.result.choice);wrap(p.result.changes);
    max_scroll=std::max(0,int(lines.size())-8);
    scroll=std::min(scroll,max_scroll);
    for(int k=0;k<8&&k+scroll<int(lines.size());k++)
        l.line(lines[k+scroll].c_str(),159,57+12*k,.91f,k+scroll<end?ink:teal);
    if(max_scroll){l.box(296,52,2,92,0xd4be8a);l.box(295,52+scroll*77.f/max_scroll,4,15,red);}
    char pos[80];snprintf(pos,sizeof(pos),"<  NEWER       %02d / %02d       OLDER  >",index+1,count);
    l.line(pos,159,164,.83f,paper);
}
static void crew(Layout &l){
    if(!mission::crew[member_index].id)page_move(1);
    auto &v=mission::crew[member_index];
    if(!v.id){l.line("Waiting for the roster",159,86);return;}
    auto who=mission::crew_look(v);
    char line[112];snprintf(line,sizeof(line),"%.24s    /    HP %u",who.name,v.health);
    l.line(line,159,39,1.1f,red);
    snprintf(line,sizeof(line),"%.21s   /   %.21s",who.perk[0]?who.perk:"No perk",who.trait[0]?who.trait:"No trait");
    l.line(line,159,53,.85f,teal);
    auto &s=book.sheet[member_index];
    const char *labels[]={"Morale","Attitude","Composure","Charm","Wits","Loyalty","Medical","Mechanical","Shooting","Strength","Dexterity","Fitness","Vitality"};
    for(int i=0;i<13;i++){
        int k=i==0?0:i<8?i+5:i-7;
        snprintf(line,sizeof(line),"%s   %d",labels[k],int(v.id==s.id?s.stats[k]:v.stats[k]));
        l.line(line,i<7?91:223,69+(i%7)*12,.91f);
    }
    if(v.owner&&v.owner<=4&&book.trading[v.owner-1][0]){
        snprintf(line,sizeof(line),"<   P%u at %.26s   >",v.owner,book.trading[v.owner-1]);
        l.line(line,159,164,.84f,gold);
    }else l.line("<   PREV       PARTY MEMBER       NEXT   >",159,164,.84f,paper);
}
static void scores(Layout &l){
    const int col[]={60,115,146,180,217,267};
    const char *labels[]={"PLAYER","KILLS","ITEMS","REV","ROAD","STATUS"};
    for(int i=0;i<6;i++)l.line(labels[i],col[i],42,.78f,red);
    for(int i=0;i<4;i++){
        auto &s=book.score[i];if(!s.name[0])continue;
        char line[40];int y=61+i*19;
        snprintf(line,sizeof(line),"P%d %.10s",i+1,s.name);l.line(line,col[0],y,.83f,teal);
        uint32_t values[]={s.kills,s.items,s.revives,s.travel};
        for(int j=0;j<4;j++){
            snprintf(line,sizeof(line),"%u",values[j]);l.line(line,col[j+1],y,.81f);
        }
        l.line(s.outcome==1?"Field KO":s.outcome==2?"Road event":s.outcome==3?"Burning":s.outcome==4?"Zombie hit":"Alive",col[5],y,.79f);
    }
    l.line("Road in game pixels    /    REV = returns to life",159,141,.75f,red);
    l.line("RUN REPORT     /     J TO CLOSE",159,164,.85f,paper);
}
static void draw(){
    if(!lobby_id||hold_since||console_captures())return;
    if(!party_active){
        if(host_setting_up&&!hosting){
            uint8_t state[96];memcpy(state,(void*)0x4d10c0,96);
            char line[60];waiting(line,sizeof(line),1);
            float w=FN(0x404e00,float,void)();
            text(line,w*.5f,w*.024f,w/400.f,gold,true);
            memcpy((void*)0x4d10c0,state,96);FN(0x47c7d0,void,void)();
        }
        return;
    }
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    Layout l;float u=l.u,w=l.w;
    if(!opened){
        banner(w,u);
        rect(w-36*u,3*u,32*u,19*u,navy);
        rect(w-33*u,5*u,14*u,15*u,red);rect(w-31*u,5*u,12*u,13*u,paper);
        for(int i=0;i<3;i++){
            rect(w-34*u,(7+4*i)*u,4*u,u,gold);
            rect(w-28*u,(8+3*i)*u,7*u,u,teal);
        }
        text("J",w-11*u,12*u,u,gold);
    }else{
        rect(0,0,w,l.h,0x0e111a,.57f);
        l.box(3,4,306,178,0x0f0f18);l.box(0,0,306,178,navy);
        l.box(4,25,298,128,paper);l.box(16,25,1,128,0xda8f72);
        for(int i=0;i<8;i++){l.box(3,32+15*i,9,5,ink);l.box(0,32+15*i,10,3,gold);}
        const char *names[]={"1  EVENTS","2  CREW","3  REPORT"};
        for(int i=0;i<3;i++){
            l.box(8+i*92,4,89,22,tab==i?paper:teal);
            l.line(names[i],52+i*92,15,.95f,i==tab?ink:paper);
        }
        l.line("X",293,14,1.f,gold);
        if(!tab)events(l);else if(tab==1)crew(l);else scores(l);
    }
    memcpy((void*)0x4d10c0,saved,96);FN(0x47c7d0,void,void)();
}
}
