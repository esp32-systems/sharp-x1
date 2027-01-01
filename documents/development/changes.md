# Changes

## 1st January 2027 : version 1.5

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.4

- **On the SD card, everything but the ROMs is in `/software/sharp-x1`**, which was `/sharp-x1`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/sharp-x1`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- `control.py`'s `reset` takes the model or memory that it says it does.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.3

- **On the SD card, the ROMs go in `/systems/roms/sharp-x1`**, which were in `/roms`. **Everything else is in `/sharp-x1`**, which was `/x1`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/sharp-x1`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : joysticks are numbered from 1, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.1

- **Copied tapes load much better.** Plazma Line, World Golf, Lizard, Yakyuu-kyou and Zeta Gundam didn't load at all. A bit is now taken from the first half of its wave, as the computer does.
- **Tapes can be up to 8MB**, not 4.
- **An X1's BASIC on the turbo has whole letters** with a 400 line monitor. They had only their top halves, twice as high.
- **Japanese letters that an X1 draws from the kanji ROM** : Gaiflame's were all lines.
- **KANA is in the menu**, where it can be turned off, and turning the computer off does too.
- **The board's green LED flashes while something loads.**
- **"Load and run the tape" in the menu** runs the one that is in, and only asks for one if there is none.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 26th December 2026 : version 1.0

- **Version 1.0 is released.**

## 26th December 2026 : the first version

- Begun, and it works.
