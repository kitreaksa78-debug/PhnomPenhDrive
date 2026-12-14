#!/usr/bin/env python3
"""A tiny upload page for the 3D job, for phones where the Colab upload box
does not work.

Start it, open the link in the browser (Colab proxy), pick a photo. The server
saves the photo and stops by itself.

  python3 colab_photo_server.py --dir /content/out/upload --port 8124
"""

import argparse
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PAGE = """<!doctype html>
<html lang="km"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Upload photo for 3D</title>
<style>
 body{margin:0;font:16px system-ui,sans-serif;background:#111418;color:#e9edf1;
      display:flex;min-height:100vh;align-items:center;justify-content:center}
 main{width:100%;max-width:26rem;padding:1.25rem;text-align:center}
 h1{font-size:1.15rem;margin:0 0 .4rem}
 p{color:#98a2ae;margin:.3rem 0 1rem;font-size:.92rem}
 label{display:block;border:2px dashed #3a4350;border-radius:14px;padding:2rem 1rem;
       margin-bottom:1rem;cursor:pointer}
 label:active{border-color:#4c8bf5}
 input{display:none}
 button{width:100%;padding:.9rem;border:0;border-radius:12px;background:#4c8bf5;
        color:#fff;font-size:1rem;font-weight:600}
 #msg{margin-top:.9rem;font-size:.9rem;color:#98a2ae}
 img{max-width:100%;border-radius:12px;margin-top:.8rem}
</style></head><body><main>
<h1>បញ្ចូលរូប / Upload photo</h1>
<p>រូបមួយសម្រាប់ធ្វើ 3D. Photo only, one image.</p>
<form id="f">
 <label for="file">ចុចដើម្បីជ្រើសរូប<br><small>Tap to choose a photo</small></label>
 <input id="file" name="file" type="file" accept="image/*">
 <button id="b" type="submit">ផ្ញើ / Send</button>
</form>
<div id="msg"></div>
<script>
const f=document.getElementById('f'),inp=document.getElementById('file'),
      b=document.getElementById('b'),msg=document.getElementById('msg');
inp.addEventListener('change',()=>{
  if(inp.files[0]){const u=URL.createObjectURL(inp.files[0]);
    msg.innerHTML='<img src="'+u+'">';}
});
f.addEventListener('submit',async e=>{
  e.preventDefault();
  if(!inp.files[0]){msg.textContent='សូមជ្រើសរូបសិន / Choose a photo first';return;}
  b.disabled=true;msg.textContent='កំពុងផ្ញើ… / Uploading…';
  try{
    const r=await fetch('upload?name='+encodeURIComponent(inp.files[0].name),
      {method:'POST',body:inp.files[0]});
    if(!r.ok) throw new Error(await r.text());
    msg.textContent='ផ្ញើរួច! ត្រឡប់ទៅ Colab។ / Uploaded — go back to Colab.';
    b.textContent='រួចរាល់ / Done';
  }catch(err){
    b.disabled=false;msg.textContent='បរាជ័យ / Failed: '+err.message;
  }
});
</script></main></body></html>
"""

DONE = """<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{margin:0;font:18px system-ui,sans-serif;background:#111418;color:#e9edf1;
display:flex;min-height:100vh;align-items:center;justify-content:center;text-align:center}
</style></head><body><div>ផ្ញើរួច! ត្រឡប់ទៅ Colab។<br>Uploaded. Go back to Colab.</div></body></html>
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", default="/content/out/upload")
    ap.add_argument("--port", type=int, default=8124)
    ap.add_argument("--prefix", default="photo")
    args = ap.parse_args()
    os.makedirs(args.dir, exist_ok=True)

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def _send(self, code, body, ctype="text/html; charset=utf-8"):
            data = body.encode()
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            self._send(200, PAGE)

        def do_POST(self):
            url = urlparse(self.path)
            if url.path.rstrip("/") != "/upload":
                self._send(404, "not found", "text/plain")
                return
            name = parse_qs(url.query).get("name", [""])[0]
            ext = os.path.splitext(name)[1].lower() or ".jpg"
            if ext not in (".jpg", ".jpeg", ".png", ".webp"):
                ext = ".jpg"
            length = int(self.headers.get("Content-Length") or 0)
            if length <= 0:
                self._send(400, "empty upload", "text/plain")
                return
            data = self.rfile.read(length)
            if len(data) < 2000:
                self._send(400, "file too small", "text/plain")
                return
            path = os.path.join(args.dir, args.prefix + ext)
            with open(path, "wb") as fh:
                fh.write(data)
            print("photo saved: %s (%.1f KB)" % (path, len(data) / 1024.0), flush=True)
            self._send(200, DONE)
            threading.Thread(target=self.server.shutdown, daemon=True).start()

    srv = ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    print("upload page on http://0.0.0.0:%d" % args.port, flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
