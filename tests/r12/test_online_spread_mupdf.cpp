#include "formats/cbz/cbz_decode.h"
#include "manga_policy.h"
#include "mupdf/fitz.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <cstring>
#include <cstddef>
#include <algorithm>
struct Meter { size_t live=0, peak=0, largest=0; };
struct alignas(max_align_t) Block { size_t n; };
void *Alloc(void *opaque,size_t n){
 auto &m=*static_cast<Meter*>(opaque); auto *b=static_cast<Block*>(std::malloc(sizeof(Block)+n));
 if(!b)return nullptr;b->n=n;m.live+=n;m.peak=std::max(m.peak,m.live);m.largest=std::max(m.largest,n);return b+1;
}
void Free(void *opaque,void *ptr){if(!ptr)return;auto *b=static_cast<Block*>(ptr)-1;auto &m=*static_cast<Meter*>(opaque);assert(m.live>=b->n);m.live-=b->n;std::free(b);}
void *Realloc(void *opaque,void *ptr,size_t n){if(!ptr)return Alloc(opaque,n);if(!n){Free(opaque,ptr);return nullptr;}auto *b=static_cast<Block*>(ptr)-1;void *p=Alloc(opaque,n);if(!p)return nullptr;std::memcpy(p,ptr,std::min(b->n,n));Free(opaque,ptr);return p;}
void NoLock(void*,int){}
fz_locks_context g_mupdf_locks_ctx={nullptr,NoLock,NoLock};
void InitMuPdfLocks(){}
std::vector<unsigned char> Load(const char *p){std::ifstream f(p,std::ios::binary);assert(f.good());return {std::istreambuf_iterator<char>(f),{}};}
void Decode(const char *name,std::vector<unsigned char> bytes,int w,int h,bool accept,bool normal=false){
 using namespace m3::policy;
 assert(ValidOnlinePageSource(bytes.data(),bytes.size(),w,h)==accept);
 Meter m;fz_alloc_context a={&m,Alloc,Realloc,Free};
 fz_context *ctx=fz_new_context(&a,&g_mupdf_locks_ctx,4u*1024u*1024u);assert(ctx);
 CbzDecodedPage page;
 bool ok=DecodeCbzPageImageWithContext(bytes,5,900,1200,&page,&ctx,nullptr,true);
 assert(ok==accept);
 const auto bitmap_bytes=page.source_bitmap.pixels.size()*sizeof(uint16_t);
 printf("%s %s source=%dx%d output=%dx%d MuPDF+JPEG peak=%zu largest=%zu RGB565=%zu compressed=%zu combined upper=%zu\n",name,ok?"PASS":"REJECT",page.original_width,page.original_height,page.source_bitmap.width,page.source_bitmap.height,m.peak,m.largest,bitmap_bytes,bytes.size(),m.peak+bitmap_bytes+bytes.size());
 if(ok){assert(page.original_width==w&&page.original_height==h);assert(bitmap_bytes>0);if(!normal){assert(page.source_bitmap.width==(w+3)/4&&page.source_bitmap.height==(h+3)/4);assert(m.peak+bitmap_bytes<5u*1024u*1024u);assert(m.largest<3u*1024u*1024u);}assert(page.source_bitmap.pixels.front()!=page.source_bitmap.pixels.back());}
 else {assert(page.source_bitmap.pixels.empty());assert(GetLastCbzDecodeError()[0]);}
 ResetCbzDecodeContext(&ctx);assert(m.live==0);
}
int main(int argc,char **argv){
 assert(argc==6);auto large=Load(argv[1]);auto color444=Load(argv[2]);auto progressive=Load(argv[3]);auto normal=Load(argv[4]);auto gray=Load(argv[5]);
 Decode("baseline 420",large,3040,2400,true);
 Decode("baseline 444",color444,3040,2400,true);
 Decode("progressive",progressive,3040,2400,false);
 Decode("normal",normal,600,800,true,true);
 Decode("baseline gray",gray,3040,2400,true);
 auto truncated=large;truncated.pop_back();Decode("truncated",truncated,3040,2400,false);
 auto malformed=large;malformed[4]=0xff;malformed[5]=0xff;assert(!m3::policy::ValidLargeJpegSpread(malformed.data(),malformed.size(),3040,2400));
 assert(!m3::policy::ValidLargeJpegSpread(large.data(),large.size(),4000,3000));
 assert(!m3::policy::ValidLargeJpegSpread(large.data(),large.size(),2400,3040));
 auto fake=large;fake[0]=0x89;assert(!m3::policy::ValidOnlinePageSource(fake.data(),fake.size(),3040,2400));
 puts("All spread admission, decoding, cleanup and bound cases passed");
}
