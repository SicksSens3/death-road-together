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
}
