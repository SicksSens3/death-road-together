# Death Road Together

*A DRtC Online mod.* Online co-op for **Death Road to Canada**, for up to four players over Steam.

> **You need your own copy of Death Road to Canada.** Death Road Together is a mod, not the game. It doesn't include or download the game. Every player needs the game, bought on Steam (app 252610).

The host runs the game; everyone else sees their own view of the same run, with their own camera and controls, so you can split up and explore different rooms.

## Install (one click)

1. **Close the game.**
2. Download **`Install Death Road Together.cmd`** and **`install.ps1`** from the [newest release](https://github.com/SicksSens3/death-road-together/releases/latest) (keep them in the same folder).
3. **Double-click `Install Death Road Together.cmd`.** It finds the game through Steam, downloads the newest version, checks it, and installs it. (Windows may ask you to confirm the first time: *More info → Run anyway*.)
4. **Press Play** on Death Road to Canada in Steam.

![The installer](docs/images/installer.png)

Everyone in a lobby needs the same version. If you had the old Death Road Together installed, the installer removes it for you.

<details>
<summary>Install by hand instead</summary>

Download `Online-Mod.zip` from the release, put its `Online Mod` folder into the game's folder (Steam: right-click the game → *Manage* → *Browse local files*), next to `prog.exe`, and run `Online Mod\Setup Online.cmd`.
</details>

## Updating

You don't need to download anything again. When a new version is out:

- the **title screen** shows an **UPDATE** button, and
- **EXTRA → UPDATE** installs it (or tells you you already have the newest version).

The game closes, installs the update and starts again by itself. Running the installer again also updates.

![UPDATE in the EXTRA menu](docs/images/extra-update.png)

## Playing together

**The lobby is on the title screen.** The leader presses **INVITE FRIENDS** and picks Steam friends; friends accept the Steam invite. Each player picks their own survivor in their slot. **OPEN LOBBY** lets any Steam friend join without an invite. The leader presses **START GAME**.

![The title screen lobby](docs/images/title-lobby.png)

**Inviting:** **INVITE FRIENDS** → **INVITE** opens Steam's own invite window. Or **COPY FRIEND CODE** and send the code to a friend: they copy it and choose **JOIN WITH FRIEND CODE** (in *JOIN A FRIEND*, or EXTRA's multiplayer settings). **REFRESH FRIEND CODE** makes a new code, so old ones stop working. Your card shows your spray tag, so you know your colour.

![The invite screen](docs/images/invite-screen.png)

**Your own view.** Everyone has their own camera and controls. Guests hear the host's sounds and see the host's lighting around their own survivor.

![Host and guest in the same building](docs/images/host-and-guest.png)

**Votes.** Road events are voted on. Your vote lands on your choice as a spray-paint tag in your colour (P1 gold, P2 purple, P3 cyan, P4 green), with its own random drips.

![A vote tag](docs/images/vote-tag.png)

**Ties roll a d20.** Any tie for the most votes is settled by a d20 per tied choice: the dice spin and land, the winner is blessed by a beam of light, the losers crack and shatter.

![The d20 tie-break](docs/images/d20.png)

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

The code is under the [PolyForm Noncommercial License 1.0.0](LICENSE). Its artwork, audio and other non-code material are all rights reserved. The game and its files belong to their owners.
