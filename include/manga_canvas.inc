#include <cstring>
#include "visual/nocturne_theme.h"
const int bg=0x090809,panel=0x211a1e,red=0xd12b49,white=0xeae5da,muted=0xb9afb0;
struct Canvas{
private:
 nocturne_fb::View fb;
 static nocturne_fb::View capture(gfxScreen_t s){
  if(s!=GFX_TOP&&s!=GFX_BOTTOM)return nocturne_fb::View();
  if(gfxGetScreenFormat(s)!=GSP_BGR8_OES)return nocturne_fb::View();
  const bool wide=s==GFX_TOP&&gfxIsWide();
  if(wide)return nocturne_fb::View();
  u16 stride=0,columns=0;
  u8 *ptr=gfxGetFramebuffer(s,GFX_LEFT,&stride,&columns);
  return nocturne_fb::View::Acquire(ptr,true,stride,columns,s==GFX_TOP?400:320,wide);
 }
public:
 const int w;
 explicit Canvas(gfxScreen_t s):fb(capture(s)),w(fb.width()){}
 bool ready()const{return fb.ready();}
 // Only access for optimized loops: validated vertical run, never raw base.
 u8* column(int x,int y,int count)const{return fb.column(x,y,count);}
 void pixel(int x,int y,int col,int a=255){
  if(a<=0||a>255)return;
  u8 *d=fb.pixel(x,y);if(!d)return;
  if(a==255){d[0]=col;d[1]=col>>8;d[2]=col>>16;return;}
  const int inv=255-a;
  const int c0=col&255,c1=(col>>8)&255,c2=(col>>16)&255;
  d[0]=(u8)(((c0*a+d[0]*inv+128)*257)>>16);
  d[1]=(u8)(((c1*a+d[1]*inv+128)*257)>>16);
  d[2]=(u8)(((c2*a+d[2]*inv+128)*257)>>16);
 }
 void rect(int x,int y,int width,int height,int col){
  const auto clip=fb.clip(x,y,width,height);
  if(clip.empty())return;
  const int x0=clip.x0,x1=clip.x1,y0=clip.y0,y1=clip.y1;
  const u8 b0=col,b1=col>>8,b2=col>>16;
  // The framebuffer is physically column-major. Generate one constant
  // column once, then copy its non-overlapping run to the other columns.
  const int count=y1-y0;
  u8 *first=fb.column(x0,y1-1,count);if(!first)return;
  for(int j=0;j<count;++j){first[3*j]=b0;first[3*j+1]=b1;first[3*j+2]=b2;}
  for(int i=x0+1;i<x1;i++){
   u8*d=fb.column(i,y1-1,count);if(!d)continue;
   if(count>=8)std::memcpy(d,first,size_t(count)*3);
   else for(int j=0;j<count;++j){d[3*j]=b0;d[3*j+1]=b1;d[3*j+2]=b2;}
  }
 }
 // Rounded source-over exactly matches pixel(). The repeated color
 // multiplication and checked address lookup happen once per column/run.
 void blendRect(int x,int y,int width,int height,int col,int a){
  if(a<=0||a>255)return;
  if(a==255){rect(x,y,width,height,col);return;}
  const auto clip=fb.clip(x,y,width,height);if(clip.empty())return;
  const int count=clip.y1-clip.y0,inv=255-a;
  const int c0=(col&255)*a+128,c1=((col>>8)&255)*a+128,c2=((col>>16)&255)*a+128;
  for(int px=clip.x0;px<clip.x1;++px){
   u8*d=fb.column(px,clip.y1-1,count);if(!d)continue;
   for(int j=0;j<count;++j,d+=3){
    d[0]=(u8)(((c0+d[0]*inv)*257)>>16);
    d[1]=(u8)(((c1+d[1]*inv)*257)>>16);
    d[2]=(u8)(((c2+d[2]*inv)*257)>>16);
   }
  }
 }
 void Pixel(int x,int y,visual::Color color){pixel(x,y,color);}
 void BlendPixel(int x,int y,visual::Color color,int alpha){pixel(x,y,color,alpha);}
 int Width()const{return w;} int Height()const{return 240;}
 static unsigned int nextCodepoint(const string&s,size_t&i){
  unsigned char c=s[i];
  if(c<0x80){++i;return c;}
  int n=(c&0xE0)==0xC0?2:(c&0xF0)==0xE0?3:4;
  unsigned int cp=c&((n==2)?0x1Fu:(n==3)?0x0Fu:0x07u);
  for(int k=1;k<n&&i+k<(int)s.size();++k)cp=(cp<<6)|((unsigned char)s[i+k]&0x3Fu);
  i+=n;
  return cp;
 }
 static int glyphIndex(unsigned int cp){int g=ink::glyphIndex(cp);return g<0?31:g;}
 static int width(const string&s,const ink::Font&f=ink::small){
  int n=0;size_t i=0;
  while(i<s.size()){size_t j=i;unsigned int cp=nextCodepoint(s,j);n+=f.advance[glyphIndex(cp)];i=j;}
  return n;
 }
 void type(int x,int y,const string&s,int col,const ink::Font&f,int limit=400){
  if(!ready())return;
  const int maxX=min(limit,w);
  const int c0=col&255,c1=(col>>8)&255,c2=(col>>16)&255;
  size_t i=0;
  while(i<s.size()){
   size_t j=i;unsigned int cp=nextCodepoint(s,j);
   int g=glyphIndex(cp);
   if(x>maxX-f.advance[g])break;
   const u8 *a=f.alpha+g*f.height*f.stride;
   // Clip per glyph, resolve one address per physical column and walk
   // contiguous BGR memory. Pixel order is immaterial within one glyph;
   // the original rounded alpha blend and glyph overlap order stay exact.
   const auto clip=fb.clip(x,y,f.stride,f.height);
   if(!clip.empty())for(int px=clip.x0;px<clip.x1;++px){
    u8 *d=fb.column(px,clip.y1-1,clip.y1-clip.y0);if(!d)continue;
    const int ax=px-x;
    for(int py=clip.y1-1;py>=clip.y0;--py,d+=3){
     const int al=a[(py-y)*f.stride+ax];
     if(!al)continue;
     if(al==255){d[0]=c0;d[1]=c1;d[2]=c2;}
     else{
      const int inv=255-al;
      d[0]=(u8)(((c0*al+d[0]*inv+128)*257)>>16);
      d[1]=(u8)(((c1*al+d[1]*inv+128)*257)>>16);
      d[2]=(u8)(((c2*al+d[2]*inv+128)*257)>>16);
     }
    }
   }
   x+=f.advance[g];
   i=j;
  }
 }
 void label(int x,int y,const string&s,int col=white,int z=1){
  type(x,y-3,s,col,z==1?ink::small:ink::large);
 }
 void mark(int x,int y,int size,int gap=0){
  for(int j=0;j<size;++j){
   int shift=(size-j)/4;
   for(int k=0;k<3;++k){
    int h=k==1?size*2/3:size;
    if(j<h)rect(x+shift+k*size/3+(k-1)*gap,y+j,max(1,size/4),1,k==1?white:nocturne_theme::Tone(red));
   }
  }
 }
};
// UTF-8 safe helpers: never split a multi-byte sequence when truncating or wrapping.
static string utf8Prefix(const string &s,int maxChars){
 size_t i=0;int n=0;
 while(i<s.size()&&n<maxChars){size_t j=i;Canvas::nextCodepoint(s,j);i=j;++n;}
 return s.substr(0,i);
}
static string utf8Line(const string &s,size_t &pos,int maxChars,int maxPx=370){
 const size_t start=pos;int n=0,px=0;
 while(pos<s.size()&&n<maxChars){
  size_t j=pos;unsigned cp=Canvas::nextCodepoint(s,j);
  const int adv=ink::small.advance[Canvas::glyphIndex(cp)];
  if(px+adv>maxPx&&n>0)break;
  px+=adv;pos=j;++n;
 }
 return s.substr(start,pos-start);
}
static void identity(Canvas &c,int x,int y){
 c.mark(x,y+3,14);c.type(x+22,y,"MANGA",white,ink::small);
 c.type(x+24+Canvas::width("MANGA"),y,"3DS",nocturne_theme::Tone(red),ink::small);
}
static void bootFrame(int frame){
 Canvas t(GFX_TOP);
 t.rect(0,0,400,240,0x050507);
 int q=36-min(frame,36),slide=q*q/10;
 for(int y=0;y<240;y++){
  int x=294-y/3+slide;
  t.rect(x,y,95,1,nocturne_theme::Tone(0x170810));t.rect(x+101,y,4,1,nocturne_theme::Tone(0x470e1b));
 }
 for(int y=0;y<240;y+=5)for(int x=300-y/3+slide;x<390-y/3+slide;x+=5)t.pixel(x,y,nocturne_theme::Tone(0x87243a));
 int word=Canvas::width("MANGA3DS",ink::logo),start=(400-word)/2;
 t.mark(171,65,48,slide);
 t.type(start-slide,121,"MANGA",white,ink::logo);
 t.type(start+Canvas::width("MANGA",ink::logo)+slide,121,"3DS",nocturne_theme::Tone(red),ink::logo);
 t.rect(start,170,word,2,nocturne_theme::Tone(0x29202a));
 t.rect(start,170,word*min(frame,36)/36,2,nocturne_theme::Tone(red));
}
static void boot(){
 for(int i=0;i<=36 && aptMainLoop();i++){
  hidScanInput();if(hidKeysDown())i=36;
  bootFrame(i);gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
 }
 bootFrame(36);gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
}
struct SystemStrip{
 u64 next=0;u8 percent=0;bool charging=false,approx=false,valid=false;int signal=0;
 bool update(){
  u64 now=osGetTime();if(now<next)return false;
  next=now+5000;
#ifdef __3DS__
  signal=min(3,(int)osGetWifiStrength());
  valid=battery_utils::ReadBatteryState(&percent,&charging,&approx);
#else
  signal=2;valid=true;percent=78;
#endif
  return true;
 }
 void draw(Canvas&t){
  update();identity(t,12,5);
  time_t now=time(NULL);char clock[10]={};strftime(clock,sizeof clock,"%H:%M",gmtime(&now));
  t.type(350,5,clock,white,ink::small);
  for(int i=0;i<3;i++)t.rect(252+i*5,18-3*(i+1),3,3*(i+1),i<signal?white:0x45454f);
  string val=valid?(string(charging?"+":"")+(approx?"~":"")+to_string(percent)+"%"):"--";
  t.type(311-Canvas::width(val),5,val,white,ink::small);
  t.rect(317,8,20,10,muted);t.rect(337,11,2,4,muted);t.rect(318,9,18,8,bg);
  if(valid)t.rect(319,10,16*percent/100,6,charging?0x58e6bf:percent<=15?red:white);
 }
};
static SystemStrip strip;
