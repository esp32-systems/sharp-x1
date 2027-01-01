# The rest

- What all the emulators share (the display, USB, storage, network and so on) is a submodule, `source/shared`, from https://github.com/esp32-systems/components. Clone with `--recurse-submodules`, or the build fetches it. A part in `source/components` is used before one that is there.
- `z80` : the Z80, and its debugger. From `mz-700`.
- `wd1793` : the disk controller. From `sam-coupe`, with high density.
- `ay8910` : from `sam-coupe`'s family, for 2MHz.
- `ym2151` : from `commander-x16`. Its notes are in steps that go with its clock, which is 4MHz here, so they are sharper.
- `display`, `keyboard`, `hid`, `usb`, `storage`, `sound`, `roms`, `common` and `control` : the same as the others'. `source/runtime` is what stands in for the board on the PC, with SDL3.
- `source/x1/main.c` has the options and the main loop, `input.c` the special keys, gamepads and starting a file, `menu.c` the menu, and `settings.c` what is kept.
- `control` answers `scripts/control.py`, by USB or by TCP.
- A new library part goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.
