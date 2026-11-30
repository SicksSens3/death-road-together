// The host's world in the guest's game (Death Road Together).
//
// The guest's game doesn't run the mission (no AI, no scripts, no map loader): it sits on our own screen
// (mission::guest_state). The host sends its real world into it, and the guest's game draws it with its
// own mission renderer (0x44bc20), camera on the guest's own survivor. So everything the game draws
// (lamps, items, signs, doors, bodies, decals) looks the same as on the host.
//
// What's sent, as word changes since the last send (reliable and in order, so changes are enough):
//   the THING table (0x9632e0, 600 x 0x304: people, zombies, items, props),
//   the characters (the table at [0x4d1424], 256 x 0x2e0: survivors' and NPCs' looks and gear),
//   the maps (0x86dbc0, 8 x 0x34 headers, and each map's tiles, 0x110 bytes each).
// The host walks them in order with a byte budget per send (a cursor carries on next time), so a full
// first copy takes a few seconds and then only changes go. A new mission or a new guest starts over.
//
// Safety: the guest never takes the host's code or pointers. Script handler fields are cleared (things:
// .fx .cyoa .events .action .user_word; tiles: .tile_cyoa .tile_events); a map's tileset pointer must be
// one of the game's own; a thing whose kind the game doesn't know is dropped; a character whose looks
// aren't valid in this game is blanked.
namespace world {
constexpr uintptr_t Things=0x9632e0;constexpr size_t ThingBytes=0x304,ThingWords=ThingBytes/4;constexpr int ThingCount=600;
constexpr size_t CharBytes=0x2e0,CharWords=CharBytes/4;constexpr int CharCount=255; // (255 is the renderers' scratch)
constexpr uintptr_t Maps=0x86dbc0;constexpr size_t MapBytes=0x34,HeaderWords=MapBytes/4;constexpr int MapCount=8;
constexpr size_t TileBytes=0x110,TileWords=TileBytes/4;constexpr int MaxSide=1024;
constexpr size_t DataBytes=660;
#pragma pack(push,1)
struct Packet {uint32_t epoch;uint16_t used;uint8_t flags,pad;uint8_t data[DataBytes];};
#pragma pack(pop)
static_assert(sizeof(Packet)==668);
enum Tag:uint8_t {TagThing=1,TagChar=2,TagHeader=3,TagTile=4,TagStart=5,TagCycle=6,TagParticle=7,TagText=8,TagKill=9,TagFade=10};
// the screen fades (arriving, leaving): two counters the world draw darkens by
constexpr uintptr_t FadeA=0x9d629c,FadeB=0x9d62a4;
// and the mission clock (0x9e20fc, the time of day) with the two flags its draw checks
constexpr uintptr_t Clock=0x9e20fc,ClockOffA=0xa1164c,ClockOffB=0x9d6394;
// Floating text (names, speech, item labels) is a particle (draw 0x44a520) whose +0xdc points into the
// game's text ring at 0x7ccd80 (8 KB, 0x44e030 copies each string in). The ring is at the same address in
// every game, so it's mirrored as is (8 chunks of 1 KB), before the particles that use it.
constexpr uintptr_t TextRing=0x7ccd80;constexpr size_t TextBytes=0x2000,TextChunkWords=256,TextChunks=TextBytes/4/TextChunkWords;
// Particles (sparks, flashes, blood drops): the ring of 1024 at 0x6e3de0, 0xe8 bytes each. The host sends
// each new one once (its nonzero words); the guest puts it in its own ring and runs the game's particle
// update (0x41f140) every frame, so it moves and fades like the host's. Its update (+0xd4) and draw
// (+0xd8) handlers are code: the guest takes only the game's own (every address the game stores there),
// and +0xb4/+0xd0 (other hooks) must be empty.
constexpr uintptr_t Ring=0x6e3de0;constexpr size_t PartBytes=0xe8,PartWords=PartBytes/4;constexpr int PartCount=1024;
static bool particle_update_ok(uint32_t v){
    static const uint32_t ok[]={0x41ed20,0x41eec0,0x4352d0,0x435350,0x435510,0x445620,0x4464b0,0x446e00,0x446e50,0x447310,
        0x4473b0,0x44fbe0,0x44fdd0,0x45a140,0x45a240,0x45a720,0x46cd30,0x4727a0,0x4983e0,0x4a03d0,0x4a0640,0x4a3690,
        0x4bb950,0x4bd2e0,0x4bd340,0x4bd3a0,0x4c06a0,0x4c07b0,0x4c0e80};
    for(auto a:ok)if(a==v)return true;return false;
}
static bool particle_draw_ok(uint32_t v){
    static const uint32_t ok[]={0,0x41eda0,0x41ede0,0x41f810,0x41f860,0x447fa0,0x44a180,0x44a2a0,0x44a410,0x44a470,0x44a520,
        0x45a000,0x45a110,0x45a5c0,0x45a5f0,0x45c750,0x47c510,0x4a0440,0x4a04e0,0x4c0780};
    for(auto a:ok)if(a==v)return true;return false;
}
// handler words (cleared on the guest)
static bool thing_handler(size_t w){size_t o=w*4;return o==0x8c||o==0x94||o==0x98||o==0x9c||o==0xa0;}
static bool tile_handler(size_t w){size_t o=w*4;return o==0xec||o==0xf0;}
static bool pet_ok(unsigned bank,unsigned body){return bank>=1&&bank<=2&&body<unsigned(FN(0x489bb0,int,int)(bank));}
static uint8_t *chars(){return *(uint8_t**)0x4d1424;}
static uint32_t *map_header(int k){return (uint32_t*)(Maps+k*MapBytes);}
static bool dims(const uint32_t *h,int &w,int &hh){w=int(h[2]);hh=int(h[3]);if(!h[1]||w<=0||hh<=0||w>MaxSide||hh>MaxSide||w*hh>65535){w=hh=0;return false;}return true;}

// ---- host ----
static std::map<uint64_t,std::pair<uint32_t,uint32_t>> particle_kinds; // (update<<32|draw) -> (count, words)
static uint64_t tag_bytes[16];static uint32_t thing_word_changes[ThingWords],tile_word_changes[TileWords]; // (the bandwidth log)
struct Writer {
    Packet p{};uint32_t epoch=0;size_t bytes=0;bool ok=true;
    void flush(){if(!p.used)return;p.epoch=epoch;broadcast(Type::World,(uint8_t*)&p,sizeof(p));bytes+=sizeof(p)+32;p=Packet{};}
    uint8_t *room(size_t n){if(p.used+n>DataBytes)flush();uint8_t *r=p.data+p.used;p.used=uint16_t(p.used+n);return r;}
    // a unit's changed words, split over packets as needed. head: the record header (tag first), with the
    // count as its last byte
    template<size_t N> void words(const uint8_t (&head)[N],const uint8_t *idx,const uint32_t *val,size_t n,bool full){
        size_t i=0;bool first=true;
        do{
            if(p.used+N+5>DataBytes)flush();
            size_t fit=std::min<size_t>(n-i,(DataBytes-p.used-N)/5);
            uint8_t *r=room(N+fit*5);memcpy(r,head,N);r[N-1]=uint8_t(fit);tag_bytes[head[0]&15]+=N+fit*5;
            if(first&&full)r[N-2]|=1; // (the flags byte sits just before the count)
            for(size_t k=0;k<fit;k++){r[N+k*5]=idx[i+k];memcpy(r+N+k*5+1,&val[i+k],4);}
            i+=fit;first=false;
        }while(i<n);
    }
};
struct Host {
    std::vector<uint32_t> things,characters;           // what the guests have
    std::vector<uint32_t> headers;std::vector<std::vector<uint32_t>> tiles;
    uint32_t epoch=0;size_t cursor=0;uint64_t sent_at=0;bool started=false;unsigned guests=0;
    uint64_t bytes=0,since=0;uint32_t cycles=0;
    uint32_t text[TextBytes/4];                       // the text ring as the guests have it
    uint64_t born[PartCount];
    // labels that follow a thing (update 0x446e50): the game makes a new one every frame for a standing
    // label ("2 / 2 INSIDE CAR"); only changes (or every 8 frames) go, and a label replaced by the next
    // one needs no kill (the guest's new one replaces it the same way)
    uint32_t frame_no=0;
    struct LabelSent{uint64_t key=0;uint32_t frame=0;} label_sent[600];
    uint16_t label_target[PartCount]{};bool label_sent_slot[PartCount]{};                         // each ring slot's (index, frame made): a new particle changes it
    std::vector<std::vector<uint32_t>> new_particles; // seen since the last send: slot, then its words
    std::vector<uint16_t> dead_particles;              // gone since the last send (killed early, e.g. a redrawn label)
};
static Host host;
static void code_probe();
static void host_restart(){
    host.things.assign(ThingCount*ThingWords,0);host.characters.assign(CharCount*CharWords,0);
    host.headers.assign(MapCount*HeaderWords,0);host.tiles.assign(MapCount,{});
    host.cursor=0;host.started=false;host.new_particles.clear();host.dead_particles.clear();memset(host.text,0,sizeof(host.text));
}
// host, every frame: the particles made since the last frame
static uint64_t label_key(const uint32_t *p){
    uint64_t h=1469598103934665603ull;auto mix=[&](uint32_t v){h=(h^v)*1099511628211ull;};
    mix(p[0xd8/4]);for(int w=0x84/4;w<=0x90/4;w++)mix(p[w]);mix(p[0x68/4]);
    uint32_t t=p[0xdc/4];
    if(t>=TextRing&&t<TextRing+TextBytes)for(auto c=(const uint8_t*)uintptr_t(t);*c&&c<(const uint8_t*)(TextRing+TextBytes);c++)mix(*c);
    return h;
}
static void host_particles(){
    if(!hosting||!host.epoch)return;
    ++host.frame_no;
    uint16_t died_label_slot[64];int died_labels=0;bool relabelled[600]{};
    for(int i=0;i<PartCount;i++){
        auto p=(const uint32_t*)(Ring+i*PartBytes);
        if(!p[0xd4/4]){
            if(host.born[i]){
                host.born[i]=0;
                if(host.label_target[i]){ // a label: decided below (replaced this frame, or really gone)
                    if(died_labels<64)died_label_slot[died_labels++]=uint16_t(i);
                    continue;
                }
                // born and gone before it was sent (a label redrawn every frame, a flash): it goes, but lives on
                // the guest only until about the next send (3 frames), so redrawn copies don't pile up
                bool unsent=false;
                for(auto &rec:host.new_particles)if(rec[0]==uint32_t(i)){uint32_t &ticks=rec[1+0xbc/4];if(ticks>3)ticks=3;unsent=true;break;}
                if(!unsent&&host.dead_particles.size()<2048)host.dead_particles.push_back(uint16_t(i));
            }
            continue;
        }
        uint64_t key=uint64_t(p[1])<<32|p[0];
        if(key==host.born[i])continue;
        host.born[i]=key;host.label_target[i]=0;host.label_sent_slot[i]=false;
        if(p[0xd4/4]==0x446e50&&p[0x10/4]&&p[0x10/4]<600){
            unsigned tg=p[0x10/4];host.label_target[i]=uint16_t(tg);relabelled[tg]=true;
            uint64_t lk=label_key(p);auto &ls=host.label_sent[tg];
            if(ls.key==lk&&host.frame_no-ls.frame<8)continue; // (the same label again: the guest's copy stands)
            ls={lk,host.frame_no};host.label_sent_slot[i]=true;
        }
        if(host.new_particles.size()>=512)continue; // (a flood: drop the rest)
        std::vector<uint32_t> rec(1+PartWords);rec[0]=uint32_t(i);memcpy(&rec[1],p,PartBytes);
        if(static const bool sl=getenv("DRTC_TEST_STRING_LOG")!=nullptr;sl){ // tests: particles that point at text
            for(size_t w=0;w<PartWords;w++){uint32_t v=p[w];if(v<0x10000||(v>=TextRing&&v<TextRing+TextBytes)||(v>=0x401000&&v<0x4d1000))continue;
                if(IsBadReadPtr((void*)uintptr_t(v),8))continue;auto c=(const char*)uintptr_t(v);int k=0;while(k<40&&c[k]>=32&&c[k]<127)++k;
                if(k>=4&&(c[k]==0||k==40)){char t[160];snprintf(t,sizeof(t),"string particle: draw 0x%x update 0x%x +0x%zx -> %08x '%.40s'",p[0xd8/4],p[0xd4/4],w*4,v,c);log_line(t);}}
        }
        if(static const bool tl=getenv("DRTC_TEST_TEXT_LOG")!=nullptr;tl&&p[0xd8/4]==0x44a520){
            static uint64_t at;if(GetTickCount64()-at>3000){at=GetTickCount64();
                char t[200];int n=snprintf(t,sizeof(t),"text out @%x:",p[0xdc/4]);
                for(auto c=(const uint8_t*)uintptr_t(p[0xdc/4]);*c&&n<190;c++)n+=snprintf(t+n,sizeof(t)-n," %02x",*c);log_line(t);}}
        host.new_particles.push_back(std::move(rec));
    }
    for(int k=0;k<died_labels;k++){
        uint16_t i=died_label_slot[k];unsigned tg=host.label_target[i];bool sent=host.label_sent_slot[i];
        host.label_target[i]=0;host.label_sent_slot[i]=false;
        if(relabelled[tg])continue; // (replaced by this frame's label)
        host.label_sent[tg]={};
        bool unsent=false;
        for(auto it=host.new_particles.begin();it!=host.new_particles.end();++it)if((*it)[0]==i){host.new_particles.erase(it);unsent=true;break;}
        if(sent&&!unsent&&host.dead_particles.size()<2048)host.dead_particles.push_back(i);
    }
}
// unit order: things, characters, then each map (its header and its tiles as one unit per 64 tiles)
static void host_tick(uint32_t mission_epoch,bool running){
    code_probe();
    if(!hosting||!running){host.epoch=0;return;}
    unsigned guests=0;for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)++guests;
    if(!guests){host.epoch=0;return;}
    if(host.epoch!=mission_epoch||guests>host.guests){host.epoch=mission_epoch;host_restart();}
    host.guests=guests;
    auto now=GetTickCount64();if(now-host.sent_at<33)return; // (30 a second)
    // don't outrun the connection: wait while a guest has much still queued
    for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready){
        SteamNetConnectionRealTimeStatus_t st{};
        if(sockets->GetConnectionRealTimeStatus(p.connection,&st,0,nullptr)==k_EResultOK&&st.m_cbPendingReliable>48*1024)return;
    }
    host.sent_at=now;
    Writer out;out.epoch=host.epoch;
    if(!host.started){uint8_t *r=out.room(1);r[0]=TagStart;host.started=true;}
    {uint8_t *r=out.room(29);r[0]=TagFade;memcpy(r+1,(void*)FadeA,4);memcpy(r+5,(void*)FadeB,4);
     memcpy(r+9,(void*)Clock,4);memcpy(r+13,(void*)ClockOffA,4);memcpy(r+17,(void*)ClockOffB,4);
     memcpy(r+21,(void*)0xa10340,8);} // (and the host's camera: a guest in the car sees what the host sees)
    // the particles that died (the guest ends them too: a label redrawn every frame would otherwise pile up)
    for(size_t k=0;k<host.dead_particles.size();){
        size_t left=DataBytes-out.p.used;if(left<4){out.flush();continue;}
        size_t n=std::min({host.dead_particles.size()-k,(left-2)/2,size_t(255)});
        uint8_t *r=out.room(2+n*2);r[0]=TagKill;r[1]=uint8_t(n);memcpy(r+2,&host.dead_particles[k],n*2);k+=n;
    }
    host.dead_particles.clear();
    // the text ring, then new particles (they're short-lived)
    for(size_t c=0;c<TextChunks;c++){
        uint8_t ti[TextChunkWords];uint32_t tv[TextChunkWords];size_t n=0;
        auto now_=(const uint32_t*)TextRing+c*TextChunkWords;uint32_t *had=host.text+c*TextChunkWords;
        for(size_t w=0;w<TextChunkWords;w++)if(now_[w]!=had[w]){ti[n]=uint8_t(w);tv[n]=now_[w];had[w]=now_[w];++n;}
        if(n){uint8_t head[4]={TagText,uint8_t(c),0,0};out.words(head,ti,tv,n,false);}
    }
    for(auto &rec:host.new_particles){
        uint8_t pi[PartWords];uint32_t pv[PartWords];size_t n=0;
        for(size_t w=0;w<PartWords;w++)if(rec[1+w]){pi[n]=uint8_t(w);pv[n]=rec[1+w];++n;}
        if(!n)continue;
        {auto &k=particle_kinds[uint64_t(rec[1+0xd4/4])<<32|rec[1+0xd8/4]];++k.first;k.second+=uint32_t(n);}
        uint8_t head[5]={TagParticle,uint8_t(rec[0]),uint8_t(rec[0]>>8),0,0};
        // one record each (the guest needs the whole particle at once)
        if(out.p.used+5+n*5>DataBytes)out.flush();
        out.words(head,pi,pv,n,false);
    }
    host.new_particles.clear();

    const size_t budget=8*1024; // per send (~30 a second): ~240 KB/s at most, a few KB/s once copied
    uint8_t idx[256];uint32_t val[256];
    auto diff=[&](const uint32_t *now_,uint32_t *had,size_t n,size_t &count,bool tile=false){
        count=0;for(size_t w=0;w<n;w++)if(now_[w]!=had[w]){
            if(tile&&w>=0x84/4&&w<0xb4/4)continue; // (a tile's +0x84..+0xb0: small decaying values for the AI, not drawn)
            if(!tile&&n==ThingWords&&w>=0x1f0/4&&w<0x200/4)continue; // (a thing's .targetpos/.destpos: the AI's, not drawn)
            idx[count]=uint8_t(w);val[count]=now_[w];had[w]=now_[w];++count;}
    };
    // map tile units: per map, ceil(tiles/64) units after its header
    int map_w[MapCount],map_h[MapCount];size_t map_units[MapCount],map_first[MapCount];size_t total=ThingCount+CharCount;
    int resized=-1;
    for(int k=0;k<MapCount;k++){
        dims(map_header(k),map_w[k],map_h[k]);size_t n=size_t(map_w[k])*map_h[k];
        if(host.tiles[k].size()!=n*TileWords){host.tiles[k].assign(n*TileWords,0);if(resized<0)resized=k;}
        map_first[k]=total;map_units[k]=1+(n+63)/64;total+=map_units[k];
    }
    // a map changed size: its header goes first (the guest sizes its copy), then all its tiles
    if(resized>=0){memset(&host.headers[resized*HeaderWords],0,MapBytes);host.cursor=map_first[resized];}
    if(host.cursor>=total)host.cursor=0;
    auto ch=chars();
    auto unit=[&](size_t u){
        size_t count;
        if(u<size_t(ThingCount)){
            auto now_=(const uint32_t*)(Things+u*ThingBytes);
            diff(now_,&host.things[u*ThingWords],ThingWords,count);
            if(count){for(size_t k=0;k<count;k++)++thing_word_changes[idx[k]];uint8_t head[5]={TagThing,uint8_t(u),uint8_t(u>>8),0,0};out.words(head,idx,val,count,false);}
            return;
        }
        if(u<size_t(ThingCount+CharCount)){
            int c=int(u-ThingCount);if(!ch)return;
            diff((const uint32_t*)(ch+c*CharBytes),&host.characters[c*CharWords],CharWords,count);
            if(count){uint8_t head[4]={TagChar,uint8_t(c),0,0};out.words(head,idx,val,count,false);}
            return;
        }
        int k=0;while(k+1<MapCount&&u>=map_first[k+1])++k;
        size_t v=u-map_first[k];auto h=map_header(k);
        if(v==0){
            if(memcmp(h,&host.headers[k*HeaderWords],MapBytes)){
                memcpy(&host.headers[k*HeaderWords],h,MapBytes);
                uint8_t *r=out.room(2+MapBytes);r[0]=TagHeader;r[1]=uint8_t(k);memcpy(r+2,h,MapBytes);
            }
            return;
        }
        size_t n=size_t(map_w[k])*map_h[k];auto tiles=(const uint32_t*)uintptr_t(h[1]);if(!tiles||!n)return;
        for(size_t t=(v-1)*64;t<std::min(n,v*64);t++){
            diff(tiles+t*TileWords,&host.tiles[k][t*TileWords],TileWords,count,true);
            if(count){for(size_t q=0;q<count;q++)++tile_word_changes[idx[q]];uint8_t head[6]={TagTile,uint8_t(k),uint8_t(t),uint8_t(t>>8),0,0};out.words(head,idx,val,count,false);}
        }
    };
    size_t visited=0;
    while(out.bytes+out.p.used<budget&&visited<total){
        size_t u=host.cursor;host.cursor=(host.cursor+1)%total;++visited;
        unit(u);
        if(host.cursor==0){uint8_t *r=out.room(5);r[0]=TagCycle;uint32_t c=++host.cycles;memcpy(r+1,&c,4);break;}
    }
    out.flush();
    host.bytes+=out.bytes;
    if(now-host.since>=5000){
        if(host.since){
            log_line(("world: sent "+std::to_string(host.bytes/1024/5)+" KB/s, cycle "+std::to_string(host.cycles)).c_str());
            char t[400];int n=snprintf(t,sizeof(t),"world bytes/s: things %llu chars %llu tiles %llu particles %llu text %llu; busiest thing words:",
                tag_bytes[TagThing]/5,tag_bytes[TagChar]/5,tag_bytes[TagTile]/5,tag_bytes[TagParticle]/5,tag_bytes[TagText]/5);
            for(int k=0;k<10;k++){size_t best=0;for(size_t w=1;w<ThingWords;w++)if(thing_word_changes[w]>thing_word_changes[best])best=w;
                if(!thing_word_changes[best])break;n+=snprintf(t+n,sizeof(t)-n," +0x%zx:%u",best*4,thing_word_changes[best]/5);thing_word_changes[best]=0;}
            log_line(t);
            n=snprintf(t,sizeof(t),"particle kinds/s:");
            for(auto &[key,v]:particle_kinds)if(v.first>=25&&n<380)n+=snprintf(t+n,sizeof(t)-n," %llx/%llx:%u(%uw)",key>>32,key&0xffffffff,v.first/5,v.second/v.first);
            particle_kinds.clear();log_line(t);
            n=snprintf(t,sizeof(t),"busiest tile words:");
            for(int k=0;k<8;k++){size_t best=0;for(size_t w=1;w<TileWords;w++)if(tile_word_changes[w]>tile_word_changes[best])best=w;
                if(!tile_word_changes[best])break;n+=snprintf(t+n,sizeof(t)-n," +0x%zx:%u",best*4,tile_word_changes[best]/5);tile_word_changes[best]=0;}
            log_line(t);
        }
        memset(tile_word_changes,0,sizeof(tile_word_changes));
        memset(tag_bytes,0,sizeof(tag_bytes));memset(thing_word_changes,0,sizeof(thing_word_changes));
        host.since=now;host.bytes=0;
    }
}

// tests (DRTC_TEST_CODE_PTRS=1, host): every (offset, value) in live particles and things that looks like
// an address in the game's code, logged once each, to build the guests' allow-lists
static void code_probe(){
    static const bool on=getenv("DRTC_TEST_CODE_PTRS")!=nullptr;if(!on||!hosting)return;
    static std::set<uint64_t> seen;
    auto look=[&](const char *what,const uint8_t *p,size_t n,int kind){
        for(size_t o=0;o<n;o+=4){uint32_t v;memcpy(&v,p+o,4);
            if(v>=0x401000&&v<0x4d1000){uint64_t key=uint64_t(kind)<<48|uint64_t(o)<<32|v;
                if(seen.insert(key).second){char t[96];snprintf(t,sizeof(t),"code ptr: %s +0x%zx = 0x%x",what,o,v);log_line(t);}}}
    };
    for(int i=0;i<1024;i++){auto p=(const uint8_t*)(0x6e3de0+i*0xe8);if(*(uint32_t*)(p+0xd4))look("particle",p,0xe8,1);}
    for(int i=1;i<ThingCount;i++){auto p=(const uint8_t*)(Things+i*ThingBytes);if(p[2])look("thing",p,ThingBytes,2);}
}

// ---- guest ----
struct Guest {
    std::vector<uint32_t> things,characters,headers;std::vector<std::vector<uint32_t>> tiles;
    uint32_t epoch=0;bool started=false,ready=false,dirty=false;uint32_t packets=0,particles=0;int32_t fade[2]{};int32_t clock[3]{};float host_camera[2]{};
    uint32_t label[600]{}; // each thing's current floating label (a particle address in our own ring)
    // smoothing: the world comes ~30 times a second, the screen draws 60; each thing glides from where it
    // was shown to where the newest update puts it, over the time between updates
    float from[600][3]{},to[600][3]{};uint64_t arrived=0,update_at=0;float interval=33.f; // (one TagFade leads every update)
    // the guest's own tables before we first wrote over them (put back when the run ends)
    std::vector<uint8_t> own_things,own_chars;bool wrote=false;
};
static Guest guest;
static void guest_clear(){
    guest.things.assign(ThingCount*ThingWords,0);guest.characters.assign(CharCount*CharWords,0);
    guest.headers.assign(MapCount*HeaderWords,0);guest.tiles.assign(MapCount,{});
    guest.started=guest.ready=false;guest.dirty=true;
}
static bool game_pointer(uint32_t v){return v>=0x4d1000&&v<0xa42000&&!(v&3);} // in the game's own image (data)
static bool receive(const drnet::Packet &pk){
    if(hosting)return false;
    Packet p;memcpy(&p,pk.body,sizeof(p));
    if(p.used>DataBytes||!p.epoch)return false;
    if(p.epoch!=guest.epoch){guest.epoch=p.epoch;guest_clear();}
    ++guest.packets;
    size_t i=0;const uint8_t *d=p.data;
    auto words=[&](uint32_t *dst,size_t n,size_t hdr,const uint8_t *head,bool(*handler)(size_t))->bool{
        size_t count=head[hdr-1];bool full=head[hdr-2]&1;
        if(i+hdr+count*5>p.used)return false;
        if(full)memset(dst,0,n*4);
        for(size_t k=0;k<count;k++){uint8_t w=d[i+hdr+k*5];if(w>=n)return false;if(!handler||!handler(w))memcpy(&dst[w],d+i+hdr+k*5+1,4);}
        i+=hdr+count*5;guest.dirty=true;return true;
    };
    while(i<p.used){
        uint8_t tag=d[i];
        if(tag==TagStart){guest_clear();guest.started=true;i+=1;continue;}
        if(tag==TagCycle){if(i+5>p.used)return false;if(guest.started&&!guest.ready){guest.ready=true;log_line("world: the host's world has arrived");}i+=5;continue;}
        if(tag==TagThing){
            if(i+5>p.used)return false;unsigned id=d[i+1]|d[i+2]<<8;if(id>=unsigned(ThingCount))return false;
            if(!words(&guest.things[id*ThingWords],ThingWords,5,d+i,thing_handler))return false;continue;
        }
        if(tag==TagChar){
            if(i+4>p.used)return false;unsigned c=d[i+1];if(c>=unsigned(CharCount))return false;
            if(!words(&guest.characters[c*CharWords],CharWords,4,d+i,nullptr))return false;continue;
        }
        if(tag==TagFade){
            if(i+29>p.used)return false;int32_t a,b;memcpy(&a,d+i+1,4);memcpy(&b,d+i+5,4);
            {float c[2];memcpy(c,d+i+21,8);if(std::isfinite(c[0])&&std::isfinite(c[1])&&std::fabs(c[0])<1e6f&&std::fabs(c[1])<1e6f){guest.host_camera[0]=c[0];guest.host_camera[1]=c[1];}}
            memcpy(&guest.clock[0],d+i+9,4);memcpy(&guest.clock[1],d+i+13,4);memcpy(&guest.clock[2],d+i+17,4);
            {auto now=GetTickCount64();if(guest.update_at){float gap=float(now-guest.update_at);guest.interval=std::clamp(guest.interval*.8f+gap*.2f,16.f,120.f);}guest.update_at=now;}
            guest.fade[0]=std::clamp(a,0,100000);guest.fade[1]=std::clamp(b,0,100000);i+=29;continue; // (clamped, never refused)
        }
        if(tag==TagKill){
            if(i+2>p.used)return false;size_t n=d[i+1];if(i+2+n*2>p.used)return false;
            for(size_t k=0;k<n;k++){uint16_t slot;memcpy(&slot,d+i+2+k*2,2);if(slot>=PartCount)return false;
                if(guest.ready)FN(0x41f0e0,void,void*)((void*)(Ring+slot*PartBytes));}
            i+=2+n*2;continue;
        }
        if(tag==TagText){
            if(i+4>p.used)return false;unsigned c=d[i+1];size_t count=d[i+3];
            if(c>=TextChunks||i+4+count*5>p.used)return false;
            auto dst=(uint32_t*)TextRing+c*TextChunkWords;
            for(size_t k=0;k<count;k++)memcpy(&dst[d[i+4+k*5]],d+i+4+k*5+1,4); // (word < 256 = the chunk)
            i+=4+count*5;continue;
        }
        if(tag==TagParticle){
            if(i+5>p.used)return false;unsigned slot=d[i+1]|d[i+2]<<8;size_t count=d[i+4];
            if(slot>=unsigned(PartCount)||i+5+count*5>p.used)return false;
            uint32_t rec[PartWords]{};
            for(size_t k=0;k<count;k++){uint8_t w=d[i+5+k*5];if(w>=PartWords)return false;memcpy(&rec[w],d+i+5+k*5+1,4);}
            i+=5+count*5;
            if(!particle_update_ok(rec[0xd4/4])||!particle_draw_ok(rec[0xd8/4])||rec[0xb4/4]||rec[0xd0/4]||
               (rec[0xd8/4]==0x44a520&&(rec[0xdc/4]<TextRing||rec[0xdc/4]>=TextRing+TextBytes))){
                static uint64_t said;if(GetTickCount64()-said>5000){said=GetTickCount64();
                    char t[96];snprintf(t,sizeof(t),"world: dropped a particle (handlers 0x%x 0x%x)",rec[0xd4/4],rec[0xd8/4]);log_line(t);}
                continue;
            }
            if(!guest.ready)continue;
            rec[0]=slot;rec[2]=0; // (its own slot; not drawn yet this frame)
            if(!*(uint32_t*)0x6e3dc8)FN(0x41ef40,void,void)(); // (the ring set up)
            memcpy((void*)(Ring+slot*PartBytes),rec,PartBytes);
            // a label that follows a thing (0x446e50): it's that thing's current one now (the thing's own
            // +0x88 is the host's, which would make the older labels on our side kill the newer)
            if(rec[0xd4/4]==0x446e50&&rec[0x10/4]&&rec[0x10/4]<600){
                uint32_t &cur=guest.label[rec[0x10/4]],now_=uint32_t(Ring+slot*PartBytes);
                if(cur&&cur!=now_&&*(uint32_t*)(cur+0xd4))FN(0x41f0e0,void,void*)((void*)uintptr_t(cur)); // (as the game does)
                cur=now_;
            }
            if(static const bool tl=getenv("DRTC_TEST_TEXT_LOG")!=nullptr;tl&&rec[0xd8/4]==0x44a520){
                static uint64_t at;if(GetTickCount64()-at>3000){at=GetTickCount64();
                    char t[200];int n=snprintf(t,sizeof(t),"text in @%x:",rec[0xdc/4]);
                    for(auto c=(const uint8_t*)uintptr_t(rec[0xdc/4]);*c&&n<190;c++)n+=snprintf(t+n,sizeof(t)-n," %02x",*c);log_line(t);}}
            ++guest.particles;
            continue;
        }
        if(tag==TagHeader){
            if(i+2+MapBytes>p.used)return false;unsigned k=d[i+1];if(k>=unsigned(MapCount))return false;
            uint32_t h[HeaderWords];memcpy(h,d+i+2,MapBytes);i+=2+MapBytes;
            if(h[0]&&!game_pointer(h[0]))return false;
            int w,hh;dims(h,w,hh);
            memcpy(&guest.headers[k*HeaderWords],h,MapBytes);guest.dirty=true;
            size_t n=size_t(w)*hh*TileWords;if(guest.tiles[k].size()!=n)guest.tiles[k].assign(n,0);
            continue;
        }
        if(tag==TagTile){
            if(i+6>p.used)return false;unsigned k=d[i+1],t=d[i+2]|d[i+3]<<8;if(k>=unsigned(MapCount))return false;
            if((t+1)*TileWords>guest.tiles[k].size()){ // (a tile of a map whose header changed: skip it)
                size_t count=d[i+5];if(i+6+count*5>p.used)return false;i+=6+count*5;continue;
            }
            if(!words(&guest.tiles[k][t*TileWords],TileWords,6,d+i,tile_handler))return false;continue;
        }
        return false;
    }
    return true;
}
static bool ready(){return !hosting&&guest.ready;}
// Guest, before drawing: the host's world over ours.
static void write(){
    if(!ready()||!guest.dirty)return;
    guest.dirty=false;
    // where each thing is shown now (the glide starts there)
    for(int id=0;id<ThingCount;id++)memcpy(guest.from[id],(const void*)(Things+id*ThingBytes+0x2c),12);
    guest.arrived=GetTickCount64();
    auto ch=chars();
    if(!guest.wrote){
        guest.own_things.assign((uint8_t*)Things,(uint8_t*)Things+ThingCount*ThingBytes);
        if(ch)guest.own_chars.assign(ch,ch+CharCount*CharBytes);
        guest.wrote=true;
    }
    for(int id=0;id<ThingCount;id++){
        auto dst=(uint32_t*)(Things+id*ThingBytes);const uint32_t *src=&guest.things[id*ThingWords];
        // a kind the game has a handler for (0x7ccd48: 12 bytes a kind), or a free slot
        unsigned kind=(src[0]>>16)&0xff;
        if(kind&&(kind>=32||!*(uint32_t*)(0x7ccd48+kind*12))){
            memset(dst,0,ThingBytes);
            static uint32_t said[32];if(kind<32&&!said[kind]++){char t[96];snprintf(t,sizeof(t),"world: a thing of kind %u isn't known here (dropped)",kind);log_line(t);}
            continue;
        }
        memcpy(dst,src,ThingBytes);
        memcpy(guest.to[id],(const void*)(Things+id*ThingBytes+0x2c),12);
        // new here, or a jump (a door, a respawn): no glide
        float dx=guest.to[id][0]-guest.from[id][0],dy=guest.to[id][1]-guest.from[id][1];
        if(!(dx*dx+dy*dy<48.f*48.f))memcpy(guest.from[id],guest.to[id],12);
        memcpy((void*)(Things+id*ThingBytes+0x2c),guest.from[id],12); // (shown from where it was)
    }
    if(ch)for(int c=0;c<CharCount;c++){
        auto dst=ch+c*CharBytes;memcpy(dst,&guest.characters[c*CharWords],CharBytes);
        if(field(dst,0x96)){if(!pet_ok(field(dst,0x96),field(dst,0xbc)))memset(dst,0,CharBytes);}
        else if(dst[0x1c]&&!engine_valid(describe(dst)))memset(dst,0,CharBytes);
    }
    for(int k=0;k<MapCount;k++){
        const uint32_t *h=&guest.headers[k*HeaderWords];int w,hh;
        if(!dims(h,w,hh)||guest.tiles[k].size()!=size_t(w)*hh*TileWords)continue;
        auto ours=map_header(k);
        if(!ours[1]||int(ours[2])!=w||int(ours[3])!=hh){
            int before=FN(0x47d2e0,int,int)(k);int r=FN(0x47d380,int,int,int)(w,hh);FN(0x47d2e0,int,int)(before);
            char t[96];snprintf(t,sizeof(t),"world: map %d sized %dx%d (%d)",k,w,hh,r);log_line(t);
            if(r!=1||!ours[1]||int(ours[2])!=w||int(ours[3])!=hh)continue;
        }
        memcpy((void*)uintptr_t(ours[1]),guest.tiles[k].data(),guest.tiles[k].size()*4);
        for(size_t x=0;x<HeaderWords;x++)if(x!=1)ours[x]=h[x];
    }
}
// Guest, every frame before drawing: each thing part of the way along its glide
static void smooth(){
    static const bool off=getenv("DRTC_TEST_NO_SMOOTH")!=nullptr; // tests: compare without it
    if(!ready()||!guest.arrived)return;
    float t=off?1.f:std::min(1.f,float(GetTickCount64()-guest.arrived)/guest.interval);
    for(int id=1;id<ThingCount;id++){
        auto pos=(float*)(Things+id*ThingBytes+0x2c);
        if(*(uint16_t*)(Things+id*ThingBytes)!=id)continue;
        for(int k=0;k<3;k++)pos[k]=guest.from[id][k]+(guest.to[id][k]-guest.from[id][k])*t;
    }
}
// Guest, before drawing: the host's screen fade
static void fade(){*(int32_t*)FadeA=guest.fade[0];*(int32_t*)FadeB=guest.fade[1];
    *(int32_t*)Clock=guest.clock[0];*(int32_t*)ClockOffA=guest.clock[1];*(int32_t*)ClockOffB=guest.clock[2];}
// Guest, once a frame: the particles move on (the game's own update)
static void particles_frame(){
    if(!ready())return;
    for(int id=1;id<ThingCount;id++){
        auto t=(uint32_t*)(Things+id*ThingBytes);uint32_t l=guest.label[id];
        if(l&&!*(uint32_t*)(l+0xd4))l=guest.label[id]=0; // (it ended)
        t[0x88/4]=l;
    }
    FN(0x41f140,void,void)();
    if(static const bool tl=getenv("DRTC_TEST_TEXT_LOG")!=nullptr;tl){ // tests: the live text particles
        static uint64_t at;if(GetTickCount64()-at>1000){at=GetTickCount64();
            char t[600];int n=snprintf(t,sizeof(t),"texts:");
            for(int i=0;i<PartCount&&n<520;i++){auto r=(const uint32_t*)(Ring+i*PartBytes);
                if(!r[0xd4/4]||r[0xd8/4]!=0x44a520)continue;
                unsigned tg=r[0x10/4];uint32_t cur=tg&&tg<600?((uint32_t*)(Things+tg*ThingBytes))[0x88/4]:0;
                n+=snprintf(t+n,sizeof(t)-n," [%d t%d tg%u %s '%.24s']",i,int(r[0xbc/4]),tg,cur==uint32_t(Ring+i*PartBytes)?"cur":"-",
                    r[0xdc/4]>=TextRing&&r[0xdc/4]<TextRing+TextBytes?(const char*)uintptr_t(r[0xdc/4]):"?");}
            log_line(t);}}
}
// the guest's survivor: where it is (for the camera) and which map
static bool survivor(int id,float &x,float &y,int &map){
    if(id<=0||id>=ThingCount||!ready())return false;
    auto t=(uint8_t*)&guest.things[id*ThingWords];
    if(field(t,0)!=unsigned(id))return false;
    memcpy(&x,t+0x2c,4);memcpy(&y,t+0x30,4);map=t[4];
    // inside a vehicle (.inside_id): its map byte goes stale, the vehicle's is the real one (the camera stays
    // on the survivor's own place, as on the host); a place of 0,0 is the vehicle's too
    if(unsigned v=field(t,0x54);v&&v<unsigned(ThingCount)){
        auto car=(uint8_t*)&guest.things[v*ThingWords];
        if(field(car,0)==v){map=car[4];if(x==0&&y==0){memcpy(&x,car+0x2c,4);memcpy(&y,car+0x30,4);}}
    }
    return std::isfinite(x)&&std::isfinite(y)&&map<MapCount;
}
// the run is over (or we left): put the guest's own tables back
static void reset(){
    if(guest.wrote){
        memcpy((void*)Things,guest.own_things.data(),guest.own_things.size());
        if(auto ch=chars();ch&&guest.own_chars.size()==CharCount*CharBytes)memcpy(ch,guest.own_chars.data(),guest.own_chars.size());
    }
    if(guest.particles)FN(0x41ef40,void,void)(); // (our particles out of the guest's ring)
    guest=Guest{};host=Host{};
}
}
