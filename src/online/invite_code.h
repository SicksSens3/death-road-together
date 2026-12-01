// Inviting (Death Road Together): Steam's own invite overlay, and friend codes.
//
// INVITE opens Steam's overlay invite dialog for the lobby. A friend code ("DRT-<lobby>-<secret>") lets
// anyone you give it to join: copying it makes the lobby joinable by its ID but hidden from lists
// (friends-only, unless OPEN LOBBY is on); the joiner's game puts the secret in its lobby member
// data ("drt-code") before connecting, and the host lets in members whose secret matches. REFRESH makes
// a new secret, so codes given out before stop working.
namespace invite_code {
static char secret[9];       // host: the current code's secret ("" = no code)
static char joining[9];      // guest: the secret of the code we're joining with
static uint64_t connect_at;  // guest: connect to the host after our member data has gone out
static bool overlay_used;    // host: invites went out through Steam's overlay (a private lobby admits only the invited)
static const char *alphabet="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
template<class F> static F api_fn(const char *name){return resolve<F>(api,name);}
static void base36(uint64_t v,char *out){char t[16];int n=0;do{t[n++]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[v%36];v/=36;}while(v&&n<15);
    for(int i=0;i<n;i++)out[i]=t[n-1-i];out[n]=0;}
static bool parse(const char *text,uint64_t &lobby,char *code){
    char clean[64]{};int n=0;
    for(const char *p=text;*p&&n<63;p++){char c=*p;if(c>='a'&&c<='z')c-=32;if((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')clean[n++]=c;}
    if(strncmp(clean,"DRT-",4))return false;
    char *dash=strchr(clean+4,'-');if(!dash||strlen(dash+1)<4||strlen(dash+1)>8)return false;
    *dash=0;lobby=0;for(char *p=clean+4;*p;p++){int d=*p>='0'&&*p<='9'?*p-'0':*p-'A'+10;if(d<0||d>35)return false;lobby=lobby*36+d;}
    strcpy(code,dash+1);
    CSteamID id(lobby);return id.IsValid()&&id.IsLobby();
}
static bool clipboard_set(const char *text){
    // the test bench (fake Steam) never touches the real clipboard: it's the PC owner's
    if(getenv("DRTC_FAKE_STEAM")){char t[96];snprintf(t,sizeof(t),"test: (not copied to the clipboard) %s",text);log_line(t);return true;}
    if(!OpenClipboard(nullptr))return false;EmptyClipboard();
    size_t n=strlen(text)+1;HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,n);
    if(h){memcpy(GlobalLock(h),text,n);GlobalUnlock(h);if(!SetClipboardData(CF_TEXT,h))GlobalFree(h);}
    CloseClipboard();return h!=nullptr;
}
static bool clipboard_get(char *out,size_t cap){
    out[0]=0;if(!OpenClipboard(nullptr))return false;
    if(HANDLE h=GetClipboardData(CF_TEXT)){if(auto p=(const char*)GlobalLock(h)){snprintf(out,cap,"%s",p);GlobalUnlock(h);}}
    CloseClipboard();return out[0]!=0;
}
static void new_secret(){
    uint8_t r[6]{};BCryptGenRandom(nullptr,r,sizeof(r),BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    for(int i=0;i<6;i++)secret[i]=alphabet[r[i]%32];secret[6]=0;
}
// host: copy the code (making one first if needed)
static bool copy(bool refresh){
    if(!hosting||!lobby_id)return false;
    if(refresh||!secret[0])new_secret();
    // friends-only, so Steam lets a friend in by the lobby's ID (an invisible lobby refused them: "an invite
    // may be required"); who may connect is still checked here, by the code's secret
    if(!open_lobby)if(auto set=api_fn<bool(*)(void*,uint64_t,int)>("SteamAPI_ISteamMatchmaking_SetLobbyType"))set(matchmaking,lobby_id,k_ELobbyTypeFriendsOnly);
    char id[16];base36(lobby_id,id);char code[48];snprintf(code,sizeof(code),"DRT-%s-%s",id,secret);
    bool ok=clipboard_set(code);
    char text[160];snprintf(text,sizeof(text),ok?"%s code copied: %s  Friends paste it with JOIN WITH FRIEND CODE.":"Code: %s (couldn't copy it)",refresh?"New":"Friend",code);
    if(!ok)snprintf(text,sizeof(text),"Code: %s (couldn't copy it)",code);
    set_status(text);return ok;
}
// host: Steam's overlay invite dialog
static bool overlay(){
    if(!hosting||!lobby_id)return false;
    auto enabled=api_fn<bool(*)(void*)>("SteamAPI_ISteamUtils_IsOverlayEnabled");
    auto open=api_fn<void(*)(void*,uint64_t)>("SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog");
    if(!open||(enabled&&!enabled(utils))){set_status("The Steam overlay is off. Turn it on in Steam (Settings > In Game), or share a friend code.");return false;}
    open(friends_api,lobby_id);overlay_used=true;set_status("Pick friends in the Steam overlay. They join when they accept.");return true;
}
// guest: join with the code on the clipboard
static void leave_for_code();
static bool join(){
    char text[128];uint64_t lobby=0;char code[9]{};
    if(!clipboard_get(text,sizeof(text))||!parse(text,lobby,code)){set_status("Copy your friend's code (DRT-...) first, then choose JOIN WITH FRIEND CODE.");return false;}
    if(pending_call){set_status("Busy with another lobby action: try again in a moment.");return false;}
    // your own lobby with nobody else in it is left for the friend's (anyone else there: leave it yourself)
    if(lobby_id){
        bool alone=hosting;for(int i=1;i<4;i++)if(seats[i].id)alone=false;
        if(!alone){set_status("Leave the current lobby first.");return false;}
        leave_for_code();
    }
    strcpy(joining,code);owner_from_invite=0;approved_host=0;accepted_lobby=lobby;command=2;
    set_status("Joining with the friend code...");return true;
}
// host: does this lobby member hold the current code?
static bool holds_code(uint64_t id){
    if(!hosting||!secret[0]||!lobby_id)return false;
    auto get=api_fn<const char*(*)(void*,uint64_t,uint64_t,const char*)>("SteamAPI_ISteamMatchmaking_GetLobbyMemberData");
    const char *v=get?get(matchmaking,lobby_id,id,"drt-code"):nullptr;
    return v&&!strcmp(v,secret);
}
// guest, after entering the lobby with a code: our secret into our member data
static void announce(){
    if(!joining[0]||!lobby_id)return;
    if(auto set=api_fn<void(*)(void*,uint64_t,const char*,const char*)>("SteamAPI_ISteamMatchmaking_SetLobbyMemberData"))set(matchmaking,lobby_id,"drt-code",joining);
}
static void reset(){secret[0]=0;joining[0]=0;connect_at=0;overlay_used=false;}
}
