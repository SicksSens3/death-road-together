// Included inside journal. No VM re-entry from a script notification.
namespace notes {
using namespace drnotes;
struct Hint { Key key; Kind source; };
static Hint hints[256];
static Key familiar[256];
struct Decision {
    Roster before;
    const RareSet *beforeRare[8];
    char title[40];
    Key lost;
};
static Decision decision;
static void clear(){
    for(auto &h:hints)h={};
    for(auto &k:familiar)k={};
    decision={};
}
static Roster roster(){
    int ids[8]{};
    memcpy(ids,(const void*)0x9e2250,4*sizeof(int));
    eval_local("dr-online-riders");
    for(int i=7;i>=4;--i)ids[i]=npcdlg::pop_forth_int();
    Roster r{};
    for(int i=0;i<8;i++){
        auto c=person(ids[i]);
        if(c&&c[15]==2&&*(int*)(c+320)>0)
            r.members[i]={ids[i],identity(c)};
    }
    return r;
}
static unsigned checks(int id){
    // Use the native combined checks, including effective attribute modifiers.
    char cmd[240];
    snprintf(cmd,sizeof(cmd),"cyoa{ %d #character dup paranoid? swap dup charming? swap dup oblivious? swap dup grating? swap dup ahole? swap angrystrong? }",id);
    eval_local(cmd);
    unsigned bits=0;
    for(int i=5;i>=0;--i)if(npcdlg::pop_forth_int())bits|=1u<<i;
    return bits;
}
static bool left(int id){
    char cmd[160];
    snprintf(cmd,sizeof(cmd),"%d #character .team_status@ dup TEAM_STATUS_GOOD_LEFT = swap TEAM_STATUS_BAD_LEFT = or",id);
    eval_local(cmd);
    return npcdlg::pop_forth_int()!=0;
}
static unsigned draw(unsigned n){
    // This must not advance the game's encounter, simulation or dice RNG.
    uint32_t x;
    do{
        if(BCryptGenRandom(nullptr,(PUCHAR)&x,sizeof(x),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
            return unsigned(GetTickCount64()%n);
    }while(x<(0u-n)%n);
    return x%n;
}
// Single-chunk pages outside a shared vote use the same replay path.
static void share_page(Page &p){
    auto &seq=eventvote::sequence;
    if(!++seq)++seq;
    p.id=p.result.id=seq;
    drjournal::Replay sender{};
    const uint32_t run=solo()?1u:run_serial;
    sender.begin(run,&p,1,0);
    drjournal::HistoryChunk part{};
    if(!sender.make(p,part)||part.size()!=part.length)return;
    drjournal::Reader reader{};
    if(!reader.accept(part,run))return;
    reader.merge(pages,count,index,opened&&tab==0);
    if(hosting)broadcast(Type::History,(const uint8_t*)&part,sizeof(part));
}
static void publish(Kind kind,Person who,const char *title,const char *name){
    Page p{};
    if(!compose(p,kind,who,title,name,draw))return;
    share_page(p);
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_OUTCOMES")){
        char line[96];snprintf(line,sizeof(line),"journal QA publish kind=%u id=%u traits=%u",
            unsigned(kind),p.id,who.traits);log_line(line);
        opened=true;tab=index=scroll=0;
    }
#endif
}
static const RareSet *identify(uint8_t *c){
    return rare_set(field(c,0xd0),field(c,0xd2),field(c,0xd4),field(c,0xd6),
                    (const char*)c+68,(const char*)c+108);
}
static void observe(Key k,const Roster &after){
    if(!k.id||decision.before.has(k)==after.has(k))return;
    auto c=person(k.id);
    if(!c||identity(c)!=k.seed||*(int*)(c+320)<=0)return;
    auto &h=hints[k.id];
    Kind source=h.key==k?h.source:Kind::None;
    if(h.key==k&&source==Kind::None&&after.has(k)&&!mission::active){
        eval_local("road?");
        if(npcdlg::pop_forth_int())source=Kind::Road;
    }
    Person who{field(c,0x96)!=0,field(c,0xd2)!=0,familiar[k.id]==k||source==Kind::Familiar,0};
    // Removal handlers may clear character-specific fields before returning.
    // Use the pre-choice identity for a departure, the final one for a join.
    if(after.has(k))who.named=identify(c);
    else for(int i=0;i<8;i++)
        if(decision.before.members[i]==k)who.named=decision.beforeRare[i];
    const bool departed=decision.before.has(k)&&c[15]!=2&&left(k.id);
    const auto kind=confirm(k,decision.before,after,who,source,true,c[15]==2,departed);
    h={};
    if(kind==Kind::None)return;
    if(who.familiar)familiar[k.id]=k;
    if(who.regular())who.traits=checks(k.id);
    char name[40];portable_text(name,sizeof(name),(const char*)c+28);
    publish(kind,who,decision.title,name);
}
}
static void candidate(int op,int id){
    using namespace notes;
    auto c=person(id);
    if(!c||c[15]==2||op<140||op>144)return;
    const Key key{id,identity(c)};
    if(*(int*)(c+320)<=0){
        // Only a rescue handler reporting its own dead subject is a failure.
        if(op==140&&decision.title[0])decision.lost=key;
        return;
    }
    // The generic acceptance handler can also finish a rescue. Keep the
    // explicit source, otherwise require the road state at confirmation.
    if(op==144&&hints[id].key==key)return;
    constexpr Kind source[]={Kind::Rescue,Kind::Road,Kind::Familiar,Kind::Hire,Kind::None};
    hints[id]={key,source[op-140]};
}
static void begin_outcome(const char *title){
    using namespace notes;
    decision={};
    if(!authority()||!in_shared_run||!party_active||town_session||run_ending||!title[0])return;
    portable_text(decision.title,sizeof(decision.title),title);
    decision.before=roster();
    for(int i=0;i<8;i++)
        if(auto c=person(decision.before.members[i].id))decision.beforeRare[i]=identify(c);
}
static void finish_outcome(){
    using namespace notes;
    if(!decision.title[0])return;
    if(authority()&&in_shared_run&&party_active&&!town_session&&!run_ending){
        auto after=roster();
        for(auto k:decision.before.members)observe(k,after);
        for(auto k:after.members)observe(k,after);
        const auto lost=decision.lost;
        if(auto c=person(lost.id)){
            if(failed(lost,{lost.id,identity(c)},*(int*)(c+320)>0,c[15]==2))
                publish(Kind::Failed,{},decision.title,"");
        }
    }
    decision={};
}
