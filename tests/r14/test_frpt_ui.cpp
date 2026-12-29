#include "manga_translations.h"
#include "manga_type.h"
#include "visual/nocturne_fonts.h"
#include "visual/nocturne_reference_fonts.h"
#include "visual/nocturne_tour_fonts.h"
#include "visual/tutorial.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace m3::locale;
template<size_t A,size_t M> static void atlas(const unsigned char(&a)[A],const unsigned char(&m)[M],const ink::Font&f){
 assert(A==216&&M==A*f.height*f.stride);
 for(size_t i=177;i<A;++i){assert(a[i]);bool inked=false;for(size_t j=0;j<size_t(f.height*f.stride);++j)if(m[i*f.height*f.stride+j])inked=true;assert(inked);}
}
#define CHECK(ns,n) atlas(ns::n##A,ns::n##M,ns::n)
int main(){
 CHECK(ink,small);CHECK(ink,large);CHECK(ink,logo);
 using namespace nocturne_reference_fonts;
 CHECK(nocturne_reference_fonts,hero35);CHECK(nocturne_reference_fonts,wordmark22);CHECK(nocturne_reference_fonts,section26);CHECK(nocturne_reference_fonts,author11);CHECK(nocturne_reference_fonts,label10);CHECK(nocturne_reference_fonts,tab9);CHECK(nocturne_reference_fonts,ui11);CHECK(nocturne_reference_fonts,tiny9);CHECK(nocturne_reference_fonts,status10);CHECK(nocturne_reference_fonts,meta8);CHECK(nocturne_reference_fonts,action13);
 CHECK(nocturne_fonts,hero35);CHECK(nocturne_fonts,wordmark22);CHECK(nocturne_fonts,section26);CHECK(nocturne_fonts,author11);CHECK(nocturne_fonts,label10);CHECK(nocturne_fonts,tab9);CHECK(nocturne_fonts,ui11);CHECK(nocturne_fonts,tiny9);CHECK(nocturne_fonts,status10);CHECK(nocturne_fonts,meta8);CHECK(nocturne_fonts,action13);
 CHECK(nocturne_tour_fonts,body15);CHECK(nocturne_tour_fonts,body13);CHECK(nocturne_tour_fonts,bold15);
 assert(ink::glyphIndex(0xe9)==96&&ink::glyphIndex(0x0451)==176);
 auto width=[](const char*text,const ink::Font&f){
  int w=0;for(size_t i=0;text[i];){unsigned cp=(unsigned char)text[i++];if(cp>=128){unsigned a=cp;cp=a&((a<224)?31:15);cp=cp<<6|(text[i++]&63);if(a>=224)cp=cp<<6|(text[i++]&63);}int g=ink::glyphIndex(cp);assert(g>=0&&g<216);w+=f.advance[g];}return w;
 };
 size_t n;auto entries=Entries(n);for(size_t i=0;i<n;++i){assert(entries[i].fr[0]&&entries[i].pt[0]);width(entries[i].fr,ui11);width(entries[i].pt,ui11);}
 for(const auto& l:{Lang::Fr,Lang::PtBr}){
  Lang actual=Lang::Es;assert(parseUiCode({Code(l)},actual)&&actual==l);assert(!parseContentCode({Code(l)},actual));assert(!IsContentLang(l));assert(Translate(l,"Inicio")!=Translate(Lang::Es,"Inicio"));
 }
 Lang out=Lang::Ru;assert(!parseUiCode({"pt"},out)&&out==Lang::Ru);assert(!parseUiCode({"fr",""},out));
 assert(width("Opções",tab9)<=54&&width("Paramètres",tab9)<=54);
 assert(m3::visual::LangLabel(m3::visual::UiLang::Fr)==std::string("Français"));
 assert(m3::visual::LangLabel(m3::visual::UiLang::PtBr)==std::string("Português (Brasil)"));
 std::cout<<"PASS 28 font atlases, "<<n<<" FR/PT translation entries, exact locale persistence, unchanged content choices, compact tab labels\n";
}
