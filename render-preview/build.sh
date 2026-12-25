#!/bin/sh
# Builds render-preview.exe from the mod source. Nothing here is part of the mod
# submission: it only links the mod's paint code into a plain Win32 program.
#
#   pip install ziglang     (or use clang with a Windows sysroot)
#   ./build.sh              x64 windowed build, the one you double-click
#   ./build.sh x86          the 32-bit build
#   ./build.sh console      console build, prints where it wrote, --base64
set -e
cd "$(dirname "$0")"
Z=${ZIG:-"python3 -m ziglang c++"}
FLAGS="-std=c++23 -O2 -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D__USE_MINGW_ANSI_STDIO=0 \
-DWH_MOD -DWH_EDITING -I../.vscode/windhawk_headers_1.7.3 -include windhawk_api.h"
LIBS="-luser32 -lgdi32 -lmsimg32 -ladvapi32 -lshell32"

case "${1:-x64}" in
  x64)   $Z -target x86_64-windows-gnu $FLAGS -DRENDER_GUI -Wl,--subsystem,windows \
             render.cpp -o render-preview-x64.exe $LIBS ;;
  x86)   $Z -target x86-windows-gnu $FLAGS -DRENDER_GUI -Wl,--subsystem,windows \
             render.cpp -o render-preview-x86.exe $LIBS ;;
  console) $Z -target x86_64-windows-gnu $FLAGS render.cpp -o render-preview-console.exe $LIBS ;;
esac
