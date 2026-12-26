# Open Tourist 3 standalone port roadmap

The project ships a standalone Vulkan game on Linux x64. The original game running in PCSX2 Software is the reference for gameplay, replay timing and rendering on every port. The first native ARM64 target is a MacBook with M4 Pro running macOS; it builds and plays from source. The Retroid Pocket Nova follows as the second ARM64 target.

| Order | Standalone target | Status | Acceptance on the target |
| --- | --- | --- | --- |
| 1 | Linux x64 | Playable and verified in Arcade on US v1.10 | Finish a multi-lap event, save, return to the menus and start another race. Measure physical steering-to-display latency and sustained frame pacing. [Arcade latency results](x64_port.md#controller-latency) |
| 2 | MacBook with M4 Pro | Builds and plays from source on the PAL disc; no release yet | Launch a native arm64 macOS executable. Mount the same disc, navigate the menus, drive a race with sound and play the wet Route 5 replay through its camera cuts. Reopen a save after relaunch. [State on the M4 Pro](#first-arm64-port-on-the-m4-pro-macbook) |
| 3 | Retroid Pocket Nova | Planned, after the MacBook | Install and run a native ARM64 build on the handheld. Repeat the race and replay with built-in controls, verify suspend/resume and save persistence, and measure sustained frame times and audio underruns. |

## Current baseline

- The launcher starts `gt3pc_vk`. The retail replay regression compares the native game directly with a recording from PCSX2's software GS renderer. [Run the regression](README.md#retail-replay-regression)
- The Linux x64 replay baseline covers all 174 playable European, US v1.10 and bundled recordings, both split-screen players, and a full ten-event title rotation in each region. [Full replay loop](x64_port.md#full-replay-loop-on-linux-x64)
- Linux x64 uses SDL3 for native Wayland desktop windows, direct KMS/DRM console output, controllers and audio, FreeType fonts, FFmpeg media, ISO/CHD access and XDG settings and saves.
- The US v1.10 disc boots on x64. Arcade accepts driving input. The tracker records the model, texture, sound, movie and replay comparisons made before i686 support ended. [Native x64 port tracker](x64_port.md)
- GPU fixtures exercise GS primitives, VIF/VU1 models, depth, alpha tests, blending, framebuffer copies, palette effects, FXAA and readbacks. Performance snapshots feed the Open Tourist 3 Grafana dashboard.

## Linux Vulkan and x64 follow-up

- Repeat the fixed 60 Hz and adaptive 120 Hz checks on a second display.
  The RX 9070 XT now selects both modes correctly on HDMI. Profile the
  crowded six-car grid at 4K120 and remeasure controller latency at fixed 60 Hz.
  [KMS measurements](x64_port.md#controller-latency)
- Verify the texture cache improvement in the same car selection scene that
  previously ran at roughly 8 FPS. Compare frame intervals and cache misses
  after warm-up, at the same internal resolution and validation setting.
- Complete reference checks for the reported zoom/cropping. The extra
  field-coordinate scaling is corrected and has a regression test.
- **Fixed and confirmed in the stationary steering scene:** tires appearing
  through/away from the car. Full-size depth now survives smaller effect
  targets at the same GS address. GPU readback tests cover this transition;
  the user confirmed correct tire rendering after the restart.
- Exercise framebuffer reuse and RGB/high-byte ownership during race startup;
  cover aliases, depth sampling and effects with focused pixel checks.
- Use PCSX2's software renderer and the original disc as the reference for new
  visual checks. US S-5 matches the retail interval and vertical framing at
  two camera cuts. Compare tracking between cuts and wet-road brightness, then
  exercise reverse Route 5 Wet and close-up S-8 wheel and meter rendering.
  [US S-5 comparison](x64_port.md#retail-software-renderer-comparison)
- Trace PAL replay inputs and car position through the Tahiti hairpins and the
  Côte d’Azur barrier. R-1, R-8, S-5 and S-8 have measured opening camera
  intervals. R-1 now reproduces the retail trajectory and stop over all
  1,293 recorded inputs. Check R-8, S-5 and S-8 across their full trajectories.
  The corrected S-8 sun glare matches the retail opacity of 249 and brings
  the uphill road patch within five RGB levels per channel at three checkpoints.
  Measure race-clock progression separately during a player-driven PAL lap.
  [PAL demo comparisons](x64_port.md#four-more-pal-race-menu-demonstrations)
- The B-1 Beetle now starts at the PAL grid position and heading and stays
  there for the first 20 seconds with both pedals released. At full throttle
  the PAL and US discs produce different cone deflections in PCSX2 Software.
  Use the measured PAL contact position to check regional 50 Hz physics.
  All 7,011 positions and headings in the original PAL S-7 demo match
  PCSX2 Software bit for bit, including the wall strike at sample 1,318.
  [PAL B-1, Laguna Seca and Route 11](x64_port.md#pal-b-1-driving-laguna-seca-and-route-11)
- Complete output scaling details, anti-aliasing, anisotropic filtering and
  screenshot geometry. Low-resolution source art and movies retain their
  source detail; rendering geometry at a larger size cannot recreate it.
- Verify USB controllers present at startup and hotplug/reconnect, two-player
  mapping, rumble, keyboards and wheels. Avoid restarting a user's session
  unnecessarily while collecting measurements.
- Add GPU timestamp timings and audio underrun counters to the dashboard.
  Current renderer timings measure CPU wall time, including synchronous waits.
- Exercise the installed Vulkan game and launcher on a second Linux installation.
  Verify bundled libraries and shaders, disc selection and controller input.


The x64 build keeps the original four-byte addresses in disc records. Decoded host pointers use the native width. Continue checking relocation, serialization and arithmetic against the existing fixtures as more game modes are exercised.

## First ARM64 port on the M4 Pro MacBook

State on 2026-12-26, macOS 27.3 on an M4 Pro with the PAL disc (SCES-50294):

- `macos-arm64-game` builds the game, the launcher and the application bundle with Homebrew's LLVM. All 13 disc-free CTest cases pass. The two PAL disc replays of the retail label, S-8 over 4,992 inputs and TT-1 over 2,337, match PCSX2 Software bit for bit and return on their own.
- An arm64 macOS process cannot map the low 4 GiB. The image, the arena and the game stacks lie just above it, and a compiler pass adds the 4 GiB base wherever a four-byte EE address word becomes a pointer. [Address words on arm64 macOS](src/platform/ee_address.h)
- Metal has no geometry shaders. The model clipper runs in the vertex stage, with fixture pictures identical to the geometry stage's. The game runs on KosmicKrisp and on MoltenVK.
- Played by scripted input: the title, Arcade Mode through course and car selection into a race, Time Attack, Gran Turismo Mode to the garage, the car dealer and a save, and disc replays, the wet Route 5 one (S-5) through its camera cuts. The S-8 replay ran at 108 to 115 frames a second in a 2560 x 1920 window on KosmicKrisp and 88 to 105 on MoltenVK.
- All 106 PAL replays, the disc's 53 and the 53 bundled recordings, play to their end and return on their own. A six-car Arcade race left through the pause menu and the replay that follows it compare frame for frame over 2,386 physics frames (`GT3PC_REPLAY_SYNC`), on KosmicKrisp and on MoltenVK. Only the input of the last frame differs, in a Time Attack run too. The same check has not been run on Linux.
- A full installation with `gt3launcher --install` writes the 5,428 game files, and both retail replays match from the installed folder too.
- macOS wakes an ordinary thread from a timed wait 1.6 to 2.7 ms late. The timer thread behind the vblanks and the sound's feeder thread ask for the time-constraint policy. At a 60 frames a second cap, frame intervals over 20 ms fell from 158 to 3 in about 2,100 frames of the S-8 replay.
- SDL's Core Audio queue takes a whole hardware cycle of sound at once, 512 frames on the built-in output, whatever block was asked of it. The feeder's queue of two 96-frame blocks was empty 94 times a second, and the device got 3.7 s of sound in every 10 s. On macOS the queue now grows to two blocks more than the largest burst seen: the device gets 10.0 s in 10 s and at least 4 ms stay queued (`GT3PC_AUDIO_TIMING=1` logs both). Measured with the game's volumes at zero, not heard.
- An arcade race, a walk through Gran Turismo Mode's car dealer and the S-5 replay run without a message from the Vulkan validation layers with synchronization validation, on KosmicKrisp and on MoltenVK (one warning there, for the name of the portability subset extension).
- ThreadSanitizer found one data race over a disc replay, the attract loop and the Arcade menus: the scheduler's reschedule request, written under its lock and read without it. It is atomic now.
- The USA disc (PBPX-95503, v1.10) plays from its image: the title, the Options screen and an Arcade race at 60 Hz, by scripted input. Its three replay comparisons with PCSX2 Software pass (`GT3PC_TEST_DISC`: A-1 from the disc, and the bundled TT-1 and B-4).
- The play list of the Options screen crashed when it opened: it passes four-byte EE pointers to `snprintf` for `%s`, and C converts nothing among variable arguments. The address pass now passes a compact pointer there as a native one.
- `gt3launcher --add-songs` adds another version's race songs to the version in use ([music.h](src/launcher/music.h)). With Europe's 12 own songs the USA disc's play list has 37. They show in the play list, each one's intro plays there, and a race with only those listed played one of them. Read from the log, not heard.
- A diagnostic build (`-DGT3PC_EE_CHECKS=ON`) reports an address that no EE address word can hold, a float converted to an integer where x86-64 and arm64 differ, and an integer division by zero. Over the 106 replays it reported one cause: the tyre blur angle at a camera cut, far outside an integer's range. arm64 holds it at the largest integer, as the EE does; x86-64 gives the most negative one. [The reporter](src/platform/macos/ee_checks.cpp)

Open on the Mac: a race driven by hand with sound through the speakers, a controller and a wheel, the S-5 picture compared with PCSX2 Software, resizing and switching the window by hand, and a signed and notarized release.

The plan the port followed:

- Build the asset and arithmetic fixtures with an arm64 macOS toolchain. Exercise saved EE addresses and moved packets there. The Linux x64 executable relies on a low-address arena, compact pointer fields and a non-PIE image. Check each assumption on macOS and use explicit offsets where a native address cannot fit a game word.
- Replace x86-specific timing, floating-point controls and SIMD where the ARM64 build reaches them. Exercise the transform, VU arithmetic and sound fixtures. Compare the rendered race and replay timing with the same PCSX2 Software captures used on Linux.
- Bring up window presentation, input, audio and user data paths on macOS. Exercise the graphics features the game actually uses, including VU1 model shaders, blending and framebuffer readbacks, through Vulkan on the shipping backend.
- On the M4 Pro, record the disc revision, output resolution and frame times for a menu, a six-car race and the wet replay. Compare the road reflections and the frames on each side of a camera cut.

## Second ARM64 port on the Retroid Pocket Nova

Reuse the ARM64 engine and comparison fixtures from the MacBook. Verify the handheld's installed operating system and graphics capabilities when bringing up its standalone package. Test built-in analog controls and audio, reopening the game after suspend, and loading a saved race or replay. Record frame times, memory use and audio underruns over a sustained race at the tested resolution.
