//! Host-authoritative step 2, the snapshot test: the host sends its world's things (room, position,
//! velocity, angle) about 10 times a second; the guest writes them over its own.
//!
//! death_road_together.ini (tests, two local copies):
//!   mirror = host | guest      mirror_port = 47400      mirror_from = 2400 (frame)
//! The host sends to 127.0.0.1:mirror_port, the guest listens there. Every 60 frames both log the
//! first two things (the survivors) so the runs can be compared.
use std::net::UdpSocket;
use std::sync::Mutex;
use crate::probe::{THINGS, THING_SIZE, THING_MAX};

struct Mirror { socket: UdpSocket, host: bool, from: u32, port: u16, applied: u32, missing: u32 }
static M: Mutex<Option<Mirror>> = Mutex::new(None);
static STARTED: std::sync::Once = std::sync::Once::new();

const REC: usize = 2 + 1 + 4 * 7; // id, map, pos xyz, vel xyz, angle

fn start() {
    let role = match crate::config::get("mirror") { Some(r) => r.trim().to_string(), None => return };
    let port: u16 = crate::config::get("mirror_port").and_then(|v| v.trim().parse().ok()).unwrap_or(47400);
    let from: u32 = crate::config::get("mirror_from").and_then(|v| v.trim().parse().ok()).unwrap_or(0);
    let host = role == "host";
    let socket = if host { UdpSocket::bind("127.0.0.1:0") } else { UdpSocket::bind(("127.0.0.1", port)) };
    let Ok(socket) = socket else { crate::log::line("mirror: can't open the socket"); return };
    let _ = socket.set_nonblocking(true);
    crate::log::line(&format!("mirror: {role}, from frame {from}, port {port}"));
    *M.lock().unwrap() = Some(Mirror { socket, host, from, port, applied: 0, missing: 0 });
}

unsafe fn base(id: usize) -> usize { THINGS + id * THING_SIZE }
unsafe fn rd_u16(a: usize) -> u16 { std::ptr::read_volatile(a as *const u16) }
unsafe fn rd_f(a: usize) -> f32 { std::ptr::read_volatile(a as *const f32) }

/// The survivors' positions (things 1 and 2), for the log.
fn survivors() -> String {
    unsafe {
        (1..=2).map(|id| {
            let b = base(id);
            format!("#{id} map {} at {:.1},{:.1}", *((b + 4) as *const u8), rd_f(b + 0x2c), rd_f(b + 0x30))
        }).collect::<Vec<_>>().join("  ")
    }
}

/// Once a frame (end of frame n).
pub fn frame(n: u32) {
    STARTED.call_once(start);
    let mut g = M.lock().unwrap();
    let Some(m) = g.as_mut() else { return };
    if n % 60 == 0 { crate::log::line(&format!("mirror @ frame {n}: {}  (applied {}, missing on guest {})", survivors(), m.applied, m.missing)); }
    if n < m.from { return; }
    unsafe {
        if m.host {
            if n % 6 != 0 { return; }
            // every thing in use, in packets of up to 40
            let mut pkt: Vec<u8> = Vec::with_capacity(40 * REC);
            for id in 1..=THING_MAX {
                let b = base(id);
                if rd_u16(b) == 0 { continue; }
                pkt.extend_from_slice(&(id as u16).to_le_bytes());
                pkt.push(*((b + 4) as *const u8));
                for o in [0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40, 0x44] { pkt.extend_from_slice(&rd_f(b + o).to_le_bytes()); }
                if pkt.len() >= 40 * REC { let _ = m.socket.send_to(&pkt, ("127.0.0.1", m.port)); pkt.clear(); }
            }
            if !pkt.is_empty() { let _ = m.socket.send_to(&pkt, ("127.0.0.1", m.port)); }
        } else {
            let mut buf = [0u8; 2048];
            while let Ok((len, _)) = m.socket.recv_from(&mut buf) {
                for r in buf[..len].chunks_exact(REC) {
                    let id = u16::from_le_bytes([r[0], r[1]]) as usize;
                    if id == 0 || id > THING_MAX { continue; }
                    let b = base(id);
                    if rd_u16(b) == 0 { m.missing += 1; continue; } // not in use on our side
                    *((b + 4) as *mut u8) = r[2];
                    for (k, o) in [0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40, 0x44].iter().enumerate() {
                        let v = f32::from_le_bytes(r[3 + 4 * k..7 + 4 * k].try_into().unwrap());
                        std::ptr::write_volatile((b + o) as *mut f32, v);
                    }
                    m.applied += 1;
                }
            }
        }
    }
}
