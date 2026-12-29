#include "app/version.h"
#include "visual/nocturne_theme.h"
// Visual controller for the native Nocturne V4 translation. No input routing
// or I/O, no artificial wait. Every animation event is replaceable instantly.
namespace NFont=nocturne_reference_fonts;
namespace NV=v4;
static constexpr int nvInk=0x090809,nvIvory=0xeae5da,nvGrey=0xb9afb0,nvGreen=0x8eafa1;
static inline int nvPanel(){return nocturne_theme::Tone(0x211a1e);}
static inline int nvCar(){return nocturne_theme::Tone(0x94142e);}
static inline int nvCrimson(){return nocturne_theme::Tone(0xb71e3c);}
static inline int nvAccent(){return nocturne_theme::Tone(0xd12b49);}
// Persistent preference: Auto (reduce decorative work on Old), Full,
// Reduced, Off. No effect on manga rendering quality or input mappings.
static int nvMotionMode=0;
static bool nvMotionModern=false;
static int nvMotion(){return nvMotionMode==0?(nvMotionModern?1:2):nvMotionMode;}
enum class V4Fx:uint8_t {None,Tab,Focus,Detail,Chapter,Favorite,Mark,Download,Complete,Error,Confirm,Back,Loading};
static int v4BaseDuration(V4Fx fx){
 switch(fx){
 case V4Fx::Tab:return 190;case V4Fx::Focus:return 170;case V4Fx::Detail:return 210;
 case V4Fx::Chapter:return 210;case V4Fx::Favorite:return 240;case V4Fx::Mark:return 150;
 case V4Fx::Download:return 200;case V4Fx::Complete:return 280;case V4Fx::Error:return 170;
 case V4Fx::Confirm:return 160;case V4Fx::Back:return 140;case V4Fx::Loading:return 200;
 default:return 0;}
}
static int v4Duration(V4Fx fx){const int d=v4BaseDuration(fx);return nvMotion()==3?0:nvMotion()==2?d*3/5:d;}
struct V4Animation {
 V4Fx fx=V4Fx::None; uint32_t started=0,lastPaint=0; bool fresh=false;
 void start(V4Fx next,uint32_t now){fx=next;started=lastPaint=now;fresh=fx!=V4Fx::None;}
 int phase(uint32_t now)const{int d=v4Duration(fx);return !d?256:(uint32_t)(now-started)>=(uint32_t)d?256:int((now-started)*256/d);}
 bool frame(uint32_t now){
  if(fx==V4Fx::None)return false;
  if(phase(now)==256){fx=V4Fx::None;fresh=false;return true;}
  if(fresh||(uint32_t)(now-lastPaint)>=(nvMotion()==2?50u:25u)){lastPaint=now;fresh=false;return true;}
  return false;
 }
};
static V4Animation v4anim;
static uint32_t nvNow(){return (uint32_t)osGetTime();}
static void nvStart(V4Fx fx){v4anim.start(fx,nvNow());}
static int nvPhase(){const int r=256-v4anim.phase(nvNow());return 256-r*r/256;}
static bool nvFrame(){return v4anim.frame(nvNow());}
static uint32_t nvBgFrame=0,nvBgUntil=0;
static void nvKickBg(){if(nvMotion()==1){nvBgUntil=nvNow()+200;nvBgFrame=nvNow()-40;}}
static bool nvBackgroundFrame(){if(nvMotion()!=1)return false;uint32_t n=nvNow();if((int32_t)(nvBgUntil-n)<0)return false;if(n-nvBgFrame>=25){nvBgFrame=n;return true;}return false;}

static void nvDots(Canvas &c,int y0=0,int y1=240){
 const int dot=nocturne_theme::Tone(0x9c5261);
 for(int y=y0+6;y<y1;y+=8)for(int x=6;x<c.w;x+=8)c.pixel(x,y,dot,18);
}
static void nvBase(Canvas&c){NV::cachedBase(c);}
static void nvIcon(Canvas&c,visual::IconId id,int x,int y,int col,int size=16){
 const auto bm=visual::GetIcon(id);
 for(int j=0;j<size;j++)for(int i=0;i<size;i++)if(bm.rows[j*16/size][i*16/size]=='#')c.pixel(x+i,y+j,col);
}
static void nvHeader(Canvas &c,const string&title,const string&section,int height=40){
 const NV::Point poly[]={{0,0},{c.w,0},{c.w,height*62/100},{0,height}};
 NV::polygon(c,poly,nvCar());
 const NV::Point low[]={{0,height-8},{c.w,height*62/100-4},{c.w,height*62/100},{0,height}};
 NV::polygon(c,low,nocturne_theme::Tone(0x5b1226));
 const NV::Point gleam[]={{c.w-81,0},{c.w,0},{c.w,4},{c.w-91,7}};
 NV::polygon(c,gleam,nvCrimson());
 const int shake=(v4anim.fx==V4Fx::Tab)?(256-nvPhase())*9/256:0;
 c.type(15-shake,4,title,nvInk,NFont::section26,c.w-58);
 c.type(12-shake,1,title,nvIvory,NFont::section26,c.w-61);
 const int sw=Canvas::width(section,NFont::status10);
 c.type(c.w-sw-8,6,section,nvIvory,NFont::status10,c.w-3);
 // Angular stripe follows a tab change, never covers target labels.
 if(v4anim.fx==V4Fx::Tab){int p=nvPhase();const NV::Point a[]={{0,height-3},{c.w*p/256,height-3},{c.w*p/256+8,height},{0,height}};NV::polygon(c,a,nvAccent());}
}
static void nvAngledButton(Canvas&c,int x,int y,int w,int h,const string&text,bool focus=true,
 const ink::Font&f=NFont::action13,int slant=6){
 const int fill=focus?nvIvory:nvInk,ink=focus?nvInk:nvGrey;
 NV::slant(c,x+2,y+2,w,h,slant,focus?nvCar():nocturne_theme::Tone(0x34212a));
 NV::slant(c,x,y,w,h,slant,focus?nvIvory:nocturne_theme::Tone(0x3a2830));
 NV::slant(c,x+1,y+1,w-2,h-2,slant,fill);
 const NV::Point gloss[]={{x+slant+1,y+1},{x+w-1,y+1},{x+w-3,y+3},{x+slant,y+3}};
 NV::polygon(c,gloss,focus?0xffffff:nocturne_theme::Tone(0x523240),focus?70:108);
 int width=Canvas::width(text,f);
 c.type(x+max(8,(w-width)/2),y+max(0,(h-f.height)/2),text,ink,f,x+w-5);
}
static void nvLabel(Canvas&c,int x,int y,const string&text,int maxW=228){
 int tw=min(maxW-12,Canvas::width(text,NFont::label10));
 int w=min(maxW,tw+20);
 const NV::Point p[]={{x,y+3},{x+w,y-2},{x+w-5,y+15},{x+2,y+18}};
 NV::polygon(c,p,nvIvory);
 NV::rotatedText(c,x+9,y+3,text,NFont::label10,-5,nvInk,w-15,-1,-1,0);
}
static void nvActionFx(Canvas&c,int y=201){
 int p=nvPhase();if(p==256)return;const int w=c.w-20;int dx=p*w/256;
 // Distinct graphic feedback drawn into the narrow accent rail only;
 // actual control targets/text remain stable and readable.
 switch(v4anim.fx){
 case V4Fx::Favorite:case V4Fx::Complete:
  for(int j=0;j<4;j++)c.rect(c.w-32+j*5,y-3-j,3,7,nvIvory);break;
 case V4Fx::Error:
  c.rect(8+(p/32%2)*3,y,w,2,0xd12b49);break;
 case V4Fx::Back:c.rect(10,y,w-dx,2,nvCar());break;
 case V4Fx::Download:c.rect(10,y,dx,2,nvCar());break;
 case V4Fx::Mark:NV::slant(c,10+dx,y-3,10,5,2,nvIvory);break;
 case V4Fx::Loading:c.rect(10+dx/2,y,10,2,nvGreen);break;
 default:break;
 }
}
// Physical touch geometry is centralized. Drawing and hit testing share
// these values; rotated artwork does not change hit targets.
namespace V4Layout {
 constexpr int NavY=203,NavX=4,NavW=62;
 constexpr int FilterY=40,FilterEnd=64,GridX=11,GridY=70,GridStep=76,GridW=68,GridEnd=184;
 constexpr int ListY=42,ListStep=44,ListEnd=174,SettingsStep=30,SettingsEnd=192;
 constexpr int DeleteY=42,DeleteEnd=65,HintY=188;
 inline int navAt(int x,int y){return y>=NavY&&x>=0&&x<320?std::min(4,std::max(0,(x-NavX)/NavW)):-1;}
 inline int filterAt(int x,int y,int n){return n>0&&y>=FilterY&&y<FilterEnd&&x>=10&&x<310?std::min(n-1,(x-10)*n/300):-1;}
 inline int gridAt(int x,int y){if(x<GridX||x>=GridX+4*GridStep||y<GridY||y>=GridEnd)return -1;int i=(x-GridX)/GridStep;return i<4?i:-1;}
 inline int listAt(int y,bool settings){if(y<ListY||y>=(settings?SettingsEnd:ListEnd))return -1;return (y-ListY)/(settings?SettingsStep:ListStep);}
 inline bool deleteAt(int x,int y){return x>=12&&x<308&&y>=DeleteY&&y<DeleteEnd;}
}

static void nvSystem(Canvas&c){
 strip.update();
 c.type(10,9,"Manga",nvIvory,NFont::wordmark22,164);
 c.type(10+Canvas::width("Manga",NFont::wordmark22),9,"3DS",nvAccent(),NFont::wordmark22,168);
 c.rect(284,7,108,19,nvInk);c.rect(284,26,108,1,nvCrimson());
 time_t wall=time(NULL);char clock[10]={};strftime(clock,sizeof clock,"%H:%M",gmtime(&wall));
 c.type(289,10,clock,nvIvory,NFont::status10,320);
 for(int i=0;i<3;i++)c.rect(321+i*3,21-3*(i+1),2,3*(i+1),i<strip.signal?nvGreen:nocturne_theme::Tone(0x493a40));
 c.type(332,10,strip.signal?"NET":"--",nvGreen,NFont::meta8,350);
 c.rect(350,12,15,9,nvGrey);c.rect(365,15,2,3,nvGrey);c.rect(351,13,13,7,nvInk);
 if(strip.valid)c.rect(352,14,11*strip.percent/100,5,strip.charging?nvGreen:nvIvory);
 string v=strip.valid?(string(strip.approx?"~":"")+to_string(strip.percent)+"%"):"--";
 c.type(369,10,v,nvIvory,NFont::meta8,392);
}

#include "manga_nocturne_splash.inc"

#include "visual/nocturne_polish_art.h"
static uint32_t nvMascotFrame=0;
static void nvDrawMascot(Canvas&c,int x,int y,visual::MascotState state,int scale=2){
 // The two menu callers request Read. Prepacked art avoids the old allocated atlas.
 (void)state;const uint32_t n=nvNow();const int motion=nvMotion();
 const auto pose=motion==3?nocturne_polish_art::Pose::Original:(motion!=2&&n%3600u>=3350u&&n%3600u<3530u)?nocturne_polish_art::Pose::Blink:nocturne_polish_art::Pose::Reading;
 nocturne_polish_art::DrawSmall(c,pose,x,y,scale==1?40:80);nvMascotFrame=n;
}
static bool nvMascotTick(){return nvMotion()!=3&&nvNow()-nvMascotFrame>(nvMotion()==2?240u:120u);}

static string nvFit(const string&s,const ink::Font&f,int maxW){
 if(Canvas::width(s,f)<=maxW)return s;
 const int dots=Canvas::width("...",f);
 if(maxW<=dots)return "";
 size_t end=0,p=0;int width=0;
 while(p<s.size()){size_t j=p;int a=f.advance[Canvas::glyphIndex(Canvas::nextCodepoint(s,j))];
  if(width+a>maxW-dots)break;width+=a;end=p=j;}
 return s.substr(0,end)+"...";
}
