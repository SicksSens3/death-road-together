# Where we left off (2026-11-29)

## Working (tested)

- **Lockstep core.** It covers:
  - the virtual clock from the first GetTicks call;
  - audio mixed in frame time on the game loop;
  - focus events hidden from the game;
  - real controllers hidden from the game (the mod reads them itself).
- **Input stream.** Input delay, up to 4 players, and record and replay. A 10-minute two-bot soak was identical in both copies.
- **Online over UDP.** Two copies, one player each, stayed identical, also with 25% packet loss. A forced desync is caught by both copies.
- **Steam.** The lobby window (`lobby.rs`) works on a real account. The game boots from the leader's session saves through the `getenv("APPDATA")` hook.
- **Install.** `install.ps1` installs and uninstalls (tested on a scratch copy).

## Not yet tested

- **Two players over Steam.** Needs a friend on a second PC: invite, join code, start, play, check that `DESYNC` never shows in `death_road_together.log`.
- **Real keyboard and controller play.** Only tested idle, against a bot.
- **`install.ps1` auto-detect** on a real Steam install. Tested only with `-GameDir`.

## To do, in order

1. **First friend test** (see above). Ship `SDL2.dll` and `install.ps1` as a GitHub release.
2. **Personal unlocks.**
   - Today the leader's `gstats.save`, `cheevos.save` and `custchars.save` go to everyone.
   - Wanted: perks, traits and characters stay each player's own, while gameplay and map unlocks come from the leader.
   - `cheevos.save` holds `cheevo-list` (see `deathforth/cheevos.df`); custom characters are in `game-save-char.df` (`custchars.save`).
   - Each player's personal part has to be sent to everyone and merged identically on every copy.
3. **Split up.** A camera per player (deathforth: `camera.pos`, see `car-logic.df`), so players can be in different rooms.
4. **Voting** for 2 to 4 players. Ties go to a d20 roll-off, using random numbers from the lockstep stream.
5. **In-game co-op menus.** The lobby is a Win32 window for now.
6. **A full game-state checksum.** Today only the RNG word at `0x567f60` is compared, every 60 frames.

## Repo

- Private: SicksSens3/death-road-together, branch `main`.
- **Going public** is waiting on the owner's answer about rewriting the commit author email to GitHub's noreply address.
