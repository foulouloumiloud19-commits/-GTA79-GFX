# GTA79 GFX

Standalone Android ARM64 graphics development project. GTA74 remains unchanged. Do not install experimental libraries into the game until host integration and compatibility are verified.

Target: Android NDK r27d, C++17, arm64-v8a, API 28, GLES 3.

No game binaries or proprietary assets belong in this public repository. The graphics source and host integration are not yet validated.

## Bridge status
The ARM64 bridge exports gfxSwapBuffers and synchronizes host weather on the render thread. It forwards to libGFX_original.so; deployment must preserve the original library and verify its loader identity and symbol resolution. The wet fragment shader is exported but not installed into a road rendering program. No scene reflection capture or new shadow/water pass is implemented. CI verifies compilation and exports, not game runtime. Do not distribute as a final game package.
