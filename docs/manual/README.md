# AgentDesk 操作手冊

這份手冊照使用的順序說明 AgentDesk 怎麼操作，每一節附一張截圖。完整的功能說明與所有選項在[使用說明](../user-guide.md)。

除了第 2 節的主畫面（Windows、AgentDesk Sheet 版面），截圖是 macOS 上的繁體中文介面，示範的專案與 Agent 是假的。Windows 的畫面相同，只有視窗左上角的按鈕和快速鍵不同。這些截圖用的是 0.4.2 以前的預設版面（AgentDesk）；現在的預設是 AgentDesk Sheet，功能相同，外框、分頁列與側欄底部的樣子不同。本手冊的快速鍵寫成「Windows／macOS」。

## 目錄

1. [安裝與第一次開啟](#1-安裝與第一次開啟)
2. [認識主畫面](#2-認識主畫面)
3. [開始一個工作](#3-開始一個工作)
4. [Agent 需要你的時候](#4-agent-需要你的時候)
5. [用命令面板找功能](#5-用命令面板找功能)
6. [管理空間](#6-管理空間)
7. [看檔案與提交變更](#7-看檔案與提交變更)
8. [換一個版面](#8-換一個版面)
9. [設定與介面語言](#9-設定與介面語言)
10. [關閉視窗與停止工作](#10-關閉視窗與停止工作)
11. [常用快速鍵](#11-常用快速鍵)
12. [常見問題](#12-常見問題)

## 1. 安裝與第一次開啟

先在 [Releases](https://github.com/EddyKuo/AgentDesk/releases) 下載對應的 zip。要用的 Agent CLI（Claude Code、Codex CLI 等）請自行安裝並登入；AgentDesk 不處理登入，也不會複製任何 token。

**Windows 11（x64）**

1. 把 `AgentDesk-<版本>-win-x64.zip` 解壓到任意資料夾，例如 `%LOCALAPPDATA%\Programs\AgentDesk`。不需要系統管理員權限。
2. 執行 `agent-ui.exe`。程式沒有數位簽章，第一次執行時 SmartScreen 可能會擋下，按「其他資訊」再按「仍要執行」。

**macOS（Apple Silicon）**

1. 解壓 `AgentDesk-<版本>-macos-arm64.zip`，把 `AgentDesk.app` 拖進「應用程式」。
2. 這個 app 還沒經過 Apple 公證，第一次開啟會被擋下：
   - macOS 15 以上：先開一次，再到「系統設定 › 隱私權與安全性」按「強制打開」。
   - macOS 14 以前：按住 Control 點 app，選「打開」。
   - 兩種都可以改在終端機執行一次 `xattr -dr com.apple.quarantine /Applications/AgentDesk.app`。

第一次開啟會出現歡迎頁：先選外觀（淺色、深色或跟隨系統）與大小，按「下一步」可以加入遠端機器、選要顯示的面板。之後想再看一次，可以在命令面板搜尋「歡迎」。

![第一次開啟時的歡迎頁](images/welcome.png)

AgentDesk 由兩個程式組成：你看到的視窗（agent-ui），以及在背景執行所有終端機的 agent-host。所以關掉視窗後，工作還會繼續跑；重新打開時，畫面會接回原來的樣子。

## 2. 認識主畫面

![主畫面：側欄、分頁與分割的面板](images/main-window.png)

- **側欄上半：空間**。一個空間通常對應一個專案資料夾，名稱會跟著終端機所在的 repo 自動變。
- **側欄下半：Agent**。所有回報狀態的 Agent 依狀態分組：
  - 「等你回應」（紅色）：Agent 在問你問題或要權限。
  - 「完成」（綠色）：在你沒看的時候做完了，看過之後會變成「閒置」。
  - 「工作中」（黃色，會轉圈）。

  點任何一列就跳到那個 Agent。
- **上方：分頁**。一個空間可以有好幾個分頁，分頁上的轉圈和紅點代表裡面 Agent 的狀態。右側的「檔案」「變更」按鈕打開右邊的面板（見第 7 節）。
- **中間：面板**。分頁可以左右或上下分割成幾個終端機，分頁有分割時，目前的面板有彩色外框。截圖左邊是 Agent，右邊是一般的 shell。
- **側欄最上面：搜尋或執行**。點一下就開命令面板（見第 5 節）。
- **側欄最下面**：左邊是機器選單，可以看遠端機器的狀態、新增機器；右邊的齒輪是設定。

## 3. 開始一個工作

按分頁列右邊的「＋」，選單會列出：

- 這台電腦的 shell。
- 已安裝的 Agent。沒安裝的會顯示成灰色。
- 新增空間、新增或開啟 git worktree。

![分頁列「＋」的新增選單](images/new-menu.png)

常用的做法：

1. **開新空間**：側欄「空間」旁的「＋」，或 Ctrl+Shift+N／⌘N。新空間會開一個 shell。
2. **到專案資料夾**：在 shell 裡 `cd` 到專案，空間名稱和分支會跟著更新。
3. **啟動 Agent**：輸入 `claude` 或 `codex`，或直接在「＋」選單選 Agent。
4. **需要第二個終端機時分割面板**：Ctrl+Shift+O／⌘D 往右分割，Ctrl+Shift+E／⇧⌘D 往下分割。新面板會開在同一個資料夾。

想讓好幾個 Agent 在同一個 repo 平行工作、又不互相干擾，可以用「新增 worktree…」：輸入分支名稱，AgentDesk 會建立一個獨立的 checkout，開成新空間。

**複製與貼上**：和一般程式一樣，Windows 用 Ctrl+C／Ctrl+V，macOS 用 ⌘C／⌘V。

- 用滑鼠拖曳選取終端機裡的文字，放開就已經複製好了；雙擊選一個字，三擊選一整行。不想放開就複製，可以在「設定 › 外觀」關掉「選取即複製」。
- Windows 上沒有選取文字時，Ctrl+C 會送給程式當成中斷（停止正在跑的指令），有選取時才是複製。macOS 的 ⌘C 只負責複製，要中斷程式按 ⌃C。
- 貼上的東西可以是：
  - 文字：照原樣貼上；超過一行時會先讓你確認。
  - 在檔案總管或 Finder 複製的檔案：貼成它們的路徑。
  - 截圖或從瀏覽器複製的圖片：AgentDesk 先存成 PNG 檔，再貼上檔案路徑。Claude Code 和 Codex 收到圖片路徑會當成附加的圖片。這些檔案放在系統的暫存資料夾，7 天後自動刪掉。

## 4. Agent 需要你的時候

Agent 停下來問你問題或要求權限時，會發生這幾件事：

- 側欄把它列到「等你回應」，分頁上出現紅點。
- 你正在看別的地方時，會播放提示音，右下角跳出通知，點通知就跳到那個 Agent。

![一個等你回應的 Agent：它在問能不能執行測試](images/needs-you.png)

切到那個分頁，直接在終端機裡回答（例如輸入 `y` 再按 Enter），Agent 就會繼續。Alt+↑／Alt+↓（macOS：⌘[／⌘]）可以在 Agent 之間跳。

AgentDesk 不會從畫面上的文字猜 Agent 的狀態，只看 Agent 自己的回報。所以沒有回報的程式會顯示「未知」，不會被誤判成完成。Claude Code 2.1.295 以上會自己回報；Codex CLI 要先裝 hook，見[agent-hooks.md](../integrations/agent-hooks.md)。

## 5. 用命令面板找功能

所有功能都能從命令面板執行：按 Ctrl+Shift+P／⇧⌘P，輸入幾個字就會篩選，右邊顯示它的快速鍵。中文或英文都搜得到，最近用過的排在最前面。

![命令面板：輸入 split 找到分割的命令](images/command-palette.png)

Ctrl+Shift+K／⌘P 是「前往」：搜尋空間、分頁或 Agent，直接跳過去。

## 6. 管理空間

在側欄的空間上按右鍵，可以：

- 重新命名（Shift+F2／⇧F2）。
- 新增或開啟 worktree。
- 關閉這個空間。關閉前會先確認，因為空間裡的程式會一起結束。

![空間的右鍵選單](images/space-menu.png)

拖曳空間可以調整順序；Alt+1～9／⌃1～9 直接切換到第幾個空間。

## 7. 看檔案與提交變更

分頁列右邊的兩個按鈕打開右側面板。它們跟著目前面板的 shell 所在的資料夾。

**檔案**：專案的檔案樹，檔名旁有 git 狀態，點檔案可以唯讀預覽。

![檔案面板](images/files-panel.png)

**變更**：列出所有還沒提交的檔案和增減的行數，點檔案看差異。在下方輸入提交訊息、按「提交」，就會提交全部變更（會先執行 `git add -A`）。

![變更面板：上面是檔案清單，下面是差異，最下面是提交訊息](images/changes-panel.png)

## 8. 換一個版面

同樣的空間和 Agent，可以用不同的版面來看。按 Ctrl+Shift+L／⇧⌘L 依序切換，或在命令面板搜尋「版面」。幾個常用的：

**舞台（Stage）**：Ctrl+Shift+M／⇧⌘M。

- 上面放一個主要的 Agent，下面的底片條是其他 Agent 的縮圖。
- 等你回應的縮圖有紅框。
- 點縮圖就把它換上舞台。

適合同時盯很多個 Agent。

![舞台版面](images/layout-stage.png)

**收件匣（Inbox）**：Ctrl+Shift+I／⇧⌘I。

- 左邊把等你回應的 Agent 排成卡片，卡片上有畫面預覽。
- 有快速回答按鈕（例如「Yes」「No」），也有回覆框，不必切過去就能回答。
- 處理完的卡片會移到「完成」。

![收件匣版面](images/layout-inbox.png)

**終端機（Terminals）**：沒有側欄，只留上方一條列和終端機，空間在上方列切換，畫面最大。Ctrl+Shift+B／⌘B 可以切回有側欄的版面。

![終端機版面](images/layout-terminals.png)

其他版面：

- 審閱（Review）：Ctrl+Shift+R／⇧⌘R。一邊看 Agent 改了什麼，一邊提交。
- 配對（Pair）：Ctrl+Shift+2／⇧⌘2。兩個 Agent 做同一件事，左右比較。
- 專注模式：Ctrl+Shift+.／⇧⌘.。只留目前的終端機，其他 Agent 縮成底下一排小點。
- 時間軸：Ctrl+Shift+H／⇧⌘H。看每個 Agent 什麼時候在工作、在等你、做完。
- AgentDesk Mac：仿 macOS 桌面的外觀。

各版面的細節見使用說明的「版面」一節。

## 9. 設定與介面語言

按側欄右下的齒輪，或 Ctrl+,／⌘,。「外觀」頁可以：

- 換版面、主題、淺色或深色、字型與大小。
- 設定預設的 shell。

其他頁面是鍵盤（只有 macOS，設定 Option 鍵）、機器（遠端電腦）、提醒（提示音與通知）、Mod、更新與隱私。

![設定的外觀頁](images/settings.png)

**切換介面語言**：「外觀」頁最上面的「介面語言」可以選「跟隨系統」、English、繁體中文、简体中文或日本語。選了之後畫面立刻換過去，不用重開。終端機裡的內容不會翻譯。

![介面語言選單](images/settings-language.png)

## 10. 關閉視窗與停止工作

| 你要做的事 | 怎麼做 | 結果 |
|---|---|---|
| 暫時離開 | 關掉視窗 | 只關介面，工作在背景繼續跑。下次開啟接回原畫面 |
| 結束一個面板的程式 | 面板的 ×，或 Ctrl+Shift+X／⇧⌘W | 結束面板裡的程式 |
| 結束一個分頁 | 分頁的 ×，或 Ctrl+Shift+W／⌘W | 結束分頁裡所有程式 |
| 結束一個空間 | 空間右鍵 › 關閉 | 確認後結束空間裡所有程式 |
| 中斷目前的 Agent | 命令面板「停止目前的工作階段」 | 送出 Ctrl+C；5 秒後還沒停，可以強制停止 |
| 全部停止並離開 | 命令面板「結束並停止所有工作階段」 | 列出還在跑的工作，確認後全部停止，背景的 agent-host 也結束 |

背景的 agent-host 也可以從命令列關掉：`agentctl shutdown --stop-sessions`。登出或重新開機後，面板裡的終端機會在原來的資料夾重新開啟。支援 OSC 7577 的程式會接回原來的工作，其他的會是一個新 shell；AgentDesk 不會自動重跑你下過的指令。

## 11. 常用快速鍵

忘了哪個鍵時，按 Ctrl+Shift+/（macOS：⌘/）會列出目前所有的快速鍵。

**複製、貼上與終端機**

| 動作 | Windows | macOS |
|---|---|---|
| 複製選取的文字 | Ctrl+C（有選取時） | ⌘C |
| 貼上文字、檔案或圖片 | Ctrl+V | ⌘V |
| 中斷正在跑的指令 | Ctrl+C（沒有選取時） | ⌃C |
| 全選終端機內容（含捲動紀錄） | — | ⌘A |
| 在終端機裡搜尋 | Ctrl+Shift+F | ⌘F |
| 刪掉前一個字 | Ctrl+Backspace | ⌥Backspace |
| 往前／往後跳一個字 | Ctrl+←／Ctrl+→ | ⌥←／⌥→ |
| 跳到行首／行尾 | Home／End | ⌘←／⌘→ |

Windows 上也可以用 Ctrl+Shift+C／Ctrl+Shift+V（和 Windows Terminal 相同），或 Ctrl+Insert／Shift+Insert。

**分頁與空間**

| 動作 | Windows | macOS |
|---|---|---|
| 新分頁／關閉分頁 | Ctrl+Shift+T／Ctrl+Shift+W | ⌘T／⌘W |
| 上一個／下一個分頁 | Ctrl+Shift+Tab／Ctrl+Tab | ⌃⇧Tab／⌃Tab |
| 跳到第 N 個分頁 | Ctrl+1～9 | ⌘1～9 |
| 新空間 | Ctrl+Shift+N | ⌘N |
| 上一個／下一個空間 | Ctrl+Shift+PgUp／Ctrl+Shift+PgDn | ⌥⌘[／⌥⌘] |
| 跳到第 N 個空間 | Alt+1～9 | ⌃1～9 |
| 重新命名分頁／空間 | F2／Shift+F2 | F2／⇧F2 |

**面板與 Agent**

| 動作 | Windows | macOS |
|---|---|---|
| 往右／往下分割 | Ctrl+Shift+O／Ctrl+Shift+E | ⌘D／⇧⌘D |
| 關閉面板 | Ctrl+Shift+X | ⇧⌘W |
| 放大或還原面板 | Ctrl+Shift+Z | ⇧⌘Enter |
| 移到旁邊的面板 | Alt+←／Alt+→，或 Alt+H／J／K／L | ⌥⌘方向鍵 |
| 上一個／下一個 Agent | Alt+↑／Alt+↓ | ⌘[／⌘] |

**找功能、版面與視窗**

| 動作 | Windows | macOS |
|---|---|---|
| 命令面板 | Ctrl+Shift+P | ⇧⌘P |
| 前往空間、分頁或 Agent | Ctrl+Shift+K | ⌘P |
| 隱藏或顯示側欄 | Ctrl+Shift+B | ⌘B |
| 切換版面 | Ctrl+Shift+L | ⇧⌘L |
| 舞台／收件匣版面 | Ctrl+Shift+M／Ctrl+Shift+I | ⇧⌘M／⇧⌘I |
| 審閱／配對版面 | Ctrl+Shift+R／Ctrl+Shift+2 | ⇧⌘R／⇧⌘2 |
| 專注模式／時間軸 | Ctrl+Shift+.／Ctrl+Shift+H | ⇧⌘.／⇧⌘H |
| 放大／縮小／重設縮放 | Ctrl+=／Ctrl+-／Ctrl+0 | ⌘=／⌘-／⌘0 |
| 設定 | Ctrl+, | ⌘, |
| 所有快速鍵 | Ctrl+Shift+/ | ⌘/ |
| 快速鍵與版面改壞了，全部重設 | Ctrl+Alt+Shift+Esc | ⌃⌥⇧Esc |

每個快速鍵都可以在 `keys.json` 裡改：「設定 › 外觀 › 快速鍵 › 編輯 keys.json」。

## 12. 常見問題

**Agent 一直顯示「未知」，沒有狀態**

- Claude Code 要 2.1.295 以上才會回報狀態。
- Windows 上要確認 `conpty\` 資料夾和 `agent-ui.exe` 放在一起。少了它，Claude Code 的狀態回報會失效。
- Codex CLI 要裝 hook，見 [agent-hooks.md](../integrations/agent-hooks.md)。

**關掉視窗後，Agent 還在跑嗎？**

還在。工作都在背景的 agent-host 裡，重新打開 AgentDesk 就會接回去。要真的全部停止，用命令面板的「結束並停止所有工作階段」。

**設定和紀錄存在哪裡？**

- Windows：`%LOCALAPPDATA%\AgentDesk`
- macOS：`~/Library/Application Support/AgentDesk`

設定在 `ui.json`，快速鍵在 `keys.json`。

**怎麼連到另一台電腦上的 Agent？**

1. 在那台電腦安裝 AgentDesk，並設定好 ssh 金鑰登入。
2. 按側欄左下的機器名稱，選「新增機器」，再選 `~/.ssh/config` 裡的主機，或輸入 `user@host`。

那台電腦的空間和 Agent 會出現在同一個側欄。細節見使用說明的「遠端機器」。

**還有問題？**

到 [GitHub Issues](https://github.com/EddyKuo/AgentDesk/issues) 回報，或在 AgentDesk 的設定頁按「傳送意見回饋」。AgentDesk 只會產生草稿，由你複製或存成檔案後自行寄出。
