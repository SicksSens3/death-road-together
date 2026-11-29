# Death Road Together

*A DRtC Online mod.* Online co-op for Death Road to Canada, as a stand-in `SDL2.dll`.

> **You need your own copy of Death Road to Canada.** Death Road Together is a mod, not the game. It doesn't include or download any of the game's files. Every player needs the game, bought on Steam (app 252610), and the mod works on top of that install. Nothing from the game is in this repository.

## How to play

**The full guide, step by step with pictures, plus troubleshooting: [PLAYING.md](PLAYING.md).** In short:

1. Everyone: own Death Road to Canada on Steam, and use the same game version.
2. Everyone: download the release (the zip, or `SDL2.dll`, `install.ps1` and `install.bat`) and **double-click `install.bat`**. It finds the game through Steam. If it can't, run `install.ps1 -GameDir "<the game's folder>"`.
3. Start the game from Steam. The **Death Road Together lobby** opens first.
4. The leader presses **INVITE FRIENDS** and picks friends. Or press **COPY CODE** and send the code: friends paste it into **JOIN CODE** and press **JOIN**. Accepting a Steam invite, or using **Join game** in the friends list, joins directly too.
5. When everyone's in, the leader presses **START GAME**. Everyone plays from the leader's save (unlocks, stats, custom characters). Nobody's own save files are written during co-op.

Controls: a controller, or the keyboard:

| Keys | Pad |
|---|---|
| WASD / arrows | stick |
| Space / Enter / J | A |
| Backspace / K | B |
| E / U | X |
| Q / I | Y |
| Esc / P | Start |
| Tab | Back |
| 1 / 2 | shoulders |

**PLAY OFFLINE** in the lobby plays the normal game. To remove the mod, run `install.ps1 -Uninstall`, or use Steam's "Verify integrity of game files".

## How it works

The game (`prog.exe`, 32-bit) gets its window, input and clock from SDL2. This DLL takes SDL2's place. Every SDL function forwards to the real one (the original, renamed `SDL2_real.dll`), except for a few hooks. Those hooks are where co-op happens:

- **Fake controllers.** The game opens them like any other gamepad. Remote players use them, and in online mode every player does, the local one included.
- **`SDL_PollEvent`.** Hands the game the fake controllers' button events.
- **`SDL_GL_SwapWindow`.** The end of a frame: the lockstep tick.
- **`SDL_GetTicks`, and the C runtime's `time()` / `clock()`** (patched in `prog.exe`'s import table). The game's clocks: in lockstep they run on frame numbers, so every copy agrees.
- **Window focus events.** Hidden from the game in lockstep, since only one PC loses focus at a time.
- **`SDL_OpenAudio` / `SDL_PauseAudio`.** A master volume (`volume = 10`, in percent). In lockstep, the game's audio is also mixed in frame time (see below).

The plan is lockstep:

1. Every player runs the game.
2. Each frame, everyone's inputs are exchanged over Steam networking. Steam relays the traffic, so nobody needs port forwarding or to share IPs.
3. The inputs go into every copy as the same controllers on the same frame, so the copies play out identically.
4. A per-frame checksum catches desyncs.
5. A script edit in `deathforth/` gives each player a camera on their own character, so players can split up.

![How the name was chosen](docs/how-it-got-its-name.png)

## Status

| Stage | Status |
|---|---|
| 1. Fake controllers, driven from the keyboard (`test_pad = 1`) | done; the game opens them |
| 2a. Lockstep clock + bot: two copies with the same inputs play out the same | done (see below) |
| 2b. Input stream: input delay, several players, record and replay | done: two bot players on the road for 130 s, identical in both copies; replaying the recording reproduces the run exactly |
| 3a. Online lockstep over UDP: each copy plays one player; inputs exchanged, every frame waits for everyone's input | done: two copies on one PC, one bot each, identical for 130 s; also under 25% packet loss |
| 3. Steam: lobby, invites, join codes, inputs over Steam's relayed P2P | built. Smoke-tested on one real account: lobby made and started alone, and the game ran in online lockstep. Two players on one PC through a stand-in for Steam (`fake_steam = 1` / `2`): join by code, the leader's save reached the joiner, and 128/128 fingerprints were identical over 130 s. Two players over real Steam: **first test with a friend next**. |
| 3b. Lobby screen before the game, laid out like the co-op menu we're copying | done. Drawn like the game: at its resolution (426x240, shown 3x with no smoothing), in its own pixel font (read from each player's game folder at runtime), with its blue striped buttons, gold corner brackets on the hovered button, dark grey-bordered panels, and each player's color as an underline under their name. |
| 3c. Your own controls online (keyboard or controller) | done; tested idle against a bot over UDP |
| 3d. Everyone starts from the leader's saves, with personal unlocks | done. Each joiner's perk and trait unlocks go to the leader, who combines them: anything unlocked by anyone can be picked. Stats, gameplay and map settings, and Zombo points are the leader's. Tested over the stand-in Steam: a joiner's `perk-pyro` and `trait-grappler` reached both copies, which stayed identical. |
| 3e. Install / uninstall script | done; tested on a scratch copy |
| 3f. Web links blocked in co-op | The game opens web pages (store page, socials) with `system("start <url>")`. In lockstep every copy would open it, so the mod blocks and logs it. Those calls had also caused a desync; with them blocked, the same test stayed identical for 7,451/7,451 frames. |
| 5b. Voting on event choices | first version done. **In-game events only.** The game's own menus (game select, save slots, quit, stats, news...) use the same native menu, and there only the host picks (the others' pads are held still). Once an event's text has finished, each player moves their own vote (up/down) and locks it with A (B takes it back). A spray-paint tag in the player's color (the game's own P1-P4 colors) sits on their pick: see-through while choosing, solid when locked. Each tag has its own random blob and drips. When everyone has locked in, the most votes win. Ties roll a d20 per tied choice, the same on every copy. The winner is clicked the way the game's own button does it. Tested with 2 and 4 bot players: two copies stayed identical (129/129) with the same votes. |
| 4. Desync checksums | first version: every 60 frames the copies compare the game's random-number state. A forced desync is reported by both copies on the frame it happens. A full game-state checksum is to do. |
| 5. Per-player camera | |

## To do: features and tests

Features:
- **Personal unlocks, stricter.** Perks and traits already come with each player (combined: anything anyone unlocked is available to all). Still to do:
  - limit each perk or trait to the player who unlocked it, on their own character;
  - custom characters and character unlocks per player (today the leader's `custchars.save` and `cheevos.save`).
- **Split up.** Each player gets their own camera and can be in a different room or building from the others. Today the game keeps everyone on one screen.
- **Its own menus.** A Death Road Together main menu, separate from the single-player one. The model is a friend's co-op menu (to be merged in later), which has:
  - four slots along the top: "LEADER 1", then "BUDDY 2" to "BUDDY 4", each showing the player's name and character, or "Empty" and "?";
  - **INVITE FRIENDS** and **OPEN LOBBY: ON/OFF** buttons under the slots;
  - the usual START GAME / CUSTOM CHARACTERS / UNLOCKS / EXTRA / EXIT list.
- **Voting, next steps.** The first version is in (see the status table). Still to do:
  - each player's color as an underline under their character's name on the game's character cards, which first needs finding out which character each player controls;
  - checking menus that report more choices than they show (a hidden "escape" choice?);
  - the button positions were measured at 16:9; check them at other window shapes.
- **Voting for 2 to 4 players (the design).** Event choices are voted on.
  - Each player has a colored icon on their player card. Their vote stamps the option they pick, in their color.
  - If the vote ties (50/50, 25/25/25/25, or any tie for first), each tied option rolls a d20, the highest wins, and ties roll again. The rolls come from the shared lockstep stream, so every copy sees the same result.
  - First the native event menu has to be mapped (`cyoa-add-choice` and its cursor are inside `prog.exe`, not the scripts), and an overlay added to draw the icons and stamps.

Tests:
- Steam invites ("Join game" from the friends list) and lobby codes, once Steam networking is in.
- Two real PCs over Steam: determinism across different CPUs and GPU drivers.

## The determinism test

Lockstep only works if two copies fed the same inputs stay identical. The test checks exactly that, with a bot instead of people:

```
.\run_test.ps1 -Seconds 185 -Ini "bot = 1`nbot_seed = 11`nprobe = 1`nwatch = 567f60`ndump_state = 60, 10800"
python tools\compare_runs.py runs\a.log runs\b.log
python tools\compare_state.py runs\a_frame_state_10800.bin runs\b_frame_state_10800.bin runs\a_frame_state_60.bin runs\b_frame_state_60.bin
```

`run_test.ps1` starts two test copies at once (`game_a/`, `game_b/`), each with a fresh, empty save folder. A brand-new save starts the tutorial. `bot = 1` turns on:

- the lockstep clock;
- a seeded bot on fake pad 0;
- hiding real input from the game.

`watch = 567f60` logs the game's random-number state every second. One draw more or less on either copy, and it differs. `dump_state` saves the game's static memory at those frames for a byte-level diff against an early baseline frame.

Results (build 26825145, both copies on one PC):

| Run | Random state, every second | Memory differences after the baseline |
|---|---|---|
| 95 s, seed 7, audio off | 94/94 identical | heap pointers only |
| 95 s, seed 7, audio on | 94/94 identical | + audio (channels, mix buffer, synth) |
| 185 s, seed 11, audio on | 184/184 identical | audio, heap pointers, one pointer into the sound channel table |
| 185 s, seed 11, audio on, tutorial skipped (`-SkipTutorial`): menus, character creation, a run started | 184/184 identical | audio and heap pointers only |
| 110 s, seed 23, audio on, tutorial skipped | **split at frame 4450** | the game read the audio state (see "Audio" below) |
| 130 s, seed 23, audio in frame time, clock virtual from boot | 7772/7772 frames identical | heap pointers, and one value set at boot (`0x95149c`, likely an OS handle). Audio memory matches too. |
| **10 min**, seed 31, two bot players, input delay 3 | 609/609 identical (36,540 frames) | heap pointers and the boot value only |
| 130 s, online over UDP: one bot per copy, the other player from the network | 129/129 identical, no desync reported | |
| 70 s, online, 25% packet loss, a desync forced on copy B at frame 2400 | identical until 2400, then split | both copies logged the desync at frame 2400 |

What it took (each one was a real desync before it was fixed):

- **The clock.** The game polls `SDL_GetTicks` 2 to 75 times a frame. It now gets `frame × 1000/60`, plus one per call (capped at 16). Only the game loop's thread advances that counter: the audio thread (SDL_mixer, smpeg2, the game's own effect callback) polls it about 3 times a frame at real-time moments.
- **The seed.** It's `time() × clock()`. `time()` returns a fixed session time; `clock()` returns the virtual milliseconds.
- **Window focus.** Focus gained/lost, enter/leave and minimise events are hidden in lockstep. Before, the copy without focus played differently.
- **Pictures.** These can't be the fingerprint: OpenGL leaves pixels under another window undefined. Memory is used instead.
- **Audio.** The game's "play a sound" (`0x408e10`) asks the synth whether each voice has finished, and that depends on how far the audio thread has mixed in real time. One copy got a free voice where the other didn't, and the random numbers split (frame ~4450, seed 23; it took a real run to show up). Now, in lockstep, the audio thread never runs the mixer. At the end of each frame, the game loop mixes exactly `freq / 60` samples into a queue, and the sound card plays from the queue (a few frames of latency). The device opens in the format the game asked for (SDL converts), so the mixer sees the same thing on every PC.
- **The boot clock.** During boot the game stores a start time (`0x530358`) that its timers count from. It used to come from real time, because the virtual clock started at the first frame. Now the clock is virtual from the game's first call, and before the first frame each call counts as 1 ms. My memory diff missed this one, since the value already differed at the frame-60 baseline.

## The input stream

In lockstep, the game never sees an input the moment it happens:

1. Each source schedules its pad state for frame `n + 1 + input_delay`. That's a bot now; online, it will be the local player's pad and the network.
2. At the end of frame `n`, the schedule's entry for frame `n + 1` goes to the fake pads.

Every copy applies the same entries on the same frames. The delay gives the network time to deliver each frame's inputs to everyone. The settings, in `death_road_together.ini`:

| Setting | Meaning |
|---|---|
| `players = 2` | Fake pads, one per player (up to 4). |
| `input_delay = 3` | Frames between an input and its effect (default 2). |
| `bot = 1`, `bot_seed = N`, `bot_players = 0,1` | Seeded monkey bots drive the pads. |
| `record = rec.inputs` | Write every applied change, as `frame player a0..a5 buttons`. |
| `replay = <file>` | Play a recording instead of the bots. |
| `lockstep = 1` | Lockstep without a bot or a replay. |
| `net = udp`, `net_me = 0`, `net_bind = 127.0.0.1:47100`, `net_peers = 1@127.0.0.1:47101` | Online over UDP. This copy plays player `net_me`, and the others are `player@address`. A bot (if on) plays only our player. |
| `net_loss = 25`, `fake_desync_at = N` | Tests only: drop that percent of outgoing packets, or knock this copy's random numbers off at frame N. |

Online, each copy sends its player's input for frame `t` along with its previous 7 frames, so a lost packet costs nothing. While waiting for a peer, it sends them again every 30 ms. Without that, one lost packet could leave both copies waiting for each other forever; the 25% loss test found exactly that. A frame runs only once every player's input for it is in. Every 60 frames the copies swap the game's random-number state, and a mismatch is logged as `DESYNC with player k at frame n`.

## Building

You need Rust with the `i686-pc-windows-gnu` target, and llvm-mingw as the linker. `~/.cargo/config.toml` sets up the linker:

```toml
[target.i686-pc-windows-gnu]
linker = "C:/Users/<you>/tools/llvm-mingw/bin/i686-w64-mingw32-clang.exe"
rustflags = ["-L", "C:/Users/<you>/tools/llvm-mingw-shims/i686"]
```

The shims folder holds two files:

- `libgcc_eh.a`: llvm-mingw's `libunwind.a`.
- `libgcc.a`: empty `__register_frame_info` / `__deregister_frame_info`. The DLL is `panic = abort`, so nothing unwinds.

Build with:

```
python tools/gen_def.py        # SDL2.def from the real SDL2.dll's exports
cargo build --release          # target/i686-pc-windows-gnu/release/SDL2.dll
```

## Trying it (on a copy of the game, never the Steam install)

1. Copy the game folder to `game_a/` (git-ignored; `game_b/` is a second copy for the two-copy test).
2. Rename its `SDL2.dll` to `SDL2_real.dll`.
3. Copy in the built `SDL2.dll`.
4. Add `steam_appid.txt` containing `252610`.
5. Add `death_road_together.ini` with `test_pad = 1`.

Run `game_a/prog.exe` with Steam running. Set `APPDATA` to a test folder first (`run_test.ps1` does), or the game uses your real saves in `%APPDATA%\.madgarden\DR2C`. The fake pad is player 2:

- I / J / K / L: left stick
- U: A
- O: B
- P: Start

The log goes to `game_a/death_road_together.log`.

Only this repo's files get shared, never the game's.
