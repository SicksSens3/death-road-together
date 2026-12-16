// Shared item selection. The native UI owns the local cursor. Only the
// existing host swap callback can change equipment.
namespace shared_drag {
using namespace drdrag;
namespace panel=mission::panel;
static Holds holds;
static View board{},sent[4]{};
static Grip mine{};
static unsigned watching;
static int screen;
static uint32_t serial,scene,source_revision;
static uint64_t next_move,next_send,notice_until;
static uint8_t source_room[4];
static uint32_t revision[4];
static bool fake_cursor;
static bool confirmed;
static uint64_t last_reply;
static int drop_notice;
static void reject(){
    notice_until=GetTickCount64()+1300;
    FN(0x404ca0,void,float)(50.f);
    FN(0x4754b0,void,float,float)(5.f,.5f);
}
// Read the native selection reference from the verified callback. Runtime
// packs relocate data, so never assume the original executable's .bss.
static uint8_t **selection(int menu){
    auto code=(const uint8_t*)(menu==Gear?0x4b06fa:0x4b5991);
    if(code[0]!=0xa1)return nullptr;
    uintptr_t address;memcpy(&address,code+1,4);
    return address>=0x8ce000&&address<0x900000&&!(address&3)?(uint8_t**)address:nullptr;
}
static uint8_t *selected(int menu){
    auto p=selection(menu);
    if(p&&*p)for(int i=0;i<std::clamp(*(int*)0x6ca2e0,0,300);i++)if(btn(i)==*p)return *p;
    return nullptr;
}
static int key(uint8_t *b,int menu){
    if(!b||b[0xbd]||b[0xbe])return -1;
    int k=*(int*)(b+4);auto fn=*(uintptr_t*)(b+0xe4);
    if(menu==Trunk)return fn==0x4b5940&&unsigned(k)<14?k:-1;
    if(fn!=0x4b05b0||unsigned(k)>=3)return -1;
    int row=panel::button_seat(b);return row<0?-1:row*3+k;
}
static uint8_t *button(int k,int menu){
    for(int i=0;i<std::clamp(*(int*)0x6ca2e0,0,300);i++)if(key(btn(i),menu)==k)return btn(i);
    return nullptr;
}
static int gear_item(int k){
    if(unsigned(k)>=36)return 0;
    int row=k/3,slot=k%3;
    if(row<4)return slot<panel::view.slots[row]?panel::view.weapons[row][slot]:0;
    auto &c=mission::crew[row-4];
    return c.fielded&&!c.owner&&slot<c.slots?c.weapons[slot]:0;
}
static bool accessible(int seat,int k){
    if(unsigned(seat)>=4||unsigned(k)>=36||!(panel::view.opened&(1u<<seat))||
       !mission::active||!panel::in_mission()||vote_showing()||hold_since)return false;
    int row=k/3,slot=k%3;
    auto hero=mission::survivor[seat];
    if(!hero||!panel::view.health[seat])return false;
    auto target=row<4?mission::survivor[row]:mission::crew_body(mission::road_team[row-4]);
    if(!target||target[4]!=hero[4]||!gear_item(k))return false;
    if(row<4&&!(panel::view.deployed&(1u<<row)))return false;
    float x=*(float*)(hero+44)-*(float*)(target+44),y=*(float*)(hero+48)-*(float*)(target+48);
    auto c=FN(0x45c500,uint8_t*,uint8_t*)(target);
    return c&&x*x+y*y<=panel::TradeDistance*panel::TradeDistance&&!FN(0x429c90,int,void*,int)(c,slot);
}
static View gear(){
    View v{panel::view.epoch,panel::view.revision,0,Gear,Update};
    memcpy(v.held,holds.held,sizeof(v.held));
    return v;
}
static bool accept(int i,const Input &q){
    if(!valid(q)||q.seat!=i||q.epoch!=panel::view.epoch||!mission::active)return false;
    const auto mask=1u<<i;
    if(q.op==Leave){watching&=~mask;holds.clear(i);sent[i]={};return true;}
    if(q.op==Release)return holds.apply(i,Release,q.grip,Gear,GetTickCount64());
    if(!(panel::view.opened&mask)||vote_showing()||hold_since)return false;
    if(q.op==Watch){watching|=mask;return true;}
    if(!(watching&mask)||q.revision!=panel::view.revision||
       !accessible(i,q.grip.key)||gear_item(q.grip.key)!=q.grip.item)return false;
    if(!holds.apply(i,Op(q.op),q.grip,Gear,GetTickCount64()))return false;
    if(q.op==Take){
        revision[i]=q.revision;source_room[i]=mission::survivor[i][4];
    }
    return true;
}
static bool submit(Op op){
    int i=hosting?0:local_slot();if(unsigned(i)>=4)return false;
    Input q{panel::view.epoch,panel::view.revision,Gear,uint8_t(i),uint8_t(op),op<=Leave?Grip{}:mine};
    if(!valid(q))return false;
    if(hosting)return accept(0,q);
    return peers[0].connection&&send_packet(peers[0],Type::DragInput,&q,sizeof(q));
}
static void cancel(bool reset=true){
    if(mine.token&&screen==Gear)submit(Release);
    if(reset&&screen&&selected(screen))*selection(screen)=nullptr;
    mine={};fake_cursor=false;confirmed=false;
}
static bool receive(Peer &p,const drnet::Packet &packet){
    if(packet.type==Type::DragInput){
        Input q;memcpy(&q,packet.body,sizeof(q));
        int i=int(&p-peers)+1;
        if(!hosting||!valid(q)||q.seat!=i||(q.grip.item&&q.grip.item>=weapon_limit))return false;
        if(!p.has_view||q.epoch!=p.mission_epoch||q.epoch!=panel::view.epoch)return true;
        bool ok=accept(i,q);
        if(q.op==Take&&(watching&(1u<<i))){
            auto v=gear();v.ack=q.grip.token;v.reply=ok?Granted:Refused;
            send_packet(p,Type::DragView,&v,sizeof(v));
        }
        return true;
    }
    View v;memcpy(&v,packet.body,sizeof(v));
    if(hosting||!valid(v))return false;
    for(auto c:v.trunk)if(c.item&&c.item>=weapon_limit)return false;
    for(auto g:v.held)if(g.item&&g.item>=weapon_limit)return false;
    if(!party_active||hold_since)return true;
    if(v.menu==Gear&&(screen!=Gear||v.epoch!=panel::view.epoch))return true;
    if(v.menu==Trunk&&(mission::active||screen==Gear))return true;
    if(v.reply==Closed){if(board.menu==v.menu&&board.epoch==v.epoch)board={};return true;}
    if(v.menu==Trunk&&board.menu==Trunk&&(v.epoch<board.epoch||
       (v.epoch==board.epoch&&v.revision<board.revision)))return true;
#ifdef DRTC_ROAD_BENCH
    if(v.menu==Trunk&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SHARED_DRAG")&&
       (board.menu!=Trunk||v.revision!=board.revision||v.held[0].item!=board.held[0].item)){
        char row[220];int used=snprintf(row,sizeof(row),"test: trunk revision %u held %d",unsigned(v.revision),int(v.held[0].item));
        for(unsigned i=0;i<14&&used>=0&&used<int(sizeof(row))-12;++i)
            used+=snprintf(row+used,sizeof(row)-used," %d/%d",int(v.trunk[i].item),int(v.trunk[i].count));
        log_line(row);
    }
#endif
    board=v;
    if(v.menu==Gear&&mine.token){
        int me=local_slot();if(me<1||me>=4)return false;
        if(v.reply==Refused&&v.ack==mine.token){cancel();reject();}
        else if(v.held[me].token==mine.token)confirmed=true;
        else if(confirmed){cancel();reject();}
    }
    last_reply=GetTickCount64();
    return true;
}
static void forget(int i){holds.clear(i);watching&=~(1u<<i);sent[i]={};}
static bool allow_swap(int i,int from,int to,uint32_t rev){
    auto &g=holds.held[i];
    if(!g.token||rev!=revision[i]||(g.key!=from&&g.key!=to)||!accessible(i,g.key)||
       mission::survivor[i][4]!=source_room[i]||gear_item(g.key)!=g.item||
       holds.busy(from,i)||holds.busy(to,i))return false;
    holds.clear(i);return true;
}
static void publish(uint64_t now,bool trunk){
    if(!hosting)return;
    watching&=panel::view.opened;
    holds.expire(now,watching);
    for(int i=0;i<4;i++){
        auto &g=holds.held[i];
        if(g.token&&(!accessible(i,g.key)||mission::survivor[i][4]!=source_room[i]||
           revision[i]!=panel::view.revision||gear_item(g.key)!=g.item))holds.clear(i);
    }
    if(trunk){
        View next{scene,1,0,Trunk,Update};
        drtrunk::Grid grid{};memcpy(&grid,(void*)0x9e2280,sizeof(grid));
        for(int i=0;i<14;i++){
            auto c=grid.slots[i];
            if(drtrunk::valid(c)&&c.item<weapon_limit)next.trunk[i]={uint16_t(c.item),uint8_t(c.count)};
        }
        if(board.menu==Trunk)next.revision=board.revision+!!memcmp(next.trunk,board.trunk,sizeof(next.trunk));
        if(mine.token&&mine.key<14&&mine.item==next.trunk[mine.key].item)next.held[0]=mine;
        board=next;
    }else board=gear();
    if(now<next_send)return;
    next_send=now+50;
    for(int i=1;i<4;++i){
        auto &p=peers[i-1];
        if(!p.connection||p.session.phase!=drnet::Phase::Ready||p.input_barrier){forget(i);continue;}
        auto v=board;
        if(!trunk&&!(watching&(1u<<i))){
            if(!sent[i].menu)continue;
            v={sent[i].epoch,sent[i].revision,0,sent[i].menu,Closed};
        }
        static uint64_t keep[4];
        if(valid(v)&&(memcmp(&v,&sent[i],sizeof(v))||(trunk&&now>=keep[i]))&&send_packet(p,Type::DragView,&v,sizeof(v)))
            {sent[i]=v.reply==Closed?View{}:v;keep[i]=now+3000;}
    }
}
static uint16_t units(float p,float size){
    return uint16_t(std::clamp(p/std::max(size,1.f),0.f,1.f)*Extent+.5f);
}
static void tick(){
    const auto now=GetTickCount64();
    if(!hosting&&board.menu==Trunk&&now-last_reply>=10000)board={};
    bool shared=lobby_id&&party_active&&!run_ending&&!hold_since&&!vote_showing();
    bool trunk=shared&&hosting&&state()==0x4d14fc&&button(0,Trunk);
    bool gear_open=shared&&panel::opened&&state()==0x4d14ec&&panel::view.epoch&&
        ((*(int*)0x87b164==0x4b4640&&*(int*)0x86d9f4==2)||*(int*)0x87b164==0x4b0d10);
    int next=trunk?Trunk:gear_open?Gear:0;
    if(next!=screen){
        cancel();if(screen==Gear)submit(Leave);
        board={};screen=next;
        if(screen==Gear){submit(Watch);drop_notice=0;}
        if(screen==Trunk&&!++scene)++scene;
    }
    if(!shared){
        holds={};watching=0;board={};
        if(!party_active||!lobby_id)memset(sent,0,sizeof(sent));
    }
    if(screen==Gear){
        int me=hosting?0:local_slot();
        if(unsigned(me)<4){
            int status=panel::view.notice[me];
            if(status!=drop_notice&&status>=panel::TooFar)reject();
            drop_notice=status;
        }
        if(hosting&&mine.token&&!holds.held[0].token){bool lost=selected(Gear)!=nullptr;cancel();if(lost)reject();}
    }
    if(screen){
        auto b=selected(screen);int k=key(b,screen);
        int item=k<0?0:screen==Gear?gear_item(k):((const int*)0x9e2280)[k*2];
        if(mine.token&&(k!=mine.key||item!=mine.item||(screen==Gear&&source_revision!=panel::view.revision)))
        {
            bool invalid=k>=0;
            cancel(invalid);
            if(invalid)reject();
        }
        if(!mine.token&&k>=0&&item>0&&item<=1025&&selected(screen)){
            if(!++serial)++serial;
            mine={serial,uint16_t(item),units(*(float*)(b+16),FN(0x404e00,float,void)()),
                  units(*(float*)(b+20),FN(0x404e20,float,void)()),uint8_t(k)};
            source_revision=panel::view.revision;
            if(screen==Gear&&!submit(Take)){cancel();reject();}
            next_move=now+50;
        }
        if(mine.token&&now>=next_move){
            if(!fake_cursor){
                float x=float(lobby_mouse_x),y=float(lobby_mouse_y);
                for(int j=0;j<std::clamp(*(int*)0x6ca2e0,0,300);j++){
                    auto c=btn(j);
                    if(c[0xbc]&&key(c,screen)>=0&&c!=b){x=*(float*)(c+16);y=*(float*)(c+20);break;}
                }
                if(x>=0&&y>=0){mine.x=units(x,FN(0x404e00,float,void)());mine.y=units(y,FN(0x404e20,float,void)());}
            }
            if(screen==Gear)submit(Move);
            next_move=now+50;
        }
    }
    publish(now,trunk);
}
static bool back(){
    if(!screen||!mine.token)return false;
    cancel();return true;
}
}
#ifdef DRTC_ROAD_BENCH
namespace shared_drag {
static void test(){
    static auto mode=getenv("DRTC_TEST_SHARED_DRAG");
    if(!mode||!strcmp(mode,"base")||!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_CLIPBOARD_FILE"))return;
    static uint64_t start,ready;static int step;
    auto now=GetTickCount64();
    const bool colors=!strcmp(mode,"roster-colors");
    if((colors||!strcmp(mode,"gear")||!strcmp(mode,"race"))&&panel::view.deployed&&!panel::opened&&!vote_showing()&&!ready){
        ready=now;
    }
    if(colors){
        if(!ready||now-ready<2200)return;
        if(!step&&!panel::opened){
            panel::open_menu(0x4b4640);
            if(panel::opened)step++;
        }
        if(panel::opened&&state()==0x4d14ec){
            if(step==1&&now-ready>4700){FN(0x478f10,void,int)(1);step++;}
            if(step==2&&now-ready>7200){FN(0x478f10,void,int)(2);step++;}
        }
        return;
    }
    if(ready&&now-ready>700&&step==0&&!panel::opened){
        panel::open_menu(0x4b4640);
        if(panel::opened)FN(0x478f10,void,int)(2);
    }
    const bool race=!strcmp(mode,"race");
    if(!screen||((race||!strcmp(mode,"gear"))&&screen!=Gear))return;
    if(!start){
        if(const char *barrier=getenv("DRTC_TEST_DRAG_CLOCK")){
            if(hosting){
                HANDLE file=CreateFileA(barrier,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                if(file!=INVALID_HANDLE_VALUE){
                    const uint64_t base=now+750;DWORD written=0;
                    if(WriteFile(file,&base,sizeof(base),&written,nullptr)&&written==sizeof(base))start=base;
                    CloseHandle(file);
                }
            }else if(auto file=fopen(barrier,"rb")){
                uint64_t base=0;
                if(fread(&base,sizeof(base),1,file)==1&&base+5000>now&&base<=now+2000)start=base;
                fclose(file);
            }
            if(!start)return;
        }else start=now;
    }
    if(now<start)return;
    int ms=int(now-start);
    auto diagnostic=[&](int k){
        char line[176];auto b=button(k,screen);auto a=selected(screen);
        snprintf(line,sizeof(line),"test: drag %d step=%d button=%d selected=%d own=%d board=%d held=%d/%d notice=%d",
            screen,step,!!b,key(a,screen),mine.item,board.menu,board.held[0].item,board.held[1].item,notice_until>now);
        log_line(line);
        if(screen==Trunk){
            drtrunk::Grid grid{};memcpy(&grid,(void*)0x9e2280,sizeof(grid));
            auto hint=drtrunk::encode(grid);
            snprintf(line,sizeof(line),"test: equip grid %s",hint.text);log_line(line);
        }
    };
    int source=race?3*(hosting?0:local_slot()):0;
    if(step==0&&ms>1100){
        diagnostic(source);if(auto b=button(source,screen))qa_title_click(b);step++;diagnostic(source);
    }
    if((step==1||step==2)&&mine.token){
        fake_cursor=true;mine.x=units(.29f+.38f*std::min(1.f,ms/4200.f),1.f);
        mine.y=units(race&&!hosting?.61f:.49f,1.f);
    }
    if(step==1&&ms>1950){diagnostic(source);step++;}
    if(step==2&&ms>4800){
        diagnostic(source);if((hosting||race)&&mine.token)qa_title_click(button(screen==Gear?1:13,screen));step++;
    }
    if(step==3&&ms>5700){diagnostic(0);step++;}
}
}
#endif
