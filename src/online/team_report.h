#pragma once
// Build a new log from numeric samples and fixed categories only. Never archive
// arbitrary lines, directory listings, crash dumps or the player's profile.
namespace teamdiag {
struct Row {unsigned seq,epoch,wait,role,people,ms[4],states[4];};
static Row rows[120];static unsigned index;static uint64_t due;
static void sample(const drteam::Pulse &p,uint64_t now){
    if(now<due)return;
    due=now+1000;
    Row row{index,p.epoch,p.waiting,hosting?1u:2u,0,{},{}};
    for(int i=0;i<4;i++){
        if(seats[i].id)row.people|=1u<<i;
        row.ms[i]=p.team[i].ms;row.states[i]=p.team[i].state;
    }
    rows[index++%120]=row;
}
static unsigned write_log(char *out,size_t cap){
    unsigned n=snprintf(out,cap,"Death Road Together p%s\n",drnet::VersionText);
    const char *events[]={"word not found","not found in dictionary","RISKY CODE","Joined the party.","disconnect","timed out","refused","mismatch","crash","fatal","failed","reconnect"};
    unsigned counts[sizeof(events)/sizeof(*events)]{};
    char file[MAX_PATH],buf[512];
    if(snprintf(file,sizeof(file),"%s\\online.log",save_dir)<MAX_PATH)if(auto f=fopen(file,"rb")){
        if(!fseek(f,0,SEEK_END)){long len=ftell(f);fseek(f,len>1048576?len-1048576:0,SEEK_SET);}
        while(fgets(buf,sizeof(buf),f))for(unsigned i=0;i<sizeof(counts)/sizeof(*counts);i++)if(strstr(buf,events[i]))counts[i]++;
        fclose(f);
    }
    for(unsigned i=0;i<sizeof(counts)/sizeof(*counts);i++)n+=snprintf(out+n,cap-n,"%s = %u\n",events[i],counts[i]);
    n+=snprintf(out+n,cap-n,"sample,mission,waiting,role,seat_mask,p1_ms,p2_ms,p3_ms,p4_ms,p1_state,p2_state,p3_state,p4_state\n");
    for(unsigned i=index>120?index-120:0;i<index&&n+160<cap;i++){
        auto &r=rows[i%120];
        n+=snprintf(out+n,cap-n,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",r.seq,r.epoch,r.wait,r.role,r.people,
                    r.ms[0],r.ms[1],r.ms[2],r.ms[3],r.states[0],r.states[1],r.states[2],r.states[3]);
    }
    return n;
}
// Single stored member, no filename or timestamp taken from the machine.
static unsigned archive(uint8_t *zip,const char *log,unsigned size){
    unsigned crc=~0u,n=0;
    for(unsigned i=0;i<size;i++){
        crc^=(unsigned char)log[i];
        for(int j=0;j<8;j++)crc=(crc>>1)^(crc&1?0xedb88320u:0);
    }
    auto word=[&](unsigned a){zip[n++]=uint8_t(a);zip[n++]=uint8_t(a>>8);};
    auto dword=[&](unsigned a){word(a);word(a>>16);};
    auto entry=[&](bool central){
        dword(central?0x02014b50:0x04034b50);
        if(central)word(20);
        word(20);word(0);word(0);word(0);word(33);dword(~crc);dword(size);dword(size);
        word(10);word(0);if(central){word(0);word(0);word(0);dword(0);dword(0);}
        memcpy(zip+n,"report.log",10);n+=10;
    };
    entry(false);memcpy(zip+n,log,size);n+=size;unsigned base=n;
    entry(true);unsigned len=n-base;
    dword(0x06054b50);word(0);word(0);word(1);word(1);dword(len);dword(base);word(0);
    return n;
}
static int copy(){
    static char log[20000];static uint8_t zip[sizeof(log)+256];
    auto bytes=archive(zip,log,write_log(log,sizeof(log)));
    char path[MAX_PATH];
    if(snprintf(path,sizeof(path),"%s\\DRT-Report-%llu.zip",save_dir,(unsigned long long)GetTickCount64())>=MAX_PATH)return 0;
    auto f=CreateFileA(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return 0;
    DWORD wrote=0;bool ok=WriteFile(f,zip,bytes,&wrote,nullptr)&&wrote==bytes;CloseHandle(f);
    if(!ok){DeleteFileA(path);return 0;}
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM"))return 1;
#endif
    struct Files {DWORD offset;POINT pt;BOOL nc,wide;wchar_t name[MAX_PATH+1];};
    auto h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(Files));if(!h)return 1;
    auto p=(Files*)GlobalLock(h);
    if(p){
        p->offset=20;p->wide=TRUE;
        ok=MultiByteToWideChar(CP_ACP,0,path,-1,p->name,MAX_PATH)>0;GlobalUnlock(h);
        HWND window=GetActiveWindow();
        if(ok&&window&&OpenClipboard(window)){
            ok=EmptyClipboard()&&SetClipboardData(CF_HDROP,h);CloseClipboard();
            if(ok)return 2;
        }
    }
    GlobalFree(h);return 1;
}
}
