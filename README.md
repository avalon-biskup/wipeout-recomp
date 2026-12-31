<div align="center">

<img src="docs/banner.jpg" alt="Wipeout: ballistic antigravity racing" width="100%">

# Wipeout for PC duology recomp

**Wipeout, Wipeout 2097 and Wipeout XL, in widescreen, as native programs.**<br>
The PC versions of 1995 and 1997 on a modern Mac, Windows or Linux PC. No DOSBox, no Windows 95, no CD in the drive.

![macOS 27.3+](https://img.shields.io/badge/macOS-27.3%2B%20·%20Apple%20silicon-1f6feb?style=flat-square&logo=apple)
![Windows](https://img.shields.io/badge/Windows-10%20and%2011%20·%2064--bit-0078d4?style=flat-square)
![Linux](https://img.shields.io/badge/Linux-Ubuntu%2022.04%2B%20·%20x86--64-e95420?style=flat-square&logo=ubuntu&logoColor=white)
![Widescreen](https://img.shields.io/badge/widescreen-16%3A9%20and%2016%3A10-2ea043?style=flat-square)
![60 fps](https://img.shields.io/badge/Wipeout-60%20fps-8957e5?style=flat-square)
[![GPL v3](https://img.shields.io/badge/licence-GPL%20v3-bd0000?style=flat-square)](LICENSE)

[**Download**](../../releases/latest) · [Before and after](#-before-and-after) · [The games](#-the-games) · [The launcher](#%EF%B8%8F-the-launcher) · [Track editor](#%EF%B8%8F-the-track-editor) · [Get started](#-get-started) · [Controls](#-controls) · [How it works](#-how-it-works) · [Build it](#-build-it-yourself) · [Credits](#-built-on-the-work-of-others)

</div>

<br>

<p align="center">
  <img src="docs/race.jpg" alt="Wipeout: climbing to the bridge on Terramax, in 16:9" width="90%">
</p>

## ✨ At a glance

| | |
|---|---|
| 🖥️ **Real widescreen** | 16:9 and 16:10 show more of the track, with nothing stretched. The original 4:3 is one click away |
| ⚡ **Native programs** | The games' own code, translated to C and compiled for your computer |
| 🏁 **Smoother and sharper** | The first game races at 60 frames a second, sees about three times further and is drawn at twice the resolution |
| 🔭 **2097 and XL in high resolution** | Their 3D is drawn at four times the original resolution, with smooth textures and a brightness setting |
| 🎵 **Music without the CD** | The soundtrack plays from your own disc image |
| 🎮 **Controllers** | Xbox, PlayStation, Switch and similar, with buttons you can change, and rumble in the first game |
| 🛠️ **A track editor** | Reshape the original circuits or build your own, then race on them |
| 🍎🪟🐧 **macOS, Windows and Linux** | Nothing else to install |

> [!NOTE]
> **Tested only on macOS and Windows 11 so far.** The first Wipeout has been played from start to finish on macOS.
> Windows 10 and Linux should work, but have not been confirmed on real PCs.

## 🎨 Before and after

The same moment in both: the original 4:3 view on the left, 16:9 on the right.

**Wipeout:** more of the stands on both sides, a sharper picture, and the track visible much further ahead

<p align="center">
  <img src="docs/wipeout-before.jpg" alt="Wipeout, before: 4:3 at the original resolution" width="42%">
  <img src="docs/wipeout-after.jpg" alt="Wipeout, after: 16:9 with enhanced 3D" width="56%">
</p>

**Wipeout 2097:** more of the hall on both sides

<p align="center">
  <img src="docs/2097-before.jpg" alt="Wipeout 2097, before: 4:3 at the original resolution" width="42%">
  <img src="docs/2097-after.jpg" alt="Wipeout 2097, after: 16:9 in high resolution" width="56%">
</p>

<p align="center"><sub>Title and loading pictures of the first game stay in 4:3, between side bars.</sub></p>

## 🏁 The games

<p align="center">
  <img src="docs/ice.jpg" alt="Wipeout: the ice of Silverstream" width="49%">
  <img src="docs/dusk.jpg" alt="Wipeout: dusk on Karbonis V" width="49%">
</p>

| | Wipeout | Wipeout 2097 / Wipeout XL |
|---|---|---|
| **Original** | DOS, 1995 | Windows, 1997. One game, sold under two names |
| **Frame rate** | 60 in races, or the original 30 | The original 30: the game's speed depends on it |
| **Picture** | Twice the resolution, upscaled with MetalFX on a Mac | Four times the resolution |
| **Your copy** | CD image: `.cue` with its `.bin` | CD image, `.iso` or installed folder. Only the `.cue` has the music |

Tried with the European and American discs of Wipeout, the European disc of 2097 and the American disc of XL, and their alternate versions.

> [!NOTE]
> The **ATI 3D Rage edition** of the first game is another program and is not supported. The launcher recognises it and says so.

## 🗂️ The launcher

<p align="center">
  <img src="docs/launcher.png" alt="The Mac launcher, set to Wipeout" width="49%">
  <img src="docs/launcher-xl.png" alt="The Mac launcher, with Wipeout XL added" width="49%">
</p>

It asks for your copy of each game once, checks it, and remembers your settings.

| Setting | Choices |
|---|---|
| **Mode** | Window or full screen |
| **Picture shape** | 4:3, 16:10 or 16:9 |
| **Window size** | From 480 to 1440 lines |
| **Controller** | Any controller, one of those connected, or none |
| **Buttons…** | Changes what each controller button does, for each game |
| **Intro film** | On or off |
| **Wipeout** | Enhanced 3D, MetalFX (Mac) or double resolution, 60 or 30 frames a second |
| **2097 and XL** | High resolution, smooth textures, brightness |

## 🛠️ The track editor

<p align="center"><img src="docs/editor.png" alt="The track editor, riding along Spa-Francorchamps" width="90%"></p>

A second program, for the first game's circuits:

- **Fly over the track or ride it** at ship height, and drag its points on the map.
- **Set height, width and tilt**, and place boost pads, weapon pads and the start line.
- **Test Drive** starts the game on your track. The editor lists problems before you race.
- **Spa-Francorchamps** is included as an example, with the real circuit's line and heights.

The editor is not among the downloads, because its Windows and Linux packages hold the game's files: [build it](#-build-it-yourself) from your own disc.

New circuits have a single road: no forks or real jumps yet. Your originals are never changed.

## 🚀 Get started

1. **Have your own copy of the game,** as an image of its PC disc. The tracks, ships, music and films are not included.
2. **[Download Wipeout Recomp](../../releases/latest)** for your system.
   - **macOS:** extract the zip and open `Wipeout.app`. If the Mac blocks it, allow it in System Settings > Privacy & Security.
   - **Windows:** extract the zip and open `Wipeout.exe`. If Windows warns you, choose *More info*, then *Run anyway*.
   - **Linux:** make the AppImage executable, then open it.
3. **Add the game.** Click **Choose Game Data…**, or drop your copy on the window: the `.cue` file, a `.zip` that holds it (Redump or eXoDOS),
   or the folder it is in. It is copied once, about 550 MB for each game, and the original is never changed.
4. **Click Play.**

<details>
<summary><b>Where are my saves?</b></summary>
<br>

| System | Folder |
|---|---|
| macOS | `~/Library/Application Support/Wipeout` |
| Windows | the program's own folder |
| Linux | `~/.local/share/Wipeout` |

The first game saves in `save`, the others in `2097/save` and `xl/save`. **Show Saves** in the Mac launcher opens the right one.

</details>

## 🎮 Controls

These are for the first game. Keys can be changed in its Options, controller buttons in the launcher.

| Keyboard | Controller | Action |
|---|---|---|
| Arrows | Left stick or D-pad | Steer, raise or lower the nose |
| Shift or Ctrl | A | Thrust |
| Alt | X or B | Fire |
| Z, X | LB, RB or LT, RT | Left and right airbrake |
| Tab | Y | Change view |
| P | Start | Pause |
| Enter, Escape | A or Start, Back | Select, go back |

In 2097 and XL, X fires and B drops the weapon.

Buttons are named as on an Xbox controller. On PlayStation, A, B, X and Y are Cross, Circle, Square and Triangle.

## 🔧 How it works

This is a **static recompilation**. A tool reads each original program once and turns its x86 instructions into C, which is then
compiled for each system. Around it, a small runtime stands in for the PC of the time:

- **Wipeout** believes it runs on DOS: the runtime plays the parts of VGA, Sound Blaster Pro and the CD drive.
- **2097 and XL** believe they run on Windows 95: their DirectDraw and Direct3D calls are drawn with OpenGL.
- **60 frames a second:** the first game still thinks 30 times a second, and the pictures in between are computed from its own 3D.
- **Widescreen:** the games really draw a wider picture. It is not stretched or cropped.

## 🧰 Build it yourself

You need a Mac with CMake, SDL3 and Python with `capstone`, and your disc images: name their places in a file called `local.sh`, as [docs/BUILDING.md](docs/BUILDING.md) explains.

```sh
./app.sh      # macOS
./win.sh      # Windows, from the Mac with mingw-w64
./linux.sh    # Linux, in a Docker container
./editor.sh   # the track editor for macOS (win.sh editor and linux.sh editor for the others)
```

The tests, options and inner workings are in the same guide.

> [!IMPORTANT]
> The translated code comes from the games themselves. It is made on your computer, is not in this repository, and must not be shared.

## 🧱 Built on the work of others

| Project | What it does here |
|---|---|
| [SDL](https://libsdl.org) | Window, sound, keyboard and controllers |
| [Capstone](https://www.capstone-engine.org) | Reads the games' instructions during translation |
| [Dear ImGui](https://github.com/ocornut/imgui) | The track editor on Windows and Linux |
| [miniz](https://github.com/richgel999/miniz) | Opens zips in the Windows and Linux launcher |
| [minimp3](https://github.com/lieff/minimp3) | Reads MPEG sound in films |
| [Roboto](https://fonts.google.com/specimen/Roboto) | Text of the Windows and Linux programs |
| [TUM racetrack database](https://github.com/TUMFTM/racetrack-database), [f1-circuits](https://github.com/bacinger/f1-circuits) and the Walloon laser survey (SPW) | The line and heights of Spa-Francorchamps |

**Made for this project:** the translators, the runtimes, widescreen and enhanced 3D, the launchers, the track editor and the packaging for the three systems.

## 📄 Licence

The code made for this project is under the [GNU General Public License, version 3](LICENSE): you may use, change and share it,
as long as what you share stays under the same licence, with its source.

It doesn't cover what belongs to others: the games, their translated code and their artwork, including the header pictures and the logos,
and the libraries and circuit data above, which keep their own licences.

---

<div align="center">
<sub>A fan project, not made or approved by Sony Interactive Entertainment. Wipeout and its artwork, including the pictures here, belong to their owners.</sub>
</div>
