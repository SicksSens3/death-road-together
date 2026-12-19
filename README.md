# Death Road Together

**[3.0.0-rc1](https://github.com/SicksSens3/death-road-together/releases/tag/v3.0.0-rc1) / Protocol 98** | [Controls](docs/team-journal.md) | [Steam test checklist](docs/steam-test.md) | [Security reports](SECURITY.md)

*A DRtC Online mod.* Online co-op for **Death Road to Canada**, for up to four players over Steam.

For the release candidate, download **Online-Mod.zip** from the version link above. Close the game and run `./install.ps1 -Zip ./Online-Mod.zip` in PowerShell from the folder containing both release files. The automatic updater stays on stable releases.

> **You need your own copy of Death Road to Canada.** Death Road Together is a mod, not the game. It doesn't include or download the game. Every player needs the game, bought on Steam (app 252610).

The host runs the game; everyone else sees their own view of the same run, with their own camera and controls, so you can split up and explore different rooms.

The host chooses the world and the game mode. Guests can borrow the host's character options during the run. Guests never lend to each other. Borrowing leaves your Zombo Town purchases and statue progress alone. Check **Saved Survivors** for characters waiting on parts you can earn.

**Earn progress in friends' games** starts on. Open Multiplayer Settings to change it. The first time you use this version it preserves your old ReceiveRewards preference. Progress goes to the account that played. A smaller collection earns up to 25% extra ZP, limited by your own wallet. The host decides before the countdown whether to use outcome-changing cheats. A run with those cheats pays no progress.

## Install (one click)

1. **Close the game.**
2. **Download [`Install-Death-Road-Together.cmd`](https://github.com/SicksSens3/death-road-together/releases/latest/download/Install-Death-Road-Together.cmd)** and **double-click it**.
   (Windows may warn you the first time: click *More info* → *Run anyway*.)
3. It finds Death Road to Canada through Steam, downloads the newest Death Road Together, checks it, and installs it.
4. **Press Play** on Death Road to Canada in Steam.

![The installer](docs/images/installer.png)

Everyone in a lobby needs the same version. If you had the old Death Road Together installed, the installer removes it for you.

<details>
<summary>Install by hand instead</summary>

Download `Online-Mod.zip` from the release, put its `Online Mod` folder into the game's folder (Steam: right-click the game → *Manage* → *Browse local files*), next to `prog.exe`, and run `Online Mod\Setup Online.cmd`.

Use Steam Play as usual. To start from the Online Mod folder without a console flash, double-click the **Play Online Mod** or **Play Vanilla** shortcut created by setup. The older batch files still work for troubleshooting.
</details>

## Updating

You don't need to download anything again. When a new version is out:

a pulsing **NEW UPDATE** button shows in the bottom-right corner of the title screen. Click it: the game
closes, installs the update and starts again by itself. Running the installer again also updates.

![The NEW UPDATE button](docs/images/new-update.png)

## Playing together

**The lobby is on the title screen.** The leader presses **INVITE FRIENDS** and picks Steam friends; friends accept the Steam invite. Each player picks their own survivor in their slot. **OPEN LOBBY** lets any Steam friend join without an invite. The host picks a mode with **START GAME** to start the countdown.

For a friend code, choose **COPY FRIEND CODE** and share it privately with your group. The guest copies the code and chooses **JOIN WITH FRIEND CODE**. Check who sent the code before selecting **TRUST HOST AND JOIN**. The host may be outside your Steam friends. Codes expire after ten minutes and **REFRESH FRIEND CODE** invalidates the previous code. Repeated incorrect codes temporarily pause code admission. The game still supports four players. Use the same release and protocol on all computers. This source build uses **Protocol 98**. See [Team controls](docs/team-journal.md).

For optional Windows Data Execution Prevention, close the game and set `EnableDEP=1` under `[Security]` in `Online Mod/config/access.ini`. Restart the game and check online.log for `Process DEP enabled.` This applies to the game process when the online module loads. It does not change the Windows global policy or rebuild the original executable. If a third-party mod is incompatible, remove the entry and restart.

![The title screen lobby](docs/images/title-lobby.png)

**Inviting:** **INVITE FRIENDS** → **INVITE** opens Steam's own invite window. Or **COPY FRIEND CODE** and send the code to a friend: they copy it and choose **JOIN WITH FRIEND CODE** (in *JOIN A FRIEND*, or EXTRA's multiplayer settings). **REFRESH FRIEND CODE** makes a new code, so old ones stop working. Your card shows your spray tag, so you know your colour.

![The invite screen](docs/images/invite-screen.png)

**Your own view.** Everyone has their own camera and controls. Guests hear the host's sounds and see the host's lighting around their own survivor. Guests play the game's own animations: swings and punches in the direction and at the moment they happen, zombies' steps and attacks, hurt flashes, tired survivors sweating, the car bouncing and shaking when it's hit, and the bouncing EXIT arrows at the edge of the map.

![Host and guest in the same building](docs/images/host-and-guest.png)

**Votes.** Road events are voted on. Your vote lands on your choice as a spray-paint tag in your colour (P1 gold, P2 purple, P3 cyan, P4 green), with its own random drips.

![A vote tag](docs/images/vote-tag.png)

**Ties roll a d20.** Any tie for the most votes is settled by a d20 per tied choice: the dice spin and land, the winner is blessed by a beam of light, the losers crack and shatter.

![The d20 tie-break](docs/images/d20.png)

## Local diagnostics

If the game shows a script error or closes unexpectedly, check
`Online Mod\Profile\accounts\<profile>\.madgarden\DR2C\OnlineDiagnostics`.
The launcher keeps up to 12 local JSON reports per profile. Reports can include the time,
error category, known script and word, reload stage, peer count, file hashes and exit code.
They exclude raw log text and stay out of Cloud sync. If you report a problem, review
the latest JSON first and share only that file. Keep your saves and full logs private.

## Removing it

Run `Online Mod\Remove Online.cmd` in the game's folder, or use Steam's *Verify integrity of game files*.

## For developers

- `src/online/`: the online DLL (C++, built with Zig): networking, lobby, the guest's view, votes
  (`vote_dice.h`, `vote_paint.h`), sound (`sound_sync.h`), lighting (`light_sync.h`), updates (`update.h`).
- `Online Mod/`: the in-game installer, launcher and game scripts. `install.ps1`: the one-click installer.
- `tests/`: protocol tests, and a bench that runs 2-4 copies on one PC as different fake Steam users
  (`tests/fake_steam`, `tests/two_copies.ps1`).
- `tools/build_dll.sh` builds the DLL (running the tests first); `tools/package.py <version>` makes `Online-Mod.zip`.
- `docs/re/`: notes on the game's internals. `NEXT.md`: where work stands.

Building needs Windows, Python, Zig 0.14.1 and the Steamworks SDK headers
([rlabrecque/SteamworksSDK@df2baab](https://github.com/rlabrecque/SteamworksSDK/tree/df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam)).

![How the name was chosen](docs/how-it-got-its-name.png)

## License

Death Road Together's own code is under the [PolyForm Noncommercial License 1.0.0](LICENSE), and its own artwork, audio and other non-code material are all rights reserved. Code from DR2C-Online is used with permission under its own license and credit line: see [LICENSE-DR2C-Online.md](LICENSE-DR2C-Online.md). The game and its files belong to their owners.
