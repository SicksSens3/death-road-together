//! Voting on event choices, for 2 to 4 players online. In-game events only: the game's own menus
//! (game select, save slots, quit, stats...) use the same native menu, and only the host picks there.
//!
//! The game's event menu (cyoa) is native code in prog.exe (build 26825145):
//!   0x96285c  number of choices (up to 4)
//!   0x962a3c  the cursor (which choice is highlighted)
//!   0x962a40  the confirm countdown: a click sets it to the click-speed byte at 0x962a24; when it
//!             reaches 1, the choice under the cursor becomes the pick (0x962a44) and its handler runs
//!   0x962a70  the frame (0x530320) the menu was last shown; 0x4069e0() == 0x4d1344 on the menu screen
//!   0x962848 / 0x96284c  event text characters shown / in all: the buttons show once they're equal
//!             (until then pads go to the game: A finishes the text, as usual)
//!
//! While a menu is open, players' pads go to the vote instead of the game: up/down moves your own
//! vote, A locks it in, B takes it back. When everyone has locked in, the most votes win; a tie
//! rolls a d20 per tied choice (rolling again on a tie), from random numbers seeded by the frame and
//! the votes, so every copy rolls the same. The winner is then "clicked" the way the game's own button
//! does it: cursor and countdown written on the same frame on every copy. Each copy draws the vote:
//! colored player cards, and a stamp in the voter's color on the choice they picked.
use crate::pad::{Pad, MAX_FAKE};
use std::sync::Mutex;

const FRAME: usize = 0x530320;
const COUNT: usize = 0x96285c;
const CURSOR: usize = 0x962a3c;
const CONFIRM: usize = 0x962a40;
const CLICK_SPEED: usize = 0x962a24;
const SHOWN_AT: usize = 0x962a70;
const TITLE: usize = 0x961460;      // the menu's title (cyoa-title!: 40 bytes)
const TEXT_SHOWN: usize = 0x962848; // characters of the event text shown so far
const TEXT_TOTAL: usize = 0x96284c; // ... and in all

#[derive(Clone, Copy, Default)]
pub struct View {
    pub open: bool,
    pub count: u32,
    pub players: usize,
    pub cursor: [u32; MAX_FAKE],
    pub locked: [bool; MAX_FAKE],
    pub rolls: [u32; 4],     // the last tie-break's d20 per choice (0: not rolled)
    pub winner: Option<u32>,
    pub show_until: u32,     // frame: keep showing the result until then
    pub click_at: u32,       // a tie-break: the dice roll until this frame, then the winner is clicked
    pub roll_start: u32,
    pub held: u32,           // tests (vote_test_hold): frames the vote has been open
    pub id: u32,             // counts votes: each one's spray tags get their own shapes
    pub open_frames: u32,    // frames this vote has been open (the 20 s limit)
}
static HOST_MENU: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
pub static DUMP_AT: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);

struct State { view: View, input: [Pad; MAX_FAKE], prev: [Pad; MAX_FAKE], raw0: Pad }
static STATE: Mutex<State> = Mutex::new(State {
    view: View { open: false, count: 0, players: 0, cursor: [0; MAX_FAKE], locked: [false; MAX_FAKE], rolls: [0; 4], winner: None, show_until: 0, click_at: 0, roll_start: 0, held: 0, id: 0, open_frames: 0 },
    input: [Pad { axes: [0; 6], buttons: 0 }; MAX_FAKE],
    prev: [Pad { axes: [0; 6], buttons: 0 }; MAX_FAKE],
    raw0: Pad { axes: [0; 6], buttons: 0 },
});

unsafe fn rd(a: usize) -> u32 { std::ptr::read_volatile(a as *const u32) }

enum Menu { Event(u32), HostOnly }

/// What's on screen: an in-game event waiting for a vote (its number of choices), one of the game's
/// own menus (the host picks), or neither.
fn menu_state() -> Option<Menu> {
    unsafe {
        let count = rd(COUNT);
        if !(1..=4).contains(&count) || rd(CONFIRM) != 0 { return None; }
        if rd(FRAME).wrapping_sub(rd(SHOWN_AT)) > 1 { return None; }
        let screen: unsafe extern "C" fn() -> usize = std::mem::transmute(0x4069e0usize);
        if screen() != 0x4d1344 { return None; }
        if !is_event(&title()) { return Some(Menu::HostOnly); }
        // the text still typing: the buttons aren't up yet (a click there just finishes the text)
        if (rd(TEXT_SHOWN) as i32) < (rd(TEXT_TOTAL) as i32) || count < 2 { return None; }
        // only a real choice: at least 2 of its buttons on screen (the run's intro reports 2 choices but
        // shows one button; a vote there left everyone stuck)
        if button_rects(count).iter().filter(|r| r.is_some()).count() < 2 { return None; }
        Some(Menu::Event(count))
    }
}

/// The menu's title (the game copies it into a 40-byte buffer).
fn title() -> String {
    let b = unsafe { std::slice::from_raw_parts(TITLE as *const u8, 40) };
    let n = b.iter().position(|&c| c == 0).unwrap_or(40);
    String::from_utf8_lossy(&b[..n]).into_owned()
}

/// Votes are for in-game events only. The game's own menus (game select: "- NEW GAME -" and the like,
/// save slots, deleting a save: a skull, no letters; quitting, stats, credits, news, start-up
/// messages) are the host's to pick.
pub fn is_event(title: &str) -> bool {
    let t = title.trim();
    if t.starts_with("- ") && t.ends_with(" -") { return false; }
    if !t.chars().any(|c| c.is_ascii_alphabetic()) { return false; }
    const MENUS: [&str; 10] = ["QUIT?", "NEWS OPTIONS", "TWITTER AND FACEBOOK", "DEATH ROAD STATS", "*** WIN STREAK STATS ***",
        "Credits!", "Special Thanks", "Death Road Information", "Zombo Town Directions", "WAYWARD SOULS 1.0 LAUNCH!"];
    if MENUS.contains(&t) { return false; }
    if t.starts_with("Death Road to Canada Build") { return false; } // the message of the day
    true
}

fn pressed(now: &Pad, before: &Pad, bit: u32) -> bool { now.buttons >> bit & 1 == 1 && before.buttons >> bit & 1 == 0 }
fn stick(p: &Pad) -> i32 { if p.axes[1] < -16000 || p.buttons >> 11 & 1 == 1 { -1 } else if p.axes[1] > 16000 || p.buttons >> 12 & 1 == 1 { 1 } else { 0 } }

/// d20 rolls, the same on every copy: seeded by the frame and the votes.
fn roll(seed: u64, i: u32) -> u32 {
    let mut x = seed.wrapping_add(i as u64 + 1).wrapping_mul(0x9E37_79B9_7F4A_7C15) | 1;
    for _ in 0..3 { x ^= x << 13; x ^= x >> 7; x ^= x << 17; }
    (x % 20) as u32 + 1
}

/// The winner: most votes; a tie rolls a d20 per tied choice until one is highest.
pub fn decide(votes: &[u32], count: u32, seed: u64, rolls: &mut [u32; 4]) -> u32 {
    let mut tally = [0u32; 4];
    for &v in votes { if v < count { tally[v as usize] += 1; } }
    let top = *tally.iter().max().unwrap();
    let mut tied: Vec<u32> = (0..count).filter(|&i| tally[i as usize] == top).collect();
    *rolls = [0; 4];
    let mut round = 0;
    while tied.len() > 1 {
        for &i in &tied { rolls[i as usize] = roll(seed ^ (round << 32), i); }
        let best = tied.iter().map(|&i| rolls[i as usize]).max().unwrap();
        tied.retain(|&i| rolls[i as usize] == best);
        round += 1;
    }
    tied[0]
}

/// End of frame n, with frame n + 1's pads from the input stream (`entry`: changes per player). While
/// a vote is on, the game gets neutral pads and the vote gets the real ones.
pub fn step(n: u32, players: usize, entry: &mut [Option<Pad>; MAX_FAKE]) {
    if players < 2 { return; }
    if crate::mirror::guest_now(n) { guest_step(n, entry); return; }
    let mut s = STATE.lock().unwrap();
    // (the host's input is a key set when it plays the keyboard: read as a pad for the vote)
    let host_keys = crate::lockstep::host_keyboard();
    if let Some(p) = entry[0] { s.raw0 = p; }
    for k in 0..players {
        if let Some(p) = entry[k] { s.input[k] = if k == 0 && host_keys { crate::localpad::pad_from_keys(&p) } else { p }; }
    }
    // a tie-break on screen: the game waits while the dice roll, then the winner is clicked (frame-exact:
    // the same on every copy)
    if s.view.click_at != 0 {
        for k in 0..players { entry[k] = Some(Pad::default()); }
        if n + 1 >= s.view.click_at {
            let w = s.view.winner.unwrap_or(0);
            unsafe {
                std::ptr::write_volatile(CURSOR as *mut u32, w);
                let speed = (std::ptr::read_volatile(CLICK_SPEED as *const u8) as u32).max(1);
                std::ptr::write_volatile(CONFIRM as *mut u32, speed);
            }
            record_click(w);
            s.view.click_at = 0;
            s.view.show_until = n + 60;
        }
        return;
    }
    let was_open = s.view.open;
    let open = match menu_state() {
        Some(Menu::Event(count)) => Some(count),
        Some(Menu::HostOnly) => {
            // the game's own menus: only the host (player 0) picks; the others' pads are held still
            if was_open { s.view.open = false; }
            for k in 1..players { entry[k] = Some(Pad::default()); }
            s.prev = s.input;
            HOST_MENU.store(true, std::sync::atomic::Ordering::Relaxed);
            return;
        }
        None => None,
    };
    if HOST_MENU.swap(false, std::sync::atomic::Ordering::Relaxed) {
        for k in 1..players { entry[k] = Some(s.input[k]); } // the others get their pads back as they are now
    }
    match open {
        Some(count) => {
            if !was_open || s.view.count != count {
                s.view = View { open: true, count, players, show_until: s.view.show_until, rolls: s.view.rolls, winner: s.view.winner, id: s.view.id + 1, ..Default::default() };
                s.prev = s.input; // what was already held when the menu opened doesn't count as a press
                crate::log::line(&format!("vote: open at frame {}, \"{}\", {count} choices, {players} players", n + 1, title()));
                if crate::config::flag("dump_cyoa") {
                    // the strings around the menu's data (to find the event text and the choices' labels)
                    let mut out = Vec::new();
                    let mut a = 0x961000usize;
                    while a < 0x962c00 {
                        let b = unsafe { std::slice::from_raw_parts(a as *const u8, 1) }[0];
                        if b.is_ascii_graphic() || b == b' ' {
                            let start = a;
                            let mut t = String::new();
                            while a < 0x962c00 { let c = unsafe { *(a as *const u8) }; if !(c.is_ascii_graphic() || c == b' ' || c == 10) { break; } t.push(c as char); a += 1; }
                            if t.len() >= 4 { out.push(format!("{start:x}: {t:?}")); }
                        }
                        a += 1;
                    }
                    crate::log::line(&format!("cyoa strings: {}", out.join(" | ")));
                }
            }
            let hold: u32 = crate::config::get("vote_test_hold").and_then(|v| v.trim().parse().ok()).unwrap_or(0);
            if hold > 0 {
                s.view.held += 1;
                if s.view.held == hold / 2 {
                    let mut hex = String::new();
                    for i in 0..count as usize {
                        let base = 0x962864 + i * 0x70;
                        let words: Vec<String> = (0..0x70 / 4).map(|w| format!("{:08x}", unsafe { rd(base + w * 4) })).collect();
                        hex += &format!(" [{i}] {}", words.join(" "));
                    }
                    crate::log::line(&format!("vote test: frame {} choice slots:{hex}", n + 1));
                    // the GUI's widgets (0x6ca300, 0x150 each; count at 0x6ca2e0): a choice's button has
                    // its slot (0x962864 + i*0x70) at +0xc8. Log their float fields to find the rectangle.
                    let wn = unsafe { rd(0x6ca2e0) } as usize;
                    for w in 0..wn.min(300) {
                        let base = 0x6ca300 + w * 0x150;
                        let data = unsafe { rd(base + 0xc8) } as usize;
                        if data < 0x962864 || data >= 0x962864 + 4 * 0x70 { continue; }
                        let fl: Vec<String> = (0..0x150 / 4).filter_map(|k| {
                            let f = f32::from_bits(unsafe { rd(base + k * 4) });
                            if f.is_finite() && f.abs() > 0.001 && f.abs() < 5000.0 { Some(format!("+{:x}={f:.3}", k * 4)) } else { None }
                        }).collect();
                        crate::log::line(&format!("vote test: widget {w} for choice {}: {}", (data - 0x962864) / 0x70, fl.join(" ")));
                    }
                    for i in 0..count as usize {
                        let widget = unsafe { rd(0x962864 + i * 0x70 + 0x68) } as usize;
                        if widget < 0x10000 { continue; }
                        let fl: Vec<String> = (0..0x60).map(|w| {
                            let v = unsafe { rd(widget + w * 4) };
                            let f = f32::from_bits(v);
                            if f.is_finite() && f.abs() > 0.5 && f.abs() < 5000.0 && f.fract() == 0.0 { format!("+{:x}={f}", w * 4) } else { String::new() }
                        }).filter(|x| !x.is_empty()).collect();
                        crate::log::line(&format!("vote test: widget {i} @ {widget:x}: {}", fl.join(" ")));
                    }
                    crate::log::line(&format!("vote test: dump frame {}", n + 2));
                    DUMP_AT.store(n + 2, std::sync::atomic::Ordering::Relaxed);
                }
            }
            let no_lock = hold > 0 && s.view.held < hold;
            // nobody can stall it: after 20 s, whoever hasn't locked in votes where their cursor is
            s.view.open_frames += 1;
            if s.view.open_frames == 20 * 60 && !no_lock {
                for k in 0..players { s.view.locked[k] = true; }
                crate::log::line("vote: 20 s up, unlocked votes count where they point");
            }
            for k in 0..players {
                let (now, before) = (s.input[k], s.prev[k]);
                if !s.view.locked[k] {
                    let d = stick(&now) - stick(&before);
                    if stick(&now) != 0 && d != 0 {
                        let c = s.view.cursor[k] as i32 + stick(&now);
                        s.view.cursor[k] = c.clamp(0, count as i32 - 1) as u32;
                    }
                    let test_no_lock = no_lock && crate::config::flag("vote_test_nolock");
                    if (pressed(&now, &before, 0) || pressed(&now, &before, 2)) && !test_no_lock { s.view.locked[k] = true; } // A or X (Enter / Space)
                } else if pressed(&now, &before, 1) {
                    s.view.locked[k] = false;
                }
            }
            s.prev = s.input;
            if (0..players).all(|k| s.view.locked[k]) && !no_lock { // (tests: vote_test_hold keeps it open)
                let votes: Vec<u32> = s.view.cursor[..players].to_vec();
                let seed = (n as u64) << 16 ^ votes.iter().fold(0u64, |a, &v| a * 5 + v as u64 + 1);
                let mut rolls = [0u32; 4];
                let w = decide(&votes, count, seed, &mut rolls);
                let tie = rolls.iter().any(|&r| r > 0);
                if tie {
                    // roll the dice on screen for 1.5 s first (the click comes in the branch above)
                    s.view.click_at = n + 1 + 130;
                    s.view.roll_start = n + 1;
                } else {
                    unsafe {
                        std::ptr::write_volatile(CURSOR as *mut u32, w);
                        let speed = (std::ptr::read_volatile(CLICK_SPEED as *const u8) as u32).max(1);
                        std::ptr::write_volatile(CONFIRM as *mut u32, speed);
                    }
                    record_click(w);
                }
                crate::log::line(&format!("vote: frame {}: votes {votes:?}, rolls {rolls:?}, choice {} wins", n + 1, w + 1));
                s.view.open = false;
                s.view.winner = Some(w);
                s.view.rolls = rolls;
                s.view.show_until = if tie { n + 1 + 130 + 60 } else { n + 150 };
                for k in 0..players { entry[k] = Some(Pad::default()); }
                drop(s);
                return;
            }
            for k in 0..players { entry[k] = Some(Pad::default()); } // the game waits; the vote plays
        }
        None => {
            if was_open {
                s.view.open = false;
                for k in 0..players { entry[k] = Some(if k == 0 && host_keys { s.raw0 } else { s.input[k] }); } // the game gets the pads back as they are now
            }
            s.prev = s.input;
        }
    }
}

pub fn view() -> View { STATE.lock().unwrap().view }

// ---------------------------------------------------------------- host-authoritative (mirror.rs)
//
// The host runs the vote above with every player's pad (the guests' come over the network). Each frame
// it sends the vote as the guests should draw it, and its picks: (a counter, the choice, the menu's
// title). A guest's own event menu (its game sees the same triggers) never gets the guest's pads; when
// the host picks, the guest's menu makes the same pick, so both games go the same way.

/// The host's picks: (count, choice, title).
static CLICK: Mutex<(u32, u32, String)> = Mutex::new((0, 0, String::new()));
fn record_click(w: u32) {
    let mut c = CLICK.lock().unwrap();
    c.0 += 1;
    c.1 = w;
    c.2 = title();
}

/// Host: the vote for the guests (b'V' packet).
pub fn host_packet(n: u32) -> Vec<u8> {
    let v = STATE.lock().unwrap().view;
    let c = CLICK.lock().unwrap().clone();
    let mut b = vec![b'V'];
    b.extend_from_slice(&n.to_le_bytes());
    b.push(v.open as u8);
    b.push(v.count as u8);
    b.push(v.players as u8);
    for k in 0..4 { b.push(v.cursor[k] as u8); }
    for k in 0..4 { b.push(v.locked[k] as u8); }
    for k in 0..4 { b.push(v.rolls[k] as u8); }
    b.push(v.winner.map_or(255, |w| w as u8));
    b.extend_from_slice(&v.id.to_le_bytes());
    b.extend_from_slice(&(v.click_at.saturating_sub(n) as u16).to_le_bytes());
    b.extend_from_slice(&(v.show_until.saturating_sub(n) as u16).to_le_bytes());
    b.extend_from_slice(&(n.saturating_sub(v.roll_start).min(65535) as u16).to_le_bytes());
    b.extend_from_slice(&c.0.to_le_bytes());
    b.push(c.1 as u8);
    let mut t = [0u8; 40];
    let tb = c.2.as_bytes();
    t[..tb.len().min(40)].copy_from_slice(&tb[..tb.len().min(40)]);
    b.extend_from_slice(&t);
    b
}
const V_LEN: usize = 1 + 4 + 3 + 12 + 1 + 4 + 6 + 4 + 1 + 40;

/// An event as the guests draw it when their own game hasn't opened it: title, text, choices.
#[derive(Clone, Default)]
pub struct Event { pub id: u32, pub title: String, pub text: String, pub choices: Vec<String> }
static EVENT: Mutex<Option<Event>> = Mutex::new(None);

fn cstr(a: usize, max: usize) -> String {
    let b = unsafe { std::slice::from_raw_parts(a as *const u8, max) };
    let n = b.iter().position(|&c| c == 0).unwrap_or(max);
    String::from_utf8_lossy(&b[..n]).into_owned()
}

/// Host: the open event's content (b'E'), while a vote is open: id u32, then title, text, choices as
/// 0-ended strings (the text is at 0x9614bc, each choice's label at the start of its slot).
pub fn host_event_packet(n: u32) -> Option<Vec<u8>> {
    static SENT: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);
    let v = STATE.lock().unwrap().view;
    if !v.open { return None; }
    // when a vote opens, then every 10 frames
    if SENT.swap(v.id, std::sync::atomic::Ordering::Relaxed) == v.id && n % 10 != 0 { return None; }
    let mut b = vec![b'E'];
    b.extend_from_slice(&v.id.to_le_bytes());
    let mut put = |s: String, max: usize| { let s: String = s.chars().take(max).collect(); b.extend_from_slice(s.as_bytes()); b.push(0); };
    put(title(), 40);
    put(cstr(0x9614bc, 2000), 700);
    for i in 0..v.count.min(4) as usize { put(cstr(0x962864 + i * 0x70, 0x60), 0x60); }
    Some(b)
}

/// Guest: the host's event content.
pub fn event_from_host(p: &[u8]) {
    if p.len() < 6 || p[0] != b'E' { return; }
    let id = u32::from_le_bytes(p[1..5].try_into().unwrap());
    let mut parts = p[5..].split(|&c| c == 0).map(|s| String::from_utf8_lossy(s).into_owned());
    let title = parts.next().unwrap_or_default();
    let text = parts.next().unwrap_or_default();
    let choices: Vec<String> = parts.filter(|s| !s.is_empty()).take(4).collect();
    *EVENT.lock().unwrap() = Some(Event { id, title, text, choices });
}

/// Guest: the host's event to draw ourselves (our own game hasn't opened it).
fn guest_event(v: &View) -> Option<Event> {
    if !crate::mirror::is_guest() { return None; }
    let e = EVENT.lock().unwrap().clone()?;
    if e.id != v.id || e.choices.len() < 2 { return None; }
    Some(e)
}

struct GuestVote { host_frame: u32, view: View, clicks: u32, pending: Option<(u32, String, u32)>, held_open: u32 }
static GUEST: Mutex<GuestVote> = Mutex::new(GuestVote { host_frame: 0, held_open: 0, pending: None, clicks: 0,
    view: View { open: false, count: 0, players: 0, cursor: [0; MAX_FAKE], locked: [false; MAX_FAKE], rolls: [0; 4], winner: None, show_until: 0, click_at: 0, roll_start: 0, held: 0, id: 0, open_frames: 0 } });

/// Guest: the host's vote packet, at our frame n.
pub fn from_host(p: &[u8], n: u32) {
    if p.len() != V_LEN || p[0] != b'V' { return; }
    let mut g = GUEST.lock().unwrap();
    let hf = u32::from_le_bytes(p[1..5].try_into().unwrap());
    if hf < g.host_frame { return; }
    g.host_frame = hf;
    let u16at = |i: usize| u16::from_le_bytes([p[i], p[i + 1]]) as u32;
    let mut v = View { open: p[5] != 0, count: p[6] as u32, players: p[7] as usize, ..Default::default() };
    for k in 0..4 { v.cursor[k] = p[8 + k] as u32; v.locked[k] = p[12 + k] != 0; v.rolls[k] = p[16 + k] as u32; }
    v.winner = if p[20] == 255 { None } else { Some(p[20] as u32) };
    v.id = u32::from_le_bytes(p[21..25].try_into().unwrap());
    let (click_in, show_left, roll_age) = (u16at(25), u16at(27), u16at(29));
    v.click_at = if click_in > 0 { n + click_in } else { 0 };
    v.show_until = n + show_left;
    v.roll_start = n.saturating_sub(roll_age);
    g.view = v;
    let clicks = u32::from_le_bytes(p[31..35].try_into().unwrap());
    if clicks > g.clicks {
        if g.clicks != 0 || clicks == 1 {
            let t = &p[36..76];
            let len = t.iter().position(|&c| c == 0).unwrap_or(40);
            let title = String::from_utf8_lossy(&t[..len]).into_owned();
            crate::log::line(&format!("vote (guest): the host picked choice {} of \"{title}\"", p[35] as u32 + 1));
            g.pending = Some((p[35] as u32, title, n + 5 * 60));
        }
        g.clicks = clicks;
    }
}

/// Guest: our own event menu waits for the host's pick (our pads never reach it); our view is the host's.
fn guest_step(n: u32, entry: &mut [Option<Pad>; MAX_FAKE]) {
    let mut g = GUEST.lock().unwrap();
    STATE.lock().unwrap().view = g.view;
    if let Some((_, _, until)) = g.pending { if n > until { crate::log::line("vote (guest): the host's pick came, but no matching menu here"); g.pending = None; } }
    match menu_state() {
        Some(Menu::Event(_)) => {
            for k in 0..MAX_FAKE { entry[k] = Some(Pad::default()); }
            g.held_open += 1;
            let here = title();
            if let Some((w, t, _)) = g.pending.clone() {
                if t == here {
                    unsafe {
                        std::ptr::write_volatile(CURSOR as *mut u32, w);
                        let speed = (std::ptr::read_volatile(CLICK_SPEED as *const u8) as u32).max(1);
                        std::ptr::write_volatile(CONFIRM as *mut u32, speed);
                    }
                    crate::log::line(&format!("vote (guest): frame {}: picked choice {} of \"{here}\", as the host did", n + 1, w + 1));
                    g.pending = None;
                    g.held_open = 0;
                }
            }
            if g.held_open == 10 * 60 { crate::log::line(&format!("vote (guest): our \"{here}\" has been open 10 s; the host has no such vote")); }
        }
        _ => {
            g.held_open = 0;
            // the host's vote is open (we draw it): our game waits too
            if g.view.open || g.view.click_at != 0 { for k in 0..MAX_FAKE { entry[k] = Some(Pad::default()); } }
        }
    }
}

// ---------------------------------------------------------------- drawing (this copy only)
type F0 = unsafe extern "system" fn();
type F1 = unsafe extern "system" fn(u32);
type F2f = unsafe extern "system" fn(f32, f32);
type F4f = unsafe extern "system" fn(f32, f32, f32, f32);
type Ortho = unsafe extern "system" fn(f64, f64, f64, f64, f64, f64);
type GetI = unsafe extern "system" fn(u32, *mut i32);

extern "system" {
    fn LoadLibraryA(n: *const std::ffi::c_char) -> *mut std::ffi::c_void;
    fn GetProcAddress(m: *mut std::ffi::c_void, n: *const std::ffi::c_char) -> *mut std::ffi::c_void;
}

/// Player colors, P1-P4: the game's own (its P1-P4 cursor bubbles): gold, purple, cyan, green.
/// Swap or change them with player_colors = #ffba1b, #c218ff, #07ecff, #3aff8a (P1 first).
fn player_colors() -> [(f32, f32, f32); 4] {
    let mut c = [(1.0, 0.729, 0.106), (0.761, 0.094, 1.0), (0.027, 0.925, 1.0), (0.227, 1.0, 0.541)];
    if let Some(list) = crate::config::get("player_colors") {
        for (k, hex) in list.split(',').take(4).enumerate() {
            if let Ok(v) = u32::from_str_radix(hex.trim().trim_start_matches('#'), 16) {
                c[k] = ((v >> 16 & 255) as f32 / 255.0, (v >> 8 & 255) as f32 / 255.0, (v & 255) as f32 / 255.0);
            }
        }
    }
    c
}

// 3x5 digits, rows top to bottom, 3 bits each
const DIGITS: [[u8; 5]; 10] = [
    [7, 5, 5, 5, 7], [2, 6, 2, 2, 7], [7, 1, 7, 4, 7], [7, 1, 7, 1, 7], [5, 5, 7, 1, 1],
    [7, 4, 7, 1, 7], [7, 4, 7, 5, 7], [7, 1, 1, 1, 1], [7, 5, 7, 5, 7], [7, 5, 7, 1, 7],
];

/// The game's own button for each choice, from its GUI widget table (0x6ca300, 0x150 bytes each, count
/// at 0x6ca2e0): a choice button's data (+0xc8) is its slot (0x962864 + i * 0x70); its center is at
/// +0x10/+0x14 and its size at +0x20/+0x24, in the window's pixels. (center x, center y, w, h)
unsafe fn button_rects(count: u32) -> [Option<(f32, f32, f32, f32)>; 4] {
    let mut out = [None; 4];
    let n = (rd(0x6ca2e0) as usize).min(300);
    for w in 0..n {
        let base = 0x6ca300 + w * 0x150;
        let data = rd(base + 0xc8) as usize;
        if data < 0x962864 || (data - 0x962864) % 0x70 != 0 { continue; }
        let i = (data - 0x962864) / 0x70;
        if i >= count as usize || i >= 4 { continue; }
        let f = |o: usize| f32::from_bits(rd(base + o));
        let (cx, cy, bw, bh) = (f(0x10), f(0x14), f(0x20), f(0x24));
        if bw > 4.0 && bh > 4.0 && cx.is_finite() && cy.is_finite() { out[i] = Some((cx, cy, bw, bh)); }
    }
    out
}

/// The event menu is on screen right now (drawn this frame or the last, on the menu screen).
unsafe fn menu_on_screen() -> bool {
    if rd(FRAME).wrapping_sub(rd(SHOWN_AT)) > 1 { return false; }
    let screen: unsafe extern "C" fn() -> usize = std::mem::transmute(0x4069e0usize);
    screen() == 0x4d1344
}

/// Draw the vote over the game's picture (before the swap): the game's GL state is saved and restored.
pub unsafe fn draw(window: *mut std::ffi::c_void, frame: u32) {
    draw_inner(window, frame);
    // tests: dump_after = frames, the picture with our drawing on it
    if crate::config::get("dump_after").map_or(false, |l| l.split(',').any(|x| x.trim().parse::<u32>().ok() == Some(frame))) { crate::probe::dump_now(window, frame); }
    if DUMP_AT.load(std::sync::atomic::Ordering::Relaxed) == frame { crate::probe::dump_now(window, frame); }
}

unsafe fn draw_inner(window: *mut std::ffi::c_void, frame: u32) {
    let v = view();
    if v.players < 2 || v.count == 0 { return; }
    // nothing lingers: only while the game's menu is on screen (the result shows until it closes)
    if !v.open && frame > v.show_until { return; }
    let own = menu_on_screen() && !crate::config::flag("vote_force_overlay"); // (tests: draw our own panel)
    let overlay = if own { None } else { guest_event(&v) };
    if !own && overlay.is_none() { return; }
    let mut rects = if own { button_rects(v.count) } else { [None; 4] };
    let gl = LoadLibraryA(c"opengl32.dll".as_ptr());
    macro_rules! g { ($t:ty, $n:expr) => {{ let p = GetProcAddress(gl, $n.as_ptr()); if p.is_null() { return; } std::mem::transmute::<_, $t>(p) }} }
    let push_attrib: F1 = g!(F1, c"glPushAttrib");
    let pop_attrib: F0 = g!(F0, c"glPopAttrib");
    let matrix_mode: F1 = g!(F1, c"glMatrixMode");
    let push_matrix: F0 = g!(F0, c"glPushMatrix");
    let pop_matrix: F0 = g!(F0, c"glPopMatrix");
    let identity: F0 = g!(F0, c"glLoadIdentity");
    let ortho: Ortho = g!(Ortho, c"glOrtho");
    let disable: F1 = g!(F1, c"glDisable");
    let enable: F1 = g!(F1, c"glEnable");
    let begin: F1 = g!(F1, c"glBegin");
    let end: F0 = g!(F0, c"glEnd");
    let vertex: F2f = g!(F2f, c"glVertex2f");
    let color: F4f = g!(F4f, c"glColor4f");
    let get_i: GetI = g!(GetI, c"glGetIntegerv");
    let blend_func: unsafe extern "system" fn(u32, u32) = g!(unsafe extern "system" fn(u32, u32), c"glBlendFunc");
    let wgl_get: unsafe extern "system" fn(*const std::ffi::c_char) -> *mut std::ffi::c_void = g!(unsafe extern "system" fn(*const std::ffi::c_char) -> *mut std::ffi::c_void, c"wglGetProcAddress");
    let use_program = wgl_get(c"glUseProgram".as_ptr());
    let bind_fb = wgl_get(c"glBindFramebuffer".as_ptr());

    let sdl = LoadLibraryA(c"SDL2_real.dll".as_ptr());
    let size: unsafe extern "C" fn(*mut std::ffi::c_void, *mut i32, *mut i32) = std::mem::transmute(GetProcAddress(sdl, c"SDL_GL_GetDrawableSize".as_ptr()));
    let (mut w, mut h) = (0, 0);
    size(window, &mut w, &mut h);
    if w <= 0 || h <= 0 { return; }

    // save what we change
    let mut program = 0; get_i(0x8B8D, &mut program);       // GL_CURRENT_PROGRAM
    let mut fb = 0; get_i(0x8CA6, &mut fb);                 // GL_DRAW_FRAMEBUFFER_BINDING
    push_attrib(0x000F_FFFF);                               // GL_ALL_ATTRIB_BITS
    if !use_program.is_null() { let f: F1 = std::mem::transmute(use_program); f(0); }
    if !bind_fb.is_null() { let f: unsafe extern "system" fn(u32, u32) = std::mem::transmute(bind_fb); f(0x8CA9, 0); }
    matrix_mode(0x1701); push_matrix(); identity();         // GL_PROJECTION
    ortho(0.0, w as f64, h as f64, 0.0, -1.0, 1.0);
    matrix_mode(0x1700); push_matrix(); identity();         // GL_MODELVIEW
    for cap in [0x0DE1u32, 0x0B71, 0x0B44, 0x0C11, 0x0B90] { disable(cap); } // texture, depth, cull, scissor, stencil
    enable(0x0BE2); blend_func(0x0302, 0x0303);             // blend, src alpha

    // the game draws at 240 lines; one of its pixels is u of ours
    let u = h as f32 / 240.0;
    let rect = |x: f32, y: f32, ww: f32, hh: f32, c: (f32, f32, f32), a: f32| {
        color(c.0, c.1, c.2, a);
        begin(7); vertex(x, y); vertex(x + ww, y); vertex(x + ww, y + hh); vertex(x, y + hh); end(); // GL_QUADS
    };
    // the host's event, drawn like the game's own (a guest whose game didn't open it)
    if let Some(e) = &overlay {
        let glyphs = crate::lobby_ui::glyphs();
        let text_w = |s: &str| s.bytes().map(|b| glyphs.get(b as usize).map_or(4.0, |g| g.0 as f32 + 1.0)).sum::<f32>();
        let text = |x: f32, y: f32, s: &str, col: (f32, f32, f32)| { // x, y in game pixels
            for (ox, oy, c) in [(1.0, 1.0, (0.03, 0.03, 0.05)), (0.0, 0.0, col)] {
                let mut cx = x + ox;
                for b in s.bytes() {
                    let (gw, rows) = glyphs.get(b as usize).copied().unwrap_or((3, [0; 8]));
                    for (r, bits) in rows.iter().enumerate() {
                        for k in 0..8 { if bits & (0x80 >> k) != 0 { rect(((cx + k as f32) * u).round(), ((y + oy + r as f32) * u).round(), u.ceil(), u.ceil(), c, 1.0); } }
                    }
                    cx += gw as f32 + 1.0;
                }
            }
        };
        let gw = w as f32 / u; // the screen's width in game pixels
        let panel = |x: f32, y: f32, pw: f32, ph: f32, fill: (f32, f32, f32)| {
            rect((x * u).round(), (y * u).round(), (pw * u).round(), (ph * u).round(), (0.05, 0.05, 0.06), 1.0);
            rect(((x + 1.0) * u).round(), ((y + 1.0) * u).round(), ((pw - 2.0) * u).round(), ((ph - 2.0) * u).round(), (0.55, 0.56, 0.6), 1.0);
            rect(((x + 2.0) * u).round(), ((y + 2.0) * u).round(), ((pw - 4.0) * u).round(), ((ph - 4.0) * u).round(), fill, 1.0);
        };
        // the game's layout (in its pixels, 240 lines): a title bar across the top, the text box, and the
        // choice buttons in the bottom 41 pixels, two to a row
        let (left, right) = (12.0, gw - 12.0);
        panel(0.0, 8.0, gw, 18.0, (0.13, 0.13, 0.15));
        text((gw / 2.0 - text_w(&e.title) / 2.0).round(), 13.0, &e.title, (0.96, 0.96, 0.96));
        let (buttons_top, buttons_h) = (177.0, 41.0);
        panel(left, 28.0, right - left, buttons_top - 30.0, (0.13, 0.13, 0.14));
        let mut y = 35.0;
        for para in e.text.split(10 as char) {
            let mut line = String::new();
            for word in para.split(' ') {
                let tryline = if line.is_empty() { word.to_string() } else { format!("{line} {word}") };
                if text_w(&tryline) > right - left - 14.0 && !line.is_empty() {
                    text(left + 7.0, y, &line, (0.95, 0.95, 0.95));
                    y += 10.0;
                    line = word.to_string();
                } else { line = tryline; }
            }
            text(left + 7.0, y, &line, (0.95, 0.95, 0.95));
            y += 10.0;
            if y > buttons_top - 14.0 { break; }
        }
        let rows = ((e.choices.len() + 1) / 2) as f32;
        let bh = ((buttons_h - 2.0 * (rows - 1.0)) / rows).floor();
        let bw = ((right - left) - 4.0) / 2.0;
        for (i, label) in e.choices.iter().enumerate() {
            let (bx, by) = (left + (i % 2) as f32 * (bw + 4.0), buttons_top + (i / 2) as f32 * (bh + 2.0));
            panel(bx, by, bw, bh, (0.20, 0.33, 0.66));
            rect(((bx + 2.0) * u).round(), ((by + 2.0) * u).round(), ((bw - 4.0) * u).round(), ((bh / 3.0).floor() * u).round(), (0.30, 0.45, 0.80), 1.0);
            // the game's round bullet
            for (dx, dy, c) in [(1.0, 0.0, (0.75, 0.77, 0.82)), (0.0, 1.0, (0.75, 0.77, 0.82)), (1.0, 1.0, (0.92, 0.93, 0.96)), (2.0, 1.0, (0.75, 0.77, 0.82)), (1.0, 2.0, (0.55, 0.57, 0.62)), (0.0, 2.0, (0.45, 0.47, 0.52)), (2.0, 2.0, (0.45, 0.47, 0.52)), (1.0, 3.0, (0.4, 0.42, 0.47))] {
                rect(((bx + 9.0 + dx) * u).round(), ((by + bh / 2.0 - 2.0 + dy) * u).round(), u.ceil(), u.ceil(), c, 1.0);
            }
            text((bx + 18.0).round(), (by + bh / 2.0 - 4.0).round(), label, (0.97, 0.97, 0.97));
            if i < 4 { rects[i] = Some(((bx + bw / 2.0) * u, (by + bh / 2.0) * u, bw * u, bh * u)); }
        }
    }
    // a spray-paint tag in the game's pixel style: a lumpy blob with a darker rim, a highlight, a little
    // overspray, and 2-4 drips of random lengths ending in a bead. Every tag is shaped by its own seed
    // (player, vote, choice), so they all differ, but each stays still while it's up.
    let tag = |cx: f32, cy: f32, c: (f32, f32, f32), seed: u64, alpha: f32| {
        let mut r = seed.wrapping_mul(0x9E37_79B9_7F4A_7C15) | 1;
        let mut next = move || { r ^= r << 13; r ^= r >> 7; r ^= r << 17; r };
        let dark = (c.0 * 0.55, c.1 * 0.55, c.2 * 0.55);
        let light = ((c.0 + 1.0) / 2.0, (c.1 + 1.0) / 2.0, (c.2 + 1.0) / 2.0);
        let (x0, y0) = ((cx / u).round() - 6.0, (cy / u).round() - 6.0); // in game pixels
        let px = |gx: f32, gy: f32, col: (f32, f32, f32), a: f32| rect(((x0 + gx) * u).round(), ((y0 + gy) * u).round(), u.ceil(), u.ceil(), col, a * alpha);
        // the blob: a 12x10 ellipse with a bumpy edge
        let bumps: Vec<f32> = (0..12).map(|_| (next() % 100) as f32 / 100.0 * 1.6 - 0.6).collect();
        let mut inside = [[false; 14]; 12];
        for gy in 0..12 {
            for gx in 0..14 {
                let (dx, dy) = ((gx as f32 - 6.5) / 6.0, (gy as f32 - 5.5) / 5.0);
                let angle = ((dy.atan2(dx) + std::f32::consts::PI) / (2.0 * std::f32::consts::PI) * 12.0) as usize % 12;
                if dx * dx + dy * dy <= 1.0 + bumps[angle] * 0.35 { inside[gy][gx] = true; }
            }
        }
        // drips: from the lower half of the blob, down 3-9 pixels, 1-2 wide, a bead at the end
        let drips = 2 + next() % 3;
        let mut dripping: Vec<(i32, i32, i32)> = Vec::new(); // (x, from y, length)
        for _ in 0..drips {
            let x = 2 + (next() % 10) as i32;
            let mut bottom = 0;
            for gy in 0..12 { if inside[gy][x as usize] { bottom = gy as i32; } }
            if bottom == 0 { continue; }
            dripping.push((x, bottom, 3 + (next() % 7) as i32));
        }
        // the rim (outside neighbours of the blob, drips included), then the paint, then the light
        let paint = |gx: i32, gy: i32| -> bool {
            if gy >= 0 && gy < 12 && gx >= 0 && gx < 14 && inside[gy as usize][gx as usize] { return true; }
            dripping.iter().any(|&(x, from, len)| (gx == x || (len > 5 && gx == x + 1 && gy < from + len - 1)) && gy > from && gy <= from + len)
                || dripping.iter().any(|&(x, from, len)| gy == from + len + 1 && (gx == x || gx == x + 1)) // the bead
        };
        for gy in -1..24 {
            for gx in -1..16 {
                if paint(gx, gy) { continue; }
                if paint(gx + 1, gy) || paint(gx - 1, gy) || paint(gx, gy + 1) || paint(gx, gy - 1) { px(gx as f32, gy as f32, (c.0 * 0.3, c.1 * 0.3, c.2 * 0.3), 0.9); }
            }
        }
        for gy in 0..24 {
            for gx in 0..16 {
                if !paint(gx, gy) { continue; }
                let edge = !paint(gx, gy + 1) || !paint(gx + 1, gy);
                px(gx as f32, gy as f32, if edge { dark } else { c }, 1.0);
            }
        }
        for (gx, gy) in [(4.0, 2.0), (5.0, 2.0), (3.0, 3.0), (4.0, 3.0), (3.0, 4.0)] {
            if inside[gy as usize][gx as usize] { px(gx, gy, light, 1.0); }
        }
        // overspray: a few loose specks around the blob
        for _ in 0..5 {
            let a = (next() % 628) as f32 / 100.0;
            let d = 7.5 + (next() % 30) as f32 / 10.0;
            px(6.5 + a.cos() * d, 5.5 + a.sin() * d * 0.8, c, 0.85);
        }
    };
    let digit = |x: f32, y: f32, d: usize, px: f32, c: (f32, f32, f32)| {
        for (row, bits) in DIGITS[d % 10].iter().enumerate() {
            for col in 0..3 { if bits >> (2 - col) & 1 == 1 { rect(x + col as f32 * px, y + row as f32 * px, px.ceil(), px.ceil(), c, 1.0); } }
        }
    };
    let colors = player_colors();
    // each voter's tag on the real button of their pick: at its right end, one slot per player
    for k in 0..v.players {
        let i = v.cursor[k] as usize;
        let Some((bx, by, bw, _bh)) = rects.get(i).copied().flatten() else { continue };
        let right = bx + bw / 2.0;
        let cx = right - (11.0 + 17.0 * (v.players - 1 - k) as f32) * u;
        // still choosing: see-through, following the cursor; locked in: solid
        let solid = v.locked[k] || !v.open;
        tag(cx, by - 3.0 * u, colors[k], (k as u64 + 1) * 1_000_003 + v.id as u64 * 7919 + i as u64 * 31, if solid { 1.0 } else { 0.4 });
    }
    // a tie-break, big on each tied choice: a pixel d20 spins and slows down (0-60 frames), lands on its
    // real roll; the winner glows gold, the loser goes black (60-75), cracks (70-80) and shatters into
    // falling shards (80-125); then the winner is clicked (130). Drawn pixel by pixel, in game pixels.
    if !v.open && v.rolls.iter().any(|&r| r > 0) {
        let t = frame.saturating_sub(v.roll_start) as f32;
        let rad = 14.0f32; // circumradius, game pixels
        // a pointy hexagon of circumradius r, rotated by a: is (x, y) inside?
        let inside = |x: f32, y: f32, a: f32, r: f32| -> bool {
            let (c, sn) = (a.cos(), a.sin());
            let (rx, ry) = (x * c + y * sn, -x * sn + y * c);
            rx.abs() <= r * 0.866 && ry.abs() + rx.abs() * 0.577 <= r
        };
        let seg = |px: f32, py: f32, ax: f32, ay: f32, bx: f32, by: f32| -> f32 {
            let (dx, dy) = (bx - ax, by - ay);
            let k = (((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)).clamp(0.0, 1.0);
            ((px - ax - k * dx).powi(2) + (py - ay - k * dy).powi(2)).sqrt()
        };
        for i in 0..v.count as usize {
            let r = v.rolls[i];
            if r == 0 { continue; }
            let Some((bx, by, _bw, _bh)) = rects[i] else { continue };
            let won = v.winner == Some(i as u32);
            let (gcx, gcy) = ((bx / u).round(), (by / u).round()); // the die's center, in game pixels
            let p = (t / 60.0).min(1.0);
            let spin = 4.0 * std::f32::consts::PI * (1.0 - (1.0 - p).powi(3)) + if p < 1.0 { i as f32 * 0.5 * (1.0 - p) } else { 0.0 };
            let dark = if won { 0.0 } else { ((t - 60.0) / 15.0).clamp(0.0, 1.0) };
            let mix = |a: (f32, f32, f32), b: (f32, f32, f32), k: f32| (a.0 + (b.0 - a.0) * k, a.1 + (b.1 - a.1) * k, a.2 + (b.2 - a.2) * k);
            let black = (0.07, 0.07, 0.09);
            let face = if won && t >= 60.0 { (1.0, 0.88, 0.42) } else { mix((0.95, 0.93, 0.88), black, dark) };
            let line = if won && t >= 60.0 { (0.85, 0.6, 0.1) } else { mix((0.70, 0.67, 0.60), (0.25, 0.25, 0.28), dark) };
            let edge = (0.10, 0.08, 0.12);
            let broken = !won && t >= 80.0;
            let tb = t - 80.0;
            if broken && tb > 45.0 { continue; } // the shards are gone
            // the winner's blessing: heavenly light from the top corner on its side (right half of the
            // screen: from the top right; left half: from the top left), a wide soft cone of god-rays
            // shining diagonally down onto it, with sparks drifting down the light (behind the die)
            if won && t >= 60.0 {
                let tl = t - 60.0;
                let (gw, gh) = (w as f32 / u, h as f32 / u);
                let (sx0, sy0) = if gcx > gw / 2.0 { (gw + 30.0, -40.0) } else { (-30.0, -40.0) };
                let (ax, ay) = (gcx - sx0, gcy - sy0);
                let dist = (ax * ax + ay * ay).sqrt();
                let aim = ay.atan2(ax);
                let open = (tl / 10.0).min(1.0); // the light opens up as it lands
                let half = 0.16 * open;          // the cone's half-angle (radians)
                let mut y = 0.0;
                while y < gh {
                    let mut x = 0.0;
                    while x < gw {
                        let (dx, dy) = (x - sx0, y - sy0);
                        let d = (dx * dx + dy * dy).sqrt();
                        if d < dist + 18.0 {
                            let off = (dy.atan2(dx) - aim).abs();
                            if off < half {
                                let k = 1.0 - off / half;
                                let rays = 0.65 + 0.35 * ((off * 90.0) + t * 0.04).sin();
                                let near = (d / dist).clamp(0.2, 1.0);
                                let end = if d > dist { 1.0 - (d - dist) / 18.0 } else { 1.0 };
                                let a = k * k * rays * near * end * 0.42;
                                if a > 0.03 {
                                    let col = if k > 0.75 { (1.0, 0.98, 0.88) } else { (1.0, 0.86, 0.45) };
                                    rect(x * u, y * u, (2.0 * u).ceil(), (2.0 * u).ceil(), col, a);
                                }
                            }
                        }
                        x += 2.0;
                    }
                    y += 2.0;
                }
                // sparks drifting down the light toward the die
                for k in 0..14 {
                    let f = ((t * 0.6 + k as f32 * 7.3) % 50.0) / 50.0;
                    let spread = ((k as f32 * 1.9).sin()) * half * 0.8;
                    let (px, py) = (sx0 + (aim + spread).cos() * dist * f, sy0 + (aim + spread).sin() * dist * f);
                    rect(px.round() * u, py.round() * u, u.ceil(), u.ceil(), (1.0, 1.0, 0.95), 0.9 * f);
                }
            }
            // the winner's glow: a pulsing gold ring
            if won && t >= 60.0 {
                let a = 0.35 + 0.3 * (t * 0.25).sin();
                for dy in -19..=19 { for dx in -19..=19 {
                    let (x, y) = (dx as f32, dy as f32);
                    if inside(x, y, spin, rad + 4.0) && !inside(x, y, spin, rad + 1.0) {
                        rect((gcx + x) * u, (gcy + y) * u, u.ceil(), u.ceil(), (1.0, 0.8, 0.2), a);
                    }
                }}
            }
            // the facet triangle's corners (a d20's face)
            let tri: Vec<(f32, f32)> = (0..3).map(|k| {
                let a = spin - std::f32::consts::FRAC_PI_2 + k as f32 * 2.0944;
                (a.cos() * rad * 0.62, a.sin() * rad * 0.62)
            }).collect();
            for dy in -16..=16 { for dx in -16..=16 {
                let (x, y) = (dx as f32, dy as f32);
                if !inside(x, y, spin, rad) { continue; }
                let mut col = if !inside(x, y, spin, rad - 1.3) { edge } else { face };
                if col == face {
                    let near = (0..3).map(|k| seg(x, y, tri[k].0, tri[k].1, tri[(k + 1) % 3].0, tri[(k + 1) % 3].1)).fold(9.0f32, f32::min);
                    if near < 0.6 { col = line; }
                    // cracks across the loser before it breaks
                    if !won && t >= 70.0 && ((y - x * 0.4).abs() < 0.5 || (x + y * 0.7 - 2.0).abs() < 0.5) { col = (0.35, 0.35, 0.38); }
                }
                let (mut ox, mut oy, mut alpha) = (0.0, 0.0, 1.0);
                if broken {
                    // six shards by angle, flying out and falling
                    let sector = (((y.atan2(x) + std::f32::consts::PI) / 1.0472) as i32).min(5) as f32;
                    let a = sector * 1.0472 - std::f32::consts::PI + 0.52;
                    let v0 = 0.6 + sector * 0.08;
                    ox = a.cos() * v0 * tb;
                    oy = a.sin() * v0 * tb * 0.6 + 0.05 * tb * tb;
                    alpha = (1.0 - tb / 45.0).max(0.0);
                }
                rect(((gcx + x + ox) * u).round(), ((gcy + y + oy) * u).round(), u.ceil(), u.ceil(), col, alpha);
            }}
            if broken { continue; }
            // the number, big and upright: tumbling faces while it spins, then the real roll
            let shown = if t >= 60.0 { r as usize } else { ((t as usize / 4) * 7 + i * 13 + 5) % 20 + 1 };
            let ink = if dark > 0.5 { (0.55, 0.55, 0.58) } else { (0.10, 0.08, 0.12) };
            let sc = 2.0 * u;
            let (dw, gap) = (3.0 * sc, sc);
            let total = if shown >= 10 { dw * 2.0 + gap } else { dw };
            let (nx, ny) = (gcx * u - total / 2.0, gcy * u - 2.5 * sc);
            if shown >= 10 {
                digit(nx, ny, shown / 10, sc, ink);
                digit(nx + dw + gap, ny, shown % 10, sc, ink);
            } else {
                digit(nx, ny, shown, sc, ink);
            }
        }
    }
    // how to vote, in the game's own font, while the vote is open (and how long is left)
    if v.open {
        let left = 20u32.saturating_sub(v.open_frames / 60);
        let hint = format!("VOTE: UP/DOWN TO CHOOSE - SPACE OR ENTER TO LOCK IN - BACKSPACE TO CHANGE ({left}s)");
        let glyphs = crate::lobby_ui::glyphs();
        let width: f32 = hint.bytes().map(|b| glyphs.get(b as usize).map_or(4.0, |g| g.0 as f32 + 1.0)).sum::<f32>() * u;
        let (x0, y0) = (((w as f32 - width) / 2.0).round(), (h as f32 * 0.008).round());
        rect(x0 - 3.0 * u, y0 - 2.0 * u, width + 6.0 * u, 12.0 * u, (0.05, 0.05, 0.07), 0.85);
        for (ox, oy, col) in [(1.0, 1.0, (0.04, 0.04, 0.06)), (0.0, 0.0, (0.96, 0.96, 0.96))] {
            let mut cx = x0 + ox * u;
            for b in hint.bytes() {
                let (gw, rows) = glyphs.get(b as usize).copied().unwrap_or((3, [0; 8]));
                for (r, bits) in rows.iter().enumerate() {
                    for k in 0..8 { if bits & (0x80 >> k) != 0 { rect(cx + k as f32 * u, y0 + oy * u + r as f32 * u, u.ceil(), u.ceil(), col, 1.0); } }
                }
                cx += (gw as f32 + 1.0) * u;
            }
        }
    }
    // tests: dump_votes = 1 saves the picture 20 frames after each vote
    if crate::config::flag("dump_votes") && (frame + 130 == v.show_until || (v.click_at != 0 && (frame == v.roll_start + 30 || frame == v.roll_start + 72 || frame == v.roll_start + 95))) {
        crate::probe::dump_now(window, frame);
    }
    // put everything back
    matrix_mode(0x1700); pop_matrix();
    matrix_mode(0x1701); pop_matrix();
    pop_attrib();
    if !bind_fb.is_null() { let f: unsafe extern "system" fn(u32, u32) = std::mem::transmute(bind_fb); f(0x8CA9, fb as u32); }
    if !use_program.is_null() { let f: F1 = std::mem::transmute(use_program); f(program as u32); }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn menus_are_not_events() {
        for t in ["- NEW GAME -", "- SELECT -", "- CONTINUE GAME -", "QUIT?", "Credits!", "\u{1}\u{2}"] { assert!(!is_event(t), "{t}"); }
        for t in ["LEAVING", "Death Road to Canada", "Locked Car", "Riches and Gold", "Embarking on the Death Road"] { assert!(is_event(t), "{t}"); }
    }
    #[test]
    fn majority_wins() { let mut r = [0; 4]; assert_eq!(decide(&[1, 1, 0], 3, 7, &mut r), 1); assert_eq!(r, [0; 4]); }
    #[test]
    fn ties_roll_until_one_wins() {
        for seed in 0..500 {
            let mut r = [0; 4];
            let w = decide(&[0, 1], 2, seed, &mut r);
            assert!(w < 2 && r[w as usize] >= 1 && r[w as usize] <= 20);
            assert!(r[w as usize] >= r[1 - w as usize]);
        }
    }
}
