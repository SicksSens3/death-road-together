# Death Road Together

*A DRtC Online mod.* Online co-op for **Death Road to Canada**, for up to four players over Steam.

> **You need your own copy of Death Road to Canada.** Death Road Together is a mod, not the game. It doesn't include or download the game. Every player needs the game, bought on Steam (app 252610), and the mod is installed on top of that install.

Death Road Together is built on **DR2C Online** by moki (with his OK), plus our own additions. The host runs the game; everyone else sees their own view of the same run, so players can split up into different rooms.

## Install

1. Close the game. Download `Online-Mod.zip` from the newest release and unzip it.
2. Copy the `Online Mod` folder into the game's folder, next to `prog.exe`
   (Steam: right-click the game → Manage → Browse local files).
3. Run `Online Mod\Setup Online.cmd`.
4. Press **Play** in Steam. Invite a friend from the title screen.

Everyone in a lobby needs the same version. To remove the mod, run `Online Mod\Remove Online.cmd`.

**Updates:** when a new version is out, the title screen shows **UPDATE**, and **EXTRA → UPDATE** installs it (or tells you you're up to date). It downloads the release from GitHub, checks its SHA-256, installs it and restarts the game.

## Playing together

- **Lobby on the title screen:** LEADER 1 and BUDDY 2-4 slots, **INVITE FRIENDS**, **OPEN LOBBY**. Each player picks their own survivor.
- **Your own view:** everyone has their own camera and controls; split up and explore different rooms.
- **Votes:** road events are voted on. Your vote lands on your choice as a spray-paint tag in your colour (P1 gold, P2 purple, P3 cyan, P4 green). Any tie for the most votes is settled by a **d20** per tied choice.
- **Sound and lighting:** guests hear the host's sound effects and see the host's lighting around their own survivor.

## What's in here

- `src/online/`: the online DLL (C++, built with Zig). Death Road Together's parts: `vote_dice.h` (d20),
  `vote_paint.h` (spray tags), `sound_sync.h`, `light_sync.h`, `update.h`, and the guest view fixes.
- `Online Mod/`: the installer, launcher and game scripts.
- `tests/`: protocol tests, and a bench that runs 2-4 copies on one PC as different fake Steam users
  (`tests/fake_steam`, `tests/two_copies.ps1`).
- `tools/build_dll.sh` builds the DLL (runs the tests first); `tools/package.py <version>` makes `Online-Mod.zip`.
- `docs/re/`: notes on the game's internals. `NEXT.md`: where work stands.

Build needs Windows, Python, Zig 0.14.1 and the Steamworks SDK headers
([rlabrecque/SteamworksSDK@df2baab](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam)).
moki's own build script, `build.py`, also works.

![How the name was chosen](docs/how-it-got-its-name.png)

## License

The online code from DR2C Online is under the [PolyForm Noncommercial License 1.0.0](LICENSE); its artwork,
audio and other non-code material are moki's, all rights reserved. The game and its files belong to their
owners.
