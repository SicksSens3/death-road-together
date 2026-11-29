# Writes SDL2.def for the proxy: every export of the real SDL2.dll forwards to SDL2_real.dll, except the
# ones we implement in Rust (HOOKED), which the proxy exports itself.
import struct, sys, os

HOOKED = {
    # frames and time (lockstep)
    "SDL_GL_SwapWindow", "SDL_GetTicks", "SDL_PollEvent",
    # audio: master volume, and mixing in frame time for lockstep
    "SDL_OpenAudio", "SDL_PauseAudio",
    # controllers: the fake ones (remote players, and in online mode every player)
    "SDL_NumJoysticks", "SDL_IsGameController", "SDL_GameControllerOpen", "SDL_GameControllerClose",
    "SDL_GameControllerGetAttached", "SDL_GameControllerGetAxis", "SDL_GameControllerGetJoystick",
    "SDL_JoystickInstanceID", "SDL_JoystickName", "SDL_JoystickGetAttached", "SDL_JoystickNumAxes",
    "SDL_JoystickNumButtons", "SDL_JoystickGetAxis", "SDL_JoystickOpen", "SDL_JoystickClose",
}

def exports(path):
    b = open(path, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    optsz = struct.unpack_from("<H", b, pe + 20)[0]
    opt = pe + 24
    exp = struct.unpack_from("<I", b, opt + 96)[0]
    secs = [(struct.unpack_from("<I", b, opt + optsz + i * 40 + 12)[0], struct.unpack_from("<I", b, opt + optsz + i * 40 + 8)[0],
             struct.unpack_from("<I", b, opt + optsz + i * 40 + 20)[0]) for i in range(nsec)]
    off = lambda r: next(r - va + raw for va, vs, raw in secs if va <= r < va + max(vs, 1))
    o = off(exp)
    n = struct.unpack_from("<I", b, o + 24)[0]
    names = struct.unpack_from("<I", b, o + 32)[0]
    return [b[off(struct.unpack_from("<I", b, off(names) + 4 * i)[0]):].split(b"\0")[0].decode() for i in range(n)]

src = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files (x86)\Steam\steamapps\common\DeathRoadToCanada\SDL2.dll"
names = exports(src)
missing = HOOKED - set(names)
assert not missing, missing
out = os.path.join(os.path.dirname(__file__), "..", "SDL2.def")
with open(out, "w", newline="\n") as f:
    f.write("LIBRARY SDL2.dll\nEXPORTS\n")
    for n in names:
        f.write(f"    {n}\n" if n in HOOKED else f"    {n} = SDL2_real.{n}\n")
print(f"{len(names)} exports, {len(HOOKED)} hooked, {len(names) - len(HOOKED)} forwarded -> SDL2.def")
