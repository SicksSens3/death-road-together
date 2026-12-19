# Current work

## Candidate 3.0.0-rc1 · Protocol 98

The candidate keeps Protocol 98. Use the tagged ZIP for testing. The latest stable feed excludes prereleases. The offline `-SmokeTest` now waits for the title controls and collection. The default pack passes 34 checks, including wallet persistence and personal perk levels. Each `-SmokeTest` or `-TitleTest` uses a fresh profile that skips the tutorial and first-launch news. On failure, inspect the path in the error under `tests/SmokeProfile/run-*`. This timing fix does not establish the cause of intermittent `word not found` reports.

Run `pwsh -NoProfile -File tests/smoke_launcher.ps1 -Zip <locally-built.zip> -GameFolder <disposable-default-game>` for gameplay, title, an intentional wallet failure and a clean retry.

## Live testing

Check the [published release](https://github.com/SicksSens3/death-road-together/releases/latest) for what players receive. Source versions live in `Online Mod/overlay-manifest.json` and `src/online/protocol.h`. Keep one coordinated update per repo.

- Next priority is one [two-PC Steam session](docs/steam-test.md). Record a normal baseline, guest timing, reconnect, Continue and replacement behavior. A complete campaign and independent Steam accounts remain unverified.
- In isolated testing the four copies agreed on all 26 direct kills in the original field run. That simulator lacked network delay controls. The 2.9.1 repeat with the send-clock simulator used 200 ms round trips, 15 ms jitter and 3% unreliable packet loss. All four copies agreed on 13 direct kills. Median input echo was 234 to 235 ms across the three guests. At 180 ms round trips, 10 ms jitter and 3% loss a restarted guest recovered its held seat, two pickups and a shared fridge check. The live 2.8.0 installer and updater accepted the 2.9.1 ZIP in an isolated test with local download substitution. Staged endings exercised both awards screens. Unknown indirect damage remains unattributed.
- A spontaneous startup lookup failure still needs a capture. Keep the first missing word, script and line. Synthetic incident tests cover the recorder. Avoid inferring a root cause from errors after the compiler resets.
- Players on earlier 2.9.0 test builds need the 2.9.1 patch number to reach stable through their old updater. The new updater gives a stable release priority over same-core test builds. Change the wire format before exceeding 255. Keep exact protocol checks until both ends negotiate compatible capabilities.
- Historical drafts #135–148 in death-road-together were incorporated into the source tree shipped through #149. Compare tree contents before trying to merge older work. Recheck [issue 24](https://github.com/SicksSens3/death-road-together/issues/24) during Steam testing.

## Later

Investigate detached release signatures with a trusted key, external compressed notebook data with verification and versioning, and splitting `mission_game.h` along tested boundaries. Consider a first-join controls card and check the seat patterns and colors with players. Keep multiplayer achievements, the Extras creator, Saloon and larger Unlock hub on the later list.

[Earlier engineering notes](docs/history/through-field98.md) · [Controls](docs/team-journal.md)
