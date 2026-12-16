# Tactical Orbit Camera 1.0.55-dev icon contracts

Compared both EXE/PDB pairs against the 114-B and 115 SHA-256 entries in dk2-symbol-checks handover/115/identity.json. Addresses below are hexadecimal RVAs. The native checks cover the three direct calls. Return addresses follow the five-byte calls.

## Deployment

114-B returned to 11dc5b through GameGUI::ConvertMapToGUICoords with R8 as input. On 115, Deploy_Update calls Math::ProjectToScreen at 252890 directly. RCX points to the result, RDX to the Vector3, R8 and R9 carry matrix pointers and the viewport is argument five.

    12ef49 lea rdx,[rsp+30h]
    12ef55 lea rcx,[rbp+130h]
    12ef97 mov qword ptr [rsp+30h],3f800000h
    12efa0 mov dword ptr [rsp+38h],0
    12efc8 e8 c3 38 12 00   call 252890
    12efd4 movss xmm7,[rbp+130h]
    12f019 subss xmm7,xmm6
    12f92d mulss xmm1,xmm7
    12f931 call ResizeDeploySlot_Recursive

Only return 12efcd substitutes camera right. The origin return 12ef42 supplies the reference X in XMM6. Slot projection returns to 12f842 unchanged.

## Waypoints

114-B bracket 16f4b7 and glyph 16f64b map to 184127 and 184302. Both versions test waypoint flag 10h at +224h and select the override or texture +38h/+3ch. RCX is the stack RenderObject2D. Dirty is set on each pass before texture equality can skip the binding.

    1841f9 mov byte ptr [rbp+20h],1
    18428f test byte ptr [r14+224h],10h
    1842c1 mov esi,[rsi+3ch]
    1842f9 lea rcx,[rbp+10h]
    1842fd e8 0e 40 04 00   call 1c8310

No second matching caller. The two GetFOVBoundingLines paths draw directional pairs, and the 1831b2/18334f pair uses GetLookAtDir with action-indexed texture tables and a direction-dependent basis. The last draw at 184554 uses a separate object. Keep these native.

## Status

BatchLOSBlockerAndCoverAndROE saves RCX in RBX at 17e49d. Foot XYZ starts at +6c, with X and Z loaded at 17f003 and 17f009. The five-entry row formerly returned to 16a2d6 with R15D/ESI. On 115 the count is EDI. RSI holds the batch.

    17f044 mov r14d,[rbp+r15*4+88h]
    17f13a lea rcx,[rbp-60h]
    17f13e e8 cd 91 04 00   call 1c8310
    17f234 inc r15d
    17f237 cmp r15d,edi

Only return 17f143 uses the status layout and basis. Test portrait size and hit targets through rotation, zoom and tilt, glyphs versus directional indicators, go-codes, rings and both status options in game.

## Validation

1.0.55-dev: user reported PASS for deployment portraits and click targets, waypoint action icons, directional indicators, trooper status at feet, go-codes and rings, and all three AA modes. The icon migration is complete. 1.0.56-dev retains the verified contracts unchanged.
