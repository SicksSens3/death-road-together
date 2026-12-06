// Local pixel art. Each mask includes its own droplets and highlight (+).
// Lettering shares the paint's pixel grid so it stays inside even at small sizes.
namespace paint {
constexpr int width=16,height=22;
static constexpr const char *shape[4][height]={
    { // Gold: rounded top, long middle drip and a shorter right drip.
        ".....#..........","......######....","....##++#####...","...##++#######..",
        "..###+########..",".##############.",".##############.",".##############.",
        "..#############.","..#############.","#..###########..","....###########.",
        "......####.###..","......####.###..","......####..##..",".......###......",
        ".......###......",".......###......","........##......","........##......",
        "........##......",".........#......"
    },
    { // Magenta: offset shoulder narrowing into a thin hooked drip.
        "................","......####......","....##++#####...","...##++#######..",
        "...##+#########.","..#############.",".###############",".###############",
        ".###############","..#############.","#..###########..","....#########...",
        ".#....######....","......#####.....","......####......","......#####.....",
        "......####......","......###.......","......###.......","......##........",
        "......###.......",".......#........"
    },
    { // Cyan: high left crown, sloped shoulder and long right-hand drip.
        "......##........","..#..#####......","....##++####....","...##++######...",
        "..###+########..","..#############.",".##############.","..#############.",
        "..#############.","...############.","....###########.",".....##########.",
        "......#########.","........##.####.","........##.####.","........##.####.",
        ".........######.","...........####.","............###.","............###.",
        ".............###","..............#."
    },
    { // Green: broad crown with two uneven hanging lobes.
        "................","...#....###.....","......######....","....##++#####...",
        "...##++#######..","..###+#########.",".###############",".###############",
        ".##############.","..#############.","..#############.","..#.##########..",
        ".....#########..",".....#########..",".....#########..",".....###.#####..",
        ".....###.#####..","......##.#####..",".......######...","........#####...",
        "........#####...",".........###...."
    }
};
static constexpr uint8_t letter_p[]={6,5,6,4,4};
static constexpr uint8_t digits[4][5]={{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1}};
enum Shade {Empty,Outline,Shadow,Body,Highlight,Letter};
struct Extent {int left,right;}; // right is exclusive, including detached drops
constexpr Extent extent(int seat){
    Extent box{width,0};
    for(int y=0;y<height;y++)for(int x=0;x<width;x++)if(shape[seat][y][x]!='.'){
        box.left=std::min(box.left,x);box.right=std::max(box.right,x+1);
    }
    return box;
}
static constexpr Extent extents[]={extent(0),extent(1),extent(2),extent(3)};
static bool inside(int seat,int x,int y){
    return x>=0&&x<width&&y>=0&&y<height&&shape[seat][y][x]!='.';
}
static Shade shade(int seat,int x,int y){
    if(!inside(seat,x,y))return Empty;
    int row=y-5,col=x-5;
    if(row>=0&&row<5&&col>=0&&col<7&&col!=3){
        int bits=col<3?letter_p[row]:digits[seat][row];
        if(bits&(4>>(col%4)))return Letter;
    }
    if(shape[seat][y][x]=='+')return Highlight;
    if(!inside(seat,x-1,y)||!inside(seat,x+1,y)||!inside(seat,x,y-1)||!inside(seat,x,y+1))return Outline;
    if(!inside(seat,x+2,y)||!inside(seat,x,y+2))return Shadow;
    return Body;
}
static constexpr float inks[4][3]={{1.f,.71f,.12f},{.91f,.10f,.99f},{.08f,.86f,1.f},{.16f,1.f,.42f}};
static void splat(int solid_sprite,int seat,float center_x,float center_y,float pixel){
    const float left=center_x-width*pixel*.5f,top=center_y-height*pixel*.5f;
    const auto &ink=inks[seat];
    // Batch each horizontal run with the native atlas's solid white tile.
    FN(0x409c60,void,double)(0.);
    for(int y=0;y<height;y++)for(int x=0;x<width;){
        int end=x+1;
        Shade tone=shade(seat,x,y);
        while(end<width&&shade(seat,end,y)==tone)++end;
        if(tone!=Empty){
            float k=tone==Letter?.09f:tone==Outline?.36f:tone==Shadow?.67f:1.f;
            float light=tone==Highlight?.60f:0.f;
            FN(0x409d20,void,float,float,float,float)(ink[0]*k+(1-ink[0])*light,
                ink[1]*k+(1-ink[1])*light,ink[2]*k+(1-ink[2])*light,1.f);
            float x0=std::round(left+x*pixel),x1=std::round(left+end*pixel);
            float y0=std::round(top+y*pixel),y1=std::round(top+(y+1)*pixel);
            if(x1>x0&&y1>y0){
                FN(0x409ca0,void,double,double)((x0+x1)*.5f,(y0+y1)*.5f);
                FN(0x409d00,void,double)((x1-x0)/16.f);
                FN(0x409d10,void,double)((y1-y0)/16.f);
                mission::draw_sprite(solid_sprite,0);
            }
        }
        x=end;
    }
}
// Death Road Together's spray-paint tag: a lumpy blob with a darker rim, a highlight, a little overspray
// and 2-4 drips of random lengths ending in a bead, in the voter's colour. Every tag is shaped by its own
// seed (player, vote, choice): they all differ, but each stays still while it's up. 14x12 game pixels
// plus the drips, centred on (center_x, center_y).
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
}

}
