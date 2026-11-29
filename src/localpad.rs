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
pub unsafe fn see_event(ev: *const u8) {
    let kind = u32::from_le_bytes([*ev, *ev.add(1), *ev.add(2), *ev.add(3)]);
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
