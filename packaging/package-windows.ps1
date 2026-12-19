param(
    [Parameter(Mandatory=$true)][string]$Engine,
    [Parameter(Mandatory=$true)][string]$Notices,
    [string]$RuntimeDir = '',
    # Optional static Vulkan llama-cli; it needs only vulkan-1.dll, which the GPU driver installs.
    [string]$VulkanEngine = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$native = Join-Path $root 'build-windows\Release\nativeai.exe'
if (!(Test-Path -LiteralPath $native -PathType Leaf)) { throw 'Run build.cmd first.' }
$Engine = (Resolve-Path -LiteralPath $Engine).Path
if (!(Test-Path -LiteralPath $Engine -PathType Leaf) -or [IO.Path]::GetExtension($Engine) -ne '.exe') { throw 'Supply a trusted local llama-cli.exe.' }
$Notices = (Resolve-Path -LiteralPath $Notices).Path
if (!(Test-Path -LiteralPath $Notices -PathType Container)) { throw 'Supply redistribution notices directory.' }
$noticeFiles = @(Get-ChildItem -LiteralPath $Notices -Recurse -Force)
if (!($noticeFiles | Where-Object { !$_.PSIsContainer })) { throw 'Notices directory is empty.' }
if ($noticeFiles | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint }) { throw 'Unsafe notices tree.' }
if ($RuntimeDir) { $RuntimeDir = (Resolve-Path -LiteralPath $RuntimeDir).Path }
else { $RuntimeDir = Split-Path -Parent $Engine }
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
$dumpbin = (Get-Command dumpbin.exe -ErrorAction Stop).Source
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$stage = Join-Path $dist ('.package-' + [guid]::NewGuid().ToString('N'))
$pkg = Join-Path $stage 'NativeAI-Windows-x64'
$bin = Join-Path $pkg 'bin'
try {
    New-Item -ItemType Directory -Path $bin -Force | Out-Null
    Copy-Item -LiteralPath $native -Destination (Join-Path $bin 'nativeai.exe')
    Copy-Item -LiteralPath $Engine -Destination (Join-Path $bin 'llama-cli.exe')
    if ($VulkanEngine) {
        $VulkanEngine = (Resolve-Path -LiteralPath $VulkanEngine).Path
        if ([IO.Path]::GetExtension($VulkanEngine) -ne '.exe') { throw 'Supply a trusted local Vulkan llama-cli.exe.' }
        Copy-Item -LiteralPath $VulkanEngine -Destination (Join-Path $bin 'llama-cli-vulkan.exe')
    }
    Copy-Item -LiteralPath (Join-Path $root 'run.cmd') -Destination $pkg
    $ui = Join-Path $pkg 'ui'
    New-Item -ItemType Directory -Path $ui | Out-Null
    Copy-Item -LiteralPath (Join-Path $root 'ui\index.html') -Destination $ui
    Copy-Item -LiteralPath (Join-Path $root 'ui\web-bridge.js') -Destination $ui
    Copy-Item -LiteralPath (Join-Path $root 'README.md') -Destination $pkg
    Copy-Item -LiteralPath (Join-Path $root 'docs\PACKAGING.md') -Destination $pkg
    Copy-Item -LiteralPath $Notices -Destination (Join-Path $pkg 'notices') -Recurse
    & $cmake "-DSTAGE=$bin" "-DENGINE_DIR=$(Split-Path -Parent $Engine)" "-DRUNTIME_DIR=$RuntimeDir" "-DDUMPBIN=$dumpbin" -P (Join-Path $PSScriptRoot 'windows-deps.cmake')
    if ($LASTEXITCODE -ne 0) { throw 'Runtime dependency scan failed.' }
    Set-Content -LiteralPath (Join-Path $pkg 'PORTABLE.txt') -Value "NativeAI portable local build`nOS=Windows`nArchitecture=x64" -Encoding ASCII
    # Stage smoke test; do not mistake it for physical inference validation.
    & (Join-Path $bin 'nativeai.exe') --version
    if ($LASTEXITCODE -ne 0) { throw 'NativeAI staged smoke test failed.' }
    & (Join-Path $bin 'llama-cli.exe') --version
    if ($LASTEXITCODE -ne 0) { throw 'Engine staged smoke test failed.' }
    $manifest = @(Get-ChildItem -LiteralPath $pkg -Recurse -File | Sort-Object FullName | ForEach-Object {
        $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        "$hash  $($_.FullName.Substring($pkg.Length + 1).Replace('\','/'))"
    })
    Set-Content -LiteralPath (Join-Path $pkg 'SHA256SUMS') -Value $manifest -Encoding UTF8
    $archive = Join-Path $stage 'NativeAI-Windows-x64.zip'
    Compress-Archive -LiteralPath $pkg -DestinationPath $archive
    $out = Join-Path $dist ('NativeAI-Windows-x64-' + [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssZ') + '.zip')
    [IO.File]::Move($archive, $out)
    Write-Output "Local package: $out"
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
}
