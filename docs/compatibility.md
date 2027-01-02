# 相容性矩陣

依設計文件 10.3：每次 release 記錄環境、Agent CLI 版本與測試結果。不以 shell 通過取代 Agent 驗收。沒有實測的項目寫「未實測」，不沿用前一版的結果。

## 0.6.3（2027-01-02）

GitHub Release `v0.6.3`，由 `.github/workflows/release.yml` 建置、測試、打包。只有一個修正，沒有新功能：git 卡住後，視窗的分支與變更數不再更新，關窗後程序也不結束（設計文件 ADR-57）。0.6.2 以前的版本都有這個問題。依賴與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | 同 0.5.0 | 同 0.5.0 |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.5.0 | 同 0.5.0 |
| 自動測試 | 本機 Debug 與 Release 全部通過：單元 597 項、Windows 整合 135 項、`I18nKeys`、`PlatformBoundaries` | 由 CI 驗證，本機沒有 Mac |
| 打包檢查 | 未實測 | 未實測 |
| 從舊版升級 | 未實測 | 未實測 |
| 從 GitHub 更新 | 未實測 | 未實測 |
| Claude Code、Codex CLI | 未實測 | 未實測 |

## 0.6.2（2027-01-01）

GitHub Release `v0.6.2`，由 `.github/workflows/release.yml` 建置、測試、打包。沒有新功能：程式重構，行為不變，另外修正四個原有的錯（設計文件 ADR-56），使用者會注意到的是 Pair 的「Review」按鈕恢復作用。依賴與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | 同 0.5.0 | 同 0.5.0 |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.5.0 | 同 0.5.0 |
| 自動測試 | 728／728（CI 的 Debug 與 Release 各一次，release workflow 再跑一次） | 640／640（同左） |
| 打包檢查 | 從 GitHub 下載的 zip：sha256 與 `latest.json` 一致，`smoke_zip` 通過 | sha256 與 `latest.json` 一致；未跑 smoke test |
| 畫面 | 35 個場景和重構前的建置比對，只差時鐘、動畫這類本來就會變的部分 | 未實測 |
| 從舊版升級 | 0.6.1 換到 0.6.2 實測：執行中的程式 PID 沒變、計數沒有中斷；換的時候開著的 0.6.1 視窗會自己接回新的 agent-host | 未實測 |
| 從 GitHub 更新 | 第一次實測（隔離的 0.6.1 複本，預設的自動更新）：啟動後 13 秒下載並驗證完，關閉視窗時換成 0.6.2，下次啟動時 agent-host 也換過去，執行中的程式沒有中斷。沒有按「Restart」測過。換完後 `.old` 資料夾還留著一部分 | 未實測 |
| Claude Code、Codex CLI | 未實測 | 未實測 |

## 0.6.1（2027-01-01）

GitHub Release `v0.6.1`，由 `.github/workflows/release.yml` 建置、測試、打包。只修正 CPU 用量，沒有新功能：0.6.0 的視窗一直重畫（設計文件 ADR-54），以及每一幀與 agent-host 的多餘工作（ADR-55）。工作中的轉圈圖示比以前慢一點更新，約每秒 15 幀。依賴與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | 同 0.5.0 | 同 0.5.0 |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.5.0 | 同 0.5.0 |
| 自動測試 | 730／730（CI 的 Debug 與 Release 各一次，release workflow 再跑一次） | 643／643（同左） |
| 打包檢查 | 從 GitHub 下載的 zip：sha256 與 `latest.json` 一致，`smoke_zip` 通過 | sha256 與 `latest.json` 一致；未跑 smoke test |
| CPU 用量（一個核心為 100%，以 CPU 週期計算） | 隔離的視窗，0.6.0 → 0.6.1。視窗：兩個 Agent 都在輸出 79% → 4.9%，閒置 55% → 0.5%，最小化 49% → 1.4%。agent-host：有輸出 5% → 1.1%，閒置 2% → 0.1%。量測方法見 `docs/research/cpu-review-2027-01.md` | 未實測；主迴圈原本沒有 Windows 的問題，其餘修正兩個平台都有 |
| 從舊版升級 | 0.6.0 換到 0.6.1 實測：執行中的程式 PID 沒變、計數沒有中斷。只換視窗、agent-host 留在 0.6.0 也可以用，但 agent-host 的用量要換過才會下降 | 未實測 |
| 從 GitHub 更新 | 未實測 | 未實測 |
| Claude Code、Codex CLI | 未實測 | 未實測 |

## 0.6.0（2027-01-01）

GitHub Release `v0.6.0`，由 `.github/workflows/release.yml` 建置、測試、打包。和 0.5.0 相比，終端機可以顯示圖片（kitty 圖片協定），並改以 `TERM_PROGRAM=ghostty` 自稱。依賴與隨附 ConPTY 的版本不變；plutovg 原本就隨 lunasvg 使用，現在也用來解碼圖片。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | 同 0.5.0 | 同 0.5.0 |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.5.0 | 同 0.5.0 |
| 自動測試 | 718／718（CI 的 Debug 與 Release 各一次，release workflow 再跑一次） | 632／632（同左） |
| 打包檢查 | 從 GitHub 下載的 zip：sha256 與 `latest.json` 一致，`smoke_zip` 通過 | sha256 與 `latest.json` 一致；未跑 smoke test |
| 從舊版升級 | 0.5.0 與 0.4.0 換到 0.6.0 實測：執行中的程式 PID 沒變、計數沒有中斷 | 未實測 |
| 終端機圖片 | 用合成程式經隨附 ConPTY 實測，也截圖看過；換 host 後圖片還在。升級前就開著的終端機沿用舊的環境變數，要開新的才會有圖 | 未實測 |
| 從 GitHub 更新 | 未實測 | 未實測 |
| Claude Code、Codex CLI | 未實測（包括 Claude Code 會不會在 AgentDesk 顯示圖片） | 未實測 |

已知問題：Windows 的視窗會一直重畫，用掉大約半個到大半個 CPU 核心，最小化時也一樣。從第一版就有，發布後才找到原因，0.6.1 已修正（設計文件 ADR-54）。

## 0.5.0（2027-01-01）

GitHub Release `v0.5.0`，由 `.github/workflows/release.yml` 建置、測試、打包，第一個附 `latest.json` 的版本：從這一版起，安裝版會自己從 GitHub 更新。0.4.1 與 0.4.2 只在本機打包，沒有發布。和 0.4.0 相比，主要新增 AgentDesk Sheet 版面（預設）、重新啟動後帶回終端機、可移動的設定視窗、系統通知。依賴與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | Windows x64（GitHub Actions `windows-2025` runner；本機 Windows 11 build 10.0.26300） | Apple Silicon，最低 macOS 13；GitHub Actions `macos-15` runner |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.4.0 | 同 0.4.0 |
| 自動測試 | 本機 Debug 與 Release 全部通過：單元 543 項、Windows 整合 125 項、`I18nKeys`、`PlatformBoundaries`；ctest 671／671（f8ac08a，`main` 的 CI 跑 Debug 與 Release，release workflow 跑 Release） | ctest 587／587（同上） |
| 打包檢查 | `smoke_zip` 通過，包括從 GitHub 下載的那份 | 只檢查 zip 產生；未跑 smoke test |
| 從舊版升級 | 0.4.2 換到 0.5.0 實測：三個執行中的程式沒有中斷，舊預設版面換成 Sheet（status 2026-12-31）。0.4.0 換到 0.5.0 也實測過：只開新視窗不會換 host，執行 `agentctl update --exe <0.5.0 的 agent-host.exe>` 之後 host 變成 0.5.0，兩個終端機的 PID 沒變 | 未實測 |
| 重新啟動後帶回終端機 | 強制結束 host 後實測；真的重開機未實測 | 未實測 |
| 系統通知 | 送出已實測；點擊通知、系統關閉通知時的行為未實測 | 未實測 |
| 從 GitHub 更新 | 未實測（要等下一個 release） | 未實測 |
| Claude Code、Codex CLI | 未實測（包括兩者是否送 OSC 7577） | 未實測 |

## 0.4.0（2026-12-02）

GitHub Release `v0.4.0`（一般 release，標為 Latest；發布時是 pre-release，2026-12-02 改掉），由 `.github/workflows/release.yml` 建置、測試、打包。和 0.3.0 相比：終端機可以貼上圖片（存成 PNG 後貼上路徑）；macOS 的 mod SDK 修正（範例建得出 `mods/<name>/mod.dylib`，打包時不再把範例攤平）；文件審閱修正。依賴與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | Windows x64（GitHub Actions `windows-2025` runner） | Apple Silicon，最低 macOS 13；GitHub Actions `macos-15` runner |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset |
| 依賴 | 同 0.3.0 | 同 0.3.0 |
| 自動測試 | ctest 542／542（`main` 的 CI，cc4b55f；release workflow 的結果見該次執行） | ctest 475／475（同上；本機另跑 475／475） |
| 打包檢查 | `smoke_zip`（release workflow） | 只檢查 zip 產生；未跑 smoke test。mod SDK 的三個範例在 Mac 上建置成功（打包前以相同的檔案配置驗證） |
| 貼上圖片 | 只有編譯與單元測試，未實機貼過 | PNG、TIFF 圖片與文字的貼上在 Mac 上以隔離的 host 實測（status 2026-12-02） |
| Claude Code、Codex CLI | 未實測（圖片路徑會被當成附加圖片，是依兩者的行為推定，未用實際 Agent 確認） | 未實測 |

## 0.3.0（2026-12-01）

GitHub Release `v0.3.0`（pre-release），由 `.github/workflows/release.yml` 建置、測試、打包。和 0.2.0 相比新增介面多語系（英文、繁中、簡中、日文）；vcpkg baseline 與隨附 ConPTY 的版本不變。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | Windows x64（GitHub Actions `windows-2025` runner） | Apple Silicon，最低 macOS 13（`LSMinimumSystemVersion` 13.0、vcpkg triplet `arm64-osx-agentdesk`）；GitHub Actions `macos-15` runner |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset，Xcode 26.3 |
| 依賴 | libvterm 0.3.3、Dear ImGui 1.93.0 docking、nlohmann-json 3.12.0、lunasvg 3.5.0、GoogleTest 1.18.0（測試）、Microsoft.Windows.Console.ConPTY 1.24.260710001 | libvterm 0.3.3、Dear ImGui 1.93.0 docking（macOS backend 有修改）、nlohmann-json 3.12.0、lunasvg 3.5.0、FreeType 2.15.0、GoogleTest 1.18.0（測試） |
| 自動測試 | ctest 534／534（release workflow） | ctest 467／467（release workflow；本機另跑 467／467，`sprint/current/status.md` 2026-12-01） |
| 打包檢查 | `smoke_zip` 通過（release workflow） | 只檢查 zip 產生；未跑 smoke test |
| GPU／驅動、DPI、輸入法 | 未記錄；未實測 | 未記錄；四種介面語言在 macOS 截圖確認（status 2026-12-01），注音輸入未實測 |
| Claude Code、Codex CLI | 未實測（這一版沒有用實際 Agent 驗收） | 未實測 |

## 0.2.0（2026-12-01）

GitHub Release `v0.2.0`（pre-release），第一個含 macOS 版的 release。版本號在 2026-11-19 升為 0.2.0；第一次跑 release workflow（2026-11-26）在 Windows 打包時失敗（`smoke_zip` 寫死 0.1.0 的資料夾名稱），修正後 2026-12-01 重跑成功並發布。0.2.0 起狀態 hook 改為 `agentctl hook`，取代 0.1.0 的 PowerShell 腳本。

| 項目 | Windows | macOS |
|---|---|---|
| 平台 | Windows x64（GitHub Actions `windows-2025` runner） | Apple Silicon，最低 macOS 13；GitHub Actions `macos-15` runner |
| 建置 | `msvc-x64-release` preset | `clang-macos-arm64-release` preset，Xcode 26.3 |
| 依賴 | 同 0.3.0 | 同 0.3.0 |
| 自動測試 | ctest 520／520（release workflow） | ctest 453／453（release workflow） |
| 打包檢查 | `smoke_zip` 通過（release workflow） | 只檢查 zip 產生；未跑 smoke test |
| 實機檢查 | 未記錄 | 2026-11-25 在 Mac 上用 `main`（4925323，tag 之前的版本）打包後以隔離的資料夾檢查：打字（含中文）、關窗後接回、`report-state`、強制停止、host 交接（shell 的 pid 與變數保留）、9 個版面的截圖（status 2026-11-25） |
| GPU／驅動、DPI、輸入法 | 未記錄；未實測 | 未記錄；注音輸入未實測 |
| Claude Code、Codex CLI | 未實測 | 未實測（設計文件 12.2 列為待人工驗收） |

## 0.1.0（2026-11-17）

| 項目 | 值 |
|---|---|
| OS | Windows 11，build 10.0.26300 |
| 建置 | MSVC 14.44.35207、Windows SDK 10.0.26100.0、CMake 4.3.1、Ninja 1.13.2 |
| 依賴 | libvterm 0.3.3、Dear ImGui 1.93.0 docking、nlohmann-json 3.12.0、GoogleTest 1.18.0（測試）、Microsoft.Windows.Console.ConPTY 1.24.260710001 |
| GPU／驅動、DPI、IME | 未記錄；DPI 與繁中 IME 待人工驗證 |

| 程式 | 版本 | 啟動方式 | 結果 | 證據 |
|---|---|---|---|---|
| Command Prompt | 系統內建 | 原生 exe | ✅ 輸入、輸出、resize、中斷、停止 | 整合測試 |
| PING.EXE | 系統內建 | 原生 exe | ✅ 寫入 0x03 可中斷（內建與隨附 ConPTY 皆是） | `ConPty.CtrlCByteInterruptsPing` |
| Claude Code | 2.1.326 | 原生 exe | ✅ 顯示、縮放、Ctrl+C 結束；OSC 7501 回報 idle（僅隨附 ConPTY） | `docs/poc/evidence/s1-8-*.json`、`s3-claude-via-host-ui.json` |
| Codex CLI | 0.155.1 | 原生 exe | ✅ 啟動、結束；不送 OSC 7501；hook 以模擬事件驗證（當時是 PowerShell 腳本，0.2.0 起改為 `agentctl hook`） | `docs/poc/evidence/s1-8-codex-bundled.json` |
| PowerShell 7、Windows PowerShell 5.1 | — | 原生 exe | 🟡 profile 已偵測；未跑專屬測試 | — |

| ConPTY | DA1 回覆 | OSC 7501 查詢回覆 | 狀態回報 | 鍵盤位元組 |
|---|---|---|---|---|
| 內建（10.0.26300） | 由 conhost 自行回覆 | ❌ 被丟棄 | ✅ | ✅ |
| 隨附 1.24.260710001 | host 回覆 | ✅ 早於 DA1 | ✅ | ✅ |

## 尚未驗證

完整清單見設計文件 12.2。

Windows：

- 繁中注音輸入、候選視窗位置、Enter 不重複送出
- 100%／150%／200% DPI
- 兩個實際 Agent 同時互動並各自送出 prompt
- Codex hook 在實際 Codex 工作中的狀態轉換
- 以另一個 Windows 帳號連線被拒
- 8 小時 soak 已在 0.1.0 之後通過（2026-11-18，`docs/poc/evidence/m4-soak-8h.json`、`contracts/inbox/TestReport_sprint5.md`），0.2.0 與 0.3.0 沒有重跑

macOS：

- 實際的 Claude Code、Codex 狀態顯示
- 注音輸入（組字顯示、選字窗位置、組字中的按鍵不送進程式）、Option 鍵的五種設定
- Retina 與外接螢幕之間移動、紅綠燈位置與拖曳上方列、通知音效、mod 啟用、實際 ssh 連線
- release zip 的 smoke test（release workflow 只在 Windows 跑 `smoke_zip`）
