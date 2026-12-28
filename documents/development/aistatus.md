# Where it has got to

For whoever picks this up. Read it first, then `plans.md`.

**It works on the PC, and compiles for the board, where it has never been run.** `../validation.md` has what became of 18,405 files of games.

## The rules

- `/aux/systems/common/reference.md` is how everything is done here.
- **The board isn't yours.** The owner has to say, each time.
- **No games are in the repository, nor pictures of them.** The owner's are for testing only, in `disks/`, which git ignores.
- MAME and other emulators may be run to compare with. Their source isn't copied.

## The first time on the board

- `control.py cores` says how busy each core is. The processor's core is in the program three times (27K of fast memory each at most), for the 2600, its watched boards, and the 7800. If it is slow, look first at `tia.c`, which draws up to where the beam is at each write.
- The sound has a task of its own on the board, and none on the PC. A fault in the queue between them only shows on the board.

## Things that would catch you out

- `../components/atari.md` has the machines' own.
- A wrong `.a78` header is put right by `_Mend()` in `atari_cartridge.c`, so a header that you change by hand may be ignored.
- What a 2600 file needs is guessed in `vcs_known.c`, from its name, then its program. A new guess can break other files : run the owner's again, and compare the pictures with those from before (`disks/pics` on the owner's PC, if it is still there).
- Cutting a file whose two halves are the same breaks Acid Drop. Only 4K repeated is cut.
- `-press` : `t` is select and `s` is reset.
