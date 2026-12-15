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

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan, and
`make check` adds the tests of the built program. `make windows-check-unit`
runs the unit tests built for Windows under Wine.

## License

GPL-3.0-or-later.

