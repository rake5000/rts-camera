# Tactical Orbit Camera regression requirements

Reference: 14e207a9c051e1e963ea4a48d37a7a1860cebe76 (1.0.11, DK2 1.12). This is an audit reference, not yet an approved replacement for the previously working 1.13 installation. Recover/compare newer source before release.

## Input and movement

- Default Caps Lock (rebindable, unmodified non-repeat press) toggles free and locked viewing angles around the same ground anchor. Preserve free yaw/pitch on return; locked yaw snaps relative to initial heading, and locked zoom uses native height bounds.
- Q/E turn 45 degrees in free view; repeated turns accumulate, preserving compatible angular velocity. Shift uses faster rotation (0.45 vs 0.75 seconds nominal). Alt+Home resets initial orientation over one second.
- Wheel zoom uses 0.85 per notch; Ctrl bypasses interception. Middle drag pans around a fixed ground hit; Alt+middle drag rotates/tilts in free view. Switching to Alt during a pan transitions to rotation.
- WASD smooth ground pan, Shift precision (0.4 speed), Ctrl bypass. Smooth mouse drag default on, settle within 0.10 seconds.
- Preserve native forwarding exactly once for unconsumed events and consumption of matching key/middle releases. No independent permanent window subclass. Release capture on focus loss, cancel, relevant Alt release, disable/editor/mission transitions. Preserve menu/modal capture gating, foreground ownership, map ownership and native-free-camera exclusion.
- Do not let native camera updates overwrite the authoritative pose; preserve locked-view render-entry correction, native matrix/projection refresh, viewport changes and mission transitions.

## Visual behavior

- Keep icons upright default on: go-codes A-D, wait-for-clear and hold; distinguish non-directional action symbols from brackets and directional geometry. Preserve UVs, colors and native hit tests.
- Trooper status icons at feet default on: native five-entry status row only, not directional LOS/cover batches.
- Fixed world-size selection ring default on: 1.0 m diameter for selected/unselected/highlighted rings and neutral path endpoint; exclude GUI XY quads sharing textures.
- Deployment slot scaling uses camera-right probe only at verified scale call site, retains native recursive resizing/hit areas.
- Preserve independent switches and existing INI keys: Plugin/Enabled, Camera/ToggleKey, SmoothMousePan, KeepIconsUpright, StatusAtFeet, FixedSelectionRingSize. Enabled defaults true, toggle defaults Caps Lock.

## Interoperability

- Keep DLL Rake5000RTSCamera.dll, published mod identity and Workshop ID (verify against installed version), and existing config identity.
- Preserve Rake5000.Settings.RTSCamera interface, R5K_SETTINGS_API_VERSION and shared mission settings options.
- Preserve exported bool DK2RTSCamera_PanToContact(float x,float z): main-thread activation, finite input, no direct game memory writes; 0.45 s pan, manual input cancels.
- Shared Modloader hooks must coexist with QOL camera/render/right-drag behavior. Test replay and map editor exclusion.

## Acceptance

- Build executes test_rts_math, test_window_bridge, test_upright_icons, test_selection_ring_passes, test_mouse_drag_filter. Extend tests for changed native contracts.
- Independently verify exact PE identity, symbol bindings, direct field offsets/types, ABI and caller/register evidence before enabling hooks; reject unsupported layouts. Do not infer a uniform address delta.
- Require symtest exit 0 and exact ready marker: Ready: current camera controls and contact-pan integration.
- Report 1.12/1.13 separately; only package a 1.14 candidate after all native gates and tests pass.
- In-game test free/locked camera, motion and inputs, visual options, settings persistence, QOL integration, contact pan, replay, editor, resolution and mission changes. After testing remove temporary diagnostics, revalidate and smoke test before release.
