param(
    [switch]$Force
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$versionLine = Select-String -Path ".\version.h" -Pattern '#define\s+FW_VERSION\s+"([^"]+)"' | Select-Object -First 1
if (-not $versionLine) {
    throw "Could not find FW_VERSION in version.h"
}
$version = $versionLine.Matches.Groups[1].Value
$tag = "v$version"
$repo = (gh repo view --json nameWithOwner -q .nameWithOwner)

Write-Host "Building $repo $tag ..." -ForegroundColor Cyan
arduino-cli compile --jobs 4 --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" --output-dir build .
if ($LASTEXITCODE -ne 0) { throw "arduino-cli compile failed" }

New-Item -ItemType Directory -Force -Path dist | Out-Null
Copy-Item -Force "build\esp32.esp32.esp32s3\auto-ota.ino.bin" "dist\firmware.bin"

$commit = (git rev-parse HEAD)
$manifest = @{
    version = $version
    tag     = $tag
    bin_url = "https://github.com/$repo/releases/download/$tag/firmware.bin"
    commit  = $commit
} | ConvertTo-Json
[System.IO.File]::WriteAllText((Join-Path $PSScriptRoot "dist\manifest.json"), $manifest, [System.Text.UTF8Encoding]::new($false))

gh release view $tag --repo $repo *> $null
if ($LASTEXITCODE -eq 0) {
    if (-not $Force) {
        throw "Release $tag already exists. Bump FW_VERSION in version.h or run with -Force."
    }
    gh release upload $tag "dist\firmware.bin" "dist\manifest.json" --repo $repo --clobber
} else {
    gh release create $tag "dist\firmware.bin" "dist\manifest.json" --repo $repo --title "ESP32-S3 Auto-OTA $tag" --notes "OTA release $tag ($commit)" --latest
}

Write-Host "Published $tag to https://github.com/$repo/releases/tag/$tag" -ForegroundColor Green

