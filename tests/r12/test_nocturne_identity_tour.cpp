#include "visual/nocturne_tour_input.h"
#include <cassert>
#include <cstdio>
using namespace nocturne_tour;
static Frame key(uint16_t k,uint16_t held=0){Frame f;f.down=k;f.held=held;return f;}
static Frame touch(int x,int y){Frame f;f.touch=true;f.x=x;f.y=y;return f;}
int main(){
 State g(true);assert(update(g,key(A),20)==Stay&&g.reveal&&g.stage==0);assert(update(g,key(A),30)==Stay&&g.stage==1);assert(update(g,key(A),31)==Stay&&g.reveal);assert(update(g,key(A),32)==Advance);assert(update(g,key(B),33)==Stay&&g.stage==0);assert(update(g,key(Select),40)==Skip);assert(update(g,touch(150,225),41)==Skip);
 State n(false,Explore);assert(update(n,key(Right),100)==Stay&&n.focus==1&&n.practiced);assert(update(n,touch(250,110),101)==Stay&&n.focus==2);assert(update(n,key(A),120)==Advance);
 State t(false,Tabs);update(t,key(L),10);assert(t.focus==4);update(t,key(R),20);assert(t.focus==0);update(t,touch(130,125),21);assert(t.focus==2);
 State q(false,Search);update(q,key(X),10);assert(q.query&&q.practiced);update(q,touch(50,165),20);assert(q.focus==2);
 State r(false,ReadModes);update(r,key(Down|Right),10);assert(r.focus==3);update(r,touch(20,70),20);assert(r.focus==0);
 State fav(false,Favorite);update(fav,key(X),10);assert(fav.favorite);update(fav,key(X),11);assert(!fav.favorite);
 State d(false,Download);assert(update(d,key(Y,Y),0)==Stay&&d.yPending);assert(update(d,key(0,Y),399)==Stay&&!d.multi);assert(update(d,key(0,Y),400)==Stay&&d.multi&&d.count()==1);update(d,key(Right),401);update(d,key(A),402);assert(d.count()==2);update(d,key(X),403);update(d,key(Right),404);update(d,key(X),405);assert(d.count()==3);assert(update(d,key(Y),406)==Stay&&d.queued&&!d.multi);assert(update(d,key(A),407)==Advance);
 State shortY(false,Download);update(shortY,key(Y,Y),100);update(shortY,key(0),200);assert(shortY.queued&&!shortY.multi);update(shortY,touch(240,150),201);assert(shortY.multi);assert(update(shortY,key(R),202)==Advance);assert(update(shortY,touch(282,220),203)==Advance);assert(update(shortY,key(B),204)==Stay&&!shortY.multi);
 for(int i=0;i<LessonCount;i++){State s(false,i);assert(update(s,key(Select),0)==Skip);assert(update(s,key(Start),0)==Exit);assert(update(s,key(B),0)==Back);assert(update(s,touch(250,225),0)==Advance);}
 // unsigned tick wrap and no forced lockout while activating a gesture
 State wrap(false,Download);update(wrap,key(Y,Y),0xffffff00u);update(wrap,key(0,Y),144u);assert(wrap.multi);assert(update(wrap,key(Select),145u)==Skip);
 printf("PASS: staged dialogue, all 8 optional lesson routes, D-pad/touch, L/R tabs, X search/favorite, mode previews, Y short/hold 400ms, multi mark/range/start, back/skip/next/exit and time-wrap\n");
}
