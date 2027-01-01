# Calendar, window placement and shell touch controls

**Calendar** reads the DOS date when it opens and when you tap Today. It
highlights that day in the viewed month. Previous and Next change the month,
and the titlebar Menu also changes the year. The app supports 1980–2099 and
Gregorian leap days. The date comes from the native driver's real-mode clock
tick outside its client gate.

The `+` title control maximizes a session and `=` restores it. The placement
control to its left cycles through left, right and original geometry. On a
640-pixel PEGC desktop the minimum client widths require some overlap. The
original position and dimensions are saved per slot and discarded on reuse.
Calendar and Clock menus show disabled and checked commands where applicable.

The terminal's Run prompt offers Enter and Esc buttons for touch users. The
32-bit shell offers Cancel and EOF buttons that send the same input as Ctrl+C
and Ctrl+D. Use the normal on-screen keyboard for the text of a command.

KSH32 supports up to five stages if enough memory is available. The shell
also needs its own execution slot. This example uses four slots.

```text
KTOOL32.EXE cat <IN.TXT | KTOOL32.EXE upper | KTOOL32.EXE wc >COUNT.TXT
```

`wc` reports LF-delimited lines, ASCII-whitespace-delimited words and bytes.
Redirection uses the same revision check and transaction as other Work
writes. All stages must exit successfully before it publishes a destination.
A failed stage or insufficient slots retains the original.

Prefix a command or pipeline with `bg` to run it in the background, including
Work redirection. `jobs` lists tokens, progress and results. `wait N` collects
a result and updates `status`. `cancel N` stops that job. The job table grows
as needed. Start a session service with `service start COMMAND` and find its
token using `service list`. Stop it with `service stop N`. Exit and End reclaim
all jobs and services. `k32_stderr_write` displays application diagnostics
in the child's private console while stdout follows the pipeline or redirection.
See the [KSH32 reference](../kproc/README.md#ksh32) for examples and limits.

Independent process receivers may admit one currently live sender token
through `k32_message_allow_peer`. Passing zero revokes future sends. The same
64-byte message and 16-message recipient queue limits apply. The grant identifies the
current process token. Parent ownership controls waiting, cancellation and
pipe inheritance.

The private V86 DOS console implements INT 21h/AH=0Ch (flush and selected
input). For a blocking read, keys arriving after the flush reach the same
call on resume. The flush is confined to the calling VM's queue.

## D13 デスクトップ操作

タイトルバーをほぼ同じ位置で 0.5 秒以内に 2 回タップすると、最大化と元の大きさを切り替えます。ドラッグすると判定を取り消します。下部の 1～4 で作業スペースを選択できます。配置データ v2 ではモードの bit 5 と panes の bit 3 にスペース番号の上位ビットを保存します。既存の 2 面の配置も読み込めます。

Kuma メニュー（Ctrl+Shift+K）を開いてから、次のキーを押します。

| キー | 操作 |
|---|---|
| 1～4 / 5～8 | 面の選択 / 手前のアプリを指定の面へ移動 |
| W | サムネイルで窓を選択（矢印と Enter またはタップ） |
| J / L | 同じ面の表示中アプリを逆順 / 順に切替 |
| X / Z | 最大化・復元 / 最前面固定・解除（金色の印、同時に 1 枚） |
| F / E / I / C / Y / P | Files / Editor / Image / Calculator / Calendar / Packages |

### 長押しと窓の切替

タスクバーを長押しすると現在の面のウィンドウを 6 枚ずつ表示します。最小化した窓もタップで復帰します。サムネイルは一覧を開いた時点の親ウィンドウを縮小したものです。常時更新は行いません。一覧を閉じると縮小画像の領域を解放します。空きメモリが少ない場合もタイトルで選択できます。

タイトルバーの長押しでその窓の配置メニュー、デスクトップの余白の長押しで Kuma メニューを開きます。Editor や Files の本文では従来のアプリ別メニューを優先します。長押しを使わずに操作するには、Kuma メニューの「Desktop」または「Switch windows」を選択します。

### テキスト交換

webnp2 とのテキスト交換は KGCLNT01 v1 の先頭 84 バイトを保ち、続く 3 個の little-endian u32 に KXT1、arena 内の 4 KiB ページ番号、長さ（最大 1024 バイト）を公開します。利用者が操作したときだけホストがゲスト停止中の同期処理で本文、長さの順に更新します。アプリの読書きは従来の KG_CLIP_GET / SET を使用します。画像やファイルは対象外です。

### 前回のウィンドウと文書の復元

検証済み HDD で Settings の起動設定を **Last session** にします。Editor や Images で Work 内の文書を別々のウィンドウに開いて配置し、KGUI32 を通常終了します。次回の起動で、同じアプリの複数の窓を含めて手前から最大 16 枚を記録した順の逆に起動します。窓ごとに位置、整列方法、作業スペースを反映します。空きメモリが不足すると、起動できる窓数は少なくなります。

- 復元対象は電卓、時計、Files、Editor、Images、辞書、カレンダーです。Editor の TXT と Images の BMP は、開くか保存に成功した Work 内の相対パスを窓ごとに記録します。ドライブ直下や別ドライブのパスは保存しません。
- 終了時の保存確認は従来どおりです。「名前を付けて保存」が成功すると復元先を更新します。終了を取り消した場合は、その時点のセッションを確定しません。未保存の編集内容やダイアログ、カーソル位置は復元しません。
- 復元先のファイルが削除された場合はその窓に読み込みエラーが表示されます。空の Editor などから改めて開くことができます。ファイルの自動作成や上書きは行いません。
- 通常の配置では `WORK\KGUILAY.DAT` の v2 形式（624 バイト）を維持します。文書パスまたは同じアプリの複数の窓を保存するときだけ、同じファイルに KLS1 の拡張領域を追加します（合計 1848 バイト）。旧版の配置データも読み込めます。起動時は登録済みの対象アプリと Work 内の検証済みパスから要求を組み立てます。

### ショートカットとタスクバー

Ctrl+K でアプリを選び Ctrl+P でピン留めすると、デスクトップ左端に登録順でショートカットが表示されます（PEGC は最大 6 件、Cirrus は最大 10 件）。手前にある窓をよけてアイコンをタップします。Settings のデスクトップ設定ではタスクバーの上下と高さ（32 / 40 ピクセル）を変更できます。上に移すと Kuma と状態表示は下に移ります。

### webnp2 とのファイル交換

webnp2 から転送を開始すると Ctrl+Shift+K の後に U が送られ、KGFILES.EXE /LINK が起動します。ファイル名と転送方向を確認して Allow（Enter）か Cancel（Esc）を選びます。対象は Work 直下の英数字と下線の 1～8 文字に TXT / CSV / BMP / BIN の拡張子を付けたものです。1 件 1 MiB を上限として、受信時は新規ファイルだけを作ります。

KGCLNT01 の +96 に KFL1 があるときだけ、テキスト共有ページの +1024 にホスト要求、+2048 に Files の応答を各 1024 バイトで置きます。各メッセージは little-endian の u32（識別子、転送番号、要求または状態、オフセット、全長、FNV-1a 検査値）、名前 16 バイト、データ最大 984 バイトです。ファイル操作はゲストの I/O API を使い、中断時は一時書き込みを破棄します。実行中の HDD をブラウザから直接編集しません。

## DOSアプリの実行設定

F9の設定で「DOSアプリ」を選びます。一覧は設定済みの名前と代表例です。
未設定の名前には「-」が付きます。「新規」では名前欄に8.3形式の
EXE・COM名を入力できます。同名なら保存済みの値が表示されます。
CPU優先度、EMSとXMSの共通上限、文字画面をタップして切り替えます。
保存は次回起動から有効です。初期化は選んだ名前の有効な設定行だけを
WORK\DOSCFG.TXTから削除します。ファイルの上限は1023バイトです。
タスク画面のKiB表示は実行中のVM全体の使用量で、拡張メモリだけの上限とは異なります。
