// TEST ONLY. A stand-in steam_api.dll that lets two to four copies of the game on one PC play online
// together, each as a different fake Steam user. Install it only in test copies: the real DLL is
// renamed steam_api_real.dll beside it, and every export this file doesn't define is forwarded there.
//
// DRTC_FAKE_STEAM=<1..4> picks this copy's tester number. Without it, every function forwards to the
// real Steam DLL, so the stand-in changes nothing.
//
// Faked: the user's identity and name, friends (the other testers), private lobbies (a table in shared
// memory, Local\DRTC_FAKE_STEAM), lobby invites (GameLobbyJoinRequested_t, delivered by RunCallbacks),
// API call results, and ISteamNetworkingSockets / ISteamNetworkingUtils (P2P connections carried over
// UDP on 127.0.0.1, port 47700 + tester).
#include <winsock2.h>
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <chrono>
#include <deque>
#include <map>
#include <string>
#include <vector>
#include "steam_api_common.h"
#include "isteammatchmaking.h"
#include "isteamfriends.h"
#include "isteamnetworkingsockets.h"
#include "isteamnetworkingutils.h"
#include "stubs.inc"

extern "C" void fake_run_callback(void *callback, void *event); // fake_invite.cpp (MSVC ABI)

// ------------------------------------------------------------------ the real DLL and the switch
static HMODULE real_dll() { static HMODULE h = LoadLibraryA("steam_api_real.dll"); return h; }
template <class F> static F real(const char *name) { return (F)(void *)GetProcAddress(real_dll(), name); }
static int tester() {
    static int n = -1;
    if (n < 0) { const char *v = getenv("DRTC_FAKE_STEAM"); n = v ? atoi(v) : 0; if (n < 1 || n > 4) n = 0; }
    return n;
}
static bool fake() { return tester() != 0; }
static uint64_t id_of(int n) { return CSteamID(900000 + n, k_EUniversePublic, k_EAccountTypeIndividual).ConvertToUint64(); }
static int tester_of(uint64_t id) { for (int n = 1; n <= 4; n++) if (id_of(n) == id) return n; return 0; }
static uint64_t self() { return id_of(tester()); }
static void flog(const char *fmt, ...) {
    char path[MAX_PATH]; snprintf(path, sizeof(path), "fake_steam_%d.log", tester());
    FILE *f = fopen(path, "a"); if (!f) return;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc('\n', f); fclose(f);
}

// ------------------------------------------------------------------ shared lobby table
constexpr int Keys = 16;
struct Lobby { uint64_t id, owner; uint64_t members[4]; int count, type, joinable; char keys[Keys][32], values[Keys][160]; uint64_t data_of[4]; char member_code[4][16]; };
struct Shared {
    uint32_t magic; uint32_t next_lobby;
    Lobby lobbies[4];
    struct { uint64_t lobby, from; uint32_t seq; } invites[5];
    uint64_t seen[5];     // last heartbeat (GetTickCount64) per tester
    uint64_t in_lobby[5]; // the lobby each tester is in
};
static Shared *shared() {
    static Shared *s;
    if (s) return s;
    HANDLE m = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), "Local\\DRTC_FAKE_STEAM_v2");
    s = (Shared *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    return s;
}
struct Lock {
    static HANDLE mutex() { static HANDLE h = CreateMutexA(nullptr, FALSE, "Local\\DRTC_FAKE_STEAM_LOCK"); return h; }
    Lock() { WaitForSingleObject(mutex(), INFINITE); }
    ~Lock() { ReleaseMutex(mutex()); }
};
static Lobby *find_lobby(uint64_t id) { for (auto &l : shared()->lobbies) if (l.id && l.id == id) return &l; return nullptr; }

// ------------------------------------------------------------------ API call results
struct Result { std::vector<uint8_t> data; int callback; };
static std::map<SteamAPICall_t, Result> results;
static SteamAPICall_t next_call = 1;
template <class T> static SteamAPICall_t complete(const T &value) {
    SteamAPICall_t call = (uint64_t(tester()) << 32) | next_call++;
    results[call] = Result{std::vector<uint8_t>((const uint8_t *)&value, (const uint8_t *)&value + sizeof(T)), T::k_iCallback};
    return call;
}

// ------------------------------------------------------------------ flat API: user and friends
extern "C" {
uint64_t fake_GetSteamID(void *self_) { return fake() ? self() : real<uint64_t (*)(void *)>("SteamAPI_ISteamUser_GetSteamID")(self_); }
bool fake_BLoggedOn(void *self_) { return fake() ? true : real<bool (*)(void *)>("SteamAPI_ISteamUser_BLoggedOn")(self_); }
const char *fake_GetPersonaName(void *self_) {
    if (!fake()) return real<const char *(*)(void *)>("SteamAPI_ISteamFriends_GetPersonaName")(self_);
    static char name[32]; snprintf(name, sizeof(name), "Tester %d", tester()); return name;
}
int fake_GetFriendCount(void *self_, int flags) { return fake() ? 3 : real<int (*)(void *, int)>("SteamAPI_ISteamFriends_GetFriendCount")(self_, flags); }
uint64_t fake_GetFriendByIndex(void *self_, int i, int flags) {
    if (!fake()) return real<uint64_t (*)(void *, int, int)>("SteamAPI_ISteamFriends_GetFriendByIndex")(self_, i, flags);
    int k = 0; for (int n = 1; n <= 4; n++) if (n != tester() && k++ == i) return id_of(n);
    return 0;
}
const char *fake_GetFriendPersonaName(void *self_, uint64_t id) {
    if (!fake()) return real<const char *(*)(void *, uint64_t)>("SteamAPI_ISteamFriends_GetFriendPersonaName")(self_, id);
    static char names[4][32]; static int at; char *s = names[at++ % 4];
    int n = tester_of(id); if (n) snprintf(s, 32, "Tester %d", n); else snprintf(s, 32, "[unknown]");
    return s;
}
int fake_GetFriendRelationship(void *self_, uint64_t id) {
    if (!fake()) return real<int (*)(void *, uint64_t)>("SteamAPI_ISteamFriends_GetFriendRelationship")(self_, id);
    return tester_of(id) && tester_of(id) != tester() ? k_EFriendRelationshipFriend : k_EFriendRelationshipNone;
}
bool fake_GetFriendGamePlayed(void *self_, uint64_t id, FriendGameInfo_t *info) {
    if (!fake()) return real<bool (*)(void *, uint64_t, FriendGameInfo_t *)>("SteamAPI_ISteamFriends_GetFriendGamePlayed")(self_, id, info);
    int n = tester_of(id); if (!n || !info) return false;
    Lock lock; auto *s = shared();
    if (!s->seen[n] || GetTickCount64() - s->seen[n] > 5000) return false;
    memset(info, 0, sizeof(*info));
    info->m_gameID = CGameID(252610);
    info->m_steamIDLobby = CSteamID(s->in_lobby[n]);
    return true;
}

// ------------------------------------------------------------------ flat API: lobbies
SteamAPICall_t fake_CreateLobby(void *self_, int type, int max) {
    if (!fake()) return real<SteamAPICall_t (*)(void *, int, int)>("SteamAPI_ISteamMatchmaking_CreateLobby")(self_, type, max);
    Lock lock; auto *s = shared();
    LobbyCreated_t r{}; r.m_eResult = k_EResultFail;
    for (auto &l : s->lobbies) if (!l.id) {
        memset(&l, 0, sizeof(l));
        l.id = CSteamID(5000 + ++s->next_lobby, k_EChatInstanceFlagLobby, k_EUniversePublic, k_EAccountTypeChat).ConvertToUint64();
        l.owner = self(); l.members[0] = self(); l.count = 1; l.type = type; l.joinable = 1;
        s->in_lobby[tester()] = l.id;
        r.m_eResult = k_EResultOK; r.m_ulSteamIDLobby = l.id;
        flog("created lobby %llu (type %d)", (unsigned long long)l.id, type);
        break;
    }
    return complete(r);
}
SteamAPICall_t fake_JoinLobby(void *self_, uint64_t lobby) {
    if (!fake()) return real<SteamAPICall_t (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_JoinLobby")(self_, lobby);
    Lock lock; auto *l = find_lobby(lobby);
    LobbyEnter_t r{}; r.m_ulSteamIDLobby = lobby; r.m_EChatRoomEnterResponse = k_EChatRoomEnterResponseDoesntExist;
    if (l) {
        bool in = false; for (int i = 0; i < l->count; i++) in |= l->members[i] == self();
        if (!in && (l->count >= 4 || !l->joinable)) r.m_EChatRoomEnterResponse = k_EChatRoomEnterResponseFull;
        else {
            if (!in) l->members[l->count++] = self();
            shared()->in_lobby[tester()] = lobby;
            r.m_EChatRoomEnterResponse = k_EChatRoomEnterResponseSuccess;
        }
    }
    flog("join lobby %llu: response %d", (unsigned long long)lobby, (int)r.m_EChatRoomEnterResponse);
    return complete(r);
}
void fake_LeaveLobby(void *self_, uint64_t lobby) {
    if (!fake()) { real<void (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_LeaveLobby")(self_, lobby); return; }
    Lock lock; auto *l = find_lobby(lobby); if (!l) return;
    int k = 0; for (int i = 0; i < l->count; i++) if (l->members[i] != self()) l->members[k++] = l->members[i];
    l->count = k; shared()->in_lobby[tester()] = 0;
    if (!l->count) memset(l, 0, sizeof(*l));
    else if (l->owner == self()) l->owner = l->members[0];
    flog("left lobby %llu", (unsigned long long)lobby);
}
uint64_t fake_GetLobbyOwner(void *self_, uint64_t lobby) {
    if (!fake()) return real<uint64_t (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_GetLobbyOwner")(self_, lobby);
    Lock lock; auto *l = find_lobby(lobby); return l ? l->owner : 0;
}
int fake_GetNumLobbyMembers(void *self_, uint64_t lobby) {
    if (!fake()) return real<int (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_GetNumLobbyMembers")(self_, lobby);
    Lock lock; auto *l = find_lobby(lobby); return l ? l->count : 0;
}
uint64_t fake_GetLobbyMemberByIndex(void *self_, uint64_t lobby, int i) {
    if (!fake()) return real<uint64_t (*)(void *, uint64_t, int)>("SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex")(self_, lobby, i);
    Lock lock; auto *l = find_lobby(lobby); return l && i >= 0 && i < l->count ? l->members[i] : 0;
}
int fake_GetLobbyMemberLimit(void *self_, uint64_t lobby) {
    if (!fake()) return real<int (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit")(self_, lobby);
    return 4;
}
bool fake_RequestLobbyData(void *self_, uint64_t lobby) {
    if (!fake()) return real<bool (*)(void *, uint64_t)>("SteamAPI_ISteamMatchmaking_RequestLobbyData")(self_, lobby);
    return true;
}
bool fake_SetLobbyData(void *self_, uint64_t lobby, const char *key, const char *value) {
    if (!fake()) return real<bool (*)(void *, uint64_t, const char *, const char *)>("SteamAPI_ISteamMatchmaking_SetLobbyData")(self_, lobby, key, value);
    Lock lock; auto *l = find_lobby(lobby);
    if (!l || l->owner != self() || !key || !value || strlen(key) >= 32 || strlen(value) >= 160) return false;
    int free_slot = -1;
    for (int i = 0; i < Keys; i++) {
        if (!strcmp(l->keys[i], key)) { strcpy(l->values[i], value); return true; }
        if (!l->keys[i][0] && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) return false;
    strcpy(l->keys[free_slot], key); strcpy(l->values[free_slot], value);
    return true;
}
const char *fake_GetLobbyData(void *self_, uint64_t lobby, const char *key) {
    if (!fake()) return real<const char *(*)(void *, uint64_t, const char *)>("SteamAPI_ISteamMatchmaking_GetLobbyData")(self_, lobby, key);
    static char ring[16][160]; static int at; char *out = ring[at++ % 16]; out[0] = 0;
    Lock lock; auto *l = find_lobby(lobby);
    if (l && key) for (int i = 0; i < Keys; i++) if (!strcmp(l->keys[i], key)) { strcpy(out, l->values[i]); break; }
    return out;
}
bool fake_SetLobbyType(void *self_, uint64_t lobby, int type) {
    if (!fake()) return real<bool (*)(void *, uint64_t, int)>("SteamAPI_ISteamMatchmaking_SetLobbyType")(self_, lobby, type);
    Lock lock; auto *l = find_lobby(lobby); if (!l || l->owner != self()) return false; l->type = type; return true;
}
bool fake_SetLobbyJoinable(void *self_, uint64_t lobby, bool on) {
    if (!fake()) return real<bool (*)(void *, uint64_t, bool)>("SteamAPI_ISteamMatchmaking_SetLobbyJoinable")(self_, lobby, on);
    Lock lock; auto *l = find_lobby(lobby); if (!l || l->owner != self()) return false; l->joinable = on; return true;
}
bool fake_InviteUserToLobby(void *self_, uint64_t lobby, uint64_t user) {
    if (!fake()) return real<bool (*)(void *, uint64_t, uint64_t)>("SteamAPI_ISteamMatchmaking_InviteUserToLobby")(self_, lobby, user);
    int n = tester_of(user); if (!n) return false;
    Lock lock; auto &inv = shared()->invites[n];
    inv.lobby = lobby; inv.from = self(); inv.seq++;
    flog("invited tester %d to lobby %llu", n, (unsigned long long)lobby);
    return true;
}

// member data (only "drt-code", the friend code's secret), the overlay invite dialog, the overlay switch
void fake_SetLobbyMemberData(void *self_, uint64_t lobby, const char *key, const char *value) {
    if (!fake()) { real<void (*)(void *, uint64_t, const char *, const char *)>("SteamAPI_ISteamMatchmaking_SetLobbyMemberData")(self_, lobby, key, value); return; }
    if (!key || strcmp(key, "drt-code") || !value || strlen(value) >= 16) return;
    Lock lock; auto *l = find_lobby(lobby); if (!l) return;
    for (int i = 0; i < 4; i++) if (l->data_of[i] == self() || !l->data_of[i]) { l->data_of[i] = self(); strcpy(l->member_code[i], value); return; }
}
const char *fake_GetLobbyMemberData(void *self_, uint64_t lobby, uint64_t user, const char *key) {
    if (!fake()) return real<const char *(*)(void *, uint64_t, uint64_t, const char *)>("SteamAPI_ISteamMatchmaking_GetLobbyMemberData")(self_, lobby, user, key);
    static char ring[8][16]; static int at; char *out = ring[at++ % 8]; out[0] = 0;
    Lock lock; auto *l = find_lobby(lobby);
    if (l && key && !strcmp(key, "drt-code")) for (int i = 0; i < 4; i++) if (l->data_of[i] == user) strcpy(out, l->member_code[i]);
    return out;
}
bool fake_IsOverlayEnabled(void *self_) { return fake() ? true : real<bool (*)(void *)>("SteamAPI_ISteamUtils_IsOverlayEnabled")(self_); }
void fake_ActivateGameOverlayInviteDialog(void *self_, uint64_t lobby) {
    if (!fake()) { real<void (*)(void *, uint64_t)>("SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog")(self_, lobby); return; }
    // (the tester "picks" every other tester in the overlay)
    Lock lock;
    for (int n = 1; n <= 4; n++) if (n != tester()) { auto &inv = shared()->invites[n]; inv.lobby = lobby; inv.from = self(); inv.seq++; }
    flog("overlay invite dialog: invited every other tester to lobby %llu", (unsigned long long)lobby);
}

// ------------------------------------------------------------------ flat API: call results, callbacks
bool fake_IsAPICallCompleted(void *self_, SteamAPICall_t call, bool *failed) {
    if (!fake() || !results.count(call)) return real<bool (*)(void *, SteamAPICall_t, bool *)>("SteamAPI_ISteamUtils_IsAPICallCompleted")(self_, call, failed);
    if (failed) *failed = false;
    return true;
}
bool fake_GetAPICallResult(void *self_, SteamAPICall_t call, void *out, int size, int callback, bool *failed) {
    if (!fake() || !results.count(call)) return real<bool (*)(void *, SteamAPICall_t, void *, int, int, bool *)>("SteamAPI_ISteamUtils_GetAPICallResult")(self_, call, out, size, callback, failed);
    auto &r = results[call];
    bool ok = r.callback == callback && size_t(size) == r.data.size();
    if (ok) memcpy(out, r.data.data(), r.data.size());
    if (failed) *failed = !ok;
    results.erase(call);
    return ok;
}
static void *invite_callback;
void fake_RegisterCallback(void *callback, int id) {
    real<void (*)(void *, int)>("SteamAPI_RegisterCallback")(callback, id);
    if (id == GameLobbyJoinRequested_t::k_iCallback) invite_callback = callback;
}
void fake_UnregisterCallback(void *callback) {
    real<void (*)(void *)>("SteamAPI_UnregisterCallback")(callback);
    if (callback == invite_callback) invite_callback = nullptr;
}
static void fake_sockets_pump();
void fake_RunCallbacks() {
    real<void (*)()>("SteamAPI_RunCallbacks")();
    if (!fake()) return;
    uint64_t lobby = 0, from = 0;
    {
        Lock lock; auto *s = shared();
        s->seen[tester()] = GetTickCount64();
        static uint32_t handled;
        auto &inv = s->invites[tester()];
        if (inv.seq != handled) { handled = inv.seq; lobby = inv.lobby; from = inv.from; }
    }
    if (lobby && invite_callback) {
        GameLobbyJoinRequested_t e{}; e.m_steamIDLobby = CSteamID(lobby); e.m_steamIDFriend = CSteamID(from);
        flog("invite from tester %d to lobby %llu", tester_of(from), (unsigned long long)lobby);
        fake_run_callback(invite_callback, &e);
    }
    fake_sockets_pump();
}
}

// ------------------------------------------------------------------ ISteamNetworkingSockets over UDP
// The opt-in simulator uses a distinct loopback data tag. Mixing DLLs
// cannot deliver a timestamp as if it were part of the game payload.
#ifdef DRTC_FAKE_SEND_CLOCK
constexpr uint8_t Data = 5;
constexpr int StampBytes = 8;
#else
constexpr uint8_t Data = 3;
constexpr int StampBytes = 0;
#endif
enum : uint8_t { Connect = 1, Accept = 2, Close = 4 };
struct Conn {
    int remote = 0; uint32_t remote_handle = 0; ESteamNetworkingConnectionState state = k_ESteamNetworkingConnectionState_None;
    HSteamListenSocket listener = 0; FnSteamNetConnectionStatusChanged callback = nullptr; int end_reason = 0;
    std::deque<std::vector<uint8_t>> inbox;
    std::deque<uint64_t> arrived; // when each inbox message may be delivered (DRTC_FAKE_LAG_MS)
};
// A bad connection, for tests: DRTC_FAKE_LAG_MS delays every received message (plus up to DRTC_FAKE_JITTER_MS,
// order kept), DRTC_FAKE_LOSS_PCT drops that share of unreliable sends.
static int fake_env(const char *name){const char *v=getenv(name);return v?atoi(v):0;}
static uint64_t fake_now_us(){
#ifdef DRTC_FAKE_SEND_CLOCK
    // Same machine only. Include the time spent waiting in the OS queue
    // in the requested delay, then deliver on the first eligible poll.
    using namespace std::chrono;
    return uint64_t(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
#else
    return GetTickCount64()*1000;
#endif
}
static std::map<HSteamNetConnection, Conn> conns;
static std::deque<std::pair<HSteamNetConnection, ESteamNetworkingConnectionState>> events; // (connection, old state)
static HSteamNetConnection next_conn = 1;
static FnSteamNetConnectionStatusChanged listen_callback;
static SOCKET udp = INVALID_SOCKET;

static FnSteamNetConnectionStatusChanged callback_of(int n, const SteamNetworkingConfigValue_t *opts) {
    for (int i = 0; i < n; i++) if (opts[i].m_eValue == k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged) return (FnSteamNetConnectionStatusChanged)opts[i].m_val.m_ptr;
    return nullptr;
}
static sockaddr_in addr_of(int n) {
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(47700 + n); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); return a;
}
static void udp_open() {
    if (udp != INVALID_SOCKET) return;
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in a = addr_of(tester());
    if (bind(udp, (sockaddr *)&a, sizeof(a))) flog("can't bind udp port %d", 47700 + tester());
    u_long on = 1; ioctlsocket(udp, FIONBIO, &on);
    // Steam's reliable messages never drop: big buffers so a burst (a full scene) can't overflow locally
    int big = 32 << 20; setsockopt(udp, SOL_SOCKET, SO_RCVBUF, (const char *)&big, sizeof(big)); setsockopt(udp, SOL_SOCKET, SO_SNDBUF, (const char *)&big, sizeof(big));
}
static void udp_send(int to, uint8_t type, uint32_t from_handle, uint32_t to_handle, const void *body = nullptr, size_t size = 0) {
    udp_open();
    const int header = type == Data ? 10 + StampBytes : 10;
    std::vector<uint8_t> p(header + size);
    p[0] = type; p[1] = uint8_t(tester());
    memcpy(&p[2], &from_handle, 4); memcpy(&p[6], &to_handle, 4);
    if (size) memcpy(&p[header], body, size);
    sockaddr_in a = addr_of(to);
#ifdef DRTC_FAKE_SEND_CLOCK
    if (type == Data) {
        const uint64_t stamp = fake_now_us();
        memcpy(&p[10], &stamp, sizeof(stamp));
    }
#endif
    sendto(udp, (const char *)p.data(), int(p.size()), 0, (sockaddr *)&a, sizeof(a));
}
static void set_state(HSteamNetConnection h, ESteamNetworkingConnectionState s) {
    auto &c = conns[h]; auto old = c.state; c.state = s; events.push_back({h, old});
}
static void fake_sockets_pump() {
    if (!fake()) return;
    udp_open();
    char buf[2048 + StampBytes];
    for (;;) {
        int n = recv(udp, buf, sizeof(buf), 0);
        if (n < 10) break;
        uint8_t type = uint8_t(buf[0]); int from = uint8_t(buf[1]);
        uint32_t from_handle, to_handle; memcpy(&from_handle, buf + 2, 4); memcpy(&to_handle, buf + 6, 4);
        if (type == Connect) {
            if (!listen_callback) { udp_send(from, Close, 0, from_handle); continue; }
            HSteamNetConnection h = next_conn++;
            auto &c = conns[h]; c.remote = from; c.remote_handle = from_handle; c.listener = 1; c.callback = listen_callback;
            flog("connection %u from tester %d", h, from);
            set_state(h, k_ESteamNetworkingConnectionState_Connecting);
        } else if (conns.count(to_handle) && conns[to_handle].remote == from) {
            auto &c = conns[to_handle];
            if (type == Accept && c.state == k_ESteamNetworkingConnectionState_Connecting) { c.remote_handle = from_handle; set_state(to_handle, k_ESteamNetworkingConnectionState_Connected); }
            else if (type == Data && c.state == k_ESteamNetworkingConnectionState_Connected) {
                static const int lag = fake_env("DRTC_FAKE_LAG_MS"), jitter = fake_env("DRTC_FAKE_JITTER_MS");
                if (n < 10 + StampBytes) continue;
                const uint64_t polled = fake_now_us();
                uint64_t start = polled;
#ifdef DRTC_FAKE_SEND_CLOCK
                memcpy(&start, buf + 10, sizeof(start));
                if (!start || start > polled) continue;
                static bool logged;
                if (!logged) { logged = true; flog("simulation clock: send-us"); }
#endif
                const uint64_t delay = uint64_t(lag > 0 ? lag : 0) + (jitter > 0 ? unsigned(rand()) % (unsigned(jitter) + 1u) : 0);
                uint64_t due = start + delay * 1000;
                if (!c.arrived.empty() && due < c.arrived.back()) due = c.arrived.back(); // in order
                c.inbox.emplace_back(buf + 10 + StampBytes, buf + n); c.arrived.push_back(due);
            }
            else if (type == Close && c.state != k_ESteamNetworkingConnectionState_ClosedByPeer) {
                if (n >= 14) memcpy(&c.end_reason, buf + 10, 4);
                set_state(to_handle, k_ESteamNetworkingConnectionState_ClosedByPeer);
            }
        }
    }
}
static void release_message(SteamNetworkingMessage_t *m) { free(m->m_pData); free(m); }

class FakeSockets final : public ISteamNetworkingSockets {
public:
    HSteamListenSocket CreateListenSocketP2P(int, int n, const SteamNetworkingConfigValue_t *opts) override {
        udp_open(); listen_callback = callback_of(n, opts); flog("listening"); return 1;
    }
    HSteamNetConnection ConnectP2P(const SteamNetworkingIdentity &who, int, int n, const SteamNetworkingConfigValue_t *opts) override {
        int remote = tester_of(who.GetSteamID64()); if (!remote) return 0;
        HSteamNetConnection h = next_conn++;
        auto &c = conns[h]; c.remote = remote; c.callback = callback_of(n, opts); c.state = k_ESteamNetworkingConnectionState_Connecting;
        udp_send(remote, Connect, h, 0);
        flog("connecting to tester %d (connection %u)", remote, h);
        return h;
    }
    EResult AcceptConnection(HSteamNetConnection h) override {
        if (!conns.count(h) || conns[h].state != k_ESteamNetworkingConnectionState_Connecting || !conns[h].listener) return k_EResultInvalidParam;
        udp_send(conns[h].remote, Accept, h, conns[h].remote_handle);
        set_state(h, k_ESteamNetworkingConnectionState_Connected);
        return k_EResultOK;
    }
    bool CloseConnection(HSteamNetConnection h, int reason, const char *, bool) override {
        if (!conns.count(h)) return false;
        auto &c = conns[h];
        if (c.state == k_ESteamNetworkingConnectionState_Connecting || c.state == k_ESteamNetworkingConnectionState_Connected) udp_send(c.remote, Close, h, c.remote_handle, &reason, 4);
        conns.erase(h);
        for (auto it = events.begin(); it != events.end();) it = it->first == h ? events.erase(it) : it + 1;
        return true;
    }
    bool CloseListenSocket(HSteamListenSocket) override { listen_callback = nullptr; return true; }
    EResult SendMessageToConnection(HSteamNetConnection h, const void *data, uint32 size, int flags, int64 *number) override {
        if (!conns.count(h) || conns[h].state != k_ESteamNetworkingConnectionState_Connected) return k_EResultNoConnection;
        static const int loss = fake_env("DRTC_FAKE_LOSS_PCT");
        if (loss > 0 && !(flags & k_nSteamNetworkingSend_Reliable) && rand() % 100 < loss) { if (number) *number = 0; return k_EResultOK; }
        udp_send(conns[h].remote, Data, h, conns[h].remote_handle, data, size);
        if (number) *number = 0;
        return k_EResultOK;
    }
    int ReceiveMessagesOnConnection(HSteamNetConnection h, SteamNetworkingMessage_t **out, int max) override {
        fake_sockets_pump();
        if (!conns.count(h)) return -1;
        auto &c = conns[h]; int n = 0;
        while (n < max && !c.inbox.empty() && (c.arrived.empty() || c.arrived.front() <= fake_now_us())) {
            auto &d = c.inbox.front();
            auto *m = (SteamNetworkingMessage_t *)calloc(1, sizeof(SteamNetworkingMessage_t));
            auto *bytes = (uint8_t *)malloc(d.size() ? d.size() : 1); memcpy(bytes, d.data(), d.size());
            m->m_pData = bytes; m->m_cbSize = int(d.size()); m->m_conn = h;
            m->m_identityPeer.SetSteamID64(id_of(c.remote));
            m->m_pfnRelease = release_message;
            out[n++] = m; c.inbox.pop_front(); if (!c.arrived.empty()) c.arrived.pop_front();
        }
        return n;
    }
    bool GetConnectionInfo(HSteamNetConnection h, SteamNetConnectionInfo_t *info) override {
        if (!conns.count(h) || !info) return false;
        auto &c = conns[h]; memset(info, 0, sizeof(*info));
        info->m_identityRemote.SetSteamID64(id_of(c.remote));
        info->m_hListenSocket = c.listener; info->m_eState = c.state; info->m_eEndReason = c.end_reason;
        return true;
    }
    // Lanes, batched sends and status (Steam's newer API): every lane is one ordered UDP stream here.
    EResult ConfigureConnectionLanes(HSteamNetConnection h, int, const int *, const uint16 *) override { return conns.count(h) ? k_EResultOK : k_EResultNoConnection; }
    EResult FlushMessagesOnConnection(HSteamNetConnection h) override { return conns.count(h) ? k_EResultOK : k_EResultNoConnection; }
    EResult GetConnectionRealTimeStatus(HSteamNetConnection h, SteamNetConnectionRealTimeStatus_t *s, int lanes, SteamNetConnectionRealTimeLaneStatus_t *l) override {
        if (!conns.count(h)) return k_EResultNoConnection;
        if (s) { memset(s, 0, sizeof(*s)); s->m_eState = conns[h].state; s->m_nPing = 1; s->m_flConnectionQualityLocal = s->m_flConnectionQualityRemote = 1; }
        if (l && lanes > 0) memset(l, 0, sizeof(*l) * lanes);
        return k_EResultOK;
    }
    void SendMessages(int n, SteamNetworkingMessage_t **msgs, int64 *results, bool) override {
        for (int i = 0; i < n; i++) {
            auto *m = msgs[i];
            EResult r = SendMessageToConnection(m->m_conn, m->m_pData, uint32(m->m_cbSize), m->m_nFlags, nullptr);
            if (results) results[i] = r == k_EResultOK ? 1 : -int64(r);
            m->Release();
        }
    }
    bool GetIdentity(SteamNetworkingIdentity *who) override { if (who) who->SetSteamID64(self()); return true; }
    ESteamNetworkingAvailability InitAuthentication() override { return k_ESteamNetworkingAvailability_Current; }
    ESteamNetworkingAvailability GetAuthenticationStatus(SteamNetAuthenticationStatus_t *details) override {
        if (details) { memset(details, 0, sizeof(*details)); details->m_eAvail = k_ESteamNetworkingAvailability_Current; }
        return k_ESteamNetworkingAvailability_Current;
    }
    void RunCallbacks() override {
        fake_sockets_pump();
        auto pending = std::move(events); events.clear();
        for (auto &e : pending) {
            if (!conns.count(e.first)) continue;
            auto cb = conns[e.first].callback; if (!cb) continue;
            SteamNetConnectionStatusChangedCallback_t s{};
            s.m_hConn = e.first; GetConnectionInfo(e.first, &s.m_info); s.m_eOldState = e.second;
            cb(&s);
        }
    }
    STUBS_ISteamNetworkingSockets
};
class FakeUtils final : public ISteamNetworkingUtils {
public:
    ESteamNetworkingAvailability GetRelayNetworkStatus(SteamRelayNetworkStatus_t *details) override {
        if (details) { memset(details, 0, sizeof(*details)); details->m_eAvail = k_ESteamNetworkingAvailability_Current; }
        return k_ESteamNetworkingAvailability_Current;
    }
    SteamNetworkingMessage_t *AllocateMessage(int size) override {
        auto *m = (SteamNetworkingMessage_t *)calloc(1, sizeof(SteamNetworkingMessage_t));
        m->m_pData = malloc(size > 0 ? size : 1); m->m_cbSize = size; m->m_pfnRelease = release_message;
        return m;
    }
    STUBS_ISteamNetworkingUtils
};
// Built in static storage and never destroyed (the SDK interfaces have no destructor definitions).
inline void *operator new(size_t, void *where, int) { return where; }
template <class T> static T *forever() { alignas(T) static unsigned char storage[sizeof(T)]; static T *p = new (storage, 0) T(); return p; }

extern "C" void *fake_GetISteamGenericInterface(void *client, int user, int pipe, const char *version) {
    if (fake() && version && !strncmp(version, "SteamNetworkingSockets", 22)) return forever<FakeSockets>();
    if (fake() && version && !strncmp(version, "SteamNetworkingUtils", 20)) return forever<FakeUtils>();
    return real<void *(*)(void *, int, int, const char *)>("SteamAPI_ISteamClient_GetISteamGenericInterface")(client, user, pipe, version);
}
