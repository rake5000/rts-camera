# Rake5000 RTS Camera

A native Door Kickers 2 Modloader plugin with RTS-style camera controls and optional display adjustments for selection rings, trooper icons and waypoints. Configure it under RTS Camera in Modloader. When QOL Tweaks is installed, compatible camera options are also available in the shared mission settings window.

Door Kickers 2 builds 112, 113, 114-A and 114-B are targeted by this development source; release compatibility requires offline and in-game validation. The plugin supports camera toggling, orbit, zoom, panning, replay smoothing, Pause on Contact integration, and the selection-ring, status-icon, upright-waypoint and deployment-portrait adjustments. The plugin uses Modloader API 3 and the game's own graphics assets. The Modloader SDK header is bundled with its MIT notice in enemy_autopause/sdk/LICENSE.

## Building

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the path to the executable. This builds `build/Rake5000RTSCamera.dll` and runs the camera regression tests. To also run offline loader validation, pass `-GameFolder` and the path to the Modloader SDK's `symtest.exe` via `-Symtest`.

The local development workspace deploys this DLL through its central `maintenance/deploy.ps1 -Module RTSCamera` command. The source checkout alone does not install or activate the plugin.
