@echo off
rem Builds LeaveretsQoL.asi (Standalone GTA VI 1.0.2.1 plugin for VISE / ViceHook).
rem Usage:
rem   build.bat              Build dist\LeaveretsQoL.asi (auto-downloads ViceHook SDK if missing)
rem   build.bat --update-sdk Re-download the latest ViceHook SDK headers into build\vicehook\inc
setlocal
cd /d "%~dp0"

set "FORCE_SDK=0"
if /i "%~1"=="--update-sdk" set "FORCE_SDK=1"

where cl >nul 2>&1 && goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (
    echo Visual Studio C++ Build Tools not found.
    exit /b 1
)
call "%VCVARS%" >nul
where cl >nul 2>&1 || (
    echo cl.exe is still not available after vcvars64.bat.
    exit /b 1
)
:have_cl

if not exist build mkdir build
if not exist dist mkdir dist

rem Resolve ViceHook SDK headers:
rem   1) Explicit VICEHOOK_INC environment variable (if set and valid)
rem   2) Local cached SDK in build\vicehook\inc (auto-downloaded from 0x000NULL/vicehook releases)
set "VH_INC="
if defined VICEHOOK_INC (
    if exist "%VICEHOOK_INC%\natives.h" (
        if "%FORCE_SDK%"=="0" set "VH_INC=%VICEHOOK_INC%"
    )
)

if not defined VH_INC (
    set "VH_INC=%~dp0build\vicehook\inc"
)

if "%FORCE_SDK%"=="1" goto fetch_sdk
if not exist "%VH_INC%\natives.h" goto fetch_sdk
goto have_sdk

:fetch_sdk
echo Downloading latest ViceHook SDK from GitHub (0x000NULL/vicehook)...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue';" ^
  "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12;" ^
  "$rel = Invoke-RestMethod -Uri 'https://api.github.com/repos/0x000NULL/vicehook/releases/latest' -TimeoutSec 30 -Headers @{ 'User-Agent' = 'leaverets-qol-build' };" ^
  "$ver = ([string]$rel.tag_name).TrimStart('v');" ^
  "$want = 'ViceHook-' + $ver + '-windows-x64.zip';" ^
  "$zipAsset = $rel.assets | Where-Object { $_.name -eq $want } | Select-Object -First 1;" ^
  "$shaAsset = $rel.assets | Where-Object { $_.name -eq ($want + '.sha256') } | Select-Object -First 1;" ^
  "if (-not $zipAsset) { throw ('Release asset not found: ' + $want) }" ^
  "$tmp = Join-Path $env:TEMP ('leaverets-qol-vh-' + $ver);" ^
  "if (Test-Path -LiteralPath $tmp) { Remove-Item -Recurse -Force -LiteralPath $tmp }" ^
  "New-Item -ItemType Directory -Force -Path $tmp | Out-Null;" ^
  "$zip = Join-Path $tmp $want;" ^
  "Invoke-WebRequest -UseBasicParsing -Uri $zipAsset.browser_download_url -OutFile $zip -TimeoutSec 180;" ^
  "if ($shaAsset) {" ^
  "  $shaFile = $zip + '.sha256';" ^
  "  Invoke-WebRequest -UseBasicParsing -Uri $shaAsset.browser_download_url -OutFile $shaFile -TimeoutSec 60;" ^
  "  $expect = ((Get-Content -LiteralPath $shaFile -Raw).Trim() -split '\s+')[0].ToLower();" ^
  "  $got = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLower();" ^
  "  if ($got -ne $expect) { throw ('SHA-256 mismatch for ' + $want + ': got ' + $got + ', expected ' + $expect) }" ^
  "}" ^
  "$ext = Join-Path $tmp 'out';" ^
  "Expand-Archive -LiteralPath $zip -DestinationPath $ext -Force;" ^
  "$incSrc = Join-Path $ext 'SDK\inc';" ^
  "if (-not (Test-Path -LiteralPath (Join-Path $incSrc 'natives.h'))) { throw 'SDK\inc\natives.h not found in ViceHook release archive' }" ^
  "$dst = Join-Path '%~dp0build' 'vicehook';" ^
  "if (Test-Path -LiteralPath $dst) { Remove-Item -Recurse -Force -LiteralPath $dst }" ^
  "New-Item -ItemType Directory -Force -Path (Join-Path $dst 'inc') | Out-Null;" ^
  "Get-ChildItem -LiteralPath $incSrc -File | Copy-Item -Destination (Join-Path $dst 'inc') -Force;" ^
  "Set-Content -LiteralPath (Join-Path $dst 'VERSION') -Value $rel.tag_name -Encoding ASCII;" ^
  "Remove-Item -Recurse -Force -LiteralPath $tmp;" ^
  "Write-Host ('Cached ViceHook SDK ' + $rel.tag_name + ' in build\vicehook\inc')"
if errorlevel 1 (
    echo Failed to download ViceHook SDK. You can also set VICEHOOK_INC to a local SDK\inc folder.
    exit /b 1
)
set "VH_INC=%~dp0build\vicehook\inc"

:have_sdk
if not exist "%VH_INC%\natives.h" (
    echo Missing %VH_INC%\natives.h
    exit /b 1
)

rem Import ONLY universal ViceHook functions present in VISE and standalone ViceHook.
(
    echo LIBRARY ViceHook
    echo EXPORTS
    echo     scriptRegister
    echo     scriptUnregister
    echo     scriptWait
    echo     keyboardHandlerRegister
    echo     keyboardHandlerUnregister
    echo     nativeInit
    echo     nativePush64
    echo     nativeCall
    echo     nativeExists
    echo     showNotification
    echo     logLine
) > build\ViceHook_compat.def

lib /nologo /machine:x64 /def:build\ViceHook_compat.def /out:build\ViceHook_compat.lib >nul
if errorlevel 1 exit /b 1

cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS ^
    /I"%VH_INC%" /Isrc ^
    /Fo:build\ ^
    src\json.cpp src\keys.cpp src\icons.cpp src\colors.cpp src\ttpf.cpp src\blip_preview.cpp src\map_zoom.cpp src\responsive_minimap.cpp src\permanent_hud.cpp src\reduce_ui_blur.cpp src\hud_reveal_toggle.cpp src\background_eco.cpp src\update_checker.cpp src\text_input.cpp src\config.cpp src\marker_store.cpp src\main.cpp ^
    /Fe:dist\LeaveretsQoL.asi ^
    /link /NOLOGO build\ViceHook_compat.lib user32.lib
if errorlevel 1 exit /b 1

del /q dist\LeaveretsQoL.exp dist\LeaveretsQoL.lib 2>nul
echo Built dist\LeaveretsQoL.asi
exit /b 0
