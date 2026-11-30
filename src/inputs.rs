//! The lockstep input stream: what every fake pad does on every frame.
//!
//! Inputs never reach the game the moment they happen. Each source (a bot now; online, the local
//! player's pad and the network) schedules its pad state for frame `n + 1 + input_delay`, and at the
//! end of frame n the schedule's entry for frame n + 1 is applied to the fake pads. Every copy applies
//! the same entries on the same frames, so they play out the same. The delay is what gives the
//! network time to deliver a frame's inputs to everyone before that frame runs.
//!
//! death_road_together.ini:
//!   players = 2          fake pads (default 1)
//!   input_delay = 3      frames (default 2)
//!   bot = 1              seeded bots drive the pads (bot_seed = N; bot_players = 0,1 to pick which)
//!   record = <file>      write every applied change: "frame player a0 a1 a2 a3 a4 a5 buttons"
//!   replay = <file>      play a recording instead of the bots
use crate::pad::{Pad, FAKES, MAX_FAKE};
use std::collections::BTreeMap;
use std::io::Write;
use std::sync::Mutex;

type Entry = [Option<Pad>; MAX_FAKE]; // a frame's changes, per player (None: as before)

struct Bot { rng: u64, hold: u32, stick: (i16, i16) }

struct State {
    last: [Pad; MAX_FAKE],   // each player's latest input (for the recording)
    keys_applied: Pad,       // the host's key set as the game last saw it (host_keyboard)
    applied: u32, // the last frame whose inputs went to the pads
    schedule: BTreeMap<u32, Entry>,
    bots: Vec<(usize, Bot)>,
    record: Option<std::fs::File>,
    started: bool,
}

static STATE: Mutex<State> = Mutex::new(State { last: [Pad { axes: [0; 6], buttons: 0 }; MAX_FAKE], keys_applied: Pad { axes: [0; 6], buttons: 0 }, applied: 0, schedule: BTreeMap::new(), bots: Vec::new(), record: None, started: false });

fn num(key: &str, default: u32) -> u32 { crate::config::get(key).and_then(|v| v.trim().parse().ok()).unwrap_or(default) }

pub fn players() -> usize { crate::net::players().unwrap_or_else(|| num("players", 1) as usize).clamp(1, MAX_FAKE) }
/// Frames between an input and its effect. Online, everyone must use the same: the leader's value
/// comes with the start (SESSION_DELAY); otherwise death_road_together.ini, default 2 (4 online).
pub fn delay() -> u32 {
    match SESSION_DELAY.load(std::sync::atomic::Ordering::Relaxed) { 0 => num("input_delay", 2), d => d }
}
pub static SESSION_DELAY: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);

fn start(s: &mut State) {
    s.started = true;
    let seed = num("bot_seed", 1) as u64;
    if let Some(path) = crate::config::get("replay") {
        match std::fs::read_to_string(path.trim()) {
            Ok(text) => {
                let mut changes = 0;
                for line in text.lines() {
                    let v: Vec<i64> = line.split_whitespace().filter_map(|x| x.parse().ok()).collect();
                    if v.len() != 9 || v[1] < 0 || v[1] as usize >= MAX_FAKE { continue; }
                    let mut p = Pad::default();
                    for a in 0..6 { p.axes[a] = v[2 + a] as i16; }
                    p.buttons = v[8] as u32;
                    s.schedule.entry(v[0] as u32).or_insert([None; MAX_FAKE])[v[1] as usize] = Some(p);
                    changes += 1;
                }
                crate::log::line(&format!("inputs: replaying {changes} changes from {}", path.trim()));
            }
            Err(e) => crate::log::line(&format!("inputs: can't read the replay {}: {e}", path.trim())),
        }
    } else if crate::config::flag("bot") {
        let which: Vec<usize> = match (crate::config::get("bot_players"), crate::net::me()) {
            (Some(list), _) => list.split(',').filter_map(|x| x.trim().parse().ok()).filter(|&k| k < players()).collect(),
            (None, Some(me)) => vec![me], // online: our bot plays only our player
            (None, None) => (0..players()).collect(),
        };
        for k in which {
            // each bot its own stream: player 0 with the plain seed plays exactly as the old single bot
            let rng = (seed.wrapping_add(k as u64 * 0x632B_E59B_D9B4_E019)).wrapping_mul(0x9E37_79B9_7F4A_7C15) | 1;
            s.bots.push((k, Bot { rng, hold: 0, stick: (0, 0) }));
        }
        crate::log::line(&format!("inputs: bots on players {:?}, seed {seed}", s.bots.iter().map(|b| b.0).collect::<Vec<_>>()));
    }
    if let Some(path) = crate::config::get("record") {
        s.record = std::fs::File::create(path.trim()).ok();
        crate::log::line(&format!("inputs: recording to {}{}", path.trim(), if s.record.is_none() { " (FAILED to create)" } else { "" }));
    }
    crate::log::line(&format!("inputs: {} players, input delay {} frames", players(), delay()));
}

impl Bot {
    fn next(&mut self) -> u64 {
        self.rng ^= self.rng << 13;
        self.rng ^= self.rng >> 7;
        self.rng ^= self.rng << 17;
        self.rng
    }

    /// Monkey play: hold a stick direction (or none) for 20-90 frames, tap A and X, rarely Start.
    fn step(&mut self) -> Pad {
        let mut p = Pad::default();
        if self.hold == 0 {
            let dir = self.next() % 9;
            let (x, y) = [(0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)][dir as usize];
            self.stick = ((x * 32767) as i16, (y * 32767) as i16);
            self.hold = 20 + (self.next() % 70) as u32;
        } else {
            self.hold -= 1;
        }
        p.axes[0] = self.stick.0;
        p.axes[1] = self.stick.1;
        let r = self.next() % 100;
        if r < 12 { p.buttons |= 1 << 0; }                      // A
        if (12..18).contains(&r) { p.buttons |= 1 << 2; }       // X
        if r == 99 && self.next() % 4 == 0 { p.buttons |= 1 << 6; } // Start
        p
    }
}

/// End of frame n (game loop): schedule the local sources' inputs for frame n + 1 + delay, then apply
/// frame n + 1's entry to the fake pads.
pub fn end_frame(n: u32) {
    let mut s = STATE.lock().unwrap();
    if !s.started { start(&mut s); }
    let target = n + 1 + delay();
    let mut produced: Entry = [None; MAX_FAKE];
    if let Some((f, seed)) = crate::config::get("bot_reseed").and_then(|v| { let (a, b) = v.split_once(':')?; Some((a.trim().parse::<u32>().ok()?, b.trim().parse::<u64>().ok()?)) }) {
        if n == f {
            for (k, bot) in s.bots.iter_mut() { bot.rng = (seed + *k as u64).wrapping_mul(0x9E37_79B9_7F4A_7C15) | 1; }
            crate::log::line(&format!("inputs: bots re-seeded to {seed} at frame {n}"));
        }
    }
    let host_keys = crate::lockstep::host_keyboard();
    for (k, bot) in s.bots.iter_mut() {
        let p = bot.step();
        // (a bot playing the host presses keys: the host is the game's keyboard player)
        produced[*k] = Some(if *k == 0 && host_keys { crate::localpad::keys_from_pad(&p) } else { p });
    }
    crate::mirror::input(n, &mut produced); // host-authoritative: the guest's player
    let online = crate::net::active();
    if let Some(me) = crate::net::me() {
        // online, our player has an input every frame (neutral until a source gives one)
        // our player: the bot if it plays us, else our own keyboard / controller
        // the host plays the game's own keyboard player (P1): its keys; everyone else a controller
        let pad = produced[me].unwrap_or_else(|| if me == 0 && host_keys { crate::localpad::keys_held() } else { crate::localpad::read() });
        {
            // log our own controls as they change (the first 40 changes: enough to see keys arrive)
            static LAST: Mutex<(Pad, u32)> = Mutex::new((Pad { axes: [0; 6], buttons: 0 }, 0));
            let mut l = LAST.lock().unwrap();
            if pad != l.0 && l.1 < 40 {
                l.1 += 1;
                crate::log::line(&format!("controls: frame {n}: stick {},{} buttons {:#x}", pad.axes[0], pad.axes[1], pad.buttons));
            }
            l.0 = pad;
        }
        produced[me] = Some(pad);
        crate::net::send_input(target, pad);
        if crate::config::get("fake_desync_at").and_then(|v| v.trim().parse::<u32>().ok()) == Some(n) {
            // test only: knock this copy's random numbers off, to see the desync check catch it
            unsafe { if crate::probe::read_static_u32(0x567f60).is_some() { *(0x567f60 as *mut u32) ^= 1; } }
            crate::log::line(&format!("test: forced a desync at frame {n}"));
        }
        if n % 60 == 0 && !crate::mirror::switched(n) {
            if let Some(v) = crate::probe::read_static_u32(0x567f60) { crate::net::send_check(n, v); }
        }
    }
    if produced.iter().any(|p| p.is_some()) {
        let e = s.schedule.entry(target).or_insert([None; MAX_FAKE]);
        for k in 0..MAX_FAKE { if produced[k].is_some() { e[k] = produced[k]; } }
    }
    if online && !crate::mirror::switched(n + 1) {
        // frame n + 1 runs only with every player's input for it (none exist before 2 + delay)
        let waited = std::time::Instant::now();
        let mut said = 0;
        let mut last_resend = 0;
        loop {
            let applied = s.applied;
            let sched = &mut s.schedule;
            crate::net::poll(|k, f, p| { if f > applied && !crate::mirror::switched(f) { sched.entry(f).or_insert([None; MAX_FAKE])[k] = Some(p); } });
            let missing: Vec<usize> = if n + 1 < 2 + delay() { Vec::new() } else {
                crate::net::remote_players().into_iter()
                    .filter(|&k| s.schedule.get(&(n + 1)).map_or(true, |e| e[k].is_none())).collect()
            };
            if missing.is_empty() || crate::mirror::switched(n + 1) { break; }
            let secs = waited.elapsed().as_secs();
            if secs >= 2 && secs / 2 != said {
                said = secs / 2;
                crate::log::line(&format!("net: frame {} waiting for player(s) {missing:?} ({secs} s)", n + 1));
            }
            if waited.elapsed().as_millis() / 30 != last_resend {
                last_resend = waited.elapsed().as_millis() / 30;
                crate::net::resend();
            }
            crate::pump_window();
            std::thread::sleep(std::time::Duration::from_millis(1));
        }
    }
    s.applied = n + 1;
    let mut entry = s.schedule.remove(&(n + 1)).unwrap_or([None; MAX_FAKE]);
    crate::vote::step(n, players(), &mut entry); // (during a vote the game gets neutral pads)
    let ticks = crate::lockstep::clock_ms() as u32;
    if s.record.is_some() {
        let last = s.last;
        if let Some(file) = s.record.as_mut() {
            for k in 0..MAX_FAKE {
                if let Some(p) = entry[k] {
                    if p != last[k] { let _ = writeln!(file, "{} {k} {} {} {} {} {} {} {}", n + 1, p.axes[0], p.axes[1], p.axes[2], p.axes[3], p.axes[4], p.axes[5], p.buttons); }
                }
            }
        }
    }
    for k in 0..MAX_FAKE { if let Some(p) = entry[k] { s.last[k] = p; } }
    let mut f = FAKES.lock().unwrap();
    // player 0 is the game's keyboard player (host_keyboard): its key set becomes key events; players
    // 1.. are fake controllers 0..; otherwise player k is fake controller k
    let first_pad = if host_keys { 1 } else { 0 };
    if host_keys {
        if let Some(keys) = entry[0] {
            let before = s.keys_applied;
            for code in 4..96usize {
                let (was, now) = (crate::localpad::key_down(&before, code), crate::localpad::key_down(&keys, code));
                if was != now { f.queue.push_back(crate::pad::key_event(code, crate::localpad::keycode(code), now, ticks)); }
            }
            // the host's mouse: moved and clicked at the same place of the window on every copy
            let (bx, by, bl, br, _) = crate::localpad::mouse_of(&before);
            let (x, y, l, r, seen) = crate::localpad::mouse_of(&keys);
            if seen {
                let (w, h) = crate::window_size();
                let (px, py) = ((x as i64 * w as i64 / 4096) as i32, (y as i64 * h as i64 / 4096) as i32);
                if (x, y) != (bx, by) { f.queue.push_back(crate::pad::mouse_motion(px, py, ticks)); }
                if l != bl { f.queue.push_back(crate::pad::mouse_button(1, l, px, py, ticks)); }
                if r != br { f.queue.push_back(crate::pad::mouse_button(3, r, px, py, ticks)); }
            }
            s.keys_applied = keys;
        }
    }
    for k in first_pad..MAX_FAKE {
        let slot = k - first_pad;
        if slot >= f.count { break; }
        let Some(p) = entry[k] else { continue };
        if p == f.pads[slot] { continue; }
        f.set(slot, p, ticks);
    }
}
