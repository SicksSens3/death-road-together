// Native map drawing first rounds one viewport origin, then translates in tile units.
struct TileProjection {
    drtile::GridOrigin origin;
    uint8_t turtle[96];
    TileProjection(float w,float h,float cx,float cy,float scale):origin(drtile::grid_origin(w,h,cx,cy,scale)){
        set_position(origin.x,origin.y,scale);
        memcpy(turtle,(void*)0x4d10c0,sizeof(turtle));
    }
    void place(int col,int row) const {
        memcpy((void*)0x4d10c0,turtle,sizeof(turtle));
        FN(0x409f10,void,double,double)((col-origin.column)*16.,-(row-origin.row)*16.);
        *(double*)0x4d10d8*=drtile::SeamScale;
        *(double*)0x4d10e0*=drtile::SeamScale;
    }
};
static uint8_t* submit_tile_sprite(int sprite,int batch=0){
    if(sprite<=0||sprite>=sprites())return nullptr;
    auto desc=*(uint8_t**)0x86ca3c+32*sprite;
    if(!*(void**)(desc+0x1c))return nullptr;
    return FN(0x47a720,uint8_t*,void*,int,int)(desc,0,batch);
}
static void orient_tile(uint8_t transform){
    if(transform&1)*(double*)0x4d10d8=-*(double*)0x4d10d8;
    if(transform>>1)FN(0x409c60,void,double)(90.*(transform>>1));
}
// The shown room's water colour (RoomTint::water) for this frame; white without a tint.
static float render_water[3]={1.f,1.f,1.f};
// _map_draw's wet tint: the turtle colour times the water colour, before the layer is drawn and lit.
static void tint_wet_turtle(){
    float* c=(float*)0x4d1110;
    for(int i=0;i<3;++i)c[i]*=render_water[i];
}
// _wet_draw (0x4b9af0) on layer 1 of a wet tile, from the turtle as the tile's layer left it: the colour becomes
// (turtle + water)/2 with half the alpha, the shader lights it as layer 0 (_map_do_tile_lighting(tile,x,y,0,quad),
// so layer 0's black corners apply), then the ripple moves every vertex.
static void draw_wet_overlay(int column,int row,const TileColours* colours,const drtile::Art& art){
    float* c=(float*)0x4d1110;
    for(int i=0;i<3;++i)c[i]=(c[i]+render_water[i])*.5f;
    c[3]*=.5f;
    auto quad=submit_tile_sprite(*(const int*)0x86c88c+0x4f);
    if(!quad)return;
    // _map_do_tile_lighting_ex picks corners by the sign of the turtle's x scale (0x41d0a0 of 0x4d10d8), so the
    // overlay follows whatever flip the tile's layer left in the turtle (a flipped flood floor mirrors them).
    drtile::Pose shade{};shade.transform=uint8_t((art.layers[0].transform&0xf0)|(float(*(const double*)0x4d10d8)<0.f));
    if(colours)colours->apply(quad,shade,true); // unlit (no tint size): the native shader returns before shading
    const auto r=drtile::wet_ripple(column*16+8,row*16+8,*(const uint32_t*)0x530320,*(const float*)0x4d14ac,(const float*)0x952720);
    for(int v=0;v<4;++v){float* p=(float*)(quad+32*v);p[0]=float(p[0]+r.dx);p[1]=float(p[1]+r.dy);}
}
static void draw_tile_art(int sprite,unsigned layer,const drtile::Art& art,int column,int row,bool tile_lighting,const TileColours* colours,uint32_t& draw_rng){
    const auto pose=art.layers[layer];
    if(pose.dx||pose.dy)FN(0x409f10,void,double,double)(pose.dx,-double(pose.dy));
    orient_tile(pose.transform&7);
    const bool water=drtile::wet_tinted(art.features,layer);
    if(water)tint_wet_turtle();
    auto quad=submit_tile_sprite(sprite);
    if(colours)colours->apply(quad,pose,water);
    else if(tile_lighting && (pose.transform>>4))drtile::shade_corners(quad,pose);
    if(!layer||!art.features)return;
    if((art.features&drtile::ShelfItem) && layer==3){
        auto shelf=submit_tile_sprite(sprite+16);if(colours)colours->apply(shelf,pose,water);
    }
    if(art.features&drtile::DoorPanel){
        if(art.panel_x_eighths||art.panel_y_eighths)
            FN(0x409f10,void,double,double)(art.panel_x_eighths/8.,-art.panel_y_eighths/8.);
        auto panel=submit_tile_sprite(sprite+1);if(colours)colours->apply(panel,pose,water);
    }
    const auto base=uintptr_t(*(uint8_t**)0x86ca3c);
    const auto effects=uintptr_t(*(uint8_t**)0x86ca08);
    if(effects<base || (effects-base)%32 || (effects-base)/32>=unsigned(sprites()))return;
    const int first=int((effects-base)/32);
    if(art.features&drtile::ExitLabel){
        float light[3];tile_lights.point_colour(column,row,light);
        FN(0x409d20,void,float,float,float,float)(light[0],light[1],light[2],1.f);
        FN(0x409f60,void,double)(16.);submit_tile_sprite(first+114);
    }else if(art.features&drtile::UnvisitedMarker){
        // _room_link_door_action: lighting at the tile centre with the colour floor at 0.5, then the pulse,
        // with red scaled by 0.4 and blue by 0.8 (double constants).
        float light[3];tile_lights.point_colour_ex(column,row,0.f,.5f,light);
        const float sine=((const float*)0x952720)[drtile::glint_index(*(uint32_t*)0x530320,column,row)];
        const float pulse=drtile::glint_strength(sine);
        FN(0x409d20,void,float,float,float,float)(float(double(pulse)*.4*light[0]),light[1]*pulse,
            float(.8*double(pulse)*light[2]),1.f);
        *(double*)0x4d10d8*=FN(0x405dd0,float,uint32_t*)(&draw_rng);
        *(double*)0x4d10e0*=FN(0x405dd0,float,uint32_t*)(&draw_rng);
        submit_tile_sprite(first+55,1);
    }
}
static void draw_tile_debris(const drtile::Debris& d,const TileProjection& projection,int x,int y){
    if(!d.sprite)return;
    projection.place(x,y);
    float light[3];tile_lights.point_colour(x,y,light);
    FN(0x409d20,void,float,float,float,float)(light[0]*d.red/255.f,light[1]*d.green/255.f,light[2]*d.blue/255.f,1.f);
    FN(0x409f10,void,double,double)(d.dx,d.dy);
    orient_tile(d.transform);
    submit_tile_sprite(d.sprite);
}
