//! Host-authoritative: the level (the maps and their tiles), host to guest, like the things (mirror.rs).
//!
//! The game keeps up to 8 maps (the outside and the buildings' rooms) in a table at 0x86dbc0, 0x34 bytes
//! each: +0 the tileset (static), +4 its tiles (heap), +8 width, +0xc height, then tile size, scale and
//! pixel sizes. A tile is 0x110 bytes (struct 4 in docs/re/struct_fields.txt), tile (x, y) at
//! tiles + (y * w + x) * 0x110. Diffing two identical runs: only the +4 pointer differs between games.
//!
//! The host sends each map's header (its 13 words) every send, and the tiles' changed words plus some
//! full tiles in rotation (a lost packet heals). The guest keeps a copy; once it has every tile of a map
//! in full, it sizes its own map to match (the game's own resize, 0x47d380, on the map picked with
//! 0x47d2e0) and writes the host's tiles and header over its own every frame.
//!
//! Packet: b'L', frame u32, then records:
//!   0, map u8, 13 x u32                                    a map's header
//!   1, map u8, tile u16, count u8 (bit 7: full), count x (word u8, value u32)   a tile's words
use crate::probe::{MAPS, MAP_SIZE, TILE_SIZE};

pub const MAX_MAPS: usize = 8;
const HEADER_WORDS: usize = MAP_SIZE / 4; // 13
const TILE_WORDS: usize = TILE_SIZE / 4;  // 68
const REFRESH: usize = 60;                // sends to refresh every tile in full (~2 s)

#[derive(Clone, Default)]
struct Map { header: [u32; HEADER_WORDS], tiles: Vec<u32> } // tiles: w * h * 68 words

fn dims(h: &[u32; HEADER_WORDS]) -> (usize, usize) {
    let (w, hh) = (h[2] as i32, h[3] as i32);
    if h[1] == 0 || w <= 0 || hh <= 0 || w > 1024 || hh > 1024 { (0, 0) } else { (w as usize, hh as usize) }
}

unsafe fn read_map(k: usize) -> Map {
    let a = MAPS + k * MAP_SIZE;
    let mut header = [0u32; HEADER_WORDS];
    std::ptr::copy_nonoverlapping(a as *const u32, header.as_mut_ptr(), HEADER_WORDS);
    let (w, h) = dims(&header);
    let mut tiles = vec![0u32; w * h * TILE_WORDS];
    if w > 0 { std::ptr::copy_nonoverlapping(header[1] as *const u32, tiles.as_mut_ptr(), tiles.len()); }
    Map { header, tiles }
}

pub struct Host { last: Vec<Map>, rot: Vec<usize> }
impl Host { pub fn new() -> Host { Host { last: vec![Map::default(); MAX_MAPS], rot: vec![0; MAX_MAPS] } } }

/// The host's level, as packets: headers, changed tile words, a few full tiles.
pub fn send(h: &mut Host, n: u32, mtu: usize) -> Vec<Vec<u8>> {
    let mut records: Vec<Vec<u8>> = Vec::new();
    for k in 0..MAX_MAPS {
        let now = unsafe { read_map(k) };
        let mut r = vec![0u8, k as u8];
        for w in now.header { r.extend_from_slice(&w.to_le_bytes()); }
        records.push(r);
        let (w, hh) = dims(&now.header);
        let tiles = w * hh;
        if h.last[k].tiles.len() != now.tiles.len() { h.last[k].tiles = vec![0; now.tiles.len()]; h.rot[k] = 0; }
        let from = h.rot[k];
        let rotate = (tiles / REFRESH).max(4);
        for t in 0..tiles {
            let full = tiles > 0 && (t + tiles - from % tiles.max(1)) % tiles < rotate;
            let base = t * TILE_WORDS;
            let mut rec = Vec::new();
            let mut count = 0u8;
            for wd in 0..TILE_WORDS {
                let v = now.tiles[base + wd];
                if if full { v != 0 } else { v != h.last[k].tiles[base + wd] } {
                    rec.push(wd as u8);
                    rec.extend_from_slice(&v.to_le_bytes());
                    count += 1;
                }
            }
            if count == 0 && !full { continue; }
            let mut r = vec![1u8, k as u8];
            r.extend_from_slice(&(t as u16).to_le_bytes());
            r.push(count | if full { 0x80 } else { 0 });
            r.extend_from_slice(&rec);
            records.push(r);
        }
        if tiles > 0 { h.rot[k] = (from + rotate) % tiles; }
        h.last[k] = now;
    }
    let mut packets: Vec<Vec<u8>> = Vec::new();
    for r in records {
        if packets.last().map_or(true, |p| p.len() + r.len() > mtu) {
            let mut p = vec![b'L'];
            p.extend_from_slice(&n.to_le_bytes());
            packets.push(p);
        }
        packets.last_mut().unwrap().extend_from_slice(&r);
    }
    packets
}

pub struct Guest { shadow: Vec<Map>, full: Vec<Vec<bool>>, full_count: Vec<usize>, frame: u32, resized: u32 }
impl Guest {
    pub fn new() -> Guest { Guest { shadow: vec![Map::default(); MAX_MAPS], full: vec![Vec::new(); MAX_MAPS], full_count: vec![0; MAX_MAPS], frame: 0, resized: 0 } }
    fn ready(&self, k: usize) -> bool { let (w, h) = dims(&self.shadow[k].header); w > 0 && self.full_count[k] == w * h }
}

/// A level packet from the host.
pub fn receive(g: &mut Guest, p: &[u8]) {
    if p.len() < 5 || p[0] != b'L' { return; }
    let frame = u32::from_le_bytes(p[1..5].try_into().unwrap());
    if frame + 120 < g.frame { return; } // very late
    g.frame = g.frame.max(frame);
    let mut i = 5;
    while i + 2 <= p.len() {
        let (kind, k) = (p[i], p[i + 1] as usize);
        i += 2;
        if k >= MAX_MAPS { return; }
        match kind {
            0 => {
                if i + MAP_SIZE > p.len() { return; }
                let mut header = [0u32; HEADER_WORDS];
                for w in 0..HEADER_WORDS { header[w] = u32::from_le_bytes(p[i + 4 * w..i + 4 * w + 4].try_into().unwrap()); }
                i += MAP_SIZE;
                let s = &mut g.shadow[k];
                let (w, h) = dims(&header);
                if dims(&s.header) != (w, h) || s.tiles.len() != w * h * TILE_WORDS {
                    s.tiles = vec![0; w * h * TILE_WORDS];
                    g.full[k] = vec![false; w * h];
                    g.full_count[k] = 0;
                }
                s.header = header;
            }
            1 => {
                if i + 3 > p.len() { return; }
                let t = u16::from_le_bytes([p[i], p[i + 1]]) as usize;
                let (count, full) = ((p[i + 2] & 0x7f) as usize, p[i + 2] & 0x80 != 0);
                i += 3;
                if i + count * 5 > p.len() { return; }
                let s = &mut g.shadow[k];
                let ok = (t + 1) * TILE_WORDS <= s.tiles.len();
                if ok && full {
                    s.tiles[t * TILE_WORDS..(t + 1) * TILE_WORDS].fill(0);
                    if !g.full[k][t] { g.full[k][t] = true; g.full_count[k] += 1; }
                }
                for _ in 0..count {
                    let (w, v) = (p[i] as usize, u32::from_le_bytes(p[i + 1..i + 5].try_into().unwrap()));
                    if ok && w < TILE_WORDS { s.tiles[t * TILE_WORDS + w] = v; }
                    i += 5;
                }
            }
            _ => return,
        }
    }
}

/// Every frame: the host's level over ours, for every map we have in full.
pub fn write(g: &mut Guest) {
    for k in 0..MAX_MAPS {
        if !g.ready(k) { continue; }
        let s = &g.shadow[k];
        let (w, h) = dims(&s.header);
        unsafe {
            let a = MAPS + k * MAP_SIZE;
            let (ours_w, ours_h, ours_tiles) = (*((a + 8) as *const i32), *((a + 0xc) as *const i32), *((a + 4) as *const u32));
            if ours_tiles == 0 || ours_w != w as i32 || ours_h != h as i32 {
                // the game's own: pick map k, resize it (frees the old tiles, allocates and clears), pick back
                let pick: unsafe extern "C" fn(i32) -> i32 = std::mem::transmute(0x47d2e0usize);
                let resize: unsafe extern "C" fn(i32, i32) -> i32 = std::mem::transmute(0x47d380usize);
                let before = pick(k as i32);
                let r = resize(w as i32, h as i32);
                pick(before);
                g.resized += 1;
                crate::log::line(&format!("level: map {k} resized to {w}x{h} (was {ours_w}x{ours_h}): {r}"));
                if r != 1 || *((a + 4) as *const u32) == 0 { continue; }
            }
            let tiles = *((a + 4) as *const u32) as *mut u32;
            std::ptr::copy_nonoverlapping(s.tiles.as_ptr(), tiles, s.tiles.len());
            // the header but our own tiles pointer
            for wd in 0..HEADER_WORDS { if wd != 1 { *((a + wd * 4) as *mut u32) = s.header[wd]; } }
        }
    }
}

/// FNV-1a of the level (headers without the tiles pointer, then the tiles): equal when the levels match.
pub fn hash_live() -> u32 { let maps: Vec<Map> = (0..MAX_MAPS).map(|k| unsafe { read_map(k) }).collect(); hash(&maps) }
pub fn hash_guest(g: &Guest) -> u32 { hash(&g.shadow) }
fn hash(maps: &[Map]) -> u32 {
    let mut h: u32 = 0x811c9dc5;
    for m in maps {
        for (i, w) in m.header.iter().enumerate() { if i != 1 { h = (h ^ w).wrapping_mul(0x01000193); } }
        for w in &m.tiles { h = (h ^ w).wrapping_mul(0x01000193); }
    }
    h
}
pub fn newest(g: &Guest) -> u32 { g.frame }
pub fn ready_maps(g: &Guest) -> usize { (0..MAX_MAPS).filter(|&k| g.ready(k)).count() }

/// Tests (test_wreck_level = frame, on the guest): shrink map 0 to 5x5 and clear its tiles, so only the
/// host's copy can bring it back.
pub fn wreck(n: u32) {
    if crate::config::get("test_wreck_level").and_then(|v| v.trim().parse::<u32>().ok()) != Some(n) { return; }
    unsafe {
        let pick: unsafe extern "C" fn(i32) -> i32 = std::mem::transmute(0x47d2e0usize);
        let resize: unsafe extern "C" fn(i32, i32) -> i32 = std::mem::transmute(0x47d380usize);
        let before = pick(0);
        resize(5, 5);
        pick(before);
    }
    crate::log::line(&format!("test: wrecked map 0 at frame {n}"));
}
