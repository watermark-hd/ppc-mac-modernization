# libsmb2 on iBook G4 (Tiger 10.4.11) — ビルド記録

## 結果

**成功。** iBook G4 (PowerPC, Mac OS X 10.4.11) から、母艦 Mac(現代の macOS, SMB3対応)
の共有フォルダに `smb2-ls` で接続し、日本語ファイル名を含むディレクトリ一覧を取得できた。
`?vers=3` を明示指定しても成功しており、SMB3 での接続を確認済み。

これは CLAUDE.md に記載の通り、世界的にもまだ実証例が少ない「PPC Mac 向け SMB3 クライアント」
の動作実績にあたる。

## 再現手順

### 1. 母艦でソース取得・configure生成

```bash
git clone --depth 1 https://github.com/sahlberg/libsmb2.git
cd libsmb2
git apply /path/to/libsmb2_tiger_ppc.patch                  # 本ディレクトリのパッチを適用
git apply /path/to/libsmb2-ppc-sessionid-endian-fix.patch    # 同上、SMB3暗号化を使うなら必須
LIBTOOLIZE=glibtoolize ./bootstrap            # 母艦(Homebrew)にautomake/libtoolが必要
```

`libsmb2_tiger_ppc.patch`の内容: `configure.ac` に `CommonCrypto/CommonCrypto.h` の有無チェックを追加し、
`lib/aes.c` / `lib/aes_apple.c` の `#ifdef __APPLE__` 判定を
`#if defined(__APPLE__) && defined(HAVE_COMMONCRYPTO_COMMONCRYPTO_H)` に変更。
Tiger の SDK には CommonCrypto フレームワークが無いため、素の `#ifdef __APPLE__` だけでは
誤ってCommonCrypto版のAES実装を選んでしまいビルドが失敗する。

`libsmb2-ppc-sessionid-endian-fix.patch`の内容: **ビッグエンディアン環境でSMB3暗号化
(`smb2_set_seal`)を使うと接続が必ず失敗する、libsmb2側のバグの修正。** 詳細・経緯は
本READMEの「SMB3暗号化の必須化オプション」の節、および
[upstream Issue #477](https://github.com/sahlberg/libsmb2/issues/477)を参照。
SMB3暗号化機能を使わない(接続画面のチェックボックスを入れない)なら無くても動くが、
将来公式の修正版がリリースされるまでは当てておくことを推奨。

### 2. iBookに転送してビルド

```bash
rsync -a --exclude='.git' ./ ibook:~/libsmb2/
ssh ibook 'cd ~/libsmb2 && find . -exec touch {} \;'   # rsyncの日時ズレ対策
ssh ibook 'cd ~/libsmb2 && ./configure --disable-werror --without-libkrb5 && make'
```

- `--disable-werror`: 古い gcc 4.0.0 が `-Wshadow` を今の gcc より広範囲に警告するため、
  `-Werror` のままだと大量の shadowed declaration warning がエラー扱いになりビルドが止まる。
  実害のあるバグではないので無効化。
- `--without-libkrb5`: Tiger には Apple の `GSS.framework`(`GSS/GSS.h`)や `krb5/krb5.h` が
  無く、Kerberos対応を有効にするとヘッダ不足でビルドが止まる。内蔵の NTLMSSP 認証を使う
  設定にすることで回避。個人のNAS接続用途ならNTLMSSPで十分。

### 3. 動作確認(認証情報の渡し方)

`smb2-ls`/`smb2-cp` はURLにパスワードを含められない。`NTLM_USER_FILE` 環境変数で
`ドメイン:ユーザー名:パスワード` 形式のファイルを指定する(ドメイン欄は空でワイルドカード)。

```bash
export DYLD_LIBRARY_PATH=~/libsmb2/lib/.libs   # make installしていない場合
export NTLM_USER_FILE=~/.smb2_ntlm
~/libsmb2/utils/.libs/smb2-ls "smb://ユーザー名@サーバーIP/共有名?vers=3"
```

パスワードファイルはテスト後に必ず削除すること。

## C案 第1段: AquaLink.app ✅ 完了

`AquaLink/` にソース一式。libsmb2 を静的リンクした自己完結の Cocoa アプリ(nib不要、
プログラムでUI構築)。iBook 実機で以下すべて動作確認済み:

- smb3:// URL + パスワードでの接続(NTLMSSP認証)
- ディレクトリ一覧表示(日本語ファイル名を含め文字化けなし)
- ダブルクリックでの移動、「上へ」での親ディレクトリ移動
- **ドラッグ&ドロップでのダウンロード**(AquaLink → Finder。ファイルプロミス方式)
- **ドラッグ&ドロップでのアップロード**(Finder → AquaLink)

### ビルド方法

```bash
rsync -a AquaLink/ ibook:~/developer/AquaLink/
ssh ibook 'cd ~/developer/AquaLink && make'
open ~/developer/AquaLink/AquaLink.app   # または実機でダブルクリック
```

`libsmb2.a`(静的ライブラリ)を直接リンクしているため、`make install` は不要。
`$HOME/developer/libsmb2` にビルド済みの libsmb2 ソースツリーがある前提
(iBook側の開発系フォルダは `~/developer/` 配下にまとめてある。旧パス`~/libsmb2`/`~/AquaLink`
参照は移行済み)。

**PPCPorts経由でlibsmb2を入れている場合(この前提が無い場合)**: `git clone`して
そのまま`make`すると、`AppDelegate.h:3: error: smb2/smb2.h: No such file`のように
ヘッダーが見つからず失敗する(実際にMacRumorsで報告された不具合)。`LIBSMB2_DIR`に
PPCPortsのインストール先を渡せばよい。

```bash
sudo port install libsmb2
make LIBSMB2_DIR=/opt/local   # PPCPortsのインストール先(通常このパス)
```

`LIBSMB2_DIR`を1つ指定するだけで、静的ライブラリ(`.a`)・動的ライブラリ(`.dylib`)の
どちらがインストールされていても自動で見つける(Makefile側で対応済み)。

### ハマった点

- **日本語文字化け**: 古い gcc(4.0.0)の Objective-C コンパイラが `@"日本語"` 形式の
  文字列リテラルを正しく解釈しないことがある。`[NSString stringWithUTF8String:"日本語"]`
  （Cの生バイト列からUTF-8として明示デコード）に置き換えて解決。`AppDelegate.m` 冒頭の
  `UTF8(cstr)` マクロ参照。
- **ドラッグ&ドロップのダウンロードが無反応**: `NSPasteboard` 汎用の
  `-namesOfPromisedFilesDroppedAtDestination:` ではなく、`NSTableView` 専用の
  `-tableView:namesOfPromisedFilesDroppedAtDestination:forDraggedRowsWithIndexes:`
  を実装する必要があった(`NSTableView.h` に明記されている、Tiger時代からのAPI)。
- **`errno:9`ソケットエラー**: パスワード未入力(空パスワード=ゲスト接続扱い)で発生。
  macOSのファイル共有はデフォルトでゲスト接続を許可しないため、正しいパスワードが必須。

### 使い勝手の改善(依頼者フィードバックにより追加)

- **接続履歴**: `NSComboBox` にURL欄を変更。入力もでき、ドロップダウンから過去の接続先
  (最大10件、`NSUserDefaults` に保存。パスワードは保存しない)も選べる。
  当初 `NSPopUpButton`(プルダウンメニュー)で実装したが、小さいボタン幅のせいか
  項目の文字が読み取れない不具合が発生したため、Safariのアドレスバーに近い
  `NSComboBox` に置き換えて解決。データソースAPIは `numberOfItemsInComboBox:` /
  `comboBox:objectValueForItemAtIndex:`(いずれも `int` 版。Tigerは`NSInteger`以前)。
- **パスワード欄のプレースホルダー**: 何を入力する欄か分かりにくいとの指摘を受け、
  `[[passwordField cell] setPlaceholderString:...]` で薄く「パスワード」と表示するようにした。
  `NSTextFieldCell` の `setPlaceholderString:` は Tiger の時点で既に存在する。

## C案 第2段: WebDAVループバックでFinderマウント ✅ 完了

`WebDAVServer.h/.m` に実装。AquaLink 内蔵の極小 HTTP/WebDAV サーバー(生の BSD ソケット、
OPTIONS/PROPFIND/GET/HEAD/PUT/DELETE/MKCOL/LOCK/UNLOCK に対応)を 127.0.0.1 の適当なポートで
立ち上げ、`mount_webdav` でそこに接続することで Finder に通常のボリュームとして表示させる。

※ 現在は`mount_webdav`を直接実行せず、`FSMountServerVolumeSync`でマウントしている。
取り外し・終了時の後始末とあわせて、末尾の「v0.5.24→次版」の節を参照。

iBook 実機で確認済み:
- 「Finderに接続」ボタンで `/Volumes/<共有名>` にマウントされ、**デスクトップにアイコンが出る**
- Finder 上で直接ドラッグ&ドロップでコピーできる(AquaLink を介さない、普通のボリュームとして機能)
- 「取り外す」で正常にアンマウントできる

これで CLAUDE.md タスク2の当初ゴール(「NASをiBookのFinderにアイコンとしてマウントし、
ドラッグ&ドロップとコピー&ペーストで操作できる」)を完全に達成。自己完結(別筐体不要)。

### ハマった点(第2段)

- **`-fobjc-exceptions` が必要**: `@try`/`@catch` を使うと、このバージョンの gcc では
  明示的に `-fobjc-exceptions` を CFLAGS に追加しないと警告が出て正しくコンパイルされない。
- **`NSData -rangeOfData:options:range:` が使えない**: Snow Leopard(10.6)以降のAPIなので
  Tiger では自前のバイト列検索関数(`FindBytes`)が必要だった。HTTPリクエストのヘッダ終端
  (`\r\n\r\n`)検出に使用。
- **[重大] 取り外し失敗時にサーバーを止めてOSと状態不整合を起こした**:
  「取り外す」ボタンで `diskutil unmount` の成否を確認せずに WebDAV サーバーを停止していたら、
  取り外しが実際には失敗(またはハング)していたケースで「OSはマウント中と思っているのに
  応答するサーバーが無い」壊れたマウントが発生。結果、iBook の `/Volumes` へのアクセス全体が
  ハングする実害が出た。**復旧には `umount -f` も効かず、該当ポートに何かHTTP応答を返す
  プロセスを一時的に立てて初めて詰まりが解消した**(kernel側が保留中の応答を待ち続けていたと
  推測)。教訓: OSレベルの状態を変更するコマンドは、成否を確認してから次の後始末をすること。
  修正後は `diskutil unmount` ではなく `umount`(失敗時は `-f` で再試行)を使い、
  成功を確認できた場合のみサーバーを停止するようにした。
- **デスクトップにアイコンが出ない**: マウント自体は成功していても、Finder環境設定の
  「一般」→「デスクトップに表示する項目」→「接続中のサーバ」がオフだと見た目に現れない。
  `/Volumes` を直接開けば確認できる。今回はこの設定が過去にコマンドでオフにされていたのが原因だった。
- **[MacRumorsで報告された不具合・未解決/既知の制限として決着] 一部環境で `umount` が
  権限不足で失敗する**:
  非公式パッチ当ての10.6.8(Snow Leopard) PPCイメージ利用者から、「取り外す」が常に
  失敗するという報告(2026-08-22)。実機で `umount` (sudo無し)を手動実行してもらったところ
  `Operation not permitted` で失敗し、`sudo umount` なら成功することを確認。原因は
  `mount_webdav` がsetuid rootで動作するため、マウント自体がroot所有として扱われ、
  一般ユーザー権限では取り外せなくなっていたこと(この環境は別途 `mount_webdav` 自身の
  setuidビットが失われる不具合も抱えていた個体だった。両者は別の症状)。

  対策として、通常の`umount`→`umount -f`が両方失敗した場合の最終手段を2種類試した。
  1つ目は`NSAppleScript`の`do shell script ... with administrator privileges`(`runPrivilegedUnmount:`)。
  これでもまだ`Operation not permitted`が再現。2つ目として、AppleScriptを経由しない
  より低レベルな`AuthorizationExecuteWithPrivileges`(Security.framework)に切り替えたが、
  **これでも症状は変わらず**。

  `umount(2)`は本物のroot権限であれば無条件で成功するはずのシステムコールであり、
  2種類の異なるAPI(どちらも最終的にはSecurityAgent/認証データベースを経由する)が
  両方とも同じ失敗をすることから、**このパッチ当てイメージのGUI認証まわりの仕組み自体が
  壊れていて、アプリ側の実装をどう変えても直せない可能性が高い**と判断した。
  一方でターミナルの`sudo`(GUI認証を経由しない別系統の仕組み)は一貫して成功している。

  代替案として、FUSE(ユーザー権限のままマウント・取り外しができ、この種の問題が
  原理的に起きない)も検討したが、**後継プロジェクト(OSXFUSE→現macFUSE、2010年以降)は
  Tigerを切り捨てている**ため見送った(PowerPC対応自体も2011年頃には打ち切られている)。

  [訂正・2026-08-26] 上記は不正確だった。**Google製の初代MacFUSE(2008年頃、
  バージョン1.7.0)には実はTiger(10.4)専用ビルドが存在する**(`exFAT for Tiger
  (PowerPC)`プロジェクトで実際に動作実績あり: https://github.com/watermark-hd/exfat-tiger-ppc )。
  ただし公式配布は2012年に停止しており、Wayback Machine経由でしか入手できない
  野良ビルドである点は変わらず、この判断(AquaLinkでは見送り)自体は維持する。

  **最終結論: この特定の(非公式パッチ当て)環境については既知の制限として受け入れる。**
  GUI経由の「取り外す」が失敗した場合は、ターミナルで`sudo umount -f /Volumes/共有名`を
  手動実行するのが確実な回避策。Tiger/Leopard/未改造のSnow Leopardなど、通常の環境では
  この問題は起きていない(これまでの実機検証・報告いずれも通常環境では成功している)。

## iBookをNAS化する(逆方向: 現代機 → iBook) ✅ 完了

`LocalWebDAVServer.h/.m` に実装。当初のCLAUDE.mdスコープには無かったが、依頼者の実要件
(iBookに入っている古いRAW写真を現代のMac/Windowsから直接参照・編集したい)を受けて追加。

これまでの「iBookが外部のNASに繋ぎに行く」(libsmb2クライアント)とは逆方向。
`WebDAVServer`(NASへのループバック接続用)を土台に、libsmb2呼び出しをPOSIXのファイルI/O
(`open`/`read`/`write`/`opendir`等)に置き換え、`127.0.0.1`限定ではなく`INADDR_ANY`で
LAN上の他機器からも接続できるようにし、Basic認証とパストラバーサル(`../`)対策を追加した。

**⚠️ セキュリティ上の注意(LAN限定で使うこと):** この機能はTLSを使わず、**平文HTTP上で
Basic認証**を行っている(Tiger標準の古いOpenSSLではTLS1.2以降がまともに使えず、それを
避けるための意図的な設計判断)。つまりパスワードは暗号化されずにネットワーク上を流れる。
**信頼できる自宅LANの中だけで使うことを強く前提としており、ルーターのポート開放等で
インターネットから直接アクセスできる状態にしてはいけない。** Hackadayの記事([Native
SMB3 Client Brings Modern NAS Access To 20-Year-Old PowerPC Macs](https://hackaday.com/2026/08/25/native-smb3-client-brings-modern-nas-access-to-20-year-old-powerpc-macs/))
のコメント欄で指摘を受け、2026-08-25にこの注意書きを追加した。

AquaLinkのメインウィンドウに「このMacを共有(NAS化)...」ボタンがあり、共有フォルダ・
ユーザー名・パスワード・ポートを設定して開始する。実機で以下を確認済み:

- `curl` での認証・PROPFIND一覧・GET・PUT・DELETE・パストラバーサル拒否
- macOS Finder(現代のMacBook Air)からの実際のマウント・ブラウズ・ダウンロード

### macOS 27からの接続: Finderの「ネットワーク」欄からは繋がらない(2026-11-23)

Finderのサイドバーの「ネットワーク」に出る「iBook G4」は、AquaLinkではなく
Tiger標準のファイル共有(AFP)のBonjour広告。**macOS 27ではAFPのクライアントが
削除された**(`mount_afp`が無い)ので、クリックしても繋がらない
(「これ以上のユーザーはログインできません」等が出る)。

AquaLinkの共有を`_webdavs._tcp`でBonjour広告する案も実機で試したが、Finderは
サイドバーに表示するだけで、開こうとしてもiBookへの通信は一度も発生しなかった
(「オリジナルが見つからないため完了できません」)。このため広告機能は実装しない。

**接続方法:** Finderの「サーバへ接続」(Cmd+K)で`https://iBook-G4.local:<ポート>/`
(HTTPSオフなら`http://`)を入力する。IPアドレスではなくBonjour名を使う
(証明書のSANが名前のため。v0.5.24の節を参照)。「よく使うサーバ」や
サイドバーの「よく使う項目」に登録すれば、次回からクリックで繋がる。
毎回の証明書の確認は、確認画面の「証明書を表示」→「信頼」で
「常に信頼」にすれば出なくなる。

### 機能追加: 複数フォルダ共有 + 自動再開(依頼者フィードバックにより追加)

- **複数フォルダ共有**: `LocalWebDAVServer` を単一`rootPath`から`shares`辞書
  ( `{共有名: ローカルパス}` )に変更。ルート(`/`)へのPROPFINDは各共有名を仮想サブフォルダ
  として一覧表示し(`handlePROPFINDRoot:`)、`/共有名/以下のパス`を実際のローカルパスに
  解決する(`localPathForWebDAVPath:`が先頭1階層を共有名として扱う)。市販NASの
  「複数共有フォルダ」に近い挙動になった。
- **フォルダ一覧UI**: `NSTableView`で共有フォルダ(名前・パス)を一覧表示し、「+」でフォルダ
  選択(複数選択可、フォルダ名の重複は自動で連番を付けて回避)、「-」で削除。
- **再起動しても自動的に共有を再開**: フォルダ一覧・ユーザー名・ポートは`NSUserDefaults`に、
  パスワードは平文で残さないよう**キーチェーン**(`SecKeychainAddGenericPassword`/
  `SecKeychainFindGenericPassword`/`SecKeychainItemModifyContent`、Tiger時点で既存のAPI)
  に保存し、`applicationDidFinishLaunching:`の最後で`autoStartSharingIfConfigured`を呼んで
  自動的に共有を開始する。ウィンドウを開かなくても機能するよう、UIフィールドとは別に
  `shareUser`/`sharePassword`/`sharePortValue`のivarを設定の実体として持たせ、ウィンドウは
  それらを表示するだけの薄いビューにした。

### ハマった点

- **[未解決] 手作りメニューバーのプルダウンが開かない**: メニューをクリックしても
  ハイライトしたまま何も表示されない/隣の項目の内容がずれて浮遊表示される、という不具合が
  最後まで解決しなかった。試した仮説と結果:
  - サブメニュー未接続のまま`setMainMenu:`していた説 → 順序を直しても再現
  - `NSApplication`が`mainMenu`をretainしない説 → 強参照を保持しても再現
  - Quitの`nil`ターゲットでのレスポンダーチェイン探索がハングする説 → 明示ターゲットにしても再現
  - メニュー項目が重複している説 → 実際にダンプして確認したところ**構造は完全に正しく重複なし**
  - タイトル確定前に`setMainMenu:`していた説 → 順序を直しても再現
  - 2個目のメニューを追加すると別のメニューとして正しく振る舞うか → スクリーンショットで確認したところ、
    2個目は通常のメニューバー項目としてではなく、**独立した小さな浮遊ボックスとして異常な位置に表示**された

  メニューのデータ構造そのものは正しいことが確認できているため、この古いTiger環境固有の
  WindowServer描画バグである可能性が高いと判断し、原因究明を断念した。
  **教訓: 確実性を優先するなら、メニューに頼らずウィンドウ内にボタンを置く方が古い環境では無難。**
  最終的にはメインウィンドウ内の「iBookを共有(NAS化)...」ボタンから同じ画面を開ける形で回避した。
- **「これ以上のユーザーはアクセスできません」等、Finderの分かりにくい認証エラー**:
  実際の原因は認証情報の入力ミス(IMEオンのまま入力し、変換途中の文字列が送信された)
  だったが、macOSのWebDAV接続エラーはこの手の失敗を「サーバへの接続で問題が発生しました」
  「これ以上のユーザーはアクセスできません」など、実態と無関係に見える汎用メッセージで
  表示することがある。`curl`や`mount_webdav -i`で直接テストすると、サーバー側の応答自体は
  正常であることが早期に切り分けられる。原因究明には、サーバー側に受信リクエストの
  デバッグログ(メソッド・パス・Authorizationヘッダの有無)を一時的に仕込むのが最も確実だった。

### 2026-09-11: 4機種(Windows 11・PowerMac G4・PowerBook G4・M2 Mac)からの接続を実機で一斉検証

「iBookをNASにしたい」というこのプロジェクトの発端に立ち返り、依頼者の手元にある
実機すべてから接続できるかを確認した。まずcurlで4台すべてから`http://iBookのIP:8091/`へ
認証付きPROPFIND(`HTTP 207`)が通ることを自動確認し、その後実際にFinder/エクスプローラーで
マウントしてブラウズ・双方向コピーまで確認した。**4台とも成功**(依頼者評価:「外付けHDDと
同じ感覚です」)。

- **M2 Mac(現代のmacOS)**: Finder ⌘K → `http://<iBookのIP>:8091/` で接続、双方向ドラッグ
  &ドロップも確認。なお見た目のサイドバーアイコンはAFPと見分けが付かないが、実体はWebDAV。
  コマンドラインの`mount_webdav`は現代macOSのセキュリティ強化で素直に通らなかった
  (`exit 80`、`open webdav://...`も`kLSApplicationNotFoundErr`)ため、Finder GUI経由が確実。
- **PowerMac G4 / PowerBook G4(Tiger)**: 同じくFinder ⌘Kで問題なく接続、双方向コピー確認。
  接続所要時間は体感10秒程度、以降の操作は一瞬(依頼者評価)。
- **Windows 11**: `windows-setup/setup-aqualink.ps1`が入れるレジストリ(`WebClient\Parameters`
  の`BasicAuthLevel`/`UseBasicAuth`)とhostsエントリは前回(2026-08-19)のテストの名残で
  既に設定済みだったため、今回はその状態から`net use Z: "\\<hosts名>@8091\DavWWWRoot\<共有名>"`
  で再確認。**ハマった点:** SSH越しに`net use`でドライブを作っても、実際にログインしている
  デスクトップ側のセッションには反映されない(Windowsのネットワークドライブはセッション
  単位で別物として扱われるため — `setup-aqualink.ps1`冒頭のコメントに書かれている「昇格
  セッションで張ったドライブは通常のExplorerから見えない」のと同種の問題で、SSHセッションも
  同様に隔離されている)。**この種の検証はSSH経由ではなく、必ず対象機の画面上で直接行う
  必要がある。** 依頼者に目の前のExplorerのアドレス欄へ直接
  `\\<hosts名>@8091\DavWWWRoot\<共有名>`(バックスラッシュは日本語キーボードでは¥キー)を
  打ってもらったところ、問題なく接続・双方向コピーまで成功。
  - 副次的に判明した点: 過去のテストで残った`net use`の古いマッピングが、実際には切断済み
    でもエクスプローラーのサイドバーに×印付きで残り続け、消せなくなることがある。
    `net use * /delete /y`で登録を削除した上で、それでも消えなければ`taskkill /f /im
    explorer.exe`(即座に自動再起動する。データが失われる操作ではない)でエクスプローラー
    自体を再起動すると解消する。macOS側で今回向き合った「生のumountはFinderに通知が
    飛ばずアイコンが残る」問題(上の「v0.5.12→v0.5.15」の節を参照)と同じ系統の教訓で、
    OSのファイル管理UIは実体の変化を裏で検知できず、UI自身の再起動でしか追従しない
    ケースがある、というのはmacOS/Windows共通の弱点らしい。
  - アドレス入力の手間(毎回`\\ホスト名@ポート\DavWWWRoot\共有名`を手打ちする必要がある)
    は既知の制約(CLAUDE.md記載)。`windows-setup/connect-aqualink.bat`(対話式セットアップ
    スクリプト)で軽減できる。

これで、当初の企画(「iBookをNASにしたい」)が目指した「現代のMac・Windows・当時のPPC機
すべてから、外付けHDD感覚でiBookのファイルにアクセスできる」という体験は、依頼者の
手元にある実機の組み合わせで一通り実証できたと言える。

### 2026-09-18: Digest認証への切り替えを試みたが断念(平文Basic認証のまま)

依頼者から、この共有機能が平文HTTP + Basic認証である点(README冒頭のセキュリティ注意
書き参照)について、「せめてパスワードだけでも守れないか」という指摘を受けて検討した。

きっかけは、依頼者のルーターでUPnPが有効なまま・MACアドレス制御も無い状態だったこと
(iBook自体もAquaFoxでインターネットを見るため、LAN内の他端末が侵害された場合の
盗聴リスクが理論上でなく現実的だと判明した)。UPnPは依頼者の側でオフにしてもらい、
ポート開放も無いことを確認済み。その上で、アプリ側で追加の対策ができないか試した。

`LocalWebDAVServer.m`の`checkAuth:`には、実はDigest認証(パスワードそのものではなく
ハッシュ値を送る方式)を検証するコードが既に存在していた。ただし`sendUnauthorized:`は
Basicのみをチャレンジしていた。理由は以前の実機検証で判明した別の問題:
**同じ401応答にDigestとBasic両方のWWW-Authenticateを含めると、Windows標準WebDAV
クライアント(Microsoft-WebDAV-MiniRedir)がどちらの認証情報も送らずに諦める。**

今回、「両方は無理でもDigestだけなら」と考え、チャレンジをDigest単独に切り替えて
実機検証したところ、**今度はmacOS純正のFinder経由マウント(WebDAVFSクライアント)が
全く相性が悪い**ことが判明した。認証情報を一切付けないPROPFINDを無限に送り続け、
Finderの「接続中」から永久に戻らない(実際にサーバー側のログが数秒で14MB超まで
膨れ上がった)。curlの`--digest`では問題なく認証できたため、サーバー側の実装自体の
不備というより、macOS純正クライアントのDigest対応の弱さと見られる。

**結論: Basic+Digest両方 → Windowsが諦める。Digestのみ → macOS純正クライアントが
無限リトライでハングする。** この2つの制約が両立しないため、今回はBasicのみに戻して
実害の無い状態を維持することにした。`checkAuth:`のDigest検証コードはそのまま
残してある(将来、例えばUser-Agentでクライアントを判定してチャレンジを出し分ける、
といった別の切り分け方を試す余地があるため)。

**現状の結論として受け入れたこと:** この共有機能は今後も平文Basic認証のままとする。
信頼できる家庭内LAN限定での利用を前提とし、UPnP無効化・ポート開放無しを利用者側の
対策として徹底することで、最も危険な「LAN外への露出」だけは防ぐ。「同じLAN内での
盗聴」というリスクは、TLSが使えないTiger側の制約により根本解決できない、既知の
限界として残る。

## 正式名称「AquaLink」への改名とアイコン作成

作業用の仮称「NASBrowser」から、Aquafoxとの統一感を持たせた「AquaLink」に改名した
(ディレクトリ名・アプリ名・`Info.plist`・ウィンドウタイトル・`NSUserDefaults`キー等を全て変更)。

あわせてアイコンも作成したが、**Tiger互換の`.icns`作成が今回で一番の難所**だった。

### ハマった点(アイコン作成)

- **`iconutil`で作った`.icns`はTigerで開けない**: 現代の`iconutil`は既定でPNGベースの
  新しいアイコン表現(`ic07`〜`ic14`等)しか書き出さない。Tiger(10.4)はこれらを一切理解できず、
  Finderで「ファイルが開けませんでした」となる。Tiger時代の`.icns`は生ビットマップ形式の
  レガシーチャンク(`is32`/`il32`/`it32` = 24bit RGB、`s8mk`/`l8mk`/`t8mk` = 8bitマスク、
  それぞれ16x16/32x32/128x128)が必要で、これらは自分で組み立てるしかなかった
  (`png2icns`等の定番ツールも見当たらず、ImageMagickの`.icns`書き出しも試したが
  期待通りには動かなかった)。
- **[重大] PackBits(RLE24)の制御バイトの意味を思い込みで間違えていた**: `is32`/`il32`/`it32`は
  各チャンネル(R/G/B、interleaved ではなく **planar**: 全R→全G→全B の順)を個別にPackBits圧縮した
  ものだが、当初「制御バイト`n`が128超なら繰り返し長`257-n`」という誤った式で実装していた。
  自分で書いたエンコーダ/デコーダのペアで往復検証(round-trip)しても一致してしまうため、
  **この種のバグは自己検証だけでは絶対に見つからない**。実機(Tiger)で「白い角丸にノイズ」という
  形で症状が出たため、`libicns`(実績のあるOSSライブラリ)のソースを直接調べたところ、
  正しい式は「制御バイト`n`が128以上(高位ビットが立っている)なら繰り返し長は`n-125`
  (3〜130の範囲)」だった。加えて、Aquafox自身のアイコン(`firefox.icns`、実機で表示実績あり)を
  実際にこの正しい式でデコードして絵が復元できることまで確認してから、自分のエンコーダを
  同じ式に直した。**教訓: 独自フォーマットの自己検証(round-trip)は「自分の思い込みと矛盾しない」
  ことしか証明しない。実在する「正解」のファイルを外部の実装/資料で解読できて初めて検証になる。**
- **`it32`だけ先頭に4バイトのゼロパディングが入る**: 128x128サイズ特有の歴史的な仕様
  (`libicns`のコメントいわく「理由は不明だがよくある」)。他のサイズには無い。
- **Finderのアイコンキャッシュ**: 正しい`.icns`に差し替えた後も、Dockには反映されても
  Finder上の表示だけ古いまま(または汎用の書類アイコン)ということがあった。`killall Finder`で解消。

## SMB3暗号化の必須化オプション ✅ 解決(libsmb2側のビッグエンディアン不具合と判明)

Hackadayでの記事掲載(2026-08-25)のコメント欄で「暗号化されたSMB3シェアに対応していない」と
指摘されたのを受けて追加。接続画面に「SMB3暗号化を必須にする」チェックボックスを追加し、
`smb2_set_seal(ctx, 1)`を呼ぶようにした(デフォルトはオフ、今まで通りの挙動)。

### 調査の経緯

チェックを入れて接続すると、macOS標準のSMB共有(自宅LAN内、現代のMac)に対して
`POLLHUP, socket error`で毎回失敗した。チェックを外せば同じ共有に問題なく繋がる。

- libsmb2の`smb2_set_seal()`には既知の設計不整合(GitHub issue #465/#466、2026-07-17に
  修正)があったため、修正後のコミットからlibsmb2をビルドし直して検証したが、**症状は
  変わらなかった**(この不具合が原因ではないと判明)
- 実機で`tcpdump`によるパケットキャプチャを取得(依頼者が実機で`sudo`を対話実行)し、
  Wireshark等が無い環境のため`tcpdump -X`の生バイト列を手動で解読した
- **macOSだけでなくWindows 11の標準SMB共有に対しても、全く同じ場所(認証成功直後、
  暗号化パケット送信直後)で失敗する**ことを確認。Windowsは`RST`、macOSは`FIN`と
  切断のされ方は違うが、発生箇所は同一
- Apple・Microsoftという別々の実装が同じ箇所で拒否している = **サーバー側ではなく
  クライアント(libsmb2)が送る暗号化パケット自体が壊れている**と判断

### 根本原因

`lib/smb3-seal.c`の`smb3_encrypt_pdu()`内、SMB3暗号化ヘッダーの`SessionId`フィールドの
書き込み処理が、他のフィールド(`OriginalMessageSize`や`EncryptionAlgorithm`)は
`htole32`/`htole16`で明示的にlittle-endianへ変換しているのに、**`session_id`だけ
変換せず生の`memcpy`をしていた**。

```c
memcpy(&pdu->crypt[44], &smb2->session_id, 8);  // 修正前: エンディアン変換なし
```

`smb2->session_id`はライブラリの他の箇所(`smb2_set_uint64`/`smb2_get_uint64`)の作法通り
ホストのバイト順で保持されている値なので、通信線に流す際はlittle-endianへの変換が必須。
**x86/ARMはネイティブでlittle-endianのため、この変換漏れがあっても偶然正しく動いてしまい、
表面化しない。** PowerPC(ビッグエンディアン)でSMB3暗号化を使って初めて、SessionIdが
バイト逆順の意味不明な値になり、サーバー側が「不正なセッションからのパケット」として
即座に接続を切っていた。v6.0.0(タグ)・master(2026-08時点)の両方に存在することを確認済み。

### 修正

```c
*(uint64_t *)(void *)&pdu->crypt[44] = htole64(smb2->session_id);
```

(当初は`{ uint64_t sid_le = ...; memcpy(...); }`という形で書いていたが、
[Issue #477](https://github.com/sahlberg/libsmb2/issues/477)でsahlberg氏本人から
「スコープのためだけの波括弧は好みではない」とスタイルの指摘を受け、上記の形に修正した。)

パッチは`smb3/libsmb2-ppc-sessionid-endian-fix.patch`に保存済み。実機のiBookで
libsmb2(v6.0.0ベース)にこのパッチを適用してビルドし直し、**macOS・Windows 11の
両方の標準SMB共有に対して、暗号化必須モードでの接続が成功することを実機で確認済み**。

**進捗:**
- ✅ libsmb2の作者(sahlberg氏)へGitHub Issueとして報告
  ([#477](https://github.com/sahlberg/libsmb2/issues/477))。作者本人からバグ自体は
  認められ、PRとして送るよう依頼された
- ✅ 修正PRを送付済み・**マージ済み**:
  [sahlberg/libsmb2#478](https://github.com/sahlberg/libsmb2/pull/478)
- ✅ AquaLink本体のPPCPortsポート化: [macos-powerpc/powerpc-ports#232](https://github.com/macos-powerpc/powerpc-ports/pull/232)、**マージ済み**
- PPCPortsの`devel/libsmb2` Portfileにこのパッチを追加するPR
  ([#236](https://github.com/macos-powerpc/powerpc-ports/pull/236))も送付したが、
  barracuda156氏が気づかないうちに同内容を直接コミット
  (`8b844c5`)していたため、#236はクローズ。結果として同じ修正がPPCPorts側にも反映済み

### `aqualink` Portfileのバージョン追従

PPCPortsの`aqua/aqualink` Portfileは、AquaLink本体のバージョンアップに追従して
都度バージョンを上げる必要がある(自動化されていない)。抜けると、ポート経由で
ビルドしたユーザーが古いバージョンのまま新機能を使えない、という形で表面化する。

- v0.3のままv0.4(SMB3暗号化オプション)がリリースされたことにbarracuda156氏が気づき、
  「0.4に上げよう」と提案
- ✅ [macos-powerpc/powerpc-ports#237](https://github.com/macos-powerpc/powerpc-ports/pull/237)
  でv0.4へ追従済み
- ✅ v0.5へ追従: [macos-powerpc/powerpc-ports#238](https://github.com/macos-powerpc/powerpc-ports/pull/238)、マージ済み
- v0.5のMakefile回帰(下記)を受けてv0.5.1へ追従するPRを送付
  ([macos-powerpc/powerpc-ports#241](https://github.com/macos-powerpc/powerpc-ports/pull/241))、
  マージ前にv0.5.1側のSMB2_SEC_NTLMSSP不具合(下記)も見つかったため、
  同PRをv0.5.2へ更新。✅ マージ済み
- ✅ v0.5.3(エラーメッセージのUI表示不具合、下記)へ追従:
  [macos-powerpc/powerpc-ports#255](https://github.com/macos-powerpc/powerpc-ports/pull/255)、マージ済み
- ✅ v0.5.4(フェーズA UI修正、下記)へ追従:
  [macos-powerpc/powerpc-ports#267](https://github.com/macos-powerpc/powerpc-ports/pull/267)、マージ済み(barracuda156氏が承認・マージ)
- ✅ v0.5.5(フェーズB ファイルブラウザ刷新)+ v0.5.6(ヘッダクリックでソート、下記)へ追従:
  [macos-powerpc/powerpc-ports#268](https://github.com/macos-powerpc/powerpc-ports/pull/268)、マージ済み
- ✅ v0.5.9(Bonjour接続先自動発見、下記)へ追従:
  [macos-powerpc/powerpc-ports#274](https://github.com/macos-powerpc/powerpc-ports/pull/274)、マージ済み
- ✅ v0.5.10(マウント失敗ダイアログ + setuid検知、下記)へ追従:
  [macos-powerpc/powerpc-ports#275](https://github.com/macos-powerpc/powerpc-ports/pull/275)、マージ済み
- v0.5.11(編集メニュー + マウント後Finder表示、下記)へ追従:
  [macos-powerpc/powerpc-ports#276](https://github.com/macos-powerpc/powerpc-ports/pull/276)、レビュー待ち

## 接続失敗「gss_acquire_cred: 不正な名前」✅ 解決(v0.5)

saxfun氏が、PPCPorts経由でビルドしたv0.4のAquaLinkから自宅NASへ接続しようとした際に
報告。ビルド自体は成功するが、接続時に以下のエラーで毎回失敗する:

```
Connection failed: gss_acquire_cred: (Ein ungültiger Name wurde übergeben.,
SPNEGO kann keine Mechanismen zum Aushandeln finden.)
```

(ドイツ語ロケール。意訳: 「不正な名前が渡されました」「SPNEGOが交渉可能な
メカニズムを見つけられません」)

### 根本原因

libsmb2の認証方式は`smb2_set_authentication()`を呼ばない限りデフォルトで
`SMB2_SEC_UNDEFINED`(「Kerberosが使えるならKerberos、ダメならNTLM」)になっている。

PPCPortsの`devel/libsmb2` Portfileは`default_variants +gssapi`、つまり
**Kerberos/GSSAPIサポート付きでビルドされる**。GSS.framework自体はLeopard以降の
標準フレームワークなので、saxfun氏の環境ではこれが「使える」と判定され、
`smb2_connect_share()`がまずKerberos経由の認証を試みる。

ところが自宅NAS相手にはKerberosの領域(realm)もKDCも存在しない。この状態で
`gss_acquire_cred()`を呼ぶと、渡されたユーザー名がKerberosプリンシパルとして
不正だとしてエラーになり、**SPNEGOがNTLMへフォールバックせず、接続全体が
失敗する**。x86/ARM向けにKerberosサポート無しでビルドされることが多い他の
libsmb2利用環境では表面化しにくく、PPCPorts経由でKerberosサポート込みでビルドする
という組み合わせで初めて顕在化した。

### 修正

AquaLinkが接続する先はほぼ全て家庭用NAS・Windowsのワークグループ共有であり、
Active Directoryドメイン環境を意図的に使うケースは想定していない。そのため
接続時に明示的にNTLM認証を指定し、そもそもKerberos経路に入らないようにした:

```objc
smb2_set_authentication(ctx, SMB2_SEC_NTLMSSP);
```

実機のiBookで再ビルドし、コンパイルが通ることを確認済み(接続確認はsaxfun氏の
環境での再テスト待ち)。

### v0.5→v0.5.1: 上のMakefile変更がLeopard/Snow Leopardのビルドを壊していた

v0.5のこのfixと同時に、Makefileに`-isysroot /Developer/SDKs/MacOSX10.4u.sdk`への
フォールバックを入れた。手元のiBookでOSアップデート後か何かのタイミングで
システム側(`/System/Library/Frameworks`)のCocoaヘッダーが消えており、
`Cocoa/Cocoa.h: No such file or directory`でビルドが通らなくなっていたための
対処だったが、条件を「10.4u SDKが`/Developer/SDKs`に**存在すれば**使う」に
してしまっていた。

これが、Leopard/Snow Leopard上でシステム側のヘッダーが正常に揃っている環境でも
無条件にSDKを掴んでしまう回帰バグになっていた。saxfun氏の環境(おそらくSnow
Leopard)で`stdarg.h`/`float.h`が見つからないというビルドエラーとして表面化した。

修正: 判定条件を「システム側の`Cocoa.h`が実際に見つからない場合に限って」
SDKへフォールバックするよう変更(`ifeq ($(wildcard .../Cocoa.h),)`)。
saxfun氏が最初にビルドできていた(`-isysroot`無しの素の`cc`)状態に戻しつつ、
iBookでヘッダーが消えていた問題への対処も両立できる。

### v0.5.1→v0.5.2: `SMB2_SEC_NTLMSSP`がタグ付きリリースの公開ヘッダに無かった

v0.5.1の修正でビルドは通るようになったが、saxfun氏の環境(PPCPortsの
`libsmb2-6.2`)では今度は`AppDelegate.m:687: error: 'SMB2_SEC_NTLMSSP'
undeclared`でコンパイル自体が失敗した。

**原因はlibsmb2本体側の未リリースの穴だった。** `smb2_set_authentication()`
関数自体はタグ付きリリース(`libsmb2-6.2`含む)の公開ヘッダ`libsmb2.h`に
宣言されているが、その引数に渡す`enum smb2_sec`(`SMB2_SEC_NTLMSSP`等)の
定義は非公開ヘッダ`libsmb2-private.h`にしかない。この`enum`が公開ヘッダへ
移動したのはmaster上のコミット`fbe9674`(2024-12)だが、**2026-08時点で
どのタグ付きリリースにもまだ含まれていない**。私自身の実機検証はmasterから
直接ビルドしたlibsmb2で行っていたため、この穴に気づけなかった
(タグ付きリリースを使う環境全てで同じエラーになるはず)。

値自体は2019年の導入(`a148a80`)以来一度も変わっていない安定したABI
(`SMB2_SEC_UNDEFINED=0, SMB2_SEC_NTLMSSP=1, SMB2_SEC_KRB5=2`)なので、
`AppDelegate.h`側で`#ifndef SMB2_SEC_NTLMSSP`ガード付きの互換定義を追加した。
masterベースでビルドした場合(本家の定義が既にある)は何もせず本家を優先し、
タグ付きリリースの場合のみこちらの定義が使われる。

### v0.5.3: エラーメッセージの詳細行がUIで表示されていなかった

v0.5.2でビルドが通り、実際に接続を試みたsaxfun氏から「Connection failed:
The username or password appears to be incorrect.」という認証失敗の報告が
届いた。かつ「このシェアは今週の変更前は繋がっていた」という、本物の
regressionを示唆する情報も。原因調査のため、詳細な内部エラー文言
(`FriendlyConnectError()`が組み立てる「\n(Details: %@)」の2行目)を
見せてもらうよう依頼したところ、**「2行目が存在しない」との回答**。

**原因はUI側のバグだった。** 接続失敗時のメッセージを表示する`statusLabel`は
高さ18pxの1行専用`NSTextField`で、`\n`を含む複数行のメッセージを設定しても、
2行目は単純に画面上へ現れない(切り詰められるのではなく、丸ごと見えなくなる)。
コード側は詳細情報を正しく組み立てて渡していたが、UIがそれを表示できて
いなかった。診断に必要な情報がそもそもユーザー側に届かない状態だったため、
saxfun氏の報告だけでは根本原因を特定できずにいた。

修正: `connectFailed:`で`NSAlert`のモーダルダイアログも表示し、複数行の
詳細メッセージを確実に見せるようにした。実機のiBookでわざと接続を失敗させ、
ダイアログに2行とも表示されることを確認済み。

### v0.5.3→v0.5.4: ファイルブラウザ画面のUI修正(フェーズA)

依頼者がiBookで日常的にAquaLinkを使う中で溜まっていたUIの引っかかりのうち、
「小さく安全に直せるもの」をまとめて対処した。全て実機(iBook G4 / Tiger
10.4.11)で確認済み。

- **「上へ」ボタン** — 表記を`▲ Up` / `▲ 上へ`に変更。ブラウザの戻る/進むと
  混同されやすかったため、「階層を上がる」動作であることを矢印で明示する。
  あわせてFinderと同じ`⌘↑`(enclosing folder)のキーボードショートカットを
  `setKeyEquivalent:`で追加。
- **ラベルが伸びた分の幅調整** — `▲ 上へ`は`上へ`より長く、旧来の50px幅では
  文字が横に切れた。`upButton`を50→70pxに拡げ、x座標を500→470へ、左隣の
  `pathLabel`を480→460pxに詰めて場所を確保(`mountButton`の位置は不変)。
- **角丸ボタンの上辺が消える不具合** — `NSRoundedBezelStyle`のボタンを高さ22pxで
  作ると、上辺の線がフォント描画と被って見えなくなる(丸い側面と下線だけが
  残る)。既に26pxで作っていて問題の出ていなかった`connectButton`に合わせ、
  `upButton` / `mountButton` / `shareSettingsButton`を26pxへ統一。
- **隠しファイルが一覧に出る** — 従来は`.DS_Store`だけを名指しで除外していたため
  `.lesshst`等の他のドットファイルが素通りしていた。`listDirectory:`で
  `hasPrefix:@"."`によるドットファイル全般の除外に変更。実データには触れない
  表示上のフィルタ。

**プロセス上の教訓:** この修正、一度目は「直っていない」と報告された。原因は
コードではなく配置漏れ。iBookにソースをrsyncして`ssh ibook make`まではやって
いたが、ビルドされた`~/developer/AquaLink/AquaLink.app`を`/Applications/`へ
コピーしていなかった。iBookのDockは`/Applications/AquaLink.app`(8/28ビルドの
v0.4のまま)を起動する設定で、そちらが更新されない限りユーザーには何も
変わって見えない。**iBookでのビルド後は`cp -R ~/developer/AquaLink/AquaLink.app
/Applications/`と、`Info.plist`のバージョン確認までを1セットにする。**

### v0.5.4→v0.5.5: ファイルブラウザ一覧をTransmit/Cyberduck寄りに刷新(フェーズB)

フェーズAが表面的なボタン周りの修正だったのに対し、フェーズBは一覧そのものの
作り直し。依頼者の「列の並びがFTPソフトより見づらい」「フォントが汚い」という
評価が出発点。実機(iBook G4 / Tiger 10.4.11)で確認済み。

- **アイコン** — 名前列の行頭にフォルダ/ファイルの16pxアイコンを出す。ファイルは
  拡張子ごとに`[NSWorkspace iconForFileType:]`(jpg, txt 等)、フォルダは
  `iconForFile:@"/Library"`(常に存在する素のフォルダ)。`NSTextFieldCell`を
  削った小さな`ImageAndTextCell`(Appleのサンプルを10.4向けに縮小、`NSInteger`等の
  10.5専用型は使わずTiger実物のシグネチャに合わせて`int`)で描画。行高18px。
- **「種類」列を廃止** — フォルダ/ファイルの別はアイコンで分かるので冗長。
- **「更新日時」列を追加** — `struct smb2_stat_64`の`smb2_mtime`を取得し、
  `2026-09-06 | 14:32`形式で表示。日付と時刻の境目を`" | "`で区切る(素の空白より
  読みやすい、という依頼者の指摘)。整形は10.4/10.5で挙動の割れる
  `NSDateFormatter`を避け、`descriptionWithCalendarFormat:`を使用。
- **レイアウト** — サイズ・更新日時は右寄せ＆固定幅、ウィンドウ拡大時に伸びるのは
  名前列だけ(`NSTableViewFirstColumnOnlyAutoresizingStyle`)。全列で標準
  システムフォントに統一。

フォントサイズは可変にする案もあったが、標準サイズで「12〜13インチのノートに
ちょうどいい」と評価されたため見送り。ヘッダクリックでのソートはv0.5.6で対応(下記)。

### v0.5.5→v0.5.6: 列ヘッダクリックでソート

フェーズBの積み残し。依頼者から「早いうちに」と要望。用途はファイルサイズ順に
並べてRAW/JPG/メタデータの塊を分けたい、というもの(元カメラマン)。実機確認済み。

- 列ヘッダをクリックすると 名前／サイズ／更新日時 でソート。同じ列を再クリックで
  昇順↔降順。ソート中の列は`setHighlightedTableColumn:`でハイライトし、
  `setIndicatorImage:`で▲▼を表示。
- **フォルダは常に先頭にまとめる**ルールは方向反転の影響を受けない(降順でも
  フォルダが下に落ちない)。キー同値のときは名前で決着させて表示順を安定化。
- 起動時は 名前・昇順。ソート状態はセッション内のみ(再起動・フォルダ移動を
  またいでの永続化はしない)。
- 実装: `CompareEntries`を`EntrySortSpec`(keyKind/ascending)を受け取る形に変更。
  `applyEntries`と新設のヘッダクリックハンドラは共に`-resortEntries`を通す。
- ソート状態の永続化(NSUserDefaults)は今後の候補。

### v0.5.6→v0.5.9: Bonjourで接続先を自動発見(フェーズC 項目1)

実装過程で細かい修正が2つ続いたため、実質の初配布版はv0.5.9:
- v0.5.7: 実装
- v0.5.8: プルダウンの区切り「—」が古いgccで文字化けしていたのを`UTF8()`マクロ経由に修正
- v0.5.9: **プルダウンから発見サーバーを選ぶと接続に失敗する不具合を修正。**
  NSComboBoxはこの通知の直後に自身のテキスト欄を「表示文字列(名前 — IP)」で
  上書きするため、`comboBoxSelectionDidChange:`内で即`setStringValue:`しても
  打ち消されていた。`performSelector:withObject:afterDelay:0.0`で1ステップ
  遅らせてIPだけを入れ直す(`setAddressFieldValue:`)。
  ※履歴側の項目を選んだ時に失敗するのは別件(その項目に保存された古い共有名・
  パスワードが読み込まれるため)で、Bonjourとは無関係・以前からの挙動。

依頼者が最重視していた機能。「ほとんどの人はNASのIPアドレスなんて知らない」
「PC名も個人PCだと当てにならない(本名のまま/hotmailのまま/謎のデフォルト)」
という問題意識。Finderで「ネットワーク」を開くとNASが出てくる、あの体験を
アドレス欄のプルダウンで代替する。

- `NSNetServiceBrowser`(10.2以降)で`_smb._tcp.`を`local.`ドメインでブラウズ。
  `applicationDidFinishLaunching:`で開始し、`applicationWillTerminate:`で停止。
- 見つけた`NSNetService`は`resolveWithTimeout:5.0`で解決し、`addresses`から
  **最初のIPv4アドレスを数値のまま**取り出して候補に載せる(`AQFirstIPv4FromNetService`)。
  `hostName`を使わないのは、環境によって名前解決自体が壊れているため
  (saxfun氏のケース。数値IPなら名前解決を一切通らない)。
- アドレス欄のNSComboBoxのプルダウンは「発見したサーバー(上)」+「接続履歴(下)」
  の並びに変更。`discoveredServices`の件数を境目にして`numberOfItemsInComboBox:`
  /`comboBox:objectValueForItemAtIndex:`/`comboBoxSelectionDidChange:`を分岐。
- 発見サーバーはプルダウンで「名前  —  192.168.x.x」と表示し、選ぶとアドレス欄に
  **IPだけ**を入れる(共有名・ユーザー名はBonjourでは分からないので触らない)。
- resolve中の`NSNetService`は`pendingResolves`配列で参照を保持(解決/失敗まで
  解放されないように)。サービスが消えたら`didRemoveService`で候補からも外す。
- デリゲートのコールバックはメイン実行ループ(=メインスレッド)で来るので
  `[urlField reloadData]`を直接呼んで問題ない。

### v0.5.9→v0.5.10: マウント失敗をダイアログで見せる + setuid剥がれの検知

依頼者が実機で「Finderに接続」を押しても何も起きない、と報告。原因はiBookの
`/sbin/mount_webdav`からsetuidビットが剥がれていたこと(`-r-xr-xr-x`。本来は
`-r-sr-xr-x`)。OSアップデートやメンテナンスで剥がれることがあり、saxfun氏が
プロジェクト初期に踏んだのと同じ問題。`sudo chmod u+s /sbin/mount_webdav`で復旧。

AquaLink側の対応:
- **マウント失敗を`NSAlert`でも出す。** これまでは下部のステータス欄に小さく
  出るだけで、「押しても何も起きない」と受け取られていた。v0.5.3で接続失敗を
  ダイアログ化したのと同じ扱い。`doMount`の失敗経路は`mountFinishedWithMessage:`
  ではなく新設の`mountFailed:`(ステータス欄 + NSAlert、クリックできるOKボタン)へ。
- **`mount_webdav`のsetuidビットを実行前に確認。** 無ければ実際のマウントは試みず、
  「ターミナルで `sudo chmod u+s /sbin/mount_webdav` を実行してください」という
  具体的な復旧手順をダイアログで案内する(`NSFilePosixPermissions`の`04000`を見る)。

### v0.5.10→v0.5.11: 「編集」メニュー追加 + マウント後にFinderで開く

依頼者フィードバック。手組みのメニューバーに標準の「編集」メニューが無く、
ダイアログのコマンドを含めどこでも ⌘C/⌘V/⌘X/⌘A が効かなかった。また
「Finderに接続」でマウントに成功しても、どのマシンの何処にマウントされたのか
分からない(Finder環境設定次第でアイコンも出ない)という声。

- **「編集」メニュー(取り消す/やり直す/カット/コピー/ペースト/すべてを選択)**を
  メニューバーに追加。`action:` の `target` は付けず、レスポンダチェーンで
  フォーカスのあるテキスト欄まで標準アクション(`cut:`/`copy:`/`paste:`等)が
  届くようにする。これで全テキスト欄・ダイアログでショートカットが効く。
- **マウント成功時に`[[NSWorkspace sharedWorkspace] openFile:mountPointPath]`**で
  そのボリューム(このマシン上の`/Volumes/共有名`)をFinderで開く。何がどこに
  マウントされたのかが確実に目に見える。マウントは常に**AquaLinkが動いている
  マシン(iBook)**側に対して行われる。

### v0.5.12→v0.5.15: 「取り外す」が実機のiBookで固まり、Mac本体を2回ハングさせた事案

実際のiBook(改造されていない普通のTiger機)で「Finderに接続」→「取り外す」の
実機テストを繰り返す中で起きた、一連の重大な事故と、その修正の記録。

**事故その1:** すでにマウント済みの`/Volumes/ダウンロード`へ、前回の後始末なしに
再度マウントしようとしたところ、`mount_webdav`が応答しないまま固まった。これが
`/Volumes`全体への以後のアクセスを巻き込み、Finder・Dockが完全に停止(マウスは
動くがアイコンもDockも出ない状態)。強制電源断でしか復旧できなかった。

**事故その2:** 1つ目の対策(マウント先の重複回避、タイムアウト付きkill)を入れた後、
「自動で直す」(setuid復元)の動作確認中に、根の生えた`mount_webdav`が複数残り、
再び`/Volumes`アクセスが固まってFinder・Dockが停止。2度目の強制電源断が必要だった。

この2件を受けて、「(a)行きましょう。このアプリうちの看板アプリですから」という
依頼者の判断のもと、SSHでこちらが常時状態を見ながら実機で再テストする方式に切り替え、
以下を突き止めて直した。

- **「取り外す前にmount_webdavをkillする」という自分が入れたロジック自体が
  諸悪の根源だった。** 生きているデーモンとの協調が無いと、以後どれだけ
  強く(root権限でも)umountを試みても綺麗に外れなくなる。実は
  この教訓は本READMEの過去の事案(下記)に既に記録されていたのに見落として
  いた。**教訓の再確認: 取り外しでは絶対にmount_webdavを先にkillしない。**
  killが許されるのは「一度も成立しなかったマウント試行を諦める」時だけ
  (`AQAbandonFailedMountAttempt`)。
- **`statfs`による実体確認を徹底。** `AQIsMountPoint()`(`f_mntonname`が
  対象パスと一致するか)を、`terminationStatus`より優先して真実とする。
  「後始末したつもりで実は外れていない」状態でサーバーを止めることが、
  今回の事故の根本原因だったため。
- **GUIの管理者権限ダイアログ(`AuthorizationExecuteWithPrivileges`)経由の
  umountが、改造されていない普通のTiger機でも "Operation not permitted" で
  失敗する**ことを新たに確認(過去は「非公式パッチ当てSnow Leopard限定」と
  結論づけていたが、それだけではなかった)。ターミナルの`sudo umount`は同じ
  マシンで確実に成功する。マウントしたのと別ログインセッション扱いになる
  ためらしいという状況証拠(chown/chmodは同じ経路で成功する)はあるが、
  確定原因ではない。実用上の対策(下記)を得たので、これ以上の追求は
  打ち切った。
- **対策: `/sbin/mount_webdav`自身と同じ手法(setuid rootの専用ヘルパー
  `aqualink-umount-helper`をアプリに同梱し、AquaLinkから直接fork/exec)**。
  GUIダイアログもターミナルも介さない。ヘルパーは`/Volumes/`配下のパスしか
  受け付けない安全弁付き。初回のsetuid化(chown root:wheel + chmod 4755)
  だけ管理者パスワードが要るが、これは(umountと違い)問題なく成功する。
- 検討したが撤回した案: 「取り外しに失敗したらターミナル用コマンドを
  コピーして案内する」方式。実装して動作確認までしたが、依頼者から
  「一般ユーザーにコマンド操作をさせるべきではない。ターミナルを見た瞬間
  『壊れるもの』と思われてアプリごと削除される」という強い指摘を受けて撤回し、
  上記のヘルパー方式に置き換えた。この種のOSSでは非エンジニアの利用者が
  前提であり、「開発者には自然な回避策」が一般利用者には通用しないことを
  再確認した事案。
- 副産物のバグ2つ: (1)「取り外す」ボタンの表示が、Finderから直接取り出した
  場合やSSH等アプリ外からumountされた場合に古いまま残る → ボタン押下時・
  アプリアクティブ化時に`statfs`で実体を確認して直す
  (`resyncMountedStateFromGroundTruth`)。(2)ヘルパー等での生の`umount(2)`は
  DiskArbitrationへの通知を出さないため、Finderのデスクトップ/サイドバーの
  ボリュームアイコンが実体消滅後も残る → 開いているFinderウィンドウが
  無い時だけ自動で`killall Finder`、ウィンドウがある時は無断で閉じずに
  確認ダイアログを出す(比較作業中の事故防止。実際に依頼者から
  「複数のFinderを開いて比較中に再起動されたら困る」という指摘を受けて
  この設計にした)。

## v0.5.19→v0.5.20: クラッシュレポート機能(オプトイン)の追加、実機で見つけたAppKitの罠2件

### 機能概要

前回終了時に`~/Library/Logs/CrashReporter/AquaLink.crash.log`が増えていたら
(`Date/Time:`の出現回数を、`NSUserDefaults`に保存した既読件数と比較)、
最新のクラッシュ記録全文をスクロール表示した上で「送信する/送信しない」を
毎回確認する。自動送信は一切しない。送信内容はそのまま(書き換えなし)。
送信先は自社サイト(`oldmac.policy-log.jp`)で、サーバー側が開発者へメール
転送する。プライバシー上の理由からアプリから直接メール送信はしない、という
依頼者の設計方針による(アプリ側からSMTP等で直接送るとメールアドレス等が
アプリのバイナリ/設定に残ってしまう)。

送信先はわざと`https://`ではなく`http://`。Tigerの古いOpenSSL/SecureTransport
がLet's Encrypt等の現代的な証明書(SHA-256署名)を検証できない
(`curl`実機検証で`unknown message digest algorithm`を確認済み)。10.6以降にある
正規の検証スキップの仕組みも、非公開API`+[NSURLRequest
setAllowsAnyHTTPSCertificateForHost:]`も実機で試したが、`NSURLConnection`側
では"bad server certificate"のまま解消しなかった(`curl -k`が効いても
Cocoa側の証明書検証には効かない、という新知見)。対策として、サーバー側の
nginxで`/crash-report/submit`だけを平文HTTPの例外にした(他は引き続き
HTTPS強制)。送るのはクラッシュログ(認証情報を含まない診断データ)であり、
利用者の明示同意が毎回必須という前提でこのトレードオフを許容した。

### 実機で見つけたバグ1: `-[NSAlert setAccessoryView:]`がこのTigerに実在しない

当初は`NSAlert`の`setAccessoryView:`でログ全文のスクロール表示を出す予定
だった。コンパイル時に`'NSAlert' may not respond to '-setAccessoryView:'`
という警告が出ていたが、他の警告と同様に「古いSDKヘッダーの記述漏れ
(実行時には存在する)」だろうと判断して進めた。

実機で試したところ、**ダイアログが一切出ないのにアプリ全体はクラッシュ
しない**という厄介な壊れ方をした。原因調査のため、iBook上に最小限の
再現コードを書いて`respondsToSelector:`と`@try/@catch`で直接確認したところ、
`respondsToSelector:`が`0`(false)を返し、呼び出すと本物の
`NSInvalidArgumentException`(`selector not recognized`)が発生することを
確認した。つまりこの警告は誤検知ではなく、**このTiger 10.4.11のAppKitには
本当にこのメソッドが存在しない**。例外自体はAppKitの既定の処理で握りつぶされ
アプリは生き続けるため、ダイアログを出そうとした処理の残りだけが静かに
中断される、という発見しにくい壊れ方だった(実機でAppleScriptからウィンドウの
有無を確認して初めて気づいた)。

対策として`NSAlert`を諦め、本ファイル内の既存パターン(Windows接続ガイド用の
`windowsGuideWindow`)と同じ「自前の`NSWindow` + `[NSApp
runModalForWindow:]`」方式に置き換えた。

### 実機で見つけたバグ2: ダイアログを閉じた直後にAppKit内部処理とレースしてクラッシュ

自前ウィンドウ化した後、モーダル終了直後に`[panel release]`すると、
`EXC_BAD_ACCESS`で実機クラッシュすることを確認した(`Thread 0 Crashed`の
先頭が`-[NSWindow(NSDrag) _registerDragTypes:]`←`__NSFireDelayedPerform`)。
`[panel release]`をやめても、`[panel close]`だけでも同様に再現した。

AppKitはウィンドウを表示すると、ドラッグタイプ登録という比較的重い初期化
(`CoreDragRegisterClientWithOptions`等)を`CFRunLoop`のタイマー経由で
遅延実行する。このダイアログは「出してすぐ閉じる」という寿命が短い使い方
なので、閉じる/解放する操作がその遅延処理の完了より先に終わってしまうと、
後から発火した処理が壊れた(または解放済みの)ウィンドウ状態を触って
落ちる、という競合と判断した。`windowsGuideWindow`はユーザーがしばらく
読んでから閉じる想定のウィンドウなので、同じ潜在バグを抱えていても
表面化していなかっただけと考えられる。

対策として、モーダル終了後は`close`も`release`も呼ばず、`[panel
performSelector:@selector(orderOut:) withObject:nil afterDelay:1.0]`で
1秒遅らせてから隠すようにした。実機で「送信しない」ボタンを3回連続で
押すテストを行い、いずれもクラッシュしないことを確認済み。起動につき
最大1回しか作らないダイアログなので、close/releaseを省くことによる
リークは実害がごくわずかと判断した。

### 副産物: クラッシュログの機種名を`Model:`行から拾うのをやめた

当初はクラッシュログ本文の`Model:`という行から機種名を抜き出す予定
だったが、実機の`~/Library/Logs/CrashReporter/`に残っていた他アプリの
実際のクラッシュログ(Tiger 10.4.11)を確認したところ、Host
Name/Date/Time/OS Version/Report Version/Command/Path/Parent/Version/
PID/Threadはあっても、**機種名の行はそもそも存在しない**ことが判明した
(`Model:`はもちろん`Hardware Model:`も無い)。ログからの抽出をやめ、
`sysctlbyname("hw.model", ...)`でMac本体から直接取得する方式に変更した。
実機テストでは`PowerBook6,5`(このiBook G4の機種ID)が正しく取れることを
確認済み。

## v0.5.20→v0.5.22: 「iBookをNAS化する」共有機能にHTTPS(TLS)対応を追加

### 背景

以前のセキュリティレビュー(2026-09-18)で、「iBookをNAS化する」共有機能
(`LocalWebDAVServer.m`)が平文HTTP + Basic認証のままであることが最大の
弱点として明記されていた。Tiger標準の古いOpenSSLではTLSがまともに使えない
ための意図的な設計判断だったが、根本的な弱点であることに変わりはなく、
「自前でOpenSSLを抱え込めないか」という依頼者からの問いを受けて着手した。

### OpenSSLの選定: 3.6.4は諦め1.0.2系を採用

PPCPortsには`devel/openssl3`(OpenSSL 3.6.4、PPC/Tiger向けビルド設定込み)
が既に存在し、技術的な実現性は確認済みだった。ただしiBookにはMacPorts
自体が入っておらず、libsmb2と同じくソースから直接ビルドする方針を選択。

ここで実機の壁にぶつかった: OpenSSL 3.6.4の`Configure`はPerl 5.10.0以上を
要求するが、Tiger標準のPerlは5.8.6(`Perl v5.10.0 required--this is only
v5.8.6, stopped at ./Configure line 12.`)。OpenSSL 1.1.1系も同じく
`use 5.10.0;`で同じ壁に当たる。**OpenSSL 1.0.2系だけは`require 5.000;`
と要求が緩く、Tiger標準のPerlでそのまま`Configure`が通る**ことを確認し、
最終版1.0.2u(2019年12月, EOL)を採用した。TLS 1.3は使えずTLS 1.2までだが、
WebDAVの暗号化用途には十分と判断。

```
./Configure darwin-ppc-cc no-asm no-shared no-zlib no-hw --prefix=...
make
```
で`libssl.a`/`libcrypto.a`が生成される。libsmb2と同じく`~/developer/openssl/`
に配置し、静的リンクする方針(MacPortsは導入しない)。

### 検証は「libsmb2の時のB案」と同じ順序で

いきなり本体に組み込まず、まず最小限の検証プログラム(自己署名証明書を
その場で生成し、1接続だけ`SSL_accept`してハンドシェイクの成立を見るだけの
使い捨てC言語プログラム)を実機でビルド・実行し、母艦からの`curl -k
https://`接続でTLS 1.2ハンドシェイクの成立を確認してから、本体
(`LocalWebDAVServer.m`)への組み込みに進んだ。この順序のおかげで、
OpenSSL自体の実機動作可否と、本体組み込み後の不具合を切り分けられた。

### 実装

- `LocalWebDAVServer.m`の低レベル送受信(`recv`/`send`が出てくるのは
  `readRequestFromSocket:`内2箇所と`sendBytes:toSocket:`内1箇所だけ)を、
  `aq_readSocket:buffer:length:`/`aq_writeSocket:buffer:length:`という
  共通口に差し替えた。この2つのメソッドだけが、fd番号をキーにした
  対応表(`tlsConnections`、`NSLock`で保護)を見てTLS接続なら
  `SSL_read`/`SSL_write`、そうでなければ従来通り`recv`/`send`に
  フォールバックする。呼び出し側(`handleGET:`等、既存の`toSocket:fd`
  という引数の全メソッド)は一切変更不要だった。
- 自己署名証明書+RSA鍵は`~/Library/Application Support/AquaLink/`に
  一度だけ生成して以後使い回す(毎回作り直すとFinder側で信頼した証明書が
  無効になり、起動のたびに警告が出てしまうため)。
- 共有設定画面に「HTTPS(暗号化・実験的)」チェックボックスを追加。
  既定OFF(新機能のため段階的ロールアウト)。オン/オフで下の警告文言も
  即座に切り替わる。

### 実機で見つけたバグ: `createDirectoryAtPath:withIntermediateDirectories:`もTigerに無い

証明書保存用ディレクトリの作成に`[[NSFileManager defaultManager]
createDirectoryAtPath:withIntermediateDirectories:attributes:error:]`を
使ったところ、`'NSFileManager' may not respond to`という警告が出た。
v0.5.20のNSAlert `setAccessoryView:`の一件を受けて、今回は警告を
「古いヘッダーの誤検知だろう」と流さず、`respondsToSelector:`で
実機検証したところ、**このメソッドはLeopard(10.5)以降のAPIで、Tigerには
本当に存在しない**ことを確認した(`responds(new)=0`、Tiger互換の旧API
`createDirectoryAtPath:attributes:`は`responds(old)=1`)。プロジェクト内の
他の箇所(`AppDelegate.m`のマウントポイント作成)で既にこの旧APIが
使われていたのも、この判定の裏付けになった。同じ轍を2回続けて踏まずに
済んだ。

### 検証(実機、Finder経由の実マウントまで)

- 自前の検証プログラムでのTLSハンドシェイク成立(前述)
- 本体組み込み後、`curl -k -u user:pass https://iBook:port/`でTLS
  ハンドシェイク・Basic認証・PROPFIND・GETが正常に動くことを確認
- **母艦のFinderから`https://iBookのIP:ポート/`で実際にマウント**。
  自己署名証明書の警告(OS標準)が出て「継続」で信頼、認証、共有フォルダの
  閲覧・ファイル取得まで実機で確認済み
- HTTPSをOFFにした従来の平文HTTPモードが引き続き動作することも確認(回帰なし)

### 今回のスコープ外: Windows側の証明書信頼

macOS Finderは自己署名証明書への「継続」ボタンがOS標準でほぼ自動なのに
対し、Windows標準のWebDAVクライアントは証明書を事前に「信頼されたルート
証明機関」へインポートする手作業が必要になる見込みで、これは別途の
検討事項として今回は対象外とした(`windows-setup/`のガイドは今回未着手)。
Windowsからの共有接続は当面平文HTTPのまま。

### PPCPorts側の対応

最初は`aqua/aqualink`のPortfileに`depends_lib-append port:openssl3`と
`build.args`への`OPENSSL_DIR=${prefix}/libexec/openssl3`を手動で追加した
(openssl3ポートは`libsmb2`と違い`${prefix}/lib`ではなく専用の
`${prefix}/libexec/openssl3`配下にインストールされるため)。

PR [#303](https://github.com/macos-powerpc/powerpc-ports/pull/303)への
メンテナのレビューで、この書き方はこのports treeの作法に沿っておらず、
代わりに`PortGroup openssl 1.0`(`_resources/port1.0/group/openssl-1.0.tcl`)
を使うべきと指摘を受けた。このPortGroupは`openssl.branch`(既定は`3`。
明示的に`3`と指定して依存)を読み、既定の`openssl.configure`
(`env_vars pkgconfig build_flags`)によって`OPENSSL_DIR`/`OPENSSLDIR`環境
変数をビルド時に自動でエクスポートし、`port:openssl3`の依存関係追加も
自動でやってくれる。これを受けて、手動の`depends_lib`/`build.args`の
OpenSSL関連の行を削除し、`PortGroup openssl 1.0` + `openssl.branch 3`
だけで済む形に直した。

なお、Makefile側の`OPENSSL_SSL_A`/`OPENSSL_CRYPTO_A`の探索も、手元ビルドの
フラットな配置決め打ちから、`LIBSMB2_A`と同じ「dylib→静的.a→ビルド
ツリー」の柔軟な探索に修正した(これを忘れると、PPCPorts経由のビルドが
リンクエラーで失敗していたはずだった)。この修正がv0.5.21のタグ後に
入ったため、機能面の変更なしにv0.5.22として別途バージョンを上げた
(v0.5.1→v0.5.2の前例と同じ扱い)。

## windows-setup: WebClientが非標準ポート宛ての認証情報を拒否する問題(system error 1244)

2026-09-22、実機のWindows 11で`connect-aqualink.bat`を初めて試した際、
`net use`が「システムエラー1244が発生しました。ユーザーが認証されていない
ため、要求された操作は実行されませんでした。」で失敗した。

**原因:** WindowsのWebClientサービスは、`BasicAuthLevel`/`UseBasicAuth`で
平文HTTP上のBasic認証を許可していても、**接続先が`AuthForwardServerList`
という許可リストに入っていない限り、認証情報そのものを送信しない**。
AquaLinkは既定で80番ではない非標準ポート(8091)で待ち受けているため、この
許可リストが未設定だと確実にこの1244エラーになる。エラーメッセージ自体は
「認証されていない」としか言わず、ポートが原因だとは分からない。

**対策(初版、誤り):** `setup-aqualink.ps1`の既存の昇格済みレジストリ変更
ブロックに、`AuthForwardServerList`(REG_MULTI_SZ)へ**`*`単体**を追加する
行を最初に足したが、**これは公式ドキュメントの書式に沿っておらず、実機で
試しても1244エラーは解消しなかった**。

**正しい対策:** Microsoft公式ドキュメント(KB941050、および
[Using the WebDAV Redirector](https://learn.microsoft.com/en-us/iis/publish/using-webdav/using-the-webdav-redirector))
を調べ直した結果、`AuthForwardServerList`は「ポート番号を含まないURL
パターン」のリストである必要があり、`*`単体はその書式に含まれないと
判明した。正しい例: `http://server`、`*.domain.com`、`https://172.169.4.6`。
**ポート番号を含めてはいけない**(公式ドキュメントに明記: `http://*dns.
live.com:80`のような書き方は避けること、とある)。

`setup-aqualink.ps1`を、`http://$ServerName`(ポート無し)をこのリストに
**追加**する(既存のエントリを上書きしない。複数のAquaLink共有に別名で
繋ぐケースを想定)方式に修正した。レジストリ書き込み自体も、`reg.exe`の
コマンドライン経由(REG_MULTI_SZ の複数値指定がエスケープで壊れやすい)
から、一時的な昇格済みスクリプトファイルを作って`Set-ItemProperty`で
書く方式に変更し、実際に生成されるスクリプトの中身を手元の`pwsh`で
構文チェック・実行結果の目視確認までしてから配布した。

これはこの1台固有の問題ではなく、**AquaLinkの既定ポート(8091)を使う限り、
Windows側の初回接続では原理的に必ず踏む問題**だったため、スクリプト自体の
不具合として修正し、`AquaLink配布/AquaLink-windows-setup.zip`も更新した。

## windows-setup: hostsファイルの部分一致誤判定とポート指定漏れ(system error 67)

`connect-aqualink.bat`のサーバー名の「既に設定済みか」の判定が
`Select-String -Pattern $ServerName`という**部分一致**の検索になっており、
`aqualink`という名前を入力しても、hostsファイルに既にある`aqualink-nas`
などの中に部分文字列として含まれているため「もう設定済み」と誤判定され、
実際のエントリが追加されないまま`net use`が「システムエラー67が発生
しました。ネットワーク名が見つかりません。」で失敗する事象が実機で発生した。

加えて、`net use`のUNCパス(`\\サーバー名\DavWWWRoot\共有名`)は指定が無いと
常に80番ポートを見に行く仕様で、スクリプトにはそもそもポート番号を
渡す仕組みが無かった(AquaLinkの既定ポート8091を指定できず、常に無いポート
=80番を探しに行っていた)。

**対策:** ①hostsファイルの判定を、IPとサーバー名の完全一致(部分一致ではない)
に変更し、古いIPのまま残っている同名エントリがあれば置き換える方式にした
(実際の実機のhostsファイル内容を使って手元の`pwsh`でロジックを再現・
検証済み)。②スクリプトにポート番号の入力欄(既定8091)を追加し、
`\\サーバー名@ポート番号\DavWWWRoot\共有名`という、非標準ポートのWebDAV
接続に必要な`@ポート番号`形式のUNCパスに修正した。AppDelegate.mの
「Windows用接続ガイド」の案内文(日英両方)にもポート番号の手順を追記した。

なお、この一連の症状が出た際にもう一つ、`connect-aqualink.bat`自体がWindows
11の**スマートアプリコントロール**にブロックされ、「どのアプリを使用
しますか」という表示になる事象も先に発生した。対処は`.bat`ファイルを
右クリック→プロパティ→「許可する」にチェック(Mark of the Webの解除)。
これはアプリ本体ではなくWindows側のダウンロードファイル警告の仕組みに
よるもの。

## windows-setup: 最終的な決め手は「管理者として実行」していたこと(2026-09-23、解決)

上記のsystem error 67修正後も接続できない状態が続き、`curl`で母艦・
Windows機の両方から直接WebDAVサーバーに疎通確認したところ、TLSハンド
シェイク・Basic認証・PROPFINDによるフォルダ一覧取得まですべて正常に
動作していることを確認できた(サーバー側・認証情報とも問題無し)。それでも
`net use`経由では「システムエラー67」等で失敗し続けていた。

**最終的な原因:** 依頼者がスマートアプリコントロールのブロックを回避する
ために、`connect-aqualink.bat`を**「管理者として実行」**で起動していた。
Windowsは、管理者権限(昇格)のセッションで作成されたネットワークドライブを、
通常(非昇格)のデスクトップ・Explorerセッションから見えないように分離する
仕様になっている。`setup-aqualink.ps1`はこれを見越して、レジストリ/hosts
変更の**その部分だけ**を個別に`Start-Process -Verb RunAs`で昇格させ、
`net use`本体はあえて非昇格のまま実行する設計にしていたが、依頼者が
`.bat`ファイルごと管理者として起動してしまうと、この設計は意味を成さず、
`net use`自体は「成功」(`Connected!`、`$LASTEXITCODE`も0)と報告される
のに、実際には`net use`(引数無し)の一覧にも出てこず、`Z:`ドライブも
Explorer上に一切現れない、という非常に分かりにくい壊れ方をしていた。

**対策:** `.bat`ファイルを普通にダブルクリックで起動し直したところ、即座に
接続・`Z:`ドライブの表示まで成功した。再発防止のため、`connect-aqualink.bat`
に`net session`コマンド(管理者権限が無いと失敗する、昇格判定の定番手法)
による自己診断を追加し、管理者権限で起動されていることを検知したら、
はっきり警告して即座に終了するようにした。`AppDelegate.m`の「Windows用
接続ガイド」の案内文(日英両方)にも「管理者として実行を選ばないこと」を
明記した。

**教訓:** system error 67/1244のような「認証」「経路」を示唆するエラー
コードに引っ張られて、サーバー側・認証情報・レジストリ設定ばかりを
疑い続けてしまったが、最終的な原因は**実行方法(権限昇格の有無)**という、
エラーメッセージからは一切推測できない場所にあった。`curl`で
サーバー側を完全に潔白と切り分けられたことが、最終的にこの方向に
発想を切り替える決め手になった。「サーバー側は正常」まで確定させて
から、初めてクライアント側の実行環境そのものを疑うべきだった。

## v0.5.22→v0.5.23: Windows側もHTTPS対応(サーバー側の証明書バグ2件を実機で発見・修正)

平文HTTPでのWindows接続が確立した後、同日中にWindows側のHTTPS対応にも
着手した。結論から言うと、**サーバー側(`LocalWebDAVServer.m`)の証明書
生成コードに実機でしか発覚しない不具合が2件あり**、それを直したことで
Mac・Windows両方から実際にHTTPS接続・ファイルの相互コピーまで確認できた。

### 証明書の配布方法: サーバー側の変更は不要だった

当初「Windowsに自己署名証明書をどう届けるか」を大掛かりな追加機能に
なる前提で考えていたが、**TLSハンドシェイクは暗号化前に証明書を平文で
提示する**という仕組みそのものを使えば、サーバー側には一切手を入れず
Windows側のPowerShellだけで完結することに気づいた。`System.Net.Security.
SslStream`で証明書検証を無効化したコールバックを渡して接続し、提示された
`RemoteCertificate`をそのままエクスポートするだけでよい。これは.NET標準
APIなのでmacOSの`pwsh`(Homebrewで導入)でもそのまま動き、実機のiBookに
対して実行して**フィンガープリントが実際のtls-cert.pemと完全一致する**
ことを事前に確認できた。取得した証明書は、`Import-Certificate`で
ローカルコンピューターの信頼されたルート証明機関ストアへ昇格インポート
する(既存のレジストリ/hosts変更と同じ昇格パターンを流用)。

### 発見したバグ1: 証明書にSAN(Subject Alternative Name)が無かった

上記の方法で証明書を取得・信頼済みストアに追加しても、`net use`は
「システムエラー1244(認証されていない)」で失敗し続けた。原因は、
証明書が`CN=AquaLink`のみでSANを一切持っておらず、Windows
(Schannel)が接続先ホスト名との不一致を理由に拒否していたため。
macOSのFinderは証明書の警告をOS標準ダイアログでユーザーに直接
「続行しますか」と聞く作りなので、この種の厳密な一致は要求されず
発覚していなかった。

対策として、証明書生成時にSANとして**そのMacの現在のLAN側IPアドレス**を
IPアドレス型のSAN(`IP:192.168.11.7`のような形式)として追加した。
Windows側で接続時に入力する「サーバーの好きな名前」は自己申告制で
サーバー側からは事前に知りようがないため、SANに載せる対象は必ず一意に
定まるIPアドレスのみにしている。これに合わせて、`setup-aqualink.ps1`も
HTTPS接続時だけ、hostsファイルの好きな名前ではなくIPアドレス直指定で
`net use`するように変更した(平文HTTPは従来通り好きな名前のまま)。

### 発見したバグ2: SAN拡張を追加したのに証明書のバージョンがv1のまま

上のSAN追加後、今度は証明書取得の段階で.NET側から
`"Certificate 'AquaLink' is corrupted."`という例外が出るようになった。
`openssl x509 -text`では特にエラー無く表示されていたため一瞬混乱したが、
よく見ると`Version: 1 (0x0)`のままだった。**X.509の拡張フィールド
(SAN含む)はv3(値2。バージョン番号は0始まり)でなければ構造上許されない**
にもかかわらず、`X509_new()`の既定であるv1のままSAN拡張だけ追加した
不正な証明書になっていた。opensslの表示は寛容で問題を見逃していたが、
.NETの`X509Certificate2`は仕様に厳格で、この不整合を「壊れている」と
即座に拒否していた。`X509_set_version(x509, 2)`を拡張追加より前に
明示的に呼ぶことで解決。

### 検証

- 修正後、母艦の`pwsh`から実機のiBookに対し、証明書検証を**バイパスせず
  フルに有効にした状態**でTLSハンドシェイクを試したところ、エラーは
  `UntrustedRoot`(信頼ストア未登録、想定通り)のみになり、ホスト名不一致や
  証明書破損のエラーは完全に消えたことを確認してから、Windows実機での
  検証に進んだ
- Windows実機で`connect-aqualink.bat`を実行し、証明書の自動信頼・
  `net use`(`@SSL@ポート`形式)とも成功、`Z:`ドライブが表示され、
  実際にiBookのDocumentsフォルダの中身が見え、画像ファイルの双方向
  コピーまで確認できた

これで、当日の朝から始まったWindows接続の一連の不具合(スマートアプリ
コントロール、hosts部分一致、ポート未指定、`AuthForwardServerList`の
書式誤り、HTTPSチェックボックスの誤操作、共有名の思い違い、管理者権限
実行、証明書のSAN欠如、証明書バージョン不整合)が、平文HTTP・HTTPSの
両方で実機確認まで完了した形で全て解消した。

## v0.5.23→v0.5.24: 証明書のSANをIPアドレスからBonjourホスト名に変更(DHCP再発バグの修正)

v0.5.23のHTTPS対応は実機で問題無く動いていたが、2026-10-04、依頼者が
各種テストの最中にルーターを再起動したところ、iBookのIPアドレスが
DHCPで変わり(`192.168.11.7` → `192.168.11.12`)、**全く同じ「システム
エラー1244」が何もしていないのに再発した。**

### 原因: 証明書のSANに「変わり得る値」を使っていた

v0.5.23の時点でのSANは、証明書生成時点でのMacのLAN側IPアドレスを
`IP:192.168.11.7`のような形式で埋め込む方式だった。これはSAN欠如
バグ(v0.5.23の節を参照)への対策としては機能したが、**IPアドレス自体が
DHCP環境で変わり得る値である**という、より根本的な問題を内包していた。
ルーター再起動以外にも、有線LAN⇄Wi-Fiの切り替えだけでも同じ条件
(インターフェースが変わりIPも変わる)が発生し、同じ症状を再現できた。

症状がわかりにくいのは、Windows側の「証明書は信頼済みか」の事前
チェック自体は証明書のフィンガープリント比較のみで、ホスト名検証を
意図的に無効化して行っているため「trusted」と表示されてしまう点。
実際にSANの不一致が検出されるのは、`net use`本体がSchannel経由で
本物の検証を行うタイミングであり、ここで初めて1244として表面化する。

### 対策: SANをMacの安定したBonjourローカルホスト名に変更

証明書のSANに使う値を、IPアドレスから**`SCDynamicStoreCopyLocalHostName()`
で取得できるMacのBonjourローカルホスト名**(例: `iBook-G4.local`。
「システム環境設定 > 共有」のコンピュータ名から自動生成される)に
変更した。この名前はネットワークの物理的な構成(IP、インターフェース)
が変わっても変化しないため、ルーター再起動やWi-Fi⇄有線の切り替えに対して
耐性がある。

変更範囲:
- `LocalWebDAVServer.m`: SAN生成ロジックを`IP:`形式から`DNS:`形式に変更
  (新規`AQLocalBonjourHostname()`。`SystemConfiguration.framework`の
  リンクが追加で必要になった)
- `AppDelegate.m`: 「Windows用接続ガイド」の「サーバーの名前」欄が、
  HTTPS使用時は自由入力ではなくこのBonjour名をそのまま案内するように
  変更(`GetBonjourHostname()`。証明書のSANと名前が一致していないと
  Windows側の検証を通らないため)。共有開始後の接続案内メッセージも、
  HTTPS時はIPではなくこの名前を表示するよう変更。ガイド内の項目番号も、
  スクリプトの実際の質問順(IP→ポート→HTTPS→サーバー名)に合わせて
  振り直した(従来はズレていた)
- `setup-aqualink.ps1`: HTTPS接続時もIPを直接指定するのではなく、
  `$ServerName`(=案内されたBonjour名)で`net use`するように変更。
  IPアドレスはhostsファイルでの名前解決にのみ使われる形になり、
  平文HTTP/HTTPSの扱いがほぼ統一されてコードも簡略化された

### 検証

母艦から`curl`で、証明書検証を**バイパスせずフルに有効にした状態**で
Bonjour名(`iBook-G4.local`)へTLS接続し、ホスト名不一致エラーが出ず
`SSL certificate verify ok`になることを確認(`--cacert`で自己署名証明書を
明示的に指定し、信頼チェーンの問題だけを切り離した状態でホスト名検証の
正しさのみを確認した)。続けてWindows 11実機・M2 MacBook Air実機の
両方から、Bonjourホスト名を使った接続が成功することを確認した。

さらに後日、PowerBook G4(iBookとは別のPPC実機)にも同じビルドを入れて
Windows接続を再検証し、問題無く繋がることを確認した。

**教訓:** 証明書のSAN/CNには、ネットワーク構成の変化に対して安定な
識別子を使うべきで、IPアドレスのような「環境によって変わり得る値」を
使うと、たとえその場では正しく動いても、環境が変わった瞬間に同じ症状の
バグとして再発する。

## v0.5.24→次版(未リリース): 終了時のマウント後始末、FSMount方式への切り替え、見張り役

ブランチ`fix/mount-cleanup-on-quit`(コミット`3747099`・`ecc9957`・`38b94f5`)。
iBook G4(Tiger 10.4.11)実機で検証済み。リリースは使用感テストの完了待ち。

### libsmb2を6.3.2に更新(セキュリティ修正)

AquaLinkはSMBのクライアント側なので、接続先(NAS)からの細工された応答で
範囲外読み書きを起こされる種類の脆弱性が該当する(CVE-2025-57632ほか、2026年にも
複数)。本家は2026-10-21の`libsmb2-6.3.2`で修正済み。ただし**CVE番号ごとの照合は
していない**ので、「全CVEに対応済み」とは言えない。

注意: `libsmb2-6.x`のタグは2024年12月にmasterから分かれた別系統で、masterで
直った32bit向けの修正が入っていない。6.3.2をそのまま32bit PPCでビルドすると
NTLMv2認証が失敗する。そのため次のパッチを`smb3/`に追加した(既存の
`libsmb2-ppc-sessionid-endian-fix.patch`と併用)。

- `libsmb2-32bit-time_t-truncation-fix.patch`: NTLMv2のタイムスタンプ(WindowsのFILETIME)が
  32bitの`time_t`で切り詰められ、認証に失敗していた(master `9119f85f`相当)
- `libsmb2-32bit-empty-user-fix.patch`: 32bitビルドで空のユーザー名を渡すとNTOWFv2が
  範囲外読み取りでクラッシュする(master `2832fb4c3b`相当)
- `libsmb2-ppc-gcc4-t_socket-redefinition-fix.patch`: gcc 4.0.1で`t_socket`の
  typedef重複エラーになるのを回避

**PPCPortsの`devel/libsmb2`を単純に`libsmb2-6.3.2`タグへ上げてはいけない。**
`time_t`の修正が外れ、32bit PPCで同じ認証失敗が起きる。

### 症状: マウント中に終了すると、取り出せないアイコンが残った

マウントしたままAquaLinkを終了すると、応答するサーバーの無いボリュームが
デスクトップに残り、Finderから取り出せなかった。次にマウントすると名前が
「ダウンロード 2」になった。原因は、`mount_webdav`(setuid root)が作ったマウントが
root所有になり、**素のTigerでも一般ユーザーの`umount`が`EPERM`で失敗する**こと
(以前は非公式パッチ当ての10.6.8だけの問題と考えていたが、そうではなかった)。

対策(`3747099`):

- 取り外し用のsetuid rootヘルパー(`aqualink-umount-helper`)の準備を、**最初の
  マウント時**に済ませる(管理者パスワードは1回だけ。準備をキャンセルしたら
  マウントしない=外せないマウントを作らない)
- 終了時はまず取り外し、外れたことを確認してからサーバーを止める。外せなければ
  終了を中止し、マウントは使えるまま残す
- ログアウト・再起動・システム終了(`NSWorkspaceWillPowerOffNotification`、または
  理由属性`'why?'`付きの終了Apple Event)では、ダイアログを一切出さず、終了も止めない。
  作業を終えた人のシャットダウンを止めるほうが害が大きいため
- 起動時に、前回のAquaLinkが残したマウント(`127.0.0.1:8090〜8099`からで、誰も
  応答していないもの)を探し、同じポートで後始末用サーバー(`drainOnly`)を応答させて
  から外す

### FSMountServerVolumeSyncへの切り替え(Finderの再起動を不要に)

ヘルパーの`unmount(2)`で外してもFinderに通知が届かず、デスクトップとサイドバーに
アイコンが残った。`killall Finder`以外に効く手段が無く、取り外すたびにFinderが
再起動して画面が消えるのが不評だった。

`mount_webdav`を直接実行したマウントはDiskArbitrationに登録されないため、
`diskutil unmount`は使い方を表示するだけで、`FSUnmountVolumeSync`はrootでも`-47`で
失敗する。そこで、Finderの「サーバへ接続」と同じ`FSMountServerVolumeSync`で
マウントするように変えた(`38b94f5`)。実機で確認したこと:

- **Finderの取り出し(三角ボタン)が使えるようになる。** その際、管理者パスワードを
  聞かれる(権限`system.volume.unmount`。既定で5分間は再入力不要)
- ヘルパーがrootで`FSUnmountVolumeSync`を呼ぶと、**パスワード無しで外れ、Finderの
  再起動も要らない**
- ボリューム名はURLの最後の要素で決まる。そのため`http://127.0.0.1:<ポート>/<共有名>/`を
  マウントし、`WebDAVServer`の`setPathPrefix:`で先頭の共有名を取り除いてNASへ渡す

ヘルパーの終了コード: `0` = `FSUnmountVolumeSync`で外れた(Finderへ通知済み)、
`3` = `unmount(2)`で外れた(Finderの表示は古いまま)、`1` = 失敗、`2` = 引数が不正。

### [重大] Finderの三角ボタンでiBook全体が固まった(NFC/NFDの不一致)

切り替え直後の版で、三角ボタンを押すとiBook全体が固まり、電源ボタンでの強制再起動が
必要になった。ログでは`webdavd`が接続拒否(error 61)を出し、`diskarbitrationd`が
AquaLink・Finderを含む全アプリを「応答なし」と記録していた。

原因: **`FSRefMakePath`と`fileSystemRepresentation`は濁点を分解した形(NFD)の
UTF-8を返す**(「ダ」`e3 83 80` →「タ」+「゛」`e3 82 bf e3 82 99`。実機で確認)。
マウント一覧の記録(`f_mntonname`)とは形が違うため、`strcmp`で比べていた
`AQIsMountPoint`が、マウント中なのに「外れた」と誤判定した。その結果、AquaLinkは
**マウントが生きたままサーバーを止め**、応答先の無いマウントができて全体が固まった。

対策:

- `AQIsMountPoint`は両方を`precomposedStringWithCanonicalMapping`(NFC)にそろえて比べる
- 念のため、サーバーを止める3か所(アプリの外で外れたことに気づいた時、
  「取り外す」の時、マウント失敗時)で、パスとは別に**そのポートからのマウントが
  OSのマウント一覧に残っていないこと**を確かめ、残っていれば止めない

**教訓:** 日本語を含むパスを比べる時は、どちらかの文字列がNFDで来る前提で、
必ず正規化してから比べる。パスの比較を「サーバーを止めてよいか」の唯一の
根拠にしない。

### Cmd-Qで約10秒固まった(DiskArbitrationとの待ち合い)

`FSMountServerVolumeSync`で作ったボリュームを外す時、DiskArbitrationはAquaLink自身にも
「外してよいか」を問い合わせる。終了処理はメインスレッドで動いており、ヘルパーの完了を
sleepで待っていたため、問い合わせに答えられず互いに待ち合いになった
(`diskarbitrationd`が「AquaLink not responding」を記録)。約10秒の時間切れの後、
通知の無い`unmount(2)`に落ちて「Finderを再起動しますか」が出ていた。
「取り外す」ボタンは裏のスレッドで動くので起きなかった。

対策: メインスレッドで子プロセスを待つ時は、待っている間もランループ
(`NSDefaultRunLoopMode`)を回す(`AQWaitForTask`)。

**Tigerの罠:** メインスレッドの判定に`+[NSThread isMainThread]`を使ったら、
コンパイルは警告だけで通ったが、これは10.5以降のAPIでTigerには無い
(実行すると例外になる)。Tigerにもある`pthread_main_np()`に置き換えた。

### 強制終了後にアイコンをクリックするとFinderが固まった → 見張り役

AquaLinkが強制終了やクラッシュで消えると、応答するサーバーの無いマウントが残る。
その状態でアイコンをクリックするとFinderが固まり、Finderを再起動しても新しいFinderが
すぐ同じボリュームに触るのでまた固まる。実機では電源ボタンでの再起動が必要になった。
起動時の後始末は、AquaLinkを起動し直すまで働かない。

対策: ヘルパーに**見張り役モード**(`--watch <ポート>`)を追加し、マウント成功直後に
起動する。

- AquaLinkの終了を`kqueue`(`EVFILT_PROC`/`NOTE_EXIT`)で待つ。2秒ごとにマウントの
  有無も確かめ、普通に取り外された後なら何もせず終了する
- AquaLinkが消えた時にマウントが残っていれば、同じポートで後始末用サーバーと同じ応答
  (OPTIONS→DAV対応、PROPFIND→空のフォルダ、それ以外→503)を返してから、
  `FSUnmountVolumeSync`で外す(Finderへも通知される)
- ネットワークからの要求を読む部分は`fork`した子プロセスで、root権限を捨ててから動かす
- 対象は、OSのマウント一覧で`http://127.0.0.1:<ポート>/`からの`/Volumes/`配下の
  webdavマウントと確認できたものだけ(ポートは8090〜8099に限定)。マウント先は
  パス文字列ではなくOSの記録から取る(NFC/NFDの罠を避けるため)

### 既知の問題: 起動直後の最初の接続がタイムアウトする

AquaLinkを起動してすぐに「接続」を押すと「接続エラー、タイムアウトしました」と出るが、
もう一度押せば接続できる。依頼者の判断で、小さな問題として今回は修正しない。原因は未調査。

### 検証(iBook G4 / Tiger 10.4.11、共有名「ダウンロード」)

| 操作 | 結果 |
|---|---|
| マウント/アプリの「取り外す」 | ✅ Finderの再起動なし |
| Finderの三角ボタン | ✅ 固まらない(管理者パスワードを1回聞かれる) |
| Cmd-Q | ✅ すぐ終了し、アイコンも消える |
| 強制終了 | ✅ 見張り役が代わりに片付け、アイコンが自動で消える |
| ログアウト/システム終了 | ✅ ダイアログ無しで進む(FSMount切り替え前の版で確認) |

## v0.5.25→v0.5.26: 画面の見直し、転送中に固まる・黙って落ちる問題の修正

### 画面の見直し(ブランチ`ui-refresh`、コミット`aab15d6`)

メイン画面と共有画面を、AquaのHIGの数値(余白20px、右揃えのラベル、標準の押しボタン)で
作り直した。接続欄を2行にまとめ、SMB3暗号化のチェックは「オプション...」シートへ移動。
一覧は「名前・更新日時・サイズ」の順で、初回は更新日時の新しい順(転送したファイルが
すぐ上に見えるため)。並べ替えと列の並び・幅は次回の起動でも保たれる。
共有画面では共有状態と接続先アドレスを表示し、起動時に自動で共有を再開した場合に
アドレスが出なかった不具合も直した。英語表示で「▲ Up」が化ける問題も修正
(gcc 4.0は`@"..."`内の非ASCII文字を壊す)。

### 症状1: NAS→Finderへのドラッグで約1分固まり、進捗も出なかった

72.5MBのファイルをAquaLinkの一覧からデスクトップへドラッグすると、約1分レインボー
カーソルが出たまま固まり、止まった瞬間にアイコンが現れた。原因は、ファイルプロミスの
コールバック(`namesOfPromisedFilesDroppedAtDestination:`、メインスレッド)の中で
ファイル全体をメモリに読み込んでから書き出していたこと。

対策:
- コールバックではファイル名だけを先に返し、実際の転送はバックグラウンドスレッドで行う
  (ファイルプロミスはこれで正しく動き、Finderには書き終えた時点でアイコンが現れる)
- メモリに溜めず64KBずつディスクへ書く。書き終わるまでは隠しファイル
  `.名前.aqualink-part`に書き、成功したら本来の名前に変える(失敗しても中途半端な
  ファイルが残らない)
- アップロード(Finder→AquaLink)も同様に、ファイル全体を読み込まず64KBずつ送る
- `smb2Lock`はチャンク1つごとに取り直す(転送中もフォルダ移動やマウントが止まらない)。
  転送中に再接続された時に古いファイルハンドルを使わないよう、接続の世代番号
  (`smb2Generation`)で見分ける
- ステータス欄に「ダウンロード中: 名前 35% (25.3 MB / 72.5 MB)」を表示し、その右に
  転送中だけ進捗バーを出す(出している間はステータス欄をその分縮める)
- 転送中の終了は止める(ログアウト・システム終了は従来どおり止めない)

### 症状2: 同じ操作の1回目に、AquaLinkが痕跡を残さず落ちた

クラッシュログ(`~/Library/Logs/CrashReporter/`)にもconsole.logにも何も残っていなかった。
直前にiBookがスリープから復帰しており、スリープ中にNASが切ったSMB接続へlibsmb2が
書き込み(`writev`)、SIGPIPEで終了したと推定(SIGPIPEによる終了はTigerのクラッシュ
レポーターが記録しない)。AquaLinkもlibsmb2もSIGPIPEへの対策をしていなかった。
`main.m`で`signal(SIGPIPE, SIG_IGN)`を設定し、書き込みはEPIPEのエラーとして返るように
した。共有機能(`LocalWebDAVServer`)で相手が転送を途中で打ち切った場合に落ちる危険も、
これで同時に塞がる。ログが無いため原因は推定で、再現による確証は取れていない。

### 検証(iBook G4 / Tiger 10.4.11)

| 操作 | 結果 |
|---|---|
| 72.5MBをNAS→デスクトップへドラッグ | ✅ 固まらず、進捗の数字とバーが動いて成功 |
| 画面を閉じてスリープ→復帰直後に同じ転送 | ✅ 落ちずに成功 |
| 長いファイル名での表示 | ✅ 数字は隠れるが、ウィンドウを横に広げれば見える |

## v0.5.26→v0.5.27: 現代のMacからiBookの共有へ送ると失敗・中身0バイトになる問題

### 症状

M2 MacBook Air(macOS 27)のFinderでiBookの共有(`LocalWebDAVServer`)をマウントし、
ファイルを送ると、数MB以上は「操作を完了できません (-36)」で失敗した。100KB程度の
小さなファイルは成功したように見えるが、**中身が0バイト**になっていた。AquaLinkや
NAS経由(SMB)では同じファイルが1秒で送れる。

### 原因: Transfer-Encoding: Chunked に未対応だった

現代のmacOSのWebDAVクライアントは、PUTの本文をサイズに関係なく
`Transfer-Encoding: Chunked`(Content-Length無し)で送ってくる。サーバーは
Content-Lengthしか見ていなかったため、本文を0バイトとして`201 Created`を返し、
送信途中で接続を切っていた。Finderは失敗とみなして一度やり直し、それでも失敗すると
ファイルを削除する。

母艦で`LocalWebDAVServer.m`だけをclangでビルドした検証用サーバー(127.0.0.1)を
Finderでマウントし、リクエストを記録して再現・特定した。iBookが無くても現代の
macOSクライアントの挙動を観察できるので、今後も使える方法。

### 対策

- Chunked と Content-Length の両方を扱う本文読み込みを実装(`readBodyFromSocket:`)。
  Content-Lengthは64bitで扱う(以前は`int`で、2GBを超えると壊れた)
- PUTの本文はメモリに溜めず、隠しファイル`.名前.aqualink-part`へ直接書き、成功したら
  本来の名前に変える
- GETもファイル全体をメモリに読まず、64KBずつ送る
- PUT以外の本文(XML)は1MBを上限にメモリへ読む。認証前に大きな本文を読まない
- `Expect: 100-continue`に応答する

### 検証

| 条件 | 結果 |
|---|---|
| 母艦の検証サーバー: 100KB / 2MB / 20MB / 60MBのdmg | ✅ すべて成功、SHA-256一致(修正前は0バイト / -36) |
| 母艦の検証サーバー: 逆方向(60MBのdmgをMacへ) | ✅ 一致 |
| 認証なしのPUT | ✅ 401 |
| 実機: M2 Mac → iBook、76MBのzip | ✅ 成功 |
| 実機: iBook → M2 Mac、730MB | ✅ 成功(Finderの進捗は8.4MBで止まって見え、取り込み完了で一気に終わる。macOSのWebDAVクライアントの仕様) |

### 転送が始まるまで約30秒待たされた件 → IPv6の待ち受けとKeep-Aliveで解消

Finderはファイル1つのコピーで数十回リクエストを送るが、サーバーは毎回接続を切っていた。
1回あたり次の2つがかかり、合計で30秒前後になっていた。

- `iBook-G4.local`はIPv6のアドレスも返すのに、サーバーはIPv4でしか待ち受けていなかった。
  Macは毎回IPv6で失敗してからIPv4へつなぎ直す(約0.2秒)
- HTTPSの鍵交換(G4で約0.14秒)

対策:
- IPv6でも待ち受ける(`IPV6_V6ONLY`の別ソケット)。IPv6のアドレスはNATに守られず
  インターネットから直接届き得るので、リンクローカル・ULA・iBook自身と同じ/64の
  相手だけを受け付け、それ以外は即座に切る(`AQIsLANIPv6Peer`)
- Keep-Alive: 1本の接続で続けてリクエストを処理する。本文を読み切れなかった時、
  401、エラーで本文を読まずに返す時は、境目が分からなくなるので従来どおり切る。
  接続の受信バッファ(`pending`)はリクエストをまたいで引き継ぐ
- 受信・送信に待ち時間の上限を設けた(次のリクエストを待つのは15秒、リクエスト途中・
  送信中は60秒)。以前は途中で黙った相手をいつまでも待ち、スレッドが残り続けた

| 計測(M2 Mac → iBook、HTTPS) | 修正前 | 修正後 |
|---|---|---|
| TCP接続(`iBook-G4.local`指定) | 0.22秒 | 0.01秒(IPv6で直接つながる) |
| 2回目以降のリクエスト | 毎回約0.35秒 | 0.003秒(同じ接続を使い回す) |
| Finderで20MBを送る | 開始まで約30秒待つ | 4.6秒で完了、MD5一致 |
| Finderで60MBのdmgを送る | 同上 | 12.1秒で完了、MD5一致 |
| 同じLAN内のグローバルIPv6アドレスから | — | 接続可 |

転送速度は約5MB/秒で、HTTPSの暗号処理をG4のCPUで行う分が上限になっていると見ている。

**検証環境についての注意:** 母艦の検証サーバーで2回目以降の`mount volume`が、macOS側の
マウント補助(`NetAuthAgent`)が応答しないまま止まる現象が起きた。修正前の版でも同じように
止まったので、サーバー側の問題ではない。NetAuthAgentを終了させても再発したため、
この時は実機のiBook相手の計測に切り替えた。

### アップロードの失敗理由を表示する(iBook→Windowsの共有で発覚)

iBookからWindowsの共有へ送ると、Finder経由では「項目名が長すぎるか、無効な文字を
含んでいます」、AquaLinkのウィンドウ経由ではステータス欄が一瞬変わるだけで、送れなかった。

- 本当の原因はWindowsが返した`STATUS_ACCESS_DENIED`(共有のアクセス許可が既定の
  「Everyone: 読み取り」のままだった)。AquaLinkの不具合ではない
- Finderには`WebDAVServer`の500しか伝わらず、見当違いの文言になる
- ウィンドウ経由では「アップロードに失敗しました」が、直後の一覧の再読み込みで
  「N 件」に上書きされて一瞬で消えていた(こちらはAquaLinkのバグ)

対策: 再読み込み後も失敗の文言を残す(`statusAfterReload`)。libsmb2のエラー文字列を
「詳細」として表示し、`STATUS_ACCESS_DENIED`は「この共有フォルダに書き込む権限が
ありません」と説明する。ウィンドウ経由・Finder経由のどちらも、理由をconsole.logに残す。

### 検証(v0.5.27、iBook G4 / Tiger 10.4.11)

| 操作 | 結果 |
|---|---|
| M2 Mac → iBook(Finder、HTTPS): 20MB / 60MBのdmg / 76MBのzip | ✅ |
| iBook → M2 Mac: 730MB | ✅ |
| Windows → iBook(`aqualink-windows-setup`実行後): 700KB / 40MB | ✅ 一瞬で完了 |
| iBook → Windowsの共有(権限が読み取りのみ) | ✅ 「書き込む権限がありません」と表示 |
| iBook → Windowsの共有(Windows側でフルアクセスに変更後) | ✅ 72MBが約40秒 |

## v0.5.27→v0.5.28: ×ボタンで終了せず、隠れるだけにする

これまでメインウィンドウの×を押すとアプリごと終了し、Finderのマウントが外れ、
「このMacを共有」も止まっていた。マウント後は画面を片付けたいだけなのに、押し間違いで
接続まで切れてしまう。また、メニューバーを手組みしているため「隠す」の項目が無く、
⌘Hが効かなかった。

- メインウィンドウの×は、閉じずに⌘Hと同じ「隠す」にした(`windowShouldClose:`で
  `[NSApp hide:]`を呼び、`NO`を返す)。Dockアイコンのクリックや⌘Tabで、OSの標準動作
  としてそのまま戻る
- アプリケーションメニューに「AquaLinkを隠す」(⌘H)を追加した
- 終了は⌘Qかメニューの「AquaLinkを終了」だけ。マウントを外してから終了するのは従来どおり
- 共有設定など、ほかのウィンドウの×は従来どおりそのウィンドウだけを閉じる
- 隠れている間に接続の失敗などの警告が出る時は、自動で表示に戻す(`unhideForAlert`)。
  見えない警告が返事待ちのまま止まるのを防ぐため

### 検証(v0.5.28、iBook G4 / Tiger 10.4.11)

| 操作 | 結果 |
|---|---|
| × / ⌘H | ✅ 隠れるだけで、プロセスは残る |
| Dockアイコンをクリック | ✅ 元のウィンドウが戻る |
| 隠れている間の「このMacを共有」 | ✅ 待ち受けは続く |
| 隠れている間に接続が失敗 | ✅ 前に戻って警告が出る。OKの後も表示されたまま |
| マウント → × → Finderでコピー → ⌘Q | ✅ コピーでき、終了時にマウントも外れる |
