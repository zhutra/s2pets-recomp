<p align="center">
<img width="80" src="./icon/pets.png" />
<h1 align="center">TS2 Pets: Recompiled</h1>
</p>

Play 💿 `G4OE69` (GameCube, USA) natively on Windows, Linux and handheld PCs. This unofficial port statically recompiles the game's original code into C, so it runs directly on your computer.

> [!IMPORTANT]
> **This project does not include any game assets.** You need a disc image of your own, legally acquired copy of the game.

## What you need

- ≈ 3 GB of free disk space
- Your own game disc image, in `.iso` or `.gcm` format
- A 64-bit Intel or AMD processor and a graphics card with Vulkan

> A disc image in another format (e.g. `.rvz`, `.gcz`, `.wia` or `.ciso`) must be converted to `.iso` first: open it in [Dolphin](https://dolphin-emu.org/), right-click the game in its list, choose **Convert File**, set format to **ISO** and click **Convert**.

## Features

&nbsp;&nbsp;&nbsp;📦 **Easy setup**  
&nbsp;&nbsp;&nbsp;🖥️ **16:9**, or the original 4:3  
&nbsp;&nbsp;&nbsp;⏩ **60 FPS**, the game's normal speed  
&nbsp;&nbsp;&nbsp;🖱️ **Controller, mouse and keyboard** support  
&nbsp;&nbsp;&nbsp;🎮 **Optimized for handhelds** in Gaming mode  
&nbsp;&nbsp;&nbsp;⚙️ **Settings menu** (press `F1`, or `View` + `Menu`)

## Settings

- **Controller style**: auto, GC, Xbox
- **Resolution**: original, 720p, 1080p, 1440p, 4K
- **Display mode**: windowed, borderless, fullscreen
- **Antialiasing**: off, 2x, 4x, 8x
- **Intro movies**: on or off

## How to play

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/)

Get the **Windows** or **Linux** download from the [**Releases** page](https://github.com/zhutra/s2pets-recomp/releases/latest).

1. Unpack the download into a new folder
2. Run the `.exe`, or the `.sh` or `.AppImage` 
3. Choose "**Select disc**" and pick your disc image

> **Windows** 10 or newer (tested through Wine)  
> **Linux** with glibc 2.35 or newer (`.AppImage`), 2.38 or newer (`.sh`)

iPhone, iPad and **macOS** are not part of this fork. You can find them at the [original repository](https://github.com/vladbondarenko97/sims2pets-ios).

## Controls

| Original | Xbox controller | Keyboard and mouse |
|---|---|---|
| **`Settings`** | **`View` + `Menu`** | **`F1`** |
| `Move` | `Left stick` | `W` `A` `S` `D`, arrow keys, mouse (cursor) |
| `Camera` | `Right stick` | `I` `J` `K` `L`, or hold the middle mouse button and move |
| `A` | `A` | `X`, `Space`, left click |
| `B` | `B` | `Z`, `Backspace`, right click |
| `X` | `X` | `C` |
| `Y` | `Y` | `V` |
| `Z` | `RB` | `R` |
| `L` / `R` | `LT` / `RT` | `Q` / `E` |
| `D-pad` | `D-pad` | `T` `F` `G` `H`, mouse wheel for up and down |
| `Start` | `Menu` | `Enter`, `Esc` |
| `Full screen` | | `Alt` + `Enter` |

Other controllers use the buttons in the same positions.

## Save files

Saves and settings are in the `play` folder, next to the program. The memory card is in `play/GC`.

With [RecompLauncher](https://recomplauncher.com/), it's in `recompdata` inside the game's folder, and updates keep it.

To update, unpack the new version into a **new** folder and copy your old `play` folder into it. Check that your save is there before you delete the old folder.

If you open or install the AppImage, the `play` folder is in `~/.local/share/` instead. To update, just replace the `.AppImage` file.

## Credits

🏗️ **The foundation**
- [sims2pets-ios](https://github.com/vladbondarenko97/sims2pets-ios) by vladbondarenko97
- [ModernGekko](https://github.com/ExpansionPak/ModernGekko) and [template](https://github.com/ExpansionPak/ModernGekko-Template) by ExpansionPak
- [DolRecomp](https://github.com/ExpansionPak/DolRecomp) by ExpansionPak
- [RecompCore](https://github.com/aharonahdoot/RecompCore) by aharonahdoot
- [GXRuntime](https://github.com/aharonahdoot/GXRuntime) by aharonahdoot 
- [Dolphin](https://dolphin-emu.org) by The Dolphin Team

🛠️ **The compilers**

- [llvm-mingw 20240619](https://github.com/mstorsjo/llvm-mingw) with [mingw-w64](https://www.mingw-w64.org) (Windows)
- [LLVM, Clang and LLD 18](https://llvm.org) from Ubuntu 24.04 and apt.llvm.org (Linux)

## License

All trademarks belong to their owners. No game code, pictures, sound or other game files are part of this project.
