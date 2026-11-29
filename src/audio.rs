//! Master volume for the copy (death_road_together.ini volume = 0..100, percent; default 100): the mixer's
//! audio callback is wrapped and every sample scaled after the game has mixed it. Audio thread only;
//! it never touches game state.
use std::ffi::{c_char, c_void};
use std::sync::atomic::{AtomicU16, AtomicU32, AtomicUsize, Ordering};

type Callback = unsafe extern "C" fn(*mut c_void, *mut u8, i32);
type OpenAudio = unsafe extern "C" fn(*mut u8, *mut u8) -> i32;

static ORIG_CB: AtomicUsize = AtomicUsize::new(0);
static ORIG_UD: AtomicUsize = AtomicUsize::new(0);
static FORMAT: AtomicU16 = AtomicU16::new(0);
static GAIN: AtomicU32 = AtomicU32::new(0); // f32 bits

extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

unsafe extern "C" fn scaled(_ud: *mut c_void, stream: *mut u8, len: i32) {
    let cb: Callback = std::mem::transmute(ORIG_CB.load(Ordering::Relaxed));
    cb(ORIG_UD.load(Ordering::Relaxed) as *mut c_void, stream, len);
    let g = f32::from_bits(GAIN.load(Ordering::Relaxed));
    let n = len as usize;
    match FORMAT.load(Ordering::Relaxed) {
        0x8010 => { // AUDIO_S16LSB
            let s = std::slice::from_raw_parts_mut(stream as *mut i16, n / 2);
            for x in s { *x = (*x as f32 * g) as i16; }
        }
        0x8020 => { // AUDIO_S32LSB
            let s = std::slice::from_raw_parts_mut(stream as *mut i32, n / 4);
            for x in s { *x = (*x as f64 * g as f64) as i32; }
        }
        0x8120 => { // AUDIO_F32LSB
            let s = std::slice::from_raw_parts_mut(stream as *mut f32, n / 4);
            for x in s { *x *= g; }
        }
        _ => {}
    }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_OpenAudio(desired: *mut u8, obtained: *mut u8) -> i32 {
    let real: OpenAudio = std::mem::transmute(GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), c"SDL_OpenAudio".as_ptr()));
    let percent: f32 = crate::config::get("volume").and_then(|v| v.parse().ok()).unwrap_or(100.0);
    if percent >= 100.0 || desired.is_null() { return real(desired, obtained); }
    // SDL_AudioSpec (32-bit): format u16 @4, callback @16, userdata @20
    let cb = std::ptr::read_unaligned(desired.add(16) as *const usize);
    if cb == 0 { return real(desired, obtained); }
    ORIG_CB.store(cb, Ordering::Relaxed);
    ORIG_UD.store(std::ptr::read_unaligned(desired.add(20) as *const usize), Ordering::Relaxed);
    GAIN.store((percent.max(0.0) / 100.0).to_bits(), Ordering::Relaxed);
    std::ptr::write_unaligned(desired.add(16) as *mut usize, scaled as *const () as usize);
    let r = real(desired, obtained);
    std::ptr::write_unaligned(desired.add(16) as *mut usize, cb); // (the caller's struct as it was)
    // with no `obtained`, SDL converts to the desired format; otherwise the obtained one is what plays
    let spec = if obtained.is_null() { desired } else { obtained };
    FORMAT.store(std::ptr::read_unaligned(spec.add(4) as *const u16), Ordering::Relaxed);
    crate::log::line(&format!("audio: volume {percent}%, format {:#x}", FORMAT.load(Ordering::Relaxed)));
    r
}
