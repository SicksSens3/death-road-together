// Guest lighting (Death Road Together): the host's mission lighting, applied in the guest's own view.
//
// Scripts set the lighting with light_mode!, gloom_lighting!, tint_near!/tint_far! and friends
// (deathforth/lighting.df); the game keeps it all in one block of floats at 0x9d62b0..0x9d6360 (mode at
// 0x9d62cc, gloom at 0x9d62c0, light size at 0x9d62c8, the near/far tints and their fades). The mission
// renderer lights a sprite with 0x44acb0(x, y): the light at that world point (0x449cc0: size / (size +
// distance^2) from the light centre at 0xa10340, blending the near and far tints) times the current draw
// colour; 0x449c70 adds the time-of-day tint.
//
// The host sends the block when it changes (at most 4 times a second); a guest copies it into its own
// game, puts the light centre on its own survivor, and lights each streamed tile the same way (the
// game's own thing renderers read the same globals).
namespace light {
constexpr uintptr_t Block=0x9d62b0;constexpr size_t BlockBytes=0xb0;
static uint8_t last[BlockBytes];static uint64_t sent_at;
static drnet::Light received{};static bool have;
static void reset(){memset(last,0,sizeof(last));have=false;}
static void tick(){
    if(!hosting||!party_active)return;
    auto now=GetTickCount64();if(now-sent_at<250)return;
    if(!memcmp(last,(void*)Block,BlockBytes))return;
    memcpy(last,(void*)Block,BlockBytes);sent_at=now;
    drnet::Light l{};memcpy(l.block,last,BlockBytes);broadcast(Type::Light,(uint8_t*)&l,sizeof(l));
}
static bool receive(const drnet::Packet &p){
    if(hosting)return false;
    drnet::Light l;memcpy(&l,p.body,sizeof(l));
    // floats must be ordinary numbers; the mode (0x1c) and the light size (0x18) are small integers
    for(size_t o=0;o<BlockBytes;o+=4){
        if(o==0x18||o==0x1c){int v;memcpy(&v,l.block+o,4);if(v<0||v>1000000)return false;continue;}
        float f;memcpy(&f,l.block+o,4);if(!std::isfinite(f)||std::fabs(f)>1e7f)return false;
    }
    received=l;have=true;return true;
}
// Guest, before drawing the scene: the host's lighting and our survivor as the light centre.
static bool apply(float x,float y){
    if(!have)return false;
    memcpy((void*)Block,received.block,BlockBytes);
    *(float*)0xa10340=x;*(float*)0xa10344=y;
    return true; // (light_mode only marks the special dark events; ordinary lighting runs at mode 0)
}
// Guest, after a tile's position (and so a white draw colour) is set: light it at world point (x, y).
static void tile(float x,float y){FN(0x44acb0,void,float,float)(x,y);FN(0x449c70,void,void)();}
}
