#!/usr/bin/env python3
"""Independent zbar decode of the six actual native host framebuffer captures."""
import ctypes as C
from pathlib import Path
from PIL import Image
import sys
z=C.CDLL('libzbar.so.0')
z.zbar_image_scanner_create.restype=C.c_void_p
z.zbar_image_create.restype=C.c_void_p
z.zbar_image_set_format.argtypes=[C.c_void_p,C.c_ulong]
z.zbar_image_set_size.argtypes=[C.c_void_p,C.c_uint,C.c_uint]
z.zbar_image_set_data.argtypes=[C.c_void_p,C.c_void_p,C.c_ulong,C.c_void_p]
z.zbar_scan_image.argtypes=[C.c_void_p,C.c_void_p];z.zbar_scan_image.restype=C.c_int
z.zbar_image_first_symbol.argtypes=[C.c_void_p];z.zbar_image_first_symbol.restype=C.c_void_p
z.zbar_symbol_get_data.argtypes=[C.c_void_p];z.zbar_symbol_get_data.restype=C.c_char_p
z.zbar_image_destroy.argtypes=[C.c_void_p]
z.zbar_image_scanner_destroy.argtypes=[C.c_void_p]
for name in ['es','en','ru','fr','pt-br','it']:
    p=Path(sys.argv[1])/f'{name}_lesson_7_bottom.ppm'
    im=Image.open(p).convert('L');buf=C.create_string_buffer(im.tobytes());scanner=z.zbar_image_scanner_create();img=z.zbar_image_create()
    z.zbar_image_set_format(img,int.from_bytes(b'Y800','little'));z.zbar_image_set_size(img,*im.size);z.zbar_image_set_data(img,buf,len(buf)-1,None)
    n=z.zbar_scan_image(scanner,img);assert n>=1,(name,n)
    u=z.zbar_symbol_get_data(z.zbar_image_first_symbol(img)).decode()
    assert u=='https://github.com/comadrejarottingitself/Manga3DS',u
    print('PASS QR',name,u);z.zbar_image_destroy(img);z.zbar_image_scanner_destroy(scanner)
