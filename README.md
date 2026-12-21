# cygmmbd.dll - Cygwin wrapper for MakeMKV libmmbd64.dll

`cygmmbd.dll` は、64-bit Cygwin 用の DLL です。MakeMKV 付属のネイティブ
Windows DLL `libmmbd64.dll` と同じ 49 個の API (`aacs_*`, `bdplus_*`, `mmbd_*`)
をエクスポートし、パスを受け取る関数をフックして Cygwin 形式のパスを
Windows 形式に変換してから、本物の `libmmbd64.dll` に転送します。

本物の `libmmbd64.dll` は `LoadLibraryW()` / `GetProcAddress()` で動的に
ロードします。MakeMKV や `libmmbd64.dll` 自体には手を入れません。

## パス変換

主な変換規則は次のとおりです。

| 入力 (Cygwin) | 出力 (本物の libmmbd64 に渡す値) |
| --- | --- |
| `/dev/sr3` (この PC では E:) | `E:` |
| `/dev/sr0` (この PC では D:) | `D:` |
| `/dev/scd2` (この PC では G:) | `G:` |
| ドライブレターのない `/dev/srN` | `\\.\CdRomN` (フォールバック) |
| `/cygdrive/e/disc.iso` | `E:\disc.iso` |
| `/home/yano/foo` | `C:\cygwin64\home\yano\foo` など |
| `iso:/cygdrive/e/disc.iso` | `iso:E:\disc.iso` |
| `file:/cygdrive/e/BDMV` | `file:E:\BDMV` |
| `dev:/dev/sr3` | `dev:E:` |
| `E:` / `E:\` / `D:\foo` / `C:/foo` | 変更しない |
| `disc:9999` | 変更しない |
| `NULL` | 変更しない |

* `/dev/srN` と `/dev/scdN` は、Cygwin の固定マッピング
  (`/dev/sr3` -> `\Device\CdRom3`) に従って CD-ROM インデックス N を求め、
  `QueryDosDeviceW()` でその NT デバイスに割り当てられている Windows の
  ドライブレター (`E:` など) を探して変換します。
* MakeMKV/libmmbd のエンジンは `\\.\CdRom3` をデバイスとして認識せず
  オープンに失敗しますが、ドライブレター (`E:` または `E:\`) なら
  デバイスとして認識します。そのため、通常は `\\.\CdRomN` ではなく
  ドライブレターを渡します。
* ドライブレターが割り当てられていない CD-ROM デバイスに限り、
  `\\.\CdRomN` にフォールバックします。
* それ以外の POSIX パスは Cygwin の `cygwin_conv_path()` で Windows パスに
  変換します。
* `mmbd_open()` のロケータ (`iso:`, `file:`, `dev:`, `disc:`) にも対応しています。
* フック対象は `aacs_open()`, `aacs_open2()`, `aacs_open_device()`,
  `mmbd_open()`, `bdplus_init()` のパス引数と、`aacs_open*()` の
  `keyfile_path` 引数です。`libmmbd64.dll` には `open` という名前の
  エクスポートはなく、libbluray はこれらの API を呼び出します。

## Cygwin から起動した場合の環境変数

Cygwin の shell から起動したプロセスでは、Win32 側の環境ブロックから
`TEMP`, `TMP`, `USERPROFILE`, `APPDATA`, `LOCALAPPDATA`, `ComSpec` などの
標準変数が抜け落ちています (Cygwin の POSIX 環境には存在します)。

そのまま本物の `libmmbd64.dll` を呼ぶと、`libmmbd64.dll` が
`CreateProcessW()` でバックグラウンドの `makemkvcon64.exe` を起動した際に
その不完全な環境を継承し、ハンドシェイクがタイムアウトします。その結果
`aacs_init()` が `NULL` を返し、`aacs_open_device(NULL, ...)` が `-6` を返します
(ユーザーに見えるエラーは `aacs_open() failed: -6!`)。

`cygmmbd.dll` は本物の `libmmbd64.dll` を呼び出す前に、Cygwin 側の環境に
ある値から Win32 側で不足している標準環境変数を補完します。Win32 側に
既に存在する変数は上書きしません。`TEMP`/`TMP` は `%LOCALAPPDATA%\Temp`
(なければ `/tmp` の Windows パス) を使います。

## ビルド

64-bit Cygwin の shell で:

```sh
cd /home/yano/libmmbd-wrapper
make
```

生成物:

* `cygmmbd.dll` - 本体
* `cygmmbd-0.dll` - `cygmmbd.dll` のコピー。現在の Cygwin 版 libbluray の
  `dl_posix.c` パッチは `dl_dlopen(name, "0")` に対して `<name>-0.dll` を
  探すため、実際に `dlopen()` されるのはこちらです。

`make install` で `/usr/bin` に両方をコピーできます (既定では実行しません)。

## 使い方 (Cygwin 版 libbluray)

```sh
cd /home/yano/libmmbd-wrapper
make install
export LIBAACS_PATH=/usr/bin/cygmmbd
export LIBBDPLUS_PATH=/usr/bin/cygmmbd
```

現在の Cygwin 版 libbluray では、`LIBAACS_PATH` / `LIBBDPLUS_PATH` に
拡張子なしの名前を設定すると、`libbluray` が `-0.dll` を付けて
`dlopen()` します。上の設定では `/usr/bin/cygmmbd-0.dll` がロードされます。
(`LIBAACS_PATH=/usr/bin/cygmmbd.dll` と書くと
`/usr/bin/cygmmbd.dll-0.dll` を探してしまうので注意してください。)

本物の `libmmbd64.dll` は次の順番で探します。

1. 環境変数 `CYGMMBD_LIBMMBD_PATH` (POSIX パスでも Windows パスでも可)
2. `cygmmbd.dll` と同じディレクトリの `libmmbd64.dll`
   (`/usr/bin` にインストールした場合は `/usr/bin/libmmbd64.dll`)
3. Windows の通常の DLL 検索順 (`libmmbd64.dll`)
4. `C:\Program Files (x86)\MakeMKV\libmmbd64.dll` など MakeMKV の既定の
   インストール先

デバッグ時は `CYGMMBD_DEBUG=1` を設定すると、ロードした本物の DLL と
パス変換の内容を stderr に出力します。

```sh
CYGMMBD_DEBUG=1 LIBAACS_PATH=/usr/bin/cygmmbd LIBBDPLUS_PATH=/usr/bin/cygmmbd your-player /dev/sr3
```

`CYGMMBD_LIBMMBD_PATH` を使う例:

```sh
export CYGMMBD_LIBMMBD_PATH=/usr/bin/libmmbd64.dll
```

## 注意

* 64-bit Cygwin 専用です (`libmmbd64.dll` に合わせています)。
* 本物の `libmmbd64.dll` がロードできない場合、各関数は `NULL` や負のエラー値を
  返します。また `bdplus_get_code_date(NULL)` は `-1` を返すので、libbluray が
  誤って libmmbd と判定することはありません。stderr にエラーメッセージが出ます。
* `aacs_set_fopen()` などのコールバック登録関数は、本物の `libmmbd64.dll` に
  そのまま転送します (本物側では実質 no-op です)。
* MakeMKV 側が「You are trying to start MakeMKV evaluation from a
  third-party application. Please launch MakeMKV if you would like to start the
  evaluation period.」と出す場合は、MakeMKV の評価期間が未開始です。
  MakeMKV GUI を一度起動して評価を開始するか、ライセンスを設定してください。
