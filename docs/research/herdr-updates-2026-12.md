# herdr 更新追蹤（2026-12）

查閱日期：2026-12-09；12-09～12-29 的更新在第 5 節（2026-12-31 補）。上一次研究停在 herdr-app `321c9a8`、herdr-core `c751780`（`herdr-app-review.md`、`herdr-reference.md`，2026-11-16～18）。這份記錄之後三個 repo 的變化，以及 AgentDesk 要不要跟。下面寫的都是讀原始碼、CHANGELOG 和 commit 看到的行為，沒有執行 herdr。

| repo | 起 | 迄 | 期間的版本 |
|---|---|---|---|
| herdr-app | `321c9a8`（2026-11-16） | `68723d0`（2026-12-09），297 個 commit | 0.1.17（11-22）、0.1.18（11-24）、0.1.19（12-03）、0.1.20（12-03）、0.1.21（12-08） |
| herdr-core | `c751780`（2026-11-17） | `eba403a`（2026-12-09），67 個 commit | 0.1.22（11-22）、0.1.23（12-01）；之後的 network 等功能還沒發布 |
| herdr（主產品） | `ee5bfb50`（2026-10-29，11-16 前最後一個） | `fc0f99a5`（2026-12-05），9 個 commit | 標籤 `preview-2026-12-05-47171967debc`；正式版仍是 v0.9.5 |

herdr-app 隨附的 core 版本（`distribution/core-version`）在這段期間是 0.1.11～0.1.13；app 自己會把 core 更新到同一代的最新版。

## 1. herdr-app 的變更

### 1.1 預設版面改版（0.1.19）

- **換掉預設的 `main` 版面**（`94f1d18`、`6e8b586`）。新的 `defaults/layouts/main.json` 改用三個新 mod：`sheet-side`（側欄：Spaces、Agents、底部）、`sheet-tabs`（分頁列）、`sheet-pane`（面板標題列）。舊的 `spaces`、`agents`、`tabs`、`pane`、`workspace-chrome`、`workspace-status` 還在，留給自訂版面用。
- **分頁、標題列和程式是同一片表面**。工作區外面是 `chrome` 底色，裡面的 `sheet` 是圓角 11 的 `background` 底色，目前分頁的底色跟 sheet 相同，左右兩邊各有一個 9 px 的「腳」（`foot-left.svg`、`foot-right.svg`）接到 sheet 上。分頁高 35，分頁列區塊 46 px，側欄底部從 69 px 縮成 32 px。
- **拿掉狀態列**（`aa4b74e`）。Agent 數量移到 Agents 標題；依 space 分組時一起顯示幾個需要你。
- **面板標題列顯示資料夾和 git 分支**（`256acfa`），高度 32。
- **分頁顏色跟著程式走**：分頁裡只有一個面板（或有面板放大）、而且程式在 alternate screen 畫滿自己的底色時，目前分頁改用那個顏色，文字依亮度選黑或白（`sheet-tabs/main.js` 的 `inkOn`；`7cefd73`）。
- **Space 標記可選顏色點或字母**（`249fbb8`）。預設是顏色點，字母模式是有顏色的方塊加第一個字（或開頭的 emoji），窄欄也一樣。
- **子 Agent（helpers）可以預設收合**（`76c7ddd`）。使用者自己對每個 Agent 的收合會保留到下次啟動；需要你的子 Agent 一定顯示。
- **升級時保留舊狀態**：一連串 commit 處理舊版存下的版面、Agent 釘選與時間、面板、機器收合在升級和降級時不遺失（`f77304c`、`65b686a`、`6c43e4b`、`f3798eb`、`e45974c` 等）。

### 1.2 分頁列

- **溢出時顯示隱藏分頁數，不再有捲軸**（0.1.21，`29d8995`、`f8838b8`）。左右兩端各有一顆圓角膠囊「‹ N」「N ›」，旁邊加 36 px 的漸層遮罩；點下去開一個 220 寬的彈出清單，列出那一側被捲出去的分頁（程式圖示、名稱、spinner 或狀態點），可用方向鍵和 Enter 選。
- **窄視窗仍保留分頁和視窗按鈕**（`f6560e9`）：寬度不夠時改用緊湊模式，按鈕變小，目前分頁可以壓縮到只剩圖示和名稱。
- **Agent 分頁跟著執行中的程式**（`a2e8e3f`）：從「+」開的 Agent 分頁不命名，標籤顯示程式或它的工作階段標題，程式結束後回到 shell 的名稱；雙擊才是自己取名。
- 分頁回到只剩一個面板時，放大狀態自動解除（`1f6b50a`）。

### 1.3 面板外框與終端機周邊

- **淡化沒選到的面板**（0.1.18，`e1e471a`）：面板外框的 `veil`（0～1）會在其他面板上蓋一層終端機背景色。放大的分頁不淡化，滑鼠點擊照樣穿過。新預設版面用 0.15。
- **`focus_lone: false`**（`1e90824`）：分頁只有一個面板或放大時，不畫焦點框線。新預設版面採用。
- **全螢幕程式的底色延伸到 padding**（`4eec498`、`2c2198b`、`0612fbb`、`3784768`）：在 alternate screen 上，某個顏色佔可見格子 80% 以上時，`terminal_padding` 填那個顏色（降到 70% 以下、而且周邊不到 80% 才換掉）；滿寬的頂列、底列或滿高的側欄可以延伸到邊緣，只佔一部分邊的分頁或膠囊不延伸。0.1.20 修掉 OpenCode、htop、Vim 的頂列被拉成兩倍高的問題。
- **標題列可用程式底色**（`7cefd73`）：標題列設 `"program_background": true` 時，在上述條件下改畫程式的底色，mod 可從 `panes()` 的 `program_background` 取得顏色來選字色。
- **圓角**（`1eecb31`、`e36703b`）：版面的 row、column、stack 和個別面板外框都能設 `corners`（四角半徑加外側顏色）。
- 視窗半透明（`window_blur`、`terminal_opacity`）這段期間只有小幅相關改動，不在本文範圍。

### 1.4 設定與版面選項

- **版面可以宣告自己的選項**（`5d5ae00`、`3f80ecb`、`54f489c`）：版面 JSON 的 `options` 列出選項（`kind: choice`、說明、預設值），可帶 `set` 指定各選項要覆寫的版面節點。設定 › Look 會顯示目前版面的選項，值存在 `settings.json` 的 `layouts.<版面>`。新預設版面有四個：Pane gaps（off／4／8／12）、Sidebar button（收成窄欄或隱藏）、Space marks、Helpers。
- **設定頁改成卡片分組**（`b438da6`）。
- **Files、Changes 的 bare 模式**（`f166966`）：在版面區塊的 `props` 加 `bare: true`，拿掉面板自己的外框和標題，由版面決定外觀。新預設版面的右側面板用這個。
- 設定檔存不下來時，Setup 仍使用選定的 herdr-core，不動原檔（`0f25a0d`、`1e8a27f`）。

### 1.5 終端機繪製與輸入

- **Shift＋點擊延伸選取**（0.1.18，`507aa67`）。
- **粗體可另設字重**（`11c9f82`）：`font_weight_bold`，設定檔或版面都能設。
- **右到左文字**（0.1.19，`c42693b`）：`terminal_rtl: true` 時以 Unicode bidi 重排希伯來文、阿拉伯文，預設關閉。文件寫明自己會重排的程式（例如終端機版 Emacs）會被反過來，阿拉伯字母可能不相連。
- **kitty 圖片**：依放置偏移與堆疊順序畫（`8080824`、`b75f103`），synchronized output 期間不丟圖（`3190cc0`），每個指令只回一次（`91a5a55`）。
- 協商後的格子尺寸改變時重新整理（`14b5102`）；滑鼠輸入後的重繪優先（`f83a1c2`）。
- macOS 上快速繪製時捲動和打字會卡住的問題（0.1.21，#1755），是改用主佇列的 CADisplayLink 解決的（`8736fa8`、`fc47fb7`）。
- 啟動終端機改在 UI 執行緒以外進行（`85bad9d`）。
- 搜尋結果維持單行（`4c14b47`）；淺色主題的暗字對比提高（`4e51bb1`）；滑鼠按下時收起 tooltip（`8f8b591`）。

### 1.6 控制權與尺寸

- **顯示別的 client 在控制這個面板**（0.1.21，`793d99a`、`a5b0c75`）。core 回報的尺寸和自己算出的尺寸不同，而且超過 700 ms（core 每 500 ms 回報一次，留一個週期給一般的 resize）時，面板改用對方的尺寸畫，沒用到的區域畫 45 度斜線，右上角出現膠囊「Another client is controlling this pane」加「Click to fit」按鈕。打字、貼上、按「Click to fit」會送出自己的尺寸，取回控制。尺寸變化改由 core 的 `SIZE_CONTROL` 串流通知（見 2.2）。

### 1.7 更新機制（0.1.21）

- **三種更新模式**（`678c25f`）：`settings.json` 的 `updates` 可以是 `auto`（預設，每小時檢查、自動下載，結束或按 Restart 時換版）、`notify`（每小時檢查，提供 Download 按鈕，使用者決定何時下載和重開）、`off`（只有按 Check now 或 `app.check_updates` 才檢查）。設定 › Updates 可切換。
- 環境變數 `HERDR_APP_NO_UPDATE` 非空而且不是 `0`／`false` 時，蓋過設定、完全不更新，給套件管理員用；macOS 從 Finder、Dock 啟動拿不到 shell 的環境變數，所以 Homebrew cask 改在設定檔寫 `"updates": "off"`。
- 設定檔其他部分壞掉時，仍單獨讀出 `updates` 的值（`settings.rs` 的 `read_updates_setting`）；讀不到就沿用目前的模式。
- 新增 `app.download_update`；core 只在 auto 模式、app 更新後才自動更新。

### 1.8 WSL（0.1.19）

- **把「這台電腦」放進 WSL 執行**（`950da93` 以及後續一串修正）：Windows 版在設定 › Machines 選一個 distro，重新啟動後終端機、Agent、檔案都在 Linux 裡，herdr-app 本身仍是 Windows 程式。distro 裡沒有 herdr-core 時 Setup 會提議安裝；關視窗後 WSL 繼續跑，換環境時才放掉舊 distro。新增 `app.restart`。
- 後續修正：連線卡住會逾時（`c535fc7`）、檔案連結轉成 Linux 路徑（`dfde60c`、`121ba3d`、`a020822`）、存檔保留權限與擁有者（`3541679`、`6481568`、`e7b5b2e`）、worktree 對話框平行查詢並顯示錯誤（`21914a5`、`8acf8ec`）、exec 要求指定的工作資料夾存在（`06e1dc0`）。

### 1.9 Windows 安裝與解除安裝

- **加上解除安裝程式與「已安裝的應用程式」項目**（`68723d0`）：`distribution/install.ps1` 在 `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\Herdr` 寫入名稱、版本、圖示與 `uninstall.ps1` 的命令；`uninstall.ps1` 移除安裝資料夾與 `.old`、`.new`、`.download` 等更新留下的檔案，以及使用者 PATH 裡的項目。設定、mod 和 herdr-core 保留。

### 1.10 Agent、命令與 worktree

- **`agent.select {index}`**（0.1.18，`7c23063`）：依 Agent 清單的導覽順序跳到第 N 個（1 起算），keys.json 可寫 `agent.select:3`。導覽順序由顯示 Agent 的 mod 以 `setAgentOrder` 公布。
- **`terminal.send_key {keys, terminal?}`**（`583985d`）：用 keys.json 的寫法送一個按鍵，依程式目前的鍵盤模式編碼，走和打字相同的連線。
- **關分頁不再結束 `--outlive-parent` 的子程式**（`0369929`）：關閉面板、分頁、space 會結束裡面的終端機，core 一併結束依附的子程式，但以 `--outlive-parent` 啟動的留著。`terminal.kill` 沿子 Agent 樹往下，遇到有面板或 `herdr.space` 標籤的子項就停。
- Remove worktree 先停掉該 space 的程式再刪資料夾（`a282ed5`）；先檢查再關閉任何東西、拒絕主 checkout、提示被鎖住的 worktree（0.1.17）。
- Files、Changes 共用一次 git 掃描，掃描很慢時放慢頻率，視窗沒焦點時停止（`f2af8ed`）。
- `AGENTS.local.md`：Agent 會讀使用者在 Herdr 資料夾放的筆記，herdr 不覆寫（`fa1f952`）。
- 0.1.17 撤回三個內建程式（BoldCreate、Empryo、swival；`9136d63`、`ff8aa64`、`35a4b21`）。

### 1.11 mod API

這段期間加了很多 JS mod 介面，大多是 herdr 的 GPUI 元件特有的。列出和終端機、Agent 有關的：

- 讀取終端機的列內容（`f3f49ee`）、以精確端點設定選取（`455710f`）、Agent 狀態的變動時間（`991ecef`）、送按鍵（`583985d`）。
- 在命令面板加項目（`1ef2a79`）、系統檔案選擇器 `pickFiles`（`418c542`）、視窗是否可見（`2a5ab23`）。
- 0.1.17 的 link handler（`4deb605`）：mod 可以接手終端機裡 Ctrl／Cmd＋點擊的連結與檔案路徑，版面以 `link_handlers` 開啟；後續傳入行號與欄號（`8c234c7`），卡住會逾時（`437acfa`）。
- mod 執行環境獨立成 `crates/herdr-shell`（`e770ba7`）。

### 1.12 GPUI 升級

約 100 個 commit 是把內含的 GPUI 升到 0.3.14、gpui-base 升到 0.11.0（`ab59e73` 起，標為 `fix(vendor)`／`chore(vendor)`），逐一補回原本對捲動、輸入框、Markdown、Tab 焦點順序、macOS 繪製時機的修補，記在 `vendor/PATCHES.md`。對使用者的行為大致不變，AgentDesk 不需要跟。

## 2. herdr-core 的變更

### 2.1 重開機後讓程式自己回來：OSC 7577（0.1.23）

- 做法（`1f90391`、`2e8043a`）：core 對每個終端機產生隨機 token，透過環境變數 `OSC7577_TOKEN` 交給程式。程式送 `ESC ] 7577 ; pid=…:time=…:argv=<base64,…>:cwd=<base64>:mac=… ST` 告訴終端機「要接回我，請執行這個命令」，`mac` 是用 token 算出的 SHA-256 驗證碼，時間戳只接受前後 60 秒內，序列上限 8192 bytes；`clear=1` 清除。程式碼在 `crates/herdr-core/src/resume.rs`、`resume/protocol.rs`。
- 重開機、core 當掉或 core 停止後，`keep` 的終端機會在原資料夾用這個命令重新啟動，沒有回報的仍是開一個新 shell。規格在 superlogical 的 program-resume 文件（`https://www.superlogical.com/rex/docs/build/program-resume`），目前有支援的是 pi。
- 限制（`SKILL.md`）：core 不能以提升的權限執行、狀態資料夾要私有；Windows 上必須在使用者設定檔資料夾內、要有 PowerShell。程序被 SIGHUP、SIGTERM 結束時保留恢復命令，其他訊號清除。
- herdr-app 隨之改說明：kept 面板會回到原資料夾，有回報 OSC 7577 的程式會重新啟動（`1180a5c`）。

### 2.2 尺寸與控制權的串流通知

- `469c7c3`：新的 frame 類型 7 `SIZE_CONTROL`（core → viewer：u16 欄、u16 列、u8 旗標，bit 0 表示這個 viewer 在主導）。viewer 在 `hello.features` 看到 `size_control`、attach 時要求並確認後才使用。通知夾在位元組串流中的正確位置，排在接下來的 DATA 前面；第一則在 attach 的畫面之前送出；每次真的改尺寸都送一則，即使程式沒有輸出。
- viewer 可以在 FACTS 裡附上偏好的 `size`，這不會取得控制；RESIZE、取得焦點、使用者輸入才會。`resumed: true` 的 attach 是被動加入。
- herdr-app 用它來畫 1.6 的「另一個 client 正在控制」。

### 2.3 終端機輸入輸出

- **輸出公平排程**（`8519dde`）：holder 的輸出改成在多個終端機間輪流，大量輸出的終端機不會餓死其他的。
- **DSR 的 `0n` 也排在圖片查詢的回覆後面**（`0c5908c`），和 DA1 的處理相同。
- 多個視窗顯示同一個終端機時，圖片查詢只回一次（`bcd1a97`）。
- 大量彩色輸出時 viewer 不再掉資料（`a62bb79`）；關閉終端機不會讓全螢幕程式在背景凍住（`59dfb26`）；重啟後立刻當掉也保留重啟前的畫面（`3407043`）。
- 程式回覆終端機的字串被當成打字時，`hc send` 不再等 60 秒（`52edd21`）。
- 讀取歷史可以跨過全螢幕程式裡的圖片接起來，讀不完整時說明原因（`81a2cb6`）。

### 2.4 環境與其他

- **終端機不再繼承啟動 core 的程式的環境**（0.1.23，`c0a21b9`）：例如 core 從 Claude Code 裡被啟動時，`CLAUDE_CODE_*` 不再傳給每個終端機；Windows 上終端機取使用者與系統的環境變數。
- `hc ls --format table`（`7cb4de4`）、`hc ls --on <機器>` 列出另一台機器的終端機（`f35a668`）；`hc events --doc <名稱>` 只訂閱指定文件（0.1.22）。
- 跨機器貼大檔改成分段傳送（0.1.22 的 `put` 系列）；磁碟滿時仍能啟動終端機，恢復空間後自動續存（0.1.22）。
- `hc wait`：沒有忙碌的子項時立刻返回（`23bae62`），呼叫端斷線時取消（`53ff0d0`）。
- **network（未發布）**：先有 `herdr home`（`0b968a2`），後來改成以管理裝置為中心的點對點加密網路，加上託管的 relay（`a3e16bb` 起：`hc login`、`hc invite`、`hc join`、`hc network …`）。`f3add5c` 把這些指令從說明裡拿掉，目前還沒正式釋出。
- **sandbox**（`e2feb90`）：sandbox 可走 TCP、proxy 和自訂 CA；`hc machine add --hidden` 讓短期的機器不出現在選單和側欄（取代原本的 `--temp`）。

## 3. herdr 主產品的變更

- **採用 OSC 7501 程式狀態**（`3e31b84e`）：回覆 `ESC ] 7501 ; ? : states=idle,working,done,blocked,error : kinds=permission,question,auth`，回覆依查詢在串流中的位置排序（和 DA1 的先後保持一致）。只接受根紀錄：帶非空 `id` 的回報忽略；`done`、`error` 都當成 idle；`clear` 清除。
- **有回報的 Agent 自己決定面板的身分與狀態**（`275f864a`）：程式用 OSC 7501 的 `app` 報上名稱後，以它為準，不再用畫面偵測覆蓋。
- **Copilot CLI 偵測**（`e1f538ce`、`47171967`）：更新畫面比對規則，抓工作中與等待權限的狀態。
- 淺色終端機上保持主題可讀（`8734523b`）；不再為停止讀取的 TUI client 排隊舊畫面（`48987295`）；交接讀取中斷時重試，500 個以上面板時回收 shell（`e8d7d970`）。

## 4. 對 AgentDesk 的影響

「AgentDesk 現況」是 2026-12-09 grep `apps/`、`libs/` 與設計文件的結果，查不到就寫「未查到」。

| 項目 | herdr 現況 | AgentDesk 現況 | 建議 |
|---|---|---|---|
| 新預設版面（sheet 系列） | 分頁與程式同一片表面、沒有狀態列、Agent 數在 Agents 標題、面板標題顯示分支（1.1） | `workspace` 仍是舊的 herdr main：28 px 狀態列、字母頭像、面板標題顯示資料夾（設計文件 7.2、7.3；`apps/desktop/panes.cpp` 的標題列沒有分支） | 已做（2026-12-31）：內建版面 `sheet`，改為預設，ADR-50（原判斷：待決。屬於 ADR-15 的複刻範圍，但會動到預設外觀和 7.25 的對照表。建議先做成新的內建版面，使用者確認後再考慮換成預設） |
| 分頁溢出顯示隱藏數 | 兩端「‹ N」「N ›」膠囊加漸層，點開清單（1.2） | `tab_bar.cpp` 的 `scroll_to_active_tab` 只捲動，看不出還有幾個分頁 | 跟進。只動 UI，工作量小 |
| 分頁剩一個面板時解除放大 | 自動解除（`1f6b50a`） | `Workspace::remove` 只在移除的就是放大中的面板時才清掉 `zoomed`（`libs/ui/src/workspace.cpp` 第 496 行）；未查到「剩一個面板」的處理 | 跟進。小修正 |
| Shift＋點擊延伸選取 | 有（`507aa67`） | Shift 只用來不把滑鼠交給程式（設計文件 7.9）；`terminal_view.cpp` 未查到延伸選取 | 跟進 |
| 淡化沒選到的面板（`veil`）與 `focus_lone` | 版面欄位，新預設 0.15 與 false（1.3） | 未查到 | 跟進。版面引擎加欄位就能用；可以和新預設版面一起做 |
| 全螢幕程式底色延伸到 padding 與標題列 | 80%／70% 規則與 `program_background`（1.3） | 未查到 | 已做（2026-12-31）：只在 Sheet 版面，7.28（原判斷：待決。和新預設版面綁在一起，單獨做的效果有限） |
| 版面宣告選項、設定頁卡片 | `options` 由設定 › Look 顯示（1.4） | Terminals 版面的選項寫在程式裡（7.19、`terminals_options`）；`libs/ui/src` 未查到通用的 `options` | 部分做（2026-12-31）：設定頁改成卡片，Sheet 的四個選項寫在程式裡，沒有通用的 `options`，ADR-50（原判斷：待決。要採用新預設版面時才需要） |
| 控制權顯示 | 依 `SIZE_CONTROL` 判斷；用對方的尺寸畫、空白處畫斜線、「Click to fit」；打字或聚焦就取回（1.6、2.2） | 一個 session 只有一個控制者；別的視窗持有時顯示唯讀橫幅和「Take control」（`panes.cpp` 的 `pane_banner`），唯讀面板裁切顯示（設計文件 4.6、7.9） | 部分跟進。控制權規則不改（設計文件的不變式）；可以參考 herdr 的畫法，在唯讀面板用斜線標出沒用到的區域，橫幅措辭不變 |
| 尺寸串流通知（`SIZE_CONTROL`） | core 在串流中依序送尺寸與控制者（2.2） | 快照帶 rows／cols（`libs/protocol/src/messages.cpp` 第 249 行），尺寸只由控制者決定 | 不跟進。AgentDesk 的協定已經用快照與 generation 處理尺寸，沒有 herdr 多 viewer 協商的問題 |
| OSC 7501 | 主產品開始採用；只收根紀錄，`done`／`error` 當 idle，回覆列出 states 和 kinds（3） | 完整實作 Revision 0.4，含 `id` 子紀錄、`kind`、`progress`（`libs/terminal/src/program_status.cpp`）；回覆 `ESC ] 7501 ; ? ST` 不列清單，依規格表示預設集合 | 不跟進。AgentDesk 已經更完整。之後若發現有程式要求明列 states，再補 |
| 回報的程式決定面板身分 | 以 OSC 7501 的 `app` 為準（`275f864a`） | host 存 `agent.app`，UI 以 `agent_app` 辨識程式（`apps/desktop/programs.cpp` 第 56 行） | 已有 |
| 程式恢復：OSC 7577 | core 給 token，程式回報恢復命令，重開機或 core 當掉後自動重啟（2.1） | 已實作（設計文件 7.12、ADR-49） | **已做**（2026-12-31）|
| 更新模式 | `updates`: auto／notify／off，`HERDR_APP_NO_UPDATE` 蓋過設定，設定檔壞了仍讀得到這個鍵（1.7） | 發布包一律每小時檢查並自動下載，關不掉，只能不設 `AGENTDESK_RELEASES_URL`（設計文件 5.1）；`apps/desktop` 未查到更新模式設定 | 跟進。加 `ui.json` 的 `updates` 三種模式和對應的環境變數，設定 › Updates 加切換；檢查時程沿用 5.1 |
| Windows 解除安裝與「已安裝的應用程式」 | `install.ps1` 寫入 HKCU 的 Uninstall 機碼，附 `uninstall.ps1`（1.9） | 發布 zip，解壓即用，「不寫登錄檔」（`docs/user-guide.md` 第 11 行） | 不跟進。改成安裝程式時再看 |
| WSL 當本機環境 | 整個 core 跑在 WSL 裡（1.8） | 有 `wsl-<distro>` shell profile（`apps/desktop/programs.cpp` 第 113 行），agent-host 在 Windows 上 | 不跟進。需要 Linux 版 agent-host，不在目前的平台範圍內 |
| `agent.select:<n>` | 依 Agent 清單順序跳到第 N 個（1.10） | 有 `agent.next`、`agent.prev`、`agent.focus:<id>`（7.6）；未查到 `agent.select` | 跟進。小功能，keys.json 可綁 |
| `terminal.send_key` | 用 keys.json 的寫法送一個按鍵（1.10） | keys.json 有 `send:<文字>`（7.7）；未查到 `send_key` | 不跟進。`send:` 已經涵蓋常見用途 |
| 關分頁保留 `--outlive-parent` 子程式 | core 結束依附的子程式，例外者保留（1.10） | `terminal.kill` 含子 Agent（7.6）；未查到 outlive 的對應 | 不跟進。AgentDesk 的子 Agent 模型不同，有需求再議 |
| Files／Changes 的 git 掃描 | 共用一次掃描，慢時放慢，視窗沒焦點時停止（1.10） | `GitCache` 共用、監看 git 資料夾，視窗沒焦點時不做 60 秒的定期刷新（`apps/desktop/git_cache.cpp` 第 48 行、`sidebar.cpp` 第 722 行） | 已有 |
| 啟動終端機不卡 UI | 移到 UI 執行緒以外（`85bad9d`） | `session.create` 是非同步呼叫（`apps/desktop/sessions.cpp` 第 41 行） | 已有 |
| 子 Agent 收合、Space 標記樣式、側欄按鈕行為 | 版面選項（1.1、1.4） | 有 `sidebar.rail` 和機器群組收合（`sidebar.cpp`）；未查到子 Agent 收合與顏色點標記 | 已做（2026-12-31）：Sheet 的選項，7.28（原判斷：待決。跟新預設版面一起決定） |
| 粗體字重 | `font_weight_bold`（1.5） | 固定載入 JetBrains Mono Bold（`libs/ui/src/fonts.cpp` 第 243 行） | 不跟進。需求低 |
| 右到左文字 | 有，預設關（1.5） | 未查到；libvterm 和目前的繪製都沒有對應 | 不跟進 |
| kitty 圖片 | 有 | 原本不跟進；使用者 2026-12-31 要求後已做（設計文件 7.29、ADR-53） | 已做 |
| holder 輸出公平排程、DSR 排在圖片查詢後 | core 修正（2.3） | 每個 session 有自己的 reader 與 actor 執行緒（CLAUDE.md 的執行緒模型）；不支援圖片查詢 | 不跟進。架構不同 |
| 終端機不繼承啟動者的環境 | core 一律從登入環境啟動（2.4） | agent-host 沿用啟動者的環境（`libs/ipc/src/host_launcher.cpp` 第 43 行呼叫 `spawn_detached` 時沒有給環境），終端機再以 host 的環境加覆寫組成（`libs/platform/windows/src/pty_process.cpp` 第 38～56 行）。所以 host 若是由 Claude Code 裡的 `agentctl` 帶起來，之後每個終端機都會帶到 `CLAUDE_CODE_*` 這類變數 | 跟進。Windows 可用使用者設定檔的環境區塊啟動 host；macOS 要另外看。先在設計文件記成待辦再實作 |
| Copilot 偵測 | 以畫面規則判斷（3） | ADR-09：不從畫面文字推斷狀態 | 不跟進 |
| mod API 新介面 | 大量 JS 介面（1.11） | C++ DLL 介面，只有 run、send、notify、exec、add_command、sessions、setting 等（`libs/modapi` 的 `mod_api.h`） | 不跟進。有實際需要的 mod 時再個別加 |

### 建議的先後

1. 更新模式（auto／notify／off 與環境變數）。
2. 分頁溢出顯示隱藏數。
3. Shift＋點擊延伸選取、分頁剩一個面板時解除放大、`agent.select:<n>`：都是小修正，可以一起做。
4. `veil` 與 `focus_lone` 放進版面引擎。
5. agent-host 啟動時不沿用啟動者的環境。
6. 唯讀面板用斜線標出沒用到的區域。
7. 新預設版面（含全螢幕底色延伸、版面選項、子 Agent 收合）與 OSC 7577 列入待決，交給使用者決定。

## 5. 2026-12-09～12-29 的更新

查閱日期：2026-12-31，做法同前：讀 commit 與原始碼，沒有執行 herdr，也沒有執行 Codex。三個 repo 這段期間都沒有發布新版，以下都還在 master 上。

| repo | 起 | 迄 | 版本 |
|---|---|---|---|
| herdr-app | `68723d0` | `51704c8`（2026-12-29），31 個 commit | 仍是 0.1.21 |
| herdr-core | `eba403a` | `d9b3e0d`（2026-12-29），30 個 commit | 仍是 0.1.23 |
| herdr（主產品） | `fc0f99a5` | 沒有變化 | 仍是 v0.9.5 |

沒有任何 commit 處理輸入法、按鍵重複、Enter 自己送出或遠端桌面。AgentDesk 的誤送 Enter 是自己查出來的問題（設計文件 7.9）。

### 5.1 主要變更

- **Windows 上回報 win32-input-mode 的狀態**（core `8789776`）。程式查詢 `CSI ? 9001 $ p` 時，core 以前回 0（不認得），現在回 1（開）或 2（關）。Codex 的原始碼要 2004 與 9001 兩個查詢都得到支援的回覆，才會在 ConPTY 下啟用 bracketed paste；否則貼上多行文字時，每個換行都等於按一次 Enter。
- **子紀錄 blocked 時整個終端機算 blocked**（core `74d904e`）。程式還沒送根紀錄、只有某個 `id` 回報 `blocked` 時，終端機顯示需要你；根紀錄出現後以根紀錄為準。
- **「Go to」找得到更多東西**（app `c958788`、`27783c6`）。分頁名稱和分頁列一致；輸入的每個詞都要命中，不拘順序；除了看得到的名稱，也比對面板、終端機與沒有面板的子終端機的名稱和標題，靠這些名稱找到的列在後面，並顯示命中的名稱。
- **以實際的面板尺寸開終端機**（app `11ca88f`）。程式從第一個 byte 起就是正確的欄列數，不會先以預設尺寸畫一次再重排。唯讀膠囊的文字改成「Terminal size differs from this pane」。
- **系統通知**（app `b0e6d7d`）。`notifications` 可選 `in_app` 或 `system`，設定裡有測試通知的按鈕。
- **設定改成可以移動的視窗**（app `1f28897`、`14a1295`；只讀了部分 diff）。
- **專案自己的 mod**（app `b023a39`；只讀了部分 diff）。使用者核准後，該專案的 space 才會載入。
- **git 分支圖字元**（app `f68344d`）。自己畫 U+F5D0～F60D，不靠字型。
- 其他修正：滾輪設定成一次一頁時不再凍住（app `4781594`）；自訂的複製貼上鍵也用在文字欄位（app `d72356d`）；macOS 螢幕睡眠喚醒後繼續畫（app `b2d1c24`）；經 SSH 啟動 core 時保留遠端的環境變數（core `342a780`）；viewer 離開後保留終端機尺寸（core `659a754`）。
- 其餘是 network（邀請、relay、裝置名稱）、機器選擇器、效能與相依套件更新，AgentDesk 沒有對應的功能。

### 5.2 對 AgentDesk 的影響

「現況」是 2026-12-31 查 `apps/`、`libs/` 與設計文件的結果。

| 項目 | AgentDesk 現況 | 結論 |
|---|---|---|
| 回報 win32-input-mode | 原本回 0。以隨附 ConPTY 實測，查詢會原樣送到 host 的引擎 | **已做**（2026-12-31，設計文件 7.9）。改後同一個實測回 1 |
| Go to 的名稱與多詞搜尋 | 原本只比對「space 分頁 程式」一整串，沒命名的分頁顯示編號 | **已做**（2026-12-31，7.6） |
| 子紀錄 blocked | 原本只看根紀錄 | **已做**（2026-12-31，設計文件 3.5），規則和 core 相同。沒查到 Claude Code 會不會只送子紀錄：OSC 7501 規格把怎麼顯示交給終端機決定，也沒有提到子 Agent；Claude Code 2.1.358 的程式檔裡讀不到回報的內容，又不能執行它。有根紀錄時行為不變，所以只會補上原本漏掉的狀態 |
| 以實際尺寸開終端機 | 原本建立時沒送 `cols`、`rows`，程式先看到 120×40 | **已做**（2026-12-31，7.4） |
| git 分支圖字元 | `sprites.cpp` 沒有這一段 | 低優先。用這組字元的程式不多 |
| 系統通知 | 原本不使用作業系統的通知中心 | **已做**（2026-12-31，設計文件 7.5、ADR-52），預設仍在視窗角落 |
| 設定改成可移動的視窗 | 原本是固定的對話框 | **已做**（2026-12-31，7.8、7.15） |
| 專案 mod | mod 是 C++ DLL，會執行原生程式碼 | 不跟進。跟著專案載入 DLL 的風險太高 |
| 滾輪一次一頁、network | 沒有對應的功能或問題 | 不跟進 |
| viewer 離開後保留尺寸 | 尺寸只由控制者決定，離開後不變 | 已有 |

### 5.3 第 4 節「跟進」項目的進度

| 項目 | 狀態（2026-12-31） |
|---|---|
| 分頁剩一個面板時解除放大 | 已做 |
| Shift＋點擊延伸選取 | 已做 |
| `agent.select:<n>` | 已做 |
| 更新模式 auto／notify／off | 已做（設計文件 5.1）。環境變數是 `AGENTDESK_NO_UPDATE`；沒有抓更新紀錄（changelog） |
| 分頁溢出顯示隱藏數 | 已做（7.3）。目前分頁不算在隱藏數裡，邊緣的漸層也不蓋住它 |
| `veil` 與 `focus_lone` | 已做（7.2）。預設版面的 `veil` 是 0.15，和 herdr 目前的預設版面相同；`focus_lone` 只提供選項，預設不變 |
| agent-host 不沿用啟動者的環境 | 已做（3.1、ADR-48，差異列在 ADR 裡） |
| 唯讀面板的斜線 | 已做（7.3） |

### 5.4 接下來的建議順序

原本排的前四組（環境變數與終端機尺寸、分頁溢出與更新模式、子紀錄 blocked、`veil` 與斜線）都在 2026-12-31 做完。剩下的四項（系統通知、可移動的設定視窗、新預設版面、OSC 7577）使用者要求全部做，也在同一天做完：設計文件 7.5、7.15、7.28、7.12，ADR-49、ADR-50、ADR-52。
