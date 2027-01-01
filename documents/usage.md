# Using it

It is a Sharp X1 or an X1 turbo : a Z80 at 4MHz, 640 x 200 in 8 colours (640 x 400 on the turbo), and characters that can be changed, with disks and tapes. The menu says which.

## On a PC

```
make -C source/x1 emulator
build/x1 -start /game.d88
```

It needs a C compiler, CMake and SDL3. `build/x1 --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | A disk or tape on the storage, that it starts from |
| `-load <file>` | The same, from anywhere on the PC. What is written to it isn't kept |
| `-disk0 <file>` to `-disk3` | A disk on the storage, in a drive |
| `-pcdisk1 <file>` | One from anywhere on the PC, in drive 1 |
| `-tape <file>` | A tape on the storage |
| `-model <name>` | `x1` or `turbo` |
| `-nofm` | Without the FM board |
| `-200` | The turbo has an ordinary monitor, not one for 400 lines |
| `-keypad` | The cursor keys and gamepad are the keypad too |
| `-slow` | Tapes take as long as real ones |
| `-turbo` | The Z80 as fast as there is time for |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-type <text>` | Type this once it is ready. `\n` is RETURN |
| `-frames <n>` `-screenshot <file>` `-dump <file>` `-samples <file>` | Run for so long, then save the picture, memory, or sound |
| `-storage <dir>` `-headless` `-control [port]` | Where the "SD card" is, no window, and `control.py` |

## Starting a game

Ctrl-F11 opens the menu. "Start a file" takes a `.d88` or `.2d` disk, or a `.tap` or `.wav` tape.

- **It starts by itself.** If it has a second disk, put it in "Disk 1" : some won't start without it.
- **If it doesn't work, try the other computer**, and "Restart". Most games are for the X1, and most of them work on a turbo.
- **A game that moves with 8 4 6 2** wants "Cursors, gamepad" to be "Keypad".
- **A program in BASIC** says "File mode error" or "Make ready any device" if it is started by itself. It needs a BASIC's disk or tape first.

## The emulator's own keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-F12 | Turbo |
| Ctrl-Escape | Restart, as if it was turned off and on |

## The debugger

| | |
| --- | --- |
| Scroll Lock | Stop, and run again |
| F5, Escape | Run |
| F7, F8 | One instruction, or over a call |
| F9 | A breakpoint at the top line, or none |
| F2 | Back to where it is |
| F1 | Restart |
| 0-9, A-F | The code's address. With Shift, the memory's |
| Up, Down | The memory, a screenful back or on |
| Tab, held | The picture |

## The X1's keys

Letters, numbers and signs give what is on your own keyboard. These are different :

| PC | X1 | PC | X1 |
| --- | --- | --- | --- |
| End | BREAK | Left Alt | GRAPH |
| Home | HOME, or CLR with Shift | Right Alt | KANA, on and off. The menu shows it |
| Insert | INS | Page Up, Page Down | ROLL UP, ROLL DOWN |

**A gamepad** is the first joystick, and so are the cursor keys. With "Keypad" they are also 8 4 6 2, with Space and Z as the buttons. A second gamepad is the second joystick.

## The menu

Arrow keys move and change, and RETURN chooses. What you choose is kept in `x1.cfg`, which is in `/software/sharp-x1` on the board.

- **FM board** has better sound, for the games that use it. "Restart" after changing it.
- **Turbo's monitor** : a few games for the turbo have two sets of pictures, and look which monitor there is.
- **IPL RESET** and **NMI RESET** are the two buttons on the front. The second is BASIC's "stop".
- **Load and run the tape** starts from the one that is in. If there is none it asks for a file.
- **Rewind it** shows how far the tape has got.
- **Tapes load** : "Fast" is as fast as it can be. "Real" is as slow as one.
- **Z80** : "Turbo" gives it all the time that there is.

## Saving

What is written goes to the disk's or tape's own file. For a new tape, make an empty file whose name ends in `.tap`. A disk can be formatted, by BASIC's utility, over one that isn't wanted.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
