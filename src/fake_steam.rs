//! A stand-in for the Steam calls the lobby and the netcode make, for tests with several copies on
//! one PC (one PC can only run one Steam account). death_road_together.ini: fake_steam = 1 (2, 3...).
//!
//! Each copy is "player <n>" with id 76500000000000000 + n and listens on 127.0.0.1:47300 + n. The
//! copy that makes a lobby keeps it (lobby id = 4200 + its n): members, owner, lobby data. Every
//! 200 ms it sends the whole lobby to its members. P2P packets go straight to the other copy's port.
//! Async calls (make / join a lobby) finish on the next poll, like Steam's call results.
use std::collections::BTreeMap;
use std::net::UdpSocket;
use std::sync::Mutex;
use std::time::Instant;

const BASE_ID: u64 = 76_500_000_000_000_000;
const PORT: u16 = 47300;

pub struct Fake {
    me: u64,
    n: u64,
    socket: UdpSocket,
    st: Mutex<St>,
}

#[derive(Default)]
struct St {
    lobby: u64,                       // the lobby we're in (0: none)
    hosting: bool,
    members: Vec<u64>,                // owner first
    data: BTreeMap<String, String>,
    joinable: bool,
    calls: Vec<(u64, Vec<u8>)>,       // finished calls: (call id, result bytes)
    pending_join: Option<(u64, u64)>, // (call id, lobby)
    next_call: u64,
    inbox: Vec<(u64, Vec<u8>)>,       // P2P packets for receive()
    last_sync: Option<Instant>,
}

fn port_of(id: u64) -> u16 { PORT + (id - BASE_ID) as u16 }
fn host_of(lobby: u64) -> u64 { BASE_ID + (lobby - 4200) }

impl Fake {
    pub fn new(n: u64) -> Option<Fake> {
        let socket = UdpSocket::bind(("127.0.0.1", PORT + n as u16)).ok()?;
        socket.set_nonblocking(true).ok()?;
        crate::log::line(&format!("fake steam: I am TestPlayer{n} on port {}", PORT + n as u16));
        Some(Fake { me: BASE_ID + n, n, socket, st: Mutex::new(St { next_call: 1, joinable: true, ..Default::default() }) })
    }
    pub fn me(&self) -> u64 { self.me }
    pub fn name(&self, id: u64) -> String { format!("TestPlayer{}", id.saturating_sub(BASE_ID)) }

    fn send_to(&self, id: u64, b: &[u8]) { let _ = self.socket.send_to(b, ("127.0.0.1", port_of(id))); }

    fn new_call(st: &mut St) -> u64 { st.next_call += 1; st.next_call }

    pub fn create_lobby(&self) -> u64 {
        let mut st = self.st.lock().unwrap();
        let call = Self::new_call(&mut st);
        st.lobby = 4200 + self.n;
        st.hosting = true;
        st.members = vec![self.me];
        let mut r = vec![0u8; 16];
        r[0] = 1; // k_EResultOK
        r[8..16].copy_from_slice(&st.lobby.to_le_bytes());
        st.calls.push((call, r));
        call
    }
    pub fn join_lobby(&self, lobby: u64) -> u64 {
        let mut st = self.st.lock().unwrap();
        let call = Self::new_call(&mut st);
        st.pending_join = Some((call, lobby));
        drop(st);
        let mut b = b"J".to_vec();
        b.extend_from_slice(&self.me.to_le_bytes());
        self.send_to(host_of(lobby), &b);
        call
    }
    pub fn leave_lobby(&self, _lobby: u64) { let mut st = self.st.lock().unwrap(); st.lobby = 0; st.hosting = false; st.members.clear(); }
    pub fn members(&self, _lobby: u64) -> Vec<u64> { self.st.lock().unwrap().members.clone() }
    pub fn owner(&self, _lobby: u64) -> u64 { self.st.lock().unwrap().members.first().copied().unwrap_or(0) }
    pub fn set_data(&self, _lobby: u64, k: &str, v: &str) -> bool {
        let mut st = self.st.lock().unwrap();
        if !st.hosting { return false; }
        st.data.insert(k.into(), v.into());
        st.last_sync = None; // tell the members now
        true
    }
    pub fn data(&self, _lobby: u64, k: &str) -> String { self.st.lock().unwrap().data.get(k).cloned().unwrap_or_default() }
    pub fn set_joinable(&self, on: bool) { self.st.lock().unwrap().joinable = on; }
    pub fn result(&self, call: u64) -> Option<Result<Vec<u8>, ()>> {
        self.pump();
        let mut st = self.st.lock().unwrap();
        let i = st.calls.iter().position(|c| c.0 == call)?;
        Some(Ok(st.calls.remove(i).1))
    }
    pub fn send(&self, to: u64, data: &[u8]) -> bool {
        let mut b = b"P".to_vec();
        b.extend_from_slice(&self.me.to_le_bytes());
        b.extend_from_slice(data);
        self.send_to(to, &b);
        true
    }
    pub fn receive(&self) -> Option<(u64, Vec<u8>)> {
        self.pump();
        let mut st = self.st.lock().unwrap();
        if st.inbox.is_empty() { None } else { Some(st.inbox.remove(0)) }
    }

    /// Read the socket: joins (host), lobby state (members), P2P packets; host: share the lobby.
    pub fn pump(&self) {
        let mut buf = vec![0u8; 65536];
        let mut st = self.st.lock().unwrap();
        while let Ok((len, _)) = self.socket.recv_from(&mut buf) {
            let b = &buf[..len];
            if len < 9 { continue; }
            let from = u64::from_le_bytes(b[1..9].try_into().unwrap());
            match b[0] {
                b'J' if st.hosting => {
                    if st.joinable && st.members.len() < 4 && !st.members.contains(&from) { st.members.push(from); }
                    st.last_sync = None;
                }
                b'L' if !st.hosting => { // lobby state: lobby u64, members, then key=value lines
                    let lobby = from;
                    let text = String::from_utf8_lossy(&b[9..]).into_owned();
                    let mut lines = text.split('\n');
                    let members: Vec<u64> = lines.next().unwrap_or("").split(',').filter_map(|x| x.parse().ok()).collect();
                    if let Some((call, want)) = st.pending_join {
                        if want == lobby {
                            let ok = members.contains(&self.me);
                            let mut r = vec![0u8; 24];
                            r[0..8].copy_from_slice(&lobby.to_le_bytes());
                            r[16] = if ok { 1 } else { 2 };
                            st.calls.push((call, r));
                            st.pending_join = None;
                            if ok { st.lobby = lobby; }
                        }
                    }
                    if st.lobby == lobby {
                        st.members = members;
                        st.data = lines.filter_map(|l| l.split_once('=')).map(|(k, v)| (k.to_string(), v.to_string())).collect();
                    }
                }
                b'P' => st.inbox.push((from, b[9..].to_vec())),
                _ => {}
            }
        }
        if st.hosting && st.last_sync.map_or(true, |t| t.elapsed().as_millis() > 200) {
            st.last_sync = Some(Instant::now());
            let mut text = st.members.iter().map(|m| m.to_string()).collect::<Vec<_>>().join(",");
            for (k, v) in &st.data { text.push('\n'); text.push_str(k); text.push('='); text.push_str(v); }
            let mut b = b"L".to_vec();
            b.extend_from_slice(&st.lobby.to_le_bytes());
            b.extend_from_slice(text.as_bytes());
            for &m in st.members.iter().filter(|&&m| m != self.me) { let _ = self.socket.send_to(&b, ("127.0.0.1", port_of(m))); }
        }
    }
}
