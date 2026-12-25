# Status

2026-12-25. Every line marked "works" was seen in the recompiled program's own frames, in headless runs
and in a window on test VMs, played by script. Nobody has played it by hand.

| Stage | State |
|---|---|
| Unpacking the disc | works from a CUE: 95 files, every stream ends on its stored size |
| The game's CD check | passes with the whole image; without the audio tracks the game stops, as it should |
| Lift of `DD.EXE` | 5,518 functions, 0 errors |
| Psygnosis and Reflections screens, title | work |
| Menus: driver, track, race type, save, Options, Controls | work |
| Wreckin' Racing on the Speedway | works: all 12 laps with the game's own keys to "Race over", up to 2nd place, with race points |
| Destruction Derby in the Bowl | works: from GO! to the wreck and the end menu; in another run 36 points in four minutes |
| Damage | works: the six damage counters climb with each crash, the panel goes from green to red, the bodies crumple, parts fly, the car smokes |
| Replay after a race | works, with its trackside cameras |
| Crossover, Ocean Drive, Cactus Creek | start and race; not driven to the end |
| City Heat | works: five laps driven, to the wreck and the end menu |
| Time Trials | works: lap after lap on the Speedway, the best time kept (14.40 s) |
| Stock Car practice, the Duel | work: races of sixteen and of two driven, not to the end |
| The Stock Car championship | works: a driver's name, the first race on the Speedway to its end, the league table and the next race on Crossover. The rest of the season is not driven |
| Pace | 23.33 simulation steps and pictures a second, the game's own rate: 4,200 ticks of its 70 Hz timer in 60.0 s |
| Effects and the CD's music | mixed into a WAV: with the CD track taken out of the mix (it is there at gain 0.99 to 1.01), the effects are what is left, loudest in the crashes. The same drive is as loud with smooth motion as without. Not listened to |
| Pausing, leaving a race, leaving the game | work (Esc on the main menu ends with the game's own exit code, 1) |
| Saving and loading | a replay saved in one run loads and plays in the next; a championship saved after its first race loads in the next run and goes on to Crossover |
| Stalls | none of the program's own seen. The test VM's disk held some runs up for seconds, once for 6 s as a race ended |
| Drawn at 2, 3, 4 times the size | works on all five tracks and in the Bowl, pausing and the replay screen too. A hairline gap between two wall panels was seen once |
| Widescreen | works in the same places; menus and title pictures keep their shape, with black at the sides. The panel stays where it was on the 4:3 picture |
| Smooth motion | works: 70 pictures a second and still 23.33 steps. A replay after a race stays at 23, and so do linked races |
| The same race | a drive of 2,000 steps on the Speedway and one of 6,300 in the Bowl, played back with the settings off and on: every car the same at every hundredth step |
| Work | on the test VM a picture takes about 1.5 ms to draw as it was, and 4 to 8 ms at 1280x800 and wide, with the VM's other work beside it; smooth motion needs it under 14 |
| The window | works on a test VM's desktop: F9, F11, F12, the F10 menu, `derby.ini` read back at the next start, `--classic` over it |
| The pad | works with netlab's stand-in for an Xbox pad: the menus, RT, LT, the stick, Y, pausing; a changed `controller.ini` (Y accelerates) too. Not tried with a real one, nor pulled out in a race |
| Joysticks and the mouse | untested |
| Multi-Player (linked machines) | untested |
| `Setup.cmd` | works from a clean clone on a Windows VM, from the CUE, tools already there, fetching pcrecomp's main itself: three to four minutes; the exe it built raced. Installing the tools and the launcher are untested |
| Linux, macOS | no |
