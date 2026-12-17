// Executed only on the game thread. Player inputs carry a fixed phrase and
// a map point. The host supplies the sender, room, timing and loot snap.
namespace teamui {
using namespace drteam;
static Pulse pulse{};
static uint64_t next_send,mark_until,feed_until,accepted[4],last_click;
static bool tags,patterns=true,strip=true,held,ignore_down;
static float mx,my,origin_x,origin_y;
static uint32_t anchor_epoch;
static int anchor_room,selection;
static const char *shape(int seat){return patterns?&"o+x#"[seat]:"";}
static char symbol(int seat){return patterns?*shape(seat):' ';}
struct Sample{int id;uint16_t slots[3];};
static Sample prev[4];
static void reset(){
    memset(prev,0,sizeof(prev));
    pulse={};next_send=mark_until=feed_until=last_click=0;
    held=ignore_down=false;memset(accepted,0,sizeof(accepted));
}
static void init(){
    tags=GetPrivateProfileIntA("Presentation","Names",0,presentation_path)!=0;
    patterns=GetPrivateProfileIntA("Presentation","Shapes",1,presentation_path)!=0;
    strip=GetPrivateProfileIntA("Presentation","Health",1,presentation_path)!=0;
}
static int option(int key,int change){
    bool &flag=key==110?tags:key==111?patterns:strip;
    if(change==1&&WritePrivateProfileStringA("Presentation",key==110?"Names":key==111?"Shapes":"Health",flag?"0":"1",presentation_path))flag=!flag;
    return flag;
}
static uint8_t *location(uint8_t *body){
    using namespace mission;
    if(body&&::field(body,0x54)&&mission_car>0&&mission_car<=drmission::Capacity&&mission_car_epoch==epoch){
        auto car=thing(mission_car);
        if(::field(car,0)==mission_car&&car[4]==body[4])return car;
    }
    return body;
}
static unsigned point(float x){return std::isfinite(x)?unsigned(std::clamp(x,0.f,8191.f)):0;}
static void accept(int seat,Signal v,uint64_t now){
    using namespace mission;
    if(!hosting||!active||!party_active||!valid(v)||seat<0||seat>=4||hold_since||vote_showing()||
       v.epoch!=epoch||now-accepted[seat]<800)return;
    auto p=location(survivor[seat]);
    if(!p||p[4]!=v.room||!in_range(point(*(float*)(p+0x2c)),point(*(float*)(p+0x30)),v))return;
    // Use only live items on the floor in this room. A ping never picks up an item.
    int nearest=17*17;
    if(v.phrase==Look||v.phrase==Loot)for(int i=1;i<=drmission::Capacity;i++){
        auto item=thing(i);
        if(::field(item,0)!=i||item[2]!=3||item[4]!=v.room||::field(item,0x54)||
           (item[3]!=2&&item[3]!=1)||hidden_prop(item[0x13],*(float*)(item+0xcc)))continue;
        int x=point(*(float*)(item+0x2c)),y=point(*(float*)(item+0x30));
        int dx=x-int(v.x),dy=y-int(v.y),d=dx*dx+dy*dy;
        if(d<nearest){nearest=d;pulse.mark={v.epoch,uint16_t(x),uint16_t(y),v.room,Loot};}
    }
    if(nearest==17*17)pulse.mark=v;
    pulse.from=uint8_t(seat);if(!++pulse.serial)++pulse.serial;
    mark_until=now+3800;accepted[seat]=now;next_send=0;
}
static bool receive(Peer &peer,const drnet::Packet &packet){
    auto now=GetTickCount64();
    if(packet.type==Type::TeamSignal){
        Signal s{};if(!hosting||packet.size!=sizeof(s))return false;
        memcpy(&s,packet.body,sizeof(s));
        if(focus_change(s)){peer.team_away=s.x==2;return true;}
        if(!valid(s))return false;
        if(!peer.input_barrier)accept(1+int(&peer-peers),s,now);
        return true;
    }
    Pulse data{};if(hosting||packet.size!=sizeof(data))return false;
    memcpy(&data,packet.body,sizeof(data));if(!valid(data))return false;
    for(auto n:data.notes)if(n.item&&n.item>=weapon_limit)return false;
    if(data.serial!=pulse.serial&&data.mark.phrase)mark_until=now+3800;
    if(data.revision!=pulse.revision&&data.notes[0].item)feed_until=now+3200;
#ifdef DRTC_ROAD_BENCH
    if(data.serial!=pulse.serial&&data.mark.phrase&&getenv("DRTC_FAKE_STEAM"))log_line("test: team ping replicated");
#endif
    pulse=data;
    return true;
}
static void history(){
    using namespace mission;

    Sample current[4]{};
    if(party_active)for(auto &e:crew)if(e.owner&&e.owner<=4&&e.id){
        auto &c=current[e.owner-1];c.id=e.id;memcpy(c.slots,e.weapons,sizeof(c.slots));
    }
    for(int i=0;i<4;i++){
        auto &old=prev[i],&cur=current[i];
        if(cur.id&&old.id==cur.id)for(int k=0;k<3;k++)for(int put=0;put<=1;put++){
            auto &a=put?cur.slots:old.slots,&b=put?old.slots:cur.slots;
            if(!gained(a,b,k)||b[k]>1025||b[k]>=weapon_limit)continue;
            memmove(pulse.notes+1,pulse.notes,3*sizeof(Note));pulse.notes[0]={b[k],uint8_t(i),uint8_t(put)};
            ++pulse.revision;feed_until=GetTickCount64()+3200;
        }
        old=cur;
    }
}
static void tick(uint64_t now){
    using namespace mission;
    if(!lobby_id)return;
    teamdiag::sample(pulse,now);
    static auto focus=resolve<void*(__cdecl*)()>(GetModuleHandleA("SDL2.dll"),"SDL_GetKeyboardFocus");
    bool away=focus&&!focus();
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM"))away=false;
#endif
    if(!hosting&&peers[0].session.phase==drnet::Phase::Ready&&peers[0].team_away!=away){
        Signal status{0,uint16_t(away?2:1),0,0,0};
        if(send_packet(peers[0],Type::TeamSignal,&status,sizeof(status)))peers[0].team_away=away;
    }
#ifdef DRTC_ROAD_BENCH
    static bool captured;
    if(!captured&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TEAM_REPORT")&&pulse.epoch){
        captured=true;teamdiag::copy();log_line("test: generated team report");
    }
    static bool sent;
    if(!hosting&&!sent&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_TEAM_REPORT")&&pulse.epoch&&local_slot()==1&&pulse.team[1].state==1){
        auto &p=pulse.team[1];Signal sig{pulse.epoch,p.x,p.y,p.room,Help};
        sent=send_packet(peers[0],Type::TeamSignal,&sig,sizeof(sig));
    }
#endif
    if(!hosting)return;
    if(now<next_send)return;
    next_send=now+(active?250:800);
    pulse.epoch=active?epoch:0;pulse.waiting=away?1:0;
    if(!party_active){memset(pulse.notes,0,sizeof(pulse.notes));pulse.revision=0;}
    history();
    if(mark_until<=now||pulse.mark.epoch!=pulse.epoch)pulse.mark={};
    for(int i=0;i<4;i++){
        auto &m=pulse.team[i];m={};
        if(!seats[i].id)continue;
        if(i){
            auto &p=peers[i-1];
            SteamNetConnectionRealTimeStatus_t status{};
            if(p.connection&&sockets->GetConnectionRealTimeStatus(p.connection,&status,0,nullptr)==k_EResultOK)
                m.ms=uint16_t(std::clamp(status.m_nPing,0,9999));
            if(!pulse.waiting&&(p.team_away||!p.connection||(p.last_message&&now>p.last_message+2800)))pulse.waiting=i+1;
        }
        if(!active)continue;
        auto a=survivor[i];if(!a||a[4]>=200){m.state=3;continue;}
        auto pose=a[0x23a];a=location(a);
        m.x=uint16_t(point(*(float*)(a+0x2c)));m.y=uint16_t(point(*(float*)(a+0x30)));
        m.room=a[4];m.state=pose==10?2:1;
    }
    broadcast(Type::TeamPulse,(const uint8_t*)&pulse,sizeof(pulse));
}
static void label(const char *s,float x,float y,float z,int seat=-1){
    float rgb[4]={1,1,1,1};if(seat>=0&&seat<4)FN(0x4319c0,void,float*,int)(rgb,seat);
    eventvote::settle_text(s,x,y,z,rgb[0],rgb[1],rgb[2]);
}
static void note(int i,float x,float y,float s){
    auto n=pulse.notes[i];if(!n.item||n.item>=weapon_limit)return;
    auto name=FN(0x4be5e0,const char*,int)(n.item);if(!name)return;
    char line[68];snprintf(line,sizeof(line),"P%d %s %.26s",n.seat+1,n.put?"lost":"took",name);
    label(line,x,y,s,n.seat);
}
static void connection(float width,float y,float z){
    if(!lobby_id)return;
    for(int i=0;i<4;i++)if(seats[i].id){
        char line[42];unsigned ms=pulse.team[i].ms;
        if(!i)snprintf(line,sizeof(line),"%c P1 HOST",symbol(i));
        else if(!ms)snprintf(line,sizeof(line),"%c P%d --",symbol(i),i+1);
        else snprintf(line,sizeof(line),"%c P%d %ums %s",symbol(i),i+1,ms,ms<100?"OK":ms<200?"FAIR":"HIGH");
        label(line,width*(.125f+i*.25f),y,std::min(z,width/448.f),i);
    }
}
static void menu(){
    if(!lobby_id||eventvote::modal())return;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),s=std::max(1.f,*(float*)0x4d14ac);
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,96);
    if(state()==0x4d14fc||(!hosting&&shared_drag::board.menu==shared_drag::Trunk&&!shared_drag::screen&&!mission::panel::view.deployed)){
        for(int i=0;i<4;i++)note(i,w*(i%2?.75f:.25f),h-(19-10*(i/2))*s,std::min(s,w/460.f));
    }else if(ping_enabled&&((at_title()&&!party_active)||state()==0x4d14ec||mission::panel::opened))
        connection(w,7*s,s);
    if(pulse.waiting&&(!mission::active||mission::panel::opened||state()==0x4d14ec)){
        char l[32];snprintf(l,sizeof(l),"WAITING FOR P%u...",unsigned(pulse.waiting));label(l,w/2,18*s,s);
    }
    memcpy((void*)0x4d10c0,saved,96);
}
// Borrow engine controllers by SDL instance ID. Do not remap buttons,
// consume navigation events, or poll a background game window.
static bool stick(float &dx,float &dy){
    auto lib=GetModuleHandleA("SDL2.dll");
    static auto count=resolve<int(__cdecl*)()>(lib,"SDL_NumJoysticks");
    static auto id=resolve<int(__cdecl*)(int)>(lib,"SDL_JoystickGetDeviceInstanceID");
    static auto pad=resolve<void*(__cdecl*)(int)>(lib,"SDL_GameControllerFromInstanceID");
    static auto button=resolve<uint8_t(__cdecl*)(void*,int)>(lib,"SDL_GameControllerGetButton");
    static auto axis=resolve<int16_t(__cdecl*)(void*,int)>(lib,"SDL_GameControllerGetAxis");
    if(!count||!pad||!button||!axis)return false;
    int n=std::clamp(count(),0,8);
    if(!n)return false;
    // The bundled SDL predates SDL_JoystickGetDeviceInstanceID. Resolve
    // indices using short-lived references, never retain an engine pointer.
    static int handles[8],last=-1;
    static uint64_t next;
    if(!id&&(n!=last||GetTickCount64()>=next)){
        static auto supported=resolve<int(__cdecl*)(int)>(lib,"SDL_IsGameController");
        static auto open=resolve<void*(__cdecl*)(int)>(lib,"SDL_GameControllerOpen");
        static auto joystick=resolve<void*(__cdecl*)(void*)>(lib,"SDL_GameControllerGetJoystick");
        static auto instance=resolve<int(__cdecl*)(void*)>(lib,"SDL_JoystickInstanceID");
        static auto close=resolve<void(__cdecl*)(void*)>(lib,"SDL_GameControllerClose");
        if(!supported||!open||!joystick||!instance||!close)return false;
        last=n;next=GetTickCount64()+2000;
        for(int i=0;i<n;i++){
            handles[i]=-1;
            if(supported(i))if(auto p=open(i)){
                if(auto j=joystick(p))handles[i]=instance(j);
                close(p);
            }
        }
    }
    for(int i=0;i<n;i++)if(auto p=pad(id?id(i):handles[i])){
        if(!button(p,8))continue;
        dx=axis(p,2)/32768.f;dy=axis(p,3)/32768.f;return true;
    }
    return false;
}
static void controls(float w,float h,float scale,float ox,float oy,int room,uint32_t epoch,bool enabled){
    auto dll=GetModuleHandleA("SDL2.dll");
    static auto mouse=(unsigned(__cdecl*)(int*,int*))GetProcAddress(dll,"SDL_GetMouseState");
    static auto focus=(void*(__cdecl*)())GetProcAddress(dll,"SDL_GetMouseFocus");
    static auto size=(void(__cdecl*)(void*,int*,int*))GetProcAddress(dll,"SDL_GetWindowSize");
    static auto keyboard=resolve<void*(__cdecl*)()>(dll,"SDL_GetKeyboardFocus");
    static bool using_stick;
    auto win=keyboard?keyboard():nullptr;
    if(!win||!size||!mouse){held=false;ignore_down=true;return;}
    int x=0,y=0,a=0,b=0;size(win,&a,&b);
    float dx=0,dy=0;
    bool pressed=enabled&&stick(dx,dy);
    if(!held)using_stick=pressed;
    bool down=using_stick?pressed:focus&&focus()==win&&(mouse(&x,&y)&2)!=0;
    if(!enabled||a<=0||b<=0||scale<=0||!epoch){held=false;ignore_down=down;return;}
    if(!down)ignore_down=false;
    if(ignore_down)return;
    float px=using_stick?w*.5f:x*w/a,py=using_stick?h*.5f:y*h/b;
    if(using_stick&&!held){
        int seat=local_slot();if(seat<0||seat>3)return;
        px=ox+pulse.team[seat].x*scale;py=oy+pulse.team[seat].y*scale;
    }
    if(down&&!held){
        mx=px;my=py;origin_x=(px-ox)/scale;origin_y=(py-oy)/scale;
        anchor_room=room;anchor_epoch=epoch;held=true;
    }
    if(!held)return;
    if(anchor_room!=room||anchor_epoch!=epoch){held=false;ignore_down=down;return;}
    if(!using_stick)selection=wheel(px-mx,py-my,14*scale);
    else if(down)selection=wheel(dx,dy,.37f);
    if(!down){
        held=false;auto now=GetTickCount64();if(now-last_click<800)return;
        Signal sig{epoch,uint16_t(point(origin_x)),uint16_t(point(origin_y)),uint8_t(room),uint8_t(selection)};
        if(hosting)accept(0,sig,now);
        else if(peers[0].connection)send_packet(peers[0],Type::TeamSignal,&sig,sizeof(sig));
        last_click=now;return;
    }
    float cx=std::clamp(mx,w*.22f,w*.78f),cy=std::clamp(my,h*.24f,h*.76f);
    for(int k=Look;k<=Wait;k++){
        float ang=(k-Help)*1.25663706f,r=k==Look?0:38.f*scale;
        char line[24];snprintf(line,sizeof(line),k==selection?"[ %s ]":"%s",phrases[k]);
        label(line,cx+std::sin(ang)*r,cy-std::cos(ang)*r,scale,k==selection?0:-1);
    }
}
static void field(float ox,float oy,float scale,int room,uint32_t epoch){
    using namespace mission;
    if(!lobby_id||!party_active||room<0||room>=200||!epoch||scale<=0)return;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),s=std::min(scale,w/440.f);
    const uint64_t now=GetTickCount64();
    bool live=!eventvote::modal()&&!hold_since&&!panel::opened&&!npcdlg::guest_viewing()&&!npcdlg::host_viewing();
    int me=local_slot();
    controls(w,h,scale,ox,oy,room,epoch,live&&me>=0&&me<4&&pulse.team[me].state==1);
    if(!live||pulse.epoch!=epoch)return;
    for(int i=0;i<4;i++){
        const auto &p=pulse.team[i];if(!p.state||!seats[i].id)continue;
        const drmission::CrewEntry *e=nullptr;
        for(auto &candidate:crew)if(candidate.owner==i+1&&candidate.id){e=&candidate;break;}
        char line[56];
        if(strip){
            char health[20]="--";if(e)snprintf(health,sizeof(health),"%u HP",unsigned(e->health));
            snprintf(line,sizeof(line),"%c P%d %s%s",symbol(i),i+1,p.state==3?"SPEC":p.state==2?"DOWN":health,p.state!=3&&p.room!=room?" / ROOM":"");
            label(line,54*s,h-(40-i*10)*s,s,i);
        }
        if(p.state==3||room!=p.room)continue;
        auto pos=edge(ox+p.x*scale,oy+p.y*scale,w,h,23*s);
        if(pos.arrow&&i!=me){
            snprintf(line,sizeof(line),"%c P%d %c",pos.arrow,i+1,symbol(i));
            label(line,pos.x,pos.y,s,i);
        }else if(tags&&e&&!pos.arrow){
            auto look=crew_look(*e);
            snprintf(line,sizeof(line),"%c P%d %.12s",symbol(i),i+1,look.name);
            label(line,pos.x,std::max(20*s,pos.y-32*scale),s,i);
        }
    }
    if(pulse.waiting){char l[32];snprintf(l,sizeof(l),"WAITING FOR P%u...",unsigned(pulse.waiting));label(l,w/2,31*s,s);}
    if(now<feed_until)note(0,w/2,h-17*s,s);
    if(pulse.mark.phrase&&now<mark_until){
        const auto &v=pulse.mark;char msg[44];
        snprintf(msg,sizeof(msg),"P%u  %s%s",unsigned(pulse.from+1),phrases[v.phrase],room==v.room?"":" / OTHER ROOM");
        label(msg,w/2,43*s,s,pulse.from);
        if(room==v.room){
            auto pos=edge(ox+v.x*scale,oy+v.y*scale,w,h,20*s);
            char pin[8]="[ + ]";if(pos.arrow)snprintf(pin,sizeof(pin),"[%c]",pos.arrow);
            label(pin,pos.x,pos.y-5*s,s,v.phrase==Loot?-1:pulse.from);
        }
    }
}
}