# macOS application for Apple silicon

`cmake --install BUILD --prefix FOLDER` writes `FOLDER/Open Tourist 3.app` from a `macos-arm64-game` build ([build instructions](../../README.md#macos)). The bundle is arm64 only and is signed ad hoc. An ad hoc signature runs on the Mac that built it. A copy that another Mac downloads is quarantined by Gatekeeper until it carries a Developer ID signature and a notarization ticket; this project has neither yet.

| Bundle path | Contents |
| --- | --- |
| `Contents/MacOS/gt3launcher` | The bundle's executable. Without arguments it plays the registered disc, or asks for the disc image. With arguments it is the command-line launcher. |
| `Contents/MacOS/gt3pc_vk` | The game. |
| `Contents/Frameworks` | SDL, FFmpeg, the Vulkan loader, and the Vulkan drivers found at configure time. |
| `Contents/Resources/vulkan/icd.d` | One manifest for each driver. The loader reads them from the bundle. |
| `Contents/Resources` | Shaders, translations, bundled demo replays, the icon and the licence texts. |

## Drivers

The build takes KosmicKrisp from the Vulkan SDK (`GT3PC_KOSMICKRISP_LIBRARY`) and MoltenVK from `GT3PC_MOLTENVK_LIBRARY` when set. KosmicKrisp needs macOS 26 and Metal 4. MoltenVK runs on macOS 14 and 15 too. With both in the bundle the game takes KosmicKrisp where it runs. Metal has no geometry shaders, so the model clipper runs in the vertex stage on both (`vs_vu1_clip` in `src/engine/pgl/native/shaders/pgl.hlsl`).

## Diagnostic build

`-DGT3PC_EE_CHECKS=ON` builds the game with calls to a reporter before the operations that can go wrong without a fault on arm64 ([what it reports](../../src/platform/macos/ee_checks.cpp)). Each place is named once on stderr with its offset in the image, which `atos -o gt3pc_vk -l <load address>` turns into a source line. Use a build folder of its own; the game runs noticeably slower.

`GT3PC_WINDOW_HIDDEN=1` with `SDL_MAC_BACKGROUND_APP=1` runs the game in a window the desktop never shows, for scripted runs: `--test-replay`, or `--test-keys "seconds:key,seconds:key:held"` with `--run-for`. CTest's retail label uses it.

`GT3PC_AUDIO_TIMING=1` logs every 10 s how much sound the output device took and how little was left queued. A device that takes less than 10 s of sound in 10 s plays gaps.

## Release checks

1. Run CTest. With a prepared PAL disc folder in `GT3PC_TEST_PAL_DISC`, `ctest -L retail` compares two disc replays with PCSX2 Software bit for bit, in a hidden window.
2. Install into an empty folder. `codesign --verify --deep --strict "Open Tourist 3.app"` must pass.
3. From a shell without the Vulkan SDK's environment and with fresh `XDG_DATA_HOME` and `XDG_CONFIG_HOME`, run `Contents/MacOS/gt3pc_vk --renderer-test`, register a disc with `Contents/MacOS/gt3launcher --disc`, then run `gt3pc_vk --test-replay demo/AT010001_p` on PAL. Confirm the game returns zero and the log names the expected driver.
4. Repeat step 3 with `GT3PC_VULKAN_DRIVER=moltenvk` when the bundle carries MoltenVK.
