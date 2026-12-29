#include "shared/multidownload_utils.h"
#include <cstdio>
#include <chrono>
using multidownload::Selection;
// Discourage inlining/loop hoisting to model independent UI draw calls.
__attribute__((noinline)) int selection_count(const Selection &s){asm volatile("" ::: "memory");return s.Count();}
int main(){
 Selection s;s.Reset(2000);for(int i=0;i<2000;i+=2)s.Select(i);
 int sum=0;auto a=std::chrono::steady_clock::now();
 for(int i=0;i<240000;++i){if(i%60==0)s.Toggle(i%2000);sum+=selection_count(s);}
 auto m=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();
 printf("count_ms=%.3f checksum=%d\n",m,sum);
}
