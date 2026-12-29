import hashlib,http.server,json,pathlib,ssl,struct,subprocess,sys,tempfile,threading
binary=pathlib.Path(sys.argv[1]).resolve(); repo='https://api.github.com/repos/comadrejarottingitself/Manga3DS/releases'; web='https://github.com/comadrejarottingitself/Manga3DS/releases'; name='Manga3DS-0.2.2.cia'; tag='v0.2.2'; asset=web+'/download/'+tag+'/'+name
align=lambda n:(n+63)&~63
start=align(align(align(0x2020)+64)+64);tmd=0xc00;base=start+0x140;body=align(start+tmd);size=0x400
cia=bytearray(body+size);struct.pack_into('<IHHIIIIQ',cia,0,0x2020,0,0,64,64,tmd,0,size);struct.pack_into('>I',cia,start,0x10004);struct.pack_into('>Q',cia,base+76,0x000400000F4A7300);struct.pack_into('>HH',cia,base+0x9c,61,1);struct.pack_into('>Q',cia,base+0x9c4+8,size);cia[body+0x100:body+0x104]=b'NCCH';struct.pack_into('<Q',cia,body+0x118,0x000400000F4A7300)
metadata=json.dumps(dict(id=42,url=repo+'/42',assets_url=repo+'/42/assets',html_url=web+'/tag/'+tag,tag_name=tag,draft=False,prerelease=False,published_at='2030-01-01T00:00:00Z',assets=[dict(id=8,name=name,state='uploaded',size=len(cia),url=repo+'/assets/8',browser_download_url=asset,digest='sha256:'+hashlib.sha256(cia).hexdigest())])).encode()
class Handler(http.server.BaseHTTPRequestHandler):
 protocol_version='HTTP/1.1'
 def log_message(self,*a):pass
 def do_GET(self):
  host=self.headers['Host'];self.server.requests.append((host,self.path));assert not self.headers.get('Authorization') and not self.headers.get('Cookie') and not self.headers.get('Referer')
  if host=='api.github.com':assert self.path=='/repos/comadrejarottingitself/Manga3DS/releases/latest';data=metadata;code=200
  elif host=='github.com':
   assert self.path=='/comadrejarottingitself/Manga3DS/releases/download/'+tag+'/'+name
   self.send_response(302);self.send_header('Location','https://github.com.evil.invalid/never' if self.server.mode=='denyredirect' else 'https://release-assets.githubusercontent.com/fixture?token=synthetic');self.send_header('Content-Length','13');self.send_header('Connection','close');self.close_connection=True;self.end_headers();self.wfile.write(b'redirect body');return
  else:assert host=='release-assets.githubusercontent.com' and self.path=='/fixture?token=synthetic';data=cia;code=200
  self.send_response(code);self.send_header('Content-Length',str(len(data)));self.send_header('Connection','close');self.close_connection=True;self.end_headers();self.wfile.write(data)
for mode in ('ok','denyredirect','wrongcert'):
 with tempfile.TemporaryDirectory() as d:
  p=pathlib.Path(d);(p/'romfs:').mkdir();cert=p/'romfs:'/'ca.pem';key=p/'key.pem';san='DNS:wrong.invalid' if mode=='wrongcert' else 'DNS:api.github.com,DNS:github.com,DNS:release-assets.githubusercontent.com,DNS:objects.githubusercontent.com'
  subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(key),'-out',str(cert),'-subj','/CN=fixture','-addext','subjectAltName='+san],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
  srv=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler);srv.mode=mode;srv.requests=[];ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key);srv.socket=ctx.wrap_socket(srv.socket,server_side=True);th=threading.Thread(target=srv.serve_forever,daemon=True);th.start()
  try:
   proc=subprocess.run([binary,str(srv.server_address[1]),mode],cwd=p,check=True,timeout=20,capture_output=True,text=True);print(proc.stdout.strip())
   assert len(srv.requests)==(3 if mode=='ok' else 2 if mode=='denyredirect' else 0),srv.requests
   if mode=='ok':assert (p/'stage'/name).read_bytes()==cia and len(list((p/'stage').iterdir()))==1
   elif mode=='denyredirect':assert not list((p/'stage').iterdir())
  finally:srv.shutdown();srv.server_close();th.join(timeout=2)
