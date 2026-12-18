// Included in journal. Reuse the winning roll's rays without touching its clock or RNG.
static void start_awards(){
    reveal=0;
    for(auto &s:book.score)if(s.name[0]){reveal=GetTickCount64();break;}
}
// Native character layers can contain baked color, including hair, pets and
// rare outfits. Convert the textured pixel after tinting, for this draw only.
// Older GL drivers still use the muted character tints and the skull.
static void draw_actor(const title_run::Member &actor,float x,float y,float scale,bool fallen){
    if(!fallen){title_run::portrait(actor,x,y,scale);return;}
    constexpr GLenum fragment=0x8804,ascii=0x8875,binding=0x8677,length=0x8627;
    using Gen=void(APIENTRY *)(GLsizei,GLuint*);
    using Bind=void(APIENTRY *)(GLenum,GLuint);
    using Source=void(APIENTRY *)(GLenum,GLenum,GLsizei,const void*);
    using Get=void(APIENTRY *)(GLenum,GLenum,GLint*);
    static HGLRC context;
    static GLuint program;
    static Bind bind_program;
    static Get get_program;
    if(context!=wglGetCurrentContext()){
        context=wglGetCurrentContext();program=0;
        auto extensions=(const char*)glGetString(GL_EXTENSIONS);
        if(extensions&&strstr(extensions,"GL_ARB_fragment_program")){
            auto gen=(Gen)wglGetProcAddress("glGenProgramsARB");
            auto source=(Source)wglGetProcAddress("glProgramStringARB");
            bind_program=(Bind)wglGetProcAddress("glBindProgramARB");
            get_program=(Get)wglGetProcAddress("glGetProgramivARB");
            if(gen&&source&&bind_program&&get_program){
                static constexpr char body[]=
                    "!!ARBfp1.0\nTEMP col;\n"
                    "TEX col, fragment.texcoord[0], texture[0], 2D;\n"
                    "MUL col, col, fragment.color;\n"
                    "DP3 result.color.xyz, col, {0.24,0.47,0.09,0.0};\n"
                    "MOV result.color.w, col.w;\nEND";
                GLint old=0,n=0;get_program(fragment,binding,&old);
                gen(1,&program);bind_program(fragment,program);
                source(fragment,ascii,sizeof(body)-1,body);
                get_program(fragment,length,&n);
                bind_program(fragment,old);
                if(n<=0)program=0;
            }
        }
    }
    if(!program){title_run::portrait(actor,x,y,scale,true);return;}
    FN(0x47c7d0,void,void)();
    GLint old=0;get_program(fragment,binding,&old);
    GLboolean enabled=glIsEnabled(fragment);
    bind_program(fragment,program);glEnable(fragment);
    title_run::portrait(actor,x,y,scale);
    FN(0x47c7d0,void,void)();
    if(!enabled)glDisable(fragment);
    bind_program(fragment,old);
}
static bool award_screen(){
    if(!reveal)return false;
    Layout l(.84f);
    const uint64_t age=GetTickCount64()-reveal;
    constexpr unsigned duration=3400;
    int order[4]{},n=0;
    for(int i=0;i<4;i++)if(book.score[i].name[0])order[n++]=i;
    if(age>=n*duration){reveal=0;return false;}
    int slot=int(age/duration),seat=order[slot];
    unsigned ms=unsigned(age%duration);
    const auto &s=book.score[seat];
    auto prize=drjournal::prize(book.score,seat);
    const char *titles[]={"Biggest Killer","Best Scavenger","Most Helpful","Closest Call",
                          "Still Standing","Road Warrior","Zombie Fighter","Supply Scout","Road Crew"};
    char name[64],stat[80],page[64];
    snprintf(name,sizeof(name),"P%d   %s",seat+1,s.name);
    snprintf(page,sizeof(page),"ROAD AWARDS     %d / %d",slot+1,n);
    switch(prize){
        case drjournal::Slayer:case drjournal::Fighter:snprintf(stat,sizeof(stat),"Zombies killed   %u",s.kills);break;
        case drjournal::Scavenger:case drjournal::Finder:snprintf(stat,sizeof(stat),"Finds   %u",s.items);break;
        case drjournal::Helper:snprintf(stat,sizeof(stat),"Ammo handoffs   %u",s.gifts);break;
        case drjournal::Close:strcpy(stat,"Reached 1 HP and lived");break;
        case drjournal::Survivor:strcpy(stat,"No lives lost");break;
        case drjournal::Traveller:snprintf(stat,sizeof(stat),"Road pixels   %u",s.travel);break;
        default:strcpy(stat,"Together on the Death Road");
    }
    rect(0,0,l.w,l.h,menu::black,.52f);
    menu::panel(l,19,7,268,164);
    menu::button(l,21,9,264,21);
    menu::button(l,21,148,264,21);
    for(int i=0;i<n;i++){
        int x=153+54*i-27*(n-1),k=order[i];
        bool current=i==slot;
        auto &avatar=cast.member[k];
        bool fallen=!book.score[k].alive&&(avatar.name[0]||book.score[k].deaths);
        unsigned trim=fallen?0x9c9ca6:menu::player(k);
        l.box(x-14,73,28,2,0x29273a);
        if(current)l.box(x-12,73,24,1,trim);
        if(current)eventvote::dice::blessing(l.x/l.u+x,l.y/l.u+55,l.u,60.f+ms/16.667f);
        if(avatar.name[0]){
            title_run::Member m;
            m.look=avatar.model();m.pet=avatar.pet;
            draw_actor(m,l.x+x*l.u,l.y+65*l.u,l.u*(current?1.40f:1.12f),fallen);
        }else l.line("?",x,56,1.3f,paper);
        if(fallen)l.line("\xe7",x+17,47,1.36f,menu::white);
        char tag[]={'P',char('1'+k),0};
        l.line(tag,float(x),82,.9f,trim);
        if(current)menu::focus(l,x-13,76,26,12,menu::player(k));
    }
    l.line(page,153,19,1.f,menu::white);
    auto actor=cast.member[seat].name;
    if(actor[0])snprintf(name,sizeof(name),"P%d  %.19s  /  %.20s",seat+1,s.name,actor);
    l.line(name,153,96,strlen(name)>32?.84f:1.f,menu::white);
    if(ms>360){
        l.line(titles[prize],153,115,1.55f,menu::yellow);
        l.line(stat,153,134,.95f,menu::cyan);
    }
    l.line("ENTER  NEXT      ESC  REPORT",153,158,.84f,menu::white);
    return true;
}
