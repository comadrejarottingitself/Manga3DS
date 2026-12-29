#include "manga_translations.h"
#include "manga_type.h"
#include "visual/nocturne_reference_fonts.h"
#include "visual/nocturne_tour_fonts.h"
#include "visual/tutorial.h"
#include "reader/reader_custom_bindings.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
using namespace m3;
using namespace m3::locale;
using namespace std;
namespace NFont=nocturne_reference_fonts;
namespace TFont=nocturne_tour_fonts;
#include "italian-tour-under-test.inc"
static unsigned codepoint(const string&s,size_t&i){
 unsigned b=(unsigned char)s[i++];if(b<128)return b;
 unsigned cp=b<224?b&31:b&15;int n=b<224?1:2;
 while(n--){assert(i<s.size());cp=(cp<<6)|((unsigned char)s[i++]&63);}
 return cp;
}
static int width(const string&s,const ink::Font&f){
 int w=0;for(size_t i=0;i<s.size();){unsigned cp=codepoint(s,i);int g=ink::glyphIndex(cp);assert(g>=0&&g<216);if(cp>=128)assert(g!=ink::glyphIndex('?'));w+=f.advance[g];}return w;
}
static void fits(const string&s,const ink::Font&f,int limit){
 const int w=width(s,f);if(w>limit)fprintf(stderr,"width %d>%d: %s\n",w,limit,s.c_str());assert(w<=limit);
}
static void wraps(const string&s,const ink::Font&f,int limit,int maxLines){
 size_t off=0;int lines=0;
 while(off<s.size()&&lines<maxLines){size_t end=off,space=off;int w=0;while(end<s.size()){size_t n=end;auto cp=codepoint(s,n);int aw=f.advance[ink::glyphIndex(cp)];if(w+aw>limit)break;w+=aw;if(cp==' ')space=end;end=n;}if(end==off)codepoint(s,end);if(end<s.size()&&space>off)end=space;++lines;off=end;while(off<s.size()&&s[off]==' ')++off;}
 if(off!=s.size())fprintf(stderr,"truncated %zu/%zu with %d lines: %s\n",off,s.size(),lines,s.c_str());
 assert(off==s.size());
}
int main(){
 static_assert((int)Lang::Es==0&&(int)Lang::En==1&&(int)Lang::Ru==2&&(int)Lang::Fr==3&&(int)Lang::PtBr==4&&(int)Lang::It==5,"stable UI enum");
 assert(AvailableUiLanguages()==vector<Lang>({Lang::Es,Lang::En,Lang::Ru,Lang::Fr,Lang::PtBr,Lang::It}));
 Lang found=Lang::Es;assert(parseUiCode({"it"},found)&&found==Lang::It);assert(!parseUiCode({"IT"},found)&&!parseUiCode({"it","extra"},found));
 assert(!IsContentLang(Lang::It)&&!parseContentCode({"it"},found)&&ProvidersFor(Lang::It).empty());
 assert(ProvidersFor(Lang::Es)==List({L,I})&&ProvidersFor(Lang::En)==List({P,K})&&ProvidersFor(Lang::Ru)==List({RSITE,MSITE}));
 assert(MigrateContent({"it"},{},{},{"it"})==Lang::Es); // UI language never creates reading route
 size_t n;auto entries=Entries(n);assert(n>=276);
 for(size_t i=0;i<n;++i){const auto&e=entries[i];assert(e.it&&e.it[0]);width(e.it,NFont::ui11);assert(Translate(Lang::It,e.es)==e.it);if(strlen(e.es)>0&&e.es[strlen(e.es)-1]==' ')assert(string(e.it).back()==' ');}
 assert(Translate(Lang::It,"Capitulo 42")=="Capitolo 42");assert(Translate(Lang::It,"https://manga.example/title")=="https://manga.example/title");
 using namespace reader_custom_bindings;
 const char* actions[]={"Pagina successiva","Pagina precedente","Scorri avanti","Scorri indietro","Zoom +","Zoom -","Modalità di lettura","Menu lettore","Capitolo successivo","Capitolo precedente","Esci dal lettore"};
 for(int i=0;i<(int)CustomReaderAction::COUNT;++i)assert(string(ActionLabel(static_cast<CustomReaderAction>(i),5))==actions[i]);
 assert(string(PhysKeyName(PhysKey::KEY_DDOWN,5))=="Croce giù");
 assert(string(PhysKeyName(PhysKey::KEY_CPAD_LEFT,5))=="Circle Pad sin.");
 const auto legacy=visual::StringsFor(visual::UiLang::It);assert(string(legacy.selectLanguageTitle)=="Lingua dell'applicazione");
 width(visual::WelcomeText(visual::UiLang::It),TFont::body15);
 for(auto t:itTour)width(t,TFont::body15);
 for(auto t:{"Home","Cerca","Cronologia","SD","Opzioni"})fits(t,NFont::tab9,54);
 fits("Italiano",TFont::body13,258);fits("Normale",NFont::ui11,84);fits("Doppio schermo",NFont::ui11,150);
 for(int i=30;i<=33;++i)fits(itTour[i],NFont::ui11,77);
 fits(itTour[29],NFont::ui11,276);fits(itTour[14],NFont::ui11,80);
 wraps(itTour[40],TFont::body15,198,5);wraps(itTour[41],TFont::body15,198,5);wraps(itTour[42],TFont::body13,260,5);wraps(itTour[43],TFont::body13,147,5);
 for(int i=58;i<=64;++i)wraps(itTour[i],TFont::body15,i==61?342:198,5);
 wraps(itTour[66],TFont::body15,198,5);wraps(itTour[67],NFont::ui11,143,3);wraps(itTour[68],TFont::body15,198,5);
 for(int i=69;i<=75;++i)wraps(itTour[i],TFont::body13,274,3);
 printf("PASS %zu Italian menu/control translations, 79 native tutorial labels, existing 216-glyph atlases, independent UI/content/provider policy and width bounds\n",n);
}
