param([Parameter(Mandatory=$true)][string]$NativeBinary)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$tmp = Join-Path ([IO.Path]::GetTempPath()) ('nativeai launcher test ' + [guid]::NewGuid().ToString('N'))
try {
    $bin = Join-Path $tmp 'bin'
    New-Item -ItemType Directory -Force -Path $bin | Out-Null
    Copy-Item -LiteralPath (Join-Path $root 'run.cmd') -Destination $tmp
    Copy-Item -LiteralPath $NativeBinary -Destination (Join-Path $bin 'nativeai.exe')
    # Deliberate executable fixture, not a real engine. No inference.
    Copy-Item -LiteralPath $NativeBinary -Destination (Join-Path $bin 'llama-cli.exe')
    Set-Content -LiteralPath (Join-Path $tmp 'PORTABLE.txt') -Value 'test fixture'
    Set-Content -LiteralPath (Join-Path $tmp 'build.cmd') -Value '@exit /b 99'
    $result = & (Join-Path $tmp 'run.cmd') --version
    if ($LASTEXITCODE -ne 0 -or $result -ne '0.0.6') { throw 'Portable launcher failed.' }
    Remove-Item -LiteralPath (Join-Path $bin 'llama-cli.exe')
    & (Join-Path $tmp 'run.cmd') --version
    if ($LASTEXITCODE -eq 0) { throw 'Incomplete portable launch unexpectedly passed.' }
    Write-Output 'Windows launcher fixture checks: PASS (not inference)'
} finally {
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
}
