# Restore upright icons on DK2 1.15

## Confirmed gap

Current `modloader_ports/rts_camera.c` explicitly disables deployment scale and status-row corrections on 115, and `upright_action_glyph` has no 115 entry. Go-code letters and fixed selection rings use separately migrated hooks and still work. User reports deployment icons and waypoint icons fail to remain aligned during rotation; go-codes still align. This is separate from SSAO and fog.

## Focused local static investigation

Use the installed 115 EXE/PDB and the reviewed 114-B pair, no builds/CI. Compare the legacy behavior in `deployment_scale_pre`, `prepare_trooper_status`, `letter_quad_pre/post` against the 115 callers. Reuse the current 115 identity, RenderObject2D layout, and existing quad correction. Evidence from [115 calls.tsv](https://github.com/rake5000/dk2-symbol-checks/blob/dev/handover/115/calls.tsv) lists CALL instruction addresses (return RVA = call RVA + 5):

- `GameGUI::Deploy_Update` 0x12eeb0 now invokes `Math::ProjectToScreen` 0x252890 at 0x12ef3d, 0x12efc8, and 0x12f83d. Identify the origin and unit-X scale probes, the actual Vector3 argument/register and the result used by ResizeDeploySlot_Recursive; do not modify the ordinary deployment slot projection. Hook the exact unit-X probe, substitute camera-right vector as before. Verify call instruction bytes and ABI.
- `RenderPaths_BatchActionWaypoints` 0x181fa0 calls `RenderObject2D::UpdateRenderData` 0x1c8310 at 0x182537, 0x1826fa, 0x1831ad, 0x18334a, 0x1836eb, 0x1838af, 0x184122, 0x1842fd and 0x18454f. Compare 114-B bracket return 0x16f4b7 and action glyph return 0x16f64b with the 115 control flow, texture and quad setup. Identify only the non-directional action icon return, excluding brackets, aim sectors, proximity lines and animated directional geometry. Confirm dirty flag behavior during rotation and whether an additional waypoint caller needs the same treatment.
- `BatchLOSBlockerAndCoverAndROE` 0x17e470 calls UpdateRenderData at 0x17e779, 0x17e8fb, 0x17f13e, 0x17f4a9, 0x17f69f, 0x17f89d. Compare old 114-B status row return 0x16a2d6, verify the row index/count registers and foot origin; exclude directional cover/LOS draws. Restore the existing status-at-feet option only with the verified contract.

Return the verified return RVAs, argument/register mappings and short instruction windows plus rationale. Keep 114-B and earlier paths unchanged. Do not blanket-rotate every UpdateRenderData call. Tests: deployment portraits and hit targets during yaw/zoom/tilt; action icons upright while waypoint brackets and directional indicators retain their native orientation; go-codes unchanged; status row at feet and upright if enabled. No guess-based runtime patch in 1.0.53-dev.
