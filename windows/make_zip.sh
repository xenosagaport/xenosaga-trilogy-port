#!/bin/bash
# Packs the Windows version: dist/Xenosaga-Trilogy-<version>-windows.zip with
# the launcher (Xenosaga.exe), the games that have a Windows build (Episode I:
# xenosaga1.exe), the one 32-bit SDL2.dll they share, a 64-bit ffmpeg/ffprobe
# and the licences.
#
#   SDL2_MINGW=<SDL2-2.x.y folder> FFMPEG_WIN=<ffmpeg win64 folder> windows/make_zip.sh
#
# No game data: scripts/check_no_game_data.sh runs on the folder and the build
# fails if it finds bytes of the games' programs.
# LANG_PACKS=<folder> also packs the language packs in it (see README, Languages).
#
# Needs: mingw-w64 (i686), bsdtar, and games/ep1/build-win/xenosaga-game.exe
# (windows/README.md).
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
SDL2_MINGW="${SDL2_MINGW:?set SDL2_MINGW to the SDL2 MinGW package folder (SDL2-2.x.y)}"
FFMPEG_WIN="${FFMPEG_WIN:?set FFMPEG_WIN to the ffmpeg win64 build folder (with bin/ffmpeg.exe)}"
VER="$(cat VERSION)-$(git rev-parse --short HEAD 2>/dev/null || echo dev)"
NAME="Xenosaga-Trilogy-$VER-windows"
PKG="$ROOT/build/win/Xenosaga-Trilogy"
OUT="${OUT:-$ROOT/dist}"
EP1="$ROOT/games/ep1/build-win/xenosaga-game.exe"
for f in "$EP1" "$SDL2_MINGW/i686-w64-mingw32/bin/SDL2.dll" "$FFMPEG_WIN/bin/ffmpeg.exe" "$FFMPEG_WIN/bin/ffprobe.exe"; do
    [ -f "$f" ] || { echo "missing $f (windows/README.md)" >&2; exit 1; }
done

TARGET=win32 XL_ASSET="$NAME.zip" launcher/build.sh >/dev/null
rm -rf "${PKG:?}"
mkdir -p "$PKG/licenses" "$OUT"
i686-w64-mingw32-strip -o "$PKG/Xenosaga.exe" build/win/launcher/xenosaga-launcher.exe
cp "$EP1" "$PKG/xenosaga1.exe"
cp "$SDL2_MINGW/i686-w64-mingw32/bin/SDL2.dll" "$FFMPEG_WIN/bin/ffmpeg.exe" "$FFMPEG_WIN/bin/ffprobe.exe" "$PKG/"
cp "$SDL2_MINGW/LICENSE.txt" "$PKG/licenses/SDL2.txt"
cp "$FFMPEG_WIN/LICENSE.txt" "$PKG/licenses/ffmpeg.txt"
RT="$(dirname "$(i686-w64-mingw32-gcc -print-file-name=libmingwex.a)")/../../share/licenses/mingw-w64-crt/COPYING.MinGW-w64-runtime.txt"
if [ -f "$RT" ]; then cp "$RT" "$PKG/licenses/mingw-w64-runtime.txt"; else echo "warning: no licence text of the MinGW runtime ($RT)" >&2; fi
cp launcher/third_party/OFL-Inter.txt launcher/third_party/OFL-CormorantGaramond.txt THIRD-PARTY.md "$PKG/licenses/"
if [ -n "${LANG_PACKS:-}" ]; then
    for pk in "$LANG_PACKS"/*/; do
        [ -f "$pk/language.json" ] || continue
        dst="$PKG/lang/$(basename "$pk")"
        mkdir -p "$dst"
        for f in language.json strings.json files movies.json README.txt font; do
            [ -e "$pk/$f" ] && cp -r "$pk/$f" "$dst/"
        done
    done
fi
sed 's/$/\r/' windows/README.txt > "$PKG/README.txt"
{
    echo "xenosaga-pc $VER (Windows)"
    echo "ep1: $(git -C games/ep1 rev-parse --abbrev-ref HEAD) $(git -C games/ep1 rev-parse --short HEAD)"
} > "$PKG/licenses/VERSION.txt"

# every package says that it holds no game data, and is checked for it
grep -q 'no game data' "$PKG/README.txt" || { echo "README.txt lost its notice about game data" >&2; exit 1; }
# (the C runtime linked in has tables the PS2 program's has too, such as the powers of ten)
XENO_LIB_FILES="$(i686-w64-mingw32-gcc -print-file-name=libmingwex.a)" \
    scripts/check_no_game_data.sh "$PKG/Xenosaga.exe" "$PKG/xenosaga1.exe" $([ -d "$PKG/lang" ] && echo "$PKG/lang")

rm -f "$OUT/$NAME.zip"
bsdtar -C "$ROOT/build/win" --format zip --options zip:compression-level=9 -cf "$OUT/$NAME.zip" Xenosaga-Trilogy
ls -la "$OUT/$NAME.zip"
