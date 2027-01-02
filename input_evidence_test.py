"""Independent ChromeDriver fixture: no active user tab/profile or external page."""
import http.server
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time

exe,driver=(Path(arg).resolve() for arg in sys.argv[1:3])
plugin=Path(__file__).resolve().parent/"hajimu_browser.hjp"
page=b"""<!doctype html><meta charset=utf-8><title>input proof</title>
<input id="q"><input id="sensitive" type="password">
<button id="seed" onclick="q.value='A\xf0\x9f\x98\x80B';q.focus();q.setSelectionRange(1,3)">seed</button>
<button id="compose" onclick="q.dispatchEvent(new CompositionEvent('compositionstart',{data:'a'}));q.dispatchEvent(new CompositionEvent('compositionupdate',{data:'b'}))">synthetic compose</button>
<button id="finish" onclick="q.dispatchEvent(new CompositionEvent('compositionend',{data:'c'}))">synthetic end</button>
<button id="load" onclick="fetch('/local-data.json').then(r=>r.text()).then(()=>document.querySelector('#netdone').className='done')">local resource</button>
<span id="netdone"></span>
<button id="replace" onclick="q.replaceWith(q.cloneNode(true))">replace</button>
<div id="plain">  A &amp; B\n  \xf0\x9f\x98\x80 </div>"""


class Fixture(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path=="/local-data.json":
            time.sleep(.1)
            body=b"{}"
        elif self.path=="/":
            body=page
        else: body=b""
        self.send_response(200)
        self.send_header("Content-Type","application/json" if self.path.endswith(".json") else "text/html; charset=utf-8")
        self.send_header("Cache-Control","no-store")
        self.end_headers()
        self.wfile.write(body)
    def log_message(self,*args):
        pass


with tempfile.TemporaryDirectory() as temp,http.server.ThreadingHTTPServer(("127.0.0.1",0),Fixture) as site:
    folder=Path(temp)
    threading.Thread(target=site.serve_forever,daemon=True).start()
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        port=sock.getsockname()[1]
    server=subprocess.Popen([str(driver),f"--port={port}","--allowed-ips=127.0.0.1"],
        env=dict(os.environ,TMPDIR=temp,TEMP=temp,TMP=temp),stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    try:
        deadline=time.monotonic()+8
        while time.monotonic()<deadline:
            if server.poll() is not None:raise RuntimeError(server.stderr.read())
            try:
                with socket.create_connection(("127.0.0.1",port),timeout=.2):break
            except OSError:time.sleep(.05)
        else:raise TimeoutError("driver")
        src=folder/"test.jp"
        url=f"http://127.0.0.1:{site.server_port}/"
        src.write_text(f'''import "{plugin}" as P
var s=P.start_fixture_headless({port})
assert(s!=null,"fixture")
assert(P.navigate(s,"{url}"),"nav")
assert(is_null(P.navigate(s,"https://example.invalid/")),"refuse explicit external target")
assert(P.literal_text(s,"#plain")=={json.dumps("  A & B\n  😀 ",ensure_ascii=False)},"raw text")
assert(is_null(P.observe_input(s,"#sensitive")),"privacy")
assert(P.observe_input(s,"#q"),"observer")
P.click(s,"#q")
P.type_text(s,"#q","ABC")
表示(P.input_evidence(s))
assert(P.special_key(s,"#q","ArrowLeft"),"keys")
表示(P.input_evidence(s))
P.click(s,"#seed")
表示(P.input_evidence(s))
P.click(s,"#compose")
表示(P.input_evidence(s))
assert(is_null(P.wait_input_stable(s,100,250)),"active observed composition")
P.click(s,"#finish")
表示(P.wait_input_stable(s,100,1500))
assert(P.click(s,"#load"),"fetch")
assert(P.wait_for(s,"#netdone.done",4000),"local response completed")
表示(P.wait_input_stable(s,300,2500))
P.click(s,"#replace")
表示(P.input_evidence(s))
assert(is_null(P.wait_input_stable(s,100,1000)),"stale target")
assert(P.end_input_observation(s),"remove listener")
assert(is_null(P.input_evidence(s)),"removed")
assert(P.quit(s),"quit")
''',encoding="utf-8")
        result=subprocess.run([str(exe),str(src)],cwd=folder,capture_output=True,text=True,check=True,timeout=60)
        values=list(map(json.loads,result.stdout.splitlines()))
        first,arrow,emoji,active,settled,network,replaced=values
        assert first["focused"] and first["valueLength"]==3 and first["selectionStart"]==3
        assert any(e[0]=="input" and e[1] for e in first["events"])
        assert arrow["selectionStart"]==2 and arrow["selectionEnd"]==2
        assert emoji["focused"] and emoji["valueLength"]==4 and [emoji["selectionStart"],emoji["selectionEnd"]]==[1,3]
        assert active["composing"] and active["compositionSeen"]
        assert [e for e in active["events"] if e[0].startswith("composition")]==[
            ["compositionstart",False,None],["compositionupdate",False,None]]
        assert settled["compositionSeen"] and not settled["composing"]
        assert ["compositionend",False,None] in settled["events"]
        assert network["completedResourceEntries"]>settled["completedResourceEntries"],(settled,network)
        assert network["lastResourceEnd"]>=settled["lastResourceEnd"]
        assert replaced=={"target":"replaced"}
        print("PASS real isolated Chrome: trusted input and arrow key, emoji UTF-16 selection, marked synthetic IME events, stable-state wait, completed local resource count, detached target, exact text")
    finally:
        server.terminate();server.wait(timeout=10)
        site.shutdown()
