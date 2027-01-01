# Using it

It is an Atari 7800, which has a whole 2600 inside it, as a real one does. Which of them it is depends on the cartridge.

## On a PC

```
make -C source/atari7800 emulator
build/atari7800 -load game.a26
```

It needs a C compiler, CMake and SDL3. `build/atari7800 --help` lists the options.

| | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | A cartridge on the storage |
| `-load <file>` | One from anywhere on the PC |
| `-region <r>` | `auto`, `ntsc`, `pal` or `secam` |
| `-shape <n>` | Across : 0 sharp, 1 as wide as a television's, 2 all the width |
| `-left <what>` `-right <what>` | What is plugged in : `auto`, `joystick`, `paddles`, `keypad`, `driving`, `gun` or `trackball` |
| `-switches <n>` | Add up : 1 black and white (a 7800's pause), 2 the left difficulty at A, 4 the right one |
| `-norom` | Don't start through the 7800's own ROM, if it is there |
| `-speed <n>` | Times real speed, 1 to 16. 0 is flat out |
| `-press <text>` | Hold buttons, for tests. `--help` has an example |
| `-frames <n>` `-screenshot <file>` `-dump <file>` `-samples <file>` `-report` | Run for so long, then save the picture, the memory or the sound, or say what the cartridge was |
| `-storage <dir>` `-headless` `-control [port]` `-debug` | Where the "SD card" is, no window, `control.py`, and start in the debugger |

## Starting a game

A game is a `.a26`, `.a78`, `.bin`, `.rom` or `.sc` file, or a `.zip` with one in it : [roms.md](roms.md). On the board's SD card, put them in `/software/atari-7800`. The list starts where the last game was, or there. On a PC, they can be anywhere below the directory that it is started from, which is its "SD card".

If there isn't one in, it shows a list to choose from. After that Ctrl-F11 opens the menu, and "Cartridge" has the same list. A letter or a digit goes to the next name that starts with it. The game that was in is there again the next time.

**Most 2600 games wait for Reset**, which is Return. Select, which is Tab, chooses the kind of game. Many 7800 games start with a button.

## The controls

| | Left port | Right port | A USB gamepad |
| --- | --- | --- | --- |
| Joystick | Arrows | W A S D | Its pad, or left stick |
| Button (a 7800's right one) | X, or the space bar | H | The bottom or right button |
| A 7800's left button | Z | G | The left or top button |
| Reset | Return | | Menu, or Start |
| Select | Tab | | View, or Back |
| Keypad | 1 to 9, `-` 0 `=` | The number pad : 7 8 9 at the top, `.` 0 Enter at the bottom | |

A 2600's joystick has one button, and any of them is it. "Keys" in the menu changes the two ports over, or turns the keys off. The first gamepad is the left port's.

**It finds out what to plug in**, from a 2600 game's name or its program, or a 7800's header. If a game doesn't answer, look at "Left port" and "Right port" in the menu.

| | |
| --- | --- |
| Paddles | The mouse, the arrow keys, or a gamepad's stick. There are two to a port, so a gamepad each is four players |
| Driving controller | The mouse, or left and right |
| Light gun | The mouse, the arrow keys, or a gamepad. A cross shows where it points, and any button is the trigger |
| Trackball | The mouse, the arrow keys, or a gamepad |

## The console's switches

| | |
| --- | --- |
| F3 | Colour, or black and white. On a 7800 it is Pause : press it twice |
| F5, F6 | The left and right difficulty : B is novice, A is expert |

## The emulator's own keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Turn it off and on |
| Ctrl-F12 | Turbo : flat out, or normal again |

## The menu

Arrow keys move and change, and Return chooses. **Each console keeps its own settings**, but for the volume : `/software/atari-7800/atari7800.cfg` and `/software/atari-7800/atari2600.cfg` on the board. They change over when you start a game for the other one.

- **Television** : NTSC is America's, 60 pictures a second. PAL is Europe's, 50. SECAM is France's, and a 2600 has only 8 colours on it. "Auto" counts the lines that a 2600 game makes, and looks in a 7800 game's header.
- **Pixels** : sharp, as wide as a television's, or all the display.
- **Left port**, **Right port**, **Keys**, and the three switches.
- **7800's own ROM** : if it is there, a 7800 game starts through it, with Atari's logo, as on a real one.
- **Volume**, and **Speed**.

## The debugger

Scroll Lock stops it, and shows the instructions, registers and memory. Its keys are the same in all of these emulators.

| | |
| --- | --- |
| Scroll Lock | Stop, and go on |
| F5 or Escape | Go on |
| F7, F8 | One instruction, or over a `jsr` |
| F9 | A breakpoint at the address at the top, or none |
| F1 | Turn it off and on |
| F2 | Back to the PC |
| 0 to 9, A to F | Type the address of the instructions. With Shift, of the memory |
| Up, Down | The memory shown, a screenful back or on |
| F3 | The cartridge's ROM. Again : what the processor sees |
| F4, F6 | With F3, the 4K before, and after |
| Tab | Hold it to see the game |

| | |
| --- | --- |
| `LN` `CL` | The line, and the clock in it that the processor has got to : 228 in a line on a 2600, 454 on a 7800 |
| `CY` | The processor's cycles since this frame began |
| `P` `M` | On a 2600, where the two players and the two missiles are, across |
| `TIM` `BNK` | The timer, the bank, and what board the cartridge has |
| `DLL` `DL` `OF` | On a 7800, where MARIA is in the list of zones, this zone's objects, and how many lines it has left |
| `CTL` `CHB` | Its control register, and where characters are |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts games, moves the controllers, sets the switches, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
