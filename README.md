# Frija-TMSLauncher

台服楓之谷（TMS）v113 的登入器，搭配 [**Frija-v113**](https://github.com/FCL2025/Frija-v113) 伺服器使用。

它會讓客戶端連到你的伺服器、移除 HackShield 與 CRC 檢查，並加入高解析度、傷害字型、二段跳等功能。

> 基於 [zhyonc](https://github.com/zhyonc) 的 [TMSLauncher](https://github.com/zhyonc/TMSLauncher)，感謝原作者！

第一次架設的話，可以看[附截圖的新手教學](https://maplepstutorial.com/article/frija-v113-setup-guide)。

- [快速開始](#快速開始)
- [設定 Hook.ini](#設定-hookini)
- [功能](#功能)
- [選用的 WZ 檔](#選用的-wz-檔)
- [更新](#更新)
- [常見問題](#常見問題)
- [其他版本的客戶端](#其他版本的客戶端)
- [自行編譯](#自行編譯)

## 快速開始

### 1. 準備伺服器

| 你的情況 | 要做的事 |
|---|---|
| 加入別人的伺服器 | 向伺服器管理員詢問 IP 或網域，直接看第 2 步 |
| 自己架設 | 照 [Frija-v113 的架設步驟](https://github.com/FCL2025/Frija-v113#架設步驟)啟動伺服器，再回到這裡。不用安裝 Java 和 MySQL |

### 2. 準備客戶端

下載台服 v113 客戶端 [v113.7z](https://archive.org/download/twms-maplestory/v113.7z)，用 [7-Zip](https://www.7-zip.org/) 解壓縮。

### 3. 放入登入器

到 [Releases](https://github.com/FCL2025/Frija-TMSLauncher/releases/latest) 下載 `Frija-TMSLauncher-v*.zip`，
把裡面的三個檔案放進客戶端資料夾，和 `MapleStory.exe` 同一層：

```
v113\
├─ MapleStory.exe
├─ Launcher.exe   ← 放入
├─ Hook.dll       ← 放入
└─ Hook.ini       ← 放入
```

### 4. 填入伺服器位址

用記事本開啟 `Hook.ini`，修改 `ServerAddr`：

```ini
ServerAddr=127.0.0.1
```

伺服器和遊戲在同一台電腦時維持 `127.0.0.1`，否則填伺服器的 IP 或網域。

### 5. 進入遊戲

執行 `Launcher.exe`，並同意系統管理員權限。之後都從這裡進遊戲，不要直接開 `MapleStory.exe`。

伺服器的 `tms.AutoRegister = true` 時，在登入畫面輸入還不存在的帳號與密碼，就會自動註冊並登入。

## 設定 Hook.ini

存檔後重開遊戲就會生效。請用 UTF-8 存檔（Windows 記事本預設就是）。

| 設定 | 預設 | 說明 |
|---|---|---|
| `ServerAddr` | `127.0.0.1` | 伺服器的 IP 或網域 |
| `LoginServerPort` | `8484` | 登入伺服器的埠，Frija-v113 請維持預設 |
| `AutoUpdate` | `true` | 啟動時檢查登入器有沒有新版 |
| `WindowTitle` | `Frija-v113` | 遊戲視窗標題 |

`AutoUpdate` 填 `true`（開啟）或 `false`（關閉）。二段跳等玩法開關改由伺服器決定，見[搭配 Frija-v113 伺服器的功能](#搭配-frija-v113-伺服器的功能)。
舊版 `Hook.ini` 裡的 `DoubleJump`、`NoMeleeSwing`、`NoActionLock` 和 `PrimaryStatOnly` 已經沒有作用，可以刪掉。

## 功能

以下功能只支援 TMS v113。

### 登入器就有的功能

- **畫面**：1280 寬以上時快捷鍵欄移到狀態列右側、能力值的詳細視窗用萬與億顯示、NPC 對話框依內容加高（最高為畫面的 75%）、修正鏡頭偶爾亂跳
- **增益倒數**：增益圖示剩下 60 秒時，在圖示上顯示剩餘秒數
- **能力**：命中率與迴避率不再限制在 999，迴避魔法攻擊的機率最高 80%，盜賊 95%
- **操作**：加能力值與技能點數不用再等半秒、滾輪在 NPC 對話框一次捲動約四行
- **啟動**：跳過廣告與開頭動畫、移除登入畫面用不到的按鈕、可以同時開多個遊戲、螢幕是 144 或 165 Hz 等更新率也能開啟
- **4GB 記憶體**：自動修改 `MapleStory.exe` 的檔頭，原檔備份成 `MapleStory.exe.2gb.bak`，需要 64 位元 Windows
- **記憶體釋放**：每分鐘釋放一段時間沒用到的圖片與資料，`Character2.wz` 改為需要時才從硬碟讀取，減少玩久了記憶體不足而閃退
- **新版道具資料**：可以直接讀取新版 WZ 的 LONG 數值，移植道具時不用先改成 INT
- **新版技能資料**：可以直接讀取新版 `Skill.wz` 的技能圖檔，例如影武者的 `430.img` 到 `434.img`，文字放在 `String.wz` 的 `Skill.img`。技能視窗會顯示分頁、等級與說明，攻擊、增益、減益與召喚技能可以施放，傷害與效果需要自行在伺服器實作
- **新版技能動作**：把新版 `Character.wz` 的 `00002000.img` 裡多出來的動作（例如 `phantomBlow`）加進原本的 `00002000.img`，客戶端就會使用。請不要整個換掉 `00002000.img`，新版少了 v113 需要的動作，會無法開啟遊戲
- **錯誤記錄**：遊戲閃退、自行關閉或與伺服器斷線時，把原因寫進客戶端資料夾的 `Error.log`

### 系統選項的新欄位

需要 [`UI2.wz`](#選用的-wz-檔)，調整後立即生效，按「確定」後會記住，下次啟動與更新登入器後都會保留。

- **解析度**：800\*600、1024\*720、1280\*768、1600\*900、FHD、2K、4K。登入、商城與拍賣固定為 800\*600。2K 與 4K 的狀態列、視窗、提示框與增益圖示會放大 2 倍，地圖與角色維持原本大小
- **技能特效透明度**：自己與其他玩家分開調整，0% 為看不見
- **傷害數字**：分別顯示或隱藏自己與其他玩家的傷害，補血數字一律顯示

### 搭配 Frija-v113 伺服器的功能

這些功能需要伺服器配合，請使用最新版的 Frija-v113。

| 功能 | 伺服器要做的事 |
|---|---|
| 傷害上限，每一擊最高 999,999,999,999,999 | 在管理面板的「登入器功能」頁設定，或在 `Settings.ini` 設定 `tms.MaxDamage`，預設 199999，存檔後自動套用 |
| 二段跳：在空中再按一次跳躍鍵就使用二段跳，角色需要學會二段跳技能 | 在管理面板的「登入器功能」頁開關，或在 `Settings.ini` 設定 `tms.DoubleJump`，預設開啟 |
| 近戰不揮空：弓、弩、拳套、火槍貼著怪物時照樣射擊與施放技能，不會變成揮打 | 同上，`tms.NoMeleeSwing`，預設關閉 |
| 攻擊後立刻操作：攻擊或被撞擊後可以馬上換裝備、換頻道、進商城 | 同上，`tms.NoActionLock`，預設關閉 |
| 能力值只點主屬：自動配點把所有點數加到職業的主要屬性 | 同上，`tms.PrimaryStatOnly`，預設關閉 |
| 技能自由加點：一、二、三轉的技能點數沒有用完，也可以直接加後面轉職的技能 | 同上，`tms.NoSkillJobLimit`，預設關閉 |
| 點裝不分性別：角色可以穿另一個性別的點數裝備，商城也能購買、試穿與送禮。一般裝備仍有性別限制 | 同上，`tms.NoCashGenderLimit`，預設關閉 |
| 自動施放技能：技能視窗的增益與召喚技能會多一個「自動」按鈕，開啟後效果快消失時自動再施放，MP 與材料照常消耗。城鎮、騎乘、變身與坐下時會暫停。每個角色的選擇分開記住 | 同上，`tms.AutoSkill`，預設關閉。玩家的客戶端需要 [`UI2.wz`](#選用的-wz-檔) |
| 全職業跳打：所有職業都能在跳躍時使用普通攻擊和施放技能 | 同上，`tms.JumpAttack`，預設關閉 |
| 傷害字型，每個玩家可以不同，彼此都看得到 | GM 輸入 `!damageskin 編號` 更換自己的字型，`0` 為原本的樣子。編號列在 [`Libs/damageskins.txt`](https://github.com/FCL2025/Frija-v113/blob/master/Libs/damageskins.txt)。玩家的客戶端需要 [`Effect2.wz`](#選用的-wz-檔) |
| 新版的髮型與臉型，客戶端沒有圖檔的編號會改用同款的第一個顏色或預設外觀，不會閃退 | 圖檔放在 [`Character2.wz`](#選用的-wz-檔) |
| 道具附加技能：穿上指定的裝備，或把指定的道具放在背包、倉庫，就能使用某個技能，別的職業的技能也可以。技能會出現在技能視窗的「初心者」分頁，可以拖到快捷鍵 | 在管理面板的「道具效果」頁設定 |
| 強化合成的配方：製作視窗顯示伺服器修改、新增或停用的配方，不用更換 WZ | 在管理面板的「強化合成」頁設定。玩家重新開啟製作視窗後更新 |
| HP 與 MP 上限 999,999 | 不用設定 |
| 等級上限，最高 999 等 | 在管理面板的「遊戲設置」頁設定，或在 `Settings.ini` 設定 `tms.MaxLevel`，預設 200 |
| 攻擊力與防禦力不再限制在 1999，怪物也適用 | 不用設定。傷害仍受 `tms.MaxDamage` 限制，通常要一起調高 |
| 商城顯示所有商品，伺服器也能新增 `Commodity.img` 沒有的商品，數量不受封包大小限制 | 不用設定 |
| 準確分辨持續傷害與反射傷害是誰造成的 | 不用設定 |

GM 的設定方式請看 [Frija-v113 的說明](https://github.com/FCL2025/Frija-v113#設定-gm選用)。

> **注意**：攻擊力與防禦力的限制已經在登入器解除。舊版或其他伺服器可能把正常的傷害當成外掛而封鎖帳號。

## 選用的 WZ 檔

下面的檔案**沒有附在下載的壓縮檔內**，需要自行準備並放進客戶端資料夾。沒有它們也能正常遊玩，只是少了對應的功能。

| 檔案 | 用途 | 需要的內容 |
|---|---|---|
| `UI2.wz` | 系統選項的新欄位 | 背景圖 `UIWindowNew.img/SysOpt/backgrnd` |
| `UI2.wz` | 加寬能力值的詳細視窗，沒有時使用原本的大小 | 背景圖 `UIWindowNew.img/Stat/backgrnd2` |
| `UI2.wz` | 自動施放技能的按鈕，沒有時不能使用這個功能 | `UIWindowNew.img/Skill/BtAuto` 的 `normal`、`disabled`、`mouseOver`、`pressed`，可以再加 `disabledMouseOver` |
| `Effect2.wz` | 傷害字型 | 新版結構的 `DamageSkin.img/<編號>/effect/`，內含 `NoRed0`、`NoRed1`、`NoCri0`、`NoCri1`、`NoCustom` |
| `Character2.wz` | 新版的髮型與臉型 | `Hair/<編號>.img` 與 `Face/<編號>.img`，編號補滿 8 位數 |

WZ 檔的版本必須和客戶端相同，可以用 [HaRepacker](https://github.com/lastbattle/Harepacker-resurrected) 轉換。

## 更新

`Launcher.exe` 啟動時會檢查有沒有新版。選「更新並開始遊戲」就會自動下載並更換檔案，`Hook.ini` 的設定會保留，新版多出來的設定也會自動加上。

不想更新時選「這次先不更新」。勾選「不要再提醒這個版本」後，下一個版本才會再詢問。要完全關閉檢查，把 `Hook.ini` 的 `AutoUpdate` 改成 `false`。

### 手動更新

v1.0.2 以前的版本沒有自動更新，需要手動更新一次。自動更新失敗或使用 Windows 10 1803 以前的系統時也用這個方法。

1. 關閉遊戲。
2. 下載[最新版](https://github.com/FCL2025/Frija-TMSLauncher/releases/latest)，覆蓋 `Launcher.exe` 與 `Hook.dll`。
3. **保留自己的 `Hook.ini`**。新版多出來的設定沒有寫在裡面時會使用預設值，要更改再自己加上。

自己架設伺服器的話，請一起[更新 Frija-v113](https://github.com/FCL2025/Frija-v113#更新到最新版)。

## 常見問題

**出現找不到 `MSVCP140.dll` 或 `VCRUNTIME140.dll`**
電腦少了微軟的 Visual C++ 執行元件，請安裝 [Visual C++ Redistributable x86](https://aka.ms/vs/17/release/vc_redist.x86.exe)。
64 位元的 Windows 也要裝 x86 版。

**出現 `Please run in MapleStory directory`**
`Launcher.exe` 沒有和 `MapleStory.exe` 放在同一個資料夾。

**出現 `Can't find file Hook.dll` 或 `Unable to inject dll into target`**
`Hook.dll` 沒有放進去，或被防毒軟體隔離。登入器會把 `Hook.dll` 載入遊戲，因此可能被誤判。
請確認檔案是從這裡的 Releases 下載的，再把客戶端資料夾加入防毒軟體的排除清單。
`Windows error code` 是 `225` 時就是被防毒軟體擋下，`5` 是存取被拒，`2` 是找不到檔案。

**無法連到登入伺服器**
確認伺服器已經顯示「啟動完成」、`Hook.ini` 的 `ServerAddr` 正確，以及伺服器的防火牆有開放 TCP 8484。

**可以登入，但選頻道後斷線**
檢查伺服器 `Settings.ini` 的 `tms.IP`，以及防火牆是否開放頻道的埠（8586 起，每個頻道一個）。商城使用 8596。

**系統選項沒有解析度**
客戶端資料夾沒有 `UI2.wz`，見[選用的 WZ 檔](#選用的-wz-檔)。

**遊戲閃退或自行關閉**
[回報問題](https://github.com/FCL2025/Frija-TMSLauncher/issues)時，請附上客戶端資料夾的 `Error.log`，並說明當時在做什麼。

## 其他版本的客戶端

連線與移除檢查的部分沿用原專案，支援 v113～v194。上面的[功能](#功能)則只支援 v113。

| 項目 | 版本 |
|---|---|
| 移除 HackShield | v113～v183 |
| 移除 X3 | v184～v194 |
| 無法移除 BC | v160～v165 |
| 移除 `CWvsApp::Run` 的 CRC | v113～v182 |
| 移除 `CWvsContext::OnEnterField` 的 CRC | v183～v194 |

<details>
<summary>使用 IMG 或多個 WZ 檔</summary>

登入器會依照客戶端資料夾的內容自動選擇讀取方式，一般玩家不需要更改。

**IMG（v113～v194）**

1. 用 HaRepacker 把 `List.wz` 以外的所有 WZ 檔轉換到 `Data` 資料夾。
2. 把 [`MoveImg.bat`](MoveImg.bat) 放進 `Data` 資料夾並執行，它會整理資料夾名稱。
3. 把 `Base.wz` 移到客戶端資料夾以外的地方。

**多個 WZ 檔（v113～v158）**

1. 用 HaRepacker 開啟 `List.wz`，依照裡面的順序拆分其他 WZ 檔。
2. 檔名依序為 `Character.wz`、`Character2.wz` … `Character99.wz`。
3. 不需要在 `Base.wz` 加入對應的資料夾。

</details>

## 自行編譯

只有要修改程式時才需要。使用 Visual Studio 2022 以上，安裝「使用 C++ 的桌面開發」與 v143 工具組。

**Release**：選 `Release x86` 建置，檔案會輸出到 `Release\`。

**Debug**

1. 把 `Launcher/Launcher.cpp` 的 `GAME_DIR` 改成你的客戶端資料夾。
2. 把 `Launcher` 設為起始專案。
3. 以系統管理員身分執行 Visual Studio，選 `Debug x86` 再按 F5，就會用剛編譯好的 `Hook.dll` 啟動遊戲。
4. 除錯訊息可以用 [DebugView](https://learn.microsoft.com/en-us/sysinternals/downloads/debugview) 查看。

每次建置都會把新的設定加進 `GAME_DIR` 的 `Hook.ini`，已經設定的值會保留。

`Hook/Resources/Config.h` 還有一些編譯時決定的選項，例如連線金鑰、封包 XOR，以及各項功能的開關。
Frija-v113 不支援連線金鑰和封包 XOR，請維持預設。伺服器沒有告知傷害上限或傷害字型時，可以用
`MaxDamage` 與 `DamageSkinID` 指定。

## 致謝

- [zhyonc](https://github.com/zhyonc)：原專案 [TMSLauncher](https://github.com/zhyonc/TMSLauncher) 的作者
- [Riremito](https://github.com/Riremito)：[EmuClient](https://github.com/Riremito/EmuClient) 與 [Tools](https://github.com/Riremito/tools)
- [iw2d](https://github.com/iw2d)：[kinoko_client](https://github.com/iw2d/kinoko_client)
- [lastbattle](https://github.com/lastbattle)：[HaRepacker](https://github.com/lastbattle/Harepacker-resurrected)
