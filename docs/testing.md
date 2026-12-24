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
| `--classic` | plain pixels and natural color, whatever the ini says |
| `--mute`, `--wav FILE` | no sound device (`PCRECOMP_MUTE=1` too); the mix into a WAV |

## The mailbox

The file is taken and deleted as it is read, so write it elsewhere and rename it in place, and wait until
it is gone before the next. Lines: a key (`enter`, `esc`, `up`), `key+S` to hold it S seconds, `+key` and
`-key` to hold and let go, `shot PATH`, `burst N DT PREFIX`, `peek ADDR N` (guest dwords), `poke ADDR V`,
`dump FILE`, `where`, `vga`, `ptest DIR` (headless: the picture now, drawn at every scaling), `fps`,
`quit`, and the test player:

- `bot follow` drives round the track in the trail of the leading car
- `bot hunt` drives at the nearest car, again and again: the Bowl
- `bot off`

It uses the game's own keys, and prints every second where the car is, its place and its six damage words.

`fps` prints the pictures and simulation steps a second since the last `fps`, the work a picture
takes and the longest wait for a step. A race should have 23.33 steps a second.

The script's clock leaves out any hold-up of half a second or more (a slow disk) and logs it; `fps` measures
by the real clock.

## The route

| Screen | Do |
|---|---|
| Psygnosis, Reflections, title | `esc` at 5 s and at 7 s |
| Main menu | the cursor starts on GO!; `enter` starts a Wreckin' Racing practice on the Speedway. `esc` here leaves the game |
| The Bowl | `up`, `enter`, `down`, `down`, `enter` (Destruction Derby), `enter` (Race Practice), then `down` to GO!, `enter`. Leave 3 seconds or more between keys: the buttons fly in, and a key pressed meanwhile is lost |
| Another track | `up`, `left`, `enter`, `right` for each track, `enter`, then `down` to GO! |
| In a race | A accelerates, Z brakes; `esc` pauses, with Continue and Exit |
