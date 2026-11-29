# Where we left off (2026-11-29)

## Tomorrow (2026-11-30)

**Test with a friend over real Steam (release v0.3.0):**
1. Both install v0.3.0 with `install.ps1`. Check that it finds the game on its own: it says "Death Road to Canada: <folder>" and "Installed.".
2. Both start the game from Steam. The lobby opens.
3. Try all three ways to join: INVITE FRIENDS > SEND INVITE, the friend's Steam list > Join Game, and COPY CODE > JOIN CODE.
4. The leader presses START. Check that both games boot into the same menu.
5. Play for 10+ minutes with real keyboards and controllers: move, fight, events, the car.
6. Afterwards, both send `death_road_together.log`. Look for `DESYNC`, long `waiting for player(s)` lines, and `audio: N underruns`.
7. Check that perks and traits unlocked by the friend can be picked by the leader.
8. **Voting.** At an event, both pick, lock with A, and check the spray tags match on both screens. Try a 1-1 tie (the d20 roll-off) and B to unlock.
9. **The game's menus are host-only.** Save slots and new game: only the leader's controls work there.

**Then build (in this order):**
1. **Fix whatever the friend test finds.**
2. **Voting: version 2 done** (spray tags, the game's colors, events only, host-only menus).
   - Open: map the game's own P1-P4 cursor bubbles. A candidate at 0x7d3d24 (stride 200) was wrong. The bubbles sometimes show at positions that differ from our votes, which could confuse players: consider hiding them during votes, or driving them.
   - The rest of the original plan: **Voting version 1** (`vote.rs`; native menu addresses are in its header). Next:
   - an underline in each player's color under their character's name on the game's character cards (the owner's mockup), which needs the native player-to-character mapping;
   - menus whose choice count doesn't match the buttons shown;
   - the 16:9 layout assumption.

   The owner's design:
   - a colored icon per player on their card;
   - the vote stamps the chosen option in that player's color;
   - ties roll a d20, using lockstep random numbers.

   First map the native cyoa menu in `prog.exe` (choices, cursor, confirm), then draw an overlay.
3. **Split up.** The game keeps one shared camera, and each copy draws its own player's view (see "Split-up findings" below).
4. **In-game co-op menus.** Move the lobby into the game, in the style of the friend's menu.
5. **Personal unlocks, part 2.** Limit perks and traits to the player who unlocked them; custom characters per player.
6. **A full game-state checksum** (today only the RNG word is compared).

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

1. **First friend test** (see above). The release is up (v0.1.0).
2. **Personal unlocks, part 2.** Part 1 is done in `lobby.rs` (`merge_unlocks`, "DTU" messages, the leader waiting up to 5 s for them): perks and traits are combined across players.
   - Still the leader's: `cheevos.save` and `custchars.save`.
   - Wanted: perks, traits and characters stay each player's own, while gameplay and map unlocks come from the leader.
   - `cheevos.save` holds `cheevo-list` (see `deathforth/cheevos.df`); custom characters are in `game-save-char.df` (`custchars.save`).
   - Each player's personal part has to be sent to everyone and merged identically on every copy.
3. **Split up.** A camera per player (deathforth: `camera.pos`, see `car-logic.df`), so players can be in different rooms.
4. **Voting** for 2 to 4 players. Ties go to a d20 roll-off, using random numbers from the lockstep stream.
   - The owner's design: a colored icon per player on their card, and the vote stamps the chosen option in that color.
   - Needs: mapping the native cyoa menu in `prog.exe` (choices, cursor, confirm), then drawing an overlay.
5. **In-game co-op menus.** The lobby is a Win32 window for now.
6. **A full game-state checksum.** Today only the RNG word at `0x567f60` is compared, every 60 frames.

## Repo

- **Public:** https://github.com/SicksSens3/death-road-together, branch `main`.
- **Release v0.2.0 (pre-release, personal unlocks; v0.1.0 before it):** `SDL2.dll`, `install.ps1`, and a zip with `PLAYING.md`.
- **History** was rewritten to `SicksSens3 <120611523+SicksSens3@users.noreply.github.com>`. This repo's git config uses that identity. Never commit the owner's Gmail address.
- **Fake Steam two-copy test:**
  ```
  run_test.ps1 -LeaderSkipsTutorial -Ini "online = steam`nbot = 1`n..." -PerRun "fake_steam = 1`nlobby_autostart = 2 || fake_steam = 2`njoin = 4201"
  ```
- **Split-up findings:** gameplay reads `camera.pos`:
  - zombies spawn relative to it (`zombies.df` 176-192);
  - events bound players to the screen around it (`PANCREAS.df` 103-107);
  - things spawn around `camera.pos.y` (`graveyardcar.df`, `cemetery.df`).

  So the simulation needs one shared camera, and each copy draws from its own player's view (intercept the GL view transform). Where the game keeps players on one screen is still unknown.
