"""Packages the merged mod: target/online/Online-Mod.zip (an "Online Mod" folder with the freshly built
dr_online.dll from build.py, the manifest's hashes and version updated). Prints the version and the zip's SHA-256.
Usage: python package.py <version, e.g. 0.4.29+drt.2> [output zip]"""
import hashlib
import json
import os
import shutil
import sys
import zipfile

here = os.path.dirname(os.path.abspath(__file__))
repo = os.path.dirname(here)
version = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo, 'target', 'online', 'Online-Mod.zip')
src = os.path.join(repo, 'Online Mod')
stage = os.path.join(repo, 'target', 'online', 'stage')
shutil.rmtree(stage, ignore_errors=True)
shutil.copytree(src, os.path.join(stage, 'Online Mod'), ignore=shutil.ignore_patterns('GameCache*', 'Profile', 'install-backups', '*.log'))
mod = os.path.join(stage, 'Online Mod')
# the DR2C-Online license and its required credit line ship with every release
shutil.copy(os.path.join(repo, 'LICENSE-DR2C-Online.md'), mod)
# build.py builds dr_online.dll (and the rest) straight into Online Mod/overlay
manifest_path = os.path.join(mod, 'overlay-manifest.json')
manifest = json.load(open(manifest_path, encoding='utf-8'))
manifest['version'] = version
for name in manifest['files']:  # every overlay file's hash (scripts change too)
    path = os.path.join(mod, 'overlay', name)
    if os.path.exists(path):
        manifest['files'][name] = hashlib.sha256(open(path, 'rb').read()).hexdigest()
open(manifest_path, 'w', encoding='utf-8').write(json.dumps(manifest, indent=2) + '\n')
os.makedirs(os.path.dirname(out), exist_ok=True)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for folder, _, files in os.walk(mod):
        for f in files:
            path = os.path.join(folder, f)
            z.write(path, os.path.relpath(path, stage))
print(version, hashlib.sha256(open(out, 'rb').read()).hexdigest(), out)
