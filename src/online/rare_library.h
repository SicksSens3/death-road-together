// Online-only fallback for installations without the Rare Rewards collection.
// File entries contain versioned, bounded character descriptions, never VM pointers.
static bool native_owns(const Character &look){
    if(rare_count&&rare_at)for(int i=0;i<rare_count();i++){
        const auto *p=rare_at(i);
        if(p&&*(const uint16_t*)(p+0xd0)==look.large&&*(const uint16_t*)(p+0xd2)==look.special)return true;
    }
    return false;
}
namespace local_rares {
static Character entries[512];
static int count;
static bool loaded;
static void path(char (&name)[MAX_PATH]){
    snprintf(name,sizeof(name),"%s\\online-rares-v1.dat",save_dir);
}
static bool read(){
    count=0;char name[MAX_PATH];path(name);
    auto f=fopen(name,"rb");if(!f)return GetFileAttributesA(name)==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND;
    Character c{};
    size_t n;
    while((n=fread(&c,1,sizeof(c),f))==sizeof(c)&&count<512){
        if(!drnet::valid_character(c)||!c.name[0]||!c.rare||!c.special){fclose(f);count=0;return false;}
        entries[count++]=c;
    }
    bool ok=n==0&&!ferror(f);fclose(f);if(!ok)count=0;return ok;
}
static bool save(const Character &look){
    // Serialize read/merge/replace for simultaneous launches on one desktop.
    auto mutex=CreateMutexA(nullptr,false,"Local\\DRTC-Online-Rare-Collection-v1");if(!mutex)return false;
    auto lock=WaitForSingleObject(mutex,1500);
    if(lock!=WAIT_OBJECT_0&&lock!=WAIT_ABANDONED){CloseHandle(mutex);return false;}
    bool ok=read(),exists=false;
    for(int i=0;i<count;i++)if(entries[i].large==look.large&&entries[i].special==look.special)exists=true;
    if(ok&&!exists){
        char name[MAX_PATH],temp[MAX_PATH];path(name);
        ok=count<512&&snprintf(temp,sizeof(temp),"%s.tmp",name)<int(sizeof(temp));
        if(ok){
            auto f=fopen(temp,"wb");ok=f!=nullptr;
            if(f){ok=fwrite(entries,sizeof(look),count,f)==size_t(count)&&fwrite(&look,sizeof(look),1,f)==1;
                if(fclose(f))ok=false;}
            if(ok)ok=MoveFileExA(temp,name,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
            if(ok)entries[count++]=look;else DeleteFileA(temp);
        }
    }
    loaded=ok;ReleaseMutex(mutex);CloseHandle(mutex);return ok;
}
}
static bool may_copy_pick(const Character &look){
    if(!look.name[0])return false;
    if(!lobby_id||!look.rare||native_owns(look))return true;
    if(!local_rares::loaded)local_rares::loaded=local_rares::read();
    for(int i=0;i<local_rares::count;i++){
        const auto &c=local_rares::entries[i];if(c.large==look.large&&c.special==look.special)return true;
    }
    return false;
}
static int library_size(){
    using namespace local_rares;
    if(!loaded)loaded=read();
    int total=rare_count?rare_count():0;
    for(int i=0;i<count;i++)if(!native_owns(entries[i]))++total;
    return total;
}
static Character library_character(int index){
    int native=rare_count?rare_count():0;
    if(index>=0&&index<native&&rare_at)return describe(rare_at(index));
    if(index>=native){
        if(!local_rares::loaded)local_rares::loaded=local_rares::read();
        for(int i=0;i<local_rares::count;i++)if(!native_owns(local_rares::entries[i])&&index--==native)return local_rares::entries[i];
    }
    return {};
}
