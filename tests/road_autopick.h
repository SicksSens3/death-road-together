// QA-only. This driver uses the host's first road ballot and the native pre-mission return button.
#include "../src/online/road_bench_gate.h"
namespace road_bench {
static void tick(){
    static const bool requested=enabled(getenv("DRTC_QA_ROAD_AUTOPICK"));
    if(!requested)return;
    static Route route;
    const bool shared_host=hosting && lobby_id && party_active && in_shared_run;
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
