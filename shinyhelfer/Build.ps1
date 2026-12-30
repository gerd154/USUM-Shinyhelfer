$ErrorActionPreference = 'Stop'
function Get-SdkPath([string]$Path, [string]$Fallback) {
    if (!$Path) { return $Fallback }
    if ($Path -match '^/([a-zA-Z])/(.*)$') { return "$($Matches[1]):/$($Matches[2])" }
    if ($Path -match '^/opt/devkitpro(/.*)?$') { return "C:/devkitPro$($Matches[1])" }
    return $Path
}
$root = Get-SdkPath $env:DEVKITPRO 'C:/devkitPro'
$arm = Get-SdkPath $env:DEVKITARM (Join-Path $root 'devkitARM')
$gcc = Join-Path $arm 'bin/arm-none-eabi-gcc.exe'
$tool = Join-Path $root 'tools/bin/3gxtool.exe'
$ctru = Join-Path $root 'libctru'
foreach ($file in @($gcc, $tool, "$ctru/include/3ds.h", "$ctru/lib/libctru.a")) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Fehlt: $file" }
}
Push-Location $PSScriptRoot
try {
    & $gcc -nostartfiles -T 3gx.ld -march=armv6k -mtune=mpcore -marm -mfloat-abi=hard -mtp=soft -Os -Wall -Wextra -ffunction-sections -fdata-sections '-Wl,--gc-sections' -D__3DS__ "-I$ctru/include" start.s menu.c counter.c "-L$ctru/lib" -lctru -o USUM.elf
    if ($LASTEXITCODE -ne 0) { throw 'ARM-Build fehlgeschlagen.' }
    & $tool -s USUM.elf USUM.plgInfo USUM.3gx
    if ($LASTEXITCODE -ne 0) { throw '3GX-Erstellung fehlgeschlagen.' }
} finally {
    Pop-Location
}
