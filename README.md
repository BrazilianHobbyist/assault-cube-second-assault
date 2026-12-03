# Assault Cube: Second Assault

**Assault Cube: Second Assault** is a modernized C++17 / x64 fork of [AssaultCube](https://github.com/assaultcube/ac) (built on the CUBE engine), featuring upgraded rendering, gunplay, audio, UI, and bot AI while preserving the fast-paced arcade core.

## What's New

- **Rendering & Post-FX** (`world_shader.cpp`, `postfx.cpp`, `gltf_viewmodel.cpp`)
  - GLSL 330 world and model shaders with per-pixel HDR dynamic lights and character rim lighting.
  - HDR (`RGBA16F`) Post-FX pipeline with depth SSAO, Dual Kawase bloom, FXAA, CAS sharpening, ACES tonemapping, and atmospheric fog.
  - Rigged PBR glTF 2.0 (`.glb`) weapon viewmodels (`packages/models/weapons_glb/`) with automatic fallback to legacy MD3 models.
- **Gunplay & Weapon Variants** (`gunplay.cpp`, `weapon_variants.cpp`)
  - Tactical movement (sprint, slide, auto-vault, sniper breath hold), ADS transitions, procedural/bolt-action viewmodel motion, reload-cancel, and weapon inspect.
  - Weapon variants with custom skins and distinct handling characteristics (`packages/models/weapons/`).
- **Modern UI & Developer Tooling** (`modern_ui.cpp`, `devui.cpp`, `perf.cpp`)
  - Dear ImGui tactical HUD, menus, scoreboard, and killfeed.
  - Integrated sub-millisecond frame profiler and live DevUI overlay.
- **Spatial Audio** (`audiomanager.cpp`, `openal.cpp`, `soundlocation.cpp`)
  - OpenAL Soft with HRTF, EFX dynamic room reverb/low-pass filtering, raycast acoustic occlusion, and tactical audio cues (`packages/audio/modern/`).
- **Tactical Bot AI** (`source/src/bot/`)
  - Improved obstacle steering, stuck recovery, waypoint scoring, tactical hearing, cover retreat, variant loadouts, and humanized aim.

## Building (Windows x64)

### Prerequisites
- CMake 3.24+
- Ninja
- Visual Studio / MSVC with C++17 support
- [vcpkg](https://github.com/microsoft/vcpkg) (manifest dependencies are listed in `vcpkg.json`)

> **Note:** [CMakePresets.json](CMakePresets.json) expects the `VCPKG_ROOT` environment variable to point to your `vcpkg` directory (`$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`). You can also pass `-DCMAKE_TOOLCHAIN_FILE=<path-to-vcpkg>/scripts/buildsystems/vcpkg.cmake` directly when configuring.

### Build Steps

```powershell
$env:VCPKG_ROOT = "C:\path\to\vcpkg"
cmake --preset x64-release
cmake --build --preset x64-release
```

Available presets: `x64-release`, `x64-relwithdebinfo`, `x64-debug`.  
Binaries (`ac_client.exe`, `ac_server.exe`, and runtime DLLs) are output to `bin_win64/`.

## Upstream, Third-Party Libraries & License

- Upstream project: [assaultcube/ac](https://github.com/assaultcube/ac) ([AssaultCube Homepage](https://assault.cubers.net))
- Contributing: see [CONTRIBUTING.md](CONTRIBUTING.md)
- License: AssaultCube source code is available under a zlib-like open source license; see the [AssaultCube license](https://assault.cubers.net/docs/license.html).
- Third-party libraries used by this fork include [Dear ImGui](https://github.com/ocornut/imgui) (MIT, including `source/third_party/imgui/imgui_impl_sdl2.*`), [cgltf](https://github.com/jkuhlmann/cgltf) (MIT), [SDL2](https://www.libsdl.org/) (zlib), [OpenAL Soft](https://openal-soft.org/) (LGPL-2.0+), [ENet](http://enet.bespin.org/) (MIT), [glad](https://github.com/Dav1dde/glad) (MIT/Apache-2.0), libogg/libvorbis, libjpeg-turbo, and zlib (see `vcpkg.json` and `docs/package_copyrights.txt`).
