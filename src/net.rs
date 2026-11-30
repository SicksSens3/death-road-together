//! Online lockstep: the players' inputs over the network, and a desync check.
//!
//! Each copy plays one player (net_me). Its pad state for frame t = n + 1 + input_delay goes to every
//! peer, together with its previous 7 frames, so a lost packet costs nothing; a frame does not run
//! until every player's input for it has arrived (inputs.rs waits). Every 60 frames each copy sends
//! the game's random-number state for that frame; a peer whose value differs has desynced.
//!
//! Transport: UDP (net = udp). For two copies on one PC, or a LAN:
//!   net = udp
//!   net_me = 0                        this copy's player
//!   net_bind = 127.0.0.1:47100        our address
//!   net_peers = 1@127.0.0.1:47101     the others: player@address, comma-separated
//! Steam (relayed P2P, lobbies, invites) comes next behind the same send/receive.
use crate::pad::{Pad, MAX_FAKE};
use std::collections::{BTreeMap, VecDeque};
use std::net::{SocketAddr, UdpSocket};
use std::sync::Mutex;

const MAGIC: [u8; 2] = *b"DT";
const INPUTS: u8 = 1;
const CHECK: u8 = 2;
const MIRROR: u8 = 3; // host-authoritative (mirror.rs): DT, 3, player, payload
const HISTORY: usize = 8;

#[derive(Clone, Copy, PartialEq, Debug)]
enum Peer { Udp(SocketAddr), Steam(u64) }

struct Net {
    socket: Option<UdpSocket>,
    me: usize,
    players: usize,
    peers: Vec<(usize, Peer)>,
    sent: VecDeque<(u32, Pad)>,          // our last frames, newest last
    my_checks: BTreeMap<u32, u32>,       // frame -> our RNG state
    their_checks: Vec<(usize, u32, u32)>, // (player, frame, value) not yet compared
    desynced: bool,
}

static NET: Mutex<Option<Net>> = Mutex::new(None);
static MIRROR_IN: Mutex<Vec<Vec<u8>>> = Mutex::new(Vec::new());
static MIRROR_COUNT: std::sync::atomic::AtomicU32 = std::sync::atomic::AtomicU32::new(0);

/// A mirror packet: to one player, or everyone (None).
pub fn send_mirror(to: Option<usize>, payload: &[u8]) {
    let g = NET.lock().unwrap();
    let Some(n) = g.as_ref() else { return };
    let mut b = Vec::with_capacity(payload.len() + 4);
    b.extend_from_slice(&[MAGIC[0], MAGIC[1], MIRROR, n.me as u8]);
    b.extend_from_slice(payload);
    for (k, peer) in &n.peers {
        if to.map_or(false, |t| t != *k) || lose() { continue; }
        match peer {
            Peer::Udp(addr) => { if let Some(s) = &n.socket { let _ = s.send_to(&b, addr); } }
            Peer::Steam(id) => { if let Some(api) = crate::steam::api() { api.send(*id, &b, false); } }
        }
    }
}

/// The mirror packets that arrived (payloads), taken.
pub fn take_mirror() -> Vec<Vec<u8>> { std::mem::take(&mut *MIRROR_IN.lock().unwrap()) }
static LOSS_RNG: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0x2545_F491_4F6C_DD1D);

/// Test only: net_loss = 20 drops that percent of our outgoing packets.
fn lose() -> bool {
    let pct: u64 = crate::config::get("net_loss").and_then(|v| v.trim().parse().ok()).unwrap_or(0);
    if pct == 0 { return false; }
    let mut x = LOSS_RNG.load(std::sync::atomic::Ordering::Relaxed);
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    LOSS_RNG.store(x, std::sync::atomic::Ordering::Relaxed);
    x % 100 < pct
}
static TRIED: std::sync::Once = std::sync::Once::new();

/// On when death_road_together.ini has net = udp (and its settings parse).
pub fn active() -> bool {
    TRIED.call_once(start);
    NET.lock().unwrap().is_some()
}

/// The players in this session (online), else None.
pub fn players() -> Option<usize> { if !active() { return None; } NET.lock().unwrap().as_ref().map(|n| n.players) }

/// Online through Steam: the lobby's players, in order (the leader is player 0).
pub fn use_steam(players: &[u64], me: usize) {
    let peers = players.iter().enumerate().filter(|&(k, _)| k != me).map(|(k, &id)| (k, Peer::Steam(id))).collect::<Vec<_>>();
    crate::log::line(&format!("net: steam, I am player {me} of {}, peers {:?}", players.len(), peers));
    *NET.lock().unwrap() = Some(Net { socket: None, me, players: players.len(), peers, sent: VecDeque::new(), my_checks: BTreeMap::new(), their_checks: Vec::new(), desynced: false });
}

fn send_all(n: &Net, b: &[u8]) {
    for (_, peer) in &n.peers {
        if lose() { continue; }
        match peer {
            Peer::Udp(addr) => { if let Some(s) = &n.socket { let _ = s.send_to(b, addr); } }
            Peer::Steam(id) => { if let Some(api) = crate::steam::api() { api.send(*id, b, false); } }
        }
    }
}

pub fn me() -> Option<usize> { if !active() { return None; } NET.lock().unwrap().as_ref().map(|n| n.me) }

fn start() {
    if NET.lock().unwrap().is_some() { return; } // (Steam: the lobby set it up)
    if crate::config::get("net").map(|v| v.trim().to_string()) != Some("udp".into()) { return; }
    let me: usize = crate::config::get("net_me").and_then(|v| v.trim().parse().ok()).unwrap_or(0);
    let bind = crate::config::get("net_bind").unwrap_or_default();
    let peers: Vec<(usize, Peer)> = crate::config::get("net_peers").unwrap_or_default().split(',')
        .filter_map(|p| { let (k, a) = p.trim().split_once('@')?; Some((k.trim().parse().ok()?, Peer::Udp(a.trim().parse().ok()?))) })
        .filter(|&(k, _): &(usize, Peer)| k < MAX_FAKE && k != me)
        .collect();
    let players = peers.iter().map(|p| p.0 + 1).max().unwrap_or(1).max(me + 1);
    let socket = match UdpSocket::bind(bind.trim()) {
        Ok(s) => s,
        Err(e) => { crate::log::line(&format!("net: can't bind {}: {e}", bind.trim())); return; }
    };
    let _ = socket.set_nonblocking(true);
    crate::log::line(&format!("net: udp, I am player {me} on {}, peers {:?}", bind.trim(), peers));
    *NET.lock().unwrap() = Some(Net { socket: Some(socket), me, players, peers, sent: VecDeque::new(), my_checks: BTreeMap::new(), their_checks: Vec::new(), desynced: false });
}

fn put_pad(b: &mut Vec<u8>, p: &Pad) {
    for a in p.axes { b.extend_from_slice(&a.to_le_bytes()); }
    b.extend_from_slice(&p.buttons.to_le_bytes());
}

fn get_pad(b: &[u8]) -> Pad {
    let mut p = Pad::default();
    for a in 0..6 { p.axes[a] = i16::from_le_bytes([b[2 * a], b[2 * a + 1]]); }
    p.buttons = u32::from_le_bytes([b[12], b[13], b[14], b[15]]);
    p
}

/// Our pad for frame t: remember it and send it, with our previous frames, to every peer.
pub fn send_input(t: u32, pad: Pad) {
    let mut g = NET.lock().unwrap();
    let Some(n) = g.as_mut() else { return };
    n.sent.push_back((t, pad));
    while n.sent.len() > HISTORY { n.sent.pop_front(); }
    // DT, INPUTS, player, count, then (frame u32, pad 16 bytes) per entry
    let mut b = vec![MAGIC[0], MAGIC[1], INPUTS, n.me as u8, n.sent.len() as u8];
    for (f, p) in &n.sent { b.extend_from_slice(&f.to_le_bytes()); put_pad(&mut b, p); }
    let sw = crate::mirror::switch_frame();
    if n.me == 0 && sw != 0 { b.extend_from_slice(&sw.to_le_bytes()); } // host-authoritative from this frame
    send_all(n, &b);
}

/// While we wait for a peer: send our recent inputs again (a lost packet with nothing newer behind
/// it would otherwise leave both copies waiting for each other forever).
pub fn resend() {
    let g = NET.lock().unwrap();
    let Some(n) = g.as_ref() else { return };
    if n.sent.is_empty() { return; }
    let mut b = vec![MAGIC[0], MAGIC[1], INPUTS, n.me as u8, n.sent.len() as u8];
    for (f, p) in &n.sent { b.extend_from_slice(&f.to_le_bytes()); put_pad(&mut b, p); }
    let sw = crate::mirror::switch_frame();
    if n.me == 0 && sw != 0 { b.extend_from_slice(&sw.to_le_bytes()); } // host-authoritative from this frame
    send_all(n, &b);
}

/// Every 60 frames: our RNG state for frame f, to every peer.
pub fn send_check(f: u32, value: u32) {
    let mut g = NET.lock().unwrap();
    let Some(n) = g.as_mut() else { return };
    n.my_checks.insert(f, value);
    while n.my_checks.len() > 64 { let k = *n.my_checks.keys().next().unwrap(); n.my_checks.remove(&k); }
    let mut b = vec![MAGIC[0], MAGIC[1], CHECK, n.me as u8];
    b.extend_from_slice(&f.to_le_bytes());
    b.extend_from_slice(&value.to_le_bytes());
    send_all(n, &b);
}

/// Read what has arrived: inputs into the schedule (`put(player, frame, pad)`), checks compared.
pub fn poll(mut put: impl FnMut(usize, u32, Pad)) {
    let mut g = NET.lock().unwrap();
    let Some(n) = g.as_mut() else { return };
    let mut buf = [0u8; 1500];
    let mut packets: Vec<(Peer, Vec<u8>)> = Vec::new();
    if let Some(sock) = &n.socket {
        while let Ok((len, from)) = sock.recv_from(&mut buf) { packets.push((Peer::Udp(from), buf[..len].to_vec())); }
    }
    if n.peers.iter().any(|p| matches!(p.1, Peer::Steam(_))) {
        if let Some(api) = crate::steam::api() { while let Some((from, data)) = api.receive() { packets.push((Peer::Steam(from), data)); } }
    }
    for (from, b) in packets {
        let b = &b[..];
        let len = b.len();
        if len < 4 || b[0..2] != MAGIC { continue; }
        let player = b[3] as usize;
        if player >= MAX_FAKE || player == n.me || !n.peers.iter().any(|&(k, a)| k == player && a == from) { continue; }
        match b[2] {
            INPUTS if len >= 5 => {
                let count = b[4] as usize;
                for i in 0..count {
                    let o = 5 + i * 20;
                    if o + 20 > len { break; }
                    put(player, u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]]), get_pad(&b[o + 4..o + 20]));
                }
                let end = 5 + count * 20;
                if player == 0 && len == end + 4 { crate::mirror::heard_switch(u32::from_le_bytes([b[end], b[end + 1], b[end + 2], b[end + 3]])); }
            }
            MIRROR => {
                let c = MIRROR_COUNT.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
                if c < 3 || c % 1000 == 0 { crate::log::line(&format!("net: mirror packet {c} from player {player}, {} bytes", len)); }
                MIRROR_IN.lock().unwrap().push(b[4..].to_vec())
            }
            CHECK if len >= 12 => {
                let f = u32::from_le_bytes([b[4], b[5], b[6], b[7]]);
                let v = u32::from_le_bytes([b[8], b[9], b[10], b[11]]);
                n.their_checks.push((player, f, v));
            }
            _ => {}
        }
    }
    // compare the checks we can
    let mut keep = Vec::new();
    for (k, f, v) in std::mem::take(&mut n.their_checks) {
        match n.my_checks.get(&f) {
            Some(&mine) if mine != v => {
                if !n.desynced { crate::log::line(&format!("net: DESYNC with player {k} at frame {f} (ours {mine:08x}, theirs {v:08x})")); }
                n.desynced = true;
            }
            Some(_) => {}
            None => if n.my_checks.keys().next().map_or(true, |&first| f > first) { keep.push((k, f, v)); },
        }
    }
    n.their_checks = keep;
}

/// The players this copy needs inputs from (everyone but us).
pub fn remote_players() -> Vec<usize> {
    NET.lock().unwrap().as_ref().map(|n| n.peers.iter().map(|p| p.0).collect()).unwrap_or_default()
}
