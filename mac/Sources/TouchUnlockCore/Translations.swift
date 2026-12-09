// The app's texts in English and Japanese, by their Chinese original (see Localization.swift).
// tools/l10n.py check (run by tools/package-macos.sh) fails when a tr("…") in the sources has
// no entry here, or an entry is no longer used.

let translations: [String: (en: String, ja: String)] = [
    "这台 Mac 还没有录入指纹。touchUnlock 要用 Touch ID 确认每一次解锁，先去录一个指纹。": (
        "No fingerprint is enrolled on this Mac. touchUnlock confirms every unlock with Touch ID, so add a fingerprint first.",
        "この Mac には指紋が登録されていません。touchUnlock はロック解除のたびに Touch ID で確認するので、先に指紋を登録してください。"),
    "Touch ID 因为多次识别失败被锁住了。锁一下屏再用密码登录这台 Mac，就恢复了。": (
        "Touch ID is locked after too many failed attempts. Lock this Mac's screen and log in with your password to turn it back on.",
        "認証に何度も失敗したため Touch ID がロックされています。この Mac の画面をロックし、パスワードでログインし直すと元に戻ります。"),
    "这台 Mac 没有可用的 Touch ID，touchUnlock 在这里用不了。需要带 Touch ID 的 MacBook，或者接上带 Touch ID 的妙控键盘。": (
        "This Mac has no Touch ID it can use, so touchUnlock does not work here. It needs a MacBook with Touch ID, or a Magic Keyboard with Touch ID connected.",
        "この Mac には使える Touch ID がないため、touchUnlock は使えません。Touch ID 搭載の MacBook か、Touch ID 搭載 Magic Keyboard の接続が必要です。"),
    "未知原因": (
        "unknown reason",
        "原因不明"),
    "这台 Mac 没有 Secure Enclave（需要 Apple Silicon 或带 T2 芯片的 Mac）": (
        "This Mac has no Secure Enclave (it needs Apple silicon or a Mac with the T2 chip)",
        "この Mac には Secure Enclave がありません（Apple シリコンまたは T2 チップ搭載の Mac が必要です）"),
    "未知错误": (
        "unknown error",
        "不明なエラー"),
    "创建密钥访问控制失败：%@": (
        "Could not set up the key's access control: %@",
        "鍵のアクセス制御を作成できませんでした: %@"),
    "生成密钥失败：%@": (
        "Could not create the key: %@",
        "鍵を作成できませんでした: %@"),
    "Touch ID 签名失败：%@。指纹增删后密钥会作废：重新生成密钥，再重新配对": (
        "Signing with Touch ID failed: %@. The key stops working when fingerprints are added or removed: create a new key and pair again",
        "Touch ID での署名に失敗しました: %@。指紋を追加・削除すると鍵は無効になります。鍵を作り直して、もう一度ペアリングしてください"),
    "载入密钥失败：%@。密钥只能在生成它的 Mac 上使用：重新生成密钥，再重新配对": (
        "Could not load the key: %@. A key only works on the Mac that created it: create a new key and pair again",
        "鍵を読み込めませんでした: %@。鍵は作成した Mac でしか使えません。鍵を作り直して、もう一度ペアリングしてください"),
    "已取消": (
        "Cancelled",
        "キャンセルしました"),
    "协议错误：%@": (
        "Protocol error: %@",
        "プロトコルエラー: %@"),
    "Windows 当前没有锁屏 (not-locked)": (
        "Windows is not locked right now (not-locked)",
        "Windows は今ロックされていません (not-locked)"),
    "这台 Windows 还没有和这台 Mac 配对 (not-paired)：先配对": (
        "This PC is not paired with this Mac yet (not-paired): pair first",
        "この PC はまだこの Mac とペアリングされていません (not-paired)。先にペアリングしてください"),
    "Windows 端没有收到合法请求或等待超时 (bad-request)：Touch ID 需在 30 秒内完成": (
        "Windows got no valid request, or waited too long (bad-request): Touch ID must be done within 30 seconds",
        "Windows が正しい要求を受け取れなかったか、タイムアウトしました (bad-request)。Touch ID は 30 秒以内に済ませてください"),
    "密钥不匹配 (bad-signature)：在 Windows 的 touchUnlock 里点「删除配对」，再重新配对": (
        "The key does not match (bad-signature): in touchUnlock on Windows click Delete pairing (删除配对), then pair again",
        "鍵が一致しません (bad-signature)。Windows の touchUnlock で「删除配对」（ペアリングを削除）を押してから、もう一度ペアリングしてください"),
    "Windows 上还没有保存密码 (no-credential)：在 Windows 的 touchUnlock 里填好密码，点「验证并保存」": (
        "No password is saved on Windows yet (no-credential): in touchUnlock on Windows enter the password and click Verify and save (验证并保存)",
        "Windows にパスワードが保存されていません (no-credential)。Windows の touchUnlock でパスワードを入力し、「验证并保存」（確認して保存）を押してください"),
    "在 Windows 上被拒绝了 (pair-rejected)": (
        "Pairing was refused on Windows (pair-rejected)",
        "Windows 側で拒否されました (pair-rejected)"),
    "Windows 上 60 秒内没有人点「确定」(pair-timeout)": (
        "Nobody clicked OK on Windows within 60 seconds (pair-timeout)",
        "Windows 側で 60 秒以内に「OK」が押されませんでした (pair-timeout)"),
    "Windows 要有人登录并且没锁屏才能配对 (pair-unavailable)": (
        "Someone must be logged in on Windows, with the screen unlocked, to pair (pair-unavailable)",
        "ペアリングするには、Windows にログインしていて画面がロックされていない必要があります (pair-unavailable)"),
    "Windows 上点了确定，但没有保存成功 (pair-failed)：看 Windows 上的日志": (
        "OK was clicked on Windows, but the key was not saved (pair-failed): see the log on Windows",
        "Windows 側で「OK」は押されましたが、保存できませんでした (pair-failed)。Windows のログを確認してください"),
    "Windows 端返回未知错误：%@": (
        "Windows answered with an unknown error: %@",
        "Windows から不明なエラーが返されました: %@"),
    "地址格式不对：%@": (
        "Not a valid address: %@",
        "アドレスの形式が正しくありません: %@"),
    "端口不对：%@（应为 1–65535）": (
        "Not a valid port: %@ (it must be 1–65535)",
        "ポートが正しくありません: %@（1〜65535 の範囲）"),
    "端口不对：%@": (
        "Not a valid port: %@",
        "ポートが正しくありません: %@"),
    "连接超时（%@ 秒）：检查地址、网络，以及 Windows 上的 touchUnlock 服务是否在运行": (
        "No connection after %@ seconds: check the address, the network, and that the touchUnlock service is running on Windows",
        "接続がタイムアウトしました（%@ 秒）。アドレスとネットワーク、Windows の touchUnlock サービスが動いているかを確認してください"),
    "连接失败：%@。检查地址，以及 Windows 上的 touchUnlock 服务是否在运行": (
        "Could not connect: %@. Check the address, and that the touchUnlock service is running on Windows",
        "接続できませんでした: %@。アドレスと、Windows の touchUnlock サービスが動いているかを確認してください"),
    "发送超时": (
        "Sending timed out",
        "送信がタイムアウトしました"),
    "发送失败：%@": (
        "Sending failed: %@",
        "送信に失敗しました: %@"),
    "收到非 ASCII 内容": (
        "received text that is not ASCII",
        "ASCII 以外の内容を受信しました"),
    "对方发来的行太长": (
        "the other side sent a line that is too long",
        "相手から送られた行が長すぎます"),
    "等待 Windows 回复超时（%@ 秒）": (
        "Windows did not answer within %@ seconds",
        "Windows からの応答がタイムアウトしました（%@ 秒）"),
    "连接被断开：%@": (
        "The connection was closed: %@",
        "接続が切断されました: %@"),
    "连接被断开": (
        "The connection was closed",
        "接続が切断されました"),
    "这台 Windows 已经配对过了。如果配的就是这台 Mac，点「只保存地址」；要换成这台 Mac，先在 Windows 的 touchUnlock 里点「删除配对」": (
        "This PC is already paired. If it is paired with this Mac, click Save address only; to pair it with this Mac instead, first click Delete pairing (删除配对) in touchUnlock on Windows",
        "この PC はすでにペアリング済みです。相手がこの Mac なら「アドレスだけ保存」を押してください。この Mac に切り替えるには、先に Windows の touchUnlock で「删除配对」（ペアリングを削除）を押してください"),
    "这台 Windows 没有接受配对请求：它已经配对过了，或者上面的 touchUnlock 还是不支持网络配对的旧版本。已经用命令配过这台 Mac 的话，点「只保存地址」": (
        "This PC did not take the pairing request: it is already paired, or its touchUnlock is an old version without pairing over the network. If it was paired with this Mac by command, click Save address only",
        "この PC はペアリング要求を受け付けませんでした。すでにペアリング済みか、PC 側の touchUnlock がネットワーク経由のペアリングに対応していない古いバージョンです。コマンドでこの Mac とペアリング済みなら「アドレスだけ保存」を押してください"),
    "对方不是 touchUnlock 服务（收到 %@）": (
        "the other side is not a touchUnlock service (it sent %@)",
        "相手は touchUnlock サービスではありません（受信: %@）"),
    "Windows 没有回答配对请求。Windows 上的 touchUnlock 可能是不支持网络配对的旧版本": (
        "Windows did not answer the pairing request. Its touchUnlock may be an old version without pairing over the network",
        "Windows がペアリング要求に応答しませんでした。Windows 側の touchUnlock が、ネットワーク経由のペアリングに対応していない古いバージョンの可能性があります"),
    "收到 %@": (
        "received %@",
        "受信: %@"),
    "还没有密钥：先运行 touchunlock keygen": (
        "There is no key yet: run touchunlock keygen first",
        "鍵がまだありません。先に touchunlock keygen を実行してください"),
    "没有指定 Windows 地址：运行 touchunlock set-host <host>[:port]，或者 touchunlock unlock <host>[:port]": (
        "No Windows address given: run touchunlock set-host <host>[:port], or touchunlock unlock <host>[:port]",
        "Windows のアドレスが指定されていません。touchunlock set-host <host>[:port] または touchunlock unlock <host>[:port] を実行してください"),
    "写入 %@ 失败：%@": (
        "Could not write %@: %@",
        "%@ に書き込めませんでした: %@"),
    "nonce 不是 32 字节": (
        "the nonce is not 32 bytes",
        "nonce が 32 バイトではありません"),
    "连不上 GitHub": (
        "Cannot reach GitHub",
        "GitHub に接続できません"),
    "看不懂 GitHub 的回复": (
        "GitHub's answer cannot be read",
        "GitHub からの応答を読み取れません"),
    "GitHub 没有给出 %@ 的 SHA-256": (
        "GitHub gives no SHA-256 for %@",
        "GitHub に %@ の SHA-256 がありません"),
    "这不是正式发布的版本（没有开发者签名），不能自己升级：从 GitHub 下载 dmg 重新安装": (
        "This is not a released version (it has no developer signature) and cannot update itself: download the dmg from GitHub and install it again",
        "これは正式リリース版ではないため（開発者署名なし）、自動ではアップデートできません。GitHub から dmg をダウンロードして入れ直してください"),
    "下载失败": (
        "The download failed",
        "ダウンロードに失敗しました"),
    "下载的文件损坏（SHA-256 是 %@，GitHub 给的是 %@）": (
        "The download is damaged (SHA-256 %@, GitHub says %@)",
        "ダウンロードしたファイルが壊れています（SHA-256 は %@、GitHub の値は %@）"),
    "dmg 里没有 %@": (
        "The dmg has no %@",
        "dmg の中に %@ がありません"),
    "解开升级包失败：%@": (
        "Could not open the update: %@",
        "アップデートを展開できませんでした: %@"),
    "升级包没有开发者签名": (
        "The update has no developer signature",
        "アップデートに開発者署名がありません"),
    "升级包的签名团队（%@）和当前程序（%@）不一样，没有安装": (
        "The update is signed by another team (%@) than this program (%@): not installed",
        "アップデートの署名チーム（%@）がこのプログラム（%@）と違うため、インストールしませんでした"),
    "动不了 %@（没有写权限？）。把 dmg 里的新版本拖进「应用程序」也可以": (
        "Cannot move %@ (no write access?). You can also drag the new version from the dmg into Applications",
        "%@ を動かせません（書き込み権限がない？）。dmg の新しいバージョンを「アプリケーション」にドラッグしても構いません"),
    "写不了 %@：%@": (
        "Cannot write %@: %@",
        "%@ に書き込めません: %@"),
    "找不到当前程序的位置": (
        "Cannot tell where this program is",
        "このプログラムの場所がわかりません"),
    "这个程序不是从 touchUnlock.app 里运行的，不能自己升级": (
        "This program does not run from touchUnlock.app and cannot update itself",
        "このプログラムは touchUnlock.app から実行されていないため、自動ではアップデートできません"),
    "%@ 失败：%@": (
        "%@ failed: %@",
        "%@ に失敗しました: %@"),
    "%@：地址不对": (
        "%@: not a valid address",
        "%@: アドレスが正しくありません"),
    "%@：超时": (
        "%@: timed out",
        "%@: タイムアウト"),
    "检查更新…": (
        "Check for Updates…",
        "アップデートを確認…"),
    "解锁 Windows": (
        "Unlock Windows",
        "Windows のロックを解除"),
    "打开 touchUnlock": (
        "Open touchUnlock",
        "touchUnlock を開く"),
    "退出": (
        "Quit",
        "終了"),
    "重新生成密钥？": (
        "Create a new key?",
        "鍵を作り直しますか？"),
    "重新生成": (
        "Create New Key",
        "作り直す"),
    "旧密钥马上作废。要先在已配对的 Windows 的 touchUnlock 里点「删除配对」，再重新配对。": (
        "The old key stops working at once. On the paired PC, click Delete pairing (删除配对) in touchUnlock first, then pair again.",
        "古い鍵はすぐに使えなくなります。ペアリング済みの PC の touchUnlock で「删除配对」（ペアリングを削除）を押してから、もう一度ペアリングしてください。"),
    "换一台 Windows？": (
        "Use another PC?",
        "別の PC に切り替えますか？"),
    "忘掉这台": (
        "Forget This PC",
        "この PC の登録を消す"),
    "这台 Mac 会忘掉现在这台 Windows。那台 Windows 上还留着这台 Mac 的密钥，要重新配对它，得先在它的 touchUnlock 里点「删除配对」。": (
        "This Mac forgets the current PC. That PC still holds this Mac's key: to pair with it again, first click Delete pairing (删除配对) in its touchUnlock.",
        "この Mac は現在の PC の登録を消します。その PC にはこの Mac の鍵が残るので、もう一度ペアリングするには、先に PC 側の touchUnlock で「删除配对」（ペアリングを削除）を押してください。"),
    "打开 Touch ID 设置…": (
        "Open Touch ID Settings…",
        "Touch ID の設定を開く…"),
    "换一台…": (
        "Use Another…",
        "切り替え…"),
    "用 Touch ID 解锁": (
        "Unlock with Touch ID",
        "Touch ID でロック解除"),
    "选择要解锁的 Windows": (
        "Choose the PC to unlock",
        "ロック解除する PC を選択"),
    "重新查找": (
        "Search Again",
        "再検索"),
    "正在查找同一网络里还没有配对的 Windows…": (
        "Looking for PCs on this network that are not paired yet…",
        "同じネットワークで、まだペアリングされていない PC を探しています…"),
    "没有找到。Windows 上要装好 touchUnlock、有人登录并且没锁屏，和这台 Mac 在同一个网络里。第一次查找时 macOS 会问是否允许访问本地网络，要点允许。": (
        "None found. The PC needs touchUnlock installed, someone logged in with the screen unlocked, and to be on the same network as this Mac. On the first search macOS asks whether to allow access to the local network: allow it.",
        "見つかりません。PC に touchUnlock がインストールされ、ログイン済みで画面がロックされておらず、この Mac と同じネットワークにある必要があります。初回の検索時に macOS がローカルネットワークへのアクセス許可を求めるので、許可してください。"),
    "配对": (
        "Pair",
        "ペアリング"),
    "点「配对」后，到那台 Windows 上核对配对码并点「确定」。": (
        "After clicking Pair, check the pairing code on that PC and click OK there.",
        "「ペアリング」を押したら、PC 側でペアリングコードを確認して「OK」を押してください。"),
    "找不到？手动填地址": (
        "Not listed? Enter the address",
        "見つからない場合はアドレスを入力"),
    "例如 192.168.1.20 或 my-pc.local": (
        "e.g. 192.168.1.20 or my-pc.local",
        "例: 192.168.1.20 または my-pc.local"),
    "或者在 Windows 管理员终端用命令配对，然后点「只保存地址」：": (
        "Or pair by command in an administrator terminal on Windows, then click Save address only:",
        "または Windows の管理者ターミナルでコマンドを使ってペアリングし、「アドレスだけ保存」を押します:"),
    "拷贝配对命令": (
        "Copy Pairing Command",
        "ペアリングコマンドをコピー"),
    "只保存地址": (
        "Save Address Only",
        "アドレスだけ保存"),
    "Windows 锁屏时点这个按钮，或者按 %@。": (
        "Click this button while Windows is locked, or press %@.",
        "Windows がロックされているときにこのボタンを押すか、%@ を押します。"),
    "Windows 锁屏时点这个按钮。": (
        "Click this button while Windows is locked.",
        "Windows がロックされているときにこのボタンを押します。"),
    "在任何地方按 %@ 解锁": (
        "Unlock with %@ from anywhere",
        "どこからでも %@ でロック解除"),
    "%@ 被别的程序占用了。": (
        "%@ is taken by another program.",
        "%@ はほかのアプリに使われています。"),
    "Windows 锁屏界面有人按键时，自动弹出 Touch ID": (
        "Ask for Touch ID by itself when a key is pressed at the PC's lock screen",
        "PC のロック画面でキーが押されたら、自動で Touch ID を表示"),
    "登录时打开（留在菜单栏）": (
        "Open at login (stays in the menu bar)",
        "ログイン時に開く（メニューバーに常駐）"),
    "重新生成密钥…": (
        "Create New Key…",
        "鍵を作り直す…"),
    "版本 %@": (
        "Version %@",
        "バージョン %@"),
    "正在检查更新…": (
        "Checking for updates…",
        "アップデートを確認中…"),
    "已经是最新版": (
        "touchUnlock is up to date",
        "最新バージョンです"),
    "有新版本": (
        "A new version is available",
        "新しいバージョンがあります"),
    "正在升级…": (
        "Updating…",
        "アップデート中…"),
    "升级好了": (
        "Updated",
        "アップデートしました"),
    "没有成功": (
        "That did not work",
        "うまくいきませんでした"),
    "新版本 %@": (
        "New: %@",
        "新しいバージョン: %@"),
    "现在是 %@": (
        "Now: %@",
        "現在: %@"),
    "下载并检查签名…": (
        "Downloading and checking the signature…",
        "ダウンロードして署名を確認中…"),
    "%@ 已经装好，重新打开后生效。": (
        "%@ is installed and runs after touchUnlock is reopened.",
        "%@ をインストールしました。開き直すと有効になります。"),
    "好": (
        "OK",
        "OK"),
    "以后再说": (
        "Later",
        "あとで"),
    "升级": (
        "Update",
        "アップデート"),
    "重新打开": (
        "Reopen",
        "開き直す"),
    "密钥换好了。先在 Windows 的 touchUnlock 里点「删除配对」，再重新配对": (
        "The new key is ready. Click Delete pairing (删除配对) in touchUnlock on Windows first, then pair again",
        "鍵を作り直しました。先に Windows の touchUnlock で「删除配对」（ペアリングを削除）を押してから、もう一度ペアリングしてください"),
    "正在连接 %@…": (
        "Connecting to %@…",
        "%@ に接続中…"),
    "请在 %@ 上点「确定」。配对码 %@": (
        "Click OK on %@. Pairing code %@",
        "%@ で「OK」を押してください。ペアリングコード %@"),
    "配对好了。%@ 锁屏后就可以用 Touch ID 解锁": (
        "Paired. Once %@ is locked, Touch ID unlocks it",
        "ペアリングしました。%@ がロックされたら Touch ID で解除できます"),
    "已拷贝": (
        "Copied",
        "コピーしました"),
    "还没有配对：先打开 touchUnlock 选一台 Windows 配对": (
        "Not paired yet: open touchUnlock and pair with a PC first",
        "まだペアリングされていません。先に touchUnlock を開いて PC とペアリングしてください"),
    "请按 Touch ID": (
        "Touch ID, please",
        "Touch ID に触れてください"),
    "解锁 %@": (
        "unlock %@",
        "%@ のロックを解除"),
    "Windows 那边结束了这次解锁": (
        "Windows ended this unlock",
        "Windows 側でこのロック解除が打ち切られました"),
    "已解锁": (
        "Unlocked",
        "ロックを解除しました"),
    "设置登录时打开失败：%@": (
        "Could not change Open at login: %@",
        "「ログイン時に開く」を変更できませんでした: %@"),
    "没能重新打开：%@。请手动退出再打开": (
        "Could not reopen: %@. Quit touchUnlock and open it again",
        "開き直せませんでした: %@。手動で終了してから開いてください"),
    "生成密钥，输出公钥": (
        "create the key and print the public key",
        "鍵を作成し、公開鍵を表示"),
    "输出已保存密钥的公钥": (
        "print the saved key's public key",
        "保存済みの鍵の公開鍵を表示"),
    "保存默认 Windows 地址（默认端口 %@）": (
        "save the default Windows address (default port %@)",
        "既定の Windows アドレスを保存（既定のポート %@）"),
    "列出同一网络里还没有配对的 Windows": (
        "list the PCs on this network that are not paired yet",
        "同じネットワークの未ペアリングの PC を一覧表示"),
    "生成密钥（没有的话）并发给 Windows，在那边点「确定」": (
        "send the key (created if there is none) to Windows; click OK there",
        "鍵を（なければ作成して）Windows に送信。PC 側で「OK」を押す"),
    "用 Touch ID 解锁 Windows": (
        "unlock Windows with Touch ID",
        "Touch ID で Windows のロックを解除"),
    "升级到最新版（--check 只检查；--pre 连测试版也算）": (
        "update to the newest version (--check only checks; --pre includes test versions)",
        "最新バージョンにアップデート（--check は確認のみ、--pre はテスト版も対象）"),
    "输出版本": (
        "print the version",
        "バージョンを表示"),
    "不带参数：打开 touchUnlock 的窗口。命令行用法：": (
        "Without arguments: opens touchUnlock's window. On the command line:",
        "引数なし: touchUnlock のウインドウを開きます。コマンドラインでの使い方:"),
    "已经有密钥了。要换新密钥用 touchunlock keygen --force（之后要在 Windows 上删除配对，再重新配对）": (
        "There is a key already. For a new one use touchunlock keygen --force (then delete the pairing on Windows and pair again)",
        "鍵はすでにあります。作り直すには touchunlock keygen --force を使います（その後 Windows 側でペアリングを削除し、もう一度ペアリングしてください）"),
    "公钥：%@": (
        "Public key: %@",
        "公開鍵: %@"),
    "下一步：在 Windows 管理员终端运行": (
        "Next: in an administrator terminal on Windows, run",
        "次に、Windows の管理者ターミナルで実行:"),
    "默认地址已保存：%@": (
        "Default address saved: %@",
        "既定のアドレスを保存しました: %@"),
    "没有找到还没配对的 Windows（要装好 touchUnlock、有人登录并且没锁屏、在同一个网络里）": (
        "No unpaired PC found (it needs touchUnlock installed, someone logged in with the screen unlocked, and the same network)",
        "未ペアリングの PC が見つかりません（touchUnlock がインストール済みで、ログイン中かつ画面ロックなし、同じネットワーク上にある必要があります）"),
    "请在 Windows 上点「确定」。配对码 %@": (
        "Click OK on Windows. Pairing code %@",
        "Windows 側で「OK」を押してください。ペアリングコード %@"),
    "配对好了": (
        "Paired",
        "ペアリングしました"),
    "已经是最新版（%@）": (
        "Up to date (%@)",
        "最新バージョンです（%@）"),
    "有新版本：%@（现在是 %@）": (
        "New version: %@ (now %@)",
        "新しいバージョン: %@（現在 %@）"),
    "运行 touchunlock update 升级": (
        "Run touchunlock update to install it",
        "touchunlock update を実行するとアップデートします"),
    "正在下载并检查……": (
        "Downloading and checking…",
        "ダウンロードして確認中…"),
    "已升级到 %@": (
        "Updated to %@",
        "%@ にアップデートしました"),
    "出错：%@": (
        "Error: %@",
        "エラー: %@"),
]
