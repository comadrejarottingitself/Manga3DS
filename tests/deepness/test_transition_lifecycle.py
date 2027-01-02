from pathlib import Path
import tempfile,subprocess,sys
root=Path(sys.argv[1]).resolve();s=(root/'source/app/app_chapter_transition.cpp').read_text();i=s.index('namespace {');code=s[i:]
prefix=r'''
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <cstdint>
#include <string>
#include <memory>
#include <ctime>
using u64=uint64_t;using u8=uint8_t;
enum class Event{InitiallyClosed,Menu,Parse,SyncDecode,Pump,VBlank,Suspend,CloseBook,None,LocalPermanent,LocalTransient,LocalSingleDamaged,LocalPermanentThenSuspend};
static Event when;static bool closed,suspended,virtualTarget,readyAfterPump;
static int menu,parse,decode,pump,waits,keys,draw,show,rollback,commits,after,closeOld,polls;
static bool inactive(){return closed||suspended;}
static void work(){if(inactive())++after;}
static void fire(Event e){if(when==e){if(e==Event::Suspend)suspended=true;else closed=true;}}
static bool aptShouldClose(){return closed;}
static bool aptIsActive(){return !inactive();}
static bool aptMainLoop(){++polls;return !closed;}
static void hidScanInput(){work();++keys;}
static int hidKeysDown(){return 0;}
constexpr int KEY_B=1;
static void gspWaitForVBlank(){work();++waits;fire(Event::VBlank);}
static u64 osGetTime(){static u64 t=0;return ++t;}
struct Text{bool IsWideTopScreenActive(){return false;}};
struct Cache{int page=-1,zoom=0;};
struct Book {
 struct CbzState{
  struct AdjacentSlot{int page=-1;Cache preview,interactive;};
  struct{int zoom_index=0,max_zoom_index=3;float center_x=0,center_y=0;}viewport;
  int target_top_width=400,target_top_height=240,target_bottom_width=320,target_bottom_height=240,page_count=4,requested=-1,failed_page=-1,permanent_failed_page=-1;
  bool wide_top_screen=false,opening15=false,dual_screen_active=false;void*worker=nullptr;
  Cache current_preview,current_interactive;AdjacentSlot next_slot,prev_slot,second_prev;
  struct{int page=-1;struct{std::string pixels;}bitmap;} current_source;
 } state;
 bool next=false;int pos=0;const char*GetFileName(){return next?"next.cbz":"old.cbz";}
 const char*GetFolderName(){return "online";}int GetPosition(){return pos;}int GetPageCount(){return 4;}
 bool IsCbz(){return true;}int GetOrientation(){return 0;}CbzState*GetCbzState(){return &state;}
 void SetOpenSessionId(unsigned){}void SetPosition(int p){pos=p;}void SetLayoutRevision(int){}void SetLastOpenedTime(uint32_t){}
 void Close(){}void SuspendFixedLayoutWorkers(){}
 void DrawCurrentCbzView(Text*){work();++decode;
  if(when==Event::LocalPermanent||when==Event::LocalTransient||when==Event::LocalSingleDamaged||when==Event::LocalPermanentThenSuspend){
    state.failed_page=pos;state.permanent_failed_page=when==Event::LocalTransient?-1:pos;
    if(when==Event::LocalSingleDamaged)state.page_count=1;
    if(when==Event::LocalPermanentThenSuspend)suspended=true;
  }else{state.current_preview.page=pos;state.current_interactive.page=pos;}
  fire(Event::SyncDecode);}
};
static bool CbzPreviewCacheValid(const Cache&c,int p){return c.page==p;}
static bool CbzBitmapCacheValid(const Cache&c,int p,int z){return c.page==p&&c.zoom==z;}
static void PumpCbzPreloadWorker(Book::CbzState*s,int p){work();++pump;if(when==Event::Pump)fire(Event::Pump);if(when==Event::Suspend)fire(Event::Suspend);if(readyAfterPump){s->current_preview.page=p;s->current_interactive.page=p;}}
namespace audit19{template<class...T>void eventf(T...){}template<class...T>void readerLog(T...){} unsigned urlId(const std::string&){return 0;}}
namespace manga_online{const char*Folder(){return "online";}bool IsVirtual(const std::string&){return virtualTarget;}}
namespace paths{const char*GetBookDir(){return "books";}}
namespace m3{struct Passage{int entry=1,restoreZoom=0;};static Passage p;Passage& passage15(){return p;}struct Progress{void restore(Book*){}};static Progress r;Progress& requested12(){return r;}}
namespace fixed_layout_screen{struct TargetDimensions{int width,height;};TargetDimensions TargetDims(unsigned char,bool top){return {top?400:320,240};}}
namespace book_parser{u8 Open(Book*){work();++parse;fire(Event::Parse);return 0;}}
namespace book_nav{void DrawPage(Book*,Text*){work();++draw;}}
std::string MangaMenuTransition(){work();++menu;fire(Event::Menu);return virtualTarget?"12345678901234next.cbz":"next.cbz";}
void MangaTransitionAbort15(const std::string&,int,int,bool){++rollback;}
void MangaOpenResult(int,const std::string&){++commits;}
struct App{
 Book old,next;Book*current=&old;std::unique_ptr<Text>ts{new Text};struct{int orientation=0;}reader_layout;
 App(){next.next=true;next.state.worker=virtualTarget?this:nullptr;}
 bool ShouldAbortWork()const{return inactive();}bool IsAppletExitRequested()const{return closed;}
 Book*GetCurrentBook(){return current;}int GetMode(){return 0;}int GetLayoutRevision(){return 0;}unsigned AllocateBookSessionId(){return 1;}
 Book*AddOnlineBook(const std::string&,const std::string&){work();return &next;}
 void CloseBook(){work();++closeOld;current=nullptr;fire(Event::CloseBook);}
 void SetSelectedBook(Book*){}void SetCurrentBook(Book*b){current=b;}void SetCurrentBookSessionId(unsigned){}
 void ShowCurrentBookView(){work();++show;}
 bool TransitionChapter15();
};
'''
test=r'''
int main(){
 bool failed=false;
 for(auto e:{Event::InitiallyClosed,Event::Menu,Event::Parse,Event::SyncDecode,Event::Pump,Event::VBlank,Event::Suspend,Event::CloseBook,Event::None,Event::LocalPermanent,Event::LocalTransient,Event::LocalSingleDamaged,Event::LocalPermanentThenSuspend}){
  when=e;closed=e==Event::InitiallyClosed;suspended=false;virtualTarget=e==Event::Pump||e==Event::VBlank||e==Event::Suspend;
  readyAfterPump=e!=Event::VBlank;
  menu=parse=decode=pump=waits=keys=draw=show=rollback=commits=after=closeOld=polls=0;
  App a;bool r=a.TransitionChapter15();
  bool committed=e==Event::CloseBook||e==Event::None||e==Event::LocalPermanent;
  bool ok=r==committed&&a.current==(committed?&a.next:&a.old)&&after==0&&rollback==!committed&&commits==committed
    &&draw==((e==Event::None||e==Event::LocalPermanent)?1:0)&&show==((e==Event::None||e==Event::LocalPermanent)?1:0);
  printf("event=%d result=%d next=%d post_lifecycle_work=%d rollback=%d commit=%d draw=%d show=%d waits=%d %s\n",(int)e,r,a.current==&a.next,after,rollback,commits,draw,show,waits,ok?"PASS":"FAIL");
  failed|=!ok;
 }
 return failed;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(prefix+code+test)
 subprocess.run(['g++','-std=c++11','-g','-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie',str(p/'t.cpp'),'-o',str(p/'t')],check=True)
 sys.exit(subprocess.run([str(p/'t')]).returncode)
