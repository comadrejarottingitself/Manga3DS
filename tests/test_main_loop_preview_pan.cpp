#include "manga_reader_options.h"
#include <cassert>
#include "app/app.h"
#include "app/main_loop_controller.h"
#include <cstdio>

int g_main_loop_frames = 0, g_main_loop_limit = 6, g_frame_ms = 16;
bool g_cache_idle_scenario = false;
int g_exit_at=0,g_vblank_calls=0,g_hid_calls=0,g_suspend_frame=-1,g_suspend_at=0;
bool g_exit_via_system=false,g_hook_exit=false,g_system_close=false;
static bool g_explicitQuit=true;static int g_menuCalls=0;

int main() {
  App app;
  MainLoopController loop(app);
  const int result = loop.RunMainLoop();
  bool ok = result == 0 && app.pans == 6 && app.presentations == 6;
  if (app.BackgroundDraws() != 1) {
    std::fprintf(stderr, "FAIL: six pans redrew the gradient %d times; expected one initial draw\n",
                 app.BackgroundDraws());
    ok = false;
  }
  if (app.visible_huds != app.presentations) {
    std::fprintf(stderr, "FAIL: HUD visible in %d/%d presented pan frames\n",
                 app.visible_huds, app.presentations);
    ok = false;
  }
  if (!ok) return 1;
  g_main_loop_frames = 0; g_main_loop_limit = 36; g_frame_ms = 100;
  g_cache_idle_scenario = true;
  App idle;
  idle.simulate_pan = false;
  MainLoopController idle_loop(idle);
  idle_loop.RunMainLoop();
  // Reading never starts or advances EPUB page-cache persistence, even when idle.
  if (idle.GetCurrentBook()->cache_pumps != 0) {
    std::fprintf(stderr, "FAIL: expected no idle cache writes, got %u\n",
                 idle.GetCurrentBook()->cache_pumps);
    return 1;
  }
  App menu;
  menu.reader_layout.orientation=1; // Legacy R01 right-handed setting
  for(unsigned i=1;i<=3;++i){
    g_main_loop_frames=0;
    menu.SetMode(AppMode::Browser);
    MainLoopController controller(menu);
    controller.RunMainLoop();
    assert(menu.reader_layout.orientation==(i%2 ? 2 : 0));
    assert(menu.prefs->fixed_layout_wide_top_screen==bool(!(i%2)));
  }
  g_explicitQuit=false;g_menuCalls=0;g_main_loop_frames=0;g_main_loop_limit=4;menu.SetMode(AppMode::Browser);MainLoopController recovery(menu);recovery.RunMainLoop();assert(g_menuCalls>1);g_explicitQuit=true;
  // Inject APT close both as a hook signal and as the OS close flag at
  // every relevant frame boundary. No work may advance past that boundary.
  g_cache_idle_scenario=false;
  for(bool via_system:{false,true})for(int stage=1;stage<=6;++stage){
    g_exit_via_system=via_system;g_exit_at=stage;
    g_hook_exit=g_system_close=false;g_vblank_calls=g_hid_calls=0;g_main_loop_frames=0;g_main_loop_limit=10;
    App exiting;
    if(stage==6)exiting.SetMode(AppMode::Browser);
    MainLoopController controller(exiting);
    assert(controller.RunMainLoop()==0);
    assert(exiting.GetMode()==AppMode::Quit&&g_main_loop_frames==1);
    assert(g_vblank_calls==(stage>=2?1:0));
    assert(g_hid_calls==(stage>=3?1:0));
    assert(exiting.pump_calls==(stage>=4?1:0));
    assert(exiting.book_calls==(stage==5?1:0));
    assert(exiting.presentations==0&&exiting.status_calls==0);
  }
  g_exit_at=7;g_hook_exit=g_system_close=false;g_main_loop_frames=0;
  App explicit_reader_exit;MainLoopController explicit_loop(explicit_reader_exit);
  assert(explicit_loop.RunMainLoop()==0&&explicit_reader_exit.GetMode()==AppMode::Quit);
  assert(explicit_reader_exit.presentations==0&&explicit_reader_exit.status_calls==0);
  g_exit_at=0;g_hook_exit=g_system_close=false;
  g_suspend_frame=1;g_main_loop_frames=0;g_main_loop_limit=2;g_vblank_calls=g_hid_calls=0;
  App suspended;MainLoopController suspended_loop(suspended);
  assert(suspended_loop.RunMainLoop()==0&&suspended.suspend_calls==1);
  assert(g_vblank_calls==1&&g_hid_calls==1&&suspended.pans==1&&suspended.presentations==1);
  assert(suspended.GetMode()==AppMode::Book);
  g_suspend_frame=-1;
  for(int stage:{4,5}){
    g_suspend_at=stage;g_suspend_frame=-1;g_main_loop_frames=0;g_main_loop_limit=2;g_vblank_calls=g_hid_calls=0;
    App mid;MainLoopController mid_loop(mid);assert(mid_loop.RunMainLoop()==0);
    fprintf(stderr,"suspend_stage=%d suspend_calls=%d present=%d status=%d book=%d\n",stage,mid.suspend_calls,mid.presentations,mid.status_calls,mid.book_calls);
    assert(mid.suspend_calls==1&&mid.presentations==1&&mid.status_calls==1&&mid.GetMode()==AppMode::Book);
    assert(mid.book_calls==(stage==4?1:2));
  }
  g_suspend_frame=-1;
  bool late_ok=true;
  for(bool via_system:{false,true})for(int stage=8;stage<=11;++stage){
    g_exit_via_system=via_system;g_exit_at=stage;g_hook_exit=g_system_close=false;g_main_loop_frames=0;g_main_loop_limit=3;
    App late;MainLoopController late_loop(late);assert(late_loop.RunMainLoop()==0);
    const bool ok=late.GetMode()==AppMode::Quit&&g_main_loop_frames==1&&late.presentations==(stage>=9?1:0)&&late.stats_calls==1&&late.prefs->flush_calls==(stage>=10?1:0)&&late.stats_flush_calls==(stage==11?1:0)&&late.glyph_calls==0;
    fprintf(stderr,"late_close=%d system=%d present=%d prefs=%d stats_flush=%d glyph=%d %s\n",stage,via_system,late.presentations,late.prefs->flush_calls,late.stats_flush_calls,late.glyph_calls,ok?"PASS":"FAIL");
    late_ok&=ok;
  }
  g_exit_at=0;g_hook_exit=g_system_close=false;
  if(!late_ok)return 1;
  std::puts("PASS suspended frame skipped, resumed frame drawn without quitting");
  std::puts("PASS 12 injected APT close scenarios and explicit reader exit: no later render/input work");
  std::puts("Main-loop preview pan passed: six pans, one background draw, HUD visible in every frame");
  return 0;
}

std::string MangaMenu(){
  ++g_menuCalls;
  inject_exit_at(6);if(g_exit_at==6)return "fixture-do-not-open.cbz";
  auto &opt=manga_reader::options();
  assert(opt.orientation!=1);
  opt.rotate();opt.profile=opt.profile==1?0:1;opt.resolve();
  return "";
}
bool MangaShouldQuit(){return g_explicitQuit;}
void MangaOpenResult(int,const std::string&){std::abort();}
namespace manga_online {
const char* Folder(){return "manga-online:";}
bool IsVirtual(const std::string&){return false;}
}
