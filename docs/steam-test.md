# Steam test night · 3.0.0-rc1 · Protocol 98

Use two Windows PCs and different Steam accounts. Use a new campaign slot. Record pass, fail or skipped for each row. If anything fails, note the first step, screen, role and approximate time. Keep friend codes, account details and raw logs private.

## Before the run

1. Confirm each PC is running Steam UVULA build 26930053. Check **3.0.0-rc1 p98**, matching content and the normal Play Online Mod shortcut. Record whether each player updated or used a fresh install.
2. On a guest, play a short baseline without capture. Note any freezes moving through doors or during combat. Quit before the measured session.
3. From the kit directory in PowerShell, start the guest with the command below. Supply the directory containing `overlay-manifest.json`. The Steam install normally calls it `Online Mod`. Use the same profile for the measured run. The kit only needs Python 3 on the PC doing analysis.

```powershell
$mod = (Resolve-Path (Read-Host 'Online Mod folder')).Path
$env:DRTC_SESSION_METRICS = '1'
try {
    Start-Process -FilePath (Join-Path $mod 'overlay/steam-entry.exe') -WorkingDirectory (Join-Path $mod 'overlay') -ArgumentList '--online' -WindowStyle Hidden
} finally {
    Remove-Item Env:DRTC_SESSION_METRICS -ErrorAction SilentlyContinue
}
```

This enables a local numeric recording for this launch only. Its limit is 15 minutes or 220,000 rows. The next recorded session replaces the file. A normal launch leaves it alone. No automatic upload occurs.

## One pass through the game

| Done | Action | Expected observation |
| --- | --- | --- |
| [ ] | Host refreshes a private friend code. Guest tries the old code once, then joins with the new one. | Old code fails. Correct host, build and content appear. Both seats ready. |
| [ ] | Choose progress rules and start. Open the red book while driving, flip pages, enter a vote and then a mission. | Gauges stay paired. Notebook closes outside travel. Event and choice match on both screens. |
| [ ] | Guest walks, changes direction, attacks and crosses the same door five times. Split rooms and regroup. | No persistent camera shake or stalled input. Compare bodies, wheels and draw order at the car for #24. |
| [ ] | Use Q and M, then middle-click loose ammo, food, weapon and an exit. Search one normal and one scripted container. | Both copies agree. Unused stock stays available. Check the seat patterns with similar colors. |
| [ ] | Collect the timing summary below before restarting. Disconnect the guest and relaunch inside the seat window. | The guest returns to the same survivor. Search marks and report totals resume without duplication. |
| [ ] | Save and quit. Restart the host, use Continue and rejoin. | Correct campaign, crew, journal and progress. Each account retains its own unlocks and cosmetics progress. |
| [ ] | On a disposable run, lose a survivor, take a replacement and spectate. Compare both reports after defeat. | MB1/MB2 cycle survivors. Replacement keeps previous totals. The final dead character is grey with a skull. |
| [ ] | Finish a victory if time allows. Swap hosts and repeat the door route and measurements. | Awards and credits remain readable. Record skipped endings and each direction separately. |

## Measure choppiness

After the guest has played on foot, run this on that PC. If running from the source tree, the scripts are in `tools`. Check that the file is from this run. A guest changing accounts should select their own profile. Stop the monitor with Ctrl+C.

```powershell
$file = Get-ChildItem -Path "$mod/Profile/accounts/*/.madgarden/DR2C/session-timing.csv" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (!$file) { throw 'No recording. Check the launch folder and join a mission as guest.' }
$profile = $file.DirectoryName
python session_monitor.py --live --watch 5 "$profile"
python latency_trace.py --live "$profile" | Tee-Object -FilePath guest-summary.json
```

Share only the summary, symptom, test step and network type. Compare typical and p95 guest input echo, transport ping, peak queue, correction distance, p95 and p99 playout interval and gaps of 50 ms or longer. Input echo includes host processing. Playout intervals measure guest updates during active rendering. Pauses, loading and room changes affect results. Never subtract timestamps from separate PCs. Repeat any hitch without recording to check overhead.
