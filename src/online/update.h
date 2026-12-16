// Updates from GitHub (Death Road Together). At start a background thread asks GitHub for the newest
// release of SicksSens3/death-road-together; when its version is newer than this install's
// (overlay-manifest.json "version"), the title screen shows an UPDATE button. Clicking it starts
// "Online Mod\Update Online.ps1", which waits for the game to close, downloads the release's
// Online-Mod.zip, checks its SHA-256 against GitHub's digest, installs it, reruns setup and starts the
// game again through Steam. The game then shows its own QUIT? prompt.
// Tests: DRTC_UPDATE_API=<url of a "latest release" JSON>; DRTC_NO_UPDATE_CHECK=1 turns the check off.
#include <winhttp.h>
#include "release_tag.h"
namespace update {
static SRWLOCK lock=SRWLOCK_INIT;
static char latest[48],zip_url[512],sha256[65],installed[48];
static bool ready,started_script;

// "0.4.29+drt.1" -> {0,4,29,1}: every run of digits, compared in order.
static int compare(const char *a,const char *b){
    while(*a||*b){
        while(*a&&(*a<'0'||*a>'9'))a++;
        while(*b&&(*b<'0'||*b>'9'))b++;
        if(!*a&&!*b)return 0;
        unsigned long x=*a?strtoul(a,(char**)&a,10):0,y=*b?strtoul(b,(char**)&b,10):0;
        if(x!=y)return x<y?-1:1;
    }
    return 0;
}
static bool json_string(const char *json,const char *key,const char *from,char *out,size_t cap){
    char pattern[64];snprintf(pattern,sizeof(pattern),"\"%s\"",key);
    const char *p=strstr(from?from:json,pattern);if(!p)return false;
    p=strchr(p+strlen(pattern),':');if(!p)return false;
    while(*++p==' ');
    if(*p!='"')return false;
    size_t n=0;for(p++;*p&&*p!='"'&&n+1<cap;p++)out[n++]=*p;
    out[n]=0;return *p=='"';
}
static std::vector<char> http_get(const wchar_t *url){
    std::vector<char> body;
    URL_COMPONENTS parts{};parts.dwStructSize=sizeof(parts);
    wchar_t host[256],path[1024];parts.lpszHostName=host;parts.dwHostNameLength=256;parts.lpszUrlPath=path;parts.dwUrlPathLength=1024;
    if(!WinHttpCrackUrl(url,0,0,&parts))return body;
    HINTERNET s=WinHttpOpen(L"DeathRoadOnline-Updater",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    if(!s)return body;
    WinHttpSetTimeouts(s,4000,4000,4000,6000);
    HINTERNET c=WinHttpConnect(s,host,parts.nPort,0);
    HINTERNET r=c?WinHttpOpenRequest(c,L"GET",path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,parts.nScheme==INTERNET_SCHEME_HTTPS?WINHTTP_FLAG_SECURE:0):nullptr;
    if(r&&WinHttpSendRequest(r,L"Accept: application/vnd.github+json\r\n",DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,0)&&WinHttpReceiveResponse(r,nullptr)){
        DWORD status=0,size=sizeof(status);
        WinHttpQueryHeaders(r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX);
        if(status==200)for(;;){
            DWORD n=0;if(!WinHttpQueryDataAvailable(r,&n)||!n||body.size()>(1u<<20))break;
            size_t at=body.size();body.resize(at+n);DWORD got=0;
            if(!WinHttpReadData(r,body.data()+at,n,&got)){body.resize(at);break;}
            body.resize(at+got);
        }
    }
    if(r)WinHttpCloseHandle(r);if(c)WinHttpCloseHandle(c);WinHttpCloseHandle(s);
    body.push_back(0);return body;
}
static volatile LONG checking,checked,last_outcome;static bool asked; // (the EXTRA menu's UPDATE: a check on request; last_outcome: 0=failed, 1=current, 2=available)
static DWORD WINAPI check_now(void *);
static DWORD WINAPI check(void *arg){DWORD r=check_now(arg);InterlockedExchange(&checked,1);InterlockedExchange(&checking,0);return r;}
static DWORD WINAPI check_now(void *){
    InterlockedExchange(&last_outcome,0);
    const char *api=getenv("DRTC_UPDATE_API");
    wchar_t url[512];
    if(api&&*api)MultiByteToWideChar(CP_UTF8,0,api,-1,url,512);
    else wcscpy(url,L"https://api.github.com/repos/SicksSens3/death-road-together/releases/latest");
    auto body=http_get(url);
    if(body.size()<2){log_line("Update check: no answer from GitHub.");return 0;}
    const char *json=body.data();
    char tag[48]{},link[512]{},digest[80]{};
    const char *asset=strstr(json,"\"Online-Mod.zip\"");
    if(!json_string(json,"tag_name",nullptr,tag,sizeof(tag))||!asset||
       !json_string(json,"browser_download_url",asset,link,sizeof(link))||!json_string(json,"digest",asset,digest,sizeof(digest))){
        log_line("Update check: the newest release isn't complete yet (no Online-Mod.zip or checksum); try again in a minute.");return 0;}
    char expected[512];
    snprintf(expected,sizeof(expected),"https://github.com/SicksSens3/death-road-together/releases/download/%s/Online-Mod.zip",tag);
    if(!release_tag_valid(tag)||
       strncmp(digest,"sha256:",7)||strlen(digest)!=71||strspn(digest+7,"0123456789abcdef")!=64||
       (strcmp(link,expected)&&!(api&&*api))){log_line("Update check: the release's download or checksum looks wrong; ignored.");return 0;}
    if(compare(tag,installed)<=0){InterlockedExchange(&last_outcome,1);char t[128];snprintf(t,sizeof(t),"Update check: up to date (installed %s, newest %s).",installed,tag);log_line(t);return 0;}
    AcquireSRWLockExclusive(&lock);
    snprintf(latest,sizeof(latest),"%s",tag);snprintf(zip_url,sizeof(zip_url),"%s",link);snprintf(sha256,sizeof(sha256),"%s",digest+7);
    ready=true;ReleaseSRWLockExclusive(&lock);
    InterlockedExchange(&last_outcome,2);
    char line[160];snprintf(line,sizeof(line),"Update available: %s (installed %s).",tag,installed);log_line(line);
    return 0;
}
// At start (main thread): read the installed version, then check in the background.
static void begin(){
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\..\\overlay-manifest.json",config_dir);
    FILE *f=fopen(path,"rb");if(f){
        char text[4096]{};fread(text,1,sizeof(text)-1,f);fclose(f);
        json_string(text,"version",nullptr,installed,sizeof(installed));
    }
    if(getenv("DRTC_NO_UPDATE_CHECK")||!installed[0])return;
    InterlockedExchange(&checking,1);
    if(HANDLE t=CreateThread(nullptr,0,check,nullptr,0,nullptr))CloseHandle(t);else InterlockedExchange(&checking,0);
}
static bool available(){AcquireSRWLockShared(&lock);bool r=ready&&!started_script;ReleaseSRWLockShared(&lock);return r;}
static const char *label(){return "UPDATE";} // (the version is in the log and the status line)
static void clicked(){
    if(!available())return;
    char root[MAX_PATH];snprintf(root,sizeof(root),"%s\\..",config_dir);
    char full[MAX_PATH];if(!GetFullPathNameA(root,MAX_PATH,full,nullptr))return;
    char script[MAX_PATH];snprintf(script,sizeof(script),"%s\\Update Online.ps1",full);
    if(GetFileAttributesA(script)==INVALID_FILE_ATTRIBUTES){set_status("Update script missing. Download the newest release from GitHub.");return;}
    char ps[MAX_PATH];if(!GetSystemDirectoryA(ps,MAX_PATH))return;
    strcat(ps,"\\WindowsPowerShell\\v1.0\\powershell.exe");
    char command[2048];
    AcquireSRWLockShared(&lock);
    if(!release_tag_valid(latest)){
        ReleaseSRWLockShared(&lock);set_status("Invalid update version.");return;
    }
    const int length=snprintf(command,sizeof(command),"\"%s\" -NoProfile -ExecutionPolicy Bypass -File \"%s\" -Url \"%s\" -Sha256 %s -Version \"%s\" -WaitPid %lu%s",
             ps,script,zip_url,sha256,latest,GetCurrentProcessId(),getenv("DRTC_UPDATE_NO_RESTART")?" -NoRestart":""); // (tests: no restart)
    ReleaseSRWLockShared(&lock);
    if(length<0||size_t(length)>=sizeof(command)){set_status("Update path is too long.");return;}
    STARTUPINFOA si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    // outlive the game: leave its job when allowed (a launcher may close the job with the game)
    if(!CreateProcessA(ps,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_BREAKAWAY_FROM_JOB,nullptr,full,&si,&pi)&&
       !CreateProcessA(ps,command,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,full,&si,&pi)){set_status("Could not start the updater.");return;}
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    AcquireSRWLockExclusive(&lock);started_script=true;ReleaseSRWLockExclusive(&lock);
    log_line("Updater started. Installation begins when the game closes.");
    set_status("The update installs when you quit. The game restarts by itself.");
    // the game's own quit: SDL_QUIT, which shows its QUIT? prompt
    if(auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent")){uint8_t e[56]{};uint32_t type=0x100;memcpy(e,&type,4);push(e);}
}
// The EXTRA menu's UPDATE entry: its label, and what choosing it does.
static const char *menu_label(){
    static char text[64];
    if(available()){AcquireSRWLockShared(&lock);const char *v=latest;while(*v&&(*v<'0'||*v>'9'))v++;
        snprintf(text,sizeof(text),"UPDATE TO %.24s",*v?v:latest);ReleaseSRWLockShared(&lock);
        for(char *c=text;*c;c++)if(*c>='a'&&*c<='z')*c-=32;return text;}
    return "CHECK FOR UPDATES";
}
static void menu_choose(){
    if(available()){clicked();return;}
    if(!installed[0]){set_status("This install has no version information.");eval_local("dr-online-status topmsg");return;}
    asked=true;
    if(!InterlockedCompareExchange(&checking,1,0)){
        InterlockedExchange(&checked,0);
        if(HANDLE t=CreateThread(nullptr,0,check,nullptr,0,nullptr))CloseHandle(t);else{asked=false;InterlockedExchange(&checking,0);}
    }
    set_status("Checking GitHub for a new version...");eval_local("dr-online-status topmsg");
}
// Every tick: the answer to a check the player asked for.
static void tick(){
    if(!asked||!InterlockedCompareExchange(&checked,0,0))return;
    asked=false;char text[160];
    LONG outcome=InterlockedCompareExchange(&last_outcome,0,0);
    if(available())snprintf(text,sizeof(text),"New version %s found. Choose UPDATE in EXTRA (or on the title) to install it.",latest);
    else if(outcome==1)snprintf(text,sizeof(text),"You have the newest version (%s).",installed);
    else snprintf(text,sizeof(text),"Could not reach GitHub to check for updates. Try again later.");
    set_status(text);eval_local("dr-online-status topmsg");
}
}
