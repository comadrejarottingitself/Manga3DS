// Test production Canvas struct, extracted verbatim by the test script.
// Hardware API is deliberately simulated, including a real two-byte allocation.
#include "visual/framebuffer_guard.h"
#include "visual/pixmap.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
using std::max; using std::min; using std::string;
namespace visual = m3::visual;
using u8=std::uint8_t; using u16=std::uint16_t;
enum gfxScreen_t {GFX_TOP=0,GFX_BOTTOM=1};
enum gfx3dSide_t {GFX_LEFT=0,GFX_RIGHT=1};
enum GSPGPU_FramebufferFormat {GSP_BGR8_OES=1, GSP_RGB565_OES=2};
struct FakeScreen {
  std::vector<u8> data;
  u16 stride=240,columns=320;
  GSPGPU_FramebufferFormat format=GSP_RGB565_OES;
  bool nullBuffer=false;
  int gets=0;
  void reset(int n,u16 sw,u16 sh,GSPGPU_FramebufferFormat fmt) {
    data.assign(n+128,0x5a);stride=sw;columns=sh;format=fmt;nullBuffer=false;gets=0;
  }
  u8 *ptr(){return data.data()+64;}
  void untouched()const{for(auto v:data)assert(v==0x5a);}
  void canaries()const{for(int i=0;i<64;i++){assert(data[i]==0x5a);assert(data[data.size()-1-i]==0x5a);}}
};
static FakeScreen screens[2];static bool wide=false;
static GSPGPU_FramebufferFormat gfxGetScreenFormat(gfxScreen_t s){return screens[s].format;}
static bool gfxIsWide(){return wide;}
static u8 *gfxGetFramebuffer(gfxScreen_t s,gfx3dSide_t,u16*w,u16*h){
  auto& v=screens[s];++v.gets;if(w)*w=v.stride;if(h)*h=v.columns;
  return v.nullBuffer?nullptr:v.ptr();
}
namespace ink {
struct Font {int height,stride;const u8* alpha;const int* advance;};
static const u8 alpha[4]={255,128,255,255};
static const int advance[1]={2};
static const Font small={2,2,alpha,advance};
static const Font large=small;
static int glyphIndex(unsigned){return 0;}
}
#include "canvas-under-test.inc"

static void exercise(Canvas &c){
  c.rect(0,0,320,240,0x911928);c.pixel(319,0,white);
  c.label(3,10,"TEST");c.type(-1,238,"TEST",white,ink::small);
  c.mark(200,20,20); c.rect(INT_MAX,INT_MAX,INT_MAX,INT_MAX,white);
  auto *d=c.column(319,239,240);
  if(d){d[0]=0x82;d[3*240-1]=0x91;}
}
int main(){
  // Startup order: top 24-bit BGR8, console owns RGB565 bottom.
  screens[GFX_TOP].reset(240*400*3,240,400,GSP_BGR8_OES);
  screens[GFX_BOTTOM].reset(240*320*2,240,320,GSP_RGB565_OES);
  Canvas bootTop(GFX_TOP),blockedBottom(GFX_BOTTOM);
  assert(bootTop.ready()&&bootTop.w==400&&!blockedBottom.ready());
  assert(screens[GFX_BOTTOM].gets==0); // don't even acquire a console pointer
  exercise(blockedBottom);screens[GFX_BOTTOM].untouched();
  exercise(bootTop);screens[GFX_TOP].canaries();
  // StartupInitScreens returns the bottom to ordinary BGR8; a new view works.
  screens[GFX_BOTTOM].reset(240*320*3,240,320,GSP_BGR8_OES);
  Canvas appBottom(GFX_BOTTOM);assert(appBottom.ready()&&appBottom.w==320);
  exercise(appBottom);screens[GFX_BOTTOM].canaries();
  // Wide reader must not be interpreted as a standard menu framebuffer.
  screens[GFX_TOP].reset(240*800*3,240,800,GSP_BGR8_OES);wide=true;
  Canvas blockedWide(GFX_TOP);assert(!blockedWide.ready());exercise(blockedWide);
  assert(screens[GFX_TOP].gets==0);screens[GFX_TOP].untouched();
  wide=false;Canvas blockedUnexpectedWidth(GFX_TOP);assert(!blockedUnexpectedWidth.ready());
  exercise(blockedUnexpectedWidth);screens[GFX_TOP].untouched();
  // Malformed stride or null on valid dimensions fail closed.
  screens[GFX_BOTTOM].reset(240*320*3,320,240,GSP_BGR8_OES);
  Canvas blockedTranspose(GFX_BOTTOM);assert(!blockedTranspose.ready());exercise(blockedTranspose);screens[GFX_BOTTOM].untouched();
  screens[GFX_BOTTOM].reset(240*320*3,240,320,GSP_BGR8_OES);screens[GFX_BOTTOM].nullBuffer=true;
  Canvas blockedNull(GFX_BOTTOM);assert(!blockedNull.ready());exercise(blockedNull);screens[GFX_BOTTOM].untouched();
  // One ordinary complete top rectangle writes the exact framebuffer edges.
  screens[GFX_TOP].reset(240*400*3,240,400,GSP_BGR8_OES);
  Canvas standard(GFX_TOP);assert(standard.ready());standard.rect(0,0,400,240,0x123456);
  auto &buf=screens[GFX_TOP];buf.canaries();assert(buf.ptr()[0]==0x56&&buf.ptr()[240*400*3-1]==0x12);
  std::puts("PASS: integrated Canvas rejects boot console before acquisition, wide/stride/null, standard BGR8 draw/clip/text/mark/column guard");
}
