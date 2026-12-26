# Installing the Sharp X1 emulator

The emulator runs on the Olimex ESP32-P4-PC board, or on a Windows or Linux PC. It needs the MZ's ROMs, which aren't included: `roms.md` says which.

## Installing it on the board

You need the file `x1-board.bin`. You copy it to the board over USB with a program called esptool.

1. Go to https://github.com/espressif/esptool/releases and download the file for your computer. Its name includes `windows`, `linux` or `macos`.
2. Unpack it into a folder, and copy `x1-board.bin` into the folder that contains the esptool program.
3. Plug a USB cable into your PC and the board's USB-C socket.
4. Open a terminal in that folder. On Windows, open the folder in Explorer, type `cmd` in the address bar and press Enter.
5. On Windows, type:

   ```
   esptool.exe write-flash 0 x1-board.bin
   ```

   On Linux or a Mac, type:

   ```
   ./esptool write-flash 0 x1-board.bin
   ```

When it has finished, the board restarts and runs the emulator.

If you build it yourself, the file is `source/x1/build/board/p4/firmware.factory.bin`.

### Adding the ROMs

Put the board's SD card in your PC. Create a folder on it called `roms`, and inside that a folder called `x1`. Copy the ROM files into the `x1` folder, then put the card back in the board and restart it.

If there are none, the screen says which it wants, and the emulator starts when they are there.

Games in BASIC need BASIC too, which was a tape. `roms.md` says where to put it.

### If it doesn't work

**esptool can't find the board.** Check that the cable is in the USB-C socket, and that it isn't a cable that only charges. If it still fails, tell esptool which port to use, by putting `--port COM3` (or whichever it is) before `write-flash`. On Windows, Device Manager shows this under "Ports".

**Linux says "Permission denied".** Type the command below, then log out and log in again:

```
sudo usermod -aG dialout $USER
```

**The port is busy.** Close any other program that is using the board, such as a serial terminal.

## Installing it on Windows

There is nothing to install: the emulator runs from its own folder.

1. Unpack the Windows download into a folder, such as `C:\x1`. Keep `x1.exe` and `SDL3.dll` together.
2. In that folder, create a folder called `roms`, and inside that a folder called `x1`.
3. Copy the ROM files into it.
4. Double-click `x1.exe`. The monitor's `*` appears.

If the window names a ROM instead, that file is missing or has the wrong name. Check it against `roms.md`.

### Starting a game

Copy the game into the same folder as `x1.exe`. Press Print Screen to open the menu, choose "Start a file", and choose the game. `usage.md` has more.
