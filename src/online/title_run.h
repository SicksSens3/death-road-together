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

static void rectangle(float x,float y,float w,float h,float shade,float opacity){
    mission::set_position(x+w*.5f,y+h*.5f,1.);
    FN(0x409d00,void,double)(w/16.);
    FN(0x409d10,void,double)(h/16.);
    FN(0x409d20,void,float,float,float,float)(shade,shade,shade,opacity);
    mission::draw_sprite(*(const int*)0x86c88c+63,0);
}

static void text(const char *s,float x,float y,float scale,float shade=1.f){
    mission::set_position(x,y,scale);
    FN(0x409d20,void,float,float,float,float)(shade,shade,shade,1.f);
    FN(0x474b80,void,const char*,int)(s,0);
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
        text("?",x,y-14*scale,scale,.6f);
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
    const float panel_w=.37f*w,panel_h=(checkpoint.count?.247f:.098f)*h;
    const float left=.722f*w-panel_w*.5f,top=.332f*h;
    if(!free_area(.722f,(top+panel_h*.5f)/h,panel_w/w,panel_h/h,nullptr,nullptr,true))return;
    const float font=std::min(h/390.f,w/700.f);
    const float pad=10.f*font,px=std::max(1.f,std::round(font)),x=left+pad,inner=panel_w-2*pad;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,sizeof(turtle));

    // The road, the translucent card, and its contents use the game's normal sprite batches.
    FN(0x47c7d0,void,void)();
    rectangle(left,top,panel_w,panel_h,0.f,.78f);
    rectangle(left,top,panel_w,px,.56f,.92f);
    rectangle(left,top+panel_h-px,panel_w,px,.56f,.92f);
    rectangle(left,top+px,px,panel_h-2*px,.56f,.92f);
    rectangle(left+panel_w-px,top+px,px,panel_h-2*px,.56f,.92f);
    if(checkpoint.count)rectangle(x,top+panel_h-17.f*font,inner,px,.52f,.9f);
    FN(0x47c7d0,void,void)();
    text("CURRENT RUN",x,top+9.f*font,font,.74f);
    if(!checkpoint.count)text("NO SAVED RUN",x,top+23.f*font,font*1.45f);
    else{
        char label[64];
        const int days=checkpoint.destination<0?-1:checkpoint.destination+1-checkpoint.day;
        if(days>0&&days<=99)snprintf(label,sizeof(label),"%d %s TO CANADA",days,days==1?"DAY":"DAYS");
        else if(days==0)snprintf(label,sizeof(label),"CANADA IS NEXT");
        else snprintf(label,sizeof(label),"DAY %d",checkpoint.day);
        text(label,x,top+20.f*font,font*2.12f);
        for(int i=0;i<checkpoint.count;i++)
            portrait(checkpoint.crew[i],x+(i+.5f)*inner/4.f,top+panel_h-44.f*font,font*2.12f);
        const int items=*(const int*)0x86c89c;
        const int offsets[]={1,12,8};
        const char *names[]={"FOOD","GAS","MEDS"};
        for(int i=0;i<3;i++){
            const float sx=x+i*inner/3.f,sy=top+panel_h-29.f*font;
            if(items>0){mission::set_position(sx+5.f*font,sy+3.f*font,font*1.05f);mission::draw_sprite(items+offsets[i],0);}
            const int amount=checkpoint.supplies[i];
            if(amount>=0)snprintf(label,sizeof(label),"%s %d",names[i],amount);
            else snprintf(label,sizeof(label),"%s --",names[i]);
            text(label,sx+13.f*font,sy,font*1.12f);
        }
        snprintf(label,sizeof(label),"%d %s ON THE ROAD",checkpoint.count,checkpoint.count==1?"SURVIVOR":"SURVIVORS");
        text(label,x,top+panel_h-12.f*font,font*.92f,.76f);
    }
    FN(0x47c7d0,void,void)();
    memcpy((void*)0x4d10c0,turtle,sizeof(turtle));
}
}
