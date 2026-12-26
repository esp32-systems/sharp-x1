# What could still be done

- **These don't work, and should** : Gaiflame on the turbo (it works on the X1), Gruppe, and the tapes Plazma Line, World Golf, Hurry Fox, Lizard, Yakyuu-kyou and Zeta Gundam, whose recordings are bad or are read badly.
- The turbo Z's 4096 colours.
- The Z80 waiting for the video memory.
- Drawing every frame of the busiest 400 line programs on the board.
- The mouse.
- **Found by the owner, 26th December 2026** : BASIC : the X1's HuBASIC (`basic.d88`, CZ-8FB01 V2.0) has double height letters with their bottom halves missing, if the computer is the turbo with its monitor at 400 lines. The PC does the same (`-model turbo -start /basic.d88`). It is right on an X1, and on a turbo with `-200`. Find out what a real turbo does with it : the BASIC sets the CRTC for 200 lines, so perhaps the characters should be 8 lines there, or the turbo's IPL should choose 200 lines for such a disk.
- **Found by the owner, 26th December 2026** : KANA : the owner's typing came out in kana, as Right Alt had locked KANA. Nothing shows that it is on, and it stays on after a restart (`isKana` and `isCaps` in `x1_keyboard.c` are never put back). Put both back at a restart, and show KANA in the menu, where it can be turned off.
