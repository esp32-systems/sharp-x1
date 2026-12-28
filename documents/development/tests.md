# The tests

They run on the PC.

`python3 source/tests/x1/run.py` needs `build/x1`. It has three parts :

| | |
| --- | --- |
| Without ROMs. GitHub runs it too | It makes an IPL of its own. The banks, every pixel of a picture with text, graphics, palette and priority, the CTC's interrupts, the pitch of both sound chips, and a disk's sector read and written. On both computers |
| With them, if they are in `build/roms/sharp-x1` | Starting a tape that it makes |
| With HuBASIC CZ-8FB01 as `disks/basic.d88` | Typing, and saving and loading a program on a tape and a disk |

`CFLAGS="-fsanitize=address,undefined -g" LDFLAGS="-fsanitize=address,undefined"` before `make` finds what is written where it shouldn't be. Use a copy of the project for it.
