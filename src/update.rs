//! Updates from the lobby. A background check asks GitHub for the latest release; if it's newer than
//! this mod, the lobby shows an UPDATE button. Pressing it writes a small updater script to the temp
//! folder and starts it: it waits for the game to close, downloads the release's SDL2.dll, checks its
//! SHA-256 against GitHub's digest, puts it in place of ours, and starts the game again through Steam.
//! Then the game closes itself.
use std::ffi::c_void;
use std::sync::Mutex;

const REPO: &str = "SicksSens3/death-road-together";

static LATEST: Mutex<Option<String>> = Mutex::new(None); // "v0.3.3", once known and newer

#[link(name = "winhttp")]
extern "system" {
    fn WinHttpOpen(agent: *const u16, access: u32, proxy: *const u16, bypass: *const u16, flags: u32) -> *mut c_void;
    fn WinHttpConnect(s: *mut c_void, host: *const u16, port: u16, reserved: u32) -> *mut c_void;
    fn WinHttpOpenRequest(c: *mut c_void, verb: *const u16, path: *const u16, version: *const u16, referrer: *const u16, accept: *const *const u16, flags: u32) -> *mut c_void;
    fn WinHttpSendRequest(r: *mut c_void, headers: *const u16, hlen: u32, opt: *const c_void, olen: u32, total: u32, ctx: usize) -> i32;
    fn WinHttpReceiveResponse(r: *mut c_void, reserved: *mut c_void) -> i32;
    fn WinHttpReadData(r: *mut c_void, buf: *mut u8, len: u32, read: *mut u32) -> i32;
    fn WinHttpCloseHandle(h: *mut c_void) -> i32;
}

fn wide(s: &str) -> Vec<u16> { s.encode_utf16().chain(std::iter::once(0)).collect() }

/// GET https://api.github.com/<path>: the body, or None.
fn github(path: &str) -> Option<String> {
    unsafe {
        let s = WinHttpOpen(wide("death-road-together").as_ptr(), 4 /* automatic proxy */, std::ptr::null(), std::ptr::null(), 0);
        if s.is_null() { return None; }
        let c = WinHttpConnect(s, wide("api.github.com").as_ptr(), 443, 0);
        let r = if c.is_null() { std::ptr::null_mut() } else {
            WinHttpOpenRequest(c, wide("GET").as_ptr(), wide(path).as_ptr(), std::ptr::null(), std::ptr::null(), std::ptr::null(), 0x0080_0000 /* secure */)
        };
        let mut body = Vec::new();
        if !r.is_null() && WinHttpSendRequest(r, std::ptr::null(), 0, std::ptr::null(), 0, 0, 0) != 0 && WinHttpReceiveResponse(r, std::ptr::null_mut()) != 0 {
            let mut buf = [0u8; 8192];
            loop {
                let mut n = 0u32;
                if WinHttpReadData(r, buf.as_mut_ptr(), buf.len() as u32, &mut n) == 0 || n == 0 { break; }
                body.extend_from_slice(&buf[..n as usize]);
                if body.len() > 1 << 20 { break; }
            }
        }
        for h in [r, c, s] { if !h.is_null() { WinHttpCloseHandle(h); } }
        if body.is_empty() { None } else { Some(String::from_utf8_lossy(&body).into_owned()) }
    }
}

fn version_of(tag: &str) -> Vec<u32> { tag.trim_start_matches('v').split('.').filter_map(|x| x.parse().ok()).collect() }

/// Start the check in the background (the lobby doesn't wait for the network).
pub fn check() {
    // tests: no check with the stand-in Steam, unless update_test_version = x.y.z pretends to be that
    let pretend = crate::config::get("update_test_version");
    if crate::config::flag("no_update_check") || (crate::config::get("fake_steam").is_some() && pretend.is_none()) { return; }
    let mine = pretend.map(|v| v.trim().to_string()).unwrap_or_else(|| env!("CARGO_PKG_VERSION").to_string());
    std::thread::spawn(move || {
        let Some(body) = github(&format!("/repos/{REPO}/releases/latest")) else { return };
        let Some(tag) = body.split("\"tag_name\"").nth(1).and_then(|t| t.split('"').nth(1)).map(String::from) else { return };
        if version_of(&tag) > version_of(&mine) {
            crate::log::line(&format!("update: {tag} is out (this is {mine})"));
            *LATEST.lock().unwrap() = Some(tag);
        }
    });
}

pub fn available() -> Option<String> { LATEST.lock().unwrap().clone() }

/// UPDATE: hand over to the updater script and close the game.
pub fn start() -> bool {
    let Some(tag) = available() else { return false };
    let game_dir = std::env::current_dir().unwrap_or_default();
    let script = std::env::temp_dir().join("death-road-together-update.ps1");
    let text = script_text(&tag, std::process::id(), &game_dir.display().to_string());
    if std::fs::write(&script, text).is_err() { return false; }
    let ok = std::process::Command::new("powershell")
        .args(["-NoProfile", "-ExecutionPolicy", "Bypass", "-WindowStyle", "Hidden", "-File"])
        .arg(&script)
        .spawn()
        .is_ok();
    crate::log::line(&format!("update: updater started for {tag}: {ok}"));
    ok
}

/// The updater script (a function of its own so tests can run it without relaunching the game).
pub fn script_text(tag: &str, pid: u32, dir: &str) -> String {
    format!(r#"# Death Road Together updater (started from the lobby): waits for the game to close, installs {tag}, starts the game again.
$ErrorActionPreference = "Stop"
try {{
  Wait-Process -Id {pid} -Timeout 60 -ErrorAction SilentlyContinue
  [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
  $rel = Invoke-RestMethod "https://api.github.com/repos/{REPO}/releases/latest" -Headers @{{ "User-Agent" = "death-road-together" }}
  $asset = $rel.assets | Where-Object {{ $_.name -eq "SDL2.dll" }} | Select-Object -First 1
  $tmp = Join-Path $env:TEMP "death-road-together-$($rel.tag_name)-SDL2.dll"
  Invoke-WebRequest $asset.browser_download_url -OutFile $tmp -UseBasicParsing
  $want = ($asset.digest -replace "^sha256:", "").ToLower()
  if ((Get-FileHash $tmp -Algorithm SHA256).Hash.ToLower() -ne $want) {{ throw "the download's SHA-256 doesn't match the release" }}
  Copy-Item $tmp (Join-Path "{dir}" "SDL2.dll") -Force
  Start-Process "steam://rungameid/252610"
}} catch {{
  Add-Type -AssemblyName System.Windows.Forms
  [System.Windows.Forms.MessageBox]::Show("Death Road Together couldn't update: $($_.Exception.Message)`nRun install.bat instead.", "Death Road Together") | Out-Null
}}
"#)
}

#[cfg(test)]
mod tests {
    #[test]
    fn writes_the_script() {
        let dir = std::env::var("DRT_TEST_DIR").unwrap_or_else(|_| "C:/nowhere".into());
        let text = super::script_text("v9.9.9", 4, &dir).replace("  Start-Process \"steam://rungameid/252610\"
", "");
        assert!(text.contains("Wait-Process -Id 4") && !text.contains("rungameid"));
        if let Ok(out) = std::env::var("DRT_TEST_SCRIPT") { std::fs::write(out, text).unwrap(); }
    }
}

#[allow(dead_code)]
pub fn newer(a: &str, b: &str) -> bool { version_of(a) > version_of(b) }
