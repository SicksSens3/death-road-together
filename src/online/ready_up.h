// Ready up (Death Road Together). READY UP in the lobby's action row toggles your ready; your vote tag on
// your card is faded until you're ready and solid when you are. When everyone in the lobby (two or more)
// is ready, a 5 second countdown shows in the middle of every screen, and then the host's game goes on
// as if START GAME was pressed. Anyone un-readying (or leaving) stops it.
// Guests send ReadyUp (their ready, 0/1); the host keeps everyone's and sends ReadyState (the mask of
// ready seats and the seconds left, 0 = no countdown).
namespace ready {
static uint8_t mask;          // ready seats (host: the truth; guest: the host's last word)
static uint8_t seconds;       // countdown shown (0 = none)
static uint64_t count_start;  // host: when the countdown began
static uint8_t sent_mask=0xff,sent_seconds=0xff;
static int seat_of_self(){if(!lobby_id||hosting)return 0;for(int i=1;i<4;i++)if(seats[i].id==self_id)return i;return -1;}
static bool is_ready(int seat){return seat>=0&&seat<4&&(mask>>seat&1);}
static void reset(){mask=0;seconds=0;count_start=0;sent_mask=sent_seconds=0xff;}
static void toggle(){
    if(!lobby_id||party_active)return;
    if(hosting){mask^=1;return;}
    int me=seat_of_self();if(me<1)return;
    uint8_t want=!is_ready(me);mask^=uint8_t(1u<<me); // (shown at once; the host's word follows)
    send_packet(peers[0],Type::ReadyUp,&want,1);
}
static const char *label(){int me=seat_of_self();return is_ready(me)?"READY!":"READY UP";}
static bool receive(Peer &peer,const drnet::Packet &p){
    if(p.type==Type::ReadyUp){
        if(!hosting||p.body[0]>1)return false;
        int seat=1+int(&peer-peers);
        if(party_active)return true;
        if(p.body[0])mask|=uint8_t(1u<<seat);else mask&=uint8_t(~(1u<<seat));
        return true;
    }
    if(hosting||p.body[0]>15||p.body[1]>5)return false;
    mask=p.body[0];seconds=p.body[1];return true;
}
// every tick (host): keep the mask to who's here, run the countdown, tell the guests
static void tick(){
    if(!lobby_id){reset();return;}
    if(!hosting)return;
    // everyone in the lobby ready (bots always are: only players are counted) starts the run in the picked mode
    uint8_t here=0;int players=0;for(int i=0;i<4;i++)if(occupied(i)){here|=uint8_t(1u<<i);++players;}
    mask&=here;
    bool all=players>=1&&mask==here&&!party_active;
    auto now=GetTickCount64();
    if(!all){count_start=0;seconds=0;}
    else{
        if(!count_start)count_start=now;
        uint64_t gone=now-count_start;
        if(gone>=5000){count_start=0;seconds=0;mask=0;log_line("Everyone is ready: starting.");start_selected_run();}
        else seconds=uint8_t(5-gone/1000);
    }
    if(mask!=sent_mask||seconds!=sent_seconds){
        sent_mask=mask;sent_seconds=seconds;uint8_t body[2]={mask,seconds};broadcast(Type::ReadyState,body,2);
    }
}
// the countdown, big in the middle of the screen in the game's font (drawn from the first lobby card)
static void draw_countdown(){
    if(!seconds)return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
    char text[4];snprintf(text,sizeof(text),"%u",seconds);
    float scale=native*7.f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    for(int shadow=1;shadow>=0;shadow--){
        mission::set_position(w*.5f-3.f*scale+shadow*scale*.35f,h*.42f+shadow*scale*.35f,scale);
        if(shadow)FN(0x409d20,void,float,float,float,float)(0,0,0,.8f);
        else FN(0x409d20,void,float,float,float,float)(1.f,.85f,.25f,1.f);
        FN(0x474b80,void,const char*,int)(text,0);
    }
    mission::set_position(w*.5f-40.f*native,h*.42f+12.f*scale,native*1.6f);
    FN(0x474b80,void,const char*,int)("EVERYONE'S READY",0);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
}
