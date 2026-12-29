#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "visual/nocturne_theme.h"
#include "visual/nocturne_v4_engine.h"
#include "manga_translations.h"
struct Surface{
 int w;
 std::vector<int> pix;
 explicit Surface(int width):w(width),pix(w*240){}
 void pixel(int x,int y,int c,int a=255){
  assert(x>=0&&x<w&&y>=0&&y<240);auto&i=pix[y*w+x];i=v4::mixColor(i,c,a);
 }
 void rect(int x,int y,int width,int h,int color){for(int j=y;j<y+h;++j)for(int i=x;i<x+width;++i)pixel(i,j,color);}
};
double luma(int c){
 double o[3];for(int i=0;i<3;i++){double v=((c>>(16-i*8))&255)/255.0;o[i]=v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);}
 return .2126*o[0]+.7152*o[1]+.0722*o[2];
}
double contrast(int a,int b){auto x=luma(a),y=luma(b);return (std::max(x,y)+.05)/(std::min(x,y)+.05);}
int main(){
 using namespace nocturne_theme;using namespace m3::locale;
 assert(Parse({})==Carmine&&Parse({"9"})==Carmine&&Parse({"2","1"})==Carmine&&Parse({"-1"})==Carmine&&Current()==Carmine);
 assert(!Set(-1)&&!Set(Count)&&Current()==Carmine);
 for(int i=0;i<Count;i++){
  assert(Parse({std::to_string(i)})==i&&Set(i));
  for(auto lang:{Lang::En,Lang::Ru})assert(Translate(lang,Label(i))!=Label(i));
  assert(contrast(Tone(0x94142e),0xeae5da)>=4.5);
  // Accent wordmark is large, 3:1 min. For new themes targeted >4.5:1.
  assert(contrast(Tone(0xd12b49),0x090809)>=(i==0?3.0:4.5));
 }
 Surface b(320),t(400);
 v4::Backdrop backdrop;
 std::vector<uint8_t> rgb(92*130*3,0);
 for(size_t i=0;i<rgb.size();++i)rgb[i]=uint8_t(i*37+i/3);
 Set(Carmine);
 v4::cachedBase(b);backdrop.draw(t,1,rgb.data(),92,130,1000,false);
 auto oldb=b.pix,oldt=t.pix;
 for(int i=1;i<Count;++i){
  Set(i);v4::cachedBase(b);backdrop.draw(t,1000);
  assert(b.pix!=oldb&&t.pix!=oldt);auto coloured=t.pix;backdrop.draw(t,1000);assert(t.pix==coloured);
  Set(Carmine);v4::cachedBase(b);backdrop.draw(t,1000);assert(b.pix==oldb&&t.pix==oldt);
 }
 // A placeholder with unchanged frame/shadow may be cached independently
 // of theme. It must still refresh its decorative diagonal.
 v4::CoverCache<116,138> cache;
 auto placeholder=[&](int theme){Set(theme);Surface result(320);cache.draw(result,nullptr,160,120,92,130,0,0,0xeae5da,-1,0,0,100);return result.pix;};
 auto missing=placeholder(Carmine);
 for(int i=1;i<Count;++i){assert(placeholder(i)!=missing);assert(placeholder(Carmine)==missing);}
 // Artwork crop remains unchanged under all themes, if no explicit UI frame/shadow.
 auto renderPage=[&](int theme){Set(theme);Surface result(320);v4::rotatedCover(result,rgb.data(),92,130,160,120,92,130,0,0,-1,-1,0,0,100);return result.pix;};
 auto page=renderPage(Carmine);for(int i=1;i<Count;++i)assert(renderPage(i)==page);
 puts("PASS: strict settings parse, 5 themes, EN/RU labels, text contrast, live cache invalidation, default reconstruction, unchanged artwork pixels");
}
