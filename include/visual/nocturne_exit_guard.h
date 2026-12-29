#pragma once
#include <cstdint>
namespace nocturne_exit {
// A release-to-menu transition must never treat an already held START as
// an intentional exit. Wrap-safe unsigned time and no blocking wait.
// A fresh press after a short quiet window only opens confirmation.
class Guard {
  bool returning_=false, released_=true;
  uint32_t started_=0;
public:
  void BeginReturn(uint32_t now){returning_=true;released_=false;started_=now;}
  bool Accept(uint32_t now,bool held,bool down){
    if(!returning_)return down;
    if(!held)released_=true;
    if(!released_||now-started_<180u)return false;
    returning_=false;
    return down;
  }
};
}
