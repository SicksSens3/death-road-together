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
enum Tag:uint8_t {TagThing=1,TagChar=2,TagHeader=3,TagTile=4,TagStart=5,TagCycle=6};
// handler words (cleared on the guest)
static bool thing_handler(size_t w){size_t o=w*4;return o==0x8c||o==0x94||o==0x98||o==0x9c||o==0xa0;}
static bool tile_handler(size_t w){size_t o=w*4;return o==0xec||o==0xf0;}
static bool pet_ok(unsigned bank,unsigned body){return bank>=1&&bank<=2&&body<unsigned(FN(0x489bb0,int,int)(bank));}
static uint8_t *chars(){return *(uint8_t**)0x4d1424;}
static uint32_t *map_header(int k){return (uint32_t*)(Maps+k*MapBytes);}
static bool dims(const uint32_t *h,int &w,int &hh){w=int(h[2]);hh=int(h[3]);if(!h[1]||w<=0||hh<=0||w>MaxSide||hh>MaxSide||w*hh>65535){w=hh=0;return false;}return true;}

// ---- host ----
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
            uint8_t *r=room(N+fit*5);memcpy(r,head,N);r[N-1]=uint8_t(fit);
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
};
static Host host;
static void host_restart(){
    host.things.assign(ThingCount*ThingWords,0);host.characters.assign(CharCount*CharWords,0);
    host.headers.assign(MapCount*HeaderWords,0);host.tiles.assign(MapCount,{});
    host.cursor=0;host.started=false;
}
// unit order: things, characters, then each map (its header and its tiles as one unit per 64 tiles)
static void host_tick(uint32_t mission_epoch,bool running){
    if(!hosting||!running){host.epoch=0;return;}
    unsigned guests=0;for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)++guests;
    if(!guests){host.epoch=0;return;}
    if(host.epoch!=mission_epoch||guests>host.guests){host.epoch=mission_epoch;host_restart();}
    host.guests=guests;
    auto now=GetTickCount64();if(now-host.sent_at<50)return;
    // don't outrun the connection: wait while a guest has much still queued
    for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready){
        SteamNetConnectionRealTimeStatus_t st{};
        if(sockets->GetConnectionRealTimeStatus(p.connection,&st,0,nullptr)==k_EResultOK&&st.m_cbPendingReliable>48*1024)return;
    }
    host.sent_at=now;
    Writer out;out.epoch=host.epoch;
    if(!host.started){uint8_t *r=out.room(1);r[0]=TagStart;host.started=true;}
    const size_t budget=12*1024; // per 50 ms: ~240 KB/s at most, a few KB/s once copied
    uint8_t idx[256];uint32_t val[256];
    auto diff=[&](const uint32_t *now_,uint32_t *had,size_t n,size_t &count){
        count=0;for(size_t w=0;w<n;w++)if(now_[w]!=had[w]){idx[count]=uint8_t(w);val[count]=now_[w];had[w]=now_[w];++count;}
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
            if(count){uint8_t head[5]={TagThing,uint8_t(u),uint8_t(u>>8),0,0};out.words(head,idx,val,count,false);}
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
            diff(tiles+t*TileWords,&host.tiles[k][t*TileWords],TileWords,count);
            if(count){uint8_t head[6]={TagTile,uint8_t(k),uint8_t(t),uint8_t(t>>8),0,0};out.words(head,idx,val,count,false);}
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
        if(host.since)log_line(("world: sent "+std::to_string(host.bytes/1024/5)+" KB/s, cycle "+std::to_string(host.cycles)).c_str());
        host.since=now;host.bytes=0;
    }
}

// ---- guest ----
struct Guest {
    std::vector<uint32_t> things,characters,headers;std::vector<std::vector<uint32_t>> tiles;
    uint32_t epoch=0;bool started=false,ready=false,dirty=false;uint32_t packets=0;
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
        if(kind&&(kind>=32||!*(uint32_t*)(0x7ccd48+kind*12))){memset(dst,0,ThingBytes);continue;}
        memcpy(dst,src,ThingBytes);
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
// the guest's survivor: where it is (for the camera) and which map
static bool survivor(int id,float &x,float &y,int &map){
    if(id<=0||id>=ThingCount||!ready())return false;
    auto t=(uint8_t*)&guest.things[id*ThingWords];
    if(field(t,0)!=unsigned(id))return false;
    memcpy(&x,t+0x2c,4);memcpy(&y,t+0x30,4);map=t[4];
    return std::isfinite(x)&&std::isfinite(y)&&map<MapCount;
}
// the run is over (or we left): put the guest's own tables back
static void reset(){
    if(guest.wrote){
        memcpy((void*)Things,guest.own_things.data(),guest.own_things.size());
        if(auto ch=chars();ch&&guest.own_chars.size()==CharCount*CharBytes)memcpy(ch,guest.own_chars.data(),guest.own_chars.size());
    }
    guest=Guest{};host=Host{};
}
}
