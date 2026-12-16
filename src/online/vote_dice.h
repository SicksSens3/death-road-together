// The d20 roll-off for a tied vote, drawn on each tied choice's button (ported from Death Road
// Together's vote overlay). A pixel d20 spins and slows down (frames 0-60), lands on its real roll;
// the winner glows gold under a heavenly light from the top corner on its side; the losers go black
// (60-75), crack (70-80) and shatter into falling shards (80-125). The host applies the winner at 130.
// Drawn with the native atlas's solid white tile, in game pixels (u window pixels each).
namespace dice {
static Roll roll{};
static uint64_t started;
constexpr float frame_ms=1000.f/60.f;
constexpr uint64_t length_ms=RollDuration;
static int solid;
static const bool test=getenv("DRTC_TEST_DICE")!=nullptr; // tests only: draw any roll, even without marks
static uint64_t clock_ms(){return hold_since?hold_since:GetTickCount64();}
static uint16_t elapsed(){return uint16_t(std::min<uint64_t>(length_ms,clock_ms()-started));}
static void start(const Roll &r){
    roll=r;started=clock_ms()-r.elapsed_ms;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_EXIT_CHOICES")){
        char line[96];snprintf(line,sizeof(line),"test: d20 ballot %u pair %u %u winner %u",
            r.id,unsigned(r.rolls[0]),unsigned(r.rolls[1]),unsigned(r.winner));log_line(line);
    }
#endif
}
static void clear(){roll={};}
static bool rolling(uint32_t id){return roll.id&&roll.id==id&&elapsed()<length_ms;}
static int d20(){
    uint32_t v=0;
    if(BCryptGenRandom(nullptr,(PUCHAR)&v,sizeof(v),BCRYPT_USE_SYSTEM_PREFERRED_RNG))v=uint32_t(GetTickCount64()*2654435761u);
    return int(v%20)+1;
}
static void rect(float x,float y,float w,float h,float r,float g,float b,float a){
    if(w<=0||h<=0||a<=0)return;
    FN(0x409d20,void,float,float,float,float)(r,g,b,a);
    FN(0x409ca0,void,double,double)(x+w*.5,y+h*.5);
    FN(0x409d00,void,double)(w/16.);
    FN(0x409d10,void,double)(h/16.);
    mission::draw_sprite(solid,0);
}
static constexpr uint8_t digits[10][5]={{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
                                        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}};
static void digit(float x,float y,int d,float px,const float *c){
    for(int row=0;row<5;row++)for(int col=0;col<3;col++)
        if(digits[d%10][row]>>(2-col)&1)rect(x+col*px,y+row*px,std::ceil(px),std::ceil(px),c[0],c[1],c[2],1.f);
}
// A pointy hexagon of circumradius r rotated by a (the d20's outline): is (x, y) inside?
static bool inside(float x,float y,float a,float r){
    float c=std::cos(a),s=std::sin(a),rx=x*c+y*s,ry=-x*s+y*c;
    return std::fabs(rx)<=r*.866f&&std::fabs(ry)+std::fabs(rx)*.577f<=r;
}
static float seg(float px,float py,float ax,float ay,float bx,float by){
    float dx=bx-ax,dy=by-ay,k=std::clamp(((px-ax)*dx+(py-ay)*dy)/(dx*dx+dy*dy),0.f,1.f);
    return std::sqrt((px-ax-k*dx)*(px-ax-k*dx)+(py-ay-k*dy)*(py-ay-k*dy));
}
static void mix(float *out,const float *a,const float *b,float k){for(int i=0;i<3;i++)out[i]=a[i]+(b[i]-a[i])*k;}
// The winner's blessing: a wide soft cone of god-rays from the top corner on its side of the screen,
// shining diagonally down onto it, with sparks drifting down the light. Rows are batched into runs.
static void blessing(float gcx,float gcy,float u,float t){
    float tl=t-60.f,gw=FN(0x404e00,float,void)()/u,gh=FN(0x404e20,float,void)()/u;
    float sx0=gcx>gw*.5f?gw+30.f:-30.f,sy0=-40.f;
    float ax=gcx-sx0,ay=gcy-sy0,dist=std::sqrt(ax*ax+ay*ay),aim=std::atan2(ay,ax);
    float half=.16f*std::min(1.f,tl/10.f);
    if(half<=0)return;
    for(float y=0;y<gh;y+=2){
        float run_x=-1,run_a=0;int run_c=0;
        auto flush=[&](float end){if(run_x>=0){float a=run_a/16.f;
            if(run_c)rect(run_x*u,y*u,(end-run_x)*u,std::ceil(2*u),1.f,.98f,.88f,a);
            else rect(run_x*u,y*u,(end-run_x)*u,std::ceil(2*u),1.f,.86f,.45f,a);}run_x=-1;};
        for(float x=0;x<gw;x+=2){
            float dx=x-sx0,dy=y-sy0,d=std::sqrt(dx*dx+dy*dy),q=0;int c=0;
            if(d<dist+18){
                float off=std::fabs(std::atan2(dy,dx)-aim);
                if(off<half){
                    float k=1-off/half,rays=.65f+.35f*std::sin(off*90.f+t*.04f);
                    float near_=std::clamp(d/dist,.2f,1.f),end=d>dist?1-(d-dist)/18.f:1.f;
                    float a=k*k*rays*near_*end*.42f;
                    if(a>.03f){q=std::round(a*16.f);c=k>.75f;}
                }
            }
            if(q!=run_a||c!=run_c||run_x<0){flush(x);if(q>0){run_x=x;run_a=q;run_c=c;}}
        }
        flush(gw);
    }
    for(int k=0;k<14;k++){
        float f=std::fmod(t*.6f+k*7.3f,50.f)/50.f,spread=std::sin(k*1.9f)*half*.8f;
        float px=sx0+std::cos(aim+spread)*dist*f,py=sy0+std::sin(aim+spread)*dist*f;
        rect(std::round(px)*u,std::round(py)*u,std::ceil(u),std::ceil(u),1.f,1.f,.95f,.9f*f);
    }
}
// Choice i's die, centered on its button (window pixels cx, cy).
static void draw(int i,float cx,float cy,float u){
    if(!roll.id||i<0||i>=8||!roll.rolls[i]||u<=0)return;
    float t=float(elapsed())/frame_ms;
    const float rad=14.f,pi=3.14159265f;
    float gcx=std::round(cx/u),gcy=std::round(cy/u);
    bool won=roll.winner==i;
    float p=std::min(1.f,t/60.f);
    float spin=4*pi*(1-(1-p)*(1-p)*(1-p))+(p<1?i*.5f*(1-p):0.f);
    float dark=won?0.f:std::clamp((t-60.f)/15.f,0.f,1.f);
    static const float black[3]={.07f,.07f,.09f},bone[3]={.95f,.93f,.88f},bone_line[3]={.70f,.67f,.60f},soot[3]={.25f,.25f,.28f};
    float face[3],line[3];const float edge[3]={.10f,.08f,.12f},crack[3]={.35f,.35f,.38f};
    if(won&&t>=60){face[0]=1;face[1]=.88f;face[2]=.42f;line[0]=.85f;line[1]=.6f;line[2]=.1f;}
    else{mix(face,bone,black,dark);mix(line,bone_line,soot,dark);}
    bool broken=!won&&t>=80;float tb=t-80;
    if(broken&&tb>45)return;
    FN(0x409c60,void,double)(0.);
    if(won&&t>=60){
        blessing(gcx,gcy,u,t);
        float a=.35f+.3f*std::sin(t*.25f);
        for(int dy=-19;dy<=19;dy++)for(int dx=-19;dx<=19;dx++)
            if(inside(dx,dy,spin,rad+4)&&!inside(dx,dy,spin,rad+1))rect((gcx+dx)*u,(gcy+dy)*u,std::ceil(u),std::ceil(u),1.f,.8f,.2f,a);
    }
    float tri[3][2];
    for(int k=0;k<3;k++){float a=spin-pi/2+k*2.0944f;tri[k][0]=std::cos(a)*rad*.62f;tri[k][1]=std::sin(a)*rad*.62f;}
    for(int dy=-16;dy<=16;dy++)for(int dx=-16;dx<=16;dx++){
        float x=dx,y=dy;
        if(!inside(x,y,spin,rad))continue;
        const float *col=!inside(x,y,spin,rad-1.3f)?edge:face;
        if(col==face){
            float near_=9;for(int k=0;k<3;k++)near_=std::min(near_,seg(x,y,tri[k][0],tri[k][1],tri[(k+1)%3][0],tri[(k+1)%3][1]));
            if(near_<.6f)col=line;
            if(!won&&t>=70&&(std::fabs(y-x*.4f)<.5f||std::fabs(x+y*.7f-2)<.5f))col=crack;
        }
        float ox=0,oy=0,alpha=1;
        if(broken){ // six shards by angle, flying out and falling
            float sector=std::min(5.f,std::floor((std::atan2(y,x)+pi)/1.0472f));
            float a=sector*1.0472f-pi+.52f,v0=.6f+sector*.08f;
            ox=std::cos(a)*v0*tb;oy=std::sin(a)*v0*tb*.6f+.05f*tb*tb;alpha=std::max(0.f,1-tb/45);
        }
        rect(std::round((gcx+x+ox)*u),std::round((gcy+y+oy)*u),std::ceil(u),std::ceil(u),col[0],col[1],col[2],alpha);
    }
    if(broken)return;
    // the number, big and upright: tumbling faces while it spins, then the real roll
    int shown=t>=60?roll.rolls[i]:((int(t)/4)*7+i*13+5)%20+1;
    const float ink_light[3]={.55f,.55f,.58f},ink_dark[3]={.10f,.08f,.12f};
    const float *ink=dark>.5f?ink_light:ink_dark;
    float sc=2*u,dw=3*sc,gap=sc,total=shown>=10?dw*2+gap:dw;
    float nx=gcx*u-total/2,ny=gcy*u-2.5f*sc;
    if(shown>=10){digit(nx,ny,shown/10,sc,ink);digit(nx+dw+gap,ny,shown%10,sc,ink);}
    else digit(nx,ny,shown,sc,ink);
}
}
