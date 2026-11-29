//! The lobby, before the game boots (online = steam): see who's in, invite friends, start together.
//!
//! Laid out like the co-op menu we're copying: LEADER 1 / BUDDY 2-4 slots along the top, INVITE
//! FRIENDS and OPEN LOBBY under them, START GAME and the rest down the side. A Steam lobby under the
//! game's own app id: the lobby id doubles as the join code; "Join game" in the friends list and Steam
//! invites launch the game with +connect_lobby <id>, which joins directly.
//!
//! START (host): the host's save files (shared unlocks, stats, custom characters) go to everyone over
//! reliable P2P, then the lobby's "start" data lists the players in order. Every copy writes those
//! files to a session folder and the game reads its saves from there (getenv("APPDATA") answers with
//! it), so every copy boots identical, and nobody's own saves are written during co-op.
use crate::steam;
use std::ffi::{c_char, c_void, CStr, CString};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;
use std::time::{Duration, Instant};

pub struct Session { pub players: Vec<u64>, pub me: usize }

// the leader's, for everyone. settings_v5.data too: the game's settings change how it plays (a
// joiner with different settings split from the leader on frame 6); if the leader has none, nobody does
const SHARED_FILES: [&str; 4] = ["gstats.save", "cheevos.save", "custchars.save", "settings_v5.data"];

// ------------------------------------------------------------------ the screen (lobby_ui.rs)
use crate::lobby_ui::{self as ui, ID_COPY, ID_EXIT, ID_INVITE, ID_JOIN, ID_OFFLINE, ID_OPEN, ID_SEND, ID_START, ID_UPDATE};
extern "system" { fn GetCommandLineA() -> *const c_char; }

static STATUS: Mutex<String> = Mutex::new(String::new());
fn status(s: String) {
    crate::log::line(&format!("lobby: {s}"));
    let mut v = ui::view(); v.status = s.clone(); ui::set_view(v);
    *STATUS.lock().unwrap() = s;
}
fn is_host() -> bool { ui::view().host }

// ------------------------------------------------------------------ Steam invite while we're running
// GameLobbyJoinRequested_t (333): a fake CCallbackBase. MSVC lays the two Run overloads out in reverse:
// [Run(param, ioFailure, call), Run(param), GetCallbackSizeBytes].
static JOIN_REQUEST: Mutex<u64> = Mutex::new(0);
unsafe extern "thiscall" fn cb_run_result(_this: *mut c_void, p: *mut c_void, _io: u8, _call: u64) { cb_run(_this, p) }
unsafe extern "thiscall" fn cb_run(_this: *mut c_void, p: *mut c_void) {
    *JOIN_REQUEST.lock().unwrap() = std::ptr::read_unaligned(p as *const u64); // m_steamIDLobby
}
unsafe extern "thiscall" fn cb_size(_this: *mut c_void) -> i32 { 16 }
static mut VTABLE: [usize; 3] = [0; 3];
#[repr(C)] struct CallbackObj { vtable: *const usize, flags: u8, id: i32 }
static mut CALLBACK: CallbackObj = CallbackObj { vtable: std::ptr::null(), flags: 0, id: 333 };

unsafe fn register_join_callback() {
    let vt = std::ptr::addr_of_mut!(VTABLE) as *mut usize;
    *vt = cb_run_result as *const () as usize; *vt.add(1) = cb_run as *const () as usize; *vt.add(2) = cb_size as *const () as usize;
    let obj = std::ptr::addr_of_mut!(CALLBACK);
    (*obj).vtable = vt;
    extern "system" { fn LoadLibraryA(n: *const c_char) -> *mut c_void; fn GetProcAddress(m: *mut c_void, n: *const c_char) -> *mut c_void; }
    let f = GetProcAddress(LoadLibraryA(c"steam_api.dll".as_ptr()), c"SteamAPI_RegisterCallback".as_ptr());
    if !f.is_null() {
        let f: unsafe extern "C" fn(*mut c_void, i32) = std::mem::transmute(f);
        f(obj as *mut c_void, 333);
    }
}

// ------------------------------------------------------------------ the save files
fn own_save_dir() -> std::path::PathBuf {
    std::path::PathBuf::from(std::env::var("APPDATA").unwrap_or_default()).join(".madgarden").join("DR2C")
}

fn session_root() -> std::path::PathBuf { std::env::current_dir().unwrap_or_default().join("dr_together_session") }

/// Write the session folder: the host's shared files, our own settings.
fn write_session(files: &[(String, Vec<u8>)]) -> std::io::Result<()> {
    let dir = session_root().join(".madgarden").join("DR2C");
    let _ = std::fs::remove_dir_all(session_root());
    std::fs::create_dir_all(&dir)?;
    let own = own_save_dir();
    let _ = own; // (nothing of our own: every file comes from the leader, or isn't there for anyone)
    for (name, data) in files { std::fs::write(dir.join(name), data)?; }
    Ok(())
}

static SESSION_APPDATA: Mutex<Option<CString>> = Mutex::new(None);
static ORIG_GETENV: AtomicUsize = AtomicUsize::new(0);

unsafe extern "C" fn my_getenv(name: *const c_char) -> *const c_char {
    if !name.is_null() && CStr::from_ptr(name).to_bytes().eq_ignore_ascii_case(b"APPDATA") {
        if let Some(s) = SESSION_APPDATA.lock().unwrap().as_ref() { return s.as_ptr(); }
    }
    let f: unsafe extern "C" fn(*const c_char) -> *const c_char = std::mem::transmute(ORIG_GETENV.load(Ordering::Relaxed));
    f(name)
}

fn use_session_folder() {
    let root = session_root();
    *SESSION_APPDATA.lock().unwrap() = CString::new(root.to_string_lossy().as_bytes()).ok();
    unsafe {
        if let Some(o) = crate::iat::hook("msvcrt.dll", "getenv", my_getenv as *const () as usize) { ORIG_GETENV.store(o, Ordering::Relaxed); }
    }
    crate::log::line(&format!("lobby: the game's saves come from {} for this session", root.display()));
}

/// Personal unlocks: the leader's gstats.save, with every perk-* and trait-* value raised to the highest
/// any player has (what one of us unlocked, all of us can pick). Everything else (stats, gameplay and
/// map settings) stays the leader's. Lines look like: 1 gstats{ ' perk-pyro } <to
const NL: &str = "
";

pub fn merge_unlocks(leader: &str, others: &[String]) -> String {
    fn parse(line: &str) -> Option<(i64, &str)> {
        let (v, rest) = line.trim().split_once(' ')?;
        let name = rest.strip_prefix("gstats{ ' ")?.split_once(' ')?.0;
        Some((v.parse().ok()?, name))
    }
    let personal = |n: &str| n.starts_with("perk-") || n.starts_with("trait-");
    let mut best: std::collections::BTreeMap<String, i64> = std::collections::BTreeMap::new();
    for text in std::iter::once(leader).chain(others.iter().map(|s| s.as_str())) {
        for line in text.lines() {
            if let Some((v, n)) = parse(line) { if personal(n) { let e = best.entry(n.to_string()).or_insert(v); *e = (*e).max(v); } }
        }
    }
    let mut out = String::new();
    let mut seen = std::collections::BTreeSet::new();
    for line in leader.lines() {
        match parse(line) {
            Some((_, n)) if personal(n) => {
                seen.insert(n.to_string());
                let tail = line.trim().split_once(' ').map(|x| x.1).unwrap_or("");
                out += &format!("{} {tail}{NL}", best[n]);
            }
            _ => { out += line; out.push_str(NL); }
        }
    }
    for (n, v) in &best { if !seen.contains(n) { out += &format!("{v} gstats{{ ' {n} }} <to{NL}"); } }
    out
}

// messages between lobby members (reliable P2P): "DTF" name-length name bytes (leader -> all),
// "DTU" + gstats.save (a member -> the leader: their personal unlocks)
fn file_message(name: &str, data: &[u8]) -> Vec<u8> {
    let mut b = b"DTF".to_vec();
    b.push(name.len() as u8);
    b.extend_from_slice(name.as_bytes());
    b.extend_from_slice(data);
    b
}

/// The input delay for an online session: the leader's input_delay, else 4 frames (~67 ms: Steam's
/// relay over the internet needs more than a LAN).
fn leader_delay() -> u32 {
    let d = crate::config::get("input_delay").and_then(|v| v.trim().parse().ok()).unwrap_or(4u32).clamp(1, 30);
    crate::inputs::SESSION_DELAY.store(d, Ordering::Relaxed);
    d
}

/// The game's build, as far as lockstep cares: prog.exe's size and a hash of it.
fn game_build() -> String {
    let exe = std::fs::read("prog.exe").unwrap_or_default();
    let mut h: u64 = 0xcbf29ce484222325;
    for b in &exe { h = (h ^ *b as u64).wrapping_mul(0x100000001b3); }
    format!("{}-{h:016x}", exe.len())
}

// ------------------------------------------------------------------ the lobby itself
fn connect_arg() -> Option<u64> {
    let line = unsafe { CStr::from_ptr(GetCommandLineA()).to_string_lossy().into_owned() };
    let mut it = line.split_whitespace();
    while let Some(t) = it.next() { if t == "+connect_lobby" { return it.next()?.parse().ok(); } }
    crate::config::get("join").and_then(|v| v.trim().parse().ok())
}

/// Run the lobby until the game starts. None: play offline (or no Steam).
pub fn run() -> Option<Session> {
    let Some(api) = steam::api() else { crate::log::line("lobby: no Steam, playing offline"); return None };
    unsafe { register_join_callback(); }
    ui::open();
    crate::update::check();
    let mut update_shown = false;
    { let mut v = ui::view(); v.host = true; ui::set_view(v); }
    let me = api.me();
    let mut lobby = 0u64;
    let mut pending: Option<(u64, bool)>; // (call, is_create)
    let mut files_in: Vec<(String, Vec<u8>)> = Vec::new();
    let mut unlocks_in: Vec<(u64, String)> = Vec::new(); // leader: members' gstats.save
    let mut last_refresh = Instant::now() - Duration::from_secs(5);
    let mut open = false;
    let mut friends: Vec<(u64, String)> = Vec::new();
    let mut auto_started = false;
    let started = Instant::now();
    let mut shot_taken = false;
    let mut test_invited = false;
    let mut start_at: Option<Instant> = None; // START pressed: waiting for unlocks

    match connect_arg() {
        Some(id) => { pending = Some((api.join_lobby(id), false)); status(format!("Joining lobby {id}...")); }
        None => { pending = Some((api.create_lobby(steam::LOBBY_FRIENDS, 4), true)); status("Making a lobby...".into()); }
    }
    let result = loop {
        ui::pump();
        if !update_shown {
            if let Some(tag) = crate::update::available() {
                update_shown = true;
                let mut v = ui::view(); v.update = Some(tag.clone()); ui::set_view(v);
                status(format!("{tag} is out (you have {}): press UPDATE. Everyone must be on the same version.", env!("CARGO_PKG_VERSION")));
            }
        }
        if crate::config::flag("lobby_test_invite") && !test_invited && started.elapsed() > Duration::from_secs(1) {
            test_invited = true;
            ui::push_command(ID_INVITE);
        }
        if let Some(n) = crate::config::get("lobby_test_scroll").and_then(|v| v.trim().parse::<usize>().ok()) {
            if test_invited && started.elapsed() > Duration::from_secs(2) { ui::scroll_to(n); }
        }
        if let Some(path) = crate::config::get("lobby_shot") {
            if started.elapsed() > Duration::from_secs(3) && !shot_taken { shot_taken = true; ui::save_shot(path.trim()); }
        }
        api.pump();
        std::thread::sleep(Duration::from_millis(15));

        // a Steam invite accepted while we're open: go to that lobby
        let req = std::mem::take(&mut *JOIN_REQUEST.lock().unwrap());
        if req != 0 && req != lobby {
            if lobby != 0 { api.leave_lobby(lobby); }
            lobby = 0;
            pending = Some((api.join_lobby(req), false));
            status(format!("Joining lobby {req}..."));
        }
        if let Some((call, create)) = pending {
            if create {
                match api.result(call, 16, 513) { // LobbyCreated_t: result i32, lobby u64 @8
                    Some(Ok(b)) if i32::from_le_bytes([b[0], b[1], b[2], b[3]]) == 1 => {
                        lobby = u64::from_le_bytes(b[8..16].try_into().unwrap());
                        api.set_data(lobby, "game", "death-road-together");
                        api.set_data(lobby, "version", env!("CARGO_PKG_VERSION"));
                        api.set_data(lobby, "build", &game_build());
                        api.rich_presence("connect", &format!("+connect_lobby {lobby}"));
                        status(format!("Lobby code: {lobby}   (COPY CODE, or invite friends)"));
                        pending = None;
                    }
                    Some(_) => { status("Couldn't make a lobby. Is Steam online?".into()); pending = None; }
                    None => {}
                }
            } else {
                match api.result(call, 24, 504) { // LobbyEnter_t: lobby u64, perms u32, locked u8, response u32 @16
                    Some(Ok(b)) if u32::from_le_bytes([b[16], b[17], b[18], b[19]]) == 1 => {
                        lobby = u64::from_le_bytes(b[0..8].try_into().unwrap());
                        if api.data(lobby, "game") != "death-road-together" { status("That lobby isn't a Death Road Together lobby.".into()); }
                        else if api.data(lobby, "version") != env!("CARGO_PKG_VERSION") {
                            status(format!("The leader has mod version {}, you have {}: both need the same.", api.data(lobby, "version"), env!("CARGO_PKG_VERSION")));
                        } else if api.data(lobby, "build") != game_build() {
                            status("The leader's Death Road to Canada is a different version (update both in Steam).".into());
                        }
                        else {
                            status(format!("In lobby {lobby}. Waiting for the leader to start..."));
                            if let Ok(mine) = std::fs::read(own_save_dir().join("gstats.save")) {
                                let mut b = b"DTU".to_vec();
                                b.extend_from_slice(&mine);
                                api.accept(api.owner(lobby));
                                api.send(api.owner(lobby), &b, true);
                            }
                        }
                        pending = None;
                    }
                    Some(_) => { status("Couldn't join that lobby (full, started, or gone).".into()); pending = None; }
                    None => {}
                }
            }
        }

        // who's in
        if lobby != 0 && last_refresh.elapsed() > Duration::from_millis(400) {
            last_refresh = Instant::now();
            let members = api.members(lobby);
            let owner = api.owner(lobby);
            let host = owner == me;
            let mut ordered = vec![owner];
            ordered.extend(members.iter().copied().filter(|&m| m != owner));
            for &m in &members { if m != me { api.accept(m); } }
            {
                let mut v = ui::view();
                for i in 0..4 { v.slots[i] = match ordered.get(i) { Some(&id) if id != 0 => (api.name(id), true), _ => (String::new(), false) }; }
                v.host = host;
                v.open = open;
                ui::set_view(v);
            }
            // a member: the leader started?
            if !host {
                let start = api.data(lobby, "start");
                if !start.is_empty() {
                    let ids: Vec<u64> = start.split(',').filter_map(|x| x.parse().ok()).collect();
                    let wanted: Vec<String> = api.data(lobby, "files").split(',').filter(|s| !s.is_empty()).map(String::from).collect();
                    let have = wanted.iter().all(|n| files_in.iter().any(|(m, _)| m == n));
                    match ids.iter().position(|&id| id == me) {
                        Some(k) if have => {
                            let d: u32 = api.data(lobby, "delay").parse().unwrap_or(4);
                            crate::inputs::SESSION_DELAY.store(d.clamp(1, 30), Ordering::Relaxed);
                            break Some(Session { players: ids, me: k });
                        }
                        Some(_) => status(format!("Starting... getting the leader's saves ({}/{})", files_in.len(), wanted.len())),
                        None => status("The game started without you (the lobby was full or you joined late).".into()),
                    }
                }
            }
            // tests: lobby_autostart = N starts as soon as N players are in
            if host && !auto_started {
                if let Some(n) = crate::config::get("lobby_autostart").and_then(|v| v.trim().parse::<usize>().ok()) {
                    if members.len() >= n { auto_started = true; ui::push_command(ID_START); }
                }
            }
        }
        while let Some((from, data)) = api.receive() {
            if data.len() >= 3 && &data[..3] == b"DTU" && is_host() {
                unlocks_in.retain(|(m, _)| *m != from);
                unlocks_in.push((from, String::from_utf8_lossy(&data[3..]).into_owned()));
                crate::log::line(&format!("lobby: got {}'s unlocks", api.name(from)));
                continue;
            }
            if data.len() > 4 && &data[..3] == b"DTF" && lobby != 0 && from == api.owner(lobby) {
                let n = data[3] as usize;
                if data.len() >= 4 + n {
                    let name = String::from_utf8_lossy(&data[4..4 + n]).into_owned();
                    if SHARED_FILES.contains(&name.as_str()) {
                        files_in.retain(|(m, _)| *m != name);
                        files_in.push((name, data[4 + n..].to_vec()));
                    }
                }
            }
        }

        // buttons
        let cmds = ui::commands();
        let host = is_host();
        let mut leave: Option<Option<Session>> = None;
        for c in cmds {
            match c {
                ID_INVITE => {
                    if lobby != 0 { api.overlay_invite(lobby); }
                    friends = api.online_friends();
                    { let mut v = ui::view(); v.friends = friends.iter().map(|f| f.1.clone()).collect(); ui::set_view(v); }
                    status(format!("{} friends online: pick one (scroll with the wheel or the arrows), then INVITE.", friends.len()));
                }
                ID_SEND => {
                    let i = ui::selected_friend().unwrap_or(usize::MAX);
                    if let (true, Some((id, name))) = (lobby != 0, friends.get(i)) {
                        status(if api.invite(lobby, *id) { format!("Invited {name}.") } else { format!("Couldn't invite {name}.") });
                    }
                }
                ID_OPEN if host && lobby != 0 => {
                    open = !open;
                    api.set_type(lobby, if open { steam::LOBBY_PUBLIC } else { steam::LOBBY_FRIENDS });
                    { let mut v = ui::view(); v.open = open; ui::set_view(v); }
                }
                ID_COPY if lobby != 0 => { ui::copy(&lobby.to_string()); status(format!("Copied the code {lobby}. Send it to a friend: they paste it and press JOIN.")); }
                ID_JOIN => {
                    match ui::code().trim().parse::<u64>() {
                        Ok(id) => { if lobby != 0 { api.leave_lobby(lobby); } lobby = 0; pending = Some((api.join_lobby(id), false)); status(format!("Joining lobby {id}...")); }
                        Err(_) => status("A join code is the number the leader copied.".into()),
                    }
                }
                ID_START if host && lobby != 0 => {
                    // wait (up to 5 s) for every member's unlocks, then start
                    if start_at.is_none() { start_at = Some(Instant::now()); status("Starting: getting everyone's unlocks...".into()); }
                }
                ID_UPDATE => {
                    if crate::update::start() {
                        status("Updating: the game closes, updates, and starts again...".into());
                        ui::pump();
                        std::thread::sleep(Duration::from_millis(800));
                        std::process::exit(0);
                    } else {
                        status("Couldn't start the updater: close the game and run install.bat.".into());
                    }
                }
                ID_OFFLINE => leave = Some(None),
                ID_EXIT => std::process::exit(0),
                _ => {}
            }
        }
        if let Some(t) = start_at {
            let members = api.members(lobby);
            let all_in = members.iter().all(|m| *m == me || unlocks_in.iter().any(|(u, _)| u == m));
            if leave.is_none() && lobby != 0 && (all_in || t.elapsed() > Duration::from_secs(5)) {
                            let members = api.members(lobby);
                            let mut ids = vec![me];
                            ids.extend(members.iter().copied().filter(|&m| m != me));
                            ids.truncate(4);
                            // our shared files to everyone, then the start
                            let own = own_save_dir();
                            let mut mine = Vec::new();
                            for name in SHARED_FILES {
                                if let Ok(mut data) = std::fs::read(own.join(name)) {
                                    if name == "gstats.save" {
                                        let others: Vec<String> = unlocks_in.iter().filter(|(m, _)| ids.contains(m)).map(|(_, t)| t.clone()).collect();
                                        data = merge_unlocks(&String::from_utf8_lossy(&data), &others).into_bytes();
                                        crate::log::line(&format!("lobby: perks and traits merged from {} players", others.len() + 1));
                                    }
                                    for &m in &ids[1..] { api.send(m, &file_message(name, &data), true); }
                                    mine.push((name.to_string(), data));
                                }
                            }
                            api.set_joinable(lobby, false);
                            api.set_data(lobby, "files", &mine.iter().map(|(n, _)| n.as_str()).collect::<Vec<_>>().join(","));
                            api.set_data(lobby, "delay", &leader_delay().to_string());
                    api.set_data(lobby, "start", &ids.iter().map(|i| i.to_string()).collect::<Vec<_>>().join(","));
                            files_in = mine;
                            leave = Some(Some(Session { players: ids, me: 0 }));
            }
        }
        if let Some(r) = leave { break r; }
    };
    ui::close();
    if let Some(s) = &result {
        if let Err(e) = write_session(&files_in) { crate::log::line(&format!("lobby: can't write the session folder: {e}")); }
        use_session_folder();
        crate::log::line(&format!("lobby: starting, {} players, I am player {} ({} shared save files from the leader)", s.players.len(), s.me, files_in.len()));
    } else if lobby != 0 {
        api.leave_lobby(lobby);
    }
    result
}
