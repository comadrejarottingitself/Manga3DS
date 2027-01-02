#include <cassert>
#include <cstdio>
#include <cstddef>
constexpr size_t kMaxLocalPages=8192;
#include "under-test.inc"
int main(){
 const char*bad[]={nullptr,""," ","abc","1x","--1","+","-1","8192","4294967296","4294967297","9223372036854775808","99999999999999999999999999999999999999999999999999999999","0x20","12 3","1.5"};
 for(auto s:bad)assert(ComicInfoImageIndex(s)==-1);
 assert(ComicInfoImageIndex("0")==0&&ComicInfoImageIndex("8191")==8191&&ComicInfoImageIndex("  +003 \t")==3&&ComicInfoImageIndex("000000000000000000000000001")==1);
 for(int i=0;i<8192;i++){char b[20];snprintf(b,sizeof(b),"%d",i);assert(ComicInfoImageIndex(b)==i);}
 puts("PASS all 8192 valid ComicInfo indexes and 16 rejected malformed indexes");
}
