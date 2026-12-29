import sys,pathlib,zipfile
from PIL import Image,ImageDraw
root=pathlib.Path(sys.argv[1]);root.mkdir(parents=True,exist_ok=True)
for i,(name,fmt,color) in enumerate([('0001.jpg','JPEG','#c3313a'),('0002.WeBP','WEBP','#25b068'),('0003.PNG','PNG','#245dbb'),('0004.webp','WEBP','#b2a725'),('0010.WEBP','WEBP','#9537bb')]):
 im=Image.new('RGB',(700,900),color);d=ImageDraw.Draw(im);d.rectangle((20,20,680,880),outline='white',width=6);d.text((100,450),f'ORIGINAL SYNTHETIC PAGE {i+1}',fill='white');im.save(root/name,format=fmt,**({'lossless':True} if fmt=='WEBP' else {}))
(root/'bad.webp').write_bytes(b'RIFF\x0c\0\0\0WEBPVP8 \x00\x00\x00\x00')
for archive,names in [('mixed.cbz',['0004.webp','0003.PNG','0002.WeBP','0001.jpg']),('only-webp.cbz',['0010.WEBP','0004.webp','0002.WeBP']),('legacy.cbz',['0003.PNG','0001.jpg']),('invalid.cbz',['bad.webp'])]:
 with zipfile.ZipFile(root/archive,'w',compression=zipfile.ZIP_STORED) as z:
  for name in names:z.write(root/name,name)
  z.writestr('metadata.txt','not a page');z.writestr('folder/',b'')
  assert z.testzip() is None
# Simulate a user replacing an archive under the same name/entry count. Old
# markers cannot distinguish this even when their ordinal maps unambiguously.
replaced=root/'replaced';replaced.mkdir(exist_ok=True)
im=Image.new('RGB',(700,900),'#ed8024');ImageDraw.Draw(im).text((100,450),'REPLACEMENT PAGE',fill='black');im.save(replaced/'0003.PNG',format='PNG')
with zipfile.ZipFile(replaced/'mixed.cbz','w',compression=zipfile.ZIP_STORED) as z:
 for name in ['0004.webp','0003.PNG','0002.WeBP','0001.jpg']:
  z.write((replaced if name=='0003.PNG' else root)/name,name)
 assert z.testzip() is None
