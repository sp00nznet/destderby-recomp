# Destruction Derby — Static Recompilation

Static recompilation of **Destruction Derby** (Reflections / Psygnosis, 1995, DOS CD) to a native Windows
program. The game is one 32-bit Watcom program for DOS/4GW, `DD.EXE`; it is lifted to C and built into a
host of its own. No emulator, no DOSBox.

Built on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain: its LE front end lifts the
program, and its DOS/4GW host (`runtime/dos32`) answers DOS, DPMI, the VGA, the timer, the keyboard, the
Miles Sound System and the CD. The lift driver and the host come from the
[Micro Machines 2](https://github.com/sp00nznet/mm2-recomp) and Mass Destruction recomps.

![The Bowl](docs/screenshots/bowl.png)

## What it adds

- **A window of its own**, with pcrecomp's presenter: F11 or Alt+Enter is fullscreen, F12 goes through the
  scalings (sharp, smooth, CRT, nearest, integer), F9 is vivid color, F10 the settings menu. The picture
  keeps its 4:3 shape, and what you choose is saved in `derby.ini`.
- **An Xbox pad**: RT accelerates, LT or X brakes, the left stick or the d-pad steers, A chooses, B goes back,
  Start pauses. `controller.ini` beside the program changes the buttons.
- `--classic` starts with plain pixels and natural color, whatever the settings say.

The window and the pad are pcrecomp's and are not tested with this game yet. The race itself is untouched:
the same 320x200 picture, rules and speed.

## Getting Started

You need **your own copy** of *Destruction Derby* for DOS, as an image of the whole CD: a `.cue` with its
`.bin` files. The music is on the disc's audio tracks, and the game checks that the CD has all twenty, so
an `.iso` or a copy of the files does not start. Nothing from the game is in this repository or downloaded
for you; everything is built on your machine from your copy.

### The setup script

Tested from a clean clone on a Windows test VM that had Python, Git and the Build Tools: about three and a
half minutes. It needs a pcrecomp with `mss_set_sample_file` (after 23 December 2026), and says so if yours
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

**A** accelerates, **Z** brakes and reverses, the **left** and **right** arrows steer. In the menus the
arrows and Enter; Esc goes back, and pauses a race. Esc on the main menu leaves the game. The
game's Options, Controls page changes the keys.

## Status

**Playable:** driven by script, a whole twelve-lap race and a whole Destruction Derby in the Bowl run to
their ends, with damage, sound and the disc's music. Nobody has played it by hand yet.

| Stage | State |
|---|---|
| Lift | 5,518 functions, 0 errors |
| Menus, options | ✅ |
| Wreckin' Racing on the Speedway, 12 laps | ✅ at 23.33 pictures a second, the game's own rate |
| The Bowl, to the wreck | ✅ |
| Replays | ✅ |
| Effects and the CD's music | play; measured, not listened to |
| Linked play | not tried |
| Linux, macOS | not yet |

The full table is [docs/STATUS.md](docs/STATUS.md).

## Screenshots

Real output of the recompiled program, saved from the game's own framebuffer:

| | |
|---|---|
| ![Main menu](docs/screenshots/main-menu.png) | ![The start of a race](docs/screenshots/race.png) |
| ![Crashing in the Bowl](docs/screenshots/bowl-crash.png) | ![Nearly wrecked](docs/screenshots/bowl-smoke.png) |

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
