import collections,http.server,os,pathlib,ssl,struct,subprocess,sys,tempfile,threading,time,zlib,socket
from test_queue_pool import png
class Server(http.server.ThreadingHTTPServer):
 daemon_threads=True
 def __init__(self,addr,ctx):self.ctx=ctx;self.requests=collections.Counter();super().__init__(addr,H)
 def get_request(self):
  sock,addr=super().get_request();return self.ctx.wrap_socket(sock,server_side=True),addr
class H(http.server.BaseHTTPRequestHandler):
 protocol_version='HTTP/1.1'
 def log_message(self,*_):pass
 def do_GET(self):
  self.server.requests[self.path]+=1
  if self.server.requests[self.path]==1:
   # Valid TLS request, intentionally no HTTP response: CURLE_GOT_NOTHING.
   self.close_connection=True
   self.connection.shutdown(socket.SHUT_RDWR);return
  body=png(5);self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body);self.wfile.flush()
def main():
 binary=os.path.abspath(sys.argv[1]);baseline=sys.argv[2]=='baseline'
 with tempfile.TemporaryDirectory() as d:
  root=pathlib.Path(d);cert=root/'cert.pem';key=root/'key.pem'
  subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(key),'-out',str(cert),'-subj','/CN=127.0.0.1','-addext','subjectAltName=IP:127.0.0.1'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
  ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key);srv=Server(('127.0.0.1',0),ctx);th=threading.Thread(target=srv.serve_forever,daemon=True);th.start()
  (root/'romfs:').mkdir();(root/'romfs:'/'ca.pem').write_bytes(cert.read_bytes())
  try:
   for mode in ('cancel','normal'):
    for i in range(5):
     srv.requests.clear();r=subprocess.run([binary,f'https://127.0.0.1:{srv.server_port}',mode],cwd=root,capture_output=True,text=True,timeout=10,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'});assert r.returncode==0,(r.stdout,r.stderr);assert not r.stderr,r.stderr
     print(r.stdout.strip(),dict(srv.requests));vals=dict(x.split('=') for x in r.stdout.strip().split())
     if mode=='cancel':
      assert int(vals['wait_after_cancel_ms'])>100 if baseline else int(vals['wait_after_cancel_ms'])<100
      assert int(vals['retries'])==(1 if baseline else 0)
      assert srv.requests['/cancel']==1
     else:assert int(vals['retries'])==1 and int(vals['elapsed_ms'])>=150 and srv.requests['/normal']==2
   print('PASS 5 cancelled and 5 ordinary transient retry paths')
  finally:srv.shutdown();srv.server_close();th.join(timeout=2)
if __name__=='__main__':main()
