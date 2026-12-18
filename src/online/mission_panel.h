// Keep UVULA's native pause tabs and controls. Only the host advances the
// simulation and commits an inventory transaction.
namespace mission::panel {
constexpr float TradeDistance=32.f;
enum Notice:uint8_t {None,Swapped,TooFar,Changed,Locked};
static bool projected;
static int saved_team[4];
static int saved_supplies[7],saved_selection;
constexpr int CrewSize=8,FirstMenuBody=Capacity-CrewSize+1;
static uint8_t saved_characters[CrewSize][0x2e0],saved_bodies[CrewSize][0x304];
static int page,page_count,shown_slots[4],shown_ids[4],last_tab=-1;
static uint8_t *projected_character(int slot){return FN(0x428ae0,uint8_t*,int)(240+slot);}
static void page_layout(int tab,int (&slots)[4]){
    std::fill(slots,slots+4,-1);
    int order[8],count=0,own=-1;
    for(int i=0;i<8;i++)if(crew[i].fielded){
        if(crew[i].owner==1+(hosting?0:local_slot()))own=i;
        order[count++]=i;
    }
    bool pin=tab==2&&count>4&&own>=0;
    if(pin){count=int(std::remove(order,order+count,own)-order);slots[0]=own;}
    int per=pin?3:4;page_count=std::max(1,(count+per-1)/per);page=std::clamp(page,0,page_count-1);
    for(int i=0;i<per&&page*per+i<count;i++)slots[i+(pin?1:0)]=order[page*per+i];
}
static void restore_projection(){
    if(!projected)return;
    memcpy((void*)0x9e2250,saved_team,sizeof(saved_team));
    memcpy((void*)0x9e2260,saved_supplies,sizeof(saved_supplies));*(int*)0xa10334=saved_selection;
    for(int i=0;i<CrewSize;i++){
        memcpy(projected_character(i),saved_characters[i],0x2e0);
        memcpy(thing(FirstMenuBody+i),saved_bodies[i],0x304);
    }
    projected=false;
}
static void project_roster(){
    if(hosting)return;
    bool initialize=!projected;
    if(initialize){
        memcpy(saved_team,(void*)0x9e2250,sizeof(saved_team));
        memcpy(saved_supplies,(void*)0x9e2260,sizeof(saved_supplies));saved_selection=*(int*)0xa10334;
        for(int i=0;i<CrewSize;i++){
            memcpy(saved_characters[i],projected_character(i),0x2e0);
            memcpy(saved_bodies[i],thing(FirstMenuBody+i),0x304);
        }
        projected=true;
    }
    for(int k=0;k<7;k++)((int*)0x9e2260)[k]=view.supplies[k];
    for(int i=0;i<4;i++)((int*)0x9e2250)[i]=shown_slots[i]>=0?240+shown_slots[i]:0;
    for(int i=0;i<CrewSize;i++){
        auto &m=crew[i];if(!m.fielded)continue;
        auto c=projected_character(i);memset(c,0,0x2e0);
        apply_character(c,crew_look(m),false);
        if(m.pet){field(c,0x96)=m.pet;field(c,0xbc)=m.pet_body;}
        auto body=thing(FirstMenuBody+i);
        memset(body,0,0x304);field(body,0)=FirstMenuBody+i;body[2]=1;
        *(int*)(body+0x148)=240+i;field(c,4)=FirstMenuBody+i;
        *(int*)(c+680)=m.default_action;
        c[15]=2;c[16]=1;c[684]=m.slots;*(int*)(c+320)=m.health;
        if(initialize&&m.owner==local_slot()+1)*(int*)0xa10334=240+i;
        memcpy(c+457,m.stats,13);
        for(int k=0;k<8;k++)((int*)(c+0x288))[k]=m.carried[k];
        for(int k=0;k<3;k++){
            *(int*)(c+692+12*k)=m.weapons[k];*(int*)(c+688+12*k)=m.stacks[k];
            *(int*)(c+696+12*k)=(m.bound>>k)&1;
        }
    }
}
static MenuState sent[4];
struct Inventory {
    int character_id;
    uint8_t slots,records[3][12];
};
static Inventory previous[12];
static uint64_t owners[4];
static uint64_t next_send;
static void reset(){
    restore_projection();opened=false;next_send=0;
    view={};memset(sent,0,sizeof(sent));memset(previous,0,sizeof(previous));memset(owners,0,sizeof(owners));
}
static bool freeze(){return view.deployed!=0&&view.opened==view.deployed;}
static bool close_enough(int a,int b){
    auto x=survivor[a],y=survivor[b];if(!x||!y||x[4]!=y[4])return false;
    float dx=*(float*)(x+0x2c)-*(float*)(y+0x2c),dy=*(float*)(x+0x30)-*(float*)(y+0x30);
    return dx*dx+dy*dy<=TradeDistance*TradeDistance;
}
static void advance(){if(!++view.revision)++view.revision;}
static void sample(){
    Inventory current[12]{};view.epoch=epoch;view.deployed=0;
    memset(view.slots,0,sizeof(view.slots));memset(view.weapons,0,sizeof(view.weapons));
    memset(view.nearby,0,sizeof(view.nearby));
    for(int k=0;k<7;k++)view.supplies[k]=uint16_t(std::clamp(((int*)0x9e2260)[k],0,65535));
    for(int i=0;i<4;i++){
        if(owners[i]!=seats[i].id){view.opened&=~(1u<<i);view.notice[i]=0;sent[i]={};owners[i]=seats[i].id;}
        auto hero=survivor[i];
        if(!hero||!seats[i].id||(i&&peers[i-1].session.phase!=drnet::Phase::Ready)||hero[2]!=1||
           *(int*)(hero+0x148)!=character[i])continue;
        auto c=FN(0x45c500,uint8_t*,uint8_t*)(hero);
        view.health[i]=c?uint8_t(std::clamp(*(int*)(c+0x140),0,255)):0;
        if(!view.health[i])continue;
        for(int k=0;k<13;k++)view.stats[i][k]=int8_t(std::clamp(int(((int8_t*)c)[457+k]),-32,63));
        for(int k=0;k<8;k++)view.carried[i][k]=uint16_t(std::clamp(((int*)(c+0x288))[k],0,65535));
        view.bound[i]=0;
        view.deployed|=1u<<i;auto &inv=current[i];inv.character_id=character[i];
        inv.slots=view.slots[i]=std::clamp(FN(0x429b50,int,void*)(c),0,3);
        for(int s=0;s<inv.slots;s++){
            memcpy(inv.records[s],c+0x2b0+12*s,12);
            view.stacks[i][s]=uint16_t(std::clamp(*(int*)(c+688+12*s),0,999));
            if(*(int*)(c+696+12*s))view.bound[i]|=1<<s;
            int id=FN(0x429b80,int,void*,int)(c,s);
            if(id>=0&&id<weapon_limit&&id<=1025)view.weapons[i][s]=uint16_t(id);
        }
    }
    for(int i=0;i<8;i++){
        int id=road_team[i];if(!field_npc(id)||!crew_body(id))continue;
        auto c=FN(0x428ae0,uint8_t*,int)(id);
        auto &inv=current[4+i];inv.character_id=id;inv.slots=std::clamp(FN(0x429b50,int,void*)(c),0,3);
        memcpy(inv.records,c+0x2b0,12*inv.slots);
    }
    view.opened&=view.deployed;
    if(!view.deployed)view.opened=0;
    for(int i=0;i<4;i++)for(int j=i+1;j<4;j++)
        if((view.deployed&(1<<i))&&(view.deployed&(1<<j))&&close_enough(i,j)){
            view.nearby[i]|=1u<<j;view.nearby[j]|=1u<<i;
        }
    if(!view.revision||memcmp(current,previous,sizeof(current))){
        memcpy(previous,current,sizeof(current));advance();
    }
}
#ifdef DRTC_ROAD_BENCH
// Numeric inventory and raw supply counters. Compare only delivered snapshots.
static void trace_stop(const MenuState &v){
    static const bool trace=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_STOP_TRACE");
    if(!trace)return;
    static MenuState previous;
    if(previous.epoch==v.epoch&&previous.revision==v.revision&&previous.deployed==v.deployed&&
       !memcmp(previous.supplies,v.supplies,sizeof(v.supplies))&&
       !memcmp(previous.weapons,v.weapons,sizeof(v.weapons)))return;
    previous=v;
    char msg[220];
    snprintf(msg,sizeof(msg),"test: stop state %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u",
        unsigned(v.epoch),unsigned(v.revision),unsigned(v.deployed),
        unsigned(v.supplies[0]),unsigned(v.supplies[1]),unsigned(v.supplies[2]),unsigned(v.supplies[3]),
        unsigned(v.supplies[4]),unsigned(v.supplies[5]),unsigned(v.supplies[6]),
        unsigned(v.weapons[0][0]),unsigned(v.weapons[0][1]),unsigned(v.weapons[0][2]),
        unsigned(v.weapons[1][0]),unsigned(v.weapons[1][1]),unsigned(v.weapons[1][2]));
    log_line(msg);
    // Separate line preserves the existing two-seat tooling. Include a revision
    // so repeated draws cannot accidentally compare different snapshots.
    for(int seat=0;seat<4;++seat){
        snprintf(msg,sizeof(msg),"test: slot state %u %u %u %u %u %u %u %u %u %u %u %u",
            unsigned(v.epoch),unsigned(v.revision),unsigned(seat+1),unsigned(v.deployed),
            unsigned(v.slots[seat]),unsigned(v.bound[seat]),
            unsigned(v.weapons[seat][0]),unsigned(v.weapons[seat][1]),unsigned(v.weapons[seat][2]),
            unsigned(v.stacks[seat][0]),unsigned(v.stacks[seat][1]),unsigned(v.stacks[seat][2]));
        log_line(msg);
    }
}
#endif
static void refresh(){
    sample();publish_crew();
    uint64_t now=GetTickCount64();if(now<next_send)return;
    next_send=now+100;
    for(int i=1;i<4;i++){
        auto &p=peers[i-1];if(!p.connection||!p.has_view||p.mission_epoch!=epoch){sent[i]={};continue;}
        if(memcmp(&sent[i],&view,sizeof(view))&&send_packet(p,Type::MenuState,&view,sizeof(view))){
            sent[i]=view;
#ifdef DRTC_ROAD_BENCH
            trace_stop(view);
#endif
        }
    }
}
static void transfer_slot(uint8_t *source,uint8_t *target,int from,int to){
    // Use UVULA's swap callback for the entire slot, ammo and wielded state.
    // Its two local menu arguments contain only the character and slot index.
    alignas(4) uint8_t a[0x150]{},b[0x150]{};
    *(void**)(a+0x110)=source;*(int*)(a+4)=from;
    *(void**)(b+0x110)=target;*(int*)(b+4)=to;
    FN(0x4b0350,void,void*,void*)(a,b);
    if(lobby_id){advance();sample();}
}
static void apply(int seat,const MenuCommand &cmd){
    sample();
    if(cmd.epoch!=epoch||!(view.deployed&(1<<seat)))return;
    if(cmd.action!=SwapGear){
        if(cmd.action==OpenMenu)view.opened|=1u<<seat;else view.opened&=~(1u<<seat);
        if(cmd.action==CloseMenu)shared_drag::forget(seat);
        view.notice[seat]=None;
        if(seat){peers[seat-1].playback={};peers[seat-1].seen_delay_ms=0;peers[seat-1].latch.reset();peers[seat-1].input={};peers[seat-1].input_at=0;}
        return;
    }
    auto &status=view.notice[seat];int dest=cmd.target;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_SHARED_DRAG")){
        char row[120];snprintf(row,sizeof(row),"test: swap P%d revision=%u current=%u from=%u to=%d",
            seat+1,unsigned(cmd.revision),unsigned(view.revision),unsigned(cmd.from),dest*3+cmd.to);
        log_line(row);
    }
#endif
    if(dest==seat&&cmd.from==cmd.to)return;
    auto hero=survivor[seat];
    auto other=dest<4?survivor[dest]:nullptr;
    if(dest>=4){
        int id=road_team[dest-4];
        if(id!=cmd.target_id||!field_npc(id)){status=Changed;return;}
        other=crew_body(id);
    }
    if(!(view.opened&(1u<<seat))||!other||!hero||other[4]!=hero[4]){status=TooFar;return;}
    float dx=*(float*)(hero+0x2c)-*(float*)(other+0x2c),dy=*(float*)(hero+0x30)-*(float*)(other+0x30);
    if(dx*dx+dy*dy>TradeDistance*TradeDistance){status=TooFar;return;}
    if(cmd.revision!=view.revision||cmd.from>=previous[seat].slots||cmd.to>=previous[dest].slots){
        status=Changed;return;
    }
    auto source=FN(0x45c500,uint8_t*,uint8_t*)(hero);
    auto target=FN(0x45c500,uint8_t*,uint8_t*)(other);
    if(FN(0x429c90,int,void*,int)(source,cmd.from)||FN(0x429c90,int,void*,int)(target,cmd.to)){
        status=Locked;return;
    }
    if(!shared_drag::allow_swap(seat,seat*3+cmd.from,dest*3+cmd.to,cmd.revision)){
        status=Locked;return;
    }
    transfer_slot(source,target,cmd.from,cmd.to);status=Swapped;
}
static bool receive(Peer &p,const drnet::Packet &packet){
    if(packet.type==Type::MenuCommand){
        auto cmd=mission_value<MenuCommand>(packet);
        if(!hosting||!valid_menu_command(cmd)||!p.mission_epoch||cmd.epoch>p.mission_epoch)return false;
        if(cmd.action==CarMenu){if(active&&p.has_view&&cmd.epoch==epoch)car_menu_pick(1+int(&p-peers),cmd.target);return true;}
        if(active&&p.has_view&&cmd.epoch==epoch&&(cmd.action!=SwapGear||(in_mission()&&!vote_showing())))apply(1+int(&p-peers),cmd);
        return true;
    }
    auto v=mission_value<MenuState>(packet);
    if(hosting||!party_active||(!guest_on_road&&!town_session)||!v.epoch||v.epoch!=p.mission_epoch||
       !v.revision||(v.epoch==view.epoch&&v.revision<view.revision)||v.deployed>15||(v.opened&~v.deployed))return false;
    for(int i=0;i<4;i++){
        if(v.slots[i]>3||(v.nearby[i]&~v.deployed)||v.notice[i]>Locked)return false;
        if(v.bound[i]>7)return false;
        for(auto amount:v.stacks[i])if(amount>999)return false;
        for(auto stat:v.stats[i])if(stat < -32||stat>63)return false;
        for(auto w:v.weapons[i])if(w&&(w>=weapon_limit||w>1025))return false;
    }
    int seat=local_slot();if(seat<1||seat>3)return false;
    view=v;
#ifdef DRTC_ROAD_BENCH
    trace_stop(view);
#endif
    if(!(v.deployed&(1u<<seat))){
        bool dismiss=native_menu();
        opened=false;restore_projection();
        if(dismiss){FN(0x474760,void,void)();FN(0x474780,void,void*)(guest_state);}
    }else if(projected)project_roster();
    return true;
}
static int my_seat(){return hosting?0:local_slot();}
static void command(MenuAction action,int dest=0,int from=0,int to=0){
    MenuCommand cmd{view.epoch,action==SwapGear?view.revision:0,uint8_t(action),uint8_t(dest),uint8_t(from),uint8_t(to)};
    if(action==SwapGear&&!hosting){
        for(const auto &member:crew)if(member.fielded&&member.revision!=view.revision)return;
    }
    if(action==SwapGear&&dest>=4&&dest<12)cmd.target_id=crew[dest-4].id;
    if(hosting)apply(0,cmd);
    else if(!send_packet(peers[0],Type::MenuCommand,&cmd,sizeof(cmd)))leave();
}
static bool native_menu(){
    if(!opened)return false;
    int current=state();
    if(current==0x4d14bc)return true; // native mission options returns via override
    int base=hosting?0x4d1400:(int)(uintptr_t)guest_state;
    if(current==base)return false;
    int depth=*(int*)0x86db90;
    for(int i=0;i<depth&&i<20;i++)if(((int*)0x86db40)[i]==base||((int*)0x86db40)[i]==0x4d14bc)return true;
    return false;
}
static bool shared(){return installed&&lobby_id&&party_active&&view.deployed!=0&&(peers[0].connection||peers[1].connection||peers[2].connection);}
static void open_menu(int layout){
    int seat=my_seat();
    if(opened||seat<0||!(view.deployed&(1u<<seat)))return;
    opened=true;page=0;last_tab=-1;page_layout(0,shown_slots);project_roster();command(OpenMenu);
    FN(0x48ae20,void,int)(layout);

}
static void options_return(int original){
    FN(0x478490,void,int)(opened&&!hosting?(int)(uintptr_t)guest_state:original);
}
// Native Status portraits store the inspected character independently of player
// ownership. An order is available only after selecting that portrait.
static int selected_follow_id;
static char follow_label[64];
static bool status_open(){
    return opened&&hosting&&shared()&&state()==0x4d14ec&&*(int*)0x87b164==0x4b4640&&*(int*)0x86d9f4==1;
}
static int status_portrait(void *ptr,int event){
    int id=*(int*)((uint8_t*)ptr+4);
    if(event==3&&status_open())selected_follow_id=id;
    return FN(0x4b1f20,int,void*,int)(ptr,event);
}
static int selected_follower(){
    int id=selected_follow_id;
    if(!status_open()||!id||id!=*(int*)0xa10334||!field_npc(id))return 0;
    for(int slot:shown_slots)if(slot>=0&&crew[slot].id==id)return id;
    return 0;
}
static int follow_button(void *ptr,int event){
    if(event!=3)return FN(0x47acf0,int,void*,int)(ptr,event);
    int id=selected_follower();
    if(!id||id!=*(int*)((uint8_t*)ptr+4))return 0;
    return cycle_follower(id);
}
static void follower_controls(){
    if(!status_open()){selected_follow_id=0;return;}
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);
        if(*(uintptr_t*)(b+0xe4)==0x4b1f20)*(void**)(b+0xe4)=(void*)status_portrait;
    }
    int id=selected_follower(),seat=id?follow_seat(id):-1;
    auto b=title_control((void*)follow_button);
    if(seat<0){
        if(b){b[0xbd]=b[0xbe]=1;*(int*)(b+4)=0;*(float*)(b+24)=-4.f*FN(0x404e00,float,void)();}
        return;
    }
    char player[20];portable_text(player,sizeof(player),available?persona(seats[seat].id):seats[seat].character.name);
    snprintf(follow_label,sizeof(follow_label),"FOLLOWS P%d: %.16s",seat+1,player);
    if(!b&&*(int*)0x6ca2e0<299)b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,id,follow_label,(void*)follow_button);
    if(b){*(int*)(b+4)=id;b[0xbd]=b[0xbe]=0;position(b,.26f,.77f,.44f,.078f);}
}
// UVULA rebuilds Status after a portrait is selected. Scope the current page
// to every native tab builder, including refreshes initiated by that builder.
static void (*original_layout[3])();
template<int Tab> static void host_layout(){
    auto build=original_layout[Tab];if(!build)return;
    if(!hosting||!opened||*(int*)0x87b164!=0x4b4640){build();return;}
    int slots[4],original[4];page_layout(Tab,slots);
    auto team=(int*)0x9e2250;memcpy(original,team,sizeof(original));
    for(int i=0;i<4;i++)team[i]=slots[i]<0?0:crew[slots[i]].id;
    build();memcpy(team,original,sizeof(original));
}
static void wrap_host_layouts(){
    const char *names[]={"Loot","Status","Gear"};
    void (*wrappers[])()={host_layout<0>,host_layout<1>,host_layout<2>};
    for(int i=0;i<std::min(3,*(int*)0x86d9f8);i++){
        auto entry=(uintptr_t*)(0x86d920+0x30*i);
        if(!*entry||strcmp((char*)(entry+1),names[i])||*entry==(uintptr_t)wrappers[i])continue;
        original_layout[i]=(void(*)())*entry;*entry=(uintptr_t)wrappers[i];
    }
}
static void rebuild_tab(int tab){
    page_layout(tab,shown_slots);last_tab=tab;
    for(int i=0;i<4;i++)shown_ids[i]=shown_slots[i]<0?0:crew[shown_slots[i]].id;
    if(hosting)wrap_host_layouts();else project_roster();
    FN(0x478e70,void,void)();
}
#ifdef DRTC_ROAD_BENCH
static void bench_follow_menu(int slot){
    if(!opened||!hosting||!shared()||state()!=0x4d14ec||*(int*)0x87b164!=0x4b4640)return;
    if(!slot){
        if(*(int*)0x86d9f8>=2&&*(int*)0x86d9f8<=4){
            wrap_host_layouts();
            if(original_layout[1]){
                *(int*)0x86d9f4=1;rebuild_tab(1);
                log_line("test: opened status tab");
            }
        }
        return;
    }
    if(!status_open()||!field_npc(road_team[slot-1]))return;
    int id=road_team[slot-1];
    auto handler=selected_follower()==id?follow_button:status_portrait;
    for(int i=0;i<std::min(299,*(int*)0x6ca2e0);i++){
        auto b=btn(i);
        if(*(uintptr_t*)(b+0xe4)!=uintptr_t(handler)||*(int*)(b+4)!=id||b[0xbd]||b[0xbe])continue;
        log_line(handler==follow_button?"test: clicked follow button":"test: clicked status portrait");
        handler(b,3);return;
    }
    log_line("test: status control unavailable");
}
#endif
static int crew_page_button(void *ptr,int event){
    if(event!=3)return FN(0x47acf0,int,void*,int)(ptr,event);
    if(opened&&state()==0x4d14ec&&page_count>1){
        selected_follow_id=0;page=(page+1)%page_count;rebuild_tab(*(int*)0x86d9f4);
    }
    return 1;
}
static void roster_controls(){
    if(!opened||state()!=0x4d14ec||*(int*)0x87b164!=0x4b4640)return;
    if(hosting)wrap_host_layouts();
    int tab=*(int*)0x86d9f4,slots[4];page_layout(tab,slots);
    bool changed=last_tab!=tab||memcmp(slots,shown_slots,sizeof(slots));
    for(int i=0;i<4;i++)if(shown_ids[i]!=(slots[i]<0?0:crew[slots[i]].id))changed=true;
    if(changed)rebuild_tab(tab);
    else if(projected&&crew_dirty)project_roster();
    crew_dirty=false;
    auto b=title_control((void*)crew_page_button);
    if(page_count<=1){if(b)b[0xbd]=b[0xbe]=1;return;}
    static char label[32];snprintf(label,sizeof(label),"CREW %d/%d >",page+1,page_count);
    if(!b&&*(int*)0x6ca2e0<299)b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,0,label,(void*)crew_page_button);
    if(b){b[0xbd]=b[0xbe]=0;position(b,.78f,.77f,.30f,.078f);}
}
static void refresh_menu(){
    int current=state();

    if(opened&&!hosting&&current==0x4d14ec&&*(int*)0x87b164==0x4b4640){
        // The shared runtime permits the native Gear layout only above a native mission.
        // A replica uses the same layout and its projected local character records.
        for(int i=0;i<std::min(4,*(int*)0x86d9f8);i++){
            auto entry=(uintptr_t*)(0x86d920+0x30*i);
            const uint8_t stock_gate[]={0xa1,0x90,0xdb,0x86,0x00};
            if(*entry==*(uintptr_t*)0x4b4680&&!strcmp((char*)(entry+1),"Gear")&&
               (*entry==0x4b0d00||!memcmp((void*)*entry,stock_gate,sizeof(stock_gate))))*entry=0x4b0310;
        }
    }
    roster_controls();follower_controls();
    if(opened&&!native_menu()){
        opened=false;restore_projection();command(CloseMenu);
    }else if(!opened&&shared()&&current==0x4d14ec){
        int layout=*(int*)0x87b164;
        if(layout==0x4b4640||layout==0x4b4530||layout==0x4b0d10){
            opened=true;command(OpenMenu);
        }
    }
}
static bool key(int scan){

    if(scan!=41||!shared()||vote_showing())return false;
    if(state()==(hosting?0x4d1400:(int)(uintptr_t)guest_state)){
        open_menu(0x4b4640);return true;
    }
    if(opened&&state()==0x4d14bc){
        auto back=*(uint8_t**)0x86daec;
        int expected=hosting?0x4d1400:(int)(uintptr_t)guest_state;
        if(back&&back>=btn(0)&&back<btn(*(int*)0x6ca2e0)&&*(int*)(back+0xe0)==expected){
            FN(0x474780,void,int)(expected);refresh_menu();return true;
        }
    }
    if(opened&&state()==0x4d14ec){
        FN(0x4749f0,void,void)();refresh_menu();return true;
    }
    return false;
}
static int button_seat(uint8_t *button){
    auto c=*(uint8_t**)(button+0x110);
    for(int i=0;i<8;i++)if(crew[i].fielded){
        auto member=hosting?FN(0x428ae0,uint8_t*,int)(crew[i].id):projected_character(i);
        if(c==member)return crew[i].owner?crew[i].owner-1:4+i;
    }
    return -1;
}
static void swap_buttons(void *first,void *second){
    if(!shared()){FN(0x4b0350,void,void*,void*)(first,second);return;}
    if(!opened)return;
    auto a=(uint8_t*)first,b=(uint8_t*)second;
    int src=button_seat(a),dst=button_seat(b);
    if(dst==my_seat()&&src!=dst){std::swap(a,b);std::swap(src,dst);}
    if(src==my_seat()&&dst>=0){
        int from=*(int*)(a+4),to=*(int*)(b+4);
        if(from>=0&&from<3&&to>=0&&to<3)command(SwapGear,dst,from,to);
    }
}
static int focus(){
    int focused=FN(0x4051b0,int,void)();
    if(shared()&&!focused){if(!opened)open_menu(0x4b4640);return 1;}
    return focused;
}
static void popup(int layout){
    if(shared()){if(!background)open_menu(layout);return;}
    FN(0x48ae20,void,int)(layout);
}
static void update_world(){if(!shared()||!freeze()){
    FN(0x457500,void,void)();
    if(active&&hosting&&in_mission()&&!vote_showing()){rewind_hits::capture();step_motion(monotonic_us());}
}}
static bool install(){
    auto entry=(uintptr_t*)0x4d1404;
    if(*entry!=0x457500)return false;
    DWORD old;if(!VirtualProtect(entry,4,PAGE_READWRITE,&old))return false;
    *entry=(uintptr_t)update_world;
    DWORD tmp;VirtualProtect(entry,4,old,&tmp);return true;
}
}
