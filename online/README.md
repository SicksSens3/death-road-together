# DR2C Online

Experimental four-player Steam co-op for **Death Road to Canada**, Windows UVULA build **26930053**. The host runs the simulation. Each player can explore a different room of the same mission.

## Install

1. Close the game. Install any optional feature mods first, using the same selections on each PC.
2. Copy the `Online Mod` folder beside the game's `prog.exe`. Run `Online Mod\Setup Online.cmd`.
3. Press **Play** in Steam and invite a friend from the title screen. Both players need the same build and mod content.

Run `Online Mod\Remove Online.cmd` to remove co-op. Online saves live in `Online Mod\Profile`.

## Implemented

- Steam invites, private lobbies, host kick, matching-content checks, and fixed gameplay messages. Joining a lobby never downloads files.
- Independent cameras and movement, host-simulated zombies, shared pickups, nearby inventory swaps, and per-NPC follow assignments.
- Event voting and pause rules, character switching, spectating, and shared run rewards.
- Local controls and display preferences, host-controlled gameplay settings, and optional Steam Cloud backup for the online profile.

## Compatibility with other mods

This repository is for Online co-op. The other mod projects will stay private. The installer includes shared runtime code and compatibility scripts for features such as Vehicle Seats and Rare Recruitment. Those bundled files are visible to anyone who downloads Online.

## Needs work

- Guest audio, effects, and HUD parity. A guest reported a repeating ring in Zombo Town.
- Longer campaigns, shared save/resume, reconnect recovery, and sustained sieges.
- More live sessions with three or four players and verification of guest progression across game modes.

## Death Road Together additions (merge branch)

Built on DR2C Online with moki's OK. Everything below is in `src/online`, `Online Mod` and `tests`:

- **d20 tie-breaks.** Any tie for the most votes is settled by a d20 per tied choice (ties at the top roll
  again), rolled by the host and shown to everyone on the tied buttons: the dice spin and land, the winner
  glows gold under a beam of light from its side of the screen, the losers crack and shatter.
- **Guest sound.** The host's sound effects play on the guests (`sound_sync.h`): each new synth voice is
  sent with its parameters and started with the game's own allocator; releases follow the host's.
- **UPDATE button.** The title screen offers UPDATE when GitHub has a newer release; it downloads
  `Online-Mod.zip`, checks GitHub's SHA-256, installs it, reruns setup and restarts the game.
- **Guest view.** The host's lighting (night tint, light falloff around your survivor) on the guest's own
  view, and no hairline gaps between streamed tile rows at fractional scales.
- **Test bench.** `tests/fake_steam` + `tests/two_copies.ps1` run two to four copies on one PC, each a
  different fake Steam user (lobby, invites and connections are faked locally; nothing else changes),
  with an autopilot that plays a run from the title into a location.

Protocol version 17: everyone in a lobby needs the same build.

## Build

Use Windows, Python 3.10+, Zig 0.14.1, and the Steamworks SDK C++ headers. This version was built with the headers at revision `df2baabf574a738ef1ea90a7e89339107fc0a279` of [SteamworksSDK](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam).

```powershell
python build.py --headers "C:\SDK\public\steam"
```

Use `--zig` to specify a Zig executable outside PATH. (Death Road Together builds with
`tools/build_dll.sh`, which runs the protocol tests first, and packages with `tools/package.py <version>`.) The build runs the protocol tests, compiles the online DLL, Steam entry point and cloud helper, and refreshes the installer hashes. Install the resulting `Online Mod` folder on every PC.

Native co-op code is in `src/online`. Game scripts and the edits applied to the installed game are in `Online Mod/overlay`.

## License

Original mod code and scripts are licensed under the [PolyForm Noncommercial License 1.0.0](LICENSE). All rights reserved in original artwork (including embedded sprite data), audio, documentation, and other non-code material. You may use these materials as part of installing, playing, and testing this mod. Separate reuse or redistribution requires permission. The game and third-party materials remain subject to their respective owners' terms.
