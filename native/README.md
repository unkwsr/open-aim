# openVaim native engine

The 3D engine that plays openVaim's rounds: a C++ Windows client with D3D11 flip-model presentation, raw mouse input read once per frame and NVIDIA Reflex. The menus stay in the Electron app (`../app`); the game starts this engine (`aimval-engine.exe`) for every round and hands control back when the round ends.

Based on [AimVal](https://github.com/xBambooz/aimval) by xBambooz, MIT license (see [LICENSE](LICENSE)). Online play from AimVal is not part of openVaim, which is an offline aim trainer.

## Build

Windows with Visual Studio Build Tools (C++), CMake and vcpkg.

```powershell
. .\tools\devshell.ps1
cmake --preset release
cmake --build --preset release --target aimval
```

The engine is written to `build/release/apps/client/aimval-engine.exe`.

Maps, skins and agents are not in this repository. They are built locally from your own VALORANT install into `assets-local/` and reach players through the game's first-start download.
