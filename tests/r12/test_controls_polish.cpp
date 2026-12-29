// Actual production ShowControlsView, ControlsDraw, ControlsHandleEvent and
// ControlsUp/Down extracted by render_controls_polish.py. Test adapters model
// Prefs persistence and App mode transitions; no 3DS physical display claimed.
#include "ui/text.h"
#include "visual/nocturne_controls_ui.h"
#include "reader/reader_control_scheme.h"
#include "shared/controls_nav_utils.h"
#include "app/frame_input.h"
#include "app/key_map.h"
#include <cassert>
#include <fstream>
#include <memory>
#include <iostream>
using namespace reader_custom_bindings;
using namespace orientation_utils;
using namespace nocturne_controls;
static constexpr u32 KEY_A=1u<<0,KEY_B=1u<<1,KEY_X=1u<<2,KEY_Y=1u<<3,KEY_L=1u<<4,KEY_R=1u<<5,
 KEY_ZL=1u<<6,KEY_ZR=1u<<7,KEY_START=1u<<8,KEY_SELECT=1u<<9,KEY_DUP=1u<<10,KEY_DDOWN=1u<<11,
 KEY_DLEFT=1u<<12,KEY_DRIGHT=1u<<13,KEY_CPAD_UP=1u<<14,KEY_CPAD_DOWN=1u<<15,KEY_CPAD_LEFT=1u<<16,
 KEY_CPAD_RIGHT=1u<<17,KEY_CSTICK_UP=1u<<18,KEY_CSTICK_DOWN=1u<<19,KEY_CSTICK_LEFT=1u<<20,
 KEY_CSTICK_RIGHT=1u<<21,KEY_TOUCH=1u<<22;
static KeyMap keys(){KeyMap k{};k.a=KEY_A;k.b=KEY_B;k.x=KEY_X;k.y=KEY_Y;k.l=KEY_L;k.r=KEY_R;k.zl=KEY_ZL;k.zr=KEY_ZR;k.dup=KEY_DUP;k.ddown=KEY_DDOWN;k.dleft=KEY_DLEFT;k.dright=KEY_DRIGHT;k.start=KEY_START;k.select=KEY_SELECT;k.up=KEY_CPAD_UP;k.down=KEY_CPAD_DOWN;k.left=KEY_CPAD_LEFT;k.right=KEY_CPAD_RIGHT;k.cstick_up=KEY_CSTICK_UP;k.cstick_down=KEY_CSTICK_DOWN;k.cstick_left=KEY_CSTICK_LEFT;k.cstick_right=KEY_CSTICK_RIGHT;return k;}
enum class AppMode{Browser,Prefs,PrefsControls};
// Actual SDK format identifiers mocked for the repair guard test only.
enum {GFX_TOP,GFX_BOTTOM,GSP_BGR8_OES=1,GSP_RGB565_OES=2};
static int formats[2]={GSP_BGR8_OES,GSP_BGR8_OES},repairs=0;
static int gfxGetScreenFormat(int screen){return formats[screen];}
static void gfxSetScreenFormat(int screen,int f){formats[screen]=f;++repairs;}
namespace audit19{template<class...Args>void readerLog(Args...) {}}
namespace m3{static locale::Lang fixture_lang=locale::Lang::Es;locale::Lang UiLanguage(){return fixture_lang;}}
struct Prefs {
 CustomBindings b=DefaultBindings();uint8_t control_scheme_portrait=0,control_scheme_landscape=0;
 unsigned writes=0,flushes=0,requests=0;
 PhysKey CtrlBinding(CustomReaderAction a)const{return b.keys[(unsigned)a];}
 void SetCtrlBinding(CustomReaderAction a,PhysKey k){b.keys[(unsigned)a]=k;++writes;}
 void ResetCtrlBindings(){b=DefaultBindings();++writes;}
 void RequestWrite(){++requests;}void FlushPendingWrite(bool force){assert(force);++flushes;}
};
struct FixtureApp {
 std::unique_ptr<Text> ts{new Text};std::unique_ptr<Prefs> prefs{new Prefs};bool dirty=true;
 unsigned char render_orientation=ORIENT_TURNED_LEFT;struct{unsigned char orientation=ORIENT_TURNED_LEFT;}reader_layout;
 KeyMap key=keys();AppMode mode=AppMode::Browser,return_mode=AppMode::Browser;int inherited_redraws=0;
 void SetPrefsDirty(bool d){dirty=d;}void MarkPrefsDirty(){dirty=true;}
 void ApplyRenderOrientation(unsigned char o){render_orientation=o;ts->landscape=IsLandscape(o);ts->Reset();key=ReaderKeys(keys(),o,KEY_L,KEY_R,KEY_ZL,KEY_ZR);}
 void SetMode(AppMode m){mode=m;}AppMode GetMode()const{return mode;}
 void CloseControlsView(){mode=return_mode;}
};
struct SettingsController {
 FixtureApp app_;int controls_selected_=0,controls_scroll_offset_=0,controls_rebind_action_=-1,controls_conflict_with_=-1;
 bool controls_rebind_=false,controls_conflict_=false;PhysKey controls_conflict_key_=PhysKey::KEY_NONE;
 unsigned char controls_return_orientation_=ORIENT_TURNED_LEFT;
 void ShowControlsView();void ControlsDraw();bool ControlsHandleEvent(const FrameInput&input);bool ControlsUp();bool ControlsDown();void ControlsResetDefaults();
 int ControlsActionCount()const{return Count;}
 void PrefsDraw(){++app_.inherited_redraws;app_.ts->SetScreen(app_.ts->screenleft);nocturne_legacy::field(app_.ts.get());app_.ts->SetScreen(app_.ts->screenright);nocturne_legacy::field(app_.ts.get());nocturne_legacy::end(app_.ts.get());}
};
#include "controls-polish-entry.inc"
#include "controls-polish-event.inc"
static unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"line "<<__LINE__<<" Failed: " #x <<'\n';std::abort();}}while(false)
static bool keypress(SettingsController&c,u32 k){bool closed=c.ControlsHandleEvent(FrameInput(k,k,false,0,0,0));if(!closed&&c.app_.dirty)c.ControlsDraw();return closed;}
static bool tap(SettingsController&c,int x,int y){bool closed=c.ControlsHandleEvent(FrameInput(KEY_TOUCH,KEY_TOUCH,true,x,y,0));if(!closed&&c.app_.dirty)c.ControlsDraw();return closed;}
static bool same(const CustomBindings &a,const CustomBindings &b){for(int i=0;i<Count;++i)if(a.keys[i]!=b.keys[i])return false;return true;}
static void save(Text&t,const std::string&p,bool top){
 t.CheckCanaries();t.SetScreen(top?t.screenleft:t.screenright);
 std::ofstream out(p,std::ios::binary);out<<"P6\n"<<t.LogicalWidth()<<" "<<t.LogicalHeight()<<"\n255\n";
 int colorful=0;for(int y=0;y<t.LogicalHeight();++y)for(int x=0;x<t.LogicalWidth();++x){int r,g,b;UnpackRgb565(t.screen[y*t.BufferStride()+x],&r,&g,&b);unsigned char rgb[3]={(unsigned char)r,(unsigned char)g,(unsigned char)b};out.write((char*)rgb,3);if(r>20&&r>g+15)++colorful;}
 CHECK(out.good());CHECK(colorful>1000);
}
static void capture(SettingsController&c,const std::string&prefix){save(*c.app_.ts,prefix+"-top.ppm",true);save(*c.app_.ts,prefix+"-bottom.ppm",false);}
int main(int argc,char**argv){const char*p=argc==2?argv[1]:std::getenv("CONTROLS_OUT");CHECK(p);std::string out=p;
 for(int initial=0;initial<3;++initial)for(int reader=0;reader<3;++reader)for(int mode=0;mode<2;++mode){
  SettingsController c;c.app_.mode=c.app_.return_mode=mode==0?AppMode::Browser:AppMode::Prefs;c.app_.reader_layout.orientation=(unsigned char)reader;
  c.app_.ApplyRenderOrientation((unsigned char)initial);const auto before=c.app_.prefs->b;
  c.ShowControlsView();CHECK(c.app_.mode==AppMode::PrefsControls);CHECK(c.app_.render_orientation==ORIENT_LANDSCAPE);
  CHECK(c.app_.reader_layout.orientation==reader);CHECK(!c.app_.dirty);CHECK(!c.app_.ts->text_color_override);
  c.app_.ts->SetScreen(c.app_.ts->screenleft);CHECK(c.app_.ts->LogicalWidth()==400&&c.app_.ts->LogicalHeight()==240);
  c.app_.ts->SetScreen(c.app_.ts->screenright);CHECK(c.app_.ts->LogicalWidth()==320&&c.app_.ts->LogicalHeight()==240);c.app_.ts->CheckCanaries();
  CHECK(!keypress(c,KEY_DDOWN)&&c.controls_selected_==1);CHECK(!keypress(c,KEY_DLEFT)&&c.controls_selected_==0);
  CHECK(!keypress(c,KEY_DDOWN|KEY_DUP)&&c.controls_selected_==0);
  CHECK(!tap(c,289,16)&&c.controls_selected_==8&&c.controls_scroll_offset_==1);
  CHECK(!tap(c,259,16)&&c.controls_selected_==0&&c.controls_scroll_offset_==0);
  // Gap inert, and first tap changes only selection (never rebinds).
  CHECK(!tap(c,20,53)&&c.controls_selected_==0);CHECK(!tap(c,20,60)&&c.controls_selected_==1&&!c.controls_rebind_);
  CHECK(!tap(c,57,222)&&c.controls_rebind_);CHECK(!tap(c,20,80)&&c.controls_rebind_);CHECK(!tap(c,265,222)&&!c.controls_rebind_);
  CHECK(same(before,c.app_.prefs->b));CHECK(keypress(c,KEY_START));CHECK(c.app_.mode==(mode==0?AppMode::Browser:AppMode::Prefs));
  CHECK(c.app_.render_orientation==initial&&c.app_.reader_layout.orientation==reader);CHECK(c.app_.prefs->flushes==1);CHECK(c.app_.inherited_redraws==(mode?1:0));
 }
 // Verify format recovery at entry without raw framebuffer access.
 formats[0]=GSP_RGB565_OES;formats[1]=GSP_RGB565_OES;int r=repairs;SettingsController guarded;guarded.ShowControlsView();
 CHECK(repairs==r+2&&formats[0]==GSP_BGR8_OES&&formats[1]==GSP_BGR8_OES);
 const char *names[]={"es","en","ru","fr","pt-br","it"};
 for(int l=0;l<6;++l){
  m3::fixture_lang=static_cast<m3::locale::Lang>(l);SettingsController c;c.app_.reader_layout.orientation=ORIENT_LANDSCAPE;
  c.ShowControlsView();CHECK(!tap(c,20,34+21*4+10)&&c.controls_selected_==4); // zoom in
  c.app_.prefs->b.keys[(unsigned)CustomReaderAction::PAGE_PREV]=PhysKey::KEY_B;
  c.app_.prefs->b.keys[(unsigned)CustomReaderAction::ZOOM_IN]=PhysKey::KEY_CSTICK_RIGHT;
  c.ControlsDraw();capture(c,out+"/controls-"+names[l]+"-normal");
  CHECK(!keypress(c,KEY_A)&&c.controls_rebind_);capture(c,out+"/controls-"+names[l]+"-rebind");
  CHECK(!keypress(c,KEY_A|KEY_B)&&c.controls_rebind_);
  CHECK(!keypress(c,KEY_B)&&c.controls_conflict_&&!c.controls_rebind_);capture(c,out+"/controls-"+names[l]+"-conflict");
  const auto pending=c.app_.prefs->b;CHECK(!tap(c,230,221)&&!c.controls_conflict_);CHECK(same(pending,c.app_.prefs->b));
  CHECK(!tap(c,50,221)&&c.controls_rebind_);CHECK(!keypress(c,KEY_B)&&c.controls_conflict_);
  CHECK(!tap(c,80,221)&&!c.controls_conflict_);CHECK(c.app_.prefs->CtrlBinding(CustomReaderAction::ZOOM_IN)==PhysKey::KEY_B);
  CHECK(c.app_.prefs->CtrlBinding(CustomReaderAction::PAGE_PREV)==PhysKey::KEY_CSTICK_RIGHT);
  CHECK(!tap(c,151,221));CHECK(same(c.app_.prefs->b,DefaultBindings()));
  // Select last action via touch header paging, and assert it is visible.
  CHECK(!tap(c,289,16)&&c.controls_selected_==Count-1&&c.controls_scroll_offset_==Count-Rows);
  capture(c,out+"/controls-"+names[l]+"-last");CHECK(tap(c,264,221)&&c.app_.prefs->flushes==1);
 }
 // Reader handedness is not the landscape menu's temporary key map. The L/R
 // physical capture follows the actual reader layout's logical key mapping.
 {SettingsController c;c.app_.reader_layout.orientation=ORIENT_TURNED_RIGHT;c.ShowControlsView();
  const auto k=ReaderKeys(keys(),ORIENT_TURNED_RIGHT,KEY_L,KEY_R,KEY_ZL,KEY_ZR);
  CHECK(PhysKeyFromMask(KEY_R,k)==PhysKey::KEY_L);CHECK(PhysKeyFromMask(KEY_L,k)==PhysKey::KEY_R);CHECK(DisplayedPhysicalKey(PhysKey::KEY_L,ORIENT_TURNED_RIGHT)==PhysKey::KEY_R);CHECK(DisplayedPhysicalKey(PhysKey::KEY_ZR,ORIENT_TURNED_RIGHT)==PhysKey::KEY_ZL);
  c.app_.prefs->b.keys[(unsigned)CustomReaderAction::PAGE_PREV]=PhysKey::KEY_L;
  CHECK(!keypress(c,KEY_A));CHECK(!keypress(c,KEY_R)&&c.controls_conflict_&&c.controls_conflict_key_==PhysKey::KEY_L);
  CHECK(!keypress(c,KEY_B)&&!c.controls_conflict_);CHECK(c.app_.reader_layout.orientation==ORIENT_TURNED_RIGHT);}
 // All pixel hit boxes have disjoint semantic targets; no invisible row 9.
 for(int phase=0;phase<3;++phase)for(int y=0;y<240;++y)for(int x=0;x<320;++x){auto h=Hit(static_cast<Phase>(phase),3,x,y);if(h.action==TouchAction::Row){CHECK(phase==0&&h.index>=3&&h.index<Count);CHECK(Row(h.index-3).hit(x,y));}}
 CHECK(Hit(Phase::Normal,0,-1,50).action==TouchAction::None);CHECK(Hit(Phase::Normal,0,320,50).action==TouchAction::None);
 CHECK(Hit(Phase::Rebind,0,16,215).action==TouchAction::None);CHECK(Hit(Phase::Conflict,0,150,40).action==TouchAction::None);
 std::cout<<"R12 Controls actual handler+renderer: "<<checks<<" assertions passed (includes exhaustive visible row pixels).\n";
}
