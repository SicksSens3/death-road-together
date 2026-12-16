"""Build and re-open an exact release ZIP. Never stage an installed tree."""
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
OVERLAY = set("""dr_online.dll online-probe.exe online.df party.df r5-bridge.dll
script-edits.json steam-entry.exe stock-runtime.json vanilla-files.json""".split())
HELPERS = {'Launch Online.ps1', 'Installed Online.ps1', 'Sync Online.ps1',
           'Cloud Profile.ps1', 'Feature Settings.ps1', 'Content Catalog.ps1'}
FILES = HELPERS | {'overlay/' + n for n in OVERLAY} | {
    'Launch Online Vanilla.cmd', 'Play Online Prototype.cmd', 'Remove Online.cmd',
    'Setup Online.cmd', 'Setup Online.ps1', 'Update Online.ps1', 'config/access.example.ini',
    'overlay-manifest.json', 'tests/smoke.df', 'tests/title.df'}
LICENSES = {'LICENSE-DR2C-Online.md': 'LICENSE-DR2C-Online.md',
            'LICENSE-Death-Road-Together.md': 'LICENSE'}
VERSION = r'[0-9]+\.[0-9]+\.[0-9]+(?:[-+][0-9A-Za-z.-]+)?'
PRIVATE = re.compile(rb'(?i)(?:[a-z]:[\\/]users[\\/]|\.pdb\b|(?<!\d)7656119\d{10}(?!\d)|DRT-[A-Z0-9]{8,13}-[A-Z0-9]{6,26}\b)')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def checked(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & 1024:
        raise ValueError('Links are forbidden in release input')
    if stat.S_ISDIR(info.st_mode):
        return None
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or not 0 < info.st_size <= 32 << 20:
        raise ValueError('Invalid release file')
    data = path.read_bytes()
    if PRIVATE.search(data) or PRIVATE.search(data.replace(b'\0', b'')):
        raise ValueError('Private marker in release file')
    return data


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError('Duplicate manifest entry')
    return result


def collect(root, version):
    if not re.fullmatch(VERSION, version):
        raise ValueError('Invalid version')
    src = root / 'Online Mod'
    checked(src)
    files = {}
    def walk(folder):
        for path in folder.iterdir():
            name = path.relative_to(src).as_posix()
            if name not in FILES and name not in ('config', 'overlay', 'tests'):
                raise ValueError('Unexpected entry in release tree')
            data = checked(path)
            if data is None:
                if name in FILES:
                    raise ValueError('Expected file')
                walk(path)
            else:
                files[name] = data
    walk(src)
    if files.keys() != FILES:
        raise ValueError('Incomplete release tree')
    for name, source in LICENSES.items():
        files[name] = checked(root / source)
        if not files[name]:
            raise ValueError('Missing license')
    manifest = json.loads(files['overlay-manifest.json'], object_pairs_hook=unique)
    for key, prefix, expected in [('files', 'overlay/', OVERLAY), ('startup_helpers', '', HELPERS)]:
        if manifest[key] != {n: digest(files[prefix+n]) for n in expected}:
            raise ValueError('Manifest mismatch. Run the production build first.')
    manifest['version'] = version
    files['overlay-manifest.json'] = (json.dumps(manifest, indent=2)+'\n').encode()
    return {'Online Mod/'+name: data for name, data in files.items()}


def package(root, version, target):
    files = collect(root, version)
    target = Path(target).resolve()
    if target.suffix.lower() != '.zip' or (root / 'Online Mod').resolve() in target.parents:
        raise ValueError('Choose a separate ZIP destination')
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as folder:
        stage = Path(folder) / 'release.zip'
        with zipfile.ZipFile(stage, 'x', zipfile.ZIP_DEFLATED) as archive:
            for name in sorted(files):
                # Keep the archive identical across local and CI clocks.
                info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                info.create_system = 0
                info.external_attr = 0x20
                archive.writestr(info, files[name], compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(stage) as archive:
            if sorted(archive.namelist()) != sorted(files) or any(
                    archive.read(k) != v for k, v in files.items()):
                raise ValueError('ZIP verification failed')
        result = digest(stage.read_bytes())
        os.replace(stage, target)
    return result


if __name__ == '__main__':
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT/'target/online/Online-Mod.zip'
    print(sys.argv[1], package(ROOT, sys.argv[1], out), out)
