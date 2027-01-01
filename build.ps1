[CmdletBinding()]
param([string]$Zig='zig',[string]$GameFolder,[string]$Symtest)
$ErrorActionPreference='Stop'
if ([bool]$GameFolder -ne [bool]$Symtest) { throw 'Supply both -GameFolder and -Symtest for offline loader validation.' }
$output=Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$binary=Join-Path $output 'Rake5000RTSCamera.dll'
& $Zig cc -shared -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror (Join-Path $PSScriptRoot 'modloader_ports/rts_camera.c') -o $binary -luser32 -lopengl32
if ($LASTEXITCODE -ne 0) { throw 'RTS Camera build failed.' }

$tests=@(
 'rts_camera/test_rts_math.c',
 'rts_camera/test_contact_framing.c',
 'rts_camera/test_crd_ownership.c',
 'modloader_ports/test_window_bridge.c',
 'modloader_ports/test_upright_icons.c',
 'modloader_ports/test_selection_ring_passes.c',
 'modloader_ports/test_mouse_drag_filter.c',
 'modloader_ports/test_replay_settings_button.c'
)
foreach ($test in $tests) {
 $exe=Join-Path $output ([IO.Path]::GetFileNameWithoutExtension($test)+'.exe')
 & $Zig cc -target x86_64-windows-gnu -O0 -Wall -Wextra -Werror (Join-Path $PSScriptRoot $test) -o $exe -luser32 -lopengl32
 if ($LASTEXITCODE -ne 0) { throw "Test build failed: $test" }
 & $exe
 if ($LASTEXITCODE -ne 0) { throw "Test failed: $test" }
}
if ($Symtest) {
 & $Symtest $GameFolder $binary
 if ($LASTEXITCODE -ne 0) { throw 'Offline loader validation failed.' }
}

$package = Join-Path $output 'package'
New-Item -ItemType Directory -Force -Path $package | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'mod.xml') -Destination $package -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LICENSE') -Destination $package -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'PolyForm-Noncommercial-1.0.0.txt') -Destination $package -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'enemy_autopause/sdk/LICENSE') -Destination (Join-Path $package 'LICENSE-Modloader-SDK.txt') -Force

$settingsAssets = @(
 'gui/toc_replay_settings.xml',
 'textures/gui/toc_settings_normal.tga',
 'textures/gui/toc_settings_hover.tga'
)
foreach ($relative in $settingsAssets) {
 $destination = Join-Path $package $relative
 New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot "package/$relative") -Destination $destination -Force
}
