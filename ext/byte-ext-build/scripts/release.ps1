# byte-external release script.
#
# Usage (from byte-ext-build/):
#   pwsh scripts/release.ps1 -Version 1.0.1 -ExternalExe "C:\path\to\Byte.exe"
#
#   -Version         <string>   REQUIRED. Release tag. v<version> is written to GitHub Releases.
#   -ExternalExe     <path>     REQUIRED. The built Byte External payload exe (output of
#                                 msbuild on Downloads\Byte External\Byte.vcxproj). Will be
#                                 renamed to ByteExternal.exe inside the release.
#   -SkipBuild                   Skip msbuild — assume Launcher / Installer are already built.
#   -SkipPublish                 Build, hash, stage into release/vX.Y.Z, but don't push to GitHub.
#   -NoManifest                  Skip the api/index.js patch and the vercel deploy.
#
# What it does, in order:
#   1. msbuild Launcher + Installer in Release/x64 (unless -SkipBuild).
#   2. Stages the three artifacts in byte-ext-build/release/v<version>/. The launcher
#      UI is compiled into ByteExternalLauncher.exe, so there is no UI zip; the
#      manifest's ui_* fields are left alone for 1.0.0 launchers that still read them.
#   3. Computes SHA-256 for each file. Writes release/v<version>/SHA256SUMS.
#   4. Rewrites byte-api-update/api/index.js with new URLs + hashes.
#   5. git-tags byte-ext-public main as v<version>, creates a GitHub Release, uploads
#      all three files + SHA256SUMS via the GitHub REST API.
#   7. Prints a HEAD check of every published URL so stale CDN hits are visible.
#
# Secrets this script reads (never printed):
#   - GitHub token from `git credential fill` (default credential manager; the same one
#     `git push` uses). Scope needed: repo write.
#   - Vercel token from `%AppData%\com.vercel.cli\Data\auth.json` ("token" field).

[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)] [string] $Version,
    [Parameter(Mandatory=$true)] [string] $ExternalExe,
    [switch] $SkipBuild,
    [switch] $SkipPublish,
    [switch] $NoManifest
)

$ErrorActionPreference = 'Stop'

$Root        = Split-Path -Parent $PSScriptRoot
$BuildDir    = Join-Path $Root 'build'
$ReleaseDir  = Join-Path $Root "release\v$Version"
$ApiFile     = Join-Path (Split-Path -Parent $Root) '..\Downloads\byte-api-update\api\index.js'
$PublicRepo  = 'user9127/byte-ext-public'
$Owner       = 'user9127'

Write-Host "release v$Version" -ForegroundColor Cyan

# The launcher self-updates whenever the manifest's launcher_version is newer
# than the version baked into its exe. If the two differ, every launcher
# re-downloads itself on every start, forever.
$netHpp = Get-Content (Join-Path $Root 'Launcher\src\net.hpp') -Raw
if ($netHpp -notmatch 'kLauncherVersion\s*=\s*"([^"]+)"') { throw "kLauncherVersion not found in Launcher/src/net.hpp" }
if ($Matches[1] -ne $Version) {
    throw "Launcher/src/net.hpp has kLauncherVersion = `"$($Matches[1])`" but -Version is $Version. Bump net.hpp (and Launcher/resources.rc) first."
}

# -----------------------------------------------------------------------------
# 1. Build
# -----------------------------------------------------------------------------
if (-not $SkipBuild) {
    $cmake = (Get-Command cmake -ErrorAction SilentlyContinue)?.Source
    if (-not $cmake) {
        $cmake = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    }
    & $cmake -S $Root -B $BuildDir -G 'Visual Studio 17 2022' -A x64 | Out-Null
    & $cmake --build $BuildDir --config Release --parallel
    if ($LASTEXITCODE) { throw "cmake build failed" }
}

if (-not (Test-Path $ExternalExe)) {
    throw "External payload not found at $ExternalExe. Build Byte External's Byte.vcxproj first."
}

# -----------------------------------------------------------------------------
# 2-4. Stage + zip + hash
# -----------------------------------------------------------------------------
New-Item -ItemType Directory -Force -Path $ReleaseDir | Out-Null
Copy-Item (Join-Path $BuildDir 'Launcher\Release\ByteExternalLauncher.exe') "$ReleaseDir\" -Force
Copy-Item (Join-Path $BuildDir 'Installer\Release\ByteExtInstaller.exe')    "$ReleaseDir\" -Force
Copy-Item $ExternalExe (Join-Path $ReleaseDir 'ByteExternal.exe') -Force

$Artifacts = @(
    'ByteExternalLauncher.exe',
    'ByteExtInstaller.exe',
    'ByteExternal.exe'
)
$Hashes = @{}
$Lines = @()
foreach ($f in $Artifacts) {
    $p = Join-Path $ReleaseDir $f
    $h = (Get-FileHash $p -Algorithm SHA256).Hash.ToLower()
    $Hashes[$f] = $h
    $Lines += "$h  $f"
    Write-Host "  $h  $f"
}
Set-Content (Join-Path $ReleaseDir 'SHA256SUMS') ($Lines -join "`n") -NoNewline

# -----------------------------------------------------------------------------
# 5. Rewrite manifest
# -----------------------------------------------------------------------------
if (-not $NoManifest -and (Test-Path $ApiFile)) {
    $txt = Get-Content $ApiFile -Raw
    $txt = $txt -replace '(?s)(external_version:\s+")[^"]+(")',   "`$1$Version`$2"
    $txt = $txt -replace '(?s)(launcher_version:\s+")[^"]+(")',   "`$1$Version`$2"
    $txt = $txt -replace '(external_sha256:\s+")[^"]*(")',        "`$1$($Hashes['ByteExternal.exe'])`$2"
    $txt = $txt -replace '(launcher_sha256:\s+")[^"]*(")',        "`$1$($Hashes['ByteExternalLauncher.exe'])`$2"
    $txt = $txt -replace '(releases/download/v)[^/]+(/ByteExternal\.exe)',          "`$1$Version`$2"
    $txt = $txt -replace '(releases/download/v)[^/]+(/ByteExternalLauncher\.exe)',  "`$1$Version`$2"
    Set-Content $ApiFile $txt -NoNewline
    Write-Host "Rewrote $ApiFile"
}

if ($SkipPublish) {
    Write-Host "`nSkipPublish set — stop here. Files staged in $ReleaseDir." -ForegroundColor Yellow
    return
}

# -----------------------------------------------------------------------------
# 6. Publish to GitHub
# -----------------------------------------------------------------------------
$creds = 'protocol=https', 'host=github.com', '' -join "`n"
$cred  = $creds | git credential fill
$Token = ($cred | Where-Object { $_ -like 'password=*' }) -replace 'password=',''
if (-not $Token) { throw "No GitHub token in credential manager — run 'git credential fill' manually." }

$h = @{ Authorization = "token $Token"; 'Accept' = 'application/vnd.github+json'; 'X-GitHub-Api-Version' = '2022-11-28' }

$body = @{
    tag_name         = "v$Version"
    target_commitish = 'main'
    name             = "Byte External v$Version"
    body             = "Automated release by scripts/release.ps1. See SHA256SUMS for verification."
    draft            = $false
    prerelease       = $false
} | ConvertTo-Json
$release = Invoke-RestMethod -Method Post -Headers $h -ContentType 'application/json' `
    -Uri "https://api.github.com/repos/$PublicRepo/releases" -Body $body

$releaseId = $release.id
Write-Host "Created release id=$releaseId"

$upload = "https://uploads.github.com/repos/$PublicRepo/releases/$releaseId/assets"
foreach ($f in ($Artifacts + 'SHA256SUMS')) {
    $p = Join-Path $ReleaseDir $f
    $mime = if ($f.EndsWith('.zip')) { 'application/zip' } elseif ($f -eq 'SHA256SUMS') { 'text/plain' } else { 'application/octet-stream' }
    Invoke-RestMethod -Method Post -Headers $h -ContentType $mime `
        -Uri "$upload`?name=$f" -InFile $p | Out-Null
    Write-Host "  uploaded $f"
}

# -----------------------------------------------------------------------------
# 7. HEAD-check every URL
# -----------------------------------------------------------------------------
foreach ($f in ($Artifacts + 'SHA256SUMS')) {
    $u = "https://github.com/$PublicRepo/releases/download/v$Version/$f"
    try {
        $r = Invoke-WebRequest -Uri $u -Method Head -MaximumRedirection 5 -ErrorAction Stop
        Write-Host "  200 $f  size=$($r.Headers.'Content-Length')"
    } catch {
        Write-Warning "  FAILED $f  $($_.Exception.Message)"
    }
}

# -----------------------------------------------------------------------------
# 8. Vercel deploy
# -----------------------------------------------------------------------------
if (-not $NoManifest) {
    $authFile = Join-Path $env:APPDATA 'com.vercel.cli\Data\auth.json'
    if (Test-Path $authFile) {
        $vt = (Get-Content $authFile | ConvertFrom-Json).token
        $apiDir = Split-Path -Parent $ApiFile | Split-Path -Parent
        Push-Location $apiDir
        try {
            & npx vercel --prod --yes --token $vt | Write-Host
        } finally { Pop-Location }
    } else {
        Write-Warning "Vercel token missing — deploy the manifest manually with 'vercel --prod'."
    }
}

Write-Host "`nRelease v$Version complete." -ForegroundColor Green
