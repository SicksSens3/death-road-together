"""Build the optional local timing simulator with Zig. Never replace the default fake."""
import argparse
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zig', required=True, type=Path)
    parser.add_argument('--headers', required=True, type=Path)
    parser.add_argument('--sandbox', required=True, type=Path)
    args = parser.parse_args()
    lab = args.sandbox.resolve()
    sample = lab/'ModdedGame/steam_api.dll'
    build = (REPO/'build').resolve()
    if (lab.name != 'sandbox' or not lab.is_relative_to(build) or sample.resolve() != sample
            or not sample.is_file() or (lab/'Online Mod/config/game.txt').exists()):
        parser.error('Expected an isolated build sandbox. Only the export list is read.')
    zig, headers = args.zig.resolve(), args.headers.resolve()
    dest = REPO/'target/fake_steam/send-clock'
    if dest.resolve() != dest:
        parser.error('Unexpected output redirect')
    dest.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(build/'zig-cache'),
               ZIG_LOCAL_CACHE_DIR=str(build/'zig-local'))
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        stage = Path(tmp)

        def run(*args):
            subprocess.run(args, cwd=stage, env=env, check=True)

        run(sys.executable, '-B', HERE/'gen_stubs.py', headers)
        run(sys.executable, '-B', HERE/'gen_def.py', sample)
        run(zig, '-cc1', '-triple', 'i686-pc-windows-msvc', '-emit-obj', '-x', 'c++',
            '-std=c++17', str(HERE/'fake_invite.cpp'), '-o', 'invite.obj')
        run(zig, 'c++', '-target', 'x86-windows-gnu', '-std=c++17', '-O2', '-g0', '-s',
            f'-ffile-prefix-map={REPO}=.', f'-ffile-prefix-map={headers}=steam',
            '-DDRTC_FAKE_SEND_CLOCK', '-shared', '-I'+str(headers), '-I.',
            HERE/'fake_steam.cpp', 'invite.obj', 'steam_api.def', '-lws2_32', '-o', 'steam_api.dll')
        dll = stage/'steam_api.dll'
        # Zig 0.14.1 prefixes the forwarded library name with an underscore
        # on 32-bit Windows. Leave the original terminator and every offset intact.
        raw = dll.read_bytes()
        prefix = b'_steam_api_real.'
        expected = {line.split('=', 1)[1].strip().encode('ascii')
                    for line in (stage/'steam_api.def').read_text().splitlines()
                    if '=steam_api_real.' in line}
        raw = re.sub(rb'_steam_api_real\.[^\0]+\0', lambda m: m[0][1:] + b'\0', raw)
        actual = set(re.findall(rb'steam_api_real\.[^\0]+(?=\0)', raw))
        actual.discard(b'steam_api_real.dll')  # loader filename, not an export
        if not expected or actual != expected:
            raise ValueError(f'Forwarders missing {len(expected-actual)}, extra {len(actual-expected)}')
        if prefix in raw or b'simulation clock: send-us' not in raw:
            raise ValueError('Simulator verification failed')
        dll.write_bytes(raw)
        os.replace(dll, dest/dll.name)
    print('Built target/fake_steam/send-clock/steam_api.dll')


if __name__ == '__main__':
    main()
