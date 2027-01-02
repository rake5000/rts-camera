# Tactical Orbit Camera

Fluid RTS-style free camera controls for Door Kickers 2, improved rendering at custom camera angles, and more precise mission planning.

![Free camera demonstration](https://raw.githubusercontent.com/rake5000/media/refs/heads/main/TOC%20demo.avif)

## Features

- Smooth ground-relative panning, orbit, tilt and zoom. Edge scrolling follows the game's fullscreen and mouse-lock behavior.
- Free and straight-down camera modes share a 3–240 m zoom range; switching modes preserves zoom. The top-down view snaps to the nearest 90° orientation.
- Fixed world-size trooper rings and optional full-size rings at path ends show the space troopers will occupy when planning. These two options can be toggled independently.
- Corrected shadows, fog, ambient occlusion (SSAO) and camera-aware UI elements. Trooper status icons are positioned at their feet for better readability.
- Optional smooth replay camera.
- Integration with [Cinematic Replay Director](https://steamcommunity.com/sharedfiles/filedetails/?id=3848373449): TOC handles familiar camera controls and rendering corrections while CRD supplies squad tracking and cinematic highlights.
- Configurable keyboard controls and hold modifiers. Open **TOC** from the mission pause menu or replay HUD, or select **Tactical Orbit Camera** in Modloader. The menus share saved settings.

![Top-down planning](https://raw.githubusercontent.com/rake5000/media/refs/heads/main/TOC%20top-down%20precise.avif)

## Default controls

| Input | Action |
| --- | --- |
| Middle mouse drag | Pan |
| Alt + middle mouse drag | Orbit and tilt |
| Mouse wheel | Zoom |
| WASD | Pan |
| Shift + WASD | Precision pan |
| Q / E | Rotate 45° in free view or 90° in top-down view |
| Shift + Q / E | Faster rotation |
| Caps Lock | Toggle top-down view |
| Home | Reset camera orientation and starting zoom (free view) |

Repeated presses in the same direction accelerate turns. The orbit, faster-turn and precision-pan modifiers can be configured independently. Use **Reset Settings** to restore the defaults.

## Requirements and installation

- Door Kickers 2 v1.16 on Windows.
- Door Kickers 2 Modloader, API v3. Follow the [installation instructions](https://github.com/gabrweu/doorkickers-modloader#installation-steps-for-players).

After enabling the mod, manually quit and restart the game. Do not use the game's prompt to restart.

## Building from source

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the executable path. The script builds `build/Rake5000RTSCamera.dll`, runs the regression tests, and stages the package assets and licensing notices. To run offline loader validation as well, pass `-GameFolder` and `-Symtest` with the path to the Modloader SDK's `symtest.exe`.

The source checkout alone does not install or activate the plugin. See [development history](DEVELOPMENT_HISTORY.md) and [regression requirements](REGRESSION_REQUIREMENTS.md) for technical background.

## Why another free camera mod?

I originally made Tactical Orbit Camera for myself, before I even knew that [era's Free Camera](https://steamcommunity.com/sharedfiles/filedetails/?id=3813506729) existed. I've been using and refining it ever since, shaping the camera controls and behavior around the way I personally enjoy playing Door Kickers 2. I figured others might enjoy it too.

Thanks to era for creating the Modloader and sharing the Free Camera source code, and to SamiPuma for Cinematic Replay Director.

ChatGPT was used to assist with research, development, coding, and artwork.

## License

Original Rake5000 source, tests, build scripts and original mod files are licensed under the [PolyForm Noncommercial License 1.0.0](PolyForm-Noncommercial-1.0.0.txt). See [LICENSE](LICENSE) for copyright and the third-party MIT notice for the Free Camera adaptations. The bundled Modloader SDK retains its [MIT license](enemy_autopause/sdk/LICENSE). Third-party code and game assets retain their respective licenses.
