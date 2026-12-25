#include "visual/framebuffer_guard.h"
#include <cassert>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <vector>
using nocturne_fb::View;

static const std::uint8_t Canary=0x5a;
struct Buffer {
  std::vector<std::uint8_t> bytes;
  std::size_t size;
  Buffer(std::size_t n) : bytes(n+2*64,Canary), size(n) {}
  std::uint8_t *data() { return bytes.data()+64; }
  void untouched() const { for (auto v:bytes) assert(v==Canary); }
  void canaries() const { for (std::size_t i=0;i<64;i++) {
    assert(bytes[i]==Canary); assert(bytes[64+size+i]==Canary);
  }}
};

// Emulate Canvas's guarded direct writers; the exact shared View used by
// production is under test, not an unrelated fake rendering implementation.
static void tryPaint(View v,int x,int y,int w,int h) {
  auto b=v.clip(x,y,w,h);
  if(b.empty())return;
  for(int col=b.x0;col<b.x1;col++) {
    auto *p=v.column(col,b.y1-1,b.y1-b.y0);
    assert(p);
    for(int row=b.y1-1;row>=b.y0;--row,p+=3) { p[0]=0x19;p[1]=0x28;p[2]=0x91; }
  }
}
static void tryDirect(View v) {
  auto *p=v.pixel(0,0); if(p)p[0]=1;
  p=v.column(319,239,240); if(p)for(int i=0;i<240*3;i++)p[i]=3;
}
static void blocked(View v,Buffer& buf) {
  assert(!v.ready() && v.width()==0);
  assert(!v.pixel(0,0)); assert(!v.column(0,239,240));
  tryPaint(v,0,0,400,240); tryDirect(v);buf.untouched();
}
int main() {
  // Bottom boot console. It holds a 2-byte buffer; even the first attempted
  // draw must be rejected, independently of exact dimensions.
  Buffer console(240u*320*2);
  blocked(View::Acquire(console.data(),false,240,320,320),console);
  // RGB565 top, other pixel format, geometry wrong/transposed, null, wide,
  // logical width mismatch and dimensions zero all fail closed.
  Buffer top16(240u*400*2);blocked(View::Acquire(top16.data(),false,240,400,400),top16);
  Buffer bottom24(240u*320*3);
  blocked(View::Acquire(bottom24.data(),true,320,240,320),bottom24);
  blocked(View::Acquire(bottom24.data(),true,240,319,320),bottom24);
  blocked(View::Acquire(bottom24.data(),true,240,320,400),bottom24);
  blocked(View::Acquire(bottom24.data(),true,0,320,320),bottom24);
  blocked(View::Acquire(nullptr,true,240,320,320),bottom24);
  blocked(View::Acquire(bottom24.data(),true,240,320,321),bottom24);
  Buffer wide(240u*800*3);
  blocked(View::Acquire(wide.data(),true,240,800,400),wide);
  blocked(View::Acquire(wide.data(),true,240,400,400,true),wide);
  // Ordinary standard BGR8 left/top and bottom views cover byte ranges.
  Buffer top(240u*400*3);
  auto t=View::Acquire(top.data(),true,240,400,400);assert(t.ready()&&t.width()==400);
  assert(t.pixel(0,239)==top.data());assert(t.pixel(0,0)==top.data()+717);
  assert(t.pixel(399,0)==top.data()+top.size-3);
  assert(!t.pixel(-1,0)&&!t.pixel(400,0)&&!t.pixel(0,-1)&&!t.pixel(0,240));
  assert(!t.column(0,0,2)&&!t.column(0,239,241)&&!t.column(0,239,0));
  assert(t.column(399,239,240)==top.data()+399*240*3);
  tryPaint(t,0,0,400,240);top.canaries();
  assert(top.data()[0]==0x19&&top.data()[1]==0x28&&top.data()[2]==0x91);
  assert(top.data()[top.size-1]==0x91);
  auto b=View::Acquire(bottom24.data(),true,240,320,320);assert(b.ready()&&b.width()==320);
  tryPaint(b,-8,-8,350,260);bottom24.canaries();
  assert(bottom24.data()[0]==0x19&&bottom24.data()[bottom24.size-1]==0x91);
  tryPaint(b,INT_MAX,INT_MAX,INT_MAX,INT_MAX); // no signed overflow
  tryPaint(b,INT_MIN,INT_MIN,INT_MAX,INT_MAX); // wholly offscreen
  tryPaint(b,-40,-20,INT_MAX,INT_MAX);bottom24.canaries();
  tryPaint(b,100,100,0,30);tryPaint(b,100,100,30,-1);bottom24.canaries();
  // Borrowed views must reacquire each frame. A second backbuffer or format
  // mismatch cannot use the first view's pointer when callers reconstruct.
  Buffer next(240u*320*3);auto fresh=View::Acquire(next.data(),true,240,320,320);
  assert(fresh.pixel(0,239)==next.data());assert(fresh.pixel(0,239)!=b.pixel(0,239));
  tryPaint(fresh,1,1,3,3);next.canaries();
  std::puts("PASS: RGB565, wide/format/dimension/null, BGR8 exact bounds, clip overflow, backbuffer reacquire; canaries intact");
}
