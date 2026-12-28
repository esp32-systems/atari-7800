# The tests

`python3 source/tests/atari7800/run.py` needs `build/atari7800`, and nothing else. It takes 45 seconds, and GitHub runs it too. Its programs are in it, and `assembler.py` makes cartridges of them. It checks :

- The processor : flags, decimal mode, undocumented opcodes. The RIOT's timer.
- The 2600's picture : where things are, HMOVE, copies, sizes, priorities, collisions, the ball. Lines, and NTSC or PAL.
- The TIA's sound : each kind of noise, its pitch and volume. The POKEY's pitch.
- The boards of both machines : that each bank goes where it should.
- MARIA : its modes, holes, interrupts, colours, and the time that it takes from the processor.
- Everything that can be plugged in, and the switches.
- Files : `.zip`, headers, wrong headers, PAL by name, and rubbish.
- `control.py`.

With a directory, it then runs each cartridge there, and checks that it draws something.

`source/components/cpu6502/test` tries the processor with SingleStepTests, which `fetch6502.py` downloads. Do it if the processor changes.

## Trying a game

```
build/atari7800 -headless -speed 0 -frames 700 -norom -load game.a26 -press "60:s 70:- 100:a 110:-" -screenshot 1.ppm -report
```

`-press` is a frame and what is held from then : `s` reset, `t` select, `a` the button, `-` nothing, and `@160,120` points the gun. `-report` says which board was found, and how many lines there are.

## Comparing with MAME

MAME runs them with `a2600 -cart` and `a7800 -cart`. A Lua script can press the same buttons and take a picture. The colours differ a little, and so may the frame.

- MAME keeps its last picture when a 2600 program stops making VSYNC. Ours goes black, or rolls, as a television would.
- Both may be wrong. MAME's light gun wasn't used : the windows of light here were found with the games themselves.
