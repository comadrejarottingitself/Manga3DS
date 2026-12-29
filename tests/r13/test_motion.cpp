#include <cassert>
#include <cstdint>
#include <cstdio>
static uint32_t fakeNow=100;
static uint32_t osGetTime(){return fakeNow;}
#include "motion-under-test.inc"
int main(){
 nvMotionMode=0;nvMotionModern=false;assert(nvMotion()==2&&v4Duration(V4Fx::Focus)==102);
 nvMotionModern=true;assert(nvMotion()==1&&v4Duration(V4Fx::Focus)==170);
 nvMotionMode=1;nvMotionModern=false;assert(v4Duration(V4Fx::Focus)==170);
 V4Animation a;a.start(V4Fx::Focus,100);assert(a.frame(100));assert(!a.frame(124));assert(a.frame(125));assert(a.frame(270)&&a.fx==V4Fx::None);
 nvMotionMode=2;a.start(V4Fx::Focus,300);assert(a.frame(300));assert(!a.frame(349));assert(a.frame(350));assert(a.frame(402)&&a.fx==V4Fx::None);
 nvMotionMode=3;a.start(V4Fx::Error,400);assert(a.fx==V4Fx::Error&&a.phase(400)==256);assert(a.frame(400)&&a.fx==V4Fx::None);assert(!a.frame(500));
 nvMotionMode=1;fakeNow=1000;nvKickBg();assert(nvBackgroundFrame());nvMotionMode=2;assert(!nvBackgroundFrame());
 puts("PASS Auto/Full/Reduced/Off: Old/New timing, one final repaint, no blocking, error semantics intact");
}
