# Testing: headless runs, the mailbox, screenshots

Never run the original program. Runs are headless (no window) and make no sound; screenshots are the
game's own framebuffer, taken as it finishes a picture.

```
build\derby.exe --headless --watchdog 60 --seconds 40 --keys "5:esc,7:esc,11:enter,19:bot follow" --shot 30 race.bmp
```

| Flag | |
|---|---|
| `--game DIR` | your copy, as `tools/unpack.py` lays it out (default `game`) |
| `--data DIR` | the folder the game runs in, seen as `C:\` (default `data`; the game is copied into its `GAMES\DERBY` on the first run) |
| `--cd DIR` | the disc's files, seen as `D:\` (default `game\cd`) |
| `--headless`, `--seconds S`, `--watchdog S` | no window; end after S seconds of guest time; end S real seconds after the start, whatever happens |
| `--shot S FILE`, `--keys "S:what,..."` | save the screen; at S seconds press a key or do any line of the mailbox |
| `--mailbox FILE` | read commands from FILE as they arrive |
| `--scale MODE`, `--look natural\|vivid`, `--fullscreen`, `--windowed`, `--gdi`, `--no-pad` | the window (pcrecomp's presenter) |
| `--classic` | plain pixels, natural color, 320x200, no widescreen, no smooth motion, whatever the ini says |
| `--hires 1..4`, `--wide`, `--smooth` | the picture's settings, as in the F10 menu |
| `--check` | draw the second picture at the game's own size to compare the two; `fps` prints how far they differ, and `--shot` saves both |
| `--record FILE`, `--replay FILE` | keep a race's controls, step by step; play them into another run |
| `--states FILE` | the table of cars, whole, every hundred steps, and its checksum in the log |
| `--mute`, `--wav FILE` | no sound device (`PCRECOMP_MUTE=1` too); the mix into a WAV |

## The mailbox

The file is taken and deleted as it is read, so write it elsewhere and rename it in place, and wait until
it is gone before the next. Lines: a key (`enter`, `esc`, `up`), `key+S` to hold it S seconds, `+key` and
`-key` to hold and let go, `shot PATH`, `burst N DT PREFIX`, `peek ADDR N` (guest dwords), `poke ADDR V`,
`dump FILE`, `where`, `vga`, `ptest DIR` (headless: the picture now, drawn at every scaling), `fps`,
`quit`, and the test player:

- `bot follow` drives round the track in the trail of the leading car
- `bot again` drives round the trail an earlier race left (Time Trials has no other car to follow)
- `bot hunt` drives at the nearest car, again and again: the Bowl
- `bot off`

`when ADDR V` holds the script's clock until the word at ADDR is V, and `until KEY ADDR V` presses KEY until it
is: the sure way through a menu. `hires N`, `wide 0|1` and `smooth 0|1` change the picture, and `trace N`
prints where the next N pictures were drawn from.

The test player uses the game's own keys, and prints every second where the car is, its place and its six damage words.

`fps` prints the pictures and simulation steps a second since the last `fps`, the work a picture
takes and the longest wait for a step. A race should have 23.33 steps a second, and as many pictures, or 70
with smooth motion.

The script's clock leaves out any hold-up of half a second or more (a slow disk) and logs it; `fps` measures
by the real clock.

## The route

| Screen | Do |
|---|---|
| Psygnosis, Reflections, title | `esc` at 5 s and at 7 s |
| Main menu | the cursor starts on GO!; `enter` starts a Wreckin' Racing practice on the Speedway. `esc` here leaves the game |
| The Bowl | `up`, `enter`, `down`, `down`, `enter` (Destruction Derby), `enter` (Race Practice), then `down` to GO!, `enter`. Leave 3 seconds or more between keys: the buttons fly in, and a key pressed meanwhile is lost |
| Another track | `up`, `left`, `enter`, `right` for each track (Speedway, Crossover, Ocean Drive, Cactus Creek, City Heat), `enter`, then `down` to GO! |
| Any of the main menu's buttons | the word at 972B18: 4 GO!, 2 the race, 1 the track. In a list, 972B14 counts from 0 |
| In a race | A accelerates, Z brakes; `esc` pauses, with Continue and Exit |

## The same race

Record a drive, then play it again with other settings; the checksums must be the same:

```
build\derby.exe --headless --seconds 75 --states a.bin --record drive.rec --keys "5:esc,7:esc,13:when 972B18 4,14:enter,23:bot follow"
build\derby.exe --headless --seconds 75 --states b.bin --replay drive.rec --hires 4 --wide --smooth --keys "5:esc,7:esc,13:when 972B18 4,14:enter"
```

With any of the three the game's random numbers start over at every step and one picture is drawn a step,
so that a hold-up in one run does not change the other.
