// Pure offline tutorial practice controller. No app data, filesystem, network
// or reader APIs. All sample state is ephemeral, leaving actual functions and
// persisted mappings untouched. No waits or polling inside this controller.
#pragma once
#include <stdint.h>
namespace nocturne_tour {
constexpr int LessonCount=8;
enum Lesson:int { Explore=0,Tabs,Search,ReadModes,Favorite,Download,Finish,Support };
enum Button:uint16_t { A=1u<<0,B=1u<<1,X=1u<<2,Y=1u<<3,L=1u<<4,R=1u<<5,Select=1u<<6,Start=1u<<7,Left=1u<<8,Right=1u<<9,Up=1u<<10,Down=1u<<11 };
enum Result:int { Stay=2,Advance=1,Skip=0,Back=-1,Exit=-2 };
enum Effect:uint8_t { None,Move,Tab,SearchOpen,ModeChange,StarOn,StarOff,Mark,Range,Single,Multi,Queue,Clear,Page };
struct Frame {uint16_t down=0,held=0;bool touch=false;int x=0,y=0;};
struct State {
 bool greeting=false,required=false,reveal=false,practiced=false,query=false,favorite=false,multi=false,queued=false,yPending=false;
 int lesson=0,stage=0,focus=0,anchor=-1;
 uint8_t marks=0;Effect effect=None;
 uint32_t pageAt=0,eventAt=0,yAt=0;
 State(bool g=false,int l=0,bool r=false):greeting(g),required(r),lesson(l<0?0:l>=LessonCount?LessonCount-1:l){}
 uint32_t age(uint32_t now)const{return now-pageAt;}
 bool animated(uint32_t now)const{return effect!=None&&now-eventAt<240u;}
 void pulse(Effect e,uint32_t now,bool success=true){effect=e;eventAt=now;practiced=success||practiced;}
 int count()const{int n=0;for(int i=0;i<3;i++)if(marks&(1u<<i))++n;return n;}
 void toggle(uint32_t now){marks^=uint8_t(1u<<focus);pulse(Mark,now);}
 void range(uint32_t now){if(anchor<0){anchor=focus;pulse(Range,now,false);return;}int a=anchor<focus?anchor:focus,b=anchor>focus?anchor:focus;for(int i=a;i<=b;i++)marks|=uint8_t(1u<<i);anchor=-1;pulse(Range,now);}
 void multiStart(uint32_t now){multi=true;queued=false;yPending=false;anchor=-1;marks=uint8_t(1u<<focus);pulse(Multi,now);}
 void single(uint32_t now){queued=true;yPending=false;pulse(Single,now);}
 void launchPractice(uint32_t now){if(count()){queued=true;multi=false;anchor=-1;yPending=false;pulse(Queue,now);}else pulse(Clear,now,false);}
};
inline int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
inline Result next(State&s,uint32_t now){
 if(!s.greeting)return Advance;
 // A reveals a partially presented panel immediately, then advances the scene.
 if(!s.reveal&&s.age(now)<480u){s.reveal=true;s.pulse(Page,now,false);return Stay;}
 if(s.stage==0){s.stage=1;s.pageAt=now;s.reveal=false;s.pulse(Page,now,false);return Stay;}
 return Advance;
}
inline Result previous(State&s,uint32_t now){
 if(s.greeting&&s.stage>0){s.stage=0;s.pageAt=now;s.reveal=true;s.pulse(Page,now,false);return Stay;}
 if(s.lesson==Download&&s.multi){s.multi=false;s.marks=0;s.anchor=-1;s.yPending=false;s.pulse(Clear,now,false);return Stay;}
 return Back;
}
inline Result update(State&s,const Frame&f,uint32_t now){
 const auto k=f.down;
 if(k&Start)return Exit;
 // Mandatory onboarding cannot be skipped; optional settings replay can.
 if(k&Select)return s.required?Stay:Skip;
 if(k&B)return previous(s,now);
 // Footer controls exactly match the locally drawn actions; touch Next always
 // works even while practicing A-to-mark in the multi-select lesson.
 if(f.touch&&f.y>=205){
  if(f.x<102)return previous(s,now);
  if(f.x>=218)return next(s,now);
  if(f.x>=106)return s.required?Stay:Skip;
  return Stay;
 }
 if(s.greeting){if(k&A)return next(s,now);return Stay;}
 if(s.lesson==Download){
  if(s.multi){
   if(k&R)return Advance;
   if(k&A){s.toggle(now);return Stay;}
   if(k&X){s.range(now);return Stay;}
   if(k&Y){s.launchPractice(now);return Stay;}
  }else if(k&A)return Advance;
  if(!s.multi&&k&Y){s.yPending=true;s.yAt=now;s.queued=false;return Stay;}
  if(s.yPending){
   if((f.held&Y)&&now-s.yAt>=400u){s.multiStart(now);return Stay;}
   if(!(f.held&Y)){s.single(now);return Stay;}
  }
 }else if(k&A)return Advance;
 if(s.lesson==Explore||(s.lesson==Search&&s.query)||s.lesson==ReadModes||s.lesson==Download){
  const int count=s.lesson==ReadModes?4:3;
  int delta=(k&Right?1:0)-(k&Left?1:0)+(k&Down?(s.lesson==ReadModes?2:1):0)-(k&Up?(s.lesson==ReadModes?2:1):0);
  if(delta){int prev=s.focus;s.focus=clamp(s.focus+delta,0,count-1);if(prev!=s.focus)s.pulse(s.lesson==ReadModes?ModeChange:Move,now);}
 }
 if(s.lesson==Tabs&&(k&(L|R))){s.focus=(s.focus+(k&R?1:4))%5;s.pulse(Tab,now);}
 if(s.lesson==Search&&(k&X)){s.query=true;s.focus=0;s.pulse(SearchOpen,now);}
 if(s.lesson==Favorite&&(k&X)){s.favorite=!s.favorite;s.pulse(s.favorite?StarOn:StarOff,now);}
 if(s.lesson==Finish&&(k&(Left|Right|Up|Down))){s.focus=(s.focus+((k&(Right|Down))?1:2))%3;s.pulse(Move,now);}
 // Local sample hit zones; no sample invokes the real application action.
 if(f.touch&&f.y>=45&&f.y<195){
  if(s.lesson==Explore&&f.y>=65&&f.y<171&&f.x>=20&&f.x<300){s.focus=clamp((f.x-20)/94,0,2);s.pulse(Move,now);}
  else if(s.lesson==Tabs&&f.y>=100&&f.y<160){s.focus=clamp(f.x/64,0,4);s.pulse(Tab,now);}
  else if(s.lesson==Search){if(f.y<100){s.query=true;s.focus=0;s.pulse(SearchOpen,now);}else if(s.query&&f.y<190){s.focus=clamp((f.y-105)/25,0,2);s.pulse(Move,now);}}
  else if(s.lesson==ReadModes&&f.y>=55&&f.y<170){s.focus=(f.y>=110?2:0)+(f.x>=160?1:0);s.pulse(ModeChange,now);}
  else if(s.lesson==Favorite){s.favorite=!s.favorite;s.pulse(s.favorite?StarOn:StarOff,now);}
  else if(s.lesson==Download){
   if(f.y>=65&&f.y<125&&f.x>=20&&f.x<300){s.focus=clamp((f.x-20)/94,0,2);if(s.multi)s.toggle(now);else s.pulse(Move,now);}
   else if(f.y>=130&&f.y<180){if(s.multi){if(f.x<106)s.range(now);else if(f.x<213){s.marks=7;s.anchor=-1;s.pulse(Mark,now);}else s.launchPractice(now);}else if(f.x<160)s.single(now);else s.multiStart(now);}
  }else if(s.lesson==Finish){s.focus=clamp((f.x-20)/94,0,2);s.pulse(Move,now);}
 }
 return Stay;
}
} // namespace nocturne_tour
