# digiKam (`modern-qt6`) 跨平台環境建置完整過程說明

本文件說明如何在 **macOS**、**Linux** 與 **Windows** 平台建置、安裝與驗證 digiKam（`modern-qt6` 分支，版本 `9.3.0`，基於 Qt6 / KF6 / OpenCV 4 / FFmpeg）。

> 建議可直接使用專案附帶的跨平台自動偵測安裝腳本：
> - macOS / Linux / Windows (Git Bash/MSYS2)：[`scripts/auto_setup_and_build.sh`](scripts/auto_setup_and_build.sh)
> - Windows PowerShell：[`scripts/auto_setup_windows.ps1`](scripts/auto_setup_windows.ps1)

---

## 一、共同前置條件

- **C++20 編譯器**：Apple Clang / GCC 11+ / Clang 15+ / MSVC 2022
- **CMake** `>= 3.24` 與 **Ninja**
- **Qt 6**（建議 `6.5` 以上，含 `Core`、`Gui`、`Widgets`、`Sql`、`Network`、`Xml`、`PrintSupport`、`Concurrent`、`OpenGL`、`Multimedia`、`MultimediaWidgets`、`Scxml`）
- **KDE Frameworks 6 (KF6)**（`KI18n`、`KConfig`、`KXmlGui`、`KIOWidgets`、`Solid` 等）
- **影像與多媒體核心庫**：
  - `OpenCV 4`（需 `< 5.0`，含 `core`、`imgproc`、`objdetect`、`imgcodecs`、`dnn`、`flann`）
  - `FFmpeg` 與 `ffprobe`（建議 5.x/6.x/7.x，需含 `xfade`、`aevalsrc`、`vignette`、`unsharp` 等濾鏡）
  - `libjpeg`、`libpng`、`libtiff`、`lcms2`、`exiv2`、`libjxl`、`gettext`（提供 `msgfmt` 編譯多語系 `.po`）

---

## 二、macOS（Apple Silicon / Intel）建置流程

因 Homebrew 未提供完整 `KF6` 套件且預設 OpenCV 版本高於 `< 5.0` 限制，macOS 建議透過 **KDE Craft** 建置完整環境（詳見 [BUILD_AND_TEST_MACOS.md](BUILD_AND_TEST_MACOS.md)）。

1. **初始化 CraftRoot**：
   ```bash
   mkdir -p ~/CraftRoot && cd ~/CraftRoot
   curl -L https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py -o CraftBootstrap.py
   python3 CraftBootstrap.py --prefix ~/CraftRoot
   source ~/CraftRoot/craft/craftenv.sh
   ```
2. **設定 `~/CraftRoot/etc/BlueprintSettings.ini`**：
   ```ini
   [kde/applications/marble]
   args = -DBUILD_MARBLE_APPS=OFF

   [extragear/digikam]
   srcDir = /Users/<user>/projects/digikam-rev
   ```
3. **安裝額外依賴並編譯安裝**：
   ```bash
   craft libs/qt6/qtscxml
   craft libs/boost
   craft digikam
   ```
4. **開發期間快速增量編譯與安裝**：
   ```bash
   ~/CraftRoot/dev-utils/bin/ninja -C ~/CraftRoot/build/extragear/digikam/work/build install
   ```
5. **macOS 執行環境注意事項**：
   - `ProcessLauncher` 與 `VidSlideTask` 已內建自動補上 `<ffmpegBin>/../lib` 至 `DYLD_LIBRARY_PATH`，可避免直接從 Finder 啟動 `.app` 時找不到 `libvpx.12.dylib` 等動態庫。
   - 若需封裝獨立 `.dmg` 安裝檔，可執行：`craft --package digikam`。

---

## 三、Linux（Ubuntu / Debian / Fedora / Arch）建置流程

### 1. 安裝系統依賴套件

- **Ubuntu / Debian（24.04+ 支援 Qt6/KF6）**：
  ```bash
  sudo apt update
  sudo apt install -y build-essential cmake ninja-build git pkg-config gettext \
      qt6-base-dev qt6-multimedia-dev qt6-scxml-dev qt6-svg-dev qt6-tools-dev \
      extra-cmake-modules libkf6i18n-dev libkf6config-dev libkf6kio-dev \
      libkf6xmlgui-dev libkf6coreaddons-dev libkf6solid-dev \
      libopencv-dev libexiv2-dev liblcms2-dev libjpeg-dev libpng-dev libtiff-dev \
      libboost-all-dev ffmpeg
  ```
- **Fedora**：
  ```bash
  sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config gettext \
      qt6-qtbase-devel qt6-qtmultimedia-devel qt6-qtscxml-devel qt6-qtsvg-devel \
      extra-cmake-modules kf6-ki18n-devel kf6-kconfig-devel kf6-kio-devel \
      kf6-kxmlgui-devel kf6-kcoreaddons-devel kf6-solid-devel \
      opencv-devel exiv2-devel lcms2-devel libjpeg-turbo-devel libpng-devel libtiff-devel \
      boost-devel ffmpeg
  ```
- **Arch Linux**：
  ```bash
  sudo pacman -S --needed base-devel cmake ninja git pkgconf gettext \
      qt6-base qt6-multimedia qt6-scxml qt6-svg \
      extra-cmake-modules ki18n kconfig kio kxmlgui kcoreaddons solid \
      opencv exiv2 lcms2 libjpeg-turbo libpng libtiff boost ffmpeg
  ```

### 2. CMake 設定與編譯安裝
```bash
cmake -S . -B build -G Ninja \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DBUILD_TESTING=OFF
cmake --build build -j"$(nproc)"
sudo cmake --install build
```

---

## 四、Windows（KDE Craft + MSVC）建置流程

Windows 建議使用 **Visual Studio 2022（Desktop development with C++）** 搭配 **KDE Craft**：

1. **安裝前置工具**：
   - Visual Studio 2022（含 Windows 10/11 SDK）
   - Git for Windows 與 Python 3.10+
2. **初始化 CraftRoot（PowerShell）**：
   ```powershell
   New-Item -ItemType Directory -Force -Path C:\CraftRoot | Out-Null
   Set-Location C:\CraftRoot
   Invoke-WebRequest -Uri "https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py" -OutFile "CraftBootstrap.py"
   python CraftBootstrap.py --prefix C:\CraftRoot
   ```
3. **載入環境並設定本地專案路徑**：
   ```powershell
   & C:\CraftRoot\craft\craftenv.ps1
   # 於 C:\CraftRoot\etc\BlueprintSettings.ini 指定 srcDir = <本專案路徑>
   craft libs/qt6/qtscxml
   craft libs/boost
   craft ffmpeg
   craft digikam
   ```
4. **打包 Windows 安裝檔**：
   ```powershell
   craft --package digikam
   ```

---

## 五、翻譯驗證與基本檢查

- **繁體中文翻譯檔驗證（`po/zh_TW/digikam.po`）**：
  ```bash
  msgfmt -c -o /dev/null po/zh_TW/digikam.po
  ```
- **執行檔版本驗證**：
  - macOS：`/Users/jordan/CraftRoot/bin/digikam.app/Contents/MacOS/digikam --version`
  - Linux：`digikam --version`
  - Windows：`C:\CraftRoot\bin\digikam.exe --version`
