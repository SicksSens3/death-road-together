#pragma once
#include "tile_art.h"
#include "mission_wire.h"
#include "light_grid.h"
#include <vector>
#include <unordered_map>

namespace drmission {
// Protocol 27 location terrain (option A). The host streams the static terrain of every room that exists
// in the current location to each guest: a per-room dictionary of distinct cells followed by row-major
// runs of dictionary indices. It travels on its own reliable stream on the lowest-priority lane, so it never
// delays scenes or motion. Records are fixed-size game records; nothing else crosses this path.
//
// A guest keeps the rooms of the current location only (mission epoch). The cache never decides what is
// shown on its own: when the host publishes a new room for the guest it attaches the exact window
// (left, top) and a digest of that window to PlayerMotion, and the guest draws its cached window only when
// it produces the same digest. Committed scenes are written back, so rooms the guest has seen stay current.
constexpr int TerrainDictBatch=12,TerrainRunBatch=160,TerrainRooms=200,TerrainLinkCap=32;
constexpr uint32_t TerrainRoomTiles=512u*512u;
constexpr size_t TerrainCacheTiles=size_t(4)<<20;        // whole-location cap: 8 MB of indices
#pragma pack(push,1)
// solid: what the watched survivor meets in the tile (_is_pos_solid_for at its centre), as the scene grid carries it
// since Protocol 27.
struct TerrainCell { uint16_t sprite[5]; uint8_t solid; drtile::Art art{}; };
struct TerrainHead { uint32_t epoch; uint8_t room; uint16_t width,height,cells; uint32_t runs,digest; };
struct TerrainDict { uint32_t epoch; uint8_t room; uint16_t first; uint8_t count; TerrainCell cells[TerrainDictBatch]; };
struct TerrainRun { uint16_t cell; uint8_t length; };
struct TerrainRuns { uint32_t epoch; uint8_t room; uint32_t first; uint8_t count; TerrainRun runs[TerrainRunBatch]; };
struct TerrainLink {
    uint16_t column,row,entry_column,entry_row;
    uint8_t destination,facing,resolved;
};
struct TerrainLinks {
    uint32_t epoch;
    uint8_t room,count;
    uint32_t digest;
    TerrainLink entries[TerrainLinkCap];
};
#pragma pack(pop)
static_assert(sizeof(TerrainLink)==11 && sizeof(TerrainLinks)==362);
static_assert(sizeof(TerrainCell)==53 && sizeof(TerrainHead)==19 && sizeof(TerrainDict)==644 && sizeof(TerrainRuns)==490);
inline bool operator==(const TerrainCell &a,const TerrainCell &b){return !memcmp(&a,&b,sizeof(a));}
struct TerrainCellHash { size_t operator()(const TerrainCell &c)const{
    uint64_t h=1469598103934665603ull;const uint8_t *p=(const uint8_t*)&c;
    for(size_t i=0;i<sizeof(c);++i){h^=p[i];h*=1099511628211ull;}
    return size_t(h);
}};
struct Fnv { uint64_t h=1469598103934665603ull;
    void bytes(const void *d,size_t n){const uint8_t *p=(const uint8_t*)d;for(size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ull;}}
    template<class T>void value(const T &v){bytes(&v,sizeof(v));}
    uint32_t result()const{return uint32_t(h^(h>>32));}
};
inline uint32_t terrain_links_digest(const TerrainLinks &links){
    if(links.count>TerrainLinkCap)return 0;
    Fnv f;f.value(links.epoch);f.value(links.room);f.value(links.count);
    f.bytes(links.entries,size_t(links.count)*sizeof(TerrainLink));
    const auto digest=f.result();
    return digest?digest:1;
}
// Digest of a room's whole terrain, over width, height and every cell in row-major order.
inline uint32_t room_digest(uint16_t width,uint16_t height,const TerrainCell *cells){
    Fnv f;f.value(width);f.value(height);f.bytes(cells,size_t(width)*height*sizeof(TerrainCell));return f.result();
}
// Digest of a published window exactly as the scene carries it: room, size, origin, sprites and solid bits.
// Cells outside the room are zero on both sides.
inline uint32_t window_digest(uint8_t room,uint16_t columns,uint16_t rows,int16_t left,int16_t top,const TileRow tiles[Rows]){
    Fnv f;f.value(room);f.value(columns);f.value(rows);f.value(left);f.value(top);
    for(int y=0;y<Rows;++y){f.bytes(tiles[y].sprite,sizeof(tiles[y].sprite));f.value(tiles[y].solid);}
    return f.result();
}
// Host side: a room's cells as dictionary + runs.
struct TerrainEncoded { TerrainHead head{}; std::vector<TerrainCell> dict; std::vector<TerrainRun> runs; };
inline bool encode_terrain(uint32_t epoch,uint8_t room,uint16_t width,uint16_t height,const std::vector<TerrainCell> &cells,
                           TerrainEncoded &out){
    out={};
    if(!epoch||room>=TerrainRooms||!width||!height||width>512||height>512||cells.size()!=size_t(width)*height)return false;
    std::unordered_map<TerrainCell,uint16_t,TerrainCellHash> index;
    for(size_t i=0;i<cells.size();++i){
        auto it=index.find(cells[i]);uint16_t k;
        if(it==index.end()){
            if(out.dict.size()>=0xffff)return false;
            k=uint16_t(out.dict.size());index.emplace(cells[i],k);out.dict.push_back(cells[i]);
        }else k=it->second;
        if(!out.runs.empty()&&out.runs.back().cell==k&&out.runs.back().length<255)++out.runs.back().length;
        else out.runs.push_back({k,1});
    }
    out.head={epoch,room,width,height,uint16_t(out.dict.size()),uint32_t(out.runs.size()),room_digest(width,height,cells.data())};
    return true;
}
// Host side, per guest: rooms still to send and the room being sent.
// Keep the exact low-lane snapshot for each seat until its location ends. A
// scene carries an art edit only when that tile's effective presentation changes.
struct ArtHistory {
    uint16_t width=0,height=0;
    unsigned cursor=0;
    std::vector<uint16_t> index;
    std::vector<drtile::Art> palette;
    std::unordered_map<unsigned,drtile::Art> changed;
    void start(const TerrainEncoded& e){
        *this={};width=e.head.width;height=e.head.height;
        index.reserve(size_t(width)*height);palette.reserve(e.dict.size());
        for(const auto& c:e.dict)palette.push_back(c.art);
        for(auto& run:e.runs)index.insert(index.end(),run.length,run.cell);
    }
    bool ready(int w,int h)const{return width==w && height==h && index.size()==size_t(w)*h;}
    bool differs(unsigned key,const drtile::Art& art)const{
        const auto i=changed.find(key);
        const auto& prior=i==changed.end()?palette[index[key]]:i->second;
        return memcmp(&prior,&art,sizeof(art))!=0;
    }
    void saved(unsigned key,const drtile::Art& art){
        if(!memcmp(&palette[index[key]],&art,sizeof(art)))changed.erase(key);
        else changed[key]=art;
    }
};
struct TerrainOut {
    ArtHistory history[TerrainRooms];
    size_t history_tiles=0;
    uint32_t epoch=0;
    uint8_t queued[TerrainRooms]{},sent_rooms[TerrainRooms]{};
    uint32_t sent_links[TerrainRooms]{};
    int room=-1;
    TerrainEncoded enc{};
    size_t next_dict=0,next_run=0;
    bool head_sent=false;
    uint8_t lights_sent[TerrainRooms]{},signs_sent[TerrainRooms]{};
    uint32_t light_geometry[TerrainRooms]{};
    int light_room=-1;
    uint32_t light_first=0,light_digest=0;
    uint8_t light_exit_edges=0;
    drlight::RoomTint last_tint{};
    // Send the initial palette after the validated terrain head, before the
    // door links that let a guest predict a crossing. No extra lane.
    int pending_palette=-1;
    void finish_palette(const drlight::RoomTint& sent){
        if(sent.epoch==epoch&&sent.room==pending_palette)pending_palette=-1;
    }
    std::vector<drlight::StaticCell> static_cells;
    int sign_room=-1;
    size_t sign_next=0;
    std::vector<drtile::Sign> sign_list;
    // Scripts can restyle a sign while its room is shown (disco-51 cycles the border): the digest of each room's
    // list as last collected for sending, rechecked for the watched room every SignRecheckFrames.
    uint32_t sign_digest[TerrainRooms]{};
    uint32_t sign_checked=0;
    void reset(uint32_t e){*this=TerrainOut{};epoch=e;}
};
struct TerrainRoom {
    uint32_t digest=0,expect_runs=0,got_runs=0,filled=0;
    uint16_t width=0,height=0,expect_cells=0;
    bool complete=false,loading=false,has_debris=false;
    TerrainLinks links{};
    drlight::Room lights;
    drlight::RoomTint tint{};
    std::vector<drtile::Sign> signs,sign_pending; // signs: the last complete list; sign_pending: the one arriving
    std::vector<TerrainCell> dict;
    std::vector<uint16_t> index;
    std::unordered_map<TerrainCell,uint16_t,TerrainCellHash> lookup; // built on first write-back
    const TerrainCell *cell(int x,int y)const{
        if(!complete||x<0||y<0||x>=width||y>=height)return nullptr;
        return &dict[index[size_t(y)*width+x]];
    }
};
// The low-priority terrain stream can arrive on either side of the
// first visible scene. One palette may precede its terrain head. It
// never establishes a location, populates geometry or authorizes a door.
struct ArrivalLight {
    TerrainRoom room;
    uint64_t until=0;
    void remember(const drlight::RoomTint &v,uint64_t now){
        if(!drlight::valid(v))return;
        room.tint=v;until=now+750;
    }
    const TerrainRoom* match(const Frame& h,uint64_t now)const{
        return h.number&&h.epoch&&h.epoch==room.tint.epoch&&h.room==room.tint.room&&now<until
            ?&room:nullptr;
    }
};
// The host pauses terrain delivery during reconnect. Keep only the last
// validated lighting for drawing until the replacement room tint arrives.
// Never put old terrain, actors or sequence counters into the new receiver.
struct RecoveryLighting {
    TerrainRoom room;
    drlight::Snapshot grid;
    drlight::Emitters sources{};
    uint64_t until=0;
    uint8_t seat=0;
    void capture(const Frame& h,const TerrainRoom& prior,const drlight::Snapshot& snap,
                 const drlight::Emitters& lights,const drlight::LiveActivity& activity,uint64_t now){
        *this={};
        if(!h.number||!h.epoch||!prior.complete||prior.width!=h.room_columns||prior.height!=h.room_rows||
           prior.tint.epoch!=h.epoch||prior.tint.room!=h.room||!drlight::valid(prior.tint))return;
        room.width=prior.width;room.height=prior.height;room.tint=prior.tint;
        if(prior.lights.ready)room.lights=prior.lights;
        if(activity.grid(now)&&snap.head.epoch==h.epoch&&snap.head.room==h.room)grid=snap;
        if(activity.emitters(now)&&lights.epoch==h.epoch&&lights.room==h.room)sources=lights;
        seat=h.seat;until=now+10000;
    }
    bool use(const Frame& h,bool fresh,uint64_t now){
        if(!until)return false;
        if(fresh||now>=until||!h.number||h.epoch!=room.tint.epoch||h.room!=room.tint.room||
           h.room_columns!=room.width||h.room_rows!=room.height||h.seat!=seat){
            *this={};return false;
        }
        return true;
    }
};

struct TerrainCache {
    uint32_t epoch=0;
    size_t tiles=0;
    unsigned completed=0;
    TerrainRoom rooms[TerrainRooms];
    void reset(uint32_t e){for(auto &r:rooms)r=TerrainRoom{};epoch=e;tiles=0;completed=0;}
    bool set_tint(const drlight::RoomTint& tint){
        if(!drlight::valid(tint))return false;
        // Lighting is independent of the sprite dictionary. An accepted
        // head establishes room identity. This does not make tiles ready.
        if(tint.epoch==epoch&&(ready(tint.room)||rooms[tint.room].loading))
            rooms[tint.room].tint=tint;
        return true;
    }
    // A room's signs follow its terrain on the same ordered stream. Index 0 restarts the room's list; a sign
    // out of sequence, out of order or outside the room is dropped (and so are the rest of that list).
    bool set_sign(const drtile::Sign& s){
        if(!drtile::valid(s)||s.room>=TerrainRooms)return false;
        if(s.epoch!=epoch || !ready(s.room))return true;
        // A list builds aside and replaces the shown one only when complete, so a resent (restyled) list never
        // leaves the room's signs half drawn.
        auto& room=rooms[s.room];auto& list=room.sign_pending;
        if(!s.index)list.clear();
        else if(list.size()!=s.index || list.front().count!=s.count || drtile::sign_key(s)<=drtile::sign_key(list.back()))return true;
        if(s.x>=room.width||s.y>=room.height)return true;
        list.push_back(s);
        if(list.size()==s.count){room.signs.swap(list);list.clear();}
        return true;
    }
    bool ready(uint8_t room)const{return room<TerrainRooms&&rooms[room].complete;}
    // A record for an older epoch is dropped harmlessly; a newer epoch starts a new location.
    bool head(const TerrainHead &h){
        if(!h.epoch||h.room>=TerrainRooms||!h.width||!h.height||h.width>512||h.height>512)return false;
        const uint32_t area=uint32_t(h.width)*h.height;
        if(!h.cells||h.cells>area||!h.runs||h.runs>area)return false;
        if(h.epoch<epoch)return true;
        if(h.epoch!=epoch)reset(h.epoch);
        auto &r=rooms[h.room];
        if(r.complete)--completed;
        tiles-=r.index.size();
        r=TerrainRoom{};
        // Keep dimensions for link validation even when the room exceeds the terrain budget.
        r.width=h.width;r.height=h.height;
        if(tiles+area>TerrainCacheTiles)return true;
        r.expect_cells=h.cells;r.expect_runs=h.runs;r.digest=h.digest;r.loading=true;
        r.dict.reserve(h.cells);r.index.assign(area,0);tiles+=area;
        return true;
    }
    bool dict(const TerrainDict &d,int sprites){
        if(!d.epoch||d.room>=TerrainRooms||!d.count||d.count>TerrainDictBatch)return false;
        for(unsigned i=0;i<d.count;++i){
            const auto &c=d.cells[i];
            if(c.solid>1 || !drtile::valid(c.art,unsigned(sprites)))return false;
            for(auto s:c.sprite)if(s>=unsigned(sprites))return false;
        }
        for(unsigned i=d.count;i<TerrainDictBatch;++i){static const TerrainCell zero{};if(!(d.cells[i]==zero))return false;}
        if(d.epoch!=epoch)return true;                            // another location's record: dropped
        auto &r=rooms[d.room];
        if(!r.loading)return true;                                 // skipped room (cap) or superseded
        if(d.first!=r.dict.size()||r.dict.size()+d.count>r.expect_cells||r.got_runs)return false;
        for(unsigned i=0;i<d.count;++i)for(auto &b:d.cells[i].art.debris)r.has_debris|=b.sprite!=0;
        r.dict.insert(r.dict.end(),d.cells,d.cells+d.count);
        return true;
    }
    bool runs(const TerrainRuns &u){
        if(!u.epoch||u.room>=TerrainRooms||!u.count||u.count>TerrainRunBatch)return false;
        for(unsigned i=0;i<u.count;++i)if(!u.runs[i].length)return false;
        for(unsigned i=u.count;i<TerrainRunBatch;++i)if(u.runs[i].cell||u.runs[i].length)return false;
        if(u.epoch!=epoch)return true;
        auto &r=rooms[u.room];
        if(!r.loading)return true;
        if(r.dict.size()!=r.expect_cells||u.first!=r.got_runs||r.got_runs+u.count>r.expect_runs)return false;
        const uint32_t area=uint32_t(r.width)*r.height;
        for(unsigned i=0;i<u.count;++i){
            const auto &run=u.runs[i];
            if(run.cell>=r.dict.size()||r.filled+run.length>area)return false;
            std::fill(r.index.begin()+r.filled,r.index.begin()+r.filled+run.length,run.cell);
            r.filled+=run.length;
        }
        r.got_runs+=u.count;
        if(r.got_runs<r.expect_runs)return true;
        if(r.filled!=area)return false;
        std::vector<TerrainCell> cells(area);
        for(uint32_t i=0;i<area;++i)cells[i]=r.dict[r.index[i]];
        if(room_digest(r.width,r.height,cells.data())!=r.digest)return false;
        r.loading=false;r.complete=true;++completed;
        return true;
    }
    bool accept_links(const TerrainLinks &links){
        if(!links.epoch||links.room>=TerrainRooms||links.count>TerrainLinkCap)return false;
        // Stream 2 authenticates the sender. An out-of-location record must not touch this cache.
        if(links.epoch!=epoch)return true;
        auto &source=rooms[links.room];
        if(!source.width || !source.height)return false;
        uint32_t key=0;
        for(unsigned i=0;i<links.count;++i){
            const auto &link=links.entries[i];
            if(link.resolved!=1||link.facing>3||link.destination>=TerrainRooms||link.destination==links.room)return false;
            if(link.column>=source.width||link.row>=source.height)return false;
            const auto &dest=rooms[link.destination];
            if(!dest.width||!dest.height||(!link.entry_column&&!link.entry_row)||link.entry_column>=dest.width||link.entry_row>=dest.height)return false;
            const uint32_t next=uint32_t(link.row)*512+link.column;
            if(i&&next<=key)return false;
            key=next;
        }
        for(unsigned i=links.count;i<TerrainLinkCap;++i){
            const TerrainLink zero{};
            if(memcmp(&links.entries[i],&zero,sizeof(zero)))return false;
        }
        if(terrain_links_digest(links)!=links.digest)return false;
        source.links=links;
        return true;
    }
    const TerrainLink *link(uint8_t room,uint16_t x,uint16_t y,uint32_t digest)const{
        if(room>=TerrainRooms || !digest || digest!=rooms[room].links.digest)return nullptr;
        const auto &links=rooms[room].links;
        for(unsigned i=0;i<links.count;++i){
            const auto &entry=links.entries[i];
            if(entry.resolved==1 && entry.column==x && entry.row==y)return &entry;
        }
        return nullptr;
    }
    // The window the host publishes for (left, top), built from the cache. False if the room is not cached
    // at that size or the origin is not one the host can publish.
    bool window(uint8_t room,uint16_t columns,uint16_t rows,int16_t left,int16_t top,TileRow out[Rows])const{
        if(!ready(room))return false;
        const auto &r=rooms[room];
        if(r.width!=columns||r.height!=rows||left<0||top<0||left>std::max(0,int(columns)-Columns)||top>std::max(0,int(rows)-Rows))
            return false;
        for(int y=0;y<Rows;++y){
            out[y]=TileRow{};out[y].row=uint8_t(y);
            for(int x=0;x<Columns;++x)if(const auto *c=r.cell(left+x,top+y)){
                memcpy(out[y].sprite[x],c->sprite,sizeof(c->sprite));
                if(c->solid)out[y].solid|=uint64_t(1)<<x;
            }
        }
        return true;
    }
    // Keeps a cached room current with what a committed scene shows.
    void write_back(const Frame &h,const TileRow tiles[Rows]){
        if(h.epoch!=epoch||!ready(h.room))return;
        auto &r=rooms[h.room];
        if(r.width!=h.room_columns||r.height!=h.room_rows)return;
        if(r.lookup.empty())for(size_t i=0;i<r.dict.size();++i)r.lookup.emplace(r.dict[i],uint16_t(i));
        for(int y=0;y<Rows;++y)for(int x=0;x<Columns;++x){
            const int tx=h.left+x,ty=h.top+y;
            if(tx<0||ty<0||tx>=r.width||ty>=r.height)continue;
            bool unknown=false;for(auto s:tiles[y].sprite[x])unknown|=s==UnknownTileSprite;
            if(unknown)continue;
            uint16_t &slot=r.index[size_t(ty)*r.width+tx];
            TerrainCell c=r.dict[slot];
            const uint8_t solid=(tiles[y].solid>>x)&1;
            if(!memcmp(c.sprite,tiles[y].sprite[x],sizeof(c.sprite))&&c.solid==solid)continue;
            memcpy(c.sprite,tiles[y].sprite[x],sizeof(c.sprite));c.solid=solid;
            auto it=r.lookup.find(c);
            if(it!=r.lookup.end()){slot=it->second;continue;}
            if(r.dict.size()>=0xffff)continue;
            slot=uint16_t(r.dict.size());r.lookup.emplace(c,slot);r.dict.push_back(c);
        }
    }
    // What a survivor meets at a pixel of a cached room: 1 solid, 0 open, -1 not cached.
    int solid_at(uint8_t room,float px,float py)const{
        if(!ready(room)||!(px>=0.f)||!(py>=0.f)||px>=8192.f||py>=8192.f)return -1;
        const auto *c=rooms[room].cell(int(px)>>4,int(py)>>4);
        return c?c->solid:-1;
    }
};
// Materialize the nearest linked windows before the first predicted step.
// The source link is still validated for every crossing. Windows are visual
// cache entries only and cannot authorize a move or bypass a proof.
struct DoorWindows {
    struct Entry {
        uint32_t epoch=0,digest=0;
        uint8_t room=255;
        int16_t left=0,top=0;
        uint16_t width=0,height=0;
        TileRow tiles[Rows]{};
    };
    Entry slots[4]{};
    unsigned cursor=0;
    void invalidate(unsigned room){
        for(auto &e:slots)if(e.room==room)e.epoch=0;
    }
    const Entry *find(const TerrainCache &cache,uint8_t room,int left,int top)const{
        if(!cache.epoch||!cache.ready(room))return nullptr;
        const auto &r=cache.rooms[room];
        for(const auto &e:slots)if(e.epoch==cache.epoch&&e.room==room&&e.digest==r.digest&&
            e.left==left&&e.top==top&&e.width==r.width&&e.height==r.height)return &e;
        return nullptr;
    }
    void warm(const TerrainCache &cache,const Frame &f,const Actor *walker=nullptr,int dx=0,int dy=0){
        if(cache.epoch!=f.epoch||!cache.ready(f.room))return;
        unsigned seen=0;
        const unsigned n=std::min<unsigned>(f.door_count,DoorSites);
        unsigned order[DoorSites]{};
        for(unsigned i=0;i<n;i++)order[i]=i;
        if(walker&&!f.spectator&&walker->room==f.room&&walker->seat==f.seat){
            const int x=int(walker->x)/64-f.left+dx*2/127;
            const int y=int(walker->y)/64-f.top+dy*2/127;
            std::sort(order,order+n,[&](unsigned a,unsigned b){
                const int da=door_distance(f.doors[a],x,y),db=door_distance(f.doors[b],x,y);
                return da!=db?da<db:a<b;
            });
        }
        for(unsigned k=0;k<n;++k){
            const auto &d=f.doors[order[k]];
            const auto *l=cache.link(f.room,f.left+d.column,f.top+d.row,f.links_digest);
            if(!l||!l->resolved||!cache.ready(l->destination))continue;
            const auto &r=cache.rooms[l->destination];
            const int left=std::clamp(int(l->entry_column)-Columns/2,0,std::max(0,int(r.width)-Columns));
            const int top=std::clamp(int(l->entry_row)-Rows/2,0,std::max(0,int(r.height)-Rows));
            if(++seen>4)break;
            if(find(cache,l->destination,left,top))continue;
            auto &e=slots[cursor++%4];e.epoch=0;
            if(cache.window(l->destination,r.width,r.height,int16_t(left),int16_t(top),e.tiles)){
                e.epoch=f.epoch;e.digest=r.digest;e.room=l->destination;
                e.width=r.width;e.height=r.height;e.left=int16_t(left);e.top=int16_t(top);
            }
            break; // At most one expansion per committed scene.
        }
    }
};

}
