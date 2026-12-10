# Working on Death Road Together (for both developers and their AI assistants)

Two developers work on this repo at the same time, each with their own AI assistant, on different
things. This file is how we stay out of each other's way. Read it before changing anything.

## The project in one paragraph

Online co-op mod for Death Road to Canada (Steam, 32-bit `prog.exe`). The host runs the simulation; guests
get the host's actors and terrain (actor deltas, room preloading, their own movement predicted locally) and can
explore a different room of the same mission. The code base is Faceshots/DR2C-Online (since 2.0.0; now
0.6.0-preview.1, Protocol 29, plus our car controls (Protocol 30), guest animations (Protocol 31), the guest's
road HUD (Protocol 32) and hurt flashes, sweat and the car's shake for guests (Protocol 33) the lobby's READY UP (Protocol 34) and the event's picture for guests (Protocol 35) and the road messages' icons and faces (Protocol 36) and the host's car on the guests' road (Protocol 37) and the road's backdrop under panels (Protocol 38) and rain on the guests' road (Protocol 39) and guests' panels kept up while the host's screen is off its road (Protocol 40) and the pickup prompt for guests (Protocol 41) and the host's lines over things for guests (Protocol 42) and flames on burning things for guests (Protocol 43) and the death fade on guests (Protocol 44) and the pain glyph on guests (Protocol 45); live release 2.5.0, p43), with Death Road Together's updater, version label, launcher fixes and test switches on top.
Code: `src/online/` (C++, `dr_online.dll`), `src/steam_entry.c` (the launcher), game scripts in
`Online Mod/overlay/*.df`, installer `install.ps1`. `NEXT.md` is the running log of what's known about the game's internals and where
work stands: read the top of it, and add to it when you learn something.

## How we work together

SicksSens3 and Moki (Faceshots) are equal maintainers. Either can branch, merge and release; nobody needs
the other's permission. The steps below exist for one reason: **so neither of you redoes, undoes or
overwrites work the other already did.** That has happened (work already on `main` was redone and pushed
again), so do these steps at the start of every session, every time.

**This repo is the one players get updates from.** `main` here is what's live: the in-game updater installs
this repo's GitHub releases. Work that lands only in Faceshots/DR2C-Online doesn't reach players, and copying
it over later means redoing merges and fixes that already happened here. So all Death Road Together work
starts from this repo's `main` and comes back as a pull request here. If you also publish in DR2C-Online,
publish what's already merged here, so the two repos don't drift apart.

### At the start of every session: see what's already done

1. **Get the latest `main` from this repo** (not from DR2C-Online) and look at what changed since you last
   worked:
   ```
   git fetch origin --prune
   git switch main
   git pull --ff-only
   git log --oneline -15                      # what landed on main recently, and who did it
   gh release list --limit 3                  # what's live (the newest release is what players have)
   gh pr list --state all --limit 10          # open and recently merged work
   git branch -r --sort=-committerdate | head # branches someone is working on
   ```
   Then read the top of `NEXT.md` (the running log of what was done and what's next).
2. **Check that what you plan to do isn't already done or in progress.** Search `main`'s history and the open
   pull requests and branches for it (`git log --oneline -i --grep=<topic>`, `gh pr list --search <topic>`).
   If it's already there, build on it instead of redoing it. If someone has an open branch or pull request on
   it, talk to them first.
3. **If you have older work** (another branch, DR2C-Online, a local copy), compare it with `main` before
   pushing any of it: `git log --oneline main..<your-branch>` shows what it adds, and `git diff main...<branch>`
   what it changes. Bring over only what `main` doesn't already have, and never push an older copy of a file
   over a newer one on `main`.
4. **Say what you're starting** so the other person doesn't start the same thing: a message, or a draft pull
   request or issue titled with the area (e.g. "Guest view: animations"). The busiest shared files are
   `src/online/online.cpp`, `src/online/mission_game.h`, `src/online/mission_wire.h`,
   `src/online/protocol.h` and `Online Mod/overlay/party.df`; give a heads-up before big edits there.

### Doing the work

5. **One branch per piece of work, cut from the latest `main`**, named `<who>/<what>`:
   `git switch -c moki/guest-animations`. Keep it small and short-lived (days, not weeks). Don't bundle
   unrelated changes.
6. **Keep the branch current.** Before pushing and again before merging: `git fetch origin`, then
   `git merge origin/main` (or rebase). Resolve conflicts by keeping both sides' work; never resolve one by
   deleting the other person's feature or fix.
7. **Know what the other side built.** These pieces are Death Road Together's, not DR2C-Online's, so a merge
   from DR2C-Online must not drop them: the updater (`src/online/update.h`, `Online Mod/Update Online.ps1`,
   the NEW UPDATE button), the launcher scripts and their pins in `src/startup_helpers.inc`, `install.ps1`,
   `README.md`, `LICENSE`, `LICENSE-DR2C-Online.md`. Change them when needed, deliberately, and say so in the
   pull request.
8. **Build and test** (see "Building" and "Testing"): `python build.py ...` must pass, and every change gets a
   two-copy bench run, with screenshots for anything visible. A protocol change gets round-trip tests in
   `tests/protocol_test.cpp`. Don't commit release zips or `build/` output.

### Shipping it

9. **Open a pull request against this repo's `main`.** Say what changed, how you tested it, whether the
   protocol changed, and anything left unfinished.
10. **Merge it yourself once the build check is green.** Never push to `main` directly (it's protected). Tell
    the other person it landed, especially if it touches shared files or the protocol, so they sync before
    their next change.
11. **Releasing** (see "Releasing"): either maintainer can release. Say you're doing it first so you don't
    both release at once, and use a new version number. A protocol change means everyone must update before
    playing together, so announce it.
12. **After a merge or a release, everyone syncs again** (step 1) before starting the next thing.

## Other contributors

Anyone besides the two maintainers works the same way, with one difference: their pull requests need an
approval from SicksSens3 or Moki before they merge, and only the maintainers release.

1. Work on a branch named `<who>/<what>` (or in a fork), one piece of work per branch.
2. Open a pull request against `main`. Say what you changed, how you tested it (the bench, with screenshots for
   anything visible), and whether it changes the protocol.
3. Wait for the build check **and** a maintainer's approval. Don't merge your own pull request, and never push
   to `main` directly.

## Rules that break things if forgotten

- **Test every step.** Adding anything has tended to expose bugs elsewhere, so every feature gets its own round
  of testing at every step: build, bench (two copies) and, before a release, a real two-PC session. Don't stack
  several untested features into one pull request; land and test them one at a time. (Moki may send a more
  exact wording of this rule; replace this paragraph with it.)

- **Every release gets a new version number**, always, even for a one-line fix: `tools/package.py <x.y.z>`
  sets it, and the title screen shows it tiny in the top-left corner with the protocol number
  ("v2.5.0  p43"). Before playing or testing together, check everyone's corner shows the same thing.
  Use `x.y.z` for releases (bump `z` for fixes, `y` for features, `x` for big changes) and
  `x.y.z-something` (e.g. `1.3.0-moki1`) for builds you hand to the other developer to test, so a test
  build is never mistaken for a release.

- **Protocol version.** If you change anything that goes over the network (a packet type, a record's size
  or meaning, validation in `protocol.h` / `mission_wire.h`), bump `Version` and `VersionText` in
  `src/online/protocol.h` and say so in the pull request title ("protocol 22"). Two
  pull requests that both bump it must be merged one after the other, renumbering the second.
  Different versions can't play together, so a protocol change always means everyone updates.
- **The `.gitignore` is a whitelist.** New files are ignored unless a matching `!/path` line is added.
  Check `git status` shows your new file before committing.
- **Never run the bench or tests against a real game install or real saves.** The bench uses its own copy
  (`online_test/` next to the repo, with fresh profiles) and a fake Steam.
- **No personal information in the repo or releases**: no real names, emails, Steam IDs, Windows user
  names (watch screenshots and logs).
- **Test-only switches** are environment variables named `DRTC_TEST_*`; they do nothing unless set. Keep
  new ones that way.
- **Code from the game's memory is untrusted on guests**: the guest clears script handler fields and
  checks pointers before using anything the host sends: every received record has a validator (`mission_wire.h`,
`vote.h`, `road_hud.h`, `protocol.h`) with tests in `tests/protocol_test.cpp`. Keep it that way.

## Building

Windows, Git Bash, Python, Zig 0.14.1, the Steamworks SDK headers
([rlabrecque/SteamworksSDK@df2baab](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam)).
`python build.py --zig <zig.exe> --headers <SDK public/steam folder>` runs `tests/protocol_test.cpp`, then
builds `dr_online.dll`, `online-probe.exe` and `steam-entry.exe` straight into `Online Mod/overlay` and updates
the manifest. `--road-bench` builds the bench variant (Moki's `DRTC_QA_ROAD_AUTOPICK` driver) into
`build/road-bench/Online Mod`, leaving the real build alone.
**The launcher pins its helper scripts:** after editing `Launch Online.ps1`, `Sync Online.ps1`,
`Installed Online.ps1`, `Cloud Profile.ps1`, `Feature Settings.ps1` or `Content Catalog.ps1`, put the file's new
SHA-256 in `src/startup_helpers.inc` (the build refuses otherwise), or players get "Startup helper verification
failed".

## Testing (the bench)

`tests/two_copies.ps1` runs 2-4 copies of the game on one PC as different fake Steam users
(`tests/fake_steam`, build with its `build.sh`), with fresh empty saves. Copy 1 hosts. Useful options:
`-Players 3`, `-Seconds 90`, `-SkipTutorial`, `-Shots <prefix> -ShotEvery 3` (screenshots), and `-Env` for variables per
copy. A full run: `-HostEval "20000:0 14 dr-party-action drop 0 saveslot! cyoa{ start-the-actual-game-here }"`
(party action 14 marks the shared run first) with `-Dll "build/road-bench/Online Mod/overlay/dr_online.dll"` and `-Env "1:DRTC_QA_ROAD_AUTOPICK=1;2:DRTC_TEST_GUEST_WALK=1500;2:DRTC_TEST_GUEST_MELEE=1"`
(the host resumes a paused road, votes and gets past the gear screen; the guest walks a square and swings).
Add `|85000:car-get-out` / `|115000:mission.vehicle@ cyoa-car` to `-HostEval` to move the host out of / into the car. Switches:
`DRTC_TEST_HOST`, `DRTC_TEST_EVAL`, `DRTC_TEST_GUEST_WALK`, `DRTC_TEST_GUEST_MELEE`, `DRTC_TEST_GUEST_CAR=<ms>` (the guest
picks GET OUT that long after its car menu shows; with the walker, its Use taps near the car get it back in),
`DRTC_TEST_GUEST_WALK=still` (taps the buttons without walking), `DRTC_TEST_GUEST_DROPS="script|script"` (host: every 8 s
runs the next script as P2, e.g. `pistol player .pos lt .pos!` drops a pistol at P2's feet), `DRTC_TEST_INTERACT_LOG` (host logs
P2's presses and what P2 holds/carries), `DRTC_TEST_ZOMBIE_LOG` (host logs the zombie and prop fields the draw reads),
`DRTC_TEST_ANIM_LOG` (both sides write `anim_log.csv` beside `online.log`: the host every animated thing in its players'
rooms each native tick, the guest every thing it draws each frame, same fields; then
`python tools/anim_compare.py <host csv> <guest csv>` lines them up by where each body is and reports body lag, field
matches, missed states, walk rate, frozen legs, attack/flash/fall timing against the body, attack direction and the
guest's own reaction time; works for a real two-PC session too, since it doesn't need the clocks to agree),
`DRTC_TEST_EXIT_EDGE=<0-3>` (guest: draws the EXIT marker for that edge, 0 top, 1 right, 2 bottom, 3 left, wherever
its survivor is), `DRTC_TEST_GUEST_VOTE=<n>` (guest votes choice n in timed votes: with the host's road driver this makes a tie and a d20 roll),
`DRTC_TEST_DICE` (draw any running roll), `DRTC_TEST_HOST_START=<ms>` (host presses START GAME into the game's start menus), `DRTC_TEST_HUD_LOG` (host logs its road HUD widgets: handler, tag,
position, label, and the portrait widget's memory), `DRTC_TEST_GUEST_DOOR` (guest walks to
the nearest door, through it and straight back, repeatedly), `DRTC_TEST_DOOR_LOG` (both sides log room changes with times:
the guest's view, marked guest first/preloaded/cached/host scene, and the host moving P2). A bad connection:
`DRTC_FAKE_LAG_MS`, `DRTC_FAKE_JITTER_MS`, `DRTC_FAKE_LOSS_PCT` per copy (fake Steam: delay every received message, drop
that share of unreliable sends), `DRTC_TEST_ROAD_SHIFT=<fraction>` (how far a guest's road scenery is raised to the
host's driving line, default 0.47 of the screen; 0 turns it off), `DRTC_UPDATE_API`
(a fake "latest release" URL), `DRTC_NO_UPDATE_CHECK`, `DRTC_QA_ROAD_AUTOPICK` (bench build only). The game windows go on
a secondary monitor if there is one. Logs: `online_test/profile_N/.madgarden/DR2C/online.log`.
The bench copies only the DLL: after changing anything else in `Online Mod`, run `tools/package.py <version>`
and copy `target/online/stage/Online Mod` over the test copy's `Online Mod`.
Before release, also do a real two-PC test over Steam.

## Releasing

Either maintainer can release. Say so first so two releases don't collide.

1. On an up-to-date `main` that both have tested: `python build.py ...`, then `python tools/package.py <x.y.z>`
   with a **new** version number, higher than the last release (never reuse one; the in-game updater compares
   them, and the title screen shows it).
2. Install the zip into a test game copy: `install.ps1 -Zip target/online/Online-Mod.zip -GameDir <copy> -NoPause`,
   and test the update path too (see "How updating works" below).
3. `gh release create v<x.y.z> target/online/Online-Mod.zip install.ps1 Install-Death-Road-Together.cmd`
   with notes written for players (what changed for them; "everyone needs x.y.z" if the protocol changed).
4. Check the release lists a sha256 digest for `Online-Mod.zip` (the in-game updater needs it), and that
   it matches the package. Add a line to the top of `NEXT.md`.

## How updating works (players)

Players update from inside the game; nobody needs to download anything by hand after the first install.

1. When the game starts, `dr_online.dll` (`src/online/update.h`) asks GitHub for the newest release of
   SicksSens3/death-road-together and compares its tag (`v2.0.1`) with the installed version
   (`Online Mod/overlay-manifest.json` "version", set by `tools/package.py`). The log says what it found
   ("Update check: ..."). (1.3.x also had CHECK FOR UPDATES in EXTRA; 2.x doesn't yet.)
2. If the release is newer and has `Online-Mod.zip` with a sha256 digest, a pulsing gold **NEW UPDATE** button
   appears in the title's bottom-right corner (never for a guest on the road).
3. Clicking it starts `Online Mod/Update Online.ps1` and quits the game. The script waits for the game to close,
   downloads the zip, checks its SHA-256 against GitHub's digest, copies the new `Online Mod` files over the old
   ones (keeping settings, profiles, caches and backups), reruns `Setup Online.ps1`, and starts the game again
   through Steam. It writes `Online Mod/update.log`, and shows a message box if anything fails.
4. Everyone in a lobby must be on the same protocol (`p43` in the corner); a protocol change means everyone
   updates before playing together.

Rules that keep it working:
- **The release asset must be named `Online-Mod.zip`** and contain an `Online Mod` folder with
  `overlay-manifest.json`. Without the digest GitHub adds on upload, the button never appears.
- **Tags are `v<x.y.z>`** and every release is newer than the last; a test build (`x.y.z-suffix`) is never
  published as the latest release.
- **Don't break the updater in a release:** it is the only way players get the next one. Keep `update.h`, the
  NEW UPDATE button, `Update Online.ps1` and the launcher's lock handling (`Launch Online.ps1` starts the game
  without `-Wait`; `Sync Online.ps1`'s `Online-Lock` waits and frees a stuck launcher). Before 1.3.2 a launcher
  that waited on the updater deadlocked every update.
- **Test the update path before releasing:** take a test copy on the previous release and run
  `Update Online.ps1 -Url file:///<repo>/target/online/Online-Mod.zip -Sha256 <zip's sha256> -Version v<x.y.z> -NoRestart`,
  then check `update.log` ends in "setup done", the manifest shows the new version, and
  `prog.exe --verify-helpers` exits 0 (the launcher accepts the new helper scripts).
- To see the button on the bench: `-Env "1:DRTC_UPDATE_API=<url of a fake latest-release JSON>"` (a local
  `python -m http.server` is enough); `DRTC_NO_UPDATE_CHECK=1` turns the check off.
- If an update fails for a player: `Online Mod/update.log` says why. The fallback is the installer from the
  latest release (`Install-Death-Road-Together.cmd`), or `Online Mod/Setup Online.cmd` after copying the new
  `Online Mod` folder in.

Commits and pull requests: plain descriptions of what changed and why. Assistants add their own attribution
line if their tool does that.

## Where the code comes from

Since 2.0.0 this repo's code is Faceshots/DR2C-Online, brought in as the shared baseline at Moki's request:
0.5.0 (commit b0ab8ae) in 2.0.0, then 0.6.0-preview.1 / Protocol 29 stage 1 (commit 8387eca), and later ones as
he publishes them (bring each in with `git cherry-pick` from his repo, keep our files where they conflict, test), with Death Road Together's additions on top: the in-game updater (`update.h`,
`Update Online.ps1`), the version label, the launcher deadlock fixes in `Launch Online.ps1` / `Sync Online.ps1`,
and the `DRTC_TEST_*` bench switches. Features from Death Road Together 1.3.x that aren't in it yet (title GAME
MODE picker, bots in buddy seats, ready-up start, JOIN WITH FRIEND CODE screen, EXTRA's CHECK FOR UPDATES) get
re-added one at a time, each tested (see "Test every step"); the per-player car menu came back in 2.2.0.

**Permission:** Faceshots/DR2C-Online is under the PolyForm Noncommercial License 1.0.0 with a required credit
line, and Faceshots gave this repo written permission to use, modify and publish 0.5.0 and later:
"I, Faceshots, give SicksSens3/death-road-together permission to use, modify and publish DR2C-Online 0.5.0 and
later." (https://github.com/Faceshots/DR2C-Online/blob/acc10bf/LICENSE). Its full terms are in
`LICENSE-DR2C-Online.md`, which `tools/package.py` puts in every release zip: keep it there and keep its
`Required Notice:` credit line intact, since the permission depends on shipping it. Faceshots' code stays under
those terms; Death Road Together's own additions stay under this repo's `LICENSE`. When bringing in a later
DR2C-Online version, replace `LICENSE-DR2C-Online.md` with that version's LICENSE and check the permission
still covers it.

Voting art is Death Road Together's own (`vote_paint.h` tags, `vote_dice.h` d20; 1.3.x versions): keep it, don't swap in
DR2C-Online's variants (e.g. its lettered tags). Rules: the d20 breaks a tie for the highest positive vote count in a timed ballot. The custom
paint tags use seeded variations in the dripping artwork. Preserve their shapes, colours and variation.
