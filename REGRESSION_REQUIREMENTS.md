# Tactical Orbit Camera regression requirements

Authoritative baseline: 44f2c4ea6a943fbdc73cde8981b023ab69d1fed7 (1.0.16-dev, recovered working DK2 1.13). Older 1.12 evidence is historical only.

## Input and movement

- Default Caps Lock (rebindable, unmodified non-repeat press) toggles free and locked viewing angles around the same ground anchor. Preserve free yaw/pitch on return; locked pitch is straight down regardless of the native tilt on activation, locked yaw snaps relative to initial heading, and locked zoom uses native height bounds. Verify by tilting in vanilla, enabling TOC, entering the locked view, placing a waypoint, and switching back to free orbit.
- Q/E turn 45 degrees in free view; repeated turns accumulate, preserving compatible angular velocity. Shift uses faster rotation (0.45 vs 0.75 seconds nominal). Alt+Home resets initial orientation over one second (two seconds in replay).
- Free-camera minimum and maximum zoom default to 10 m and 145 m; both are persistent integer settings (3-180 m, 1 m steps). Changing either limit preserves minimum <= maximum by moving the other if necessary. Manual and adaptive zoom, activation, return from locked view and replay respect the configured range. Locked zoom retains native bounds. Preserve the original zoom-linked tilt curve and saved zoom settings. Extreme custom settings may still clip. Verify setting persistence, live edits, both menus and both zoom extremes.
- Wheel zoom uses 0.85 per notch; Ctrl bypasses interception. Middle drag pans around a fixed ground hit; Alt+middle drag rotates/tilts in free view. Switching to Alt during a pan transitions to rotation.
- WASD smooth ground pan, Shift precision (0.4 speed), Ctrl bypass. Smooth mouse drag default on, settle within 0.10 seconds in live play. Replay always uses stronger velocity-based smoothing, even when live smoothing is disabled; settle within 2 seconds.
- Preserve native forwarding exactly once for unconsumed events and consumption of matching key/middle releases. No independent permanent window subclass. Release capture on focus loss, cancel, relevant Alt release, disable/editor/mission transitions. Preserve menu/modal capture gating, foreground ownership, map ownership and native-free-camera exclusion.
- Do not let native camera updates overwrite the authoritative pose; preserve locked-view render-entry correction, native matrix/projection refresh, viewport changes and mission transitions.

- Replay: preserve 1.5 s default/free switch, 2.1 s Q/E turns (1.4 s with Shift), 55% keyboard pan target speed, 3.5 response, velocity continuity on reversal, and replay yaw/pitch/zoom easing. Reset replay velocities on activation, suspension, blocked input and exit from replay. Contact pan lasts 1.5 s in replay versus 0.45 s live.
- Preserve IsGameMenuOpen gating in modern builds, independent mouse-pan option registration, and the recovered 1.13/1.12 layout guards.

## Visual behavior

- Adaptive projection: repair reversed positive native clip ranges before native SetProjectionPerspective, preserve native near unless camera height is below stock minimum, and extend far according to map extent and final pose. Repeated render-entry refresh must not grow far or further reduce near at a fixed pose. Verify SSAO, 3/180 m extremes, shallow tilt, large maps, both views, transitions and return to stock.
- 114-B shadow/culling: recognize only the owned mission camera or its matching renderer copy, fit a temporary overhead orthographic shadow camera to the visible map with sunward extent and quantized size, and widen culling FOV on the renderer copy only for BuildRenderLists, restoring the exact camera on post. Unavailable bindings leave native renderer untouched and log fallback. Verify native type/symbol binding diagnostics, map and shadow stability, tall objects, zoom/tilt extremes, disabled/stock camera, replay and performance.

- Keep icons upright default on: go-codes A-D, wait-for-clear and hold; distinguish non-directional action symbols from brackets and directional geometry. Preserve UVs, colors and native hit tests.
- Trooper status icons at feet default on: native five-entry status row only, not directional LOS/cover batches.
- Fixed world-size selection ring default on: 1.0 m diameter for selected/unselected/highlighted rings and neutral path endpoint; exclude GUI XY quads sharing textures.
- Deployment slot scaling uses camera-right probe only at verified scale call site, retains native recursive resizing/hit areas.
- Preserve independent switches and existing INI keys: Plugin/Enabled, Camera/ToggleKey, SmoothMousePan, KeepIconsUpright, StatusAtFeet, FixedSelectionRingSize. Enabled defaults true, toggle defaults Caps Lock.

## Interoperability

- Keep DLL Rake5000RTSCamera.dll, Tactical Orbit Camera manifest/display identity, and existing config identity. Recovered mod.xml has no ugcId; do not invent one. Preserve any installed Workshop ID on deployment.
- Preserve Rake5000.Settings.RTSCamera interface, R5K_SETTINGS_API_VERSION and shared mission settings options.
- Preserve exported bool DK2RTSCamera_PanToContact(float x,float z): main-thread activation, finite input, no direct game memory writes; 0.45 s pan, manual input cancels.
- Shared Modloader hooks must coexist with QOL camera/render/right-drag behavior. Test replay and map editor exclusion.

## Acceptance

- Build executes test_rts_math, test_window_bridge, test_upright_icons, test_selection_ring_passes, test_mouse_drag_filter. Extend tests for changed native contracts.
- Independently verify exact PE identity, symbol bindings, direct field offsets/types, ABI and caller/register evidence before enabling hooks; reject unsupported layouts. Do not infer a uniform address delta.
- Require symtest exit 0 and exact ready marker: Ready: Tactical Orbit Camera controls and contact-pan integration on 114.
- Report 1.12/1.13 separately; only package a 1.14 candidate after all native gates and tests pass.
- In-game test free/locked camera, motion and inputs, visual options, settings persistence, QOL integration, contact pan, replay, editor, resolution and mission changes. Preserve recovered removal of selection-ring tracing; after testing remove remaining temporary diagnostics, revalidate and smoke test before release.

## Silent update regression (114-B)

- Preserve the exact recovered 1.13 behavior and the separately validated 114-A bindings. The integer game version 114 is insufficient to identify a native image. Select the corresponding mapped PE identity before using any native RVA.
- Private central evidence run 46900790469 and focused camera run 46902886448 establish named locations, unchanged selected type layouts, and the changed camera-specific call contexts. 114-B status row retains R15 index but uses RSI count (not 114-A RDI); the bracket and action-icon calls must remain distinct. Only substitute the deployment unit-X probe, not the origin or other projection calls.
- Validate the exact EXE/PDB hash pair and native guard bytes, all four build paths, and exact source/validation/DLL hashes in the development receipt. No artifact for one 114 identity may be installed on another. Offline validation does not establish in-game rendering or multi-mod coexistence.

## Contact framing extension

- Preserve the existing legacy contact-pan export, timing, manual cancellation and all prior camera/input/visual behavior. The optional new export is restricted to the exact 114-B path. The native camera remains owned by the established TOC controller.
- If both actors fit the safe 10% viewport margin, leave the current pose unchanged. Otherwise minimize the ground-plane pan at the current distance. Only when needed and allowed, zoom out minimally, bounded by the current free/locked zoom limit. If both cannot fit, prioritize the enemy. Never automatically zoom in. No permanent contact tracking or return to an earlier pose.
- Keep yaw and pitch fixed throughout a synchronized pan/zoom, preserve the existing 0.45 s live smoothing, and retain adjusted distance and tilt after the transition. Explicit manual camera gestures and angle transitions take priority. Manual zoom, turn, pan, menu/focus loss and map transitions cancel adaptive framing; legacy behavior is unchanged.
- Run the shared matrix-based framing tests in the build. In game, verify both viewing modes, extreme tilt and rotation, resolution/aspect changes, zoom limits, optional zoom, no-pan cases, manual input cancellation and old Gameplay Tweaks interoperability. Verify Gameplay Tweaks also works with TOC disabled. Require the exact existing ready marker and native guards.
- Framing modes: preserve the old export as minimum movement, and verify the new mode export for balanced, enemy-biased and enemy-focused preferences. All dual-character modes share minimum zoom and the same safe viewport constraints. Reject invalid mode values. Test older Gameplay Tweaks compatibility and stock-camera fallback.
- Height-aware contact framing: require both origins and points 1.9 m above them to fit in the safe viewport, using minimum zoom and mode-specific torso focal preferences. Preserve enemy-only legacy pan. At zoom limits, prioritize the full enemy vertical segment, then torso. Verify shallow tilt, rotation, close zoom, disabled auto zoom, and both stock-camera and TOC paths.

## Grey fog seam diagnostic (1.0.30-dev)

Reuse GIBe's validated 114-B RenderGame/ActualDrawCall/DrawVertexArray and RequestShader trace contracts (GIBe 56ed6fcb48e7ca1076bb189419932e4b017a022c). Ctrl+Alt+F9 captures a single cursor pixel per manually triggered frame; trace default-framebuffer colour and available stencil, all colour changes and scoped volumetric FOV draw state, raw draw arguments, viewport/scissor/depth/blend/stencil state and native shader attribution. Preserve original draw execution and all read framebuffer/read buffer/pixel pack state; no readbacks or per-draw logging outside a requested frame. Optional exact native binding failures leave TOC rendering functional. Compare both sides of the seam at unchanged camera pose, preferably with GIB/GIBe disabled; no fog rendering change yet. Remove diagnostics before release. Local installation and capture only.

## Grey fog seam correction candidate (1.0.31-dev)

Paired runtime traces on 114-B at identical pose (zoom 68.682, pitch -34.093, yaw 10.500) showed stencil 32 on both sides. The final RenderVolumetricHumanFOV draw (return RVA 0x147bae, arg1=0, arg2=6, unified shader flags 0) multiplied one pixel 5e5958 to 433f3f and left the other 4c4542 unchanged. Native depth test GL_GEQUAL, depth writes disabled, stencil GL_EQUAL/ref0/mask0xf and blend GL_DST_COLOR/GL_SRC_COLOR. Candidate bypasses depth testing only for that draw, within an active owned mission camera, default framebuffer and matching state; restores the previously enabled test immediately on post, independently of manual diagnostic capture. No change to the volume construction calls at 0x147229/0x1472b8, stencil/blend policy, or visibility semantics. Unknown state and inactive/disabled TOC retain vanilla behavior. Verify both sides of seam, current visibility, unexplored black fog, revealed grey fog, map perimeter/background, elevated objects, stock/locked views, GIB/GIBe compatibility, AA modes and prior camera features. Manual Ctrl+Alt+F9 trace should show depth=0 for the final draw only; if the seam persists, investigate quad geometry coverage rather than changing stencil classification. Local build and in-game validation only.

## Grey fog coverage candidate (1.0.32-dev)

User observed no seam improvement with 1.0.31-dev; log confirms depth disabled for 0x147bae. Revert that override. Read-only archived 114-B PE disassembly (dk2-symbol-checks investigation/114-b-9847f612, EXE blob a95ddce2beeab574ba357d54a5c689a8d128623c) establishes native stack vertex construction at 0x14793e..0x1479fb: map width/height at renderer+0x230/0x234, bottom/top at +0x238/+0x23c, plane Y=bottom, half extents half map dimension plus top-bottom. Four 24-byte interleaved vertices with positions (-X,Y,+Z),(+X,Y,+Z),(+X,Y,-Z),(-X,Y,-Z). DrawBufferObject at 0x1a9af0 called from 0x147ba9 with client attributes in r8 and six indices at stack arg4; three descriptor constants at 0x76bd30/0x76bd10/0x76bf90 and stride setup 0x147b85..0x147bae. Native uniforms upload renderer+0x558 view, +0x5dc projection, identity model. Fit the original horizontal plane to the actual viewport corner rays using the exact row-vector matrices; expand only, leave Y and all non-position bytes unchanged, restore native bytes on post. If any viewport plane intersection exceeds native clip depth, use only a temporary native program projection z column at just inside far depth, retaining depth test GEQUAL and excluding clear depth 1. Restore uniform before returning. Do not alter stencil construction or mask, blending, textures, shader source, camera projection or additional passes. Guard exact executable, renderer offsets, call bytes, descriptors, world quad, framebuffer, state and uniform. Upward rays or unsupported contracts fall back to native; manual trace remains. Validate seam at all tilt/zoom/yaw, existing scene/black fog/current visibility/map exterior, AA modes, GIB/GIBe, stock/locked cameras and previous rendering fixes. Local build and in-game validation only.
