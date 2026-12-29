// Mandatory release onboarding, one time per SD profile. Production startup
// does not enter the catalogue until explicit UI/content confirmations and
// every tutorial page have completed. Existing preferences only seed cursors;
// no history, favorites, downloads or progress files are ever modified here.
namespace onboarding {
enum class Phase { None,Ui,Greeting,Content,Tour,Done };
struct Marker { Phase phase;int lesson; Marker(Phase p=Phase::None,int n=0):phase(p),lesson(n){} };
static const char* Key="nocturneSetup";
static Marker parse(const List&v){
 if(v.size()<2||v[0]!="2")return Marker(); // pre-release/legacy never counts
 if(v[1]=="ui"&&v.size()==2)return Marker(Phase::Ui);
 if(v[1]=="greeting"&&v.size()==2)return Marker(Phase::Greeting);
 if(v[1]=="content"&&v.size()==2)return Marker(Phase::Content);
 if(v[1]=="done"&&v.size()==2)return Marker(Phase::Done);
 if(v[1]=="tour"&&v.size()==3&&v[2].size()==1&&v[2][0]>='0'&&v[2][0]<'0'+ITour::LessonCount)return Marker(Phase::Tour,v[2][0]-'0');
 return Marker();
}
static List serialize(const Marker&m){
 switch(m.phase){
 case Phase::Ui:return{"2","ui"};
 case Phase::Greeting:return{"2","greeting"};
 case Phase::Content:return{"2","content"};
 case Phase::Tour:return{"2","tour",to_string(m.lesson)};
 case Phase::Done:return{"2","done"};
 default:return{};
 }
}
static bool set(Marker&m,Phase p,int lesson=0){
 Marker next(p,lesson);if(!save(Key,serialize(next))){notice("Error de escritura");return false;}m=next;return true;
}
static bool settled(const List&v){return v==List({"2","complete"});}
static const char* nativeLanguage(Lang l){return l==Lang::Ru?"Русский":l==Lang::En?"English":l==Lang::Fr?"Français":l==Lang::PtBr?"Português (Brasil)":l==Lang::It?"Italiano":"Español";}
static List contentOptions(){return{"Español  (LeerCapítulo, InManga)","English  (MangaKatana, MangaPill)","Русский  (ReManga, MangaLib)"};}
static bool chooseUi(){
 const auto&langs=locale::AvailableUiLanguages();if(langs.empty())return false;
 int pos=0;List options;for(size_t i=0;i<langs.size();++i){if(langs[i]==uiLang)pos=int(i);options.push_back(nativeLanguage(langs[i]));}
 int selected=pick("Idioma / Language / Язык",options,pos,"A  OK");
 if(selected<0||stop)return false;
 const Lang chosen=langs[size_t(min(selected,int(langs.size())-1))];
 if(!save("language",{locale::Code(chosen)})){notice("Error de escritura");return false;}
 setUiLang(chosen);languageReady=true;return true;
}
static bool chooseContent(){
 const Lang suggested=locale::MigrateContent(load("contentLang"),load("source2"),load("source"),{locale::Code(uiLang)});
 int pos=suggested==Lang::En?1:suggested==Lang::Ru?2:0;
 int selected=pick("Idioma de lectura",contentOptions(),pos,"A  Elegir    B  Atras");
 if(selected<0||stop)return false;
 const Lang chosen=selected==2?Lang::Ru:selected==1?Lang::En:Lang::Es;
 if(!save("contentLang",{locale::Code(chosen)})){notice("Error de escritura");return false;}
 contentLanguage=chosen;contentReady=true;return true;
}
static bool complete(Marker&m){
 // Completion proof is stored before Done; it wins after a torn journal write.
 // Optional replay never rewrites this proof.
 if(!save("nocturneTutorial",{"2","complete"})){notice("Error de escritura");return false;}
 return set(m,Phase::Done);
}
static bool lessons(int first,Marker* required){
 for(int step=first;step<ITour::LessonCount;){
  if(required&&!set(*required,Phase::Tour,step))return false;
  int result=nvTourPage(uiLang,false,step,required!=nullptr);if(stop)return false;
  if(result==0){if(required)continue;return true;} // defensive: never skip required tour
  if(result<0){if(step>0){--step;continue;}
   // Back at lesson one returns to the content choice (or exits optional replay).
   return required?set(*required,Phase::Content):true;
  }
  ++step;
 }
 return required?complete(*required):true;
}
}
static void chooseLanguage(bool /*first*/){onboarding::chooseUi();}
static void nvReplayTour(bool greet){
 // The settings replay remains optional; it must not invalidate completion.
 if(greet){int result=nvTourPage(uiLang,true,0,false);if(stop||result<=0)return;}
 onboarding::lessons(0,nullptr);
}
static bool chooseLocaleFlow(onboarding::Marker&marker){
 using namespace onboarding;
 while(!stop){
  switch(marker.phase){
  case Phase::None:
   if(!set(marker,Phase::Ui))return false;
   break;
  case Phase::Ui:
   if(!chooseUi()||!set(marker,Phase::Greeting))return false;
   break;
  case Phase::Greeting:{
   if(!languageReady){if(!set(marker,Phase::Ui))return false;break;}
   int result=nvTourPage(uiLang,true,0,true);if(stop)return false;
   if(result<0){if(!set(marker,Phase::Ui))return false;break;}
   if(result==0)break; // defense against a skip result, even if input changes
   if(!set(marker,Phase::Content))return false;
   break;}
  case Phase::Content:
   if(!languageReady){if(!set(marker,Phase::Ui))return false;break;}
   if(!chooseContent()||!set(marker,Phase::Tour,0))return false;
   break;
  case Phase::Tour:
   if(!languageReady){if(!set(marker,Phase::Ui))return false;break;}
   if(!contentReady){if(!set(marker,Phase::Content))return false;break;}
   if(!lessons(marker.lesson,&marker))return false;
   break; // advances to Done or returns to Content via Back
  case Phase::Done:
   // Repair missing/corrupt locale records explicitly, but don't replay a
   // completed tour merely because an unrelated preference was lost.
   if(!languageReady&&!chooseUi())return false;
   if(!contentReady&&!chooseContent())return false;
   return languageReady&&contentReady;
  }
 }
 return false;
}
static void initLocale(){
 if(localeReady)return;
 const List ui=load("language"),content=load("contentLang"),tour=load("nocturneTutorial"),raw=load(onboarding::Key);
 Lang value=Lang::Es;
 languageReady=locale::parseUiCode(ui,value);
 if(languageReady)setUiLang(value);
 contentReady=locale::parseContentCode(content,value);if(contentReady)contentLanguage=value;
 onboarding::Marker marker=onboarding::parse(raw);
 // Only a completion record written by the required v2 flow counts. Prior
 // optional tour records and existing valid locale values do not bypass it.
 if(onboarding::settled(tour))marker=onboarding::Marker(onboarding::Phase::Done);
 else if(marker.phase==onboarding::Phase::Done)marker=onboarding::Marker();
 localeReady=chooseLocaleFlow(marker)&&languageReady&&contentReady&&!stop;
}
