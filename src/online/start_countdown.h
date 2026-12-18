// Host-selected start countdown. Only its remaining seconds cross the network.
namespace start_countdown {
static uint64_t deadline,starting_lobby;
static uint8_t shown;

static void reset(){deadline=starting_lobby=0;shown=0;}
static void begin(){
    starting_lobby=lobby_id;
    deadline=GetTickCount64()+(lobby_id?drnet::StartCountdownSeconds*1000:300);
}
static bool sync_peer(Peer &p){
    return !shown||send_packet(p,Type::StartCountdown,&shown,sizeof(shown));
}
static void receive(uint8_t seconds){shown=seconds;}
static void show(uint8_t seconds){
    if(seconds==shown)return;
    shown=seconds;
    broadcast(Type::StartCountdown,&shown,sizeof(shown));
}
static void tick(){
    if(!deadline)return;
    const uint64_t now=GetTickCount64();
    if(lobby_id!=starting_lobby||(lobby_id&&!hosting)){reset();return;}
    if(!at_title()){
        // The selector closes after scheduling. Once visible, leaving the title cancels the count.
        if(!shown&&now<deadline&&!party_active)return;
    }else if(!party_active){
        if(now<deadline){
            if(lobby_id)show(uint8_t((deadline-now+999)/1000));
            return;
        }
        if(lobby_id)show(0);
        reset();log_line("Start Game countdown finished.");enter_run();return;
    }
    if(lobby_id)show(0);
    if(!party_active)fair::decided=false;
    reset();
}
static void text_at(const char *text,float x,float y,float scale,const float rgb[3],float shadow,float alpha=1.f){
    mission::set_position(x+shadow,y+shadow,scale);
    FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,.8f*alpha);
    FN(0x474b80,void,const char*,int)(text,1);
    mission::set_position(x,y,scale);
    FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],alpha);
    FN(0x474b80,void,const char*,int)(text,1);
}
static void draw(){
    if(!lobby_id||party_active||host_setting_up)return;
    if(!shown){
        if(fair::practice){
            const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
            uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
            static const float warning[]={1.f,.79f,.4f};
            text_at("Cheats on: this run won't count toward progress.",w*.5f,h*.335f,w/490.f,warning,w/740.f);
            memcpy((void*)0x4d10c0,keep,sizeof(keep));
        }
        return;
    }
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
    char text[4];snprintf(text,sizeof(text),"%u",shown);
    const float scale=native*7.f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    static const float gold[3]={1.f,.85f,.25f},white[3]={1.f,1.f,1.f};
    text_at(text,w*.5f,h*.42f,scale,gold,scale*.35f);
    text_at("STARTING GAME",w*.5f,h*.42f+5.f*scale,native*1.3f,white,native*.65f);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
}
