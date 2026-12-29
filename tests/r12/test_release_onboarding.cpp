#include "manga_translations.h"
#include "visual/nocturne_tour_input.h"
#include <cassert>
#include <cstdio>
#include <deque>
#include <map>
#include <set>
namespace m3 {
using locale::Lang;namespace ITour=nocturne_tour;
static bool languageReady=false,contentReady=false,localeReady=false,stop=false;
static Lang uiLang=Lang::Es,contentLanguage=Lang::En;
static std::map<string,List> disk;
static std::set<string> touched;
static string failKey;static List failValue;static int notices=0;
struct Event {string kind;int answer;Lang lang;int step;int cursor;bool quit;Event(string k,int a,Lang l=Lang::Es,int s=-1,int c=-1,bool q=false):kind(k),answer(a),lang(l),step(s),cursor(c),quit(q){} };
static std::deque<Event> events;
static void setUiLang(Lang lang){uiLang=lang;}
static List load(const string&name){auto i=disk.find(name);return i==disk.end()?List{}:i->second;}
static bool save(const string&name,const List&v){touched.insert(name);if(name==failKey&&(failValue.empty()||failValue==v)){failKey.clear();return false;}disk[name]=v;return true;}
static string path(const string&key){return key;}
static bool fileExists(const string&p){return disk.count(p)>0;}
static void notice(const string&){++notices;}
static Event pop(const string&kind){assert(!events.empty());Event e=events.front();events.pop_front();assert(e.kind==kind);stop=e.quit;return e;}
static int pick(string title,const List&items,int&pos,string /*tip"*/){const string kind=title=="Idioma / Language / Язык"?"ui":"content";Event e=pop(kind);if(kind=="ui")assert(items==List({"Español","English","Русский","Français","Português (Brasil)","Italiano"}));else {assert(title=="Idioma de lectura");assert(items==List({"Español  (LeerCapítulo, InManga)","English  (MangaKatana, MangaPill)","Русский  (ReManga, MangaLib)"}));assert(uiLang==e.lang);}if(e.cursor>=0)assert(pos==e.cursor);return e.answer;}
static bool optionalReplay=false;
static int nvTourPage(Lang lang,bool greeting,int step=0,bool required=false){Event e=pop(greeting?"greeting":"tour");assert(lang==e.lang);assert(required!=optionalReplay);if(!greeting)assert(step==e.step);return e.answer;}
#include "manga_onboarding_flow.inc"
static void boot(){languageReady=contentReady=localeReady=stop=false;uiLang=Lang::Es;contentLanguage=Lang::En;touched.clear();notices=0;initLocale();assert(events.empty());}
static void reset(){disk.clear();events.clear();failKey.clear();failValue.clear();}
static void tourFrom(Lang l,int first=0){for(int i=first;i<ITour::LessonCount;i++)events.emplace_back("tour",1,l,i);}
static void unchanged(const std::map<string,List>&old){for(auto&kv:old)if(kv.first!="language"&&kv.first!="contentLang"&&kv.first!="nocturneSetup"&&kv.first!="nocturneTutorial")assert(load(kv.first)==kv.second);for(auto&key:touched)assert(key=="language"||key=="contentLang"||key=="nocturneSetup"||key=="nocturneTutorial");}
}
int main(){using namespace m3;using namespace m3::locale;
 int cases=0;
 auto done=[&](){assert(localeReady&&load("nocturneSetup")==List({"2","done"})&&load("nocturneTutorial")==List({"2","complete"}));++cases;};
 // All independent language axes, actual required sequence and all eight pages.
 for(int u=0;u<6;++u)for(int c=0;c<3;++c){
  reset();Lang lang=AvailableUiLanguages()[u];Lang con=c==0?Lang::Es:c==1?Lang::En:Lang::Ru;
  events={{"ui",u},{"greeting",1,lang},{"content",c,lang}};tourFrom(lang);boot();done();assert(uiLang==lang&&contentLanguage==con);
  assert(load("language")==List({Code(lang)})&&load("contentLang")==List({Code(con)}));assert(ProvidersFor(contentLanguage).size()==2&&ParsePref(load(PrefKey(contentLanguage)),contentLanguage)=='A');
  boot();assert(localeReady&&touched.empty());
 }
 // Old 0.1.1 user, existing UI and source selection merely suggest cursors.
 reset();disk={{"language",{"es"}},{"source2",{"1"}},{"history",{"old.cbz"}},{"saved",{"oldseries"}},{"prefRu",{"R"}},{"progressV2",{"bookmark"}},{"readerQuality02",{"2","1"}},{"downloads",{"keep.cbz"}}};auto original=disk;
 events={{"ui",0,Lang::Es,-1,0},{"greeting",1,Lang::Es},{"content",2,Lang::Es,-1,1}};tourFrom(Lang::Es);boot();done();unchanged(original);assert(ParsePref(load(PrefKey(contentLanguage)),contentLanguage)=='R');
 // Existing user with both languages already selected and old completed tutorial must still confirm and finish.
 reset();disk={{"language",{"ru"}},{"contentLang",{"en"}},{"nocturneSetup",{"1","done"}},{"nocturneTutorial",{"1","complete"}},{"history",{"old"}}};original=disk;
 events={{"ui",2,Lang::Es,-1,2},{"greeting",1,Lang::Ru},{"content",1,Lang::Ru,-1,1}};tourFrom(Lang::Ru);boot();done();unchanged(original);
 // Previously skipped or interrupted private 0.2.0 candidate doesn't satisfy mandatory version.
 reset();disk={{"language",{"en"}},{"contentLang",{"es"}},{"nocturneSetup",{"1","tour","5"}},{"nocturneTutorial",{"1","skipped"}}};events={{"ui",1,Lang::Es,-1,1},{"greeting",1,Lang::En},{"content",0,Lang::En,-1,0}};tourFrom(Lang::En);boot();done();
 // Exit before confirm: even valid preexisting choices cannot bypass setup.
 reset();disk={{"language",{"en"}},{"contentLang",{"ru"}},{"history",{"old"}}};original=disk;events={{"ui",-1,Lang::Es,-1,1}};boot();assert(!localeReady&&load("nocturneSetup")==List({"2","ui"}));unchanged(original);
 events={{"ui",1,Lang::Es,-1,1},{"greeting",-1,Lang::En,-1,-1,true}};boot();assert(!localeReady&&stop&&load("nocturneSetup")==List({"2","greeting"}));
 events={{"greeting",1,Lang::En},{"content",-1,Lang::En,-1,2}};boot();assert(!localeReady&&load("nocturneSetup")==List({"2","content"}));
 events={{"content",2,Lang::En,-1,2}};tourFrom(Lang::En);boot();done();unchanged(original);
 // Power loss or START in a lesson resumes that lesson, not either language.
 reset();events={{"ui",2},{"greeting",1,Lang::Ru},{"content",2,Lang::Ru},{"tour",1,Lang::Ru,0},{"tour",1,Lang::Ru,1},{"tour",-1,Lang::Ru,2,-1,true}};boot();assert(stop&&!localeReady&&load("nocturneSetup")==List({"2","tour","2"}));tourFrom(Lang::Ru,2);boot();done();
 // Defensive skip results from greeting and tutorial cannot mark completion.
 reset();events={{"ui",0},{"greeting",0,Lang::Es},{"greeting",1,Lang::Es},{"content",1,Lang::Es},{"tour",0,Lang::Es,0}};tourFrom(Lang::Es);boot();done();
 // Back from first lesson returns to the content choice; back from greeting returns to UI.
 reset();events={{"ui",0},{"greeting",-1,Lang::Es},{"ui",1},{"greeting",1,Lang::En},{"content",0,Lang::En},{"tour",-1,Lang::En,0},{"content",2,Lang::En}};tourFrom(Lang::En);boot();done();
 // Return to a previous lesson and still require subsequent pages.
 reset();events={{"ui",0},{"greeting",1,Lang::Es},{"content",0,Lang::Es},{"tour",1,Lang::Es,0},{"tour",-1,Lang::Es,1},{"tour",1,Lang::Es,0}};tourFrom(Lang::Es,1);boot();done();
 // Failed writes stop browsing, preserve user data; retry exact pending phase.
 reset();failKey="language";events={{"ui",0}};boot();assert(!localeReady&&notices==1&&load("language").empty());
 events={{"ui",2},{"greeting",1,Lang::Ru},{"content",1,Lang::Ru}};tourFrom(Lang::Ru);boot();done();
 reset();failKey="contentLang";events={{"ui",0},{"greeting",1,Lang::Es},{"content",1,Lang::Es}};boot();assert(!localeReady&&notices==1);
 events={{"content",2,Lang::Es}};tourFrom(Lang::Es);boot();done();
 reset();failKey="nocturneTutorial";events={{"ui",0},{"greeting",1,Lang::Es},{"content",0,Lang::Es}};tourFrom(Lang::Es);boot();assert(!localeReady&&load("nocturneSetup")==List({"2","tour","7"}));
 tourFrom(Lang::Es,7);boot();done();
 // Completion proof wins if last Done journal write fails.
 reset();failKey="nocturneSetup";failValue={"2","done"};events={{"ui",0},{"greeting",1,Lang::Es},{"content",0,Lang::Es}};tourFrom(Lang::Es);boot();assert(!localeReady&&load("nocturneTutorial")==List({"2","complete"}));boot();assert(localeReady&&touched.empty());++cases;
 // Optional replay still skippable and cannot reset mandatory completion.
 optionalReplay=true;events={{"greeting",0,Lang::Es}};nvReplayTour(true);assert(events.empty()&&load("nocturneTutorial")==List({"2","complete"}));optionalReplay=false;boot();assert(localeReady&&touched.empty());++cases;
 // Corrupted journal or forged Done without completion starts from UI; old data stays.
 reset();disk={{"nocturneSetup",{"2","done"}},{"language",{"es"}},{"contentLang",{"es"}},{"nocturneTutorial",{"2","skipped"}},{"saved",{"legacy"}}};original=disk;events={{"ui",1},{"greeting",1,Lang::En},{"content",2,Lang::En}};tourFrom(Lang::En);boot();done();unchanged(original);
 // Confirmed completion with broken locale repairs missing choice, not whole tour.
 disk.erase("contentLang");events={{"content",0,Lang::En}};boot();assert(localeReady&&touched==std::set<string>({"contentLang"}));++cases;
 // Real input controller: SELECT, center touch, combined buttons never skip required mode,
 // START exits, B navigates, A/next remain valid. Optional replay stays skippable.
 for(int l=-1;l<ITour::LessonCount;++l){
  ITour::State s(l<0,l<0?0:l,true);ITour::Frame f;f.down=ITour::Select;
  assert(ITour::update(s,f,1000)==ITour::Stay);f.down=0;f.touch=true;f.x=160;f.y=220;assert(ITour::update(s,f,1000)==ITour::Stay);
  f.touch=false;f.down=ITour::Start;assert(ITour::update(s,f,1000)==ITour::Exit);f.down=ITour::B;assert(ITour::update(s,f,1000)==ITour::Back);
  ITour::State opt(l<0,l<0?0:l);f.down=ITour::Select;assert(ITour::update(opt,f,1000)==ITour::Skip);
 }++cases;
 printf("PASS mandatory production initLocale: %d scenarios, 18 UI/content combinations, upgrade, no skip, cancel/resume, back, failed writes, optional replay, exact old data\n",cases);
}
