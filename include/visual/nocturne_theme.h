#pragma once
// Private Nocturne accent themes. The default is byte-identical to legacy.
// Only call Tone on UI chrome; never on page data, artwork, warning text,
// semantic success/error colors, or computed image pixels.
#include <string>
#include <vector>
namespace nocturne_theme {
enum Id { Carmine=0, Blue, Violet, Green, Amber, Count };
inline int& CurrentSlot(){static int selected=Carmine;return selected;}
inline int Current(){ return CurrentSlot(); }
inline bool Valid(int id){return id>=0&&id<Count;}
inline bool Set(int id){if(!Valid(id))return false;CurrentSlot()=id;return true;}
inline int Parse(const std::vector<std::string>& values){
 return values.size()==1&&values[0].size()==1&&values[0][0]>='0'&&values[0][0]<'0'+Count?values[0][0]-'0':Carmine;
}
inline const char* Label(int id){
 static const char* names[]={"Carmesí","Azul","Violeta","Verde","Ámbar"};
 return names[Valid(id)?id:Carmine];
}
inline int Tone(int color){
 const int id=Current(); if(id==Carmine)return color;
 // Calibrated core chroma: dark header under ivory, medium edge, brighter
 // accent on ink. Keep separate red error and green success semantic colors.
 static const int core[5][4]={{0x94142e,0xb71e3c,0xd12b49,0xa01a36},
 {0x174e8e,0x2669ad,0x569fef,0x23568e},
 {0x623789,0x8252a9,0xac82d9,0x6a3b8f},
 {0x14614d,0x1e8162,0x4abc92,0x1b6a51},
 {0x775019,0x9c6a23,0xe3aa54,0x836024}};
 switch(color){case 0x94142e:return core[id][0];case 0xb71e3c:return core[id][1];case 0xd12b49:return core[id][2];case 0xa01a36:return core[id][3];}
 // The remaining inputs are individually audited red/pink shadow and print
 // colors. Transform chroma around the darkest original channel; keep black,
 // white and content art untouched. Integer, no allocation or trigonometry.
 int r=(color>>16)&255,g=(color>>8)&255,b=color&255;
 const int lo=g<b?g:b,span=r-lo;
 if(span<=0)return color;
 static const int hue[5][3]={{255,0,50},{0,110,255},{150,35,255},{0,200,125},{255,145,0}};
 int out[3];for(int c=0;c<3;c++)out[c]=lo+(span*hue[id][c]+127)/255;
 return (out[0]<<16)|(out[1]<<8)|out[2];
}
} // namespace nocturne_theme
