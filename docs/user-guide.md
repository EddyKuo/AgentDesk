# AgentDesk 使用說明

AgentDesk 是 Windows 11 x64 與 macOS（Apple Silicon，13 Ventura 以上）的 AI coding agent 工作台：在可分割的終端機面板裡同時跑 Claude Code、Codex CLI 或任何命令列程式，關掉視窗後工作繼續跑，重開時接回原來的版面，並告訴你哪個 Agent 在等你。

## 安裝

先自行安裝並登入要用的 Agent CLI。AgentDesk 不處理登入，也不複製任何 token。

**Windows**

1. 解壓 `AgentDesk-<版本>-win-x64.zip` 到任意資料夾，例如 `%LOCALAPPDATA%\Programs\AgentDesk`。不需要系統管理員權限。除非選用 Windows 通知（見「通知」），否則不寫登錄檔。
2. 確認 `conpty\conpty.dll` 與 `conpty\x64\OpenConsole.exe` 跟執行檔放在一起。少了它們，Claude Code 的狀態回報會失效（見「限制」）。

**macOS**

1. 解壓 `AgentDesk-<版本>-macos-arm64.zip`，把 `AgentDesk.app` 拖進「應用程式」。
2. 這個 app 用的是 ad-hoc 簽章，還沒有 Apple 的 Developer ID，第一次開啟要按住 Control 點 app 選「打開」，或到「系統設定 › 隱私權與安全性」按「仍要打開」。
3. 從 Finder 或 Dock 開啟時，終端機一樣拿得到你登入 shell 的 `PATH`，用 Homebrew 或 npm 裝的 `claude`、`node`、`git` 都找得到。

下文的快速鍵以 Windows 為準，macOS 的對照見「快速鍵」一節；路徑寫 `%LOCALAPPDATA%\AgentDesk` 的地方，在 macOS 是 `~/Library/Application Support/AgentDesk`，`%USERPROFILE%` 是 `~`。

## 畫面

執行 `agent-ui.exe`（macOS 開 AgentDesk.app）。它會在背景啟動 agent-host，所有工作都跑在 host 裡。Windows 的視窗沒有系統標題列。左上角三顆鈕依序是關閉、最小化、縮放（最大化），顏色跟著主題：關閉偏紅、最小化偏黃、縮放偏綠，色調取自主題的「等你回應」「工作中」「完成」顏色，並保證在底色上看得清楚。滑鼠移上去會顯示符號，視窗不在前景時三顆都變灰；終端機（Terminals）版面打開直角時畫成小方塊，AgentDesk Classic 版面是文字按鈕。想用 Windows 式的按鈕，到「設定 › 外觀（Look） › 視窗按鈕（Window buttons）」選 Windows，按鈕就會回到分頁列右端。拖曳分頁列或左上的品牌列可以移動視窗，雙擊切換最大化，也能用 Windows 的貼齊功能。

macOS 保留系統的紅綠燈按鈕，位置在左上角，拖曳上方列可以移動視窗；「視窗按鈕」設定只有 Windows 有。

視窗會記住上次的位置、大小，以及是否最大化，下次開啟時回到原處；那台螢幕不在了，就以同樣大小開在滑鼠所在的螢幕中間。第一次開啟時，大小依螢幕決定：約為 1280×820 乘上 Windows 的縮放比例與 AgentDesk 的縮放（設定裡的 zoom），並保持在螢幕可用範圍的一半到九成之間。所以 Full HD 100% 和 4K 150% 開出來的視窗，看起來的比例差不多。想重新套用預設大小，關掉 AgentDesk 後刪除 `window.json`。

- **側欄**：預設寬 268 px，拖曳右緣可在 44～480 px 之間調整。窄於 160 px 時改成只顯示編號與狀態的窄欄；品牌列的收合鈕在兩者之間切換，Ctrl+Shift+B 整個隱藏。隱藏後，分頁列最左邊會出現側欄按鈕，點一下就回來。
- **空間（Spaces）**：一個工作地點，通常是一個 repo。每列是彩色字母頭像、名稱，靠右是 `repo · 分支`，再加上領先／落後遠端的 ↑N／↓N（名稱已經說明的部分、main／master 會省略）。沒取名的空間以第一個終端機所在的 repo 頂層資料夾命名，家目錄顯示 `~`；在 shell 裡 `cd` 之後會跟著變。linked worktree 的空間以 `├─`／`└─` 掛在主 repo 的空間下面。拖曳可調整順序；右鍵選單有「重新命名」「新增 worktree」「開啟 worktree」「移除 worktree」「關閉」。
- **Agent（Agents）**：有回報狀態的 Agent。預設依「等你回應（Needs you）」「完成（Done）」「工作中（Working）」「閒置（Idle）」分段，同段內最近變動的在前；排序鈕可改成依空間分組。每列是程式圖示、空間名稱與工作名稱、距離上次變動多久、狀態標記；滑鼠移上去可以釘選到最上面。子 Agent 以樹狀線列在父 Agent 下面。
- **分頁列**：膠囊狀的分頁，關閉鈕只在目前分頁。雙擊改名，拖到別的分頁上放開可調整順序，在分頁列上轉動滑鼠滾輪可以切換分頁。分頁太多放不下時，兩側的膠囊（例如「‹ 4」「5 ›」）寫著那一側還有幾個，點它可以從清單選。沒取名的 Agent 分頁跟著 Agent 的即時標題。「+」開啟新增選單；右側是「檔案（Files）」「變更（Changes）」兩個面板按鈕。命令面板的「收起分頁（Settle tab）」可以把分頁收起來：收起的分頁不顯示在分頁列，程式照常執行；用 Ctrl+Shift+K 選它，或它需要你時，會回到分頁列。
- **面板**：分頁裡的終端機，圓角外框，目前面板有強調色邊框，其他面板的內容稍微變淡。標題列顯示程式、名稱、資料夾與分支、狀態；分割、放大、關閉按鈕在滑鼠移上去時出現。拖曳標題列中間的把手，可以把面板放到另一個面板的邊緣（移到那一側），或放在中間（互換位置）。
- **檔案／變更**：右側面板，跟著目前面板 shell 所在的資料夾。「檔案」是可展開的檔案樹，檔名旁有 git 狀態字母，點檔案可唯讀預覽。「變更」列出所有未提交的檔案與 +／− 行數，點檔案看差異，下方可輸入訊息 commit（會先 `git add -A`）。開關狀態依空間記住。
- **狀態列**（AgentDesk 版面才有）：機器、目前分支、Agent 數量與需要你的數量，點右側的快速鍵提示可以開命令面板。預設的 AgentDesk Sheet 沒有狀態列，Agent 數量在側欄的 Agent 標題旁，分支在面板標題列。

**完成（Done）** 的意思是「在你沒看的時候完成了」，看過之後變回「閒置」。「看過」指那個終端機真的畫在畫面上：舞台（Stage）底片條的縮圖、收件匣（Inbox）卡片上的畫面預覽、花園（Garden）的小動物、專注模式藏起來的面板都不算。沒有可信的狀態來源時，AgentDesk 不會自己猜狀態。

## 通知

Agent 需要你時一定會播放提示音；你沒在看的 Agent 完成時也會。你沒在看那個 Agent 時，右下角會出現通知（5 秒，錯誤 8 秒），點一下就跳到那個 Agent。通知從右邊滑進來，左邊的色條代表狀態（紅色需要你、綠色完成）。AgentDesk Mac 版面的通知在右上角，舞台（Stage）版面在頂端列下面。系統設定要減少動態時（Windows 關掉「動畫效果」，macOS 打開「減少動態效果」），AgentDesk 所有的淡入、滑入與顏色漸變都直接顯示結果。內建兩段提示音，可在「設定 › 提醒（Alerts）」關閉、試聽，或在 `ui.json` 的 `sound_done`／`sound_blocked` 改成自己的 MP3。

程式剛啟動就以錯誤結束時，通知會附上結束代碼和最後幾行輸出。

想在別的程式裡工作時也看得到，到「設定 › 提醒（Alerts） › 通知顯示在（Show notifications in）」選「系統（Desktop）」，Agent 的提醒就改用 Windows 或 macOS 的通知，點一下會回到 AgentDesk 並跳到那個 Agent。可以先按「傳送測試通知」試試看；沒出現時，檢查系統的通知設定與勿擾模式。Windows 會替目前使用者在登錄檔登記一筆程式名稱（`HKCU\Software\Classes\AppUserModelId\org.agentdesk.AgentDesk`），不用 AgentDesk 之後可以刪掉；macOS 第一次會詢問權限。

專注模式（見「版面」）的提醒方式不同：預設只亮視窗邊緣並播放提示音，不跳通知。

## 新增工作

新空間、新分頁和分割都會先開一個 shell（Windows 預設依序找 PowerShell 7、Windows PowerShell、Command Prompt；macOS 用你的登入 shell，通常是 zsh；可在「設定 › 外觀（Look）」更改），位置在目前面板 shell 所在的資料夾。用 `cd` 切到專案後再輸入 `claude` 或 `codex`；面板、空間名稱和分支都會跟著更新。

終端機的環境變數來自你的登入環境：Windows 是使用者與系統的環境變數，macOS 是登入 shell 執行完設定檔後的結果。在某個終端機裡臨時設定變數，再從那裡開啟 AgentDesk，那些變數不會帶進來。環境變數在 agent-host 啟動時讀取一次，改過之後要結束 agent-host 再重開才會生效：命令面板的「結束並停止所有工作階段（Exit and stop all sessions）」會連同裡面的程式一起結束。

按側欄「空間」旁的「+」會列出這台電腦有的 shell（Windows 是 PowerShell 7、Windows PowerShell、Command Prompt、WSL；macOS 是登入 shell 與 `/etc/shells` 列出的 zsh、bash 等），選哪個就用哪個開新空間；分頁列「+」的選單也列出這些 shell，可以直接開成新分頁。快速鍵 Ctrl+Shift+N（新空間）和 Ctrl+Shift+T（新分頁）一樣開預設的 shell。

- 新分頁：Ctrl+Shift+T，或分頁列「+」選單的「終端機（Terminal）」
- 新空間：Ctrl+Shift+N，或「空間」標題旁的「+」
- 往右或往下分割：Ctrl+Shift+O、Ctrl+Shift+E，或面板標題列的按鈕
- 直接啟動 Agent：分頁列「+」選單的「啟動 Agent（Start an agent）」，可按 1～9；或命令面板的「啟動程式…（Start a program…）」
- git worktree：「+」選單或空間右鍵選單的「新增 worktree（New worktree）」。只要輸入分支名稱，AgentDesk 會在 `%USERPROFILE%\.agentdesk\worktrees\<repo>\<分支>`（macOS 是 `~/.agentdesk/worktrees/<repo>/<分支>`）建立 checkout（可在設定中更改），開成新的空間並開一個 shell。已存在的分支直接 checkout，新分支從目前位置建立。遠端機器的空間也可以用，checkout 建在那台電腦上。「開啟 worktree（Open worktree）」列出 repo 的所有 checkout；「移除 worktree（Remove worktree）」會關閉該空間並刪除 checkout 資料夾，分支保留，有未提交的變更時會先警告。

第一次啟動會開歡迎頁，可以選外觀（淺色、深色或跟隨系統）與大小、加入遠端機器、選擇要顯示的面板。之後可從命令面板的「歡迎（Welcome）」再打開。

## 快速鍵

Ctrl+Shift+/ 顯示完整清單（可篩選），Ctrl+Shift+P 開啟命令面板（模糊搜尋，最近用過的排在最前面）。常用的：

| 快速鍵 | 動作 |
|---|---|
| Ctrl+Shift+K | 前往：搜尋空間、分頁或 Agent，可以輸入好幾個詞，不拘順序，面板與終端機的名稱也找得到（Ctrl+D 關閉選到的分頁） |
| Ctrl+Shift+T／Ctrl+Shift+N | 新分頁／新空間（開 shell） |
| Ctrl+Shift+O／Ctrl+Shift+E | 往右／往下分割 |
| Ctrl+Shift+Z | 放大或還原面板 |
| Ctrl+Shift+X／Ctrl+Shift+W | 關閉面板／分頁（結束裡面的程式） |
| Ctrl+Tab、Ctrl+1～9、Alt+[ ／Alt+] | 切換分頁 |
| Alt+1～9、Ctrl+Shift+PgUp/PgDn | 切換空間 |
| Alt+← ／Alt+→、Alt+H/J/K/L | 移到該方向的面板（H/J/K/L 是左下上右） |
| Alt+Shift+H/J/K/L | 與該方向的面板交換位置 |
| Alt+↑／Alt+↓ | 上一個／下一個 Agent |
| F2／Shift+F2 | 分頁／空間改名 |
| Ctrl+Shift+F | 在終端機裡搜尋 |
| Ctrl+Shift+B | 隱藏或顯示側欄（在沒有側欄的終端機版面，切回有側欄的版面） |
| Ctrl+Shift+L | 切換版面 |
| Ctrl+Shift+M | 進出舞台（Stage） |
| Ctrl+Shift+I | 進出收件匣（Inbox） |
| Ctrl+Shift+2 | 進出配對（Pair） |
| Ctrl+Shift+. | 進出專注模式 |
| Ctrl+Shift+R | 進出審閱（Review） |
| Ctrl+Shift+H | 開關時間軸（Timeline） |
| Ctrl+= ／Ctrl+- ／Ctrl+0 | 放大／縮小／重設整個視窗 |
| Ctrl+, | 設定 |
| Ctrl+Alt+Shift+Esc | 回到預設畫面（`app.reset`）：keys.json 改名為 `keys.json.aside` 保留、按鍵回到預設，版面換回 AgentDesk Sheet，側欄恢復顯示與預設寬度。keys.json 沒有另外設定這組鍵時，它一定有效 |

有些按鍵只在特定版面有作用，在其他版面照常送給程式：

| 版面 | 快速鍵 | 動作 |
|---|---|---|
| 舞台 | Alt+Left／Alt+Right | 上一個／下一個 Agent 換上舞台（其他版面是移到左右的面板） |
| 審閱 | F8／Shift+F8 | 下一個／上一個改動的檔案 |
| 配對 | Alt+P | 游標移到共用輸入列 |
| 配對 | Alt+Shift+S | 左右交換 |
| 終端機 | Alt+R | 調整大小模式 |
| 終端機 | Alt+Shift+Enter | 往面板較長的一邊分割 |
| 終端機 | Alt+Shift+Q | 關閉面板 |
| 終端機 | Alt+Shift+G | 開關面板間距 |
| AgentDesk Classic | F10 | 打開選單列 |

花園沒有預設按鍵；想要的話，在 keys.json 綁 `garden.toggle`。收件匣佇列被點選時的方向鍵、Enter、R、1～9、S 見「收件匣」一節。

macOS 用另一套以 Cmd 為主的按鍵，照 macOS 的習慣：

| macOS | 動作 |
|---|---|
| ⌘P | 前往：搜尋空間、分頁或 Agent |
| ⇧⌘P、⌘/ | 命令面板、完整快速鍵清單 |
| ⌘T／⌘N | 新分頁／新空間 |
| ⌘D／⇧⌘D | 往右／往下分割 |
| ⇧⌘Enter | 放大或還原面板 |
| ⇧⌘W／⌘W | 關閉面板／分頁 |
| ⌘1～9、⇧⌘[ ／⇧⌘]、⌃Tab | 切換分頁 |
| ⌃1～9、⌥⌘[ ／⌥⌘] | 切換空間 |
| ⌥⌘方向鍵、⌥⇧⌘方向鍵 | 移到該方向的面板、與它交換位置 |
| ⌘[ ／⌘] | 上一個／下一個 Agent |
| ⌘F、⌘A | 在終端機裡搜尋、全選 |
| ⌘C、⌘V | 複製、貼上（文字、檔案或圖片） |
| ⌃V | 和 ⌘V 一樣貼上；剪貼簿沒有可貼的內容時，按鍵交給程式 |
| ⌥←／⌥→、⌥Delete | 終端機裡逐字移動、刪掉前一個字 |
| ⌘←／⌘→、⌘Delete | 終端機裡移到行首／行尾、刪到行首 |
| ⌘B、⇧⌘L、⌘, | 側欄、切換版面、設定 |
| ⌘=／⌘-／⌘0 | 放大／縮小／重設整個視窗 |
| ⇧⌘.、⇧⌘M、⇧⌘I | 專注模式、舞台、收件匣 |
| ⇧⌘2、⇧⌘R、⇧⌘H | 配對、審閱、時間軸 |
| ⌥⌘←／⌥⌘→（舞台版面） | 上一個／下一個 Agent 換上舞台 |
| ⌥⌘R、⌥⌘Enter、⌥⌘G（終端機版面） | 調整大小模式、往較長的一邊分割、面板間距 |
| ⌥⌘P、⌥⌘S（配對版面） | 游標移到共用輸入列、左右交換 |
| F8／⇧F8（審閱）、F10（Classic） | 下一個／上一個改動的檔案、打開選單列 |
| ⌃⌥⇧Esc | 回到預設畫面（同上表的 Ctrl+Alt+Shift+Esc） |
| ⌘H、⌥⌘H、⌘M、⌘Q | 隱藏、隱藏其他 app、最小化、關閉視窗 |

在 macOS 上，Cmd 只給 AgentDesk 用，不會送進程式；Control 照原樣送給程式，所以 ⌃C 一定是中斷，不會變成複製。Option 鍵預設在美式與 ABC 鍵盤配置時當成 Alt（終端機裡的 ⌥B、⌥F 會逐字移動），其他鍵盤配置則照常輸入特殊字元；可以在「設定 › 鍵盤（Keyboard）」改成一律當 Alt、一律輸入字元，或只讓左邊或右邊的 Option 當 Alt。

這些按鍵由 AgentDesk 使用，不會送進終端機裡的程式。要改鍵位，在「設定 › 外觀（Look）」按「編輯 keys.json（Edit keys.json）」，例如：

```json
{ "global": { "ctrl-shift-t": "", "ctrl-alt-n": "tab.new" } }
```

值為空字串表示取消綁定。macOS 的按鍵寫法多一個 `cmd`，例如 `"cmd-shift-t"`；`ctrl` 指的是 Control 鍵。格式如下：

- 區段：`global`（整個視窗）、`terminal`（終端機有焦點時）、`layout:<版面名稱>`（顯示該版面時）。同一個鍵在多個區段都有設定時，依 terminal、layout、global 的順序取用。AgentDesk Sheet 沒有自己的 `layout:sheet` 區段時，會沿用 `layout:workspace` 裡的按鍵。
- 動作可以是命令名稱、`命令:值`、`{"command": "layout.switch", "args": {"name": "terminals"}}`、`send:<文字>`（送進終端機），或 `terminal`（這個鍵交給程式）。
- 檔案有錯（無法讀的按鍵、未知的區段或命令）時，整個檔案都不套用，按鍵維持預設，錯誤會顯示在設定頁。
- 沒按修飾鍵的 F1～F12，只有在 keys.json 裡有綁定時才由 AgentDesk 處理，沒綁定的照常送給程式。預設只綁了 F2、審閱版面的 F8 和 Classic 的 F10。

存檔後立刻生效，不必重新啟動。檔案不存在時，AgentDesk 會寫入預設的按鍵；檔案有錯時，原因會寫在同一個資料夾的 `keys.error`。

## 終端機操作

- 輸入：一般按鍵、方向鍵、F1～F12、注音等輸入法組字後的文字。macOS 上組字中的文字會畫在終端機的游標位置，按下確認後才送進程式。Shift+Enter、Ctrl+Enter 和 Esc 會原樣送到程式（例如 Claude Code 用 Shift+Enter 換行）。
- Ctrl+C：有選取時複製，沒有選取時送中斷。Ctrl+Shift+C 固定複製。macOS 用 ⌘C；⌃C 一律送中斷。
- 滑鼠：拖曳選取、雙擊選字、三擊選整行，放開就複製（可在設定關閉）。自動換行的長行複製出來是一整行；全選包含歷史。選取時拖到面板外，畫面會自動捲動。按住 Shift 再點一下，可以把選取延伸到點的位置。
- 連結：按住 Ctrl（macOS 是 ⌘）時，網址、檔案路徑和程式標記的連結會加上底線，按著點一下就會開啟。程式和指令檔只會在檔案總管（macOS 是 Finder）中標出，不會執行。
- 貼上：Windows 用 Ctrl+V、Ctrl+Shift+V 或 Shift+Insert，macOS 用 ⌘V；程式沒有使用滑鼠時，中鍵也能貼上。剪貼簿的內容依這個順序取用：
  1. 在檔案總管（macOS 是 Finder）複製的檔案：貼上加了引號的路徑。把檔案拖進終端機也一樣。
  2. 文字。
  3. 圖片（剪貼簿沒有文字，或文字只有一個連結或空白時）：存成 PNG 放在系統暫存資料夾的 `AgentDesk/pastes`，再貼上它的路徑。Claude Code 和 Codex 收到圖片路徑會當成附件。超過 7 天的圖片會在下次貼圖時刪除。

  Ctrl+V（macOS 是 ⌃V）只有在剪貼簿沒有可貼的內容時，才把按鍵交給程式。
- 圖片：支援 kitty 圖片協定的程式可以直接在終端機裡顯示圖片，例如全螢幕模式的 Claude Code。圖片跟著文字捲動，關掉視窗再開也還在。更新 AgentDesk 之前就開著的終端機要重開一個，程式才會送圖。
- 會讀滑鼠的程式（例如 vim、less、htop）：點擊、拖曳和滾輪直接交給程式；按住 Shift 可以照常選取文字。
- 右鍵預設開選單。在右鍵選單選「把右鍵點擊傳給面板（Send right-clicks to pane）」後，這個面板的右鍵改交給程式；Shift＋右鍵一定開選單。
- 全螢幕程式沒有開啟滑鼠功能時，滾輪會改送上下方向鍵。
- 捲動：滑鼠滾輪捲進歷史（最多 5000 行），右側有捲軸可以拖曳。一開始打字就回到即時畫面。
- 搜尋：Ctrl+Shift+F，搜尋畫面與歷史，Enter 往前找，Shift+Enter 往後找，Esc 關閉。
- 貼上多行文字前會先顯示預覽，確認後才送出；含 NUL 或超過 1 MiB 的內容會被拒絕。
- 同一個工作同時只有一個視窗能輸入。其他視窗顯示「唯讀（Read-only）」，按「取得控制（Take control）」可明確接手。終端機的大小由能輸入的視窗決定；唯讀的面板比較大時，沒用到的部分畫斜線。

## 關閉與停止

| 動作 | 結果 |
|---|---|
| 視窗右上角 X | 只關閉介面，工作繼續在背景執行。第一次會顯示一次說明 |
| 面板的 ×、Ctrl+Shift+X | 結束這個面板的程式。最後一個面板會一併關閉分頁 |
| 分頁的 ×、Ctrl+Shift+W | 結束分頁裡的程式，不詢問。關閉空間的最後一個分頁時，會先問「要關閉空間嗎？（Close space?）」 |
| 空間右鍵 › 關閉（Close） | 先確認，再結束空間裡所有程式 |
| 子 Agent 面板右鍵 › 送回 …（Send back to …） | 收起面板，子 Agent 繼續跑，仍列在父 Agent 底下 |
| 命令面板「停止目前的工作階段（Stop the focused session）」 | 送出 Ctrl+C。5 秒後仍未結束會出現「強制停止（Force stop）」 |
| 命令面板「結束並停止所有工作階段（Exit and stop all sessions）」 | 列出仍在執行的工作，確認後全部停止並結束 host |

登出、重新開機或 agent-host 異常結束後，原本的程式已經不在了。下次打開 AgentDesk 時，面板裡的終端機會在原來的資料夾重新開啟：

- 程式支援 OSC 7577（會告訴終端機怎麼接回自己）時，AgentDesk 用它給的命令重新啟動它。
- 其他程式不會重跑，你會看到一個新的 shell。AgentDesk 不會自動重送任何 prompt。

先前的畫面內容不會回來。用「結束並停止所有工作階段」離開的，下次也會這樣回來；不想要的話，先關掉那個面板。沒有面板的工作（例如 `agentctl run` 開的）會顯示為「遺失（Lost）」，除非開的時候加了 `--keep`，或之後執行 `agentctl keep <工作階段>`。面板裡的終端機一定會留著：對它執行 `agentctl keep <工作階段> --off`，開著的視窗約 10 秒後會改回來；要取消就把面板關掉。

終端機結束或變成遺失時，它的面板會自動關掉；分頁空了就關分頁，空間空了就關空間。

## 子 Agent

在 AgentDesk 的終端機裡執行 `agentctl run` 時，新的 session 會成為目前 session 的子 Agent：它列在父 Agent 底下，不會自動開成面板。點它可以浮動預覽（peek），按「↗ 保留（keep）」改開成面板。給 Agent 看的使用說明：`agentctl --skill`。

```bat
agentctl run --profile claude-native --name reviewer --cwd C:\work\demo --task "review the diff and report problems"
agentctl wait reviewer --until idle --timeout-ms 600000
agentctl read reviewer --lines 80
:: 在子 Agent 裡回報給父 Agent：文字會送進父 Agent 的輸入，開頭加上 [from reviewer ...]
agentctl report "found 3 problems: ..."
```

`--task` 在子 Agent 就緒（回報 Idle）後才送出；沒有狀態回報的程式則等 8 秒。回報在父 Agent 工作中或等待使用者時先排隊，等它閒下來才送。

## 遠端機器

按側欄左下的機器名稱，選「新增機器（Add machine）」（AgentDesk 版面是側欄左下的「新增機器」），從 `~/.ssh/config` 列出的主機中選一台，或直接輸入 `user@host`。AgentDesk 會執行 `ssh <目標> agentctl bridge`，把那台電腦的空間和 Agent 顯示在同一個側欄，它們在那台電腦上執行，這台電腦休眠時也繼續跑。

需求：遠端安裝了 AgentDesk，`agentctl` 在 PATH 上（或填完整路徑），並設定好金鑰登入。Windows 與 macOS 能不能互相當遠端機器，目前還沒驗證。AgentDesk 不會在背景跳出密碼輸入；需要密碼或要確認主機金鑰時，設定頁會顯示 ssh 的訊息，請先在自己的終端機執行一次 `ssh <目標>`。

## WSL（Windows）

裝了 WSL 時，每個 Linux 發行版（例如 Ubuntu）會自動加進 profile，在分頁列「+」選單的「終端機（Terminal）」底下出現「Ubuntu (WSL)」。它在目前面板所在的資料夾開一個 Linux shell（`D:\src` 會是 `/mnt/d/src`），你再在裡面執行 Linux 版的 `claude` 或 `codex`。Docker Desktop 內部用的發行版不列出。想讓新分頁、新空間預設就開 WSL，在「設定 › 外觀（Look）」的「Shell」選它。

在 Linux 裡 `cd` 之後，空間名稱、分支和檔案／變更面板都會跟著變。`/mnt/c/...` 對應到 `C:\...`，其他位置對應到 `\\wsl.localhost\<發行版>\...`。AgentDesk 透過 `WSLENV` 設定 bash 的 `PROMPT_COMMAND`，讓它每次顯示提示字元前回報所在資料夾（OSC 7）。你 WSL 裡的檔案都不會被修改。

- 資料夾追蹤只支援 bash。用 zsh、fish，或你的 `~/.bashrc` 自己設定了 `PROMPT_COMMAND` 時，資料夾會停在啟動時的位置。
- 檔案／變更面板對 WSL 裡的 repo 執行 Windows 的 git，並對這次呼叫加上 `safe.directory=*`（否則 git 會因檔案擁有者是 Linux 使用者而拒絕）。WSL 的檔案走網路檔案系統，大 repo 會比較慢，面板至少每 10 秒更新一次。
- WSL 不能當「遠端機器」：「新增機器（Add machine）」需要對方執行 AgentDesk 的 agent-host，而 WSL 裡沒有。

如果你原本就有 `profiles.json`，AgentDesk 會補上 WSL profile，只補這一次；之後你刪掉的不會再加回來。

## 版面

用 Ctrl+Shift+L、命令面板或「設定 › 外觀（Look）」切換。設定 › 外觀列出八個版面，Ctrl+Shift+L 依序輪替：AgentDesk Sheet、AgentDesk、終端機（Terminals）、舞台（Stage）、收件匣（Inbox）、審閱（Review）、配對（Pair）、AgentDesk Mac。另外有兩個趣味版面（AgentDesk Classic、花園（Garden）），見下方「趣味版面」。

- **sheet**（設定裡顯示為 AgentDesk Sheet）：預設。側欄在左邊，目前的分頁和它的面板連成一整塊；程式用自己的底色畫滿畫面時，標題列和分頁也會換成同一個顏色。
  - 側欄最上面的「搜尋或執行」會開命令面板。空間前面的色塊可以換顏色：在空間上按右鍵，選「顏色」。
  - 有子 Agent 的 Agent 旁邊有收合鈕，收合後會記住；子 Agent 在等你回應時一定會顯示。
  - 側欄左下是機器選單，可以看遠端機器的狀態、新增或管理機器；右下的齒輪是設定。
  - 面板放大時，標題列出現「已放大 · N 個面板」，點一下就還原。
  - 設定 › 外觀在使用中的版面下方有四個選項：面板間距（關閉、4、8、12）、側欄按鈕（收成窄欄或隱藏）、空間標記（顏色或字母）、子 Agent（顯示或收合）。
- **workspace**（設定裡顯示為 AgentDesk）：0.4.2 以前的預設，側欄＋分頁＋分割面板＋右側面板，下方有狀態列。
- **terminals**（設定裡顯示為終端機）：沒有側欄與狀態列的版面，可以改成直角、調整間距，並用鍵盤調整面板大小，見下方「終端機」。上方列最左邊是側欄按鈕（點了切回有側欄的版面，Ctrl+Shift+B 也可以），接著是目前的空間，點一下開啟 Ctrl+Shift+K 的選單；每個分頁顯示程式圖示、狀態與資料夾；右邊是設定（齒輪，可在這裡切回 AgentDesk 版面）、命令面板與新分頁按鈕，滑鼠停在按鈕上會顯示名稱與快速鍵。面板標題列的按鈕一直顯示。
- **mac**（設定裡顯示為 AgentDesk Mac）：Mac 風格的版面，畫法與配色都是 AgentDesk 自己的。最上面是選單列：圓形視窗按鈕、AgentDesk 標誌（點了開 AgentDesk 選單：「AgentDesk 新功能（What's new in AgentDesk）」「設定…」「檢查更新…」「隱藏 AgentDesk」「關閉視窗」），以及「檔案（File）」「編輯（Edit）」「檢視（View）」「視窗（Window）」「說明（Help）」五個選單，選單打開時把滑鼠移到另一個標題就換成那個選單；右邊是需要你與執行中的 Agent 數量（點一下跳到第一個需要你的 Agent）和時鐘。中間是桌布，目前的分頁放在一個浮動視窗裡，視窗標題列左邊三顆小圓鈕：紅色與黃色把這個分頁收進 Dock（程式繼續跑），綠色讓視窗填滿桌面，再按一次恢復。最下面是 Dock：每個空間一個頭像（目前的空間下面有一個點），接著是目前空間的分頁（顯示程式圖示，有程式在跑的下面有點，右上角標出需要你、完成或執行中，收起來的分頁顏色變淡），最後是新增與設定。滑鼠移過 Dock 圖塊會放大並顯示名稱；右鍵分頁圖塊有改名、新分頁、關閉。這個版面的通知出現在右上角、選單列下方。Ctrl+Shift+B 會切到有側欄的 AgentDesk 版面。
- **stage**（舞台）：一個 Agent 放大顯示在舞台上，其他 Agent 在下方排成即時縮圖，見下方「舞台」。
- **inbox**（收件匣）：需要你的 Agent 排成一列卡片，不用切過去就能回答，見下方「收件匣」。
- **review**（審閱）：左邊是終端機，右邊是改動與 diff，見下方「審閱」。
- **pair**（配對）：兩個 Agent 左右並排，同一個任務交給兩邊比一比，見下方「配對」。
- **classic**（AgentDesk Classic）、**garden**（花園）：趣味版面，見下方「趣味版面」。

從舊版升級時，如果你用的是原本的預設版面（AgentDesk），第一次啟動會換成 AgentDesk Sheet，側欄寬度和主題照舊。想換回來，到設定 › 外觀選 AgentDesk，之後就不會再變。你放了自己的 `layouts\workspace.json`，或用的是其他版面，就不會換。

另外有一個任何版面都能用的專注模式（Ctrl+Shift+.），和隨時能打開的時間軸（Ctrl+Shift+H）。

以前用 Mission Control 的人，開啟後會直接換成舞台，原本的篩選設定也會帶過來；用 AgentDesk Tiling 的人會換成終端機版面並打開直角；AgentDesk Cockpit 已經拿掉，原本用它的人會回到 AgentDesk 版面。

**第一次使用提示**：每個版面（和專注模式）第一次出現時，畫面中央會跳出一張提示卡，說明這個版面適合做什麼，並列出幾個常用操作與快速鍵（依你的 keys.json 顯示）。按「知道了（Got it）」、Esc 或點卡片外面就關閉，之後不會再自己出現；按「不要再顯示提示（Don't show tips）」則所有版面都不再跳卡。想再看一次，從命令面板執行「這個版面的提示（Tips for this layout）」，或用 Mac、Classic 版面的「說明（Help）」選單，或設定 › 外觀的「版面提示（Layout tips）」列；那一列的開關也能重新打開提示。

### 終端機（Terminals）

只有終端機，分頁在頂端一條列上。設定 › 外觀選到終端機版面時可以調整：

- **直角邊角（Square corners）**：面板改成直角，像平鋪式視窗管理員。左上角的視窗按鈕也會變成小方塊。
- **間距（Gaps）**：面板之間與視窗邊緣的間距（0～24 px），開關也可以按 Alt+Shift+G。關掉時面板彼此相貼，共用一條邊線。

終端機版面另有幾個鍵盤操作：Alt+R 進入調整大小模式（H、J、K、L 或方向鍵每次 40 px，加 Shift 每次 10 px，Esc 或 Enter 結束，模式中按鍵不會送進終端機，面板區下方會出現提示卡）；Alt+Shift+Enter 往面板較長的那一邊分割；Alt+Shift+Q 關閉面板。shell 的 Alt+R（readline 還原整行）在這個版面會被攔下，不想要的話可以在 keys.json 的 `layout:terminals` 區段改掉。

### 舞台（Stage）

舞台版面把一個 Agent 放大顯示在舞台上，可以直接在裡面打字；其他 Agent 在下方的底片條排成一排即時縮圖，每張都看得到程式、名稱、狀態和畫面最後幾行。按 **Ctrl+Shift+M** 切換到舞台，再按一次回到原本的版面。

- 點縮圖就把它換上舞台，原本台上的 Agent 回到底片條。也可以按 Alt+Left／Alt+Right 換到上一個／下一個 Agent；頂端列右邊的「←」按鈕會換回剛才那一個。
- 需要你的 Agent 縮圖會發光，並排到最前面（等最久的在前），同時照常播放提示音。其他縮圖維持固定的順序，不會跟著狀態跳來跳去。
- 底片條上方的「全部（All）」「等你回應（Needs you）」「工作中（Working）」可以篩選縮圖，S／M／L 調整縮圖大小。視窗太矮時會自動用小一號的縮圖，讓舞台保持夠大。縮圖太多時用滑鼠滾輪左右捲動，或點兩端的箭頭。
- 在縮圖上按右鍵可以放上舞台、預覽（Peek）、重新命名或關閉。
- 子 Agent 沒有自己的縮圖，父 Agent 的縮圖會顯示數量。
- Esc 照常送給終端機（Claude Code 用 Esc 中斷 Agent），不會離開舞台。
- 設定 › 外觀選到舞台時，可以讓一般終端機也有縮圖（「一般終端機（Plain terminals）」），也可以打開「切換到需要你處理的 Agent（Switch to an agent that needs you）」：有 Agent 需要你時自己換上台。這個選項預設關閉；打開後，你正在打字、有選單開著，或台上的 Agent 也在等你時，都不會自動換台。

只看縮圖不算「看過」：完成的 Agent 會一直標示完成，直到你把它放上舞台。

### 收件匣（Inbox）

收件匣把需要你的 Agent 排成一列卡片，按 **Ctrl+Shift+I** 打開，再按一次回到原本的版面。也可以在設定 › 外觀選「收件匣」。

每張卡片寫著 Agent 的名稱、在哪個空間和分支、資料夾改了幾個檔案、等了多久，以及 Agent 自己在回報裡說它要什麼；下面是它畫面最後幾行，方便你判斷。最新開始等的排最前面，上方的「最新（Newest）」「最舊（Oldest）」可以改成等最久的排最前面。

處理方式：

- **快速回答**：卡片左下的按鈕，例如 Claude Code 權限提示的 Yes／No。按下去就把對應的按鍵送進那個終端機。
- **回覆（Reply）**：在卡片下方的欄位打字，Enter 送出（會自動補一個 Enter）。送出後卡片會顯示打勾和「已送出（Sent）」，幾秒後淡出。
- **開啟（Open）**：在右邊的面板打開那個 Agent，直接操作它的終端機。
- **稍後提醒（Snooze）**：先收起來。Agent 換了問題，或離開等待後又回來，卡片會再出現。上方的「N 個稍後提醒（N snoozed）」可以讓它們全部回來。重開 AgentDesk 後，收起來的卡片都會回來。

卡片下面的「完成（DONE）」區是你還沒看過的已完成 Agent，可以「開啟」，也可以按「關閉（Dismiss）」標成看過。全部處理完會出現「收件匣清空了（Inbox zero）」。

鍵盤：先點一下左邊的佇列，↑／↓（或 K／J）選卡片，Enter 打開，R 回覆，1～9 按快速回答，S 稍後提醒（在完成列上是「關閉」），D 或 Delete 標成看過。這些鍵只在佇列被點選時有效，點一下右邊的終端機就回到一般打字，不會被攔下。

卡片上顯示的「Agent 要什麼」只來自 Agent 自己的狀態回報（Claude Code 的 OSC 7501 或 `agentctl report-state --message`）。沒有回報訊息時，卡片會說明請看下面的畫面；AgentDesk 不會從畫面文字猜狀態。

**設定快速回答**：在 `ui.json` 加上 `inbox_answers`，依程式（programs.json 的名稱，例如 `claude`、`codex`）列出按鈕的文字和要送出的按鍵。例如：

```json
"inbox_answers": {
  "claude": [
    { "label": "Yes", "send": "1", "kinds": ["permission"] },
    { "label": "No", "send": "\u001b", "kinds": ["permission"] }
  ],
  "my-agent": [
    { "label": "Continue", "send": "", "enter": true }
  ],
  "*": []
}
```

- `send`：原封不動送進終端機的按鍵。控制鍵用 JSON 的跳脫寫法，例如 `\u001b` 是 Esc。
- `enter`：送完再補一個 Enter。`send` 和 `enter` 至少要有一個。
- `kinds`：只在這幾種回報出現（`permission` 權限、`question` 問題、`auth` 登入）；沒寫就都會出現。
- `label`：按鈕上的字，最多 40 bytes；沒寫就用送出的內容命名。
- 每個程式最多 9 個按鈕（對應 1～9 鍵）。`"*"` 代表其他所有程式；寫成空陣列代表不要按鈕。
- 存檔後，收件匣開著時幾秒內就會生效，不用重開。AgentDesk 存設定時不會改動你寫的 `inbox_answers`。格式不對的項目會被略過。

AgentDesk 只為兩個程式附了預設，而且只用在權限提示：Claude Code 是 Yes＝`1`、No＝Esc，Codex 是 Yes＝`y`、No＝Esc。這兩組是依官方文件與提示畫面推得的，**還沒用真的 CLI 驗證過**，第一次用時請看一下終端機確認按鍵有效；CLI 改了提示格式時，請在 `inbox_answers` 覆寫。

### 配對（Pair）

配對版面把兩個 Agent 左右並排，下方一個共用的輸入列，可以把同一個任務同時交給兩邊，例如 Claude Code 和 Codex，或同一個 Agent 開兩次，看誰先做完、做得比較好。按 **Ctrl+Shift+2** 切到配對版面，再按一次回到原本的版面；Ctrl+Shift+L 也會輪到它。

第一次打開配對版面時會看到設定卡：

- 左右各挑一個程式。
- 「分開的 worktree（Separate worktrees）」（預設打開）：目前的資料夾是 git 儲存庫時，兩邊各自在一個新的 worktree 裡工作（`pair/` 開頭的新分支），不會改到同一份檔案。未提交的變更不會帶過去。資料夾不是 git 儲存庫時，兩邊只能在同一個資料夾裡工作，卡片上會提醒你。
- 按「開始配對（Start pair）」。已經有兩個 Agent 在跑時，也可以按「配對兩個已開啟的 Agent（Pair two open agents）」直接把它們配成一對。

配好之後：

- 兩邊都是一般的終端機，可以直接點進去打字。
- 在下方的輸入列打字（點它或按 Alt+P），按 Enter 送給兩邊；「只傳左邊（Left only）」「只傳右邊（Right only）」只送一邊。點終端機或按 Esc 就回到終端機。
- 每一邊的標題列會顯示這一輪花了多久，以及那個資料夾改了幾個檔案、增減幾行。
- 一邊先做完時，它的面板頂端會出現一條終點線。兩邊都做完後，上方的結果條會告訴你誰先完成、快了多少，並可以按「審閱（Review）」看任一邊的 diff（看完按 Ctrl+Shift+R 回到配對版面），或按「保留（Keep）」標記你要留下的那一邊（只是標記，不會動到 git）。
- 上方列的交換按鈕（Alt+Shift+S）把左右對調；面板標題列的「更換（Change）」可以換成另一個正在跑的 Agent；「關閉配對（Close pair）」解除配對，兩個終端機照常在「Pair」分頁裡繼續跑。

誰先完成只依 Agent 自己回報的狀態判斷，不會從畫面文字猜。配對建立的 worktree 不會自動刪除，用完請用「移除 worktree」清掉。輸入列送出的方式是先貼上文字再按 Enter，真的 Claude Code 與 Codex 上的效果還沒實測，若 Agent 沒有開始做，請直接在它的終端機按一次 Enter。Ctrl+Shift+2 被 AgentDesk 拿來切換配對版面，終端機裡的程式收不到這組鍵；需要的話在 keys.json 改掉。

### 專注模式（Focus）

想專心寫程式、只偶爾看一下 Agent 時，按 **Ctrl+Shift+.**（或在命令面板執行「專注模式」）。畫面只剩目前的終端機，底下一條細列：

- 左邊是這個終端機的程式與空間。
- 中間的小點代表其他 Agent：紅色實心是需要你，綠色實心是完成，黃色空心圈是工作中，灰色小點是閒置。滑鼠移上去會顯示是哪個 Agent，點一下就換成它，仍留在專注模式。放不下的會顯示「+N」，點了開啟搜尋。
- 右邊的「離開專注模式（Exit focus）」或再按一次 Ctrl+Shift+. 就回到原本的版面，分割與放大狀態都不變。

滑鼠在終端機上緣停一下，面板標題列就會浮現，可以分割、放大或關閉。Esc、Ctrl+C 照常送給終端機。

有 Agent 需要你時，視窗邊緣會亮一下，不跳通知。預設也會播放提示音；要完全安靜，到 **設定 › 提醒（Alerts） › 專注模式（In focus mode）** 選「邊緣發光（Edge）」；選「照常（Usual）」則和平常一樣跳通知。視窗不在前景時，一律照平常的方式提醒。關掉 AgentDesk 再開，仍會停在專注模式。

### 審閱（Review）

按 Ctrl+Shift+R 切到審閱版面，再按一次回到原本的版面。左邊是目前的終端機，右邊列出這個 Agent 資料夾裡還沒 commit 的改動和 diff，最下面可以直接 commit。

- 焦點換到另一個 Agent，右邊就跟著換。焦點移到一般 shell 時，右邊預設保留上一個 Agent 的改動；想讓它一律跟著焦點，把 `ui.json` 的 `review_follow` 改成 `"focused"`。
- 按 F8、Shift+F8 換到下一個、上一個檔案，到最後一個會繞回第一個。這兩個鍵只在審閱版面有作用，在其他版面照常送給終端機。
- Agent 做完一輪時清單會自動重讀，也可以按右上角的重新整理。
- 同一個資料夾有兩個以上的 Agent 在跑時，上方會出現「這個 repo 有 N 個 Agent（N agents in this repo）」：清單裡是所有人的改動，分不出是誰改的。要分開，請讓每個 Agent 用自己的 worktree。
- Agent 還在工作時也可以 commit，但會看到提醒，之後它再改的檔案會出現在下一次的清單裡。

Ctrl+Shift+M、Ctrl+Shift+I、Ctrl+Shift+R、Ctrl+Shift+2 只記得一層「原本的版面」：從終端機版面進舞台、再進審閱，按 Ctrl+Shift+R 會回到舞台，再按 Ctrl+Shift+M 則回到 AgentDesk 版面，不是終端機版面。

### 時間軸（Timeline）

按 Ctrl+Shift+H 打開時間軸，看每個 Agent 什麼時候在工作、什麼時候在等你、什麼時候做完。按 Esc 或再按一次 Ctrl+Shift+H 關閉。

- 上方可以切換範圍：15 分鐘、1 小時、4 小時、24 小時（也可以按 1～4）。←、→ 往前往後移，End 回到現在，Ctrl+滾輪在幾種範圍之間放大縮小。
- 黃色條是工作中，紅色條是需要你（夠寬時中間有「!」），「✓」是做完的時間點，細線是閒置，「×」是程式結束。滑鼠停在色條上可以看起訖時間。
- 點一列或一段色條，就切到那個 Agent。
- 勾選「你離開之後（Since you left）」時，視窗離開焦點之後的那段時間會加上底色，回來時可以直接看出那段時間誰卡住、誰做完。
- 紀錄存在 agent-host 裡，關掉 AgentDesk 也會繼續記錄，最多保留 24 小時、每個終端機 1,000 筆，只記時間和狀態，不記畫面內容。更新 agent-host 之後，紀錄會從更新的時間重新開始；遠端機器的 agent-host 太舊時，那台會顯示需要更新。
- 只有回報過狀態的終端機會出現，一般 shell 不會。
- 終端機用 `agentctl timeline` 也能看同樣的紀錄（見「agentctl」）。

### 趣味版面

設定 › 外觀的「趣味版面（Fun layouts）」打開後，AgentDesk Classic 和花園（Garden）會出現在版面卡片裡，Ctrl+Shift+L 也會輪到它們。沒打開時，一樣可以從命令面板輸入「版面：AgentDesk Classic」或「版面：花園」切過去。

**花園**：每個 Agent 畫成一隻小動物，住在一片小花園裡，適合開在第二台螢幕，用餘光就看得出誰在忙、誰在等你。小動物的動作只看 Agent 回報的狀態：

- 沿著小路跳步：工作中。
- 面向你揮手、頭上有紅色「!」：需要你。
- 開心跳一下、冒出閃光，然後坐下：完成。
- 閉眼睡覺、飄著「z z」：閒置。
- 半透明、安靜坐著：沒有狀態。

每隻小動物的顏色是它所在空間的顏色，耳朵、尾巴這些小地方依 Agent 而不同，同一個 Agent 每次都長一樣。子 Agent 是旁邊比較小的那隻，超過兩隻時會顯示「+n」。上方列有需要你、工作中、完成的數量。

滑鼠停在小動物上會看到程式、狀態、持續多久和最後一則訊息。點一下會回到原本的版面並切到那個 Agent；右鍵可以「預覽（Peek）」、重新命名或關閉面板。要回花園，按上方列最右邊的按鈕，或在命令面板輸入「版面：花園」；想要快速鍵的話，在 keys.json 綁 `garden.toggle`。

深色主題是夜晚的花園，淺色主題是白天。視窗不在前景時動畫會放慢、降低更新頻率；系統設定要減少動態時（Windows 關掉「動畫效果」，macOS 打開「減少動態效果」），小動物都停在定格姿勢。

**AgentDesk Classic**：整個視窗用字元畫成單色終端機的樣子，選單、分頁、框線和狀態全是文字。功能和 AgentDesk 版面一樣（空間、分頁、分割、命令面板、通知）。

- F10 打開選單列，左右鍵換選單、上下鍵選列、Enter 執行、Esc 關閉。這個鍵只在 Classic 版面有作用；全螢幕終端程式若用 F10，可以在 keys.json 的 `layout:classic` 區段改成別的鍵。
- Ctrl+Shift+B 開關文字側欄。
- 狀態一律有字元，不只靠顏色：`[!]` 需要你（反白）、`[~]` 工作中、`[+]` 完成、`[.]` 閒置、`[?]` 未知。
- 設定 › 外觀的「螢幕效果（Screen effects）」：「關閉（Off）」、「輕微（Light）」（掃描線與暗角，預設）、「完整（Full）」（再加文字微光）。淺色主題與 Windows 高對比時一律不畫特效。
- 「單色終端機（Monochrome terminal）」會把終端機的顏色轉成主題的單色色階。要看彩色 diff 時請關掉。

Classic 附有為它設計的主題（Phosphor Green／Phosphor Paper，另外還有 Phosphor Amber），設定 › 外觀會出現建議列，按「使用（Use）」才會套用（見「主題」）。

### 自訂版面

自訂版面放在 `%LOCALAPPDATA%\AgentDesk\layouts\<名稱>.json`：

```json
{ "name": "wall", "sidebar": false, "tab_bar": false, "status_bar": true, "theme": "ember" }
```

命令面板的「複製版面（Duplicate layout）」把目前的版面複製成 `<名稱>-copy.json` 並切換過去，之後直接改這個檔案。「重設版面（Reset layout）」把版面還原成隨附的樣子，並重設側欄與右側面板的寬度；你改過的檔案會改名成 `<名稱>.json.old-<時間>` 保留。

## 設定

Ctrl+, 開啟，左側分成外觀（Look）、鍵盤（Keyboard，只有 macOS）、機器（Machines）、提醒（Alerts）、Mod（Mods）、更新（Updates）、隱私（Privacy）。每次修改都立即生效並儲存，沒有儲存鈕。

設定是一個可以移動的視窗：按住空白處拖到旁邊，就能一邊改一邊看後面的變化，終端機照常可以用。按 Esc 或右上角的 ✕ 關閉，下次會開在同一個位置。新功能、意見回饋和歡迎頁也一樣能拖。

- **外觀**：最上面是「介面語言」：跟隨系統、English、繁體中文、简体中文、日本語，選了立即套用；終端機裡的內容不翻譯。接著是目前的版面和它的選項，下面的「其他版面」點一下就換。再來是色彩模式與主題卡片（AgentDesk 隨附的 Midnight、Ember、Moss、Paper，加上 graphite、ink、moss、paper、atom one dark，以及隨附的 Dusk、Dawn、Phosphor Green、Phosphor Amber、Phosphor Paper；把同樣格式的主題檔放進 `%LOCALAPPDATA%\AgentDesk\themes\` 也會列出來，每個版面各自記住深色與淺色主題。排程、變色、建議主題與主題編輯器見下方「主題」）；「趣味版面（Fun layouts）」開關（見「趣味版面」）；選到終端機、舞台、Classic 版面時，各自多出幾列選項；整體縮放、介面文字大小（預設 15 px，覺得太小可以調大）、終端機字型與大小、行高、字寬、捲動速度；新終端機用的 shell、放開滑鼠就複製、keys.json、worktree 資料夾。
- **鍵盤**：macOS 的 Option 鍵要當 Alt 還是輸入字元（見「快速鍵」）。
- **機器**：遠端機器清單；「新增機器（Add a machine）」在右上角。
- **提醒**：提示音開關與試聽、通知開關、通知顯示在程式內還是系統，以及專注模式的提醒方式（「專注模式（In focus mode）」：邊緣發光、發光 + 音效、照常）。
- **Mod**：啟用或停用 mod、看錯誤、重新載入。
- **更新**：AgentDesk 與 agent-host 的版本、「新功能（What's new）」（更新後第一次啟動會自動顯示一次）、「立即檢查（Check now）」。新版來自 GitHub 上的 release。「更新方式（Update mode）」有三種：
  - 「自動（Automatic）」：每小時檢查並下載，右下角提示後按「重新啟動以更新（Restart to update）」換版，或下次結束時換。
  - 「只通知（Notify only）」：每小時檢查，有新版時提示；下載與重新啟動都由你按。
  - 「關閉（Off）」：按「立即檢查」時才檢查。

  agent-host 跟著 AgentDesk 一起更新，終端機裡的程式不會中斷。0.4.2 以前的版本不會自己檢查，要手動換一次新版。自己從原始碼建置的版本也不檢查。

  環境變數 `AGENTDESK_NO_UPDATE=1` 會完全關閉更新；`AGENTDESK_RELEASES_URL` 改用你自己的更新伺服器（做法見 repo 的 `docs/release.md`），這時 agent-host 也可以單獨更新。
- **隱私**：使用統計的開關，以及「我們傳送的內容（What we send）」逐字顯示會送出的內容。只有設定 `AGENTDESK_TELEMETRY_URL` 時才會送出；`DO_NOT_TRACK` 或 `AGENTDESK_TELEMETRY=0` 會關閉這一次執行。

左下的「傳送意見回饋（Send feedback）」開一個草稿視窗，草稿最後會附上 AgentDesk 與作業系統的版本。草稿不會自己送出：按「複製（Copy）」複製，或按「存成檔案（Save to file）」存到資料夾的 `feedback`（見「資料位置」），再用你習慣的方式寄出。

介面字型是隨附的 Geist，終端機預設是隨附的 JetBrains Mono Medium；中文字在 Windows 以微軟正黑體補上，在 macOS 以蘋方補上。

## 主題

### 依時間切換淺色與深色

設定 › 外觀 › 主題（Theme）的「外觀（Appearance）」選「排程（Schedule）」，AgentDesk 就會自己換淺色和深色。

- **固定時間（Fixed times）**：填淺色開始和深色開始的時間（例如 07:00 與 19:00）。欄位裡按上下鍵，一次調 15 分鐘。夜班可以把淺色時間設得比深色晚，例如 22:00 到 06:00。
- **日出、日落（Sunrise, sunset）**：先在「地點（Place）」填緯度（必填）和經度（可不填，不填就用時區的標準經線推算）。AgentDesk 不連網，也不讀 Windows 定位，位置只存到小數一位。「偏移（Shift）」可以把日出、日落整體提早或延後，最多兩小時。
- 下方那一行會寫出今天幾點換色、現在是哪一種。
- 想暫時換成另一種，執行命令「切換淺色／深色（Toggle light / dark）」（`appearance.toggle`），到下一個切換時間就回到排程。

### 版面的建議主題

有些版面附了配好的深淺主題：AgentDesk Mac 配 Dusk 與 Dawn，Classic 配 Phosphor Green 與 Phosphor Paper。原本選了 Cockpit Night 或 Cockpit Day 的人，會回到預設主題。如果你現在用的不是那一組，設定 › 外觀 › 主題會出現一列「為 … 設計（Made for …）」，按「使用（Use）」才會換。AgentDesk 不會自己改你的主題。建議的主題卡右上角有一顆小星星。

### 跟著 Agent 狀態變色

把「依 Agent 狀態染色（Tint by agent state）」設成「淡淡的（Subtle）」之後，只要有 Agent 需要你，整個介面的底色會稍微偏暖，強調色也跟著偏一點。終端機裡的顏色、文字和狀態色都不變。打開「完成時也染色（Also when done）」，有完成但還沒看的 Agent 時會帶一點冷色，強度減半。變色前會先檢查對比，所以淺色主題幾乎看不出變化。系統設定要減少動態時（Windows 關掉「動畫效果」，macOS 打開「減少動態效果」）直接換色，不漸變。

### 主題編輯器

在主題卡上按右鍵選「編輯副本...（Edit a copy...）」，或按每排最後的「新增主題（New theme）」，就會打開編輯器。改任何顏色，整個視窗馬上跟著變。

- 每個顏色旁邊是它在主要背景上的對比：打勾表示夠清楚，三角形表示偏低。標著 `auto` 的顏色是從背景推算的，改了才會寫進檔案；旁邊的復原鈕可以改回推算值。
- 右邊的範例可以切換成紅色盲、綠色盲、藍色盲看到的樣子（只影響範例）。「檢查（Checks）」列出對比不足和難以分辨的狀態色。對比低一樣可以存，只有終端機文字低於 3:1 時會多問一次。
- 按「儲存（Save）」（或 Ctrl+S）存成 `%LOCALAPPDATA%\AgentDesk\themes\<名稱>.json`，存完立刻套用，不用重開。檔案格式和手寫的主題檔一樣。想另存一份，改「名稱（Name）」欄位再存。
- 自己的主題卡右鍵還有「編輯...（Edit...）」和「刪除...（Delete...）」。刪除不會真的刪檔，而是改名成 `.json.old-<時間>`；用到它的版面會回到預設主題。
- 同時開著另一個 AgentDesk 視窗時，那個視窗要重開才看得到新存的主題。

## 程式圖示

面板、分頁和 Agent 清單的圖示與名稱來自內建的程式表（執行檔旁的 `programs\programs.json`，125 個程式）。要改某個程式的名稱或圖示，在 `%LOCALAPPDATA%\AgentDesk\programs.json` 寫同樣格式的項目（只寫要改的欄位），存檔後立刻套用；檔案有錯時原因寫在 `programs.error`。

## Mod

Mod 是用 C++ 寫的動態函式庫，放在 `%LOCALAPPDATA%\AgentDesk\mods\<名稱>\mod.dll`（macOS 是 `mods/<名稱>/mod.dylib`），旁邊可以有 `mod.json`（說明文字）和 `settings.json`（mod 自己的設定）。它可以對 Agent 狀態做出反應、加命令面板項目、在側欄或 Details 加面板、在分頁和 Agent 列加文字、啟動程式。在「設定 › Mod（Mods）」啟用或停用、看錯誤、重新載入。命令面板的「複製 mod（Duplicate mod）」把一個 mod 的資料夾複製成 `<名稱>-copy`，預設不啟用。第一次啟動會放入三個範例，預設都不啟用：

- `tab-timer`：在分頁顯示 Agent 已工作多久。
- `ntfy-notify`：Agent 需要你時推播到手機。在它的 `settings.json` 填入 ntfy.sh 的 topic 後啟用。
- `agent-summary`：側欄面板，顯示需要你、工作中、閒置的數量。

自己寫 mod：zip 裡的 `sdk\include` 有介面標頭檔，`sdk\examples` 是三個範例的原始碼。Windows 用 VS 2022 編譯成 `mod.dll`，macOS 用 Xcode Command Line Tools 編譯成 `mod.dylib`；同一份原始碼要在兩個平台各編一次；`sdk` 資料夾的 `CMakeLists.txt` 可以直接編出所有範例。最小的例子：

```cpp
#include <agentdesk/mod_sdk.hpp>

class Hello : public agentdesk::mod::Mod {
public:
    Hello() { host().add_command("count", "Count agents"); }
    void on_event(const std::string& event, const agentdesk::mod::Json& ev) override {
        if (event == "agent_state" && ev.value("state", "") == "Blocked") {
            host().notify(ev.value("title", "") + " needs you");
            host().run("agent.focus:" + ev.value("session", ""));
        }
    }
    void command(const std::string&) override {
        host().notify(std::to_string(host().sessions().size()) + " sessions");
    }
};
AGENTDESK_MOD(Hello, "Says when an agent needs you")
```

`host()` 提供 `run(命令)`、`send(session, 文字, 是否按 Enter)`、`notify(標題, 內文)`、`exec({程式, 參數...})`、`add_command(id, 名稱)`、`sessions()`、`setting(鍵, 預設值)`。可以覆寫的有 `on_event`（agent_state、session_added、session_exited、tick）、`panels(位置)`（用 `Panel` 的 `text`、`row`、`badge`、`progress`、`button`、`separator` 組出面板）、`click`、`decorate("tab"|"agent", ...)`、`command`。不用 C++ 的話，也可以直接實作 `mod_api.h` 的 C 介面。

Mod 在 AgentDesk 裡以你的權限執行，跟你安裝的其他程式一樣，所以只啟用你信任的 mod。在設定頁打開 mod 的開關時，AgentDesk 會先說明這一點，按「開啟（Turn on）」才會啟用。`exec` 直接啟動程式，不經過 shell。mod 當掉（例如記憶體存取錯誤）時會被停用，錯誤顯示在設定頁，AgentDesk 照常執行；但 mod 卡在無窮迴圈時，整個介面會停住：終端機仍在 agent-host 裡繼續跑，用工作管理員（macOS 用「強制結束」）結束 agent-ui，在 `ui.json` 的 `mods_enabled` 拿掉那個 mod，再重新開啟 AgentDesk。寫 mod 的完整說明（介面、相容性規則、注意事項）在 [mods.md](mods.md)（英文）。舊版的 Lua mod（`main.lua`）已不支援，設定頁會顯示錯誤；三個範例會自動換成 C++ 版本，原本的 `settings.json` 保留。

## agentctl（命令列）

```bat
agentctl run --profile codex-native --name review --cwd C:\work\demo
agentctl list --json
agentctl read review --lines 100
agentctl send review --text "summarize the diff"          :: 不會自動按 Enter
agentctl send review --enter
agentctl send review --file C:\work\prompt.txt --enter
agentctl stop review --interrupt
agentctl stop review --force
agentctl wait review --until idle|blocked|exited|change --timeout-ms 600000
agentctl label review role=review issue=123
agentctl report "text"                                     :: 在子 Agent 裡回報給父 Agent
agentctl timeline review --since 1h                        :: 狀態何時變化（--since 15m|1h|4h|24h）
agentctl timeline --json
agentctl shutdown --stop-sessions
```

`agentctl timeline` 列出每個終端機的狀態變化（本地時間、Agent 狀態／程序狀態），不給名稱時列出全部；資料和時間軸一樣來自 agent-host，最多 24 小時。agent-host 太舊時會回報 unknown method，更新 agent-host 即可。

- 名稱有重複時會拒絕執行，請改用 `list` 顯示的 session id。
- `--json` 時 stdout 只有結果 JSON，診斷訊息在 stderr。
- 結束代碼：0 成功、2 參數錯誤、3 連不到 host、4 找不到或名稱重複、5 操作被拒（例如別的視窗持有輸入、仍有工作在跑時要求 shutdown）、6 啟動失敗、7 逾時（逾時不代表沒執行，請用 `list` 確認）。
- `send` 只是模擬鍵盤輸入。Agent 正在等你確認時送字，可能會被當成回答；自動化請優先使用 Agent 自己的 headless 模式。

## Agent 狀態

| Agent | 狀態來源 | 設定 |
|---|---|---|
| Claude Code 2.1.295 以上 | 終端機狀態協定 OSC 7501 | 不需設定 |
| Codex CLI | hook 呼叫 `agentctl hook` | 依 `docs/integrations/agent-hooks.md` 手動安裝 hook |
| 其他程式 | 無 | 顯示「未知（Unknown）」 |

## 資料位置

Windows 是 `%LOCALAPPDATA%\AgentDesk`，macOS 是 `~/Library/Application Support/AgentDesk`：

- `profiles.json`：可自行編輯，新增 profile。
- `sessions.json`：工作紀錄。
- `ui-state.json`：空間、分頁與分割，由 host 保存。
- `ui.json`：設定、機器、啟用的 mod、版面、側欄寬度、最近用過的命令。
- `window.json`：視窗的位置、大小與是否最大化。
- `keys.json`：自訂快速鍵。
- `mods\`、`layouts\`：mod 與自訂版面。
- `themes\`：自己的主題檔，主題編輯器也存在這裡。
- `host.log`：只記錄 ID、事件與錯誤碼，不記錄輸入內容。
- `ui-crash.txt`：介面崩潰時的呼叫堆疊；回報問題時請附上。

貼上的圖片不在這個資料夾，而是在系統暫存資料夾的 `AgentDesk/pastes`（見「終端機操作」）。

設定檔損毀時會改用備份；備份也不能用時，損毀檔會改名為 `*.corrupt-<時間>` 保留，並以預設值啟動。

## 限制

- 只支援 Windows 11 x64 與 Apple Silicon 的 macOS 13 以上；Windows 10、Intel Mac 與 Linux 未支援。不支援多人協作；沒有手機 app。WSL 的支援範圍見上面「WSL」一節。
- 重新開機、登出或 agent-host 異常結束後，原本的程式無法續接；面板裡的終端機會重新開啟，只有支援 OSC 7577 的程式會自己接回工作。Windows 上要有 PowerShell，而且 AgentDesk 不能以系統管理員身分執行；以 `.cmd` 啟動的程式接不回來。
- 歷史捲動為純文字，最多 5000 行；每個工作的歷史上限 10,000 行或 16 MiB，超過時捨棄最舊的部分。
- 字寬依 libvterm 0.3.3：東亞「模糊寬度」字元一律 1 欄；由零寬連接字組成的 emoji（例如家庭 emoji）不合併，會占多欄；emoji 以單色顯示；不支援 kitty keyboard protocol。
- 終端機圖片不支援動畫與 Sixel。每個終端機最多保留 64 MiB 的圖片，超過時先丟最舊的。Windows 需要隨附 ConPTY；WSL 裡的程式要直接送圖片資料，用檔名指定的讀不到。
- 狀態協定 OSC 7501 的「RIS 清除全部紀錄」規則尚未實作（libvterm 不通知 RIS）。
- 沒有隨附 ConPTY 時，Windows 內建 ConPTY 會吞掉狀態查詢的回覆，Claude Code 因此不會回報狀態。
- 已結束的工作超過 8 個時，較舊的只保留清單紀錄，最後畫面與歷史不再保留。
- 遠端機器需要遠端也安裝 AgentDesk；Linux 的 host 尚未提供，Windows 與 macOS 互連還沒驗證。
- macOS 版還沒有 Developer ID 簽章與公證，第一次開啟要手動允許。
- 介面沒有螢幕閱讀器支援（Dear ImGui 的限制）。
- 遠端機器的檔案／變更面板不會即時更新，每 10 秒更新一次。
- shell 所在資料夾的追蹤支援 PowerShell、cmd、WSL 的 bash、macOS 的 zsh 與 bash，以及會送 OSC 7 的 shell；其他 shell 只顯示啟動時的資料夾。
