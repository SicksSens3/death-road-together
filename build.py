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


def ensure_edit(recipe, path, change):
    # The committed recipe is also the next build's input.
    edits = recipe['patches'].setdefault(path, [])
    existing = [e for e in edits if e['old'] == change['old']]
    if not existing:
        edits.append(change)
    elif existing != [change]:
        raise ValueError(f'Conflicting script edits in {path}')


def journal_sources(recipe):
    # Keep the host's seat metadata private to lobbies. A solo save only
    # needs the optional journal reference, and native saves still load.
    for file, old, new in (
        ("game-load.df", "1 = if slot-data-name $sread", "2 <> if slot-data-name $sread"),
        ("game-save.df", "54 dr-party-action $sprint next then",
         "54 dr-party-action $sprint next else 0 10 dr-party-action 0= if 0 54 dr-party-action $sprint then then"),
    ):
        for edit in recipe["patches"].get("deathforth/" + file, []):
            edit["new"] = edit["new"].replace(old, new)
    # Tag actual encounters and forecast channels. No title matching or extra game rolls.
    stops = (
        ("events/inner/cyoa-k-inners.df", "inner8-cyoa"),
        ("events/inner/cyoa-k-inners.df", "swarmarcade-cyoa"),
        ("events/inner/cyoa-k-inners.df", "swarmgym-cyoa"),
        ("events/exterior/cabin1.df", "rest-death"),
        ("events/inner/cyoa-k-inners.df", "rescueapt-cyoa"),
        ("events/inner/cyoa-k-inners.df", "4apartment-cyoa"),
        ("events/exterior/outside1.df", "farm-pigbarn"),
        ("events/exterior/yallmart.df", "grocery2"),
        ("events/inner/cyoa-k-inners.df", "inner7-cyoa"),
        ("events/inner/cyoa-k-inners.df", "doubleoffice-cyoa"),
        ("events/exterior/yallmart.df", "bookstore"),
        ("events/inner/cyoa-k-inners.df", "inner6-cyoa"),
        ("events/inner/cyoa-k-inners.df", "burnhouse"),
        ("events/inner/cyoa-k-inners.df", "inner4-cyoa"),
        ("events/exterior/cabin1.df", "cabin1-car"),
        ("events/inner/cyoa-k-inners.df", "houserow-car"),
        ("events/inner/cyoa-k-inners.df", "4commercial-cyoa"),
        ("events/exterior/yallmart.df", "yallmart-mid"),
        ("events/inner/cyoa-k-inners.df", "darkmansion"),
        ("events/inner/cyoa-k-inners.df", "bigarcade-cyoa"),
        ("events/exterior/yallmart.df", "yallmart-hard"),
        ("events/industrial/indust.df", "rescueindust"),
        ("events/industrial/indust.df", "indust-safe"),
        ("events/inner/cyoa-k-inners.df", "safeinhouse-cyoa"),
        ("events/inner/cyoa-k-inners.df", "safeoffice-cyoa"),
        ("events/exterior/yallmart.df", "rescuegrocery"),
        ("events/exterior/yallmart.df", "grocery1"),
        ("events/inner/cyoa-k-inners.df", "gymapt-cyoa"),
        ("events/exterior/yallmart.df", "hardware"),
        ("events/inner/cyoa-k-inners.df", "hospital-cyoa"),
        ("events/inner/cyoa-k-inners.df", "inner5-cyoa"),
        ("events/inner/cyoa-k-inners.df", "rescuehouse-cyoa"),
    )
    for i, (path, name) in enumerate(stops, 1):
        anchor = f"cyoa: {name}\n"
        ensure_edit(recipe, 'deathforth/' + path, {
            'old': anchor, 'new': anchor + f" {i} 145 dr-party-action drop\n"})
    for i, name in enumerate(('swarmforecast', 'siegeforecast', 'aggroforecast', 'timeforecast')):
        anchor = f": {name}\n"
        ensure_edit(recipe, 'deathforth/events/locationlogic.df', {
            'old': anchor, 'new': anchor + f" {i} 146 dr-party-action drop\n"})

    # Only tag the actual candidate at named native handlers. The main
    # thread still checks identity, membership and status after the choice.
    def tag(path, form, word, op, actor="recruitee", args=""):
        anchor = f"{form}: {word}{args}\n"
        notice = f" {actor} dup if character# {op} dr-party-action drop else drop then\n"
        ensure_edit(recipe, 'deathforth/' + path, {
            'old': anchor, 'new': anchor + notice})
    for word in ("rescuedme", "rescueddog"):
        tag("cyoa-charstats.df", "cyoa", word, 140, "rescue")
    tag("cyoa-charstats.df", "cyoa", "recruit-yes-food", 143, args=" args( food )")
    tag("cyoa-charstats.df", "cyoa", "recruit-yes", 144)
    road = "events/trade/cyoa-k-recruit.df"
    tag(road, "cyoa-bridge", "recruit1-yes", 141)
    tag(road, "cyoa-choice", "recruit2-yes", 141)
    tag("events/OPPmode.df", "cyoa", "opp-recruit-yes", 141)
    familiar = "events/trade/familiar-recruit.df"
    tag(familiar, "cyoa", "recruit-familiaryes", 142)
    tag(familiar, "cyoa-choice", "recruit-familiarreplace", 142)
    camp = "events/trade/camp-recruit.df"
    tag(camp, "cyoa-bridge", "recruit-campyes-familiar", 142)
    for word in ("recruit-campyes", "recruit-finalcampyes"):
        tag(camp, "cyoa-bridge", word, 143)


def compile_local_access(recipe):
    # The stock immediate words re-enter INTERPRET on generated text for
    # every local read, write and argument. Emit the same instructions
    # directly, as endlocals already does. Keep checkvar and its index.
    changes = [
        {'old': ': $set checkvar\n\t($ "locals swap " .. locindex neg .. " swaps- drop" $) evaluate\n; immediate',
         'new': ': $set checkvar\n\tpostpone locals postpone swap locindex neg postpone literal postpone swaps- postpone drop\n; immediate'},
        {'old': ': $get checkvar\n\t($ "locals " .. locindex neg .. " picks nip" $) evaluate\n; immediate',
         'new': ': $get checkvar\n\tpostpone locals locindex neg postpone literal postpone picks postpone nip\n; immediate'},
    ]
    edits = recipe['patches'].setdefault('deathforth/locals.df', [])
    for change in changes:
        existing = [edit for edit in edits if edit['old'] == change['old']]
        if not existing:
            edits.append(change)
        elif existing != [change]:
            raise ValueError("Conflicting local variable compiler edits")


def bind_upgrade_back(recipe):
    """Route native Escape to the existing exit choice, never an unlock."""
    leave = 'choice( "Leave for now" )choice'
    back = 'choice( "BACK" )choice <- exit cyoa-choice-handler!'
    for page, choices in (
        ('perk1', (leave,)), ('perk2', (leave,)), ('perk3', (leave,)),
        ('trait1', (leave,)), ('perktrait', (leave, back)),
        ('gnome', ('choice( "Leave this thing be" )choice', back)),
    ):
        path = f'deathforth/events/unlock/{page}.df'
        edits = recipe['patches'].setdefault(path, [])
        for choice in choices:
            change = {'old': choice, 'new': choice + ' back-esc'}
            existing = [edit for edit in edits if edit['old'] == choice]
            if not existing:
                edits.append(change)
            elif existing != [change]:
                raise ValueError(f'Conflicting upgrade escape choice in {path}')


def defer_vehicle_loss(recipe):
    # The stock word opens a second choice and immediately clears the car.
    # In co-op only the confirmed departure may schedule a lost vehicle.
    key = 'deathforth/mission-events.df'
    stock = """: walk-lose-car-end-mission
\twalk-try-end-mission
\t0 vehicle.which! // Put here so the car is gone by the time it goes to this screen
\troad{ ' car-lost stack-road-action }
;"""
    replacement = """: dr-forfeit-car
 0 vehicle.which!
 road{ ' car-lost stack-road-action }
;
: dr-walk-and-abandon end-mission dr-forfeit-car ;
: walk-lose-car-end-mission
 0 10 dr-party-action 1 <> if
  walk-try-end-mission dr-forfeit-car exit
 then
 ZOMBOTOWN if dr-walk-and-abandon exit then
 absentees dup not if 2drop dr-walk-and-abandon exit then
 cyoa-start
 "OH NO!" cyoa-title!
 1 > if " are" else " is" then
 " not here, and will be left behind." $cat $cat cyoa-text!
 cyoa-add-choice "Stay and find them." cyoa-choice-text!
 cyoa-add-choice "Just GO!" cyoa-choice-text!
 ' dr-walk-and-abandon cyoa-choice-handler!
;"""
    change = {'old': stock, 'new': replacement}
    edits = recipe['patches'].setdefault(key, [])
    conflicts = [item for item in edits if item['old'] == stock]
    if not conflicts:
        edits.append(change)
    elif conflicts != [change]:
        raise ValueError("Conflicting map edge vehicle edits")


def confirm_car_departure(recipe):
    # Walk exits already call walk-try-end-mission. The car bypasses it.
    # Keep the actual driveout transition and the stock offline path.
    additions = [
        {'old': ': car-go_\n', 'new': """: dr-confirm-driveout driveout ;
: dr-stay-with-team 1 104 dr-party-action drop ;
: dr-check-driveout
 0 10 dr-party-action 1 <> if driveout exit then
 mission{ absentees } dup not if 2drop driveout exit then
 cyoa-start
 "OH NO!" cyoa-title!
 1 > if " are" else " is" then
 " not here, and will be left behind." $cat $cat cyoa-text!
 cyoa-add-choice "Stay and find them." cyoa-choice-text!
 ' dr-stay-with-team cyoa-choice-handler!
 cyoa-add-choice "Just GO!" cyoa-choice-text!
 ' dr-confirm-driveout cyoa-choice-handler!
;
: car-go_
 0 104 dr-party-action if exit then
"""},
        {'old': '\t\t\tdriveout\n', 'new': '\t\t\tdr-check-driveout\n'},
    ]
    edits = recipe['patches'].setdefault('deathforth/car-logic.df', [])
    for change in additions:
        existing = [edit for edit in edits if edit['old'] == change['old']]
        if not existing:
            edits.append(change)
        elif existing != [change]:
            raise ValueError("Conflicting vehicle departure edits")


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
            if "-DDRTC_PRODUCTION_BUILD" in mode:
                image = (stage / name).read_bytes().replace(b"\x00", b"")
                for key in (b"DRTC_TEST_", b"DRTC_FAKE_", b"DRTC_QA_", b"DRTC_UPDATE_API",
                            b"DRTC_UPDATE_NO_RESTART", b"--net-sim-test"):
                    if key in image:
                        raise ValueError(f"Development control {key!r} in {name}")
        if args.road_bench:
            manifest["version"] += "-road-bench"
        outputs = {"steam-entry.exe", *native}
        for name in outputs:
            strip_pe_debug_dir(stage / name)
        recipe_path = overlay / "script-edits.json"
        recipe = json.loads(recipe_path.read_bytes())
        journal_sources(recipe)
        compile_local_access(recipe)
        confirm_car_departure(recipe)
        defer_vehicle_loss(recipe)
        # Bracket only custom serialization. The final selector also occurs
        # inline in the loader, so match its standalone line precisely.
        end = '\n\t!!sel_gamechars\n'
        for change in (
            {'old': 'CUSTOM_CHARS_EDIT_MAX', 'new': '0 110 dr-party-action drop CUSTOM_CHARS_EDIT_MAX'},
            {'old': end, 'new': '\n\t1 110 dr-party-action drop' + end},
        ):
            ensure_edit(recipe, 'deathforth/game-save-char.df', change)
        for path in ("charstats.df", "cyoa-charstats.df", "events/trade/supplies.df",
                     "events/trade/cyoa-k-recruit.df", "cheevos.df", "gstats.df"):
            recipe['patches'].setdefault('deathforth/' + path, [])
        skull = '\t\tzombopfull?'
        ensure_edit(recipe, 'deathforth/zombopoints.df', {
            'old': skull, 'new': skull + ' dup if 5 121 dr-party-action drop then'})
        bind_upgrade_back(recipe)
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
