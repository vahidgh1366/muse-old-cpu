# Muse for old Windows systems — unofficial compatibility build installer
# Usage:
#   irm https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/windows/install.ps1 | iex
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$repo = 'vahidgh1366/muse-old-cpu'
$zipUrl = "https://github.com/$repo/releases/latest/download/muse-windows-old-cpu.zip"
$work = Join-Path $env:TEMP ('muse-old-cpu-' + [Guid]::NewGuid().ToString('N'))
$zip = Join-Path $work 'muse-windows-old-cpu.zip'

New-Item -ItemType Directory -Path $work -Force | Out-Null
try {
    Write-Host 'Downloading Muse for old Windows systems...'
    Invoke-WebRequest -Uri $zipUrl -OutFile $zip -UseBasicParsing
    Expand-Archive -LiteralPath $zip -DestinationPath $work -Force
    $setup = Join-Path $work 'Muse-Setup.exe'
    if (-not (Test-Path -LiteralPath $setup)) { throw 'Muse-Setup.exe was not found in the downloaded ZIP.' }
    Write-Host 'Starting Muse Setup...'
    Start-Process -FilePath $setup -Wait
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
