# ANGLE (libEGL.dll, libGLESv2.dll, vulkan-1.dll)

The Windows player draws through these files, Google's ANGLE, which runs OpenGL ES on top of Vulkan or Direct3D 11. By default it uses ANGLE over Vulkan
(the GRAPHICS API row in OPTIONS > DISPLAY: VULKAN, D3D11 or OPENGL, from the next start). Where Vulkan is missing or will not start it falls back to ANGLE over
Direct3D 11 by itself, and the log says so (`GRAPHICS API: ...`).

Why: at 120 Hz on an RTX 4090, ANGLE over Direct3D 11 now and then took two refreshes to show a frame, a frame in 12 for seconds at a time (35-47 in an
automatic race, a stutter the player saw); over Vulkan it was 3-5 and the stutter was gone. Before this, ANGLE was only for AMD graphics cards (AMD's own
OpenGL ES had lifted blacks and, on a Radeon RX 9070 XT, a stale frame every other frame in races: issues 15 and 33), screens of 90 Hz or more, and PCs
whose driver has no OpenGL ES (a virtual machine, remote desktop, a very old or generic driver).

The GRAPHICS API's OPENGL, `--native-gl`, `MT3DX_NATIVE_GL=1` or a `native-gl.txt` beside the exe keep the graphics driver's own OpenGL ES; the environment's
`ANGLE_DEFAULT_PLATFORM` (`vulkan`, `d3d11`) picks ANGLE's backend over the option. The files sit next to `super3dx.exe`.

- Version 2.1.28066 (git bfdad9d663f7), 64-bit Windows. ANGLE over Direct3D 11 needs `d3dcompiler_47.dll`, which Windows 10 and 11 have.
- Google's repository (https://github.com/google/angle, https://chromium.googlesource.com/angle/angle) publishes source only, no binaries. These are the files from the official
  Electron release **v43.8.12** (`electron-v43.8.12-win32-x64.zip` from https://github.com/electron/electron/releases/tag/v43.8.12, whose SHA-256 `5af2194e6b86fcad6d9f66d0a9c2158fecceaf1bd9518f43e68bd629dd3f6b9d` matches the release's `SHASUMS256.txt`), unchanged.
- sha256: `libEGL.dll` 9c944cf72e4e557a1eecdc69b9a478235ae80e6b1ea7652b4ba9c655bb9aa053, `libGLESv2.dll` 26d1a2adbf3d66be28604b245469ed58a69587a4ed51354a2bf380216df8163a,
  `vulkan-1.dll` 93390fd714dcf38bbfce6d656a30fd29a6a5bcd52b37688a780a55a3e522f6f9
- `vulkan-1.dll` is the Khronos Vulkan Loader 1.4.352 that Electron ships beside ANGLE (https://github.com/KhronosGroup/Vulkan-Loader). ANGLE over Vulkan loads it only
  from the program's own folder, not from Windows' System32: without it there ANGLE fails to start ("Internal Vulkan error (-3)") and the player falls back to
  Direct3D 11. The graphics driver's own Vulkan is still the one that runs.
- Licenses: ANGLE BSD 3-clause, Copyright 2018 The ANGLE Project Authors; the Vulkan Loader Apache 2.0, Copyright The Khronos Group Inc., Valve Corporation and LunarG, Inc.
  (the Chromium licenses, both of these among them, are in that zip's `LICENSES.chromium.html`).

To update, take all three files from a newer Electron release that still ships them (Electron 44 and later build ANGLE into the program) and fix the numbers above.
