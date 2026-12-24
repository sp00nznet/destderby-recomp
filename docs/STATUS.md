# Status

2026-12-23. Every line marked "works" was seen in the recompiled program's own frames, in headless runs
on a test VM, played by script. Nobody has played it by hand.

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
| Pace | 23.33 simulation steps and pictures a second, the game's own rate: 4,200 ticks of its 70 Hz timer in 60.0 s |
| Effects and the CD's music | mixed into a WAV: with the CD track taken out of the mix (it is there at gain 0.99 to 1.01), the effects are what is left, loudest in the crashes. Not listened to |
| City Heat, Time Trials, the Stock Car championship | can be chosen in the menus (the championship asks for the drivers' names); no race started in them yet |
| Stock Car practice, the Duel | untried |
| Pausing, leaving a race, leaving the game | work (Esc on the main menu ends with the game's own exit code, 1) |
| Saving and loading | a replay saved in one run loads and plays in the next; saved games untried |
| Stalls | none of the program's own seen. The test VM's disk held some runs up for seconds, once for 6 s as a race ended |
| The window, the pad, joysticks and the mouse | untested with this game |
| Multi-Player (linked machines) | untested |
| `Setup.cmd` | works from a clean clone on a Windows VM, from the CUE, tools already there: 209 s; the exe it built raced. Installing the tools, fetching pcrecomp, and the launcher are untested |
| Linux, macOS | no |
