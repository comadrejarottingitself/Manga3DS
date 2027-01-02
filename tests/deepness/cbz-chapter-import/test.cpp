#include "formats/cbz/cbz_chapter_import.h"
#include "formats/cbz/cbz_archive.h"
#include "book/book.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include <cassert>
using namespace std;
static vector<CbzComicInfoBookmark> input(){
 vector<CbzComicInfoBookmark>b;
 for(int i=0;i<4096;i++){
  b.emplace_back();auto&x=b.back();x.image_index=i%7==0?-1:(i%13==0?9000:i%8192);
  x.title=string(512,'a'+i%26);x.title[0]=(char)('0'+i%10);
 }
 return b;
}
static vector<ChapterEntry> baseline(const vector<CbzComicInfoBookmark>&b){
 vector<ChapterEntry>v;
 for(const auto&x:b)if(x.image_index>=0&&x.image_index<8192){
  ChapterEntry c;c.page=(u16)x.image_index;c.level=0;c.title=x.title;v.push_back(c);
 }
 return v;
}
static bool eq(const vector<ChapterEntry>&a,const vector<ChapterEntry>&b){
 if(a.size()!=b.size())return false;
 for(size_t i=0;i<a.size();i++)if(a[i].page!=b[i].page||a[i].level!=b[i].level||a[i].title!=b[i].title)return false;
 return true;
}
int main(){
 auto b=input();auto wanted=baseline(b);vector<ChapterEntry>out;
 std::vector<const char*>ptr;for(auto&x:b)if(x.image_index>=0&&x.image_index<8192)ptr.push_back(x.title.data());
 assert(cbz_chapter_import::Move(b,8192,out)&&b.empty()&&b.capacity()==0&&eq(out,wanted));
 for(size_t i=0;i<out.size();i++)assert(out[i].title.data()==ptr[i]);
 auto&budget=network_buffer_guard::TestAvailableBytes();b=input();vector<ChapterEntry>fresh;
 budget.store(network_buffer_guard::kSpareHeapBytes);assert(!cbz_chapter_import::Move(b,8192,fresh)&&b.empty()&&b.capacity()==0&&fresh.empty()&&fresh.capacity()==0);
 // With vector allocation already available, every existing string can
 // be moved without consuming even one byte from the spare reserve.
 b=input();assert(cbz_chapter_import::Move(b,8192,out)&&eq(out,wanted)&&b.capacity()==0);
 budget.store(UINT64_MAX);b=input();assert(cbz_chapter_import::Move(b,8192,fresh)&&eq(fresh,wanted));
 vector<CbzComicInfoBookmark>none;assert(cbz_chapter_import::Move(none,8192,fresh)&&fresh.empty());
 printf("PASS %zu exact chapter entries, title ownership moved, low-heap optional refusal and exact no-growth/retry\n",wanted.size());
}
