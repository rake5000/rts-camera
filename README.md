# Tactical Orbit Camera

A native Door Kickers 2 Modloader plugin with RTS-style camera controls and optional display adjustments for selection rings, trooper icons and waypoints. Configure it under RTS Camera in Modloader. When QOL Tweaks is installed, compatible camera options are also available in the shared mission settings window.

Version 1.0.32-dev targets Door Kickers 2 1.14, including the December 2 silent update (114-B). Modloader 2.0.2 (API 3) is required. The implementation retains the native mappings for 1.12, 1.13 and the earlier 1.14 executable (114-A); these archived builds are included in offline regression validation. The 1.14-B development build has passed local gameplay testing. Unsupported 1.14 executable identities are rejected rather than using unverified native addresses. The plugin supports camera toggling, orbit, zoom, panning, replay smoothing, Pause on Contact integration, and the selection-ring, status-icon, upright-waypoint and deployment-portrait adjustments. The plugin uses Modloader API 3 and the game's own graphics assets. The Modloader SDK header is bundled with its MIT notice in enemy_autopause/sdk/LICENSE.

## Building

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the path to the executable. This builds `build/Rake5000RTSCamera.dll` and runs the camera regression tests. To also run offline loader validation, pass `-GameFolder` and the path to the Modloader SDK's `symtest.exe` via `-Symtest`.

The local development workspace deploys this DLL through its central `maintenance/deploy.ps1 -Module RTSCamera` command. The source checkout alone does not install or activate the plugin.

1.0.19-dev adds a new optional `DK2RTSCamera_FrameContact` export for Gameplay Tweaks 0.4.7-dev on 114-B. It frames the enemy and actual spotter with minimum pan and optional minimum zoom-out, holding camera orientation and using the existing 0.45-second transition. Manual orbit, zoom and pan retain control; the legacy `DK2RTSCamera_PanToContact` export remains compatible. The framing solver is identical to Gameplay Tweaks' tested copy. Native/in-game validation is pending.

1.0.20-dev supports the Gameplay Tweaks 0.4.12-dev framing mode selector through DK2RTSCamera_FrameContactMode, preserving both previous exports, minimum zoom, native guards and existing camera transitions. The previous 1.0.19-dev was confirmed in-game with Gameplay Tweaks 0.4.11-dev. New mode validation pending.

1.0.21-dev uses the height-aware shared contact framing solver: both origins and estimated heads fit within the safe viewport when possible. All existing exports retain their signatures and framing mode IDs. No new settings or native hooks. Focused shared C tests passed on Linux; Windows and in-game validation pending.

1.0.22-dev adds temporary TOCCAM diagnostics for adaptive requests, guard failures, solver results, legacy routing, transition completion and bounded actual-pose samples. No framing behavior changes. Pair with Gameplay Tweaks 0.4.16-dev.

1.0.23-dev removes the temporary contact-framing diagnostics after successful in-game validation with Gameplay Tweaks 0.4.26-dev. Camera framing, exports, transitions, manual input cancellation and native compatibility guards remain unchanged. Clean build and smoke test pending.

1.0.27-dev adds persistent minimum and maximum free-camera zoom distances (defaults 45 m and 90 m, adjustable 3-180 m in 1 m increments) in Modloader and, when supported, the shared mission settings. Both manual and adaptive zoom respect these limits; locked view retains native zoom bounds. The native clipping-plane ambient occlusion fix and original tilt curve remain unchanged. Extreme custom values may still clip the scene. Local build and in-game validation pending.

1.0.28-dev adapts the native near/far clipping range to TOC's final camera pose. It preserves native near at ordinary zoom where foreground clearance permits, reduces it for close or tilted views when necessary, and extends far for large maps, tilt and panning beyond map bounds. New installs default to 10-145 m; saved limits remain unchanged and both controls still span 3-180 m. Shadow-map and culling corrections are deferred. Projection policy inspired by [Gabriel's MIT-licensed Free Camera](https://github.com/gabrweu/doorkickers-freecamera/tree/67a54d712f5f03e5efca531da481543fd15fee0c); see the third-party notice in LICENSE. Local build and in-game validation pending.

1.0.29-dev repairs reversed native clip ranges before native perspective projection, preserves native near except below stock minimum height, and adapts Free Camera's orthographic shadow fit and scoped culling FOV expansion for recognized 114-B TOC camera copies. Renderer bindings use exact upstream names and bounded PDB layouts; if they are unavailable, adaptive projection remains active and a diagnostic is logged. The existing controls, 10-145 m defaults, saved settings and camera ownership are unchanged. Local build, binding and in-game validation pending.

1.0.30-dev is a temporary 114-B diagnostic candidate. Ctrl+Alt+F9 with the cursor over a grey fog seam captures one RenderGame frame into the Modloader log, including changed pixels, volumetric FOV draw state, native caller and available shader attribution. Repeat on the other side at unchanged camera pose. No rendering correction or ordinary-frame readback is introduced. User reported all ten 1.0.29-dev rendering and camera checks passed before the separate grey-fog seam investigation.

1.0.31-dev is a grey-fog seam correction candidate for the verified 114-B renderer. The paired 1.0.30-dev traces identified the six-element multiplicative draw at return RVA 0x147bae: both pixels had stencil 32 but only one was darkened under GL_GEQUAL. Temporarily disable depth testing only for this exact draw within an owned TOC volumetric FOV pass and the observed stencil/blend/depth contract; restore immediately after. Keep the existing manual trace for verification. No change to fog visibility classification, shaders, projection or shadow/culling policy. Local build and in-game validation pending.

1.0.32-dev replaces the ineffective depth-disable candidate with a guarded viewport fit of the native final grey fog quad. Exact 114-B executable disassembly confirms four interleaved client vertices on the map-bottom plane, half extents map half-size plus depth range, submitted through DrawBufferObject at 0x147ba9. Extend that same plane to the viewport rays and restore stack bytes immediately after drawing. If the plane would fall outside near/far clipping, use a temporary projection z column just inside far depth (native GEQUAL remains enabled), preserving x/y/w and grain coordinates. Original stencil, blend, cull, colour masks and visibility volume construction remain untouched. Unrecognized layouts or unsupported viewport rays retain vanilla geometry. Local validation pending.

## License

Rake5000 source, tests, build scripts and original mod files use [PolyForm Noncommercial 1.0.0](PolyForm-Noncommercial-1.0.0.txt). See [LICENSE](LICENSE) for the required copyright notice. The bundled DK2 Modloader SDK header retains its MIT license; third-party code and game assets retain their respective licenses.
