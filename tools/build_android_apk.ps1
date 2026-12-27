param(
    [string]$Version = "1.1.0",
    [int]$VersionCode = 2,
    [string]$BuildType = "Release",
    [string]$CocosRoot = "E:/cocos2d-x-4.0",
    [string]$OutputDir = "",
    [string]$KeystorePath = "",
    [string]$KeystorePassword = "",
    [string]$KeyAlias = "",
    [string]$KeyPassword = ""
)

$ErrorActionPreference = "Stop"

$RootDir = Split-Path -Parent $PSScriptRoot
$AndroidDir = Join-Path $RootDir "proj.android"
$DistDir = if ($OutputDir -ne "") { $OutputDir } else { Join-Path $RootDir "dist" }
New-Item -ItemType Directory -Path $DistDir -Force | Out-Null

$env:COCOS2DX_ROOT_PATH = $CocosRoot

if (-not $env:ANDROID_HOME -and $env:ANDROID_SDK_ROOT) {
    $env:ANDROID_HOME = $env:ANDROID_SDK_ROOT
}
if (-not $env:ANDROID_HOME) {
    throw "ANDROID_HOME or ANDROID_SDK_ROOT must be set before building Android APK."
}

$gradleArgs = @(
    "--no-daemon",
    "--stacktrace",
    "-PAPP_VERSION_NAME=$Version",
    "-PAPP_VERSION_CODE=$VersionCode",
    "-PCOCOS2DX_ROOT_PATH=$CocosRoot"
)

$hasSigning = ($KeystorePath -ne "" -and (Test-Path $KeystorePath))
if ($hasSigning) {
    $gradleArgs += "-PRELEASE_STORE_FILE=$KeystorePath"
    $gradleArgs += "-PRELEASE_STORE_PASSWORD=$KeystorePassword"
    $gradleArgs += "-PRELEASE_KEY_ALIAS=$KeyAlias"
    $gradleArgs += "-PRELEASE_KEY_PASSWORD=$KeyPassword"
}

$task = if ($BuildType -eq "Debug") { "assembleDebug" } else { "assembleRelease" }
$gradleArgs += $task

Push-Location $AndroidDir
try {
    Write-Host "[1/3] Running Gradle $task for Android (Version $Version, Code $VersionCode)..."
    & .\gradlew.bat @gradleArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Gradle $task failed with exit code $LASTEXITCODE"
    }
} finally {
    Pop-Location
}

$apkSub = if ($BuildType -eq "Debug") {
    "app\build\outputs\apk\debug\SpireCampaign-debug.apk"
} else {
    if ($hasSigning) {
        "app\build\outputs\apk\release\SpireCampaign-release.apk"
    } else {
        "app\build\outputs\apk\release\SpireCampaign-release-unsigned.apk"
    }
}
$builtApk = Join-Path $AndroidDir $apkSub
if (-not (Test-Path $builtApk)) {
    $found = Get-ChildItem -Path (Join-Path $AndroidDir "app\build\outputs\apk") -Recurse -Filter "*.apk" |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $found) {
        throw "No APK found under proj.android\app\build\outputs\apk"
    }
    $builtApk = $found.FullName
}

$outApkName = "SpireCampaign-v$Version-android.apk"
$outApk = Join-Path $DistDir $outApkName
Copy-Item -Path $builtApk -Destination $outApk -Force

$apkHash = (Get-FileHash -Path $outApk -Algorithm SHA256).Hash.ToLowerInvariant()
$apkSize = (Get-Item $outApk).Length
Write-Host "[2/3] Packaged Android APK: $outApk ($apkSize bytes, SHA256=$apkHash)"

$sumsFile = Join-Path $DistDir "SHA256SUMS.txt"
$lines = @()
if (Test-Path $sumsFile) {
    $lines = Get-Content -Path $sumsFile | Where-Object { $_ -and ($_ -notmatch [regex]::Escape($outApkName)) }
}
$lines += "$apkHash  $outApkName"
[System.IO.File]::WriteAllText($sumsFile, (($lines -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))

Write-Host "[3/3] Updated $sumsFile"
