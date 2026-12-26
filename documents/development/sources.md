# Sources

| Source | |
| --- | --- |
| The IPLs of the X1 and turbo, disassembled | The tape's waves, starting disks, the 80C49's commands |
| MAME's `x1.cpp` and what it uses | The ports, the shapes, the turbo. Facts only : none of it is used |
| The programs themselves, traced | The DMA, the counters, the turbo's switches |

`hardware.md` has what they said.

## Code from the owner's other projects

The framework and Z80 are from `mz-700`, the WD1793 and AY-3-8910 from `sam-coupe`, and the YM2151 from `commander-x16`. `x1` is new, though some of it started from those.

## Code by others

| | |
| --- | --- |
| `display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `common/src/font.c` | From the Neo6502 firmware, MIT |
| `storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

**The licence is MIT** (`LICENSE`), with the parts by others in `NOTICE`.
