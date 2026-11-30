"""Build the Windows Online overlay using Zig and locally supplied Steam headers."""
import argparse
import hashlib
import json
import os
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig", help="Zig 0.14.1 executable")
    parser.add_argument("--headers", required=True, type=Path, help="Steamworks SDK public/steam folder")
    args = parser.parse_args()
    zig = shutil.which(args.zig)
    if not zig or subprocess.check_output([zig, "version"], text=True).strip() != "0.14.1":
        parser.error("Use Zig 0.14.1 on Windows.")
    headers = args.headers.resolve()
    if not (headers / "isteamnetworkingsockets.h").is_file():
        parser.error("--headers must point to the SDK public/steam directory")
    manifest_path = ADDON / "overlay-manifest.json"
    manifest = json.loads(manifest_path.read_bytes())
    BUILD.mkdir(exist_ok=True)
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(BUILD / "zig-cache"),
               ZIG_LOCAL_CACHE_DIR=str(BUILD / "zig-local"), SOURCE_DATE_EPOCH="0")
    src = ROOT / "src"
    online = src / "online"
    with tempfile.TemporaryDirectory(dir=BUILD) as temp:
        stage = Path(temp)

        def run(*cmd):
            subprocess.run(cmd, cwd=stage, env=env, check=True)

        target = ["-target", "x86-windows-gnu", "-O2"]
        cxx = [zig, "c++", *target, "-std=c++17", "-fno-exceptions", "-fno-rtti"]
        run(*cxx, ROOT / "tests/protocol_test.cpp", "-o", "protocol-test.exe")
        run(stage / "protocol-test.exe")
        # Steam callbacks use the 32-bit MSVC object ABI.
        run(zig, "-cc1", "-triple", "i686-pc-windows-msvc", "-emit-obj", "-x", "c++",
            "-std=c++17", "-O2", "-fno-rtti", online / "invite_callback.cpp", "-o", "invite.obj")
        run(zig, "cc", *target, "-c", online / "mouse_feature.c", "-o", "mouse.obj")
        run(zig, "cc", *target, "-s", "-municode", "-Wl,--subsystem,windows",
            src / "steam_entry.c", "-lshell32", "-o", "steam-entry.exe")
        native = {"dr_online.dll": "-shared", "online-probe.exe": "-DDRTC_PROBE"}
        for name, flag in native.items():
            run(*cxx, flag, "-s", "-I" + str(headers), online / "online.cpp", "invite.obj",
                "mouse.obj", "-lbcrypt", "-lopengl32", "-o", name)
        outputs = {"steam-entry.exe", *native}
        for name in manifest["files"]:
            manifest["files"][name] = digest((stage if name in outputs else OVERLAY) / name)
        for name in outputs:
            os.replace(stage / name, OVERLAY / name)
        new_manifest = stage / manifest_path.name
        new_manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        os.replace(new_manifest, manifest_path)
    print("Built and verified Online Mod. Copy the Online Mod folder to the game.")


if __name__ == "__main__":
    main()
