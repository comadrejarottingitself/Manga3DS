#include "formats/cbz/cbz_state.h"
#include "formats/common/pdf_view_utils.h"
#include "formats/common/format_limits.h"
#include "formats/common/fixed_layout_preview_constants.h"
#include "shared/fixed_layout_perf.h"
#include "manga_online.h"
#include "manga_audit19.h"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <algorithm>
#include <cstdlib>
#include <cstddef>
#include <cstring>
extern "C" {
#include "mupdf/fitz/context.h"
}
static void NoLock(void*,int){}
fz_locks_context g_mupdf_locks_ctx={nullptr,NoLock,NoLock};
void InitMuPdfLocks(){}
namespace manga_online {
bool IsVirtual(const std::string&){return false;}
bool Index(const std::string&,std::vector<CbzPageEntry>*,bool*memoryFailure){if(memoryFailure)*memoryFailure=false;return false;}
bool Read(const CbzPageEntry&,std::vector<unsigned char>*,size_t,const std::atomic<bool>*,Connection*){return false;}
bool ReadShared(const CbzPageEntry &entry,SharedBytes *out,size_t cap,const std::atomic<bool> *cancel,Connection *c){
 if(!out)return false;out->reset();std::vector<unsigned char> data;
 if(!Read(entry,&data,cap,cancel,c))return false;
 *out=std::make_shared<const std::vector<unsigned char>>(std::move(data));return true;
}

}
#include "slot.inc"

namespace {
struct Meter {size_t live=0,peak=0;};
struct alignas(std::max_align_t) Block {size_t n;};
void *count_alloc(void *user,size_t n){
 auto &m=*static_cast<Meter*>(user);
 if(n>SIZE_MAX-sizeof(Block))return nullptr;
 Block *p=static_cast<Block*>(malloc(sizeof(Block)+n));
 if(!p)return nullptr;p->n=n;m.live+=n;m.peak=std::max(m.peak,m.live);return p+1;
}
void count_free(void *user,void *v){
 if(!v)return;auto *p=static_cast<Block*>(v)-1;
 auto &m=*static_cast<Meter*>(user);assert(m.live>=p->n);m.live-=p->n;free(p);
}
void *count_realloc(void *user,void *v,size_t n){
 if(!v)return count_alloc(user,n);
 if(!n){count_free(user,v);return nullptr;}
 if(n>SIZE_MAX-sizeof(Block))return nullptr;
 auto *p=static_cast<Block*>(v)-1;size_t old=p->n;
 auto *q=static_cast<Block*>(realloc(p,sizeof(Block)+n));if(!q)return nullptr;
 auto &m=*static_cast<Meter*>(user);m.live-=old;m.live+=n;m.peak=std::max(m.peak,m.live);q->n=n;return q+1;
}
void measure_context(const std::string &file,const std::vector<CbzPageEntry> &entries){
 Meter m;fz_alloc_context alloc={&m,count_alloc,count_realloc,count_free};
 fz_context *ctx=fz_new_context(&alloc,&g_mupdf_locks_ctx,4u*1024u*1024u);
 assert(ctx);const size_t base=m.live;
 size_t minimum=SIZE_MAX,maximum=0;
 CbzArchiveReader reader;
 for(int i=0;i<60;++i){
  std::vector<unsigned char> data;
  assert(reader.Read(file,entries[i%3],&data,8u*1024u*1024u));
  CbzDecodedPage page;
  assert(DecodeCbzPageImageWithContext(data,4,240,400,&page,&ctx));
  if(i>=3){minimum=std::min(minimum,m.live);maximum=std::max(maximum,m.live);}
 }
 printf("MuPDF allocations: base=%zu bytes idle after warmup=%zu..%zu peak=%zu\n",base,minimum,maximum,m.peak);
 // Retained pages cannot accumulate within this set of independent entries.
 assert(maximum-minimum<=64u*1024u);
 ResetCbzDecodeContext(&ctx);assert(ctx==nullptr&&m.live==0);
 puts("PASS measured MuPDF context idle bound and zero allocator-owned bytes after reset");
}
}
int main(){
 const std::string file="tests/r02/Detalle.cbz";
 std::vector<CbzPageEntry> entries;
 assert(IndexCbzArchiveEntries(file,&entries)&&entries.size()==3);
 measure_context(file,entries);
 const int repeats=12;
 std::vector<double> p,q;
 for(int round=0;round<7;++round){
  auto run=[&](bool retained) {
   Book::CbzState::CbzWorker job;
   job.job_wide=true;job.sample_floor=4;job.sharp=1;
   fz_context *ctx=nullptr;CbzArchiveReader reader;
   std::vector<uint64_t> hashes;const auto start=std::chrono::steady_clock::now();
   for(int i=0;i<repeats;++i) {
    int page=i%3;Book::CbzState::AdjacentSlot slot;
    assert(BuildCbzSlotFromPage(file,entries[page],page,2,6,240,400,240,320,&slot,nullptr,nullptr,job,retained?&ctx:nullptr,retained?&reader:nullptr));
    const auto hash=[](const std::vector<u16>& pixels){uint64_t h=1469598103934665603ULL;for(auto v:pixels)h=(h^v)*1099511628211ULL;return h;};
    hashes.push_back(hash(slot.interactive.pixels));hashes.push_back(hash(slot.preview.pixels));
   }
   if(retained)assert(ctx);
   ResetCbzDecodeContext(&ctx);
   double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/repeats;
   return std::make_pair(elapsed,hashes);
  };
  if(round&1){auto b=run(true),a=run(false);assert(a.second==b.second);p.push_back(a.first);q.push_back(b.first);}
  else{auto a=run(false),b=run(true);assert(a.second==b.second);p.push_back(a.first);q.push_back(b.first);}
 }
 std::sort(p.begin(),p.end());std::sort(q.begin(),q.end());
 printf("Native cached context+archive baseline %.3f ms/page candidate %.3f ms/page ratio %.3f, repeated real CBZ pixel oracle PASS\n",p[3],q[3],p[3]/q[3]);
}
