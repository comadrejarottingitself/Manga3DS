#pragma once
// Native Nocturne V4 primitives. Coordinates are logical, RGB888 colors
// are 0xRRGGBB. The sink is a framebuffer-safe Canvas (w,pixel,rect); all
// writes are clipped here too. This header owns no GPU/device assumptions.
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <cstring>
#include "manga_type.h"
#include "visual/nocturne_theme.h"

namespace v4 {
static constexpr int Ink=0x090809, Panel=0x211A1E, Carmine=0x94142E;
static constexpr int Crimson=0xB71E3C, Accent=0xD12B49, Ivory=0xEAE5DA;
static constexpr int Muted=0xB9AFB0, Terminal=0x8EAFA1, MeterOff=0x38282E;
static constexpr int Height=240, Unit=1024;
struct Point { int x,y; };
inline int minv(int a,int b){return a<b?a:b;}
inline int maxv(int a,int b){return a>b?a:b;}
inline int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
inline int absv(int a){return a<0?-a:a;}
inline int mod(int a,int n){int t=a%n;return t<0?t+n:t;}
inline int divRound(int x,int n){return x>=0?(x+n/2)/n:(x-n/2)/n;}
inline int floorDiv(int x,int n){return x>=0?x/n:-((-x+n-1)/n);}
inline int mix8(int a,int b,int opacity){return (a*(255-opacity)+b*opacity+127)/255;}
inline int rgb(int r,int g,int b){return (clamp(r,0,255)<<16)|(clamp(g,0,255)<<8)|clamp(b,0,255);}
inline int mixColor(int a,int b,int opacity){
 return rgb(mix8((a>>16)&255,(b>>16)&255,opacity),mix8((a>>8)&255,(b>>8)&255,opacity),mix8(a&255,b&255,opacity));
}
inline int gray709(int r,int g,int b){return (54*r+183*g+19*b+128)>>8;}

// 0..90deg Q10 sine; exact integral-degree transforms, never trig in draw.
inline int sine(int deg){
 static const int16_t table[91]={0,18,36,54,71,89,107,125,143,160,178,195,213,230,248,265,282,299,316,333,350,367,384,400,416,433,449,465,481,496,512,527,543,558,573,587,602,616,630,644,658,672,685,698,711,724,737,749,761,773,784,796,807,818,828,839,849,859,868,878,887,896,904,912,920,928,935,943,949,956,962,968,974,979,984,989,994,998,1002,1005,1008,1011,1014,1016,1018,1020,1022,1023,1023,1024,1024};
 int a=mod(deg,360),sign=1;
 if(a>=180){a-=180;sign=-1;}
 if(a>90)a=180-a;
 return sign*table[a];
}
inline int cosine(int deg){return sine(deg+90);}
inline Point rotatePoint(Point p,int cx,int cy,int angle){
 const int c=cosine(angle),s=sine(angle),x=p.x-cx,y=p.y-cy;
 return {cx+divRound(x*c-y*s,Unit),cy+divRound(x*s+y*c,Unit)};
}
inline bool inRect(int x,int y,int w,int h){return x>=0&&y>=0&&x<w&&y<h;}

// Production BGR8 Canvas can blend a clipped contiguous run. Host and
// wrapped clip sinks retain the reference pixel path without extra API needs.
template<class Canvas>
inline auto alphaRect(Canvas& c,int x,int y,int w,int h,int co,int a,int)
 -> decltype(c.blendRect(x,y,w,h,co,a),void()){
 c.blendRect(x,y,w,h,co,a);
}
template<class Canvas>
inline void alphaRect(Canvas& c,int x,int y,int w,int h,int co,int a,long){
 for(int py=y;py<y+h;++py)for(int px=x;px<x+w;++px)c.pixel(px,py,co,a);
}
template<class Canvas>
inline void fill(Canvas& c,int x,int y,int w,int h,int col,int alpha=255){
 if(w<=0||h<=0)return;
 int x0=clamp(x,0,c.w),x1=int(std::max<int64_t>(0,std::min<int64_t>(c.w,int64_t(x)+w)));
 int y0=clamp(y,0,Height),y1=int(std::max<int64_t>(0,std::min<int64_t>(Height,int64_t(y)+h)));
 if(x1<=x0||y1<=y0||alpha<=0)return;
 alpha=clamp(alpha,0,255);
 if(alpha==255){c.rect(x0,y0,x1-x0,y1-y0,col);return;}
 alphaRect(c,x0,y0,x1-x0,y1-y0,col,alpha,0);
}
// Even-odd rasterization at pixel centers. Handles non-convex CSS masks,
// no heap and no out-of-screen span requests. 32 vertices is a hard limit.
template<class Canvas>
void polygon(Canvas& c,const Point* pts,size_t n,int color,int alpha=255){
 if(!pts||n<3||n>32||alpha<=0)return;
 int y0=Height,y1=0;
 for(size_t i=0;i<n;++i){y0=minv(y0,pts[i].y);y1=maxv(y1,pts[i].y);}
 y0=clamp(y0,0,Height);y1=clamp(y1,0,Height);
 for(int y=y0;y<y1;++y){
  int64_t hits[32];size_t used=0;const int64_t py=int64_t(y)*2+1;
  for(size_t i=0;i<n;++i){
   Point a=pts[i],b=pts[(i+1)%n];
   if(a.y>b.y){Point t=a;a=b;b=t;}
   if(a.y==b.y||py<int64_t(a.y)*2||py>=int64_t(b.y)*2)continue;
   int64_t hx=int64_t(a.x)*256+(py-int64_t(a.y)*2)*(int64_t(b.x)-a.x)*128/(int64_t(b.y)-a.y);
   size_t j=used++;while(j&&hits[j-1]>hx){hits[j]=hits[j-1];--j;}hits[j]=hx;
  }
  for(size_t i=0;i+1<used;i+=2){
   // ceil((intersection - 0.5) * 1 pixel)
   int64_t l=hits[i]-128,r=hits[i+1]-128;
   l=l>=0?(l+255)/256:l/256;r=r>=0?(r+255)/256:r/256;
   int x0=static_cast<int>(l<0?0:l>c.w?c.w:l),x1=static_cast<int>(r<0?0:r>c.w?c.w:r);
   if(x1>x0)fill(c,x0,y,x1-x0,1,color,alpha);
  }
 }
}
template<class Canvas,size_t N>
inline void polygon(Canvas& c,const Point (&p)[N],int co,int a=255){polygon(c,p,N,co,a);}
template<class Canvas>
void slant(Canvas& c,int x,int y,int w,int h,int cut,int col,int alpha=255){
 cut=clamp(cut,0,maxv(0,w/2));
 const Point p[]={{x+cut,y},{x+w,y},{x+w-cut,y+h},{x,y+h}};
 polygon(c,p,col,alpha);
}
template<class Canvas>
void rotatedRect(Canvas& c,int cx,int cy,int w,int h,int angle,int color,int alpha=255){
 if(w<=0||h<=0)return;
 Point p[]={{cx-w/2,cy-h/2},{cx-w/2+w,cy-h/2},{cx-w/2+w,cy-h/2+h},{cx-w/2,cy-h/2+h}};
 for(size_t i=0;i<4;i++)p[i]=rotatePoint(p[i],cx,cy,angle);
 polygon(c,p,color,alpha);
}
// Source image crop, CSS object-fit:cover. Position 0..100; center by default.
struct Crop {
 int xQ,yQ,wQ,hQ;
};
inline Crop coverCrop(int sw,int sh,int dw,int dh,int vertical=50,int horizontal=50){
 if(sw<=0||sh<=0||dw<=0||dh<=0||sw>8192||sh>8192)return {0,0,0,0};
 int w=sw*256,h=sh*256;
 if(int64_t(sw)*dh>int64_t(sh)*dw)w=static_cast<int>(int64_t(sh)*256*dw/dh);
 else h=static_cast<int>(int64_t(sw)*256*dh/dw);
 return {(sw*256-w)*clamp(horizontal,0,100)/100,(sh*256-h)*clamp(vertical,0,100)/100,w,h};
}
inline int bilinear(const uint8_t* data,int w,int h,int xQ,int yQ){
 // Q8 coordinates; sample clamped edges, independent of sink's format.
 xQ=clamp(xQ,0,(w-1)*256);yQ=clamp(yQ,0,(h-1)*256);
 int x=xQ>>8,y=yQ>>8,fx=xQ&255,fy=yQ&255;
 int xx=minv(x+1,w-1),yy=minv(y+1,h-1);
 const uint8_t* a=data+(size_t(y)*w+x)*3;
 const uint8_t* b=data+(size_t(y)*w+xx)*3;
 const uint8_t* d=data+(size_t(yy)*w+x)*3;
 const uint8_t* e=data+(size_t(yy)*w+xx)*3;
 int c[3];for(int k=0;k<3;++k){const int top=a[k]*(256-fx)+b[k]*fx,bot=d[k]*(256-fx)+e[k]*fx;c[k]=(top*(256-fy)+bot*fy+32768)>>16;}
 return rgb(c[0],c[1],c[2]);
}
inline int saturate(int col,int amount){
 if(amount>=100)return col;
 amount=clamp(amount,0,100);int r=(col>>16)&255,g=(col>>8)&255,b=col&255;
 int l=gray709(r,g,b);
 return rgb((l*(100-amount)+r*amount+50)/100,(l*(100-amount)+g*amount+50)/100,(l*(100-amount)+b*amount+50)/100);
}
// Centered inverse-affine cover. Destination dimensions already incorporate
// the CSS scale (e.g. active tile 107%). angle clockwise in screen coords.
// Shadow offset is local to the rotated card, matching CSS box-shadow.
// Caller supplies exact RGB888 byte count as required by sw*sh*3.
template<class Canvas>
void rotatedCover(Canvas& c,const uint8_t* src,int sw,int sh,int cx,int cy,int w,int h,int angle,int framePx=4,int frameColor=Ivory,int shadowColor=Ink,int dx=8,int dy=8,int saturation=100){
 if(w<=0||h<=0||w>512||h>512||cx < -1024||cx>1024||cy < -1024||cy>1024)return;
 if(sw<=0||sh<=0||sw>8192||sh>8192)src=nullptr;
 framePx=clamp(framePx,0,minv(w,h)/2);
 const int C=cosine(angle),S=sine(angle);
 if(shadowColor>=0&&(dx||dy)){
  const int sx=cx+divRound(dx*C-dy*S,Unit),sy=cy+divRound(dx*S+dy*C,Unit);
  rotatedRect(c,sx,sy,w,h,angle,shadowColor);
 }
 const int ix=w-2*framePx,iy=h-2*framePx;
 const Crop crop=coverCrop(sw,sh,ix,iy);
 const int sourceStepX=ix>0?crop.wQ/ix:0,sourceStepY=iy>0?crop.hQ/iy:0;
 const int ex=(absv(C)*w+absv(S)*h+2*Unit-1)/(2*Unit)+2;
 const int ey=(absv(S)*w+absv(C)*h+2*Unit-1)/(2*Unit)+2;
 const int x0=clamp(cx-ex,0,c.w),x1=clamp(cx+ex+1,0,c.w);
 const int y0=clamp(cy-ey,0,Height),y1=clamp(cy+ey+1,0,Height);
 // Inverse mapping uses Q10 and pixel centers, with fixed incremental x.
 const int blankPanel=nocturne_theme::Tone(Panel),blankLine=nocturne_theme::Tone(0x39212a);
 for(int y=y0;y<y1;++y){
  int uq=(x0-cx)*C+(y-cy)*S+w*Unit/2+(C+S)/2;
  int vq=-(x0-cx)*S+(y-cy)*C+h*Unit/2+(C-S)/2;
  for(int x=x0;x<x1;++x,uq+=C,vq-=S){
   if(uq<0||vq<0||uq>=w*Unit||vq>=h*Unit)continue;
   int u=uq>>10,v=vq>>10;
   if(u<framePx||v<framePx||u>=w-framePx||v>=h-framePx){c.pixel(x,y,frameColor,255);continue;}
   int color=blankPanel;
   if(src&&ix>0&&iy>0){
    const int localU=uq-framePx*Unit,localV=vq-framePx*Unit;
    int sx=crop.xQ+(static_cast<int>((int64_t(localU)*sourceStepX)>>10))-128;
    int sy=crop.yQ+(static_cast<int>((int64_t(localV)*sourceStepY)>>10))-128;
    color=saturate(bilinear(src,sw,sh,sx,sy),saturation);
   }else if((u+2*v)%32<=1)color=blankLine;
   c.pixel(x,y,color,255);
  }
 }
}

// Strict UTF-8 decode. Invalid sequences consume one byte and use '?'.
inline uint32_t nextCodepoint(const std::string& str,size_t& pos){
 if(pos>=str.size())return 0;
 const uint8_t a=static_cast<uint8_t>(str[pos++]);
 if(a<0x80)return a;
 unsigned count=(a>=0xC2&&a<=0xDF)?1:(a>=0xE0&&a<=0xEF)?2:(a>=0xF0&&a<=0xF4)?3:0;
 if(!count||pos+count>str.size())return '?';
 uint32_t cp=a&((1u<<(6-count))-1u);
 size_t next=pos;
 for(unsigned i=0;i<count;++i){uint8_t b=static_cast<uint8_t>(str[next++]);if((b&0xC0)!=0x80)return '?';cp=(cp<<6)|(b&63u);}
 if((count==1&&cp<128)||(count==2&&cp<2048)||(count==3&&cp<65536)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return '?';
 pos=next;return cp;
}
inline int glyph(uint32_t cp){int i=ink::glyphIndex(cp);return i<0?31:i;}
template<class Font>
int textWidth(const std::string& s,const Font& f,int spacing=0){
 int w=0;size_t i=0;while(i<s.size()){int g=glyph(nextCodepoint(s,i));w+=maxv(1,int(f.advance[g])+spacing);if(w>4096)return w;}return w;
}
inline uint8_t* transformedAlphaScratch(){static uint8_t alpha[64*1024];return alpha;}
struct TextMask {
 static constexpr int MaxW=400,MaxH=112;
 uint8_t alpha[MaxW*MaxH]; int w,h,usedW;
 template<class Font> void rasterRow(const std::string& s,const Font& f,int rowY,int spacing){
  int pen=0;size_t pos=0;
  while(pos<s.size()&&pen<w){int gi=glyph(nextCodepoint(s,pos));
   int step=maxv(1,int(f.advance[gi])+spacing);
   // Glyphs that would extend outside width are clipped, rather than write
   // outside the cell. Overlap from negative tracking uses max opacity.
   const uint8_t* mask=f.alpha+size_t(gi)*f.height*f.stride;
   // Keep the original transform-box width/pivot. Only skip the
   // guaranteed transparent tail beyond the rightmost rasterized glyph.
   usedW=maxv(usedW,minv(w,pen+f.stride));
   for(int y=0;y<f.height&&rowY+y<h;++y)for(int x=0;x<f.stride&&pen+x<w;++x){uint8_t a=mask[y*f.stride+x];uint8_t& d=alpha[(rowY+y)*w+pen+x];if(a>d)d=a;}
   pen+=step;
  }
 }
 template<class Font> void raster(const std::string& s,const Font& f,int limit,int spacing){
  w=clamp(limit,1,MaxW);h=clamp(f.height,0,MaxH);
  usedW=0;std::memset(alpha,0,size_t(w)*h);rasterRow(s,f,0,spacing);
 }
 // All lines share one CSS transform box, not separate rotations. Caller
 // owns UTF-8 wrapping and fit-to-screen policy; no allocations here.
 template<class Font> void rasterLines(const std::string* lines,int count,const Font& f,int limit,int spacing,int lineHeight){
  count=clamp(count,1,3);lineHeight=clamp(lineHeight,1,MaxH);
  w=clamp(limit,1,MaxW);h=clamp(f.height+(count-1)*lineHeight,0,MaxH);
  usedW=0;std::memset(alpha,0,size_t(w)*h);
  for(int i=0;i<count&&i*lineHeight<h;++i)rasterRow(lines[i],f,i*lineHeight,spacing);
 }
 uint8_t atQ(int u,int v)const{
  // Bilinear alpha sample; a guard border is transparent to anti-alias
  // the rotated silhouette instead of leaving forward-map holes.
  int x=floorDiv(u,Unit),y=floorDiv(v,Unit),fx=u-x*Unit,fy=v-y*Unit;
  int a,b,d,e;
  // Interior bilinear samples have all four taps in bounds.
  if(x>=0&&x<w-1&&y>=0&&y<h-1){
   const uint8_t* row=alpha+y*w+x;
   a=row[0];b=row[1];d=row[w];e=row[w+1];
  }else{
   a=inRect(x,y,w,h)?alpha[y*w+x]:0;
   b=inRect(x+1,y,w,h)?alpha[y*w+x+1]:0;
   d=inRect(x,y+1,w,h)?alpha[(y+1)*w+x]:0;
   e=inRect(x+1,y+1,w,h)?alpha[(y+1)*w+x+1]:0;
  }
  return static_cast<uint8_t>(((a*(Unit-fx)+b*fx)*(Unit-fy)+(d*(Unit-fx)+e*fx)*fy+Unit*Unit/2)/(Unit*Unit));
 }
 template<class Canvas> void draw(Canvas& c,int x,int y,int angle,int color,int opacity=255,int dx=0,int dy=0)const{
  if(h<=0||opacity<=0)return;
  opacity=clamp(opacity,0,255);
  const int C=cosine(angle),S=sine(angle);
  const int ox=divRound(dx*C-dy*S,Unit),oy=divRound(dx*S+dy*C,Unit);
  // CSS transform origin is the exact center of the unrotated box,
  // including half-pixel centers when the box width/height is odd.
  const int pivotX2=2*(x+ox)+w,pivotY2=2*(y+oy)+h;
  const int cx=pivotX2/2,cy=pivotY2/2;
  const int ex=(absv(C)*w+absv(S)*h+2*Unit-1)/(2*Unit)+2;
  const int ey=(absv(S)*w+absv(C)*h+2*Unit-1)/(2*Unit)+2;
  const int x0=clamp(cx-ex,0,c.w),x1=clamp(cx+ex+1,0,c.w),y0=clamp(cy-ey,0,Height),y1=clamp(cy+ey+1,0,Height);
  for(int py=y0;py<y1;++py){
   int uq=((2*x0+1-pivotX2)*C+(2*py+1-pivotY2)*S)/2 + w*Unit/2-Unit/2;
   int vq=(-(2*x0+1-pivotX2)*S+(2*py+1-pivotY2)*C)/2 + h*Unit/2-Unit/2;
   for(int px=x0;px<x1;++px,uq+=C,vq-=S){
    if(uq < -Unit||vq < -Unit||uq>=usedW*Unit||vq>=h*Unit)continue;
    int a=(atQ(uq,vq)*opacity+127)/255;
    if(a)c.pixel(px,py,color,a);
   }
  }
 }
 // The three layers are integer translations of the same inverse
 // rotation. Sample a shared mask, then composite each entire layer
 // in the original order. At a clipped left edge, signed division
 // can differ by one Q10 unit: compare each row's exact origins and
 // fall back to the original sampling formula if they differ.
 template<class Canvas> void drawStack(Canvas& c,int x,int y,int angle,int color,int opacity,int blackShadow,int carmineShadow)const{
  if(h<=0||opacity<=0)return;
  if(blackShadow<0&&carmineShadow<0){draw(c,x,y,angle,color,opacity);return;}
  opacity=clamp(opacity,0,255);
  const int C=cosine(angle),S=sine(angle);
  const int ex=(absv(C)*w+absv(S)*h+2*Unit-1)/(2*Unit)+2;
  const int ey=(absv(S)*w+absv(C)*h+2*Unit-1)/(2*Unit)+2;
  const int pX=2*x+w,pY=2*y+h;
  struct Layer{int ox,oy,col,x0,x1,y0,y1;};
  Layer layers[3];int count=0,x0=99999,x1=-99999,y0=99999,y1=-99999;
  auto add=[&](int col,int d){
   int ox=divRound(d*C-d*S,Unit),oy=divRound(d*S+d*C,Unit);
   int cx=(pX+2*ox)/2,cy=(pY+2*oy)/2;
   Layer l{ox,oy,col,clamp(cx-ex,0,c.w)-ox,clamp(cx+ex+1,0,c.w)-ox,
                 clamp(cy-ey,0,Height)-oy,clamp(cy+ey+1,0,Height)-oy};
   if(l.x0>=l.x1||l.y0>=l.y1)return;
   layers[count++]=l;x0=minv(x0,l.x0);x1=maxv(x1,l.x1);y0=minv(y0,l.y0);y1=maxv(y1,l.y1);
  };
  if(carmineShadow>=0)add(carmineShadow,5);
  if(blackShadow>=0)add(blackShadow,3);
  add(color,0);
  if(!count)return;
  const int width=x1-x0,height=y1-y0;
  if(count==1||size_t(width)*height>64*1024){
   if(carmineShadow>=0)draw(c,x,y,angle,carmineShadow,opacity,5,5);
   if(blackShadow>=0)draw(c,x,y,angle,blackShadow,opacity,3,3);
   draw(c,x,y,angle,color,opacity);return;
  }
  auto startU=[&](int bx,int by){return ((2*bx+1-pX)*C+(2*by+1-pY)*S)/2 + w*Unit/2-Unit/2;};
  auto startV=[&](int bx,int by){return (-(2*bx+1-pX)*S+(2*by+1-pY)*C)/2 + h*Unit/2-Unit/2;};
  auto sample=[&](int u,int v)->uint8_t{
   if(u < -Unit||v < -Unit||u>=usedW*Unit||v>=h*Unit)return 0;
   return static_cast<uint8_t>((atQ(u,v)*opacity+127)/255);
  };
  uint8_t* const scratch=transformedAlphaScratch();
  for(int py=y0;py<y1;++py){
   int uq=startU(x0,py),vq=startV(x0,py);
   uint8_t* dst=scratch+size_t(py-y0)*width;
   for(int px=x0;px<x1;++px,uq+=C,vq-=S)*dst++=sample(uq,vq);
  }
  for(int i=0;i<count;++i){
   const Layer& l=layers[i];
   for(int py=l.y0;py<l.y1;++py){
    int uq=startU(l.x0,py),vq=startV(l.x0,py),shift=l.x0-x0;
    if(uq==startU(x0,py)+shift*C&&vq==startV(x0,py)-shift*S){
     const uint8_t* src=scratch+size_t(py-y0)*width+shift;
     for(int px=l.x0;px<l.x1;++px,++src)if(*src)c.pixel(px+l.ox,py+l.oy,l.col,*src);
    }else{
     for(int px=l.x0;px<l.x1;++px,uq+=C,vq-=S){const int a=sample(uq,vq);if(a)c.pixel(px+l.ox,py+l.oy,l.col,a);}
    }
   }
  }
 }
};
inline TextMask& textScratch(){static TextMask mask;return mask;}
// x,y is the CSS unrotated top-left; maxWidth is the full CSS transform
// box width (e.g. hero 232 px). Use actual textWidth for wordmarks/labels.
// Single line; caller computes UTF-8-safe line wrapping and line positions.
template<class Canvas,class Font>
void rotatedText(Canvas& c,int x,int y,const std::string& s,const Font& f,int angle,int color,int maxWidth,int blackShadow=Ink,int carmineShadow=nocturne_theme::Tone(Carmine),int letterSpacing=0,int opacity=255){
 if(s.empty()||maxWidth<=0||f.height<=0||f.height>TextMask::MaxH||f.stride<=0)return;
 // One reusable bounded scratch buffer, main UI thread only. No heap.
 TextMask& mask=textScratch();
 mask.raster(s,f,maxWidth,letterSpacing);
 mask.drawStack(c,x,y,angle,color,opacity,blackShadow,carmineShadow);
}

// Two/three-line CSS heading drawn in one rotated alpha mask. All
// text and both offset shadows have a common transform origin.
template<class Canvas,class Font>
void rotatedTextLines(Canvas& c,int x,int y,const std::string* lines,int count,const Font& f,int lineHeight,int angle,int color,int maxWidth,int blackShadow=Ink,int carmineShadow=nocturne_theme::Tone(Carmine),int letterSpacing=0,int opacity=255){
 if(!lines||count<=0||maxWidth<=0||f.height<=0||f.height>TextMask::MaxH||f.stride<=0)return;
 TextMask& mask=textScratch();mask.rasterLines(lines,count,f,maxWidth,letterSpacing,lineHeight);
 mask.drawStack(c,x,y,angle,color,opacity,blackShadow,carmineShadow);
}

// Copy a known full-screen BGR cache via the checked column API when
// available. The generic pixel sink remains the reference/test fallback.
template<class Canvas>
auto copyBgrColumn(Canvas& c,int x,const uint8_t* src,int) -> decltype(c.column(x,239,240),void()) {
 if(uint8_t* dst=c.column(x,239,240))std::memcpy(dst,src,720);
}
template<class Canvas>
void copyBgrColumn(Canvas& c,int x,const uint8_t* src,long) {
 for(int y=239;y>=0;--y,src+=3)c.pixel(x,y,rgb(src[2],src[1],src[0]),255);
}
template<class Canvas>
void copyBgr(Canvas& c,const uint8_t* bytes,int width) {
 if(c.w!=width)return;
 for(int x=0;x<width;++x)copyBgrColumn(c,x,bytes+720*x,0);
}
// A small fixed sprite cache is reused per visible card slot. Store the
// exact source bytes (not pointer identity) so late downloads/replacements
// invalidate correctly, including cache eviction and recycled addresses.
// Transparent spans are copied via checked vertical runs on native Canvas.
template<class Canvas>
auto copyBgrRun(Canvas& c,int x,int y,int n,const uint8_t* src,int) -> decltype(c.column(x,y,n),void()) {
 if(uint8_t* dst=c.column(x,y,n))std::memcpy(dst,src,3*n);
}
template<class Canvas>
void copyBgrRun(Canvas& c,int x,int y,int n,const uint8_t* src,long) {
 for(int j=0;j<n;++j,src+=3)c.pixel(x,y-j,rgb(src[2],src[1],src[0]),255);
}
template<int W,int H,int MaxSW=92,int MaxSH=130> class CoverCache {
 static constexpr int SourceBytes=MaxSW*MaxSH*3;
 uint8_t colors_[W*H*3],opaque_[W*H],source_[SourceBytes];
 int props_[11],theme_=-1;bool valid_=false,present_=false;
 struct Run{uint8_t from,to;};
 Run runs_[W][4];uint8_t counts_[W];
 struct Surface{
  CoverCache& self;int w;
  explicit Surface(CoverCache& owner):self(owner),w(W){}
  void rect(int x,int y,int width,int h,int col){
   for(int a=maxv(0,x);a<minv(W,x+width);++a)for(int b=maxv(0,y);b<minv(H,y+h);++b)pixel(a,b,col);
  }
  void pixel(int x,int y,int col,int alpha=255){
   if(!inRect(x,y,W,H)||alpha!=255)return;
   int i=x*H+H-1-y;self.opaque_[i]=1;auto* p=self.colors_+3*i;p[0]=col;p[1]=col>>8;p[2]=col>>16;
  }
 };
 void compose(const uint8_t* src,const int* prop){
  const int bytes=prop[9]*prop[10]*3;
  if(src)std::memcpy(source_,src,bytes);
  std::memcpy(props_,prop,sizeof props_);present_=src!=nullptr;valid_=true;theme_=nocturne_theme::Current();
  std::memset(opaque_,0,sizeof opaque_);
  Surface surface(*this);
  rotatedCover(surface,src,prop[9],prop[10],W/2,H/2,prop[0],prop[1],prop[2],prop[3],prop[4],prop[5],prop[6],prop[7],prop[8]);
  for(int x=0;x<W;++x){
   int n=0,i=0;
   while(i<H){
    while(i<H&&!opaque_[x*H+i])++i;
    if(i==H)break;
    int a=i;while(i<H&&opaque_[x*H+i])++i;
    if(n==4){n=255;break;}runs_[x][n++]={uint8_t(a),uint8_t(i)};
   }
   counts_[x]=uint8_t(n);
  }
 }
 public:
 template<class Canvas>
 void draw(Canvas& c,const uint8_t* src,int cx,int cy,int w,int h,int angle,int frame,int frameColor,int shadow,int dx,int dy,int saturation,int sw=92,int sh=130,int leftClip=0,int rightClip=400,int topClip=0,int bottomClip=240){
  static_assert(H<255,"bounded sprite run indices");
  if(w<=0||h<=0||sw<=0||sh<=0||sw>MaxSW||sh>MaxSH)return;
  // Do not truncate a geometry outside this fixed slot: rotation extent
  // plus the local shadow displacement must fit, otherwise use original.
  const int ca=cosine(angle),sa=sine(angle),C=absv(ca),S=absv(sa);
  if((C*w+S*h)/Unit+2*absv(divRound(dx*ca-dy*sa,Unit))+5>W ||
     (S*w+C*h)/Unit+2*absv(divRound(dx*sa+dy*ca,Unit))+5>H){
   rotatedCover(c,src,sw,sh,cx,cy,w,h,angle,frame,frameColor,shadow,dx,dy,saturation);return;
  }
  int prop[]={w,h,angle,frame,frameColor,shadow,dx,dy,saturation,sw,sh};
  if(!valid_||theme_!=nocturne_theme::Current()||present_!=(src!=nullptr)||std::memcmp(props_,prop,sizeof prop)!=0||(src&&std::memcmp(source_,src,size_t(sw)*sh*3)!=0))compose(src,prop);
  const int left=cx-W/2,top=cy-H/2;
  for(int i=maxv(0,maxv(0,leftClip)-left);i<minv(W,minv(c.w,rightClip)-left);++i){
   const int low=maxv(0,top+H-minv(Height,bottomClip)),high=minv(H,top+H-maxv(0,topClip));
   if(high<=low)continue;
   if(counts_[i]==255){
    for(int j=low;j<high;++j)if(opaque_[i*H+j]){const auto* p=colors_+3*(i*H+j);c.pixel(left+i,top+H-1-j,rgb(p[2],p[1],p[0]));}
   }else for(int r=0;r<counts_[i];++r){
    int a=maxv(low,runs_[i][r].from),b=minv(high,runs_[i][r].to);
    if(b>a)copyBgrRun(c,left+i,top+H-1-a,b-a,colors_+3*(i*H+a),0);
   }
  }
 }
};
// Native muted print background. Cache storage is independent of either
// physical swap buffer; never retain a framebuffer pointer.
inline int basePixel(int x,int y) {
 int vignette=(x>230?(x-230)/28:0)+(y<45?(45-y)/20:0);
 int base=rgb(9+vignette,8+vignette/2,9+vignette/2);
 if((x+2)%8==0&&(y+2)%8==0)base=mixColor(base,nocturne_theme::Tone(0x9c5261),18);
 return base;
}
template<class Canvas> void cachedBase(Canvas& c) {
 static uint8_t bytes[320*240*3];
 static int built=-1;
 if(c.w!=320){
  c.rect(0,0,c.w,240,Ink);
  for(int y=6;y<240;y+=8)for(int x=6;x<c.w;x+=8)c.pixel(x,y,nocturne_theme::Tone(0x9c5261),18);
  return;
 }
 if(built!=nocturne_theme::Current()){
  for(int x=0;x<320;++x)for(int y=0;y<240;++y){
   int color=basePixel(x,y);auto* p=bytes+3*(x*240+239-y);p[0]=color;p[1]=color>>8;p[2]=color>>16;
  }
  built=nocturne_theme::Current();
 }
 copyBgr(c,bytes,320);
}
// Top CSS background: grayscale contrast(1.5) opacity .55, crimson screen
// blend .7, left irregular Ink mask .91, then print dots and scanlines.
// Image crop cached at 200x120 (24KB/layer), exact 400x240 mask boundaries
// and final textures at native pixel granularity. For a late-arriving cover
// the same key with changed present flag triggers a new fade.
class Backdrop {
 static constexpr int CW=200,CH=120,N=CW*CH;
 uint8_t from_[N],to_[N],sourceSnapshot_[92*130*3];
 uint64_t key_,started_;
 bool valid_,present_,fade_;int sourceW_,sourceH_;
 // Exact RGB888 lookup for zone/scanline/radial-dot edge/luminance.
 // 24 KiB trades repeated channel arithmetic for fixed array lookup.
 // Dot edge approximation has 3 alpha levels (0,10,41), never quantizes
 // the final RGB color itself.
 int colors_[4][2][3][256];
 int lutTheme_;
 // Shared scratch: menus and modal backdrops render serially on the
 // UI owner thread, so retain only the last composed BGR layer.
 struct Packed {uint8_t bytes[400*240*3];uint8_t luminance[N];const Backdrop* owner=nullptr;};
 static Packed& packed(){static Packed p;return p;}
 int cachedWidth_,cachedPhase_;
 static constexpr int FadeMs=180;
 static int screen(int a,int b){return 255-((255-a)*(255-b)+127)/255;}
 void buildLut(){
  if(lutTheme_==nocturne_theme::Current())return;
  const int chroma=nocturne_theme::Tone(0xa01a36);
  const int tone=nocturne_theme::Tone(0x5c1024), neutral=nocturne_theme::Tone(0x151016), dotColor=nocturne_theme::Tone(0x9c5261);
  for(int zone=0;zone<4;++zone)for(int g=0;g<256;++g){
   int contrast=clamp((g-128)*3/2+128,0,255);
   int r=mix8((Ink>>16)&255,contrast,140),gg=mix8((Ink>>8)&255,contrast,140),b=mix8(Ink&255,contrast,140);
   if(zone&1){r=mix8(r,screen(r,(chroma>>16)&255),179);gg=mix8(gg,screen(gg,(chroma>>8)&255),179);b=mix8(b,screen(b,chroma&255),179);}
   if(zone&2){r=mix8(r,(Ink>>16)&255,232);gg=mix8(gg,(Ink>>8)&255,232);b=mix8(b,Ink&255,232);}
   // Darken the open strip and enrich the carmine field, not the artwork.
   const int base=zone&2?rgb(r,gg,b):mixColor(rgb(r,gg,b),zone&1?tone:neutral,zone&1?67:95);
   for(int scan=0;scan<2;++scan)for(int dot=0;dot<3;++dot){
    int col=dot?mixColor(base,dotColor,dot==2?19:5):base;
    colors_[zone][scan][dot][g]=scan?mixColor(col,0,22):col;
   }
  }
  lutTheme_=nocturne_theme::Current();cachedPhase_=-1;
 }
 int phase(uint64_t now)const{
  if(!fade_)return 255;
  uint64_t elapsed=now>=started_?now-started_:0;
  return elapsed>=FadeMs?255:int(elapsed*255/FadeMs);
 }
 void sample(uint8_t* dest,const uint8_t* src,int sw,int sh){
  if(!src||sw<=0||sh<=0||sw>8192||sh>8192){std::memset(dest,0,N);return;}
  Crop crop=coverCrop(sw,sh,CW,CH,25,50);
  for(int y=0;y<CH;++y){int sy=crop.yQ+((2*y+1)*crop.hQ)/(2*CH)-128;
   for(int x=0;x<CW;++x){int sx=crop.xQ+((2*x+1)*crop.wQ)/(2*CW)-128;
    int p=bilinear(src,sw,sh,sx,sy);dest[y*CW+x]=uint8_t(gray709((p>>16)&255,(p>>8)&255,p&255));}
  }
 }
 public:
 Backdrop():key_(0),started_(0),valid_(false),present_(false),fade_(false),sourceW_(0),sourceH_(0),lutTheme_(-1),cachedWidth_(0),cachedPhase_(-1){} // zero image not needed before select
 bool animating(uint64_t now)const{return fade_&&phase(now)<255;}
 int fadeProgress(uint64_t now)const{return phase(now);}
 void reset(){valid_=false;fade_=false;cachedPhase_=-1;}
 bool select(uint64_t key,const uint8_t* rgbData,int sw,int sh,uint64_t now,bool animate=true){
  const bool p=rgbData&&sw>0&&sh>0&&sw<=8192&&sh<=8192;
  const bool thumb=p&&sw==92&&sh==130;
  if(valid_&&key==key_&&p==present_&&sw==sourceW_&&sh==sourceH_&&(!thumb||std::memcmp(sourceSnapshot_,rgbData,sizeof sourceSnapshot_)==0))return false;
  if(thumb)std::memcpy(sourceSnapshot_,rgbData,sizeof sourceSnapshot_);
  if(!valid_||!animate){sample(to_,p?rgbData:nullptr,sw,sh);std::memcpy(from_,to_,N);fade_=false;}
  else{
   const int a=phase(now);
   if(a==255)std::memcpy(from_,to_,N);
   else for(int i=0;i<N;++i)from_[i]=uint8_t(mix8(from_[i],to_[i],a));
   sample(to_,p?rgbData:nullptr,sw,sh);fade_=true;started_=now;
  }
  key_=key;present_=p;sourceW_=sw;sourceH_=sh;valid_=true;cachedPhase_=-1;return true;
 }
 // Public for conformance tests and reference geometry audits.
 static int cutBoundary(int y){return 300-(148*y+120)/240;}
 static int leftBoundary(int y){
  if(y<58)return 256-(44*y+29)/58;
  if(y<91)return 212+(44*(y-58)+16)/33;
  return 256-(64*(y-91)+74)/149;
 }
 static int zoneAt(int x,int y){return (x>=cutBoundary(y)?1:0)|(x<leftBoundary(y)?2:0);}
 template<class Canvas> void draw(Canvas& c,uint64_t key,const uint8_t* src,int sw,int sh,uint64_t now,bool animate=true){
  select(key,src,sw,sh,now,animate);draw(c,now);
 }
 template<class Canvas> void draw(Canvas& c,uint64_t now){
  if(c.w<=0)return;
  if(!valid_)select(0,nullptr,0,0,now,false);
  buildLut();int a=phase(now);if(a==255)fade_=false;
  // At rest and repeated phases this is one checked blit per column.
  // The transient frame is composed once, not once for every swap buffer.
  if(c.w>400)return;
  auto& packedFrame=packed();
  if(packedFrame.owner!=this||cachedWidth_!=c.w||cachedPhase_!=a){
   // Each luminance sample contributes to a 2x2 block. Blend 24k samples
   // once instead of recomputing the same blend for 96k output pixels.
   const uint8_t* lum=to_;
   if(a!=255){for(int i=0;i<N;++i)packedFrame.luminance[i]=uint8_t(mix8(from_[i],to_[i],a));lum=packedFrame.luminance;}
   if(c.w==400){
    // Native width: hoist all phase-independent geometry out of the
    // 96k-pixel loop. styleOffset depends only on x%8 and y; the per-row
    // boundary arrays stay in L1. Output bytes are identical to the
    // generic path below, only with fewer operations per pixel.
    static uint8_t styleOffset[8][Height];static bool styleReady=false;
    if(!styleReady){
     for(int r=0;r<8;++r){const int rx=r-2,dx2=rx*rx;
      for(int y=0;y<Height;++y){const int ry=y%8-2,d=dx2+ry*ry;
       const int dot=d==0?2:d==1?1:0;
       styleOffset[r][y]=uint8_t((y%5==0?4:0)|dot);
      }
     }
     styleReady=true;
    }
    int cut[Height],left[Height],row[Height];
    for(int y=0;y<Height;++y){cut[y]=cutBoundary(y);left[y]=leftBoundary(y);row[y]=(y/2)*CW;}
    for(int x=0;x<400;++x){
     const int xx=x/2;const uint8_t* so=styleOffset[x&7];
     uint8_t* dst=packedFrame.bytes+720*x;
     for(int y=239;y>=0;--y,dst+=3){
      const int g=lum[row[y]+xx];
      const int zone=(x>=cut[y]?1:0)|(x<left[y]?2:0);
      const int col=colors_[zone][so[y]>>2][so[y]&3][g];
      dst[0]=col;dst[1]=col>>8;dst[2]=col>>16;
     }
    }
   }else{
    int cut[Height],left[Height],row[Height],dotY[Height],scan[Height];
    for(int y=0;y<Height;++y){cut[y]=cutBoundary(y);left[y]=leftBoundary(y);row[y]=(y/2)*CW;int r=y%8-2;dotY[y]=r*r;scan[y]=y%5==0;}
    for(int x=0;x<c.w;++x){
     const int x400=x*400/c.w,xx=minv(CW-1,x400/2),rx=x400%8-2;
     uint8_t* dst=packedFrame.bytes+720*x;
     for(int y=239;y>=0;--y,dst+=3){
      const int g=lum[row[y]+xx];
      const int zone=(x400>=cut[y]?1:0)|(x400<left[y]?2:0);
      const int d=rx*rx+dotY[y];
      const int col=colors_[zone][scan[y]][d==0?2:d==1?1:0][g];
      dst[0]=col;dst[1]=col>>8;dst[2]=col>>16;
     }
    }
   }
   packedFrame.owner=this;cachedWidth_=c.w;cachedPhase_=a;
  }
  copyBgr(c,packedFrame.bytes,c.w);
 }
};
// Bottom screen only has ink and the V4 dots (no scanline over text).
template<class Canvas>
void dots(Canvas& c,int base=Ink){
 fill(c,0,0,c.w,Height,base);
 const int dot=nocturne_theme::Tone(0x9c5261);
 for(int y=2;y<Height;y+=5)for(int x=2;x<c.w;x+=5){
  c.pixel(x,y,dot,41);
  if(x>0)c.pixel(x-1,y,dot,41);
  if(x+1<c.w)c.pixel(x+1,y,dot,41);
  if(y>0)c.pixel(x,y-1,dot,41);
  if(y+1<Height)c.pixel(x,y+1,dot,41);
 }
}
// Segments at CSS skew(-20deg), 2 px gap; clamp actual percent; no data
// is invented by this painter. Use overall width 148, h=5 for V4 hero.
template<class Canvas>
void segmented(Canvas& c,int x,int y,int w,int h,int pct,int segments=15,int color=nocturne_theme::Tone(Accent)){
 if(w<=0||h<=0||segments<=0)return;
 segments=clamp(segments,1,64);pct=clamp(pct,0,100);
 const int gap=w>=segments*4?2:1,span=maxv(1,w-(segments-1)*gap);
 const int skew=maxv(1,(h*364+500)/1000);
 for(int i=0;i<segments;++i){int l=x+i*gap+span*i/segments,r=x+i*gap+span*(i+1)/segments;
  // JS approved mock uses rounded segment count; no partial false fill.
  const Point p[]={{l+skew,y},{r+skew,y},{r,y+h},{l,y+h}};
  polygon(c,p,i<(pct*segments+50)/100?color:nocturne_theme::Tone(MeterOff));
 }
}

// Animation state carries only the latest request. No timer waits/no queue:
// a new input interrupts the old visual transition instantly.
class Motion {
 int event_;uint64_t start_;uint32_t duration_;
 public:
 Motion():event_(0),start_(0),duration_(0){}
 void start(int event,uint64_t now,uint32_t duration){event_=event;start_=now;duration_=duration;}
 template<class Enum>void start(Enum event,uint64_t now,uint32_t duration){start(static_cast<int>(event),now,duration);}
 void cancel(){duration_=0;event_=0;}
 int event()const{return event_;}
 int progress(uint64_t now)const{if(!duration_)return Unit;uint64_t t=now>=start_?now-start_:0;return t>=duration_?Unit:int(t*Unit/duration_);}
 bool active(uint64_t now)const{return duration_&&progress(now)<Unit;}
 int easeOut(uint64_t now)const{int r=Unit-progress(now);return Unit-(r*r/Unit);}
 int easeInOut(uint64_t now)const{const int p=progress(now);return int((int64_t(p)*p*(3*Unit-2*p))/(Unit*Unit));}
};
inline int interpolate(int from,int to,int p){return from+divRound((to-from)*clamp(p,0,Unit),Unit);}
} // namespace v4
