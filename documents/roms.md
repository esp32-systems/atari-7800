# ROMs, and games

**It needs no ROMs.** Games go in `/software/atari-7800` on the SD card. A 7800's own ROM, if you have it, goes in `/systems/roms/atari-7800`. On a PC that can also be `build/roms/atari-7800`, beside the program.

## The 7800's own ROM

A 7800 has a small ROM. It looks at the cartridge, shows Atari's logo, and starts it as a 7800's or a 2600's. If it is there it is used, unless the menu says not. Without it a game starts at once. A 2600 has none. With one of the 16K ones and no cartridge, you can play its Asteroids.

| | Size | SHA-256 |
| --- | --- | --- |
| `7800.u7`, America's | 4K | `7d94551defcd8e7b045a34255654d6d169a683f63062d51dee3eedabf2042db0` |
| `c300558-001a.u7`, an earlier one for America, with a game in it (Asteroids) | 16K | `9a968a7d6ca762721d70e2bac2b23e9dff5b88d5c29aad80dfa6b72457e831d1` |
| `c300558-001b.u7`, Europe's, with a game in it | 16K | `63e1884e27c89d47e968e2c31dd268e17b415be590865739d5b366c76c123c48` |

The sums are of the owner's files. There is nowhere that gives them away with leave to : they are Atari's, and aren't here. If you have a 7800, you can read its chip.

America's ROM checks that a game has Atari's signature, and starts it as a 2600's if it hasn't. Many homebrew games aren't signed. **Those are started again without the ROM.**

## Games

None are here, and none can be. Nearly all are still somebody's, even if they can't be bought. Some new ones, called homebrew, are free, and say so where their authors have put them.

| | |
| --- | --- |
| `.a26` `.bin` | A 2600's. It is only the program : what board it had, and what was plugged in, are worked out |
| `.a78` | A 7800's, with 128 bytes at the start that say what it is |
| `.bin` | A 7800's with no start is known too, if it has a signature's marks |
| `.zip` | With one of those in it. The first is used |

**If a game shows nothing, or rubbish, try another copy of it.** One with `[!]` in its name is usually right, and one with `[b1]` is a bad copy.

**If a game shows nothing, or its colours are wrong**, try another television in the menu. A few `.a78` files for PAL say that they are for NTSC.
