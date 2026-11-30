#!/bin/sh
# TEST ONLY: builds the fake steam_api.dll (two to four game copies on one PC as different fake Steam
# users) into target/fake_steam. Needs llvm-mingw in ~/tools and the Steamworks headers (see NEXT.md).
# Then run tests/two_copies.ps1.
set -e
cd "$(dirname "$0")"
H=$HOME/tools/steamworks/SteamworksSDK-df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam
O=../../target/fake_steam; mkdir -p $O
export PATH="$HOME/tools/llvm-mingw/bin:$PATH"
python gen_stubs.py "$H"
python gen_def.py "${REAL_STEAM_API:-$HOME/Desktop/projects/moki_test/ModdedGame/steam_api.dll}"
i686-w64-mingw32-clang++ --target=i686-pc-windows-msvc -c fake_invite.cpp -o $O/fake_invite.obj
i686-w64-mingw32-clang++ -O2 -std=c++17 -shared -I"$H" -I. fake_steam.cpp $O/fake_invite.obj steam_api.def -lws2_32 -static -o $O/steam_api.dll
echo built $O/steam_api.dll
