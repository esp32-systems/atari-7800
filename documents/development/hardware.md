# The hardware

## The 2600

| | |
| --- | --- |
| Colour clock | 3.579545MHz, or 3.546894MHz for PAL and SECAM |
| Processor | A 6507, a cycle to 3 clocks. It has 13 address lines and no interrupts |
| A line | 228 clocks : 68 blank, and 160 of picture |
| Lines | Whatever the program makes. Usually 262, or 312 |
| `0000` | The TIA : picture, sound, and the ports' buttons and paddles |
| `0080` | 128 bytes of RAM, at `0180` too, for the stack |
| `0280` | The RIOT : the sticks, the switches, and a timer |
| `1000` | 4K of cartridge. More is switched by the cartridge itself |

- WSYNC stops the processor until the line ends. Written in a line's last cycle, it does nothing for the next.
- HMOVE moves things by adding clocks in the blank part. Written at other times it still does, by other amounts, and games use that.
- **RESBL starts the ball at once, each time that it is written.** The players and missiles wait for their next time round. So a program can draw many balls in a line.

## The 7800

| | |
| --- | --- |
| Clock | 7.159090MHz, or 7.093788MHz |
| Processor | SALLY, a 6502C : 4 clocks to a cycle, 1.79MHz, or 6 while it uses the TIA or the RIOT |
| A line | 454 clocks, 320 of picture. 263 lines, or 313 |
| `0020` | MARIA's registers |
| `0040` `0140` | Pieces of the RAM at `2000`, for page 0 and the stack |
| `1800` | 4K of RAM, to `27FF` |
| `2800` to `3FFF` | Nothing |
| `4000` | The cartridge |

MARIA reads a list of zones, each with a list of things to draw. It stops the processor while it does so.

- An interrupt comes at the end of a zone's DMA, if the zone asks for it. **The last line fetches no zone.**
- PAL's hues are NTSC's, one later : its hue 1 is NTSC's 14, and its 2 is NTSC's 1.
- The TIA is there as well, for sound, and for the 2600's games.

## Light guns

A gun sees a patch of the picture, late. How late was found from what the games allow for : 60 clocks of 7.16MHz for the 7800's games, and 21 of 3.58MHz for the 2600's. It is in `_IsLit()` in `pro_machine.c` and `vcs_machine.c`.
