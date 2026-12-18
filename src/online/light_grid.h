#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace drlight {
constexpr unsigned BatchCells=512, MaxBatches=4, MaxCells=BatchCells*MaxBatches;
constexpr unsigned FragmentCells=12, WindowSide=65;
// Per authenticated stream: reject reused packet numbers but allow bounded reordering of fragments.
struct ReplayWindow {
    uint64_t newest=0;std::bitset<256> seen;
    bool take(uint64_t seq){
        if(!seq)return false;
        if(seq>newest){
            const uint64_t shift=seq-newest;
            if(shift>=seen.size())seen.reset();else seen<<=size_t(shift);
            newest=seq;
        }
        const uint64_t back=newest-seq;
        if(back>=seen.size()||seen[size_t(back)])return false;
        seen.set(size_t(back));return true;
    }
};
struct Corners {float rgb[4][3]{};};
// _thing_shaded_sprite_plot samples the four corners about the world
// anchor, independently of sprite placement offsets and vertical lift.
struct PropPoint {float x,y;};
inline PropPoint prop_corner(int w,int h,bool flip,unsigned i,float cosine,float sine){
    const float u=((i>=2)!=flip?1.f:-1.f)*.5f*w;
    const float v=(i&1?1.f:-1.f)*.5f*h;
    // World Y increases down the screen. The native translation negates
    // local Y before applying its basis. Using the inverse turn lights
    // both quarter-turns from the diagonally opposite corner.
    return {u*cosine-v*sine,v*cosine+u*sine};
}
inline float corner_light(const Corners &light,int c,float u,float v){
    const auto &r=light.rgb;
    return (1-u)*((1-v)*r[0][c]+v*r[1][c])+u*((1-v)*r[2][c]+v*r[3][c]);
}
inline bool valid(const Corners &light){
    for(const auto &corner:light.rgb)for(float v:corner)if(!(v>=0.f && v<=4096.f))return false;
    return true;
}
inline bool lit(const Corners &light){
    for(const auto &corner:light.rgb)for(float v:corner)if(v!=0.f)return true;
    return false;
}
// _game_update_lighting (0x4488a0) light size for a room class: with d = daylight * 2000, outside (room 0)
// 2000 + 4d, inside (2000 + 2d) * 0.75, computed on the x87 stack and stored truncated. Every step is exact in
// double, so int() matches the native fistp.
inline int light_size(bool inside,float daylight){
    const double d=double(daylight)*2000.0;
    return int(inside?(d+d+2000.0)*0.75:2000.0+d*4.0);
}
// Changing the native map resets indoor gloom to 5. Scripted weather
// reapplies its override on the next tick. During split-room simulation
// these two writes can alternate. Bridge only the transient default.
// A sustained default, a new epoch or normal lighting always wins.
struct GloomBridge {
    uint32_t epoch=0,at=0,last_split=0;
    float prior=0.f;
    bool armed=false,seen_split=false;
    float sample(uint32_t e,uint32_t tick,bool scripted,bool split,float value){
        if(!e||!scripted||!(value>=0.f&&value<=4096.f)){
            *this={};return value;
        }
        if(epoch!=e){*this={};epoch=e;}
        if(split){seen_split=true;last_split=tick;}
        // The final map reset may occur on the exact tick P2 catches
        // up. A missed render tick should not let that reset flash.
        if(seen_split&&tick-last_split>3)seen_split=false;
        if(value!=5.f){
            at=tick;prior=value;armed=true;
        }else if(seen_split&&armed&&tick-at<=5){
            return prior;
        }else armed=false;
        return value;
    }
};
#pragma pack(push,1)
// The integer clock is the time within the day. Colours are linear native renderer inputs.
struct RoomTint {
    uint32_t epoch,second,size;
    uint8_t room,reserved;
    int16_t precipitation; // Protocol 53: native weather in thousandths, outdoors only.
    float gloom,tile_near[3],tile_far[3],actor_near[3],actor_far[3];
    float water[3]; // _map_draw's wet-tile colour (0x9d6288, set by the location's set-water-colour)
};
struct StaticCell {uint32_t index;Corners value;};
struct StaticFragment {
    uint32_t epoch,terrain_digest,digest,total,first;
    uint8_t room,count,exit_edges,reserved;
    StaticCell cells[FragmentCells];
};
struct Emitter {uint16_t id;uint8_t slot,kind;float x,y,radius,rgb[3];};
struct Emitters {uint32_t epoch,seq;uint8_t room,count;uint16_t reserved;Emitter lights[16];};
struct Cell {uint32_t index;Corners value;};
struct Fragment {
    uint32_t epoch,seq;
    uint16_t left,top,total,sources,first;
    uint8_t room,width,height,merged,count,reserved;
    Cell cells[FragmentCells];
};
#pragma pack(pop)
static_assert(sizeof(StaticFragment)<=672 && sizeof(Fragment)<=668);
inline uint32_t hash_bytes(uint32_t seed,const void *data,size_t n){
    const auto *b=static_cast<const uint8_t*>(data);
    for(size_t i=0;i<n;i++)seed=(seed^b[i])*16777619u;
    return seed;
}
inline uint32_t static_digest(uint32_t terrain,const std::vector<StaticCell>&cells,uint8_t exit_edges){
    const uint32_t seed=hash_bytes(terrain,&exit_edges,sizeof(exit_edges));
    return hash_bytes(seed,cells.data(),cells.size()*sizeof(StaticCell));
}
// Recover an isolated native point light from its strongest tile vertex.
// For colour C, the engine evaluates C * (r^2/(r^2+d^2))^5. Its inverse
// fifth root is quadratic in tile coordinates. Only emit a matching
// neighbourhood. Overlapping or clipped samples can be ambiguous.
inline bool single_light(const float (&sample)[3][3][3],int x,int y,Emitter &out,float center_limit=.51f){
    const auto &center=sample[1][1];
    int channel=0;
    for(int c=1;c<3;c++)if(center[c]>center[channel])channel=c;
    const float peak=center[channel];
    if(!(peak>=.04f&&peak<=8.f))return false;
    float z[3][3];
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){
        float value=sample[i][j][channel];
        if(!(value>=.0001f&&value<=peak))return false;
        z[i][j]=std::pow(value,-.2f);
    }
    const float a=z[1][1],k=(z[0][1]+z[2][1]+z[1][0]+z[1][2])*.25f-a;
    if(!(k>.0001f))return false;
    const float dx=(z[0][1]-z[2][1])/(4*k),dy=(z[1][0]-z[1][2])/(4*k);
    const float r2=a/k-dx*dx-dy*dy;
    if(!(r2>=.5f&&r2<=256.f&&std::abs(dx)<=center_limit&&std::abs(dy)<=center_limit))return false;
    Emitter result{};
    result.id=1;result.x=(x+dx)*16;result.y=(y+dy)*16;result.radius=std::sqrt(r2)*16;
    const float scale=std::pow(a/(k*r2),5.f);
    for(int c=0;c<3;c++){
        result.rgb[c]=center[c]*scale;
        if(!(result.rgb[c]>=0.f&&result.rgb[c]<=8.f))return false;
    }
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){
        float u=i-1-dx,v=j-1-dy,f=r2/(r2+u*u+v*v),f2=f*f;
        for(int c=0;c<3;c++)
            if(!(std::abs(sample[i][j][c]-result.rgb[c]*f2*f2*f)<=.005f+.02f*peak))return false;
    }
    out=result;return true;
}
// On short cars the red lamp overlaps the beam enough to shift its
// fitted centre. Its contribution is absent from green and blue.
// Only separate the measured warm profile. Other lights retain the
// original full-colour check.
inline bool vehicle_beam(const float (&sample)[3][3][3],int x,int y,Emitter &out){
    float beam[3][3][3]{};
    bool warm=true;
    for(int i=0;i<3;i++)for(int j=0;j<3;j++){
        const auto &v=sample[i][j];
        const float r=v[1]/.7f;
        if(!(v[0]>=r-.0001f&&v[0]<=r+.035f&&std::abs(v[2]-.4f*r)<.0001f))warm=false;
        beam[i][j][0]=r;beam[i][j][1]=v[1];beam[i][j][2]=v[2];
    }
    // The brightest tile can straddle a half-tile boundary during
    // engine shake. Allow one extra pixel only for this measured beam.
    if(warm&&single_light(beam,x,y,out,.5625f))return true;
    return single_light(sample,x,y,out);
}
// The smaller red lamp is visible through the warm beam. Cancel only
// the matching colour in the measured rear patch, then require a separate
// point source at the observed spacing. Missing samples leave it dark.
template<class Read>
inline bool rear_light(const Emitter &front,float car_x,Read read,Emitter &out){
    if(!(front.rgb[1]>.1f&&front.rgb[0]>front.rgb[1]&&front.rgb[0]<2*front.rgb[1]&&
         front.x>=0&&front.y>=0&&front.x<=8704&&front.y<=8704))return false;
    const float ratio=front.rgb[0]/front.rgb[1];
    // The headlight projects one tile beyond the matching rear offset.
    // Derive the search centre from this vehicle, including mirrored cars.
    const float offset=front.x-car_x;
    if(!(std::abs(offset)>16.f&&std::abs(offset)<100.f))return false;
    const float expected=car_x-offset+std::copysign(16.f,offset);
    const int cx=int(std::round(expected/16)),cy=int(std::round(front.y/16));
    int bx=-1,by=-1;
    float peak=.04f;
    auto residual=[&](int x,int y){
        float v[3]{};
        if(x<0||y<0||!read(x,y,v))return 0.f;
        return v[0]-ratio*v[1];
    };
    for(int i=cx-1;i<=cx+1;i++)for(int j=cy-1;j<=cy+1;j++){
        float red=residual(i,j);
        if(red>peak){peak=red;bx=i;by=j;}
    }
    if(bx<1||by<1)return false;
    float patch[3][3][3]{};
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)patch[i][j][0]=residual(bx+i-1,by+j-1);
    Emitter tail{};
    if(!single_light(patch,bx,by,tail)||tail.radius<42.f||tail.radius>58.f||
       std::abs(tail.y-front.y)>5.f||std::abs(tail.x-expected)>6.f||tail.rgb[0]>.65f)return false;
    // Beyond the original range require the measured 50 px profile.
    // Keep dim ramp-up samples when the spatial fit still holds.
    if(std::abs(std::abs(tail.x-front.x)-84.f)>5.f&&
       (std::abs(tail.radius-50.f)>2.f||tail.rgb[0]>.55f))return false;
    // Emitter IDs distinguish light sources, independent of actor slots.
    tail.id=front.id==65535?65534:65535;tail.slot=1;
    out=tail;return true;
}
inline bool valid(const RoomTint& p){
    if(!p.epoch||p.room>=200||p.reserved||p.second>=86400||p.size>16777216||!(p.gloom>=0&&p.gloom<=4096))return false;
    if(p.precipitation<-10000||p.precipitation>10000||(p.room&&p.precipitation))return false;
    for(const float* color:{p.tile_near,p.tile_far,p.actor_near,p.actor_far,p.water})
        for(int i=0;i<3;i++)if(!(color[i]>=0.f&&color[i]<=16.f))return false;
    return true;
}
// Whether a guest's shown tint would change. The clock (second) is not drawn from, so a tint that differs only there is
// not resent: the game clock ticks every frame, and resending for it alone was about 60 records per second per guest.
inline bool tint_changed(const RoomTint& a,const RoomTint& b){
    RoomTint x=a,y=b;x.second=y.second=0;
    return memcmp(&x,&y,sizeof(x))!=0;
}
inline void ambient_rgb(const RoomTint& p,float dx,float dy,bool actor,float out[3]){
    if(!p.size){out[0]=out[1]=out[2]=1;return;}
    const float dist=dx*dx+dy*dy;
    const float blend=float(p.size)/(float(p.size)+dist);
    const float lit_radius=float(p.size)*p.gloom*blend;
    const float shade=dist==0.f?1.f:lit_radius/(lit_radius+dist);
    const float* near_rgb=actor?p.actor_near:p.tile_near;
    const float* far_rgb=actor?p.actor_far:p.tile_far;
    for(int i=0;i<3;i++)out[i]=std::clamp(shade*(near_rgb[i]*blend+far_rgb[i]*(1.f-blend)),0.f,1.f);
}
// _game_rgb_lighting_for_pos_ex (0x449e00) before its floating light is added: lift raises the distance shade
// toward 1 and floor raises the near/far colour toward 1 (both clamped to 0..1). The caller adds the floating
// light and clamps. ambient_rgb is the lift=floor=0 case, clamped.
inline void ambient_rgb_ex(const RoomTint& p,float dx,float dy,bool actor,float lift,float floor,float out[3]){
    if(!p.size){out[0]=out[1]=out[2]=1;return;}
    const float dist=dx*dx+dy*dy;
    const float blend=float(p.size)/(float(p.size)+dist);
    const float lit_radius=float(p.size)*p.gloom*blend;
    const float shade=dist==0.f?1.f:lit_radius/(lit_radius+dist);
    lift=std::clamp(lift,0.f,1.f);floor=std::clamp(floor,0.f,1.f);
    const float s=lift+(1.f-lift)*shade;
    const float* near_rgb=actor?p.actor_near:p.tile_near;
    const float* far_rgb=actor?p.actor_far:p.tile_far;
    for(int i=0;i<3;i++)out[i]=s*(floor+(1.f-floor)*(near_rgb[i]*blend+far_rgb[i]*(1.f-blend)));
}
// Native humans, zombies and loose particles sample fixed and moving
// light at their world point. Add the four-corner interpolation once.
inline void actor_rgb(const RoomTint& tint,float dx,float dy,const Corners *local,float u,float v,float out[3]){
    ambient_rgb(tint,dx,dy,true,out);
    if(!local||!tint.size)return;
    for(int c=0;c<3;++c)out[c]=std::clamp(out[c]+corner_light(*local,c,u,v),0.f,1.f);
}
// A garage spare can become the active vehicle in an interior room.
// An arriving car can illuminate tiles before its centre crosses the
// map boundary. Bound the search by the same radius as the lamp fit.
inline bool lamp_in_reach(float x,float y,int cols,int rows){
    return cols>0&&rows>0&&x>-100&&y>-100&&x<cols*16.f+100&&y<rows*16.f+100;
}
inline bool vehicle_visible(unsigned room,unsigned car_room,float dx,float dy){
    return room<200&&room==car_room&&std::abs(dx)<400&&std::abs(dy)<300;
}
inline bool valid(const Emitters& e){
    if(!e.epoch||!e.seq||e.reserved||e.room>=200||e.count>16)return false;
    unsigned slots=0;
    for(unsigned i=0;i<e.count;i++){
        const auto& v=e.lights[i];
        if(!v.id||v.slot>=16||(slots&(1u<<v.slot))||v.kind>1||!(v.x>=-512&&v.x<=8704)||
           !(v.y>=-512&&v.y<=8704)||!(v.radius>0&&v.radius<=1024))return false;
        for(float c:v.rgb)if(!(c>=0&&c<=8))return false;
        for(unsigned j=0;j<i;j++)if(v.id==e.lights[j].id)return false;
        slots|=1u<<v.slot;
    }
    return true;
}
// Native edge precedence matters in the corners of a room. Direction numbers follow the room descriptor.
// Four (destination, room) pairs in the native room descriptor.
inline uint8_t exit_edges(const uint8_t *pairs){
    uint8_t edges=0;
    for(unsigned i=0;i<4;i++)if(pairs[2*i]&&!pairs[2*i+1])edges|=uint8_t(1u<<i);
    return edges;
}
inline int exit_direction(unsigned edges,bool eligible,float x,float y,unsigned columns,unsigned rows){
    if(!eligible||edges>15||!columns||!rows||columns>512||rows>512)return -1;
    if((edges&1)&&y<24.f)return 0;
    if((edges&4)&&y>rows*16.f-25.f)return 2;
    if((edges&8)&&x<24.f)return 3;
    if((edges&2)&&x>columns*16.f-25.f)return 1;
    return -1;
}
// The EXIT marker _human_update (0x467600..0x467736) builds as a particle that _exit_draw (0x45a5f0) draws.
// Text at (x,y): the survivor's position plus 16 along the edge direction (_mult/_add in float), minus 6 in y, plus
// (4 + 4 sin) along the direction, with sin index fistp(float(tick<<3) * 22.755556f, chop) & 0x1fff on the update
// counter 0x7cba40 (tick << 3 wraps at 32 bits). The arrow sprite (label+2) is drawn translated by the particle's (6*dx, -4*dy) in the y-up turtle,
// so on screen it sits 6 px further out on a side edge and 4 px on a top or bottom edge. Label 0x72 or 0x73 blinks with
// bit 4 of the frame counter 0x530320.
struct ExitMarker { float x=0,y=0,arrow_x=0,arrow_y=0; int label=0; };
inline ExitMarker exit_marker(int edge,float hero_x,float hero_y,uint32_t tick,uint32_t frame,const float* sine){
    static constexpr float dx[]={0,1,0,-1},dy[]={-1,0,1,0};
    ExitMarker m;
    if(edge<0||edge>3||!sine)return m;
    const float ex=dx[edge],ey=dy[edge];
    m.x=hero_x+ex*16.f;m.y=hero_y+ey*16.f;
    m.y=m.y-6.f;
    // fistp to a 32-bit integer: past 2^31 it stores the indefinite 0x80000000, so the index stays 0.
    const double turn=double(uint32_t(tick<<3))*double(22.755556f);
    const int index=turn<2147483648.0?int(turn)&0x1fff:0;
    const float reach=float(double(sine[index])*4.0+4.0);
    m.x=m.x+ex*reach;m.y=m.y+ey*reach;
    m.arrow_x=6.f*ex;m.arrow_y=4.f*ey;
    m.label=0x72+int((frame>>4)&1);
    return m;
}
struct Room {
    std::vector<StaticCell> cells;
    uint32_t digest=0,expected=0;
    uint8_t exit_edges=0;
    bool ready=false;
    bool accept(const StaticFragment& f,uint32_t area,uint32_t terrain){
        if(f.reserved||f.exit_edges>15||f.terrain_digest!=terrain||f.total>area||f.first>f.total||
           f.count!=std::min<unsigned>(FragmentCells,f.total-f.first)||(!f.count && f.first))return false;
        if(ready||f.first!=cells.size()|| (f.first&&(digest!=f.digest||expected!=f.total||exit_edges!=f.exit_edges)))return false;
        uint32_t prior=cells.empty()?0:cells.back().index;
        for(unsigned i=0;i<f.count;i++){
            const auto& c=f.cells[i];
            if(c.index>=area||((f.first||i)&&c.index<=prior)||!valid(c.value)||!lit(c.value))return false;
            prior=c.index;
        }
        expected=f.total;digest=f.digest;exit_edges=f.exit_edges;
        cells.insert(cells.end(),f.cells,f.cells+f.count);
        if(cells.size()!=expected)return true;
        ready=static_digest(terrain,cells,exit_edges)==digest;
        return ready;
    }
    const Corners* at(uint32_t index)const{
        if(!ready||cells.empty())return nullptr;
        auto it=std::lower_bound(cells.begin(),cells.end(),index,[](const StaticCell&c,uint32_t i){return c.index<i;});
        return it!=cells.end()&&it->index==index?&it->value:nullptr;
    }
};
inline unsigned fragment_count(unsigned first,unsigned total){
    return std::min({FragmentCells,total-first,BatchCells-first%BatchCells});
}
inline bool valid_fragment(const Fragment& f){
    if(f.reserved||!f.epoch||!f.seq||f.room>=200||!f.width||!f.height||f.width>WindowSide||f.height>WindowSide||
       unsigned(f.left)+f.width>512||unsigned(f.top)+f.height>512||f.merged>1||f.sources>4096||
       f.total>MaxCells||f.first>f.total||f.first%BatchCells%FragmentCells||
       f.count!=fragment_count(f.first,f.total)||(!f.count && (f.total||f.first)))return false;
    const unsigned step=1+f.merged,area=((f.width+step-1)/step)*((f.height+step-1)/step);
    if(f.total>area||(!f.sources&&f.total))return false;
    for(unsigned i=0;i<f.count;i++)if(f.cells[i].index>=area||!valid(f.cells[i].value)||!lit(f.cells[i].value)||
                                     (i&&f.cells[i].index<=f.cells[i-1].index))return false;
    return true;
}
struct Snapshot {
    Fragment head{};
    std::vector<Cell> cells;
    const Corners* at(int x,int y)const{
        x-=head.left;y-=head.top;
        if(x<0||y<0||x>=head.width||y>=head.height)return nullptr;
        const int step=1+head.merged;
        const int index=(y/step)*((head.width+step-1)/step)+x/step;
        auto it=std::lower_bound(cells.begin(),cells.end(),index,[](const Cell&c,int i){return c.index<i;});
        return it!=cells.end()&&it->index==index?&it->value:nullptr;
    }
};
// The cap applies to occupied native tiles. Every admitted fine tile keeps its four RGB samples.
inline bool pack_window(std::vector<Cell>& cells,unsigned w,unsigned h,bool& merged){
    if(!w||!h||w>WindowSide||h>WindowSide||cells.size()>w*h)return false;
    for(size_t i=0;i<cells.size();i++){
        const auto& c=cells[i];
        if(c.index>=w*h||(i&&c.index<=cells[i-1].index)||!valid(c.value)||!lit(c.value))return false;
    }
    merged=cells.size()>MaxCells;
    if(!merged)return true;
    const unsigned cw=(w+1)/2,ch=(h+1)/2;
    std::vector<Corners> coarse(cw*ch);
    for(const auto& cell:cells){
        const unsigned x=cell.index%w,y=cell.index/w;
        auto& value=coarse[(y/2)*cw+x/2];
        for(int corner=0;corner<4;corner++)for(int c=0;c<3;c++)value.rgb[corner][c]+=cell.value.rgb[corner][c];
    }
    cells.clear();
    for(unsigned i=0;i<coarse.size();i++){
        if(!lit(coarse[i]))continue;
        const unsigned n=std::min(2u,w-2*(i%cw))*std::min(2u,h-2*(i/cw));
        for(auto& corner:coarse[i].rgb)for(float& c:corner)c/=float(n);
        cells.push_back({i,coarse[i]});
    }
    return cells.size()<=MaxCells;
}
struct LiveActivity {
    uint64_t grid_ms=0,emitters_ms=0;
    static bool recent(uint64_t accepted,uint64_t now){
        return accepted && now>=accepted && now-accepted<2500;
    }
    bool grid(uint64_t now)const{return recent(grid_ms,now);}
    bool emitters(uint64_t now)const{return recent(emitters_ms,now);}
};
struct Receiver {
    Snapshot shown,pending;
    std::array<bool,MaxCells> got{};
    unsigned received=0;
    void reset(){*this=Receiver{};}
    bool accept(const Fragment& f,uint32_t epoch,unsigned room,bool* progressed=nullptr){
        if(progressed)*progressed=false;
        if(!valid_fragment(f))return false;
        if(f.epoch!=epoch||f.room!=room)return true;
        if((shown.head.epoch&& (shown.head.epoch!=epoch||shown.head.room!=room))||
           (pending.head.epoch&&(pending.head.epoch!=epoch||pending.head.room!=room)))reset();
        if(f.seq<=shown.head.seq||f.seq<pending.head.seq)return true;
        if(f.seq!=pending.head.seq){
            pending.head=f;pending.cells.resize(f.total);got.fill(false);received=0;
        }else{
            const auto& h=pending.head;
            if(f.total!=h.total||f.left!=h.left||f.top!=h.top||f.width!=h.width||f.height!=h.height||
               f.sources!=h.sources||f.merged!=h.merged)return false;
        }
        if(f.count&&got[f.first])return !memcmp(&pending.cells[f.first],f.cells,f.count*sizeof(Cell));
        if(f.count){std::copy_n(f.cells,f.count,pending.cells.begin()+f.first);got[f.first]=true;}
        received+=f.count;
        if(received==f.total){
            for(size_t i=1;i<pending.cells.size();i++)if(pending.cells[i-1].index>=pending.cells[i].index)return false;
            std::swap(shown,pending);pending.head={};pending.cells.clear();
        }
        if(progressed)*progressed=true;
        return true;
    }
};
}
