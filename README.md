# Rake5000 RTS Camera

A native Door Kickers 2 Modloader plugin with RTS-style camera controls and optional display adjustments for selection rings, trooper icons and waypoints. Configure it under RTS Camera in Modloader. When QOL Tweaks is installed, compatible camera options are also available in the shared mission settings window.

The current source targets Door Kickers 2 game build 112 and Modloader API 3. It uses the game's own graphics assets. The Modloader SDK header is bundled with its MIT notice in enemy_autopause/sdk/LICENSE.

## Building

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the path to the executable. This builds `build/Rake5000RTSCamera.dll` and runs the camera regression tests. To also run offline loader validation, pass `-GameFolder` and the path to the Modloader SDK's `symtest.exe` via `-Symtest`.

The local development workspace deploys this DLL through its central `maintenance/deploy.ps1 -Module RTSCamera` command. The source checkout alone does not install or activate the plugin.

## License

Rake5000 source, tests, build scripts and original mod files use [PolyForm Noncommercial 1.0.0](PolyForm-Noncommercial-1.0.0.txt). See [LICENSE](LICENSE) for the required copyright notice. The bundled DK2 Modloader SDK header retains its MIT license; third-party code and game assets retain their respective licenses.
