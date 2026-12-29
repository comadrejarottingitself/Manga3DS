#!/usr/bin/env python3
"""Compare loopback-only old/new native curl_multi idle timing. Real synthetic PNGs and verified CBZ."""
from pathlib import Path
from PIL import Image,ImageDraw
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import io, time, threading, tempfile, subprocess, zipfile, statistics
pages=[]
for n in range(24):
    im=Image.new("RGB",(500,700),(n*9%256,n*13%256,n*17%256))
    d=ImageDraw.Draw(im);d.rectangle((20,30,480,660),outline="white",width=4);d.text((80,320),f"CAPRI TEST PAGE {n+1}",fill="black")
    b=io.BytesIO();im.save(b,format="PNG");pages.append(b.getvalue())
class H(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def do_GET(self):
        try: body=pages[int(self.path[1:])]
        except Exception: self.send_error(404);return
        time.sleep(0.025);self.send_response(200);self.send_header("Content-Type","image/png");self.send_header("Content-Length",str(len(body)));self.end_headers();self.wfile.write(body)
    def log_message(self,*a):pass
with tempfile.TemporaryDirectory() as d:
    d=Path(d);binary=d/"bench"
    src=Path(__file__).with_suffix(".cpp")
    root=src.resolve().parents[2]
    flags=subprocess.check_output(["pkg-config","--cflags","--libs","libcurl"],text=True).split()
    subprocess.run(["g++","-std=c++17","-O2","-pthread","-I"+str(root/"include"),str(src),*flags,"-o",str(binary)],check=True)
    s=ThreadingHTTPServer(("127.0.0.1",0),H);threading.Thread(target=s.serve_forever,daemon=True).start()
    try:
        for conns in (1,2):
            times={0:[],1:[]}
            for run in range(3):
                for policy in ((0,1) if run%2==0 else (1,0)):
                    z=d/f"out-{conns}-{run}-{policy}.cbz"
                    r=subprocess.run([str(binary),str(s.server_port),str(conns),str(policy),str(z)],text=True,capture_output=True,check=True)
                    print(r.stdout.strip(),flush=True)
                    with zipfile.ZipFile(z) as f:
                        assert f.testzip() is None and f.namelist()==[f"{i+1:04d}.png" for i in range(24)]
                        for i,n in enumerate(f.namelist()):assert f.read(n)==pages[i]
                    metrics={x.split("=")[0]:int(x.split("=")[1]) for x in r.stdout.split()}
                    times[policy].append(metrics["elapsed_ms"])
            print(f"Median {conns} connection(s): baseline {statistics.median(times[0])}ms; candidate {statistics.median(times[1])}ms; 6/6 exact CBZ payloads")
    finally:s.shutdown();s.server_close()
