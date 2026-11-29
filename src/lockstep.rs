//! The lockstep clock, and the monkey bot that tests determinism with it.
//!
//! What the game sees of time (measured in stage 2a): SDL_GetTicks polled 2-75 times a frame (a frame
//! limiter waiting for 16.67 ms), time() once at startup (the RNG seed, by the look of it), clock()
//! once. In lockstep the clock is virtual:
//!   GetTicks = frame * 1000/60 + (calls so far this frame, at most 16)
//! so the limiter's wait passes after 16 polls without real time mattering, and every value the game
//! sees depends only on the frame number and the game's own code path. We pace real time ourselves,
//! at 60 frames a second, in SDL_GL_SwapWindow. time() returns the session's start time (shared by
//! everyone), clock() the virtual milliseconds.
//!
//! Lockstep is on with lockstep = 1, bot = 1 or replay = <file> in death_road_together.ini. Real input
//! is then hidden from the game; the fake pads play from the input stream (inputs.rs). Two copies fed
//! the same stream must stay identical, frame for frame.
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::Mutex;
use std::time::{Duration, Instant};

static ACTIVE: AtomicBool = AtomicBool::new(false);
static CALLS: AtomicU32 = AtomicU32::new(0); // GetTicks calls this frame
static BOOT_MS: AtomicU32 = AtomicU32::new(0); // GetTicks calls before the first frame (1 ms each)
static START_TIME: AtomicU32 = AtomicU32::new(1_700_000_000);
static PACE: Mutex<Option<Instant>> = Mutex::new(None);
static MAIN_THREAD: AtomicU32 = AtomicU32::new(0); // the game loop's thread
static INIT: std::sync::Once = std::sync::Once::new();
static ENABLED: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
pub static OTHER_CALLS: AtomicU32 = AtomicU32::new(0); // GetTicks calls from other threads (audio...)

extern "system" { fn GetCurrentThreadId() -> u32; }

pub fn active() -> bool { ACTIVE.load(Ordering::Relaxed) }

/// Lockstep is configured.
pub fn enabled() -> bool {
    !OFFLINE.load(Ordering::Relaxed) && *ENABLED.get_or_init(|| crate::config::flag("lockstep") || crate::config::flag("bot")
        || crate::config::get("replay").is_some() || crate::config::get("net").is_some() || steam_online())
}

/// The host (player 0) plays as the game's own keyboard player, P1: online through Steam (the game makes
/// P1 the keyboard and controllers P2 and up), or host_keyboard = 1 in tests.
pub fn host_keyboard() -> bool { crate::config::flag("host_keyboard") } // (off: the game ignored injected keys; see NEXT.md)

/// online = steam: the lobby first, then lockstep with its players (PLAY OFFLINE turns it all off).
pub fn steam_online() -> bool { crate::config::get("online").map_or(false, |v| v.trim() == "steam") }
static OFFLINE: AtomicBool = AtomicBool::new(false);

/// Lockstep starts with the game's first look at a clock, long before the first frame: the game
/// stores a start time during boot (0x530358 in build 26825145) that its timers measure from, so a
/// real-time value there would make every copy's timers fire on different frames. Before the first
/// frame each GetTicks call counts as 1 ms: deterministic, and a wait loop still moves on.
pub fn init() {
    if !enabled() { return; }
    INIT.call_once(|| {
        if steam_online() {
            match crate::lobby::run() {
                Some(s) => crate::net::use_steam(&s.players, s.me),
                None => { OFFLINE.store(true, Ordering::Relaxed); crate::log::line("lockstep off: playing offline"); return; }
            }
        }
        let t: u32 = crate::config::get("start_time").and_then(|s| s.parse().ok()).unwrap_or(1_700_000_000);
        START_TIME.store(t, Ordering::Relaxed);
        MAIN_THREAD.store(unsafe { GetCurrentThreadId() }, Ordering::Relaxed);
        ACTIVE.store(true, Ordering::Relaxed);
        crate::probe::install(); // time() and clock() too, from the start
        crate::log::line(&format!("lockstep clock on (thread {}); start time {t}", MAIN_THREAD.load(Ordering::Relaxed)));
    });
}

/// The first frame: real-time pacing starts here.
pub fn start() {
    if !enabled() { return; }
    init();
    if !on_main() { crate::log::line("lockstep: WARNING the first frame is on another thread than the first clock call"); }
    *PACE.lock().unwrap() = Some(Instant::now());
    crate::log::line(&format!("first frame after {} ms of boot clock", BOOT_MS.load(Ordering::Relaxed)));
}

fn base_ms(n: u32) -> u32 { BOOT_MS.load(Ordering::Relaxed) + ((n as u64 * 1000) / 60) as u32 }

/// The virtual clock (SDL_GetTicks): boot calls + frame * 1000/60 + calls this frame (at most 16).
/// Only the game loop's own calls advance it; another thread would poll at real-time moments.
pub fn ticks() -> u32 {
    init();
    if !enabled() { return unsafe { (crate::real::get().get_ticks)() }; } // (chose to play offline)
    let n = crate::frame();
    if !on_main() {
        if OTHER_CALLS.fetch_add(1, Ordering::Relaxed) < 2 && n > 0 { crate::probe::who_called("GetTicks off the game loop"); }
        return base_ms(n);
    }
    if n == 0 { return BOOT_MS.fetch_add(1, Ordering::Relaxed) + 1; }
    base_ms(n) + CALLS.fetch_add(1, Ordering::Relaxed).min(16)
}

pub fn on_main() -> bool { (unsafe { GetCurrentThreadId() }) == MAIN_THREAD.load(Ordering::Relaxed) }

pub fn start_time() -> i32 { START_TIME.load(Ordering::Relaxed) as i32 }
pub fn clock_ms() -> i32 { base_ms(crate::frame()) as i32 }

/// End of frame n: real-time pacing to 60 fps, the call counter reset, the next frame's inputs.
pub fn end_frame(n: u32) {
    CALLS.store(0, Ordering::Relaxed);
    if let Some(t0) = *PACE.lock().unwrap() {
        let due = t0 + Duration::from_micros(n as u64 * 1_000_000 / 60);
        let now = Instant::now();
        if due > now { std::thread::sleep(due - now); }
    }
    crate::inputs::end_frame(n);
}

/// In lockstep the game must see only what every copy sees: real input goes (the bot or, online, the
/// network plays the pads), and so do window events that differ from PC to PC: focus, the mouse
/// entering or leaving, minimising (a game that pauses when it loses focus would pause on one copy only).
pub unsafe fn drops_real(ev: *const u8) -> bool {
    if !active() { return false; }
    let kind = u32::from_le_bytes([*ev, *ev.add(1), *ev.add(2), *ev.add(3)]);
    if (0x300..0x400).contains(&kind) || (0x400..0x500).contains(&kind) || (0x600..0x700).contains(&kind) { return true; }
    if kind == 0x200 {
        // SDL_WINDOWEVENT: SHOWN 1, HIDDEN 2, EXPOSED 3, MOVED 4, RESIZED 5, SIZE_CHANGED 6, MINIMIZED 7,
        // MAXIMIZED 8, RESTORED 9, ENTER 10, LEAVE 11, FOCUS_GAINED 12, FOCUS_LOST 13, CLOSE 14
        let what = *ev.add(12);
        let drop = matches!(what, 2 | 7 | 8 | 9 | 10 | 11 | 12 | 13);
        crate::log::line(&format!("window event {what} at frame {}{}", crate::frame(), if drop { " (hidden from the game)" } else { "" }));
        return drop;
    }
    false
}
