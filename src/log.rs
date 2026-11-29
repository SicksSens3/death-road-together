//! A plain log file next to the game (death_road_together.log), timestamped in ms since start.
use std::io::Write;
use std::sync::{Mutex, OnceLock};
use std::time::Instant;

static LOG: OnceLock<Mutex<(std::fs::File, Instant)>> = OnceLock::new();

pub fn line(msg: &str) {
    let log = LOG.get_or_init(|| {
        let f = std::fs::OpenOptions::new().create(true).write(true).truncate(true).open("death_road_together.log").expect("log file");
        Mutex::new((f, Instant::now()))
    });
    if let Ok(mut g) = log.lock() {
        let ms = g.1.elapsed().as_millis();
        let _ = writeln!(g.0, "[{ms:>8}] {msg}");
        let _ = g.0.flush();
    }
}
