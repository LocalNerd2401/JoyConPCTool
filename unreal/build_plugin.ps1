# Builds the Unreal plugin into dist\JoyConInput, ready to copy into a project's Plugins folder.
#   powershell -ExecutionPolicy Bypass -File unreal\build_plugin.ps1
param([string]$Engine)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot
$plugin = "$PSScriptRoot\JoyConInput"
$library = "$plugin\Source\ThirdParty\JoyConCore"
$build = "$root\out\unreal"

if (-not $Engine) {
	$installed = Get-Content "$env:ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat" -Raw | ConvertFrom-Json
	$Engine = ($installed.InstallationList | Where-Object AppName -eq 'UE_5.8').InstallLocation
}
if (-not (Test-Path "$Engine\Engine\Build\BatchFiles\RunUAT.bat")) { throw "Unreal Engine 5.8 wasn't found. Add -Engine followed by its folder." }

# --- The controller library. Unreal may pick an older compiler than Visual Studio does, and a library only works
# with the same compiler or a newer one, so this uses the oldest one Unreal 5.8 accepts if it's installed.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -version '[17,18)' -products * -property installationPath
$toolset = if (Test-Path "$vs\VC\Tools\MSVC\14.38*") { '-vcvars_ver=14.38' } else { '' }
$tools = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake"
$script = "$env:TEMP\joycon_library.bat"
@"
@echo off
call "$vs\VC\Auxiliary\Build\vcvars64.bat" $toolset || exit /b 1
"$tools\CMake\bin\cmake.exe" -S "$root" -B "$build" -G Ninja -DCMAKE_MAKE_PROGRAM="$($tools.Replace('\', '/'))/Ninja/ninja.exe" -DCMAKE_BUILD_TYPE=Release -DJOYCONHUB_BUILD_APP=OFF || exit /b 1
"$tools\CMake\bin\cmake.exe" --build "$build" --target JoyConCore hidapi_winapi || exit /b 1
if not exist "$library\Win64" mkdir "$library\Win64"
for /r "$build" %%f in (*hidapi*.lib) do set HIDAPI=%%f
lib /nologo /out:"$library\Win64\JoyConCore.lib" "$build\core\JoyConCore.lib" "%HIDAPI%" || exit /b 1
"@ | Set-Content $script -Encoding Default
& cmd /c "`"$script`""
if ($LASTEXITCODE) { throw 'The controller library failed to build.' }

New-Item -ItemType Directory -Force "$library\include", "$library\licenses" | Out-Null
Copy-Item "$root\core\include\JoyConCore" "$library\include" -Recurse -Force
Copy-Item "$build\_deps\gamepadmotion-src\LICENSE" "$library\licenses\GamepadMotionHelpers.txt" -Force
Copy-Item "$build\_deps\hidapi-src\LICENSE-bsd.txt" "$library\licenses\hidapi.txt" -Force

# --- The plugin. Built in a short folder, because Unreal's file paths get too long otherwise.
$package = "$env:TEMP\JoyConPlugin"
if (Test-Path $package) { Remove-Item $package -Recurse -Force }
& "$Engine\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin "-Plugin=$plugin\JoyConInput.uplugin" "-Package=$package" -TargetPlatforms=Win64 -Rocket
if ($LASTEXITCODE) { throw 'The plugin failed to build.' }

$result = "$root\dist\JoyConInput"
if (Test-Path $result) { Remove-Item $result -Recurse -Force }
New-Item -ItemType Directory -Force $result | Out-Null
Get-ChildItem $package | Copy-Item -Destination $result -Recurse
Remove-Item "$result\Binaries\Win64\*.pdb" # only for debugging, and by far the biggest file
Copy-Item "$PSScriptRoot\README.md" $result

# Unreal drops this setting while packaging. Without it, Blueprint-only games are packaged without the plugin.
$descriptor = "$result\JoyConInput.uplugin"
(Get-Content $descriptor -Raw).Replace('"CanContainContent"', "`"EnabledByDefault`": false,`r`n`t`"CanContainContent`"") |
	Set-Content $descriptor -Encoding Ascii

Remove-Item $package, $script -Recurse -Force
"Done: $result"
