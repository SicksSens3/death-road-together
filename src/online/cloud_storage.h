// Standalone launcher bridge. Steam chooses the account namespace. Every
// operation addresses the same online-only file, independently of lobby traffic.
static int cloud_storage(int argc,char **argv){
    constexpr char key[]="drtc_online_profile_v1.bin";
    constexpr int max_bytes=8*1024*1024;
    if(!strcmp(argv[1],"--cloud-local-account")){
        if(!init_steam(true))return 10;
        printf("%llu\n",self_id);return 0;
    }
    if(!init_steam())return 10;
    if(!strcmp(argv[1],"--cloud-account")){printf("%llu\n",self_id);return 0;}
    bool status=!strcmp(argv[1],"--cloud-status");
    if(!status&&(argc!=3||strtoull(argv[2],nullptr,10)!=self_id))return 10;
    auto get=resolve<void*(__cdecl*)(void*,int,int,const char*)>(api,"SteamAPI_ISteamClient_GetISteamRemoteStorage");
    auto store=get?get(client,p_SteamAPI_GetHSteamUser(),p_SteamAPI_GetHSteamPipe(),"STEAMREMOTESTORAGE_INTERFACE_VERSION014"):nullptr;
    using Flag=bool(__cdecl*)(void*);
    auto account=resolve<Flag>(api,"SteamAPI_ISteamRemoteStorage_IsCloudEnabledForAccount");
    auto app=resolve<Flag>(api,"SteamAPI_ISteamRemoteStorage_IsCloudEnabledForApp");
    auto quota=resolve<bool(__cdecl*)(void*,uint64_t*,uint64_t*)>(api,"SteamAPI_ISteamRemoteStorage_GetQuota");
    auto exists=resolve<bool(__cdecl*)(void*,const char*)>(api,"SteamAPI_ISteamRemoteStorage_FileExists");
    auto size=resolve<int(__cdecl*)(void*,const char*)>(api,"SteamAPI_ISteamRemoteStorage_GetFileSize");
    auto read=resolve<int(__cdecl*)(void*,const char*,void*,int)>(api,"SteamAPI_ISteamRemoteStorage_FileRead");
    auto write=resolve<bool(__cdecl*)(void*,const char*,const void*,int)>(api,"SteamAPI_ISteamRemoteStorage_FileWrite");
    uint64_t total=0,free_bytes=0;
    if(!store||!account||!app||!quota||!exists||!size||!read||!write||
       !account(store)||!app(store)||!quota(store,&total,&free_bytes)||!total)return 10;
    if(status){printf("Steam Cloud enabled, quota %llu bytes, available %llu bytes\n",total,free_bytes);return 0;}
    bool present=exists(store,key);
    int len=present?size(store,key):0;
    if(present&&(len<1||len>max_bytes))return 11;
    std::vector<uint8_t> bytes(len);
    if(present&&read(store,key,bytes.data(),len)!=len)return 11;
    const char *config=getenv("DRTC_ONLINE_CONFIG");
    char remote[MAX_PATH],local[MAX_PATH];
    if(!config)config="..\\config";
    char label[48],keypath[65]{};
    int n=snprintf(label,sizeof(label),"profile-v2/%llu",self_id);
    uint8_t hash[32]{};BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE h=nullptr;
    bool hashed=n>0&&n<int(sizeof(label))&&BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0&&
        BCryptCreateHash(alg,&h,nullptr,0,nullptr,0,0)>=0&&BCryptHashData(h,(PUCHAR)label,n,0)>=0&&
        BCryptFinishHash(h,hash,32,0)>=0;
    if(h)BCryptDestroyHash(h);
    if(alg)BCryptCloseAlgorithmProvider(alg,0);
    if(!hashed)return 11;
    for(int i=0;i<16;i++)snprintf(keypath+2*i,3,"%02X",unsigned(hash[i]));
    if(snprintf(remote,sizeof(remote),"%s\\..\\cloud\\%s\\remote.bin",config,keypath)>=int(sizeof(remote))||
       snprintf(local,sizeof(local),"%s\\..\\cloud\\%s\\local.bin",config,keypath)>=int(sizeof(local)))return 11;
    if(!strcmp(argv[1],"--cloud-pull")){
        if(!present)return 2;
        auto f=fopen(remote,"wb");
        if(!f)return 11;
        bool ok=int(fwrite(bytes.data(),1,len,f))==len;
        return fclose(f)==0&&ok?0:11;
    }
    if(strcmp(argv[1],"--cloud-push"))return 11;
    // Compare the previously read copy again immediately before replacement.
    auto expected=fopen(remote,"rb");
    if(expected){
        std::vector<uint8_t> check(len);
        bool match=present&&fread(check.data(),1,len,expected)==size_t(len)&&fgetc(expected)==EOF&&check==bytes;
        fclose(expected);if(!match)return 12;
    }else if(present)return 12;
    auto f=fopen(local,"rb");if(!f)return 11;
    fseek(f,0,SEEK_END);long count=ftell(f);rewind(f);
    bool ok=count>0&&count<=max_bytes&&uint64_t(count)<=free_bytes+len;
    if(ok){bytes.resize(count);ok=fread(bytes.data(),1,count,f)==size_t(count);}
    fclose(f);return ok&&write(store,key,bytes.data(),count)?0:11;
}
