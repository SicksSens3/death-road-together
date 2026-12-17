#pragma once
// The editor's working record is included in the custom file even without
// pressing Save. Keep the previous local draft through every serialization.
// Never call the engine's slot resolver during output. It switches banks.
namespace draft_guard {
static uint8_t original[0x2e0],working[0x2e0],*active;
static bool swapped;
static Character last;
static int seat=-1;
using Access=int (__cdecl *)(const char *,int);
static void (*bind)(Access);
static void begin(int i){
    active=custom(1);
    memcpy(original,active,sizeof(original));
    seat=i;last={};
}
static void serialize(int after){
    if(!active)return;
    if(!after&&!swapped){
        memcpy(working,active,sizeof(working));
        memcpy(active,original,sizeof(original));
        swapped=true;
    }else if(after&&swapped){
        memcpy(active,working,sizeof(working));swapped=false;
    }
}
static void finish(){
    if(!active)return;
    if(bind)bind(nullptr);
    if(!swapped)last=describe(active);
    memcpy(active,original,sizeof(original));
    active=nullptr;swapped=false;
}
}
