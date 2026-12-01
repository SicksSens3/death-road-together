/* Steam lobby and host-authoritative co-op for the isolated online runtime. */
#define WIN32_LEAN_AND_MEAN
#include <set>
#include <map>
#include <windows.h>
#include <GL/gl.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "steam_api_common.h"
#include "isteamnetworkingsockets.h"
#include "isteamnetworkingutils.h"
#include "isteammatchmaking.h"
#include "isteamfriends.h"
#include <vector>
#include <algorithm>
#include "protocol.h"
#include "content.h"
static uint8_t dr_content_fingerprint[32];
static char dr_content_fingerprint_hex[65];
static drnet::ContentCatalog content_catalog;
static bool load_content_catalog(const char *game){
    char path[MAX_PATH];
    if(snprintf(path,sizeof(path),"%s\\online-content.dat",game)>=int(sizeof(path)))return false;
    FILE *file=fopen(path,"rb");if(!file)return false;
    uint8_t bytes[drnet::ContentBytes+1];size_t size=fread(bytes,1,sizeof(bytes),file);
    bool ok=!ferror(file)&&content_catalog.load(bytes,size);fclose(file);return ok;
}
static bool load_fingerprint(){
    const char *value=getenv("DRTC_ONLINE_FINGERPRINT");
    if(!value||strlen(value)!=64)return false;
    for(size_t i=0;i<64;i++){
        const char *digits="0123456789abcdef";
        const char *digit=strchr(digits,value[i]);
        if(!digit)return false;
        if(i%2)dr_content_fingerprint[i/2]|=uint8_t(digit-digits);
        else dr_content_fingerprint[i/2]=uint8_t((digit-digits)<<4);
    }
    memcpy(dr_content_fingerprint_hex,value,65);
    return true;
}

using drnet::Type;
static HMODULE api;
static void *client,*user,*matchmaking,*friends_api,*utils;
static ISteamNetworkingSockets *sockets;
static ISteamNetworkingUtils *netutils;
static DWORD main_thread;
static uint64_t self_id,lobby_id,host_id;
static HSteamListenSocket listener;
struct Peer {
    HSteamNetConnection connection{};
    uint64_t peer_id{},connected_at{},last_message{},last_ping{};
    drnet::Session session{};
    drnet::Rate rate{};
    drmission::Input input{};
    uint64_t input_at{},world_window{},controls_window{};
    unsigned world_packets{},controls_packets{};
    uint32_t mission_epoch{};
    bool has_view{};int last_living=-1;
    drvote::Rules last_rules{};
    drmission::CrewEntry last_crew[8]{};
};
static Peer peers[3];
static drnet::Seat seats[4];
static bool guest_on_road, in_shared_run, left_title;
static drnet::Character guest_draft;
static bool game_mode, open_lobby, want_open, invite_after_create, party_active, town_session;
static bool access_valid;
static uint64_t approved_host, accepted_lobby, owner_from_invite;
static void pump_invite();
static bool invite_notice;
static void show_invite_status(const char *);
static bool preview_busy();
static int selected_seat;
static unsigned run_ending,shown_ending;
static bool return_requested,quit_requested;
static bool restart_requested; // host: everyone died, RESTART RUN: back to the lobby, then a new run at once
static uint64_t restart_at;
static bool receive_activity(unsigned);
static bool receive_return(unsigned);
// Published only while the native campaign is driving or its road menu is open.
enum RoadState:uint8_t {RoadUnavailable,RoadDriving,RoadPaused};
static RoadState road_state=RoadUnavailable;
static bool road_pause_key();
static bool receive_road_pause(unsigned);
static void update_online_ui();
namespace text_size {static void menu_button_gaps();}
namespace mission { static void clear_followers(); }
static void reset_run_navigation(){road_state=RoadUnavailable;mission::clear_followers();run_ending=shown_ending=0;return_requested=quit_requested=false;}
static uint64_t last_poll;
static bool engine_valid(const drnet::Character &c);
static void party_frame();
static void open_friend_picker();
static void push_roster();
static bool receive_rare(const drnet::Character &c);
static bool mission_receive(Peer &,const drnet::Packet &);
static void mission_tick();
static void mission_reset();
static bool mission_install();
static void mission_character(int,int);
static bool mission_owned(int);
static int vote_setting(int,int);
static const char *vote_setting_text();
static int guest_rule(int);
static const char *road_crew_name(int);
static void refresh_road_roster(bool close);
static void preview_join(uint64_t);
static void preview_tick();
static void clear_preview();
static void finish_join();
static bool preview_matches(uint64_t);
static bool publish_shop();
static void progression_tick();
static bool shared_progress(const drnet::Packet &);
static void extract_survivor(int);
static unsigned living_seats();
static void seat_tick();

static bool sound_receive(const drnet::Packet &);
static void ready_toggle();
static bool particles_receive(const drnet::Packet &);
static void particles_tick();
static void particles_reset();
static bool world_receive(const drnet::Packet &);
static void world_reset();
static void particle_draw(int,int,float,float,float,bool);
static const char *ready_label();
static bool ready_receive(Peer &,const drnet::Packet &);
static void ready_tick();
static void ready_reset();
static bool light_receive(const drnet::Packet &);
static void light_tick();
static void light_reset();
static void update_tick();
static void sound_tick();
static void sound_reset();
static void vote_tick();
static bool vote_receive(Peer &,const drnet::Packet &);
static void vote_reset();
static void dismiss_local_panel();
static bool vote_showing();
static bool mission_cycle_key();
static void received_award(unsigned key,unsigned amount);
static void clear_party(){memset(seats,0,sizeof(seats));seats[0].id=self_id;guest_on_road=in_shared_run=left_title=false;guest_draft={};party_active=town_session=false;selected_seat=0;}
static Peer *by_handle(HSteamNetConnection h){for(auto &p:peers)if(h&&p.connection==h)return &p;return nullptr;}
static Peer *by_id(uint64_t id){for(auto &p:peers)if(id&&p.peer_id==id)return &p;return nullptr;}
static Peer *unused(){for(auto &p:peers)if(!p.connection)return &p;return nullptr;}
static SteamAPICall_t pending_call;
static int pending_kind,command;
static bool hosting,started,available;
static bool private_lobby_created,private_listener_created;
static drnet::Access access;

static uint32_t pings_received;
static int auth_status,relay_status;
static char status_text[256]="Not initialized",game_dir[MAX_PATH],config_dir[MAX_PATH],save_dir[MAX_PATH],config_path[MAX_PATH];
template<class T> static T resolve(HMODULE module,const char *name){
    FARPROC symbol=GetProcAddress(module,name);T result;
    static_assert(sizeof(result)==sizeof(symbol),"Function pointer size");
    memcpy(&result,&symbol,sizeof(result));return result;
}

// Use the existing DLL's flat C entry points for legacy utility interfaces.
// This avoids CSteamID-by-value C++ ABI differences with a MinGW-built addon.
#define API(ret,name,...) static ret (__cdecl *p_##name)(__VA_ARGS__)
API(void*,SteamClient);
API(int,SteamAPI_GetHSteamUser);API(int,SteamAPI_GetHSteamPipe);
API(void,SteamAPI_RunCallbacks);
API(void*,SteamAPI_ISteamClient_GetISteamUser,void*,int,int,const char*);
API(void*,SteamAPI_ISteamClient_GetISteamFriends,void*,int,int,const char*);
API(void*,SteamAPI_ISteamClient_GetISteamMatchmaking,void*,int,int,const char*);
API(void*,SteamAPI_ISteamClient_GetISteamUtils,void*,int,const char*);
API(void*,SteamAPI_ISteamClient_GetISteamGenericInterface,void*,int,int,const char*);
API(bool,SteamAPI_ISteamUser_BLoggedOn,void*);
API(uint64_t,SteamAPI_ISteamUser_GetSteamID,void*);
API(uint32_t,SteamAPI_ISteamUtils_GetAppID,void*);
API(bool,SteamAPI_ISteamUtils_IsAPICallCompleted,void*,uint64_t,bool*);
API(bool,SteamAPI_ISteamUtils_GetAPICallResult,void*,uint64_t,void*,int,int,bool*);
API(uint64_t,SteamAPI_ISteamMatchmaking_CreateLobby,void*,int,int);
API(bool,SteamAPI_ISteamMatchmaking_RequestLobbyData,void*,uint64_t);
API(uint64_t,SteamAPI_ISteamMatchmaking_JoinLobby,void*,uint64_t);
API(void,SteamAPI_ISteamMatchmaking_LeaveLobby,void*,uint64_t);
API(uint64_t,SteamAPI_ISteamMatchmaking_GetLobbyOwner,void*,uint64_t);
API(int,SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit,void*,uint64_t);
API(int,SteamAPI_ISteamMatchmaking_GetNumLobbyMembers,void*,uint64_t);
API(uint64_t,SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex,void*,uint64_t,int);
API(bool,SteamAPI_ISteamMatchmaking_SetLobbyData,void*,uint64_t,const char*,const char*);
API(const char*,SteamAPI_ISteamMatchmaking_GetLobbyData,void*,uint64_t,const char*);
API(bool,SteamAPI_ISteamMatchmaking_SetLobbyType,void*,uint64_t,int);
API(const char*,SteamAPI_ISteamFriends_GetFriendPersonaName,void*,uint64_t);
API(const char*,SteamAPI_ISteamFriends_GetPersonaName,void*);
API(bool,SteamAPI_ISteamFriends_GetFriendGamePlayed,void*,uint64_t,FriendGameInfo_t*);
API(int,SteamAPI_ISteamFriends_GetFriendCount,void*,int);
API(uint64_t,SteamAPI_ISteamFriends_GetFriendByIndex,void*,int,int);
API(bool,SteamAPI_ISteamMatchmaking_InviteUserToLobby,void*,uint64_t,uint64_t);
API(void,SteamAPI_RegisterCallback,CCallbackBase*,int);
API(void,SteamAPI_UnregisterCallback,CCallbackBase*);
API(bool,SteamAPI_ISteamMatchmaking_SetLobbyJoinable,void*,uint64_t,bool);
API(int,SteamAPI_ISteamFriends_GetFriendRelationship,void*,uint64_t);
static bool joinable(bool value){
    return p_SteamAPI_ISteamMatchmaking_SetLobbyJoinable(matchmaking,lobby_id,value);
}


static void log_line(const char *text){
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\online.log",save_dir);
    FILE *f=fopen(path,"a");if(f){fprintf(f,"%llu %s\n",(unsigned long long)GetTickCount64(),text);fclose(f);}
}
static void set_status(const char *s){snprintf(status_text,sizeof(status_text),"%s",s);log_line(s);}
static bool load_access(){
    char list[2048];DWORD n=GetPrivateProfileStringA("Access","AllowedSteamIDs","",list,sizeof(list),config_path);
    if(n>=sizeof(list)-1||!access.parse(list)){access_valid=false;access.count=0;set_status("Invalid allowlist. Access denied to everyone.");return false;}
    access_valid=true;return true;
}
static bool member(uint64_t id){
    if(!lobby_id||!id)return false;
    int n=p_SteamAPI_ISteamMatchmaking_GetNumLobbyMembers(matchmaking,lobby_id);
    if(n<1||n>4)return false;
    for(int i=0;i<n;i++)if(p_SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex(matchmaking,lobby_id,i)==id)return true;
    return false;
}
static bool lobby_pack_matches(){
    return !strcmp(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-online-protocol"),drnet::VersionText)
        &&!strcmp(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-online-pack"),dr_content_fingerprint_hex);
}
static uint64_t guests[16];
static std::vector<uint64_t> removed_guests;
static bool removed(uint64_t id){return std::find(removed_guests.begin(),removed_guests.end(),id)!=removed_guests.end();}
static bool grant(uint64_t id){for(auto &g:guests)if(g==id||!g){g=id;return true;}return false;}
static bool granted(uint64_t id){for(auto g:guests)if(g&&g==id)return true;return false;}
static bool friend_and_allowed(uint64_t id){
    return p_SteamAPI_ISteamFriends_GetFriendRelationship(friends_api,id)==k_EFriendRelationshipFriend;
}
#include "invite_code.h"
static void leave();
static void invite_code::leave_for_code(){leave();}
static bool allowed(uint64_t id,bool authenticated){
    return !removed(id) && access_valid && authenticated && drnet::individual_steam_id(id) && id!=self_id && member(id)
        && (friend_and_allowed(id)||invite_code::holds_code(id)||(!hosting&&invite_code::joining[0]&&id==approved_host))
        && (access.contains(id)||(hosting&&(open_lobby||granted(id)||invite_code::holds_code(id)||invite_code::overlay_used))||(!hosting&&id==approved_host));
}
static void close_connection(Peer &peer,const char *why,int reason=4001){
    auto connection=peer.connection;
    if(connection&&sockets){sockets->CloseConnection(connection,reason,why,reason==4003);connection=0;}
    if(hosting){int i=int(&peer-peers)+1;seats[i]={};}
    peer=Peer{};
}
static void leave(){
    clear_preview();reset_run_navigation();removed_guests.clear();
    vote_reset();
    mission_reset();
    sound_reset();
    ready_reset();
    particles_reset();
    light_reset();
    world_reset();
    for(auto &p:peers)close_connection(p,"Session closed");
    memset(guests,0,sizeof(guests));clear_party();owner_from_invite=0;want_open=open_lobby=invite_after_create=false;approved_host=accepted_lobby=0;
    if(listener){sockets->CloseListenSocket(listener);listener=0;}
    if(lobby_id&&matchmaking)p_SteamAPI_ISteamMatchmaking_LeaveLobby(matchmaking,lobby_id);
    lobby_id=host_id=0;hosting=false;invite_code::reset();set_status("Lobby closed.");
}
static bool connection_authorized(const SteamNetConnectionInfo_t &info){
    uint64_t id=info.m_identityRemote.GetSteamID64();
    bool authenticated=!(info.m_nFlags&(k_nSteamNetworkConnectionInfoFlags_Unauthenticated|k_nSteamNetworkConnectionInfoFlags_Unencrypted|k_nSteamNetworkConnectionInfoFlags_LoopbackBuffers));
    return allowed(id,authenticated)&&(hosting||id==host_id);
}
static bool send_packet(Peer &peer,Type type,const void *body,size_t size){
    auto connection=peer.connection;auto &session=peer.session;
    if(!connection||session.tx==UINT32_MAX)return false;
    uint8_t data[drnet::MaxPacketBytes];size_t n=drnet::encode(data,type,++session.tx,session.nonce,body,size);
    if(!n)return false;
    return sockets->SendMessageToConnection(connection,data,uint32_t(n),k_nSteamNetworkingSend_Reliable,nullptr)==k_EResultOK;
}
static void on_connection(SteamNetConnectionStatusChangedCallback_t *event){
    if(GetCurrentThreadId()!=main_thread)return;
    auto &info=event->m_info;auto handle=event->m_hConn;uint64_t id=info.m_identityRemote.GetSteamID64();
    Peer *p=by_handle(handle);
    if(info.m_eState==k_ESteamNetworkingConnectionState_Connecting){
        if(!hosting){if(!p||id!=host_id)sockets->CloseConnection(handle,4002,"Unexpected peer",false);return;}
        if(info.m_hListenSocket!=listener||party_active||by_id(id)||!allowed(id,true)||!(p=unused())){
            sockets->CloseConnection(handle,4002,"Peer not permitted",false);return;
        }
        p->connection=handle;p->peer_id=id;p->connected_at=GetTickCount64();
        if(sockets->AcceptConnection(handle)!=k_EResultOK)close_connection(*p,"Accept failed");
    }else if(info.m_eState==k_ESteamNetworkingConnectionState_Connected){
        if(!p||!connection_authorized(info)||p->peer_id!=id){
            if(p)close_connection(*p,"Authenticated peer not permitted");
            else sockets->CloseConnection(handle,4002,"Unexpected peer",false);
            return;
        }
        p->last_message=p->connected_at=GetTickCount64();uint8_t seed[16]={};
        if(hosting&&BCryptGenRandom(nullptr,seed,sizeof(seed),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0){close_connection(*p,"Nonce generation failed");return;}
        p->session.begin(hosting,dr_content_fingerprint,seed);
        if(hosting&&!send_packet(*p,Type::Challenge,dr_content_fingerprint,32))close_connection(*p,"Challenge failed");
    }else if(info.m_eState==k_ESteamNetworkingConnectionState_ClosedByPeer||info.m_eState==k_ESteamNetworkingConnectionState_ProblemDetectedLocally){
        if(p){close_connection(*p,"Peer disconnected");if(hosting)push_roster();else {leave();if(info.m_eEndReason==4003)set_status("The host removed you from the lobby.");}}
        else sockets->CloseConnection(handle,4001,"Closed",false);
    }
}
static HSteamListenSocket listen_private(){
    SteamNetworkingConfigValue_t opts[2];
    opts[0].SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,(void*)on_connection);
    opts[1].SetInt32(k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,0); // SDR only; no direct-IP route
    return sockets->CreateListenSocketP2P(17,2,opts);
}
static void connect_host(){
    SteamNetworkingIdentity identity{};identity.SetSteamID64(host_id);
    SteamNetworkingConfigValue_t opts[2];opts[0].SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,(void*)on_connection);
    opts[1].SetInt32(k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,0);
    auto &p=peers[0];p.peer_id=host_id;p.connection=sockets->ConnectP2P(identity,17,2,opts);p.connected_at=GetTickCount64();
    if(!p.connection){leave();set_status("Steam relay connection failed.");}else set_status("Connecting to the authenticated lobby owner...");
}
static void poll_lobby(){
    if(!pending_call)return;bool failed=false;
    if(!p_SteamAPI_ISteamUtils_IsAPICallCompleted(utils,pending_call,&failed))return;
    uint64_t call=pending_call;int kind=pending_kind;pending_call=0;pending_kind=0;
    if(failed){clear_preview();approved_host=accepted_lobby=0;show_invite_status("Steam lobby request failed.");return;}
    if(kind==1){
        LobbyCreated_t r{};
        if(!p_SteamAPI_ISteamUtils_GetAPICallResult(utils,call,&r,sizeof(r),LobbyCreated_t::k_iCallback,&failed)||failed||r.m_eResult!=k_EResultOK){set_status("Private lobby creation failed.");return;}
        lobby_id=r.m_ulSteamIDLobby;host_id=self_id;hosting=true;
        if(p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id)!=self_id||!member(self_id)){leave();set_status("Lobby ownership check failed.");return;}
        if(!p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,"drtc-online-protocol",drnet::VersionText)||
           !p_SteamAPI_ISteamMatchmaking_SetLobbyData(matchmaking,lobby_id,"drtc-online-pack",dr_content_fingerprint_hex)){
            leave();set_status("Lobby metadata setup failed.");return;
        }
        if(game_mode&&!publish_shop()){leave();set_status("Could not publish Unlocks upgrades.");return;}
        private_lobby_created=true;seats[0].id=self_id;open_lobby=want_open;
        listener=listen_private();if(!listener){leave();set_status("Steam relay listener unavailable.");return;}
        private_listener_created=true;
        set_status(open_lobby?"Lobby open to Steam friends.":"Private lobby ready.");
        if(invite_after_create&&game_mode)open_friend_picker();
    }else{
        LobbyEnter_t r{};
        if(!p_SteamAPI_ISteamUtils_GetAPICallResult(utils,call,&r,sizeof(r),LobbyEnter_t::k_iCallback,&failed)||failed||r.m_EChatRoomEnterResponse!=k_EChatRoomEnterResponseSuccess){
            int why=failed?-1:int(r.m_EChatRoomEnterResponse);char t[160];
            snprintf(t,sizeof(t),"Couldn't join the lobby (Steam: %s). Ask your friend for a new invite or code.",
                why==2?"it no longer exists":why==3?"not allowed (needs an invite or friend)":why==4?"it's full":why==6?"banned":why==7?"limited account":why==8?"clan disabled":why==9?"community ban":why==10?"blocked you":why==11?"you blocked them":why==-1?"no answer":"error");
            log_line(t);clear_preview();approved_host=accepted_lobby=0;show_invite_status(t);return;}
        if(game_mode)dismiss_local_panel();
        lobby_id=r.m_ulSteamIDLobby;hosting=false;host_id=p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id);
        if(game_mode&&!preview_matches(lobby_id)){leave();show_invite_status("The host upgrades changed. Join again to review them.");return;}
        if(!lobby_pack_matches()){
            leave();set_status("Mod pack ID differs. Install the same mods and online version. No files will be downloaded.");return;
        }
        if(owner_from_invite==lobby_id&&!approved_host&&friend_and_allowed(host_id))approved_host=host_id;
        if(invite_code::joining[0]&&!approved_host)approved_host=host_id; // (joined with a friend code)
        owner_from_invite=0;
        if((approved_host&&host_id!=approved_host)||!member(self_id)||!allowed(host_id,true)){
            leave();show_invite_status("Host is not allowed.");return;
        }
        // with a friend code: our secret goes into our lobby member data first, and we connect once the
        // host can see it (connect_host from the tick)
        if(invite_code::joining[0]){invite_code::announce();invite_code::connect_at=GetTickCount64()+2000;set_status("Joining with the friend code...");return;}
        connect_host();
    }
}
static void push_roster(){
    uint8_t wire[drnet::SeatBytes];
    for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready){
        for(int i=0;i<4;i++){drnet::write_seat(wire,i,seats[i]);if(!send_packet(p,Type::SeatUpdate,wire,sizeof(wire))){close_connection(p,"Roster send failed");break;}}
    }
}
static void poll_messages(Peer &peer,uint64_t now){
    auto &connection=peer.connection;auto &peer_id=peer.peer_id;auto &session=peer.session;
    auto &connected_at=peer.connected_at;auto &last_message=peer.last_message;auto &last_ping=peer.last_ping;auto &rate=peer.rate;
    if(!connection)return;
    if(connected_at&&now-connected_at>15000&&session.phase!=drnet::Phase::Ready){close_connection(peer,"Handshake timeout");set_status("Transport handshake timed out.");return;}
    SteamNetConnectionInfo_t info{};
    if(!sockets->GetConnectionInfo(connection,&info))return;
    if(info.m_eState!=k_ESteamNetworkingConnectionState_Connected)return;
    if(!connection_authorized(info)||info.m_identityRemote.GetSteamID64()!=peer_id){close_connection(peer,"Permission revoked");set_status("Peer permission revoked.");return;}
    SteamNetworkingMessage_t *messages[96];int count=sockets->ReceiveMessagesOnConnection(connection,messages,hosting?8:96);
    for(int i=0;i<count;i++){
        auto message=messages[i];drnet::Packet packet{};
        // A rejected packet closes the peer. Release the rest of this batch without
        // letting an already-queued packet act on the cleared peer or seat.
        if(!connection){message->Release();continue;}
        bool valid=message->m_conn==connection&&message->m_identityPeer.GetSteamID64()==peer_id&&
                   message->m_cbSize>=0&&drnet::decode(message->m_pData,size_t(message->m_cbSize),packet)&&session.accept(packet);
        if(valid){
            if(!hosting&&((packet.type>=Type::MissionFrame&&packet.type<=Type::MissionActors)||packet.type==Type::VoteText||
                         packet.type==Type::CrewEntry||packet.type==Type::Resident||packet.type==Type::Appearance||packet.type==Type::MenuState||
                         packet.type==Type::Sound||packet.type==Type::Light||packet.type==Type::Particles||packet.type==Type::World)){
                if(now-peer.world_window>=1000){peer.world_window=now;peer.world_packets=0;}
                // Ten full 63-row scenes plus actor batches per second, with room for roster updates.
                valid=++peer.world_packets<=1536;
            }else if(hosting&&packet.type==Type::MissionInput){
                // a guest's controls, every frame: their own allowance (90 a second)
                if(now-peer.controls_window>=1000){peer.controls_window=now;peer.controls_packets=0;}
                valid=++peer.controls_packets<=90;
            }else valid=rate.take(now);
        }
        if(valid){
            last_message=now;
            if(packet.type==Type::Challenge)valid=send_packet(peer,Type::Hello,dr_content_fingerprint,32);
            else if(packet.type==Type::Hello)valid=send_packet(peer,Type::Ready,dr_content_fingerprint,32);
            else if(packet.type==Type::Ping)valid=send_packet(peer,Type::Pong,packet.body,8);
            else if(packet.type==Type::Pong)pings_received++;
            if(valid&&packet.type==Type::Hello){seats[1+(&peer-peers)].id=peer_id;push_roster();}
            if(valid&&packet.type==Type::Ready&&game_mode&&!preview_matches(lobby_id)){
                message->Release();leave();set_status("Host upgrades changed before joining. Review them again.");continue;
            }
            if(valid&&packet.type==Type::Ready){guest_draft=seats[0].character;memset(seats,0,sizeof(seats));if(game_mode)finish_join();set_status("Joined the party.");}
            if(packet.type==Type::Pick){
                drnet::Character c{};memcpy(&c,packet.body,sizeof(c));
                valid=drnet::valid_character(c)&&engine_valid(c);
                if(valid&&!party_active){seats[1+(&peer-peers)].character=c;push_roster();}
            }else if(packet.type==Type::SeatUpdate){
                drnet::Seat seat{};valid=drnet::read_seat(packet.body,seat)&&engine_valid(seat.character);
                if(valid){int i=packet.body[0];valid=i==0?seat.id==host_id:(!seat.id||(drnet::individual_steam_id(seat.id)&&seat.id!=host_id));
                    if(valid){seats[i]=seat;if(i&&seat.id==self_id&&guest_draft.name[0]){
                        if(!seat.character.name[0])send_packet(peer,Type::Pick,&guest_draft,sizeof(guest_draft));
                        guest_draft={};}}}
            }else if(packet.type==Type::Collect){
                drnet::Character c{};memcpy(&c,packet.body,sizeof(c));valid=engine_valid(c)&&c.rare&&c.special&&c.name[0];
                if(valid&&party_active)valid=receive_rare(c);
            }else if(packet.type==Type::Activity){valid=receive_activity(packet.body[0]);}
            else if(packet.type==Type::RoadPause)valid=receive_road_pause(packet.body[0]);
            else if(packet.type==Type::ReturnLobby)valid=receive_return(packet.body[0]);
            else if(packet.type==Type::Award){valid=packet.body[0]<=60&&packet.body[1]>0&&packet.body[1]<=99;
                if(valid&&party_active)received_award(packet.body[0],packet.body[1]);}
            else if(packet.type==Type::LivingSeats)valid=mission_receive(peer,packet);
            else if(packet.type==Type::StatGain)valid=shared_progress(packet);
            else if(packet.type==Type::Sound)valid=sound_receive(packet);
            else if(packet.type==Type::Light)valid=light_receive(packet);
            else if(packet.type==Type::Particles)valid=particles_receive(packet);
            else if(packet.type==Type::World)valid=world_receive(packet);
            else if(packet.type==Type::ReadyUp||packet.type==Type::ReadyState)valid=ready_receive(peer,packet);
            else if(packet.type>=Type::VoteOpen)valid=vote_receive(peer,packet);
            else if(packet.type>=Type::MissionFrame)valid=mission_receive(peer,packet);
        }
        message->Release();
        if(!valid){close_connection(peer,"Invalid protocol message");set_status("Peer disconnected: invalid message or mismatched pack.");}
    }
    if(connection&&session.phase==drnet::Phase::Ready){
        if(now-last_message>15000){close_connection(peer,"Heartbeat timeout");set_status("Peer timed out.");return;}
        if(now-last_ping>=1000){uint8_t t[8];memcpy(t,&now,8);if(!send_packet(peer,Type::Ping,t,8))close_connection(peer,"Send failed");last_ping=now;}
    }
}
static void report(){
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\online-probe.json",save_dir);FILE *f=fopen(path,"w");if(!f)return;
    fprintf(f,"{\n \"interfaces_available\":%s,\n \"self_steam_id\":\"%llu\",\n \"auth_status\":%d,\n \"relay_status\":%d,\n \"private_lobby_created\":%s,\n \"private_listener_created\":%s,\n \"lobby_id\":\"%llu\",\n \"allowed_peers\":%u,\n \"transport_ready\":%s,\n \"pongs_received\":%u,\n \"playable_online\":false\n}\n",available?"true":"false",(unsigned long long)self_id,auth_status,relay_status,private_lobby_created?"true":"false",private_listener_created?"true":"false",(unsigned long long)lobby_id,(unsigned)access.count,(peers[0].session.phase==drnet::Phase::Ready||peers[1].session.phase==drnet::Phase::Ready||peers[2].session.phase==drnet::Phase::Ready)?"true":"false",pings_received);fclose(f);
}
static bool init_steam(){
    api=GetModuleHandleA("steam_api.dll");if(!api){set_status("Steam API is not loaded.");return false;}
#define BIND(name) p_##name=resolve<decltype(p_##name)>(api,#name);if(!p_##name){set_status("Steam API export unavailable: " #name);return false;}
    BIND(SteamAPI_ISteamFriends_GetFriendGamePlayed);BIND(SteamAPI_ISteamFriends_GetFriendCount);BIND(SteamAPI_ISteamFriends_GetFriendByIndex);BIND(SteamAPI_ISteamMatchmaking_InviteUserToLobby);
    BIND(SteamAPI_RegisterCallback);BIND(SteamAPI_UnregisterCallback);BIND(SteamAPI_ISteamFriends_GetFriendPersonaName);BIND(SteamAPI_ISteamFriends_GetPersonaName);BIND(SteamAPI_ISteamMatchmaking_SetLobbyType);BIND(SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit);
    BIND(SteamClient);BIND(SteamAPI_GetHSteamUser);BIND(SteamAPI_GetHSteamPipe);BIND(SteamAPI_RunCallbacks);
    BIND(SteamAPI_ISteamClient_GetISteamUser);BIND(SteamAPI_ISteamClient_GetISteamFriends);BIND(SteamAPI_ISteamClient_GetISteamMatchmaking);
    BIND(SteamAPI_ISteamClient_GetISteamUtils);BIND(SteamAPI_ISteamClient_GetISteamGenericInterface);
    BIND(SteamAPI_ISteamUser_BLoggedOn);BIND(SteamAPI_ISteamUser_GetSteamID);BIND(SteamAPI_ISteamUtils_GetAppID);
    BIND(SteamAPI_ISteamUtils_IsAPICallCompleted);BIND(SteamAPI_ISteamUtils_GetAPICallResult);
    BIND(SteamAPI_ISteamMatchmaking_CreateLobby);BIND(SteamAPI_ISteamMatchmaking_JoinLobby);BIND(SteamAPI_ISteamMatchmaking_LeaveLobby);
    BIND(SteamAPI_ISteamMatchmaking_GetLobbyOwner);BIND(SteamAPI_ISteamMatchmaking_GetNumLobbyMembers);BIND(SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex);
    BIND(SteamAPI_ISteamMatchmaking_RequestLobbyData);BIND(SteamAPI_ISteamMatchmaking_SetLobbyData);BIND(SteamAPI_ISteamMatchmaking_GetLobbyData);BIND(SteamAPI_ISteamMatchmaking_SetLobbyJoinable);
    BIND(SteamAPI_ISteamFriends_GetFriendRelationship);
#undef BIND
    int huser=p_SteamAPI_GetHSteamUser(),pipe=p_SteamAPI_GetHSteamPipe();client=p_SteamClient();
    if(!client||!huser||!pipe){set_status("Steam is not initialized. Keep Steam running and own DR2C.");return false;}
    user=p_SteamAPI_ISteamClient_GetISteamUser(client,huser,pipe,"SteamUser019");
    friends_api=p_SteamAPI_ISteamClient_GetISteamFriends(client,huser,pipe,"SteamFriends015");
    matchmaking=p_SteamAPI_ISteamClient_GetISteamMatchmaking(client,huser,pipe,"SteamMatchMaking009");
    utils=p_SteamAPI_ISteamClient_GetISteamUtils(client,pipe,"SteamUtils008");
    if(!user||!friends_api||!matchmaking||!utils||!p_SteamAPI_ISteamUser_BLoggedOn(user)||p_SteamAPI_ISteamUtils_GetAppID(utils)!=252610){set_status("Steam account/AppID validation failed.");return false;}
    self_id=p_SteamAPI_ISteamUser_GetSteamID(user);if(!drnet::individual_steam_id(self_id)){set_status("No authenticated individual Steam identity.");return false;}
    sockets=(ISteamNetworkingSockets*)p_SteamAPI_ISteamClient_GetISteamGenericInterface(client,huser,pipe,STEAMNETWORKINGSOCKETS_INTERFACE_VERSION);
    netutils=(ISteamNetworkingUtils*)p_SteamAPI_ISteamClient_GetISteamGenericInterface(client,huser,pipe,STEAMNETWORKINGUTILS_INTERFACE_VERSION);
    if(!sockets||!netutils){set_status("Modern Steam networking interface is unavailable with this Steam integration.");return false;}
    SteamNetworkingIdentity identity{};
    if(!sockets->GetIdentity(&identity)||identity.GetSteamID64()!=self_id){set_status("Steam networking identity mismatch.");return false;}
    netutils->InitRelayNetworkAccess();sockets->InitAuthentication();
    set_status("Steam ready. Invite a friend or open the lobby.");return true;
}
// Tests (two copies on one PC with tests/fake_steam): DRTC_TEST_HOST=1 makes this copy create a lobby
// 6 s after the title and invite every friend (the other fake testers). The guests accept the invite.
static void test_host(){
    static const bool on=getenv("DRTC_TEST_HOST")!=nullptr;
    static uint64_t at;static int stage;
    if(!on||!available||!game_mode)return;
    if(!at)at=GetTickCount64()+6000;
    if(GetTickCount64()<at)return;
    if(stage==0&&!lobby_id&&!pending_call&&!command){command=1;stage=1;log_line("test: creating a lobby");}
    else if(stage==1&&lobby_id&&hosting&&private_listener_created){
        int n=p_SteamAPI_ISteamFriends_GetFriendCount(friends_api,k_EFriendFlagImmediate);
        for(int i=0;i<n;i++){
            uint64_t id=p_SteamAPI_ISteamFriends_GetFriendByIndex(friends_api,i,k_EFriendFlagImmediate);
            if(id&&grant(id)&&p_SteamAPI_ISteamMatchmaking_InviteUserToLobby(matchmaking,lobby_id,id))log_line("test: invited a friend");
        }
        stage=2;
    }
}
static void eval_local(const char *);
static void test_pick(int);
static void test_update();
static void test_autoplay();
static void toggle_bot(int);static void enter_run();
static void test_seat_click(int);
// Tests: DRTC_TEST_EVAL="ms:words|ms:words" runs those game script words that many ms after the first tick
// ("!road": the road pause key; "!close": close the native popup; "!pick N": the host votes for choice N).
static void test_eval(){
    static const char *spec=getenv("DRTC_TEST_EVAL");static uint64_t start;static int done;
    if(!spec||!game_mode)return;
    if(!start)start=GetTickCount64();
    int i=0;
    for(const char *p=spec;*p;i++){
        const char *bar=strchr(p,'|');size_t len=bar?size_t(bar-p):strlen(p);
        char item[512];snprintf(item,sizeof(item),"%.*s",int(len<511?len:511),p);
        char *colon=strchr(item,':');
        if(colon&&i>=done&&GetTickCount64()-start>=strtoull(item,nullptr,10)){
            done=i+1;char line[600];snprintf(line,sizeof(line),"test: eval %s",colon+1);log_line(line);
            if(!strcmp(colon+1,"!road"))road_pause_key(); // the host's Space/Esc on the road: pause or drive on
            else if(!strcmp(colon+1,"!close"))((void (__cdecl *)())0x4749f0)(); // close the open native popup (Esc)
            else if(!strncmp(colon+1,"!pick ",6))test_pick(atoi(colon+7)); // the host votes for choice N
            else if(!strcmp(colon+1,"!update"))test_update(); // the title's UPDATE button
            else if(!strcmp(colon+1,"!ready"))ready_toggle(); // READY UP
            else if(!strncmp(colon+1,"!bot ",5))toggle_bot(atoi(colon+6)); // a bot in that seat (1-3)
            else if(!strncmp(colon+1,"!seat ",6))test_seat_click(atoi(colon+7)); // as if that seat's card was clicked
            else if(!strcmp(colon+1,"!start"))enter_run(); // START GAME (the mode picker)
            else if(!strcmp(colon+1,"!lobby")){if(!lobby_id&&!pending_call)command=1;} // open our own lobby
            else eval_local(colon+1);
            return;
        }
        if(i>=done)return;
        p=bar?bar+1:p+len;
    }
}
extern "C" __declspec(dllexport) void __cdecl dr_online_tick(){
    if(!started||GetCurrentThreadId()!=main_thread)return;
    uint64_t now=GetTickCount64();
    if(available){
        p_SteamAPI_RunCallbacks();sockets->RunCallbacks();poll_lobby();test_host();
        if(invite_code::connect_at&&GetTickCount64()>=invite_code::connect_at){invite_code::connect_at=0;if(lobby_id&&!hosting&&!peers[0].connection)connect_host();}
        if(game_mode){pump_invite();preview_tick();}
        SteamNetAuthenticationStatus_t auth{};SteamRelayNetworkStatus_t relay{};
        auth_status=sockets->GetAuthenticationStatus(&auth);relay_status=netutils->GetRelayNetworkStatus(&relay);
        if(lobby_id&&now-last_poll>1000){
            load_access();last_poll=now;
            if(game_mode&&hosting&&!party_active)publish_shop();
            if(!p_SteamAPI_ISteamUser_BLoggedOn(user)||p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id)!=host_id||!member(self_id)){leave();set_status("Steam connection or lobby ownership changed.");}
            else if(!lobby_pack_matches()){leave();set_status("Mod pack ID or protocol changed. Lobby closed; no downloads allowed.");}
        }
        for(auto &p:peers){bool had=p.connection;poll_messages(p,now);if(had&&!p.connection){if(hosting)push_roster();else leave();}}
        if(command){int action=command;command=0;
            if((action==1||action==3||action==6)&&!lobby_id&&!pending_call){
                if(!load_access())return;
                if(auth_status!=k_ESteamNetworkingAvailability_Current||relay_status!=k_ESteamNetworkingAvailability_Current){set_status("Steam authentication/relay is still unavailable. Refresh and retry.");return;}
                want_open=action==6;invite_after_create=action==3;pending_kind=1;
                pending_call=p_SteamAPI_ISteamMatchmaking_CreateLobby(matchmaking,want_open?k_ELobbyTypeFriendsOnly:k_ELobbyTypePrivate,4);set_status("Creating the four-player lobby...");
            }else if(action==2&&!lobby_id&&!pending_call){
                if(!load_access())return;char text[32];GetPrivateProfileStringA("Access","JoinLobby","",text,sizeof(text),config_path);
                bool from_accepted_invite=accepted_lobby!=0;
                char *end=nullptr;uint64_t id=strtoull(text,&end,10);if(accepted_lobby){id=accepted_lobby;end=text+strlen(text);accepted_lobby=0;}
                CSteamID steam_lobby(id);
                if(!id||!end||*end||!steam_lobby.IsValid()||!steam_lobby.IsLobby()){set_status("Set a valid JoinLobby ID in Online Mod/config/access.ini first.");return;}
                if(game_mode){if(!from_accepted_invite||owner_from_invite!=id)owner_from_invite=0;preview_join(id);}
                else {pending_kind=2;pending_call=p_SteamAPI_ISteamMatchmaking_JoinLobby(matchmaking,id);}
            }else if(action==6&&hosting&&!party_active){
                if(p_SteamAPI_ISteamMatchmaking_SetLobbyType(matchmaking,lobby_id,open_lobby?k_ELobbyTypePrivate:k_ELobbyTypeFriendsOnly)){
                    if(open_lobby){for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)grant(p.peer_id);}
                    invite_after_create=false;open_lobby=!open_lobby;set_status(open_lobby?"Lobby open to Steam friends.":"Lobby is invite only.");
                }
            }else if(action==3&&lobby_id&&hosting&&!party_active){if(game_mode)open_friend_picker();}
            else if(action==4&&!pending_call)leave();
            else if(action==5)load_access();
        }
    }else command=0;
    test_eval();
    test_autoplay();
    if(game_mode){update_online_ui();seat_tick();progression_tick();vote_tick();mission_tick();sound_tick();light_tick();update_tick();ready_tick();particles_tick();party_frame();text_size::menu_button_gaps();}
    static uint64_t last_report;if(now-last_report>1000){report();last_report=now;}
}
// Values 1..5 are local UI actions. The network parser never evaluates strings
// or forwards packet data into the Forth interpreter.
#define FN(a,ret,...) ((ret (__cdecl *)(__VA_ARGS__))(uintptr_t)(a))
static void ui_command(void *vm){int n=FN(0x425560,int,void*)(vm);if(n>=1&&n<=6)command=n;}
static void ui_status(void *vm){FN(0x424b80,void,void*,const char*)(vm,status_text);}
static void ui_lobby(void *vm){char text[96];snprintf(text,sizeof(text),"Lobby: %llu | Allowed peers: %u",(unsigned long long)lobby_id,(unsigned)access.count);FN(0x424b80,void,void*,const char*)(vm,text);}
static void ui_pack(void *vm){char text[96];snprintf(text,sizeof(text),"Mod pack ID: %s",dr_content_fingerprint_hex[0]?dr_content_fingerprint_hex:"UNVERIFIED");FN(0x424b80,void,void*,const char*)(vm,text);}
extern "C" {
int dr_install_mouse(const char*,const char*);
int dr_mouse_enabled();
int dr_mouse_settings();
void dr_mouse_event(const uint8_t*,int,int);
int dr_wheel_available();
int dr_take_weapon_steps();
void dr_migrate_weapon_bindings();
void dr_poll_weapon_keys();
int dr_local_mouse_raid();
void dr_clear_mouse_buttons();
int dr_replica_mouse_buttons();
int dr_pointer(float*,float*);
float dr_mouse_edge(float,float);
}
#include "update.h"
static void update_tick(){update::tick();}
#include "party_game.h"
#include "light_sync.h"
static bool light_receive(const drnet::Packet &p){return light::receive(p);}
static void light_tick(){light::tick();}
static void light_reset(){light::reset();}
static void test_update(){update::clicked();}
#include "world_mirror.h"
#include "mission_game.h"
#include "vote_game.h"
#include "sound_sync.h"
#include "ready_up.h"
#include "particle_sync.h"
static bool particles_receive(const drnet::Packet &p){return particles::receive(p);}
static void particles_tick(){particles::tick();}
static void particles_reset(){particles::reset();}
static void particle_draw(int lo,int hi,float ox,float oy,float sc,bool lit){particles::draw(lo,hi,ox,oy,sc,lit);}
static bool world_receive(const drnet::Packet &p){return world::receive(p);}
static void world_reset(){world::reset();}
static void ready_toggle(){ready::toggle();}
static const char *ready_label(){return ready::label();}
static bool ready_receive(Peer &p,const drnet::Packet &k){return ready::receive(p,k);}
static void ready_tick(){ready::tick();}
static void ready_reset(){ready::reset();}
// The mod's version and protocol, tiny in the title screen's top-left corner ("v1.2.0  p22"), so everyone
// can see they're on the same build (the version is the installed package's, overlay-manifest.json).
// Drawn from the first lobby card's draw: the title paints over anything drawn earlier.
static void version_label(){
    char text[64];snprintf(text,sizeof(text),"v%s  p%s",update::installed[0]?update::installed:"?",drnet::VersionText);
    const float native=*(float*)0x4d14ac,scale=native*.6f;
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    mission::set_position(0,0,scale);
    float width=FN(0x4039f0,float,void*,const char*)((void*)0xa3fb04,text); // (drawn centred; this is its width)
    mission::set_position(width*.5f+3.f*native,5.f*native,scale);
    FN(0x409d20,void,float,float,float,float)(.8f,.8f,.8f,.7f);
    FN(0x474b80,void,const char*,int)(text,0);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
// a seat's vote tag on its lobby card: right end, vertically centred, the same shape every time
static void lobby_tag(uint8_t *card,int seat){
    if(seat<0||seat>3)return;
    if(seat==0&&at_title())version_label();
    eventvote::load_paint();if(!eventvote::particles)return;
    float x=*(float*)(card+0x10),y=*(float*)(card+0x14),w=*(float*)(card+0x20),h=*(float*)(card+0x24);
    float pixel=std::max(1.f,std::floor(h/26.f));
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    // faded until that player is ready (in a lobby)
    eventvote::paint::tag(eventvote::particles+63,seat,x+w*.5f-11*pixel,y-2*pixel,pixel,uint64_t(seat+1)*1000003u+4242u,lobby_id&&!ready::is_ready(seat)?.35f:1.f);
    if(seat==0)ready::draw_countdown();
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
static bool sound_receive(const drnet::Packet &p){return sound::receive(p);}
// Tests: DRTC_TEST_PARTICLES=1 logs a few live particles every 5 s (to learn their layout)
static void particle_probe(){
    static const bool on=getenv("DRTC_TEST_PARTICLES")!=nullptr;static uint64_t at;
    if(!on||GetTickCount64()-at<5000)return;at=GetTickCount64();
    int shown=0;
    for(int i=0;i<1024&&shown<4;i++){
        auto p=(uint32_t*)(0x6e3de0+i*0xe8);if(!p[0xd4/4])continue;
        char line[1400];int n=snprintf(line,sizeof(line),"particle %d:",i);
        for(int w=0;w<0xe8/4&&n<(int)sizeof(line)-12;w++)n+=snprintf(line+n,sizeof(line)-n," %x",p[w]);
        log_line(line);++shown;
    }
}
// Tests: DRTC_TEST_THINGS=1 logs non-people things and zombies' animation fields every 10 s
static void thing_probe(){
    static const bool on=getenv("DRTC_TEST_THINGS")!=nullptr;static uint64_t at;
    if(!on||GetTickCount64()-at<10000||state()!=0x4d1400)return;at=GetTickCount64();
    char line[2000];int n=snprintf(line,sizeof(line),"things near P1:");
    float px=0,py=0;int room=-1;
    for(int id=1;id<=599;id++){auto t=(uint8_t*)(0x9632e0+id*0x304);if(*(uint16_t*)t==id&&t[2]==1){px=*(float*)(t+0x2c);py=*(float*)(t+0x30);room=t[4];break;}}
    for(int id=1;id<=599&&n<1900;id++){
        auto t=(uint8_t*)(0x9632e0+id*0x304);if(*(uint16_t*)t!=id||t[2]==1||t[4]!=room)continue;
        float dx=*(float*)(t+0x2c)-px,dy=*(float*)(t+0x30)-py;if(dx*dx+dy*dy>120*120)continue;
        n+=snprintf(line+n,sizeof(line)-n," [%d t%d.%d spr%x it%x ai%x ii%x glow%d lay%d inv%d uns%d in%d d%.0f,%.0f]",id,t[2],t[3],*(uint16_t*)(t+0xd8),*(uint16_t*)(t+0xdc),
            *(int*)(t+0xa4),*(int*)(t+0xa8),t[0x70],t[0x0b],t[0x13],t[0x12],*(uint16_t*)(t+0x54),dx,dy);
    }
    log_line(line);
}
static void sound_tick(){
    particle_probe();thing_probe();
    sound::tick();
    static uint64_t at;auto now=GetTickCount64();
    if(party_active&&now-at>10000){at=now;char t[96];snprintf(t,sizeof(t),"sound: sent %u, received %u, played %u",sound::sent,sound::received,sound::played);log_line(t);}
}
static void sound_reset(){sound::reset();memset(sound::local,0,sizeof(sound::local));}
// Tests: DRTC_TEST_AUTOPLAY=1 on the host votes for the first choice of every event after 3 s and
// closes the road's pause, status and gear panels after 3 s (what Esc does), so a run moves on alone.
static void test_autoplay(){
    static const bool on=getenv("DRTC_TEST_AUTOPLAY")!=nullptr;
    if(!on||!hosting||!game_mode)return;
    static uint32_t seen_ballot;static uint64_t ballot_at,popup_at;
    auto now=GetTickCount64();
    if(eventvote::ballot.id!=seen_ballot){seen_ballot=eventvote::ballot.id;ballot_at=now;}
    if(seen_ballot&&eventvote::ballot.picks[0]<0&&now-ballot_at>3000&&eventvote::ballot.pick(0,0))log_line("test: autoplay voted 1");
    int popup=*(int*)0x87b164;
    static uint64_t logged;if(now-logged>10000){logged=now;char t[96];snprintf(t,sizeof(t),"test: screen %x popup %x",state(),popup);log_line(t);}
    bool closable=state()==0x4d14ec&&(popup==0x4b4420||popup==0x4b4640||popup==0x4b4530);
    if(!closable)popup_at=0;
    else if(!popup_at)popup_at=now;
    else if(now-popup_at>3000){popup_at=0;FN(0x4749f0,void,void)();log_line("test: autoplay closed a panel");}
    // the pre-mission gear screen (0x4d14fc, to-pre-mission) goes on with its top-right button: clicked
    // through the GUI widget table (0x6ca300, 0x150 each, count at 0x6ca2e0; centre +0x10/+0x14,
    // handler +0xe4 called with event 3 = click)
    static uint64_t gear_at;
    if(state()!=0x4d14fc)gear_at=0;
    else if(!gear_at)gear_at=now;
    else if(now-gear_at>3000){
        gear_at=0;uint8_t *best=nullptr;float score=-1e9f;
        for(int i=0;i<*(int*)0x6ca2e0&&i<300;i++){
            uint8_t *b=(uint8_t*)0x6ca300+i*0x150;
            if(!*(uintptr_t*)(b+0xe4))continue;
            float x=*(float*)(b+0x10),y=*(float*)(b+0x14),v=x-y;
            if(v>score){score=v;best=b;}
        }
        if(best){((int(__cdecl*)(void*,int))*(uintptr_t*)(best+0xe4))(best,3);log_line("test: autoplay clicked the pre-mission go button");}
    }
}
static void test_pick(int choice){
    if(!hosting||!eventvote::ballot.id)return;
    bool ok=eventvote::ballot.pick(0,unsigned(choice));
    log_line(ok?"test: the host voted":"test: the host's vote was refused");
}
#include "progression.h"
#include "mission_panel.h"
#include "run_ui.h"
static void ui_update_label(void *vm){FN(0x424b80,void,void*,const char*)(vm,update::menu_label());}
static void ui_update_now(void *){update::menu_choose();}
static void bind_online_vm(){
    bind_party();void *vm=(void*)0xa3fb20;
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-command-native",(void*)ui_command,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-status-native",(void*)ui_status,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-lobby-native",(void*)ui_lobby,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-pack-native",(void*)ui_pack,0);
    FN(0x48fb60,void,const char*)("' dr-online-command-native to dr-online-command ' dr-online-status-native to dr-online-status ' dr-online-lobby-native to dr-online-lobby ' dr-online-pack-native to dr-online-pack");
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-update-label-native",(void*)ui_update_label,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-update-now-native",(void*)ui_update_now,0);
    FN(0x48fb60,void,const char*)("\"dr-update-now\" find if drop ' dr-update-label-native to dr-update-label ' dr-update-now-native to dr-update-now then");
}
static int __cdecl load_online_boot(const char *path){
    int result=FN(0x48fc20,int,const char*)(path);
    // Starting a run rebuilds the VM before posting its first game event.
    if(FN(0x4252c0,void*,void*,const char*)((void*)0xa3fb20,"dr-party-action"))
        bind_online_vm();
    return result;
}
static bool install_online_boot_hook(){
    constexpr uintptr_t boot_call=0x4901a1;
    auto *site=reinterpret_cast<uint8_t*>(boot_call);
    const uint8_t stock_call[]={0xe8,0x7a,0xfa,0xff,0xff};
    if(memcmp(site,stock_call,sizeof(stock_call)))return false;
    DWORD protection;
    if(!VirtualProtect(site,sizeof(stock_call),PAGE_EXECUTE_READWRITE,&protection))return false;
    uint32_t relative=uint32_t(reinterpret_cast<uintptr_t>(load_online_boot)-boot_call-sizeof(stock_call));
    memcpy(site+1,&relative,sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(stock_call));
    DWORD previous;
    VirtualProtect(site,sizeof(stock_call),protection,&previous);
    return true;
}
extern "C" __declspec(dllexport) int __cdecl dr_online_start(const char *game,const char *save,int register_vm){
    if(register_vm)dr_install_mouse(game,getenv("APPDATA"));
    if(started){
        if(register_vm&&!FN(0x4252c0,void*,void*,const char*)((void*)0xa3fb20,"dr-online-status-native")){
            bind_online_vm();
        }
        return available;
    }
    main_thread=GetCurrentThreadId();
    snprintf(game_dir,sizeof(game_dir),"%s",game);snprintf(save_dir,sizeof(save_dir),"%s",save);
    const char *installed=getenv("DRTC_ONLINE_CONFIG");
    if(installed&&*installed)snprintf(config_dir,sizeof(config_dir),"%s",installed);
    else snprintf(config_dir,sizeof(config_dir),"%s\\..\\config",game_dir);
    snprintf(config_path,sizeof(config_path),"%s\\access.ini",config_dir);
    started=true;game_mode=register_vm!=0;load_access();
    if(load_fingerprint()&&load_content_catalog(game_dir)){
        available=init_steam();
    }
    else set_status("Launch from the Online Mod folder to verify the installed mod pack and cosmetics.");
    clear_party();if(available&&game_mode)register_invites();
    if(game_mode)update::begin();
    if(game_mode){
        if(!mission_install())log_line("Mission adapter unavailable for this executable.");
        if(!install_online_boot_hook())log_line("Online VM startup hook unavailable.");
        bind_online_vm();
    }
    report();
    return available;
}
extern "C" __declspec(dllexport) int __cdecl dr_online_key(uint8_t *event){
    uint32_t type,scan;
    memcpy(&type,event,4);memcpy(&scan,event+16,4);
    // Tests (several copies side by side): DRTC_TEST_KEEP_FOCUS hides focus losses, which pause the game.
    static const bool keep_focus=getenv("DRTC_TEST_KEEP_FOCUS")!=nullptr;
    if(keep_focus&&type==0x200&&event[12]==13)return 1;
    if(type>=0x200&&type<=0x403)
        dr_mouse_event(event,mission::replica_control(),mission::local_weapon_control());
    if(type==0x400||type==0x401||type==0x402){
        memcpy(&lobby_mouse_x,event+20,4);memcpy(&lobby_mouse_y,event+24,4);
    }
    if(((type==0x300&&!event[13]&&(scan==41||scan==44))||(type==0x651&&event[12]==6))&&road_pause_key())return 1;
    if(type==0x651&&event[12]==6&&mission::panel::key(41))return 1;
    if(type!=0x300||event[13])return 0;
    if(mission::panel::key(scan))return 1;
    if(scan==43&&mission_cycle_key())return 1;
    if(scan!=41)return 0;
    int current=state();
    if(current==0x4d1364||current==0x4d1374||current==0x4d1400){
        FN(0x48ae20,void,int)(current==0x4d1400?0x4b4640:0x4b4420);return 1;
    }
    if(current==0x4d14ec){
        int popup=*(int*)0x87b164;
        if(popup==0x4b4420||popup==0x4b4640||popup==0x4b4530){
            FN(0x4749f0,void,void)();return 1;
        }
    }
    return 0;
}
extern "C" __declspec(dllexport) void __cdecl dr_online_stop(){
    if(!started||GetCurrentThreadId()!=main_thread)return;
    if(available){if(game_mode)unregister_invites();leave();}report();started=false;
}
#ifdef DRTC_PROBE
#include "../../tests/steam_lobby_loopback.h"
#include "cloud_storage.h"
int main(int argc,char **argv){
    char game[MAX_PATH];GetCurrentDirectoryA(sizeof(game),game);
    char save[MAX_PATH];const char *config=getenv("DRTC_ONLINE_CONFIG");
    if(config)snprintf(save,sizeof(save),"%s\\..\\reports",config);
    else snprintf(save,sizeof(save),"%s\\..\\reports",game);
    api=LoadLibraryA("steam_api.dll");
    if(!api){fprintf(stderr,"Steam API DLL unavailable\n");return 2;}
    auto init=resolve<bool(__cdecl*)()>(api,"SteamAPI_Init");
    auto shutdown=resolve<void(__cdecl*)()>(api,"SteamAPI_Shutdown");
    if(!init||!init()){snprintf(save_dir,sizeof(save_dir),"%s",save);set_status("SteamAPI_Init failed in the standalone probe.");report();return 3;}
    if(argc>=2&&!strncmp(argv[1],"--cloud-",8)){
        int result=cloud_storage(argc,argv);if(shutdown)shutdown();return result;
    }
    int ok=dr_online_start(game,save,false);bool host_test=argc>1&&!strcmp(argv[1],"--host-test");
    if(ok){for(int i=0;i<1000;i++){dr_online_tick();if(host_test&&!lobby_id&&!pending_call&&i%25==0&&auth_status==k_ESteamNetworkingAvailability_Current&&relay_status==k_ESteamNetworkingAvailability_Current)command=1;
        if(host_test&&private_listener_created)break;Sleep(20);}}
    bool passed=ok&&auth_status==k_ESteamNetworkingAvailability_Current&&relay_status==k_ESteamNetworkingAvailability_Current&&(!host_test||(private_listener_created&&lobby_id&&p_SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit(matchmaking,lobby_id)==4));
    if(host_test&&passed){
        bool local=test_local_party();
        char file[MAX_PATH];snprintf(file,sizeof(file),"%s\\steam-lobby-test.json",save_dir);
        if(FILE *f=fopen(file,"w")){fprintf(f,"{\"four_steam_lobby_seats\":true,\"three_local_connections\":%s,\"external_peer_tested\":false}\n",local?"true":"false");fclose(f);}
        passed=local;
    }
    dr_online_stop();if(shutdown)shutdown();return passed?0:4;
}
#endif
