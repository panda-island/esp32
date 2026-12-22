# 借物所 iPhone App

## 安裝

從 [iPhone sideload IPA](https://github.com/panda-island/esp32/actions/workflows/iphone.yml) 可取得 GitHub 建置的示範版。連線專用版由本機在未簽名的 IPA 內加入 `PrivateConnection.plist`，包含 `read_token`。請保留該 IPA 供自己使用。使用側載工具簽名並安裝，系統需要 iOS 17.0 以上。

App 首頁是「借還操作」。「我的借用」顯示個人額度與應還時間。「我的紀錄」顯示最近同步紀錄中屬於綁定卡片的借還。只有舊的姓名而沒有卡片對應的紀錄會留在箱上的管理區。App 在前景每 15 秒更新庫存與個人借用，也可以下拉更新。

完成綁定且借還箱上線後，使用者可在首頁切換模式，再到實體借還箱刷卡。首頁會顯示開門提示、物品卡與關門倒數，以及箱門警報。綁定本回合使用者卡的手機可結束該次操作。管理員可連上 RFID-Lending 熱點，在瀏覽器開啟 [本機面板](http://192.168.4.1/)。連點「裝置已連線」五下可打開管理區。路由器斷網時，本機面板仍可操作。

## Python API

`server/rfid_api.py` 使用 Python 標準函式庫和獨立的 SQLite 檔案。vProxy 主程序從 `/home/container/main.py` 啟動時，請給借還箱獨立的程序和監聽位址。下方 `127.0.0.1:8765` 適合同一容器內的 HTTPS 反向代理。現有網站已在使用的公開服務埠應保留給原服務。

| 環境變數 | 值 |
|---|---|
| `RFID_DEVICE_ID` | 預設 `borrow-box-01` |
| `RFID_READ_TOKEN` | App 讀取金鑰 |
| `RFID_WRITE_TOKEN` | ESP32 寫入金鑰 |
| `RFID_BIND` | 預設 `127.0.0.1` |
| `RFID_PORT` | 預設 `8765` |
| `RFID_DB` | 預設是程式目錄下的 `rfid.sqlite3`，正式環境可設為持久化資料夾中的專用檔案 |

在部署環境設定兩組獨立的金鑰，可用 `python -c "import secrets; print(secrets.token_urlsafe(32))"` 分別產生。啟動命令為 `python server/rfid_api.py`。讓專用 HTTPS 網域轉發到該程序，確認 `GET /health` 回傳 `{"ok":true}`。讀寫使用 `/api/v1/devices/{id}/snapshot`。反代需保留 `Authorization` 並允許 GET、PUT。

## 免費 HTTPS API

這個專題也可用 [Cloudflare Workers 與 D1](https://developers.cloudflare.com/d1/platform/pricing/) 代管同一套 API。目前部署在 [借還箱 API](https://rfid-lending-api.mingray-chen0221.workers.dev/health)，使用獨立的 D1 資料庫。App 設定的網址填 `https://rfid-lending-api.mingray-chen0221.workers.dev`，裝置 ID 填 `borrow-box-01`，讀取金鑰從本機設定檔取得。讀取與寫入金鑰存於 Worker Secrets。

若要在另一個 Cloudflare 帳戶自行部署，先用 `wrangler d1 create rfid-lending` 建立資料庫，將 `server/cloudflare/wrangler.toml` 內的 `database_id` 換成新資料庫 ID。進入 `server/cloudflare` 後執行 `wrangler d1 migrations apply rfid-lending --remote` 和 `wrangler deploy`，再以 `wrangler secret put RFID_READ_TOKEN` 與 `wrangler secret put RFID_WRITE_TOKEN` 設定各自的金鑰。以新網址更新 App 和 ESP32 設定。

## 連接 ESP32 與 App

1. 複製 [CloudSecrets.example.h](CloudSecrets.example.h) 到 `arduino/RfidLending/CloudSecrets.h`。填入 HTTPS 的 snapshot 完整網址、裝置寫入金鑰，以及能驗證該伺服器憑證的根 CA PEM。使用 PlatformIO 時放在 `include/CloudSecrets.h`。這兩個位置都已列入 Git 忽略規則。
2. 用 Arduino IDE 開啟 `arduino/RfidLending/RfidLending.ino` 並燒錄。手機連 `RFID-Lending` 設定熱點，在 [借還箱設定頁](http://192.168.4.1) 選擇可上網的 2.4 GHz Wi-Fi。ESP32 初次上傳成功時，序列埠會印出 `CLOUD_SYNC: 204`。
3. 安裝借還箱專用 IPA，App 使用固定的 HTTPS 網址和裝置 ID，讀取金鑰放入 iPhone 鑰匙圈。
4. 在 App 點「我的帳號」→「綁定使用者卡」。畫面顯示可刷卡後，將已登錄的使用者卡靠近借還箱的 RC522。成功後可在「我的借用」查看剩餘額度與應還時間，在「我的帳號」取消綁定。
5. App 首次開啟會詢問通知權限。TestFlight 版綁定後會註冊遠端推播。借還箱需燒錄含借還事件識別碼的新版韌體，並完成雲端同步，才會送出借出與歸還通知。到期提醒會在到期前約一天推送。App 開啟或在背景時都可收到正式版的遠端通知。支援本機提醒的側載版則會在取得借用資料時排定到期提醒。

## 日後上傳 TestFlight

從 Xcode 開啟 `ios/JieWuSuo.xcodeproj`，使用共用 Scheme `JieWuSuo` 建立封存。在 Apple Developer 註冊 App 的 Bundle ID `tw.pandaisland.jiewusuo`（或在首次發佈前換成你的 ID），選擇自己的簽名隊伍，並在 App Store Connect 建立相同 ID 的 App，再用 Xcode Organizer 上傳已簽名的封存。日後每次上傳須遞增 build number。[Apple 上傳版本說明](https://developer.apple.com/help/app-store-connect/manage-builds/upload-builds/)
