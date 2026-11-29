//! death_road_together.ini next to the game: `key = value` lines, # for comments.
use std::collections::HashMap;
use std::sync::OnceLock;

static CONFIG: OnceLock<HashMap<String, String>> = OnceLock::new();

pub fn get(key: &str) -> Option<&'static str> {
    CONFIG.get_or_init(|| {
        let mut m = HashMap::new();
        if let Ok(text) = std::fs::read_to_string("death_road_together.ini") {
            for line in text.lines() {
                let line = line.split('#').next().unwrap_or("").trim();
                if let Some((k, v)) = line.split_once('=') { m.insert(k.trim().to_string(), v.trim().to_string()); }
            }
        }
        m
    }).get(key).map(|s| s.as_str())
}

pub fn flag(key: &str) -> bool { matches!(get(key), Some("1") | Some("true") | Some("yes")) }
