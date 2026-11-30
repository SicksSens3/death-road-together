#!/bin/sh
# Builds the merged online DLL (moki's DR2C Online + Death Road Together additions) into target/online.
set -e
Z=$HOME/tools/zig-x86_64-windows-0.14.1/zig.exe
H=$HOME/tools/steamworks/SteamworksSDK-df2baabf574a738ef1ea90a7e89339107fc0a279/public/steam
mkdir -p "$(dirname "$0")/../target/online" && cd "$(dirname "$0")/../target/online"
export ZIG_GLOBAL_CACHE_DIR=$HOME/tools/zigcache ZIG_LOCAL_CACHE_DIR=$HOME/tools/zigcache-l SOURCE_DATE_EPOCH=0
S=../..
$Z c++ -target x86-windows-gnu -O2 -std=c++17 -fno-exceptions -fno-rtti $S/tests/protocol_test.cpp -o protocol-test.exe && ./protocol-test.exe
$Z -cc1 -triple i686-pc-windows-msvc -emit-obj -x c++ -std=c++17 -O2 -fno-rtti $S/src/online/invite_callback.cpp -o invite.obj
$Z cc -target x86-windows-gnu -O2 -c $S/src/online/mouse_feature.c -o mouse.obj
$Z c++ -target x86-windows-gnu -O2 -std=c++17 -fno-exceptions -fno-rtti -shared -s -I"$H" $S/src/online/online.cpp invite.obj mouse.obj -lbcrypt -lopengl32 -lwinhttp -o dr_online.dll
echo built dr_online.dll
