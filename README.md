# Tessel

Pixel art and animation editor for toa drawings, the pixel art format of
Tundra OS. On Tundra it draws in the terminal tundra-frost; on Windows and on
other Linux systems it opens its own window. Its design is in ADR-056 of
[Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

![A night drawing in the Draw workspace](docs/tessel.png)

![The same drawing in the Animate workspace](docs/tessel-animate.png)

## Usage

```
tessel [file]
tessel --version
```

In Tundra the file goes with the command: `tessel gato.toap` opens it, or
starts a new drawing that is saved there. Tundra has no file dialog yet, so
Open, Save as and View with another theme wait for it. In the window, without
a file, Tessel starts a new drawing; Open, Save as and View with another theme
use the file dialog of the system, through xdg-desktop-portal on Linux. A name
saved without an extension takes `.toap`.

Open also takes a PNG, and asks for the size of a cell. The whole image gives
a drawing of one frame; smaller cells cut a sheet by rows, drop the clear cells
at the end, and give an animation named after the file, with the first cell as
the base. An image brings up to 255 colours besides the clear one, in the order
of its palette if it has one. In Tundra `tessel gato.png` imports into
`gato.toap`, and stops if that file exists.

Open takes a `.toa` too, as a drawing of one layer with its frames,
animations and palette, to be saved as a `.toap`.

Open takes an Aseprite file too, and brings its layers, frames with their
times, tags as animations and its palette; the first frame is the base. Without
tags, every frame makes one animation. A ping-pong plays its frames back, and a
tag that repeats has them that many times. Groups and reference layers go; tiles
are drawn as pixels. A file with more than 255 colors, with a layer or cel
below full opacity, with blend modes, or with a cel that moves its layer is
refused, and says why.

Export writes a frame as PNG, a sheet of the frames of an animation, or of all
of them a row each, as PNG, an animation as GIF or APNG, and the drawing as
`.toa`, at a scale of 1 to 16. A GIF has no half alpha: a colour under half is
clear and the rest solid. The window asks where with the file dialog; Tundra
writes next to the drawing, as `gato.png`, `gato-walk-3.png`,
`gato-walk-sheet.png`, `gato-sheet.png`, `gato-walk.gif` or `gato.toa`.

The References panel, a tab next to Preview, shows PNG and JPEG images to draw
from, with zoom on the wheel and a drag to move them. With its eyedropper on, a
click takes a colour: the palette entry that matches, a new one if there is
room, or else the nearest. Trace lays the image under the canvas at the size of
the drawing, at the opacity of its slider, and is never saved in the drawing.
The `.toap` keeps only the path of each image; a path without a folder is read
next to the drawing. Images above 2048 pixels a side are shown smaller. Adding
one needs the file dialog, so in Tundra it waits for it, as Open does.

In Tundra, Tessel runs in tundra-frost 0.7 or later. The colours of the
interface come from the theme of the system, `/etc/tundra/theme` and
`~/.config/tundra/theme`.

The icons are those of [Pixelarticons](https://pixelarticons.com), by Gerrit
Halfmann under the MIT license, and some drawn for Tessel in their style, all
of them in `icons`: `icons/sources` says which is which, and `tools/icons.py`
makes them again from the SVGs of Pixelarticons. Each is a toa drawing of 24
by 24 pixels, painted in the colour of the text, of `tessel.dim` when it does
nothing and of `tessel.focus` when it is on. A `.toa` or a `.toas` of the same
name in the `icons` folder of the settings takes its place: `pencil.toa`, made
in Tessel, for the pencil.

The interface is grey without a tint, so that it does not change how the
colours of a drawing look. Its greys are `tessel.background`, `tessel.surface`,
`tessel.raised`, `tessel.text`, `tessel.dim`, `tessel.border` and
`tessel.grid` in the theme, and the checker under what is transparent
`tessel.checker` and `tessel.checker2`; a theme without them keeps neutral greys. Its accents are
`focus`, `accent` and `alert`, or `tessel.focus`, `tessel.accent` and
`tessel.alert` to change them for Tessel alone.

Under what is transparent goes a checker, or, from the View menu, the
`background` of the theme or the first color as it is when chosen; the
preview is always on the `background`. From a zoom of 8 a grid parts the
pixels, unless it is turned off in View. Over the canvas the pointer is a cross
and the brush is outlined where it would paint.

In the window, the tip of a pen paints with the first colour and its eraser
end erases while it touches; its buttons act as the right and middle buttons of
the mouse. Pressure and tilt can be turned off in the settings. On Windows the
pen goes through Windows Ink, which some tablet drivers leave off.

The window carries the Tundra dark theme and its fonts: Terminus, as in Tundra,
from 12 to 32 pixels and their multiples, with DejaVu Sans Mono for what
Terminus lacks. A row is half again as tall as the
font. A `theme` file next to the settings lies over that theme. A panel that
does not fit scrolls with the wheel.

The settings are kept in `$XDG_CONFIG_HOME/tessel/settings`, by default
`~/.config/tessel/settings`, and on Windows in `%APPDATA%\Tessel\settings`.

A new drawing can take its size from a template: the user's own, made in the
settings or with Save as template in the New drawing dialog; the holes Tundra
leaves free on a 1920×1080 desk with up to six windows, named by the windows
that leave them (`2H` two that lie wide, `1H+3V` one wide and three tall) and
divided by a scale of 1× to 8×, 3× by default, the size of the icons in the
header; and common sizes. A template of the user's own is kept in the settings
as

```
template {
	name = "Sky"
	size = 320 180
}
```

and the scale as `template_scale = 3`.

## Exit status

`0` on success, `1` when it cannot open what was asked or, in Tundra, when it
does not run in a terminal, `2` on invalid usage or, in Tundra, without a file.

## Building

| Command | What it builds |
|---------|----------------|
| `make` | `tessel` for Tundra, drawing in tundra-frost |
| `make portable` | `build/portable/tessel`, the window for other Linux systems |
| `make windows` | `build/windows/tessel.exe` with MinGW-w64, without DLLs |
| `make windows-dist` | the zip and the installer, `build/windows/tessel-<version>-windows-x64.zip` and `-setup.exe` |
| `make linux-dist` | `build/portable/tessel-<version>-linux-x64.tar.gz`, with `install.sh` |

`make` links zlib and the tundra-libtoa and tundra-libconf of the system, or
those built in a sibling `../tundra-libtoa` (`TOA_DEV`) and `../tundra-libconf`
(`CONF_DEV`); its unit tests need the header of wuffs. The portable builds carry everything inside: `make` downloads
the versions pinned in `deps.mk` with `curl`, checks their SHA-256 and keeps
them in `build/deps`. `TOA_SRC`, `CONF_SRC`, `WUFFS_SRC`, `DRAW_SRC`,
`SDL_SRC`, `PIXMAN_SRC`, `FT_SRC`, `ZLIB_SRC`, `DEJAVU_SRC` and
`TERMINUS_SRC` point to other source trees.

The installer installs Tessel for the user who runs it, without asking for an
administrator, in `%LOCALAPPDATA%\Programs\Tessel`, with an entry in the Start
menu, `.toap` and `.toa` files opening in Tessel, and an uninstaller. The zip runs without
installing. Both carry the licenses in `licenses`. `make windows-dist` needs
`zip` and `makensis` from NSIS (`MAKENSIS`).

The tar.gz runs where it is unpacked. Its `install.sh` installs it for the
user in `~/.local`: the program in `~/.local/bin`, and the menu entry, the
icon and the file types in `~/.local/share`, so `.toap` and `.toa` files open
in Tessel; `install.sh -u` takes it away. The settings stay.

The icon of Tessel is for now a stand-in, a checker of magenta and black.
`python3 tools/images.py TERMINUS_DIR [ICON.png]` makes from a square PNG, or
from that checker, `pkg/windows/tessel.ico`, `pkg/linux/tessel.png` and the
images of the installer, with the name in Terminus from the BDF files of
`TERMINUS_DIR`.

SDL3 is built with CMake, so the portable builds need `cmake` and a C++
compiler, and the Linux one the headers of X11, Wayland, xkbcommon, EGL and
D-Bus; SDL3 loads those libraries when the window opens, if the system has
them.

Every push to `main` builds the tar.gz, the zip and the installer in GitHub
Actions, the Linux one against glibc 2.28, and keeps them for 14 days. A tag
`v<version>` leaves them in a draft release, with their `SHA256SUMS`, the notes
of `pkg/notes/<version>.md`, written by hand, and the table of
`pkg/notes/files.md`. Once the
release is out, `pkg/winget/manifest.sh <version> <installer> <folder>` writes
the winget manifests of its installer, for a pull request to
microsoft/winget-pkgs.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan, and
`make check` adds the tests of the built program. `make portable-check` does
both for the portable build, and `make windows-check` for the Windows build,
under Wine; `make windows-check-unit` runs only its unit tests.

`make fuzz` runs the reader of Aseprite files under libFuzzer, with clang, for
`FUZZ_TIME` seconds (60 by default), from seeds it writes itself; each file it
opens must also save and load as a project.

The unit tests of the window open it with the offscreen driver of SDL3, drive
it with events and compare its frames with the captures in `tests/ref`; a
frame that differs is left next to the test. `TESSEL_REF=write` writes the
captures again.

## Languages

English by default, Spanish in the settings. Each language is a file in
`lang/` named by its code, built into the program. `lang/en` is the reference:
a new language is a copy of it with the texts between quotes translated, sent
as a pull request. `{1}` to `{9}` stand for what the program puts in, and stay.
Latin, Greek and Cyrillic scripts are drawn. `make check-unit` checks that each
language has every text once, and that no text of the interface is in the code.

## Code signing policy

The Windows releases are to be signed through the SignPath Foundation: free
code signing provided by [SignPath.io](https://about.signpath.io), certificate
by [SignPath Foundation](https://signpath.org). Until it is granted, they come
unsigned.

Every signed file is built by GitHub Actions from this repository, and each
signing request is approved by hand.

| Role | Members |
|------|---------|
| Committers and reviewers | [CarlosDZ](https://github.com/CarlosDZ) |
| Approvers | [CarlosDZ](https://github.com/CarlosDZ) |

Privacy: this program will not transfer any information to other networked
systems unless specifically requested by the user or the person installing or
operating it. Tessel does not use the network.

## License

GPL-3.0-or-later, but for the icons of Pixelarticons, MIT (`icons/LICENSE`).
The portable builds carry, each under its own license:

| Component | License |
|-----------|---------|
| tundra-libtoa, tundra-libconf, tundra-libdraw | GPL-3.0-or-later |
| SDL3, zlib | zlib |
| pixman | MIT |
| FreeType | FreeType License |
| wuffs | MIT or Apache-2.0 |
| DejaVu fonts | Bitstream Vera license, changes in the public domain |
| Terminus Font | SIL Open Font License 1.1 |
| Pixelarticons | MIT |

Portions of this software are copyright © 2026 The FreeType Project
(https://freetype.org). All rights reserved.

