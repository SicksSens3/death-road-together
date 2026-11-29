//! The game's audio, in two modes.
//!
//! Normal: SDL's audio thread calls the mixer whenever the sound card wants more, as usual. We only
//! scale the result for the master volume (death_road_together.ini volume = 0..100, percent).
//!
//! Frame time (lockstep: bot = 1, later online): the game's "play a sound" (0x408e10 in build
//! 26825145) asks the synth whether each voice has finished, and that answer depends on how far the
//! audio thread has mixed in real time. One copy then gets a free voice where another doesn't, and
//! the game's random numbers split (seen at frame ~4450 with seed 23). So in lockstep the mixer is
//! never called by the audio thread: at the end of every frame, on the game loop, we mix exactly one
//! frame of audio (freq / 60 samples) into a small queue, and the sound card plays from the queue.
//! Voice progress then depends only on the frame number. The device is opened in the format the
//! game asked for (SDL converts), so the mixer sees the same thing on every PC.
use std::collections::VecDeque;
use std::ffi::{c_char, c_void};
use std::sync::atomic::{AtomicBool, AtomicU16, AtomicU32, AtomicUsize, Ordering};
use std::sync::Mutex;

type Callback = unsafe extern "C" fn(*mut c_void, *mut u8, i32);
type OpenAudio = unsafe extern "C" fn(*mut u8, *mut u8) -> i32;
type PauseAudio = unsafe extern "C" fn(i32);

static ORIG_CB: AtomicUsize = AtomicUsize::new(0);
static ORIG_UD: AtomicUsize = AtomicUsize::new(0);
static FORMAT: AtomicU16 = AtomicU16::new(0);
static GAIN: AtomicU32 = AtomicU32::new(0x3f80_0000); // f32 1.0
static FRAME_TIME: AtomicBool = AtomicBool::new(false);
static PAUSED: AtomicBool = AtomicBool::new(true); // SDL opens devices paused
static FREQ: AtomicU32 = AtomicU32::new(0);
static FRAME_BYTES_PER_SAMPLE: AtomicU32 = AtomicU32::new(0); // channels * bytes per channel
static SILENCE: AtomicU32 = AtomicU32::new(0);

// `primed`: playing. Until the queue holds one sound-card buffer plus two frames, the card gets
// silence and nothing is taken (after an underrun too), so playback never starves mid-buffer.
struct Queue { bytes: VecDeque<u8>, remainder: u32, underruns: u32, primed: bool }
static QUEUE: Mutex<Queue> = Mutex::new(Queue { bytes: VecDeque::new(), remainder: 0, underruns: 0, primed: false });
static DEVICE_BYTES: AtomicU32 = AtomicU32::new(0); // the sound card's buffer (SDL_AudioSpec.size)

extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

unsafe fn real_fn(name: &std::ffi::CStr) -> *mut c_void {
    GetProcAddress(LoadLibraryA(c"SDL2_real.dll".as_ptr()), name.as_ptr())
}

/// The master volume, applied to a buffer in the device's format.
unsafe fn scale(stream: *mut u8, len: usize) {
    let g = f32::from_bits(GAIN.load(Ordering::Relaxed));
    if g >= 1.0 { return; }
    match FORMAT.load(Ordering::Relaxed) {
        0x8010 => { // AUDIO_S16LSB
            for x in std::slice::from_raw_parts_mut(stream as *mut i16, len / 2) { *x = (*x as f32 * g) as i16; }
        }
        0x8020 => { // AUDIO_S32LSB
            for x in std::slice::from_raw_parts_mut(stream as *mut i32, len / 4) { *x = (*x as f64 * g as f64) as i32; }
        }
        0x8120 => { // AUDIO_F32LSB
            for x in std::slice::from_raw_parts_mut(stream as *mut f32, len / 4) { *x *= g; }
        }
        _ => {}
    }
}

/// Normal mode: the mixer as usual, then the volume.
unsafe extern "C" fn scaled(_ud: *mut c_void, stream: *mut u8, len: i32) {
    let cb: Callback = std::mem::transmute(ORIG_CB.load(Ordering::Relaxed));
    cb(ORIG_UD.load(Ordering::Relaxed) as *mut c_void, stream, len);
    scale(stream, len as usize);
}

/// Frame-time mode, on SDL's audio thread: play what the game loop mixed; silence if it's behind.
unsafe extern "C" fn from_queue(_ud: *mut c_void, stream: *mut u8, len: i32) {
    let len = len as usize;
    let out = std::slice::from_raw_parts_mut(stream, len);
    let mut q = QUEUE.lock().unwrap();
    if !q.primed && q.bytes.len() >= prime_bytes() { q.primed = true; }
    let have = if q.primed { q.bytes.len().min(len) } else { 0 };
    for (i, b) in q.bytes.drain(..have).enumerate() { out[i] = b; }
    if have < len {
        out[have..].fill(SILENCE.load(Ordering::Relaxed) as u8);
        if q.primed { q.underruns += 1; q.primed = false; }
    }
    drop(q);
    scale(stream, len);
}

pub fn frame_time() -> bool { FRAME_TIME.load(Ordering::Relaxed) }

fn frame_bytes() -> usize {
    (FREQ.load(Ordering::Relaxed) as usize / 60 + 1) * FRAME_BYTES_PER_SAMPLE.load(Ordering::Relaxed) as usize
}

fn prime_bytes() -> usize { DEVICE_BYTES.load(Ordering::Relaxed) as usize + 2 * frame_bytes() }

/// End of a frame, on the game loop (lockstep only): mix exactly this frame's audio.
pub unsafe fn end_frame(n: u32) {
    if !frame_time() || PAUSED.load(Ordering::Relaxed) { return; }
    let freq = FREQ.load(Ordering::Relaxed);
    let per = FRAME_BYTES_PER_SAMPLE.load(Ordering::Relaxed) as usize;
    if freq == 0 || per == 0 { return; }
    // freq / 60 samples, the remainder carried so that 60 frames make exactly one second
    let samples = {
        let mut q = QUEUE.lock().unwrap();
        let total = q.remainder + freq;
        q.remainder = total % 60;
        (total / 60) as usize
    };
    let mut buf = vec![SILENCE.load(Ordering::Relaxed) as u8; samples * per];
    let cb: Callback = std::mem::transmute(ORIG_CB.load(Ordering::Relaxed));
    cb(ORIG_UD.load(Ordering::Relaxed) as *mut c_void, buf.as_mut_ptr(), buf.len() as i32);
    let mut q = QUEUE.lock().unwrap();
    q.bytes.extend(buf);
    // keep the latency bounded: more than 8 frames queued (the sound card fell behind) drops the oldest
    let max = prime_bytes() + 8 * frame_bytes();
    if q.bytes.len() > max {
        let extra = q.bytes.len() - max;
        let extra = extra - extra % per;
        q.bytes.drain(..extra);
    }
    if n % 3600 == 0 && q.underruns > 0 {
        crate::log::line(&format!("audio: {} underruns in the last minute", q.underruns));
        q.underruns = 0;
    }
}

#[no_mangle]
pub unsafe extern "C" fn SDL_PauseAudio(pause: i32) {
    PAUSED.store(pause != 0, Ordering::Relaxed);
    let real: PauseAudio = std::mem::transmute(real_fn(c"SDL_PauseAudio"));
    real(pause)
}

#[no_mangle]
pub unsafe extern "C" fn SDL_OpenAudio(desired: *mut u8, obtained: *mut u8) -> i32 {
    let real: OpenAudio = std::mem::transmute(real_fn(c"SDL_OpenAudio"));
    let percent: f32 = crate::config::get("volume").and_then(|v| v.parse().ok()).unwrap_or(100.0);
    GAIN.store((percent.clamp(0.0, 100.0) / 100.0).to_bits(), Ordering::Relaxed);
    let lockstep = crate::lockstep::enabled();
    if desired.is_null() || (percent >= 100.0 && !lockstep) { return real(desired, obtained); }
    // SDL_AudioSpec (32-bit): freq i32 @0, format u16 @4, channels u8 @6, silence u8 @7,
    // samples u16 @8, size u32 @12, callback @16, userdata @20 (24 bytes)
    let cb = std::ptr::read_unaligned(desired.add(16) as *const usize);
    if cb == 0 { return real(desired, obtained); }
    ORIG_CB.store(cb, Ordering::Relaxed);
    ORIG_UD.store(std::ptr::read_unaligned(desired.add(20) as *const usize), Ordering::Relaxed);
    let ours = if lockstep { from_queue as *const () as usize } else { scaled as *const () as usize };
    std::ptr::write_unaligned(desired.add(16) as *mut usize, ours);
    // Frame time: no `obtained`, so SDL converts to exactly what the game asked for, on every PC.
    let r = real(desired, if lockstep { std::ptr::null_mut() } else { obtained });
    std::ptr::write_unaligned(desired.add(16) as *mut usize, cb); // (the caller's struct as it was)
    if lockstep && r == 0 && !obtained.is_null() {
        std::ptr::copy_nonoverlapping(desired, obtained, 24); // what the mixer gets: what it asked for
    }
    let spec = if obtained.is_null() || lockstep { desired } else { obtained };
    let format = std::ptr::read_unaligned(spec.add(4) as *const u16);
    let channels = *spec.add(6) as u32;
    FORMAT.store(format, Ordering::Relaxed);
    FREQ.store(std::ptr::read_unaligned(spec as *const i32) as u32, Ordering::Relaxed);
    FRAME_BYTES_PER_SAMPLE.store(channels * ((format & 0xff) as u32 / 8), Ordering::Relaxed);
    SILENCE.store(*spec.add(7) as u32, Ordering::Relaxed);
    // (with no `obtained` this SDL leaves `size` at 0: samples x bytes per sample frame then)
    let size = std::ptr::read_unaligned(spec.add(12) as *const u32);
    let samples = std::ptr::read_unaligned(spec.add(8) as *const u16) as u32;
    DEVICE_BYTES.store(if size > 0 { size } else { samples * FRAME_BYTES_PER_SAMPLE.load(Ordering::Relaxed) }, Ordering::Relaxed);
    FRAME_TIME.store(lockstep && r == 0, Ordering::Relaxed);
    crate::log::line(&format!(
        "audio: {} Hz, format {format:#x}, {channels} channels, {} byte buffer, volume {percent}%{}",
        FREQ.load(Ordering::Relaxed), DEVICE_BYTES.load(Ordering::Relaxed),
        if lockstep { "; mixed in frame time, on the game loop" } else { "" }
    ));
    r
}
