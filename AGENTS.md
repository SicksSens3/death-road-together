# Working on Death Road Together (for both developers and their AI assistants)

Two developers work on this repo at the same time, each with their own AI assistant, on different
things. This file is how we stay out of each other's way. Read it before changing anything.

## The project in one paragraph

Online co-op mod for Death Road to Canada (Steam, 32-bit `prog.exe`). The host runs the game; guests'
games show the host's world (mirrored memory, drawn by the game's own renderer) with their own camera and
controls. Code: `src/online/` (C++, one DLL, `dr_online.dll`), game scripts in `Online Mod/overlay/*.df`,
installer `install.ps1`. `NEXT.md` is the running log of what's known about the game's internals and where
work stands: read the top of it, and add to it when you learn something.

## How we work together

1. **`main` only takes code that passed the build check** (it builds the DLL and runs the protocol tests on
   Windows). So work on a branch, push it, open a pull request, and merge it yourself once the check is
   green. **No approval from the other developer is needed**: both of you can merge your own work.
2. **One branch per piece of work**, named `<who>/<what>`, e.g. `moki/vehicle-seats`, `sicks/car-menu`.
   Moki works in a fork or in branches here, either is fine. Keep branches short-lived (days, not weeks).
3. **Say what you're working on** before starting: open an issue (or a draft pull request) titled with the
   area, e.g. "Guest view: EXIT arrow". If the other person already has one open on the same files, talk
   first. The busiest shared files are `src/online/online.cpp`, `src/online/mission_game.h`,
   `src/online/protocol.h` and `Online Mod/overlay/party.df`: keep edits there small and focused.
4. **Before opening a pull request:** merge the latest `main` into your branch (or rebase), build
   (`tools/build_dll.sh`), and test on the bench (below). Say in the pull request what you tested and how,
   with screenshots for anything visible.
5. **Merge your own pull request** once the check passes. If it touches shared files or the protocol, give
   the other developer a heads-up (a comment or a message) so they can look, but don't wait on them.
6. **Releases ("prod") only from `main`**, only after both have tested what's in it, and only one person
   does it (say so first). See "Releasing".

## Rules that break things if forgotten

- **Every release gets a new version number**, always, even for a one-line fix: `tools/package.py <x.y.z>`
  sets it, and the title screen shows it tiny in the top-left corner with the protocol number
  ("v1.2.0  p22"). Before playing or testing together, check everyone's corner shows the same thing.
  Use `x.y.z` for releases (bump `z` for fixes, `y` for features, `x` for big changes) and
  `x.y.z-something` (e.g. `1.3.0-moki1`) for builds you hand to the other developer to test, so a test
  build is never mistaken for a release.

- **Protocol version.** If you change anything that goes over the network (a packet type, a record's size
  or meaning, `world_mirror.h` records, validation in `protocol.h` / `mission_wire.h`), bump `Version` and
  `VersionText` in `src/online/protocol.h` and say so in the pull request title ("protocol 22"). Two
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
  checks pointers before using anything the host sends (see `world_mirror.h`). Keep it that way.

## Building

Windows, Git Bash, Python, Zig 0.14.1, the Steamworks SDK headers
([rlabrecque/SteamworksSDK@df2baab](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam)).
`tools/build_dll.sh` builds `target/online/dr_online.dll` and runs `tests/protocol_test.cpp` first. Set
`ZIG`, `STEAMWORKS` (the `public/steam` folder) and `ZIG_CACHE` if your tools aren't in `~/tools`.

## Testing (the bench)

`tests/two_copies.ps1` runs 2-4 copies of the game on one PC as different fake Steam users
(`tests/fake_steam`, build with its `build.sh`), with fresh empty saves. Copy 1 hosts. Useful options:
`-Players 3`, `-Seconds 90`, `-SkipTutorial`, `-Autoplay` (the host plays itself), `-Shots <prefix>
-ShotEvery 3` (screenshots), `-Env "2:DRTC_TEST_GUEST_WALK=1500"` (variables per copy), and
`-HostEval "14000:0 saveslot! cyoa{ start-the-actual-game-here }"` (starts a run). The game windows go on
a secondary monitor if there is one. Logs: `online_test/profile_N/.madgarden/DR2C/online.log`.
The bench copies only the DLL: after changing `Online Mod/overlay/*.df`, run `tools/package.py <version>`
and copy `target/online/stage/Online Mod/overlay` and `overlay-manifest.json` into the test copy.
Before release, also do a real two-PC test over Steam.

## Releasing

1. On an up-to-date `main` that both have tested: `python tools/package.py <x.y.z>` with a **new** version
   number (never reuse one; the in-game updater compares them, and the title screen shows it).
2. Install the zip into a test game copy: `install.ps1 -Zip target/online/Online-Mod.zip -GameDir <copy> -NoPause`.
3. `gh release create v<x.y.z> target/online/Online-Mod.zip install.ps1 Install-Death-Road-Together.cmd`
   with notes written for players (what changed for them; "everyone needs x.y.z" if the protocol changed).
4. Check the release lists a sha256 digest for `Online-Mod.zip` (the in-game updater needs it), and that
   it matches the package. Add a line to the top of `NEXT.md`.

Commits and pull requests: plain descriptions of what changed and why. Assistants add their own attribution
line if their tool does that.

## Two independent online mods

Faceshots/DR2C-Online is the original Online Mod. SicksSens3/death-road-together is a separate implementation under active collaboration. Claude, Codex and human maintainers should name the receiving project before changing it. Each project owns its source, protocol, build, test evidence and releases. A change accepted in one project has to earn its place in the other.

When adapting a change in either direction, record the source repository and revision, the behavior carried over, and what passed in the receiving build. Credit original-mod contributions to Faceshots/DR2C-Online and contributions from Death Road Together to SicksSens3/death-road-together. Keep both implementations available for the owner's later comparison and decision.

Before importing anything, compare it with the receiving project's latest local development build, including tested changes ahead of GitHub main or the last release. Keep the receiving implementation whenever it already covers or improves on the candidate. For each accepted port, record the remaining gap and verify it with a regression check. A higher version number in the other project does not establish that its behavior is newer.

Voting art and rules: the d20 breaks a tie for the highest positive vote count in a timed ballot. The custom paint tags use seeded variations in the dripping artwork. Preserve their shapes, colours and variation when aligning the two implementations.
