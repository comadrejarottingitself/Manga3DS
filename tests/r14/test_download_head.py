"""Private loopback TLS fixture, synthetic PNGs, independent ZIP verification."""
import collections, contextlib, http.server, os, pathlib, ssl, struct, subprocess, sys, tempfile, threading, time, zlib, zipfile

def png(page):
    def chunk(name,data): return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',8,8,8,2,0,0,0))+chunk(b'IDAT',zlib.compress((b'\0'+bytes((page*23,100,200))*8)*8))+chunk(b'IEND',b'')

class Server(http.server.ThreadingHTTPServer):
    daemon_threads=True
    def __init__(self, addr, ctx, delay):
        self.ctx=ctx;self.delay=delay;self.connections=0;self.live=0;self.maximum=0;self.requests=collections.Counter();self.lock=threading.Lock();self.errors=[]
        super().__init__(addr,Handler)
    def get_request(self):
        sock,addr=super().get_request()
        # Optional reproducible handshake cost, explicitly separate from the
        # native loopback TLS experiment. None when delay=0.
        if self.delay:time.sleep(self.delay)
        conn=self.ctx.wrap_socket(sock,server_side=True)
        import socket
        conn.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
        with self.lock:
            self.connections+=1;self.live+=1
        return conn,addr
    def handle_error(self,request,client_address):
        if isinstance(sys.exc_info()[1],(ssl.SSLError,ConnectionResetError,BrokenPipeError)):return
        super().handle_error(request,client_address)
    def shutdown_request(self,request):
        super().shutdown_request(request)
        with self.lock:self.live-=1

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*_):pass
    def do_GET(self):
        route,page=self.path.strip('/').split('/')
        page=int(page)
        expected_route='recover' if route=='stale' else route
        ref=self.headers.get('Referer','')
        expected='https://mangapill.com/chapters/7-1/'+expected_route
        if ref!=expected or self.headers.get('Authorization') or self.headers.get('Cookie'):
            self.server.errors.append((self.path,ref,expected))
        with self.server.lock:
            self.server.requests[(route,page)]+=1
            attempt=self.server.requests[(route,page)]
        if route=='cancel' and page==0 and attempt>1:time.sleep(1)
        status=429 if route in ('pressure','cancel','error') and page==0 and attempt==1 else 404 if route=='error' and page==0 and attempt>1 else 200
        body=b'wait' if status!=200 else LARGE[page] if route in ('pressure','cancel','error') and page in (1,2) else png(page)
        try:
            self.send_response(status);self.send_header('Set-Cookie',f'chapter={route}; Path=/');self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body);self.wfile.flush()
        except (BrokenPipeError,ConnectionResetError,ssl.SSLError):pass


import random
# Valid independently generated high-entropy 1500x1500 RGB PNGs (~6.75 MB each),
# less than the production 8 MiB per-response cap and 4M pixel decode cap.
def bigpng(seed):
    n=1500;r=random.Random(seed)
    def chunk(name,data): return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    raw=b''.join(b'\0'+r.randbytes(n*3) for _ in range(n))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',n,n,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(raw,1))+chunk(b'IEND',b'')
LARGE={j:bigpng(j) for j in (1,2)}
def main():
    binary=os.path.abspath(sys.argv[1]);baseline=sys.argv[2]=='baseline'
    with tempfile.TemporaryDirectory() as d:
        root=pathlib.Path(d);cert=root/'cert.pem';key=root/'key.pem'
        subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(key),'-out',str(cert),'-subj','/CN=127.0.0.1','-addext','subjectAltName=IP:127.0.0.1'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key)
        srv=Server(('127.0.0.1',0),ctx,0)
        th=threading.Thread(target=srv.serve_forever,daemon=True);th.start()
        try:
            for new,route in [(1,'pressure'),(0,'pressure'),(1,'cancel'),(1,'error'),(1,'normal')]:
                wd=root/f'{new}-{route}';wd.mkdir();(wd/'romfs:').mkdir();(wd/'romfs:'/'ca.pem').write_bytes(cert.read_bytes());srv.requests.clear()
                proc=subprocess.run([binary,f'https://127.0.0.1:{srv.server_port}',str(new),route],cwd=wd,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},capture_output=True,text=True,timeout=12)
                print(proc.stdout.strip(),dict(srv.requests));assert not proc.stderr,proc.stderr
                expected=2 if route=='cancel' or (baseline and new and route in ('error','pressure')) else 3 if route=='error' else 0
                assert proc.returncode==expected,(proc.returncode,expected)
                if new and route=='pressure' and baseline:assert srv.requests[(route,0)]==1 and srv.requests[(route,1)]==srv.requests[(route,2)]==1
                if proc.returncode==0:
                    with zipfile.ZipFile(wd/'book'/f'{route}.cbz') as z:
                        assert z.testzip() is None and z.namelist()==[f'{i+1:04}.png' for i in range(5)]
                        assert all(z.read(n)==(LARGE[i] if route=='pressure' and i in LARGE else png(i)) for i,n in enumerate(z.namelist()))
                for _ in range(50):
                    if not srv.live:break
                    time.sleep(.02)
                assert srv.live==0 and not srv.errors,(srv.live,srv.errors)
            print('PASS exact archives on success; cancellation and errors leave no incomplete files or sockets.')
        finally:srv.shutdown();srv.server_close();th.join(timeout=2)
if __name__=='__main__':main()
