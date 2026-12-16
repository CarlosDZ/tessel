# Tessel

Pixel art and animation editor for toa drawings, the pixel art format of
Tundra OS. On Tundra it draws in the terminal tundra-frost; on Windows and on
other Linux systems it opens its own window. Its design is in ADR-056 of
[Tundra-OS](https://github.com/CarlosDZ/Tundra-OS).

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

In Tundra, Tessel runs in tundra-frost 0.6_1 or later. The colours of the
interface come from the theme of the system, `/etc/tundra/theme` and
`~/.config/tundra/theme`, and its icons are Nerd Font symbols.

The window carries the Tundra dark theme and its fonts, DejaVu Sans Mono and
Symbols Nerd Font Mono. A `theme` file next to the settings lies over that
theme.

The settings are kept in `$XDG_CONFIG_HOME/tessel/settings`, by default
`~/.config/tessel/settings`, and on Windows in `%APPDATA%\Tessel\settings`.

## Exit status

`0` on success, `1` when it cannot open what was asked or, in Tundra, when it
does not run in a terminal, `2` on invalid usage or, in Tundra, without a file.

## Building

| Command | What it builds |
|---------|----------------|
| `make` | `tessel` for Tundra, drawing in tundra-frost |
| `make portable` | `build/portable/tessel`, the window for other Linux systems |
| `make windows` | `build/windows/tessel.exe` with MinGW-w64, without DLLs |

`make` links the tundra-libtoa and tundra-libconf of the system, or those built
in a sibling `../tundra-libtoa` (`TOA_DEV`) and `../tundra-libconf`
(`CONF_DEV`). The portable builds carry everything inside: `make` downloads
the versions pinned in `deps.mk` with `curl`, checks their SHA-256 and keeps
them in `build/deps`. `TOA_SRC`, `CONF_SRC`, `WUFFS_SRC`, `DRAW_SRC`,
`SDL_SRC`, `PIXMAN_SRC`, `FT_SRC`, `ZLIB_SRC`, `DEJAVU_SRC` and `NERD_SRC`
point to other source trees.

SDL3 is built with CMake, so the portable builds need `cmake` and a C++
compiler, and the Linux one the headers of X11, Wayland, xkbcommon, EGL and
D-Bus; SDL3 loads those libraries when the window opens, if the system has
them.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan, and
`make check` adds the tests of the built program. `make portable-check` does
both for the portable build, and `make windows-check-unit` runs the unit tests
built for Windows under Wine.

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

## License

GPL-3.0-or-later. The portable builds carry, each under its own license:

| Component | License |
|-----------|---------|
| tundra-libtoa, tundra-libconf, tundra-libdraw | GPL-3.0-or-later |
| SDL3, zlib | zlib |
| pixman | MIT |
| FreeType | FreeType License |
| wuffs | Apache-2.0 |
| DejaVu fonts | Bitstream Vera license, changes in the public domain |
| Symbols Nerd Font | MIT, and the licenses of the icon sets it gathers |

Portions of this software are copyright © 2026 The FreeType Project
(https://freetype.org). All rights reserved.

