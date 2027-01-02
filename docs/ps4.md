# Xenosaga Episode I on the PS4 (homebrew)

A native version of the Episode I port for a PS4 **that can already run
homebrew**. It is a `.pkg` made with the open-source
[OpenOrbis toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain).
This project does not help with exploits or jailbreaking, and a normal PS4
cannot install it.

**No game data is included.** You need your own NTSC-U (USA) disc,
SLUS-20469, as an `.iso` or `.chd` image.

Tested on one normal PS4 with firmware 12, from a new game to Ziggy's first
section. Later parts, other firmware versions and the PS4 Pro have not been
tried on a real console. New homebrew can crash a console, so close other games
first and save often.

## Setting it up

1. Download the `Xenosaga-Episode-I-PS4` `.pkg` from the
   [releases](https://github.com/xenosagaport/xenosaga-trilogy-port/releases)
   and install it the way you install other homebrew packages.
2. Give it your disc image, in one of two ways:
   - **Over the network (FTP):** make a folder named `xenosaga` in `/data` on the
     PS4 and copy the image there: `/data/xenosaga/ep1.iso` (or `ep1.chd`).
   - **On a USB drive:** format it as **exFAT** (FAT32 cannot hold the image),
     make a folder named `xenosaga` on it and copy the image into that. Leave the
     drive in while you play.
3. Start the game. The first time, it asks for the disc image if it finds more
   than one, and then shows the settings. Choose **Start the game**.

## Settings

Press **Square** on the start screen to open them.

| Setting | What it does |
|---|---|
| Screen | Widescreen (16:9), or the original 4:3 |
| Sharpness | 1x to 3x. Start with 2x; 3x also ran well on a normal PS4. **4x to 6x are only for the PS4 Pro**, and nobody has tried them on a real one |
| HD pictures | HD textures on or off (see below) |
| Show the speed | small text in the corner |
| Disc copy | choose another image |
| Reset to standard | settings only; your saves stay |

Difficulty and the other Mod Options are in the game: press **Triangle** on the
title screen.

## HD textures

HD texture packs are made from the game, so they are not part of this project
or its releases. If you have the Episode I pack (the PCSX2 pack for
`SLUS-20469`, or the add-on `.zip` for the Linux launcher), turn it into one file
on a computer and copy that to the PS4.

1. On the computer, install [Python 3](https://www.python.org/downloads/) and
   [ImageMagick 7](https://imagemagick.org/script/download.php), then run:

   ```
   python3 -m pip install numpy
   ```

   (Many Linux systems want their own package instead, named `python-numpy`
   or `python3-numpy`.)
2. Download
   [hd_pak.py](https://github.com/xenosagaport/xenosaga-ep1-port/blob/ps4/pc/tools/hd_pak.py)
   (the *Download raw file* button) into the folder that holds the pack.
3. Open a terminal in that folder and run this, with the name of your pack:

   ```
   python3 hd_pak.py "Xenosaga-Ep1-HD-Textures.zip" hdtex.pak --max 2048
   ```

   A `.zip` or an unpacked folder both work; unpack a `.7z` first. This makes the
   largest pictures smaller, which keeps loading quick, and can take 10 minutes or
   more. The result, `hdtex.pak`, is about 4 GB. Lines that start with "twice:" are
   normal. (Tried on Linux only so far. On Windows, write `python` instead of
   `python3`.)
4. Copy `hdtex.pak` to the PS4 over FTP, to `/data/xenosaga/hdtex.pak`. It has to
   be there; a USB drive does not work for this file.
5. Start the game. **HD pictures** in the settings should say *On*. If it says
   *no file*, the file is missing or has another name.

If the game closes while the HD textures are starting, it turns them off by
itself and says so at the next start.

Please do not share `hdtex.pak`: it holds pictures made from the game.

## Saves

Saves are in `/data/xenosaga/memcard0`, as ordinary memory card folders. PS4
versions of Episodes II and III are planned, and will use the same folder, so
that they can find the clear data of the earlier games. Saves from the
Linux version fit too: copy the folders from its `memcard0`.

Updating the package or changing settings does not touch them. Everything else
the game writes (settings, log, autosaves) is also in `/data/xenosaga`.

## If something goes wrong

Open an [issue](https://github.com/xenosagaport/xenosaga-trilogy-port/issues)
with `/data/xenosaga/xenosaga1.log`, your console model and firmware, and what
you were doing. Copy the log before you start the game again.

## Source and licences

The source is the
[`ps4` branch](https://github.com/xenosagaport/xenosaga-ep1-port/tree/ps4) of the
Episode I repository (`pc/ps4/`, and `pc/docs/ps4.md` for building it). Like the
rest of the port it was written with AI assistance (Claude).

The package contains, besides the port (GPL-3.0) and the decompiled game code by
[OpokXeno](https://github.com/OpokXeno) and contributors:

- the OpenOrbis toolchain's libraries and its `libc.prx`, `libSceFios2.prx` and
  `right.sprx` (its own open-source replacements; GPL-3.0),
  with [musl](https://musl.libc.org) (MIT)
- [libchdr](https://github.com/rtissera/libchdr) (BSD-3-Clause) with its LZMA,
  miniz and zstd decoders
- letters drawn from the [DejaVu fonts](https://dejavu-fonts.github.io/License.html)
- shaders translated with [Mesa](https://mesa3d.org) (MIT)
