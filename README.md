# DRTC Online

Online co-op for Death Road to Canada, as a stand-in `SDL2.dll`.

## How it works

The game (`prog.exe`, 32-bit) gets its window, input and clock from SDL2. This DLL takes SDL2's place. Every SDL function forwards to the real one (the original, renamed `SDL2_real.dll`), except for a few hooks. Those hooks are where co-op happens:

- **Fake controllers.** The game opens them like any other gamepad. Remote players use them, and in online mode every player does, the local one included.
- **`SDL_PollEvent`.** Hands the game the fake controllers' button events.
- **`SDL_GL_SwapWindow`.** The end of a frame: the lockstep tick.
- **`SDL_GetTicks`.** The game's clock, which will become lockstep time so every copy agrees.

The plan is lockstep, like RimWorld Multiplayer:

1. Every player runs the game.
2. Each frame, everyone's inputs are exchanged over Steam networking. Steam relays the traffic, so nobody needs port forwarding or to share IPs.
3. The inputs go into every copy as the same controllers on the same frame, so the copies play out identically.
4. A per-frame checksum catches desyncs.
5. A script edit in `deathforth/` gives each player a camera on their own character, so players can split up.

## Status

| Stage | Status |
|---|---|
| 1. Fake controllers, driven from the keyboard (`test_pad = 1`) | done; the game opens them |
| 2. Lockstep core: input delay, frame clock, inputs recorded and replayed (two local copies) | |
| 3. Steam networking and lobbies | |
| 4. Desync checksums | |
| 5. Per-player camera | |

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

1. Copy the game folder to `game/` (git-ignored).
2. Rename its `SDL2.dll` to `SDL2_real.dll`.
3. Copy in the built `SDL2.dll`.
4. Add `steam_appid.txt` containing `252610`.
5. Add `drtc_online.ini` with `test_pad = 1`.

Run `game/prog.exe` with Steam running. The fake pad is player 2:

- I / J / K / L: left stick
- U: A
- O: B
- P: Start

The log goes to `game/drtc_online.log`.

Only this repo's files get shared, never the game's.
