#pragma once
namespace owner_mark {
// The guest's native menu uses temporary IDs. Resolve the projection first,
// then require one unambiguous crew entry. Never infer identity from a name.
static int seat(int id,bool projected){
    if(projected){
        if(id<240||id>=248)return -1;
        id=mission::crew[id-240].id;
    }
    if(id<=0||id>255)return -1;
    int result=-1;bool seen=false;
    for(auto &e:mission::crew)if(e.id==id){
        if(seen||e.owner>4)return -1;
        seen=true;result=int(e.owner)-1;
    }
    return result;
}
static void native_cards(){
    if(!lobby_id||hold_since||run_ending)return;
    const float s=std::max(1.f,std::floor(*(float*)0x4d14ac));
    uint8_t saved[96];memcpy(saved,(void*)0x4d10c0,sizeof(saved));
    int screen=state();
    for(int j=0;j<std::clamp(*(int*)0x6ca2e0,0,300);j++){
        auto b=btn(j);if(b[0xbd])continue;
        auto callback=*(uintptr_t*)(b+0xe4);
        int id=*(int*)(b+4),owner=-1;
        if(!party_active&&callback==(uintptr_t)card&&unsigned(id)<4&&occupied(id))owner=id;
        else if(party_active&&(callback==0x4b1bb0||callback==0x4b1f20||callback==(uintptr_t)mission::panel::status_portrait)){
            if(screen!=0x4d14ec&&screen!=0x4d14fc&&screen!=0x4d1364&&screen!=0x4d1374)continue;
            owner=seat(id,!hosting&&mission::panel::projected);
        }else if(party_active&&*(uintptr_t*)(b+0xe8)==0x433360&&eventvote::modal()){
            auto &icon=hosting?eventvote::host_icon:eventvote::icon;
            if(icon.kind==drvote::CharacterIcon||icon.kind==drvote::PetIcon)owner=seat(icon.crew_id,false);
        }
        if(owner<0&&party_active&&road_order::road_card(b))owner=seat(id,false);
        if(owner<0)continue;
        float w=*(float*)(b+32),h=*(float*)(b+36);
        if(w<12*s||h<10*s)continue;
        shared_drag::pip(owner,*(float*)(b+16)+*(float*)(b+24)-w*.5f+2*s,*(float*)(b+20)+*(float*)(b+28)+h*.5f-6*s,s);
    }
    memcpy((void*)0x4d10c0,saved,sizeof(saved));FN(0x47c7d0,void,void)();
}
}
