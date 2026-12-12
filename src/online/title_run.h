// Read-only summary of the latest local checkpoint. The save is game-generated
// Forth text, but this preview reads only selected numeric properties.
namespace title_run {
struct Member {
    Character look{};
    uint8_t pet=0;
    Member(){memcpy(look.name,"Survivor",9);memset(look.tint,255,sizeof(look.tint));}
};
struct Checkpoint {
    Member crew[4];
    int count=0,day=-1,destination=-1;
    int supplies[3]={-1,-1,-1};
};

static void read_look(Member &m,const char *field,double value){
    if(!std::isfinite(value)||value<0||value>65535)return;
    auto &c=m.look;
    struct Field {const char *name;uint8_t *value;uint8_t max;};
    const Field fields[]={
        {".female!",&c.female,1},{".bodytype!",&c.body,255},{".pet!",&m.pet,2},
        {".large!",&c.large,1},
        {".headtype!",&c.parts[0],255},{".hattype!",&c.parts[1],255},
        {".glassestype!",&c.parts[2],255},{".facetype!",&c.parts[3],255},
        {".hairtype!",&c.parts[4],255},{".torsotype!",&c.parts[5],255},
        {".legstype!",&c.parts[6],255},{".skincolour!",&c.skin,255},{".haircolour!",&c.hair,255},
        {".specialtype!",&c.special,255},{".specialbody!",&c.specialBody,255}
    };
    for(const auto &f:fields)if(!strcmp(field,f.name)){
        if(value<=f.max)*f.value=uint8_t(value);
        return;
    }
    if(!strcmp(field,".specialhead!")){
        const auto raw=uint16_t(value);
        if((raw&0x3fff)<=255){c.specialHead=uint8_t(raw&0x3fff);c.headLarge=(raw&0x8000)!=0;}
        return;
    }
    const char *groups[]={".tint.hair.",".tint.skin.",".tint.body."};
    const char channels[]="rgba";
    for(int i=0;i<3;i++)if(!strncmp(field,groups[i],11)&&strlen(field)==13&&field[12]=='!'){
        if(const char *channel=strchr(channels,field[11]);channel&&*channel)
            c.tint[i*4+(channel-channels)]=uint8_t(std::lround(std::min(1.,value)*255));
    }
}

static Checkpoint read_checkpoint(FILE *file){
    Checkpoint result;
    Member appearances[256];
    unsigned members[4]{};
    char line[256],field[64];
    while(fgets(line,sizeof(line),file)){
        if(strlen(line)==sizeof(line)-1&&line[sizeof(line)-2]!='\n'){
            int ch;do{ch=fgetc(file);}while(ch!='\n'&&ch!=EOF);
            continue;
        }
        double value;unsigned index;
        int end=0;
        if(sscanf(line,"%lf %3u #c %63s %n",&value,&index,field,&end)==3&&end&&line[end]=='\0'){
            if(index>0&&index<256)read_look(appearances[index],field,value);
        }else if(sscanf(line,"%lf %1u %63s %n",&value,&index,field,&end)==3&&end&&line[end]=='\0'){
            if(!std::isfinite(value)||value<0)continue;
            if(index<4&&value<256&&!strcmp(field,"team_charid!"))members[index]=unsigned(value);
            else if(value<=999999&&!strcmp(field,"trunk.loot!")){
                if(index==1)result.supplies[0]=int(value);
                if(index==2)result.supplies[1]=int(value);
                if(index==3)result.supplies[2]=int(value);
            }
        }else if(sscanf(line,"%lf road{ ' %63s } <to %n",&value,field,&end)==2&&end&&line[end]=='\0'&&value>=0&&value<=999999){
            if(!strcmp(field,"road-trip-days"))result.day=int(value);
            if(!strcmp(field,"nearcanada-day"))result.destination=int(value);
        }
    }
    for(unsigned id:members)if(id)result.crew[result.count++]=appearances[id];
    return result;
}

static Checkpoint latest_checkpoint(){
    if(!save_dir[0])return {};
    Checkpoint latest;
    FILETIME last{};
    for(int slot=0;slot<3;slot++){
        char path[MAX_PATH];
        const int length=snprintf(path,sizeof(path),"%s\\%d.",save_dir,slot);
        if(length<0||size_t(length)+5>sizeof(path))continue;
        memcpy(path+length,"slot",5);
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if(!GetFileAttributesExA(path,GetFileExInfoStandard,&info)||info.nFileSizeLow<=8)continue;
        memcpy(path+length,"save",5);
        if(!GetFileAttributesExA(path,GetFileExInfoStandard,&info)||info.nFileSizeHigh||
           !info.nFileSizeLow||info.nFileSizeLow>1024*1024||CompareFileTime(&last,&info.ftLastWriteTime)>0)continue;
        FILE *file=fopen(path,"rb");
        if(!file)continue;
        const auto candidate=read_checkpoint(file);
        fclose(file);
        if(candidate.count&&candidate.day>=0){latest=candidate;last=info.ftLastWriteTime;}
    }
    return latest;
}

static void rectangle(float x,float y,float w,float h,float r,float g,float b,float opacity){
    mission::set_position(x+w*.5f,y+h*.5f,1.);
    FN(0x409d00,void,double)(w/16.);
    FN(0x409d10,void,double)(h/16.);
    FN(0x409d20,void,float,float,float,float)(r,g,b,opacity);
    mission::draw_sprite(*(const int*)0x86c88c+63,0);
}

static void header_gradient(float x,float y,float w,float h){
    // The stock menu buttons use this blue fill sprite.
    constexpr int button_fill=0x80;
    if(button_fill>=mission::sprites())return;
    const auto *sprite=*(const uint8_t**)0x86ca3c+32*button_fill;
    const int width=*(const int16_t*)(sprite+4),height=*(const int16_t*)(sprite+6);
    if(width<=0||height<=0)return;
    mission::set_position(x+w*.5f,y+h*.5f,1.);
    FN(0x409d00,void,double)(w/width);
    FN(0x409d10,void,double)(h/height);
    // Use the lobby button's normal tint so hovering it does not recolor the heading.
    static constexpr float blue[]={0.f,.25f,.5f,1.f};
    const auto *button=title_control((void*)toggle);
    const auto *tint=button?reinterpret_cast<const float*>(button+0x40):blue;
    FN(0x409d20,void,float,float,float,float)(tint[0],tint[1],tint[2],tint[3]);
    mission::draw_sprite(button_fill,0);
}

static void frame(float x,float y,float w,float h){
    // The same eight-piece bevel used by the title's native menu controls.
    alignas(4) uint8_t button[0x150]{};
    *(float*)(button+0x10)=-w;*(float*)(button+0x14)=-h; // the frame has no hover target
    const float native=*(const float*)0x4d14ac;
    mission::set_position(x,y,native);
    FN(0x41ca70,void,void*,float)(button,w);
    FN(0x41caf0,void,void*,float)(button,h);
    FN(0x47a950,void,void*,int,int,float)(button,0,0x83,1.f);
}

static void text(const char *s,float x,float y,float scale,int align=0,float r=1.f,float g=1.f,float b=1.f){
    mission::set_position(x+scale*.5f,y+scale*.5f,scale);
    FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,.90f);
    FN(0x474b80,void,const char*,int)(s,align);
    mission::set_position(x,y,scale);
    FN(0x409d20,void,float,float,float,float)(r,g,b,1.f);
    FN(0x474b80,void,const char*,int)(s,align);
}

static void portrait(const Member &member,float x,float y,float scale){
    auto look=member.look;
    // Older checkpoints keep a hairstyle on female models even though their
    // hair comes from the head sprite. Use the pack's default for unavailable parts.
    for(unsigned part=0;part<7;part++)
        if(!drnet::part_in_pack(part,look.parts[part],content_catalog.parts[look.female][part]))look.parts[part]=0;
    if(look.skin>=content_catalog.skin)look.skin=0;
    if(look.hair>=content_catalog.hair)look.hair=0;
    if(member.pet?!mission::pet_valid(member.pet,look.body):!engine_valid(look)){
        text("?",x,y-14*scale,scale,1,.6f,.6f,.6f);
        return;
    }
    auto *ch=FN(0x428ae0,uint8_t*,int)(255);
    uint8_t original[0x2e0];memcpy(original,ch,sizeof(original));memset(ch,0,sizeof(original));
    if(member.pet){
        field(ch,0x96)=member.pet;field(ch,0xbc)=look.body;
        for(int off=0xfc;off<=0x108;off+=4)*(float*)(ch+off)=1.f;
    }else apply_character(ch,look,false);
    for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1.f;
    *(int*)(ch+320)=6;ch[684]=1;
    alignas(4) uint8_t model[0x304]{};
    field(model,0)=601;model[8]=1;model[0x23a]=member.pet?11:0;
    *(int*)(model+0x148)=255;
    mission::set_position(x,y-(member.pet?9.f*scale:0.f),scale);
    FN(0x461a10,void,void*,int)(model,0);
    memcpy(ch,original,sizeof(original));
}

static void draw(){
    if(!at_title()||(lobby_id&&!hosting&&(host_setting_up||party_active)))return;
    static uint64_t next_refresh;
    static Checkpoint checkpoint;
    const uint64_t now=GetTickCount64();
    if(now>=next_refresh){checkpoint=latest_checkpoint();next_refresh=now+1000;}
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    constexpr float center=.742f,top_fraction=.350f;
    const float panel_w=.352f*w,panel_h=(checkpoint.count?.315f:.126f)*h;
    const float left=center*w-panel_w*.5f,top=top_fraction*h,bottom=top+panel_h;
    // The logo still occupies its original widget bounds for the car's layout.
    // Its artwork is drawn above the left menu, outside this card.
    if(!free_area(center,top_fraction+panel_h*.5f/h,panel_w/w,panel_h/h,
                  title_control((void*)title_logo),title_exit_button,true))return;
    const float unit=std::min(h/405.f,w/735.f);
    const float pad=10.f*unit,edge=std::max(1.f,std::round(unit));
    const float x=left+pad,inner=panel_w-2*pad,cx=center*w,header=20.f*unit;
    const float fill_left=left+edge,fill_w=panel_w-2*edge;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,sizeof(turtle));

    // Flush the scenery and the card in order before adding the contents.
    FN(0x47c7d0,void,void)();
    rectangle(fill_left,top+edge,fill_w,panel_h-2*edge,.004f,.058f,.207f,.80f);
    FN(0x47c7d0,void,void)();
    header_gradient(fill_left,top+edge,fill_w,header-edge);
    rectangle(fill_left,top+header,fill_w,edge,.012f,.031f,.079f,1.f);
    if(checkpoint.count){
        rectangle(fill_left,bottom-41.f*unit,fill_w,41.f*unit-edge,.031f,.062f,.128f,.70f);
        rectangle(x,bottom-41.f*unit,inner,edge,.26f,.34f,.47f,.9f);
        rectangle(x,bottom-19.f*unit,inner,edge,.18f,.25f,.39f,.84f);
    }
    frame(cx,top+panel_h*.5f,panel_w,panel_h);
    FN(0x47c7d0,void,void)();

    text("CURRENT RUN",cx,top+11.f*unit,unit*1.32f,1,.92f,.96f,1.f);
    if(!checkpoint.count)text("NO SAVED RUN",cx,top+panel_h*.72f,unit*1.5f,1);
    else{
        char label[64];
        const int days=checkpoint.destination<0?-1:checkpoint.destination+1-checkpoint.day;
        if(days>0&&days<=99)snprintf(label,sizeof(label),"%d %s TO CANADA",days,days==1?"DAY":"DAYS");
        else if(days==0)snprintf(label,sizeof(label),"CANADA IS NEXT");
        else snprintf(label,sizeof(label),"DAY %d",checkpoint.day);
        text(label,cx,top+34.f*unit,unit*2.15f,1,1.f,.89f,.60f);
        const float spacing=inner/4.f;
        for(int i=0;i<checkpoint.count;i++)
            portrait(checkpoint.crew[i],cx+(i-(checkpoint.count-1)*.5f)*spacing,bottom-58.f*unit,unit*2.48f);
        const int items=*(const int*)0x86c89c;
        const int offsets[]={1,12,8};
        const char *names[]={"FOOD","GAS","MEDS"};
        for(int i=0;i<3;i++){
            const float sx=x+i*inner/3.f,sy=bottom-29.f*unit;
            if(items>0){mission::set_position(sx+7.f*unit,sy,unit*1.4f);mission::draw_sprite(items+offsets[i],0);}
            const int amount=checkpoint.supplies[i];
            if(amount>=0)snprintf(label,sizeof(label),"%s %d",names[i],amount);
            else snprintf(label,sizeof(label),"%s --",names[i]);
            const float label_scale=std::min(unit*1.35f,(inner/3.f-18.f*unit)/(5.f*strlen(label)));
            text(label,sx+17.f*unit,sy,label_scale);
        }
        snprintf(label,sizeof(label),"%d %s ON THE ROAD",checkpoint.count,checkpoint.count==1?"SURVIVOR":"SURVIVORS");
        text(label,cx,bottom-11.f*unit,unit*1.14f,1,.72f,.82f,.95f);
    }
    FN(0x47c7d0,void,void)();
    memcpy((void*)0x4d10c0,turtle,sizeof(turtle));
}
}
