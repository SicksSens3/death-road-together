namespace eventvote {
using namespace drvote;
static Ballot ballot;
static uint32_t sequence,last_remote;
static Open prompt{},host_prompt{};
static Text host_parts[34]{};
// Protocol 35: the event's picture (vote.h Icon). The guest draws a character in its own spare slot 236 (220-235
// are the road's drawing cache, 240-243 the panels'), kept and put back when the event closes.
static Icon host_icon{},icon{};
static uint64_t icon_since;
constexpr int IconSlot=236;
static uint8_t icon_slot_saved[0x2e0];static bool icon_slot_held;
static Marks marks{};
#include "vote_paint.h"
#include "vote_splat_sfx.h"
static int particles;
static constexpr unsigned flight_ms=drpaint::FlightMs,impact_ms=drpaint::ImpactMs;
static uint64_t launched[4];
static bool sounded[4];
static int pending_choice=-1;
static void *splat_wav;
static bool splat_wav_checked;
struct NativeWave {
    int32_t channels,sample_rate,bits,frames;
    const int16_t *data;
};
static NativeWave embedded_splat_wav{1,drpaint::SplatSfxRate,16,drpaint::SplatSfxFrames,drpaint::SplatSfxPcm};
static void play_splat_sfx(int seat){
    (void)seat;
    if(!splat_wav_checked){
        splat_wav_checked=true;
        const char *dirs[]={game_dir,save_dir};
        const char *rels[]={"sfx\\vote-splat.wav","vote-splat.wav"};
        for(const char *dir:dirs){
            if(!dir||!*dir)continue;
            for(const char *rel:rels){
                char path[MAX_PATH];
                if(snprintf(path,sizeof(path),"%s\\%s",dir,rel)<int(sizeof(path))){
                    if(void *w=FN(0x40b010,void*,const char*)(path)){splat_wav=w;break;}
                }
            }
            if(splat_wav)break;
        }
    }
    const float sfx_vol=std::clamp(*(const float*)0x4d14b8,0.f,1.f);
    if(sfx_vol<=.001f)return;
    void *wav=splat_wav?splat_wav:(*(const int*)0x4d1120==16?(void*)&embedded_splat_wav:nullptr);
    if(wav&&*(const int*)0x6a9b00!=0){
        if(FN(0x40b5d0,int,void*,float,float,float,int)(wav,sfx_vol*.85f,1.f,0.f,0)>=0){
#ifdef DRTC_ROAD_BENCH
            if(animlog::enabled())animlog::event(animlog::open(save_dir),mission::monotonic_us(),"vote-audio",marks.id,seat,1);
#endif
            return;
        }
    }
#ifdef DRTC_ROAD_BENCH
    if(animlog::enabled())animlog::event(animlog::open(save_dir),mission::monotonic_us(),"vote-audio",marks.id,seat,0);
#endif
    eval_local("sfx{ crunch 450 filt! 0.5 q! 0.4 scale! 0.7 pitch! }");
}
static void load_paint(){
    if(particles)return;
    eval_local("particles_base_id");
    particles=FN(0x425560,int,void*)((void*)0xa3fb20);
}
static Deadline vote_deadline;
static void accept_marks(const Marks &next){
    if(!hosting)vote_deadline.sync(next,hold_since?hold_since:GetTickCount64(),peers[0].heartbeat_rtt_ms);
    auto now=GetTickCount64();
    for(int i=0;i<4;i++){
        if(next.id==marks.id&&next.picks[i]==marks.picks[i])continue;
        launched[i]=next.picks[i]>=0?now:0;
        sounded[i]=false;
    }
    marks=next;
}
static void sound_impacts(bool closing=false){
    int landed=-1;
    for(int i=0;i<4;i++)if(marks.id&&launched[i]&&!sounded[i]&&(closing||GetTickCount64()-launched[i]>=flight_ms)){
        sounded[i]=true;landed=i;
    }
    if(landed>=0)play_splat_sfx(landed);
}
#include "vote_dice.h"
static bool local_voter(unsigned mask){
    int seat=local_slot();return seat>=0&&seat<4&&(mask&(1u<<seat));
}
// Both displays follow the host's settled deadline, including after a reconnect.
static int settle_seconds(){
    const auto now=hold_since?hold_since:GetTickCount64();
    uint64_t end;
    if(hosting){
        if(!ballot.id||ballot.mode!=Timed||pending_choice>=0||dice::roll.id||!all_picked(ballot.members,ballot.picks))return 0;
        end=std::min<uint64_t>(ballot.deadline,now+SettleMs); // (the tick that brings the deadline forward may not have run yet)
    }else{
        if(!prompt.id||prompt.mode!=Timed||dice::roll.id||marks.id!=prompt.id||
           vote_deadline.id!=prompt.id||!all_picked(marks.voters,marks.picks))return 0;
        end=vote_deadline.end;
    }
    return now<end?int((end-now+999)/1000):0;
}
static void settle_text(const char *text,float x,float y,float scale,float r,float g,float b){
    mission::set_position(x+scale*.5f,y+scale*.5f,scale);
    FN(0x409d20,void,float,float,float,float)(0.f,0.f,0.f,.8f);
    FN(0x474b80,void,const char*,int)(text,0);
    mission::set_position(x,y,scale);
    FN(0x409d20,void,float,float,float,float)(r,g,b,1.f);
    FN(0x474b80,void,const char*,int)(text,0);
}
// Drawn with the first choice (top row): a big gold number and "EVERYONE VOTED" under it, centred in the bottom of the
// event's text box, just above the choices (the font is 6 units a letter, 8 high).
static void draw_settle(const uint8_t *first){
    const int left=settle_seconds();
    if(left<=0)return;
    const float n=*(float*)0x4d14ac,w=FN(0x404e00,float,void)();
    const float top=*(float*)(first+20)-*(float*)(first+0x24)*.5f;
    char digit[4];snprintf(digit,sizeof(digit),"%d",left);
    static const char label[]="EVERYONE VOTED";
    const float big=4.f*n,small=1.5f*n;
    const float label_y=top-10.f*n-8.f*small,digit_y=label_y-3.f*n-8.f*big;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    settle_text(digit,w*.5f-3.f*big,digit_y,big,1.f,.85f,.25f);
    settle_text(label,w*.5f-3.f*small*float(sizeof(label)-1),label_y,small,1.f,1.f,1.f);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// _cyoa_btn_choice (0x4329e0) draws a choice only once the event's text has finished typing (shown count >= its
// length) and while two other screen states are clear (the second one only for a plain button, +0xbc zero). The
// tags followed only the ballot, so a voter's tag showed under the text before any choice was there. The addresses
// are read from the native's own instructions, as data() does, since the main mod moves CYOA storage in some builds.
static bool choice_drawn(const uint8_t *b){
    static const bool known=!memcmp((void*)0x432a2b,"\xa1",1)&&!memcmp((void*)0x432a30,"\x39\x05",2)&&
                            !memcmp((void*)0x432a41,"\x8b\x15",2)&&!memcmp((void*)0x432a5c,"\xa1",1);
    if(!known)return true; // not the code we read: draw the tags as before
    auto at=[](uintptr_t code){int *p;memcpy(&p,(void*)code,4);return *p;};
    if(at(0x432a32)<at(0x432a2c)||at(0x432a43))return false;
    return b[0xbc]||!at(0x432a5d);
}
static int choice_button(void *ptr,int event){
    bool can_pick=local_voter(hosting?ballot.members:prompt.members)&&(hosting||prompt.mode!=Host);
    if(event==3&&(!can_pick||pending_choice>=0||dice::roll.id))return 0;
    int result=FN(0x4329e0,int,void*,int)(ptr,event);
    if(event==7&&dice::roll.id&&(dice::test||dice::roll.id==(hosting?ballot.id:prompt.id))){
        auto db=static_cast<uint8_t*>(ptr);int dc=*(int*)(db+4);
        if(dc>=0&&dc<8&&dice::roll.rolls[dc]){
            uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
            dice::solid=particles+63;dice::draw(dc,*(float*)(db+16),*(float*)(db+20),*(float*)0x4d14ac);
            memcpy((void*)0x4d10c0,keep,sizeof(keep));
        }
    }
    if(event==7&&*(int*)(static_cast<uint8_t*>(ptr)+4)==0&&choice_drawn(static_cast<uint8_t*>(ptr)))
        draw_settle(static_cast<uint8_t*>(ptr));
    if(event!=7||!marks.id||marks.id!=(hosting?ballot.id:prompt.id))return result;
    auto b=static_cast<uint8_t*>(ptr);
    if(!choice_drawn(b))return result;
    int choice=*(int*)(b+4);
    float height=*(float*)(b+0x24),width=*(float*)(b+0x20);
    // The native bevel occupies four UI pixels on each edge. Leave two paint
    // pixels of clear button face at that bevel and between visible silhouettes.
    float border=4.f*(*(float*)0x4d14ac);
    float pixel=std::min({height*.44f/14.f,width*.075f/14.f,(height-2*border)/(paint::height+4)});
    if(pixel<=0)return result;
    float gap=std::max(1.f,std::round(2*pixel)),size=14*pixel;
    float left=*(float*)(b+16)-width*.5f+border+gap;
    // The native face ends on an inclusive pixel. Ink extents use exclusive ends.
    float right=std::round(*(float*)(b+16)+width*.5f-border)+1.f-gap;
    auto now=GetTickCount64();
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    for(int i=3;i>=0;i--)if(marks.picks[i]==choice){
        const auto &ink=paint::extents[i];
        float dest=right-(ink.right-paint::width*.5f)*pixel;
        right-=(ink.right-ink.left)*pixel+gap;
        const uint64_t elapsed=now>=launched[i]?now-launched[i]:0;
        const uint64_t seed=uint64_t(i+1)*1000003u+uint64_t(marks.id)*7919u+uint64_t(choice)*31u;
        float y=*(float*)(b+20);
        if(elapsed<flight_ms){
            const float t=float(elapsed)/float(flight_ms);
            const float travel=std::max(size*6.5f,width*.48f);
            const float start_x=std::max(left-size*1.5f,dest-travel);
            const float start_y=y+(i%2==0?1.f:-1.f)*height*.35f;
            const float rise=std::max(height*.95f,size*2.2f);
            paint::flight(particles+63,i,start_x,start_y,dest,y,rise,pixel,t,seed);
        }else{
            const auto st=drpaint::sample_impact(elapsed-flight_ms);
            paint::tag(particles+63,i,dest,y,pixel,seed,1.f,st.sx,st.sy,st.flash,st.drip);
            if(st.burst<1.f)paint::burst(particles+63,i,dest,y,pixel,st.burst,seed^0x517cc1b727220a95ull);
        }
    }
    memcpy((void*)0x4d10c0,saved,sizeof(saved));
    return result;
}
static void decorate_choices(){
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);
        if(*(uintptr_t*)(b+0xe4)!=0x4329e0)continue;
        if(!local_voter(hosting?ballot.members:prompt.members)||(!hosting&&prompt.mode==Host)){
            b[0xbe]=1;
            for(int c=0;c<3;c++){((float*)(b+0x30))[c]=.65f;((float*)(b+0x40))[c]=.34f;}
        }
        *(void**)(b+0xe4)=(void*)choice_button;
    }
}
static void publish_marks(uint64_t at){
    static uint64_t refresh=0;
    const auto update=snapshot(ballot,at);
    const bool changed=update.id!=marks.id||update.voters!=marks.voters||
        memcmp(update.picks,marks.picks,sizeof(marks.picks));
    if(changed||(ballot.mode==Timed&&at>=refresh)){
        accept_marks(update);
        broadcast(Type::VoteMarks,(uint8_t*)&marks,sizeof(marks));
        refresh=at+1000;
    }
}
static char body[5200],labels[8][80];
static unsigned receivedParts;
static HeldPanel held_panel;
static bool displayed,resolving,local_menu,administrative;
// Protocol 40: after a vote closes, the host's game keeps its panel up until it opens the next page (the same panel,
// _cyoa_start over its resume state) or closes it: back to the road, or the loadout screen and a fade into a location.
// The guest keeps its own panel up until the host is back on its road (lingering), so it doesn't show the road
// while the host doesn't. host_away is the host's RoadHud.away.
static bool lingering,host_away;static uint64_t linger_since;
static int mode,seconds=drvote::DefaultSeconds;
// Local preferences are the only values ever written to multiplayer.ini.
static Rules remote_rules{};
static uint64_t sample_after;
static char config[MAX_PATH];
static int feature_count=-1,feature_low[MaxFeatureRules],feature_high[MaxFeatureRules];
static int rule_pop(){return FN(0x425560,int,void*)((void*)0xa3fb20);}
static bool feature_schema(){
    if(feature_count>=0)return feature_count<=int(MaxFeatureRules);
    if(!game_mode){feature_count=0;return true;}
    eval_local("dr-fs-bounds");
    feature_count=rule_pop();
    if(feature_count<0||feature_count>int(MaxFeatureRules)){feature_count=MaxFeatureRules+1;return false;}
    bool valid=true;
    for(int i=feature_count-1;i>=0;i--){
        feature_high[i]=rule_pop();feature_low[i]=rule_pop();
        valid &= feature_low[i]>=-32768&&feature_high[i]<=32767&&feature_low[i]<feature_high[i];
    }
    if(!valid)feature_count=MaxFeatureRules+1;
    return valid;
}
// The main mod moves CYOA storage in some builds. Read the game's local
// title destination, then use offsets within that same native structure.
static uint8_t *data(){uint8_t *base;memcpy(&base,(void*)0x433c82,4);return base;}
static int &num(int offset){return *(int*)(data()+offset);}
static bool modal(){return state()==0x4d1354||state()==0x4d1344;}
static void settings(){
    if(config[0])return;
    snprintf(config,sizeof(config),"%s\\multiplayer.ini",config_dir);
    mode=std::clamp<int>(GetPrivateProfileIntA("Events","Mode",0,config),0,2);
    seconds=std::clamp<int>(GetPrivateProfileIntA("Events","Seconds",drvote::DefaultSeconds,config),5,60);
}
static unsigned members();
static void publish_rules(){
    if(!hosting||GetTickCount64()<sample_after)return;
    sample_after=GetTickCount64()+200;
    if(members()==1)return;
    settings();
    eval_local("dr-online-read-rules");
    auto pop=[](){return FN(0x425560,int,void*)((void*)0xa3fb20);};
    int season=pop(),car=pop(),flags=pop();
    Rules current{uint8_t(mode),uint8_t(seconds),uint8_t(flags),
                  uint8_t(std::clamp(car,1,30)),uint8_t(std::clamp(season,0,6))};
    if(!feature_schema())return;
    current.count=uint8_t(feature_count);
    if(feature_count){
        eval_local("dr-fs-snapshot");
        for(int i=feature_count-1;i>=0;i--)current.values[i]=int16_t(std::clamp(rule_pop(),feature_low[i],feature_high[i]));
    }
    for(auto &peer:peers){
        if(peer.session.phase!=drnet::Phase::Ready||!memcmp(&current,&peer.last_rules,sizeof(current)))continue;
        if(send_packet(peer,Type::LobbyRules,&current,sizeof(current)))peer.last_rules=current;
        else close_connection(peer,"Lobby settings send failed");
    }
}
static const char *settings_page(){
    return local_menu&&modal()?(const char*)data():"";
}
static int locked_control(void *button,int event){
    if(event==6||event==7)return FN(0x4329e0,int,void*,int)(button,event);
    return 0;
}
static void lock_controls(){
    const char *page=settings_page();
    bool guest=lobby_id&&!hosting;
    bool voting=!strcmp(page,"MULTIPLAYER SETTINGS")&&(guest||party_active);
    bool cheats=guest&&!strcmp(page,"DEATH ROAD CHEATS");
    bool road=guest&&!strcmp(page,"ROAD CHOICES");
    bool features=!strcmp(page,"FEATURE SETTINGS")&&(guest||party_active);
    if(!voting&&!cheats&&!road&&!features)return;
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);
        if(*(uintptr_t*)(b+0xe4)!=0x4329e0)continue;
        const char *label=*(char**)(b+0xc8);
        if(voting && (drlocal::personal_menu_choice(label) || (guest && label && !strcmp(label,"VIEW HOST RULES"))))continue;
        if((voting&&label&&!strcmp(label,"FEATURE SETTINGS"))||(features&&label&&(!strcmp(label,"PREVIOUS")||!strcmp(label,"NEXT"))))continue;
        if(!label||!strcmp(label,"BACK")||!strcmp(label,"BACK TO GAME")||
           !strncmp(label,"Upgrade warning:",16)||!strncmp(label,"Steam Cloud:",12)||!strcmp(label,"Road Choices")||!strcmp(label,"REFRESH LOBBY ACCESS"))continue;
        b[0xbe]=1; // Native hit testing and controller navigation skip this button.
        for(int c=0;c<3;c++){
            ((float*)(b+0x30))[c]=.65f;
            ((float*)(b+0x40))[c]=.34f;
        }
        *(void**)(b+0xe4)=(void*)locked_control;
    }
}
static void restore_icon_slot(){
    if(!icon_slot_held)return;
    memcpy(FN(0x428ae0,uint8_t*,int)(IconSlot),icon_slot_saved,sizeof(icon_slot_saved));icon_slot_held=false;
}
static void clear_prompt(bool linger=false){
    held_panel.prior.id=0;
    sound_impacts(true);
    linger=linger&&displayed&&modal();
    if((displayed||lingering)&&modal()&&!linger)FN(0x4749f0,void,void)();
    icon={};
    if(linger)linger_since=GetTickCount64();else restore_icon_slot(); // the lingering panel still shows the picture
    lingering=linger;displayed=false;prompt={};marks={};dice::clear();receivedParts=0;body[0]=0;memset(labels,0,sizeof(labels));
}
static void close_host(){
    if(ballot.id)journal::result();
    if(ballot.id)broadcast(Type::VoteClose,(uint8_t*)&ballot.id,4);
    ballot={};marks={};dice::clear();resolving=false;pending_choice=-1;
}
static void clean(char *dst,size_t capacity,const char *s,size_t limit){
    size_t n=0;
    for(size_t i=0;i<limit&&s[i]&&n+1<capacity;i++){
        // _wrap_text_ex (0x4762c0) ends a line at \r as at \n, so the scripts' \r\n (their files' line ends) is two
        // breaks: the gap between the host's paragraphs. Sent as \n, the guest's text breaks the same way.
        if(s[i]=='\r')dst[n++]='\n';
        else if(drvote::text_byte(s[i]))dst[n++]=s[i]; // keeps the font's picture glyphs (portraits, items)
    }
    dst[n]=0;
}
static unsigned members(){
    unsigned mask=1;
    for(int i=1;i<4;i++)if(peers[i-1].connection&&peers[i-1].session.phase==drnet::Phase::Ready)mask|=1u<<i;
    return mask;
}
// UVULA's opening hint page is navigation only when these are its only actions.
// Modes and feature mods can add recruitment, resets or missions to that menu.
static bool hint_navigation(int count,const char *first,const char *second){
    return count==2&&!strcmp(first,"HIT THE ROAD")&&!strcmp(second,"Read another Hint");
}
// The line under the event text that says how this event is decided, the same on every screen ("" for none).
static void vote_footer(char (&out)[48],const Open &o,const char *first,const char *second){
    out[0]=0;
    if(!local_voter(o.members)){
        if(!drlocal::departure_title(o.title)&&!run_ending)snprintf(out,sizeof(out),"\n\nSPECTATING");
    }
    else if(o.mode==First&&(o.count==1||hint_navigation(o.count,first,second)))return;
    else if(o.mode==Timed)snprintf(out,sizeof(out),"\n\nVoting lasts up to %u seconds.",o.seconds);
    else snprintf(out,sizeof(out),"\n\n%s",o.mode==Host?"The host chooses.":"First choice wins.");
}
// The host's own panel is the game's: its footer goes on the end of the native text (0x433d30 appends to it), and
// the panel is laid out again (the countdown at +0x17ac, 0xa6182c: the native's own path to _layout_more, which takes
// the typing length from the text) so the line types out after the event's text as it does on a guest.
static char host_footer[48];
static bool native_text_ends(const char *tail){
    const char *text=(const char*)data()+0x5c;
    const size_t n=strnlen(text,0x1387),m=strlen(tail);
    return m&&n>=m&&!memcmp(text+n-m,tail,m);
}
static void add_host_footer(){
    if(!host_footer[0]||native_text_ends(host_footer))return;
    FN(0x433d30,void,const char*)(host_footer);
    if(num(0x17ac)<=0)num(0x17ac)=1;
}
// What the host's event shows beside its text: the game's event scripts set it with cyoa-set-char-icon or
// cyoa-set-image-icon, and the event's layout (_layout_more 0x43351c) puts it on the text button: the draw
// handler at +0xe8 (0x433360 a character, 0x433140 a card) and its value at +0x114 (the character's slot or the
// card's sprite). The card's colour (cyoa-set-image-iconrgb) and the icon hint stay global; their addresses move
// between builds (0xa61848 and 0xa61858 in the runtime's prog.exe, 16 bytes lower in others), so they're read from
// the game's own setters (0x434340 stores the three floats, 0x434360 the hint), as the card's draw handler reads them.
static const float *icon_rgb(int c){
    static const uintptr_t at[3]={0x434346,0x434350,0x43435a};
    if(memcmp((void*)(at[c]-2),"\xd9\x1d",2))return nullptr;
    const float *p;memcpy(&p,(void*)at[c],4);return p;
}
static int icon_hint(){
    if(*(const uint8_t*)0x434364!=0xa3)return 0;
    const int *p;memcpy(&p,(void*)0x434365,4);return *p;
}
static Icon read_icon(uint32_t id,uintptr_t handler,int value){
    Icon i{};i.id=id;i.hint=uint8_t(icon_hint());
    if(handler==0x433140&&value>0&&value<mission::sprites()){
        i.kind=CardIcon;i.image=uint32_t(value);
        for(int c=0;c<3;c++){const float *p=icon_rgb(c);const float f=p?*p:1.f;i.rgb[c]=f>=1?255:f>0?uint8_t(f*255+.5f):0;}
    }else if(handler==0x433360&&value>0&&value<256){
        auto c=FN(0x428ae0,uint8_t*,int)(value);
        if(!c||FN(0x428b10,int,uint8_t*)(c))return i; // the game draws no one for a dead character
        if(field(c,0x96)){
            const unsigned bank=field(c,0x96),bodies=mission::pet_bank_bodies(bank);
            if(bodies){i.kind=PetIcon;i.upper=uint8_t(bank);i.visual=uint16_t(field(c,0xbc)%bodies);}
        }else{
            auto look=describe_world(c);
            if(look.name[0]&&engine_valid(look)&&drnet::valid_character(look)){i.kind=CharacterIcon;i.look=look;}
        }
    }
    if(i.kind==CharacterIcon||i.kind==PetIcon)i.crew_id=uint8_t(value);
    return i;
}
// The guest shows the host's picture with the game's own setters, so the game draws it as it does its own events.
static void apply_icon(){
    if(icon.kind==CardIcon){
        FN(0x434320,void,int)(int(icon.image));
        FN(0x434340,void,float,float,float)(icon.rgb[0]/255.f,icon.rgb[1]/255.f,icon.rgb[2]/255.f);
    }else if(icon.kind==CharacterIcon||icon.kind==PetIcon){
        auto ch=FN(0x428ae0,uint8_t*,int)(IconSlot);
        if(!icon_slot_held){memcpy(icon_slot_saved,ch,sizeof(icon_slot_saved));icon_slot_held=true;}
        memset(ch,0,0x2e0);
        if(icon.kind==PetIcon){field(ch,0x96)=icon.upper;field(ch,0xbc)=icon.visual;}
        else apply_character(ch,icon.look,false);
        for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1.f;
        *(int*)(ch+320)=6;ch[684]=1;
        FN(0x434380,void,int)(IconSlot);
    }else FN(0x433cd0,void,int,void*)(0,nullptr);
    FN(0x434360,void,int)(icon.hint);
}
// The event is laid out on a later frame than the one its ballot opens on: its title button (the one that opens
// the game's menu, action 0x432e90) and text button are made together. Once they're there, the host sends the
// picture (or none); a guest shows the event when it has the text and this. After a second it sends none.
static void send_icon(){
    if(host_icon.id==ballot.id)return;
    bool laid_out=false;uintptr_t handler=0;int value=0;
    for(int k=0;k<*(int*)0x6ca2e0;k++){
        auto b=btn(k);const auto h=*(uintptr_t*)(b+0xe8);
        if(*(uintptr_t*)(b+0xe4)==0x432e90)laid_out=true;
        if(h==0x433360||h==0x433140){handler=h;value=*(int*)(b+0x114);}
    }
    if(!laid_out&&GetTickCount64()-icon_since<1000)return;
    host_icon=read_icon(ballot.id,handler,value);
    broadcast(Type::VoteIcon,(uint8_t*)&host_icon,sizeof(host_icon));
}
static void open_host(){
    npcdlg::close_all();
    int scripted=num(0x13fc);if(scripted<0||scripted>8)return;
    // Native CYOA draws choice zero (OK) when a script supplies no choices.
    int count=std::max(1,scripted);
    auto connected=members();if(connected==1&&(living_seats()&1))return;
    auto mask=connected&living_seats();
    settings();Open o{};o.id=++sequence;if(!o.id)o.id=++sequence;
    // All subsequent confirmations in a profile-management dialogue stay host-only.
    load_paint();
    const char *first=(char*)data()+0x1404;
    bool dialogue=count==1||hint_navigation(count,first,first+0x70);
    o.count=count;o.members=mask;o.mode=administrative?Host:(dialogue?First:mode);o.seconds=seconds;
    if(o.mode==Host&&!(mask&1)){
        if(administrative){FN(0x4749f0,void,void)();administrative=false;return;}
        o.mode=First;
    }
    clean(o.title,sizeof(o.title),(char*)data(),40);
    vote_footer(host_footer,o,first,first+0x70);
    char text[5000];clean(text,sizeof(text),(char*)data()+0x5c,4999);
    // The same event's text opened again (the ballot was closed and reopened) already carries the host's footer.
    if(const size_t n=strlen(text),m=strlen(host_footer);m&&n>=m&&!memcmp(text+n-m,host_footer,m))text[n-m]=0;
    if(!administrative){
        o.note=journal::select_note(text);
        journal::page(o.id,o.title,text,o.note);
    }
    const auto bytes=strlen(text);o.lines=uint8_t((bytes+198)/199);
    ballot={};ballot.id=o.id;ballot.count=count;ballot.members=mask;ballot.mode=o.mode;
    ballot.deadline=GetTickCount64()+1000*seconds;
    host_prompt=o;
    broadcast(Type::VoteOpen,(uint8_t*)&o,sizeof(o));
    host_icon={};icon_since=GetTickCount64();
    for(int i=0;i<o.lines+count;i++){
        Text t{};t.id=o.id;t.index=i;
        if(i<o.lines)memcpy(t.text,text+199*i,std::min<size_t>(199,bytes-199*i));
        else if(!scripted&&!first[0])strcpy(t.text,"OK");
        else clean(t.text,80,first+(i-o.lines)*0x70,79);
        host_parts[i]=t;
        broadcast(Type::VoteText,(uint8_t*)&t,sizeof(t));
    }
    add_host_footer();
}
// The host's panel closed (or the guest left the road, or the host's word never came): the lingering panel goes.
static void end_linger(){
    if(!lingering)return;
    if(modal())FN(0x4749f0,void,void)();
    held_panel.prior.id=0;lingering=false;restore_icon_slot();
}
static bool panel_up(){return displayed||lingering;}
static void display(){
    // Keep the native reveal position and buttons only for the very same
    // visible ballot. Marks and deadlines are restored independently.
    const bool reuse=hold_since&&!verify_returning_run&&lingering&&modal()&&
        held_panel.matches(prompt,icon,body,labels);
    held_panel.prior.id=0;
    if(reuse){
        lingering=false;displayed=true;
#ifdef DRTC_ROAD_BENCH
        if(animlog::enabled())log_line("test: retained ballot on reconnect");
#endif
        return;
    }
    lingering=false; // the next page takes over a lingering panel, as the host's game does
    load_paint();
    if(!strcmp(settings_page(),"ROAD ROSTER"))FN(0x4749f0,void,void)();
    FN(0x433ae0,void,int)(0);
    apply_icon();
    FN(0x433c70,void,const char*)(prompt.title);
    char text[5500],footer[48];
    vote_footer(footer,prompt,labels[0],labels[1]);
    snprintf(text,sizeof(text),"%s%s",body,footer);
    FN(0x433d00,void,const char*)(text);
    for(int i=0;i<prompt.count;i++){
        FN(0x433e00,void*,void)();FN(0x433d90,void,const char*)(labels[i]);
    }
    FN(0x433c60,void,int)(1);displayed=true;
}
// A click on a choice (event 3) starts the game's own "chosen" flash: 0xa61830 counts down, then the panel closes.
// While it's non-zero each choice's per-frame update (event 5, 0x432cd1) disables the button (+0xbe) and marks the
// clicked one chosen (+0xbc). capture() takes the click as a vote and clears the countdown, but the disabled flags
// stayed, so a player couldn't change their vote (the owner, 2026-12-09). Until the vote is decided, a voter's
// choices are opened again; the chosen mark stays, as the last pick's highlight.
static void reopen_choices(){
    if(!local_voter(hosting?ballot.members:prompt.members)||(!hosting&&prompt.mode==Host))return;
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto b=btn(i);
        const auto handler=*(uintptr_t*)(b+0xe4);
        if(handler==0x4329e0||handler==uintptr_t(choice_button))b[0xbe]=0;
    }
}
static void capture(){
    if(npcdlg::local_viewing())return;
    if(!modal()||resolving||!num(0x17a0))return;
    int choice=num(0x179c);
    if(hosting&&ballot.id){
        num(0x17a0)=0;
        if(pending_choice<0&&(ballot.mode!=Timed||GetTickCount64()<ballot.deadline)){ballot.pick(0,choice);reopen_choices();}
    }
    else if(!hosting&&displayed){
        num(0x17a0)=0;
        if(!dice::roll.id&&local_voter(prompt.members)&&prompt.mode!=Host&&choice>=0&&choice<prompt.count){
            Pick p{prompt.id,uint8_t(choice)};send_packet(peers[0],Type::VotePick,&p,sizeof(p));
            reopen_choices();
        }
    }
}
}
static int mission::vote_buttons(int mode){
    int result=FN(0x4794d0,int,int)(mode);eventvote::capture();npcdlg::capture();return result;
}
static bool vote_showing(){return eventvote::ballot.id||eventvote::prompt.id;}
static void dismiss_local_panel(){
    if(eventvote::local_menu&&eventvote::modal())FN(0x4749f0,void,void)();
}
static void refresh_road_roster(bool close){
    if(!strcmp(eventvote::settings_page(),"ROAD ROSTER")){
        if(close)dismiss_local_panel();else eval_local("dr-road-page");
    }
}
static void vote_reset(bool returning){
    using namespace eventvote;
    const char *page=settings_page();
    if(!strcmp(page,"ROAD ROSTER")||!strcmp(page,"FEATURE SETTINGS")||!strcmp(page,"MULTIPLAYER SETTINGS")||!strcmp(page,"DEATH ROAD CHEATS")||!strcmp(page,"ROAD CHOICES"))
        FN(0x4749f0,void,void)();
    remote_rules={};sample_after=0;
    const bool keep=returning&&hold_since&&!hosting&&displayed&&modal()&&
        prompt.id&&prompt.mode==Timed&&icon.id==prompt.id&&!dice::roll.id;
    const Open previous=prompt;
    if(keep){
        held_panel.image=icon;
        memcpy(held_panel.text,body,sizeof(body));
        memcpy(held_panel.choices,labels,sizeof(labels));
    }
    ballot={};clear_prompt(keep);pending_choice=-1;resolving=local_menu=administrative=false;last_remote=0;
    if(keep)held_panel.prior=previous;
}
static int vote_setting(int op,int arg){
    using namespace eventvote;
    if(op==30){local_menu=true;return 0;}
    if(op==33){administrative=true;return 0;}
    settings();if((lobby_id&&!hosting)||party_active)return 0;
    sample_after=0;
    if(op==28)mode=(mode+1)%3;
    else if(op==29&&(arg==5||arg==-5))seconds=std::clamp(seconds+arg,5,60);
    char value[8];snprintf(value,sizeof(value),"%d",op==28?mode:seconds);
    return WritePrivateProfileStringA("Events",op==28?"Mode":"Seconds",value,config)!=0;
}
static const char *vote_setting_text(){
    using namespace eventvote;
    settings();static char text[40];
    bool guest=lobby_id&&!hosting;
    if(guest&&!remote_rules.seconds)return "Waiting for host settings.";
    const char *names[]={"Timed vote","Host choice","First choice"};
    snprintf(text,sizeof(text),"%s | Timer %d seconds",names[guest?remote_rules.mode:mode],guest?remote_rules.seconds:seconds);return text;
}
static int guest_rule(int field){
    using namespace eventvote;
    if(!lobby_id||hosting||!remote_rules.seconds)return 0;
    if(field>=0&&field<=5)return (remote_rules.flags>>field)&1;
    if(field==6)return remote_rules.car;
    if(field==7)return remote_rules.season;
    if(field>=9&&field<9+remote_rules.count)return remote_rules.values[field-9];
    return field==8;
}
static bool vote_receive(Peer &peer,const drnet::Packet &p){
    using namespace eventvote;
    if(p.type==Type::LobbyRules){
        auto rule=mission_value<Rules>(p);
        if(hosting||!lobby_id||!rule.valid())return false;
        if(!feature_schema()||!rule.matches(feature_count,feature_low,feature_high))return false;
        if(!memcmp(&rule,&remote_rules,sizeof(rule)))return true;
        remote_rules=rule;
        if(game_mode){
            const char *page=settings_page();
            if(!strcmp(page,"MULTIPLAYER SETTINGS"))eval_local("dr-multiplayer-settings");
            else if(!strcmp(page,"DEATH ROAD CHEATS"))eval_local("dr-peer-cheat-page");
            else if(!strcmp(page,"FEATURE SETTINGS"))eval_local("dr-feature-screen");
            else if(!strcmp(page,"ROAD CHOICES"))eval_local("dr-guest-road-rules");
        }
        return true;
    }
    if(!game_mode||!mission::installed)return false;
    if(p.type==Type::VotePick){
        auto v=mission_value<Pick>(p);
        if(!hosting||!v.id||v.id>sequence||v.choice>=8)return false;
        if(!ballot.id||v.id!=ballot.id||resolving||pending_choice>=0)return true;
        if(ballot.mode==Timed&&GetTickCount64()>=ballot.deadline)return true;
        int seat=1+int(&peer-peers);
        if(!(living_seats()&(1u<<seat))||!(ballot.members&(1u<<seat)))return true;
        return ballot.pick(seat,v.choice);
    }
    if(hosting||!party_active||(!guest_on_road&&!town_session))return false;
    if(p.type==Type::VoteRoll){
        auto r=mission_value<Roll>(p);
        if(dice::roll.id||!valid_roll(r,prompt,marks))return false;
        load_paint();dice::start(r);return true;
    }
    if(p.type==Type::VoteMarks){
        auto v=mission_value<Marks>(p);
        if(!valid_marks(v,prompt))return false;
        accept_marks(v);return true;
    }
    if(p.type==Type::VoteOpen){
        auto o=mission_value<Open>(p);
        if(prompt.id||!o.id||o.id<=last_remote||!o.count||o.count>8||!o.seconds||o.seconds>60||
            o.members>15||o.mode>First||o.lines>26||!o.note.valid()||!plain(o.title))return false;
        npcdlg::clear_guest_ui();
        prompt=o;last_remote=o.id;vote_deadline={};return true;
    }
    if(p.type==Type::VoteClose){
        if(mission_value<uint32_t>(p)!=prompt.id||!prompt.id)return false;
        clear_prompt(guest_on_road&&host_away);return true;
    }
    if(p.type==Type::VoteIcon){
        auto i=mission_value<Icon>(p);
        if(!prompt.id||i.id!=prompt.id||icon.id||displayed||!valid_icon(i,unsigned(mission::sprites())))return false;
        if(i.kind==PetIcon&&!mission::pet_valid(i.upper,i.visual))return false;
        if(i.kind==CharacterIcon&&!engine_valid(i.look))return false;
        icon=i;if(receivedParts==unsigned(prompt.lines+prompt.count))display();
        return true;
    }
    if(p.type!=Type::VoteText)return false;
    auto t=mission_value<Text>(p);
    if(!prompt.id||t.id!=prompt.id||t.index!=receivedParts||receivedParts>=unsigned(prompt.lines+prompt.count)||!plain(t.text))return false;
    size_t len=strlen(t.text);
    if(receivedParts<prompt.lines){
        if(strlen(body)+len>4999)return false;
        strcat(body,t.text);
    }else{
        if(len>=80)return false;memcpy(labels[receivedParts-prompt.lines],t.text,len+1);
    }
    if(++receivedParts==unsigned(prompt.lines+prompt.count)){
        journal::page(prompt.id,prompt.title,body,prompt.note);
        if(icon.id)display();
    } // and the picture (Protocol 35)
    return true;
}
// Tests only: DRTC_TEST_VOTE_CLICKS="ms:choice,..." clicks choice buttons (event 3 on the button's own handler, as the
// game's input does) that long after each timed vote's choices first show on this copy, logging each click, or that
// the button was disabled (as the game's input would find it).
static void test_vote_clicks(){
    using namespace eventvote;
    static const char *base_spec=getenv("DRTC_TEST_VOTE_CLICKS");
    const char *spec=base_spec;
    bool summary=false;
#ifdef DRTC_ROAD_BENCH
    // In the campaign fixture P1 may be a spectator. Exercise an eligible
    // guest's real button instead of clicking a disabled host confirmation.
    const char *summary_mode=getenv("DRTC_TEST_SUMMARY_OK");
    if(summary_mode&&getenv("DRTC_FAKE_STEAM")&&modal()){
        const bool guest_turn=!hosting&&displayed&&prompt.id&&!(prompt.members&1)&&
            local_voter(prompt.members)&&prompt.mode==First&&prompt.count==1&&
            !hold_since&&!run_ending&&road_bench::enabled(getenv("DRTC_TEST_NEXT_STOP"));
        summary=hosting?local_voter(ballot.members)&&
            road_bench::summary_driver(summary_mode,ballot.count,(const char*)data()):guest_turn;
    }
    const auto mode=mission::bench_exit_case();
    if(modal()&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_EXIT_CHOICES")&&
       (hosting||mode!=road_bench::ExitCase::Default)){
        const int pick=road_bench::scripted_pick(mode,road_bench::split_exit(getenv("DRTC_TEST_INDOOR_SPLIT")),
                                                   (const char*)data(),hosting);
        if(hosting)spec=pick<0?nullptr:(pick?"2900:1":"2900:0");
        else if(pick>=0)spec=pick?"1250:1":"1250:0";
    }
    if(summary)spec=!strcmp(summary_mode,"observe")?"3000:0":"1250:0";
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_WALK_OUT")&&modal()&&
       !strncmp((const char*)data(),"LEAVING",7))spec="350:1";
#endif
    if(!spec||!modal())return;
    const uint32_t id=hosting?ballot.id:prompt.id;
    if(!id||(!summary&&(hosting?ballot.mode:prompt.mode)!=Timed)||(!hosting&&!displayed))return;
    static uint32_t seen;static uint64_t since;static unsigned done;
    const uint64_t now=GetTickCount64();
    if(seen!=id){seen=id;since=0;done=0;}
    if(!since){
        for(int i=0;i<*(int*)0x6ca2e0;i++)if(*(uintptr_t*)(btn(i)+0xe4)==uintptr_t(choice_button)&&choice_drawn(btn(i)))since=now;
        if(!since)return;
    }
    unsigned n=0;
    for(const char *s=spec;*s;n++){
        const unsigned ms=unsigned(strtoul(s,const_cast<char**>(&s),10));const int c=*s==':'?atoi(++s):-1;
        while(*s&&*s!=',')++s;if(*s)++s;
        if(n<done)continue;
        if(now-since<ms)return;
        done=n+1;
        for(int i=0;i<*(int*)0x6ca2e0;i++){
            auto b=btn(i);
            if(*(uintptr_t*)(b+0xe4)!=uintptr_t(choice_button)||*(int*)(b+4)!=c)continue;
            char l[80];
            if(b[0xbe]){ // the game's input skips a disabled button, so a player's click wouldn't reach it either
                snprintf(l,sizeof(l),"test: vote %u choice %d disabled at %u ms",id,c,unsigned(now-since));log_line(l);continue;
            }
            const int r=choice_button(b,3);
            snprintf(l,sizeof(l),"test: vote %u clicked %d at %u ms (%d)",id,c,unsigned(now-since),r);log_line(l);
        }
    }
}
// Tests only (DRTC_TEST_VOTE_LOG): the event panel as this copy's game has it, whenever it changes: modal, title,
// text length and its last 60 bytes, the choice count, the chosen countdown, and the host's ballot or guest's prompt.
static void log_panel(){
    static const bool on=getenv("DRTC_TEST_VOTE_LOG")!=nullptr;
    if(!on)return;
    using namespace eventvote;
    struct Seen {bool modal;size_t length;int count,chosen;uint32_t ballot;char title[41];} now{};
    now.modal=modal();
    const char *text=(const char*)data()+0x5c;now.length=strnlen(text,0x1387);
    now.count=num(0x13fc);now.chosen=num(0x17a0);now.ballot=hosting?ballot.id:prompt.id;
    clean(now.title,sizeof(now.title),(const char*)data(),40);
    static Seen seen{};
    if(now.modal==seen.modal&&now.length==seen.length&&now.count==seen.count&&(now.chosen!=0)==(seen.chosen!=0)&&
       now.ballot==seen.ballot&&!strcmp(now.title,seen.title))return;
    seen=now;
    char tail[64];clean(tail,sizeof(tail),text+(now.length>60?now.length-60:0),60);
    for(char *c=tail;*c;c++)if(*c=='\n')*c='|';
    char l[240];snprintf(l,sizeof(l),"test: panel modal %d title \"%s\" text %u \"...%s\" choices %d chosen %d %s %u displayed %d",
        int(now.modal),now.title,unsigned(now.length),tail,now.count,now.chosen,hosting?"ballot":"prompt",now.ballot,int(displayed));
    log_line(l);
}
static void vote_tick(){
    using namespace eventvote;
#ifdef DRTC_ROAD_BENCH
    // Catch P2's next admitted press between receipt and the native read.
    // Use a real second ballot, leaving the queue and packet clocks alone.
    if(hosting&&mission::active&&party_active&&!run_ending&&mission::installed&&
       getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_BALLOT_QUEUE")){
        static uint32_t first_epoch,second_epoch;
        if(ballot.id&&mission::epoch&&peers[0].input_ticks>=430)first_epoch=mission::epoch;
        auto hero=mission::survivor[1];
        if(first_epoch==mission::epoch&&second_epoch!=first_epoch&&!ballot.id&&!modal()&&
           hero&&peers[0].latch.queued[drmission::PressAttack]&&mission::panel::in_mission()){
            second_epoch=first_epoch;
            mission::as_player(hero,"mission{ cyoa-leave-location }");
        }
    }
#endif
    log_panel();
    if(getenv("DRTC_TEST_VOTE_CLICKS")&&hosting&&ballot.id){ // tests only: the host's tally as it changes
        static Marks logged{};
        if(memcmp(&logged,&marks,sizeof(marks))){logged=marks;char l[96];
            snprintf(l,sizeof(l),"test: marks %u: %d %d %d %d",marks.id,marks.picks[0],marks.picks[1],marks.picks[2],marks.picks[3]);log_line(l);}
    }
    test_vote_clicks();
    if(!lobby_id||run_ending)return;
    publish_rules();
    lock_controls();
    if(!mission::installed)return;
    sound_impacts();
    if(!hosting){
        if(npcdlg::guest_viewing())return;
        // (The host's loadout screen before a location waits on its player, so the last resort is a minute.)
        if(lingering&&(!modal()||!host_away||!guest_on_road||GetTickCount64()-linger_since>=60000))end_linger();
        if(displayed&&modal())decorate_choices();
        if(static const char *tv=getenv("DRTC_TEST_GUEST_VOTE");tv&&displayed&&prompt.id&&prompt.count>1&&!dice::roll.id&&
           local_voter(prompt.members)&&prompt.mode==Timed){ // tests only: the guest votes for this choice (0-based) once per timed vote
#ifdef DRTC_ROAD_BENCH
            if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_WALK_OUT")&&modal()&&
               !strncmp((const char*)data(),"LEAVING",7))return;
#endif
            static uint32_t voted;
            int c=std::clamp(atoi(tv),0,int(prompt.count)-1);
#ifdef DRTC_ROAD_BENCH
            if(mission::bench_exit_case()!=road_bench::ExitCase::Default)return;
            if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_EXIT_CHOICES")){
                const int pick=road_bench::exit_pick(road_bench::split_exit(getenv("DRTC_TEST_INDOOR_SPLIT")),prompt.title);
                if(pick>=0&&pick<prompt.count)c=pick;
            }
#endif
            if(voted!=prompt.id){voted=prompt.id;Pick p{prompt.id,uint8_t(c)};send_packet(peers[0],Type::VotePick,&p,sizeof(p));
                char l[64];snprintf(l,sizeof(l),"test: guest voted %d",c);log_line(l);}
        }
        return;
    }
    if(npcdlg::host_viewing())return;
    if(!modal()){mission::dialogue_seat=-1;local_menu=administrative=false;close_host();return;}
    if((!in_shared_run&&!town_session)||!party_active||local_menu){close_host();return;}
    if(resolving){
        if(num(0x17a0))return;
        close_host(); // The previous local handler opened a subsequent text event.
    }
    if(!ballot.id)open_host();
    if(!ballot.id)return;
    send_icon();
    if(pending_choice<0)ballot.members=members()&living_seats();
    capture();
    decorate_choices();
    auto now=GetTickCount64();
    if(pending_choice<0){
        ballot.settle(now); // everyone has picked: decided in 3 seconds (vote.h SettleMs)
        publish_marks(now);
        pending_choice=ballot.result(now);
        if(pending_choice==Ballot::Tie){
            Roll r{};r.id=ballot.id;
            r.winner=uint8_t(roll_off(ballot.tie_mask(),r.rolls,dice::d20));
            pending_choice=r.winner;dice::start(r);broadcast(Type::VoteRoll,(uint8_t*)&r,sizeof(r));
        }
    }
    if(dice::rolling(ballot.id))return;
    if(pending_choice>=0){
        int winner=pending_choice;
        for(int i=0;i<4;i++)if(marks.picks[i]==winner&&now-launched[i]<flight_ms+impact_ms)return;

#ifdef DRTC_ROAD_BENCH
        const auto mode=mission::bench_exit_case();
        if((mode==road_bench::ExitCase::Stay||mode==road_bench::ExitCase::Split)&&
           !strcmp((const char*)data(),"OH NO!")){
            log_line(winner?"test: resolved Just GO":"test: resolved Stay");
            if(!winner)mission::bench_regroup=mission::epoch;
        }
#endif
        journal::pick(winner);
        num(0x13e8)=num(0x13ec);num(0x179c)=winner;num(0x17a4)=winner;
        num(0x17a0)=1;resolving=true;
    }
}
