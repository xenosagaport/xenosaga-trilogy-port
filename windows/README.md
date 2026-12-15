# Windows version

A folder (zip) with the same launcher as the AppImage and the games that have
a Windows build. Today that is Episode I; the launcher shows Episodes II and
III as "Not on Windows yet".

**No game data.** The zip holds none; players bring their own disc image.
`make_zip.sh` runs `scripts/check_no_game_data.sh` on the programs and stops
if it finds any.

## Building

On Linux, cross-compiled with MinGW. Needs, next to the normal build's needs:

- `i686-w64-mingw32-gcc` with winpthreads, and `bsdtar`
- `SDL2-devel-2.x.y-mingw.tar.gz` (github.com/libsdl-org/SDL/releases), unpacked: `SDL2_MINGW`
- a win64 GPL build of ffmpeg (github.com/BtbN/FFmpeg-Builds), unpacked: `FFMPEG_WIN`

```
export SDL2_MINGW=.../SDL2-2.32.10 FFMPEG_WIN=.../ffmpeg-n8.1-latest-win64-gpl-8.1
(cd games/ep1 && python3 pc/configure.py --target win32 && ninja -f build-win/build.ninja)
windows/make_zip.sh             # dist/Xenosaga-Trilogy-<version>-windows.zip
```

How the game itself became a Windows program: `pc/windows/README.md` in the
Episode I repository.

## How the launcher differs from Linux

- `launcher/lplat_win32.c` is the OS layer (`lplat_posix.c` on Linux): folders,
  child processes, the drive list, unpacking with Windows' own `tar.exe`.
- There is no AppRun: `win_setup()` in `launcher.c` does its part. Settings and
  saves go to `user\`, mods to `mods\`, both next to the exe when that folder can
  be written to, else to `%APPDATA%` and `%LOCALAPPDATA%`.
- `launcher.manifest` sets the code page to UTF-8, so paths with umlauts and
  Japanese names work with `fopen`.
- The launcher does not update itself on Windows yet: unpack a new zip over the
  old folder, `user\` and `mods\` stay.

## Testing

Wine is not enough: it loads programs Windows refuses (a PE image with holes
between its sections, for one). Test on real Windows or a virtual machine too.
A virtual machine's graphics driver may lack OpenGL 4.3; the software renderer
(Settings, Graphics) works without it.
