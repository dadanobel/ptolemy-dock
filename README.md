<p align="center"><img src="docs/ptolemy-dock-os9-metalfx.png" alt="Ptolemy Dock" width="640"></p>

# Ptolemy Dock

The Mac OS X Dock's behaviour for Mac OS 9, drawn with the Appearance Manager like the rest of Platinum. It is an
ordinary application: the Process Manager tells it what runs, the Drag Manager brings files in, and Apple Events ask
the Finder to do the rest. No extensions, no system patches.

It was made for [Ptolemy](https://github.com/dadanobel/ptolemy), a PowerPC Mac emulator for Apple silicon, and works
on any Mac OS 9 machine.

## Requirements

- Mac OS 9.2.2 with CarbonLib (part of 9.2.2). Tested on 9.2.2 in Ptolemy.
- A PowerPC Mac (G3 or later) or an emulator that runs Mac OS 9.

## Install

Download `PtolemyDock.bin` from the release and open it with StuffIt Expander. Or copy the application from
`PtolemyDock.dsk`, an 800K disk image that emulators mount directly. Copy Ptolemy Dock to your hard disk and open it.

Copy the whole file. The application keeps its code and its resources in two forks, and copying only the data fork
breaks it.

## Use

- Click a tile to open it or bring it to the front. Triangles mark open applications.
- Drag applications, documents and folders into the Dock to keep them. Drag a tile out to remove it.
- Drop documents on an application to open them, on a folder to move them, or on the Trash to delete them.
- Hold the mouse button or Control-click a tile for its menu. A folder's menu lists what is inside it.
- Click the separator for the Dock's own menu:
  - **Turn Hiding On** (or Off);
  - **Open at Startup**: on the first start the Dock puts an alias of itself in System Folder:Startup Items, so it
    opens at every start. Choose this item to remove the alias, and again to put it back. If you delete the alias
    yourself, the Dock does not make it again. On a locked disk, such as a CD, the item is dimmed;
  - **About Ptolemy Dock**;
  - **Quit Dock**.

Settings and kept tiles are saved in System Folder:Preferences:Ptolemy Dock Preferences.

## Build

The application is built with [Retro68](https://github.com/autc04/Retro68) as a Carbon program.

With Docker:

```sh
sh build.sh out
```

The script uses a pinned Retro68 image and writes `PtolemyDock.bin` (MacBinary, both forks), `PtolemyDock.pef` (the
code alone) and `PtolemyDock.dsk` to `out`.

With a Retro68 toolchain of your own:

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<Retro68-build>/toolchain/powerpc-apple-macos/cmake/retrocarbon.toolchain.cmake
cmake --build build
```

## Icon

`dock-icon.r` holds the application's icons: the Pharos on its island, a jetty and a ship. Every colour is from the
Mac OS 8-bit system palette. The drawing lives in `icon/harbour_draw.py`. To regenerate the Rez file and check it
against the drawing, run `python3 icon/gen-rez.py dock-icon.r dock-icon.r`. It also writes `depths.png`, the icon at
every depth. This needs Python 3 and Pillow.

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
