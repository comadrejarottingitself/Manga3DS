#include <3ds.h>
#include "app/app_mode.h"
#include "reader/manga_reader_copy.h"
#include "ui/screen_layout_constants.h"
#include "shared/orientation_utils.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
namespace m3 { locale::Lang UiLanguage(){return locale::Lang::En;} }
// Host stub lacks the full libctru key set; use the SDK bit assignments.
enum : u32 {KEY_A=1u<<0,KEY_B=1u<<1,KEY_SELECT=1u<<2,KEY_START=1u<<3,KEY_DUP=1u<<6,KEY_DDOWN=1u<<7,KEY_R=1u<<8,KEY_L=1u<<9,KEY_X=1u<<10,KEY_Y=1u<<11,KEY_TOUCH=1u<<20,KEY_UP=1u<<28,KEY_DOWN=1u<<29};
static const int TEXT_STYLE_BROWSER=1;
enum {UI_BUTTON_ICON_PREV,UI_BUTTON_ICON_BACK,UI_BUTTON_ICON_NEXT};
struct Text{
 u16 left=0,right=0,*screenleft=&left,*screenright=&right,*screen=&right;
 bool dirty=false;int draws=0,presents=0,style=0;
 std::vector<std::string> printed;
 void SetScreen(u16 *s){screen=s;} void MarkScreenDirty(u16*){dirty=true;}
 bool HasDirtyScreens() const{return dirty;}
 void ClearScreen(){++draws;dirty=true;printed.clear();}
 void SetPen(int,int){}
 void PrintString(const char*s){printed.emplace_back(s);}
 void PrintString(const char*s,int){PrintString(s);}
 int GetHeight()const{return 14;}int GetStyle()const{return style;}
 void SetStyle(int s){style=s;}
 void Present(){if(dirty){++presents;dirty=false;}}
};
namespace nocturne_legacy {void field(Text*,bool,int){}void end(Text*){}}
struct Button {
 int x=0,y=0,w=0,h=0;std::string label;
 void Move(int xx,int yy){x=xx;y=yy;}void Resize(int ww,int hh){w=ww;h=hh;}
 void Label(const char*s){label=s;}void SetIcon(int){}
 const char*GetLabel(){return label.c_str();}
 bool EnclosesPoint(int xx,int yy){return xx>=x&&xx<x+w&&yy>=y&&yy<y+h;}
 void DrawNocturne(u16*,bool){}
};
struct Book {
 int format=0;bool IsCbz()const{return true;}
 std::string GetDescription()const{return "description";}
 int GetPageCount()const{return 20;}int GetPosition()const{return 4;}
 std::vector<int> GetChapters()const{return {};}
 const char*GetFolderName()const{return "fixture";}const char*GetFileName()const{return "book.cbz";}
 const char*GetTitle()const{return "test title";}std::string GetAuthor()const{return "author";}
 std::string GetSeries()const{return "";}std::string GetLanguage()const{return "English";}
 int GetLastOpenedTime()const{return 0;}
 std::string GetPublisher()const{return "";}std::string GetPublished()const{return "";}std::string GetSubjects()const{return "";}
};
namespace reading_stats{
 struct BookStats{bool finished=false;unsigned long finished_at=0,progress_permille=0,total_seconds=0,sessions=0,pages_read=0;};
 struct Store {static std::string KeyFor(const char*,const char*){return "";}const BookStats*Find(const std::string&)const{return nullptr;}};
 static void FormatDate(unsigned long,char*,size_t){}
 static void FormatDuration(unsigned long,char*,size_t){}
}
struct StyledRenderLine{std::string text;int style;};
static std::vector<StyledRenderLine> BuildNormalizedDescriptionRenderLines(Text*,const std::string&s,int){return {{s,TEXT_STYLE_BROWSER}};}
static std::vector<std::string> WrapToWidth(Text*,const std::string&s,int,int){return {s};}
static std::string DisplayOrDash(const std::string&s){return s.empty()?"-":s;}
static std::string FormatLabel(int){return "CBZ";}
static std::string FormatTimestampLabel(int){return "-";}
namespace text_wrap_utils {void PageStarts(const int *heights,int count,int budget,int,std::vector<int>*out){int used=0;for(int i=0;i<count;++i){if(i==0||used+heights[i]>budget){out->push_back(i);used=0;}used+=heights[i];}}}
struct FrameInput {u32 keys_down=0;touchPosition touch{};};
struct App{
 std::unique_ptr<Text> ts{new Text};Book book;
 struct{Book *bookcurrent=nullptr;}reader_state_;
 struct{AppMode mode=AppMode::Prefs;u8 book_info_page=0;bool book_info_dirty=false;}nav_;
 Button buttonprev,buttonback,buttonnext;
 struct {u32 x=KEY_X,up=KEY_UP,dup=KEY_DUP,down=KEY_DOWN,ddown=KEY_DDOWN,l=KEY_L,r=KEY_R;}key;
 u8 render_orientation=orientation_utils::ORIENT_TURNED_RIGHT,portrait_orientation=orientation_utils::ORIENT_TURNED_RIGHT;
 int settings=0,toggles=0,errors=0;
 App(){reader_state_.bookcurrent=&book;}
 void PrintStatus(const char*){++errors;}
 void ShowSettingsView(bool from){assert(from);++settings;nav_.mode=AppMode::Prefs;}
 void ApplyRenderOrientation(u8 o){render_orientation=o;}
 void ToggleBookFinished(Book*){++toggles;}
 reading_stats::Store &ReadingStats(){static reading_stats::Store s;return s;}
 touchPosition MapTouch(const FrameInput&i){return i.touch;}
 void ShowBookInfoView();
 void RunBookInfoFrame(const FrameInput&);
};
#include "show-under-test.inc"
#include "run-under-test.inc"
static void key(App&a,u32 key){FrameInput i;i.keys_down=key;a.RunBookInfoFrame(i);a.ts->Present();}
static bool printed(const App&a,const char*s){return std::find(a.ts->printed.begin(),a.ts->printed.end(),s)!=a.ts->printed.end();}
int main(int argc,char**){
 const bool baseline=argc>1;
 App a;
 // Same scheduling as the real main loop: A inside Prefs switches mode;
 // PresentIfDirty still runs on that iteration, consuming the old buffer.
 a.ShowBookInfoView();assert(a.nav_.mode==AppMode::BookInfo);
 if(!baseline)assert(a.nav_.book_info_dirty);
 a.ts->Present();assert(!a.ts->dirty&&a.ts->draws==0);
 key(a,0);
 if(baseline){for(int i=0;i<118;++i)key(a,0);assert(a.ts->draws==0);key(a,KEY_L);assert(a.ts->draws==1&&printed(a,"page 1/3    X: toggle finished"));puts("REPRODUCED original: 119 idle ticks no draw after transition present; L produces first page");return 0;}
 assert(a.ts->draws==1&&printed(a,"book information")&&printed(a,"page 1/3    X: toggle finished"));
 assert(!a.nav_.book_info_dirty);
 for(int i=0;i<118;++i)key(a,0);
 assert(a.ts->draws==1); // no per-frame drawing while idle
 key(a,KEY_R);assert(a.nav_.book_info_page==1&&printed(a,"page 2/3    X: toggle finished"));
 key(a,KEY_R);assert(a.nav_.book_info_page==2&&printed(a,"page 3/3    X: toggle finished"));
 key(a,KEY_R);assert(a.nav_.book_info_page==2);
 key(a,KEY_L);assert(a.nav_.book_info_page==1);
 FrameInput touch;touch.keys_down=KEY_TOUCH;touch.touch.px=176;touch.touch.py=300;a.RunBookInfoFrame(touch);a.ts->Present();assert(a.nav_.book_info_page==2);
 key(a,KEY_X);assert(a.toggles==1&&a.nav_.book_info_page==2);
 const int before=a.ts->draws;a.ts->MarkScreenDirty(a.ts->screenright);key(a,0);assert(a.ts->draws==before+1);
 key(a,KEY_B);assert(a.settings==1&&a.nav_.mode==AppMode::Prefs);
 a.ShowBookInfoView();a.ts->Present();key(a,0);assert(a.nav_.book_info_page==0&&printed(a,"page 1/3    X: toggle finished"));
 a.ShowSettingsView(true);a.reader_state_.bookcurrent=nullptr;a.ShowBookInfoView();assert(a.errors==1&&a.nav_.mode==AppMode::Prefs);
 puts("PASS actual ShowBookInfoView/RunBookInfoFrame: first draw survives prior present, 118 idle ticks no redraw, navigation/limits/touch/finished/reopen/exit preserved");
}
