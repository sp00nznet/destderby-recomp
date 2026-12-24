# Bring-up

## The disc

The US CD for DOS: 9 MB of data on track 1 and nineteen audio tracks, the music. Its `INSTALL.BAT` runs
an installer that follows `DD.FIL`, a list of `mkdir` and `psyunzip` lines, into `C:\GAMES\DERBY`.

The disc's `.ZIP` files are not ZIPs. Each is a run of files: a 17h-byte header (the name in 15 bytes,
zero-ended with rubbish after it, the packed size as a u32, a zero u32) and one PKWARE DCL "implode"
stream, which pcrecomp's `is3extract.py` already decodes. No unpacked size or checksum is stored, so
`tools/unpack.py` checks what there is: every stream ends on exactly its last stored byte, and the
entries end with the file. All 95 files pass. The disc's own `PSYUNZIP.EXE` is never run.

## The CD check

The game asks MSCDEX for the drive's table of contents and wants 20 tracks; without them it stops with
"This game requires the 'Destruction Derby' CD to run". The check is left as it is: pcrecomp's dos32
answers it from the CUE of your own disc, so a whole image passes and an `.iso` or a copy of the files
does not. No manual lookup was met.

## The program

`DD.EXE` (625,281 bytes, SHA-1 `0d3f00a814cffd6efd1ae28cfded7bc72239475d`) is a 32-bit Watcom C program
for DOS/4GW: 394 KB of code at 0x400000 and 5.2 MB of data. It draws in VGA mode 13h at 320x200, and some
title pictures in unchained 320x400. Its sound is the Miles Sound System, AIL 3.

It lifts whole: 5,518 functions, 0 errors, in about ten seconds once the catalog is made.

## The walls

| Wall | Fix |
|---|---|
| Jumps into the middle of unrolled drawing loops | The spans are drawn by long runs of equal steps, entered at a computed one. `run_lift.py` names the seven runs (`UNROLLED`) and every step becomes an entry |
| The program writes its own code | The texture's address, each step's place in a scaled picture and in the ground's rows are patched into the instructions before a span is drawn. The lifter reads those operands from memory (`PATCHED`) |
| The ground's drawer ends where a `ret` was written | It plants a `ret` (C3h) on the step to stop at and puts the old byte back after. Each step checks for it (`PLANTED_RET`) |
| Effects | `AIL_set_sample_file` was missing from pcrecomp's `mss.c`; it is there now |

## The pace

A 70 Hz timer (Miles') puts one simulation step in a queue on every third tick, so the game runs 23.33
steps a second on any machine, and never draws more pictures than steps. Measured on a test VM in a race:
4,200 ticks in 60.0 s, and 23.33 pictures a second.

## The keyboard

The int 9 handler at 0x418CC5 keeps a table of keys at 0x57C8EC, and the game turns the bound ones into a
PlayStation pad's buttons, one word a step: the same input as the console version. In a race the pad's cross
(accelerate) is A and its square (brake, reverse) is Z; the up arrow is only the d-pad's up and moves
nothing. The changeable keys are the bytes at 0x47FE38: left, right, square, cross and three more.

## The cars

The table of cars is at 0x7C1D3C, 13Ch bytes each, the player first: the angle at +04 (4096 a turn), x at
+08, z at +10h, six words of damage from +110h (0 to 4096), and the place at +138h.
