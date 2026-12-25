#pragma once
// Host ONLY: logical RGB565 Text adapter with 400-pixel production stride.
// Font coverage/metrics/raster come from project LiberationSans at 12/14/18px
// generated with Pillow/FreeType; not the native TextRenderer implementation.
#include <3ds.h>
#include "shared/text_token_constants.h"
#include "shared/text_unicode_utils.h"
#include "shared/text_screen_geometry.h"
#include "shared/color_utils.h"
#include "controls_font_fixture.inc"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
class Text {
  static const int S=400,Guard=64;
  static constexpr u16 Canary=0x5a5a;
  std::vector<u16> left_,right_;
  int x_=0,y_=0,style_=TEXT_STYLE_BROWSER,pixel_size_=14;
  int color_mode_=1;
  u16 ink_=0xffff;
  const ControlsFont &font()const{for(const auto &f:controls_fonts)if(f.size==pixel_size_)return f;return controls_fonts[0];}
  const ControlsGlyph &glyph(u32 cp) const {
    const auto &f=font();
    for(unsigned i=f.start;i<f.start+f.count;++i)if(controls_glyphs[i].cp==cp)return controls_glyphs[i];
    for(unsigned i=f.start;i<f.start+f.count;++i)if(controls_glyphs[i].cp=='?')return controls_glyphs[i];
    return controls_glyphs[f.start];
  }
  void put(int x,int y,int alpha,u16 color){
    if(x<0||y<0||x>=LogicalWidth()||y>=LogicalHeight()||alpha<=0)return;
    auto& p=screen[y*S+x];if(alpha==255){p=color;return;}
    int r,g,b,rr,gg,bb;UnpackRgb565(p,&r,&g,&b);UnpackRgb565(color,&rr,&gg,&bb);
    p=RGB565FromU8((r*(255-alpha)+rr*alpha+127)/255,(g*(255-alpha)+gg*alpha+127)/255,(b*(255-alpha)+bb*alpha+127)/255);
  }
public:
  Text():left_(S*S+Guard*2,0),right_(S*S+Guard*2,0){screenleft=left_.data()+Guard;screenright=right_.data()+Guard;screen=screenright;Reset();}
  u16 *screen=nullptr,*screenleft=nullptr,*screenright=nullptr;
  struct {int bottom=0,right=0;} margin;
  bool text_color_override=false, landscape=false, wrap=false;
  int BufferStride() const{return S;}
  int LogicalWidthFor(bool top)const{return landscape?(top?400:320):240;}
  int LogicalHeightFor(bool top)const{return landscape?240:(top?400:320);}
  int LogicalWidth() const{return LogicalWidthFor(screen==screenleft);}
  int LogicalHeight() const{return LogicalHeightFor(screen==screenleft);}
  void Reset(){std::fill(left_.begin(),left_.end(),u16(Canary));std::fill(right_.begin(),right_.end(),u16(Canary));}
  void CheckCanaries()const{
    const auto check=[&](const std::vector<u16>&v,bool top){
      for(int i=0;i<Guard;i++)assert(v[i]==Canary&&v[v.size()-1-i]==Canary);
      int W=LogicalWidthFor(top),H=LogicalHeightFor(top);
      for(int yy=0;yy<S;yy++)for(int xx=0;xx<S;xx++)if(xx>=W||yy>=H)assert(v[Guard+yy*S+xx]==Canary);
    };check(left_,true);check(right_,false);
  }
  u16* GetScreen(){return screen;}void SetScreen(u16 *s){screen=s;}
  int GetPixelSize()const{return pixel_size_;}void SetPixelSize(int s){pixel_size_=s;}
  int GetStyle()const{return style_;}void SetStyle(int s){style_=s;}
  int GetHeight()const{return font().ascent+font().descent;}
  int GetAscent()const{return font().ascent;}int GetDescent()const{return font().descent;}
  int GetAdvance(u32 cp,u8=TEXT_STYLE_REGULAR)const{return glyph(cp).advance;}
  int GetStringAdvance(const char*s){int total=0;while(s&&*s){u32 cp=0;auto n=GetCharCode(s,&cp);if(!n)break;total+=GetAdvance(cp);s+=n;}return total;}
  u8 GetCharCode(const char*s,u32*cp){return text_unicode_utils::DecodeNextDisplayCodepoint(s,std::strlen(s),cp);}
  u8 GetCharCountInsideWidth(const char*s,u8,u8 width){int count=0,total=0;while(*s){u32 cp=0;auto n=GetCharCode(s,&cp);if(!n||total+GetAdvance(cp)>width||count==255)break;total+=GetAdvance(cp);++count;s+=n;}return count;}
  void SetTextColorOverride(u16 c){text_color_override=true;ink_=c;}void ClearTextColorOverride(){text_color_override=false;}
  u16 GetFgColor()const{return text_color_override?ink_:0xffff;}u16 GetBgColor()const{return 0;}
  int GetColorMode()const{return color_mode_;}void SetColorMode(int m){color_mode_=m;}
  void SetPen(u16 x,u16 y){x_=x;y_=y;}
  void MarkScreenDirtyRect(u16*,int,int,int,int){}
  void MarkAllScreensDirty(){}
  void FillRect(u16 xl,u16 yl,u16 xh,u16 yh,u16 c){
    int W=LogicalWidth(),H=LogicalHeight();if(xl>=W||yl>=H)return;
    for(int y=yl;y<std::min<int>(yh,H);y++)for(int x=xl;x<std::min<int>(xh,W);x++)screen[y*S+x]=c;
  }
  void DrawRect(u16 xl,u16 yl,u16 xh,u16 yh,u16 c){
    if(xl>=xh||yl>=yh)return;
    for(int x=xl;x<xh;x++){put(x,yl,255,c);put(x,yh-1,255,c);}
    for(int y=yl;y<yh;y++){put(xl,y,255,c);put(xh-1,y,255,c);}
  }
  void ClearScreen(){FillRect(0,0,LogicalWidth(),LogicalHeight(),0);}
  bool IsAutoWrapEnabled()const{return wrap;}void SetAutoWrapEnabled(bool w){wrap=w;}
  u8 GetOrientation()const{return landscape?2:0;}
  void PrintString(const char*s){PrintString(s,(u8)style_);}
  void PrintString(const char*s,u8){while(s&&*s){u32 cp=0;auto n=GetCharCode(s,&cp);if(!n)break;auto& g=glyph(cp);for(int dy=0;dy<g.h;dy++)for(int dx=0;dx<g.w;dx++)put(x_+g.ox+dx,y_+g.oy+dy,controls_alpha[g.offset+dy*g.w+dx],GetFgColor());x_+=g.advance;s+=n;}}
};
inline int ScreenHeightPx(const u16*s,const Text*t){return t->LogicalHeightFor(s==t->screenleft);}
