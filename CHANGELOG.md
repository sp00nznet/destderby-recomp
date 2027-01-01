# Changelog

## [Unreleased]

### Fixed
- `build.cmd`, which Setup runs, takes a pcrecomp path with a space in it.

## [0.1.0] - 2026-12-25

- Picture settings in the F10 menu, saved in `derby.ini`: drawn at 2, 3 or 4 times the size, widescreen with
  more of the track, smooth motion at 70 pictures a second. All off to start with; `--classic` turns them off
  whatever the ini says.
- `--record`, `--replay` and `--states`: the same drive with other settings, compared car by car.
- `--check` compares the second picture with the game's own.
- The test player finds its way through the menus by the game's own cursor (`until`, `when`), and drives Time
  Trials (`bot again`). City Heat, Time Trials and Stock Car racing now have scripted runs.
- The pad: Y is the view from inside the car, Start is Enter (it pauses and chooses, and no longer leaves the
  game from the main menu), B is free.
- `fps` counts the whole of the drawing; the first figures left most of it out.
- `tools/unpack.py` lays out the CD (a CUE with its BINs) as the game's own installer would, unpacking its
  PSYUNZIP archives.
- `DD.EXE` lifted whole with 0 errors, its self-patching drawing loops included.
- The host: the installed folder as `C:\GAMES\DERBY`, your copy of the disc as `D:`, Miles' sound, the
  disc's music, pcrecomp's window, headless runs with a mailbox.
- A test player (`bot follow`, `bot hunt`): a race and a Destruction Derby in the Bowl driven by script to
  their ends.
- `Setup.cmd` and the launcher's files.
- What F9, F11, F12 and the F10 menu change in `--classic` is no longer saved over your own settings.
