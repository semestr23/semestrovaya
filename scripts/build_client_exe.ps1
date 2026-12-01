$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root

if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
    throw 'python not found in PATH; install Python 3.10+ (python.org build with tkinter)'
}

& python -m PyInstaller --version 2>$null | Out-Null
if ($LASTEXITCODE -ne 0) {
    Write-Host 'PyInstaller not found, installing...'
    & python -m pip install --disable-pip-version-check pyinstaller
    if ($LASTEXITCODE -ne 0) { throw 'pyinstaller install failed' }
}

$args2 = @(
    '--noconfirm', '--clean', '--onefile', '--windowed',
    '--name', 'RiskLiteClient',
    '--paths', 'client-python',
    '--distpath', 'dist',
    '--workpath', 'build/pyinstaller',
    '--specpath', 'build/pyinstaller',
    '--hidden-import', 'ui.gui',
    '--hidden-import', 'ui.console',
    '--hidden-import', 'client.app',
    '--hidden-import', 'game.state',
    '--hidden-import', 'game.map',
    '--hidden-import', 'net.client',
    '--hidden-import', 'net.framing',
    'client-python/main.py'
)

& python -m PyInstaller @args2
if ($LASTEXITCODE -ne 0) { throw 'pyinstaller build failed' }

$exe = Join-Path $root 'dist/RiskLiteClient.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw 'exe not produced' }

$size = [math]::Round((Get-Item -LiteralPath $exe).Length / 1MB, 1)
Write-Host "built $exe ($size MB)"
