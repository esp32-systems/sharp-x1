# The ROMs

They aren't included, as they are copyright.

**Put them in `/systems/roms/sharp-x1` on the SD card.** On a PC that is `roms/sharp-x1`, in the directory that the program is in, or `build/roms/sharp-x1` if you built it yourself.

| File | Size | | SHA-256 |
| --- | --- | --- | --- |
| `ipl.x1` | 4096 | The X1's IPL | `e6295a523008688421991b651ab61de392b28c67bec9efbf040b0004e4b70a2a` |
| `ipl.x1t` | 32768 | The X1 turbo's | `212895703175665be8544daa55b65da1aebcf1e9a2db65bcc1622e564b802b71` |
| `font8.x1` | 2048 | Characters, 8 lines | `2ce875255d64002589831e68825fbb36b7827be538dd030ffabb907b3c07610b` |
| `font16.x1` | 4096 | Characters, 16 lines | `1030eb93743a7b7a5c1fce3d6effde7772d408ca5ade99e8fa1a77af1178030c` |
| `kanji1.x1` | 32768 | Kanji | `c66097b57050e8811e08c4a8ce065677155d55d7d9a21c34190c7c1952a5aec4` |
| `kanji2.x1` | 32768 | Kanji | `301dcafd242e7bd53a6e8d0ad3bd742685a7161a74877cb3ee62374bea75a977` |
| `kanji3.x1` | 32768 | Kanji | `90bdcb5f1fa08afcec47229b85932f7aa344018f67aba35268abc6d4a89bb362` |
| `kanji4.x1` | 32768 | Kanji | `9b8794db08a82fb0be7091db69a7869e7b06ce8e1c59a4725c7af491cce94205` |

- **The X1** needs `ipl.x1` and `font8.x1`.
- **The X1 turbo** needs `ipl.x1t`, `font8.x1` and `font16.x1`. Without the four kanji ones there are no kanji, and some games need them.

If only one computer's are there, it is that one. `sha256sum <file>` shows if one is the same. MAME's, and other emulators', have the same contents, and may have other names.
