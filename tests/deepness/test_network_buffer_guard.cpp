#include "shared/network_buffer_guard.h"
#include <cassert>
#include <iostream>
using network_buffer_guard::FitsGrowth;
int main(){
 const size_t m=1024u*1024u, cap=8*m;
 assert(FitsGrowth(2*m,2*m,0,false,cap)); // no allocation
 assert(!FitsGrowth(2*m,2*m+1,7*m,false,cap)); // old allocation not freed
 assert(FitsGrowth(2*m,2*m+1,8*m,false,cap));
 assert(!FitsGrowth(6*m,7*m,11*m,false,cap)); // bounded vector alloc 8 MiB + 4
 assert(FitsGrowth(6*m,7*m,12*m,false,cap));
 assert(!FitsGrowth(6*m,7*m,16*m,true,cap)); // string 12 MiB + terminator + spare
 assert(FitsGrowth(6*m,7*m,16*m+1,true,cap));
 assert(!FitsGrowth(0,cap+1,100*m,false,cap));
 assert(!FitsGrowth(SIZE_MAX/2+1,SIZE_MAX,SIZE_MAX,false,SIZE_MAX));
 std::cout<<"PASS bounded receive growth with spare heap and overflow checks\n";
}
