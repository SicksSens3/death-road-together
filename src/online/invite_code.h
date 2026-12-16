// Invite code proof uses the authenticated transport nonce. Lobby data never contains the code.
#pragma once
#include "invite_code_format.h"

namespace invite_code {
static char secret[drinvite::MaxSecretLen+1],joining[sizeof(secret)];
static uint64_t issued;
static drinvite::ProofBudget attempts;
static bool active(){return hosting&&secret[0]&&drinvite::code_live(issued,GetTickCount64());}

static bool proof(const char *key,uint64_t owner,uint64_t guest,const uint8_t *nonce,uint8_t *out){
    if(!owner||!guest||!lobby_id||strlen(key)!=drinvite::MaxSecretLen)return false;
    uint8_t data[72];
    memcpy(data,&lobby_id,8);memcpy(data+8,&owner,8);memcpy(data+16,&guest,8);
    memcpy(data+24,nonce,16);memcpy(data+40,dr_content_fingerprint,32);
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)>=0&&
        BCryptCreateHash(alg,&hash,nullptr,0,(PUCHAR)key,drinvite::MaxSecretLen,0)>=0&&
        BCryptHashData(hash,data,sizeof(data),0)>=0&&BCryptFinishHash(hash,out,32,0)>=0;
    if(hash)BCryptDestroyHash(hash);
    if(alg)BCryptCloseAlgorithmProvider(alg,0);
    return ok;
}

static bool clipboard_set(const char *text){
    // The test bench (fake Steam) never touches the real Windows clipboard: it belongs to the PC owner.
    if(getenv("DRTC_FAKE_STEAM")){
        if(const char *file=getenv("DRTC_TEST_CLIPBOARD_FILE")){
            if(FILE *f=fopen(file,"wb")){bool ok=fwrite(text,1,strlen(text),f)==strlen(text);return fclose(f)==0&&ok;}
        }
        return false;
    }
    if(!OpenClipboard(nullptr))return false;
    EmptyClipboard();
    size_t n=strlen(text)+1;
    HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,n);
    if(h){
        if(void *dst=GlobalLock(h)){memcpy(dst,text,n);GlobalUnlock(h);}else{GlobalFree(h);CloseClipboard();return false;}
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
        if(auto p=(const char*)GlobalLock(h)){size_t n=strnlen(p,std::min<size_t>(GlobalSize(h),cap));if(n<cap&&n<GlobalSize(h))memcpy(out,p,n+1);GlobalUnlock(h);}
    }
    CloseClipboard();
    return out[0]!=0;
}

static bool copy(bool refresh){
    if(!hosting||!lobby_id||party_active)return false;
    if(refresh||!active()){
        issued=0;SecureZeroMemory(secret,sizeof(secret));
        uint8_t r[drinvite::MaxSecretLen]{};
        if(BCryptGenRandom(nullptr,r,sizeof(r),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0){
            set_status("Unable to create an invite.");return false;
        }
        for(size_t i=0;i<sizeof(r);i++)secret[i]=drinvite::Alphabet[r[i]%drinvite::AlphabetLen];
        SecureZeroMemory(r,sizeof(r));issued=GetTickCount64();
    }
    char code[48]{};
    bool ok=drinvite::format_code(lobby_id,secret,code,sizeof(code))&&clipboard_set(code);
    SecureZeroMemory(code,sizeof(code));
    if(ok&&!open_lobby)ok=p_SteamAPI_ISteamMatchmaking_SetLobbyType(matchmaking,lobby_id,k_ELobbyTypeFriendsOnly);
    if(!ok){issued=0;set_status("Invite unavailable. Try again.");return false;}
    set_status("Code copied. REFRESH issues a new ten-minute code.");
    return true;
}
// Returning false selects the stock in-game friend picker. Steam's overlay
// does not tell us which account was invited and cannot grant individual access.
static bool overlay(){return false;}

static void leave_for_code();
static bool preview_is_busy();

// guest: join with the code on the clipboard
static bool join(){
    char text[256]{};uint64_t lobby=0;char code[sizeof(secret)]{};
    if(!clipboard_get(text,sizeof(text))||!drinvite::parse_code(text,lobby,code)||strlen(code)!=drinvite::MaxSecretLen){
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

static void clear_joining(){SecureZeroMemory(joining,sizeof(joining));}
static void revoke(){issued=0;SecureZeroMemory(secret,sizeof(secret));}
static void reset(){revoke();clear_joining();attempts={};}
} // namespace invite_code
