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

## Release checks

1. Run CTest. With a prepared PAL disc folder in `GT3PC_TEST_PAL_DISC`, `ctest -L retail` compares two disc replays with PCSX2 Software bit for bit.
2. Install into an empty folder. `codesign --verify --deep --strict "Open Tourist 3.app"` must pass.
3. From a shell without the Vulkan SDK's environment and with fresh `XDG_DATA_HOME` and `XDG_CONFIG_HOME`, run `Contents/MacOS/gt3pc_vk --renderer-test`, register a disc with `Contents/MacOS/gt3launcher --disc`, then run `gt3pc_vk --test-replay demo/AT010001_p` on PAL. Confirm the game returns zero and the log names the expected driver.
4. Repeat step 3 with `GT3PC_VULKAN_DRIVER=moltenvk` when the bundle carries MoltenVK.
