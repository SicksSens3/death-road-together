//! Steam, through the game's own steam_api.dll (Steamworks ~1.42: it has the flat C API). Under the
//! game's own app id: players show as playing Death Road to Canada, invites and "Join game" work, and
//! lobbies are only visible to the game's players. The old ISteamNetworking P2P calls carry the
//! inputs; Steam relays them when there is no direct route (no port forwarding).
//! All 32-bit cdecl; CSteamID passes and returns as u64.
use std::ffi::{c_char, c_void, CStr, CString};
use std::sync::OnceLock;

extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

pub struct Real {
    run_callbacks: unsafe extern "C" fn(),
    mm: isize, net: isize, friends: isize, user: isize, utils: isize,
    create_lobby: unsafe extern "C" fn(isize, i32, i32) -> u64,
    join_lobby: unsafe extern "C" fn(isize, u64) -> u64,
    leave_lobby: unsafe extern "C" fn(isize, u64),
    num_members: unsafe extern "C" fn(isize, u64) -> i32,
    member: unsafe extern "C" fn(isize, u64, i32) -> u64,
    set_data: unsafe extern "C" fn(isize, u64, *const c_char, *const c_char) -> u8,
    get_data: unsafe extern "C" fn(isize, u64, *const c_char) -> *const c_char,
    owner: unsafe extern "C" fn(isize, u64) -> u64,
    set_type: unsafe extern "C" fn(isize, u64, i32) -> u8,
    set_joinable: unsafe extern "C" fn(isize, u64, u8) -> u8,
    invite: unsafe extern "C" fn(isize, u64, u64) -> u8,
    call_done: unsafe extern "C" fn(isize, u64, *mut u8) -> u8,
    call_result: unsafe extern "C" fn(isize, u64, *mut c_void, i32, i32, *mut u8) -> u8,
    my_id: unsafe extern "C" fn(isize) -> u64,
    my_name: unsafe extern "C" fn(isize) -> *const c_char,
    friend_name: unsafe extern "C" fn(isize, u64) -> *const c_char,
    friend_count: unsafe extern "C" fn(isize, i32) -> i32,
    friend_at: unsafe extern "C" fn(isize, i32, i32) -> u64,
    friend_state: unsafe extern "C" fn(isize, u64) -> i32,
    rich_presence: unsafe extern "C" fn(isize, *const c_char, *const c_char) -> u8,
    overlay_invite: unsafe extern "C" fn(isize, u64),
    send: unsafe extern "C" fn(isize, u64, *const c_void, u32, i32, i32) -> u8,
    available: unsafe extern "C" fn(isize, *mut u32, i32) -> u8,
    read: unsafe extern "C" fn(isize, *mut c_void, u32, *mut u32, *mut u64, i32) -> u8,
    accept: unsafe extern "C" fn(isize, u64) -> u8,
}

static API: OnceLock<Option<Api>> = OnceLock::new();

/// Steam, started (SteamAPI_Init: the game's own init later finds it running), or the test stand-in
/// (fake_steam = n). None without Steam.
pub fn api() -> Option<&'static Api> {
    API.get_or_init(|| {
        if let Some(n) = crate::config::get("fake_steam").and_then(|v| v.trim().parse::<u64>().ok()) {
            return crate::fake_steam::Fake::new(n).map(|f| Api { real: None, fake: Some(f) });
        }
        unsafe { load() }.map(|r| Api { real: Some(r), fake: None })
    }).as_ref()
}

/// The Steam calls the lobby and the netcode use: real Steam, or the fake for local tests.
pub struct Api { real: Option<Real>, fake: Option<crate::fake_steam::Fake> }

macro_rules! either {
    ($self:ident, $f:ident => $fake:expr, $r:ident => $real:expr) => {
        match (&$self.fake, &$self.real) { (Some($f), _) => $fake, (_, Some($r)) => $real, _ => unreachable!() }
    };
}

impl Api {
    pub fn pump(&self) { either!(self, f => f.pump(), r => r.pump()) }
    pub fn me(&self) -> u64 { either!(self, f => f.me(), r => r.me()) }
    pub fn name(&self, id: u64) -> String { either!(self, f => f.name(id), r => r.name(id)) }
    pub fn create_lobby(&self, kind: i32, max: i32) -> u64 { either!(self, f => f.create_lobby(), r => r.create_lobby(kind, max)) }
    pub fn join_lobby(&self, lobby: u64) -> u64 { either!(self, f => f.join_lobby(lobby), r => r.join_lobby(lobby)) }
    pub fn leave_lobby(&self, lobby: u64) { either!(self, f => f.leave_lobby(lobby), r => r.leave_lobby(lobby)) }
    pub fn members(&self, lobby: u64) -> Vec<u64> { either!(self, f => f.members(lobby), r => r.members(lobby)) }
    pub fn owner(&self, lobby: u64) -> u64 { either!(self, f => f.owner(lobby), r => r.owner(lobby)) }
    pub fn set_data(&self, lobby: u64, k: &str, v: &str) -> bool { either!(self, f => f.set_data(lobby, k, v), r => r.set_data(lobby, k, v)) }
    pub fn data(&self, lobby: u64, k: &str) -> String { either!(self, f => f.data(lobby, k), r => r.data(lobby, k)) }
    pub fn set_type(&self, lobby: u64, kind: i32) { either!(self, _f => (), r => r.set_type(lobby, kind)) }
    pub fn set_joinable(&self, lobby: u64, on: bool) { either!(self, f => f.set_joinable(on), r => r.set_joinable(lobby, on)) }
    pub fn invite(&self, lobby: u64, friend: u64) -> bool { either!(self, _f => false, r => r.invite(lobby, friend)) }
    pub fn overlay_invite(&self, lobby: u64) { either!(self, _f => (), r => r.overlay_invite(lobby)) }
    pub fn rich_presence(&self, k: &str, v: &str) { either!(self, _f => (), r => r.rich_presence(k, v)) }
    pub fn online_friends(&self) -> Vec<(u64, String)> {
        // tests: the stand-in reports fake_friends = n friends
        let n: u64 = crate::config::get("fake_friends").and_then(|v| v.trim().parse().ok()).unwrap_or(0);
        either!(self, _f => (1..=n).map(|i| (i, format!("Test Friend {i:02}"))).collect(), r => r.online_friends())
    }
    pub fn result(&self, call: u64, size: usize, callback: i32) -> Option<Result<Vec<u8>, ()>> {
        either!(self, f => f.result(call), r => r.result(call, size, callback))
    }
    pub fn send(&self, to: u64, data: &[u8], reliable: bool) -> bool { either!(self, f => f.send(to, data), r => r.send(to, data, reliable)) }
    pub fn receive(&self) -> Option<(u64, Vec<u8>)> { either!(self, f => f.receive(), r => r.receive()) }
    pub fn accept(&self, user: u64) { either!(self, _f => (), r => r.accept(user)) }
}

unsafe fn load() -> Option<Real> {
    let dll = LoadLibraryA(c"steam_api.dll".as_ptr());
    if dll.is_null() { crate::log::line("steam: no steam_api.dll"); return None; }
    macro_rules! f { ($name:expr) => {{
        let p = GetProcAddress(dll, $name.as_ptr());
        if p.is_null() { crate::log::line(&format!("steam: missing {:?}", $name)); return None; }
        std::mem::transmute(p)
    }}}
    let init: unsafe extern "C" fn() -> u8 = f!(c"SteamAPI_Init");
    if init() == 0 { crate::log::line("steam: SteamAPI_Init failed (is Steam running?)"); return None; }
    // the interfaces, through ISteamClient with this SDK's versions (the plain SteamMatchmaking()-style
    // exports return nothing in this steam_api.dll)
    let client: unsafe extern "C" fn() -> isize = f!(c"SteamClient");
    let user_h: unsafe extern "C" fn() -> i32 = f!(c"SteamAPI_GetHSteamUser");
    let pipe_h: unsafe extern "C" fn() -> i32 = f!(c"SteamAPI_GetHSteamPipe");
    let (c, u, p) = (client(), user_h(), pipe_h());
    let get = |getter: &CStr, version: &CStr| -> isize {
        let g = GetProcAddress(dll, getter.as_ptr());
        if g.is_null() || c == 0 { return 0; }
        let g: unsafe extern "C" fn(isize, i32, i32, *const c_char) -> isize = std::mem::transmute(g);
        let i = g(c, u, p, version.as_ptr());
        if i == 0 { crate::log::line(&format!("steam: no {version:?}")); }
        i
    };
    let api = Real {
        run_callbacks: f!(c"SteamAPI_RunCallbacks"),
        mm: get(c"SteamAPI_ISteamClient_GetISteamMatchmaking", c"SteamMatchMaking009"),
        net: get(c"SteamAPI_ISteamClient_GetISteamNetworking", c"SteamNetworking005"),
        friends: get(c"SteamAPI_ISteamClient_GetISteamFriends", c"SteamFriends015"),
        user: get(c"SteamAPI_ISteamClient_GetISteamUser", c"SteamUser019"),
        utils: get_utils(dll, c, p),
        create_lobby: f!(c"SteamAPI_ISteamMatchmaking_CreateLobby"),
        join_lobby: f!(c"SteamAPI_ISteamMatchmaking_JoinLobby"),
        leave_lobby: f!(c"SteamAPI_ISteamMatchmaking_LeaveLobby"),
        num_members: f!(c"SteamAPI_ISteamMatchmaking_GetNumLobbyMembers"),
        member: f!(c"SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex"),
        set_data: f!(c"SteamAPI_ISteamMatchmaking_SetLobbyData"),
        get_data: f!(c"SteamAPI_ISteamMatchmaking_GetLobbyData"),
        owner: f!(c"SteamAPI_ISteamMatchmaking_GetLobbyOwner"),
        set_type: f!(c"SteamAPI_ISteamMatchmaking_SetLobbyType"),
        set_joinable: f!(c"SteamAPI_ISteamMatchmaking_SetLobbyJoinable"),
        invite: f!(c"SteamAPI_ISteamMatchmaking_InviteUserToLobby"),
        call_done: f!(c"SteamAPI_ISteamUtils_IsAPICallCompleted"),
        call_result: f!(c"SteamAPI_ISteamUtils_GetAPICallResult"),
        my_id: f!(c"SteamAPI_ISteamUser_GetSteamID"),
        my_name: f!(c"SteamAPI_ISteamFriends_GetPersonaName"),
        friend_name: f!(c"SteamAPI_ISteamFriends_GetFriendPersonaName"),
        friend_count: f!(c"SteamAPI_ISteamFriends_GetFriendCount"),
        friend_at: f!(c"SteamAPI_ISteamFriends_GetFriendByIndex"),
        friend_state: f!(c"SteamAPI_ISteamFriends_GetFriendPersonaState"),
        rich_presence: f!(c"SteamAPI_ISteamFriends_SetRichPresence"),
        overlay_invite: f!(c"SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog"),
        send: f!(c"SteamAPI_ISteamNetworking_SendP2PPacket"),
        available: f!(c"SteamAPI_ISteamNetworking_IsP2PPacketAvailable"),
        read: f!(c"SteamAPI_ISteamNetworking_ReadP2PPacket"),
        accept: f!(c"SteamAPI_ISteamNetworking_AcceptP2PSessionWithUser"),
    };
    if api.mm == 0 || api.net == 0 || api.friends == 0 || api.user == 0 || api.utils == 0 {
        crate::log::line("steam: an interface is missing"); return None;
    }
    let relay: unsafe extern "C" fn(isize, u8) -> u8 = f!(c"SteamAPI_ISteamNetworking_AllowP2PPacketRelay");
    relay(api.net, 1);
    crate::log::line(&format!("steam: up, I am {} ({})", api.name(api.me()), api.me()));
    Some(api)
}

/// ISteamUtils takes the pipe only.
unsafe fn get_utils(dll: *mut c_void, client: isize, pipe: i32) -> isize {
    let g = GetProcAddress(dll, c"SteamAPI_ISteamClient_GetISteamUtils".as_ptr());
    if g.is_null() || client == 0 { return 0; }
    let g: unsafe extern "C" fn(isize, i32, *const c_char) -> isize = std::mem::transmute(g);
    g(client, pipe, c"SteamUtils009".as_ptr())
}

unsafe fn text(p: *const c_char) -> String { if p.is_null() { String::new() } else { CStr::from_ptr(p).to_string_lossy().into_owned() } }
fn cs(s: &str) -> CString { CString::new(s.replace('\0', "")).unwrap() }

pub const LOBBY_FRIENDS: i32 = 1;
pub const LOBBY_PUBLIC: i32 = 2;

impl Real {
    pub fn pump(&self) { unsafe { (self.run_callbacks)() } }
    pub fn me(&self) -> u64 { unsafe { (self.my_id)(self.user) } }
    pub fn name(&self, id: u64) -> String {
        unsafe { if id == self.me() { text((self.my_name)(self.friends)) } else { text((self.friend_name)(self.friends, id)) } }
    }
    pub fn create_lobby(&self, kind: i32, max: i32) -> u64 { unsafe { (self.create_lobby)(self.mm, kind, max) } }
    pub fn join_lobby(&self, lobby: u64) -> u64 { unsafe { (self.join_lobby)(self.mm, lobby) } }
    pub fn leave_lobby(&self, lobby: u64) { unsafe { (self.leave_lobby)(self.mm, lobby) } }
    pub fn members(&self, lobby: u64) -> Vec<u64> {
        unsafe { (0..(self.num_members)(self.mm, lobby)).map(|i| (self.member)(self.mm, lobby, i)).collect() }
    }
    pub fn owner(&self, lobby: u64) -> u64 { unsafe { (self.owner)(self.mm, lobby) } }
    pub fn set_data(&self, lobby: u64, key: &str, value: &str) -> bool {
        unsafe { (self.set_data)(self.mm, lobby, cs(key).as_ptr(), cs(value).as_ptr()) != 0 }
    }
    pub fn data(&self, lobby: u64, key: &str) -> String { unsafe { text((self.get_data)(self.mm, lobby, cs(key).as_ptr())) } }
    pub fn set_type(&self, lobby: u64, kind: i32) { unsafe { (self.set_type)(self.mm, lobby, kind); } }
    pub fn set_joinable(&self, lobby: u64, on: bool) { unsafe { (self.set_joinable)(self.mm, lobby, on as u8); } }
    pub fn invite(&self, lobby: u64, friend: u64) -> bool { unsafe { (self.invite)(self.mm, lobby, friend) != 0 } }
    pub fn overlay_invite(&self, lobby: u64) { unsafe { (self.overlay_invite)(self.friends, lobby) } }
    pub fn rich_presence(&self, key: &str, value: &str) { unsafe { (self.rich_presence)(self.friends, cs(key).as_ptr(), cs(value).as_ptr()); } }
    /// Friends who are online (persona state not offline): (id, name).
    pub fn online_friends(&self) -> Vec<(u64, String)> {
        unsafe {
            let n = (self.friend_count)(self.friends, 4); // k_EFriendFlagImmediate
            let mut v: Vec<(u64, String)> = (0..n).map(|i| (self.friend_at)(self.friends, i, 4))
                .filter(|&id| (self.friend_state)(self.friends, id) != 0)
                .map(|id| (id, self.name(id))).collect();
            v.sort_by(|a, b| a.1.to_lowercase().cmp(&b.1.to_lowercase()));
            v
        }
    }
    /// An async call's result, once done: Some(Ok(bytes)) / Some(Err) / None while pending.
    pub fn result(&self, call: u64, size: usize, callback: i32) -> Option<Result<Vec<u8>, ()>> {
        unsafe {
            let mut failed = 0u8;
            if (self.call_done)(self.utils, call, &mut failed) == 0 { return None; }
            let mut buf = vec![0u8; size];
            let ok = (self.call_result)(self.utils, call, buf.as_mut_ptr() as *mut c_void, size as i32, callback, &mut failed);
            Some(if ok != 0 && failed == 0 { Ok(buf) } else { Err(()) })
        }
    }
    /// P2P: unreliable (0) for inputs, reliable (2) for anything that must arrive once.
    pub fn send(&self, to: u64, data: &[u8], reliable: bool) -> bool {
        unsafe { (self.send)(self.net, to, data.as_ptr() as *const c_void, data.len() as u32, if reliable { 2 } else { 0 }, 0) != 0 }
    }
    pub fn receive(&self) -> Option<(u64, Vec<u8>)> {
        unsafe {
            let mut size = 0u32;
            if (self.available)(self.net, &mut size, 0) == 0 { return None; }
            let mut buf = vec![0u8; size as usize];
            let mut got = 0u32;
            let mut from = 0u64;
            if (self.read)(self.net, buf.as_mut_ptr() as *mut c_void, size, &mut got, &mut from, 0) == 0 { return None; }
            buf.truncate(got as usize);
            Some((from, buf))
        }
    }
    pub fn accept(&self, user: u64) { unsafe { (self.accept)(self.net, user); } }
}
