#pragma once
#include "shared/orientation_utils.h"
namespace manga_reader {
// Main thread only. Workers receive a snapshot when submitted.
struct Options {
  unsigned char orientation = orientation_utils::ORIENT_TURNED_LEFT;
  // R09-BOOKVIEW: experimental dual-screen pair mode. Only the CBZ viewer
  // consumes it; other formats keep their existing layout.
  bool book_view=false;
  // R09-FINAL: one page extended across both screens (landscape CBZ only).
  bool dual_screen=false;
  bool immersive=false; // Hide only the CBZ clock/page HUD, not the preview or controls.
  bool workScoped=false,savedLandscape=false;int savedMode=0,workZoom=-1,workDirection=-1;bool mangaRtl=true;
  bool rtl()const{return workDirection<0?mangaRtl:workDirection==1;}

  bool gpuAuto=true,gpuFault=false,streamQueued=false;
  unsigned long long panStart=0,lastPan=0;
  bool panGpu=false;
  unsigned long long quietUntil=0;
  // R09C-BOOKVIEW: Manga3DS Settings asks the Browser loop to open the
  // existing custom controls submenu. The loop consumes it before treating
  // an empty menu target as an exit request.
  bool request_controls=false;
  bool postpone(unsigned long long now)const{return now<quietUntil && quietUntil-now<=150;}
  bool streamGpu()const{return known() && gpuAuto && !gpuFault && profile!=1;}
  unsigned textureBudget()const{return (modern()?4u:2u)*1024u*1024u;}
  void (*saveMark)()=nullptr;
  bool wide=false, capable=false;
  unsigned long long returning=0;
  void (*afterPaint)()=nullptr;
  void finishReturn(){
    auto callback=afterPaint;
    afterPaint=nullptr;
    auto mark=saveMark;saveMark=nullptr;
    if(callback)callback();
    if(mark)mark();
    quietUntil=0;lastPan=panStart=0;streamQueued=false;
    returning=0;
  }
  int last_output=0, model=255, profile=0, sharp=1;
  bool known() const { return model>=0 && model<=5; }
  bool modern() const { return model==2 || model==4 || model==5; }
  const char *name() const {
    static const char *names[]={"3DS","3DS XL","New 3DS","2DS","New 3DS XL","New 2DS XL"};
    return known()?names[model]:"?";
  }
  // 0 auto, 1 economical, 2 supersampled 400, 3 wide
  void resolve() {
    if(profile<0 || profile>3 || (profile==3&&!capable))profile=0;
    wide=capable && (profile==3 || (profile==0 && modern()));
  }
  int floorIndex(bool active) const {
    if(active) return modern()?4:3;
    if(profile==1 || !known())return 2;
    return modern() && profile==2 ? 4 : 3;
  }
  int strength() const {return profile==1 || !known()?0:sharp;}
  void rotate(){
    using namespace orientation_utils;
    orientation=IsLandscape(orientation)?ORIENT_TURNED_LEFT:ORIENT_LANDSCAPE;
  }
};
inline Options &options(){static Options state;return state;}
}
