<#
.SYNOPSIS
    Builds Godot Engine from source and copies the successful build artifacts to D:\bin.
#>
[CmdletBinding()]
param(
    [string]$RepoDir = $PSScriptRoot,
    [string]$DeployDir = "D:\bin",
    [string]$Platform = "windows",
    [string]$Target = "editor",
    [string]$Arch = "x86_64",
    [int]$Jobs = 0,
    [switch]$Pull,
    [switch]$CopyPdb,
    [string[]]$ExtraArgs = @()
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

if ($Jobs -le 0) {
    $Jobs = [int]$env:NUMBER_OF_PROCESSORS
    if ($Jobs -le 0) { $Jobs = 4 }
}

Write-Host "=== Godot Build & Deploy ===" -ForegroundColor Cyan
Write-Host "Repo   : $RepoDir"
Write-Host "Deploy : $DeployDir"
Write-Host "Config : platform=$Platform target=$Target arch=$Arch jobs=$Jobs"

Push-Location $RepoDir
try {
    if ($Pull) {
        Write-Host "`n[1/3] Updating repository (git pull --ff-only)..." -ForegroundColor Yellow
        git pull --ff-only
        if ($LASTEXITCODE -ne 0) {
            throw "git pull failed with exit code $LASTEXITCODE."
        }
    }

    $defaultTestsArg = if ($ExtraArgs -match '^tests=') { @() } else { @("tests=yes") }

    $sconsArgs = @(
        "-m", "SCons",
        "platform=$Platform",
        "target=$Target",
        "arch=$Arch",
        "-j$Jobs"
    ) + $defaultTestsArg + $ExtraArgs

    Write-Host "`n[2/3] Running: python $($sconsArgs -join ' ')" -ForegroundColor Yellow
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    & python @sconsArgs
    $sw.Stop()

    if ($LASTEXITCODE -ne 0) {
        throw "Godot build failed with exit code $LASTEXITCODE. Skipping deployment to $DeployDir."
    }

    Write-Host "Build succeeded in $([math]::Round($sw.Elapsed.TotalMinutes, 2)) minutes." -ForegroundColor Green

    $binDir = Join-Path $RepoDir "bin"
    if (-not (Test-Path $binDir)) {
        throw "Expected build output directory '$binDir' was not found."
    }

    if (-not (Test-Path $DeployDir)) {
        New-Item -ItemType Directory -Path $DeployDir -Force | Out-Null
    }

    $patterns = @("godot.$Platform.$Target.$Arch*.exe")
    if ($CopyPdb) {
        $patterns += "godot.$Platform.$Target.$Arch*.pdb"
    }

    $artifacts = @(foreach ($pattern in $patterns) {
        Get-ChildItem -Path $binDir -Filter $pattern -File
    })

    if ($artifacts.Count -eq 0) {
        throw "No build artifacts matching $($patterns -join ', ') found in '$binDir'."
    }

    Write-Host "`n[3/3] Deploying $($artifacts.Count) artifact(s) to $DeployDir..." -ForegroundColor Yellow
    foreach ($file in $artifacts) {
        $destName = if ($file.Name -match '\.console\.exe$') {
            "godot_console.exe"
        } elseif ($file.Name -match '\.exe$') {
            "godot.exe"
        } elseif ($file.Name -match '\.console\.pdb$') {
            "godot_console.pdb"
        } elseif ($file.Name -match '\.pdb$') {
            "godot.pdb"
        } else {
            $file.Name
        }
        $dest = Join-Path $DeployDir $destName
        Copy-Item -Path $file.FullName -Destination $dest -Force
        $sizeMB = [math]::Round($file.Length / 1MB, 2)
        Write-Host "  Copied: $($file.Name) ($sizeMB MB) -> $dest" -ForegroundColor Green
    }

    Write-Host "`n=== Build & Deploy Complete ===" -ForegroundColor Cyan
}
finally {
    Pop-Location
}
