# hajimu_browser の仕様と使用例

[READMEに戻る](../README.md)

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
