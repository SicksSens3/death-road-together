"""Build the Windows Online overlay using Zig and locally supplied Steam headers."""
import argparse
import hashlib
import json
import os
import re
import struct
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
ADDON = ROOT / "Online Mod"
OVERLAY = ADDON / "overlay"
BUILD = ROOT / "build"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def strip_pe_debug_dir(path):
    """Zero out any PE debug directory entries and referenced debug payloads."""
    data = bytearray(path.read_bytes())
    if len(data) < 0x40 or data[:2] != b"MZ":
        return
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off:pe_off + 4] != b"PE\x00\x00":
        return
    opt_off = pe_off + 24
    opt_magic = struct.unpack_from("<H", data, opt_off)[0]
    dd_off = opt_off + (96 if opt_magic == 0x10B else 112)
    dbg_rva, dbg_size = struct.unpack_from("<II", data, dd_off + 6 * 8)
    if not dbg_rva or not dbg_size:
        return
    n_sec = struct.unpack_from("<H", data, pe_off + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe_off + 20)[0]
    sec_off = opt_off + opt_size
    sections = []
    for i in range(n_sec):
        s = sec_off + i * 40
        vsize, vrva, rsize, roff = struct.unpack_from("<IIII", data, s + 8)
        sections.append((vrva, max(vsize, rsize), roff, rsize))

    def rva_to_off(rva):
        for vrva, vspan, roff, rsize in sections:
            if vrva <= rva < vrva + vspan and (rva - vrva) < rsize:
                return roff + (rva - vrva)
        return None

    dir_off = rva_to_off(dbg_rva)
    if dir_off is not None and dir_off + dbg_size <= len(data):
        for off in range(dir_off, dir_off + dbg_size, 28):
            if off + 28 > len(data):
                break
            sz, _, raw_ptr = struct.unpack_from("<III", data, off + 16)
            if raw_ptr and sz and raw_ptr + sz <= len(data):
                data[raw_ptr:raw_ptr + sz] = b"\x00" * sz
            data[off:off + 28] = b"\x00" * 28
    struct.pack_into("<II", data, dd_off + 6 * 8, 0, 0)
    struct.pack_into("<I", data, opt_off + 64, 0)
    path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig", help="Zig 0.14.1 executable")
    parser.add_argument("--headers", required=True, type=Path, help="Steamworks SDK public/steam folder")
    parser.add_argument("--road-bench", action="store_true",
                        help="Build the opt-in two-copy bench under build/road-bench/Online Mod")
    args = parser.parse_args()
    zig = shutil.which(args.zig)
    if not zig or subprocess.check_output([zig, "version"], text=True).strip() != "0.14.1":
        parser.error("Use Zig 0.14.1 on Windows.")
    zig = str(Path(zig).resolve())
    supplied = args.headers.resolve()
    headers = next((p for p in (supplied, supplied / "steam", supplied / "public/steam")
                    if (p / "isteamnetworkingsockets.h").is_file()), supplied)
    if not (headers / "isteamnetworkingsockets.h").is_file():
        parser.error("--headers must point to the SDK public/steam directory")
    addon = ADDON
    if args.road_bench:
        addon = BUILD / "road-bench/Online Mod"
        shutil.copytree(ADDON, addon, dirs_exist_ok=True)
    overlay = addon / "overlay"
    manifest_path = addon / "overlay-manifest.json"
    manifest = json.loads(manifest_path.read_bytes())
    pin_source = (ROOT / "src/startup_helpers.inc").read_text(encoding="ascii")
    pins = dict(re.findall(r'L"([^"]+)", "([0-9a-f]{64})"', pin_source))
    if set(pins) != set(manifest["startup_helpers"]) or len(pins) != 6:
        raise ValueError("Expected all six startup helpers in the launcher pins and manifest.")
    for name, expected in pins.items():
        if digest(addon / name) != expected:
            raise ValueError(f"Review {name} and update its launcher pin before building.")
    manifest["startup_helpers"] = pins
    BUILD.mkdir(exist_ok=True)
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(BUILD / "zig-cache"),
               ZIG_LOCAL_CACHE_DIR=str(BUILD / "zig-local"), SOURCE_DATE_EPOCH="0")
    src = ROOT / "src"
    online = src / "online"
    with tempfile.TemporaryDirectory(dir=BUILD) as temp:
        stage = Path(temp)

        def run(*cmd):
            subprocess.run(cmd, cwd=stage, env=env, check=True)

        target = [
            "-target", "x86-windows-gnu", "-O2", "-g0",
            f"-ffile-prefix-map={ROOT}=.",
            f"-fdebug-prefix-map={ROOT}=.",
            f"-ffile-prefix-map={headers}=steam",
            f"-fdebug-prefix-map={headers}=steam",
        ]
        cxx = [zig, "c++", *target, "-std=c++17", "-fno-exceptions", "-fno-rtti"]
        run(*cxx, ROOT / "tests/protocol_test.cpp", "-o", "protocol-test.exe")
        run(stage / "protocol-test.exe")
        # Steam callbacks use the 32-bit MSVC object ABI.
        run(zig, "-cc1", "-triple", "i686-pc-windows-msvc", "-emit-obj", "-x", "c++",
            "-std=c++17", "-O2", "-fno-rtti", online / "invite_callback.cpp", "-o", "invite.obj")
        run(zig, "cc", *target, "-c", online / "mouse_feature.c", "-o", "mouse.obj")
        run(zig, "cc", *target, "-s", "-Wl,--strip-all", "-municode", "-Wl,--subsystem,windows",
            src / "steam_entry.c", "-lshell32", "-ladvapi32", "-o", "steam-entry.exe")
        native = {"dr_online.dll": "-shared", "online-probe.exe": "-DDRTC_PROBE"}
        for name, flag in native.items():
            mode = ["-DDRTC_MISSION_QA", "-DDRTC_ROAD_BENCH"] if args.road_bench and name == "dr_online.dll" else ["-DDRTC_PRODUCTION_BUILD"]
            run(*cxx, flag, *mode, "-s", "-Wl,--strip-all", "-I" + str(headers), online / "online.cpp", "invite.obj",
                "mouse.obj", "-lbcrypt", "-lopengl32", "-lwinhttp", "-o", name)
        if args.road_bench:
            manifest["version"] += "-road-bench"
        outputs = {"steam-entry.exe", *native}
        for name in outputs:
            strip_pe_debug_dir(stage / name)
        recipe_path = overlay / "script-edits.json"
        recipe = json.loads(recipe_path.read_bytes())
        for name in ("online.df", "party.df"):
            script = (overlay / name).read_bytes().replace(b"\r\n", b"\n")
            recipe["added"]["deathforth/mods/" + name] = script.decode("latin1")
        (stage / recipe_path.name).write_bytes(json.dumps(recipe, ensure_ascii=True).encode("ascii"))
        outputs.add(recipe_path.name)
        for name in manifest["files"]:
            manifest["files"][name] = digest((stage if name in outputs else overlay) / name)
        for name in outputs:
            os.replace(stage / name, overlay / name)
        new_manifest = stage / manifest_path.name
        new_manifest.write_bytes((json.dumps(manifest, indent=2) + "\n").encode("utf-8"))
        os.replace(new_manifest, manifest_path)
    print("Built and verified Online Mod. Copy the Online Mod folder to the game.")


if __name__ == "__main__":
    main()
