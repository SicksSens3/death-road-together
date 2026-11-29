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

const SHARED_FILES: [&str; 3] = ["gstats.save", "cheevos.save", "custchars.save"];

// ------------------------------------------------------------------ Win32
#[link(name = "gdi32")] extern "system" {}
#[repr(C)] struct WndClassEx { size: u32, style: u32, proc_: usize, cls: i32, wnd: i32, inst: usize, icon: usize, cursor: usize, bg: usize, menu: usize, name: *const u16, icon_sm: usize }
#[repr(C)] struct Msg { hwnd: usize, msg: u32, w: usize, l: isize, time: u32, x: i32, y: i32 }
#[repr(C)] #[derive(Clone, Copy)] struct Rect { l: i32, t: i32, r: i32, b: i32 }
#[repr(C)] struct Paint { hdc: usize, erase: i32, rc: Rect, restore: i32, inc: i32, reserved: [u8; 32] }

extern "system" {
    fn RegisterClassExW(c: *const WndClassEx) -> u16;
    fn CreateWindowExW(ex: u32, class: *const u16, title: *const u16, style: u32, x: i32, y: i32, w: i32, h: i32, parent: usize, menu: usize, inst: usize, param: usize) -> usize;
    fn DefWindowProcW(h: usize, m: u32, w: usize, l: isize) -> isize;
    fn PeekMessageW(m: *mut Msg, h: usize, a: u32, b: u32, remove: u32) -> i32;
    fn TranslateMessage(m: *const Msg) -> i32;
    fn DispatchMessageW(m: *const Msg) -> isize;
    fn DestroyWindow(h: usize) -> i32;
    fn GetModuleHandleW(n: *const u16) -> usize;
    fn LoadCursorW(i: usize, c: usize) -> usize;
    fn CreateSolidBrush(c: u32) -> usize;
    fn FillRect(dc: usize, r: *const Rect, b: usize) -> i32;
    fn FrameRect(dc: usize, r: *const Rect, b: usize) -> i32;
    fn DrawTextW(dc: usize, t: *const u16, n: i32, r: *mut Rect, f: u32) -> i32;
    fn SetTextColor(dc: usize, c: u32) -> u32;
    fn SetBkMode(dc: usize, m: i32) -> i32;
    fn SelectObject(dc: usize, o: usize) -> usize;
    fn CreateFontW(h: i32, w: i32, e: i32, o: i32, weight: i32, i: u32, u: u32, s: u32, cs: u32, op: u32, cp: u32, q: u32, pf: u32, face: *const u16) -> usize;
    fn BeginPaint(h: usize, p: *mut Paint) -> usize;
    fn EndPaint(h: usize, p: *const Paint) -> i32;
    fn InvalidateRect(h: usize, r: *const Rect, erase: i32) -> i32;
    fn SendMessageW(h: usize, m: u32, w: usize, l: isize) -> isize;
    fn GetWindowTextW(h: usize, t: *mut u16, n: i32) -> i32;
    fn SetWindowTextW(h: usize, t: *const u16) -> i32;
    fn ShowWindow(h: usize, c: i32) -> i32;
    fn OpenClipboard(h: usize) -> i32;
    fn EmptyClipboard() -> i32;
    fn SetClipboardData(f: u32, h: usize) -> usize;
    fn CloseClipboard() -> i32;
    fn GlobalAlloc(f: u32, n: usize) -> usize;
    fn GlobalLock(h: usize) -> *mut u16;
    fn GlobalUnlock(h: usize) -> i32;
    fn GetCommandLineA() -> *const c_char;
}

fn w(s: &str) -> Vec<u16> { s.encode_utf16().chain(std::iter::once(0)).collect() }
const fn rgb(r: u32, g: u32, b: u32) -> u32 { r | g << 8 | b << 16 }

const ID_INVITE: usize = 1; const ID_OPEN: usize = 2; const ID_START: usize = 3; const ID_COPY: usize = 4;
const ID_JOIN: usize = 5; const ID_OFFLINE: usize = 6; const ID_SEND: usize = 7; const ID_EXIT: usize = 8;
const ID_CODE: usize = 10; const ID_FRIENDS: usize = 11;

#[derive(Default)]
struct View { slots: [(String, bool); 4], status: String, open: bool, host: bool }
static VIEW: Mutex<View> = Mutex::new(View { slots: [(String::new(), false), (String::new(), false), (String::new(), false), (String::new(), false)], status: String::new(), open: false, host: true });
static COMMANDS: Mutex<Vec<usize>> = Mutex::new(Vec::new());
static FONT: AtomicUsize = AtomicUsize::new(0);
static BIG: AtomicUsize = AtomicUsize::new(0);

const NAVY: u32 = rgb(16, 44, 92); const NAVY_HI: u32 = rgb(40, 84, 150); const EDGE: u32 = rgb(190, 200, 215);
const BG: u32 = rgb(22, 48, 60); const HILLS: u32 = rgb(96, 128, 104); const WHITE: u32 = rgb(240, 240, 240);

unsafe fn text(dc: usize, s: &str, r: Rect, flags: u32) {
    let mut r = r;
    let t: Vec<u16> = s.encode_utf16().collect();
    DrawTextW(dc, t.as_ptr(), t.len() as i32, &mut r, flags);
}

unsafe fn panel(dc: usize, r: Rect, fill: u32) {
    let b = CreateSolidBrush(fill); FillRect(dc, &r, b);
    let e = CreateSolidBrush(EDGE); FrameRect(dc, &r, e);
    let inner = Rect { l: r.l + 2, t: r.t + 2, r: r.r - 2, b: r.b - 2 };
    let d = CreateSolidBrush(rgb(8, 20, 40)); FrameRect(dc, &inner, d);
    for o in [b, e, d] { extern "system" { fn DeleteObject(o: usize) -> i32; } DeleteObject(o); }
}

unsafe extern "system" fn wnd_proc(h: usize, m: u32, wp: usize, lp: isize) -> isize {
    match m {
        0x000F => { // WM_PAINT
            let mut ps: Paint = std::mem::zeroed();
            let dc = BeginPaint(h, &mut ps);
            let bg = CreateSolidBrush(BG); FillRect(dc, &Rect { l: 0, t: 0, r: 1000, b: 640 }, bg);
            let hills = CreateSolidBrush(HILLS); FillRect(dc, &Rect { l: 0, t: 250, r: 1000, b: 290 }, hills);
            SetBkMode(dc, 1);
            SetTextColor(dc, WHITE);
            SelectObject(dc, FONT.load(Ordering::Relaxed));
            let v = VIEW.lock().unwrap();
            for i in 0..4 {
                let x = 24 + i as i32 * 238;
                let head = Rect { l: x, t: 20, r: x + 222, b: 54 };
                panel(dc, head, NAVY);
                let (name, filled) = &v.slots[i];
                let label = if i == 0 { format!("LEADER 1  {}", if *filled { name.as_str() } else { "..." }) }
                            else { format!("BUDDY {}  {}", i + 1, if *filled { name.as_str() } else { "Empty" }) };
                text(dc, &label, head, 0x25);
                let body = Rect { l: x, t: 62, r: x + 222, b: 150 };
                panel(dc, body, NAVY);
                text(dc, if *filled { "ready" } else { "?" }, body, 0x25);
            }
            SelectObject(dc, BIG.load(Ordering::Relaxed));
            SetTextColor(dc, rgb(232, 70, 90));
            text(dc, "DEATH ROAD TOGETHER", Rect { l: 470, t: 300, r: 990, b: 350 }, 0x25);
            SelectObject(dc, FONT.load(Ordering::Relaxed));
            SetTextColor(dc, rgb(200, 200, 210));
            text(dc, "a DRtC Online mod", Rect { l: 470, t: 346, r: 990, b: 372 }, 0x25);
            SetTextColor(dc, WHITE);
            text(dc, &v.status, Rect { l: 24, t: 584, r: 980, b: 610 }, 0x20);
            text(dc, "JOIN CODE", Rect { l: 470, t: 388, r: 640, b: 410 }, 0x20);
            text(dc, "FRIENDS ONLINE", Rect { l: 470, t: 448, r: 700, b: 470 }, 0x20);
            drop(v);
            extern "system" { fn DeleteObject(o: usize) -> i32; }
            DeleteObject(bg); DeleteObject(hills);
            EndPaint(h, &ps);
            0
        }
        0x002B => { // WM_DRAWITEM: our buttons, navy boxes like the menu's
            let d = lp as *const u8;
            let id = std::ptr::read_unaligned(d.add(4) as *const u32) as usize;
            let state = std::ptr::read_unaligned(d.add(16) as *const u32);
            let hwnd_item = std::ptr::read_unaligned(d.add(20) as *const usize);
            let dc = std::ptr::read_unaligned(d.add(24) as *const usize);
            let r = std::ptr::read_unaligned(d.add(28) as *const Rect);
            panel(dc, r, if state & 1 != 0 { NAVY_HI } else { NAVY });
            SetBkMode(dc, 1);
            SetTextColor(dc, if id == ID_START && !VIEW.lock().unwrap().host { rgb(120, 130, 150) } else { WHITE });
            SelectObject(dc, FONT.load(Ordering::Relaxed));
            let mut t = [0u16; 64];
            let n = GetWindowTextW(hwnd_item, t.as_mut_ptr(), 64);
            let mut rr = r;
            DrawTextW(dc, t.as_ptr(), n, &mut rr, 0x25);
            1
        }
        0x0111 => { COMMANDS.lock().unwrap().push(wp & 0xffff); 0 } // WM_COMMAND
        0x0010 => { COMMANDS.lock().unwrap().push(ID_EXIT); 0 }     // WM_CLOSE
        _ => DefWindowProcW(h, m, wp, lp),
    }
}

struct Window { main: usize, code: usize, friends: usize, open_btn: usize }

unsafe fn make_window() -> Window {
    let inst = GetModuleHandleW(std::ptr::null());
    let class = w("DeathRoadTogetherLobby");
    let wc = WndClassEx { size: std::mem::size_of::<WndClassEx>() as u32, style: 3, proc_: wnd_proc as *const () as usize, cls: 0, wnd: 0, inst,
        icon: 0, cursor: LoadCursorW(0, 32512), bg: 0, menu: 0, name: class.as_ptr(), icon_sm: 0 };
    RegisterClassExW(&wc);
    let main = CreateWindowExW(0, class.as_ptr(), w("Death Road Together - Lobby").as_ptr(), 0x00CA_0000 | 0x1000_0000,
        120, 80, 1006, 660, 0, 0, inst, 0);
    let face = w("Consolas");
    FONT.store(CreateFontW(20, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, face.as_ptr()), Ordering::Relaxed);
    BIG.store(CreateFontW(44, 0, 0, 0, 800, 0, 0, 0, 0, 0, 0, 4, 0, face.as_ptr()), Ordering::Relaxed);
    let button = w("BUTTON");
    let mk = |label: &str, id: usize, x: i32, y: i32, wd: i32, ht: i32| -> usize {
        CreateWindowExW(0, button.as_ptr(), w(label).as_ptr(), 0x5000_000B, x, y, wd, ht, main, id, inst, 0)
    };
    mk("INVITE FRIENDS", ID_INVITE, 262, 168, 222, 38);
    let open_btn = mk("OPEN LOBBY: OFF", ID_OPEN, 500, 168, 222, 38);
    mk("START GAME", ID_START, 24, 320, 360, 42);
    mk("COPY CODE", ID_COPY, 24, 372, 360, 42);
    mk("PLAY OFFLINE", ID_OFFLINE, 24, 424, 360, 42);
    mk("EXIT", ID_EXIT, 24, 476, 360, 42);
    let edit = w("EDIT");
    let code = CreateWindowExW(0x200, edit.as_ptr(), w("").as_ptr(), 0x5081_0080, 470, 412, 330, 28, main, ID_CODE, inst, 0);
    mk("JOIN", ID_JOIN, 810, 410, 150, 32);
    let list = w("LISTBOX");
    let friends = CreateWindowExW(0x200, list.as_ptr(), w("").as_ptr(), 0x50A1_0001, 470, 472, 330, 104, main, ID_FRIENDS, inst, 0);
    mk("SEND INVITE", ID_SEND, 810, 472, 150, 32);
    for c in [code, friends] { SendMessageW(c, 0x30, FONT.load(Ordering::Relaxed), 1); }
    ShowWindow(main, 5);
    Window { main, code, friends, open_btn }
}

unsafe fn pump() {
    let mut m: Msg = std::mem::zeroed();
    while PeekMessageW(&mut m, 0, 0, 0, 1) != 0 { TranslateMessage(&m); DispatchMessageW(&m); }
}

unsafe fn copy_to_clipboard(h: usize, s: &str) {
    let t: Vec<u16> = w(s);
    if OpenClipboard(h) == 0 { return; }
    EmptyClipboard();
    let g = GlobalAlloc(2, t.len() * 2);
    let p = GlobalLock(g);
    std::ptr::copy_nonoverlapping(t.as_ptr(), p, t.len());
    GlobalUnlock(g);
    SetClipboardData(13, g);
    CloseClipboard();
}

fn status(s: String) { crate::log::line(&format!("lobby: {s}")); VIEW.lock().unwrap().status = s; }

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
    if let Ok(settings) = std::fs::read(own.join("settings_v5.data")) { std::fs::write(dir.join("settings_v5.data"), settings)?; }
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
    let win = unsafe { make_window() };
    let me = api.me();
    let mut lobby = 0u64;
    let mut pending: Option<(u64, bool)>; // (call, is_create)
    let mut files_in: Vec<(String, Vec<u8>)> = Vec::new();
    let mut unlocks_in: Vec<(u64, String)> = Vec::new(); // leader: members' gstats.save
    let mut last_refresh = Instant::now() - Duration::from_secs(5);
    let mut open = false;
    let mut friends: Vec<(u64, String)> = Vec::new();
    let mut auto_started = false;
    let mut start_at: Option<Instant> = None; // START pressed: waiting for unlocks

    match connect_arg() {
        Some(id) => { pending = Some((api.join_lobby(id), false)); status(format!("Joining lobby {id}...")); }
        None => { pending = Some((api.create_lobby(steam::LOBBY_FRIENDS, 4), true)); status("Making a lobby...".into()); }
    }
    let result = loop {
        unsafe { pump(); }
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
                let mut v = VIEW.lock().unwrap();
                for i in 0..4 { v.slots[i] = match ordered.get(i) { Some(&id) if id != 0 => (api.name(id), true), _ => (String::new(), false) }; }
                v.host = host;
                v.open = open;
            }
            unsafe { InvalidateRect(win.main, std::ptr::null(), 0); }
            // a member: the leader started?
            if !host {
                let start = api.data(lobby, "start");
                if !start.is_empty() {
                    let ids: Vec<u64> = start.split(',').filter_map(|x| x.parse().ok()).collect();
                    let wanted: Vec<String> = api.data(lobby, "files").split(',').filter(|s| !s.is_empty()).map(String::from).collect();
                    let have = wanted.iter().all(|n| files_in.iter().any(|(m, _)| m == n));
                    match ids.iter().position(|&id| id == me) {
                        Some(k) if have => break Some(Session { players: ids, me: k }),
                        Some(_) => status(format!("Starting... getting the leader's saves ({}/{})", files_in.len(), wanted.len())),
                        None => status("The game started without you (the lobby was full or you joined late).".into()),
                    }
                }
            }
            // tests: lobby_autostart = N starts as soon as N players are in
            if host && !auto_started {
                if let Some(n) = crate::config::get("lobby_autostart").and_then(|v| v.trim().parse::<usize>().ok()) {
                    if members.len() >= n { auto_started = true; COMMANDS.lock().unwrap().push(ID_START); }
                }
            }
        }
        while let Some((from, data)) = api.receive() {
            if data.len() >= 3 && &data[..3] == b"DTU" && VIEW.lock().unwrap().host {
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
        let cmds = std::mem::take(&mut *COMMANDS.lock().unwrap());
        let host = VIEW.lock().unwrap().host;
        let mut leave: Option<Option<Session>> = None;
        for c in cmds {
            match c {
                ID_INVITE => {
                    if lobby != 0 { api.overlay_invite(lobby); }
                    friends = api.online_friends();
                    unsafe {
                        SendMessageW(win.friends, 0x184, 0, 0);
                        for (_, name) in &friends { let t = w(name); SendMessageW(win.friends, 0x180, 0, t.as_ptr() as isize); }
                    }
                    status(format!("{} friends online. Pick one and SEND INVITE (or use the Steam overlay).", friends.len()));
                }
                ID_SEND => {
                    let i = unsafe { SendMessageW(win.friends, 0x188, 0, 0) };
                    if let (true, Some((id, name))) = (lobby != 0, friends.get(i as usize)) {
                        status(if api.invite(lobby, *id) { format!("Invited {name}.") } else { format!("Couldn't invite {name}.") });
                    }
                }
                ID_OPEN if host && lobby != 0 => {
                    open = !open;
                    api.set_type(lobby, if open { steam::LOBBY_PUBLIC } else { steam::LOBBY_FRIENDS });
                    unsafe { SetWindowTextW(win.open_btn, w(if open { "OPEN LOBBY: ON" } else { "OPEN LOBBY: OFF" }).as_ptr()); }
                }
                ID_COPY if lobby != 0 => { unsafe { copy_to_clipboard(win.main, &lobby.to_string()); } status(format!("Copied the code {lobby}. Send it to a friend: they paste it and press JOIN.")); }
                ID_JOIN => {
                    let mut t = [0u16; 32];
                    let n = unsafe { GetWindowTextW(win.code, t.as_mut_ptr(), 32) };
                    match String::from_utf16_lossy(&t[..n as usize]).trim().parse::<u64>() {
                        Ok(id) => { if lobby != 0 { api.leave_lobby(lobby); } lobby = 0; pending = Some((api.join_lobby(id), false)); status(format!("Joining lobby {id}...")); }
                        Err(_) => status("A join code is the number the leader copied.".into()),
                    }
                }
                ID_START if host && lobby != 0 => {
                    // wait (up to 5 s) for every member's unlocks, then start
                    if start_at.is_none() { start_at = Some(Instant::now()); status("Starting: getting everyone's unlocks...".into()); }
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
                            api.set_data(lobby, "start", &ids.iter().map(|i| i.to_string()).collect::<Vec<_>>().join(","));
                            files_in = mine;
                            leave = Some(Some(Session { players: ids, me: 0 }));
            }
        }
        if let Some(r) = leave { break r; }
    };
    unsafe { DestroyWindow(win.main); pump(); }
    if let Some(s) = &result {
        if let Err(e) = write_session(&files_in) { crate::log::line(&format!("lobby: can't write the session folder: {e}")); }
        use_session_folder();
        crate::log::line(&format!("lobby: starting, {} players, I am player {} ({} shared save files from the leader)", s.players.len(), s.me, files_in.len()));
    } else if lobby != 0 {
        api.leave_lobby(lobby);
    }
    result
}
