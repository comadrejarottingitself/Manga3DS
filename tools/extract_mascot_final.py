from pathlib import Path
from PIL import Image
from scipy.ndimage import distance_transform_edt,label,binary_dilation
import numpy as np
import sys
im=Image.open(sys.argv[1]).convert('RGBA'); a=np.array(im);H,W=a.shape[:2];y,x=np.mgrid[:H,:W];R,G,B,A=np.moveaxis(a,-1,0)
# The metal handle ends above lettering. Keep the entire approved cheek, body and book.
cut=np.where(y<220,815,np.where(y<295,675,np.where(y<345,650,np.where(y<450,643,637))))
keep=(y<535)&(x<cut)
# In the tail's overlapping region, separate the carmine shape from the first M.
keep|=(y>=535)&(x<615)
red=(R>130)&(G<110)&(B<130)&(A>20)&(x<850)&(y>=500)
dist=distance_transform_edt(~red)
extra=(y>=525)&(x>=615)&(x<850)&(red|((R<125)&(G<90)&(B<100)&(dist<=10.5)))
keep|=extra
# Reject detached pieces of the lettering; retain AA pixels bordering the main silhouette.
mask=(A>24)&keep; labels,n=label(mask);counts=np.bincount(labels.ravel());counts[0]=0;largest=labels==np.argmax(counts); smooth=binary_dilation(largest,iterations=2)&keep
# Erase the narrow first-letter spur above tail (manual mask along original contour).
# Only in the area to the right of the character's arm.
mx=np.array([615,640,660,680,700,720,740,755,770,785,800,815,835]);my=np.array([558,563,570,576,582,584,548,548,550,556,568,583,630]);top=np.interp(x,mx,my)
smooth &= ~((x>=615)&(y>=500)&(y<top-3))
a[~smooth]=0;out=Image.fromarray(a);out=out.crop(out.getbbox())
# Local manual cleanup of two letter-overlap spurs, following the original black tail edge.
q=np.array(out);hh,ww=q.shape[:2]; yy,xx=np.mgrid[:hh,:ww]
for left,right,knots,ys in [(550,570,[550,558,565,570],[561,562.8,564.1,565]),(634,652,[634,642,648,652],[585,586.3,586.9,587])]:
 edge=np.interp(xx,knots,ys); region=(xx>=left)&(xx<=right)&(yy<edge+1)&(yy>=530); q[:,:,3][region]=np.minimum(q[:,:,3][region],np.rint(np.clip(yy-edge+.6,0,1)*255).astype('uint8')[region]);q[(q[:,:,3]==0)]=0
out=Image.fromarray(q);out.save(sys.argv[2]);print(out.size)
