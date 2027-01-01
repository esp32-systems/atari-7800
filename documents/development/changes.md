# Changes

## 1st January 2027 : version 1.4

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.3

- **On the SD card, everything but the ROMs is in `/software/atari-7800`**, which was `/atari-7800`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/atari-7800`.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.2

- **Ninja Golf runs with the console's own ROM.** It was a black screen, as when a game locked the console's latch its cartridge went back to its first bank.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **On the SD card, everything is in `/atari-7800`**, and not in `/7800` and `/2600` : games of both kinds, the settings, and the 7800's own ROM in `/systems/roms/atari-7800`. Move yours, or it won't find them.
- **The network code follows a page that has moved on the PC too**, as it does on the board. Nothing here opens pages yet.
- **The lists of files show everything.** What can't be used here is grey, after the rest.
- `.rom` and `.sc` files are in the menu's list too.

## 28th December 2026 : version 1.1

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.

## 1.0 : 28th December 2026

- **The first version.** An Atari 7800 and 2600, NTSC, PAL and SECAM : the 2600 to the colour clock with nearly every cartridge board, the 7800 with its DMA's time and its boards, POKEY, joysticks, paddles, keypads, driving controllers, light guns and trackballs, a menu and a debugger.
