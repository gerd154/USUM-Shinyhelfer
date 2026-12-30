param([string]$Python = 'python')
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $version = (& $Python -c 'import main; print(main.VERSION)')
    if ($LASTEXITCODE -ne 0 -or $version -notmatch '^\d+\.\d+\.\d+$') { throw 'Python oder Version prüfen.' }
    $env:PYINSTALLER_CONFIG_DIR = Join-Path $PSScriptRoot 'build/cache'
    & $Python -m PyInstaller --noconfirm --clean --log-level WARN --onefile --windowed --icon "$PSScriptRoot/manager.ico" --add-data "$PSScriptRoot/manager.ico;." --add-data "$PSScriptRoot/catalog.json;." --name "SH SD-Karten Manager $version" --distpath build/dist --workpath build/obj --specpath build main.py
    if ($LASTEXITCODE -ne 0) { throw 'EXE-Erstellung fehlgeschlagen.' }
} finally {
    Pop-Location
}
