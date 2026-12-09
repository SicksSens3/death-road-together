// Ready up (Death Road Together; SicksSens3's 2026-11-30 design, restored on the 2.x base). READY UP in the lobby's
// action row toggles your ready (the button then says READY!), and a ready player's card says READY. When everyone
// in the lobby is ready, a 5 second countdown shows in the middle of every screen ("EVERYONE'S READY"), and then
// the host's game starts the run in the mode picked with GAME MODE: the game's own start screens, as START GAME
// did. Anyone un-readying or leaving stops the countdown.
// Guests send ReadyUp (their ready, 0/1); the host keeps everyone's and sends ReadyState (the mask of ready seats
// and the seconds left, 0 = no countdown). Both are fixed-size and checked (protocol.h, receive below).
namespace ready {
static uint8_t mask;          // ready seats (host: the truth; guest: the host's last word)
static uint8_t seconds;       // countdown shown (0 = none)
static uint64_t count_start;  // host: when the countdown began
static uint8_t sent_mask=0xff,sent_seconds=0xff;
static int seat_of(uint64_t id){for(int i=1;i<4;i++)if(id&&seats[i].id==id)return i;return -1;}
static int seat_of_self(){if(!lobby_id||hosting)return 0;return seat_of(self_id);}
static bool is_ready(int seat){return seat>=0&&seat<4&&(mask>>seat&1);}
static void reset(){mask=0;seconds=0;count_start=0;sent_mask=sent_seconds=0xff;}
static void toggle(){
    if(!lobby_id||party_active)return;
    if(hosting){mask^=1;return;}
    const int me=seat_of_self();if(me<1)return;
    const uint8_t want=!is_ready(me);mask^=uint8_t(1u<<me); // (shown at once; the host's word follows)
    send_packet(peers[0],Type::ReadyUp,&want,1);
}
static const char *label(){return is_ready(seat_of_self())?"READY!":"READY UP";}
static bool receive(Peer &peer,const drnet::Packet &p){
    if(p.type==Type::ReadyUp){
        if(!hosting||p.body[0]>1)return false;
        const int seat=seat_of(peer.peer_id);
        if(seat<1||party_active)return true; // (not seated yet, or the run already started: nothing to do)
        if(p.body[0])mask|=uint8_t(1u<<seat);else mask&=uint8_t(~(1u<<seat));
        return true;
    }
    if(p.type!=Type::ReadyState||hosting||p.body[0]>15||p.body[1]>5)return false;
    mask=p.body[0];seconds=p.body[1];return true;
}
// Every tick on the host: keep the mask to who's here, run the countdown, tell the guests.
static void tick(){
    if(!lobby_id){reset();return;}
    if(!hosting)return;
    uint8_t here=0;for(int i=0;i<4;i++)if(occupied(i))here|=uint8_t(1u<<i);
    mask&=here;
    if(party_active)mask=0;
    const bool all=here&&mask==here&&at_title();
    const auto now=GetTickCount64();
    if(!all){count_start=0;seconds=0;}
    else{
        if(!count_start)count_start=now;
        const uint64_t gone=now-count_start;
        if(gone>=5000){
            count_start=0;seconds=0;mask=0;log_line("Everyone is ready: starting.");
            enter_run();
        }else seconds=uint8_t(5-gone/1000);
    }
    if(mask!=sent_mask||seconds!=sent_seconds){
        sent_mask=mask;sent_seconds=seconds;const uint8_t body[2]={mask,seconds};broadcast(Type::ReadyState,body,2);
    }
}
static void text_at(const char *text,float x,float y,float scale,const float rgb[3],float shadow){
    mission::set_position(x+shadow,y+shadow,scale);
    FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,.8f);
    FN(0x474b80,void,const char*,int)(text,0);
    mission::set_position(x,y,scale);
    FN(0x409d20,void,float,float,float,float)(rgb[0],rgb[1],rgb[2],1.f);
    FN(0x474b80,void,const char*,int)(text,0);
}
// READY on a ready player's character card, in its top-right corner (the font is 6 units a letter).
static void draw_card_tag(const uint8_t *b,int seat){
    if(!lobby_id||party_active||!is_ready(seat))return;
    const float native=*(float*)0x4d14ac;
    const float x=*(float*)(b+0x10)+*(float*)(b+0x20)*.5f-36.f*native,y=*(float*)(b+0x14)-*(float*)(b+0x24)*.5f+7.f*native;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    static const float green[3]={.35f,1.f,.45f};
    text_at("READY",x,y,native,green,native);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// The countdown, big in the middle of the screen in the game's font (drawn from the first lobby card).
static void draw_countdown(){
    if(!seconds||!lobby_id||party_active)return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),native=*(float*)0x4d14ac;
    char text[4];snprintf(text,sizeof(text),"%u",seconds);
    const float scale=native*7.f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    static const float gold[3]={1.f,.85f,.25f},white[3]={1.f,1.f,1.f};
    text_at(text,w*.5f-3.f*scale,h*.42f,scale,gold,scale*.35f);
    text_at("EVERYONE'S READY",w*.5f-48.f*native*1.6f,h*.42f+12.f*scale,native*1.6f,white,native*1.6f*.5f);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
}
static void ready_toggle(){ready::toggle();}
static const char *ready_label(){return ready::label();}
static bool ready_receive(Peer &p,const drnet::Packet &k){return ready::receive(p,k);}
static void ready_tick(){ready::tick();}
static void ready_card(const uint8_t *b,int seat){ready::draw_card_tag(b,seat);}
static void ready_countdown(){ready::draw_countdown();}
