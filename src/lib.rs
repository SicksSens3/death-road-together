//! Death Road Together (DRtC Online mod): a stand-in SDL2.dll for Death Road to Canada.
//!
//! The game (prog.exe, 32-bit) gets its window, input and clock from SDL2. This DLL sits in SDL2's place:
//! every SDL function forwards to the real one (renamed SDL2_real.dll; see SDL2.def), except the few
//! below. Those are where online co-op happens:
//!   - controllers: fake ones the game opens like any other (remote players; online, every player)
//!   - SDL_PollEvent: their button events, ahead of the real ones
//!   - SDL_GL_SwapWindow: the end of a frame (the lockstep tick)
//!   - SDL_GetTicks: the game's clock (lockstep time, so every copy agrees)
//!
//! Stage 1 (this): the fake controllers, driven from the keyboard when death_road_together.ini has test_pad = 1.
#![allow(non_snake_case)]

mod audio;
mod config;
mod fake_steam;
mod iat;
mod inputs;
mod lockstep;
mod localpad;
mod lobby;
mod lobby_ui;
mod log;
mod mirror;
mod level;
mod net;
mod pad;
mod probe;
mod real;
mod steam;
mod update;
mod vote;

use pad::{Pad, FAKES, MAX_FAKE};
use std::ffi::{c_char, c_void};
use std::sync::atomic::{AtomicU32, Ordering};

static FRAME: AtomicU32 = AtomicU32::new(0);
static FOCUS_SENT: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

pub fn frame() -> u32 { FRAME.load(Ordering::Relaxed) }

fn test_pad() -> bool { config::flag("test_pad") }

/// Let Windows deliver the window's messages while we hold the game (waiting for the network), so
/// it doesn't show as "Not responding". SDL queues what it gets; the game reads it later as usual.
pub fn pump_window() {
    static LAST: std::sync::Mutex<Option<std::time::Instant>> = std::sync::Mutex::new(None);
    let mut last = LAST.lock().unwrap();
    if last.map_or(false, |t| t.elapsed().as_millis() < 100) { return; }
    *last = Some(std::time::Instant::now());
    unsafe {
        extern "system" {
            fn LoadLibraryA(name: *const c_char) -> *mut c_void;
            fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
        }
        let f = GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), c"SDL_PumpEvents".as_ptr());
        if !f.is_null() { let f: unsafe extern "C" fn() = std::mem::transmute(f); f(); }
    }
}

/// Real controllers the game may see. None in lockstep: a controller exists on one PC only, so the
/// game would see different devices on each copy (the mod reads it itself: localpad.rs).
/// After the lobby (a window of its own, in front), give the game's window the keyboard: otherwise
/// nobody's keys reach the game until they click it.
fn focus_game_window() {
    extern "system" {
        fn EnumWindows(cb: unsafe extern "system" fn(usize, isize) -> i32, l: isize) -> i32;
        fn GetWindowThreadProcessId(h: usize, pid: *mut u32) -> u32;
        fn GetClassNameA(h: usize, name: *mut u8, n: i32) -> i32;
        fn IsWindowVisible(h: usize) -> i32;
        fn SetForegroundWindow(h: usize) -> i32;
        fn SetFocus(h: usize) -> usize;
        fn BringWindowToTop(h: usize) -> i32;
        fn GetCurrentProcessId() -> u32;
    }
    unsafe extern "system" fn each(h: usize, _: isize) -> i32 {
        let mut pid = 0;
        GetWindowThreadProcessId(h, &mut pid);
        if pid != GetCurrentProcessId() || IsWindowVisible(h) == 0 { return 1; }
        let mut name = [0u8; 32];
        let n = GetClassNameA(h, name.as_mut_ptr(), 32) as usize;
        if &name[..n] != b"SDL_app" { return 1; }
        BringWindowToTop(h);
        SetForegroundWindow(h);
        SetFocus(h);
        log::line("the game's window has the keyboard");
        0
    }
    unsafe { EnumWindows(each, 0); }
}

static WINDOW: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);

/// The game window's size in its own (mouse) coordinates.
pub fn window_size() -> (i32, i32) {
    let w = WINDOW.load(Ordering::Relaxed);
    if w == 0 { return (0, 0); }
    unsafe {
        extern "system" { fn LoadLibraryA(n: *const c_char) -> *mut c_void; fn GetProcAddress(m: *mut c_void, n: *const c_char) -> *mut c_void; }
        let f = GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), c"SDL_GetWindowSize".as_ptr());
        if f.is_null() { return (0, 0); }
        let f: unsafe extern "C" fn(*mut c_void, *mut i32, *mut i32) = std::mem::transmute(f);
        let (mut x, mut y) = (0, 0);
        f(w as *mut c_void, &mut x, &mut y);
        (x, y)
    }
}

fn real_count() -> i32 { if lockstep::enabled() { 0 } else { unsafe { (real::get().num_joysticks)() } } }

// ---------------------------------------------------------------- frames and time

#[no_mangle]
pub unsafe extern "C" fn SDL_GL_SwapWindow(window: *mut c_void) {
    let n = FRAME.fetch_add(1, Ordering::Relaxed) + 1;
    if n == 1 {
        log::line(&format!("first frame; real controllers: {}; test_pad: {}", real_count(), test_pad()));
        lockstep::start();
        if lockstep::steam_online() { focus_game_window(); }
        if config::flag("dump_keymap") { probe::dump_keymap(); }
        // the game's window id, for the host's key events
        unsafe {
            extern "system" { fn LoadLibraryA(n: *const c_char) -> *mut c_void; fn GetProcAddress(m: *mut c_void, n: *const c_char) -> *mut c_void; }
            let f = GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), c"SDL_GetWindowID".as_ptr());
            if !f.is_null() {
                let f: unsafe extern "C" fn(*mut c_void) -> u32 = std::mem::transmute(f);
                pad::GAME_WINDOW.store(f(window), Ordering::Relaxed);
                WINDOW.store(window as usize, Ordering::Relaxed);
            }
        }
        if config::flag("probe") || lockstep::active() { probe::install(); }
    }
    if lockstep::active() { audio::end_frame(n); } // (this frame's audio, mixed in frame time)
    if config::flag("probe") {
        probe::end_frame(n);
        probe::dump(window, n);
        probe::dump_state(n);
        if config::flag("dump_things") { probe::dump_things(n); }
        probe::dump_handles(n);
        probe::dump_maps(n);
        // watched addresses: every `watch_every` frames (default 60)
        let every: u32 = config::get("watch_every").and_then(|v| v.parse().ok()).unwrap_or(60).max(1);
        if n % every == 0 {
            if let Some(w) = probe::watched() { log::line(&format!("watch @ frame {n}: {w}")); }
        }
        if n % 60 == 0 {
            log::line(&format!("state @ frame {n}: {:016x}", probe::state_hash()));
            if let Some(h) = probe::fingerprint(window) { log::line(&format!("picture @ frame {n}: {h:016x}")); }
        }
    }
    if lockstep::active() { vote::draw(window, n); } // (drawn by each copy for its own screen)
    mirror::frame(n);
    if lockstep::active() { lockstep::end_frame(n); }
    (real::get().swap_window)(window)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GetTicks() -> u32 {
    if lockstep::enabled() {
        let v = lockstep::ticks();
        if lockstep::on_main() { probe::TICKS_CALLS.fetch_add(1, Ordering::Relaxed); }
        return v;
    }
    probe::TICKS_CALLS.fetch_add(1, Ordering::Relaxed);
    (real::get().get_ticks)()
}

// ---------------------------------------------------------------- events

// Test mode: I/J/K/L = left stick, U = A, O = B, P = Start, for fake pad 0. (SDL scancodes.)
fn test_key(scancode: i32) -> Option<(u8, bool)> {
    // (axis or button, is_button)
    match scancode {
        12 => Some((b'I', false)), 13 => Some((b'J', false)), 14 => Some((b'K', false)), 15 => Some((b'L', false)),
        24 => Some((0, true)),     // U: A
        18 => Some((1, true)),     // O: B
        19 => Some((6, true)),     // P: Start
        _ => None,
    }
}

static TEST_KEYS: AtomicU32 = AtomicU32::new(0); // held I,J,K,L as bits 0..3

unsafe fn on_test_key(ev: *const u8) -> bool {
    let kind = u32::from_le_bytes([*ev, *ev.add(1), *ev.add(2), *ev.add(3)]);
    if kind != pad::SDL_KEYDOWN && kind != pad::SDL_KEYUP { return false; }
    let scancode = i32::from_le_bytes([*ev.add(16), *ev.add(17), *ev.add(18), *ev.add(19)]);
    let Some((what, is_button)) = test_key(scancode) else { return false };
    let down = kind == pad::SDL_KEYDOWN;
    let ticks = (real::get().get_ticks)();
    let mut f = FAKES.lock().unwrap();
    let mut p = f.pads[0];
    if is_button {
        if down { p.buttons |= 1 << what } else { p.buttons &= !(1 << what) }
    } else {
        let bit = match what { b'I' => 0, b'J' => 1, b'K' => 2, _ => 3 };
        let mut held = TEST_KEYS.load(Ordering::Relaxed);
        if down { held |= 1 << bit } else { held &= !(1 << bit) }
        TEST_KEYS.store(held, Ordering::Relaxed);
        let dir = |neg: u32, pos: u32| -> i16 { ((held >> pos & 1) as i16 - (held >> neg & 1) as i16) * 32767 };
        p.axes[0] = dir(1, 3); // J left, L right
        p.axes[1] = dir(0, 2); // I up, K down
    }
    f.set(0, p, ticks);
    true // (swallowed: the game doesn't see these keys)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_PollEvent(ev: *mut u8) -> i32 {
    let r = real::get();
    {
        let mut f = FAKES.lock().unwrap();
        if f.count == 0 {
            if lockstep::active() {
                // one fake controller per player, except the host when it plays the game's keyboard
                f.count = inputs::players() - lockstep::host_keyboard() as usize;
                log::line(&format!("lockstep: {} fake controllers, one per player", f.count));
            } else if test_pad() {
                f.count = 1;
                log::line("test pad: a fake controller for player 2 (I/J/K/L, U = A, O = B, P = Start)");
            }
        }
        // lockstep hides real focus changes (they differ per PC); the game only takes keyboard input once
        // its window has focus, so every copy gets the same single "focus gained" at the start
        if lockstep::active() && !FOCUS_SENT.swap(true, Ordering::Relaxed) {
            let mut e = [0u8; 56];
            e[0..4].copy_from_slice(&0x200u32.to_le_bytes());                           // SDL_WINDOWEVENT
            e[8..12].copy_from_slice(&pad::GAME_WINDOW.load(Ordering::Relaxed).to_le_bytes());
            e[12] = 12;                                                                  // FOCUS_GAINED
            f.queue.push_back(e);
        }
        while f.announced < f.count {             // tell the game they've been plugged in
            let index = real_count() + f.announced as i32;
            let ticks = (r.get_ticks)();
            f.queue.push_back(pad::device_added(index, ticks));
            f.announced += 1;
        }
        if let Some(e) = f.queue.front() {
            if ev.is_null() { return 1; }
            std::ptr::copy_nonoverlapping(e.as_ptr(), ev, 56);
            f.queue.pop_front();
            return 1;
        }
    }
    loop {
        let got = (r.poll_event)(ev);
        if got == 0 || ev.is_null() { return got; }
        if lockstep::active() { localpad::see_event(ev); } // (our own controls, before the game loses them)
        if lockstep::drops_real(ev) { continue; }   // (lockstep: only the bot / the network plays)
        if test_pad() && on_test_key(ev) {
            // swallowed; hand over what it queued, if anything
            let mut f = FAKES.lock().unwrap();
            if let Some(e) = f.queue.pop_front() {
                std::ptr::copy_nonoverlapping(e.as_ptr(), ev, 56);
                return 1;
            }
            continue;
        }
        return got;
    }
}

// ---------------------------------------------------------------- controllers (real ones pass through)

fn fake_index(device_index: i32) -> Option<usize> {
    let k = device_index - real_count();
    let count = FAKES.lock().unwrap().count as i32;
    if k >= 0 && k < count { Some(k as usize) } else { None }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_NumJoysticks() -> i32 { real_count() + FAKES.lock().unwrap().count as i32 }

#[no_mangle]
pub unsafe extern "C" fn SDL_IsGameController(i: i32) -> i32 {
    if fake_index(i).is_some() { 1 } else { (real::get().is_game_controller)(i) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GameControllerOpen(i: i32) -> *mut c_void {
    if let Some(k) = fake_index(i) {
        log::line(&format!("the game opened fake controller {k} (device {i})"));
        return pad::gc_handle(k);
    }
    (real::get().gc_open)(i)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GameControllerClose(gc: *mut c_void) {
    if pad::fake_gc(gc).is_none() { (real::get().gc_close)(gc) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GameControllerGetAttached(gc: *mut c_void) -> i32 {
    if pad::fake_gc(gc).is_some() { 1 } else { (real::get().gc_get_attached)(gc) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GameControllerGetAxis(gc: *mut c_void, axis: i32) -> i16 {
    if let Some(k) = pad::fake_gc(gc) {
        return if (0..6).contains(&axis) { FAKES.lock().unwrap().pads[k].axes[axis as usize] } else { 0 };
    }
    (real::get().gc_get_axis)(gc, axis)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_GameControllerGetJoystick(gc: *mut c_void) -> *mut c_void {
    if let Some(k) = pad::fake_gc(gc) { return pad::joy_handle(k); }
    (real::get().gc_get_joystick)(gc)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickInstanceID(j: *mut c_void) -> i32 {
    if let Some(k) = pad::fake_joy(j) { return pad::FIRST_INSTANCE_ID + k as i32; }
    (real::get().joy_instance_id)(j)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickName(j: *mut c_void) -> *const c_char {
    if pad::fake_joy(j).is_some() { return c"Death Road Together player".as_ptr(); }
    (real::get().joy_name)(j)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickGetAttached(j: *mut c_void) -> i32 {
    if pad::fake_joy(j).is_some() { 1 } else { (real::get().joy_get_attached)(j) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickNumAxes(j: *mut c_void) -> i32 {
    if pad::fake_joy(j).is_some() { 6 } else { (real::get().joy_num_axes)(j) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickNumButtons(j: *mut c_void) -> i32 {
    if pad::fake_joy(j).is_some() { 15 } else { (real::get().joy_num_buttons)(j) }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickGetAxis(j: *mut c_void, axis: i32) -> i16 {
    if let Some(k) = pad::fake_joy(j) {
        return if (0..6).contains(&axis) { FAKES.lock().unwrap().pads[k].axes[axis as usize] } else { 0 };
    }
    (real::get().joy_get_axis)(j, axis)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickOpen(i: i32) -> *mut c_void {
    if let Some(k) = fake_index(i) { return pad::joy_handle(k); }
    (real::get().joy_open)(i)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_JoystickClose(j: *mut c_void) {
    if pad::fake_joy(j).is_none() { (real::get().joy_close)(j) }
}

// (keep the unused-pad warning quiet until online mode uses every field)
#[allow(dead_code)]
fn _uses(_: Pad, _: usize) { let _ = MAX_FAKE; }
