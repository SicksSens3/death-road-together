//! The local player's own controls, online. The game never sees real input in lockstep (every copy
//! must see the same thing), so we read it here and send it through the input stream as our pad.
//!
//! A controller: the first real one, read directly (sticks, triggers, buttons).
//! The keyboard, mapped onto a pad:
//!   WASD / arrows                 move
//!   J / Z / Space / left click    attack (X)
//!   K / X / E / Enter / right click   use, pick up, confirm (A)
//!   L / C / Q / Backspace         swap, back (B)
//!   Esc / P                       pause (Start)      Tab: Back      1 / 2: shoulder buttons
use crate::pad::Pad;
use std::ffi::{c_char, c_void};
use std::sync::Mutex;

static KEYS: Mutex<[bool; 512]> = Mutex::new([false; 512]);
const MOUSE_LEFT: usize = 510; // (mouse buttons kept with the keys)
const MOUSE_RIGHT: usize = 511;

/// Real SDL events pass through here before lockstep hides them from the game.
static MOUSE: Mutex<(u32, u32, bool)> = Mutex::new((0, 0, false)); // x, y (0..4095 of the window), seen

pub unsafe fn see_event(ev: *const u8) {
    let kind = u32::from_le_bytes([*ev, *ev.add(1), *ev.add(2), *ev.add(3)]);
    if kind == 0x400 || kind == 0x401 || kind == 0x402 { // motion / button: x @20 (motion) or @20 (button), y @24
        let (x, y) = (i32::from_le_bytes([*ev.add(20), *ev.add(21), *ev.add(22), *ev.add(23)]), i32::from_le_bytes([*ev.add(24), *ev.add(25), *ev.add(26), *ev.add(27)]));
        let (w, h) = crate::window_size();
        if w > 0 && h > 0 {
            *MOUSE.lock().unwrap() = (((x.clamp(0, w - 1) as i64 * 4096) / w as i64) as u32, ((y.clamp(0, h - 1) as i64 * 4096) / h as i64) as u32, true);
        }
    }
    if kind == 0x401 || kind == 0x402 { // SDL_MOUSEBUTTONDOWN / UP: button at 16 (1 left, 3 right)
        let b = *ev.add(16) as usize;
        if b == 1 || b == 3 { KEYS.lock().unwrap()[MOUSE_LEFT + (b - 1) / 2] = kind == 0x401; }
        return;
    }
    if kind != crate::pad::SDL_KEYDOWN && kind != crate::pad::SDL_KEYUP { return; }
    let scancode = i32::from_le_bytes([*ev.add(16), *ev.add(17), *ev.add(18), *ev.add(19)]);
    if (0..512).contains(&scancode) { KEYS.lock().unwrap()[scancode as usize] = kind == crate::pad::SDL_KEYDOWN; }
}

// SDL scancodes
const A: usize = 4; const C: usize = 6; const D: usize = 7; const E: usize = 8; const X: usize = 27; const Z: usize = 29; const L: usize = 15; const J: usize = 13;
const K: usize = 14; const P: usize = 19; const Q: usize = 20; const S: usize = 22;
const W: usize = 26; const N1: usize = 30; const N2: usize = 31; const ENTER: usize = 40; const ESC: usize = 41;
const BACKSPACE: usize = 42; const TAB: usize = 43; const SPACE: usize = 44;
const RIGHT: usize = 79; const LEFT: usize = 80; const DOWN: usize = 81; const UP: usize = 82;

type Fn1 = unsafe extern "C" fn(i32) -> i32;
type Open = unsafe extern "C" fn(i32) -> *mut c_void;
type GetAxis = unsafe extern "C" fn(*mut c_void, i32) -> i16;
type GetButton = unsafe extern "C" fn(*mut c_void, i32) -> u8;

extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

static CONTROLLER: Mutex<usize> = Mutex::new(0); // our handle on the first real controller

unsafe fn real(name: &std::ffi::CStr) -> *mut c_void { GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), name.as_ptr()) }

/// The first real controller, opened once (SDL counts opens; the game's own open is separate).
unsafe fn controller() -> *mut c_void {
    let mut c = CONTROLLER.lock().unwrap();
    if *c != 0 { return *c as *mut c_void; }
    let num: unsafe extern "C" fn() -> i32 = std::mem::transmute(real(c"SDL_NumJoysticks"));
    let is_gc: Fn1 = std::mem::transmute(real(c"SDL_IsGameController"));
    let open: Open = std::mem::transmute(real(c"SDL_GameControllerOpen"));
    for i in 0..num() {
        if is_gc(i) != 0 {
            let h = open(i);
            if !h.is_null() {
                *c = h as usize;
                crate::log::line(&format!("controls: using real controller {i}"));
                break;
            }
        }
    }
    *c as *mut c_void
}

/// The host (P1) plays as the game's own keyboard player: the keys held now, as a 128-bit set packed
/// into a Pad (bits 0-95 in axes, 96-127 in buttons). Scancodes 0-127 cover letters, digits, Enter,
/// Esc, Backspace, Tab, Space, punctuation, F-keys and the arrows.
pub fn keys_held() -> Pad {
    let k = KEYS.lock().unwrap();
    let mut set = Pad::default();
    for code in 4..96usize { if k[code] { set_key(&mut set, code); } }
    // the mouse, in the buttons field: x 0-11, y 12-23 (of 4096 across the window), left 24, right 25, seen 26
    let (x, y, seen) = *MOUSE.lock().unwrap();
    set.buttons = (x & 0xfff) | (y & 0xfff) << 12 | (k[MOUSE_LEFT] as u32) << 24 | (k[MOUSE_RIGHT] as u32) << 25 | (seen as u32) << 26;
    set
}

/// The mouse part of a host key set: (x, y of 4096, left, right, seen).
pub fn mouse_of(p: &Pad) -> (u32, u32, bool, bool, bool) {
    let b = p.buttons;
    (b & 0xfff, b >> 12 & 0xfff, b >> 24 & 1 == 1, b >> 25 & 1 == 1, b >> 26 & 1 == 1)
}

pub fn set_key(p: &mut Pad, code: usize) {
    if code < 96 { p.axes[code / 16] = (p.axes[code / 16] as u16 | 1 << (code % 16)) as i16; }
}

pub fn key_down(p: &Pad, code: usize) -> bool {
    code < 96 && (p.axes[code / 16] as u16) >> (code % 16) & 1 == 1
}

/// A key set read as a pad (for votes): arrows/WASD = stick, Enter/K/E/X = A, Space/J/Z = X, Backspace/L/C/Q = B.
pub fn pad_from_keys(keys: &Pad) -> Pad {
    let d = |c: usize| key_down(keys, c);
    let mut p = Pad::default();
    let x = (d(D) || d(RIGHT)) as i32 - (d(A) || d(LEFT)) as i32;
    let y = (d(S) || d(DOWN)) as i32 - (d(W) || d(UP)) as i32;
    p.axes[0] = (x * 32767) as i16;
    p.axes[1] = (y * 32767) as i16;
    if d(ENTER) || d(K) || d(E) || d(X) { p.buttons |= 1; }
    if d(BACKSPACE) || d(L) || d(C) || d(Q) { p.buttons |= 2; }
    if d(SPACE) || d(J) || d(Z) { p.buttons |= 4; }
    if d(ESC) || d(P) { p.buttons |= 1 << 6; }
    p
}

/// A pad as keys (tests: a bot playing the host): stick = arrows, A = Enter, B = Backspace, X = Space, Start = Esc.
pub fn keys_from_pad(p: &Pad) -> Pad {
    let mut k = Pad::default();
    if p.axes[0] > 16000 { set_key(&mut k, RIGHT); } else if p.axes[0] < -16000 { set_key(&mut k, LEFT); }
    if p.axes[1] > 16000 { set_key(&mut k, DOWN); } else if p.axes[1] < -16000 { set_key(&mut k, UP); }
    if p.buttons & 1 != 0 { set_key(&mut k, ENTER); }
    if p.buttons & 2 != 0 { set_key(&mut k, BACKSPACE); }
    if p.buttons & 4 != 0 { set_key(&mut k, SPACE); }
    if p.buttons & 64 != 0 { set_key(&mut k, ESC); }
    k
}


/// The SDL key code for a scancode, as on a US keyboard: the same on every PC (a French layout must not
/// make one copy see a different key).
pub fn keycode(code: usize) -> i32 {
    match code {
        4..=29 => b'a' as i32 + (code as i32 - 4),
        30..=38 => b'1' as i32 + (code as i32 - 30),
        39 => b'0' as i32,
        40 => 13, 41 => 27, 42 => 8, 43 => 9, 44 => 32,
        45 => b'-' as i32, 46 => b'=' as i32, 47 => b'[' as i32, 48 => b']' as i32, 49 => 92,
        51 => b';' as i32, 52 => 39, 53 => b'`' as i32, 54 => b',' as i32, 55 => b'.' as i32, 56 => b'/' as i32,
        _ => code as i32 | 0x4000_0000, // SDLK_SCANCODE_MASK: F-keys, arrows, the rest
    }
}

/// Our pad this frame: the controller and the keyboard together.
pub fn read() -> Pad {
    let mut p = Pad::default();
    unsafe {
        let gc = controller();
        if !gc.is_null() {
            let axis: GetAxis = std::mem::transmute(real(c"SDL_GameControllerGetAxis"));
            let button: GetButton = std::mem::transmute(real(c"SDL_GameControllerGetButton"));
            for a in 0..6 { p.axes[a] = axis(gc, a as i32); }
            for b in 0..21 { if button(gc, b) != 0 { p.buttons |= 1 << b; } }
        }
    }
    let k = KEYS.lock().unwrap();
    let x = (k[D] || k[RIGHT]) as i32 - (k[A] || k[LEFT]) as i32;
    let y = (k[S] || k[DOWN]) as i32 - (k[W] || k[UP]) as i32;
    if x != 0 { p.axes[0] = (x * 32767) as i16; }
    if y != 0 { p.axes[1] = (y * 32767) as i16; }
    // the game's commands on a pad: A = USE (pick up, talk, menus), B = SWAP, X = ATTACK, Start = pause
    let mut press = |on: bool, b: u32| if on { p.buttons |= 1 << b };
    press(k[J] || k[Z] || k[SPACE] || k[MOUSE_LEFT], 2);          // X: attack
    press(k[K] || k[X] || k[E] || k[ENTER] || k[MOUSE_RIGHT], 0); // A: use / confirm
    press(k[L] || k[C] || k[Q] || k[BACKSPACE], 1);               // B: swap / back
    press(k[ESC] || k[P], 6);                                     // Start: pause
    press(k[TAB], 4);                                             // Back
    press(k[N1], 9);                                              // left shoulder
    press(k[N2], 10);                                             // right shoulder
    p
}
