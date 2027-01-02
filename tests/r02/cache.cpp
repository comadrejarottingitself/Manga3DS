#include "formats/cbz/cbz_state.h"
#include "formats/common/pdf_view_utils.h"
#include "formats/common/format_limits.h"
#include "formats/common/fixed_layout_preview_constants.h"
#include "shared/fixed_layout_perf.h"
#include "manga_online.h"
#include "manga_audit19.h"
#include <cassert>
#include <cstdio>
#include "mupdf/fitz/context.h"
static void NoLock(void*,int){}
fz_locks_context g_mupdf_locks_ctx={nullptr,NoLock,NoLock};
void InitMuPdfLocks(){}
namespace manga_online {
bool IsVirtual(const std::string&p){return p.compare(0,14,"manga-online:/")==0;}
bool Index(const std::string&p,std::vector<CbzPageEntry>*,bool*memoryFailure){if(memoryFailure)*memoryFailure=p=="manga-online:/memory";return false;}
bool Read(const CbzPageEntry&,std::vector<unsigned char>*,size_t,const std::atomic<bool>*,Connection*){return false;}
bool ReadShared(const CbzPageEntry &entry,SharedBytes *out,size_t cap,const std::atomic<bool> *cancel,Connection *c){
 if(!out)return false;out->reset();std::vector<unsigned char> data;
 if(!Read(entry,&data,cap,cancel,c))return false;
 *out=std::make_shared<const std::vector<unsigned char>>(std::move(data));return true;
}

}
#include "slot.inc"
int main(){
 // The actual CBZ archive adapter must distinguish a virtual index memory
 // failure from malformed content; its diagnostic is consumed by parser.
 {
  CbzArchiveReader reader;std::vector<CbzPageEntry> rows;
  assert(!reader.Index("manga-online:/memory",&rows)&&rows.empty());
  fprintf(stderr,"virtual_low_heap_error=%s\n",GetLastCbzArchiveError());
  assert(reader.IndexMemoryFailure()&&std::string(GetLastCbzArchiveError()).find("memory")!=std::string::npos);
  assert(!reader.Index("manga-online:/invalid",&rows)&&rows.empty());
  assert(!reader.IndexMemoryFailure()&&std::string(GetLastCbzArchiveError()).find("invalid")!=std::string::npos);
  assert(reader.Index("tests/r02/Detalle.cbz",&rows)&&rows.size()==3&&!reader.IndexMemoryFailure()&&!GetLastCbzArchiveError()[0]);
  puts("PASS virtual low-memory/invalid diagnostics and successful local retry");
 }
 const std::string file="tests/r02/Detalle.cbz";
 std::vector<CbzPageEntry> entries;
 assert(IndexCbzArchiveEntries(file,&entries)&&entries.size()==3);
 for(int model:{0,1,2,3,4,5,255}){
  Book::CbzState::CbzWorker job;
  manga_reader::Options opt;
  opt.model=model;opt.capable=model!=3 && model!=255;opt.resolve();
  bool wide=opt.wide;
  assert(wide==(model==2 || model==4 || model==5));
  job.job_wide=wide;job.sample_floor=opt.floorIndex(wide);job.sharp=opt.strength();
  for(int page:{0,1,2,1,0}){
   Book::CbzState::AdjacentSlot slot;
   assert(BuildCbzSlotFromPage(file,entries[page],page,2,6,240,400,240,320,&slot,nullptr,nullptr,job));
   const auto &b=slot.interactive;
   printf("wide=%d page=%d cache=%dx%d zoom=%d\n",wide,page,b.bitmap_width,b.bitmap_height,b.zoom_index);
   assert(b.zoom_index==2 && slot.zoom_index==2 && b.page==page);
   assert(b.bitmap_width==(page==1?184:wide?540:model==255?240:360));
   assert(b.bitmap_height==(page==1?260:wide?900:model==255?400:600));
   assert(b.pixels.size()==size_t(b.bitmap_width*b.bitmap_height));
  }
 }
}
