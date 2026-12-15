#!/bin/bash
# Builds the trilogy launcher: build/xenosaga-launcher (32-bit like the games,
# so the AppImage's one 32-bit SDL2 serves all of them). The fonts (Inter,
# Cormorant Garamond) and the key art are packed into assets.h, which the
# launcher rasterizes and decodes at run time (third_party/stb_*.h).
set -euo pipefail
cd "$(dirname "$0")"
TARGET="${TARGET:-linux32}"
case "$TARGET" in
linux32) OUT="${OUT:-../build/launcher}" ;;
win32) OUT="${OUT:-../build/win/launcher}" ;;
*) echo "TARGET is linux32 or win32" >&2; exit 1 ;;
esac
mkdir -p "$OUT"
WARN=(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-format-truncation)
if [ "$TARGET" = win32 ]; then
    CC="${CC:-i686-w64-mingw32-gcc}"
    SDL2_MINGW="${SDL2_MINGW:?set SDL2_MINGW to the SDL2 MinGW package folder (SDL2-2.x.y)}"
    CFLAGS=(-O2 "${WARN[@]}" -I"$SDL2_MINGW/i686-w64-mingw32/include/SDL2" -D__USE_MINGW_ANSI_STDIO=1
            -D_FILE_OFFSET_BITS=64 -Dmain=SDL_main)
    "${WINDRES:-i686-w64-mingw32-windres}" -I ../windows ../windows/launcher.rc -O coff -o "$OUT/launcher.res.o"
    LIBS=("$OUT/launcher.res.o" -L"$SDL2_MINGW/i686-w64-mingw32/lib" -static-libgcc -lmingw32 -lSDL2main -lSDL2
          -mwindows -lshell32)
    PLAT=lplat_win32.c
    BIN="$OUT/xenosaga-launcher.exe"
else
    CC="${CC:-gcc}"
    CFLAGS=(-m32 -O2 -g "${WARN[@]}" -D_FILE_OFFSET_BITS=64 $(PKG_CONFIG_PATH=/usr/lib32/pkgconfig pkg-config --cflags sdl2))
    LIBS=($(PKG_CONFIG_PATH=/usr/lib32/pkgconfig pkg-config --libs sdl2) -lm -lpthread)
    PLAT=lplat_posix.c
    BIN="$OUT/xenosaga-launcher"
fi
# this build's version and release file name: the update check compares them
# with GitHub's releases (make_appimage.sh passes the real file name)
VER="${XL_VERSION:-$(cat ../VERSION 2>/dev/null || echo 0.0.0)}"
ASSET="${XL_ASSET:-Xenosaga-Trilogy-$VER-$(git rev-parse --short HEAD 2>/dev/null || echo dev)-x86_64.AppImage}"
CFLAGS+=(-DXL_VERSION="\"$VER\"" -DXL_ASSET="\"$ASSET\"")
ASSETS=(inter=third_party/Inter-Regular.ttf inter_semi=third_party/Inter-SemiBold.ttf
        inter_bold=third_party/Inter-Bold.ttf title=third_party/CormorantGaramond-SemiBold.ttf
        art_ep1=art/ep1.jpg art_ep2=art/ep2.jpg art_ep3=art/ep3.jpg)
if [ ! -f "$OUT/assets.h" ] || [ -n "$(find mkassets.py third_party art -newer "$OUT/assets.h" -print -quit)" ]; then
    python3 mkassets.py "$OUT/assets.h" "${ASSETS[@]}"
fi
"$CC" "${CFLAGS[@]}" -I"$OUT" -I. -o "$BIN" launcher.c disc.c langpack.c convert.c addons.c mcimport.c update.c "$PLAT" "${LIBS[@]}"
echo "$BIN"
