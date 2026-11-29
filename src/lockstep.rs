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
//! Bot mode (death_road_together.ini: bot = 1, bot_seed = N): real input is ignored; a seeded PRNG plays fake
//! pad 0 (holds stick directions, presses A, now and then Start). Two runs with the same seed must
//! log the same picture fingerprints, frame for frame.
use std::sync::atomic::{AtomicBool, AtomicU32, AtomicU64, Ordering};
use std::sync::Mutex;
use std::time::{Duration, Instant};

static ACTIVE: AtomicBool = AtomicBool::new(false);
static CALLS: AtomicU32 = AtomicU32::new(0); // GetTicks calls this frame
static BOOT_MS: AtomicU32 = AtomicU32::new(0); // GetTicks calls before the first frame (1 ms each)
static START_TIME: AtomicU32 = AtomicU32::new(1_700_000_000);
static RNG: AtomicU64 = AtomicU64::new(0);
static PACE: Mutex<Option<Instant>> = Mutex::new(None);
static MAIN_THREAD: AtomicU32 = AtomicU32::new(0); // the game loop's thread
static INIT: std::sync::Once = std::sync::Once::new();
static ENABLED: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
pub static OTHER_CALLS: AtomicU32 = AtomicU32::new(0); // GetTicks calls from other threads (audio...)

extern "system" { fn GetCurrentThreadId() -> u32; }

pub fn active() -> bool { ACTIVE.load(Ordering::Relaxed) }

/// Lockstep is configured.
pub fn enabled() -> bool { *ENABLED.get_or_init(|| crate::config::flag("bot")) }

/// Lockstep starts with the game's first look at a clock, long before the first frame: the game
/// stores a start time during boot (0x530358 in build 26825145) that its timers measure from, so a
/// real-time value there would make every copy's timers fire on different frames. Before the first
/// frame each GetTicks call counts as 1 ms: deterministic, and a wait loop still moves on.
pub fn init() {
    if !enabled() { return; }
    INIT.call_once(|| {
        let seed: u64 = crate::config::get("bot_seed").and_then(|s| s.parse().ok()).unwrap_or(1);
        let t: u32 = crate::config::get("start_time").and_then(|s| s.parse().ok()).unwrap_or(1_700_000_000);
        START_TIME.store(t, Ordering::Relaxed);
        RNG.store(seed.wrapping_mul(0x9E3779B97F4A7C15) | 1, Ordering::Relaxed);
        MAIN_THREAD.store(unsafe { GetCurrentThreadId() }, Ordering::Relaxed);
        ACTIVE.store(true, Ordering::Relaxed);
        crate::probe::install(); // time() and clock() too, from the start
        crate::log::line(&format!("lockstep clock on (thread {}); bot seed {seed}, start time {t}", MAIN_THREAD.load(Ordering::Relaxed)));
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

/// End of frame n: real-time pacing to 60 fps, the call counter reset, the bot's next move.
pub fn end_frame(n: u32) {
    CALLS.store(0, Ordering::Relaxed);
    if let Some(t0) = *PACE.lock().unwrap() {
        let due = t0 + Duration::from_micros(n as u64 * 1_000_000 / 60);
        let now = Instant::now();
        if due > now { std::thread::sleep(due - now); }
    }
    bot_step(n);
}

fn next() -> u64 {
    let mut x = RNG.load(Ordering::Relaxed);
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    RNG.store(x, Ordering::Relaxed);
    x
}

static HOLD: AtomicU32 = AtomicU32::new(0); // frames left on the current stick direction

fn bot_step(n: u32) {
    let ticks = ((n as u64 * 1000) / 60) as u32;
    let mut f = crate::pad::FAKES.lock().unwrap();
    if f.count == 0 { return; }
    let mut p = f.pads[0];
    if HOLD.load(Ordering::Relaxed) == 0 {
        // a new direction (or none) for 20-90 frames
        let dir = next() % 9;
        let (x, y) = [(0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)][dir as usize];
        p.axes[0] = (x * 32767) as i16;
        p.axes[1] = (y * 32767) as i16;
        HOLD.store(20 + (next() % 70) as u32, Ordering::Relaxed);
    } else {
        HOLD.fetch_sub(1, Ordering::Relaxed);
    }
    // A: tap now and then; X (attack/use in many menus) too; Start rarely
    let r = next() % 100;
    p.buttons = 0;
    if r < 12 { p.buttons |= 1 << 0; }          // A
    if (12..18).contains(&r) { p.buttons |= 1 << 2; } // X
    if r == 99 && next() % 4 == 0 { p.buttons |= 1 << 6; } // Start
    f.set(0, p, ticks);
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
