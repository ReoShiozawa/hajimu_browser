# hajimu_browser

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
表示(P["quit"](session))
```

検証: `python3 stress.py browser /path/to/nihongo`。
