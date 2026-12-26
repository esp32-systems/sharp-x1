# GitHub, and putting it on the board

The repository is https://github.com/esp32-systems/x1. `.github/workflows/build.yml` has GitHub build three things, each time `main` is pushed (unless only `development` or `components` documents changed) :

| | |
| --- | --- |
| `x1-linux` | The program, and SDL3. Built on Ubuntu 24.04, so for that or newer |
| `x1-windows` | The program, and SDL3. It is built on Linux, then started on Windows |
| `x1-board` | One file for the board, `x1-board.bin` |

They are at the bottom of the run's page, under "Actions", and are kept for 90 days. Each has the licence and the documents.

## A release

**First check that it basically works, on the PC and on the board** (the owner, 25th December 2026), with the commit that is to be released :

1. On the PC, look at the picture that this leaves, which should have the monitor's `*` and 1200. Then the same with a game, `-start` :

```
build/x1 -headless -speed 0 -frames 400 -type 'M1200\n' -screenshot 1.ppm
```

2. Run the tests in `tests.md`. All should pass.
3. When GitHub has built it, `python3 source/scripts/flash.py` puts its file on the board, if the owner says that the board can be used. Then the same, with `control.py` : `reset`, `type`, `shot`, and `cores` for the speed, which should be 50 frames a second.

If all that is right :

```
git tag v1.0
git push origin v1.0
```

That builds them again, and makes a release with all three, the documents and the licence.

**Then test the release's own files**, as they were built again : download all three from it, run the Linux and Windows programs, and put its `.bin` on the board. Write in the release what was checked.

## The board

| | |
| --- | --- |
| `python3 source/scripts/flash.py` | Fetch GitHub's latest, and put it on the board. It needs `gh`, signed in |
| `python3 source/scripts/flash.py x1-board.bin` | A file |
| `esptool write-flash 0 x1-board.bin` | The same, with nothing from here : `../install.md` has it for users |
| `make upload`, in `source/x1` | Build it here, and send it. Quickest when changing the code |

The SD card isn't touched. Anything in the flash's `nvs` part is cleared, but nothing is kept there.

## The Windows version, here

`make windows`, in `source/x1`, makes `build/windows/x1.exe`. It needs `gcc-mingw-w64-x86-64`. Wine runs it.
