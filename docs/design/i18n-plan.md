# 介面多語系規劃（提案）

狀態：實作中（2026-12-01 起）。需求是 PRD 5.2.0 的 FR-60，實作結果寫在設計文件 7.26、ADR-46。與本計畫不同的地方：key 用字串加 ctest `I18nKeys` 檢查，沒有做第 4.1 節的 `i18n_gen` 與第 5 節的 enum；翻譯表在 configure 時轉成位元組陣列編進執行檔。

## 1. 目標與範圍

- 把 agent-ui 介面上的英文字串抽出來，集中成一張可以翻譯的表格。
- 第一批語言有四種：英文（`en`）、繁體中文（`zh-TW`）、簡體中文（`zh-CN`）、日文（`ja`）。
- 翻譯內建在 agent-ui 執行檔裡，不需要另外附檔案。也可以在執行時讀外部翻譯檔來覆蓋內建的翻譯（見第 4 節）。
- 在設定頁選語言後，下一個畫面就換過去，不用重開。

不在範圍內的內容：

- 終端機的內容與 Agent 的輸出。
- 使用者自己取的 space、分頁、面板名稱。
- 主題檔與 mod 提供的文字。
- `keys.json` 裡的命令 id。
- 協定的錯誤碼，以及 host 的 log。

`agentctl` 的輸出先維持英文，之後有需要再用同一套機制處理。

## 2. 現況（2026-12-01 粗估）

| 項目 | 數量 | 位置 |
|---|---|---|
| 介面上不重複的英文字串 | 約 900 個；扣掉 id、路徑後，實際要翻的約 600～800 個 | `apps/desktop`（約 50 個檔案）、`libs/ui/src`；最多的是 `overlays.cpp`、`settings_dialog.cpp`、`mac_layout.cpp`、`pair_layout.cpp`、`welcome.cpp`、`settings_pages.cpp`、`layout_tips.cpp` |
| 用 `+` 串接的句子 | 約 450 處 | 同上 |
| macOS 原生選單 | 十幾個 | `apps/desktop/macos/main_macos.mm` |
| 版面檔的標題 | 每個版面數個 | `libs/ui/layouts/*.json` |
| 用 `###` 固定 ImGui id 的地方 | 0 | 全部的 widget id 都由標籤文字算出來 |

目前沒有任何多語系機制。字型已經有 CJK 補字：Windows 用微軟正黑體，macOS 用 PingFang TC 等字型。ImGui 是 1.93，字形依需要載入，沒有字元範圍的限制。

## 3. 翻譯表格

### 3.1 格式

唯一的來源是 `libs/ui/i18n/strings.csv`：UTF-8 加 BOM（Excel 直接打開不會亂碼），逗號分隔，欄位依 RFC 4180 加引號。

| 欄位 | 說明 |
|---|---|
| `key` | 穩定的識別字，小寫加點，例如 `settings.appearance.font_size`。程式只認這個 |
| `en` | 英文原文，必填。其他語言沒有翻譯時就顯示這一欄 |
| `zh-TW`、`zh-CN`、`ja` | 譯文；空白代表還沒翻 |
| `context` | 出現在哪個畫面、哪種元件（按鈕、選單、提示），給譯者看 |
| `max` | 選填。寬度有限的地方（側欄、分頁、按鈕）填可以容納的字寬，見 3.3 |
| `source` | 第一次抽出時的 `檔案:行號`，只供參考，不必隨程式更新 |

範例：

```csv
key,en,zh-TW,zh-CN,ja,context,max,source
sidebar.search.tooltip,Search,搜尋,搜索,検索,sidebar button tooltip,,apps/desktop/sidebar.cpp:612
space.close.confirm,Close {0}?,要關閉 {0} 嗎？,要关闭 {0} 吗？,{0} を閉じますか？,confirm dialog title; {0} = space name,,apps/desktop/commands.cpp:780
sessions.count.one,{0} session,{0} 個工作階段,{0} 个会话,{0} 個のセッション,sidebar footer,,
sessions.count.other,{0} sessions,{0} 個工作階段,{0} 个会话,{0} 個のセッション,sidebar footer,,
```

選 CSV 是因為 Excel、Google 試算表和翻譯平台都能直接開，而且 git diff 看得懂。之後要加語言，就在最右邊加一欄。

### 3.2 參數與複數

- 參數用 `{0}`、`{1}`，譯文可以調換順序。不要用串接拼句子：中文、日文的語序和英文不一樣。
- 英文的單複數用 `.one`、`.other` 兩個 key。中文和日文兩格填一樣的字。
- 譯文裡不放 ImGui 的 `##`、`###`，也不放快捷鍵文字。快捷鍵由程式另外接上。

### 3.3 用語對照

另外放一張 `libs/ui/i18n/glossary.csv`，固定核心名詞的譯法。三種語言要一致，譯者先看這張。範例如下，定稿時再確認：

| en | zh-TW | zh-CN | ja |
|---|---|---|---|
| Space | 空間 | 空间 | スペース |
| Tab | 分頁 | 标签页 | タブ |
| Pane | 面板 | 面板 | ペイン |
| Session | 工作階段 | 会话 | セッション |
| Agent | Agent | Agent | エージェント |
| Host | Host | 主机进程 | ホスト |
| Settings | 設定 | 设置 | 設定 |
| File | 檔案 | 文件 | ファイル |

簡體中文不能直接從繁體轉字：檔案、設定、分頁、視窗這些詞在中國用語不一樣，要照這張表另外譯。

## 4. 內建與外部檔案

| 方案 | 做法 | 優點 | 缺點 |
|---|---|---|---|
| A. 只內建 | 建置時把 CSV 轉成 C++ 原始碼，編進 agent-ui | 單一執行檔，不會缺檔；key 打錯會編譯失敗 | 改一個字就要重建 |
| B. 只用外部檔案 | 執行時讀執行檔旁 `lang/*.json` | 改譯文不用重建 | 檔案可能遺失或版本不合；打包要多帶一個資料夾 |
| **C. 內建為主，外部覆蓋（建議）** | 和 A 一樣內建四種語言；啟動時若資料夾裡有 `lang/<code>.json` 就逐 key 覆蓋，也可以用這個方式加新語言 | 一般使用者不用多帶檔案；譯者改字後重新選一次語言就看得到 | 要多寫一段讀檔與驗證 |

建議用方案 C。外部檔案放在資料夾 `%LOCALAPPDATA%\AgentDesk\lang\` 或 `~/Library/Application Support/AgentDesk/lang/`（`AGENTDESK_DATA_DIR` 有設時跟著它），格式是 `{ "key": "譯文" }`。不認得的 key 寫一行 log 後略過；參數數量不對的譯文不採用，改顯示內建譯文。

### 4.1 建置流程

1. 新增 `tools/i18n_gen`（C++，和其他工具一樣建置，不需要安裝新工具），讀 `strings.csv`，產生兩個檔案：
   - `i18n_keys.hpp`：`enum class Str : std::uint16_t { sidebar_search_tooltip, … };`
   - `i18n_table.cpp`：每個 key 在每種語言的 `std::u8string_view`，沒翻的指向英文。
2. CMake 用 `add_custom_command` 讓 CSV 改變時重新產生，`libs/ui` 編入產生的檔案。
3. 產生器發現下列問題時讓建置失敗：
   - key 重複；
   - 缺英文；
   - 譯文的 `{n}` 參數和英文不同；
   - CSV 格式錯誤。

四種語言大約 3,000 筆字串，執行檔約增加 150～250 KB。

## 5. 程式介面

放在 `libs/ui`，不碰 ImGui，兩個平台共用。

```cpp
namespace ui::i18n {
enum class Lang : std::uint8_t { en, zh_TW, zh_CN, ja };

void set_language(Lang lang);          // UI thread only; takes effect on the next frame
Lang language();
Lang detect_system_language();         // Windows: GetUserPreferredUILanguages; macOS: NSLocale

std::string_view tr(Str key);          // plain text
std::string tr(Str key, std::initializer_list<std::string_view> args);  // {0}, {1}
std::string_view tr_count(Str one, Str other, long n);                  // picks .one/.other
std::string label(Str key);            // "<text>###<key>" for ImGui widgets
}
```

- 用 `enum` 而不用字串當 key：打錯會編譯失敗，查表只是取陣列元素，不需要比對字串，每格畫面呼叫幾百次也不影響效能。
- `label()` 是給 ImGui 元件用的。目前所有元件的 id 都由標籤文字算出來，換語言後 id 會跟著變，會發生下列問題：
  - 開著的彈出視窗會關掉；
  - 摺疊和表格的狀態會遺失；
  - 兩個英文不同的標籤翻成同一個中文時，id 會衝突。

  改用 `文字###key`，讓 id 固定在 key 上，就能避免這些問題。替換時每個元件都要改，漏掉的會在換語言時出問題（見第 10 節）。
- 系統語言對應：`zh-Hant`、`zh-TW`、`zh-HK`、`zh-MO` 對應繁中；`zh-Hans`、`zh-CN`、`zh-SG` 對應簡中；`ja` 對應日文；其他語言一律用英文。

## 6. 在介面上即時切換

- 設定頁「外觀」加「語言」下拉選單，選項是「跟隨系統」、English、繁體中文、简体中文、日本語。各語言的名稱一律用該語言本身寫，不翻譯，方便選錯語言時找回來。
- 命令面板加「切換語言…」。
- 選的語言存在 `ui.json` 的 `"language"`，值是 `"auto"`、`"en"`、`"zh-TW"`、`"zh-CN"`、`"ja"`，預設 `"auto"`。
- 加 `agent-ui --lang <code>` 參數，供截圖與自動化測試使用，不會寫入設定。

ImGui 每一格畫面都會重畫，所以大部分文字在 `set_language` 之後的下一格就會換掉。以下幾處另外處理：

| 項目 | 處理方式 |
|---|---|
| CJK 字形 | 中日韓共用的漢字在各語言的字形不同，例如「直」「骨」。切換語言時，補字字型依語言重新載入，做法和改字級時呼叫 `App::load_fonts()` 一樣：<br>繁中：微軟正黑體／PingFang TC<br>簡中：微軟雅黑（`msyh.ttc`）／PingFang SC<br>日文：Yu Gothic UI（`YuGothM.ttc`）／Hiragino Sans<br>英文：維持現在的正黑體<br>終端機的補字跟著介面語言換 |
| macOS 原生選單 | `main_macos.mm` 的選單抽成函式，切換時重建 |
| 視窗標題、通知文字 | 下次更新時取新字串；已經送出的系統通知不改 |
| 快取的文字寬度與版面 | 檢查有快取 `CalcTextSize` 結果的地方，例如側欄、分頁列、`layout_tips`，切換時清掉 |
| `imgui.ini` 的視窗位置 | 視窗名稱都改用 `###` 固定 id，否則換語言後位置會重置 |
| 版面檔的標題 | `layouts/*.json` 的 `title` 改成 `title_key`，指向表格；mod 自帶的版面沿用原本的 `title` |

## 7. 抽字串的步驟

1. **列清單（半自動）**：`tools/i18n_extract` 掃描 `apps/desktop`、`libs/ui/src`，找出傳給 ImGui 元件、`tok::` 輔助函式和命令表的字串，以及 `+` 串接的句子，輸出一份候選 CSV，附 `檔案:行號`。程式會把 id、路徑、JSON 欄位名稱、格式碼標成「不翻」，再由人工確認。
2. **定 key 與英文**：依畫面命名，例如 `sidebar.*`、`settings.*`、`palette.*`、`welcome.*`、`layout.mac.*`。英文原文照現在的介面，不順便改寫。
3. **替換程式**：一次處理一個檔案或一個畫面。
   - 字串改成 `tr()`；
   - 元件標籤改成 `label()`；
   - 串接的句子改成 `{0}` 格式；
   - 每批都要完成建置、測試，並截圖比對，確認英文畫面和替換前完全一樣。
4. **防止回頭**：加一個 ctest（`UiStringLiterals`），掃描 `ImGui::Text/Button/MenuItem/...` 和 `tok::` 呼叫裡含英文字母的字串，有新增就失敗。少數例外列在白名單。

## 8. 翻譯與驗收

- **英文**：就是原文。
- **繁中**：依台灣用語與第 3.3 節的用語表。
- **簡中**：依中國大陸用語另外翻，不從繁中轉字。
- **日文**：先產生初稿，再請懂日文的人校對。

驗收：

| 項目 | 方法 |
|---|---|
| 表格完整 | ctest `I18nTable`：<br>四種語言都沒有未翻譯的欄位（翻譯期間只列警告，正式發布前改成測試失敗）<br>參數一致<br>程式裡沒有用到的 key 要列出 |
| 不重疊、不截斷 | 每種語言對每個內建版面用 `--lang` 加 `--screenshot` 各截一張圖，Windows 與 macOS 都要；`max` 欄有值的字串，產生器檢查字寬 |
| 即時切換 | 開著設定頁、彈出視窗和分割面板時切四次語言：狀態不遺失，視窗位置不變，字形換成該語言的字形 |
| 英文不變 | 替換前後的英文截圖逐張比對 |

## 9. 分期與工作量

| 階段 | 內容 | 估計 |
|---|---|---|
| 0 | PRD 升版、設計文件加一節與 ADR-46、用語表定稿 | 0.5 天 |
| 1 | `i18n_gen`、`ui::i18n`、設定選項、`--lang`、字型依語言載入、ctest | 1.5～2 天 |
| 2 | `i18n_extract` 加上人工整理出完整的英文表 | 1～1.5 天 |
| 3 | 依畫面替換程式（含 450 處串接句與 `###` id），每個畫面一個 commit | 4～6 天 |
| 4 | 繁中、簡中、日文初稿，填進表格 | 1.5 天 |
| 5 | 四種語言、兩個平台截圖檢查並修版面；外部覆蓋檔（方案 C） | 2 天 |

合計大約 10～13 個工作天，不含日文校對。第 3 階段可以分批合併：還沒替換的畫面繼續顯示英文，功能不受影響。

## 10. 風險

- **ImGui id 變動**：沒有改用 `label()` 的元件，換語言後狀態會遺失或 id 衝突。第 7 節的 ctest 只能擋新增的字串，替換時要逐一看過。
- **版面寬度**：寬度寫死的地方，例如側欄品牌、分頁標題、按鈕，在中文下通常較短、比較安全。之後若加德文、法文等較長的語言，要再全面檢查一次。
- **和 herdr 的對照**：ADR-15 以 herdr 為規格，herdr 只有英文。英文介面維持不變；其他語言視為 AgentDesk 自己的延伸，在設計文件註明。
- **mod**：mod 的文字由 mod 自己決定。之後如果要讓 mod 也能翻譯，再在 `mod_api.h` 加「目前語言」的查詢，這次不做。

## 11. 要使用者決定的事

1. 用方案 C（內建為主，外部覆蓋）還是只做方案 A。
2. 第 3.3 節用語表的譯法，特別是 Space、Session、Agent、Host 要不要翻。
3. 預設 `"auto"`（跟著系統語言）還是預設英文。
4. 日文由誰校對。
