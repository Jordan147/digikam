# ==============================================================================
# digiKam (modern-qt6) Windows 自動偵測安裝與建置腳本 (PowerShell + KDE Craft)
# ==============================================================================

param(
    [switch]$DepsOnly,
    [switch]$BuildOnly,
    [string]$CraftRoot = "C:\CraftRoot"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

Write-Host "[digiKam-Setup] 偵測 Windows 環境..."
Write-Host "[digiKam-Setup] 專案目錄: $RepoRoot"

if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
    throw "未偵測到 Python，請先安裝 Python 3.10+ 並加入 PATH。"
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw "未偵測到 Git，請先安裝 Git for Windows。"
}

if (-not (Test-Path (Join-Path $CraftRoot "craft\craftenv.ps1"))) {
    Write-Host "[digiKam-Setup] 未偵測到 CraftRoot ($CraftRoot)，開始初始化 KDE Craft..."
    New-Item -ItemType Directory -Force -Path $CraftRoot | Out-Null
    Set-Location $CraftRoot
    Invoke-WebRequest -Uri "https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py" -OutFile "CraftBootstrap.py"
    python CraftBootstrap.py --prefix $CraftRoot
} else {
    Write-Host "[digiKam-Setup] 偵測到現有 CraftRoot: $CraftRoot"
}

$BpIni = Join-Path $CraftRoot "etc\BlueprintSettings.ini"
if ((Test-Path $BpIni) -and (-not (Select-String -Path $BpIni -Pattern ([regex]::Escape($RepoRoot)) -Quiet))) {
    Add-Content -Path $BpIni -Value "`n[extragear/digikam]`nsrcDir = $RepoRoot`n"
}

& (Join-Path $CraftRoot "craft\craftenv.ps1")

if (-not $BuildOnly) {
    Write-Host "[digiKam-Setup] 安裝 Qt6 / Boost / FFmpeg 相依套件..."
    craft libs/qt6/qtscxml
    craft libs/boost
    craft ffmpeg
}

if (-not $DepsOnly) {
    Write-Host "[digiKam-Setup] 編譯並安裝 digiKam..."
    craft digikam
    $ExePath = Join-Path $CraftRoot "bin\digikam.exe"
    if (Test-Path $ExePath) {
        & $ExePath --version
    }
}

Write-Host "[digiKam-Setup] 完成。"
