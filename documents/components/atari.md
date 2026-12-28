# The machines, and their cartridges

| | |
| --- | --- |
| `atari_machine.c` | Which of the two it is, whose televisions, frames, and power |
| `atari_run.c` | Frames at the right speed, in step with the display if it can be |
| `atari_cartridge.c` | Files, and which machine one is for |
| `atari_video.c` | The queue of lines to core 1, and drawing them |
| `atari_sound.c` | The queue of writes to the sound chips |
| `atari_pads.c` | Everything that can be plugged in |
| `vcs_machine.c` `vcs_watched.c` | The 2600. The second is for boards that must see every cycle |
| `vcs_banks.c` `vcs_known.c` | Its boards, and guessing which one a file had |
| `pro_machine.c` `pro_banks.c` | The 7800, and its boards |

`VCS` is what the 2600 was first called, and `PRO` is for the 7800, the ProSystem.

## A new board for the 2600

It is a row in `vcsBoards[]` in `vcs_banks.c` :

```
{ "F8",false,start,read,write,low,watch },
```

`vcsRead[]` and `vcsWrite[]` point to each 256 bytes. A page that has something hot in it is `NULL`, and comes to `read` or `write`. `low` sees writes and reads below the cartridge, for boards such as 3F. A board with `watch` sees every cycle, which is slower : FE and AR only. Then say what it looks like in `_Guess()` in `vcs_known.c`, and add a row to `BOARDS` in `source/tests/atari7800/run.py`.

## Time

**A 2600 has no frames.** Its programs make them, by turning VSYNC on. A frame ends then, or after 380 lines if it never comes. Before a game starts it is run for a few frames, without sound or picture, to count its lines : over 285 or so is PAL.

**A 7800's line is 454 clocks** of 7.16MHz. A cycle is 4 of them, and 6 when the TIA or the RIOT is used. MARIA stops the processor in each line while it reads what is in the next one.

## Things that need care

- **WSYNC written in the last cycle of a line** ends that line, not the next.
- **HMOVE late in a line** goes on moving things. Cosmic Ark's stars are made so.
- **MARIA's last line fetches no zone.** If it did, what is in memory after the list would interrupt, and Kung-Fu Master stops.
- **Nothing is at `$2800` to `$3FFF` in a 7800**, though it is often said that the RAM is there again. Robbo writes there.
- **MARIA can see page 0 and page 1**, and some games keep their lists there.
