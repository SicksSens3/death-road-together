//! The lobby screen, drawn like the game: at the game's resolution (426x240 "game pixels", shown 3x
//! with no smoothing), in the game's own pixel font (gfx/fonts/font6x8.png, read from the player's own
//! copy of the game at runtime: nothing of the game ships with the mod), with the game's look: blue
//! striped buttons with a light top edge, gold corner brackets on the one under the mouse, dark panels
//! with grey borders, a dark purple title bar. No Windows controls: our own buttons, list and text box.
use std::ffi::{c_char, c_void};
use std::sync::Mutex;

pub const W: i32 = 426;
pub const H: i32 = 240;
pub const SCALE: i32 = 3;

pub const ID_INVITE: usize = 1; pub const ID_OPEN: usize = 2; pub const ID_START: usize = 3; pub const ID_COPY: usize = 4;
pub const ID_JOIN: usize = 5; pub const ID_OFFLINE: usize = 6; pub const ID_SEND: usize = 7; pub const ID_EXIT: usize = 8;
pub const ID_UPDATE: usize = 9;
const ID_CODE: usize = 10;
const ID_FRIEND0: usize = 100; // friend rows: 100 + index
const ID_UP: usize = 20;       // friends list: scroll up / down
const ID_DOWN: usize = 21;

#[derive(Clone, Default)]
pub struct View { pub slots: [(String, bool); 4], pub status: String, pub open: bool, pub host: bool, pub friends: Vec<String>, pub update: Option<String> }

struct Ui {
    hwnd: usize,
    view: View,
    hover: usize,
    focus_code: bool,
    code: String,
    selected: Option<usize>,
    friend_scroll: usize,
    commands: Vec<usize>,
    font: Option<Font>,
    canvas: Vec<u32>,
    dirty: bool,
}
static UI: Mutex<Option<Ui>> = Mutex::new(None);

// ---------------------------------------------------------------- the game's font
struct Font { glyphs: Vec<(u8, [u8; 8])> } // per ASCII code: width, 8 rows of bits (bit 7 = leftmost)

#[repr(C)] struct StartupInput { version: u32, callback: usize, no_thread: i32, no_codecs: i32 }
#[repr(C)] struct GpRect { x: i32, y: i32, w: i32, h: i32 }
#[repr(C)] struct BitmapData { w: u32, h: u32, stride: i32, format: i32, scan0: *mut u8, reserved: usize }

extern "system" {
    fn LoadLibraryA(n: *const c_char) -> *mut c_void;
    fn GetProcAddress(m: *mut c_void, n: *const c_char) -> *mut c_void;
}

/// gfx/fonts/font6x8.png: a 16x16 grid of 9x9 cells (8x8 glyph + a 1-pixel grid line), ASCII order;
/// white pixels are the glyph. Read through GDI+ (part of Windows).
unsafe fn load_font() -> Option<Font> {
    let g = LoadLibraryA(c"gdiplus.dll".as_ptr());
    if g.is_null() { return None; }
    macro_rules! f { ($t:ty, $n:expr) => {{ let p = GetProcAddress(g, $n.as_ptr()); if p.is_null() { return None; } std::mem::transmute::<_, $t>(p) }} }
    let startup: unsafe extern "system" fn(*mut usize, *const StartupInput, *mut c_void) -> i32 = f!(_, c"GdiplusStartup");
    let from_file: unsafe extern "system" fn(*const u16, *mut usize) -> i32 = f!(_, c"GdipCreateBitmapFromFile");
    let lock: unsafe extern "system" fn(usize, *const GpRect, u32, i32, *mut BitmapData) -> i32 = f!(_, c"GdipBitmapLockBits");
    let unlock: unsafe extern "system" fn(usize, *mut BitmapData) -> i32 = f!(_, c"GdipBitmapUnlockBits");
    let dispose: unsafe extern "system" fn(usize) -> i32 = f!(_, c"GdipDisposeImage");
    let mut token = 0usize;
    if startup(&mut token, &StartupInput { version: 1, callback: 0, no_thread: 0, no_codecs: 0 }, std::ptr::null_mut()) != 0 { return None; }
    let path: Vec<u16> = "gfx\\fonts\\font6x8.png".encode_utf16().chain(std::iter::once(0)).collect();
    let mut bmp = 0usize;
    if from_file(path.as_ptr(), &mut bmp) != 0 || bmp == 0 { return None; }
    let mut data: BitmapData = std::mem::zeroed();
    if lock(bmp, &GpRect { x: 0, y: 0, w: 145, h: 145 }, 1, 0x26200A, &mut data) != 0 { dispose(bmp); return None; }
    let px = |x: usize, y: usize| -> u32 { std::ptr::read_unaligned(data.scan0.add(y * data.stride as usize + x * 4) as *const u32) };
    let mut glyphs = vec![(0u8, [0u8; 8]); 128];
    for code in 32..128usize {
        let (cx, cy) = (1 + (code % 16) * 9, 1 + (code / 16) * 9);
        let mut rows = [0u8; 8];
        let mut width = 0;
        for y in 0..8 {
            for x in 0..8 {
                let p = px(cx + x, cy + y);
                let (a, r, gg) = (p >> 24, p >> 16 & 255, p >> 8 & 255);
                if a > 128 && r > 200 && gg > 200 { rows[y] |= 0x80 >> x; width = width.max(x + 1); }
            }
        }
        glyphs[code] = (if code == 32 { 3 } else { width as u8 }, rows);
    }
    unlock(bmp, &mut data);
    dispose(bmp);
    Some(Font { glyphs })
}

/// The game's font glyphs (width, 8 rows), loaded once: for the in-game overlay too.
pub fn glyphs() -> &'static [(u8, [u8; 8])] {
    static G: std::sync::OnceLock<Vec<(u8, [u8; 8])>> = std::sync::OnceLock::new();
    G.get_or_init(|| unsafe { load_font() }.map(|f| f.glyphs).unwrap_or_default())
}

// ---------------------------------------------------------------- drawing into the canvas
const fn rgb(r: u32, g: u32, b: u32) -> u32 { r << 16 | g << 8 | b }

fn rect(c: &mut [u32], x: i32, y: i32, w: i32, h: i32, color: u32) {
    for yy in y.max(0)..(y + h).min(H) { for xx in x.max(0)..(x + w).min(W) { c[(yy * W + xx) as usize] = color; } }
}

fn text_width(f: &Option<Font>, s: &str) -> i32 {
    let Some(f) = f else { return s.len() as i32 * 6 };
    s.bytes().map(|b| f.glyphs.get(b as usize).map_or(4, |g| g.0 as i32 + 1)).sum::<i32>() - 1
}

/// Text in the game's font, with the game's 1-pixel dark drop shadow.
fn text(c: &mut [u32], f: &Option<Font>, x: i32, y: i32, s: &str, color: u32) {
    let Some(font) = f else { return };
    for (ox, oy, col) in [(1, 1, rgb(10, 10, 16)), (0, 0, color)] {
        let mut cx = x + ox;
        for b in s.bytes() {
            let (gw, rows) = font.glyphs.get(b as usize).copied().unwrap_or((3, [0; 8]));
            for (r, bits) in rows.iter().enumerate() {
                for k in 0..8 { if bits & (0x80 >> k) != 0 { rect(c, cx + k, y + oy + r as i32, 1, 1, col); } }
            }
            cx += gw as i32 + 1;
        }
    }
}

fn center(c: &mut [u32], f: &Option<Font>, x: i32, y: i32, w: i32, h: i32, s: &str, color: u32) {
    text(c, f, x + (w - text_width(f, s)) / 2, y + (h - 8) / 2 + 1, s, color);
}

/// A dark panel with the game's grey double border.
fn panel(c: &mut [u32], x: i32, y: i32, w: i32, h: i32) {
    rect(c, x, y, w, h, rgb(18, 18, 20));
    rect(c, x + 1, y + 1, w - 2, h - 2, rgb(120, 120, 124));
    rect(c, x + 2, y + 2, w - 4, h - 4, rgb(30, 30, 32));
    rect(c, x + 3, y + 3, w - 6, h - 6, rgb(34, 34, 35));
}

/// The game's blue button: dark outline, light top edge, horizontal stripes darkening downwards.
fn button(c: &mut [u32], f: &Option<Font>, x: i32, y: i32, w: i32, h: i32, label: &str, hot: bool, dim: bool) {
    rect(c, x, y, w, h, rgb(14, 18, 30));
    let (top, bottom) = if hot { ((150, 175, 240), (70, 90, 170)) } else { ((60, 120, 190), (30, 70, 140)) };
    for yy in 1..h - 1 {
        let t = (yy - 1) as f32 / (h - 2).max(1) as f32;
        let band = ((t * 5.0) as i32) as f32 / 5.0; // stripes, like the game's
        let mix = |a: u32, b: u32| (a as f32 + (b as f32 - a as f32) * band) as u32;
        rect(c, x + 1, y + yy, w - 2, 1, rgb(mix(top.0, bottom.0), mix(top.1, bottom.1), mix(top.2, bottom.2)));
    }
    rect(c, x + 1, y + 1, w - 2, 1, if hot { rgb(230, 235, 255) } else { rgb(110, 165, 225) });
    if hot { // white frame + gold corner brackets, like the game's selected button
        for (xx, yy, ww, hh) in [(x, y, w, 1), (x, y + h - 1, w, 1), (x, y, 1, h), (x + w - 1, y, 1, h)] { rect(c, xx, yy, ww, hh, rgb(240, 240, 240)); }
        for (cx, cy, dx, dy) in [(x - 2, y - 2, 1, 1), (x + w + 1, y - 2, -1, 1), (x - 2, y + h + 1, 1, -1), (x + w + 1, y + h + 1, -1, -1)] {
            for i in 0..5 {
                rect(c, cx + i * dx, cy, 1, 1, rgb(214, 160, 30)); rect(c, cx, cy + i * dy, 1, 1, rgb(214, 160, 30));
                rect(c, cx + i * dx + dx, cy + dy, 1, 1, rgb(120, 80, 10)); rect(c, cx + dx, cy + i * dy + dy, 1, 1, rgb(120, 80, 10));
            }
        }
    }
    center(c, f, x, y, w, h, label, if dim { rgb(120, 130, 150) } else { rgb(245, 245, 245) });
}

pub fn player_color(k: usize) -> u32 {
    [rgb(255, 186, 27), rgb(194, 24, 255), rgb(7, 236, 255), rgb(58, 255, 138)][k % 4] // the game's P1-P4
}

// the layout (game pixels): every clickable thing and its rectangle
fn layout(v: &View) -> Vec<(usize, i32, i32, i32, i32)> {
    let mut l = vec![
        (ID_INVITE, 108, 66, 100, 15), (ID_OPEN, 218, 66, 100, 15),
        (ID_START, 10, 116, 140, 17), (ID_COPY, 10, 137, 140, 17), (ID_OFFLINE, 10, 158, 140, 17), (ID_EXIT, 10, 179, 140, 17),
        (ID_CODE, 196, 128, 150, 14), (ID_JOIN, 352, 128, 64, 14),
        (ID_SEND, 352, 160, 64, 14),
    ];
    if v.update.is_some() { l.push((ID_UPDATE, 296, 97, 122, 14)); }
    l
}

/// The friend rows shown (4 at a time, from `scroll`), and the scroll arrows when the list is longer.
fn friend_rows(v: &View, scroll: usize) -> Vec<(usize, i32, i32, i32, i32)> {
    let mut l = Vec::new();
    for (row, i) in (scroll..v.friends.len().min(scroll + 4)).enumerate() { l.push((ID_FRIEND0 + i, 199, 162 + row as i32 * 9, 134, 9)); }
    if v.friends.len() > 4 { l.push((ID_UP, 335, 161, 10, 17)); l.push((ID_DOWN, 335, 179, 10, 17)); }
    l
}

fn paint(ui: &mut Ui) {
    let f = &ui.font;
    let v = ui.view.clone();
    let c = &mut ui.canvas;
    // night sky and two rows of hills, like the title screen
    for y in 0..H {
        let t = y as f32 / H as f32;
        rect(c, 0, y, W, 1, rgb((14.0 + 10.0 * t) as u32, (34.0 + 18.0 * t) as u32, (48.0 + 10.0 * t) as u32));
    }
    for x in 0..W {
        let back = 104 + ((x as f32 * 0.09).sin() * 5.0 + (x as f32 * 0.031).sin() * 7.0) as i32;
        rect(c, x, back, 1, H - back, rgb(160, 140, 120));
        rect(c, x, back + 2, 1, H - back, rgb(96, 128, 104));
        let front = 214 + ((x as f32 * 0.05).sin() * 4.0 + (x as f32 * 0.13).sin() * 2.0) as i32;
        rect(c, x, front, 1, H - front, rgb(10, 12, 16));
    }
    // title bar
    rect(c, 0, 0, W, 13, rgb(40, 20, 44));
    rect(c, 0, 12, W, 1, rgb(16, 8, 18));
    center(c, f, 0, 0, W, 13, "- DEATH ROAD TOGETHER -", rgb(240, 240, 240));
    // the four slots: header (LEADER 1 / BUDDY n + name) and a card with the player's color underline
    for i in 0..4 {
        let x = 8 + i as i32 * 104;
        let (name, filled) = &v.slots[i];
        button(c, f, x, 18, 98, 13, &if i == 0 { "LEADER 1".to_string() } else { format!("BUDDY {}", i + 1) }, false, false);
        panel(c, x, 33, 98, 28);
        if *filled {
            let mut n = name.clone();
            while text_width(f, &n) > 88 && n.len() > 1 { n.pop(); }
            center(c, f, x, 34, 98, 14, &n, rgb(245, 245, 245));
            // the player's color, as a highlighter stroke under the name
            let tw = text_width(f, &n).min(88);
            let ux = x + (98 - tw) / 2;
            rect(c, ux - 1, 49, tw + 2, 2, player_color(i));
            rect(c, ux + 1, 51, tw - 2, 1, player_color(i));
        } else {
            center(c, f, x, 34, 98, 26, if i == 0 { "..." } else { "Empty" }, rgb(140, 150, 165));
        }
    }
    panel(c, 193, 158, 156, 41); // behind the friends list
    let mut items = layout(&v);
    items.extend(friend_rows(&v, ui.friend_scroll));
    let hover = ui.hover;
    for &(id, x, y, w, h) in &items {
        let hot = hover == id;
        match id {
            ID_CODE => {
                panel(c, x - 3, y - 3, w + 6, h + 6);
                let caret = if ui.focus_code { "_" } else { "" };
                let shown = if ui.code.is_empty() && !ui.focus_code { "paste a code".to_string() } else { format!("{}{caret}", ui.code) };
                text(c, f, x + 2, y + 3, &shown, if ui.code.is_empty() && !ui.focus_code { rgb(110, 115, 125) } else { rgb(245, 245, 245) });
            }
            ID_UP | ID_DOWN => {
                button(c, f, x, y, w, h, if id == ID_UP { "^" } else { "v" }, hot, false);
            }
            id if id >= ID_FRIEND0 => {
                let k = id - ID_FRIEND0;
                if ui.selected == Some(k) { rect(c, x, y, w, h, rgb(60, 120, 190)); } else if hot { rect(c, x, y, w, h, rgb(50, 50, 56)); }
                let mut n = v.friends[k].clone();
                while text_width(f, &n) > w - 4 && n.len() > 1 { n.pop(); }
                text(c, f, x + 2, y + 1, &n, rgb(235, 235, 235));
            }
            _ => {
                let label = match id {
                    ID_INVITE => "INVITE FRIENDS", ID_OPEN => if v.open { "OPEN LOBBY: ON" } else { "OPEN LOBBY: OFF" },
                    ID_START => "START GAME", ID_COPY => "COPY CODE", ID_OFFLINE => "PLAY OFFLINE", ID_EXIT => "EXIT",
                    ID_JOIN => "JOIN", ID_SEND => "INVITE", _ => "",
                };
                let update_label = v.update.as_ref().map(|t| format!("UPDATE TO {t}")).unwrap_or_default();
                let label = if id == ID_UPDATE { update_label.as_str() } else { label };
                let dim = (id == ID_START || id == ID_OPEN) && !v.host;
                button(c, f, x, y, w, h, label, hot && !dim, dim);
            }
        }
    }
    // labels, the friends panel, the status line
    text(c, f, 196, 116, "JOIN CODE", rgb(220, 220, 225));
    text(c, f, 196, 149, "FRIENDS ONLINE", rgb(220, 220, 225));
    if v.friends.is_empty() { text(c, f, 200, 165, "press INVITE FRIENDS", rgb(110, 115, 125)); }
    center(c, f, 150, 86, 276, 12, "a DRtC Online mod", rgb(200, 200, 210));
    rect(c, 0, H - 13, W, 13, rgb(16, 16, 20));
    let mut s = v.status.clone();
    while text_width(f, &s) > W - 8 && s.len() > 1 { s.pop(); }
    text(c, f, 4, H - 11, &s, rgb(235, 235, 235));
}

// ---------------------------------------------------------------- the window
#[repr(C)] struct WndClassEx { size: u32, style: u32, proc_: usize, cls: i32, wnd: i32, inst: usize, icon: usize, cursor: usize, bg: usize, menu: usize, name: *const u16, icon_sm: usize }
#[repr(C)] struct Msg { hwnd: usize, msg: u32, w: usize, l: isize, time: u32, x: i32, y: i32 }
#[repr(C)] struct Paint { hdc: usize, erase: i32, rc: [i32; 4], restore: i32, inc: i32, reserved: [u8; 32] }
#[repr(C)] struct BitmapInfo { size: u32, w: i32, h: i32, planes: u16, bits: u16, compression: u32, image: u32, xppm: i32, yppm: i32, used: u32, important: u32 }

#[link(name = "gdi32")] extern "system" {
    fn StretchDIBits(dc: usize, x: i32, y: i32, w: i32, h: i32, sx: i32, sy: i32, sw: i32, sh: i32, bits: *const c_void, info: *const BitmapInfo, usage: u32, rop: u32) -> i32;
}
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
    fn BeginPaint(h: usize, p: *mut Paint) -> usize;
    fn EndPaint(h: usize, p: *const Paint) -> i32;
    fn InvalidateRect(h: usize, r: *const c_void, erase: i32) -> i32;
    fn ShowWindow(h: usize, c: i32) -> i32;
    fn SetWindowPos(h: usize, after: usize, x: i32, y: i32, cx: i32, cy: i32, flags: u32) -> i32;
    fn SetForegroundWindow(h: usize) -> i32;
    fn AdjustWindowRect(r: *mut [i32; 4], style: u32, menu: i32) -> i32;
    fn OpenClipboard(h: usize) -> i32;
    fn EmptyClipboard() -> i32;
    fn SetClipboardData(f: u32, h: usize) -> usize;
    fn GetClipboardData(f: u32) -> usize;
    fn CloseClipboard() -> i32;
    fn GlobalAlloc(f: u32, n: usize) -> usize;
    fn GlobalLock(h: usize) -> *mut u16;
    fn GlobalUnlock(h: usize) -> i32;
}

fn wide(s: &str) -> Vec<u16> { s.encode_utf16().chain(std::iter::once(0)).collect() }

fn hit(v: &View, scroll: usize, x: i32, y: i32) -> usize {
    let (gx, gy) = (x / SCALE, y / SCALE);
    let mut all = layout(v);
    all.extend(friend_rows(v, scroll));
    all.iter().find(|&&(_, rx, ry, rw, rh)| gx >= rx && gx < rx + rw && gy >= ry && gy < ry + rh).map_or(0, |e| e.0)
}

unsafe extern "system" fn wnd_proc(h: usize, m: u32, wp: usize, lp: isize) -> isize {
    match m {
        0x000F => { // WM_PAINT: the canvas, 3x, no smoothing
            let mut ps: Paint = std::mem::zeroed();
            let dc = BeginPaint(h, &mut ps);
            if let Some(ui) = UI.lock().unwrap().as_ref() {
                let info = BitmapInfo { size: 40, w: W, h: -H, planes: 1, bits: 32, compression: 0, image: 0, xppm: 0, yppm: 0, used: 0, important: 0 };
                StretchDIBits(dc, 0, 0, W * SCALE, H * SCALE, 0, 0, W, H, ui.canvas.as_ptr() as *const c_void, &info, 0, 0x00CC_0020);
            }
            EndPaint(h, &ps);
            0
        }
        0x0200 => { // WM_MOUSEMOVE
            let (x, y) = ((lp & 0xffff) as i16 as i32, (lp >> 16 & 0xffff) as i16 as i32);
            if let Some(ui) = UI.lock().unwrap().as_mut() {
                let now = hit(&ui.view, ui.friend_scroll, x, y);
                if now != ui.hover { ui.hover = now; ui.dirty = true; }
            }
            0
        }
        0x0201 => { // WM_LBUTTONDOWN
            let (x, y) = ((lp & 0xffff) as i16 as i32, (lp >> 16 & 0xffff) as i16 as i32);
            if let Some(ui) = UI.lock().unwrap().as_mut() {
                let id = hit(&ui.view, ui.friend_scroll, x, y);
                ui.focus_code = id == ID_CODE;
                let max = ui.view.friends.len().saturating_sub(4);
                if id == ID_UP { ui.friend_scroll = ui.friend_scroll.saturating_sub(1); }
                else if id == ID_DOWN { ui.friend_scroll = (ui.friend_scroll + 1).min(max); }
                else if id >= ID_FRIEND0 { ui.selected = Some(id - ID_FRIEND0); }
                else if id != 0 && id != ID_CODE { ui.commands.push(id); }
                ui.dirty = true;
            }
            0
        }
        0x020A => { // WM_MOUSEWHEEL: scroll the friends list
            let delta = (wp >> 16) as i16;
            if let Some(ui) = UI.lock().unwrap().as_mut() {
                let max = ui.view.friends.len().saturating_sub(4);
                ui.friend_scroll = if delta > 0 { ui.friend_scroll.saturating_sub(1) } else { (ui.friend_scroll + 1).min(max) };
                ui.dirty = true;
            }
            0
        }
        0x0102 => { // WM_CHAR: the join code box (digits; Ctrl+V pastes; Enter joins)
            let ch = wp as u32;
            let paste = if ch == 0x16 { clipboard_text(h) } else { None };
            if let Some(ui) = UI.lock().unwrap().as_mut() {
                if ui.focus_code || ch == 0x16 {
                    ui.focus_code = true;
                    match ch {
                        8 => { ui.code.pop(); }
                        13 => ui.commands.push(ID_JOIN),
                        0x16 => if let Some(t) = paste { ui.code = t.chars().filter(|c| c.is_ascii_digit()).take(20).collect(); },
                        c if (b'0' as u32..=b'9' as u32).contains(&c) && ui.code.len() < 20 => ui.code.push(char::from_u32(c).unwrap()),
                        _ => {}
                    }
                    ui.dirty = true;
                }
            }
            0
        }
        0x0010 => { if let Some(ui) = UI.lock().unwrap().as_mut() { ui.commands.push(ID_EXIT); } 0 } // WM_CLOSE
        _ => DefWindowProcW(h, m, wp, lp),
    }
}

unsafe fn clipboard_text(h: usize) -> Option<String> {
    if OpenClipboard(h) == 0 { return None; }
    let g = GetClipboardData(13);
    let out = if g == 0 { None } else {
        let p = GlobalLock(g);
        let mut n = 0; while *p.add(n) != 0 && n < 256 { n += 1; }
        let s = String::from_utf16_lossy(std::slice::from_raw_parts(p, n));
        GlobalUnlock(g);
        Some(s)
    };
    CloseClipboard();
    out
}

pub fn copy(s: &str) {
    unsafe {
        let h = UI.lock().unwrap().as_ref().map_or(0, |u| u.hwnd);
        let t = wide(s);
        if OpenClipboard(h) == 0 { return; }
        EmptyClipboard();
        let g = GlobalAlloc(2, t.len() * 2);
        let p = GlobalLock(g);
        std::ptr::copy_nonoverlapping(t.as_ptr(), p, t.len());
        GlobalUnlock(g);
        SetClipboardData(13, g);
        CloseClipboard();
    }
}

pub fn open() {
    unsafe {
        let inst = GetModuleHandleW(std::ptr::null());
        let class = wide("DeathRoadTogetherLobby");
        let wc = WndClassEx { size: std::mem::size_of::<WndClassEx>() as u32, style: 3, proc_: wnd_proc as *const () as usize, cls: 0, wnd: 0, inst,
            icon: 0, cursor: LoadCursorW(0, 32512), bg: 0, menu: 0, name: class.as_ptr(), icon_sm: 0 };
        RegisterClassExW(&wc);
        let style = 0x00CA_0000u32; // caption, system menu, minimize box
        let mut r = [0, 0, W * SCALE, H * SCALE];
        AdjustWindowRect(&mut r, style, 0);
        let font = load_font();
        if font.is_none() { crate::log::line("lobby: couldn't read the game's font (gfx/fonts/font6x8.png)"); }
        *UI.lock().unwrap() = Some(Ui { hwnd: 0, view: View::default(), hover: 0, focus_code: false, code: String::new(), selected: None,
            friend_scroll: 0, commands: Vec::new(), font, canvas: vec![0; (W * H) as usize], dirty: true });
        let hwnd = CreateWindowExW(0, class.as_ptr(), wide("Death Road Together - Lobby").as_ptr(), style | 0x1000_0000,
            120, 80, r[2] - r[0], r[3] - r[1], 0, 0, inst, 0);
        if let Some(ui) = UI.lock().unwrap().as_mut() { ui.hwnd = hwnd; }
        ShowWindow(hwnd, 5);
        // always in front: the game's own window may already be up (even fullscreen) and would hide us
        SetWindowPos(hwnd, -1isize as usize, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0040); // HWND_TOPMOST, no move/size, show
        SetForegroundWindow(hwnd);
    }
}

/// Windows messages, and a repaint when something changed.
pub fn pump() {
    unsafe {
        let mut m: Msg = std::mem::zeroed();
        while PeekMessageW(&mut m, 0, 0, 0, 1) != 0 { TranslateMessage(&m); DispatchMessageW(&m); }
        let mut g = UI.lock().unwrap();
        if let Some(ui) = g.as_mut() {
            if ui.dirty {
                ui.dirty = false;
                paint(ui);
                let h = ui.hwnd;
                drop(g);
                InvalidateRect(h, std::ptr::null(), 0);
            }
        }
    }
}

pub fn set_view(v: View) {
    if let Some(ui) = UI.lock().unwrap().as_mut() {
        if ui.selected.map_or(false, |s| s >= v.friends.len()) { ui.selected = None; }
        ui.friend_scroll = ui.friend_scroll.min(v.friends.len().saturating_sub(4));
        let changed = ui.view.slots != v.slots || ui.view.status != v.status || ui.view.open != v.open || ui.view.host != v.host || ui.view.friends != v.friends || ui.view.update != v.update;
        if changed { ui.view = v; ui.dirty = true; }
    }
}
pub fn view() -> View { UI.lock().unwrap().as_ref().map(|u| u.view.clone()).unwrap_or_default() }
pub fn commands() -> Vec<usize> { UI.lock().unwrap().as_mut().map(|u| std::mem::take(&mut u.commands)).unwrap_or_default() }
pub fn push_command(id: usize) { if let Some(u) = UI.lock().unwrap().as_mut() { u.commands.push(id); } }
pub fn code() -> String { UI.lock().unwrap().as_ref().map(|u| u.code.clone()).unwrap_or_default() }
pub fn selected_friend() -> Option<usize> { UI.lock().unwrap().as_ref().and_then(|u| u.selected) }
/// Tests: scroll the friends list (lobby_test_scroll = n).
pub fn scroll_to(n: usize) { if let Some(u) = UI.lock().unwrap().as_mut() { u.friend_scroll = n.min(u.view.friends.len().saturating_sub(4)); u.selected = Some(n + 1); u.dirty = true; } }
pub fn hwnd() -> usize { UI.lock().unwrap().as_ref().map_or(0, |u| u.hwnd) }

/// For tests (lobby_shot = file): the screen as it is now, in the frame-dump format (u32 w, u32 h,
/// RGBA rows bottom-up) that tools/rgba_to_png.py reads.
pub fn save_shot(path: &str) {
    let g = UI.lock().unwrap();
    let Some(ui) = g.as_ref() else { return };
    let mut b = Vec::with_capacity(8 + (W * H * 4) as usize);
    b.extend_from_slice(&(W as u32).to_le_bytes());
    b.extend_from_slice(&(H as u32).to_le_bytes());
    for y in (0..H).rev() {
        for x in 0..W { let p = ui.canvas[(y * W + x) as usize]; b.extend_from_slice(&[(p >> 16) as u8, (p >> 8) as u8, p as u8, 255]); }
    }
    let _ = std::fs::write(path, b);
}

pub fn close() {
    let h = hwnd();
    unsafe { if h != 0 { DestroyWindow(h); } }
    pump();
    *UI.lock().unwrap() = None;
}
