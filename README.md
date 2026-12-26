# Destruction Derby — Static Recompilation

Static recompilation of **Destruction Derby** (Reflections / Psygnosis, 1995, DOS CD) to a native Windows
program. The game is one 32-bit Watcom program for DOS/4GW, `DD.EXE`; it is lifted to C and built into a
host of its own. No emulator, no DOSBox.

Built on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain: its LE front end lifts the
program, and its DOS/4GW host (`runtime/dos32`) answers DOS, DPMI, the VGA, the timer, the keyboard, the
Miles Sound System and the CD. The lift driver and the host come from the
[Micro Machines 2](https://github.com/sp00nznet/mm2-recomp) recomp.

![The Bowl](docs/screenshots/bowl.png)

## What it adds

The race itself is untouched: the same cars, rules and speed. Out of the box you get the game's own picture,
scaled cleanly; the rest are settings in the F10 menu, saved in `derby.ini`.

- **Drawn at 2, 3 or 4 times the size** ("Drawn at"): the game's own shapes and textures, drawn again with
  up to 1280x800 pixels instead of 320x200. The lettering, the damage panel and the title pictures are flat
  pictures and stay as they were.
- **Widescreen**: 16:9, with more of the track on both sides, nothing stretched.
- **Smooth motion**: 70 pictures a second instead of 23. The two between each of the game's steps are drawn
  the way the game itself places the cars between steps; the simulation is the same, checked car by car.
  Replays stay at 23.
- **A window of its own**, with pcrecomp's presenter: F11 or Alt+Enter is fullscreen, F12 goes through the
  scalings (sharp, smooth, CRT, nearest, integer), F9 is vivid color.
- **An Xbox pad**: RT accelerates, LT or X brakes, the left stick or the d-pad steers, Y is the view
  from inside the car, A or Start chooses in the menus and pauses a race. `controller.ini` beside the program
  changes the buttons.
- `--classic` starts the game as it was: 320x200, 23 pictures a second, plain pixels, natural color, whatever
  the settings say.

![The same moment: the game as it was, and wide at 1280x800](docs/screenshots/wide.png)

## Getting Started

You need **your own copy** of *Destruction Derby* for DOS, as an image of the whole CD: a `.cue` with its
`.bin` files. The music is on the disc's audio tracks, and the game checks that the CD has all twenty, so
an `.iso` or a copy of the files does not start. Nothing from the game is in this repository or downloaded
for you; everything is built on your machine from your copy.

### The setup script

Tested from a clean clone on a Windows test VM that had Python, Git and the Build Tools: about three and a
half minutes. It needs a pcrecomp with `mss_set_sample_file` (#354, 24 December 2026), and says so if yours
is older.

1. Download this repository and unzip it somewhere with 1.5 GB free.
2. Windows: double-click **`Setup.cmd`** and give it the `.cue`. Linux and macOS: not yet.
3. Play with the **`Destruction Derby`** shortcut in that folder.

### Building by hand

1. Install Python 3.10+ with `pefile` and `capstone`, Visual Studio 2022 with clang-cl, CMake and
   Ninja.
2. Put [pcrecomp](https://github.com/sp00nznet/pcrecomp) beside this folder (or name it with
   `PCRECOMP`).
3. Lay the game out, lift and build:

   ```
   py -3 tools\unpack.py "Destruction Derby.cue" game
   py -3 run_lift.py
   build.cmd
   ```

4. Play: `build\derby.exe`. The first run copies the game to `data\` and plays there, so your copy is
   never written to.

### Keys

**A** accelerates, **Z** brakes and reverses, the **left** and **right** arrows steer, **F2** is the view from
inside the car. In the menus the arrows and Enter; the game has no key to go back a menu. Enter or Esc pauses
a race. Esc on the main menu leaves the game. The game's Options, Controls page changes the keys.

## Status

**Playable:** driven by script on every track, in every kind of race for one player, with damage, sound and
the disc's music. Nobody has played it by hand or listened to it yet: every result below was got by
script, on our test machines.

| Stage | State |
|---|---|
| Lift | 5,518 functions, 0 errors |
| Menus, options | ✅ |
| Wreckin' Racing on the five tracks | ✅ 23.33 steps a second, the game's own rate; whole races on the Speedway and in City Heat |
| The Bowl, to the wreck | ✅ |
| Time Trials, Stock Car racing, the Duel | ✅ |
| The Stock Car championship | ✅ the first race, its league table and into the second |
| Replays | ✅ |
| 1280x800, widescreen, smooth motion | ✅ the same race, checked car by car |
| The window and the pad | ✅ on a test VM's desktop, with a stand-in for the pad |
| Effects and the CD's music | play; measured, not listened to |
| Linked play | not tried |
| Linux, macOS | not yet |

The full table is [docs/STATUS.md](docs/STATUS.md).

## Screenshots

Real output of the recompiled program, saved from its own frames. City Heat, Ocean Drive, Crossover and Cactus
Creek are wide and at 3 or 4 times the size; the rest is the game as it was:

| | |
|---|---|
| ![Main menu](docs/screenshots/main-menu.png) | ![The start of a race](docs/screenshots/race.png) |
| ![Crashing in the Bowl](docs/screenshots/bowl-crash.png) | ![Nearly wrecked](docs/screenshots/bowl-smoke.png) |
| ![City Heat](docs/screenshots/city-heat.png) | ![Ocean Drive](docs/screenshots/ocean-drive.png) |
| ![Crossover](docs/screenshots/crossover.png) | ![Cactus Creek](docs/screenshots/cactus-creek.png) |
| ![Time Trials](docs/screenshots/time-trials.png) | |

## Documentation

- [docs/STATUS.md](docs/STATUS.md): what works, and what nobody has tried
- [docs/bringup.md](docs/bringup.md): the disc, the program, and every wall so far and its fix
- [docs/testing.md](docs/testing.md): headless runs, the mailbox, the test player
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md)

## Contributors

See **[CONTRIBUTORS.md](CONTRIBUTORS.md)** for who did what. Thank you, all of you.

## License

MIT for this repository's own code ([LICENSE](LICENSE)). Destruction Derby is © Reflections Interactive and
Psygnosis; none of its files, and nothing generated from them, is in this repository
([NOTICE.md](NOTICE.md)).
