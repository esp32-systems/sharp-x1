# The hardware

From the IPLs, which were disassembled, MAME's sources, and what programs do.

| | |
| --- | --- |
| The Z80 | 4MHz |
| The dots | 42.954545MHz / 3 for 640 across, and half that for 320. The turbo can use / 2, for 400 lines |
| The AY-3-8910 | 2MHz |
| The YM2151 | 4MHz, which is sharper than its usual 3.58 |

A frame is as long as the 6845 is set to. Usually it is 62 a second, or 55 with 400 lines.

## Memory

64K of RAM. The IPL is over `0000` to `7FFF` when it is read, until port `1E00` is written. `1D00` puts it back. Writes always go to the RAM.

## Ports

They are 16 bits.

| | |
| --- | --- |
| `0700` `0701` | The FM board's YM2151 : register, and data or status |
| `0704` to `0707` | and its CTC |
| `0E80` to `0E82` | The kanji ROMs |
| `0FF8` to `0FFB` | The MB8877, which is a WD1793 |
| `0FFC` | The drive (bits 0, 1), side (4) and motor (7). Read, it is single density, and `0FFD` double. `0FFE` is high density, and `0FFF` not |
| `1000` `1100` `1200` | The palette's blue, red and green : bit n is for colour n |
| `1300` | Bit n : colour n of the graphics is in front of the text |
| `1400` | The ROM's characters |
| `1500` `1600` `1700` | The blue, red and green of the characters that can be changed |
| `1800` `1801` | The 6845 |
| `1900` | The 80C49 |
| `1A00` to `1A03` | The 8255 |
| `1B00` `1C00` | The AY-3-8910's data, and register |
| `1D00` `1E00` | The IPL in, and out |
| `1F80` | The turbo's DMA |
| `1F90` to `1F93` | and SIO |
| `1FA0` to `1FA3` | and CTC |
| `1FD0` | and its screen : see below |
| `1FF0` | and its switches. Bit 0 is 0 with a monitor for 400 lines |
| `2000` to `27FF` | Attributes |
| `3000` to `37FF` | Characters. The turbo has `3800` to `3FFF`, for kanji |
| `4000` `8000` `C000` | The blue, red and green graphics, 16K each |

**All three at once** : when the 8255's C5 goes from 1 to 0, writes to `0000` to `3FFF` go to all of the graphics, `4000` to all but blue, `8000` all but red, and `C000` all but green, until any port is read.

## An attribute

| Bits | |
| --- | --- |
| 0 to 2 | Blue, red, green |
| 3 | Reversed |
| 4 | Flashing |
| 5 | The character that can be changed, not the ROM's |
| 6 | Twice as high |
| 7 | Twice as wide |

## Changing a character

Write to `1500` when the beam is on that character : the line of it is the beam's too. So programs fill the screen's edge with it, and count. The turbo, with `1FD0` bit 5, uses the character at `37FF` and the port's bits 1 to 3.

## `1FD0`

| Bit | |
| --- | --- |
| 0 | The faster dots, for 400 lines |
| 1 | 400 lines are 200 twice |
| 2 | Characters are 16 lines |
| 3 | Which graphics are shown |
| 4 | and which are used |
| 5 | The quick way to change characters |

## The 8255

| | |
| --- | --- |
| A | The printer. It reads what was written |
| B, in | 0 : the tape stopped. 1 : its data. 2 : vertical sync. 4 : the IPL is out. 5 : the 80C49 has nothing. 6 : it is busy. 7 : the picture is being drawn |
| C, out | 0 : the tape's data. 5 : all planes at once. 6 : 40 columns |

## The 80C49

`source/components/x1/src/x1_sub.c` has its commands at the top.

## Tapes

A 0 is 125us high and 125 low, and a 1 is 250 and 250. The IPL looks 135us after each rise. A byte is a 1, then its bits from the top.

A program is a header and its data. Each is many 1s, a mark (40 0s, 40 1s and a 1, or 20 and 20 for the data), the bytes, and how many 1s they had in 16 bits.

The header is 32 bytes. The IPL starts one whose first is 1 : the name is from `01`, `12` is the size, `14` where it goes, and `16` where it starts. A disk's first sector is the same, with where it is on the disk at `1D`.
