# What was tried

On the PC, 26th December 2026, unless it says otherwise. Nobody has listened to it.

## The tests

`python3 source/tests/x1/run.py`, on both computers. None is wrong. `development/tests.md` says what they do.

## Programs

A script started each one of a collection, and looked at the screen after about two and a half minutes (longer for a tape).

| | Tried | Run | |
| --- | --- | --- | --- |
| Disks, on the X1 | 547 | 391 | |
| Disks, on the turbo | 547 | 419 | |
| Tapes, on the X1 | 113 | 90 | 5 more run when left for longer |

"Run" is that something is on the screen, not that it was played. Most of the rest are the second disk or data of another, or need a BASIC. `todo.md` has the ones that should work and don't.

About 150 pictures were looked at. Some that work : Gradius, Thexder, Ys, Ys II, Sorcerian, Dragon Buster, Space Harrier, Mappy, Xevious, The Castle, Punch Ball Mario Bros., Polar Star II, Milky Way and Dig Dug.

240 of them were also run, on both, in a build that finds memory being used wrongly. It found nothing.

## On the board

At full speed. BASIC saved and loaded a program on a disk, and saved one on a tape.

| | Core 0 | Frames drawn |
| --- | --- | --- |
| HuBASIC | 11% | All |
| Gradius | 16% | All |
| Thexder, Ys (turbo) | 11% | All |
| Dragon Buster (turbo) | 26% | 9 of 10 |
| Sorcerian's opening (turbo, 400 lines, FM) | 60% | Half |

## Version 1.1

On the PC, 26th December 2026. The blocks of 25 tapes that were copied from real ones were decoded, and their sums checked : 115 blocks are right by the first half of each wave, and 82 were by the rule that version 1.0 had. Plazma Line, World Golf, Lizard, Yakyuu-kyou and Zeta Gundam load. Gaiflame, with disk B in drive 1, shows its story on the X1 and the turbo. **Gruppe's disk says "Program load error" in MAME too**, on both computers.
