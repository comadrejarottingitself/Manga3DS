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
        if route=='slow':time.sleep(0.15)
        status=404 if route=='stale' else 503 if route=='retry' and page==0 and attempt==1 else 200
        body=b'not an image' if route=='bad' or route=='stale' else png(page)
        try:
            self.send_response(status);self.send_header('Set-Cookie',f'chapter={route}; Path=/');self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body);self.wfile.flush()
        except (BrokenPipeError,ConnectionResetError,ssl.SSLError):pass

def main():
    binary=os.path.abspath(sys.argv[1]);delay=float(sys.argv[2])/1000
    with tempfile.TemporaryDirectory() as d:
        root=pathlib.Path(d)
        cert=root/'cert.pem';key=root/'key.pem'
        subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(key),'-out',str(cert),'-subj','/CN=127.0.0.1','-addext','subjectAltName=IP:127.0.0.1'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key)
        srv=Server(('127.0.0.1',0),ctx,delay)
        th=threading.Thread(target=srv.serve_forever,daemon=True);th.start()
        outputs={}
        try:
            for new in (0,1):
                for pool in (0,1):
                    wd=root/f'{new}-{pool}';wd.mkdir();(wd/'romfs:').mkdir();(wd/'romfs:'/'ca.pem').write_bytes(cert.read_bytes())
                    before=srv.connections
                    srv.requests.clear()
                    proc=subprocess.run([binary,f'https://127.0.0.1:{srv.server_port}',str(new),str(pool)],cwd=wd,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=False,capture_output=True,text=True,timeout=30)
                    if proc.returncode:raise RuntimeError(f"cap={new},pool={pool}: {proc.stdout}\n{proc.stderr}")
                    print(proc.stdout.strip())
                    # Wait for server-side observation of closure after cleanup.
                    for _ in range(50):
                        if not srv.live:break
                        time.sleep(.02)
                    assert srv.live==0, f'leaked sockets={srv.live}'
                    assert not srv.errors,srv.errors
                    archives={}
                    for f in (wd/'book').glob('*.cbz'):
                        with zipfile.ZipFile(f) as z:
                            assert z.testzip() is None
                            assert z.namelist()==[f'{i+1:04}.png' for i in range(5)]
                            assert all(z.read(n)==png(i) and z.getinfo(n).compress_type==zipfile.ZIP_STORED for i,n in enumerate(z.namelist()))
                        archives[f.name]=f.read_bytes()
                    assert len(archives)==14,archives.keys()
                    outputs[new,pool]=archives
                    print(f'server_connections_all_scenarios={srv.connections-before} delay_ms={delay*1000:g}; closed sockets={srv.live}; exact ZIP entries=70')
                assert outputs[new,0]==outputs[new,1], 'archive bytes differ'
            print('PASS byte-identical complete archives and verified per-chapter Referer; no auth/cookie carryover, no live sockets')
        finally:
            srv.shutdown();srv.server_close();th.join(timeout=2)
if __name__=='__main__':main()
