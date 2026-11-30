// Guest particles (Death Road Together): the host's blood, gore, sparks and other particles on the
// guests' views.
//
// The game keeps particles in a ring of 1024 at 0x6e3de0, 0xe8 bytes each: +4 the sprite, +0x14/+0x18/+0x1c
// the world position, +0x38 the angle, +0x40/+0x44/+0x48 the scale (overall, x, y), +0x5c flip, +0x84..
// the colour (rgba), +0xb8 a wait before showing, +0xd4 its update handler (0 = free), +0xe4 its layer.
// Five times a second the host sends every particle that's showing (in packets of 36); a guest keeps the
// last complete set and draws it in its own view: layers up to 3 (blood, floor gore) under the people,
// higher ones over them, lit like the tiles.
namespace particles {
constexpr uintptr_t Ring=0x6e3de0;constexpr size_t Size=0xe8;constexpr int Count=1024;
using drnet::ParticleRec;using drnet::Particles;
static std::vector<ParticleRec> shown,building;
static uint32_t building_frame,shown_frame;static uint8_t building_parts;
static uint32_t frame;static uint64_t sent_at;
static void reset(){shown.clear();building.clear();building_frame=shown_frame=0;building_parts=0;}
static int16_t q(float v,float k){float x=v*k;return int16_t(x>32767?32767:x<-32767?-32767:x);}
static uint8_t u8(float v){float x=v*255.f;return uint8_t(x<0?0:x>255?255:x);}
static void tick(){
    if(!hosting||!party_active||state()!=0x4d1400)return;
    static const bool sketch=getenv("DRTC_TEST_NO_WORLD")!=nullptr;if(!sketch)return; // (the world mirror sends particles now)
    auto now=GetTickCount64();if(now-sent_at<200)return;sent_at=now;
    std::vector<ParticleRec> all;
    for(int i=0;i<Count;i++){
        auto p=(uint8_t*)(Ring+i*Size);
        if(!*(uint32_t*)(p+0xd4)||*(int*)(p+0xb8)>0)continue;
        uint32_t sprite=*(uint32_t*)(p+4);if(!sprite||sprite>0xffff)continue;
        auto f=[&](int o){return *(float*)(p+o);};
        ParticleRec r{};r.sprite=uint16_t(sprite);r.x=q(f(0x14),4);r.y=q(f(0x18),4);r.z=q(f(0x1c),4);
        r.rgba[0]=u8(f(0x84));r.rgba[1]=u8(f(0x88));r.rgba[2]=u8(f(0x8c));r.rgba[3]=u8(f(0x90));
        r.angle=q(f(0x38),64);float s=f(0x40);r.sx=u8(s*f(0x44)/8.f);r.sy=u8(s*f(0x48)/8.f);
        r.layer=*(uint8_t*)(p+0xe4);r.flip=*(uint8_t*)(p+0x5c)?1:0;
        all.push_back(r);
        if(all.size()>=36*14)break; // (at most 14 packets a send)
    }
    ++frame;uint8_t parts=uint8_t((all.size()+35)/36);if(!parts)parts=1;
    for(uint8_t part=0;part<parts;part++){
        Particles m{};m.frame=frame;m.part=part;m.parts=parts;
        size_t from=size_t(part)*36;m.count=uint8_t(std::min<size_t>(36,all.size()>from?all.size()-from:0));
        if(m.count)memcpy(m.recs,&all[from],m.count*sizeof(ParticleRec));
        broadcast(Type::Particles,(uint8_t*)&m,sizeof(m));
    }
}
static bool receive(const drnet::Packet &p){
    if(hosting)return false;
    Particles m;memcpy(&m,p.body,sizeof(m));
    if(!m.parts||m.part>=m.parts||m.count>36||m.parts>14)return false;
    if(m.frame<shown_frame||m.frame<building_frame)return true; // late
    if(m.frame>building_frame){building_frame=m.frame;building.clear();building_parts=0;}
    building.insert(building.end(),m.recs,m.recs+m.count);
    if(++building_parts==m.parts){shown.swap(building);building.clear();shown_frame=building_frame;}
    return true;
}
// guest: draw the layers in [low, high] with the replica's transform (ox, oy, scale)
static void draw(int low,int high,float ox,float oy,float scale,bool lit){
    int sprite_count=FN(0x406960,int,void)();
    for(auto &r:shown){
        if(r.layer<low||r.layer>high||r.sprite>=sprite_count)continue;
        float x=r.x*.25f,y=r.y*.25f,z=r.z*.25f;
        FN(0x409ca0,void,double,double)(ox+x*scale,oy+(y-z)*scale);
        FN(0x409d00,void,double)(scale*r.sx*8.f/255.f);FN(0x409d10,void,double)(scale*r.sy*8.f/255.f);
        FN(0x409c60,void,double)(-r.angle/64.);
        FN(0x409d20,void,float,float,float,float)(r.rgba[0]/255.f,r.rgba[1]/255.f,r.rgba[2]/255.f,r.rgba[3]/255.f);
        if(lit)light::tile(x,y);
        mission::draw_sprite(r.sprite,r.flip);
    }
    FN(0x409c60,void,double)(0.);
}
}
