namespace paint {
static constexpr uint8_t letter_p[]={6,5,6,4,4};
static constexpr uint8_t digits[4][5]={{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1}};
static constexpr float inks[4][3]={{1.f,.71f,.12f},{.91f,.10f,.99f},{.08f,.86f,1.f},{.16f,1.f,.42f}};
// Seeded spray-paint artwork by Death Road Together, a697232.
static void tag(int solid_sprite,int seat,float center_x,float center_y,float pixel,uint64_t seed,float fade=1.f){
    uint64_t r=seed*0x9E3779B97F4A7C15ull|1;
    auto next=[&]{r^=r<<13;r^=r>>7;r^=r<<17;return r;};
    const float *c=inks[seat];
    const float dark[3]={c[0]*.55f,c[1]*.55f,c[2]*.55f},rim[3]={c[0]*.3f,c[1]*.3f,c[2]*.3f};
    const float light[3]={(c[0]+1)*.5f,(c[1]+1)*.5f,(c[2]+1)*.5f};
    const float x0=std::round(center_x/pixel)-7.f,y0=std::round(center_y/pixel)-6.f;
    FN(0x409c60,void,double)(0.);
    auto px=[&](float gx,float gy,const float *col,float a){
        float x=std::round((x0+gx)*pixel),y=std::round((y0+gy)*pixel),s=std::ceil(pixel);
        FN(0x409d20,void,float,float,float,float)(col[0],col[1],col[2],a*fade);
        FN(0x409ca0,void,double,double)(x+s*.5f,y+s*.5f);
        FN(0x409d00,void,double)(s/16.);FN(0x409d10,void,double)(s/16.);
        mission::draw_sprite(solid_sprite,0);
    };
    // the blob: a 14x12 ellipse with a bumpy edge
    float bumps[12];for(auto &b:bumps)b=float(next()%100)/100.f*1.6f-.6f;
    bool inside[12][14]={};
    for(int gy=0;gy<12;gy++)for(int gx=0;gx<14;gx++){
        float dx=(gx-6.5f)/6.f,dy=(gy-5.5f)/5.f;
        int angle=int((std::atan2(dy,dx)+3.14159265f)/(2*3.14159265f)*12.f)%12;
        if(dx*dx+dy*dy<=1.f+bumps[angle]*.35f)inside[gy][gx]=true;
    }
    // drips: from the lower half of the blob, down 3-9 pixels, 1-2 wide, a bead at the end
    struct Drip{int x,from,len;};Drip drips[4];int count=0;
    int want=2+int(next()%3);
    for(int i=0;i<want;i++){
        int x=2+int(next()%10),bottom=0;
        for(int gy=0;gy<12;gy++)if(inside[gy][x])bottom=gy;
        int len=3+int(next()%7);
        if(bottom)drips[count++]={x,bottom,len};
    }
    auto paint=[&](int gx,int gy){
        if(gy>=0&&gy<12&&gx>=0&&gx<14&&inside[gy][gx])return true;
        for(int i=0;i<count;i++){auto d=drips[i];
            if((gx==d.x||(d.len>5&&gx==d.x+1&&gy<d.from+d.len-1))&&gy>d.from&&gy<=d.from+d.len)return true;
            if(gy==d.from+d.len+1&&(gx==d.x||gx==d.x+1))return true;}
        return false;
    };
    // the rim, then the paint (darker on its lower/right edge), then the light
    for(int gy=-1;gy<24;gy++)for(int gx=-1;gx<16;gx++){
        if(paint(gx,gy))continue;
        if(paint(gx+1,gy)||paint(gx-1,gy)||paint(gx,gy+1)||paint(gx,gy-1))px(gx,gy,rim,.9f);
    }
    for(int gy=0;gy<24;gy++)for(int gx=0;gx<16;gx++){
        if(!paint(gx,gy))continue;
        px(gx,gy,(!paint(gx,gy+1)||!paint(gx+1,gy))?dark:c,1.f);
    }
    const int hi[5][2]={{4,2},{5,2},{3,3},{4,3},{3,4}};
    for(auto &h:hi)if(inside[h[1]][h[0]])px(h[0],h[1],light,1.f);
    // overspray: a few loose specks around the blob
    for(int i=0;i<5;i++){
        float a=float(next()%628)/100.f,d=7.5f+float(next()%30)/10.f;
        px(std::round(6.5f+std::cos(a)*d),std::round(5.5f+std::sin(a)*d*.8f),c,.85f);
    }
    // The original mod identifies a voter by text as well as colour.
    const float lettering[3]={c[0]*.09f,c[1]*.09f,c[2]*.09f};
    for(int row=0;row<5;row++)for(int col=0;col<7;col++){
        if(col==3)continue;
        int bits=col<3?letter_p[row]:digits[seat][row];
        if(bits&(4>>(col%4)))px(4+col,4+row,lettering,1.f);
    }
}

}
