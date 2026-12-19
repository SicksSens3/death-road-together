# Death Road Together and DR2C Online

Read this file and the top of [NEXT.md](NEXT.md) when starting work. The host simulates the 32-bit Windows Steam game. Guests receive validated updates and predict their own movement. Use Steam UVULA 26930053. Read the working version from `Online Mod/overlay-manifest.json` and the wire version from `DRTC_PROTOCOL_VERSION` in `src/online/protocol.h`. Compare both with the latest published stable release before describing what players have.

## Working together

- Fetch and compare each target repo's main, active PRs, local changes and published release. Check actual trees for squash merges. The updater reads [Death Road Together releases](https://github.com/SicksSens3/death-road-together/releases/latest). A commit on main alone does not update players.
- Keep related work together on the existing branch and in one PR per target repository. Reuse a current PR when possible. Separate work only if the user asks or there is a concrete reason. Preserve repository-specific history, documentation, art and license files. Follow the user's publication scope and GitHub's actual permissions and checks.
- Keep the current handoff on one page. Archive older detail under `docs/history`. The ignore file is an allowlist. Check new files with `git status`.
- Use isolated copies and disposable profiles for bench tests. Never commit saves, Steam IDs, account data, raw logs, release ZIPs or private paths. Keep automation switches disabled in shipping binaries. Live playtesting uses [opt-in timing](docs/steam-test.md).
- Validate incoming data before use. Preserve guest pointer and script-handler checks and the host's authority. Keep wire validation and round-trip tests together. Change the protocol macro in `src/online/protocol.h` for incompatible wire changes. The header stores one byte. Do not relax the lobby check without negotiated compatibility.

## Build and test

Use Windows, Python, Zig 0.14.1 and the Steamworks headers pinned in the [build workflow](.github/workflows/build.yml). Review dependency checksums before updating them. For any edit to the six launcher helpers, review the script and update its SHA-256 in `src/startup_helpers.inc`. The build updates the manifest. Commit verified production overlay binaries alongside source.

```powershell
python build.py --zig <zig.exe> --headers <path-to-public/steam>
python -m unittest discover -s tools -p "test_*.py"
pwsh -NoProfile -File tests/script_incidents.ps1
pwsh -NoProfile -File tests/unsupported_build.ps1
```

Add `--road-bench` to the build for disposable local testing with `tests/two_copies.ps1` and fake Steam. Keep bench binaries out of the distribution. Record local, simulated and separate-PC results distinctly.

## Publication

Use the intended version in the overlay manifest. For a release candidate, publish the matching tag as a GitHub prerelease on both repositories and keep the stable updater feed unchanged. Test candidates with the explicit installer `-Zip` option. Stable releases must outrank test suffixes with the same three version numbers. Check the production build, package and installer on a disposable copy. Compare the final merged tree to the checked build and package with `python tools/package.py X.Y.Z`. Publish only when authorized. Attach `Online-Mod.zip`, `install.ps1` and `Install-Death-Road-Together.cmd` to the matching tag. Verify the published digest, assets and updater URL. Document outstanding live tests in the notes. The updater accepts the GitHub release asset with its expected SHA-256 and exact URL.

## Credits and licensing

Keep the repository's licenses and the required DR2C-Online notice in the package. Preserve the custom vote artwork, tie-breaking rules and Death Road Together launcher, updater and version display.

**Permission:** Faceshots/DR2C-Online is under the PolyForm Noncommercial License 1.0.0 with a required credit
line, and Faceshots gave this repo written permission to use, modify and publish 0.5.0 and later:
"I, Faceshots, give SicksSens3/death-road-together permission to use, modify and publish DR2C-Online 0.5.0 and
later." (https://github.com/Faceshots/DR2C-Online/blob/acc10bf/LICENSE). Its full terms are in
`LICENSE-DR2C-Online.md`, which `tools/package.py` puts in every release zip: keep it there and keep its
`Required Notice:` credit line intact, since the permission depends on shipping it. Faceshots' code stays under
those terms; Death Road Together's own additions stay under this repo's `LICENSE`. When bringing in a later
DR2C-Online version, replace `LICENSE-DR2C-Online.md` with that version's LICENSE and check the permission
still covers it.

Voting art is Death Road Together's own (`vote_paint.h` tags, `vote_dice.h` d20; 1.3.x versions): keep it, don't swap in
DR2C-Online's variants (e.g. its lettered tags). Rules: the d20 breaks a tie for the highest positive vote count in a timed ballot. The custom
paint tags use seeded variations in the dripping artwork. Preserve their shapes, colours and variation.
