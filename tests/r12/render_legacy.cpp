#include "ui/button.h"
#include "shared/controls_menu_layout.h"
#include "reader/reader_custom_bindings.h"
#include "manga_translations.h"
#include "reader/manga_reader_copy.h"
#include "settings/prefs_button_context_utils.h"
#include "visual/nocturne_legacy_ui.h"
#include "visual/nocturne_controls_ui.h"
#include "ui/screen_layout_constants.h"
#include "ui/button_text_layout.h"
#include "shared/text_wrap_utils.h"
#include "settings/font_config_utils.h"
#include "settings/go_to_page_slider_utils.h"
#include "stats/reading_stats.h"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <memory>
#include <string>
using namespace reader_custom_bindings;
namespace m3 {
static locale::Lang fixture_lang=locale::Lang::Es;
locale::Lang UiLanguage(){return fixture_lang;}
}
struct Prefs {
  CustomBindings b=DefaultBindings();
  PhysKey CtrlBinding(CustomReaderAction a)const{return b.keys[(unsigned)a];}
};
struct Book { bool IsCbz()const{return true;} int page_count=127;int GetPageCount()const{return page_count;}
 bool IsBrowserFolder()const{return false;}const char*GetFileName()const{return "Example.cbz";}const char*GetTitle()const{return "Example manga";}const char*GetFolderName()const{return "fixture";}
 int GetPosition()const{return 63;}bool HasReadingPaceEstimate()const{return true;}int EstimateRemainingBookMinutes()const{return 42;}
};
struct FixtureApp { struct{unsigned char orientation=0;}reader_layout; Book book;Book* GetCurrentBook(){return &book;} std::unique_ptr<Text> ts{new Text};std::unique_ptr<Prefs> prefs{new Prefs};bool dirty=true;void SetPrefsDirty(bool d){dirty=d;} };
struct SettingsController {
  FixtureApp app_;
  int controls_selected_=2,controls_scroll_offset_=0,controls_rebind_action_=2,controls_conflict_with_=1;
  bool controls_rebind_=false,controls_conflict_=false;
  PhysKey controls_conflict_key_=PhysKey::KEY_B;
  void ControlsDraw();
};
// Extracted actual function plus two real UTF-8 width helpers by Python harness.
#include "controls-draw-under-test.inc"
static void save(Text&t,const std::string&p,bool top=false){
  t.CheckCanaries();t.SetScreen(top?t.screenleft:t.screenright);
  std::ofstream out(p,std::ios::binary);out<<"P6\n"<<t.LogicalWidth()<<" "<<t.LogicalHeight()<<"\n255\n";
  for(int y=0;y<t.LogicalHeight();y++)for(int x=0;x<t.LogicalWidth();x++){
    int r,g,b;UnpackRgb565(t.screen[y*t.BufferStride()+x],&r,&g,&b);
    unsigned char rgb[3]={(unsigned char)r,(unsigned char)g,(unsigned char)b};out.write((char*)rgb,3);
  }
  assert(out.good());
}
static void button(Text&t,int x,int y,int w,int h,const char*s,bool selected=false,const char*sub=nullptr,bool enabled=true){
  Button b(&t);b.SetStyle(BUTTON_STYLE_SETTING);b.Move(x,y);b.Resize(w,h);b.Label(s);if(sub)b.SetLabel2(sub);b.SetEnabled(enabled);b.DrawNocturne(t.screenright,selected);assert(!t.text_color_override);
}
static void fixtureButtons(const std::string&out){
  Text t;t.SetScreen(t.screenright);t.ClearScreen();nocturne_legacy::field(&t);
  // Settings-style fixture using production coordinates x=5, width=230,
  // 38-pixel initial pitch and real footer constants; data is illustrative.
  const char* labels[]={"font configuration","font size","extra line spacing","reading mode","color mode","custom controls","reading statistics"};
  for(int i=0;i<7;i++)button(t,5,i*38,230,36,labels[i],i==3,i==3?"Normal":nullptr,i!=6);
  button(t,screen_layout::kFooterLeftX,screen_layout::kFooterY,screen_layout::kFooterNavW,screen_layout::kFooterButtonH,"back");
  button(t,screen_layout::kFooterMidX,screen_layout::kFooterY,screen_layout::kFooterMidW,screen_layout::kFooterButtonH,"library");
  button(t,screen_layout::kFooterRightX,screen_layout::kFooterY,screen_layout::kFooterNavW,screen_layout::kFooterButtonH,"next");
  save(t,out+"/legacy-buttons-fixture.ppm");
}
static void captureReaderPrefs(const std::string&out){
 for(auto lang:m3::locale::AvailableUiLanguages()){
  m3::fixture_lang=lang;
  auto loc=[&](const char*key){return m3::readercopy::Text(lang,key);};
  for(int page=0;page<=1;page++){
   Text t;t.SetScreen(t.screenright);t.ClearScreen();nocturne_legacy::field(&t);
   settings::PrefsPageContext c;c.from_book=true;c.page=page;c.fixed_layout=true;c.can_go_to_page=true;c.wide_top_capable=true;
   auto count=settings::PrefsPageButtonCount(c);int pitch=settings::PrefsRowPitch(count);
   for(int r=0;r<count;r++){
    const char*label=nullptr,*value=nullptr;
    switch(settings::PrefsPageButtonForSlot(c,r)){
    case PREFS_BUTTON_STYLE_CUSTOMIZATION:label=loc("book style customization");value=loc("(PDF fixed)");break;
    case PREFS_ACTION_GO_TO_PAGE:label=loc("go to page");value=loc("Pg %d / %d >");break;
    case PREFS_BUTTON_TIME_REMAINING:label=loc("time remaining");value=loc("on");break;
    case PREFS_BUTTON_BOOK_INFO:label=loc("book information");value=loc("open >");break;
    case PREFS_BUTTON_INDEX:label=loc("index");value=loc("(not available)");break;
    case PREFS_BUTTON_BOOKMARKS:label=loc("bookmarks");value=loc("(PDF disabled)");break;
    case PREFS_BUTTON_ORIENTATION:label=loc("reading mode");value=m3::locale::TranslateCStr(lang,"Doble pantalla");break;
    case PREFS_BUTTON_HANDEDNESS:label=loc("handedness");value=loc("Left-handed");break;
    case PREFS_ACTION_READING_DIRECTION:label=loc("reading direction");value=loc("Right to left");break;
    case PREFS_ACTION_WIDE_TOP_SCREEN:label=loc("wide top screen");value="800px";break;
    default:assert(false);
    }
    char pg[64];if(settings::PrefsPageButtonForSlot(c,r)==PREFS_ACTION_GO_TO_PAGE){snprintf(pg,sizeof(pg),value,64,127);value=pg;}
    button(t,5,r*pitch,230,pitch-2,label,r==0,value);
   }
   for(int n=0;n<3;n++){
    Button b(&t);const char*key=n==0?"back":n==1?"library":page?"prev":"next";
    b.Move(n==0?screen_layout::kFooterLeftX:n==1?screen_layout::kFooterMidX:screen_layout::kFooterRightX,screen_layout::kFooterY);
    b.Resize(n==1?screen_layout::kFooterMidW:screen_layout::kFooterNavW,screen_layout::kFooterButtonH);
    b.Label(loc(key));b.SetIcon(UiButtonSkin_IconFromLabel(key));b.DrawNocturne(t.screenright);
   }
   save(t,out+"/legacy-reader-prefs-"+m3::locale::Code(lang)+"-"+std::to_string(page)+".ppm");
  }
 }
}
#include "legacy-extra-fixture.inc"
#include "legacy-bookinfo-stats-fixture.inc"
int main(int argc,char**argv){const char* path=argc==2?argv[1]:std::getenv("LEGACY_OUT");assert(path);std::string out=path;fixtureButtons(out);captureReaderPrefs(out);renderExtra(out);captureBookInfoStats(out);
  const char* langs[]={"es","en","ru"};
  for(int l=0;l<3;l++){
    m3::fixture_lang=static_cast<m3::locale::Lang>(l);
    // Real action/key names and language translation, fabricated binding data.
    for(int state=0;state<3;state++){
      SettingsController sc;sc.app_.ts->landscape=true;sc.controls_selected_=state==0?2:4;sc.controls_rebind_action_=sc.controls_selected_;
      sc.controls_rebind_=state==1;sc.controls_conflict_=state==2;
      sc.app_.prefs->b.keys[(unsigned)CustomReaderAction::PAGE_NEXT]=PhysKey::KEY_A;
      sc.app_.prefs->b.keys[(unsigned)CustomReaderAction::PAGE_PREV]=PhysKey::KEY_B;
      sc.app_.prefs->b.keys[(unsigned)CustomReaderAction::READING_MODE]=PhysKey::KEY_SELECT;
      sc.ControlsDraw();assert(!sc.app_.dirty);assert(!sc.app_.ts->text_color_override);
      save(*sc.app_.ts,out+"/legacy-controls-"+langs[l]+"-"+(state==0?"normal":state==1?"rebind":"conflict")+".ppm");
      save(*sc.app_.ts,out+"/legacy-controls-"+langs[l]+"-"+(state==0?"normal":state==1?"rebind":"conflict")+"-top.ppm",true);
    }
  }
  puts("PASS: actual Button::DrawNocturne + extracted ControlsDraw, RGB565 logical canaries preserved (host fixture, not hardware screenshot)");
}
