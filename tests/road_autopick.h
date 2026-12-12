// QA-only. This driver uses the host's first road ballot and the native pre-mission return button.
#include "../src/online/road_bench_gate.h"
namespace road_bench {
static void tick(){
    static const bool requested=enabled(getenv("DRTC_QA_ROAD_AUTOPICK"));
    if(!requested)return;
    static Route route;
    // The opt-in campaign bench continues after returning to the road.
    if(route.finished&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_WALK_OUT")&&
       !mission::active&&road_state(state()))route={};
    const bool shared_host=hosting && lobby_id && party_active && in_shared_run;
    if(shared_host&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_WALK_OUT")&&
       !hold_since&&!run_ending&&eventvote::modal()&&eventvote::ballot.id&&
       !eventvote::resolving&&eventvote::pending_choice<0&&eventvote::ballot.count==1&&
       eventvote::num(0x13e8)>=eventvote::num(0x13ec)){
        eventvote::ballot.pick(0,0);
        return;
    }
    if(!route.ready(shared_host,mission::active || state()==0x4d1400,eventvote::members()!=1,
                    hold_since || run_ending || town_session || authority_lost || console_captures() ||
                    eventvote::administrative || eventvote::local_menu))return;
    // The shared host owns this native pause screen. An explicit resume is idempotent.
    if(host_road_state()==RoadPaused){
        set_road_pause(RoadDriving);
        return;
    }
    int depth=*(int*)0x86db90;
    if(depth<1 || depth>20)return;
    const int parent=((int*)0x86db40)[depth-1];
    if(!road_state(parent))return;
    auto &ballot=eventvote::ballot;
    if(eventvote::modal() && ballot.id && !eventvote::resolving && eventvote::pending_choice<0 &&
       (ballot.members&1) && eventvote::num(0x13e8)>=eventvote::num(0x13ec)){
        // Vote like a player, not the instant the choices show: DRTC_QA_ROAD_PICK_MS after they show (default 4 s),
        // or as soon as every guest has voted.
        static uint32_t seen;static uint64_t shown;
        const uint64_t now=GetTickCount64();
        if(seen!=ballot.id){seen=ballot.id;shown=now;}
        static const uint64_t wait=[]{const char *v=getenv("DRTC_QA_ROAD_PICK_MS");return v?strtoull(v,nullptr,10):4000ull;}();
        bool guests_voted=true;
        for(int i=1;i<4;i++)if((ballot.members&(1u<<i))&&ballot.picks[i]<0)guests_voted=false;
        if(now-shown<wait&&!guests_voted)return;
        if(ballot.picks[0]<0)ballot.pick(0,0);
        if(ballot.picks[0]==0)route.picked=true;
        return;
    }
    if(!route.equipment(state(),parent) || !qa_title_button("Equip"))return;
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto button=btn(i);
        if(button[0xbd] || button[0xbe])continue;
        // UVULA pre-mission's arrow uses this native button handler and return action.
        if(*(uintptr_t*)(button+0xe4)!=0x47b960 || *(uintptr_t*)(button+0xe8)!=0x48afb0)continue;
        route.submitted=true;
        qa_title_click(button);
        return;
    }
}
}
