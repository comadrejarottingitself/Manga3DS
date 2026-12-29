#pragma once
#include "ui/text.h"
#include "visual/nocturne_theme.h"
#include "shared/color_utils.h"
#include <algorithm>
namespace nocturne_legacy {
// The inherited Text menus are logical RGB565 surfaces, often 240×320;
// never treat these as Canvas BGR8 or use its 240-high clip.
inline u16 rgb(int c){
 if(c==0x94142e||c==0xb71e3c||c==0x211a1e||c==0x21101b||c==0x34202c)c=nocturne_theme::Tone(c);
 return RGB565FromU8((c>>16)&255,(c>>8)&255,c&255);}
static constexpr int Ink=0x090809,Panel=0x211a1e,Carmine=0x94142e,Crimson=0xb71e3c,Ivory=0xeae5da,Muted=0xb9afb0,Terminal=0x8eafa1;
inline void span(Text *t,int x,int y,int w,int h,int color){
 if(!t||w<=0||h<=0)return;int W=t->LogicalWidth(),H=t->LogicalHeight();
 int x0=std::max(0,x),y0=std::max(0,y),x1=std::min(W,x+w),y1=std::min(H,y+h);
 if(x0<x1&&y0<y1)t->FillRect(x0,y0,x1,y1,rgb(color));
}
inline void slant(Text*t,int x,int y,int w,int h,int cut,int color){
 if(h<=0||w<=0)return;cut=std::max(0,std::min(w/3,cut));
 for(int j=0;j<h;j++){int left=cut*(h-j)/h,right=cut*j/h;span(t,x+left,y+j,w-left-right,1,color);}
}
inline void field(Text*t,bool header=false,int headerH=24){
 int w=t->LogicalWidth(),h=t->LogicalHeight();span(t,0,0,w,h,Ink);
 for(int j=0;j<h;j++){int x=w*3/4-j*w/(4*std::max(1,h));span(t,x,j,w-x,1,0x21101b);if(j%5==0)for(int i=x+3;i<w;i+=8)span(t,i,j,1,1,0x34202c);}
 if(header){for(int j=0;j<headerH;j++)span(t,0,j,w-j*w/(std::max(1,headerH)*4),1,Carmine);}
 t->SetTextColorOverride(rgb(Ivory));
}
inline void end(Text*t){t->ClearTextColorOverride();}
}
