# Open Tourist 3

<p align="center">
  <img src="logo.png" alt="Open Tourist 3" width="360">
</p>

Open Tourist 3 is a standalone Linux and macOS port of Gran Turismo 3 with a Vulkan renderer, based on the GT3 Enhanced engine from the [Gran Turismo 3 Decompilation](https://github.com/Silentwarior112/gt3-decomp). You need your own game disc image to play.

The current release supports **Linux x86-64**. A native **macOS** application for Apple silicon builds from source; [macOS](#macos-on-apple-silicon) describes it. The port is under development; see the [compatibility and testing tracker](x64_port.md) for known issues and verified game modes.

## Features

- Native Wayland desktop windows and direct KMS/DRM console output on Linux, native windows on macOS.
- Higher rendering resolutions, dynamic aspect ratios, and high frame rate race rendering.
- Optional FSR 4.1.2 upscaling on compatible GPUs.
- Adjustable graphics, field of view, cameras, and controller bindings through the in-game settings menu.
- Keyboard, gamepad, and wheel input, with clutch and H-shifter support.
- Split-screen play, gameplay modifiers, and an unlimited garage.
- Support for texture replacements, custom music, fonts, and mod movies.
- ISO and CHD disc images, with settings and saves stored between sessions.

## Install and play

You need a **Vulkan 1.4 graphics driver** and either a **Wayland desktop** or an **active text console**. Console play also requires access to DRM and input devices.

Download the **Linux x86-64 AppImage** from the [latest release](https://github.com/portare-ch/OpenTourist3/releases/latest). In your download folder, run the following, replacing the filename with the version you downloaded:

```sh
chmod +x OpenTourist3-0.1.4-x86_64.AppImage
./OpenTourist3-0.1.4-x86_64.AppImage --disc "/path/to/game.iso" --play
```

Use a `.chd` path instead for a CHD image. After the first launch, run the AppImage without arguments. Keep the disc image at its registered path.

### Race songs of two discs

The USA disc has 25 race songs and the European disc 17. Five are on both. With the disc you play registered, the launcher's `--add-songs` adds the songs of another version's disc image:

```sh
gt3launcher --add-songs "/path/to/other disc.iso"
```

On Linux, the AppImage accepts `--add-songs` and `--songs` directly. Replace `gt3launcher` with `./OpenTourist3-0.1.4-x86_64.AppImage` in the command above.

The launcher copies the race songs the registered version does not have into that version's data folder, about 175 MB from the European disc, and adds them to the end of its race songs with their titles, artists and beat markers. The other image is not needed afterwards. An installed data folder works in place of an image, and `--data <folder>` names another version than the registered one. `--songs` lists the race songs.

In the game, the play list of the Options screen turns each song on or off and plays them in order or shuffled.

## Controls and settings

| Action | Shortcut |
| --- | --- |
| Open settings and input bindings | **F2**, or tap the controller's **PS / Xbox button** |
| Navigate settings | **D-pad**, **Cross (×)** to select |
| Open the system menu | **Esc**, or hold the **PS / Xbox button** for 1.5 seconds |
| Toggle fullscreen on Wayland | **Alt+Enter** |
| Show frame rate | **F3** |

In **F2 → Display**, choose the screen mode, frame rate cap, and low latency driving option. On Wayland, set the monitor refresh rate in your desktop settings; on a console, use **Output Refresh Rate** in the game. FSR is under **F2 → Graphics** and is off by default.

On RDNA 4 cards (Radeon RX 9000) with RADV the game adds `nohiz` to `RADV_DEBUG`.
With Mesa 26.3.1, hierarchical Z left 16-pixel blocks that changed between runs
of the same frame. `GT3PC_RADV_HIZ=native` keeps the driver's default.

- Settings: `~/.config/gt3pc/gt3pc.ini`
- Data, saves, screenshots, and logs: `~/.local/share/gt3pc/`

These paths follow `XDG_CONFIG_HOME` and `XDG_DATA_HOME` when set.

## macOS on Apple silicon

The macOS application runs natively on arm64, on a Mac with Apple silicon. There is no Intel build. [Build it from source](#macos), then open `Open Tourist 3.app`. On the first launch it asks for your disc image (ISO or CHD). The image stays where it is and is read from there each time you play. You can also drop a disc image on the application's icon.

The application carries its own Vulkan drivers for Metal: KosmicKrisp, which needs macOS 26, and MoltenVK for macOS 14 and 15 when the build includes it. `GT3PC_VULKAN_DRIVER=moltenvk` or `kosmickrisp` selects one where both run. The application is built for macOS 14 and later and has so far been run on macOS 27 only.

The shortcuts are those of the table above, with **Option+Return** for fullscreen. On a Mac keyboard the function keys may need **Fn**. Controllers and wheels go through SDL, as on Linux.

- Settings, data, saves, screenshots, and logs: `~/Library/Application Support/gt3pc/`

`XDG_CONFIG_HOME` and `XDG_DATA_HOME` move them, as on Linux. From a terminal, `Open Tourist 3.app/Contents/MacOS/gt3launcher` takes the launcher's options, `--add-songs` for [the race songs of a second disc](#race-songs-of-two-discs) among them, and `gt3pc_vk` beside it the game's.

## Build from source

Requires CMake 3.25+, Ninja, Make, Clang with matching LLVM development files, and `patch`. Install development files for Vulkan 1.4, EGL, libdrm, GBM, zlib, Wayland, and xkbcommon, plus `wayland-scanner`, `glslc`, DXC, and `spirv-val`. CMake downloads and verifies pinned dependencies into `third_party/`.

FSR additionally needs recent Vulkan headers with cooperative matrix maintenance1, the Vulkan registry, GLM, OpenSSL, libdrm_amdgpu, and SPIRV-Tools. Disable it with `-DGT3PC_FSR4=OFF`; use `-DGT3PC_WAYLAND=OFF` for a console-only build.

```sh
cmake --preset linux-x64-game
cmake --build --preset linux-x64-game
ctest --test-dir build/linux-x64-game --output-on-failure
build/linux-x64-game/bin/gt3launcher --disc "/path/to/game.iso" --play
```

For subsequent launches, use `build/linux-x64-game/bin/gt3launcher --play`. To run an existing installed data folder directly, use `build/linux-x64-game/bin/gt3pc_vk --data /path/to/installed-game`.

### macOS

Requires an Apple silicon Mac, CMake 3.25+, Ninja and Homebrew's LLVM (`brew install llvm cmake ninja`): Apple's Clang cannot load the two compiler plugins of the build. Install the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) for DXC, `glslc`, `spirv-val`, the Vulkan loader and KosmicKrisp, and load its environment before configuring. CMake downloads and verifies the other dependencies into `third_party/`. FSR is not available on macOS.

```sh
source ~/VulkanSDK/<version>/setup-env.sh
cmake --preset macos-arm64-game
cmake --build --preset macos-arm64-game
ctest --test-dir build/macos-arm64-game --output-on-failure
cmake --install build/macos-arm64-game --prefix dist
open "dist/Open Tourist 3.app"
```

To include MoltenVK for macOS 14 and 15, install it (`brew install molten-vk`) and add `-DGT3PC_MOLTENVK_LIBRARY=/opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib` to the configure command. The build tree's own `build/macos-arm64-game/bin/gt3launcher` and `gt3pc_vk` take the same options as on Linux and find the SDK's driver through its environment.

## Project details

- [Port status, compatibility, and regression tests](x64_port.md)
- [Platform roadmap](ROADMAP.md)
- [AppImage packaging](packaging/appimage/README.md)
- [macOS application](packaging/macos/README.md)
- [Performance monitoring](tools/metrics/README.md)

Thanks to @MisukaM and @Hatersbby for testing.
