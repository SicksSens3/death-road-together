//! Stage 2a: watching how the game uses time, before changing it. Counts clock calls per frame and
//! logs the pattern; fingerprints the rendered image every 60 frames (identical runs give identical
//! hashes: the record/replay test compares these).
use std::ffi::{c_char, c_void};
use std::sync::atomic::{AtomicU32, AtomicUsize, Ordering};
use std::sync::Mutex;

pub static TICKS_CALLS: AtomicU32 = AtomicU32::new(0); // this frame
pub static CLOCK_CALLS: AtomicU32 = AtomicU32::new(0);

static ORIG_TIME: AtomicUsize = AtomicUsize::new(0);
static ORIG_CLOCK: AtomicUsize = AtomicUsize::new(0);
static ORIG_LOCALTIME: AtomicUsize = AtomicUsize::new(0);

// GetTicks calls per frame -> how many frames had that many
static HIST: Mutex<Vec<(u32, u32)>> = Mutex::new(Vec::new());

unsafe extern "C" fn my_time(t: *mut i32) -> i32 {
    let v = if crate::lockstep::active() {
        let v = crate::lockstep::start_time();
        if !t.is_null() { *t = v; }
        v
    } else {
        let f: unsafe extern "C" fn(*mut i32) -> i32 = std::mem::transmute(ORIG_TIME.load(Ordering::Relaxed));
        f(t)
    };
    if crate::frame() < 2 { crate::log::line(&format!("time() -> {v} (frame {})", crate::frame())); }
    v
}

unsafe extern "C" fn my_clock() -> i32 {
    CLOCK_CALLS.fetch_add(1, Ordering::Relaxed);
    if crate::lockstep::active() { return crate::lockstep::clock_ms(); }
    let f: unsafe extern "C" fn() -> i32 = std::mem::transmute(ORIG_CLOCK.load(Ordering::Relaxed));
    f()
}

/// The local time depends on each PC's time zone: in lockstep it's UTC (gmtime) for everyone.
unsafe extern "C" fn my_localtime(t: *const i32) -> *mut c_void {
    if crate::lockstep::active() {
        let gm = GetProcAddress(LoadLibraryA(c"msvcrt.dll".as_ptr()), c"gmtime".as_ptr());
        if !gm.is_null() {
            let f: unsafe extern "C" fn(*const i32) -> *mut c_void = std::mem::transmute(gm);
            return f(t);
        }
    }
    let f: unsafe extern "C" fn(*const i32) -> *mut c_void = std::mem::transmute(ORIG_LOCALTIME.load(Ordering::Relaxed));
    f(t)
}

static INSTALLED: std::sync::Once = std::sync::Once::new();

/// The game's world: THING structs at 0x9632e0 + id * 0x304 (ids 1..599; .id u16 @0 nonzero when in use,
/// .typeid u8 @2, .subtypeid @3, .mapid @4, .pos.x/y/z f32 @0x2c, .vel @0x38, .angle @0x44). See
/// docs/re/struct_fields.txt (struct 1). dump_things = 1 logs a summary every second.
pub const THINGS: usize = 0x9632e0;
pub const THING_SIZE: usize = 0x304;
pub const THING_MAX: usize = 599;

pub fn dump_things(n: u32) {
    if n % 60 != 0 { return; }
    let mut used = 0;
    let mut maps = std::collections::BTreeMap::new();
    let mut sample = Vec::new();
    for id in 1..=THING_MAX {
        let base = THINGS + id * THING_SIZE;
        let tid = unsafe { std::ptr::read_volatile(base as *const u16) };
        if tid == 0 { continue; }
        used += 1;
        let (ty, map) = unsafe { (*((base + 2) as *const u8), *((base + 4) as *const u8)) };
        *maps.entry(map).or_insert(0) += 1;
        if sample.len() < 6 {
            let (x, y) = unsafe { (std::ptr::read_volatile((base + 0x2c) as *const f32), std::ptr::read_volatile((base + 0x30) as *const f32)) };
            sample.push(format!("#{id}(id {tid} type {ty} map {map} at {x:.0},{y:.0})"));
        }
    }
    crate::log::line(&format!("things @ frame {n}: {used} in use, per map {maps:?}; {}", sample.join(" ")));
}

/// Tests (dump_keymap = 1): ask the game's own key-to-command function (0x40ba60, key code in eax) what
/// every key does, and log the keys that do something: the game's default keyboard layout.
pub fn dump_keymap() {
    let f = 0x40ba60usize;
    let mut out = Vec::new();
    let codes = (8u32..128).chain(0x4000_0039..0x4000_0120);
    for code in codes {
        let r: u32;
        unsafe { std::arch::asm!("call {f}", f = in(reg) f, inout("eax") code => r, clobber_abi("C")); }
        if r != 0 && r != 0xffff_ffff { out.push(format!("{code:#x}->{r}")); }
    }
    crate::log::line(&format!("keymap: {}", out.join(" ")));
}

/// Hooks time, clock and localtime in prog.exe's import table (once: a second hook would make the
/// "original" our own function).
pub fn install() { INSTALLED.call_once(install_once); }

static ORIG_SYSTEM: AtomicUsize = AtomicUsize::new(0);

/// The game opens web pages (store page, socials) with system("start <url>"). In lockstep every copy
/// runs the same game, so one click would open it on every player's PC, and a test bot clicking around
/// opens dozens: in lockstep it's blocked (logged instead).
unsafe extern "C" fn my_system(cmd: *const c_char) -> i32 {
    let text = if cmd.is_null() { String::new() } else { std::ffi::CStr::from_ptr(cmd).to_string_lossy().into_owned() };
    if crate::lockstep::enabled() {
        crate::log::line(&format!("blocked the game's system(\"{text}\") (lockstep)"));
        return 0;
    }
    let f: unsafe extern "C" fn(*const c_char) -> i32 = std::mem::transmute(ORIG_SYSTEM.load(Ordering::Relaxed));
    f(cmd)
}

fn install_once() {
    unsafe {
        match crate::iat::hook("msvcrt.dll", "system", my_system as *const () as usize) {
            Some(o) => { ORIG_SYSTEM.store(o, Ordering::Relaxed); crate::log::line("system() hooked: the game can't open web pages in lockstep"); }
            None => crate::log::line("WARNING: couldn't hook system()"),
        }
        // (on this 32-bit build msvcrt's time and localtime use a 32-bit time_t)
        match crate::iat::hook("msvcrt.dll", "time", my_time as *const () as usize) {
            Some(o) => ORIG_TIME.store(o, Ordering::Relaxed),
            None => crate::log::line("probe: no msvcrt time import"),
        }
        match crate::iat::hook("msvcrt.dll", "clock", my_clock as *const () as usize) {
            Some(o) => ORIG_CLOCK.store(o, Ordering::Relaxed),
            None => crate::log::line("probe: no msvcrt clock import"),
        }
        match crate::iat::hook("msvcrt.dll", "localtime", my_localtime as *const () as usize) {
            Some(o) => ORIG_LOCALTIME.store(o, Ordering::Relaxed),
            None => crate::log::line("probe: no msvcrt localtime import"),
        }
    }
    crate::log::line("probe: watching SDL_GetTicks, time, clock, localtime");
}

/// End of a frame: fold this frame's count into the histogram; every 600 frames, log it.
pub fn end_frame(n: u32) {
    let t = TICKS_CALLS.swap(0, Ordering::Relaxed);
    let mut h = HIST.lock().unwrap();
    match h.iter_mut().find(|e| e.0 == t) {
        Some(e) => e.1 += 1,
        None => h.push((t, 1)),
    }
    if n % 600 == 0 {
        h.sort();
        crate::log::line(&format!(
            "frames {}..{}: GetTicks calls per frame (calls, frames) {:?}; clock() calls {}; GetTicks from other threads {}",
            n - 599, n, *h, CLOCK_CALLS.swap(0, Ordering::Relaxed), crate::lockstep::OTHER_CALLS.swap(0, Ordering::Relaxed)
        ));
        h.clear();
    }
}

// ---- who called (a stack walk, named by module + offset: look the offsets up in Ghidra)
extern "system" {
    fn RtlCaptureStackBackTrace(skip: u32, count: u32, frames: *mut *mut c_void, hash: *mut u32) -> u16;
    fn GetModuleHandleExA(flags: u32, addr: *const c_void, module: *mut *mut c_void) -> i32;
    fn GetModuleFileNameA(module: *mut c_void, name: *mut u8, size: u32) -> u32;
    fn GetCurrentThreadId() -> u32;
}

pub fn who_called(what: &str) {
    let mut frames = [std::ptr::null_mut(); 12];
    let n = unsafe { RtlCaptureStackBackTrace(1, 12, frames.as_mut_ptr(), std::ptr::null_mut()) } as usize;
    let mut out = format!("{what}: thread {}, stack", unsafe { GetCurrentThreadId() });
    for &f in &frames[..n] {
        let mut m = std::ptr::null_mut();
        // FROM_ADDRESS | UNCHANGED_REFCOUNT
        if unsafe { GetModuleHandleExA(0x4 | 0x2, f, &mut m) } != 0 {
            let mut name = [0u8; 260];
            let len = unsafe { GetModuleFileNameA(m, name.as_mut_ptr(), 260) } as usize;
            let full = String::from_utf8_lossy(&name[..len]).to_string();
            let short = full.rsplit(['\\', '/']).next().unwrap_or("?").to_string();
            out += &format!(" {short}+{:x}", f as usize - m as usize);
        } else {
            out += &format!(" {:x}", f as usize);
        }
    }
    crate::log::line(&out);
}

/// death_road_together.ini dump_frames = 480, 540: save those frames' pixels (frame_N.rgba: u32 w, u32 h, RGBA rows)
pub fn dump(window: *mut c_void, n: u32) {
    let Some(list) = crate::config::get("dump_frames") else { return };
    if !list.split(',').any(|x| x.trim().parse() == Ok(n)) { return; }
    dump_now(window, n);
}

/// Save this frame's pixels now (frame_N.rgba).
pub fn dump_now(window: *mut c_void, n: u32) {
    if let Some((w, h, px)) = pixels(window) {
        let mut b = Vec::with_capacity(8 + px.len());
        b.extend_from_slice(&(w as u32).to_le_bytes());
        b.extend_from_slice(&(h as u32).to_le_bytes());
        b.extend_from_slice(&px);
        let _ = std::fs::write(format!("frame_{n}.rgba"), b);
    }
}

// ---- the game's memory (prog.exe's static data: .data and .bss, where the script VM lives)
// The picture can't be trusted for this: pixels under another window are undefined in OpenGL.
extern "system" { fn GetModuleHandleA(name: *const c_char) -> *mut c_void; }

/// (start, length) of prog.exe's writable sections, from its PE header
fn state_ranges() -> Vec<(usize, usize)> {
    unsafe {
        let base = GetModuleHandleA(std::ptr::null()) as *const u8;
        let rd = |p: *const u8| std::ptr::read_unaligned(p as *const u32) as usize;
        let rd16 = |p: *const u8| std::ptr::read_unaligned(p as *const u16) as usize;
        let pe = base.add(rd(base.add(0x3C)));
        let count = rd16(pe.add(6));
        let sections = pe.add(24 + rd16(pe.add(20)));
        let mut out = Vec::new();
        for i in 0..count {
            let sh = sections.add(40 * i);
            let name = std::slice::from_raw_parts(sh, 8);
            if name.starts_with(b".data") || name.starts_with(b".bss") {
                out.push((base as usize + rd(sh.add(12)), rd(sh.add(8))));
            }
        }
        out
    }
}

/// death_road_together.ini watch = 567f60, ...: these prog.exe addresses (hex, 32-bit values), logged every
/// second. For this build (see NOTES.md) 567f60 is the game's random-number state: one draw more or less
/// on any copy and it differs.
pub fn watched() -> Option<String> {
    let list = crate::config::get("watch")?;
    let mut out = String::new();
    for a in list.split(',') {
        let Ok(addr) = usize::from_str_radix(a.trim().trim_start_matches("0x"), 16) else { continue };
        let inside = state_ranges().iter().any(|&(s, l)| addr >= s && addr + 4 <= s + l);
        if !inside { continue; } // (only the game's static data: never read anywhere else)
        let v = unsafe { std::ptr::read_unaligned(addr as *const u32) };
        out += &format!("{addr:x}={v:08x} ");
    }
    Some(out.trim_end().to_string())
}

/// A 32-bit value from prog.exe's static data (None outside it).
pub fn read_static_u32(addr: usize) -> Option<u32> {
    let inside = state_ranges().iter().any(|&(s, l)| addr >= s && addr + 4 <= s + l);
    if !inside { return None; }
    Some(unsafe { std::ptr::read_unaligned(addr as *const u32) })
}

pub fn state_hash() -> u64 {
    let mut hash: u64 = 0xcbf29ce484222325;
    for (start, len) in state_ranges() {
        let bytes = unsafe { std::slice::from_raw_parts(start as *const u64, len / 8) };
        for &w in bytes { hash = (hash ^ w).wrapping_mul(0x100000001b3); }
    }
    hash
}

/// death_road_together.ini dump_state = 600, 1200: save the static data at those frames
/// (state_N.bin: per range u32 address, u32 length, bytes) for tools/compare_state.py
pub fn dump_state(n: u32) {
    let Some(list) = crate::config::get("dump_state") else { return };
    if !list.split(',').any(|x| x.trim().parse() == Ok(n)) { return; }
    let mut b = Vec::new();
    for (start, len) in state_ranges() {
        b.extend_from_slice(&(start as u32).to_le_bytes());
        b.extend_from_slice(&(len as u32).to_le_bytes());
        b.extend_from_slice(unsafe { std::slice::from_raw_parts(start as *const u8, len) });
    }
    let _ = std::fs::write(format!("frame_state_{n}.bin"), b);
}

// ---- the picture fingerprint
type GlReadPixels = unsafe extern "system" fn(i32, i32, i32, i32, u32, u32, *mut u8);
type GetDrawableSize = unsafe extern "C" fn(*mut c_void, *mut i32, *mut i32);
extern "system" {
    fn LoadLibraryA(name: *const c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const c_char) -> *mut c_void;
}

fn pixels(window: *mut c_void) -> Option<(i32, i32, Vec<u8>)> {
    unsafe {
        let gl = LoadLibraryA(c"opengl32.dll".as_ptr());
        let sdl = LoadLibraryA(c"SDL2_real.dll".as_ptr());
        let read = GetProcAddress(gl, c"glReadPixels".as_ptr());
        let size = GetProcAddress(sdl, c"SDL_GL_GetDrawableSize".as_ptr());
        if read.is_null() || size.is_null() { return None; }
        let read: GlReadPixels = std::mem::transmute(read);
        let size: GetDrawableSize = std::mem::transmute(size);
        let (mut w, mut h) = (0, 0);
        size(window, &mut w, &mut h);
        if w <= 0 || h <= 0 { return None; }
        let mut px = vec![0u8; (w * h * 4) as usize];
        read(0, 0, w, h, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, px.as_mut_ptr());
        Some((w, h, px))
    }
}

pub fn fingerprint(window: *mut c_void) -> Option<u64> {
    let (_, _, px) = pixels(window)?;
    {
        let mut hash: u64 = 0xcbf29ce484222325; // FNV-1a
        for b in px {
            hash ^= b as u64;
            hash = hash.wrapping_mul(0x100000001b3);
        }
        Some(hash)
    }
}

/// Logs the first access violations in prog.exe (the game turns them into its "DEATH ERROR: RISKY CODE"
/// screen): where, which address, the registers and code addresses on the stack.
pub fn install_crash_log() {
    extern "system" { fn AddVectoredExceptionHandler(first: u32, f: unsafe extern "system" fn(*mut *mut u8) -> i32) -> *mut c_void; }
    static SEEN: AtomicU32 = AtomicU32::new(0);
    unsafe extern "system" fn handler(ptrs: *mut *mut u8) -> i32 {
        let (rec, ctx) = (*ptrs, *ptrs.add(1));
        let rd = |p: *mut u8, o: usize| std::ptr::read_unaligned(p.add(o) as *const u32);
        let code = rd(rec, 0);
        let eip = rd(ctx, 0xb8);
        if code != 0xC000_0005 || SEEN.fetch_add(1, Ordering::Relaxed) >= 3 { return 0; }
        let esp = rd(ctx, 0xc4) as usize;
        let mut calls = Vec::new();
        for k in 0..256 {
            let v = std::ptr::read_unaligned((esp + k * 4) as *const u32);
            if (0x401000..0x4d1000).contains(&v) || (0x6000_0000..0x8000_0000).contains(&v) { calls.push(format!("{v:x}")); if calls.len() >= 16 { break; } }
        }
        crate::log::line(&format!("CRASH at {eip:#x}: {} {:#x}; eax {:x} ebx {:x} ecx {:x} edx {:x} esi {:x} edi {:x} ebp {:x} esp {:x}; stack code: {}",
            if rd(rec, 0x14) == 1 { "write" } else { "read" }, rd(rec, 0x18),
            rd(ctx, 0xb0), rd(ctx, 0xa4), rd(ctx, 0xac), rd(ctx, 0xa8), rd(ctx, 0xa0), rd(ctx, 0x9c), rd(ctx, 0xb4), esp, calls.join(" ")));
        0 // the game's own handler goes on
    }
    unsafe { AddVectoredExceptionHandler(1, handler); }
}

/// Tests (dump_handles = frame): at that frame, log the things' script handles (.fx .cyoa .events .action
/// .user_word, 0x8c-0xa0) and every .bss word that points near them (to find the script heap's base).
pub fn dump_handles(n: u32) {
    let at: u32 = match crate::config::get("dump_handles").and_then(|v| v.trim().parse().ok()) { Some(v) => v, None => return };
    if n != at { return; }
    unsafe { let _ = std::fs::write("things.bin", std::slice::from_raw_parts(THINGS as *const u8, 600 * THING_SIZE)); }
    let mut hs = Vec::new();
    let (mut lo, mut hi) = (u32::MAX, 0u32);
    for id in 1..=THING_MAX {
        let b = THINGS + id * THING_SIZE;
        unsafe {
            if std::ptr::read_volatile(b as *const u16) == 0 { continue; }
            let v: Vec<u32> = [0x8c, 0x94, 0x98, 0x9c, 0xa0].iter().map(|o| *((b + o) as *const u32)).collect();
            for x in &v { if *x > 0x100000 { lo = lo.min(*x); hi = hi.max(*x); } }
            if hs.len() < 12 { hs.push(format!("#{id}:{}", v.iter().map(|x| format!("{x:x}")).collect::<Vec<_>>().join(","))); }
        }
    }
    crate::log::line(&format!("handles @ {n}: range {lo:x}..{hi:x}; {}", hs.join(" ")));
    let mut near = Vec::new();
    let (a, z) = (lo.saturating_sub(0x400000), hi.saturating_add(0x400000));
    let mut addr = 0x4d1000usize;
    while addr < 0xa42000 {
        if addr == 0x50c000 { }
        let v = unsafe { std::ptr::read_volatile(addr as *const u32) };
        if v >= a && v <= z && !(THINGS..THINGS + 600 * THING_SIZE).contains(&addr) { near.push(format!("{addr:x}={v:x}")); }
        addr += 4;
        if addr == 0x4d2000 { addr = 0x50c000; }
    }
    crate::log::line(&format!("handles @ {n}: {} globals near: {}", near.len(), near.iter().take(80).cloned().collect::<Vec<_>>().join(" ")));
}

/// Maps: a table at 0x86dbc0 (0x34 bytes each, up to 255; the current one's index at 0x86dba4, its
/// address at 0x4d14b0). A map: +4 its tiles (heap), +8 width, +0xc height; a tile is 0x110 bytes
/// (struct 4 in docs/re/struct_fields.txt), tile (x, y) at tiles + (y * w + x) * 0x110.
pub const MAPS: usize = 0x86dbc0;
pub const MAP_SIZE: usize = 0x34;
pub const TILE_SIZE: usize = 0x110;

/// Tests (dump_maps = frame): log every map in use and write maps.bin (the table, then each map's tiles).
pub fn dump_maps(n: u32) {
    let at: u32 = match crate::config::get("dump_maps").and_then(|v| v.trim().parse().ok()) { Some(v) => v, None => return };
    if n != at { return; }
    let mut out = Vec::new();
    let mut said = Vec::new();
    unsafe {
        out.extend_from_slice(std::slice::from_raw_parts(MAPS as *const u8, 255 * MAP_SIZE));
        for k in 0..255 {
            let m = MAPS + k * MAP_SIZE;
            let (tiles, w, h) = (*((m + 4) as *const u32) as usize, *((m + 8) as *const i32), *((m + 0xc) as *const i32));
            if tiles == 0 || w <= 0 || h <= 0 || w > 4096 || h > 4096 { continue; }
            said.push(format!("#{k}: {w}x{h} at {tiles:x}"));
            out.extend_from_slice(&(k as u32).to_le_bytes());
            out.extend_from_slice(std::slice::from_raw_parts(tiles as *const u8, (w * h) as usize * TILE_SIZE));
        }
        crate::log::line(&format!("maps @ {n}: current #{} ; {}", *(0x86dba4 as *const u32), said.join(", ")));
    }
    let _ = std::fs::write("maps.bin", out);
}
