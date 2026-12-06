#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace drtile {
constexpr double SeamScale=1.005;
// _map_draw (0x47eb20) draws trunc(view/16)+10 columns and rows+(rows&1)+4 rows from (column,row). Effects
// with random draws (the unvisited-door glint's _rndsign flips) consume the draw RNG over that whole range,
// including off-screen tiles.
struct GridOrigin {
    int column,row;
    double x,y;
    int columns=0,rows=0;
};
inline GridOrigin grid_origin(float width,float height,float cx,float cy,float scale){
    const int columns=int(width/(16*scale))+10;
    const int visible_rows=int(height/(16*scale));
    const int rows=visible_rows+(visible_rows&1)+4;
    const int first_x=int(std::floor(cx/16.f-columns*.5f));
    const int first_y=int(std::floor(cy/16.f-rows*.5f));
    return {first_x,first_y,std::round(width*.5f+(first_x*16+8-cx)*scale),
            std::round(height*.5f+(first_y*16+8-cy)*scale),columns,rows};
}
inline unsigned glint_index(unsigned tick,int column,int row){
    const uint32_t position=uint32_t(column*16+8+row*16+8);
    const unsigned degrees=(tick*3u+position*15u)%360u;
    return unsigned(degrees*(8192.f/360.f))&8191u;
}
inline float glint_strength(float sine){
    const float wave=.5f+.5f*sine;
    const float pulse=float(std::pow(double(wave),50.)*wave);
    return pulse*pulse;
}
// Wet (tile +0xe9 non-zero), from _map_draw (0x47eb20):
// - the turtle colour is multiplied by the water colour (0x9d6288) before the tile's layer is drawn and lit,
//   on every layer when the tile type is at most 5 (WetAll), else on layers 0 and 1 only;
// - on layer 1, _wet_draw (0x4b9af0) adds a rippling water quad (WetOverlay). It is skipped where _is_pos_solid
//   holds at the tile centre, unless tile +0xe5 is 10 and the tile above exists.
enum Feature : uint8_t { DoorPanel=1,ExitLabel=2,UnvisitedMarker=4,ShelfItem=8,Wet=16,WetAll=32,WetOverlay=64 };
inline bool wet_tinted(uint8_t features,unsigned layer){return (features&Wet) && ((features&WetAll) || layer<=1);}
struct Pose { int8_t dx=0,dy=0; uint8_t transform=0; };
// Bits 0-2 encode orientation. Bits 4-7 mark corners the native layer leaves black.
inline void shade_corners(uint8_t* quad,const Pose& pose){
    if(!quad)return;
    unsigned shadows=pose.transform>>4;
    for(unsigned vertex=0;shadows && vertex<4;++vertex){
        const unsigned corner=(pose.transform&1)?(vertex^2u):vertex;
        if(shadows&(1u<<corner))std::memset(quad+32*vertex+16,0,3);
    }
}
// Per-corner colour bytes in native (left-top, left-bottom, right-top, right-bottom) order.
// wet: the same native shader run with the turtle colour set to the water colour (wet tiles only).
struct TileColours {
    uint8_t rgb[4][3]{},wet[4][3]{};
    bool has_wet=false;
    float added[3]{};
    void apply(uint8_t* quad,const Pose& pose,bool water=false) const {
        if(!quad)return;
        const auto& source=water && has_wet?wet:rgb;
        for(unsigned v=0;v<4;++v){
            unsigned corner=(pose.transform&1)?(v^2u):v;
            auto dst=quad+32*v+16;
            if((pose.transform>>4)&(1u<<corner))std::memset(dst,0,3);
            else std::memcpy(dst,source[corner],3);
        }
    }
};
// _wet_draw's ripple (vertex offsets in screen units) for the tile centre (x,y) in world pixels. The native keeps the
// offsets on the x87 stack (exact: a float product times 1.5 fits a double) and adds them to each float vertex
// before one rounding, so they stay double here; dx also gets the float 0.0 at 0x4e1f78.
struct Ripple { double dx,dy; };
inline Ripple wet_ripple(int x,int y,uint32_t ticks,float global_scale,const float* sine_table){
    // 32-bit sums, loaded zero-extended as 64-bit integers.
    const uint32_t first=uint32_t(65*y+15*x)+5u*ticks;
    const uint32_t second=uint32_t(15*y+15*x+90)+6u*ticks;
    constexpr double degrees=22.755556106567383; // float 8192/360 (0x4e1f7c)
    const unsigned a=unsigned(int64_t(double(first)*degrees))&8191u,b=unsigned(int64_t(double(second)*degrees))&8191u;
    return {double(sine_table[a])*global_scale*1.5,double(global_scale)*sine_table[b]*1.5};
}
struct Debris {
    uint16_t sprite=0;
    int8_t dx=0,dy=0;
    uint8_t transform=0,red=0,green=0,blue=0;
};
struct Art {
    Pose layers[5]{};
    uint8_t features=0;
    int8_t panel_x_eighths=0,panel_y_eighths=0;
    Debris debris[3]{};
};
static_assert(sizeof(Debris)==8 && sizeof(Art)==42);
inline bool valid(const Art& a,unsigned limit){
    if(a.features&~127u)return false;
    if((a.features&(WetAll|WetOverlay)) && !(a.features&Wet))return false;
    if((a.features&ExitLabel) && (a.features&UnvisitedMarker))return false;
    if((a.features&ShelfItem) && (a.features&7))return false;
    if(std::abs(int(a.panel_x_eighths))+std::abs(int(a.panel_y_eighths))>16)return false;
    if(!(a.features&DoorPanel) && (a.panel_x_eighths||a.panel_y_eighths))return false;
    for(auto &p:a.layers)if((p.transform&8) || ((p.transform>>4) && (p.transform&6)))return false;
    for(auto &d:a.debris){
        if(d.sprite>=limit || d.transform>7)return false;
        if(!d.sprite && (d.dx||d.dy||d.transform||d.red||d.green||d.blue))return false;
    }
    return true;
}
// Shop signs (tile type 14, _shop_sign_action 0x4b8e20). On map layer 4 a sign tile with a layer-4 sprite draws,
// in place of that sprite, from its location record (_mapgen_location(tile +0xe4), 50 x 0x19c bytes at 0x9d660c):
// - turtle moved by (0 if location +4 bit 0 else -8, -7), then saved;
// - box 1: x scale *(width+8)/8, y scale *1.625, colour *border (+0x74), sprite *(0x86ca40)+0x200;
// - box 2: x scale *(width+6)/8, y scale *1.375, colour *back (+0x80), the same sprite;
//   each box is lit by _map_do_tile_lighting_ex(tile, centre, layer 4, quad, width, 16) unless +0x98 (glow) is set;
// - text: colour *text (+0x8c), _plot_text_noshadow(location +0x18, 1). set-sign-text copies at most 39 characters.
// width is tile +0xe6. A room's signs travel with its terrain as RoomSigns records, one sign each, in row then
// column order: index 0 of count starts the room's list (at most SignCap signs; the rest draw as plain tiles).
constexpr unsigned SignCap=64,SignText=40;
enum SignFlag : uint8_t { SignShift=1,SignGlow=2 };
struct SignLocation {
    uint8_t flags=0,reserved[3]{};
    float border[3]{},back[3]{},text_rgb[3]{};
    char text[SignText]{};
};
struct Sign {
    uint32_t epoch=0;
    uint8_t room=0,index=0,count=0,reserved=0;
    uint16_t x=0,y=0;
    int16_t width=0;
    uint16_t spare=0;
    SignLocation look{};
};
static_assert(sizeof(SignLocation)==80 && sizeof(Sign)==96);
constexpr int SignWidthMax=2048;
// Sign text: printable ASCII plus the single-byte text codes 0xf0-0xff (WHITE, BLUE "\xf1" ... GLOW "\xff", the
// words after "WHITE" at 0x4dc548), which _plot_text draws itself.
inline bool sign_char_ok(char c){
    const auto u=uint8_t(c);
    return (u>=0x20&&u<=0x7e)||u>=0xf0;
}
inline bool sign_text_ok(const char* t){
    unsigned n=0;
    while(n<SignText && t[n]){if(!sign_char_ok(t[n]))return false;++n;}
    if(n==SignText)return false;
    for(;n<SignText;++n)if(t[n])return false;
    return true;
}
inline bool valid(const SignLocation& l){
    if(l.flags>3||l.reserved[0]||l.reserved[1]||l.reserved[2]||!sign_text_ok(l.text))return false;
    for(const float* rgb:{l.border,l.back,l.text_rgb})for(int c=0;c<3;++c)if(!(rgb[c]>=0.f&&rgb[c]<=16.f))return false;
    return true;
}
inline bool valid(const Sign& s){
    if(!s.epoch||s.room>=200||s.reserved||s.spare||!s.count||s.count>SignCap||s.index>=s.count)return false;
    if(s.x>=512||s.y>=512||s.width<0||s.width>SignWidthMax)return false;
    return valid(s.look);
}
inline uint32_t sign_key(const Sign& s){return uint32_t(s.y)*512u+s.x;}
// FNV-1a over a room's records: equal lists give equal digests, so the host resends only when a sign changed.
constexpr unsigned SignRecheckFrames=8;
template<class List> inline uint32_t sign_digest(const List& signs){
    uint32_t h=2166136261u;
    for(const auto& s:signs){const auto* b=reinterpret_cast<const uint8_t*>(&s);for(size_t i=0;i<sizeof(Sign);++i)h=(h^b[i])*16777619u;}
    return h;
}
template<class List> inline const Sign* sign_at(const List& signs,int x,int y){
    if(x<0||y<0)return nullptr;
    for(const auto& s:signs)if(s.x==x&&s.y==y)return &s;
    return nullptr;
}
// The location record's sign fields; text bytes outside sign_char_ok become '?'.
inline SignLocation read_sign_location(const uint8_t* loc){
    SignLocation l{};
    if(!loc)return l;
    l.flags=uint8_t((loc[4]&1?SignShift:0)|(loc[0x98]?SignGlow:0));
    auto clamp_rgb=[](float v){return std::isfinite(v)?std::clamp(v,0.f,16.f):0.f;};
    for(int c=0;c<3;++c){
        float v;
        std::memcpy(&v,loc+0x74+4*c,4);l.border[c]=clamp_rgb(v);
        std::memcpy(&v,loc+0x80+4*c,4);l.back[c]=clamp_rgb(v);
        std::memcpy(&v,loc+0x8c+4*c,4);l.text_rgb[c]=clamp_rgb(v);
    }
    for(unsigned i=0;i+1<SignText && loc[0x18+i];++i){
        const char ch=char(loc[0x18+i]);
        l.text[i]=sign_char_ok(ch)?ch:'?';
    }
    return l;
}
inline uint8_t colour(float x){
    return std::isfinite(x)?uint8_t(std::lround(std::clamp(x,0.f,1.f)*255.f)):0;
}
inline uint16_t sprite_id(const uint8_t* layer,int atlas,int limit){
    int16_t base;std::memcpy(&base,layer+2,2);
    const int relative=int(base)+layer[4],id=atlas+relative;
    return base && relative>0 && id>0 && id<limit?uint16_t(id):0;
}
inline int8_t narrow(int v){return int8_t(std::clamp(v,-128,127));}
// wreck: the tile draws through _wreck_action (0x4b8100). It applies the layer offset and flip, then the default
// tile action (0x4b7f30) applies them again before turning. The second offset is taken in the flipped frame, so a
// flipped layer ends up unflipped with no horizontal offset and twice the vertical one; an unflipped layer is
// offset twice.
// overlay: the caller's native _wet_draw solidity test for this tile (only used when the tile is wet).
inline Art read_art(const uint8_t* tile,int limit,bool linked,bool shelf,bool visited,bool wreck=false,bool overlay=false){
    Art a{};
    if(!tile || !tile[0])return a;
    if(tile[0xe9]){
        a.features|=Wet;
        if(tile[0]<=5)a.features|=WetAll;
        if(overlay)a.features|=WetOverlay;
    }
    for(unsigned i=0;i<5;++i){
        const auto p=tile+i*10;
        if(!p[2]&&!p[3]){
            // _wet_draw shades its overlay with layer 0's corner bits even when the floor has no sprite (an empty
            // layer's zero bits leave every corner black), so an overlay tile keeps them.
            if(!i && (a.features&WetOverlay))a.layers[0].transform=uint8_t((~p[5]&15)<<4);
            continue;
        }
        // The linked-door and shelf callbacks submit their non-floor sprites directly. _room_link_door_action
        // (0x4b8880) draws them with no offset or flip but lights them with _map_do_tile_lighting(tile,x,y,layer,quad),
        // so the layer's corner bits still apply (to the door panel too).
        if(i && (linked||shelf)){
            if(linked)a.layers[i].transform=uint8_t((~p[5]&15)<<4);
            continue;
        }
        const uint8_t turn=(p[5]&15)==15 ? p[10]&3 : 0;
        const uint8_t shade=uint8_t((~p[5]&15)<<4);
        if(wreck)a.layers[i]={p[9]?int8_t(0):narrow(2*int8_t(p[7])),narrow(2*int8_t(p[8])),uint8_t(shade|(turn<<1))};
        else a.layers[i]={int8_t(p[7]),int8_t(p[8]),uint8_t(shade|(turn<<1)|(p[9]!=0))};
    }
    if(linked){
        if(int8_t(tile[0xe8])>0){
            a.features|=DoorPanel;
            const unsigned phase=unsigned((int8_t(tile[0x10a])%6+6)%6);
            constexpr int8_t wave[]={0,14,14,0,-14,-14};
            const unsigned facing=tile[0xfb]&3;
            constexpr int8_t dx[]={0,1,0,-1},dy[]={-1,0,1,0};
            a.panel_x_eighths=int8_t(-dx[facing]*wave[phase]);
            a.panel_y_eighths=int8_t(-dy[facing]*wave[phase]);
        }
        if((tile[0xfc]||tile[0xfd]) && tile[0xfa]==0 && tile[0xfb]!=0)a.features|=ExitLabel;
        else if(!(tile[0xfc]||tile[0xfd]) || !visited)a.features|=UnvisitedMarker;
    }
    if(shelf && tile[0x10d])a.features|=ShelfItem;
    for(int i=0;i<3;++i){
        const auto p=tile+0x34+i*20;
        int16_t id;std::memcpy(&id,p,2);
        if(id<=0||id>=limit)continue;
        float rgb[3];std::memcpy(rgb,p+8,sizeof(rgb));
        a.debris[i]={uint16_t(id),int8_t(p[2]),int8_t(p[3]),
                     uint8_t(((p[5]&3)<<1)|(p[4]!=0)),colour(rgb[0]),colour(rgb[1]),colour(rgb[2])};
    }
    return a;
}
}
