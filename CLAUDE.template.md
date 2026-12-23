<!-- TEMPLATE. Copy to <new project>/CLAUDE.md, fill in or delete every {{...}}, then delete this comment. -->

# {{Game}} ({{platform}}, {{year}}): static recompilation

Turn the original program into C, then build it as a native macOS (Apple Silicon) game. No emulation of the main CPU.

- **Original files:** `{{folder}}`, read-only. Main program: `{{file}}`, SHA-256 `{{hash}}`
- **Code format:** {{e.g. 32-bit flat x86, DOS/4GW LE | 16-bit real-mode x86 MZ | Win32 PE | 68000 ROM}}
- **Prior work to study:** {{links, or "none"}}
- **Wanted beyond the original:** {{e.g. widescreen, 60 fps, rumble, or "nothing yet"}}

## Commands

Keep these working from the first week; update the list when they change.

    ./build.sh     # extract + recompile + compile
    ./play.sh      # run; -v logs files, interrupts and API calls
    ./app.sh       # build the self-contained Mac app
    {{./test.sh}}  # headless smoke test

Expected layout: `tools/` recompiler and analysis scripts, `runtime/` the native machine or OS replacement,
`gen/` generated C, `NOTES.md` what we know about the game, `README.md` how to play and build.

## Rules

- Never hand-edit `gen/`. Change the recompiler, its patch table, or the runtime.
- Never write to the original files. Saves go to `save/`, or `~/Library/Application Support/{{Game}}` in the app.
- The game data, `gen/`, `build/` and the app all contain copyrighted material: keep them in `.gitignore`, never upload or share them.
- The original mode must stay faithful. Enhancements are options, and 4:3 plays as the original did.
- Use git locally: commit after each step I confirm. Never push.
- Projects live in `/path/to/games/RECOMP_SOURCE/<game>`: keep large outputs (apps, zips, memory dumps) out of it.
- Anything worth reusing (disassembler helpers, test scripts) goes in `tools/`, not in scratch, which gets wiped.
- The project path contains `@` and may contain spaces: quote paths. If the project was moved, delete `build/` (CMake caches absolute paths).

## NOTES.md: keep the map of the game

Long sessions get summarised and lose detail. As soon as something is established, write it in `NOTES.md`:
addresses and what they are, struct layouts, main loop and timing, menu path to gameplay, level numbering, dead ends.
Mark each as *verified* or *guess*. Read it before disassembling anything again.

## Working order

Each step ends with something I can run. Do not start enhancements before step 4 is confirmed by me.

1. **Survey.** Identify the executable format, packer, compiler, overlays, video mode, sound hardware, copy protection and CD use. Report the risks before writing the translator.
2. **Translate.** Get it to compile and reach the first screen.
3. **Boot to gameplay.** Menus, a full level, pause, quit.
4. **Complete.** Sound, music, saves, gamepad, intro and ending. Finish a level, lose one, and reload a save.
5. **Enhance.** One feature at a time, each with a switch.
6. **Package.** Build the app.

## Recompiler

- One C function per original function, working on a CPU struct and a flat guest memory. Compute flags only where something reads them.
- Find code from the entry point, then relocations, jump tables (including sparse ones), and handler tables **stored among code**. Missed tables were the most common early failure.
- An unknown jump target must print its address and its caller, and be fixable by adding a line to `extra_entries.txt`. Never skip it silently.
- Changes to the game live in one table keyed by address, each with a comment. Assert that the original instruction is the one expected, so that a wrong address fails the build:
  - *hook*: native code at a function's entry, or replacing it
  - *patch*: one instruction changed (a screen-width constant, a rule)
- Deliver interrupts by polling at loop back-edges. Code that waits for a tick must be able to see one.
- Check the disassembler against raw bytes when behaviour is odd: Capstone dropped the prefix of `repne movsd`. Never name a script after a Python module (`dis.py`).
- Verify translation against a reference: run the same inputs through an interpreter, or x86 under Rosetta, and compare state.
- **Other platforms differ.** 16-bit x86: segments, far pointers, overlays, self-modifying code. Consoles: the video and sound chips are the hard part; reuse an existing core if its licence allows. Windows: replace the API calls, not the hardware.

## Runtime

- SDL3 for window, input and sound. Use the game's own timer for logic; never tie logic speed to the display.
- Find out what throttled the original. On fast machines, unthrottled menus and rendering must be paced explicitly.
- Draw old modes at their true shape: 320x200 is a 4:3 picture, not 16:10.
- macOS reserves Ctrl+arrows: offer other keys. Check Retina scaling, full screen, and losing focus.

## Enhancements: what I usually ask for

- **Widescreen:** a launcher at start offers 4:3 (original), 16:9, 16:10 and remembers it; `--ratio` skips it. Show *more of the world*: never stretch. Then check culling, clipping, off-screen spawns, HUD anchors, menus, loading screens, and level transitions, which tend to fall back to 4:3.
- **60 fps:** leave the logic at its original rate and draw interpolated in-between frames. Interpolate *everything* that moves, including the camera and objects attached to it, or it flickers. Drawing must not change game state.
- **Draw distance, native renderer:** clip polygons near the camera rather than dropping them. Watch for shared vertices, sprites behind the camera, and buffers sized for the original scene.
- **Upscaling (MetalFX):** optional. Raise the internal resolution first; upscaling alone is soft.
- **Gamepad:** works without setup. Rumble scaled to the event: big for explosions, medium for hits, small for pickups.
- **Sound:** match loudness between tracks and between effects from different sources. Check loops and crackling.
- **Mods and cheats:** reuse the game's own mechanisms (its pickup sound, its 1-up routine) so they feel native. Apply them in *every* mode and level, not just the one tested.

## Testing

The game must be testable without me. Build these early, in the runtime:

- Headless run (`SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy`), with a time limit of its own (macOS has no `timeout`).
- Scripted input: `--script FILE`, lines of `<ms> down|up KEY | shot FILE | peek ADDR | pace | quit`.
- Jump to any level, autopilot or invincibility, a sound dump to file, and a switch back to the original renderer.

How to check:

- **Look at pictures.** An exit code of 0 proves nothing. Tile screenshots into a contact sheet and view it.
- **Flicker and flashes do not show in single shots.** Capture consecutive frames and compare them automatically. Cover sharp turns, not only straight lines.
- **Frame rate:** measure average, worst and deviation over a real run.
- **Sound:** dump it and look for silence, clipping and gaps; then ask me to listen.
- **Compare with the original renderer** before calling an oddity a bug, and after changes for regressions.
- Reproduce a bug before fixing it; check that the same capture is clean afterwards, and that another level still works.
- Run tests one at a time: several starting together upset the timing of scripted menus.
- With no input, games drop into attract or demo mode: tap a key now and then in long tests.
- Remove test hooks and debug output before building the app.

Only I can judge sound by ear, rumble, real gamepads and game feel. Say plainly what you have not been able to check.

## Mac app

- Finished builds go to `/path/to/games/RECOMP` (macOS, `{{Game}}.app`), `/path/to/games/RECOMP_LINUX` (one AppImage) and `/path/to/games/RECOMP_WINDOWS` (one zip), never into the project folder. Let the build scripts take another place from an environment variable, and stop with a clear message if the drive is not connected.
- Self-contained: bundle game data and libraries, no Homebrew paths left (`otool -L`). Sign it, then run `codesign --verify --deep --strict`.
- Launch the packaged app itself, not only the build: missing data files show up there.
- Icon: I provide the image. "For future builds" means do not rebuild now.

## Working with me

- I test by playing. Report what changed, what I should look at, and anything that differs from the original. Keep it short and non-technical.
- When I list several fixes, do all of them and report on each.
- A glitch I describe may have another cause than the one I suggest: find the real one and tell me.
- If a request touches an original rule (points, unlocking, difficulty), mention related rules left unchanged.
