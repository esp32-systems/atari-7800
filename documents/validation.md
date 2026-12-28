# What was tried

28th December 2026, on the PC. **On the board** nine games were measured, for both machines, all at full speed, with 11% to 52% of core 0 used.

## The tests

`python3 source/tests/atari7800/run.py` : none is wrong. `development/tests.md` says what they check. The 6502 was also tried with SingleStepTests : 186,544 tests, and none is wrong.

## 2600 games

16,731 different files : games, versions of them, demos and unfinished things. Each ran by itself, through its title with buttons pressed, and two pictures were kept. A program sorted them :

| | |
| --- | --- |
| Two different pictures, and a steady number of lines | 13,198 |
| Both pictures are the same | 1424 |
| The number of lines isn't steady, or is odd | 1213 |
| Black, or one colour | 679 |
| Not the usual number of lines, but steady | 567 |
| The processor met an instruction that stops it | 167 |
| Refused, with a message, or didn't run | 587 : 578 have an ARM in them, one is empty, and 8 have been put right |

- **Claude looked at both pictures of all 902 that are marked `[!]`**, which are good copies of games that were sold.
- Of the other 15,829, Claude looked at about 600, of which 408 were picked by chance. In those it found no fault of the emulator's. The rest haven't been looked at.
- Those that were black or stopped were compared with MAME 0.289, except those marked `[b]` as bad copies. It showed three faults, which were put right : Juno First, Super Soccer and a version of Ice Hockey. Most of the others are black in MAME too : pieces of cartridges, sound without a picture, and bad copies.

These are still wrong, or nobody knows : Frantic Harmony and two test programs (they want an ARM), H.E.R.O. `[o1]`, James Bond `[hMF6]`, Jumper Colortest3, Mega Italian Twins Mis 5, Moon Patrol (Shock Vision) `[!]` (stripes in MAME), Title Match (PAL) `[a2]`, SwArcade12-22-83, Death Derby v0005, Oh No! (Version 2) and Ixion 1944a.

## 7800 games

1674 files. 1542 gave two different pictures, 59 the same one twice, 65 were blank and 8 stopped. **Claude looked at the pictures of all of them**, and nearly all are in play. 47 files whose headers are wrong are now put right by the program.

These don't show what they should. All of them were the same in MAME, or are bad copies :

- Battlezone (2016), A Warm Welcome, Atarexp, Double Dragon (Graphics Demo), and the Diagnostic cartridges after their first picture.
- Pac-Man's YM Sound Test, which needs a chip that isn't here.
- Alien Brigade `[b1]`, Double Dragon `[b1]`, Klax `[a1]`, Pit Fighter `[a1]` and "Alt 1", Rezolve `[a]` and 20150503, F-18 `[b1]`.

**The console's own ROMs** : America's shows Atari's logo and then starts Asteroids, Food Fight and a game with no signature. Europe's starts a PAL game. Both of the 16K ones play their own Asteroids with no cartridge.

## What is plugged in

By a script, not by hand :

| | |
| --- | --- |
| Paddles | Kaboom!, Breakout |
| Keypads | Star Raiders, Brain Games |
| Driving controller | Indy 500 |
| Trackball | Missile Command and Centipede, in their trackball versions |
| Light gun | Crossbow, Barnyard Blaster and Shooting Arcade hit within about 10 dots (of 320) of the cross. Both Sentinels and Meltdown run with it |

Its owner then tried it by hand on the board, and passed it.

## Sound

The pitch, length and volume of the TIA's sounds, and the POKEY's pitch, are compared with sums by the tests. **Nobody has listened to it.**

## Speed

On the PC, about 170 times real speed for Food Fight, and 90 for Pitfall!.

## The Windows version

It builds, and under Wine it drew the same pictures of Food Fight and Pitfall! as the Linux one, to the pixel.
