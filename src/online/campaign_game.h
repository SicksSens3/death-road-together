// Included in journal. The save only carries a numeric reference. A missing
// companion file must never prevent the game's normal Continue Game path.
namespace campaign {
static drjournal::Campaign copy;
static bool loaded,share;
static void clear(){loaded=share=false;}
static void members(uint64_t (&ids)[4]){
    for(int i=0;i<4;i++)ids[i]=lobby_id?seats[i].id:(i?0:self_id);
}
static bool path(char (&file)[MAX_PATH],uint64_t key){
    if(!key||!self_id||!config_dir[0])return false;
    int n=snprintf(file,sizeof(file),"%s\\journal-%llu-%016llx.bin",config_dir,
        (unsigned long long)self_id,(unsigned long long)key);
    return n>0&&n<int(sizeof(file));
}
static void restore(){
    if(!loaded)return;
    loaded=false;
    uint64_t current[4];members(current);
    if(!copy.valid(copy.key,current))return;
    count=int(copy.count);
    memcpy(pages,copy.pages,count*sizeof(Page));
    if(count)eventvote::sequence=std::max(eventvote::sequence,pages[0].id);
    for(int i=0;i<4;i++){
        int k=copy.previous(current[i]);if(k<0)continue;
        cast.member[i]=copy.cast.member[k];
        book.score[i]=copy.score[k];roads[i].total=book.score[i].travel;
    }
    share=true;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM"))log_line("journal QA restored campaign");
#endif
}
}
static void save_campaign(char *line,size_t space){
    using namespace campaign;
    if(!playing||ended||!authority()||!party_active||!in_shared_run||!self_id||space<40)return;
    memset(&copy,0,sizeof(copy));
    if(BCryptGenRandom(nullptr,(PUCHAR)&copy.key,sizeof(copy.key),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return;
    members(copy.owner);
    memcpy(copy.score,book.score,sizeof(copy.score));copy.cast=cast;
    for(int i=0;i<count;i++)if(pages[i].id&&pages[i].id!=pending&&pages[i].result.id==pages[i].id)
        copy.pages[copy.count++]=pages[i];
    char file[MAX_PATH];
    if(!copy.valid(copy.key,copy.owner)||!campaign::path(file,copy.key))return;
    auto h=CreateFileA(file,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return;
    DWORD n=0;
    DWORD size=DWORD(offsetof(drjournal::Campaign,pages)+copy.count*sizeof(Page));
    bool ok=WriteFile(h,&copy,size,&n,nullptr)&&n==size&&FlushFileBuffers(h);
    CloseHandle(h);
    if(ok)snprintf(line,space,"\n// dr2c-book-93a %016llx",(unsigned long long)copy.key);
    else DeleteFileA(file); // Only our incomplete CREATE_NEW companion.
}
static void load_campaign(const char *save){
    using namespace campaign;
    clear();
    const char tag[]="\n// dr2c-book-93a ";
    auto p=strstr(save,tag);if(!p)return;
    unsigned long long key=0;int used=0;
    p+=sizeof(tag)-1;
    if(sscanf(p,"%16llx%n",&key,&used)!=1||used!=16||!strchr("\r\n",p[used]))return;
    char file[MAX_PATH];if(!campaign::path(file,key))return;
    auto h=CreateFileA(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return;
    auto size=GetFileSize(h,nullptr);
    DWORD n=0;
    memset(&copy,0,sizeof(copy));
    bool ok=size>=offsetof(drjournal::Campaign,pages)&&size<=sizeof(copy)&&ReadFile(h,&copy,size,&n,nullptr)&&n==size;
    CloseHandle(h);
    uint64_t ids[4];members(ids);
    loaded=ok&&copy.valid(key,ids)&&n==offsetof(drjournal::Campaign,pages)+copy.count*sizeof(Page);
}
