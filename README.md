# hajimu_browser

WebDriver client for Hajimu · [v0.4.0](https://github.com/ReoShiozawa/hajimu_browser/releases/tag/v0.4.0) · [API](#api) · [技術資料](docs/usage.md) · [変更履歴](CHANGELOG.md)

ローカルで起動したWebDriverを介してブラウザを操作します。CSSセレクターで要素を指定します。

## 導入

[はじむ](https://github.com/ReoShiozawa/hajimu) v1.5.2 と最新の署名付き公式レジストリで確認しています。対象は macOS arm64、Ubuntu 24.04 x64、Windows x64 です。

```sh
# 新しいディレクトリでのみ初期化
hajimu pkg init
hajimu pkg add hajimu_browser
hajimu pkg audit
```

既存プロジェクトは初期化せず、更新時は `hajimu pkg update hajimu_browser` を実行します。名前が見つからない場合は[公式一覧の更新と実行環境の準備](https://github.com/ReoShiozawa/hajimu/blob/main/docs/PACKAGE_MANAGEMENT_V2.md)を確認してください。

| macOS | Ubuntu 24.04 | Windows・MSYS2 UCRT64 |
|---|---|---|
| `brew install json-c` | `apt install libjson-c-dev libcurl4-openssl-dev` | `pacman -S --needed mingw-w64-ucrt-x86_64-json-c mingw-w64-ucrt-x86_64-curl` |

ソースビルド用の開発ファイルも含みます。WindowsではUCRT64のbinをPATHに含めてください。

## 最初のプログラム

ブラウザと対応する ChromeDriver を用意し、chromedriver --port=4444 を別端末で起動してください。例は外部通信を伴い、ページの変更で結果が変わります。

[examples/quickstart.jp](examples/quickstart.jp) をプロジェクト直下で `hajimu quickstart.jp` として実行します。

```jp
取り込む "hajimu_browser" として P
変数 session = P["開始"](4444)
if is_null(session):
    throw P["エラー"]()
end
P["移動"](session,"https://example.org/")
表示(P["題名"](session))
P["終了"](session)
```

出力例：

```text
Example Domain
```

## API

日本語名と英語名は同じ関数です。引数の順序も共通です。

| 日本語 | 英語と引数 |
|---|---|
| `クリック` | `click(session, css)` |
| `入力` | `type_text(session, css, text)` |
| `本文` | `text(session, css)` |
| `開始` | `start(port)` |
| `移動` | `navigate(session, url)` |
| `題名` | `title(session)` |
| `終了` | `quit(session)` |
| `要素待機` | `wait_for(session, css, timeoutMs)` |
| `クリア` | `clear(session, css)` |
| `現在URL` | `current_url(session)` |
| `ヘッドレス開始` | `start_headless(port)` |
| `要素数` | `count(session, css)` |
| `属性` | `attribute(session, css, name)` |
| `入力値` | `value(session, css)` |
| `有効` | `is_enabled(session, css)` |
| `選択済み` | `is_selected(session, css)` |
| `戻る` | `back(session)` |
| `進む` | `forward(session)` |
| `再読み込み` | `refresh(session)` |
| `スクリーンショット` | `screenshot(session, path)` |
| `タブ一覧` | `tabs(session)` |
| `現在タブ` | `current_tab(session)` |
| `新規タブ` | `new_tab(session)` |
| `タブ切替` | `switch_tab(session, id)` |
| `タブを閉じる` | `close_tab(session)` |
| `フレーム切替` | `switch_frame(session, css)` |
| `親フレーム` | `parent_frame(session)` |
| `最上位フレーム` | `default_content(session)` |
| `操作可能待機` | `wait_clickable(session, css, timeoutMs)` |
| `エラー` | `last_error()` |

失敗時は次の操作の前に `P["エラー"]()` を確認してください。通常の戻り値が偽、空配列、0の場合と区別できます。制限とデータ形式は[技術資料](docs/usage.md)を参照してください。

## 開発とテスト

C++17、make、Python 3を使います。リポジトリ直下で実行してください。 回帰試験にはローカルの模擬WebDriverを使います。 pkg-configも必要です。

```sh
make
make test HAJIMU=/path/to/nihongo
make test-real HAJIMU=/path/to/nihongo CHROMEDRIVER=/path/to/chromedriver
```

修正PRには、変更前に失敗して変更後に成功する最小の例を添えてください。[不具合報告](https://github.com/ReoShiozawa/hajimu_browser/issues/new)にはOS、はじむとパッケージの版、期待結果、実際の出力を記載し、認証情報や個人データは除いてください。

## ライセンス
[MIT License](LICENSE) © 2026 Reo Shiozawa。
[第三者の権利表示と再配布条件](THIRD_PARTY_NOTICES.txt)も参照してください。

### 操作を再現するテスト向けAPI

| 日本語 | English |
|---|---|
| `特殊キー` | `special_key(session, css, key)` |
| `ドラッグ` | `drag(session, css, dx, dy, durationMs)` |
| `タッチ移動` | `touch_drag(session, css, dx, dy, durationMs)` |
| `ウィンドウ寸法` | `window_size(session, width, height)` |
| `ファイル選択` | `select_file(session, css, path)` |

特殊キーはEnter/Tab/Escape/Backspace/Delete/ArrowLeft/ArrowRight/ArrowUp/ArrowDown/Home/End/Space。マウス・タッチは要素の中心から指定した方向へ移動します（座標差±4096px、期間1〜5000ms）。W3C Actionsで操作し、成否後に入力状態を解放します。ウィンドウ寸法は幅320〜3840、高さ240〜2160でウィンドウ外枠の指定。端末エミュレーションや埋込WebViewではありません。

ファイル選択は利用者が明示する単一の通常ファイル（128MiB以下）のみです。ファイル入力以外の要素、シンボリックリンク、改行を含むパスは拒否します。ページのchangeハンドラが動作し得るため、信頼できる画面と許可されたファイルだけに使います。ファイル送信・アップロードはページ側の責務です。

独立したChrome/ChromeDriver実ブラウザ回帰では、ローカルの合成ページでキー、マウス・タッチのpointerType、8MiBの合成ファイルの選択、既存のフレーム/タブ/PNG取得を検査します。
