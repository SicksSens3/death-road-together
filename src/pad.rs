//! Fake controllers. To the game they're ordinary SDL game controllers: they show up in the device
//! count, open, report axes, send button events. What drives them is ours: in test mode the keyboard
//! (I/J/K/L stick, U = A, O = B, P = Start); online, the lockstep input stream (every player, local too).
use std::collections::VecDeque;
use std::ffi::c_void;
use std::sync::Mutex;

pub const MAX_FAKE: usize = 4;
pub const FIRST_INSTANCE_ID: i32 = 1000;

// The fake devices' handles: addresses inside these blocks (never dereferenced by anyone: every SDL
// function the game passes them to is ours).
static FAKE_GC: [u64; MAX_FAKE] = [0; MAX_FAKE];
static FAKE_JOY: [u64; MAX_FAKE] = [0; MAX_FAKE];

pub fn gc_handle(k: usize) -> *mut c_void { &FAKE_GC[k] as *const u64 as *mut c_void }
pub fn joy_handle(k: usize) -> *mut c_void { &FAKE_JOY[k] as *const u64 as *mut c_void }
pub fn fake_gc(p: *mut c_void) -> Option<usize> { (0..MAX_FAKE).find(|&k| gc_handle(k) == p) }
pub fn fake_joy(p: *mut c_void) -> Option<usize> { (0..MAX_FAKE).find(|&k| joy_handle(k) == p) }

#[derive(Clone, Copy, Default, PartialEq)]
pub struct Pad {
    pub axes: [i16; 6],   // SDL_CONTROLLER_AXIS_*: LEFTX, LEFTY, RIGHTX, RIGHTY, TRIGGERLEFT, TRIGGERRIGHT
    pub buttons: u32,     // bit n = SDL_CONTROLLER_BUTTON n
}

pub struct Fakes {
    pub count: usize,               // how many fake controllers exist
    pub pads: [Pad; MAX_FAKE],
    pub queue: VecDeque<[u8; 56]>,  // SDL_Events to hand the game before any real ones
    pub announced: usize,           // how many have had their DEVICEADDED sent
}

pub static FAKES: Mutex<Fakes> = Mutex::new(Fakes { count: 0, pads: [Pad { axes: [0; 6], buttons: 0 }; MAX_FAKE], queue: VecDeque::new(), announced: 0 });

// SDL 2.0 event types and layout (SDL_events.h)
pub const SDL_KEYDOWN: u32 = 0x300;
pub const SDL_KEYUP: u32 = 0x301;
pub const SDL_CONTROLLERAXISMOTION: u32 = 0x650;
pub const SDL_CONTROLLERBUTTONDOWN: u32 = 0x651;
pub const SDL_CONTROLLERBUTTONUP: u32 = 0x652;
pub const SDL_CONTROLLERDEVICEADDED: u32 = 0x653;

fn event(kind: u32, ticks: u32) -> [u8; 56] {
    let mut e = [0u8; 56];
    e[0..4].copy_from_slice(&kind.to_le_bytes());
    e[4..8].copy_from_slice(&ticks.to_le_bytes());
    e
}

pub fn device_added(index: i32, ticks: u32) -> [u8; 56] {
    let mut e = event(SDL_CONTROLLERDEVICEADDED, ticks);
    e[8..12].copy_from_slice(&index.to_le_bytes());
    e
}

pub fn button(k: usize, button: u8, down: bool, ticks: u32) -> [u8; 56] {
    let mut e = event(if down { SDL_CONTROLLERBUTTONDOWN } else { SDL_CONTROLLERBUTTONUP }, ticks);
    e[8..12].copy_from_slice(&(FIRST_INSTANCE_ID + k as i32).to_le_bytes());
    e[12] = button;
    e[13] = down as u8;
    e
}

/// A keyboard event (SDL_KeyboardEvent: window @8, state @12, repeat @13, scancode @16, sym @20,
/// mod @24) for the game's own window: the host's keys, the same on every copy.
pub fn key_event(scancode: usize, sym: i32, down: bool, ticks: u32) -> [u8; 56] {
    let mut e = event(if down { SDL_KEYDOWN } else { SDL_KEYUP }, ticks);
    e[8..12].copy_from_slice(&GAME_WINDOW.load(std::sync::atomic::Ordering::Relaxed).to_le_bytes());
    e[12] = down as u8;
    e[16..20].copy_from_slice(&(scancode as i32).to_le_bytes());
    e[20..24].copy_from_slice(&sym.to_le_bytes());
    e
}
/// The host's mouse, replayed (SDL_MouseMotionEvent / SDL_MouseButtonEvent).
pub fn mouse_motion(x: i32, y: i32, ticks: u32) -> [u8; 56] {
    let mut e = event(0x400, ticks);
    e[8..12].copy_from_slice(&GAME_WINDOW.load(std::sync::atomic::Ordering::Relaxed).to_le_bytes());
    e[20..24].copy_from_slice(&x.to_le_bytes());
    e[24..28].copy_from_slice(&y.to_le_bytes());
    e
}
pub fn mouse_button(button: u8, down: bool, x: i32, y: i32, ticks: u32) -> [u8; 56] {
    let mut e = event(if down { 0x401 } else { 0x402 }, ticks);
    e[8..12].copy_from_slice(&GAME_WINDOW.load(std::sync::atomic::Ordering::Relaxed).to_le_bytes());
    e[16] = button;
    e[17] = down as u8;
    e[18] = 1; // clicks
    e[20..24].copy_from_slice(&x.to_le_bytes());
    e[24..28].copy_from_slice(&y.to_le_bytes());
    e
}

pub static GAME_WINDOW: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(1); // SDL window id

pub fn axis(k: usize, axis: u8, value: i16, ticks: u32) -> [u8; 56] {
    let mut e = event(SDL_CONTROLLERAXISMOTION, ticks);
    e[8..12].copy_from_slice(&(FIRST_INSTANCE_ID + k as i32).to_le_bytes());
    e[12] = axis;
    e[16..18].copy_from_slice(&value.to_le_bytes());
    e
}

impl Fakes {
    /// Move pad k to a new state, queueing the button and axis events the change makes.
    pub fn set(&mut self, k: usize, new: Pad, ticks: u32) {
        let old = self.pads[k];
        for b in 0..21u8 {
            let (was, now) = (old.buttons >> b & 1 == 1, new.buttons >> b & 1 == 1);
            if was != now { self.queue.push_back(button(k, b, now, ticks)); }
        }
        for a in 0..6u8 {
            if old.axes[a as usize] != new.axes[a as usize] { self.queue.push_back(axis(k, a, new.axes[a as usize], ticks)); }
        }
        self.pads[k] = new;
    }
}
