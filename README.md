# Death Road Together

*A DRtC Online mod.* Online co-op for Death Road to Canada, as a stand-in `SDL2.dll`.

## How it works

The game (`prog.exe`, 32-bit) gets its window, input and clock from SDL2. This DLL takes SDL2's place. Every SDL function forwards to the real one (the original, renamed `SDL2_real.dll`), except for a few hooks. Those hooks are where co-op happens:

- **Fake controllers.** The game opens them like any other gamepad. Remote players use them, and in online mode every player does, the local one included.
- **`SDL_PollEvent`.** Hands the game the fake controllers' button events.
- **`SDL_GL_SwapWindow`.** The end of a frame: the lockstep tick.
- **`SDL_GetTicks`, and the C runtime's `time()` / `clock()`** (patched in `prog.exe`'s import table). The game's clocks: in lockstep they run on frame numbers, so every copy agrees.
- **Window focus events.** Hidden from the game in lockstep, since only one PC loses focus at a time.
- **`SDL_OpenAudio`.** Wraps the mixer's callback for a master volume (`volume = 10`, in percent).

The plan is lockstep, like RimWorld Multiplayer:

1. Every player runs the game.
2. Each frame, everyone's inputs are exchanged over Steam networking. Steam relays the traffic, so nobody needs port forwarding or to share IPs.
3. The inputs go into every copy as the same controllers on the same frame, so the copies play out identically.
4. A per-frame checksum catches desyncs.
5. A script edit in `deathforth/` gives each player a camera on their own character, so players can split up.

> **SicksSens3** (1:54 AM): @Kepa if this works does Death road together (instead of To canada) or Death Roadtrip To canada sound better
>
> **Kepa** (2:04 AM): Not sure on either...
>
> **SicksSens3** (2:04 AM): ill name it 'not sure on either'
>
> gotcha
>
> *(how the name was chosen)*

## Status

| Stage | Status |
|---|---|
| 1. Fake controllers, driven from the keyboard (`test_pad = 1`) | done; the game opens them |
| 2a. Lockstep clock + bot: two copies with the same inputs play out the same | done (see below) |
| 2b. Input delay, inputs recorded and replayed | |
| 3. Steam networking and lobbies | |
| 4. Desync checksums | |
| 5. Per-player camera | |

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

What it took (each one was a real desync before it was fixed):

- **The clock.** The game polls `SDL_GetTicks` 2 to 75 times a frame. It now gets `frame × 1000/60`, plus one per call (capped at 16). Only the game loop's thread advances that counter: the audio thread (SDL_mixer, smpeg2, the game's own effect callback) polls it about 3 times a frame at real-time moments.
- **The seed.** It's `time() × clock()`. `time()` returns a fixed session time; `clock()` returns the virtual milliseconds.
- **Window focus.** Focus gained/lost, enter/leave and minimise events are hidden in lockstep. Before, the copy without focus played differently.
- **Pictures.** These can't be the fingerprint: OpenGL leaves pixels under another window undefined. Memory is used instead.

Still to watch: audio runs on real time, so it differs between copies. That's harmless as long as the game logic never reads it. The one game-side pointer into the channel table (`0x7cba24`) shows logic does track which channel a sound got.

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
