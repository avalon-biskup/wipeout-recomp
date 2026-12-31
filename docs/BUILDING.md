# Building and inner workings

For people who build or change the project. To play, see the [README](../README.md). Paths are from the top folder of the project.

One launcher for Wipeout (DOS, 1995) and Wipeout 2097 / Wipeout XL (Windows, 1997: one game, sold under two names).
The first game is described from here on; the others are in `xl/`, see "Wipeout 2097 and XL".

Translates `WIPEGAME.EXE` and the intro player `MOVIE.EXE` (32-bit Watcom/DOS4GW) to C and compiles it natively against a small SDL3 runtime.
No x86 emulator is involved. You need your own disc image, `WipeO.bin` and `WipeO.cue`, in `CD/` or in the folder that `DISC=/path` names in `local.sh`.
`app.sh`, `win.sh` and `linux.sh` also build the other games, from the discs that `DISC_2097` and `DISC_XL` name there (a Redump `.zip`, the `.bin` of track 1, or an `.iso`).

    ./build.sh     # extract + recompile + build
    ./play.sh      # run   (-v for a log)
    ./editor.sh   # build Wipeout Track Editor.app beside it (macOS 15 or later)
    ./app.sh       # build Wipeout.app: the launcher and the games, without the games' files

Finished builds go to `RECOMP` (macOS; the track editor to `RECOMP/Wipeout`), `RECOMP_LINUX` and `RECOMP_WINDOWS` in `~/Library/Caches/wipeout-recomp`.
To choose another place, put `BUILDS=/path/to/RECOMP` in a file named `local.sh` here (not in git), or set `WIPEOUT_OUT=dir` for one build.
The app keeps its saves in `~/Library/Application Support/Wipeout`.

Everything made by a build (game files from the disc, generated C, objects) goes to `~/Library/Caches/wipeout-recomp`
(`WIPEOUT_WORK=dir` to change), not here. It can be deleted at any time; the next build makes it again.
Unchanged steps are skipped. `tools/common.sh` holds what the scripts share, `CMakeLists.txt` the compiler options for all three systems.

## Mac launcher
`Wipeout.app` opens a launcher (SwiftUI, `launcher/`): the game, window or full screen, picture shape and window size, intro film, enhanced or original 3D, MetalFX, 60 or 30 frames a second, and the controller to play with (any, one model, or none). It comes back after the game.
- The first time it asks for your copy of the game: the CD image (`.cue` with its `.bin`, one file or one for each track), the eXoDOS `.zip` (`.7z` and `.rar` work too), or the folder where the game is installed. Choose it or drop it on the window; File > Choose Game Data changes it.
- It looks for the CD image in there and copies it to `~/Library/Application Support/Wipeout` (`CD/`, and the disc's files in `extracted/`, about 550 MB). The game checks for its original CD at startup, music tracks included, so an `.iso` or the game's files alone are refused, and so is any other version of the game. 2097 and XL accept those too, without music.
- All the PC discs that Redump lists were tried: Wipeout (Europe, Alt, Alt 2, USA), 2097 (Europe, Alt, Alt 2, Alt 3) and XL (USA, Alt). "Wip3out (Press CD)" has no game on it, and the ATI 3D Rage edition of Wipeout is another program: the launcher refuses both and says why.
- 2097 and XL are one entry, which starts the program of the copy you added (the last one, if you added both). Each keeps its own saves.
- "Buttons…" beside the controller chooses what each button does in a race, for the first game and for 2097 / XL separately (`Buttons.swift`). A button that already had an action changes places. Steering and the menus stay as they are.
- It starts `Contents/MacOS/engine` with `--ratio`, `--metalfx`, `--controller`, `--buttons thrust=a,fire=x+b,...` (SDL's button names, read by `runtime/padmap.h`), `--window WxH` or `--fullscreen`, `--intro` or `--no-intro`, and `WIPEOUT_30` or `WIPEOUT_CLASSIC` in the environment. The log is `~/Library/Logs/Wipeout/game.log`.
- `tests/launcher.sh APP OUT` checks it unseen: wrong and right copies, settings, and a race started through it.

## Windows and Linux launcher
`launcher-pc/` (C++, SDL3) is one program for both, with the Mac launcher's look, choices and rules; "Double resolution" stands for MetalFX. A change to `launcher/GameData.swift` belongs in `gamedata.cpp` too.
- `buttons.h` holds the button map's rules, as `launcher/Buttons.swift` does. `gamedata.cpp` finds and copies the CD image (zips with `miniz/`, MIT; `.7z` and `.rar` must be unpacked first), `game.h` settings and starting the engine, `draw.h` draws everything (Roboto, OFL), `main.cpp` the window: mouse, keyboard, gamepad, files dropped on it. A desktop without a file dialog gets a built-in one.
- Windows keeps `save/`, `CD/`, `extracted/` and `wipeout.log` in the program's own folder; the game is `engine.exe` there. Linux keeps them in `~/.local/share/Wipeout`, with `game.log`. Settings are in `save/launcher.ini`.
- `tests/launcher-pc.sh linux|windows OUT` does the Mac test's checks (Windows through CrossOver).

## RecompLauncher
`recomplauncher.json` lets RecompLauncher set the games up, show their settings and start them; it is in every package that `app.sh`, `win.sh` and `linux.sh` make. Guide: `docs/DEVELOPERS.md` of elripalda/RecompLauncher. There is no self-update to turn off.
- The launcher does its work without a window (`launcher/Headless.swift`, `launcher-pc/headless.h`): `--prepare --wipeout=COPY --wipeout2097=COPY` copies the games and prints `progress` and `wrong-input` lines, `--play=wipeout` or `--play=wipeout2097` starts one. On Mac and Linux the engine then takes its place.
- `RECOMPLAUNCHER_DATA`, or `--data=DIR`, puts everything in one folder: copies, saves, settings (`save/launcher.ini`, on a Mac too) and `logs/game.log`. `setup.txt` there says which copy each game came from.
- A setting that is added or renamed in the launchers belongs in `recomplauncher.json` too. Keep the ids of its two games: players' saves follow them.
- `./release.sh 1.2.0` puts the finished builds under the names a GitHub release needs, in `release/` of the work folder. It publishes nothing. The track editor stays out of releases: it holds the game's files and disc image.

Without the launcher (`play.sh`, or the engine started by itself), a launch screen asks for the ratio: 4:3 (original), 16:9 or 16:10 (arrows + Enter, 1-3, mouse or gamepad).
The same screen switches MetalFX upscaling on or off (up/down, M, click, or gamepad Y); both choices are remembered.
`./play.sh --ratio 16:9 --metalfx on` skips it. The original intro then plays (Enter, Space, Esc, or gamepad A/Start skips it);
`--no-intro` goes straight to the game.

## Controls (game defaults; rebind keys in Options, controller buttons in the launcher)
| Action | Keyboard | Gamepad |
|---|---|---|
| Steer / pitch | arrows | d-pad / left stick |
| Thrust | Shift (or Ctrl) | A / cross |
| Fire | Alt | X / B |
| Airbrakes | Z, X | shoulders / triggers |
| View | Tab | Y |
| Pause | P | Start |
| Select / back | Enter / Esc | A or Start / Back |
| View size | F1-F3 | |
| Fullscreen | Cmd+Enter | |

In 2097 and XL, X fires and B drops the weapon.
Shift is sent to the game as Ctrl because macOS reserves Ctrl+arrows.

## Wipeout 2097 and XL
`xl/` translates their Windows programs (`D3D.EXE`) and runs them on a small stand-in for Windows, DirectDraw and Direct3D, drawn with OpenGL 3.2.
- `tools/program.py` takes the program out of a disc, `tools/analyze.py` finds its functions, `tools/recomp.py` writes the C, `tools/look.py` disassembles for reading. `games/NAME.h` and `NAME.patches` hold what differs between the games.
- `runtime/`: `main.c` options and memory, `kernel.c` Windows and files, `ddraw.c` DirectDraw and Direct3D, `ati.c` all that only the ATI edition uses, `gl.c` drawing, `video.c` window, keys and pictures, `pad.c` controllers, `sound.c` effects and CD music, `movie.c` films (MPEG sound by `minimp3/`, CC0).
- Each game keeps `game/` and `save/` in `2097/` or `xl/` of the launcher's data folder.
- `--root DIR --save DIR` say where; `--ratio`, `--scale N`, `--sharp`, `--light PERCENT`, `--controller ID`, `--buttons MAP`, `--window WxH`, `--fullscreen`, `--no-intro`; `--script FILE` replays `<ms> key NAME [ms]`, `pad ...`, `shot FILE`, `quit`; `-v` logs, `-v -v` logs every call.
- Races and menus show 30 pictures a second: the game moves by 1/30 s or more with each one, so more pictures make it run too fast (`game.c`, `FN_STEP`).
- The films of both PC discs have no sound. The disc's first music track is played with them (`sound_film_music`), which the original did not do.
- `ati.c`, `games/ati.*` and `GAME_ATI` are for the ATI 3D Rage edition of the first game. It runs, but no script builds it and the launcher does not take it.

## Track editor
`Wipeout Track Editor.app` reshapes the original circuits or builds new ones, as `.wipetrack` documents (JSON). Originals are never changed.
- 3D view: fly (W A S D, Q E, drag to look, Shift for speed, or a gamepad) or ride the lap at ship height. Map: drag points, double-click the road to add one. Strip below: heights.
- The panel sets height, width, tilt, boost and weapon pads, the start line, and lists problems. Test Drive starts the game on the track; Esc ends it.
- Test drives use the CD image that Wipeout's launcher copied: choose your copy of the game there first.
- Limits found by racing: 775 sections at most (777 ran, 790 hung while loading), and at least one section flagged as a jump, which the editor adds.
- New circuits have one road: no forks or real jumps yet. Scenery is taken from the chosen style and bends along with the road, twice around on long circuits; bare stretches of the original (bridges, big drops) are skipped, and objects that would stand on the road are left out.
- `tracks/Spa-Francorchamps.wipetrack`: the real circuit at about 170 game units per metre, true heights. Road line from the TUM racetrack database (LGPL) placed on the map with bacinger/f1-circuits (MIT), heights from the Walloon laser survey 2021-2022 (SPW).

`editor/`: `GameData.swift` the game's file formats, `TrackModel.swift` document, track generator and checks, `Renderer.swift` Metal, `View3D.swift`, `MapView.swift`, `Editor.swift` and `App.swift` the interface,
`TestDrive.swift` starts the engine, `SelfTest.swift` runs at every build (`--selftest export DIR FILE` writes the game files of a track and prints its slot).

### Windows and Linux
`./win.sh editor` makes `Wipeout Track Editor for Windows.zip`, `./linux.sh editor` makes `Wipeout_Track_Editor-x86_64.AppImage`. Both hold the engine, the game files and the disc image, so a test drive needs nothing else.
It is a second program, in `editor-pc/` (C++, SDL3, OpenGL 3.2, Dear ImGui 1.92.9b in `editor-pc/imgui`), with the Mac editor's rules, checks and documents: `gamedata.cpp` file formats, `track.cpp` document, generator and checks,
`render.cpp` 3D, `document.cpp` editing and undo, `main.cpp` interface, `drive.cpp` test drive, `selftest.cpp`. A change to `GameData.swift` or `TrackModel.swift` belongs in `gamedata.cpp` or `track.cpp` too:
both editors must write the same files. To check, run `--selftest export DIR FILE` with each and compare (57 tracks were identical to the byte); `-ffp-contract=off` is part of that.
Differences: Ctrl-drag for height (Option-drag on the Mac), saving is by hand, File > Open Example has the tracks of `tracks/`. Test drives save in `save/` beside the program on Windows and in `~/.local/share/Wipeout Track Editor/drive` on Linux.
`--script FILE` replays input for tests (commands listed in `main.cpp`); `TRACKEDITOR_RES`, `TRACKEDITOR_ENGINE` and `TRACKEDITOR_SCALE` set the resource folder, engine and interface scale. It also builds on a Mac (`cmake -S editor-pc`), for quick tests.

The engine options it uses: `--track DIR` takes track files from DIR instead of the disc's, `--drive TRACK[,PILOT[,TYPE]]` skips the menus (track 1-14, pilot 0-7, type 1 championship, 2 single race, 3 time trial) and quits after the race.

## Modern engine
- Races run at 60 fps (the game's 30 Hz logic is untouched; every other picture is interpolated). Menus keep their original rate.
- The track is drawn about three times further, with more scenery; polygons close to the camera are clipped instead of dropped, and textures are perspective-correct.
- MetalFX: races are rendered at twice the original resolution, then upscaled to the window's real pixels.
- Gamepad rumble: walls, other ships, mines, missile hits, firing, turbo, and a soft hum while the shield is up.
- F1-F3 reduced views use the original renderer.

## How it works
- `tools/le.py` loads the LE image with relocations, rebased by 1 MB so low memory stays free for VGA. `runtime/le.c` does the same when the game starts, from the player's own `WIPEGAME.EXE` and `MOVIE.EXE`: packages hold none of the game's files, which `only_ours` in `tools/common.sh` checks.
- `tools/recomp.py` walks the code from the entry point and every relocated code pointer, and emits one C function
  per guest function (about 1030 functions, 113k instructions). Flags are computed only where they are live.
- `runtime/cpu.h` CPU model; `main.c` dispatch and interrupt delivery (polled at loop back-edges);
  `hw.c` PIC/PIT/keyboard/VGA; `dos.c` INT 21h/DPMI; `sound.c` Sound Blaster Pro + DMA; `cd.c` MSCDEX + CD audio; `video.c` SDL3.
- `MOVIE.EXE` and `WIPEGAME.EXE` are two modules in one binary, run in turn on a freshly reset machine (`run()` in `main.c`).
- Game logic runs in the 30 Hz timer interrupt. Rendering was never throttled, so `hook_flip` paces it to that tick.
- Drive writes (saves) go to `save/`, overlaid on the game files.

- Widescreen (`runtime/wide.c`, patch table in `recomp.py`) widens the framebuffer and clip box, so more of the track is
  visible; nothing is stretched except the menu backdrop. Title and loading pictures keep side bars.
- `gfx.c` native projection and rasteriser, draw distance, in-between frames; `metal.m` MetalFX; `rumble.c` gamepad rumble. `hw.c` paces the frames.

## Debugging
`./play.sh` runs from the work folder: give it full paths for scripts and pictures.
`WIPEOUT_CLASSIC=1` original renderer, `WIPEOUT_30=1` no 60 fps, `WIPEOUT_RUMBLE_LOG=1` prints rumble events, `WIPEOUT_VPAD=2` adds two fake pads (up to 4), which `<ms> pad N down|up BUTTON` in a script presses (N from 0, SDL names: a, start...).
`--script FILE` replays `<ms> down|up KEY`, `<ms> shot out.bmp`, `<ms> peek HEXADDR`, `<ms> trace`, `<ms> pace x` (frame timing), `<ms> mshot out.bmp` (upscaled), `<ms> quit`.
The game ends a race after two minutes without input: tap a key in long scripted races.
`SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy` runs headless; `WIPEOUT_AUDIO_DUMP=f` writes raw s16le 44.1 kHz stereo.

## Linux
`./linux.sh` makes `Wipeout-x86_64.AppImage`: one file for 64-bit Ubuntu 22.04 or newer (or a Linux with glibc 2.35 or newer), SDL3 included, game data not: its launcher asks for it.
It builds in a `linux/amd64` Docker container (`linux/Dockerfile`), so Docker must run; on an Apple silicon Mac: `colima start NAME --vm-type vz --vz-rosetta`.
Saves go to `~/.local/share/Wipeout`. X11, Wayland and sound libraries are the desktop's own, loaded when the game starts.
AppImages do not start under Rosetta until bytes 8-10 of a test copy are zeroed; real PCs are fine.
Global names in `runtime/` must not match system functions: on Linux ours would replace them for every library.

## Windows
`./win.sh` cross-compiles on the Mac (Homebrew `mingw-w64`; SDL3's MinGW files in `win/sdl3`) into `Wipeout for Windows.zip`:
`Wipeout.exe` (the launcher), `engine.exe` and the later games' `engine-NAME.exe`, and `SDL3.dll`, for 64-bit Windows 10 or 11, without the game's files.
MetalFX is Mac-only: there the option is "2x resolution", scaled to the window by SDL.
Windows-only code is in `runtime/win.c`; `runtime/port.h` lists what differs between the two systems.
