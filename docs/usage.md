# hajimu_browser の仕様と使用例

`エラー情報 / error_info()` はエラーがなければ `[]`、あれば
`["hajimu_browser", 種別, コード, 説明]` を返します。種別は "operation"、個別コードのない場合は空文字列です。
通常のAPIを次に呼び出す前に取得してください。`last_error()` と同様、照会だけではエラーは消えません。

[READMEに戻る](../README.md)

## 画面と操作対象 / Screenshots and contexts

| 日本語 | English | 戻り値・動作 / Result |
|---|---|---|
| `スクリーンショット` | `screenshot(session, path)` | 表示領域を新規PNGに保存 / save viewport to a new PNG |
| `タブ一覧` | `tabs(session)` | IDの配列 / array of window handles |
| `現在タブ` | `current_tab(session)` | 現在のID / current handle |
| `新規タブ` | `new_tab(session)` | 作成して切替、IDを返す / create, select and return handle |
| `タブ切替` | `switch_tab(session, id)` | IDで選択 / select by handle |
| `タブを閉じる` | `close_tab(session)` | 現在タブを閉じ残りの先頭へ / close current, select first remaining |
| `フレーム切替` | `switch_frame(session, css)` | 子フレームへ / enter matching child frame |
| `親フレーム` | `parent_frame(session)` | 1階層戻る / go up one level |
| `最上位フレーム` | `default_content(session)` | 最上位へ / return to top document |
| `操作可能待機` | `wait_clickable(session, css, timeoutMs)` | クリック位置を検査 / wait for center hit test |

スクリーンショットは既存ファイルを上書きしません。拡張子は小文字の .png、WebDriver画像応答はJSON込み16 MiBまでです。タブ一覧には別ウィンドウも含み、順序は保証されません。最後のタブは quit で閉じます。複数段の切替処理で失敗した場合は一覧を再取得してください。

操作可能待機は10～30000ms。現在のフレームでCSSの先頭一致を探し直し、必要ならスクロールします。無効・非表示・透明・中央が覆われた状態は待機し、期限切れはnullとエラーです。クリックそのものは実行しません。

Screenshots require a new .png path (16 MiB JSON response limit). Window handles
include tabs and windows in unspecified order. Use quit for the last tab.
After a partial failure, re-query tabs. Context changes return true on success
except new_tab, which returns the new ID. wait_clickable polls the first CSS
match in the current frame for 10–30000 ms, scrolls into view and checks enabled
state, visibility and center hit testing. It returns true or null with last_error.
It cannot detect blockers outside the frame or guarantee a later click.

```jp
取り込む "./hajimu_browser.hjp" として P
変数 s = P["start_headless"](9515)
if is_null(s):
    throw P["last_error"]()
end
変数 tab = P["新規タブ"](s)
P["navigate"](s,"http://127.0.0.1:8000/")
if P["switch_frame"](s,"iframe"):
    if P["操作可能待機"](s,"button",3000):
        P["click"](s,"button")
    end
    P["default_content"](s)
end
表示(P["screenshot"](s,"result.png"))
P["close_tab"](s)
P["quit"](s)
```

## フォームと履歴 / Forms and history

既存の開始はブラウザを指定しません。ヘッドレス開始にはローカルで起動済みの
ChromeDriverが必要です。要素数以外は最初の一致を使います。属性名は英数字と
`- _ :` のみ。属性なしはエラーが空、失敗はエラーが非空です。

Use start(port) for default W3C capabilities or start_headless(port) for ChromeDriver
on 127.0.0.1. Navigation accepts HTTP(S). CSS operations use the first match except
count. Attribute names accept ASCII letters, digits, hyphen, underscore and colon.
Missing attributes return null with empty last_error; check errors before another
call. Use value for edits, not the initial HTML attribute. History commands return
true on success. Always quit.

```jp
取り込む "./hajimu_browser.hjp" として P
変数 s = P["start_headless"](9515)
if is_null(s):
    throw P["last_error"]()
end
P["移動"](s,"http://127.0.0.1:8000/")
表示(P["count"](s,"input"))
P["quit"](s)
```

実ブラウザ試験 / Real browser test: `make test-real HAJIMU=/path/to/nihongo CHROMEDRIVER=/path/to/chromedriver`.
インストール済みChromeに対応するドライバーを指定します。テスト用HTTPサーバーと
ドライバーは自動起動・終了します。The test serves its own loopback pages and
uses a temporary profile, not an existing browser session.

| 日本語 | English | 動作 / Result |
|---|---|---|
| `ヘッドレス開始` | `start_headless(port)` | ChromeDriver専用。 Start a headless Chrome session via ChromeDriver. |
| `要素数` | `count(session, css)` | 一致数。対象なしは0。 Number of matches, including zero. |
| `属性` | `attribute(session, css, name)` | HTML属性。未設定ならnull。 HTML attribute, null if absent. |
| `入力値` | `value(session, css)` | 現在の入力値。 Live string value property. |
| `有効` | `is_enabled(session, css)` | 有効か。 Enabled state, not visibility. |
| `選択済み` | `is_selected(session, css)` | チェック・選択状態。 Checkbox, radio or option selection state. |
| `戻る` | `back(session)` | 前のページへ。 Go back. |
| `進む` | `forward(session)` | 次のページへ。 Go forward. |
| `再読み込み` | `refresh(session)` | 現在のページを更新。 Reload the page. |

## 基本操作 / Basics

ローカルWebDriverによるブラウザ操作。json-c、libcurl、起動済みのW3C WebDriverが必要。引数はポート番号とCSSセレクター。テストは模擬サーバーを使います。

C++17 と make でビルド。失敗時は直後の `エラー()` / `last_error()` で確認してください。

```jp
取り込む "hajimu_browser" として P
変数 session = P["start"](4444)
表示(P["移動"](session,"https://example.org/"))
表示(P["title"](session))
表示(P["type_text"](session,"#q","hello"))
表示(P["click"](session,"#submit"))
表示(P["本文"](session,"body"))
表示(P["wait_for"](session,"#late",3000))
表示(P["クリア"](session,"#q"))
表示(P["current_url"](session))
表示(P["quit"](session))
```

検証: `python3 stress.py browser /path/to/nihongo`。

要素待機/wait_for(セッション,CSS,ミリ秒) は10～30000ミリ秒の範囲で要素がDOMに現れるまで待ちます。表示やクリック可能性とは異なります。クリア/clear(セッション,CSS) は入力欄を空にします。現在URL/current_url(セッション) は現在のURLを返します。

閉じたウィンドウやタイムアウトでWebDriver側のセッションが既にない場合も、終了/quit はローカルのハンドルを片付けます。サーバー接続エラーでは再試行できます。NULを含む応答文字列は途中まで返さず、エラーになります。
