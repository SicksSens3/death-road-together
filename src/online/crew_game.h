// Included in the mission namespace. Road position, player seat and native
// character ID can each change independently during a campaign.
static Character crew_look(const CrewEntry &entry){
    Character look{};memcpy(&look,entry.look,sizeof(entry.look));return look;
}
static uint8_t *crew_body(int id){
    if(id<=0||id>255)return nullptr;
    auto c=FN(0x428ae0,uint8_t*,int)(id);
    int n=field(c,4);
    if(!n||n>Capacity)return nullptr;
    auto t=thing(n);
    return field(t,0)==n&&t[2]==1&&*(int*)(t+0x148)==id?t:nullptr;
}
static CrewEntry read_crew(int slot){
    CrewEntry entry{};entry.slot=uint8_t(slot);
    int id=road_team[slot];
    if(id<=0||id>255)return entry;
    auto c=FN(0x428ae0,uint8_t*,int)(id);
    if(c[15]!=2||*(int*)(c+320)<=0)return entry;
    Character look{};
    if(field(c,0x96)){
        const unsigned bank=field(c,0x96),bodies=pet_bank_bodies(bank);
        if(!bodies)return entry;
        const unsigned body=field(c,0xbc)%bodies;
        if(body>255)return entry;
        entry.pet=uint8_t(bank);entry.pet_body=uint8_t(body);
        portable_text(look.name,sizeof(look.name),(const char*)c+28);
    }else look=describe_world(c);
    if(!look.name[0]||!engine_valid(look))return entry;
    memcpy(entry.look,&look,sizeof(entry.look));
    entry.revision=active?panel::view.revision:0;
    entry.id=uint8_t(id);entry.fielded=active&&crew_body(id)&&c[16]==1;
    for(int i=0;i<4;i++)if(seats[i].id&&character[i]==id)entry.owner=i+1;
    entry.health=uint8_t(std::clamp(*(int*)(c+320),0,255));
    auto fallback=*(int*)(c+680);
    if(fallback>0&&valid_default_action(unsigned(fallback),weapon_limit))entry.default_action=uint16_t(fallback);
    entry.slots=uint8_t(std::clamp(FN(0x429b50,int,void*)(c),0,3));
    for(int i=0;i<13;i++)entry.stats[i]=int8_t(std::clamp(int(((int8_t*)c)[457+i]),-32,63));
    for(int i=0;i<8;i++)entry.carried[i]=uint16_t(std::clamp(((int*)(c+0x288))[i],0,65535));
    for(int i=0;i<entry.slots;i++){
        int weapon=FN(0x429b80,int,void*,int)(c,i);
        if(weapon>0&&weapon<weapon_limit&&weapon<=1025)entry.weapons[i]=uint16_t(weapon);
        entry.stacks[i]=uint16_t(std::clamp(*(int*)(c+688+12*i),0,999));
        if(*(int*)(c+696+12*i))entry.bound|=1<<i;
    }
    return entry;
}
#ifdef DRTC_ROAD_BENCH
// Observe changes on the host and after validation on guests. Use only
// run-local numeric slots, without printing names or appearance data.
static void trace_car_crew(const CrewEntry &v){
    static const bool enabled=getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CAR_ROSTER");
    if(!enabled||v.slot>=8)return;
    static CrewEntry last[8];
    static bool seen[8];
    if(seen[v.slot]&&!memcmp(&v,&last[v.slot],sizeof(v)))return;
    seen[v.slot]=true;last[v.slot]=v;
    char msg[160];
    snprintf(msg,sizeof(msg),"test: car roster %u %u %u %u %u %u %u %u %u %u %u %u",
             unsigned(v.slot),unsigned(v.id),unsigned(v.owner),unsigned(v.fielded),unsigned(v.health),
             unsigned(v.slots),unsigned(v.weapons[0]),unsigned(v.weapons[1]),unsigned(v.weapons[2]),
             unsigned(v.stacks[0]),unsigned(v.stacks[1]),unsigned(v.stacks[2]));
    log_line(msg);
    if(v.fielded){snprintf(msg,sizeof(msg),"test: gear default %u %u",unsigned(v.id),unsigned(v.default_action));log_line(msg);}
}
#endif
static void publish_crew(){
    uint64_t now=GetTickCount64();if(now<next_crew)return;
    next_crew=now+100;
    for(int i=0;i<8;i++){
        crew[i]=read_crew(i);
#ifdef DRTC_ROAD_BENCH
        trace_car_crew(crew[i]);
#endif
        for(auto &p:peers){
            if(p.session.phase!=drnet::Phase::Ready||!memcmp(&p.last_crew[i],&crew[i],sizeof(CrewEntry)))continue;
            if(send_packet(p,Type::CrewEntry,&crew[i],sizeof(CrewEntry)))p.last_crew[i]=crew[i];
            else close_connection(p,"Roster send failed");
        }
    }
}
static bool receive_crew(const CrewEntry &v){
    if(v.slot>=8||v.owner>4||v.fielded>1||v.slots>3||v.bound>7||
       !valid_default_action(v.default_action,weapon_limit))return false;
    if(!v.id){
        CrewEntry empty{};empty.slot=v.slot;
        if(memcmp(&empty,&v,sizeof(v)))return false;
    }else{
        auto look=crew_look(v);
        if(!look.name[0]||!engine_valid(look)||!v.health||(v.pet?!pet_valid(v.pet,v.pet_body):v.pet_body!=0))return false;
        for(auto w:v.weapons)if(w&&(w>=weapon_limit||w>1025))return false;
        for(auto s:v.stats)if(s< -32||s>63)return false;
        for(auto n:v.stacks)if(n>999)return false;
    }
    road_names_dirty |= crew[v.slot].id!=v.id||memcmp(crew[v.slot].look,v.look,40)!=0;
#ifdef DRTC_ROAD_BENCH
    trace_car_crew(v);
#endif
    crew[v.slot]=v;crew_dirty=true;return true;
}
