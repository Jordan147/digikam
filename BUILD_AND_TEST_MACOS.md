# digiKam (`modern-qt6`) macOS 環境建置、封裝、啟動與測試指南

本文件記錄將 digiKam 遷移至最新 **Qt6 / KF6 / OpenCV 4 / 原生 FFmpeg** 架構（`modern-qt6` 分支，版本 `9.3.0`）後，於 macOS（Apple Silicon / ARM64）環境的完整安裝、編譯、動態庫修復、封裝、啟動與測試流程。

---

## 一、環境安裝程序（KDE Craft）

因 Homebrew 核心套件庫未提供完整 `KF6` 套件，且 Homebrew 的 `opencv` 為 `5.1.0`（本專案目前限制 `< 5.0`），macOS 原生完整編譯建議使用 **KDE Craft**。

### 1. 前置需求
- Xcode 與 Command Line Tools（`clang++`）
- Python 3
- Homebrew `ffmpeg` / `ffprobe`（可選，提供投影片影片三段剪輯與轉碼使用）：
  ```bash
  brew install ffmpeg ninja qt
  ```

### 2. 初始化 CraftRoot
```bash
mkdir -p ~/CraftRoot && cd ~/CraftRoot
curl -L https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py -o CraftBootstrap.py
python3 CraftBootstrap.py --prefix ~/CraftRoot
source ~/CraftRoot/craft/craftenv.sh
```

### 3. 設定 `BlueprintSettings.ini`
編輯 `/Users/jordan/CraftRoot/etc/BlueprintSettings.ini`，在檔案末尾加入以下設定，關閉不必要的 `marble-maps` App 目標並指定本地專案路徑：

```ini
[kde/applications/marble]
args = -DBUILD_MARBLE_APPS=OFF

[extragear/digikam]
srcDir = /Users/jordan/projects/digikam-rev
```

### 4. 補齊 digiKam 必要依賴套件
```bash
craft libs/qt6/qtscxml
craft libs/boost
```

---

## 二、完整編譯與安裝

本分支已內建以下 macOS / Qt6 編譯修復，無需額外手動修改程式碼：
1. [core/CMakeLists.txt](core/CMakeLists.txt)：於 `if(APPLE)` 加入 `-iframework ${CMAKE_INSTALL_PREFIX}/lib`，修正 Craft Qt6 Framework 的 `#include_next <QtCore/qglobal.h>` 搜尋順序。
2. [CMakeLists.txt](CMakeLists.txt)：修正 `test-data` 單元測試資料目錄的 `git clone` 規則，先檢查 `test-data/.git` 是否存在，避免重複建置時回傳 `exit code 128`。
3. [presentationkb_p.h](core/dplugins/generic/view/presentation/opengl/presentationkb_p.h)、[presentationgl.cpp](core/dplugins/generic/view/presentation/opengl/presentationgl.cpp)、[glviewerwidget.cpp](core/dplugins/generic/view/glviewer/glviewerwidget.cpp)：於 macOS ARM64 改為引用 `<OpenGL/gl.h>`。
4. [vidslidevideopage.cpp](core/dplugins/generic/tools/videoslideshow/vidslidevideopage.cpp)：將 `QStyle::PM_DefaultLayoutSpacing` 替換為 Qt6 相容的 `QStyle::PM_LayoutVerticalSpacing`。

執行編譯與安裝：
```bash
source ~/CraftRoot/craft/craftenv.sh
craft digikam
```
或直接於編譯目錄執行安裝：
```bash
/Users/jordan/CraftRoot/dev-utils/bin/ninja -C /Users/jordan/CraftRoot/build/extragear/digikam/work/build install
```
安裝完成後，應用程式位於：`/Users/jordan/CraftRoot/bin/digikam.app`。

---

## 三、動態庫修復與開啟啟動

### 1. 修復 `libvpx.12.dylib` 的 `@rpath`（解決啟動閃退）
CraftRoot 內的 FFmpeg 動態庫連結 `libvpx.12.dylib` 時預設未帶 `@rpath/`，若直接啟動會出現 `dyld: Library not loaded: libvpx.12.dylib`。請執行以下指令補上 `@rpath/` 並重新簽章：

```bash
install_name_tool -id @rpath/libvpx.12.dylib /Users/jordan/CraftRoot/lib/libvpx.12.dylib
codesign --force --sign - /Users/jordan/CraftRoot/lib/libvpx.12.dylib

for f in /Users/jordan/CraftRoot/lib/libav*.62.*.dylib /Users/jordan/CraftRoot/lib/libavfilter.11.*.dylib; do
    if [ -f "$f" ] && [ ! -L "$f" ]; then
        install_name_tool -change libvpx.12.dylib @rpath/libvpx.12.dylib "$f"
        codesign --force --sign - "$f"
    fi
done
```

### 2. 驗證與啟動應用程式
```bash
# 確認無需 DYLD_LIBRARY_PATH 即可正確載入
/Users/jordan/CraftRoot/bin/digikam.app/Contents/MacOS/digikam --version
# 預期輸出：digikam 9.3.0

# 開啟 digiKam
open /Users/jordan/CraftRoot/bin/digikam.app
```

---

## 四、標準 macOS 封裝（`.dmg` 安裝檔）

若要產出可獨立拖曳至 `/Applications` 使用（不依賴本機 `CraftRoot`）的標準 macOS `.dmg` 安裝映像檔，請於 Craft 環境執行：

```bash
source ~/CraftRoot/craft/craftenv.sh
craft --package digikam
```
封裝完成後的 `.dmg` 檔案會輸出於 `/Users/jordan/CraftRoot/tmp/`。

> **注意**：若封裝或安裝到 `/Applications/digikam.app` 後啟動出現 `Library not loaded: @executable_path/../Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine` 閃退，表示封裝工具遺漏了 `QtStateMachine.framework`，可執行以下指令補齊並重新簽章：
> ```bash
> ditto ~/CraftRoot/lib/QtStateMachine.framework /Applications/digikam.app/Contents/Frameworks/QtStateMachine.framework
> install_name_tool -id @executable_path/../Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine /Applications/digikam.app/Contents/Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine
> install_name_tool -change @rpath/QtGui.framework/Versions/A/QtGui @executable_path/../Frameworks/QtGui.framework/Versions/A/QtGui /Applications/digikam.app/Contents/Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine
> install_name_tool -change @rpath/QtCore.framework/Versions/A/QtCore @executable_path/../Frameworks/QtCore.framework/Versions/A/QtCore /Applications/digikam.app/Contents/Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine
> codesign --force --sign - /Applications/digikam.app/Contents/Frameworks/QtStateMachine.framework/Versions/A/QtStateMachine
> ```

---

## 五、測試程序

### 1. 核心模組與 FFmpeg 單元測試（`TestDigikamFeatures`）
使用本機 Homebrew `qt`（Qt 6.12.1）與 `ninja` 編譯並執行核心單元測試，涵蓋以下測試案例：
- `testDirectoryAndDateSorting`：頂層目錄名稱擷取、日期標記子目錄優先排序（`YYYY-MM-DD` / `YYYYMMDD` / `YYYY-MM`）與自然排序、`isVideoFile()` 偵測
- `testTitleImageGeneration`：前序／章節序言字卡渲染
- `testMaterialCacheKeepAndDiscard`：`.vidslide_cache/manifest.json` 寫入、重新載入與保留／移棄修剪
- `testAutoOrientSkyAndPortrait`：天空／地面、房屋與人像頭上腳下 `0°` / `90°` / `180°` 自動轉正
- `testFFmpegVideoClippingAndCache`：`ffmpeg` 產生測試影片、`ffprobe` 時長偵測、預設 `videoClipCount=3` / `videoClipSeconds=3.0` 與影片快取讀寫

執行測試指令：
```bash
cmake -S /Users/jordan/.gemini/antigravity/brain/78da622e-7f9e-4d8a-99f5-082d58b319eb/scratch/test_digikam \
      -B /Users/jordan/.gemini/antigravity/brain/78da622e-7f9e-4d8a-99f5-082d58b319eb/scratch/test_digikam/build \
      -G Ninja -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
cmake --build /Users/jordan/.gemini/antigravity/brain/78da622e-7f9e-4d8a-99f5-082d58b319eb/scratch/test_digikam/build
/Users/jordan/.gemini/antigravity/brain/78da622e-7f9e-4d8a-99f5-082d58b319eb/scratch/test_digikam/build/test_digikam_features
```

### 2. digiKam 實機功能驗證路徑
1. **強化版投影片輸出（Video Slideshow）**
   - 選單 **`Tools` → `Create Video Slideshow...`**
   - 於 **Images List** 頁面驗證三欄編輯工作區（目錄列表｜縮圖窗格｜原圖／影片預覽）：
     - 左欄目錄名稱可點擊即時切換縮圖，亦可直接滑鼠拖曳調整目錄順序。
     - 中欄縮圖支援勾選納入／排除並持久化儲存（`videoslideshow_selection.json`），上方提供 **「重置勾選狀態」**（保留擺正狀態）。
     - 右欄支援相片放大預覽與影片循環預覽，並可用 `Shift+方向鍵`（`上：0°`、`右：+90°`、`下：+180°`、`左：-90°`）手動擺正與自動學習規則（`videoslideshow_orientations.json`）。
   - 於 **Video Settings** 頁面驗證：
     - 前序（頂層目錄）、章節序言（可拖曳排序與雙擊編輯）與結尾後序（`Epilogue`），以及美化版字卡與直放相片兩側氛圍背景填補。
     - 轉場與顯示影像效果選單，以及 **「自動帶入套件」**（FFmpeg `xfade`／視訊濾鏡與外部 JSON 外掛）。
     - 相片自動轉正與 **「轉檔時自動修正模糊、光線與對比」** 開關。
   - 於 **Output Settings** 頁面驗證：
     - **背景音格調**（5 種內建格調、隨機格調、自訂檔案、靜音）與 **「隨機更換」** 即時試聽。
     - 流水號防覆蓋輸出（`videoslideshow_001.*`）與 **Transcoded Material Cache** 快取保留／移棄。
   - 於 **Generating Video Slideshow** 頁面驗證 FFmpeg 即時編碼完成度百分比（`0%`–`100%`）。
2. **批次相片自動轉正（Batch Queue Manager）**
   - 選單 **`Tools` → `Batch Queue Manager`**（快速鍵 `B`）
   - 選擇 **`Transform` → `Rotate`**，勾選 **`Auto Upright (People, Sky, Buildings, Cars, Trees, Animals)`** 執行批次自動轉正。

> 完整功能說明、歷次版本摘要與跨平台建置指南請另參閱 [FEATURES_AND_GUIDE.md](FEATURES_AND_GUIDE.md) 與 [CROSS_PLATFORM_BUILD.md](CROSS_PLATFORM_BUILD.md)。
