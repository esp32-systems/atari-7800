# The chips

None of them knows about the machine. Time is in clocks that the machine chooses : a 2600's are the TIA's, 228 in a line, and a 7800's are twice as fast.

## `cpu6502`

A 6502 with decimal mode and all the undocumented opcodes. `c65_execute.h` is the core, and is included by the machine that uses it, with macros for memory. It is here three times : a 2600's, a 2600's with a cartridge that watches the bus, and a 7800's. Every cycle reads or writes something, in the right order, even those whose value isn't used, as a register or a bank may see them.

`C65_DMA` is how it is stopped : at a time in `c65.dmaAt`. The 2600's WSYNC and MARIA both use it. Interrupts are times too.

Its `test` directory runs SingleStepTests. `debugger` is its debugger. The machine gives it `DBGSetMachine()` : how to read memory, seven lines of its own, and reset.

## `tia`

`tia.c` is the picture. It does nothing until something needs it, and then does it all up to that time. Each of the five moving objects is a counter that goes round in 160 clocks, as in a real one, and how far its drawing has got. An object is only brought up to date when something that matters to it is written, or at the end of a line. So a line in which nothing changes costs very little, and what a program does in the middle of one is right to the clock.

Each object's pixels are a mask of 160 bits, so collisions are an "and". The colours are put on later, by the board's other core.

`tia_sound.c` is the two voices, by their shift registers. `tia_palette.c` works out the colours, MARIA's too.

## `maria`

`MARBuild()` does a line's DMA : it goes through the zone's objects, puts them in a buffer of cells, and says how long it took. `MARStartLine()` shows the one that was made in the line before, as the chip does. The six modes are only in how cells become pixels.

## `riot6532`

The ports and the timer. The timer is worked out from the time that it was set.

## `pokey`

From `atari-8-bit`. Only the sound and the random number are used here.
