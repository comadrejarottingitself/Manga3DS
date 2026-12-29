#include "visual/nocturne_exit_guard.h"
#include <cassert>
#include <cstdio>
int main(){
 using nocturne_exit::Guard;Guard g;
 assert(g.Accept(100,true,true));
 g.BeginReturn(200);
 assert(!g.Accept(200,true,true));
 assert(!g.Accept(210,true,false));
 assert(!g.Accept(225,false,false));
 assert(!g.Accept(250,true,true));
 assert(!g.Accept(300,false,false));
 assert(g.Accept(390,true,true));
 assert(!g.Accept(400,true,false));
 assert(g.Accept(425,true,true));
 g.BeginReturn(0xfffffff0u);
 assert(!g.Accept(0xfffffff1u,true,true));
 assert(!g.Accept(10,false,false));
 assert(g.Accept(200,true,true));
 g.BeginReturn(500);
 assert(!g.Accept(800,true,true)); // still held; no release observed
 assert(!g.Accept(810,false,false));
 assert(g.Accept(820,true,true));
 puts("PASS exit guard: held input, double tap, new deliberate edge, timer wrap");
}
