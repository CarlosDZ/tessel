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

Without a file, Tessel starts a new drawing.

## Exit status

`0` on success, `1` when it cannot open what was asked, `2` on invalid usage.

## Building

| Command | What it builds |
|---------|----------------|
| `make` | `tessel` for Tundra, drawing in tundra-frost |
| `make portable` | `build/portable/tessel`, the window for other Linux systems |
| `make windows` | `build/windows/tessel.exe` with MinGW-w64, without DLLs |

`make` links the tundra-libtoa and tundra-libconf of the system, or those built
in a sibling `../tundra-libtoa` (`TOA_DEV`) and `../tundra-libconf`
(`CONF_DEV`). The portable builds carry tundra-libtoa,
tundra-libconf and wuffs inside: `make` downloads the versions pinned in
`deps.mk` with `curl`, checks their SHA-256 and keeps them in `build/deps`.
`TOA_SRC`, `CONF_SRC` and `WUFFS_SRC` point to other source trees.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan, and
`make check` adds the tests of the built program. `make portable-check` does
both for the portable build, and `make windows-check-unit` runs the unit tests
built for Windows under Wine.

## Languages

English by default, Spanish in the settings. Each language is a file in
`lang/` named by its code, built into the program. `lang/en` is the reference:
a new language is a copy of it with the texts between quotes translated, sent
as a pull request. `{1}` to `{9}` stand for what the program puts in, and stay.
Latin, Greek and Cyrillic scripts are drawn. `make check-unit` checks that each
language has every text once, and that no text of the interface is in the code.

## License

GPL-3.0-or-later.

