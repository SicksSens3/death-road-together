// Inviting (Death Road Together): Steam's own invite overlay, and friend codes.
//
// INVITE opens Steam's overlay invite dialog for the lobby. A friend code ("DRT-<lobby>-<secret>") lets
// anyone you give it to join: copying it makes the lobby joinable by its ID (friends-only, unless
// OPEN LOBBY is on); the joiner's game puts the secret in its lobby member data ("drt-code") before
// connecting, and the host admits members whose secret matches. REFRESH makes a new secret, so codes
// given out before stop working for new joiners without kicking players already in the lobby.
#pragma once
#include "invite_code_format.h"

namespace invite_code {
static char secret[9];       // host: the current code's secret ("" = no code)
static char joining[9];      // guest: the secret of the code we're joining with
static uint64_t connect_at;  // guest: connect to the host after our member data has gone out
static bool overlay_used;    // host: invites went out through Steam's overlay (a private lobby admits only the invited)
static uint64_t admitted[16];// host: Steam IDs already admitted by a valid friend code in this lobby

template<class F> static F api_fn(const char *name){return resolve<F>(api,name);}

static bool clipboard_set(const char *text){
    // The test bench (fake Steam) never touches the real Windows clipboard: it belongs to the PC owner.
    if(getenv("DRTC_FAKE_STEAM")){
        if(const char *file=getenv("DRTC_TEST_CLIPBOARD_FILE")){
            if(FILE *f=fopen(file,"wb")){fwrite(text,1,strlen(text),f);fclose(f);}
        }
        char t[96];snprintf(t,sizeof(t),"test: (not copied to the clipboard) %s",text);log_line(t);
        return true;
    }
    if(!OpenClipboard(nullptr))return false;
    EmptyClipboard();
    size_t n=strlen(text)+1;
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,n);
    if(h){
        if(void *dst=GlobalLock(h)){memcpy(dst,text,n);GlobalUnlock(h);}
        if(!SetClipboardData(CF_TEXT,h)){GlobalFree(h);h=nullptr;}
    }
    CloseClipboard();
    return h!=nullptr;
}

static bool clipboard_get(char *out,size_t cap){
    if(!out||!cap)return false;
    out[0]=0;
    if(getenv("DRTC_FAKE_STEAM")){
        const char *file=getenv("DRTC_TEST_CLIPBOARD_FILE");
        if(!file||!*file)return false;
        FILE *f=fopen(file,"rb");if(!f)return false;
        size_t n=fread(out,1,cap-1,f);fclose(f);
        out[n]=0;return out[0]!=0;
    }
    if(!OpenClipboard(nullptr))return false;
    if(HANDLE h=GetClipboardData(CF_TEXT)){
        if(auto p=(const char*)GlobalLock(h)){snprintf(out,cap,"%s",p);GlobalUnlock(h);}
    }
    CloseClipboard();
    return out[0]!=0;
}

static void new_secret(){
    uint8_t r[6]{};
    BCryptGenRandom(nullptr,r,sizeof(r),BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    for(int i=0;i<6;i++)secret[i]=drinvite::Alphabet[r[i]%drinvite::AlphabetLen];
    secret[6]=0;
}

// host: copy the code (making one first if needed)
static bool copy(bool refresh){
    if(!hosting||!lobby_id)return false;
    if(refresh||!secret[0])new_secret();
    // Friends-only so Steam lets a friend in by the lobby's ID (an invisible/private lobby refused them
    // without a direct invite); who may connect is still checked here by the code's secret.
    if(!open_lobby)if(auto set=api_fn<bool(*)(void*,uint64_t,int)>("SteamAPI_ISteamMatchmaking_SetLobbyType"))
        set(matchmaking,lobby_id,k_ELobbyTypeFriendsOnly);
    char code[48]{};
    if(!drinvite::format_code(lobby_id,secret,code,sizeof(code)))return false;
    bool ok=clipboard_set(code);
    char text[160];
    if(ok)snprintf(text,sizeof(text),"%s code copied: %s  Friends paste it with JOIN WITH FRIEND CODE.",refresh?"New":"Friend",code);
    else snprintf(text,sizeof(text),"Code: %s (couldn't copy it)",code);
    set_status(text);
    return ok;
}

// host: Steam's overlay invite dialog
static bool overlay(){
    if(!hosting||!lobby_id)return false;
    auto enabled=api_fn<bool(*)(void*)>("SteamAPI_ISteamUtils_IsOverlayEnabled");
    auto open=api_fn<void(*)(void*,uint64_t)>("SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog");
    if(!open||(enabled&&!enabled(utils))){
        set_status("The Steam overlay is off. Turn it on in Steam (Settings > In Game), or share a friend code.");
        return false;
    }
    open(friends_api,lobby_id);
    overlay_used=true;
    set_status("Pick friends in the Steam overlay. They join when they accept.");
    return true;
}

static void leave_for_code();
static bool preview_is_busy();

// guest: join with the code on the clipboard
static bool join(){
    char text[256]{};uint64_t lobby=0;char code[9]{};
    if(!clipboard_get(text,sizeof(text))||!drinvite::parse_code(text,lobby,code)){
        set_status("Copy your friend's code (DRT-...) first, then choose JOIN WITH FRIEND CODE.");
        return false;
    }
    CSteamID id(lobby);
    if(!id.IsValid()||!id.IsLobby()){
        set_status("Copy your friend's code (DRT-...) first, then choose JOIN WITH FRIEND CODE.");
        return false;
    }
    if(lobby==lobby_id){set_status("You are already in that lobby.");return false;}
    if(pending_call||preview_is_busy()){set_status("Busy with another lobby action: try again in a moment.");return false;}
    // Your own lobby with nobody else in it is left for the friend's (anyone else there: leave it yourself).
    if(lobby_id){
        bool alone=hosting&&!party_active;
        for(int i=1;i<4;i++)if(seats[i].id)alone=false;
        if(!alone){set_status("Leave the current lobby first.");return false;}
        leave_for_code();
    }
    strcpy(joining,code);
    owner_from_invite=0;approved_host=0;accepted_lobby=lobby;command=2;
    set_status("Joining with the friend code...");
    return true;
}

// host: does this lobby member currently hold the active code?
static bool holds_code(uint64_t id){
    if(!hosting||!secret[0]||!lobby_id)return false;
    auto get=api_fn<const char*(*)(void*,uint64_t,uint64_t,const char*)>("SteamAPI_ISteamMatchmaking_GetLobbyMemberData");
    const char *v=get?get(matchmaking,lobby_id,id,"drt-code"):nullptr;
    return drinvite::secrets_equal(v,secret);
}

static void remember_admitted(uint64_t id){
    if(!id)return;
    for(auto &a:admitted)if(a==id||!a){a=id;return;}
}

static bool was_admitted(uint64_t id){
    if(!id)return false;
    for(auto a:admitted)if(a==id)return true;
    return false;
}

// guest, after entering the lobby with a code: publish our secret into lobby member data
static void announce(){
    if(!joining[0]||!lobby_id)return;
    if(auto set=api_fn<void(*)(void*,uint64_t,const char*,const char*)>("SteamAPI_ISteamMatchmaking_SetLobbyMemberData"))
        set(matchmaking,lobby_id,"drt-code",joining);
}

static void clear_joining(){joining[0]=0;connect_at=0;}

static void reset(){
    secret[0]=0;joining[0]=0;connect_at=0;overlay_used=false;
    memset(admitted,0,sizeof(admitted));
}
} // namespace invite_code
