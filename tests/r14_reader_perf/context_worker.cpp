#include "../../source/formats/cbz/cbz_worker.cpp"
#include <cassert>
#include <atomic>
#include <thread>
#include <chrono>
CbzArchiveReader::CbzArchiveReader():archive_(nullptr){}
CbzArchiveReader::~CbzArchiveReader(){}
bool CbzArchiveReader::Read(const std::string &,const CbzPageEntry &,std::vector<unsigned char> *out,size_t){
 out->assign(32,42);return true;
}
bool ReadCbzArchiveEntryBytes(const std::string &,const CbzPageEntry &,std::vector<unsigned char> *out,size_t){
 out->assign(32,42);return true;
}
namespace battery_utils {bool ReadBatteryState(u8 *,bool *,bool *){return false;}}
fixed_layout_gpu::TextureCache::~TextureCache(){}
namespace manga_online {
Connection::~Connection(){}
bool IsVirtual(const std::string &str){return str.compare(0,14,"manga-online:/")==0;}
bool Read(const CbzPageEntry &,std::vector<unsigned char> *out,size_t,const std::atomic<bool> *cancel,Connection *){
 if(cancel&&cancel->load())return false;
 out->assign(32,42);return true;
}
bool ReadShared(const CbzPageEntry &entry,SharedBytes *out,size_t cap,const std::atomic<bool> *cancel,Connection *c){
 if(!out)return false;out->reset();std::vector<unsigned char> data;
 if(!Read(entry,&data,cap,cancel,c))return false;
 *out=std::make_shared<const std::vector<unsigned char>>(std::move(data));return true;
}

bool CachedPage(const CbzPageEntry &){return false;}
}
struct fz_context {int id;};
std::atomic<int> created{0},destroyed{0},decodes{0},ephemeral{0};
bool DecodeCbzPageImageWithContext(const std::vector<unsigned char> &, int z,int,int,CbzDecodedPage *out,
                                   fz_context **context,const raster_image::Rgb8Sink*,bool) {
  ++decodes;
  if(!*context)*context=new fz_context{++created};
  // Exercise several fallback zooms in each real worker job.
  if(z>1)return false;
  out->original_width=60;out->original_height=90;
  out->source_bitmap.width=60;out->source_bitmap.height=90;
  out->source_bitmap.pixels.assign(60*90,0x8421);
  return true;
}
void ResetCbzDecodeContext(fz_context **p){if(*p){delete *p;*p=nullptr;++destroyed;}}
bool DecodeCbzPageImage(const std::vector<unsigned char> &bytes,int z,int w,int h,CbzDecodedPage *out,bool online){
 ++ephemeral;fz_context *p=nullptr;
 bool ok=DecodeCbzPageImageWithContext(bytes,z,w,h,out,&p,nullptr,online);
 ResetCbzDecodeContext(&p);return ok;
}
bool ScaleCbzBitmap(const CbzBitmap&,int w,int h,bool,CbzBitmap *out){
 out->width=w;out->height=h;out->pixels.assign(w*h,0x8421);return true;
}
int main(){
 // Old 3DS and unsupported/idle worker paths must never allocate a new context.
 {
  Book::CbzState old;
  old.archive_path="manga-online:/fixture.cbz";old.is_new_3ds=false;
  InitCbzWorker(&old);assert(!old.worker&&created==0);
  ShutdownCbzWorker(&old);assert(created==0);
 }
 {
  Book::CbzState idle;
  idle.archive_path="manga-online:/fixture.cbz";idle.is_new_3ds=true;
  InitCbzWorker(&idle);assert(idle.worker&&created==0);
  ShutdownCbzWorker(&idle);assert(created==0&&destroyed==0);
 }
 Book::CbzState s;
 s.archive_path="manga-online:/fixture.cbz";s.is_new_3ds=true;
 InitCbzWorker(&s);auto *w=s.worker;assert(w&&w->thread_handle);
 for(int i=0;i<20;++i){
  w->job_page_index=i;w->job_zoom_index=3;w->job_max_zoom=6;
  w->job_tw=240;w->job_th=400;w->job_bw=240;w->job_bh=320;
  w->job_archive_path=s.archive_path;
  w->job_entry.path="https://example.invalid/page";w->sample_floor=3;
  LightEvent_Clear(&w->done_event);
  __atomic_store_n(&w->job_pending,true,__ATOMIC_RELEASE);
  LightEvent_Signal(&w->submit_event);
  for(int n=0;n<2000&&__atomic_load_n(&w->job_pending,__ATOMIC_ACQUIRE);++n)
   std::this_thread::sleep_for(std::chrono::milliseconds(1));
  assert(!__atomic_load_n(&w->job_pending,__ATOMIC_ACQUIRE));
  assert(w->job_result&&w->result_slot.page==i);
 }
 assert(decodes==60);
 assert(created==1&&destroyed==0&&ephemeral==0);
 ShutdownCbzWorker(&s);
 assert(created==1&&destroyed==1&&s.worker==nullptr);
 printf("PASS real worker loop: %d attempts, %d context creation, %d destruction, no temporary contexts\n",(int)decodes,(int)created,(int)destroyed);
}
