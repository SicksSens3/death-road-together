// Run from the standalone Steam probe. All six endpoints are local to this process.
static bool exchange(Peer &sender, Peer &receiver, Type type, const void *payload, size_t bytes){
    if(!send_packet(sender,type,payload,bytes))return false;
    sockets->FlushMessagesOnConnection(sender.connection);
    auto deadline=GetTickCount64()+1500;
    do {
        SteamNetworkingMessage_t *msg=nullptr;
        int count=sockets->ReceiveMessagesOnConnection(receiver.connection,&msg,1);
        if(count<0)return false;
        if(count==1){
            drnet::Packet packet{};
            bool ok=drnet::decode(msg->m_pData,msg->m_cbSize,packet)&&packet.type==type
                &&packet.size==bytes&&!memcmp(packet.body,payload,bytes)&&receiver.session.accept(packet);
            if(ok&&type==Type::SeatUpdate){drnet::Seat seat{};ok=drnet::read_seat(packet.body,seat);}
            msg->Release();return ok;
        }
        sockets->RunCallbacks();Sleep(1);
    }while(GetTickCount64()<deadline);
    return false;
}
static bool test_local_party(){
    Peer host[3]{},guest[3]{};
    drnet::Seat roster[4]{};
    roster[0].id=self_id;
    bool ok=true;
    for(int i=0;i<3&&ok;i++){
        ok=sockets->CreateSocketPair(&host[i].connection,&guest[i].connection,false,nullptr,nullptr);
        if(!ok)break;
        configure_lanes(host[i].connection);
        configure_lanes(guest[i].connection);
        uint8_t seed[16]{uint8_t(i+1)};
        host[i].session.begin(true,dr_content_fingerprint,seed);
        guest[i].session.begin(false,dr_content_fingerprint,seed);
        roster[i+1].id=(uint64_t(1)<<56) | (uint64_t(1)<<52) | (uint64_t(1)<<32) | unsigned(i+2); // Fixture label only.
        auto &pick=roster[i+1].character;snprintf(pick.name,sizeof(pick.name),"Buddy %d",i+2);
        ok=exchange(host[i],guest[i],Type::Challenge,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Hello,dr_content_fingerprint,32)
            &&exchange(host[i],guest[i],Type::Ready,dr_content_fingerprint,32)
            &&exchange(guest[i],host[i],Type::Pick,&pick,sizeof(pick));
    }
    for(int i=0;i<3&&ok;i++){
        for(unsigned slot=0;slot<4&&ok;slot++){
            uint8_t body[drnet::SeatBytes];drnet::write_seat(body,slot,roster[slot]);
            ok=exchange(host[i],guest[i],Type::SeatUpdate,body,sizeof(body));
        }
        uint8_t town=1,award[]={1,2},end=0;
        ok=ok&&exchange(host[i],guest[i],Type::Activity,&town,1)
            &&exchange(host[i],guest[i],Type::Award,award,2)
            &&exchange(host[i],guest[i],Type::Activity,&end,1);
    }
    for(int i=0;i<3;i++){
        if(host[i].connection)sockets->CloseConnection(host[i].connection,0,nullptr,false);
        if(guest[i].connection)sockets->CloseConnection(guest[i].connection,0,nullptr,false);
    }
    return ok;
}
struct NetProfileMetrics {
    int loss_pct=0,ping_ms=0;
    bool ok=false,false_kick=false;
    unsigned host_accepted=0,host_dropped=0,guest_frames=0,guest_motions=0,motion_bursts_3plus=0;
    double motion_p50=0,motion_p95=0,motion_p99=0,motion_max=0;
    double scene_p50=0,scene_p95=0,scene_max=0;
    double btn_p50=0,btn_p95=0,btn_max=0;
    int64_t host_max_queue_usec=0,host_max_lane0_queue_usec=0;
    int host_max_pend_rel=0,host_max_pend_unrel=0;
    // Measurement diagnostics: probe loop pacing, host-side PlayerMotion decisions and send cadence,
    // and the one-way latency of every host->guest reliable message (used to calibrate the 3-copy bench).
    double tick_p50=0,tick_p95=0,tick_max=0;
    double send_gap_p50=0,send_gap_p95=0,send_gap_max=0;
    double rel_p50=0,rel_p95=0,rel_p99=0,rel_max=0;
    unsigned motion_sent=0,motion_skipped_scene_tick=0,motion_skipped_queue=0,motion_send_failed=0;
    unsigned taps_sent=0,taps_applied=0;
    unsigned rel_hist[21]{}; // 50 ms bins of reliable one-way latency, last bin >= 1000 ms
    // Protocol 24 Step 6: the host's reliable backlog age each tick, and scene ticks where it reached the
    // hiccup stop threshold (a false stop on a link that is only lossy).
    double backlog_p50=0,backlog_p95=0,backlog_max=0;
    unsigned backlog_would_stop=0;
};
// The probe mirrors the game process: SDL raises the Windows timer resolution to 1 ms, and the host
// loop runs at 60 Hz. Without this, Sleep(16) rounds to ~31 ms and halves every measured rate.
// Windows 11 ignores timeBeginPeriod for a process with no visible window unless it opts out of
// timer-resolution power throttling, so do that first (the game itself has a visible SDL window).
static HANDLE probe_timer;
static void probe_timer_resolution(){
    static bool done;if(done)return;done=true;
    struct {ULONG version,control,state;} throttling{1,0x4/*IGNORE_TIMER_RESOLUTION*/,0};
    if(auto set=resolve<BOOL(__stdcall*)(HANDLE,int,void*,DWORD)>(GetModuleHandleA("kernel32.dll"),"SetProcessInformation"))
        set(GetCurrentProcess(),4/*ProcessPowerThrottling*/,&throttling,sizeof(throttling));
    if(HMODULE winmm=LoadLibraryA("winmm.dll"))
        if(auto begin=resolve<unsigned(__stdcall*)(unsigned)>(winmm,"timeBeginPeriod"))begin(1);
    probe_timer=CreateWaitableTimerExW(nullptr,nullptr,0x2/*HIGH_RESOLUTION*/,TIMER_ALL_ACCESS);
}
static void probe_wait_until(uint64_t deadline_us){
    for(;;){
        const uint64_t now=mission::monotonic_us();
        if(now>=deadline_us)return;
        const uint64_t left=deadline_us-now;
        if(left>1500&&probe_timer){
            LARGE_INTEGER due;due.QuadPart=-int64_t((left-1000)*10); // relative, 100 ns units
            if(SetWaitableTimer(probe_timer,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(probe_timer,INFINITE);
            else Sleep(1);
        }else SwitchToThread();
    }
}
// Mirrors mission_tick: since Protocol 24 Step 5 a host tick that publishes a scene also sends PlayerMotion
// (Protocol 23 skipped it, so every third 60 Hz tick had no PlayerMotion).
static constexpr bool ProbeMotionOnSceneTicks=true;
static constexpr int ProbeTicks=1800; // 30 s per loss profile at 60 Hz
// --net-sim-test-bench-traffic: each scene carries a full 43-actor list (6 MissionActors batches,
// ~1.5 KB/scene, ~29 KB/s) like the view-lag bench, instead of the minimal one-actor scene.
static bool probe_bench_traffic=false;
static constexpr int ProbeBenchActors=43;
static double pct_of(std::vector<double> v,double q){
    if(v.empty())return 0.0;
    std::sort(v.begin(),v.end());
    size_t idx=size_t(q*(v.size()-1)+0.5);
    if(idx>=v.size())idx=v.size()-1;
    return v[idx];
}
static NetProfileMetrics run_loss_profile(int loss_pct){
    NetProfileMetrics out{};out.loss_pct=loss_pct;
    Peer host{},guest{};
    if(!sockets->CreateSocketPair(&host.connection,&guest.connection,true,nullptr,nullptr))return out;
    configure_lanes(host.connection);
    configure_lanes(guest.connection);
    uint8_t seed[16]{9,7,5,uint8_t(3+loss_pct)};
    host.session.begin(true,dr_content_fingerprint,seed);
    guest.session.begin(false,dr_content_fingerprint,seed);
    bool ok=exchange(host,guest,Type::Challenge,dr_content_fingerprint,32)
        &&exchange(guest,host,Type::Hello,dr_content_fingerprint,32)
        &&exchange(host,guest,Type::Ready,dr_content_fingerprint,32);
    // Global FakePacket* applies to both endpoints in one process: 20ms send + 20ms recv = 40ms one-way = 80ms RTT.
    // Set loss only on Send so each packet in either direction experiences exact loss_pct% loss (0, 2, 5, 12%).
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,float(loss_pct));
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Recv,0.0f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,20);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,20);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Avg,5.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Max,18.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Pct,50.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Avg,0.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Max,0.0f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Recv_Pct,0.0f);
    probe_timer_resolution();
    drmission::Receiver rx{};
    drmission::HostInputLatch host_latch{};
    drmission::InputCounters host_counters{};
    drmission::GuestInputCounters guest_counters{};
    uint32_t dir_seq=0,frame_num=0;int16_t win_left=0;
    std::vector<double> motion_gaps,scene_gaps,btn_latencies,tick_gaps,send_gaps,rel_latencies,backlogs;
    std::vector<uint64_t> rel_sent_us(1,0); // index = reliable seq host->guest
    bool warm=false; // reliable latency samples start after the 41 KB start-up keyframe has drained
    auto host_send=[&](Type type,const void *body,size_t size){
        const bool sent=send_packet(host,type,body,size);
        if(sent){rel_sent_us.resize(size_t(host.session.tx)+1,0);rel_sent_us[host.session.tx]=warm?mission::monotonic_us():0;}
        return sent;
    };
    uint64_t last_motion_us=0,last_scene_us=0,last_send_us=0,last_tick_us=0;
    // Every probe tap has its own Attack prediction id (one per press), so a tap that is merged or lost
    // is counted as dropped instead of shifting the latency of every later tap.
    uint64_t tap_sent_us[256]{};
    bool false_kick=false;
    constexpr uint64_t TickUs=16667;
    uint64_t next_tick_us=mission::monotonic_us();
    for(int tick=0;tick<ProbeTicks&&ok&&!false_kick;tick++){
        probe_wait_until(next_tick_us);next_tick_us+=TickUs;warm=tick>=60;
        uint64_t now=GetTickCount64();
        uint64_t now_us=mission::monotonic_us();
        if(last_tick_us)tick_gaps.push_back(double(now_us-last_tick_us)/1000.0);
        last_tick_us=now_us;
        // Protocol 24 guest: unreliable full-state MissionInput every 60 Hz tick (production cadence), with a
        // one-tick Attack tap every 12 ticks (~200 ms). Lost packets are covered by the next one's totals.
        {
            const bool press=(tick>=30&&tick<ProbeTicks-60&&tick%12==0);
            drmission::Input in{1,int8_t(tick%8<4?127:-127),0,uint8_t(press?1:0)};
            guest_counters.sync_epoch(1);
            guest_counters.count(press?1:0,false,0);
            const auto wire=guest_counters.state(in,frame_num,uint16_t(now_us/1000ull));
            ok=send_unreliable_input(guest,wire)&&ok;
            if(press){tap_sent_us[guest_counters.attack_seq]=now_us;out.taps_sent++;}
        }
        // Host 20 Hz scene + TileCol scroll + 60 Hz PlayerMotion (production cadence).
        const bool scene_tick=tick%3==0;
        if(scene_tick){
            ++frame_num;
            bool first=frame_num==1;
            if(!first&&win_left<100)win_left++;
            const int scene_actors=probe_bench_traffic?ProbeBenchActors:1;
            drmission::Frame f{1,frame_num,win_left,0,uint16_t(scene_actors),1,1,0,200,200,
                first?drmission::AllRows:0ull,first?0ull:(uint64_t(1)<<(drmission::Columns-1))};
            ok=ok&&host_send(Type::MissionFrame,&f,sizeof(f));
            if(first){
                for(int y=0;y<drmission::Rows&&ok;y++){
                    drmission::TileRow row{};row.number=frame_num;row.row=uint8_t(y);row.sprite[0][0]=1;
                    ok=host_send(Type::MissionTiles,&row,sizeof(row));
                }
            }else if(ok){
                drmission::TileCol col{};col.number=frame_num;col.col=drmission::Columns-1;col.sprite[0][0]=2;
                ok=host_send(Type::MissionTileCol,&col,sizeof(col));
            }
            for(int base=0;base<scene_actors&&ok;base+=drmission::Batch){
                drmission::Actors act{};act.number=frame_num;
                act.count=uint8_t(std::min(drmission::Batch,scene_actors-base));
                for(int k=0;k<act.count;k++){
                    const int id=base+k+1;
                    if(id==1)act.values[k]={1,1,int16_t(100+tick),100,0,1,1,1,0,0,0,0,0};
                    else act.values[k]={uint16_t(id),1,int16_t(40+id*8+tick%32),int16_t(60+id*4),0,1,2,0,uint8_t(tick&1),0,0,uint8_t(tick/8%2),0};
                }
                ok=host_send(Type::MissionActors,&act,sizeof(act));
            }
        }
        if(frame_num>0&&scene_tick&&!ProbeMotionOnSceneTicks)out.motion_skipped_scene_tick++;
        else if(frame_num>0){
            // Same lane-0 queue rule as mission::send_positions.
            SteamNetConnectionRealTimeStatus_t qs{};SteamNetConnectionRealTimeLaneStatus_t ql[2]{};
            if(sockets->GetConnectionRealTimeStatus(host.connection,&qs,2,ql)==k_EResultOK&&ql[0].m_usecQueueTime>=100000){
                out.motion_skipped_queue++;
            }else{
                drmission::PlayerMotion pm{1,frame_num,1,2,{},{}};
                pm.positions[1]={int16_t(100+tick),100,0};pm.anim[1]=uint8_t(1|(1<<1));
                const bool sent=send_unreliable_motion(host,pm);
                ok=ok&&sent;
                if(sent){
                    out.motion_sent++;
                    if(last_send_us)send_gaps.push_back(double(now_us-last_send_us)/1000.0);
                    last_send_us=now_us;
                }else out.motion_send_failed++;
            }
        }
        sockets->FlushMessagesOnConnection(guest.connection);
        sockets->FlushMessagesOnConnection(host.connection);
        SteamNetConnectionRealTimeStatus_t st{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets->GetConnectionRealTimeStatus(host.connection,&st,2,lanes)==k_EResultOK){
            int64_t q=std::max<int64_t>(lanes[0].m_usecQueueTime,lanes[1].m_usecQueueTime);
            int pr=lanes[0].m_cbPendingReliable+lanes[1].m_cbPendingReliable;
            int pu=lanes[0].m_cbPendingUnreliable+lanes[1].m_cbPendingUnreliable;
            if(q>out.host_max_queue_usec)out.host_max_queue_usec=q;
            if(lanes[0].m_usecQueueTime>out.host_max_lane0_queue_usec)out.host_max_lane0_queue_usec=lanes[0].m_usecQueueTime;
            if(pr>out.host_max_pend_rel)out.host_max_pend_rel=pr;
            if(pu>out.host_max_pend_unrel)out.host_max_pend_unrel=pu;
            if(st.m_nPing>0)out.ping_ms=st.m_nPing;
            const uint64_t outstanding=uint64_t(std::max(0,st.m_cbPendingReliable))+uint64_t(std::max(0,st.m_cbSentUnackedReliable));
            const uint64_t backlog=std::max(host.backlog.age_us(outstanding,now_us),uint64_t(std::max<int64_t>(0,lanes[1].m_usecQueueTime)));
            if(warm){
                backlogs.push_back(double(backlog)/1000.0);
                if(scene_tick&&backlog>=drmission::HiccupGate::StopUs)out.backlog_would_stop++;
            }
        }
        sockets->RunCallbacks();
        SteamNetworkingMessage_t *msgs[96];
        int hc=sockets->ReceiveMessagesOnConnection(host.connection,msgs,32);
        for(int i=0;i<hc;i++){
            drnet::Packet p{};
            const bool is_unrel=msgs[i]->m_cbSize>=6&&static_cast<const uint8_t*>(msgs[i]->m_pData)[5]==1;
            bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p);
            if(v&&is_unrel){
                const auto us=host.session.accept_unreliable(p);
                drmission::InputState in{};memcpy(&in,p.body,sizeof(in));
                v=us!=drnet::UnreliableStatus::Invalid&&p.type==Type::MissionInput&&drmission::valid_input_state(in);
                if(v&&us==drnet::UnreliableStatus::Accepted){
                    const auto rr=host.input_rate.check(now);
                    if(rr==drnet::RateResult::Accept){
                        out.host_accepted++;
                        host_latch.receive(in,host_counters,0,false,uint32_t(p.useq),dir_seq);
                    }else if(rr==drnet::RateResult::Drop)out.host_dropped++;
                    else false_kick=true;
                }
            }else if(v)v=host.session.accept(p);
            if(!v)ok=false;
            msgs[i]->Release();
        }
        host_latch.poll_tick_buttons();
        if(const uint8_t applied=host_latch.consume_attack_seq()){
            const uint64_t apply_us=mission::monotonic_us();
            if(tap_sent_us[applied]&&apply_us>=tap_sent_us[applied]){
                btn_latencies.push_back(double(apply_us-tap_sent_us[applied])/1000.0);out.taps_applied++;
            }
            tap_sent_us[applied]=0;
        }
        int gc=sockets->ReceiveMessagesOnConnection(guest.connection,msgs,96);
        unsigned tick_motions=0;
        uint64_t rx_us=mission::monotonic_us();
        for(int i=0;i<gc;i++){
            drnet::Packet p{};
            const bool is_unrel=msgs[i]->m_cbSize>=6&&static_cast<const uint8_t*>(msgs[i]->m_pData)[5]==1;
            if(is_unrel){
                bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&p.unreliable;
                if(v){
                    auto us=guest.session.accept_unreliable(p);
                    drmission::PlayerMotion m;memcpy(&m,p.body,sizeof(m));
                    if(us==drnet::UnreliableStatus::Stale&&drmission::valid_motion_wire(m)){
                        // Benign out-of-order unreliable datagram ignored.
                    }else if(us==drnet::UnreliableStatus::Accepted&&drmission::valid_motion_wire(m)){
                        if(drmission::motion_applicable(m,rx)){
                            out.guest_motions++;tick_motions++;
                            if(last_motion_us&&out.guest_motions>5)motion_gaps.push_back(double(rx_us-last_motion_us)/1000.0);
                            last_motion_us=rx_us;
                        }
                    }else v=false;
                }
                if(!v)ok=false;
                msgs[i]->Release();
                continue;
            }
            bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&guest.session.accept(p);
            if(v&&p.seq<rel_sent_us.size()&&rel_sent_us[p.seq]&&rx_us>=rel_sent_us[p.seq])
{
                rel_latencies.push_back(double(rx_us-rel_sent_us[p.seq])/1000.0);
                out.rel_hist[std::min<size_t>(20,size_t((rx_us-rel_sent_us[p.seq])/50000ull))]++;
            }
            if(v){
                const uint32_t prev_shown=rx.shown.header.number;
                if(p.type==Type::MissionFrame){drmission::Frame f;memcpy(&f,p.body,sizeof(f));v=rx.begin(f,1);}
                else if(p.type==Type::MissionTiles){drmission::TileRow r;memcpy(&r,p.body,sizeof(r));v=rx.tile(r,64);}
                else if(p.type==Type::MissionTileCol){drmission::TileCol c;memcpy(&c,p.body,sizeof(c));v=rx.col(c,64);}
                else if(p.type==Type::MissionActorRemovals){drmission::ActorRemovals rm;memcpy(&rm,p.body,sizeof(rm));v=rx.removals(rm);}
                else if(p.type==Type::MissionActors){drmission::Actors a;memcpy(&a,p.body,sizeof(a));v=rx.actors(a,64);}
                if(v&&rx.shown.header.number!=prev_shown){
                    out.guest_frames++;
                    if(last_scene_us&&out.guest_frames>3)scene_gaps.push_back(double(rx_us-last_scene_us)/1000.0);
                    last_scene_us=rx_us;
                }
            }
            if(!v)ok=false;
            msgs[i]->Release();
        }
        if(tick_motions>=3)out.motion_bursts_3plus++;
    }
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Recv,0.f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,0);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,0);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Avg,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Max,0.f);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Pct,0.f);
    sockets->CloseConnection(host.connection,0,nullptr,false);
    sockets->CloseConnection(guest.connection,0,nullptr,false);
    out.false_kick=false_kick;
    out.motion_p50=pct_of(motion_gaps,0.50);out.motion_p95=pct_of(motion_gaps,0.95);
    out.motion_p99=pct_of(motion_gaps,0.99);out.motion_max=pct_of(motion_gaps,1.0);
    out.scene_p50=pct_of(scene_gaps,0.50);out.scene_p95=pct_of(scene_gaps,0.95);out.scene_max=pct_of(scene_gaps,1.0);
    out.btn_p50=pct_of(btn_latencies,0.50);out.btn_p95=pct_of(btn_latencies,0.95);out.btn_max=pct_of(btn_latencies,1.0);
    out.tick_p50=pct_of(tick_gaps,0.50);out.tick_p95=pct_of(tick_gaps,0.95);out.tick_max=pct_of(tick_gaps,1.0);
    out.send_gap_p50=pct_of(send_gaps,0.50);out.send_gap_p95=pct_of(send_gaps,0.95);out.send_gap_max=pct_of(send_gaps,1.0);
    out.rel_p50=pct_of(rel_latencies,0.50);out.rel_p95=pct_of(rel_latencies,0.95);
    out.rel_p99=pct_of(rel_latencies,0.99);out.rel_max=pct_of(rel_latencies,1.0);
    out.backlog_p50=pct_of(backlogs,0.50);out.backlog_p95=pct_of(backlogs,0.95);out.backlog_max=pct_of(backlogs,1.0);
    out.ok=ok&&!false_kick&&out.host_accepted>=120&&out.guest_frames>=60&&out.guest_motions>=100;
    return out;
}
// Protocol 24 Step 6 on the real transport: a 2.5 s blackout (100% loss both ways) at 80 ms RTT while the
// host sends bench-sized 20 Hz scenes through the hiccup gate. Records the backlog the host measures (running
// total of reliable bytes sent vs Steam's pending + unacknowledged bytes), when the gate stops, when it resumes
// with one keyframe, and how old the scenes are that the guest shows after the release.
struct HiccupProbe {
    bool ok=false;
    unsigned stops=0,keyframes=0,scenes_sent=0,old_scenes_after_release=0;
    double steady_p50_ms=0,steady_p95_ms=0,steady_max_ms=0,max_backlog_ms=0;
    double stop_after_stall_ms=-1,keyframe_after_release_ms=-1,fresh_scene_after_release_ms=-1;
};
static HiccupProbe run_hiccup_profile(){
    HiccupProbe out{};
    Peer host{},guest{};
    if(!sockets->CreateSocketPair(&host.connection,&guest.connection,true,nullptr,nullptr))return out;
    configure_lanes(host.connection);
    configure_lanes(guest.connection);
    uint8_t seed[16]{5,4,3,2};
    host.session.begin(true,dr_content_fingerprint,seed);
    guest.session.begin(false,dr_content_fingerprint,seed);
    bool ok=exchange(host,guest,Type::Challenge,dr_content_fingerprint,32)
        &&exchange(guest,host,Type::Hello,dr_content_fingerprint,32)
        &&exchange(host,guest,Type::Ready,dr_content_fingerprint,32);
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,20);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,20);
    probe_timer_resolution();
    drmission::Receiver rx{};
    drmission::HiccupGate gate{};
    std::vector<double> steady;
    std::vector<uint64_t> scene_sent_us(1,0);
    uint32_t frame_num=0;
    constexpr int StallAt=600,StallTicks=150,Ticks=1200; // blackout at 10 s for 2.5 s; 20 s in all
    uint64_t stall_us=0,release_us=0;
    constexpr uint64_t TickUs=16667;
    uint64_t next_tick_us=mission::monotonic_us();
    for(int tick=0;tick<Ticks&&ok;tick++){
        probe_wait_until(next_tick_us);next_tick_us+=TickUs;
        const uint64_t now_us=mission::monotonic_us();
        if(tick==StallAt){netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,100.f);stall_us=now_us;}
        if(tick==StallAt+StallTicks){netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.f);release_us=now_us;}
        uint64_t backlog=0,outstanding_bytes=0;
        SteamNetConnectionRealTimeStatus_t st{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets->GetConnectionRealTimeStatus(host.connection,&st,2,lanes)==k_EResultOK){
            const uint64_t outstanding=uint64_t(std::max(0,st.m_cbPendingReliable))+uint64_t(std::max(0,st.m_cbSentUnackedReliable));
            outstanding_bytes=outstanding;
            backlog=std::max(host.backlog.age_us(outstanding,now_us),uint64_t(std::max<int64_t>(0,lanes[1].m_usecQueueTime)));
        }
        if(tick>=60&&tick<StallAt)steady.push_back(double(backlog)/1000.0);
        out.max_backlog_ms=std::max(out.max_backlog_ms,double(backlog)/1000.0);
        if(tick%3==0){
            const auto act=frame_num?gate.step(backlog,now_us,outstanding_bytes):drmission::HiccupGate::Keyframe;
            if(act==drmission::HiccupGate::Skip&&gate.since_us==now_us){
                ++out.stops;
                if(stall_us&&out.stop_after_stall_ms<0)out.stop_after_stall_ms=double(now_us-stall_us)/1000.0;
            }
            if(act!=drmission::HiccupGate::Skip){
                const bool key=act==drmission::HiccupGate::Keyframe;
                if(key&&frame_num){
                    ++out.keyframes;
                    if(release_us&&out.keyframe_after_release_ms<0)out.keyframe_after_release_ms=double(now_us-release_us)/1000.0;
                }
                ++frame_num;++out.scenes_sent;
                drmission::Frame f{1,frame_num,0,0,uint16_t(ProbeBenchActors),1,1,0,200,200,key?drmission::AllRows:0ull,0ull};
                ok=send_packet(host,Type::MissionFrame,&f,sizeof(f));
                for(int y=0;key&&y<drmission::Rows&&ok;y++){
                    drmission::TileRow row{};row.number=frame_num;row.row=uint8_t(y);row.sprite[0][0]=1;
                    ok=send_packet(host,Type::MissionTiles,&row,sizeof(row));
                }
                for(int base=0;base<ProbeBenchActors&&ok;base+=drmission::Batch){
                    drmission::Actors act_batch{};act_batch.number=frame_num;
                    act_batch.count=uint8_t(std::min(drmission::Batch,ProbeBenchActors-base));
                    for(int k=0;k<act_batch.count;k++){
                        const int id=base+k+1;
                        if(id==1)act_batch.values[k]={1,1,int16_t(100+tick%64),100,0,1,1,1,0,0,0,0,0};
                        else act_batch.values[k]={uint16_t(id),1,int16_t(40+id*8+tick%32),int16_t(60+id*4),0,1,2,0,uint8_t(tick&1),0,0,uint8_t(tick/8%2),0};
                    }
                    ok=send_packet(host,Type::MissionActors,&act_batch,sizeof(act_batch));
                }
                if(ok&&key)gate.sent_keyframe(frame_num);
                scene_sent_us.resize(size_t(frame_num)+1,0);scene_sent_us[frame_num]=now_us;
            }
        }
        sockets->FlushMessagesOnConnection(host.connection);
        sockets->RunCallbacks();
        SteamNetworkingMessage_t *msgs[96];
        int hc=sockets->ReceiveMessagesOnConnection(host.connection,msgs,32);
        for(int i=0;i<hc;i++)msgs[i]->Release();
        int gc=sockets->ReceiveMessagesOnConnection(guest.connection,msgs,96);
        const uint64_t rx_us=mission::monotonic_us();
        for(int i=0;i<gc;i++){
            drnet::Packet p{};
            bool v=drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&!p.unreliable&&guest.session.accept(p);
            if(v){
                const uint32_t prev_shown=rx.shown.header.number;
                if(p.type==Type::MissionFrame){drmission::Frame f;memcpy(&f,p.body,sizeof(f));v=rx.begin(f,1);}
                else if(p.type==Type::MissionTiles){drmission::TileRow r;memcpy(&r,p.body,sizeof(r));v=rx.tile(r,64);}
                else if(p.type==Type::MissionActors){drmission::Actors a;memcpy(&a,p.body,sizeof(a));v=rx.actors(a,64);}
                const uint32_t shown=rx.shown.header.number;
                if(v&&shown!=prev_shown&&release_us&&shown<scene_sent_us.size()){
                    if(rx_us-scene_sent_us[shown]>500000ull)++out.old_scenes_after_release;
                    else if(out.fresh_scene_after_release_ms<0)out.fresh_scene_after_release_ms=double(rx_us-release_us)/1000.0;
                }
            }
            if(!v)ok=false;
            msgs[i]->Release();
        }
    }
    netutils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,0.f);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,0);
    netutils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Recv,0);
    sockets->CloseConnection(host.connection,0,nullptr,false);
    sockets->CloseConnection(guest.connection,0,nullptr,false);
    out.steady_p50_ms=pct_of(steady,0.50);out.steady_p95_ms=pct_of(steady,0.95);out.steady_max_ms=pct_of(steady,1.0);
    out.ok=ok&&out.stops==1&&out.keyframes==1&&out.steady_max_ms<500.0&&out.fresh_scene_after_release_ms>=0;
    return out;
}
// Exercise real SteamNetworkingSockets UDP loopback across 0%, 2%, 5%, and 12% loss
// at 80 ms RTT + jitter, recording lag/stall metrics and verifying zero false kicks,
// then verify a runaway flood bot soft-drops and kicks with legal reason 1005.
static bool test_network_conditions_and_flood(){
    if(!sockets||!netutils)return false;
    const int losses[4]={0,2,5,12};
    NetProfileMetrics results[4]{};
    bool ok=true;
    for(int idx=0;idx<4;idx++){
        results[idx]=run_loss_profile(losses[idx]);
        if(!results[idx].ok)ok=false;
    }
    const HiccupProbe hiccup=run_hiccup_profile();
    if(!hiccup.ok)ok=false;
    // Phase 2: Verify runaway flood bot drops first, then kicks with legal reason 1005 delivered to guest.
    bool saw_drop=false,kicked_1005=false,guest_saw_1005=false;
    if(ok){
        Peer host{},guest{};
        if(sockets->CreateSocketPair(&host.connection,&guest.connection,true,nullptr,nullptr)){
            configure_lanes(host.connection);
            configure_lanes(guest.connection);
            uint8_t seed[16]{11,13,17,19};
            host.session.begin(true,dr_content_fingerprint,seed);
            guest.session.begin(false,dr_content_fingerprint,seed);
            bool hs=exchange(host,guest,Type::Challenge,dr_content_fingerprint,32)
                &&exchange(guest,host,Type::Hello,dr_content_fingerprint,32)
                &&exchange(host,guest,Type::Ready,dr_content_fingerprint,32);
            if(hs){
                drmission::InputState spam{};spam.epoch=1;spam.x=127;spam.held=1;
                for(int i=0;i<620;i++){spam.presses[0]=uint8_t(i);send_unreliable_input(guest,spam);}
                sockets->FlushMessagesOnConnection(guest.connection);
                for(int poll=0;poll<40&&!kicked_1005;poll++){
                    sockets->RunCallbacks();
                    SteamNetworkingMessage_t *msgs[32];
                    int hc=sockets->ReceiveMessagesOnConnection(host.connection,msgs,32);
                    uint64_t now=GetTickCount64();
                    for(int i=0;i<hc;i++){
                        if(kicked_1005){msgs[i]->Release();continue;}
                        drnet::Packet p{};
                        if(drnet::decode(msgs[i]->m_pData,size_t(msgs[i]->m_cbSize),p)&&p.unreliable&&
                           host.session.accept_unreliable(p)==drnet::UnreliableStatus::Accepted){
                            auto rr=host.input_rate.check(now);
                            if(rr==drnet::RateResult::Drop)saw_drop=true;
                            else if(rr==drnet::RateResult::Kick){
                                kicked_1005=true;
                                sockets->CloseConnection(host.connection,1005,"Rate limit exceeded",false);
                                host.connection=0;
                            }
                        }
                        msgs[i]->Release();
                    }
                    Sleep(5);
                }
                for(int poll=0;poll<40&&kicked_1005&&!guest_saw_1005;poll++){
                    sockets->RunCallbacks();
                    SteamNetConnectionInfo_t info{};
                    if(sockets->GetConnectionInfo(guest.connection,&info)&&info.m_eEndReason==1005)guest_saw_1005=true;
                    Sleep(10);
                }
            }
            if(host.connection)sockets->CloseConnection(host.connection,0,nullptr,false);
            if(guest.connection)sockets->CloseConnection(guest.connection,0,nullptr,false);
        }
    }
    char report_file[MAX_PATH];snprintf(report_file,sizeof(report_file),"%s\\steam-net-sim-test%s.json",save_dir,probe_bench_traffic?"-bench-traffic":"");
    if(FILE *f=fopen(report_file,"w")){
        fprintf(f,"{\n  \"protocol\": %u,\n  \"scene_actors\": %d,\n  \"profiles\": [\n",unsigned(drnet::Version),probe_bench_traffic?ProbeBenchActors:1);
        for(int i=0;i<4;i++){
            const auto &r=results[i];
            fprintf(f,"    {\"loss_pct\":%d,\"ping_ms\":%d,\"ok\":%s,\"false_kick\":%s,\"host_accepted\":%u,\"host_dropped\":%u,\"guest_frames\":%u,\"guest_motions\":%u,\"motion_gap_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"p99\":%.2f,\"max\":%.2f},\"motion_bursts_3plus\":%u,\"scene_gap_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"button_press_to_apply_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"host_max_queue_usec\":%lld,\"host_max_lane0_queue_usec\":%lld,\"host_max_pending_reliable\":%d,\"host_max_pending_unreliable\":%d,"
                      "\"probe_tick_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"motion_send_gap_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"max\":%.2f},\"motion_decisions\":{\"sent\":%u,\"skipped_scene_tick\":%u,\"skipped_lane0_queue\":%u,\"send_failed\":%u},\"reliable_one_way_ms\":{\"p50\":%.2f,\"p95\":%.2f,\"p99\":%.2f,\"max\":%.2f},\"taps_sent\":%u,\"taps_applied\":%u,\"reliable_one_way_hist_50ms\":[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u],"
                      "\"reliable_backlog_ms\":{\"p50\":%.1f,\"p95\":%.1f,\"max\":%.1f},\"backlog_would_stop\":%u}%s\n",
                r.loss_pct,r.ping_ms,r.ok?"true":"false",r.false_kick?"true":"false",
                r.host_accepted,r.host_dropped,r.guest_frames,r.guest_motions,
                r.motion_p50,r.motion_p95,r.motion_p99,r.motion_max,r.motion_bursts_3plus,
                r.scene_p50,r.scene_p95,r.scene_max,r.btn_p50,r.btn_p95,r.btn_max,
                (long long)r.host_max_queue_usec,(long long)r.host_max_lane0_queue_usec,r.host_max_pend_rel,r.host_max_pend_unrel,
                r.tick_p50,r.tick_p95,r.tick_max,r.send_gap_p50,r.send_gap_p95,r.send_gap_max,
                r.motion_sent,r.motion_skipped_scene_tick,r.motion_skipped_queue,r.motion_send_failed,
                r.rel_p50,r.rel_p95,r.rel_p99,r.rel_max,r.taps_sent,r.taps_applied,
                r.rel_hist[0],r.rel_hist[1],r.rel_hist[2],r.rel_hist[3],r.rel_hist[4],r.rel_hist[5],r.rel_hist[6],r.rel_hist[7],r.rel_hist[8],r.rel_hist[9],r.rel_hist[10],
                r.rel_hist[11],r.rel_hist[12],r.rel_hist[13],r.rel_hist[14],r.rel_hist[15],r.rel_hist[16],r.rel_hist[17],r.rel_hist[18],r.rel_hist[19],r.rel_hist[20],
                r.backlog_p50,r.backlog_p95,r.backlog_max,r.backlog_would_stop,i<3?",":"");
        }
        fprintf(f,"  ],\n  \"hiccup\":{\"ok\":%s,\"blackout_ms\":2500,\"steady_backlog_ms\":{\"p50\":%.1f,\"p95\":%.1f,\"max\":%.1f},"
                  "\"max_backlog_ms\":%.1f,\"stops\":%u,\"stop_after_blackout_start_ms\":%.1f,\"keyframes\":%u,"
                  "\"keyframe_after_release_ms\":%.1f,\"old_scenes_after_release\":%u,\"fresh_scene_after_release_ms\":%.1f,\"scenes_sent\":%u},\n",
            hiccup.ok?"true":"false",hiccup.steady_p50_ms,hiccup.steady_p95_ms,hiccup.steady_max_ms,hiccup.max_backlog_ms,
            hiccup.stops,hiccup.stop_after_stall_ms,hiccup.keyframes,hiccup.keyframe_after_release_ms,
            hiccup.old_scenes_after_release,hiccup.fresh_scene_after_release_ms,hiccup.scenes_sent);
        fprintf(f,"  \"flood_soft_dropped\":%s,\n  \"flood_kicked_1005\":%s,\n  \"guest_received_reason_1005\":%s\n}\n",
            saw_drop?"true":"false",kicked_1005?"true":"false",guest_saw_1005?"true":"false");
        fclose(f);
    }
    return ok&&saw_drop&&kicked_1005&&guest_saw_1005;
}
