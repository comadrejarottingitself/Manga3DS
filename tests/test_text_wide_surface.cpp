#include "ui/text.h"
#include "shared/network_buffer_guard.h"
#include "ui/screen_constants.h"
#include "shared/color_utils.h"
#include "formats/common/fixed_layout_blit_utils.h"
#include "formats/common/fixed_layout_gpu_renderer.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <new>

int test_model = 5;
Result test_cfg_result = 0;
bool test_wide = false, test_defer_wide=false, test_requested_wide=false;
u8 test_top_buffers[2][240 * 800 * 3];
u8 test_bottom_buffers[2][240 * 320 * 3];
int test_frame_slot = 0;
int test_missing_screen=-1,test_bad_screen=-1,test_bad_height=0;
static int fail_surface_allocation_after = -1;
static bool gpu_active = false;
static int gpu_restores = 0;
namespace fixed_layout_gpu {
bool Active(const Text *) { return gpu_active; }
void Software(Text *, bool discard) {
  if (gpu_active && !discard) ++gpu_restores;
  gpu_active = false;
}
void Shutdown(Text *) { gpu_active = false; }
}

void *operator new[](size_t bytes, const std::nothrow_t &) noexcept {
  if (fail_surface_allocation_after == 0) {
    fail_surface_allocation_after = -1;
    return nullptr;
  }
  if (fail_surface_allocation_after > 0)
    --fail_surface_allocation_after;
  return ::operator new[](bytes);
}

// Font loading is outside this surface test. Rendering, ownership, geometry,
// mode changes and fixed-layout bitmap scaling use the production owners.
FontManager::FontManager(Text *) {}
FontManager::~FontManager() {}
#include "renderer_accessors.inc"

static void TestNativeDetailAndUiAcrossOrientations() {
  for (u8 orientation : {0, 1, 2}) {
    Text text;
    text.SetOrientation(orientation);
    u16 *left = text.screenleft, *right = text.screenright, *offscreen = text.offscreen;
    text.SetScreen(text.screenright);
    assert(text.SetTopScreenWideMode(true));
    assert(test_wide && text.GetScreen() == right);
    assert(text.screenleft == left && text.offscreen == offscreen);
    assert(text.BufferStride() == 400 && text.LogicalHeightFor(false) == (orientation == 2 ? 240 : 320));
    text.SetScreen(text.screenleft);
    text.ClearScreen();
    // Alternating samples along the physical horizontal axis prove native
    // detail survives; merely doubling a 400px bitmap cannot pass this.
    const int width = orientation == 2 ? 800 : 240;
    const int height = orientation == 2 ? 240 : 800;
    std::vector<u16> pixels(width * height);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x)
        pixels[y * width + x] = ((orientation == 2 ? x : y) & 1) ? 0x001F : 0xF800;
    // Separate strips must retain each other's native samples.
    for (int strip = 0; strip < 2; ++strip)
      fixed_layout_blit_utils::BlitRgb565BitmapScaledCrop(&text, text.screenleft,
          text.LogicalHeightFor(true), 0, strip * text.LogicalHeightFor(true) / 2,
          text.LogicalWidthFor(true), text.LogicalHeightFor(true) / 2,
          pixels, width, height, 0, strip * height / 2, width, height / 2, false);
    std::fill(test_bottom_buffers[0], test_bottom_buffers[0] + 240 * 320 * 3, 0xA5);
    assert(text.BlitToFramebuffer());
    for (int column = 0; column < 800; ++column) {
      const bool blue = orientation == 0 ? !(column & 1) : (column & 1);
      const int offset = (column * 240 + 100) * 3;
      assert(test_top_buffers[0][offset] == (blue ? 0xF8 : 0));
      assert(test_top_buffers[0][offset + 2] == (blue ? 0 : 0xF8));
    }
    // A normal UI rectangle overwrites both density samples, without changing
    // the rest of the native image. Bottom drawing never uses the wide stride.
    text.FillRect(5, 7, 6, 8, 0x07E0);
    text.SetScreen(text.screenright);
    text.FillRect(0, 0, 12, 12, 0xF800);
    assert(text.BlitToFramebuffer());
    for (int sample = 0; sample < 2; ++sample) {
      const int column = orientation == 2 ? 10 + sample
          : orientation == 1 ? 14 + sample : 785 - sample;
      const int row = orientation == 2 ? 232 : orientation == 1 ? 5 : 234;
      assert(test_top_buffers[0][(column * 240 + row) * 3 + 1] == 0xFC);
    }
    // A presentation invalidation (HOME/resume) must keep native detail and
    // the UI overlay. It does not mean the underlying pixels changed.
    text.MarkAllScreensDirty();
    assert(text.BlitToFramebuffer());
    const int untouched = (700 * 240 + 100) * 3;
    const bool untouched_blue = orientation == 0;
    assert(test_top_buffers[0][untouched] == (untouched_blue ? 0xF8 : 0));
    assert(test_top_buffers[0][untouched + 2] == (untouched_blue ? 0 : 0xF8));
    // Alternating hardware framebuffers must both receive the latest image.
    test_frame_slot = 1;
    assert(text.BlitToFramebuffer());
    assert(std::equal(test_top_buffers[0], test_top_buffers[0] + 240 * 800 * 3,
                      test_top_buffers[1]));
    test_frame_slot = 0;
    assert(text.SetTopScreenWideMode(false));
    assert(!test_wide && text.screenleft == left && text.screenright == right);
    assert(text.GetScreen() == right);
    assert(text.BlitToFramebuffer());
  }
}

static void TestCapabilityAndFailedAllocation() {
  test_model = CFG_MODEL_2DS;
  { Text text; assert(!text.SetTopScreenWideMode(true)); assert(!test_wide); }
  test_model = 5;
  test_cfg_result = -1;
  { Text text; assert(!text.SetTopScreenWideMode(true)); assert(!test_wide); }
  test_cfg_result = 0;
  Text text;
  u16 *left = text.screenleft;
  for (int allocation : {0, 1}) {
    fail_surface_allocation_after = allocation;
    gpu_active = true;
    assert(!text.SetTopScreenWideMode(true));
    assert(!test_wide && !text.IsWideTopScreenActive() && text.screenleft == left);
    assert(gpu_active && "failed Wide activation must preserve the retained GPU image");
  }
  const int restores = gpu_restores;
  assert(text.SetTopScreenWideMode(true));
  assert(!gpu_active && gpu_restores == restores &&
         "successful full-screen geometry changes must avoid readback");
  assert(text.SetTopScreenWideMode(true));
  assert(text.SetTopScreenWideMode(false));
  gpu_active = true;
  text.SetOrientation(orientation_utils::ORIENT_LANDSCAPE);
  assert(!gpu_active && gpu_restores == restores);
}

static bool TestUnavailableFramebuffers(){
  bool ok=true;
  for(bool wide:{false,true})for(int screen:{GFX_TOP,GFX_BOTTOM})for(bool missing:{false,true}){
    Text text;test_frame_slot=0;test_missing_screen=test_bad_screen=-1;
    if(wide) assert(text.SetTopScreenWideMode(true));
    text.SetOrientation(2);
    text.SetScreen(text.screenleft);text.FillRect(0,0,20,20,0xF800);
    text.SetScreen(text.screenright);text.FillRect(0,0,20,20,0x07E0);
    text.MarkAllScreensDirty();
    auto&dirty=screen==GFX_TOP?text.screenleft_dirty:text.screenright_dirty;
    auto&cache=screen==GFX_TOP?text.screenleft_fb_cache:text.screenright_fb_cache;
    const auto cache_size=cache.size();
    const auto gen=screen==GFX_TOP?text.screenleft_cache_generation:text.screenright_cache_generation;
    auto *buf=screen==GFX_TOP?test_top_buffers[0]:test_bottom_buffers[0];
    const size_t bytes=screen==GFX_TOP?240*(wide?800:400)*3:240*320*3;
    std::fill(buf,buf+bytes,0xA7);
    if(missing)test_missing_screen=screen;
    else{test_bad_screen=screen;test_bad_height=screen==GFX_TOP?(wide?400:399):319;}
    text.BlitToFramebuffer();
    const bool unchanged=std::all_of(buf,buf+bytes,[](u8 b){return b==0xA7;});
    const auto gen_after=screen==GFX_TOP?text.screenleft_cache_generation:text.screenright_cache_generation;
    const bool preserved=dirty&&unchanged&&cache.size()==cache_size&&gen==gen_after;
    fprintf(stderr,"wide=%d screen=%d missing=%d dirty=%d unchanged=%d cache=%zu/%zu %s\n",wide,screen,missing,dirty,unchanged,cache_size,cache.size(),preserved?"PASS":"FAIL");
    ok&=preserved;
    test_missing_screen=test_bad_screen=-1;
    const bool retried=text.BlitToFramebuffer();
    const bool recovered=retried&&!dirty&&!std::all_of(buf,buf+bytes,[](u8 b){return b==0xA7;});
    ok&=recovered;
    if(wide)assert(text.SetTopScreenWideMode(false));
  }
  // Preconversion must validate geometry and remain pending if the physical
  // destination disappears between installation and the first presentation.
  Text t; t.SetOrientation(2);t.SetScreen(t.screenleft);t.FillRect(0,0,20,20,0xF800);
  std::vector<u8> converted{31,42};
  framebuffer_blit_utils::PreconvertedKey k{};
  test_bad_screen=GFX_TOP;test_bad_height=399;
  bool bad=t.PreconvertScreen(true,t.screenleft,converted,&k);
  bool rejected=!bad&&converted==std::vector<u8>({31,42});
  fprintf(stderr,"preconvert wrong geometry rejected=%d exact=%d %s\n",!bad,converted==std::vector<u8>({31,42}),rejected?"PASS":"FAIL");ok&=rejected;
  test_bad_screen=-1;
  assert(t.PreconvertScreen(true,t.screenleft,converted,&k));
  assert(t.InstallPreconvertedScreen(true,converted,k));
  test_missing_screen=GFX_TOP;t.BlitToFramebuffer();
  bool pending=t.screenleft_preconverted&&t.screenleft_dirty;
  fprintf(stderr,"preconverted unavailable stays pending=%d %s\n",pending,pending?"PASS":"FAIL");ok&=pending;
  test_missing_screen=-1;
  ok&=t.BlitToFramebuffer()&&!t.screenleft_preconverted&&!t.screenleft_dirty;
  return ok;
}

static bool TestSurfaceHeap(){
#ifdef MANGA_NETWORK_BUFFER_TEST
  bool ok=true;
  const auto unlimited=UINT64_MAX,low=network_buffer_guard::kSpareHeapBytes;
  auto paint=[](Text&t){t.SetOrientation(2);t.SetScreen(t.screenleft);t.FillRect(0,0,20,20,0xF800);t.SetScreen(t.screenright);t.FillRect(0,0,20,20,0x07E0);t.MarkAllScreensDirty();};
  test_frame_slot=0;std::vector<u8> top,bottom;
  {
    Text reference;paint(reference);assert(reference.BlitToFramebuffer());
    top.assign(test_top_buffers[0],test_top_buffers[0]+240*400*3);
    bottom.assign(test_bottom_buffers[0],test_bottom_buffers[0]+240*320*3);
  }
  Text t;paint(t);
  network_buffer_guard::TestAvailableBytes().store(low);
  std::vector<u8> preconverted{13,29};framebuffer_blit_utils::PreconvertedKey k{};
  bool pre=t.PreconvertScreen(true,t.screenleft,preconverted,&k);
  bool preOk=!pre&&preconverted==std::vector<u8>({13,29});
  fprintf(stderr,"low heap preconvert refused=%d exact=%d %s\n",!pre,preconverted==std::vector<u8>({13,29}),preOk?"PASS":"FAIL");ok&=preOk;
  bool drew=t.BlitToFramebuffer();
  bool direct=drew&&t.screenleft_fb_cache.empty()&&t.screenright_fb_cache.empty()&&std::equal(top.begin(),top.end(),test_top_buffers[0])&&std::equal(bottom.begin(),bottom.end(),test_bottom_buffers[0]);
  fprintf(stderr,"low heap direct draw=%d retained=%zu/%zu exact=%d %s\n",drew,t.screenleft_fb_cache.size(),t.screenright_fb_cache.size(),direct,direct?"PASS":"FAIL");ok&=direct;
  if(!direct){
    for(int q=0;q<2;++q){
      const auto &v=q?bottom:top;const u8* b=q?test_bottom_buffers[0]:test_top_buffers[0];size_t n=0;
      for(size_t i=0;i<v.size();++i) if(v[i]!=b[i]){if(n<5)fprintf(stderr,"diff %d %zu %d %d\n",q,i,v[i],b[i]);++n;}
      fprintf(stderr,"diff total %d %zu\n",q,n);
    }
  }
  test_frame_slot=1;t.BlitToFramebuffer();
  bool slot=std::equal(top.begin(),top.end(),test_top_buffers[1])&&std::equal(bottom.begin(),bottom.end(),test_bottom_buffers[1]);
  ok&=slot;
  test_frame_slot=0;bool idle=!t.BlitToFramebuffer();
  test_frame_slot=1;idle&=!t.BlitToFramebuffer();
  fprintf(stderr,"low heap both slots resident, no repeated conversion=%d %s\n",idle,idle?"PASS":"FAIL");ok&=idle;
  // Do not spend the remaining reserve on optional wide surfaces.
  gpu_active=true;const int restores=gpu_restores;
  bool wide=t.SetTopScreenWideMode(true);
  bool wideOk=!wide&&!test_wide&&!t.IsWideTopScreenActive()&&gpu_active&&gpu_restores==restores;
  fprintf(stderr,"low heap wide refused=%d preserves retained gpu=%d %s\n",!wide,wideOk,wideOk?"PASS":"FAIL");ok&=wideOk;
  if(wide)t.SetTopScreenWideMode(false);gpu_active=false;
  network_buffer_guard::TestAvailableBytes().store(unlimited);
  t.MarkAllScreensDirty();assert(t.BlitToFramebuffer());
  const bool retry=t.screenleft_fb_cache.size()==top.size()&&t.screenright_fb_cache.size()==bottom.size()&&std::equal(top.begin(),top.end(),test_top_buffers[1])&&std::equal(bottom.begin(),bottom.end(),test_bottom_buffers[1]);
  fprintf(stderr,"heap freed cache and exact retry=%d slot2=%d %s\n",retry,slot,retry&&slot?"PASS":"FAIL");ok&=retry;
  test_defer_wide=true;
  assert(t.SetTopScreenWideMode(true)&&!test_wide&&test_requested_wide);
  bool flip=t.BlitToFramebuffer()&&t.screenleft_dirty&&!t.screenright_dirty;
  // Simulate the documented libctru next-flip application of gfxSetWide.
  test_wide=test_requested_wide;
  bool next=t.BlitToFramebuffer()&&!t.screenleft_dirty;
  fprintf(stderr,"deferred wide first flip=%d next top=%d %s\n",flip,next,flip&&next?"PASS":"FAIL");
  ok&=flip&&next;
  test_defer_wide=false;assert(t.SetTopScreenWideMode(false));
  test_frame_slot=0;
  return ok;
#else
  return true;
#endif
}

int main() {
  const bool fb_ok=TestUnavailableFramebuffers();
  const bool heap_ok=TestSurfaceHeap();
  // Independent physical corner oracle for transition-only GPU readback.
  const u16 expected[3][4]={{0x07e0,0xffff,0xf800,0x001f},
                          {0x001f,0xf800,0xffff,0x07e0},
                          {0xf800,0x07e0,0x001f,0xffff}};
  for (u8 orientation : {0,1,2}) for(bool wide : {false,true}) {
    Text text; text.SetOrientation(orientation);
    if(wide) assert(text.SetTopScreenWideMode(true));
    const int density=wide?2:1, physical_width=400*density;
    u8 *fb=test_top_buffers[0];
    std::fill(fb,fb+240*physical_width*3,0);
    const u16 colors[]={0xf800,0x07e0,0x001f,0xffff};
    for(int corner=0;corner<4;++corner) for(int sample=0;sample<density;++sample) {
      const int x=(corner&1)?physical_width-density+sample:sample;
      const int display_y=(corner&2)?239:0;
      const size_t off=((size_t)x*240+239-display_y)*3;
      const u16 pixel=colors[corner];
      fb[off]=(pixel&31)<<3; fb[off+1]=((pixel>>5)&63)<<2;
      fb[off+2]=((pixel>>11)&31)<<3;
    }
    text.RestoreGpuTop(fb,physical_width,orientation);
    const int w=text.LogicalWidthFor(true), h=text.LogicalHeightFor(true);
    const size_t offsets[]={0,(size_t)w-1,(size_t)(h-1)*400,(size_t)(h-1)*400+w-1};
    for(int corner=0;corner<4;++corner)
      assert(text.screenleft[offsets[corner]]==expected[orientation][corner]);
    if(wide) assert(text.SetTopScreenWideMode(false));
  }
  TestNativeDetailAndUiAcrossOrientations();
  TestCapabilityAndFailedAllocation();
  puts("PASS: native wide detail, UI, framebuffer swaps, capability and allocation rollback");
  return !(fb_ok&&heap_ok);
}
