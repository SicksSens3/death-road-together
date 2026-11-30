// Guest sound (Death Road Together): the host's sound effects, played on the guests.
//
// The game synthesizes its effects in "voices": an array at 0x6a8180, 0xa8 bytes each, the count at
// 0x4d1050. A voice's +0 is its generator function (0 = free), +0xc the frame it started (0x530320),
// +0x14 its priority, +0x18 = -1 releases it (0x409140), and the rest its synth parameters (struct 3 in
// docs/re/struct_fields.txt). 0x4090b0(generator, priority) starts one (sfx{ <preset> ... } in scripts).
//
// The host looks at the voices once a tick: one that started since the last look is sent (its slot,
// generator and parameters, after the script has set them), and one that was released or ended is sent
// as a stop. A guest starts the same voice with the game's own 0x4090b0 (fresh playback state) and
// releases it when the host's does. Only the synth generators below are accepted: a guest never calls
// a code address it didn't check.
namespace sound {
constexpr uintptr_t Voices=0x6a8180;constexpr size_t VoiceBytes=0xa8;constexpr int MaxVoices=64;
static const uint32_t generators[]={0x4aa580,0x4aa850,0x4aaa90,0x4aad50,0x4aaf60,0x4ab200,0x4ab580,0x4ab830,0x4aba10,0x4abd70,
    0x4abf40,0x4ac610,0x4ac7a0,0x4acbb0,0x4acdb0,0x4acf90,0x4ad200,0x4ad5c0,0x4ad7c0,0x4ada20,0x4ade80,0x4ae120,0x4ae500,
    0x4ae740,0x4aea50,0x4aec00};
static bool known(uint32_t g){for(auto x:generators)if(x==g)return true;return false;}
static int count(){int n=*(int*)0x4d1050;return n<0?0:n>MaxVoices?MaxVoices:n;}
static uint8_t *voice(int i){return (uint8_t*)(Voices+i*VoiceBytes);}
static bool audio_on(){return *(uint8_t*)0x9526eb!=0;}
// host: what each slot held at the last look
static uint32_t seen_gen[MaxVoices],seen_start[MaxVoices];static bool seen_released[MaxVoices];
static unsigned sent,received,played;
static void reset(){memset(seen_gen,0,sizeof(seen_gen));memset(seen_start,0,sizeof(seen_start));memset(seen_released,0,sizeof(seen_released));}
static void tick(){
    if(!hosting||!party_active||!audio_on())return;
    for(int i=0;i<count();i++){
        auto v=voice(i);uint32_t gen=*(uint32_t*)v,start=*(uint32_t*)(v+0xc);bool released=*(int*)(v+0x18)==-1;
        drnet::Sound s{};s.slot=uint8_t(i);
        if(gen&&(gen!=seen_gen[i]||start!=seen_start[i])){
            // (at most 60 new sounds a second go out: a huge fight can't flood the guests)
            static uint64_t window;static unsigned in_window;auto now=GetTickCount64();
            if(now-window>=1000){window=now;in_window=0;}
            if(known(gen)&&in_window<60){++in_window;s.op=drnet::SoundStart;s.generator=gen;memcpy(s.params,v+0x10,sizeof(s.params));broadcast(Type::Sound,(uint8_t*)&s,sizeof(s));++sent;}
        }else if(seen_gen[i]&&known(seen_gen[i])&&((!gen)||(released&&!seen_released[i]))){
            s.op=drnet::SoundStop;s.generator=seen_gen[i];broadcast(Type::Sound,(uint8_t*)&s,sizeof(s));
        }
        seen_gen[i]=gen;seen_start[i]=start;seen_released[i]=released;
    }
}
// guest: the voice each host slot started here
struct Local{uint8_t *v;uint32_t gen,start;};
static Local local[MaxVoices];
static bool receive(const drnet::Packet &p){
    if(hosting)return false;
    drnet::Sound s;memcpy(&s,p.body,sizeof(s));
    if(s.slot>=MaxVoices||(s.op!=drnet::SoundStart&&s.op!=drnet::SoundStop)||!known(s.generator))return false;
    ++received;
    if(!party_active||!audio_on())return true;
    auto &l=local[s.slot];
    if(s.op==drnet::SoundStop){
        if(l.v&&*(uint32_t*)l.v==l.gen&&*(uint32_t*)(l.v+0xc)==l.start)*(int*)(l.v+0x18)=-1;
        l={};return true;
    }
    auto v=FN(0x4090b0,uint8_t*,uint32_t,int)(s.generator,int(int8_t(s.params[0x14-0x10])));
    if(!v||(uintptr_t)v<Voices||(uintptr_t)v>=Voices+MaxVoices*VoiceBytes)return true; // (no free voice, or audio off)
    // the host's parameters; our own fresh playback state (+0x1c..+0x2b, zeroed by 0x4090b0) and release flag
    memcpy(v+0x10,s.params,0x18-0x10);
    memcpy(v+0x2c,s.params+(0x2c-0x10),VoiceBytes-0x2c);
    l={v,*(uint32_t*)v,*(uint32_t*)(v+0xc)};++played;
    return true;
}
}
