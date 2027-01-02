#include "reader/manga_reader_copy.h"
#include "manga_translations.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <ft2build.h>
#include FT_FREETYPE_H
using namespace m3;
using namespace m3::readercopy;
static locale::Lang current=locale::Lang::En;
locale::Lang m3::UiLanguage(){return current;}
static int width(FT_Face face,const char *s){
 int n=0;
 while(*s){
  auto p=(const unsigned char*)s;unsigned c=*p++;int remain=c<128?0:c<224?1:2;
  if(remain)c&=remain==1?31:15;
  for(int i=0;i<remain;++i){assert(*p);c=(c<<6)|(*p++&63);}
  assert(FT_Get_Char_Index(face,c)>0);assert(FT_Load_Char(face,c,FT_LOAD_DEFAULT)==0);
  n+=face->glyph->advance.x>>6;s=(const char*)p;
 }
 return n;
}
int main(){
 FT_Library ft;FT_Face font;assert(FT_Init_FreeType(&ft)==0);
 assert(FT_New_Face(ft,"sdmc/3ds/manga3ds/font/LiberationSans-Regular.ttf",0,&font)==0);
 assert(FT_Set_Pixel_Sizes(font,0,12)==0);
 assert(!strcmp(Text(locale::Lang::En,"(fixed layout)"),"(fixed layout)"));
 assert(!strcmp(Text(locale::Lang::En,"(not available)"),"(not available)"));
 std::set<std::string> keys;
 for(const auto&e:kEntries){
  assert(keys.insert(e.en).second);assert(!strcmp(Text(locale::Lang::En,e.en),e.en));
  for(auto lang:locale::AvailableUiLanguages()){
   current=lang;const char *v=Current(true,e.en);assert(v&&*v);assert(!strcmp(Current(false,e.en),e.en));
   const std::string key=e.en;char formatted[128];
   if(key.find("%d")!=std::string::npos){
    int fields=0;for(size_t pos=0;(pos=key.find("%d",pos))!=std::string::npos;pos+=2)++fields;
    int actual=0;std::string copy=v;for(size_t pos=0;(pos=copy.find("%d",pos))!=std::string::npos;pos+=2)++actual;
    assert(fields==actual&&fields<=2);
    int bytes=snprintf(formatted,sizeof(formatted),v,65535,65535);assert(bytes>0&&bytes<64);v=formatted;
   }else if(key.find("%u%%")!=std::string::npos){assert(strstr(v,"%u%%"));int bytes=snprintf(formatted,sizeof(formatted),v,100U);assert(bytes>0&&bytes<32);v=formatted;}
   int max=210;
   if(key=="back"||key=="next"||key=="prev"||key=="first")max=32;
   else if(key=="library")max=56;
   else if(key=="cancel")max=54;
   else if(key=="go")max=44;
   else if(key=="go to page")max=172;
   else if(key=="title"||key=="author"||key=="series"||key=="language"||key=="format"||key=="page"||key=="pages"||key=="chapters"||key=="last read"||key=="status"||key=="time read"||key=="sessions"||key=="pages read"||key=="publisher"||key=="published"||key=="subjects")max=100;
   else if(key.find("X: toggle")!=std::string::npos)max=228;
   else if(key=="no supported image entries found in CBZ")max=224;
   else if(key=="Style settings unavailable for fixed-layout books"||key=="This book has only one page")max=280;
   const int w=width(font,v);if(w>max)fprintf(stderr,"lang=%d key=%s text=%s width=%d max=%d\n",(int)lang,e.en,v,w,max);
   assert(w<=max);
  }
 }
 for(auto lang:locale::AvailableUiLanguages())for(const char*key:{"Normal","Horizontal","Modo libro","Doble pantalla"})assert(width(font,locale::TranslateCStr(lang,key))<=210);
 for(auto lang:locale::AvailableUiLanguages()){
   current=lang;
   assert(!strcmp(CurrentError(true,"unknown image file format"),Text(lang,"Invalid image format")));
   assert(!strcmp(CurrentError(true,"not a png image (wrong signature)"),Text(lang,"Invalid image format")));
   assert(!strcmp(CurrentError(true,"fz_new_context failed"),Text(lang,"Not enough memory")));
   assert(!strcmp(CurrentError(true,"zip entry CRC mismatch"),Text(lang,"zip entry CRC mismatch")));
   assert(!strcmp(CurrentError(true,"opaque third-party error"),Text(lang,"Page read error")));
   assert(!strcmp(CurrentError(false,"opaque third-party error"),"opaque third-party error"));
 }
 FT_Done_Face(font);FT_Done_FreeType(ft);printf("PASS %lu reader copy keys, 6 locales, exact native Liberation Sans 12px hinted advances, bounds and format placeholders\n",(unsigned long)keys.size());
}
