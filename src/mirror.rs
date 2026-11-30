//! Host-authoritative: the guest's thing table becomes a copy of the host's.
//!
//! The host sends the whole THING table (all 599 slots, used or free) as word changes: every
//! `mirror_every` frames it sends the words that changed since its last send, plus a few full slots in
//! rotation (the whole table every ~1 s), so a lost packet heals by itself. Things created or removed on
//! the host are created or removed on the guest the same way: the slot's words change.
//!
//! The guest keeps the host's table as it last heard it (the "shadow") and writes it over its own every
//! frame, so its own AI and spawning can't drift away from the host's world. The guest's pad goes to
//! the host every frame and plays the guest's player there.
//!
//! Online (net = udp or Steam), `mirror = on`: the games run in lockstep through the menus and the map
//! building (so the guest is in the same run), then the host picks a switch frame and both go
//! host-authoritative from it: lockstep stops waiting, the host's world is copied, the guest plays its
//! own player. The host announces the frame with its inputs (net.rs). `mirror_from = N`: switch at host
//! frame N (tests); the in-run trigger comes next.
//!
//! Tests without net (two local copies, own UDP socket):
//!   mirror = host | guest   mirror_port = 47400   mirror_from = 2400 (frame)   mirror_every = 2
//! Both log a hash of the table every 60 host frames ("mirror hash"), to compare the two logs.
use std::net::UdpSocket;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Mutex;
use crate::probe::{THINGS, THING_SIZE, THING_MAX};
use crate::pad::{Pad, MAX_FAKE};

const WORDS: usize = THING_SIZE / 4; // 193
const SLOTS: usize = THING_MAX + 1;  // slot 0 unused
const MTU: usize = 1150;             // Steam P2P unreliable packets: keep under 1200
const ROTATE: usize = 20;            // full slots per send
/// Words that are pointers into each game's own memory (found by diffing two identical runs' tables).
const LOCAL: [usize; 2] = [0x94 / 4, 0x98 / 4];

struct Host { last: Vec<[u32; WORDS]>, rot: usize, sends: u32, bytes: u64, level: crate::level::Host }
struct Guest { shadow: Vec<[u32; WORDS]>, known: Vec<bool>, frame: u32, frame_parts: u16, frame_seen: u16, packets: u32, level: crate::level::Guest, level_logged: u32 }

/// Where mirror packets go: our own socket (tests without net) or the session's connection.
enum Link { Udp { socket: UdpSocket, peer: String, port: u16, host_addr: Option<std::net::SocketAddr> }, Net }

struct Mirror { link: Link, is_host: bool, from: u32, every: u32, me: usize,
    remote: Option<(u32, usize, Pad)>, remote_count: u32, host: Option<Host>, guest: Option<Guest>, inbox: Vec<Vec<u8>> }
static M: Mutex<Option<Mirror>> = Mutex::new(None);
static STARTED: std::sync::Once = std::sync::Once::new();

/// Online: the first host-authoritative frame (0 = not yet). The host sets it, guests hear it.
static SWITCH: AtomicU32 = AtomicU32::new(0);

/// We're a guest (mirror on, not the host).
pub fn is_guest() -> bool { M.lock().unwrap().as_ref().map_or(false, |m| !m.is_host) }

/// We're a guest, host-authoritative at frame n (vote.rs: our event menus wait for the host's picks).
pub fn guest_now(n: u32) -> bool {
    M.lock().unwrap().as_ref().map_or(false, |m| !m.is_host && m.on(n))
}

/// Frame f runs host-authoritative (lockstep doesn't wait for it).
pub fn switched(f: u32) -> bool { let s = SWITCH.load(Ordering::Relaxed); s != 0 && f >= s }
/// The switch frame to announce (the host, online), else 0.
pub fn switch_frame() -> u32 { SWITCH.load(Ordering::Relaxed) }
/// A guest heard the host's switch frame.
pub fn heard_switch(f: u32) {
    if f != 0 && SWITCH.swap(f, Ordering::Relaxed) == 0 { crate::log::line(&format!("mirror: the host goes host-authoritative at frame {f}")); }
}

fn num(k: &str, d: u32) -> u32 { crate::config::get(k).and_then(|v| v.trim().parse().ok()).unwrap_or(d) }

fn start() {
    let role = match crate::config::get("mirror") { Some(r) => r.trim().to_string(), None => return };
    let every = num("mirror_every", 2).max(1);
    let (link, host, me) = if role == "on" {
        let Some(me) = crate::net::me() else { crate::log::line("mirror = on needs a session (net = udp or Steam)"); return };
        (Link::Net, me == 0, me)
    } else {
        let port = num("mirror_port", 47400) as u16;
        let peer = crate::config::get("mirror_peer").map(|s| s.trim().to_string()).unwrap_or("127.0.0.1".into());
        let host = role == "host";
        let socket = if host { UdpSocket::bind("0.0.0.0:0") } else { UdpSocket::bind(("0.0.0.0", port)) };
        let Ok(socket) = socket else { crate::log::line("mirror: can't open the socket"); return };
        let _ = socket.set_nonblocking(true);
        (Link::Udp { socket, peer, port, host_addr: None }, host, num("mirror_me", 1) as usize)
    };
    crate::probe::install_crash_log();
    let from = num("mirror_from", 0);
    crate::log::line(&format!("mirror: {role} ({}), player {me}, from frame {from}, every {every} frames", if host { "host" } else { "guest" }));
    *M.lock().unwrap() = Some(Mirror {
        link, is_host: host, from, every, me, remote: None, remote_count: 0, inbox: Vec::new(),
        host: host.then(|| Host { last: vec![[0; WORDS]; SLOTS], rot: 0, sends: 0, bytes: 0, level: crate::level::Host::new() }),
        guest: (!host).then(|| Guest { shadow: vec![[0; WORDS]; SLOTS], known: vec![false; SLOTS], frame: 0, frame_parts: 0, frame_seen: 0, packets: 0, level: crate::level::Guest::new(), level_logged: 0 }),
    });
}

impl Mirror {
    /// Host: to every guest. Guest: to the host.
    fn send(&mut self, b: &[u8]) {
        let host = self.is_host;
        match &mut self.link {
            Link::Udp { socket, peer, port, host_addr } => {
                if host { let _ = socket.send_to(b, (peer.as_str(), *port)); }
                else if let Some(a) = host_addr { let _ = socket.send_to(b, *a); }
            }
            Link::Net => crate::net::send_mirror(if host { None } else { Some(0) }, b),
        }
    }
    /// What has arrived since the last call.
    fn receive(&mut self) -> Vec<Vec<u8>> {
        let host = self.is_host;
        let mut out = std::mem::take(&mut self.inbox);
        match &mut self.link {
            Link::Udp { socket, host_addr, .. } => {
                let mut buf = [0u8; 2048];
                while let Ok((len, from)) = socket.recv_from(&mut buf) {
                    if !host { *host_addr = Some(from); }
                    out.push(buf[..len].to_vec());
                }
            }
            Link::Net => { crate::net::poll(|_, _, _| {}); out.extend(crate::net::take_mirror()); }
        }
        out
    }
    /// Mirroring runs from frame n on.
    fn on(&self, n: u32) -> bool {
        match self.link { Link::Net => switched(n), Link::Udp { .. } => n >= self.from }
    }
}

fn slot(id: usize) -> *mut u32 { (THINGS + id * THING_SIZE) as *mut u32 }

unsafe fn read_slot(id: usize) -> [u32; WORDS] {
    let mut r = [0u32; WORDS];
    std::ptr::copy_nonoverlapping(slot(id), r.as_mut_ptr(), WORDS);
    r
}

/// FNV-1a over every slot (1..599), the same on both sides when the tables match.
fn hash(table: impl Fn(usize) -> [u32; WORDS]) -> u32 {
    let mut h: u32 = 0x811c9dc5;
    for id in 1..SLOTS { for (i, w) in table(id).into_iter().enumerate() { if !LOCAL.contains(&i) { h = (h ^ w).wrapping_mul(0x01000193); } } }
    h
}

/// The survivors' positions (things 1 and 2), for the log.
fn survivors() -> String {
    unsafe {
        (1..=2).map(|id| {
            let b = THINGS + id * THING_SIZE;
            format!("#{id} map {} at {:.1},{:.1}", *((b + 4) as *const u8), *((b + 0x2c) as *const f32), *((b + 0x30) as *const f32))
        }).collect::<Vec<_>>().join("  ")
    }
}

// Packet: b'T', frame u32, part u16, parts u16, then records:
//   id u16 (bit 15: a full slot, zero the words not listed), count u8, count x (word index u8, value u32)
fn send_frame(m: &mut Mirror, h: &mut Host, n: u32) {
    let mut records: Vec<Vec<u8>> = Vec::new();
    let full_from = h.rot;
    let is_full = |id: usize| (id + SLOTS - full_from) % SLOTS < ROTATE;
    for id in 1..SLOTS {
        let now = unsafe { read_slot(id) };
        let full = is_full(id);
        let mut rec = Vec::new();
        let mut count = 0u8;
        for w in 0..WORDS {
            if if full { now[w] != 0 } else { now[w] != h.last[id][w] } {
                rec.push(w as u8);
                rec.extend_from_slice(&now[w].to_le_bytes());
                count += 1;
            }
        }
        if count == 0 && !full { continue; }
        let mut out = Vec::with_capacity(rec.len() + 3);
        out.extend_from_slice(&((id as u16) | if full { 0x8000 } else { 0 }).to_le_bytes());
        out.push(count);
        out.extend_from_slice(&rec);
        records.push(out);
        h.last[id] = now;
    }
    h.rot = (h.rot + ROTATE) % SLOTS;
    // pack into packets
    let mut packets: Vec<Vec<u8>> = vec![Vec::new()];
    for r in records {
        if packets.last().unwrap().len() + r.len() > MTU - 9 { packets.push(Vec::new()); }
        packets.last_mut().unwrap().extend_from_slice(&r);
    }
    let parts = packets.len() as u16;
    for (i, body) in packets.into_iter().enumerate() {
        let mut p = Vec::with_capacity(body.len() + 9);
        p.push(b'T');
        p.extend_from_slice(&n.to_le_bytes());
        p.extend_from_slice(&(i as u16).to_le_bytes());
        p.extend_from_slice(&parts.to_le_bytes());
        p.extend_from_slice(&body);
        h.bytes += p.len() as u64;
        m.send(&p);
    }
    // the vote (every frame it sends), and the open event's content now and then
    m.send(&crate::vote::host_packet(n));
    if let Some(e) = crate::vote::host_event_packet(n) { m.send(&e); }
    // the level
    for p in crate::level::send(&mut h.level, n, MTU) {
        h.bytes += p.len() as u64;
        m.send(&p);
    }
    h.sends += 1;
}

fn apply(g: &mut Guest, packets: Vec<Vec<u8>>, n: u32) {
    for p in packets {
        let len = p.len();
        if len > 0 && p[0] == b'V' { crate::vote::from_host(&p, n); continue; }
        if len > 0 && p[0] == b'E' { crate::vote::event_from_host(&p); continue; }
        if len > 0 && p[0] == b'L' { crate::level::receive(&mut g.level, &p); continue; }
        if len < 9 || p[0] != b'T' { continue; }
        let p = &p[1..];
        let len = len - 1;
        let frame = u32::from_le_bytes(p[0..4].try_into().unwrap());
        let parts = u16::from_le_bytes(p[6..8].try_into().unwrap());
        if frame < g.frame { continue; } // late
        if frame > g.frame { g.frame = frame; g.frame_parts = parts; g.frame_seen = 0; }
        g.frame_seen += 1;
        g.packets += 1;
        let mut i = 8;
        while i + 3 <= len {
            let raw = u16::from_le_bytes([p[i], p[i + 1]]);
            let (id, full, count) = ((raw & 0x7fff) as usize, raw & 0x8000 != 0, p[i + 2] as usize);
            i += 3;
            if i + count * 5 > len || id == 0 || id >= SLOTS { break; }
            let s = &mut g.shadow[id];
            if full { *s = [0; WORDS]; g.known[id] = true; }
            for _ in 0..count {
                let (w, v) = (p[i] as usize, u32::from_le_bytes(p[i + 1..i + 5].try_into().unwrap()));
                if w < WORDS { s[w] = v; }
                i += 5;
            }
            g.known[id] |= full;
            // a changed word on a slot we never saw in full still counts: the rest was zero on the host
            // only if the host never used it; so wait for the full refresh before trusting it
        }
        if g.frame_seen == g.frame_parts && g.frame % 60 == 0 {
            crate::log::line(&format!("mirror hash @ host frame {}: {:08x} (guest, {} of {} slots known)", g.frame, hash(|id| g.shadow[id]), g.known.iter().filter(|k| **k).count(), SLOTS - 1));
        }
    }
}

/// Once a frame (end of frame n).
pub fn frame(n: u32) {
    STARTED.call_once(start);
    let mut g = M.lock().unwrap();
    let Some(m) = g.as_mut() else { return };
    if n % 60 == 0 { crate::log::line(&format!("mirror @ frame {n}: {}", survivors())); }
    // online, the host picks the switch frame: after every input it already sent (n + 1 + delay)
    if matches!(m.link, Link::Net) && m.host.is_some() && SWITCH.load(Ordering::Relaxed) == 0 && m.from != 0 && n >= m.from {
        let f = n + 2 + crate::inputs::delay();
        SWITCH.store(f, Ordering::Relaxed);
        crate::log::line(&format!("mirror: going host-authoritative at frame {f}"));
    }
    if !m.on(n) { return; }
    let mut host = m.host.take();
    let mut guest = m.guest.take();
    if let Some(h) = host.as_mut() {
        if n % m.every == 0 {
            send_frame(m, h, n);
            if n % 60 == 0 {
                crate::log::line(&format!("mirror hash @ host frame {n}: {:08x} (host; {} sends, {} KB/s)", hash(|id| unsafe { read_slot(id) }), h.sends, h.bytes * 60 / 1024 / (h.sends as u64 * m.every as u64).max(1)));
                crate::log::line(&format!("level hash @ host frame {n}: {:08x} (host)", crate::level::hash_live()));
            }
        }
    }
    if let Some(gst) = guest.as_mut() {
        crate::level::wreck(n);
        let packets = m.receive();
        apply(gst, packets, n);
        crate::level::write(&mut gst.level);
        let lf = crate::level::newest(&gst.level);
        if lf % 60 == 0 && lf != gst.level_logged {
            gst.level_logged = lf;
            crate::log::line(&format!("level hash @ host frame {lf}: {:08x} (guest, {} maps ready)", crate::level::hash_guest(&gst.level), crate::level::ready_maps(&gst.level)));
        }
        if n % 60 == 0 { crate::log::line(&format!("level hash @ guest frame {n}: {:08x} (our own level)", crate::level::hash_live())); }
        // the host's world over ours, for every slot we know
        for id in 1..SLOTS {
            if !gst.known[id] { continue; }
            unsafe {
                // .cyoa (0x94) and .events (0x98) point at script words in each game's own memory: keep
                // ours when our slot holds the same thing, else none
                let p = slot(id);
                let same = *p == gst.shadow[id][0];
                let keep = if same { [*p.add(LOCAL[0]), *p.add(LOCAL[1])] } else { [0, 0] };
                std::ptr::copy_nonoverlapping(gst.shadow[id].as_ptr(), p, WORDS);
                *p.add(LOCAL[0]) = keep[0];
                *p.add(LOCAL[1]) = keep[1];
            }
        }
    }
    m.host = host;
    m.guest = guest;
}

// Guest input: the guest's pad for its player, every frame: b'I', guest frame u32, player u8, 6 axes i16, buttons u32
const INPUT_LEN: usize = 1 + 4 + 1 + 12 + 4;

/// From the input stream, end of frame n, before the pads are scheduled. On the guest: send our player's
/// pad to the host. On the host: the guest's latest pad replaces whatever else plays that player.
pub fn input(n: u32, produced: &mut [Option<Pad>; MAX_FAKE]) {
    STARTED.call_once(start);
    let mut g = M.lock().unwrap();
    let Some(m) = g.as_mut() else { return };
    if !m.on(n) { return; }
    if m.host.is_some() {
        for buf in m.receive() {
            if buf.len() != INPUT_LEN || buf[0] != b'I' { continue; }
            let f = u32::from_le_bytes(buf[1..5].try_into().unwrap());
            let k = buf[5] as usize;
            if k == 0 || k >= MAX_FAKE || LATEST[k].lock().unwrap().map_or(false, |(lf, _)| lf > f) { continue; }
            let mut p = Pad::default();
            for a in 0..6 { p.axes[a] = i16::from_le_bytes([buf[6 + 2 * a], buf[7 + 2 * a]]); }
            p.buttons = u32::from_le_bytes(buf[18..22].try_into().unwrap());
            *LATEST[k].lock().unwrap() = Some((f, p));
            m.remote = Some((f, k, p));
            m.remote_count += 1;
        }
        for k in 1..MAX_FAKE { if let Some((_, p)) = *LATEST[k].lock().unwrap() { produced[k] = Some(p); } }
        if let Some((f, k, p)) = m.remote {
            if n % 60 == 0 { crate::log::line(&format!("mirror input @ frame {n}: P{} from the guest (its frame {f}, {} received): stick {},{} buttons {:#x}", k + 1, m.remote_count, p.axes[0], p.axes[1], p.buttons)); }
        }
    } else {
        // the guest's snapshots may come in here too (one connection): keep them for frame()
        let me = m.me;
        let mut keep = Vec::new();
        for b in m.receive() { keep.push(b); }
        m.inbox.extend(keep);
        // our player only: the others are the host's
        for k in 0..MAX_FAKE { if k != me { produced[k] = Some(Pad::default()); } }
        let p = produced[me].unwrap_or_else(crate::localpad::read);
        let mut pkt = Vec::with_capacity(INPUT_LEN);
        pkt.push(b'I');
        pkt.extend_from_slice(&n.to_le_bytes());
        pkt.push(me as u8);
        for a in p.axes { pkt.extend_from_slice(&a.to_le_bytes()); }
        pkt.extend_from_slice(&p.buttons.to_le_bytes());
        m.send(&pkt);
        if n % 60 == 0 { crate::log::line(&format!("mirror input @ frame {n}: sent P{}: stick {},{} buttons {:#x}", me + 1, p.axes[0], p.axes[1], p.buttons)); }
    }
}

/// The guests' latest pads, per player (host): (their frame, pad).
static LATEST: [Mutex<Option<(u32, Pad)>>; MAX_FAKE] = [const { Mutex::new(None) }; MAX_FAKE];
