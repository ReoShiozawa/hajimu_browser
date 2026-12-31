"""Run against ChromeDriver and a loopback-only test site."""
import http.server
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import zlib


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        page = """<!doctype html><meta charset=utf-8><title>入力</title>
        <input id=q data-id="日本"><input type=checkbox id=c>
        <button disabled>test</button>
        <iframe srcdoc="<p id='inside'>内側</p>"></iframe>
        <div style="position:relative;width:120px">
          <button id=ready disabled onclick="this.textContent='OK'">Go</button>
          <div id=cover style="position:absolute;inset:0"></div>
        </div>
        <button id=release onclick="ready.disabled=false;setTimeout(()=>cover.remove(),500)">Start</button>
        <div id=pad style="position:relative;width:120px;height:90px;background:#eee;touch-action:none"
           data-last="none"
           onpointerdown="this.setPointerCapture(event.pointerId)"
           onpointerup="this.dataset.last=event.pointerType">
        </div><input type=file id=filetest onchange="document.querySelector('#length').textContent=this.files[0].size">
        <output id=length>0</output>
        <script>setTimeout(()=>document.body.insertAdjacentHTML(
            'beforeend','<p id=late>完了</p>'),250)</script>"""
        if self.path == "/next":
            page = "<title>Next</title>"
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.end_headers()
        self.wfile.write(page.encode())


def run(folder, port, url):
    script = folder / "test.jp"
    script.write_text(f'''取り込む "{Path.cwd()}/hajimu_browser.hjp" として P
変数 s = P["ヘッドレス開始"]({port})
if is_null(s):
    throw P["エラー"]()
end
表示(P["navigate"](s,"{url}"))
表示(P["題名"](s))
表示(P["要素数"](s,"input"))
表示(P["count"](s,".missing"))
表示(P["属性"](s,"#q","data-id"))
表示(is_null(P["attribute"](s,"#q","absent")))
表示(P["last_error"]()=="")
表示(P["入力"](s,"#q","Hello世界"))
表示(P["value"](s,"#q"))
表示(P["clear"](s,"#q"))
表示(P["入力値"](s,"#q")=="")
表示(P["有効"](s,"button"))
表示(P["is_enabled"](s,"#q"))
表示(P["選択済み"](s,"#c"))
表示(P["クリック"](s,"#c"))
表示(P["is_selected"](s,"#c"))
表示(P["要素待機"](s,"#late",3000))
表示(P["text"](s,"#late"))
変数 home = P["現在タブ"](s)
表示(len(P["tabs"](s)))
P["close_tab"](s)
表示(P["last_error"]()!="")
表示(P["フレーム切替"](s,"iframe"))
表示(P["text"](s,"#inside"))
表示(P["parent_frame"](s))
表示(P["switch_frame"](s,"iframe"))
表示(P["最上位フレーム"](s))
P["wait_clickable"](s,"#ready",140)
表示(P["エラー"]()!="")
表示(P["click"](s,"#release"))
P["操作可能待機"](s,"#ready",140)
表示(P["last_error"]()!="")
表示(P["wait_clickable"](s,"#ready",3000))
表示(P["click"](s,"#ready"))
表示(P["本文"](s,"#ready"))
表示(P["スクリーンショット"](s,"画面.png"))
P["screenshot"](s,"existing.png")
表示(P["last_error"]()!="")
変数 other = P["新規タブ"](s)
表示(P["current_tab"](s)==other)
表示(len(P["タブ一覧"](s)))
表示(P["navigate"](s,"{url}next"))
表示(P["switch_tab"](s,home))
表示(P["title"](s))
表示(P["タブ切替"](s,other))
表示(P["タブを閉じる"](s))
表示(P["current_tab"](s)==home)
表示(P["移動"](s,"{url}next"))
表示(P["戻る"](s))
表示(P["current_url"](s))
表示(P["forward"](s))
表示(P["再読み込み"](s))
表示(P["title"](s))
表示(P["終了"](s))
''', encoding="utf-8")
    expected = ["真", "入力", "3", "0", "日本"] + ["真"]*3 + ["Hello世界",
                "真", "真", "偽", "真", "偽", "真", "真", "真", "完了",
                "1", "真", "真", "内側"] + ["真"]*8 + [
                "OK", "真", "真", "真", "2", "真", "真", "入力", "真", "真", "真",
                "真", "真", url, "真", "真", "Next", "真"]
    (folder/"existing.png").write_bytes(b"keep")
    r = subprocess.run([Path(sys.argv[1]).resolve(), script], cwd=folder,
                       timeout=90, capture_output=True, encoding="utf-8")
    if r.returncode or r.stdout.splitlines() != expected:
        raise RuntimeError((r.stdout, r.stderr, expected))
    assert (folder/"existing.png").read_bytes()==b"keep"
    assert not list(folder.glob(".hjp-*"))
    png=(folder/"画面.png").read_bytes()
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    compressed=bytearray()
    pos=8
    while pos<len(png):
        size=int.from_bytes(png[pos:pos+4],"big")
        chunk=png[pos+4:pos+8+size]
        assert zlib.crc32(chunk)==int.from_bytes(png[pos+8+size:pos+12+size],"big")
        if chunk.startswith(b"IDAT"):
            compressed.extend(chunk[4:])
        pos+=size+12
    assert pos==len(png) and chunk==b"IEND" and zlib.decompress(compressed)


def run_actions(folder, port, url):
    data=folder/"試料.bin"
    data.write_bytes(bytes(8*1024*1024))
    script=folder/"actions.jp"
    script.write_text(f'''取り込む "{Path.cwd()}/hajimu_browser.hjp" として P
変数 s = P["start_headless"]({port})
表示(P["window_size"](s,900,700))
表示(P["navigate"](s,"{url}"))
表示(P["type_text"](s,"#q","abc"))
表示(P["special_key"](s,"#q","Backspace"))
表示(P["value"](s,"#q"))
表示(P["drag"](s,"#pad",25,10,180))
表示(P["attribute"](s,"#pad","data-last"))
表示(P["touch_drag"](s,"#pad",-25,10,180))
表示(P["attribute"](s,"#pad","data-last"))
表示(P["select_file"](s,"#filetest","{data.as_posix()}"))
表示(P["text"](s,"#length"))
表示(P["select_file"](s,"#q","{data.as_posix()}"))
表示(P["last_error"]()!="")
表示(P["special_key"](s,"#q","Unknown"))
表示(P["last_error"]()!="")
表示(P["quit"](s))
''',encoding="utf-8")
    result=subprocess.run([Path(sys.argv[1]).resolve(),script],cwd=folder,timeout=90,capture_output=True,text=True)
    expected=["真","真","真","真","ab","真","mouse","真","touch","真","8388608","null","真","null","真","真"]
    assert result.returncode==0 and result.stdout.splitlines()==expected, (result.stdout,result.stderr,expected)


with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp, \
        http.server.HTTPServer(("127.0.0.1", 0), Site) as site:
    threading.Thread(target=site.serve_forever, daemon=True).start()
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    driver = subprocess.Popen([sys.argv[2], f"--port={port}"],
                              env=dict(os.environ, TMPDIR=tmp, TEMP=tmp, TMP=tmp))
    try:
        for _ in range(100):
            if driver.poll() is not None:
                raise RuntimeError("ChromeDriver exited")
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=.2):
                    break
            except OSError:
                time.sleep(.05)
        else:
            raise TimeoutError("ChromeDriver")
        run(Path(tmp), port, f"http://127.0.0.1:{site.server_port}/")
        run_actions(Path(tmp), port, f"http://127.0.0.1:{site.server_port}/")
    finally:
        driver.terminate()
        driver.wait(timeout=10)
        site.shutdown()
print("PASS Chrome")
