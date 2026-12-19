/* Steam lobby and host-authoritative co-op for the isolated online runtime. */
#define WIN32_LEAN_AND_MEAN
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
// Production admits only launch configuration and the stock local smoke hook.
// Evaluate the literal at compile time so even unused automation keys stay out
// of the shipping image. The road bench deliberately keeps the full environment.
#if !defined(DRTC_ROAD_BENCH) && !defined(DRTC_STEAM_TRANSPORT_QA)
#include <string_view>
static constexpr bool release_key(std::string_view key){
    return key=="APPDATA"||key=="DRTC_ONLINE_CONFIG"||key=="DRTC_ONLINE_FINGERPRINT"||
           key=="DRTC_SESSION_METRICS"||key=="DRTC_NO_UPDATE_CHECK"||key=="DRTC_RARE_QA_FILE";
}
static_assert(!release_key("DRTC_TEST_EVAL")&&!release_key("DRTC_QA_ROAD_AUTOPICK")&&
              !release_key("DRTC_FAKE_STEAM")&&!release_key("DRTC_UPDATE_API"));
#define getenv(key) (release_key(key)?(std::getenv)(key):nullptr)
#endif
#include "protocol.h"
#include "join_details.h"
#include "light_governor.h"
#include "trunk_layout.h"
#include "line_vary.h"
#include "local_presentation.h"
#include "content.h"
#include "hiccup.h"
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
    uint64_t option_start=0;
    unsigned option_records=0,loan_records=0;
    drfair::Bits sent_parts{};
    bool invite_verified=false;
    HSteamNetConnection connection{};
    uint64_t road_layer_sent[drroad::Layers]{};
    uint64_t peer_id{},connected_at{},last_message{},last_ping{};
    drnet::Session session{};
    drlocal::PingColor ping_color=drlocal::PingColor::Unknown;
    int ping_ms=-1;
    uint64_t ping_sample_at=0;
    uint32_t heartbeat_rtt_ms=0;
    drmission::PatchSlot patch_slot{};
    drmission::RoomPatch pending_patch{};
    uint64_t proof_until=0,patch_window=0;
    unsigned patch_records=0;
    bool patch_lane=false;
    drlight::PreviewPressure preview_pressure{};
    drnet::Repeats<drfloat::Text> lines{};
    drnet::Repeats<drfloat::Glyph> glyphs{};
    drnet::Repeats<drfire::Smoke> smoke{};
    drlight::ReplayWindow seen_lines{},seen_glyphs{},seen_smoke{};
    drfloat::ReportOrder line_order{};
    drlight::Governor light_governor{};
    drmission::TerrainOut terrain_out{};       // host: location terrain still to stream to this guest (Protocol 27)
    drnet::DoorProof door_proof{};             // host: the newest room published for this guest, for its cache
    uint64_t door_proof_until=0;
    uint8_t door_proof_room=0;
    drnet::Rate rate{};
    drmission::Input input{};
    drmission::HostInputLatch latch{};
    drmission::DriveSample accelerator{};
    drmission::InputPlayback playback{};
    unsigned seen_delay_ms=0;
    drnet::InputRate input_rate{};             // host: unreliable MissionInput limit
    drmission::InputCounters input_counters{}; // host: baselines of this guest's running totals
    drmission::GuestInputCounters guest_input{}; // guest (peers[0]): running totals sent to the host
    uint64_t input_sent_us{};                  // guest: last MissionInput send
    uint8_t eval_attack_seq{},last_attack_ack{};
    drmission::AttackPollWindow attack_wait{};
    bool last_attack_accepted{};
    drmission::AttackEvaluation evaluation{};
    uint16_t eval_prev_258{};
    int eval_prev_22c{};
    uint32_t soft_dropped_inputs{};
    uint64_t last_switch_at{},last_weapon_at{};
    uint64_t input_at{},world_window{},last_applied{};
    unsigned world_packets{},light_packets{};
    uint64_t light_window{};
    uint32_t input_barrier{},scene_probe{};
    uint32_t direction_sequence{},applied_direction{};
    uint32_t input_useq{},applied_input{};     // host: newest accepted / newest applied MissionInput counter
    uint32_t input_ticks{};                    // host: native input ticks run for this guest's survivor
    drmission::ReliableBacklog backlog{};      // host: reliable bytes sent this guest, for the backlog age
    drmission::SeatSceneClock scene_clock{};
    drmission::HiccupGate hiccup{};            // host: scene deltas stopped while this guest's backlog drains
    drmission::InputAge input_age{};           // host: lateness of this guest's input packets
    drmission::DoorVisit door_visit{};
    drmission::DoorIntent pending_door{};
    uint32_t door_ack{};
    drmission::DoorTap door_tap{};             // host: a replaced door packet that still drives one tick
    uint64_t input_rx_ms{};                    // host: arrival of the newest accepted MissionInput
    uint64_t scene_probe_at{};
    bool repairing_scene{};
    uint32_t mission_epoch{};
    bool team_away{};
    bool has_view{};int last_living=-1;
    drvote::Rules last_rules{};
    drmission::CrewEntry last_crew[8]{};
    drjournal::Snapshot last_book{};
    drjournal::Replay history{};
};
static Peer peers[3];
namespace lobbytools {
static bool permitted(uint64_t);
static void assign_bot(int);
static bool verified(uint64_t);
static void closed();
static int report_copy();
static void clear();
static void remember();
static void tick(uint64_t);
static void prompt();
static bool confirm(uint64_t,const char*,const char*);
static int action(int,int);
static const char *details();
}
namespace teamui {
static void reset();
static bool receive(Peer &,const drnet::Packet &);
static void tick(uint64_t);
static void field(float,float,float,int,uint32_t);
static void menu();
static int player_patterns(int);
static char symbol(int);
}
static drnet::Seat seats[4];
namespace fair {
static bool decided,practice,ignore_upgrade;
static bool protected_run(){return lobby_id&&decided&&!practice;}
static drfair::Party pool;
static drfair::Loan lent_parts[512];
static drfair::Options claims[4];
static drfair::Summary cards[4];
static bool receive(Peer &,const drnet::Packet &);
static bool receive_loans(Peer &,const drnet::Packet &);
static bool send_options(Peer &);
static void renew();
static void clear(){
    for(auto &l:lent_parts)l={};
    pool={};decided=practice=ignore_upgrade=false;
    for(auto &o:claims)o={};
    for(auto &c:cards)c={};
}
}
static bool guest_on_road, in_shared_run, left_title;
// Death Road Together: the host is in the game's own start menus (activity 6); guests wait on the title and may
// pick their character. setup_announced: the host told guests so.
static bool host_setting_up, setup_announced;
static drnet::Character guest_draft;
static bool game_mode, open_lobby, want_open, invite_after_create, party_active, town_session;
static bool access_valid;
static uint64_t approved_host, accepted_lobby, owner_from_invite;
static void pump_invite();
static bool invite_notice;
static uint64_t session_end_notice_until;
static void show_invite_status(const char *);
static bool preview_busy();
static int selected_seat;
static unsigned run_ending,shown_ending;
static bool return_requested,quit_requested;
static bool receive_activity(unsigned);
static bool receive_return(unsigned);
// Published only while the native campaign is driving or its road menu is open.
enum RoadState:uint8_t {RoadUnavailable,RoadDriving,RoadPaused};
static RoadState road_state=RoadUnavailable;
static bool road_pause_key();
static bool receive_road_pause(unsigned,int);
static bool receive_road_hud(const drnet::Packet &p);
static bool receive_road_scenery(const drnet::Packet &p);
static bool receive_road_motion(const drnet::Packet &p,uint64_t now,bool stale);
static void reset_road_scenery();
static void update_online_ui();
static void update_tick();
static void version_label();
static void setup_waiting_label();
namespace text_size {static void menu_button_gaps();}
namespace mission { static void clear_followers(); static uint64_t monotonic_us(); }
static void reset_run_navigation(){road_state=RoadUnavailable;mission::clear_followers();run_ending=shown_ending=0;return_requested=quit_requested=false;}
static uint64_t last_poll;
static bool engine_valid(const drnet::Character &c);
static void party_frame();
namespace start_countdown {
static void begin();
static void reset();
static bool sync_peer(Peer &);
static void receive(uint8_t);
static void tick();
static void draw();
}
static void open_friend_picker();
static void push_roster();
static bool receive_rare(const drnet::Character &c);
static bool award_rare(const drnet::Character &,bool);
static bool mission_receive(Peer &,const drnet::Packet &,bool soft_dropped=false);
static void mission_tick();
static void mission_reset(bool recovering=false);
static bool mission_install();
static void mission_character(int,int);
static void resume_saved_run(const char *);
static const char *saved_owner(int);
static bool mission_owned(int);
static bool car_departure_hold(int);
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

static void vote_tick();
static bool vote_receive(Peer &,const drnet::Packet &);
static void vote_reset(bool returning=false);
static void dismiss_local_panel();
static bool vote_showing();
namespace eventvote { static bool modal(); }
namespace npcdlg {
static drnpc::Table table;
static void reset();
static void close_all();
static void clear_guest_ui();
static void tick();
static void capture();
static bool receive(Peer &,const drnet::Packet &);
static bool receive_loans(Peer &,const drnet::Packet &);
static bool escape_key();
static bool host_viewing();
static bool guest_viewing();
static bool local_viewing();
static bool seat_viewing(int);
static bool has_session(uint32_t,uint16_t,uint32_t);
static bool is_safe_area();
static bool interact_safe(int,uint8_t *,uint8_t *);
static void on_disconnect(int);
}
static bool mission_cycle_key();
static void received_award(unsigned key,unsigned amount);
static void clear_party(){teamui::reset();fair::clear();start_countdown::reset();memset(seats,0,sizeof(seats));seats[0].id=self_id;guest_on_road=in_shared_run=left_title=host_setting_up=setup_announced=false;guest_draft={};party_active=town_session=false;selected_seat=0;}
static Peer *by_handle(HSteamNetConnection h){for(auto &p:peers)if(h&&p.connection==h)return &p;return nullptr;}
static Peer *by_id(uint64_t id){for(auto &p:peers)if(id&&p.peer_id==id)return &p;return nullptr;}
static Peer *unused(){for(auto &p:peers)if(!p.connection)return &p;return nullptr;}
static SteamAPICall_t pending_call;
static int pending_kind,command;
static bool hosting,started,available,net_debug_overlay;
static bool script_boot_failed;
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
API(bool,SteamAPI_ISteamMatchmaking_SetLobbyJoinable,void*,uint64_t,bool);
API(int,SteamAPI_ISteamFriends_GetFriendRelationship,void*,uint64_t);
static bool joinable(bool value){
    return p_SteamAPI_ISteamMatchmaking_SetLobbyJoinable(matchmaking,lobby_id,value);
}


#include "private_status.h"
static void log_line(const char *text){
    if(!text)return;
    // Keep UI messages intact. Never persist invite payloads or Windows paths.
    if(private_status(text))text="[private status omitted]";
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\online.log",save_dir);
    FILE *f=fopen(path,"a");if(f){fprintf(f,"%llu %s\n",(unsigned long long)GetTickCount64(),text);fclose(f);}
}
static void set_status(const char *s){snprintf(status_text,sizeof(status_text),"%s",s);log_line(s);}
static bool load_access(){
    char list[2048];DWORD n=GetPrivateProfileStringA("Access","AllowedSteamIDs","",list,sizeof(list),config_path);
    if(n>=sizeof(list)-1||!access.parse(list)){access_valid=false;access.count=0;set_status("Invalid allowlist. Access denied to everyone.");return false;}
    access_valid=true;return true;
}
#include "invite_code_format.h"
static bool member(uint64_t id){
    if(!lobby_id||!id)return false;
    int n=p_SteamAPI_ISteamMatchmaking_GetNumLobbyMembers(matchmaking,lobby_id);
    if(n<1||n>drinvite::LobbyCapacity)return false;
    for(int i=0;i<n;i++)if(p_SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex(matchmaking,lobby_id,i)==id)return true;
    return false;
}
static bool lobby_pack_matches(){
    return !strcmp(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-online-protocol"),drnet::VersionText)
        &&!strcmp(p_SteamAPI_ISteamMatchmaking_GetLobbyData(matchmaking,lobby_id,"drtc-online-pack"),dr_content_fingerprint_hex);
}
static uint64_t guests[16],guest_expiry[16];
static std::vector<uint64_t> removed_guests;
static bool removed(uint64_t id){return std::find(removed_guests.begin(),removed_guests.end(),id)!=removed_guests.end();}
static bool grant(uint64_t id){
    auto now=GetTickCount64();
    for(int i=0;i<16;i++)if(guests[i]==id){guest_expiry[i]=now+600000;return true;}
    for(int i=0;i<16;i++)if(!guests[i]||now>=guest_expiry[i]){
        guests[i]=id;guest_expiry[i]=now+600000;return true;
    }
    return false;
}
static bool granted(uint64_t id){
    for(int i=0;i<16;i++)if(id&&guests[i]==id)return GetTickCount64()<guest_expiry[i];
    return false;
}
static bool friend_and_allowed(uint64_t id){
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CODE_RESTART"))return false;
#endif
    return p_SteamAPI_ISteamFriends_GetFriendRelationship(friends_api,id)==k_EFriendRelationshipFriend;
}
static bool preview_busy();
static void leave(bool explicit_leave);
#include "invite_code.h"
static void invite_code::leave_for_code(){leave(false);}
static bool invite_code::preview_is_busy(){return preview_busy();}
static bool returning_seat(uint64_t id){
    if(hosting&&party_active)for(int i=1;i<4;i++)if(seats[i].id==id)return true;
    return false;
}
static bool normal_admission(uint64_t id){
    return returning_seat(id)||(friend_and_allowed(id)&&(access.contains(id)||open_lobby||granted(id)));
}
// Set only for a previously code-admitted guest during this exact held-seat join.
static bool code_return;
static bool contact_allowed(uint64_t id){
    auto r=p_SteamAPI_ISteamFriends_GetFriendRelationship(friends_api,id);
    return r==k_EFriendRelationshipFriend||r==k_EFriendRelationshipNone;
}
static bool allowed(uint64_t id,bool authenticated){
    if(removed(id)||!access_valid||!authenticated||!drnet::individual_steam_id(id)||id==self_id||!member(id))return false;
    if(!hosting)return (id==approved_host&&(invite_code::joining[0]||party_active||
        (code_return&&contact_allowed(id))||
        (by_id(id)&&by_id(id)->invite_verified)))||(friend_and_allowed(id)&&(access.contains(id)||id==approved_host));
    Peer *p=by_id(id);
    if((p&&p->invite_verified)||normal_admission(id))return true;
    // Transport only. No seat, content or game privileges until the proof checks.
    return !party_active&&invite_code::active()&&invite_code::attempts.allowed(id,GetTickCount64())&&
           (!p||p->session.phase!=drnet::Phase::Ready);
}
static bool recovery_expired();
static bool recovery_lobby;
static uint64_t skipped_members[3];
static void checkpoint_notice_tick();
namespace journal {
static drjournal::Snapshot book;
// A local game observes the native team. It never becomes a network host.
static bool solo(){return !lobby_id&&party_active&&(town_session||in_shared_run);}
static bool authority(){return hosting||solo();}
static bool in_field();
static uint8_t *actor(int);
static int player_slot(uint8_t *);
static uint32_t field_epoch();
static void replay(Peer &);
static void candidate(int,int),begin_outcome(const char *),finish_outcome();
static drjournal::Observation before_actor(uint8_t *,int);
static void targeted(uint8_t *,uint8_t *),choice_start(),choice_end();
static void after_actor(const drjournal::Observation &),world(),kill(unsigned,unsigned,unsigned);
static bool checked(unsigned,unsigned);
static bool signal(int,const drnet::Packet &);
static void pins(int,float,float,float);
static void marker(float,float,float);
static int road_pauser;
static bool room_loading;
static void on_death();
static bool receive(const drnet::Packet &);
static void reset(),tick(),draw(),badge(float,float,float,bool),head(int,float,float,float);
static void marks(int,float,float,float);
static void save_campaign(char *,size_t),load_campaign(const char *);
static void story_hint(int,int);
static void standalone_story(const char *);
static drvote::Note select_note(const char *);
static void page(uint32_t,const char *,const char *,drvote::Note),pick(int),result();
static bool input(uint32_t,uint32_t,uint8_t *);
static void waiting(char *,size_t,unsigned);
}
namespace relaunch {
static void tick(),forget(),publish(int,bool);
static bool pending(uint64_t),match(uint64_t),from_code();
static uint64_t owner;
static unsigned seat,run;
}
static uint64_t hold_since;
static drnet::RecoveryRetry recovery_retry;
static drnet::ResumeCountdown resume_countdown;
static bool restored_connection;
static uint32_t hold_generation,remote_generation;
static unsigned waiting_seats;
static int remote_wait=120,hold_limit=120;
static bool host_missing,authority_lost,session_abandoned,skip_wait;
static unsigned present_guests;
static uint32_t run_serial,remote_run,reward_sequence;
static drnet::RewardLedger rewards;
static bool rewards_allowed();
static bool run_announced,verify_returning_run;
static void end_hold();
static void hold_peer(int seat);
static void lose_host();
static bool recovery_record(Peer &,const drnet::Packet &);
static void recovery_tick();
static void reconnect_owner();
static int wait_option(int action);
static const char *wait_label();
static void close_connection(Peer &,const char *,int);
static Peer *admission_slot(uint64_t id){
    if(recovery_expired()||(hold_since&&skip_wait))return nullptr;
    if(!party_active){
        if(auto *free=unused())return free;
        // Give a known friend priority over an unproven transport.
        // Never evict an admitted guest, another friend or a returning seat.
        if(normal_admission(id))for(auto &p:peers){
            if(p.connection&&!p.invite_verified&&p.session.phase!=drnet::Phase::Ready&&
               !normal_admission(p.peer_id)){
                close_connection(p,"Invitation pending",1002);
                return &p;
            }
        }
        return nullptr;
    }
    for(int i=0;i<3;i++)if(!peers[i].connection&&seats[i+1].id==id)return &peers[i];
    if(lobbytools::permitted(id))for(int i=0;i<3;i++)
        if(!seats[i+1].id&&!peers[i].connection)return &peers[i];
    return nullptr;
}
namespace road_order {static bool receive(Peer &,const drnet::Packet &);
static bool receive_loans(Peer &,const drnet::Packet &);}
namespace shared_drag {
static bool receive(Peer &,const drnet::Packet &);
static bool receive_loans(Peer &,const drnet::Packet &);
static bool allow_swap(int,int,int,uint32_t);
static void forget(int);
}
static void reserve_disconnect(int seat);
static bool restore_guest(Peer &peer);
static bool recovery_snapshot(Peer &);
static bool check_scene(Peer &,const drmission::Frame &,const drmission::TileRow *,const drmission::Actor *);
static bool send_wait_policy(Peer &);
static void close_connection(Peer &peer,const char *why,int reason=1001){
    auto connection=peer.connection;
    if(connection&&sockets){sockets->CloseConnection(connection,reason,why,false);connection=0;}
    if(hosting){
        int seat=int(&peer-peers)+1;
        if(party_active&&seats[seat].id&&reason!=1003&&reason!=1004&&reason!=1005){
            if(peer.session.phase==drnet::Phase::Ready)reserve_disconnect(seat);
        }else seats[seat]={};
    }
    peer=Peer{};
}
static void leave(bool explicit_leave=false){
    journal::reset();relaunch::forget();code_return=false;
    lobbytools::clear();
    end_hold();host_missing=authority_lost=session_abandoned=false;present_guests=0;remote_run=0;rewards={};reward_sequence=0;run_announced=verify_returning_run=false;remote_wait=120;remote_generation=0;
    clear_preview();reset_run_navigation();reset_road_scenery();removed_guests.clear();
    vote_reset();
    mission_reset();
    party_active=false;recovery_lobby=false;memset(skipped_members,0,sizeof(skipped_members));
    for(auto &p:peers)close_connection(p,"Session closed",explicit_leave?1004:1001);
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
static int configure_lanes(HSteamNetConnection conn){
    if(!sockets||!conn)return false;
    // Lane 0 (priority 0, highest-frequency 60 Hz packet): unreliable PlayerMotion.
    // Lane 1 (priority 1): single ordered reliable stream (preserves causal order of MissionEnd/Recovery/Scenes).
    // Optional resident terrain is served only after both gameplay lanes.
    const int priorities[3]={0,1,2};
    const uint16 weights[3]={1,1,1};
    if(sockets->ConfigureConnectionLanes(conn,3,priorities,weights)==k_EResultOK)return 3;
    return sockets->ConfigureConnectionLanes(conn,2,priorities,weights)==k_EResultOK?2:0;
}
// A live timing capture is independent of test controls. No names, input
// contents, addresses, account IDs or chat. Stop after 15 minutes or 220k rows.
namespace session_metrics {
static bool enabled(){
    static const bool on=[](){const char *v=getenv("DRTC_SESSION_METRICS");return v&&!strcmp(v,"1");}();
    return on;
}
static FILE *stream(uint64_t now){
    static FILE *file;
    static bool tried;
    static unsigned rows;
    static uint64_t start,last;
    if(!tried){
        tried=true;start=last=now;
        char path[MAX_PATH];
        int n=snprintf(path,sizeof(path),"%s\\session-timing.csv",save_dir);
        if(*save_dir&&n>0&&n<int(sizeof(path)))file=fopen(path,"wb");
        if(file)setvbuf(file,nullptr,_IOFBF,65536);
    }
    if(file&&(++rows>220000||(now>=start&&now-start>=900000000ull))){
        fclose(file);file=nullptr;
    }
    if(file&&now>=last+1000000ull){fflush(file);last=now;}
    return file;
}
static void sample(uint64_t now,const char *event,unsigned a,unsigned b,unsigned c){
    if(enabled())if(auto f=stream(now))
        fprintf(f,"E,%llu,%s,%u,%u,%u\n",(unsigned long long)now,event,a,b,c);
}
}
// Tests only (DRTC_TEST_NET_LOG=1): opt-in per-type/per-lane application telemetry and Steam transport status.
namespace netlog {
inline bool enabled(){static const bool on=getenv("DRTC_TEST_NET_LOG")!=nullptr;return on;}
struct Counters { uint32_t msgs=0; uint64_t app_bytes=0,framed_bytes=0; };
static Counters tx_cnt[64][3],rx_cnt[64][3];
static FILE *open(){
    static FILE *f;static bool tried;
    if(!tried&&enabled()){
        tried=true;char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\net_telemetry.csv",save_dir);
        f=fopen(path,"w");
        if(f){fputs("kind,t_us,a,b,c,d,e,f,g,h,i\n",f);fflush(f);}
    }
    return f;
}
static void record(bool tx,Type type,unsigned lane,size_t app_bytes,size_t framed_bytes){
    if(!enabled())return;
    const unsigned ti=unsigned(type);if(ti>=64||lane>=3)return;
    auto &c=(tx?tx_cnt:rx_cnt)[ti][lane];
    ++c.msgs;c.app_bytes+=app_bytes;c.framed_bytes+=framed_bytes;
}
static void flush(HSteamNetConnection conn,uint64_t now_us){
    if(!enabled()&&!session_metrics::enabled())return;
    static uint64_t last_us;
    if(last_us&&now_us-last_us<1000000ull)return;
    last_us=now_us;
    FILE *f=enabled()?open():session_metrics::stream(now_us);if(!f)return;
    if(enabled())for(unsigned ti=0;ti<64;ti++)for(unsigned l=0;l<3;l++){
        auto &tx=tx_cnt[ti][l];
        if(tx.msgs){fprintf(f,"T,%llu,tx,%u,%u,%u,%llu,%llu,0,0,0\n",(unsigned long long)now_us,ti,l,tx.msgs,(unsigned long long)tx.app_bytes,(unsigned long long)tx.framed_bytes);tx={};}
        auto &rx=rx_cnt[ti][l];
        if(rx.msgs){fprintf(f,"T,%llu,rx,%u,%u,%u,%llu,%llu,0,0,0\n",(unsigned long long)now_us,ti,l,rx.msgs,(unsigned long long)rx.app_bytes,(unsigned long long)rx.framed_bytes);rx={};}
    }
    SteamNetConnectionRealTimeStatus_t st{};SteamNetConnectionRealTimeLaneStatus_t ln[3]{};
    if(sockets&&conn&&sockets->GetConnectionRealTimeStatus(conn,&st,3,ln)==k_EResultOK){
        fprintf(f,"S,%llu,%lld,%lld,%lld,%d,%d,%d,%.1f,%.1f,%d\n",(unsigned long long)now_us,
                (long long)ln[0].m_usecQueueTime,(long long)ln[1].m_usecQueueTime,(long long)ln[2].m_usecQueueTime,
                ln[0].m_cbPendingReliable+ln[0].m_cbPendingUnreliable,
                ln[1].m_cbPendingReliable+ln[1].m_cbPendingUnreliable,
                ln[2].m_cbPendingReliable+ln[2].m_cbPendingUnreliable,
                st.m_flOutBytesPerSec,st.m_flInBytesPerSec,st.m_nPing);
    }
    fflush(f);
}
}
static bool send_packet(Peer &peer,Type type,const void *body,size_t size){
    auto connection=peer.connection;auto &session=peer.session;
    if(!connection||session.tx==UINT32_MAX)return false;
    uint8_t envelope[drnet::RewardHeader+sizeof(drnet::Character)];
    if(drnet::reward_type(type)){
        if(fair::practice)return true;
        if(!hosting||!body||size+drnet::RewardHeader!=drnet::body_bytes(type))return false;
        if(!party_active||!run_announced||!run_serial||reward_sequence==UINT32_MAX)return true;
        drnet::wr32(envelope,run_serial);drnet::wr32(envelope+4,++reward_sequence);
        memcpy(envelope+drnet::RewardHeader,body,size);body=envelope;size+=drnet::RewardHeader;
    }
    uint8_t data[drnet::MaxPacketBytes];size_t n=drnet::encode(data,type,session.tx+1,session.nonce,body,size);
    if(!n)return false;
    bool sent=false;
    if(netutils){
        if(auto *msg=netutils->AllocateMessage(int(n))){
            memcpy(msg->m_pData,data,n);
            msg->m_conn=connection;
            msg->m_nFlags=k_nSteamNetworkingSend_ReliableNoNagle;
            msg->m_idxLane=1;
            int64 res=0;
            sockets->SendMessages(1,&msg,&res,true);
            sent=res>0;
        }
    }else{
        sent=sockets->SendMessageToConnection(connection,data,uint32_t(n),k_nSteamNetworkingSend_ReliableNoNagle,nullptr)==k_EResultOK;
    }
    if(sent){++session.tx;netlog::record(true,type,1,size,n);}
    if(sent&&session.host)peer.backlog.sent(n,mission::monotonic_us()); // Step 6 backlog age
    return sent;
}
// Protocol 27 location terrain: host to guest, reliable on lane 2 (served after both gameplay lanes), numbered on
// its own stream (session.tx2) so it never holds back the scene stream. Needs the three-lane configuration.
static bool send_terrain(Peer &peer,Type type,const void *body,size_t size){
    auto connection=peer.connection;auto &session=peer.session;
    if(!connection||!session.host||session.phase!=drnet::Phase::Ready||session.tx2==UINT32_MAX||!drnet::terrain_type(type))return false;
    uint8_t data[drnet::MaxPacketBytes];size_t n=drnet::encode(data,type,session.tx2+1,session.nonce,body,size);
    if(!n)return false;
    if(!peer.patch_lane||!netutils)return false;
    bool sent=false;
    if(auto *msg=netutils->AllocateMessage(int(n))){
        memcpy(msg->m_pData,data,n);
        msg->m_conn=connection;
        msg->m_nFlags=k_nSteamNetworkingSend_ReliableNoNagle;
        msg->m_idxLane=2;
        int64 res=0;
        sockets->SendMessages(1,&msg,&res,true);
        sent=res>0;
    }
    if(sent){++session.tx2;netlog::record(true,type,2,size,n);}
    return sent;
}
template<class SocketAPI>
static drlight::LinkSample lighting_link_sample(SocketAPI *api,HSteamNetConnection connection){
    SteamNetConnectionRealTimeStatus_t status{};
    SteamNetConnectionRealTimeLaneStatus_t lanes[3]{};
    drlight::LinkSample out{};
    if(!api || !connection || api->GetConnectionRealTimeStatus(connection,&status,3,lanes)!=k_EResultOK)return out;
    out.available=true;out.ping=status.m_nPing;
    const float a=status.m_flConnectionQualityLocal,b=status.m_flConnectionQualityRemote;
    out.delivery=(a<0 || b<0)?std::max(a,b):std::min(a,b);
    for(const auto& lane:lanes){
        out.queue_us=std::max<int64_t>(out.queue_us,lane.m_usecQueueTime);
        out.pending_bytes+=int64_t(lane.m_cbPendingReliable)+lane.m_cbPendingUnreliable;
    }
    return out;
}
static void update_lighting_budget(Peer& p,uint64_t now){
    if(!p.light_governor.due(now))return;
    auto sample=lighting_link_sample(sockets,p.connection);
    const bool before=p.light_governor.rate!=0;
    p.light_governor.observe(now,sample);
    if(before!=(p.light_governor.rate!=0)){
        for(unsigned seat=0;seat<3;++seat)if(&p==&peers[seat]){
            char line[64];snprintf(line,sizeof(line),"P%u live lighting %s",seat+2,
                                  p.light_governor.rate?"resumed":"off");
            log_line(line);
        }
    }
}
// Lane 0, UnreliableNoNagle, newest-wins counter per direction (session.utx), direction-separated nonce.
// Host->guest PlayerMotion and ActorMotion, guest->host MissionInput only.
static bool send_unreliable(Peer &peer,Type type,const void *body,size_t size){
    auto connection=peer.connection;auto &session=peer.session;
    if(!connection||session.phase!=drnet::Phase::Ready||session.utx==UINT64_MAX)return false;
    if(session.host?(!drnet::cosmetic_type(type)&&type!=Type::PlayerMotion&&type!=Type::ActorMotion&&type!=Type::RoomPrefetch&&type!=Type::LiveLight&&type!=Type::LiveEmitters&&type!=Type::BloodEvents&&type!=Type::RoadMotion&&type!=Type::CombatFx):type!=Type::MissionInput)return false;
    if((drnet::cosmetic_type(type)||type==Type::BloodEvents||type==Type::CombatFx) && !peer.patch_lane)return false; // cosmetic: only on the low-priority lane
    if(type==Type::RoomPrefetch){
        if(!peer.patch_lane)return false;
        auto now=GetTickCount64();
        if(now>=peer.preview_pressure.next)
            peer.preview_pressure.observe(now,lighting_link_sample(sockets,connection));
        if(!peer.preview_pressure.allow(now))return false;
    }
    if(type==Type::LiveLight || type==Type::LiveEmitters){
        if(!peer.patch_lane)return false;
        const auto now=GetTickCount64();
        update_lighting_budget(peer,now);
        if(!peer.light_governor.admit(now,unsigned(drnet::UnreliableHeaderBytes+size)))return false;
    }
    uint8_t domain_nonce[16];drnet::Session::derive_unreliable_nonce(session.nonce,session.host,domain_nonce);
    uint8_t data[drnet::MaxPacketBytes];
    size_t n=drnet::encode_unreliable(data,type,session.utx+1,domain_nonce,body,size);
    if(!n)return false;
    if(!netutils)return false;
    auto *msg=netutils->AllocateMessage(int(n));
    if(!msg)return true;
    memcpy(msg->m_pData,data,n);
    msg->m_conn=connection;
    msg->m_nFlags=type==Type::RoomPrefetch?k_nSteamNetworkingSend_UnreliableNoDelay:k_nSteamNetworkingSend_UnreliableNoNagle;
    const unsigned lane=(type==Type::RoomPrefetch||type==Type::LiveLight||type==Type::LiveEmitters||drnet::cosmetic_type(type)||type==Type::BloodEvents||type==Type::CombatFx)?2u:0u;
    msg->m_idxLane=uint16_t(lane);
    int64 res=0;
    sockets->SendMessages(1,&msg,&res,true);
    if(res>0){++session.utx;netlog::record(true,type,lane,size,n);return true;}
    return res==-int64(k_EResultLimitExceeded);
}
static bool send_unreliable_motion(Peer &peer,const drmission::PlayerMotion &m){
    return send_unreliable(peer,Type::PlayerMotion,&m,sizeof(m));
}
static bool send_unreliable_input(Peer &peer,const drmission::InputState &v){
    return send_unreliable(peer,Type::MissionInput,&v,sizeof(v));
}
// Handles one decoded unreliable packet after Session::accept_unreliable (shared by the Steam and QA
// transports). Returns false for a packet that counts as malformed. Sets kick on a sustained input flood.
static bool receive_unreliable(Peer &peer,const drnet::Packet &packet,drnet::UnreliableStatus us,uint64_t now,bool &kick){
    kick=false;
    if(us==drnet::UnreliableStatus::Invalid)return false;
    if(packet.type==Type::RoadMotion)return receive_road_motion(packet,now,us==drnet::UnreliableStatus::Stale);
    if(packet.type==Type::LiveLight||packet.type==Type::LiveEmitters||drnet::cosmetic_type(packet.type)||packet.type==Type::BloodEvents||packet.type==Type::CombatFx){
        if(us==drnet::UnreliableStatus::Stale)return true;
        if(now-peer.light_window>=1000){peer.light_window=now;peer.light_packets=0;}
        return ++peer.light_packets<=4096 && mission_receive(peer,packet);
    }
    if(packet.type==Type::RoomPrefetch){
        if(us==drnet::UnreliableStatus::Stale)return true;
        if(now-peer.patch_window>=1000){peer.patch_window=now;peer.patch_records=0;}
        if(peer.patch_records>=3)return true;
        ++peer.patch_records;
        return mission_receive(peer,packet);
    }
    if(packet.type==Type::PlayerMotion){
        drmission::PlayerMotion pm{};memcpy(&pm,packet.body,sizeof(pm));
        if(!drmission::valid_motion_wire(pm))return false;
        if(packet.size>sizeof(pm)){
            // Protocol 27 door proof: the published frame and window of the recipient's new room, and the
            // prefetch ticket it matched (0: none).
            drnet::DoorProof proof{};memcpy(&proof,packet.body+sizeof(pm),sizeof(proof));
            if(!drnet::valid_door_proof(proof,pm.frame) || !(pm.own.flags&drmission::OwnPresent))return false;
        }
        if(us==drnet::UnreliableStatus::Stale)return true;
        if(now-peer.world_window>=1000){peer.world_window=now;peer.world_packets=0;}
        return ++peer.world_packets<=2048&&mission_receive(peer,packet);
    }
    if(packet.type==Type::ActorMotion){
        if(packet.size<drmission::ActorMotionHeader||packet.size>sizeof(drmission::ActorMotion))return false;
        drmission::ActorMotion am{};memcpy(&am,packet.body,packet.size);
        if(!drmission::valid_actor_motion(am,packet.size))return false;
        if(us==drnet::UnreliableStatus::Stale)return true;
        if(now-peer.world_window>=1000){peer.world_window=now;peer.world_packets=0;}
        return ++peer.world_packets<=2048&&mission_receive(peer,packet);
    }
    if(packet.type==Type::MissionInput){
        drmission::InputState in{};memcpy(&in,packet.body,sizeof(in));
        if(!drmission::valid_input_state(in,packet.useq))return false;
        if(us==drnet::UnreliableStatus::Stale)return true;
        const auto rr=peer.input_rate.check(now);
        if(rr==drnet::RateResult::Kick){kick=true;return true;}
        if(rr==drnet::RateResult::Drop){++peer.soft_dropped_inputs;return true;}
        return mission_receive(peer,packet);
    }
    return false;
}
static void on_connection(SteamNetConnectionStatusChangedCallback_t *event){
    if(GetCurrentThreadId()!=main_thread)return;
    auto &info=event->m_info;auto handle=event->m_hConn;uint64_t id=info.m_identityRemote.GetSteamID64();
    if(script_boot_failed){
        if(sockets&&info.m_eState==k_ESteamNetworkingConnectionState_Connecting)
            sockets->CloseConnection(handle,1004,"Script load failed",false);
        return;
    }
    Peer *p=by_handle(handle);
    if(info.m_eState==k_ESteamNetworkingConnectionState_Connecting){
        if(!hosting){if(!p||id!=host_id)sockets->CloseConnection(handle,1002,"Unexpected peer",false);return;}
        if(party_active&&id&&std::find(skipped_members,skipped_members+3,id)!=skipped_members+3){
            sockets->CloseConnection(handle,1004,"Recovery wait ended",false);return;
        }
        if(authority_lost||info.m_hListenSocket!=listener||by_id(id)||!allowed(id,true)||!(p=admission_slot(id))){
            sockets->CloseConnection(handle,1002,"Peer not permitted",false);return;
        }
        p->connection=handle;p->peer_id=id;p->connected_at=GetTickCount64();
        if(sockets->AcceptConnection(handle)!=k_EResultOK)close_connection(*p,"Accept failed");
    }else if(info.m_eState==k_ESteamNetworkingConnectionState_Connected){
        if(!p||!connection_authorized(info)||p->peer_id!=id){
            if(p)close_connection(*p,"Authenticated peer not permitted");
            else sockets->CloseConnection(handle,1002,"Unexpected peer",false);
            return;
        }
        p->last_message=p->connected_at=GetTickCount64();uint8_t seed[16]={};
        if(hosting&&BCryptGenRandom(nullptr,seed,sizeof(seed),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0){close_connection(*p,"Nonce generation failed");return;}
        const int lanes=configure_lanes(handle);
        if(!lanes){close_connection(*p,"Lane setup failed");set_status("Steam could not configure game traffic.");return;}
        p->patch_lane=lanes==3;
        p->lines={};p->glyphs={};p->smoke={};
        p->seen_lines={};p->seen_glyphs={};p->seen_smoke={};
        p->line_order={};
        p->session.begin(hosting,dr_content_fingerprint,seed);
        // Input totals and baselines restart with every connection (both sides start from zero).
        p->playback={};p->seen_delay_ms=0;p->guest_input={};p->input_counters={};p->input_rate={};p->input_sent_us=0;p->input_useq=p->applied_input=p->input_ticks=0;
        p->backlog.reset();p->hiccup.reset();p->input_age.reset();p->input_rx_ms=0;
        if(hosting&&!send_packet(*p,Type::Challenge,dr_content_fingerprint,32))close_connection(*p,"Challenge failed");
    }else if(info.m_eState==k_ESteamNetworkingConnectionState_ClosedByPeer||info.m_eState==k_ESteamNetworkingConnectionState_ProblemDetectedLocally){
        if(p){close_connection(*p,"Peer disconnected",info.m_eEndReason==1004?1004:1001);
            if(hosting){
                if(hold_since&&info.m_eEndReason==1004&&std::none_of(seats+1,seats+4,[](const drnet::Seat &s){return s.id!=0;}))
                    session_abandoned=true;
                push_roster();
            }else if(party_active&&info.m_eEndReason==1004){
                // Keep the notice on the title card through the transition.
                // Avoid a native popup during callback dispatch or vote teardown.
                leave();
                set_status("The host session ended.");
                if(game_mode)session_end_notice_until=GetTickCount64()+6500;
            }else if(party_active&&(host_missing||info.m_eEndReason!=1002)&&info.m_eEndReason!=1003&&info.m_eEndReason!=1005)lose_host();
            else {bool via_code=invite_code::joining[0]!=0;leave();if(info.m_eEndReason==1003)set_status("The host removed you from the lobby.");else if(info.m_eEndReason==1005)set_status("Disconnected by host: packet rate limit exceeded.");else if(via_code&&info.m_eEndReason==1002)show_invite_status("That friend code is no longer valid. Ask your friend for a new code.");}}
        else sockets->CloseConnection(handle,1001,"Closed",false);
    }
}
static HSteamListenSocket listen_private(){
    SteamNetworkingConfigValue_t opts[2];
    opts[0].SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,(void*)on_connection);
    opts[1].SetInt32(k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,0); // SDR only; no direct-IP route
    return sockets->CreateListenSocketP2P(17,2,opts);
}
static void poll_lobby(){
    if(!pending_call)return;bool failed=false;
    if(!p_SteamAPI_ISteamUtils_IsAPICallCompleted(utils,pending_call,&failed))return;
    uint64_t call=pending_call;int kind=pending_kind;pending_call=0;pending_kind=0;
    if(failed){clear_preview();if(kind!=1)invite_code::clear_joining();approved_host=accepted_lobby=0;show_invite_status("Steam lobby request failed.");return;}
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
            snprintf(t,sizeof(t),"Couldn't join the lobby (Steam: %s). Ask your friend for a new invite or code.",drinvite::join_refusal_reason(why));
            log_line(t);clear_preview();invite_code::clear_joining();approved_host=accepted_lobby=0;show_invite_status(t);return;}
        if(game_mode)dismiss_local_panel();
        lobby_id=r.m_ulSteamIDLobby;hosting=false;host_id=p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id);
        if(game_mode&&relaunch::pending(lobby_id)){
            if(host_id!=relaunch::owner||!relaunch::match(lobby_id)){
                leave();show_invite_status("The held seat is no longer available.");return;
            }
            approved_host=host_id;code_return=relaunch::from_code();
            remote_run=relaunch::run;verify_returning_run=true;
        }
        if(game_mode&&!preview_matches(lobby_id)){leave();show_invite_status("Host settings or upgrades changed. Join again to review them.");return;}
        if(!lobby_pack_matches()){
            leave();set_status("Mod pack ID differs. Install the same mods and online version. No files will be downloaded.");return;
        }
        if(owner_from_invite==lobby_id&&!approved_host&&friend_and_allowed(host_id))approved_host=host_id;
        if(invite_code::joining[0]&&!approved_host)approved_host=host_id;
        owner_from_invite=0;
        if((approved_host&&host_id!=approved_host)||!member(self_id)||!allowed(host_id,true)){
            leave();show_invite_status("Host is not allowed.");return;
        }
        reconnect_owner();
    }
}
static void reconnect_owner(){
        SteamNetworkingIdentity identity{};identity.SetSteamID64(host_id);
        SteamNetworkingConfigValue_t opts[2];opts[0].SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,(void*)on_connection);
        opts[1].SetInt32(k_ESteamNetworkingConfig_P2P_Transport_ICE_Enable,0);
        auto &p=peers[0];p.peer_id=host_id;p.connection=sockets->ConnectP2P(identity,17,2,opts);p.connected_at=GetTickCount64();
        if(!p.connection){if(!host_missing)leave();set_status("Steam relay connection failed.");}else set_status("Connecting to the authenticated lobby owner...");
}
static void push_roster(){
    uint8_t wire[drnet::SeatBytes];
    for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready){
        if(game_mode&&!fair::send_options(p)){close_connection(p,"Lobby options send failed");continue;}
        for(int i=0;i<4;i++){drnet::write_seat(wire,i,seats[i]);if(!send_packet(p,Type::SeatUpdate,wire,sizeof(wire))){close_connection(p,"Roster send failed");break;}}
    }
}
static void poll_messages(Peer &peer,uint64_t now){
    auto &connection=peer.connection;auto &peer_id=peer.peer_id;auto &session=peer.session;
    auto &connected_at=peer.connected_at;auto &last_message=peer.last_message;auto &last_ping=peer.last_ping;auto &rate=peer.rate;
    if(!connection)return;
    if(connected_at&&now>connected_at+15000&&session.phase!=drnet::Phase::Ready){close_connection(peer,"Handshake timeout");set_status("Transport handshake timed out.");return;}
    SteamNetConnectionInfo_t info{};
    if(!sockets->GetConnectionInfo(connection,&info)){if(now>std::max(last_message,connected_at)+15000)close_connection(peer,"Transport unavailable");return;}
    if(info.m_eState!=k_ESteamNetworkingConnectionState_Connected)return;
    if(!connection_authorized(info)||info.m_identityRemote.GetSteamID64()!=peer_id){close_connection(peer,"Permission revoked");set_status("Peer permission revoked.");return;}
    SteamNetworkingMessage_t *messages[96];int count=sockets->ReceiveMessagesOnConnection(connection,messages,hosting?32:96);
    for(int i=0;i<count;i++){
        auto message=messages[i];drnet::Packet packet{};
        // A rejected packet closes the peer. Release the rest of this batch without
        // letting an already-queued packet act on the cleared peer or seat.
        if(!connection){message->Release();continue;}
        const bool raw_unrel=message->m_cbSize>=6&&static_cast<const uint8_t*>(message->m_pData)[5]==1;
        if(raw_unrel){
            bool ok_unrel=false;
            if(message->m_conn==connection&&message->m_identityPeer.GetSteamID64()==peer_id&&
               drnet::decode(message->m_pData,size_t(message->m_cbSize),packet)&&packet.unreliable){
                bool kick=false;
                const unsigned ulane=(packet.type==Type::RoomPrefetch||packet.type==Type::LiveLight||packet.type==Type::LiveEmitters||drnet::cosmetic_type(packet.type)||packet.type==Type::BloodEvents||packet.type==Type::CombatFx)?2u:0u;
                netlog::record(false,packet.type,ulane,packet.size,size_t(message->m_cbSize));
                ok_unrel=receive_unreliable(peer,packet,session.accept_unreliable(packet),now,kick);
                if(kick){
                    message->Release();
                    close_connection(peer,"Rate limit exceeded",1005);
                    set_status("Peer disconnected: packet rate limit exceeded.");
                    continue;
                }
                if(ok_unrel)last_message=now;
            }
            message->Release();
            if(!ok_unrel&&rate.check_malformed_unreliable(now)==drnet::RateResult::Kick){
                close_connection(peer,"Rate limit exceeded",1005);
                set_status("Peer disconnected: packet rate limit exceeded.");
            }
            continue;
        }
        bool valid=message->m_conn==connection&&message->m_identityPeer.GetSteamID64()==peer_id&&
                   message->m_cbSize>=0&&drnet::decode(message->m_pData,size_t(message->m_cbSize),packet);
        bool verified=false;
        if(valid&&hosting&&session.phase==drnet::Phase::AwaitHello){
            if(packet.type==Type::CodeHello){
                uint8_t expected[32]{};
                verified=!party_active&&invite_code::active()&&invite_code::attempts.allowed(peer_id,now)&&
                    invite_code::proof(invite_code::secret,self_id,peer_id,session.nonce,expected)&&
                    drinvite::same_proof(expected,packet.body);
                SecureZeroMemory(expected,sizeof(expected));
                if(verified){packet.type=Type::Hello;packet.body=dr_content_fingerprint;}
                else if(!party_active&&invite_code::active())invite_code::attempts.failed(peer_id,now);
            }
            if(!verified&&(packet.type==Type::CodeHello||!normal_admission(peer_id))){
                message->Release();close_connection(peer,"Invitation rejected",1002);continue;
            }
        }
        valid=valid&&session.accept(packet);
        if(valid&&verified)peer.invite_verified=true;
        if(valid)netlog::record(false,packet.type,drnet::terrain_type(packet.type)?2u:1u,packet.size,size_t(message->m_cbSize));
        if(valid){
            if(!hosting&&(packet.type==Type::Journal||packet.type==Type::History||packet.type==Type::PlayerMotion||drnet::terrain_type(packet.type)||packet.type==Type::MissionTileCol||packet.type==Type::MissionActorRemovals||(packet.type>=Type::MissionFrame&&packet.type<=Type::MissionActors)||packet.type==Type::VoteText||
                         packet.type==Type::CrewEntry||packet.type==Type::Resident||packet.type==Type::Appearance||packet.type==Type::MenuState)){
                if(now-peer.world_window>=1000){peer.world_window=now;peer.world_packets=0;}
                // 20 Hz delta scenes + 60 Hz player poses + room keyframes with room for roster updates.
                valid=++peer.world_packets<=2048;
            }else{
                // MissionInput never arrives here (unreliable only since Protocol 24), so Drop does not occur.
                const auto rr=rate.check(packet.type,now);
                if(rr==drnet::RateResult::Drop){
                    last_message=now;message->Release();continue;
                }else if(rr==drnet::RateResult::Kick){
                    message->Release();
                    close_connection(peer,"Rate limit exceeded",1005);
                    set_status("Peer disconnected: packet rate limit exceeded.");
                    continue;
                }
            }
        }
        if(valid){
            if((packet.type==Type::Ready||packet.type==Type::Hello)&&(recovery_expired()||(hold_since&&skip_wait))){
                message->Release();close_connection(peer,"Recovery wait ended",1004);continue;
            }
            last_message=now;
            if(drnet::reward_type(packet.type)){
                if(hosting||!game_mode||!party_active||(!guest_on_road&&!(town_session&&packet.type==Type::Award))||!rewards.take(remote_run,packet.body)||
                   fair::practice||!rewards_allowed()){
                    message->Release();continue;
                }
                packet.body+=drnet::RewardHeader;packet.size-=drnet::RewardHeader;
            }
            if(packet.type==Type::Challenge&&invite_code::joining[0]){
                uint8_t proof[32]{};
                valid=invite_code::proof(invite_code::joining,host_id,self_id,session.nonce,proof)&&send_packet(peer,Type::CodeHello,proof,sizeof(proof));
            }else if(packet.type==Type::Challenge)valid=send_packet(peer,Type::Hello,dr_content_fingerprint,32);
            else if(packet.type==Type::Ready){peer.invite_verified=invite_code::joining[0]!=0||code_return;code_return=false;invite_code::clear_joining();}
            else if(packet.type==Type::Hello){
                if(party_active&&!returning_seat(peer_id)&&!lobbytools::permitted(peer_id)){
                    message->Release();close_connection(peer,"No free companion",1002);continue;
                }
                valid=send_packet(peer,Type::Ready,dr_content_fingerprint,32);
            }
            else if(packet.type==Type::Ping)valid=send_packet(peer,Type::Pong,packet.body,8);
            else if(packet.type==Type::Pong){
                uint64_t stamp;memcpy(&stamp,packet.body,8);
                if(stamp<=last_ping&&stamp>peer.last_applied){
                    peer.last_applied=stamp;
                    if(stamp==last_ping&&stamp<=now)
                        peer.heartbeat_rtt_ms=uint32_t(std::min<uint64_t>(now-stamp,1000));
                }
                pings_received++;
            }
            if(valid&&packet.type==Type::Hello){
                if(game_mode){
                    if(party_active)relaunch::publish(1+int(&peer-peers),false);
                    valid=send_wait_policy(peer);
                }
                if(valid){
                    if(granted(peer_id)){peer.invite_verified=true;for(auto &g:guests)if(g==peer_id)g=0;}
                    const int seat=1+int(&peer-peers);
                    bool takeover=party_active&&!returning_seat(peer_id);
                    seats[seat].id=peer_id;push_roster();
                    if(takeover)lobbytools::assign_bot(seat);
                }
                if(valid&&peer.connection&&party_active){
                    valid=restore_guest(peer)&&recovery_snapshot(peer);
                    if(valid)journal::replay(peer);
                    if(valid&&hold_since)restored_connection=true;
                }
                if(valid&&peer.connection&&game_mode&&!party_active)valid=start_countdown::sync_peer(peer);}
            if(valid&&packet.type==Type::Ready&&game_mode&&!host_missing&&!preview_matches(lobby_id)){
                message->Release();leave();set_status("Host upgrades changed before joining. Review them again.");continue;
            }
            if(valid&&packet.type==Type::Ready&&host_missing){
                // Ready authenticates the transport. Keep the original hold
                // through Run, the restored scene and the ordered barrier.
                verify_returning_run=true;vote_reset(true);mission_reset(true);host_missing=false;
            }
            if(valid&&packet.type==Type::Ready){guest_draft=seats[0].character;memset(seats,0,sizeof(seats));if(game_mode){finish_join();lobbytools::remember();}set_status("Joined the party.");}
            if(packet.type==Type::Recovery){valid=recovery_record(peer,packet);}
            else if(hosting&&drnet::blocked_command(packet.type,hold_since!=0,peer.input_barrier!=0)){
                // The old connection can have reliable gameplay commands in flight.
            }else if(packet.type==Type::Signal||packet.type==Type::TeamAction){
                valid=game_mode&&hosting&&journal::signal(int(&peer-peers)+1,packet);
            }else if(packet.type==Type::Cast||packet.type==Type::Journal||packet.type==Type::Result||packet.type==Type::History){
                valid=game_mode&&!hosting&&journal::receive(packet);
            }else if(packet.type==Type::LoanPage){
                if(now-peer.option_start>=1000){peer.option_records=peer.loan_records=0;peer.option_start=now;}
                valid=game_mode&&!hosting&&++peer.loan_records<=102&&fair::receive_loans(peer,packet);
            }else if(packet.type==Type::Options||packet.type==Type::LobbyOptions){
                if(now-peer.option_start>=1000){peer.option_records=peer.loan_records=0;peer.option_start=now;}
                valid=game_mode&&++peer.option_records<=(hosting?4u:32u)&&fair::receive(peer,packet);
            }else if(packet.type==Type::Pick){
                drnet::Character c{};memcpy(&c,packet.body,sizeof(c));
                valid=drnet::valid_character(c)&&engine_valid(c);
                if(valid&&!party_active){seats[1+(&peer-peers)].character=c;push_roster();}
            }else if(packet.type==Type::SeatUpdate){
                drnet::Seat seat{};valid=drnet::read_seat(packet.body,seat)&&engine_valid(seat.character);
                if(valid){int i=packet.body[0];valid=i==0?seat.id==host_id:(!seat.id||(drnet::individual_steam_id(seat.id)&&seat.id!=host_id));
                    if(valid){seats[i]=seat;if(i&&seat.id==self_id&&guest_draft.name[0]){
                        if(!seat.character.name[0])send_packet(peer,Type::Pick,&guest_draft,sizeof(guest_draft));
                        guest_draft={};}}}
            }else if(packet.type==Type::Collect||packet.type==Type::Recruit){
                drnet::Character c{};memcpy(&c,packet.body,sizeof(c));valid=drnet::valid_character(c)&&engine_valid(c)&&c.rare&&c.special&&c.name[0];
                if(valid&&party_active)valid=award_rare(c,packet.type==Type::Recruit);
            }else if(packet.type==Type::Activity){valid=receive_activity(packet.body[0]);}
            else if(packet.type==Type::RoadPause)valid=receive_road_pause(packet.body[0],hosting?int(&peer-peers)+1:0);
            else if(packet.type==Type::RoadHud)valid=receive_road_hud(packet);
            else if(packet.type==Type::RoadScenery)valid=receive_road_scenery(packet);
            else if(packet.type==Type::ReturnLobby)valid=receive_return(packet.body[0]);
            else if(packet.type==Type::Award){valid=drfair::Event{drfair::Result(packet.body[0]),packet.body[1]}.valid();
                if(valid&&party_active)received_award(packet.body[0],packet.body[1]);}
            else if(packet.type==Type::LivingSeats)valid=mission_receive(peer,packet);
            else if(packet.type==Type::StatGain)valid=shared_progress(packet);
            else if(packet.type>=Type::VoteOpen&&packet.type<=Type::VoteRoll)valid=vote_receive(peer,packet);
            else if(packet.type==Type::StartCountdown)start_countdown::receive(packet.body[0]);
            else if(packet.type==Type::VoteIcon)valid=vote_receive(peer,packet);
            else if(packet.type==Type::TeamSignal||packet.type==Type::TeamPulse)valid=teamui::receive(peer,packet);
            else if(packet.type==Type::RosterInput||packet.type==Type::RosterView)valid=road_order::receive(peer,packet);
            else if(packet.type==Type::DragInput||packet.type==Type::DragView)valid=shared_drag::receive(peer,packet);
            else if(packet.type>=Type::NpcOpen&&packet.type<=Type::NpcAction)valid=npcdlg::receive(peer,packet);
            else if(packet.type>=Type::MissionFrame)valid=mission_receive(peer,packet);
        }
        message->Release();
        if(!valid){close_connection(peer,"Invalid protocol message");set_status("Peer disconnected: invalid message or mismatched pack.");}
    }
    if(connection&&session.phase==drnet::Phase::Ready){
        if(now>last_message+15000){close_connection(peer,"Heartbeat timeout");set_status("Peer timed out.");return;}
        if(now-last_ping>=1000){uint8_t t[8];memcpy(t,&now,8);if(!send_packet(peer,Type::Ping,t,8))close_connection(peer,"Send failed");last_ping=now;}
        netlog::flush(connection,mission::monotonic_us());
    }
}
static void report(){
    // No Steam IDs (own or lobby) in the report: it sits in the save folder and gets shared with bug reports.
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\online-probe.json",save_dir);FILE *f=fopen(path,"w");if(!f)return;
    fprintf(f,"{\n \"interfaces_available\":%s,\n \"self_identity_known\":%s,\n \"auth_status\":%d,\n \"relay_status\":%d,\n \"private_lobby_created\":%s,\n \"private_listener_created\":%s,\n \"lobby_present\":%s,\n \"allowed_peers\":%u,\n \"transport_ready\":%s,\n \"pongs_received\":%u,\n \"playable_online\":false\n}\n",available?"true":"false",self_id?"true":"false",auth_status,relay_status,private_lobby_created?"true":"false",private_listener_created?"true":"false",lobby_id?"true":"false",(unsigned)access.count,(peers[0].session.phase==drnet::Phase::Ready||peers[1].session.phase==drnet::Phase::Ready||peers[2].session.phase==drnet::Phase::Ready)?"true":"false",pings_received);fclose(f);
}
static bool init_steam(bool local_identity_only=false){
    api=GetModuleHandleA("steam_api.dll");if(!api){set_status("Steam API is not loaded.");return false;}
#define BIND(name) p_##name=resolve<decltype(p_##name)>(api,#name);if(!p_##name){set_status("Steam API export unavailable: " #name);return false;}
    BIND(SteamAPI_ISteamFriends_GetFriendGamePlayed);BIND(SteamAPI_ISteamFriends_GetFriendCount);BIND(SteamAPI_ISteamFriends_GetFriendByIndex);BIND(SteamAPI_ISteamMatchmaking_InviteUserToLobby);
    BIND(SteamAPI_RegisterCallback);BIND(SteamAPI_ISteamFriends_GetFriendPersonaName);BIND(SteamAPI_ISteamFriends_GetPersonaName);BIND(SteamAPI_ISteamMatchmaking_SetLobbyType);BIND(SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit);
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
    if(!user||!friends_api||!matchmaking||!utils||(!local_identity_only&&!p_SteamAPI_ISteamUser_BLoggedOn(user))||p_SteamAPI_ISteamUtils_GetAppID(utils)!=252610){set_status("Steam account/AppID validation failed.");return false;}
    self_id=p_SteamAPI_ISteamUser_GetSteamID(user);if(!drnet::individual_steam_id(self_id)){set_status("No authenticated individual Steam identity.");return false;}
    if(local_identity_only)return true;
    sockets=(ISteamNetworkingSockets*)p_SteamAPI_ISteamClient_GetISteamGenericInterface(client,huser,pipe,STEAMNETWORKINGSOCKETS_INTERFACE_VERSION);
    netutils=(ISteamNetworkingUtils*)p_SteamAPI_ISteamClient_GetISteamGenericInterface(client,huser,pipe,STEAMNETWORKINGUTILS_INTERFACE_VERSION);
    if(!sockets||!netutils){set_status("Modern Steam networking interface is unavailable with this Steam integration.");return false;}
    SteamNetworkingIdentity identity{};
    if(!sockets->GetIdentity(&identity)||identity.GetSteamID64()!=self_id){set_status("Steam networking identity mismatch.");return false;}
    netutils->InitRelayNetworkAccess();sockets->InitAuthentication();
    set_status("Steam ready. Invite a friend or open the lobby.");return true;
}
static void finish_vm_binding();
// Tests only (two copies on one PC, tests/two_copies.ps1): DRTC_TEST_HOST creates a lobby and invites
// everyone; DRTC_TEST_EVAL="ms:script|ms:script" runs game script at those times. Off unless set.
#ifdef DRTC_ROAD_BENCH
static volatile LONG test_fault;
static PVOID test_fault_handler;
static LONG CALLBACK bench_fault(EXCEPTION_POINTERS *info){
    if(info->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION){
        const auto at=uintptr_t(info->ExceptionRecord->ExceptionAddress);
        InterlockedCompareExchange(&test_fault,at>=0x401000&&at<0x4d0000?LONG(at):1,0);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif
static void bench_host(){
#ifdef DRTC_ROAD_BENCH
    if(!test_fault_handler&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_FAULT"))
        test_fault_handler=AddVectoredExceptionHandler(1,bench_fault);
    if(test_fault_handler){
        if(auto fault=InterlockedExchange(&test_fault,0)){
            static unsigned left=6;
            if(left){--left;char l[64];snprintf(l,sizeof(l),"test: native access fault %lx",static_cast<unsigned long>(fault));log_line(l);}
        }
    }
#endif
    static const bool on=getenv("DRTC_TEST_HOST")!=nullptr;static uint64_t at;static int stage;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CODE_RESTART")&&getenv("DRTC_TEST_CLIPBOARD_FILE")&&
       available&&game_mode&&!on&&!stage&&!lobby_id&&!command&&!pending_call&&!preview_busy()){
        if(getenv("DRTC_TEST_FIRST_JOIN")&&invite_code::join())stage=1;
    }
#endif
    if(!on||!available||!game_mode)return;
    if(!at)at=GetTickCount64()+6000;
    if(GetTickCount64()<at)return;
    if(stage==0&&!lobby_id&&!pending_call&&!command){
        command=1;
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_LATE_FRIEND")){command=6;lobbytools::action(113,1);}
#endif
        stage=1;log_line("test: creating a lobby");}
    else if(stage==1&&lobby_id&&hosting&&private_listener_created){
#ifdef DRTC_ROAD_BENCH
        if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_CODE_RESTART")&&getenv("DRTC_TEST_CLIPBOARD_FILE")){
            if(invite_code::copy(false))stage=2;
            return;
        }
#endif
        int n=p_SteamAPI_ISteamFriends_GetFriendCount(friends_api,k_EFriendFlagImmediate);
        for(int i=0;i<n;i++){uint64_t id=p_SteamAPI_ISteamFriends_GetFriendByIndex(friends_api,i,k_EFriendFlagImmediate);
            if(id&&grant(id)&&p_SteamAPI_ISteamMatchmaking_InviteUserToLobby(matchmaking,lobby_id,id))log_line("test: invited a friend");}
        stage=2;
    }
}
static void enter_run();static void enter_town();static bool at_title();
#ifdef DRTC_ROAD_BENCH
#include "road_bench_gate.h"
namespace npcdlg { static bool bench_cmd(const char *cmd); }
#endif
#ifdef DRTC_ROAD_BENCH
namespace mission { static void bench_crew_command(const char *cmd); }
static void bench_start_choice(int step);
#endif
static void bench_eval(){
#ifdef DRTC_ROAD_BENCH
    // Keep all scripted actions on the same relative clock. Never enter
    // the run through a raw script while any guest is awaiting admission.
    static uint64_t joined_at;
    if(const char *count=getenv("DRTC_TEST_EXPECT_PLAYERS");count&&getenv("DRTC_FAKE_STEAM")){
        static road_bench::Admission gate{GetTickCount64()};
        static const char *signal=getenv("DRTC_TEST_SEAT_BARRIER");
        if(gate.state==road_bench::Admission::Failed)return;
        if(!joined_at){
            // A late-join fixture starts two players first. The third waits on
            // the preview until a live NPC becomes available.
            const int wanted=getenv("DRTC_TEST_LATE_FRIEND")&&atoi(count)==3?2:atoi(count);
            int participants=1;
            for(const auto &peer:peers)
                if(peer.connection&&peer.session.phase==drnet::Phase::Ready)++participants;
            const auto now=GetTickCount64();
            const bool booted=gate.signalled||!signal||GetFileAttributesA(signal)!=INVALID_FILE_ATTRIBUTES;
            const auto result=gate.poll(now,booted,wanted,participants,
                game_mode&&hosting&&lobby_id&&at_title()&&!party_active);
            if(result==road_bench::Admission::Failed){
                log_line("test: admission timeout, start cancelled");return;
            }
            if(result!=road_bench::Admission::Ready)return;
            joined_at=now;
            log_line("test: all expected guests ready");
        }
    }
#endif
    if(static const char *ht=getenv("DRTC_TEST_HOST_TOWN");ht&&game_mode&&hosting&&lobby_id){ // tests only: UNLOCKS after <ms>
        static uint64_t at;static bool pressed;if(!at)at=GetTickCount64();
        if(!pressed&&GetTickCount64()-at>=strtoull(ht,nullptr,10)&&at_title()){pressed=true;log_line("test: host UNLOCKS");enter_town();}
    }
    if(static const char *hs=getenv("DRTC_TEST_HOST_START");hs&&game_mode&&hosting&&lobby_id){ // tests only: START GAME after <ms>
        static uint64_t at;static bool pressed;if(!at)at=GetTickCount64();
        if(!pressed&&GetTickCount64()-at>=strtoull(hs,nullptr,10)&&at_title()){pressed=true;log_line("test: host START GAME");enter_run();}
    }
    static const char *spec=getenv("DRTC_TEST_EVAL");static uint64_t start;static int done;
    if(!spec||!game_mode)return;
    if(!start)start=GetTickCount64();
#ifdef DRTC_ROAD_BENCH
    if(joined_at)start=joined_at-16000;
#endif
    int i=0;
    for(const char *p=spec;*p;i++){
        const char *bar=strchr(p,'|');size_t len=bar?size_t(bar-p):strlen(p);
        char item[512];snprintf(item,sizeof(item),"%.*s",int(len<511?len:511),p);
        char *colon=strchr(item,':');
        if(colon&&i>=done&&GetTickCount64()-start>=strtoull(item,nullptr,10)){
            done=i+1;log_line("test: eval");
#ifdef DRTC_ROAD_BENCH
            if(!strncmp(colon+1,"!crew-",6)){mission::bench_crew_command(colon+1);return;}
            if(!strcmp(colon+1,"!qa-town")){
                if(getenv("DRTC_FAKE_STEAM")&&hosting&&at_title()&&!party_active)enter_town();
                return;
            }
            if(!strcmp(colon+1,"!qa-escape")){
                // Only queue events on the disposable game's own SDL queue.
                if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_VM_TRACE")){
                    if(auto push=resolve<int(__cdecl*)(void*)>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent")){
                        uint32_t key[14]{};
                        key[0]=0x300;key[3]=1;key[4]=41;key[5]=27;
                        if(push(key)==1)log_line("test: queued Escape");
                        key[0]=0x301;key[3]=0;push(key);
                    }
                }
                return;
            }
            if(!strcmp(colon+1,"!new-game")){bench_start_choice(0);return;}
            if(!strcmp(colon+1,"!empty-slot")){bench_start_choice(1);return;}
            if(!strcmp(colon+1,"!setup-start")){bench_start_choice(2);return;}
            if(!strcmp(colon+1,"!disconnect-p2")){
                if(hosting&&party_active&&getenv("DRTC_FAKE_STEAM")&&peers[0].session.phase==drnet::Phase::Ready){
                    log_line("test: disconnecting P2 for reserved-seat recovery");
                    close_connection(peers[0],"Simulated connection loss");
                    push_roster();
                }
                return;
            }
            if(!strncmp(colon+1,"!npc-",5)&&npcdlg::bench_cmd(colon+1))return;
#endif
            if(!strcmp(colon+1,"!close"))((void (__cdecl *)())(uintptr_t)0x4749f0)(); // close the open panel, as its BACK would
            else ((void (__cdecl *)(const char*))(uintptr_t)0x48fb60)(colon+1);
            return;}
        if(i>=done)return;
        p=bar?bar+1:p+len;
    }
}
static void enforce_console_preference();
extern "C" __declspec(dllexport) void __cdecl dr_online_tick(){
    if(!started||GetCurrentThreadId()!=main_thread)return;
    if(script_boot_failed)return;
    finish_vm_binding();
    enforce_console_preference();
    uint64_t now=GetTickCount64();
    if(available){
        p_SteamAPI_RunCallbacks();sockets->RunCallbacks();poll_lobby();
        if(script_boot_failed)return;
        bench_host();bench_eval();
        if(script_boot_failed)return;
        if(hosting&&invite_code::issued&&!invite_code::active())invite_code::revoke();
        if(game_mode){relaunch::tick();pump_invite();preview_tick();}
        SteamNetAuthenticationStatus_t auth{};SteamRelayNetworkStatus_t relay{};
        auth_status=sockets->GetAuthenticationStatus(&auth);relay_status=netutils->GetRelayNetworkStatus(&relay);
        if(lobby_id&&now-last_poll>1000){
            load_access();last_poll=now;
            if(game_mode&&!party_active){fair::renew();if(hosting)publish_shop();}
            if(!p_SteamAPI_ISteamUser_BLoggedOn(user)||p_SteamAPI_ISteamMatchmaking_GetLobbyOwner(matchmaking,lobby_id)!=host_id||!member(self_id)){
                if(party_active&&!hosting){if(peers[0].connection)close_connection(peers[0],"Host unavailable");lose_host();}
                else if(party_active&&hosting){
                    authority_lost=true;
                    for(int i=0;i<3;i++)if(seats[i+1].id){
                        if(peers[i].connection)close_connection(peers[i],"Host transport interrupted");
                        hold_peer(i+1);
                    }
                }
                else {leave();set_status("Steam connection or lobby ownership changed.");}
            }
            else if(!lobby_pack_matches()){leave();set_status("Different online version or installed mod pack. Lobby closed.");}
            else if(authority_lost&&hosting){
                authority_lost=false;
                if(p_SteamAPI_ISteamMatchmaking_GetNumLobbyMembers(matchmaking,lobby_id)==1){
                    session_abandoned=true;skip_wait=true;
                }
            }
        }
        for(auto &p:peers){bool had=p.connection;poll_messages(p,now);if(had&&!p.connection){if(hosting)push_roster();else if(party_active)lose_host();else leave();}}
        if(command){int action=command;command=0;
            if((action==1||action==3||action==6)&&!lobby_id&&!pending_call){
                if(!load_access())return;
                if(auth_status!=k_ESteamNetworkingAvailability_Current||relay_status!=k_ESteamNetworkingAvailability_Current){set_status("Steam authentication/relay is still unavailable. Refresh and retry.");return;}
                want_open=action==6;invite_after_create=action==3;pending_kind=1;
                pending_call=p_SteamAPI_ISteamMatchmaking_CreateLobby(matchmaking,want_open?k_ELobbyTypeFriendsOnly:k_ELobbyTypePrivate,drinvite::LobbyCapacity);set_status("Creating the four-player lobby...");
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
                    if(open_lobby){for(auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready)p.invite_verified=true;}
                    invite_code::revoke();invite_after_create=false;open_lobby=!open_lobby;set_status(open_lobby?"Lobby open to Steam friends.":"Lobby is invite only.");
                }
            }else if(action==3&&lobby_id&&hosting&&!party_active){if(game_mode)open_friend_picker();}
            else if(action==4&&!pending_call)leave(true);
            else if(action==5)load_access();
        }
    }else command=0;
    if(game_mode&&available){checkpoint_notice_tick();recovery_tick();teamui::tick(now);lobbytools::tick(now);lobbytools::prompt();}
    if(game_mode&&(available||!lobby_id))journal::tick();
    if(game_mode&&hold_since)return;
    if(game_mode){update_online_ui();seat_tick();progression_tick();npcdlg::tick();vote_tick();mission_tick();update_tick();start_countdown::tick();party_frame();text_size::menu_button_gaps();}
    if(available&&sockets){for(auto &p:peers)if(p.connection)sockets->FlushMessagesOnConnection(p.connection);}
    static uint64_t last_report;if(now-last_report>1000){report();last_report=now;}
}
// Values 1..5 are local UI actions. The network parser never evaluates strings
// or forwards packet data into the Forth interpreter.
#define FN(a,ret,...) ((ret (__cdecl *)(__VA_ARGS__))(uintptr_t)(a))
static drlocal::ConsoleGate local_console;
static drlocal::CheatSession local_cheats;
static void submit_console_line(const char*);
static bool refresh_cheat_menu=false;
static char presentation_path[MAX_PATH];
static bool ping_enabled=true;
static bool ping_option(int arg){
    if(arg==1 && *presentation_path && WritePrivateProfileStringA("Presentation","PingIndicator",ping_enabled?"0":"1",presentation_path))
        ping_enabled=!ping_enabled;
    return ping_enabled;
}
static bool console_ready=false;
static void enter_private_console(){
    // Start the interactive buffer afresh. Retail startup text includes platform diagnostics.
    FN(0x42f2b0,void,void)();
    FN(0x430950,void,void)();
    *(int*)0x720630=0;
    FN(0x42f4b0,void,void)();
}
static void render_private_console(){
    // The supported console has 1000 fixed rows of 513 bytes. Suppress private diagnostics
    // arriving during an open console before the native renderer submits any of those rows.
    auto rows=reinterpret_cast<char (*)[513]>(0x720660);
    for(int i=0;i<1000;++i)if(rows[i][0] && drlocal::filtered_console_line(rows[i],513)){
        memset(rows[i],0,sizeof(rows[i]));
        memcpy(rows[i],"[private output hidden]",sizeof("[private output hidden]"));
    }
    FN(0x42e980,void,void)();
}
static bool install_console_view(){
    auto table=reinterpret_cast<uintptr_t*>(0x4d12d0);
    if(table[0]!=0x42f4b0 || table[2]!=0x42e980)return false;
    DWORD previous;
    if(!VirtualProtect(table,3*sizeof(*table),PAGE_READWRITE,&previous))return false;
    table[0]=uintptr_t(enter_private_console);table[2]=uintptr_t(render_private_console);
    DWORD ignored;VirtualProtect(table,3*sizeof(*table),previous,&ignored);
    return true;
}
static bool console_captures(){
    return game_mode && (FN(0x4069e0,int,void)()==0x4d12d0 || *(int*)0x86c858==1);
}
static void close_local_console(){
    if(!game_mode)return;
    local_console.release=true;
    if(FN(0x4069e0,int,void)()==0x4d12d0)FN(0x475130,void,void)();
    else if(*(int*)0x86c858==1)*(int*)0x86c858=0;
}
static void enforce_console_preference(){
    if(game_mode && (!console_ready || !local_console.enabled) && console_captures())close_local_console();
}
static void sync_cheat_effects(bool reload_season){
    const bool allowed=!fair::protected_run()&&local_cheats.effective(lobby_id && !hosting);
    FN(0x48fb60,void,const char*)(allowed?"0 dr-recruit-starting!":"dr-stop-cheat-effects");
    if(FN(0x4252c0,void*,void*,const char*)((void*)0xa3fb20,"dr-start-season")){
        if(!allowed)FN(0x48fb60,void,const char*)("0 to dr-start-season");
        else if(reload_season)FN(0x48fb60,void,const char*)("\"dr-start-season.save\" filesave{ $load-savefile }");
    }
}
static void submit_console_line(const char *line){
    const auto command=drlocal::cheat_command(line);
    if(command==drlocal::CheatCommand::Other){
        FN(0x48f9c0,void,const char*)(line);
        return;
    }
    const bool guest=lobby_id && !hosting;
    const bool available_console=console_ready && local_console.enabled && console_captures();
    bool installed=false;
    if(!guest && available_console){
        FN(0x48fb60,void,const char*)("dr-cheat-feature-installed?");
        installed=FN(0x425560,int,void*)((void*)0xa3fb20)!=0;
    }
    if(fair::protected_run()){set_status("Cheats stay off for this run.");return;}
    const bool previous=local_cheats.unlocked;
    const bool accepted=local_cheats.change(command,available_console,guest,installed);
    if(accepted && previous!=local_cheats.unlocked){sync_cheat_effects(true);refresh_cheat_menu=true;}
    FN(0x4300f0,void,const char*)(drlocal::cheat_feedback(accepted,guest,local_cheats.unlocked));
}
static bool console_option(int arg){
    if(!console_ready)return false;
    if(arg==1 && *presentation_path){
        const bool next=!local_console.enabled;
        if(WritePrivateProfileStringA("Presentation","Console",next?"1":"0",presentation_path)){
            local_console.enabled=next;
            if(!next){
                if(local_cheats.unlocked){
                    local_cheats.unlocked=false;
                    refresh_cheat_menu=true;
                    sync_cheat_effects(false);
                }
                *(int*)0xa11008=0;close_local_console();
            }
        }
    }
    return local_console.enabled;
}
static void ui_command(void *vm){int n=FN(0x425560,int,void*)(vm);
    if(n>=1&&n<=6 && drlocal::guest_console_allows(0,lobby_id&&!hosting,console_captures()))command=n;
}
static void ui_status(void *vm){FN(0x424b80,void,void*,const char*)(vm,console_captures()?"Local console":status_text);}
static void ui_lobby(void *vm){FN(0x424b80,void,void*,const char*)(vm,lobby_id?"Lobby connected":"Outside lobby");}
// dr-line-fresh? ( line -- flag ) for dr-varied (line_vary.h): only the host of an online party remembers lines.
static drlines::Memory said_lines;
static void line_fresh(void *vm){
    const char *line=FN(0x425670,const char*,void*)(vm);
    const bool fresh=!(lobby_id&&hosting)||said_lines.fresh(line,GetTickCount64());
    if(getenv("DRTC_TEST_LINE_LOG")){ // tests only
        char text[128];snprintf(text,sizeof(text),"test: line %s: %.60s",fresh?"fresh":"said lately, picking again",line?line:"");
        log_line(text);
    }
    FN(0x424b00,void,void*,int)(vm,fresh?1:0);
}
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
static void eval_local(const char *word);
#include "update.h" // Death Road Together: in-game updates from GitHub releases
static void update_tick(){update::tick();}
#include "party_game.h"
#include "mission_game.h"
#include "vote_game.h"
#include "npc_dialogue_game.h"
#include "start_countdown.h"
#ifdef DRTC_ROAD_BENCH
// Exercise the normal countdown and setup route in a fresh disposable
// lobby. Each step may run once. Never confirm a continue or delete.
static void bench_start_choice(int step){
    static int next;
    if(!getenv("DRTC_FAKE_STEAM")||!getenv("DRTC_TEST_VM_TRACE")||
       !hosting||!lobby_id||!setup_announced||party_active||step!=next||
       peers[0].session.phase!=drnet::Phase::Ready)return;
    const int count=*(int*)0x6ca2e0;
    if(count<1||count>300)return;
    if(step<2){
        using namespace eventvote;
        if(!modal()||num(0x17a0)||num(0x13fc)<1||num(0x13fc)>8||
           strcmp((const char*)data()+0x5c,step?"Choose game slot:":"Choose game option:")||
           strcmp((const char*)data()+0x1404,step?"empty":"New Game")){
            log_line("test: menu unexpected choice");return;
        }
        for(int i=0;i<count;i++){
            auto b=btn(i);
            if(*(uintptr_t*)(b+0xe4)!=0x4329e0||*(int*)(b+4)!=0||
               b[0xbd]||b[0xbe]||!choice_drawn(b))continue;
            ++next;
            log_line(step?"test: menu empty slot":"test: menu new game");
            FN(0x4329e0,int,void*,int)(b,3);
            return;
        }
        log_line("test: menu no selectable choice");
        return;
    }
    if(eventvote::modal()||!run_setup.prepared||run_setup.lobby!=lobby_id)return;
    auto b=qa_title_button("Start");
    if(!b||b[0xbd]||b[0xbe]||!*(void**)(b+0xe4)){
        log_line("test: menu no setup start");return;
    }
    ++next;
    log_line("test: menu setup start");
    qa_title_click(b);
}
#endif

#include "progression.h"
#include "mission_panel.h"
#include "shared_drag_game.h"
static void reserve_disconnect(int seat){
    shared_drag::forget(seat);
    hold_peer(seat);
    relaunch::publish(seat,true);
    mission::panel::view.opened&=~(1u<<seat);
    mission::panel::sent[seat]={};
    mission::panel::view.notice[seat]=0;
    npcdlg::on_disconnect(seat);
    if(open_lobby&&!recovery_lobby&&!p_SteamAPI_ISteamMatchmaking_SetLobbyType(matchmaking,lobby_id,k_ELobbyTypePrivate))return;
    recovery_lobby=true;
    auto id=seats[seat].id;
    if(p_SteamAPI_ISteamMatchmaking_InviteUserToLobby&&access_valid&&!removed(id)&&
       ((friend_and_allowed(id)&&(access.contains(id)||granted(id)||open_lobby))||
        (peers[seat-1].invite_verified&&returning_seat(id)&&contact_allowed(id)))&&joinable(true))
        p_SteamAPI_ISteamMatchmaking_InviteUserToLobby(matchmaking,lobby_id,id);
}
static bool restore_guest(Peer &peer){
    bool missing=false;
    for(int seat=1;seat<4;seat++)
        if(seats[seat].id&&peers[seat-1].session.phase!=drnet::Phase::Ready)missing=true;
    if(!missing&&joinable(false))lobbytools::closed();
    uint8_t activity=town_session?1:2;
    if(!send_packet(peer,Type::Activity,&activity,1))return false;
    if(run_ending){uint8_t ending=uint8_t(run_ending);return send_packet(peer,Type::Activity,&ending,1);}
    if(!send_packet(peer,Type::RoadPause,&road_state,1))return false;
    // Rebuild visual records from current engine objects on the next snapshot.
    memset(mission::appearance,0,sizeof(mission::appearance));
    memset(mission::residents,0,sizeof(mission::residents));
    mission::invalidate_char_cache();
    using namespace eventvote;
    if(ballot.id){
        auto current=host_prompt;current.members=members()&living_seats();
        if(current.mode==drvote::Timed){
            auto now=hold_since?hold_since:GetTickCount64();
            current.seconds=uint8_t(ballot.deadline>now?(ballot.deadline-now+999)/1000:1);
        }
        if(!send_packet(peer,Type::VoteOpen,&current,sizeof(current)))return false;
        for(int i=0;i<current.lines+current.count;i++)
            if(!send_packet(peer,Type::VoteText,&host_parts[i],sizeof(Text)))return false;
        if(host_icon.id==current.id&&!send_packet(peer,Type::VoteIcon,&host_icon,sizeof(host_icon)))return false;
        if(marks.id==ballot.id){
            const auto current_marks=drvote::snapshot(ballot,hold_since?hold_since:GetTickCount64());
            if(!send_packet(peer,Type::VoteMarks,&current_marks,sizeof(current_marks)))return false;
        }
        if(dice::roll.id==ballot.id){
            auto current_roll=dice::roll;current_roll.elapsed_ms=dice::elapsed();
            if(!send_packet(peer,Type::VoteRoll,&current_roll,sizeof(current_roll)))return false;
        }
    }
    return true;
}
#include "run_ui.h"
// Death Road Together: the mod's version and protocol, tiny in the title screen's top-left corner ("v2.0.0  p27"),
// so everyone can see they're on the same build (the version is the installed package's, overlay-manifest.json).
// Drawn from the first lobby card's draw: the title paints over anything drawn earlier.
// A guest's waiting screen while the host sets up the run: drawn over the title, under the lobby cards.
static void setup_waiting_label(){
    const float native=*(float*)0x4d14ac,w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    uint8_t keep[96];memcpy(keep,(void*)0x4d10c0,sizeof(keep));
    const float pulse=.75f+.25f*std::cos(float(GetTickCount64()%1600)*.003927f);
    mission::set_position(w*.5f,h*.55f,native*1.5f);
    FN(0x409d20,void,float,float,float,float)(1.f,.85f*pulse+.15f,.3f,1.f);
    FN(0x474b80,void,const char*,int)("HOST IS SETTING UP THE RUN",1);
    mission::set_position(w*.5f,h*.55f+16.f*native,native);
    FN(0x409d20,void,float,float,float,float)(.85f,.85f,.85f,1.f);
    FN(0x474b80,void,const char*,int)("Click your card to pick your character",1);
    memcpy((void*)0x4d10c0,keep,sizeof(keep));
}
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
#include "journal_game.h"
#include "relaunch.h"
#include "recovery.h"
#include "team_report.h"
#include "team_game.h"
#include "lobby_tools.h"
static int lobbytools::report_copy(){return teamdiag::copy();}
static const char *lobbytools::details(){
    if(hosting){
        Details data{};
        if(!data.parse(previous))return "Reading settings...";
        compatible=true;format(data);
    }
    return summary;
}
#include "test_shot.h" // tests only: DRTC_TEST_SHOT
// Boot reloads Online before the main addon registers its native words. Seal
// once its extension callback returns control to us, or on the next game tick.
static bool online_marker_pending;
#ifdef DRTC_ROAD_BENCH
// The addon loads the first dictionary before calling us. Sequence zero
// covers that registration only. Time the hooked reloads independently.
static unsigned vm_trace_seq,vm_trace_count;
static bool vm_tracing(){
    return vm_trace_count<64&&getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_VM_TRACE");
}
static void vm_stage(const char *stage,unsigned long long value=0){
    if(!vm_tracing())return;
    ++vm_trace_count;
    char msg[128];
    snprintf(msg,sizeof(msg),"test: vm stage %s seq=%u value=%llu",stage,vm_trace_seq,value);
    log_line(msg);
}
#endif
static void finish_vm_binding(){
    if(!online_marker_pending)return;
    online_marker_pending=false;
    eval_local("dr-mark-online-vm");
    sync_cheat_effects(false);
#ifdef DRTC_ROAD_BENCH
    vm_stage("marked");
#endif
}
static void ui_update_label(void *vm){FN(0x424b80,void,void*,const char*)(vm,update::menu_label());}
static void ui_update_now(void *){update::menu_choose();}
// A failed boot can still reach the extension callback with a partial
// dictionary. Never run Online script, start networking or host from it.
static const char *missing_script_word=nullptr;
static unsigned vm_reload_count=0;
static bool online_scripts_ready(){
    missing_script_word=nullptr;
    void *vm=(void*)0xa3fb20;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM")&&getenv("DRTC_TEST_INCOMPLETE_BOOT"))return false;
#endif
    // Also require the ends of the two mandatory overlays. The party
    // action stub is declared before the game loads its dictionaries.
#ifdef DRTC_ROAD_BENCH
    unsigned found=0;
#endif
    for(const char *name:{"dr-party-action","dr-online-status","dr-read-shop",
                          "dr-extra-native","dr-read-counters","dr-add-counter"})
    {
        if(!FN(0x4252c0,void*,void*,const char*)(vm,name)){
            missing_script_word=name;
#ifdef DRTC_ROAD_BENCH
            vm_stage("missing-index",found);
#endif
            return false;
        }
#ifdef DRTC_ROAD_BENCH
        ++found;
#endif
    }
#ifdef DRTC_ROAD_BENCH
    vm_stage("required",found);
#endif
    return true;
}
static void bind_online_vm(){
#ifdef DRTC_ROAD_BENCH
    vm_stage("binding");
#endif
    void *vm=(void*)0xa3fb20;
    bind_party();
    // Modular title menus from newer feature packs defer these routes.
    if(FN(0x4252c0,void*,void*,const char*)(vm,"dr-title-extra"))eval_local("' dr-extra to dr-title-extra");
    if(FN(0x4252c0,void*,void*,const char*)(vm,"dr-title-mods"))eval_local("' dr-extra to dr-title-mods");
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-command-native",(void*)ui_command,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-status-native",(void*)ui_status,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-lobby-native",(void*)ui_lobby,0);
    FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-online-pack-native",(void*)ui_pack,0);
    FN(0x48fb60,void,const char*)("' dr-online-command-native to dr-online-command ' dr-online-status-native to dr-online-status ' dr-online-lobby-native to dr-online-lobby ' dr-online-pack-native to dr-online-pack");
    if(FN(0x4252c0,void*,void*,const char*)(vm,"dr-update-now")){
        FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-update-label-native",(void*)ui_update_label,0);
        FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-update-now-native",(void*)ui_update_now,0);
        eval_local("' dr-update-label-native to dr-update-label ' dr-update-now-native to dr-update-now");
    }
    if(FN(0x4252c0,void*,void*,const char*)(vm,"dr-line-fresh?")){ // varied lines (line_vary.h)
        FN(0x4242a0,void*,void*,const char*,void*,int)(vm,"dr-line-fresh-native",(void*)line_fresh,0);
        eval_local("' dr-line-fresh-native to dr-line-fresh?");
    }
    online_marker_pending=FN(0x4252c0,void*,void*,const char*)(vm,"dr-mark-online-vm")!=nullptr;
#ifdef DRTC_ROAD_BENCH
    vm_stage("bound",online_marker_pending);
#endif
}
// No leave(), menu restoration, seat recovery or interpreter calls while
// the dictionary is incomplete. A terminal close tells peers not to
// reconnect to a process which can no longer pump the session.
static void disable_incomplete_vm(bool reload){
    if(script_boot_failed)return;
    script_boot_failed=true;
    // Record only fixed dictionary names and counts before tearing down the session.
    unsigned connected=0;
    for(const auto &peer:peers)if(peer.connection)++connected;
    char fault[192];
    snprintf(fault,sizeof(fault),"VM failure phase=%s missing=%s reloads=%u protocol=%s peers=%u role=%s",
             reload?"reload":"startup",missing_script_word?missing_script_word:"unknown",
             vm_reload_count,drnet::VersionText,connected,hosting?"host":connected?"guest":"offline");
    log_line(fault);
    online_marker_pending=false;
    if(started){
        available=false;
        pending_call=0;pending_kind=0;command=0;
        for(auto &peer:peers){
            const auto handle=peer.connection;
            peer.connection=0;
            peer.session.phase=drnet::Phase::Closed;
            if(handle&&sockets)sockets->CloseConnection(handle,1004,"Script load failed",false);
        }
        if(listener&&sockets)sockets->CloseListenSocket(listener);
        listener=0;
        if(lobby_id&&matchmaking)p_SteamAPI_ISteamMatchmaking_LeaveLobby(matchmaking,lobby_id);
        lobby_id=host_id=0;hosting=false;
        clear_party();
        report();
    }
    set_status(reload?"Online disabled: incomplete game scripts during reload. Restart the game.":
                      "Online disabled: incomplete game scripts at startup. Restart the game.");
}
static int __cdecl load_online_boot(const char *path){
#ifdef DRTC_ROAD_BENCH
    LARGE_INTEGER before{},after{},freq{};
    const bool timing=vm_tracing()&&QueryPerformanceFrequency(&freq)&&freq.QuadPart>0;
    if(timing){
        ++vm_trace_seq;
        vm_stage("loading");
        QueryPerformanceCounter(&before);
    }
#endif
    ++vm_reload_count;
    if(game_mode)log_line("VM reload begin");
    int result=FN(0x48fc20,int,const char*)(path);
    if(game_mode)log_line("VM reload returned");
#ifdef DRTC_ROAD_BENCH
    if(timing){
        QueryPerformanceCounter(&after);
        vm_stage("loaded-us",(after.QuadPart-before.QuadPart)*1000000ULL/freq.QuadPart);
    }
#endif
    // Starting a run rebuilds the VM before posting its first game event.
    if(script_boot_failed)return result;
    bool ready=online_scripts_ready();
#ifdef DRTC_ROAD_BENCH
    // Deliberately reject an otherwise successful reload in an isolated
    // joined lobby. Never corrupt a script or fake a real lookup error.
    if(ready&&game_mode&&hosting&&party_active&&getenv("DRTC_FAKE_STEAM")&&
       getenv("DRTC_TEST_REJECT_RELOAD")&&peers[0].session.phase==drnet::Phase::Ready){
        log_line("test: rejecting valid joined reload");
        ready=false;
    }
#endif
    if(ready)bind_online_vm();
    else if(game_mode)disable_incomplete_vm(true);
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
    if(script_boot_failed)return 0;
#ifdef DRTC_ROAD_BENCH
    if(register_vm&&vm_tracing()){
        if(!started)snprintf(save_dir,sizeof(save_dir),"%s",save);
        vm_stage(started?"register":"initial");
    }
#endif
    if(register_vm&&!online_scripts_ready()){
        if(!started)snprintf(save_dir,sizeof(save_dir),"%s",save);
        disable_incomplete_vm(started);
        return 0;
    }
    if(register_vm)dr_install_mouse(game,getenv("APPDATA"));
    if(started){
        if(register_vm&&!FN(0x4252c0,void*,void*,const char*)((void*)0xa3fb20,"dr-online-status-native")){
            bind_online_vm();
        }
        if(register_vm)finish_vm_binding();
        return available;
    }
    main_thread=GetCurrentThreadId();
    snprintf(game_dir,sizeof(game_dir),"%s",game);snprintf(save_dir,sizeof(save_dir),"%s",save);
    const char *installed=getenv("DRTC_ONLINE_CONFIG");
    if(installed&&*installed)snprintf(config_dir,sizeof(config_dir),"%s",installed);
    else snprintf(config_dir,sizeof(config_dir),"%s\\..\\config",game_dir);
    if(register_vm && snprintf(presentation_path,sizeof(presentation_path),"%s\\online-presentation.ini",save_dir)<int(sizeof(presentation_path))){
        teamui::init();
        ping_enabled=GetPrivateProfileIntA("Presentation","PingIndicator",1,presentation_path)!=0;
        local_console.enabled=GetPrivateProfileIntA("Presentation","Console",0,presentation_path)==1;
    }else presentation_path[0]=0;
    snprintf(config_path,sizeof(config_path),"%s\\access.ini",config_dir);
    // Opt in only for this game process. Never turn DEP off or alter machine policy.
    if(register_vm&&GetPrivateProfileIntA("Security","EnableDEP",0,config_path)==1){
        DWORD flags=0;BOOL locked=FALSE;
        if(!GetProcessDEPPolicy(GetCurrentProcess(),&flags,&locked)||!(flags&PROCESS_DEP_ENABLE))
            SetProcessDEPPolicy(PROCESS_DEP_ENABLE);
        const bool enabled=GetProcessDEPPolicy(GetCurrentProcess(),&flags,&locked)&&(flags&PROCESS_DEP_ENABLE);
        log_line(enabled?"Process DEP enabled.":"Process DEP unavailable. Check Windows policy.");
    }
    mission::prediction_enabled=GetPrivateProfileIntA("Presentation","PredictGuestWalking",1,config_path)!=0;
    mission::remote_interp_enabled=GetPrivateProfileIntA("Presentation","InterpolateRemote",1,config_path)!=0;
    mission::movement_hz=unsigned(std::clamp<int>(GetPrivateProfileIntA("Presentation","MovementHz",60,config_path),20,60));
    mission::scene_hz=unsigned(std::clamp<int>(GetPrivateProfileIntA("Presentation","SceneHz",20,config_path),10,20));
    started=true;game_mode=register_vm!=0;load_access();
    if(load_fingerprint()&&load_content_catalog(game_dir)){
        available=init_steam();
    }
    else set_status("Launch from the Online Mod folder to verify the installed mod pack and cosmetics.");
    clear_party();if(available&&game_mode)register_invites();
    if(game_mode)update::begin();
    if(game_mode){
        console_ready=install_console_view();
        testshot::install();
        if(!mission_install())log_line("Mission adapter unavailable for this executable.");
        if(!install_online_boot_hook())log_line("Online VM startup hook unavailable.");
        bind_online_vm();
        finish_vm_binding();
    }
    report();
    return available;
}
// The native back button is not enabled yet while the text is typing.
// Let the game execute the same first choice and its normal return handler.
static bool upgrade_back_key(){
    using namespace eventvote;
    if(!modal()||vote_showing()||displayed||resolving||administrative||num(0x17a0)||
       (party_active&&lobby_id&&!local_menu&&(in_shared_run||town_session)))return false;
    const char *base=(const char*)data();
    if(!drvote::upgrade_exit(base+0x1404,base+0x5c,num(0x13fc)))return false;
    num(0x13e8)=num(0x13ec);
    num(0x179c)=num(0x17a4)=0;
    num(0x17a0)=1;
#ifdef DRTC_ROAD_BENCH
    if(getenv("DRTC_FAKE_STEAM"))log_line("test: upgrade back");
#endif
    return true;
}
extern "C" __declspec(dllexport) int __cdecl dr_online_key(uint8_t *event){
    // The game bridge may still forward input after a failed initial
    // registration or reload. Do not call console or menu words then.
    if(script_boot_failed||!started||!game_mode)return 0;
    uint32_t type,scan;
    memcpy(&type,event,4);memcpy(&scan,event+16,4);
    // Tests only: two windows on one PC trade focus; the game pauses the road on focus loss. Hide that.
    if(static const bool bench=getenv("DRTC_TEST_HOST")||getenv("DRTC_TEST_GUEST_WALK")||getenv("DRTC_QA_ROAD_AUTOPICK");bench&&type==0x200&&(event[12]==13||event[12]==11)){
        static int n;if(n++<3)log_line("bench: hid a focus-lost window event");return 1;}
    if(type==0x300&&!event[13]&&scan==66){net_debug_overlay=!net_debug_overlay;return 1;}
    if(console_ready && local_console.toggle_key(type,scan,event[13]!=0)){
        if(console_captures())close_local_console();
        else if(!hold_since){local_console.release=true;dr_clear_mouse_buttons();FN(0x475120,void,void)();}
        return 1;
    }
    if(console_captures())return 0; // The native console owns text, editing and escape.
    if(hold_since){
        if(!resume_countdown.active()&&type==0x300&&!event[13]&&scan==41)skip_wait=true;
        if(type>=0x300&&type<=0x6ff)return 1;
    }
    if(journal::input(type,scan,event))return 1;
    if(((type==0x300&&scan==41)||(type==0x401&&event[16]==3)||(type==0x651&&event[12]==6))&&shared_drag::back())return 1;
    int16_t axis=0;
    memcpy(&axis,event+16,sizeof(axis));
    const bool menu=type==0x300&&!mission::local_weapon_control()&&!mission::replica_control();
    menu_focus.input(type,scan,event[12],type==0x602?event[13]:axis,menu?state():0,menu);
    if(type>=0x200&&type<=0x403)
        dr_mouse_event(event,mission::replica_control(),mission::local_weapon_control());
    if(type==0x400||type==0x401||type==0x402){
        memcpy(&lobby_mouse_x,event+20,4);memcpy(&lobby_mouse_y,event+24,4);
    }
    if(road_order::input(type,scan,event))return 1;
    if(((type==0x300&&!event[13]&&(scan==41||scan==44))||(type==0x651&&event[12]==6))&&road_pause_key())return 1;
    if(type==0x651&&event[12]==6&&(npcdlg::escape_key()||upgrade_back_key()))return 1;
    if(type==0x651&&event[12]==6&&mission::panel::key(41))return 1;
    if(type!=0x300||event[13])return 0;
    if(scan==41&&(npcdlg::escape_key()||upgrade_back_key()))return 1;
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
    relaunch::forget();
    started=false;
#ifdef DRTC_ROAD_BENCH
    if(test_fault_handler){
        RemoveVectoredExceptionHandler(test_fault_handler);
        test_fault_handler=nullptr;
    }
#endif
    // The game bridge registers this callback with atexit. UVULA has already
    // destroyed its Forth dictionary and may have shut down Steam. In-game
    // leave() restores native menus, so it is only valid during play.
    if(!game_mode&&available)leave();
    report();
}
#ifdef DRTC_PROBE
// Exercise Steam's real transport while compiling test instrumentation only in the dedicated QA probe.
#ifdef DRTC_STEAM_TRANSPORT_QA
#define DRTC_MISSION_QA 1
#endif
#if defined(DRTC_STEAM_TRANSPORT_QA) || defined(DRTC_ROAD_BENCH)
#include "../../tests/steam_lobby_loopback.h"
#endif
#ifdef DRTC_STEAM_TRANSPORT_QA
#include "../../tests/light_queue_qa.h"
#undef DRTC_MISSION_QA
#endif
#include "cloud_storage.h"
int main(int argc,char **argv){
    char game[MAX_PATH];GetCurrentDirectoryA(sizeof(game),game);
    char save[MAX_PATH];const char *config=getenv("DRTC_ONLINE_CONFIG");
    if(config)snprintf(save,sizeof(save),"%s\\..\\reports",config);
    else snprintf(save,sizeof(save),"%s\\..\\reports",game);
#ifdef DRTC_STEAM_TRANSPORT_QA
    if(argc==2&&!strcmp(argv[1],"--light-queue"))snprintf(save,sizeof(save),"%s",game);
#endif
    api=LoadLibraryA("steam_api.dll");
    if(!api){fprintf(stderr,"Steam API DLL unavailable\n");return 2;}
    auto init=resolve<bool(__cdecl*)()>(api,"SteamAPI_Init");
    auto shutdown=resolve<void(__cdecl*)()>(api,"SteamAPI_Shutdown");
    if(!init||!init()){snprintf(save_dir,sizeof(save_dir),"%s",save);set_status("SteamAPI_Init failed in the standalone probe.");report();return 3;}
    if(argc>=2&&!strncmp(argv[1],"--cloud-",8)){
        int result=cloud_storage(argc,argv);if(shutdown)shutdown();return result;
    }
    int ok=dr_online_start(game,save,false);
#ifdef DRTC_STEAM_TRANSPORT_QA
    if(argc==2&&!strcmp(argv[1],"--light-queue")){
        bool passed=ok&&light_queue_probe();
        dr_online_stop();if(shutdown)shutdown();return passed?0:5;
    }
#endif
#if defined(DRTC_STEAM_TRANSPORT_QA) || defined(DRTC_ROAD_BENCH)
    bool host_test=argc>1&&!strcmp(argv[1],"--host-test");
    bool net_sim_test=argc>1&&!strcmp(argv[1],"--net-sim-test");
    if(argc>1&&!strcmp(argv[1],"--net-sim-test-bench-traffic")){net_sim_test=true;probe_bench_traffic=true;}
    if(net_sim_test&&ok){
        bool sim_ok=test_network_conditions_and_flood();
        dr_online_stop();if(shutdown)shutdown();return sim_ok?0:5;
    }
#else
    constexpr bool host_test=false;
    if(argc>1&&strcmp(argv[1],"--probe")){dr_online_stop();if(shutdown)shutdown();return 2;}
#endif
    if(ok){for(int i=0;i<1000;i++){dr_online_tick();if(host_test&&!lobby_id&&!pending_call&&i%25==0&&auth_status==k_ESteamNetworkingAvailability_Current&&relay_status==k_ESteamNetworkingAvailability_Current)command=1;
        if(host_test&&private_listener_created)break;Sleep(20);}}
    bool passed=ok&&auth_status==k_ESteamNetworkingAvailability_Current&&relay_status==k_ESteamNetworkingAvailability_Current&&(!host_test||(private_listener_created&&lobby_id&&p_SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit(matchmaking,lobby_id)>=4));
#if defined(DRTC_STEAM_TRANSPORT_QA) || defined(DRTC_ROAD_BENCH)
    if(host_test&&passed){
        bool local=test_local_party();
        char file[MAX_PATH];snprintf(file,sizeof(file),"%s\\steam-lobby-test.json",save_dir);
        if(FILE *f=fopen(file,"w")){fprintf(f,"{\"four_steam_lobby_seats\":true,\"three_local_connections\":%s,\"external_peer_tested\":false}\n",local?"true":"false");fclose(f);}
        passed=local;
    }
#endif
    dr_online_stop();if(shutdown)shutdown();return passed?0:4;
}
#endif
