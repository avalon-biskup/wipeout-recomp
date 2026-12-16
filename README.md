# Wipeout (DOS, 1995): static recompilation

Translates `WIPEGAME.EXE` and the intro player `MOVIE.EXE` (32-bit Watcom/DOS4GW) to C and compiles it natively against a small SDL3 runtime.
No x86 emulator is involved. You need your own disc image in `CD/`.

    ./build.sh     # extract + recompile + build
    ./play.sh      # run   (-v for a log)
    ./app.sh       # build /path/to/games/RECOMP/Wipeout.app (WIPEOUT_OUT=dir to change): standalone, game data included, icon from app/logo.webp

The app keeps its saves in `~/Library/Application Support/Wipeout`.

Everything made by a build (game files from the disc, generated C, objects) goes to `~/Library/Caches/wipeout-recomp`
(`WIPEOUT_WORK=dir` to change), not here: this folder syncs. It can be deleted at any time; the next build makes it again.
Unchanged steps are skipped. `tools/common.sh` holds what the scripts share, `CMakeLists.txt` the compiler options for both systems.
Git's own data is in `~/Developer/wipeout.git` for the same reason.

A launch screen asks for the ratio: 4:3 (original), 16:9 or 16:10 (arrows + Enter, 1-3, mouse or gamepad).
The same screen switches MetalFX upscaling on or off (up/down, M, click, or gamepad Y); both choices are remembered.
`./play.sh --ratio 16:9 --metalfx on` skips it. The original intro then plays (Enter, Space, Esc, or gamepad A/Start skips it);
`--no-intro` goes straight to the game.

## Controls (game defaults; rebind in Options)
| Action | Keyboard | Gamepad |
|---|---|---|
| Steer / pitch | arrows | d-pad / left stick |
| Thrust | Shift (or Ctrl) | A / cross |
| Fire | Alt | X / B |
| Airbrakes | Z, X | shoulders / triggers |
| View | Tab | Y |
| Pause | P | |
| Select / back | Enter / Esc | Start / Back |
| View size | F1-F3 | |
| Fullscreen | Cmd+Enter | |

Shift is sent to the game as Ctrl because macOS reserves Ctrl+arrows.

## Modern engine
- Races run at 60 fps (the game's 30 Hz logic is untouched; every other picture is interpolated). Menus keep their original rate.
- The track is drawn about three times further, with more scenery; polygons close to the camera are clipped instead of dropped, and textures are perspective-correct.
- MetalFX: races are rendered at twice the original resolution, then upscaled to the window's real pixels.
- Gamepad rumble: walls, other ships, mines, missile hits, firing, turbo, and a soft hum while the shield is up.
- F1-F3 reduced views use the original renderer.

## How it works
- `tools/le.py` loads the LE image with relocations, rebased by 1 MB so low memory stays free for VGA.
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
`WIPEOUT_CLASSIC=1` original renderer, `WIPEOUT_30=1` no 60 fps, `WIPEOUT_RUMBLE_LOG=1` prints rumble events, `WIPEOUT_VPAD=1` adds a fake pad.
`--script FILE` replays `<ms> down|up KEY`, `<ms> shot out.bmp`, `<ms> peek HEXADDR`, `<ms> trace`, `<ms> pace x` (frame timing), `<ms> mshot out.bmp` (upscaled), `<ms> quit`.
`SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy` runs headless; `WIPEOUT_AUDIO_DUMP=f` writes raw s16le 44.1 kHz stereo.

## Windows
`./win.sh` cross-compiles on the Mac (Homebrew `mingw-w64`; SDL3's MinGW files in `win/sdl3`) into `Wipeout for Windows/` and a zip of it, next to the Mac app:
`Wipeout.exe`, `SDL3.dll` and the game files, for 64-bit Windows 10 or 11. Saves go to `save/` beside the program, the log to `wipeout.log`.
MetalFX is Mac-only: there the launcher's option is "2x resolution", scaled to the window by SDL.
Windows-only code is in `runtime/win.c`; `runtime/port.h` lists what differs between the two systems.
