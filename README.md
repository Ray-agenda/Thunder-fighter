# Thunder-fighter

A vertical scrolling shooter (直向射擊遊戲), built with SDL2 + SDL2_ttf + SDL2_image.

## 專案結構

```
Thunder-fighter/
├── src/                  原始碼
│   ├── main.c            進入點
│   ├── game.c / game.h   核心流程、狀態機、主循環
│   ├── logic.c           輸入、碰撞、計分
│   ├── object.c          機體/子彈/敵機/爆炸物件
│   ├── art_sound.c       視窗渲染、sprite 載入、文字、音效
│   └── internal.h        模組內部共享宣告
├── build/                編譯輸出（可直接執行的遊戲包）
│   ├── thunder_fighter.exe
│   ├── SDL2.dll / SDL2_ttf.dll / SDL2_image.dll
│   └── assets/sprites/   PNG 貼圖
├── external/             SDL2 系列 VC x64 開發套件（不進版控）
└── build.bat             MSVC 編譯腳本（自動偵測 vcvars64）
```

## Build

需求：Visual Studio 2022（Build Tools 或 Community，含「Desktop development with C++」）。
SDL2 / SDL2_ttf / SDL2_image 的 VC x64 dev 包需先解壓到 `external\`。

```bat
build.bat
```

編譯結果輸出至 `build\thunder_fighter.exe`，並自動複製三份 DLL 到 `build\`。

## 執行

直接雙擊 `build\thunder_fighter.exe`（或於 `build\` 目錄下執行）。
貼圖載入順序：工作目錄 `assets\sprites\` → `build\assets\sprites\` → exe 所在目錄 `assets\sprites\`。

## 操作

| 按鍵 | 功能 |
|---|---|
| Enter | 開始 / 重新開始 |
| 方向鍵 / WASD | 移動 |
| Space | 射擊 |
| P | 暫停 / 恢復 |
| ESC | 離開 |

## 分支說明

- `main`：完整可執行程式
- `物件設計`：object.c 與相關頭檔
- `遊戲邏輯`：game.c / logic.c / main.c 與相關頭檔
- `音效與美術`：art_sound.c、sprite 資源與渲染