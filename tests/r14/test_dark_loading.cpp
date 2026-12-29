#include "reader/manga_reader_copy.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
using u16=uint16_t;
static const int TEXT_STYLE_BROWSER=1;
namespace m3 {static locale::Lang language=locale::Lang::En;locale::Lang UiLanguage(){return language;}}
struct Book {struct CbzState {bool loading_placeholder=false;};};
struct Text {
  struct Margins {int bottom=12;} margin;
  std::vector<u16> left,right;
  u16 *screenleft,*screenright,*screen;
  int color=0,style=7,x=0,y=0;
  struct Draw {u16*screen;int color,style;std::string value;};
  std::vector<Draw> draws;
  Text():left(400*400,0x1234),right(400*400,0x5678),screenleft(left.data()),screenright(right.data()),screen(screenright){}
  int GetStyle(){return style;}
  int GetColorMode(){return color;}
  u16*GetScreen(){return screen;}
  void SetStyle(int s){style=s;}
  void SetColorMode(int c){color=c;}
  void SetScreen(u16 *s){screen=s;}
  void ClearScreen(){std::fill(screen,screen+400*400,color==1?0x0000:0xffff);}
  void SetPen(int px,int py){x=px;y=py;}
  void PrintString(const char *v){draws.push_back({screen,color,style,v});assert(x==14&&y==28);screen[28*400+14]=color==1?0xffff:0;}
};
#include "dark_loading_under_test.inc"
static void check_restore(Text&t,int theme){assert(t.color==theme&&t.style==7&&t.screen==t.screenright&&t.margin.bottom==12);}
static void check_dark(const std::vector<u16>&v,bool label){
 for(size_t i=0;i<v.size();++i)assert(v[i]==(label&&i==28*400+14?0xffff:0));
}
int main(){
 for(int theme=0;theme<=5;++theme){
  // Normal/landscape placeholder: top label, lower stale preview blank.
  Text t;t.color=theme;Book::CbzState s;
  DrawCbzWaitingScreens(&t,&s,true,true,"Loading page 2 / 10...",nullptr);
  assert(s.loading_placeholder);check_restore(t,theme);
  check_dark(t.left,true);check_dark(t.right,false);
  assert(t.draws.size()==1&&t.draws[0].screen==t.screenleft&&t.draws[0].color==1&&t.draws[0].style==TEXT_STYLE_BROWSER);
  // Dual screen: both loading labels drawn in same temporary palette.
  t.draws.clear();s.loading_placeholder=false;
  DrawCbzWaitingScreens(&t,&s,true,true,"Loading page", "Loading page");
  assert(s.loading_placeholder);check_restore(t,theme);check_dark(t.left,true);check_dark(t.right,true);
  assert(t.draws.size()==2&&t.draws[0].screen==t.screenleft&&t.draws[1].screen==t.screenright);
  // Book View: only missing partner touched, loaded page exactly retained.
  for(bool missing_top:{false,true}){
    for(auto locale:{m3::locale::Lang::En,m3::locale::Lang::Es,m3::locale::Lang::Ru,m3::locale::Lang::Fr,m3::locale::Lang::PtBr,m3::locale::Lang::It}){
     t.draws.clear();std::fill(t.left.begin(),t.left.end(),0x1234);std::fill(t.right.begin(),t.right.end(),0x5678);s.loading_placeholder=false;m3::language=locale;
     const auto old_ready=missing_top?t.right:t.left;
     DrawBookViewLoading(&t,&s,missing_top?t.screenleft:t.screenright,1,10);
     assert(s.loading_placeholder);check_restore(t,theme);
     check_dark(missing_top?t.left:t.right,true);
     assert((missing_top?t.right:t.left)==old_ready);
     assert(t.draws.size()==1&&t.draws[0].color==1&&t.draws[0].value.find("2")!=std::string::npos&&t.draws[0].value.find("10")!=std::string::npos);
    }
  }
 }
 puts("PASS 6 themes, normal/landscape both, dual both, Book View missing partner only, six locales, exact ready partner pixels, all palette/style/screen/margin restored");
}
