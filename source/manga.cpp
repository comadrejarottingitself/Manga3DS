#include "manga_audit19.h"
#include "manga_progress.h"
#include "manga_reader_options.h"
#include <atomic>
// Manga3DS 0.2.0-R08F-FINAL, AGPL-3.0-or-later. See LICENSES/MANGA-CLI.txt.
#include <3ds.h>
#include <map>
#include <ctime>
#include "stb_image.h"
#include <malloc.h>
#include <curl/curl.h>
#include <minizip/zip.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>
#include <vector>
#include <algorithm>
#include "shared/path_constants.h"
#include "shared/multidownload_utils.h"
#include "shared/sd_space_query.h"
#include "shared/fast_cbz_writer.h"
#include "shared/download_metrics.h"
#include "shared/download_pipeline.h"
#include "shared/download_queue_pool.h"
#include "manga_parse.h"
#include "manga_remanga.h"
#include "manga_mangalib.h"
#include "manga_translations.h"
#include "manga_image_probe.h"
#include "manga_online.h"
#include "manga_updater.h"
#include "manga_net_metrics.h"
#include "manga_persist_writer.h"
#include "formats/cbz/cbz_archive.h"
#include "formats/cbz/cbz_decode.h"
#include "manga_policy.h"
#include "manga_unified.h"
#include "manga_grouping.h"
#include "manga_chapters.h"
#include "manga_shared_progress.h"
#include "manga_search_unified.h"
#include "manga_migration.h"
#include "manga_sd_delete.h"
#include "manga_covers.h"
#include "manga_type.h"
#include "formats/common/pdf_view_utils.h"
#include "shared/battery_utils.h"
#include "app/app.h"
#include "shared/reading_mode_utils.h"
#include "visual/framebuffer_guard.h"
#include "visual/nocturne_reference_fonts.h"
#include "visual/nocturne_v4_engine.h"
#include "visual/icons.h"
#include "visual/tutorial.h"
#include "visual/animation.h"
#include "visual/nocturne_exit_guard.h"
#include "visual/nocturne_candidate_clipset_old.h"
#include "visual/nocturne_original_art.h"
#include "app/version.h"
namespace m3 {
using locale::Lang;
#include "manga_language.inc"
#include "manga_canvas.inc"
#include "manga_nocturne_common.inc"
#include "manga_nocturne_dialog.inc"
static Lang contentLanguage=Lang::En;
static bool languageReady=false,contentReady=false,localeReady=false;
bool stop=false,cancel=false;
// R10: touch cancel is enabled ONLY while the multi-download manager is on
// screen, so normal reading input is untouched.
bool downloadTouchCancel=false;
bool deviceNew3DS=false;
// Filled by manga_home.inc; declared early for shared progress keys.
map<string,string> unifiedAlternates;
bool isReliablePair(const string&,const string&);
int display_calls=0;
string err;
static bool nvRenderNoticeHero(const string&title);
static bool nvRenderTransferHero(const string&parent,int index,int total,int overall);
void display(string title,const List&items,int index,string tip,string detail="",int percent=-1){
 ++display_calls;
 Canvas top(GFX_TOP),bot(GFX_BOTTOM);
 if(detail.empty()&&!items.empty()&&index>=0&&index<(int)items.size())detail=items[index];
 title=tr(title);detail=tr(detail);tip=tr(tip);
 if(!nvRenderNoticeHero(title))nvDialogTop(top,title,detail,tip,percent,items.empty());
 nvDialogBottom(bot,title,items,index,detail,top.ready());
 gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
}
static nocturne_exit::Guard nvExitGuard;
static bool nvConfirmExit();
static bool nvExitPressed(u32 k){return nvExitGuard.Accept(nvNow(),(hidKeysHeld()&KEY_START)!=0,(k&KEY_START)!=0);}
int pick(string title,const List&items,int&pos,string tip="",string detail="",u32 extra=0,bool allowExit=true){
 if(items.empty())return -1;
 pos=min(max(0,pos),(int)items.size()-1);
 bool dirty=true;
 if(title=="Confirmar"||title==tr("Confirmar"))nvStart(V4Fx::Confirm);
 else if(v4anim.fx!=V4Fx::Favorite&&v4anim.fx!=V4Fx::Error&&v4anim.fx!=V4Fx::Complete)nvStart(V4Fx::Detail);
 while(aptMainLoop()){
  if(nvFrame())dirty=true;
  if(dirty)display(title,items,pos,tip,title=="Capitulos"?detail+"   /   "+items[pos]:detail);
  else gspWaitForVBlank();
  hidScanInput();u32 k=hidKeysDown(),r=hidKeysDownRepeat()|k;
  if(nvExitPressed(k)&&allowExit){if(nvConfirmExit()){stop=true;return -1;}dirty=true;continue;}
  if(k&KEY_B)return -1;
  if(k&KEY_A)return pos;
  if(k&extra)return -2;
  if(k&KEY_TOUCH){touchPosition t;hidTouchRead(&t);
   if(items.size()==1&&t.px>=110&&t.px<=210&&t.py>=161&&t.py<=185)return 0;
   if(items.size()>1&&t.py>=8&&t.py<208){int n=pos/8*8+(t.py-8)/25;if(n<(int)items.size()){pos=n;return n;}}}
  int prev=pos;
  pos+=((r&KEY_DOWN)?1:0)-((r&KEY_UP)?1:0)+((r&KEY_RIGHT)?8:0)-((r&KEY_LEFT)?8:0)+((r&KEY_R)?50:0)-((r&KEY_L)?50:0);
  pos=max(0,min(pos,(int)items.size()-1));dirty=pos!=prev;if(dirty)nvStart(V4Fx::Focus);
 }
 stop=true;return -1;
}
// Default selection is Cancel. START alone can never confirm exit.
static bool nvConfirmExit(){
 int choice=0;
 const int result=pick("Confirmar",{"Cancelar","Salir"},choice,"A  Elegir    B  Atras",tr("Salir de Manga3DS?"),0,false);
 return result==1;
}
void notice(string msg){if(!stop&&!cancel){
 if(msg.find("Error")!=string::npos||msg.find("error")!=string::npos||msg.find("No se pudo")!=string::npos)nvStart(V4Fx::Error);
 string heading=(msg=="Cola completada."||msg==tr("Cola completada."))?"Descarga completada":v4anim.fx==V4Fx::Error?"Error":v4anim.fx==V4Fx::Favorite?"Favoritos":"Manga3DS";
 int n=0;pick(heading,{"Volver"},n,"A / B  Volver",msg);}}
string keyinput(){
 SwkbdState kb;char s[96]={};
 swkbdInit(&kb,SWKBD_TYPE_NORMAL,2,70);swkbdSetHintText(&kb,tr("Buscar manga").c_str());
 swkbdSetValidation(&kb,SWKBD_NOTEMPTY_NOTBLANK,0,0);
 return swkbdInputText(&kb,s,sizeof s)==SWKBD_BUTTON_CONFIRM?s:"";
}
string path(string name){return paths::GetSdmcBase()+"/"+name;}
// Small session-only read-through cache. Only menu-owned keys, never page data.
static map<string,List> memo04;
static void memoPut04(const string &key,const List &v){
 if(!(starts(key,"page")||starts(key,"resume")||key=="source"||key=="saved"||key=="history"))return;
 memo04.erase(key);
 size_t charge=key.size()+64;
 for(auto &s:v)charge+=s.size()+48;
 if(charge>4096)return;
 if(memo04.size()>=48)memo04.erase(memo04.begin());
 memo04[key]=v;
}
static string pendingKey05;
static List pendingMark05;
static string pageIndexPersisted05;
static bool savePageIndex05Pure05(const string&,const string&,const List&,bool&);
static bool samePageIndexOnDisk05(const string&,const string&,const List&);
static void persistPollMain();
static void persistDrainReturnMain();
static void persistDrainAllMain(bool discardIndex);
static void persistShutdownMain();
static void persistEnqueueIndex15(const string&,const string&,const string&,const List&);
static bool fileExists(const string&f){FILE*h=fopen(f.c_str(),"rb");if(!h)return false;fclose(h);return true;}
static bool readAllText(const string&file,string&out){
 out.clear();FILE*f=fopen(file.c_str(),"rb");if(!f)return false;
 char buf[2048];size_t r;while((r=fread(buf,1,sizeof buf,f))>0)out.append(buf,r);
 const bool ok=!ferror(f);fclose(f);return ok;
}
// Compare a small expected record without allocating from untrusted SD
// file length. EOF and successful close are required to skip a rewrite.
static bool fileMatchesText(const string&file,const string&text){
 FILE*f=fopen(file.c_str(),"rb");if(!f)return false;
 char buf[512];size_t at=0;bool same=true;
 while(at<text.size()){
  const size_t want=min(sizeof buf,text.size()-at);
  const size_t n=fread(buf,1,want,f);
  if(n!=want||text.compare(at,n,buf,n)!=0){same=false;break;}
  at+=n;
 }
 if(same&&(fgetc(f)!=EOF||ferror(f)))same=false;
 if(fclose(f)!=0)same=false;
 return same;
}
// Flush + fsync (3DS devoptab) + close result. A close error is a failure.
static bool writeSyncedText(const string&file,const string&text){
 FILE*f=fopen(file.c_str(),"wb");if(!f)return false;
 bool ok=fwrite(text.data(),1,text.size(),f)==text.size();
 if(fflush(f)!=0)ok=false;
#if defined(__3DS__)
 if(ok&&fsync(fileno(f))!=0)ok=false;
#endif
 if(fclose(f)!=0)ok=false;
 if(!ok)remove(file.c_str());
 return ok;
}
// R08E3 durable replace: write temp, verify size, keep the previous valid copy
// as .old (written completely before the primary is touched), then rename.
// Never deletes the only valid copy; a failed step returns false.
static bool atomicReplace(const string&file,const string&text){
 const string tmp=file+".new",old=file+".old";
 if(!writeSyncedText(tmp,text)){remove(tmp.c_str());return false;}
 struct stat st;
 if(stat(tmp.c_str(),&st)!=0||(unsigned long long)st.st_size!=(unsigned long long)text.size()){
  remove(tmp.c_str());return false;
 }
 string prev;bool have=false;
 if(readAllText(file,prev)&&!prev.empty()){
  const string otmp=old+".new";
  if(!writeSyncedText(otmp,prev)){remove(otmp.c_str());remove(tmp.c_str());return false;}
  remove(old.c_str());
  if(rename(otmp.c_str(),old.c_str())!=0){remove(otmp.c_str());remove(tmp.c_str());return false;}
  have=true;
 }
 remove(file.c_str());
 if(rename(tmp.c_str(),file.c_str())!=0){
  if(have)writeSyncedText(file,prev);
  remove(tmp.c_str());return false;
 }
 return true;
}
// Pure worker executor: only file writes/renames via atomicReplace and the pure
// page-index cache writer. It never touches memo04, progress caches, pending
// markers, pageIndexPersisted05 or audit19 state.
static bool persistExecutor15(const manga_persist::Job &job,manga_persist::Result &res){
 if(job.kind==manga_persist::Kind::Return){
  res.ok=true;res.ok0=true;res.ok1=true;
  if(job.hasBookmark){
   const auto t=osGetTime();
   bool ok=atomicReplace(job.bookmark.path,job.bookmark.text);
   if(!ok){res.retried0=true;ok=atomicReplace(job.bookmark.path,job.bookmark.text);}
   res.ms0=osGetTime()-t;res.ok0=ok;if(!ok)res.ok=false;
  }
  if(job.hasProgress){
   const auto t=osGetTime();
   bool ok=atomicReplace(job.progress.path,job.progress.text);
   if(!ok){res.retried1=true;ok=atomicReplace(job.progress.path,job.progress.text);}
   res.ms1=osGetTime()-t;res.ok1=ok;if(!ok)res.ok=false;
  }
  return res.ok;
 }
 if(job.kind==manga_persist::Kind::Index){
  bool trimCleared=false;
  const bool ok=savePageIndex05Pure05(job.parent,job.chapter,job.urls,trimCleared);
  res.ok=ok;res.trimCleared=trimCleared;
  return ok;
 }
 res.ok=false;return false;
}
static manga_persist::Writer &persistWriter15(){
 static manga_persist::Writer writer;
 static bool ready=false;
 if(!ready){writer.setExecutor(persistExecutor15);ready=true;}
 return writer;
}
static string serializeList15(const List &v){
 string text;size_t bytes=0;for(auto&s:v)bytes+=s.size()+1;
 text.reserve(bytes);
 for(auto&s:v){text+=s;text+='\n';}
 return text;
}
List load(string name,bool *primaryComplete=nullptr){
 if(primaryComplete)*primaryComplete=false;
 if(!pendingKey05.empty() && name==pendingKey05)return pendingMark05;
 auto cached=memo04.find(name);if(cached!=memo04.end())return cached->second;
 List v;FILE*f=fopen(path(name).c_str(),"r");const bool primary=f!=nullptr;if(!f)f=fopen(path(name+".old").c_str(),"r");if(!f)return v;
 char line[1024];while(v.size()<1000&&fgets(line,sizeof line,f)){
  string s=line;s.resize(s.find_first_of("\r\n")==string::npos?s.size():s.find_first_of("\r\n"));
  if(!s.empty()&&s.find_first_of("\\:") == string::npos && s.find('/')==string::npos)v.push_back(s);
  else if(series(s,base(s)) || ((starts(name,"resume")||starts(name,"index15"))&&starts(s,"https://")))v.push_back(s);
 }
 const bool complete=primary && feof(f) && !ferror(f);
 if(fclose(f)==0 && complete){if(primaryComplete)*primaryComplete=true;memoPut04(name,v);}
 return v;
}
bool save(string name,const List&v){
 persistDrainReturnMain();
 auto cached=memo04.find(name);
 if(cached!=memo04.end() && cached->second==v)return true;
 const string text=serializeList15(v);
 if(!atomicReplace(path(name),text))return false;
 memoPut04(name,v);return true;
}
// ---- R08E2 shared logical progress (work + chapter, newest wins) ----
string filename(string parent,string chapter);
string idof(const string&u);
static string pendingLogParent21,pendingLogChapter21;
static int pendingLogPage21=0,pendingLogCount21=0;
static vector<prog::Record> sharedProgCache;
static bool sharedProgLoaded=false;
static unsigned long long sharedProgClock=0;
static string sharedProgLastText;
static unsigned long long progressNow(){
 unsigned long long sec=(unsigned long long)time(nullptr);
 unsigned long long ms=sec*1000ull+(osGetTime()%1000ull);
 if(ms<=sharedProgClock)ms=sharedProgClock+1;
 sharedProgClock=ms;return ms;
}
static string progressPath(){return path("progressV2");}
static bool parseShared(const string&raw,const char*origin){
 vector<string> bad;
 if(!prog::Parse(raw,sharedProgCache,bad))return false;
 for(const auto&r:sharedProgCache)sharedProgClock=max(sharedProgClock,r.stamp);
 if(!bad.empty()){
  FILE*b=fopen(path("progressV2.unparsed").c_str(),"ab");
  if(b){for(const auto&l:bad)fprintf(b,"%s\n",l.c_str());fclose(b);}
 }
 if(!string(origin).empty())audit19::httpf("progress_load origin=%s records=%lu\n",origin,(unsigned long)sharedProgCache.size());
 return true;
}
static void loadSharedProgress(){
 if(sharedProgLoaded)return;
 persistDrainReturnMain();
 sharedProgLoaded=true;sharedProgCache.clear();sharedProgLastText.clear();
 string raw;
 if(readAllText(progressPath(),raw)&&!raw.empty()){
  if(parseShared(raw,"primary")){sharedProgLastText=raw;return;}
  // Corrupt primary: preserve every distinct corruption, then use the backup.
  sharedProgCache.clear();
  string corrupt=progressPath()+".corrupt";
  for(int n=2;fileExists(corrupt)&&n<10;++n){
   string other;readAllText(corrupt,other);
   if(other==raw)break;
   corrupt=progressPath()+".corrupt."+to_string(n);
  }
  if(!fileExists(corrupt))writeSyncedText(corrupt,raw);
  audit19::httpf("progress_load primary corrupt bytes=%lu\n",(unsigned long)raw.size());
 }
 string backup;
 if(readAllText(progressPath()+".old",backup)&&!backup.empty()){
  if(parseShared(backup,"backup")){sharedProgLastText.clear();return;}
  sharedProgCache.clear();
 }
}
static bool saveSharedProgress(){
 persistDrainReturnMain();
 loadSharedProgress();
 const string text=prog::Serialize(sharedProgCache);
 // Avoid rewriting an identical file (R08E2 wrote progressV2 on every event).
 if(!sharedProgLastText.empty()&&text==sharedProgLastText)return true;
 if(!atomicReplace(progressPath(),text))return false;
 sharedProgLastText=text;
 return true;
}
static string workIdentityKey(const string&u){
 string k=grp::SeriesKey(u);
 if(k.empty())k=uid::ProviderSlug(u);
 if(k.empty())k=u;
 return uid::FnvHex(k);
}
static string registeredAlternateFor(const string&u);
// R08E3 stable identity: the key is always one single-provider identity hash,
// the smallest among the known refs of the work. Discovering another provider
// later cannot change a key that is already the smallest, and older keys are
// migrated in progressV2 instead of being orphaned.
static string logicalWorkKey(const string&u){
 vector<string> keys(1,workIdentityKey(u));
 const string alt=registeredAlternateFor(u);
 if(!alt.empty()&&suni::CompatiblePair(u,alt))keys.push_back(workIdentityKey(alt));
 return prog::CanonicalKey(keys);
}
// Every key a work may have been stored under: canonical, own single key and
// the R08E2 "a-b" compound form. Lookup accepts all so a late discovery never
// hides earlier progress.
static vector<string> workKeyCandidates(const string&u){
 vector<string> out;
 if(u.empty())return out;
 auto add=[&](const string&k){if(!k.empty()&&find(out.begin(),out.end(),k)==out.end())out.push_back(k);};
 // The old canonical lookup independently reparsed the same own URL and
 // scanned the same live alternate registry. Resolve immutable facts once
 // for this call; do not retain them across actions or library changes.
 const string own=workIdentityKey(u);
 const string alt=registeredAlternateFor(u);
 const bool paired=!alt.empty()&&suni::CompatiblePair(u,alt);
 const string other=paired?workIdentityKey(alt):string();
 vector<string> single(1,own);
 if(paired)single.push_back(other);
 const string canon=prog::CanonicalKey(single);
 add(canon);
 add(own);
 if(paired){
  add(other);
  add(prog::LegacyPairKey(canon,other));
  add(prog::LegacyPairKey(own,other));
 }
 return out;
}
static unsigned long long pageFileStamp(const string&key){
 struct stat st;
 unsigned long long best=0;
 if(stat(path(key).c_str(),&st)==0)best=(unsigned long long)st.st_mtime*1000ull;
 // FAT32 may report mtime 0; the marker carries its own save stamp.
 auto v=load(key);
 if(v.size()>=4){
  const unsigned long long own=strtoull(v[3].c_str(),nullptr,10);
  if(own>best)best=own;
 }
 return best;
}

struct PendingReturn15 {
 bool active=false;
 uint64_t id=0;
 string key;
 List mark;
 bool bookmarkOp=false,progressOp=false;
 string progressText,workKey,chapterNumber,why;
 char provider=0;int page=0,count=0;unsigned long long stamp=0;
};
static PendingReturn15 pendingReturn15;
// Builds the logical record. Returns false only when the first row that
// prog::Upsert would replace is already semantically identical apart from the
// stamp; in that case no stamp is advanced and progressV2 is not rewritten.
static bool buildLogicalRecord15(const string&parent,const string&chapter,int page,int count,const char*why,
                                 prog::Record&r,bool&unchanged,unsigned long long&oldStamp){
 r=prog::Record();
 r.workKey=logicalWorkKey(parent);r.chapterUrl=chapter;r.provider=providerLog(providerOf(parent));
 r.file="Online - "+filename(parent,chapter);r.page=page;r.count=count;r.evidence=why?why:"bookmark";
 unchanged=false;oldStamp=0;
 const chap::Key target=chap::Parse(chapter);
 for(const auto&old:sharedProgCache){
  if(old.workKey!=r.workKey||old.provider!=r.provider)continue;
  if(chap::Compare(chap::Parse(old.chapterUrl),target)!=chap::Match::Same)continue;
  if(old.chapterUrl==r.chapterUrl&&old.file==r.file&&old.page==r.page&&old.count==r.count&&old.evidence==r.evidence){
   unchanged=true;oldStamp=old.stamp;return false;
  }
  break;
 }
 r.stamp=progressNow();
 const vector<string> keys=workKeyCandidates(parent);
 for(const auto&old:sharedProgCache){
  if(find(keys.begin(),keys.end(),old.workKey)==keys.end()||old.provider!=r.provider)continue;
  if(chap::Compare(chap::Parse(old.chapterUrl),target)==chap::Match::Same)
   r.stamp=max(r.stamp,old.stamp+1);
 }
 return true;
}
static void handlePersistResult15(const manga_persist::Result &res){
 if(res.kind==manga_persist::Kind::Index){
  if(res.ok){
   if(res.trimCleared)pageIndexPersisted05.clear();
   else pageIndexPersisted05=res.idxKey;
  }
  return;
 }
 if(res.kind!=manga_persist::Kind::Return||!pendingReturn15.active)return;
 if(res.id!=pendingReturn15.id)return;
 const PendingReturn15 p=pendingReturn15;
 pendingReturn15.active=false;
 if(p.bookmarkOp){
  audit19::readerLog("r05_bookmark",-1,"ok=%d ms=%llu",(int)res.ok0,(unsigned long long)res.ms0);
  if(res.ok0)memoPut04(p.key,p.mark);
  else notice("No se pudo guardar la pagina.");
  if(pendingKey05==p.key){pendingKey05.clear();pendingMark05.clear();}
 }
 if(p.progressOp){
  if(res.retried1)audit19::httpf("progress_save retry work=%s ok=%d\n",p.workKey.c_str(),(int)res.ok1);
  if(res.ok1)sharedProgLastText=p.progressText;
  audit19::httpf("progress_save work=%s provider=%c chapter=%s page=%d count=%d stamp=%llu why=%s persisted=%d save_ms=%llu\n",
   p.workKey.c_str(),p.provider,p.chapterNumber.c_str(),p.page,p.count,p.stamp,p.why.c_str(),(int)res.ok1,(unsigned long long)res.ms1);
 }
}
static void persistPollMain(){
 std::vector<manga_persist::Result> out;
 persistWriter15().poll(out);
 for(const auto &r:out)handlePersistResult15(r);
}
static void persistDrainReturnMain(){
 std::vector<manga_persist::Result> out;
 persistWriter15().drainReturn(out);
 for(const auto &r:out)handlePersistResult15(r);
}
static void persistDrainAllMain(bool discardIndex){
 std::vector<manga_persist::Result> out;
 persistWriter15().drainAll(out,discardIndex);
 for(const auto &r:out)handlePersistResult15(r);
}
static void persistShutdownMain(){
 std::vector<manga_persist::Result> out;
 persistWriter15().shutdown(out);
 for(const auto &r:out)handlePersistResult15(r);
}
static void persistEnqueueIndex15(const string&idxKey,const string&parent,const string&chapter,const List&urls){
 std::vector<std::string> v(urls.begin(),urls.end());
 persistWriter15().submitIndex(idxKey,parent,chapter,v);
}
// Main-loop safe drain hook for shutdown/suspend. waitIndex=0 drops a queued
// index cache snapshot (reconstructible); the active write and all return
// bookmark/progress jobs still complete.
extern "C" void MangaDrainPersist15(int waitIndex){
 persistDrainAllMain(waitIndex==0);
}
// Deferred return path: prepare the bookmark/progress snapshots in RAM and
// enqueue one FIFO job so returning from the reader does not block on SD.
static void deferReturnPersist15(){
 string key;key.swap(pendingKey05);List mark;mark.swap(pendingMark05);
 if(key.empty())return;
 if(pendingReturn15.active)persistDrainReturnMain();
 PendingReturn15 pr;pr.key=key;pr.mark=mark;
 const auto bstart=osGetTime();
 const List prev=load(key);
 const bool same=prev.size()>=3&&prev[0]==mark[0]&&prev[1]==mark[1]&&prev[2]==mark[2];
 if(same){
  audit19::readerLog("r05_bookmark",-1,"ok=1 ms=%llu",(unsigned long long)(osGetTime()-bstart));
 }else{
  pr.bookmarkOp=true;
  pendingKey05=key;pendingMark05=mark;
 }
 const string parent=pendingLogParent21,chapter=pendingLogChapter21;
 const int page=pendingLogPage21,count=pendingLogCount21;
 if(!parent.empty()&&!chapter.empty()&&page>=0&&count>0&&page<count&&
    starts(parent,"https://")&&series(parent,base(parent))){
  loadSharedProgress();
  prog::Record r;bool unchanged=false;unsigned long long oldStamp=0;
  const bool changed=buildLogicalRecord15(parent,chapter,page,count,"return",r,unchanged,oldStamp);
  const string chapNum=chap::Parse(chapter).number;
  if(changed){
   prog::Upsert(sharedProgCache,r);
   pr.progressOp=true;
   pr.progressText=prog::Serialize(sharedProgCache);
   pr.workKey=r.workKey;pr.provider=r.provider;pr.chapterNumber=chapNum;
   pr.page=page;pr.count=count;pr.stamp=r.stamp;pr.why="return";
  }else if(unchanged){
   pr.workKey=r.workKey;pr.provider=r.provider;pr.chapterNumber=chapNum;
   pr.page=page;pr.count=count;pr.stamp=oldStamp;pr.why="return";
   audit19::httpf("progress_save work=%s provider=%c chapter=%s page=%d count=%d stamp=%llu why=return persisted=1 skipped=unchanged save_ms=0\n",
    r.workKey.c_str(),r.provider,chapNum.c_str(),page,count,oldStamp);
  }
 }
 if(!pr.bookmarkOp&&!pr.progressOp)return;
 manga_persist::Job job;
 job.kind=manga_persist::Kind::Return;
 if(pr.bookmarkOp){job.hasBookmark=true;job.bookmark.path=path(key);job.bookmark.text=serializeList15(mark);}
 if(pr.progressOp){job.hasProgress=true;job.progress.path=progressPath();job.progress.text=pr.progressText;}
 pr.id=persistWriter15().submitReturn(job);
 pr.active=true;
 pendingReturn15=pr;
}
static bool recordLogical(const string&parent,const string&chapter,int page,int count,const char*why){
 if(parent.empty()||chapter.empty()||page<0||count<=0||page>=count)return false;
 if(!starts(parent,"https://")||!series(parent,base(parent)))return false;
 loadSharedProgress();
 prog::Record r;bool unchanged=false;unsigned long long oldStamp=0;
 const bool changed=buildLogicalRecord15(parent,chapter,page,count,why,r,unchanged,oldStamp);
 const string chapNum=chap::Parse(chapter).number;
 if(!changed){
  audit19::httpf("progress_save work=%s provider=%c chapter=%s page=%d count=%d stamp=%llu why=%s persisted=1 skipped=unchanged save_ms=0\n",
   r.workKey.c_str(),r.provider,chapNum.c_str(),page,count,oldStamp,r.evidence.c_str());
  return true;
 }
 prog::Upsert(sharedProgCache,r);
 const unsigned long long saveStart=osGetTime();
 bool persisted=saveSharedProgress();
 const unsigned long long saveMs=osGetTime()-saveStart;
 if(!persisted){
  // One retry: SD writes can fail while a transfer is in flight.
  persisted=saveSharedProgress();
  audit19::httpf("progress_save retry work=%s ok=%d\n",r.workKey.c_str(),(int)persisted);
 }
 audit19::httpf("progress_save work=%s provider=%c chapter=%s page=%d count=%d stamp=%llu why=%s persisted=%d save_ms=%llu\n",
  r.workKey.c_str(),r.provider,chapNum.c_str(),page,count,r.stamp,r.evidence.c_str(),(int)persisted,saveMs);
 return persisted;
}
static prog::Lookup lookupShared(const string&parent,const string&chapter){
 loadSharedProgress();
 if(parent.empty()||chapter.empty())return prog::Lookup();
 return prog::FindLatest(sharedProgCache,workKeyCandidates(parent),chap::Parse(chapter));
}
static bool latestSharedForWork(const string&parent,prog::Record&out){
 loadSharedProgress();
 if(parent.empty())return false;
 const vector<string> keys=workKeyCandidates(parent);
 bool have=false;unsigned long long best=0;
 for(const auto&r:sharedProgCache){
  if(find(keys.begin(),keys.end(),r.workKey)==keys.end()||!prog::Valid(r))continue;
  if(!have||r.stamp>best){out=r;best=r.stamp;have=true;}
 }
 return have;
}
static string chapterForOnlineFile(const string&parent,const List&chapters,int pos,const string&file,const string&uFrom){
 if(file.size()<=9||file.compare(0,9,"Online - ")!=0)return "";
 const string online=file.substr(9);
 if(!parent.empty()&&pos>=0&&pos<(int)chapters.size()&&filename(parent,chapters[pos])==online)return chapters[pos];
 if(!parent.empty()){
  auto mark=load("resume"+idof(parent));
  if(mark.size()>=2&&mark[0]==parent&&mark[1]==online)return mark.size()>2?mark[2]:"";
 }
 if(!uFrom.empty()){
  auto mark=load("resume"+idof(uFrom));
  if(mark.size()>=2&&mark[0]==uFrom&&mark[1]==online)return mark.size()>2?mark[2]:"";
 }
 return "";
}
static bool sharedRestorePending21=false,sharedRestoreConflict21=false;
static prog::Record sharedRestoreRec21;
static int logicalChapterIndex(const string&parent,const List&chapters,const char*logWhy="open"){
 loadSharedProgress();
 if(parent.empty()||chapters.empty()||sharedProgCache.empty())return -1;
 const vector<string> keys=workKeyCandidates(parent);
 vector<const prog::Record*> recs;
 for(const auto&r:sharedProgCache)if(find(keys.begin(),keys.end(),r.workKey)!=keys.end())recs.push_back(&r);
 // No record for this work means no chapter can be restored. Avoid parsing
 // the whole fetched catalogue for a first read (or another work's history).
 if(recs.empty())return -1;
 const string &key=keys.front(); // canonical key is first by contract
 sort(recs.begin(),recs.end(),[](const prog::Record*a,const prog::Record*b){return a->stamp>b->stamp;});
 vector<chap::Key> known;known.reserve(chapters.size());for(const auto&ch:chapters)known.push_back(chap::Parse(ch));
 for(const auto*rec:recs){
  int idx=chap::FindEquivalent(known,chap::Parse(rec->chapterUrl));
  if(idx>=0){
   audit19::httpf("progress_chapter work=%s why=%s provider=%c page=%d count=%d stamp=%llu idx=%d\n",
    key.c_str(),logWhy,rec->provider,rec->page,rec->count,rec->stamp,idx);
   return idx;
  }
  if(idx==-2)return -1;
 }
 return -1;
}
Lang ContentLanguage(){return contentLanguage;}
locale::Lang UiLanguage(){return uiLang;}
bool IsEnglishUI(){ return english; }
bool IsRussianUI(){ return uiLang==Lang::Ru; }
bool IsContentEnglish(){return contentLanguage==Lang::En;}
static uint16_t nvTourKeys(u32 k){
 uint16_t r=0;
 if(k&KEY_A)r|=ITour::A;if(k&KEY_B)r|=ITour::B;if(k&KEY_X)r|=ITour::X;if(k&KEY_Y)r|=ITour::Y;
 if(k&KEY_L)r|=ITour::L;if(k&KEY_R)r|=ITour::R;if(k&KEY_SELECT)r|=ITour::Select;if(k&KEY_START)r|=ITour::Start;
 if(k&KEY_LEFT)r|=ITour::Left;if(k&KEY_RIGHT)r|=ITour::Right;if(k&KEY_UP)r|=ITour::Up;if(k&KEY_DOWN)r|=ITour::Down;
 return r;
}
static int nvTourPage(Lang lang,bool greeting,int step=0,bool required=false){
 ITour::State practice(greeting,step,required);uint32_t started=nvNow(),last=started-100;bool dirty=true;
 while(aptMainLoop()){
  // All inputs are scanned at the normal VBlank cadence, independent of
  // the compositor animation. No wait loops, no actual provider/reader calls.
  hidScanInput();u32 k=hidKeysDown();uint32_t n=nvNow(),elapsed=n-started;
  ITour::Frame input;input.down=nvTourKeys(k);input.held=nvTourKeys(hidKeysHeld());
  if(k&KEY_TOUCH){touchPosition t;hidTouchRead(&t);input.touch=true;input.x=t.px;input.y=t.py;}
  const uint32_t previous=practice.eventAt;const auto previousEffect=practice.effect;
  const auto result=ITour::update(practice,input,elapsed);
  if(result==ITour::Exit){stop=true;return -1;}
  if(result!=ITour::Stay)return (int)result;
  if(input.down||input.touch||practice.eventAt!=previous||practice.effect!=previousEffect)dirty=true;
  if(dirty||n-last>=nvTutorialPaintInterval(practice,elapsed)){
   dirty=false;last=n;Canvas top(GFX_TOP),bot(GFX_BOTTOM);
   nvTutorialDraw(top,bot,lang,practice,elapsed);gfxFlushBuffers();gfxSwapBuffers();
  }
  gspWaitForVBlank();
 }
 stop=true;return -1;
}
#include "manga_onboarding_flow.inc"
static List contentBases(){
 List all=locale::ProvidersFor(contentLanguage);
 char pref=locale::ParsePref(load(locale::PrefKey(contentLanguage)),contentLanguage);
 if(pref!='A'&&pref!=0)for(const auto &b:all)if(providerOf(b)==pref)return {b};
 return all;
}

// R08E unified library persistence. Legacy files stay untouched.
static uid::Library libraryUnified;
static bool libraryReady=false;
static bool librarySavePending21=false;
static mig::Report libraryReport;
// Verified associations persisted across restarts: explicit altPairs plus the
// refs of a logical work in libraryV2 (grouped with corroboration).
static string registeredAlternateFor(const string&u){
 if(u.empty())return "";
 auto it=unifiedAlternates.find(u);
 if(it!=unifiedAlternates.end()&&suni::CompatiblePair(u,it->second))return it->second;
 for(const auto&kv:libraryUnified.works){
  const auto&refs=kv.second.refs;
  for(size_t i=0;i<refs.size();++i){
   if(refs[i].url!=u)continue;
   for(size_t j=0;j<refs.size();++j){
    if(j==i)continue;
    if(suni::CompatiblePair(u,refs[j].url))return refs[j].url;
   }
  }
 }
 return "";
}
// Rewrites records stored under an older identity to the current canonical
// key, merging duplicates and keeping the newest stamp. No progress is lost.
static void reconcileProgressKeys(){
 loadSharedProgress();
 if(sharedProgCache.empty())return;
 map<string,string> canon;
 auto addPair=[&](const string&a,const string&b){
  if(a.empty()||b.empty()||!suni::CompatiblePair(a,b))return;
  const string ka=workIdentityKey(a),kb=workIdentityKey(b);
  const string c=prog::CanonicalKey(vector<string>{ka,kb});
  const string legacy=prog::LegacyPairKey(ka,kb);
  for(const string&k:{ka,kb,legacy})if(k!=c)canon[k]=c;
 };
 for(const auto&kv:unifiedAlternates)if(kv.first<kv.second)addPair(kv.first,kv.second);
 for(const auto&kv:libraryUnified.works){
  const auto&refs=kv.second.refs;
  for(size_t i=0;i<refs.size();++i)
   for(size_t j=i+1;j<refs.size();++j)addPair(refs[i].url,refs[j].url);
 }
 if(canon.empty())return;
 const size_t moved=prog::MigrateWorkKeys(sharedProgCache,canon);
 if(!moved)return;
 if(saveSharedProgress())
  audit19::httpf("progress_migrate aliases=%lu records=%lu\n",(unsigned long)canon.size(),(unsigned long)sharedProgCache.size());
 else
  audit19::httpf("progress_migrate save failed aliases=%lu\n",(unsigned long)canon.size());
}
static void initUnifiedLibrary();
static void libraryHistory(const string&);
static void libraryFavorite(const string&);
static void libraryDownload(const string&,const string&,const string&,bool=false);
static void flushLibraryDownloads11();
void recent(string file){List v=load("history");v.erase(remove(v.begin(),v.end(),file),v.end());v.insert(v.begin(),file);if(v.size()>300)v.resize(300);if(!save("history",v))notice("No se pudo guardar el historial.");libraryHistory(file);}
int progress(void*,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
 hidScanInput();u32 keys=hidKeysDown();
 if(keys&KEY_B)cancel=true;
 if(downloadTouchCancel&&(keys&KEY_TOUCH)){
  touchPosition t;hidTouchRead(&t);
  if(t.py>=204)cancel=true;
 }
 if(!aptMainLoop())stop=true;
 return stop||cancel;
}
size_t receive(char*ptr,size_t size,size_t n,void*data){
 string&s=*(string*)data;if(!policy::WithinResponseLimit(s,size,n,policy::kMaxResponseBytes))return 0;
 size_t bytes=size*n;
 s.append(ptr,bytes);return bytes;
}
void discover(const string&,const string&);
static map<string,string> remangaSearchCovers;
static map<string,string> mangalibSearchCovers;
// InManga now parses the search filter as a JSON body (no form wrapper).
static string inmangaSearchBody(const string&query){
 return "{\"generes\":[-1],\"queryString\":\""+jsonEscape(query)+"\",\"skip\":0,\"take\":10,\"sortby\":5,\"broadcastStatus\":0,\"onlyFavorites\":false}";
}
// Share one foreground deadline across index, DNS and optional series recovery.
inline long remaining20(u64 deadline,u64 now){
 return deadline>now?(long)min<u64>(deadline-now,9000):0L;
}
struct Network{
 bool isolated=false;
 Network()=default;
 Network(const Network&)=delete;
 Network& operator=(const Network&)=delete;
 long lastStatus=0;
 CURLcode lastResult=CURLE_OK;
 CURL* h=nullptr;
 curl_slist* headers=nullptr;
 ~Network(){if(h)curl_easy_cleanup(h);if(headers)curl_slist_free_all(headers);}
 bool init(){
  if(h)return true;
  err="No se pudo iniciar la red.";
  if(!manga_online::InitNetwork())return false;
  h=curl_easy_init();if(!h)return false;
  curl_easy_setopt(h,CURLOPT_CAINFO,"romfs:/ca.pem");
  curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https");
  curl_easy_setopt(h,CURLOPT_REDIR_PROTOCOLS_STR,"https");
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,1L);
  curl_easy_setopt(h,CURLOPT_MAXREDIRS,4L);
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,10L);
  curl_easy_setopt(h,CURLOPT_TIMEOUT,30L);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1024L);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,10L);
  curl_easy_setopt(h,CURLOPT_DNS_CACHE_TIMEOUT,300L);
  curl_easy_setopt(h,CURLOPT_BUFFERSIZE,102400L);
  curl_easy_setopt(h,CURLOPT_TCP_NODELAY,1L);
  curl_easy_setopt(h,CURLOPT_TCP_KEEPALIVE,1L);
  curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(h,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4);
  curl_easy_setopt(h,CURLOPT_USERAGENT,"Manga3DS/0.2.0-R08F-FINAL (manga-cli)");
  curl_easy_setopt(h,CURLOPT_ACCEPT_ENCODING,"gzip, deflate");
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive);
  curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress);
  curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);
  if(!isolated)manga_online::AttachShare(h);
  return true;
 }
 bool request(const string&url,const string&postData,bool usePost,string&dest,string ref,string*finalUrl,long timeout,u64 deadline,const char*op="menu",char providerHint=0){
  lastStatus=0;lastResult=CURLE_FAILED_INIT;
  if(cancel||stop||!init())return false;
  const char prov=providerOf(url);
  const char logProv=providerLog(prov?prov:providerHint);
  const string baseUrl=base(url);
  const string physical=providerApiUrl(url);
  long left=deadline?remaining20(deadline,osGetTime()):timeout*1000L;
  if(left<=0){err="Tiempo agotado al abrir el capitulo.";lastResult=CURLE_OPERATION_TIMEDOUT;return false;}
  dest.clear();
  string refUrl;
  auto configurePost=[&](){
   if(headers){curl_easy_setopt(h,CURLOPT_HTTPHEADER,nullptr);curl_slist_free_all(headers);headers=nullptr;}
   if(usePost&&prov=='I'&&!postData.empty()&&postData[0]=='{'){
    headers=curl_slist_append(headers,"Content-Type: application/json");
    curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers);
   }else curl_easy_setopt(h,CURLOPT_HTTPHEADER,nullptr);
   if(usePost){
    curl_easy_setopt(h,CURLOPT_POST,1L);
    curl_easy_setopt(h,CURLOPT_POSTFIELDS,postData.c_str());
    curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE,(long)postData.size());
   }else{
    curl_easy_setopt(h,CURLOPT_POST,0L);
    curl_easy_setopt(h,CURLOPT_POSTFIELDS,nullptr);
    curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE,0L);
    curl_easy_setopt(h,CURLOPT_HTTPGET,1L);
   }
   curl_easy_setopt(h,CURLOPT_URL,physical.c_str());
   curl_easy_setopt(h,CURLOPT_WRITEDATA,&dest);
   refUrl=ref;
   if(prov=='M'&&(refUrl.empty()||!starts(refUrl,MSITE)))refUrl=string(MSITE)+"/";
   curl_easy_setopt(h,CURLOPT_REFERER,refUrl.empty()?nullptr:refUrl.c_str());
  };
  configurePost();
  auto perform=[&](){
   long now=deadline?remaining20(deadline,osGetTime()):timeout*1000L;
   if(now<=0)return (CURLcode)CURLE_OPERATION_TIMEDOUT;
   curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,now);
   curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,std::min<long>(now,8000L));
   return curl_easy_perform(h);
  };
  auto rc=perform();
  int retried=0;
  const bool transient=(rc==CURLE_COULDNT_RESOLVE_HOST||rc==CURLE_COULDNT_CONNECT||
    rc==CURLE_OPERATION_TIMEDOUT||rc==CURLE_SSL_CONNECT_ERROR||
    rc==CURLE_GOT_NOTHING||rc==CURLE_SEND_ERROR||rc==CURLE_RECV_ERROR);
  if(!isolated && transient && !cancel && !stop){
   long remain=deadline?remaining20(deadline,osGetTime()):timeout*1000L;
   if(remain>1500){
    audit19::httpf("menu_retry provider=%c operation=%s retry=1 curl=%d remain_ms=%ld\n",logProv,op,(int)rc,remain);
    svcSleepThread(150000000LL);
    dest.clear();configurePost();
    rc=perform();
    retried=1;
   }
  }
  long code=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&code);
  if(rc==CURLE_FAILED_INIT)code=0;
  double dns=0,tcp=0,tls=0,first=0,total=0;long connections=0,redirects=0;
  curl_easy_getinfo(h,CURLINFO_NAMELOOKUP_TIME,&dns);
  curl_easy_getinfo(h,CURLINFO_CONNECT_TIME,&tcp);
  curl_easy_getinfo(h,CURLINFO_APPCONNECT_TIME,&tls);
  curl_easy_getinfo(h,CURLINFO_STARTTRANSFER_TIME,&first);
  curl_easy_getinfo(h,CURLINFO_TOTAL_TIME,&total);
  curl_easy_getinfo(h,CURLINFO_NUM_CONNECTS,&connections);
  curl_easy_getinfo(h,CURLINFO_REDIRECT_COUNT,&redirects);
  manga_net::RecordHttp((uint64_t)dest.size(),connections,redirects,
    rc==CURLE_OPERATION_TIMEDOUT,retried!=0,
    long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
    rc==CURLE_OK&&code==200,rc==CURLE_ABORTED_BY_CALLBACK);
  // Leave the handle in a clean GET state: the cover loader duplicates it.
  curl_easy_setopt(h,CURLOPT_POST,0L);
  curl_easy_setopt(h,CURLOPT_POSTFIELDS,nullptr);
  curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE,0L);
  curl_easy_setopt(h,CURLOPT_HTTPGET,1L);
  curl_easy_setopt(h,CURLOPT_HTTPHEADER,nullptr);
  curl_easy_setopt(h,CURLOPT_WRITEDATA,(void*)nullptr);
  lastStatus=code;lastResult=rc;
  const long xferMs=(total>first&&first>0)?long((total-first)*1000):0;
  audit19::httpf("menu_http provider=%c operation=%s kind=%s status=%ld curl=%d bytes=%lu dns_ms=%ld connect_ms=%ld tls_ms=%ld first_ms=%ld xfer_ms=%ld total_ms=%ld new=%ld redir=%ld isolated=%d retry=%d\n",
    logProv,op,series(url,baseUrl)?"series":"other",code,(int)rc,(unsigned long)dest.size(),
    long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),xferMs,long(total*1000),connections,redirects,isolated?1:0,retried);
  if(rc){err=tr("Red: ")+curl_easy_strerror(rc)+" ("+to_string((int)rc)+")";return false;}
  if(code!=200||dest.empty()){err="HTTP "+to_string(code)+tr(" / respuesta vacia o bloqueada");return false;}
  char*u=nullptr;curl_easy_getinfo(h,CURLINFO_EFFECTIVE_URL,&u);
  if(finalUrl&&u)*finalUrl=((prov=='R'||prov=='M')?url:string(u));
  return true;
 }
 bool get(string url,string&dest,string ref="",string*finalUrl=nullptr,long timeout=25L,u64 deadline=0,char providerHint=0){
  return request(url,"",false,dest,ref,finalUrl,timeout,deadline,"open",providerHint);
 }
 bool post(string url,const string&body,string&dest,string ref="",string*finalUrl=nullptr,long timeout=25L,u64 deadline=0){
  return request(url,body,true,dest,ref,finalUrl,timeout,deadline,"search");
 }
 List search(string query,string b){
  const char prov=providerOf(b);
  display("Buscando",{},0,"B  Cancelar",providerLabel(b)+"  /  "+query);
  if(!init())return {};
  string html,finalUrl;bool ok=false;
  if(prov=='I'){
   ok=post(I+"/manga/getMangasConsultResult",inmangaSearchBody(query),html,I+"/manga/consult",&finalUrl,12L);
  }else{
   char*e=curl_easy_escape(h,query.c_str(),0);if(!e)return {};
   string q=e;curl_free(e);
   string url=prov=='K'?K+"/page/1?search="+q+"&search_by=m_name":
              prov=='L'?L+"/manga/?q="+q:prov=='R'?string(RAPI)+"/api/v2/search/?query="+q+"&page=1&count=30":
              prov=='M'?string(MAPI)+"/api/manga?q="+q+"&page=1":P+"/search?q="+q;
   ok=get(url,html,"",(prov=='R'||prov=='M')?nullptr:&finalUrl);
  }
  if(!ok)return {};
  if(prov=='R'){
   vector<RemangaCard> cards;
   if(!remangaParseCards(html,cards)){err=tr("No se pudo leer la respuesta.");return {};}
   List out;
   for(const auto &card:cards){out.push_back(card.url);if(!card.cover.empty())remangaSearchCovers[card.url]=card.cover;}
   if(out.empty())err=tr("Sin resultados en ")+providerLabel(b);
   return out;
  }
  if(prov=='M'){
   vector<MangaLibCard> cards;
   if(!mangaLibParseCards(html,cards)){err=tr("No se pudo leer la respuesta.");return {};}
   List out;
   for(const auto &card:cards){if(out.size()>=30)break;out.push_back(card.url);if(!card.cover.empty())mangalibSearchCovers[card.url]=card.cover;}
   if(out.empty())err=tr("Sin resultados en ")+providerLabel(b);
   return out;
  }
  discover(html,b);
  if(series(finalUrl,b))return {withoutSlash(finalUrl)+(b==L?"/":"")};
  err=tr("Sin resultados en ")+providerLabel(b);
  return links(html,b);
 }
 List searchMany(string query,const List&bases,const string&progress){
  List out;set<string>seen;
  for(size_t i=0;i<bases.size()&&!cancel&&!stop;++i){
   const string&b=bases[i];
   display("Buscando",{},0,"B  Cancelar",providerLabel(b)+"  /  "+query+"   "+to_string(i+1)+"/"+to_string(bases.size())+"  "+progress);
   auto found=search(query,b);
   for(auto &u:found)if(seen.insert(u).second)out.push_back(u);
  }
  return out;
 }
};
template<class Client>
auto postSearchImpl(Client &net,const string&url,const string&body,string&dest,const string&ref,long timeout,u64 deadline,int)
 -> decltype(net.post(url,body,dest,ref,nullptr,timeout,deadline),bool()){
 return net.post(url,body,dest,ref,nullptr,timeout,deadline);
}
template<class Client>
auto postSearchImpl(Client &net,const string&url,const string&body,string&dest,const string&ref,long,u64,long)
 -> decltype(net.post(url,body,dest,ref),bool()){
 return net.post(url,body,dest,ref);
}
template<class Client> bool postSearchImpl(Client&,const string&,const string&,string&,const string&,long,u64,...){return false;}
string percentEncode(const string&s){
 static const char*h="0123456789ABCDEF";string out;
 for(unsigned char c:s){
  if(isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')out+=(char)c;
  else{out+='%';out+=h[c>>4];out+=h[c&15];}
 }
 return out;
}
template<class Client>
bool searchProvider(Client &net,const string&b,const string&query,string&html,string&finalUrl,long timeout=25L,u64 deadline=0){
 finalUrl.clear();
 const char p=providerOf(b);
 if(p=='I'){
  return postSearchImpl(net,I+"/manga/getMangasConsultResult",inmangaSearchBody(query),html,I+"/manga/consult",timeout,deadline,0);
 }
 const string q=percentEncode(query);
 if(p=='R'){
  string url=string(RAPI)+"/api/v2/search/?query="+q+"&page=1&count=30";
  return net.get(url,html,"",nullptr,timeout,deadline);
 }
 if(p=='M'){
  string url=string(MAPI)+"/api/manga?q="+q+"&page=1";
  return net.get(url,html,"",nullptr,timeout,deadline);
 }
 string url=p=='K'?K+"/page/1?search="+q+"&search_by=m_name":
            p=='L'?L+"/manga/?q="+q:P+"/search?q="+q;
 return net.get(url,html,"",&finalUrl,timeout,deadline);
}
template<class Client>
auto netGetImpl(Client &net,const string&url,string&dest,const string&ref,string*finalUrl,long timeout,u64 deadline,int)
 -> decltype(net.get(url,dest,ref,finalUrl,timeout,deadline),bool()){
 return net.get(url,dest,ref,finalUrl,timeout,deadline);
}
template<class Client>
bool netGetImpl(Client &net,const string&url,string&dest,const string&ref,...){
 return net.get(url,dest,ref);
}
template<class Client>
bool netGet(Client &net,const string&url,string&dest,const string&ref="",string*finalUrl=nullptr,long timeout=25L,u64 deadline=0){
 return netGetImpl(net,url,dest,ref,finalUrl,timeout,deadline,0);
}
template<class Client>
List fetchChapters(Client &net,const string&parent,const string&html,u64 deadline=0,long timeout=25L){
 const char p=providerLog(providerOf(parent));
 if(p=='I'){
  const string uuid=last(withoutSlash(parent));
  string raw;
  if(uuid.empty()||!netGet(net,I+"/chapter/getall?mangaIdentification="+uuid,raw,parent,nullptr,timeout,deadline))return {};
  return inmangaChapters(raw,parent);
 }
 if(p=='R'){
  RemangaTitleInfo info;
  if(!remangaParseTitle(html,info)||info.dir.empty()||info.branchId<=0){err=tr("No se pudo leer la respuesta.");return {};}
  vector<RemangaChapter> all;set<string>seen;
  for(long long page=1;page<=16&&!cancel&&!stop;++page){
   string raw;string url=string(RAPI)+"/api/v2/titles/chapters/?branch_id="+to_string(info.branchId)+"&ordering=-index&page="+to_string(page)+"&count=100";
   if(!netGet(net,url,raw,parent,nullptr,timeout,deadline)){if(page==1)return {};break;}
   bool more=false;vector<RemangaChapter> part;
   if(!remangaParseChapters(raw,info.dir,part,more))break;
   for(const auto &ch:part)if(seen.insert(ch.url).second)all.push_back(ch);
   if(all.size()>=4000||!more)break;
  }
  stable_sort(all.begin(),all.end(),remangaChapterLess);
  List out;
  for(const auto &ch:all)out.push_back(ch.url);
  if(out.empty()&&err.empty())err=tr("No hay capitulos gratuitos.");
  else if(!out.empty())err.clear();
  return out;
 }
 if(p=='M'){
  const string slug=mangaLibSeriesSlug(parent);
  if(slug.empty()){err=tr("No se pudo leer la respuesta.");return {};}
  string raw;
  const string url=string(MAPI)+"/api/manga/"+remangaEncode(slug)+"/chapters";
  if(!netGet(net,url,raw,parent,nullptr,timeout,deadline))return {};
  vector<MangaLibChapter> all,part;bool more=false;
  if(!mangaLibParseChapters(raw,slug,part,more)){err=tr("No se pudo leer la respuesta.");return {};}
  all=part;
  stable_sort(all.begin(),all.end(),mangaLibChapterLess);
  List out;
  for(const auto &ch:all){if(out.size()>=4000)break;out.push_back(ch.url);}
  if(out.empty()&&err.empty())err=tr("No hay capitulos gratuitos.");
  else if(!out.empty())err.clear();
  return out;
 }
 return links(html,base(parent),parent);
}
template<class Client>
List fetchPages(Client &net,const string&chapter,const string&html,u64 deadline=0,long timeout=25L){
 const char p=providerOf(chapter);
 if(p=='I'){
  const string id=inmangaChapterId(chapter);
  if(id.empty())return {};
  string controls;
  if(!netGet(net,inmangaControlsUrl(chapter),controls,chapter,nullptr,timeout,deadline))return {};
  return inmangaPageUrls(controls,html,chapter);
 }
 if(p=='R'){
  List out;
  if(!remangaParsePages(html,out)){
   long long cid=0;
   if(remangaChapterLocked(html,cid))err=tr("Contenido de pago no disponible.");
   else if(err.empty())err=tr("No se pudo abrir el capitulo.");
   return {};
  }
  err.clear();
  return out;
 }
 if(p=='M'){
  List out;
  const string slug=mangaLibSeriesSlug(chapter);
  if(!mangaLibParsePages(html,slug,out)){
   long long cid=0;
   if(mangaLibChapterLocked(html,cid))err=tr("Contenido de pago no disponible.");
   else if(err.empty())err=tr("No se pudo abrir el capitulo.");
   return {};
  }
  err.clear();
  return out;
 }
 return pages(html,base(chapter));
}
static unsigned filenameHash(const string&chapter){
 unsigned hash=2166136261u;for(unsigned char c:chapter)hash=(hash^c)*16777619u;
 return hash;
}
string filename(string parent,string chapter){
 const unsigned hash=filenameHash(chapter);
 char suffix[25];snprintf(suffix,sizeof suffix," %c-%08x.cbz",providerLog(providerOf(parent)),hash);
 string s=pretty(last(parent)).substr(0,42)+" - "+num(chapter).substr(0,15);
 for(char&c:s)if(!isalnum((unsigned char)c)&&c!='-'&&c!=' '&&c!='.')c='_';
 return s+suffix;
}
bool exists(string file){return access((paths::GetBookDir()+"/"+file).c_str(),F_OK)==0;}
// R10: an existing chapter is skipped only when it is a complete CBZ. A zero
// byte or truncated leftover is treated as incomplete and never trusted.
static bool downloadCompleteFile(const string&file){
 const string full=paths::GetBookDir()+"/"+file;
 struct stat st;
 if(stat(full.c_str(),&st)!=0||st.st_size<=0)return false;
#ifdef __3DS__
 std::vector<CbzPageEntry> entries;
 if(!IndexCbzArchiveEntries(full,&entries)||entries.empty())return false;
#endif
 return true;
}
struct DownloadResult{
 bool ok=false;
 bool cancelled=false;
 bool transient=false;
 bool retryFreshUrls=false;
 int pages=0;
 int writtenPages=0;
 uint64_t bytes=0;
 uint64_t zipBytes=0;
 uint32_t zipEntries=0;
 uint64_t resolveMs=0;
 uint64_t netMs=0;
 uint64_t validateMs=0;
 uint64_t crcMs=0;
 uint64_t writeMs=0;
 uint64_t writeBytes=0;
 uint64_t maxWriteCallMs=0;
 uint64_t maxWriteCallBytes=0;
 uint64_t flushMs=0;
 uint64_t syncMs=0;
 uint64_t closeMs=0;
 uint64_t verifyMs=0;
 uint64_t renameMs=0;
 uint64_t writerWaitMs=0;
 uint64_t drainWaitMs=0;
 uint64_t uiMs=0;
 uint64_t totalMs=0;
 uint64_t ramPeakKiB=0;
 uint32_t writeCalls=0;
 int retries=0;
 int newConns=0;
 int reusedConns=0;
 int inFlight=1;
 bool usedPipeline=false;
 bool usedCache=false;
 uint32_t seeks=0;
 const char* failStage="ok";
 int failErrno=0;
 int failPage=-1;
};
struct DownloadProgressInfo{
 bool active=false;
 bool visualStarted=false;
 string parent;
 int chapterIndex=0;
 int chapterTotal=0;
 multidownload::ProgressState progress;
 string status;
};
static bool loadPageIndex05(const string &parent,const string &chapter,List &urls,int expected);
static uint64_t dlNowMs(){return (uint64_t)osGetTime();}
static uint64_t dlHeapUsedKiB(){
#ifdef __3DS__
 const struct mallinfo mi=mallinfo();
 return (uint64_t)(unsigned long)mi.uordblks/1024ull;
#else
 return 0;
#endif
}
// Reusable fast CBZ writer across chapters in a queue (avoids reallocating
// the 128-256 KiB write buffer on every chapter).
static fast_cbz::Writer &sharedDownloadWriter(){
 static fast_cbz::Writer w(fast_cbz::Writer::kDefaultBufferBytes,dlNowMs);
 return w;
}
static void releaseDownloadWriterBuffer(){
 sharedDownloadWriter().ReleaseBuffer();
}
// Rounded box helper lives in manga_ui.inc; forward-declared for the manager.
void box(Canvas&,int,int,int,int,int,int);
// Dedicated manager screen: current chapter, individual progress and global
// progress, completed/pending counts. Drawn without loading chapter pages.
#include "manga_nocturne_download.inc"
static void downloadManagerFrame(DownloadProgressInfo&info,const string&file,int page,int pages,size_t bytes,int percent){
 // R11C: individual bar = current chapter attempt; global bar = cumulative
 // queue progress (never resets on chapter change, retries or failures).
 if(!info.visualStarted){info.visualStarted=true;nvStart(V4Fx::Download);}
 info.progress.SetChapterPercent(percent);
 const int chapterPct=info.progress.chapterPercent;
 const int completed=info.progress.completed;
 const int failed=info.progress.failed;
 const int pending=info.progress.Pending();
 Canvas top(GFX_TOP),bot(GFX_BOTTOM);
 const bool hero=nvRenderTransferHero(info.parent,info.chapterIndex,info.chapterTotal,info.progress.GlobalPercent());
 nvDownloadPanel(top,bot,file,page,pages,bytes,info.chapterIndex,info.chapterTotal,completed,pending,failed,chapterPct,info.progress.GlobalPercent(),info.status,hero);
 gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
}
// R11C-DOWNLOAD-FINAL: helper to publish a finalized download.part atomically.
// R11C P2: a previous CBZ is MOVED to a backup before the replacement and is
// restored if the rename or the final size check fails; it is never deleted
// before the new chapter is verified in place.
static bool publishCompletedCbz(const string&chapter,const string&file,const string&tmp,uint64_t expectedBytes,uint64_t&renameMs,int&outErrno){
 const string full=paths::GetBookDir()+"/"+file;
 const string backup=full+".r11c-bak";
 const uint64_t t0=dlNowMs();
 bool haveOld=false;
 if(exists(file)){
  audit19::httpf("download_incomplete_replace file_id=%08x\n",audit19::urlId(chapter));
  remove(backup.c_str());
  errno=0;
  if(rename(full.c_str(),backup.c_str())==0){
   haveOld=true;
  }else{
   const int be=errno;
   outErrno=be;
   audit19::httpf("download_error stage=backup_old errno=%d file_id=%08x\n",be,audit19::urlId(chapter));
   err="Error al guardar el capitulo.";return false;
  }
 }
 errno=0;
 const int rc=rename(tmp.c_str(),full.c_str());
 const int re=errno;
 const uint64_t t1=dlNowMs();
 if(t1>t0)renameMs+=(t1-t0);
 if(rc!=0){
  outErrno=re;
  audit19::httpf("download_error stage=rename errno=%d file_id=%08x\n",re,audit19::urlId(chapter));
  if(haveOld&&rename(backup.c_str(),full.c_str())!=0)
   audit19::httpf("download_error stage=restore_old errno=%d file_id=%08x\n",errno,audit19::urlId(chapter));
  err="Error al guardar el capitulo.";return false;
 }
 struct stat st;memset(&st,0,sizeof st);
 errno=0;
 const int src=stat(full.c_str(),&st);
 const int se=errno;
 if(src!=0||(uint64_t)st.st_size!=expectedBytes){
  outErrno=se;
  audit19::httpf("download_error stage=published_size errno=%d size=%lld expected=%llu file_id=%08x\n",
    se,(long long)(src==0?st.st_size:-1),(unsigned long long)expectedBytes,audit19::urlId(chapter));
  // Never leave a destination of unverified size behind as if it were complete.
  if(src==0)remove(full.c_str());
  if(haveOld&&rename(backup.c_str(),full.c_str())!=0)
   audit19::httpf("download_error stage=restore_old errno=%d file_id=%08x\n",errno,audit19::urlId(chapter));
  err="Error al guardar el capitulo.";return false;
 }
 if(haveOld)remove(backup.c_str());
 return true;
}
// R11C-DOWNLOAD-FINAL: poll input quickly during curl_multi waits/final drain.
static bool pollDownloadCancel(){
 hidScanInput();
 const u32 keys=hidKeysDown();
 if(keys&KEY_B)cancel=true;
 if(downloadTouchCancel&&(keys&KEY_TOUCH)){
  touchPosition t;hidTouchRead(&t);
  if(t.py>=204)cancel=true;
 }
 if(!aptMainLoop())stop=true;
 return stop||cancel;
}
// Per-page metric emission from the writer thread (or inline commit).
struct PageLogCtx{
 char provider='?';
 int chIdx=0;
 int chTotal=0;
 int pageTotal=0;
};
static void logDownloadPageEvent(void*user,const download_pipeline::PageEvent&ev){
 if(!audit19::logging23()||!user)return;
 const PageLogCtx*c=static_cast<const PageLogCtx*>(user);
 download_metrics::PageSample ps;
 ps.provider=c->provider;ps.chapterIndex=c->chIdx;ps.chapterTotal=c->chTotal;
 ps.pageIndex=ev.index+1;ps.pageTotal=c->pageTotal;ps.result=ev.result;
 ps.httpStatus=ev.httpStatus;ps.curlCode=ev.curlCode;ps.bytes=ev.bytes;
 ps.reusedConn=ev.reusedConn;ps.activeConns=ev.activeConns;ps.retries=ev.retries;
 ps.dnsMs=ev.dnsMs;ps.connMs=ev.connMs;ps.tlsMs=ev.tlsMs;
 ps.ttfbMs=ev.ttfbMs;ps.xferMs=ev.xferMs;ps.netWallMs=ev.netWallMs;
 ps.gapMs=ev.gapMs;ps.validateMs=ev.validateMs;
 ps.crcMs=ev.crcMs;ps.writeMs=ev.writeMs;ps.procMs=ev.procMs;
 ps.writeCalls=ev.writeCalls;ps.writeBytes=ev.writeBytes;ps.writerWaitMs=ev.writerWaitMs;
 ps.totalMs=ev.totalMs;ps.ramKiB=ev.ramKiB;ps.ramPeakKiB=ev.ramPeakKiB;
 audit19::httpf("%s",download_metrics::FormatPage(ps).c_str());
}
// R11C: emits each fail_stage=count diagnostic line with chapter context.
static void logDownloadCountDiag(void*user,const char*line){
 const PageLogCtx*c=static_cast<const PageLogCtx*>(user);
 if(!c||!line||!audit19::logging23())return;
 audit19::httpf("download_count provider=%c ch=%d/%d %s\n",
   download_metrics::SafeProvider(c->provider),c->chIdx,c->chTotal,line);
}
// Explicit failure log for a chapter. Never called to hide a success path.
static void logDownloadFailure(char prov,int chIdx,int chTotal,const char*stage,const char*detail,int errNo,int written,int total,uint64_t bytes,long status=0,int curl=0){
 audit19::httpf("%s",download_metrics::FormatError(prov,chIdx,chTotal,stage,detail,errNo,written,total,bytes,status,curl).c_str());
}
// Single-line, parseable token for log fields (spaces -> '_', bounded length).
static string tokenSafe(const string&in,size_t maxLen=72){
 string out;out.reserve(in.size()<maxLen?in.size():maxLen);
 for(size_t i=0;i<in.size()&&out.size()<maxLen;++i){
  const unsigned char c=(unsigned char)in[i];
  if(c<=0x20||c>=0x7f)out.push_back('_');else out.push_back((char)c);
 }
 return out.empty()?string("none"):out;
}
// Verify the finished temporary archive before publishing:
//  - exact file size equals what the writer produced
//  - writer entry count and payload bytes match the downloaded pages
//  - the ZIP central directory re-opens with the expected page count/sizes
static bool verifyCompletedCbz(const string&tmp,int expectedPages,uint64_t expectedPayload,
                               const fast_cbz::Stats&st,const char*&reason,int&outErrno,uint64_t&verifyMs){
 const uint64_t t0=dlNowMs();
 reason="ok";outErrno=0;
 struct stat sb;memset(&sb,0,sizeof sb);
 errno=0;
 if(stat(tmp.c_str(),&sb)!=0){
  outErrno=errno;reason="stat_failed";
  audit19::httpf("download_error stage=verify detail=stat_failed errno=%d\n",errno);
  verifyMs=dlNowMs()-t0;return false;
 }
 int zipEntries=-1;
 uint64_t zipPayload=0;
#ifdef __3DS__
 std::vector<CbzPageEntry> zentries;
 const bool zipOpenOk=IndexCbzArchiveEntries(tmp,&zentries);
 if(!zipOpenOk){
  reason="zip_open_failed";
 }else{
  zipEntries=(int)zentries.size();
  for(size_t zi=0;zi<zentries.size();++zi){
   if(zentries[zi].uncompressed_size==0){reason="zip_zero_entry";break;}
   zipPayload+=(uint64_t)zentries[zi].uncompressed_size;
  }
 }
 if(!zipOpenOk||zentries.empty()){
  outErrno=0;
  audit19::httpf("download_error stage=verify detail=%s source=zip errno=0\n",reason);
  verifyMs=dlNowMs()-t0;return false;
 }
#endif
 const download_pipeline::IntegrityResult ir=download_pipeline::CheckArchiveIntegrity(
   (uint64_t)sb.st_size,(uint64_t)st.bytesWritten,st.entries,st.payloadBytes,
   expectedPages,expectedPayload,zipEntries,zipPayload);
 verifyMs=dlNowMs()-t0;
 if(!ir.ok){
  reason=ir.reason;
  audit19::httpf("download_error stage=verify detail=%s file_size=%lld expected_zip=%llu entries=%u/%d payload=%llu/%llu\n",
    reason,(long long)sb.st_size,(unsigned long long)st.bytesWritten,st.entries,expectedPages,
    (unsigned long long)st.payloadBytes,(unsigned long long)expectedPayload);
  return false;
 }
 return true;
}
// R11C-DOWNLOAD-FINAL: persistent curl_multi pipeline with zero-seek STORE CBZ.
//  - Old 3DS: 1 persistent transfer + inline sequential commit (ChapterCommitSession).
//  - New 3DS / New 2DS XL: 2 persistent transfers + bounded ordered writer thread.
//  - Every downloaded page is offered to ChapterCommitSession; overflow is held
//    and drained until accepted, then the queue is closed, the writer is joined,
//    all expected pages are verified committed, and only then is the ZIP
//    finalized, re-opened, verified and renamed. Nothing is silently dropped.
static DownloadResult downloadChapterPipeline(Network&net,const string&chapter,const string&file,DownloadProgressInfo*mgr,const string&parent,bool allowCache=true,download_pipeline::QueueMultiPool*queuePool=nullptr){
 DownloadResult res;
 const uint64_t chStart=dlNowMs();
 const char prov=providerLog(providerOf(chapter));
 const int chIdx=mgr?mgr->chapterIndex:1;
 const int chTotal=mgr?mgr->chapterTotal:1;
 if(downloadCompleteFile(file)){res.ok=true;return res;}
 if(cancel||stop){res.cancelled=true;res.failStage="cancelled";return res;}
 if(!net.init()){res.transient=true;res.failStage="net_init";logDownloadFailure(prov,chIdx,chTotal,"net_init","net_init_failed",0,0,0,0);return res;}

 const auto cfg=download_pipeline::PipelineConfig::ForDevice(deviceNew3DS,prov);
 res.inFlight=cfg.maxInFlight;
 res.usedPipeline=(cfg.maxInFlight>1||cfg.useWriterThread);

 auto showUi=[&](int pg,int pgTotal,size_t bytesNow,int pct){
  const uint64_t u0=dlNowMs();
  if(mgr)downloadManagerFrame(*mgr,file,pg,pgTotal,bytesNow,pct);
  else display("Descargando",{},0,"B  Cancelar",file+"   /   "+to_string(pg)+"/"+to_string(pgTotal)+"   /   "+to_string(bytesNow/1024)+" KiB",pct);
  const uint64_t u1=dlNowMs();
  if(u1>u0)res.uiMs+=(u1-u0);
 };

 // Step 1: resolve page URLs (check fresh 6h index cache before fetching HTML).
 List imgs;
 bool fromCache=false;
 const uint64_t res0=dlNowMs();
 if(allowCache&&!parent.empty()&&loadPageIndex05(parent,chapter,imgs,0)&&!imgs.empty()&&imgs.size()<=policy::kMaxPages){
  fromCache=true;
 }
 res.usedCache=fromCache;
 auto fetchFreshUrls=[&]()->bool{
  if(mgr){mgr->status.clear();downloadManagerFrame(*mgr,file,0,0,0,0);}
  else display("Abriendo",{},0,"B  Cancelar",file);
  string html;
  if(!net.get(chapter,html,"",nullptr,25L,0,prov)){
   res.cancelled=cancel||stop;res.transient=!res.cancelled;return false;
  }
  imgs=fetchPages(net,chapter,html);
  return true;
 };
 if(!fromCache){
  if(!fetchFreshUrls()){
   res.resolveMs=dlNowMs()-res0;
   res.failStage=res.cancelled?"cancelled":"resolve";
   if(!res.cancelled)logDownloadFailure(prov,chIdx,chTotal,"resolve","chapter_html_failed",0,0,0,0);
   return res;
  }
 }
 res.resolveMs=dlNowMs()-res0;
 res.pages=(int)imgs.size();
 if(imgs.empty()||imgs.size()>policy::kMaxPages){
  err=tr("No hay paginas compatibles. Prueba otra fuente.");res.transient=false;
  res.failStage="no_pages";logDownloadFailure(prov,chIdx,chTotal,"resolve","no_pages",0,0,(int)imgs.size(),0);
  return res;
 }

 const int totalPages=(int)imgs.size();
 const string tmp=path("download.part");
 remove(tmp.c_str()); // stale incomplete attempt from an interrupted run
 fast_cbz::Writer& writer=sharedDownloadWriter();
 download_pipeline::ChapterCommitSession session;
 download_pipeline::ChapterCommitSession::Config scfg;
 scfg.expectedPages=totalPages;
 scfg.writeBufferBytes=cfg.writeBufferBytes;
 scfg.maxReadyPages=(size_t)cfg.maxReadyPages;
 scfg.maxBufferedBytes=cfg.maxBufferedBytes;
 scfg.useWriterThread=cfg.useWriterThread;
 scfg.threadStackBytes=128u*1024u;
#ifdef __3DS__
 s32 mainPrio=0x30;
 if(R_SUCCEEDED(svcGetThreadPriority(&mainPrio,CUR_THREAD_HANDLE)))scfg.threadPriority=mainPrio;
 scfg.threadAffinity=-1; // writer may run on any available core (New 3DS)
#endif
 scfg.externalWriter=&writer;
 scfg.clockMs=dlNowMs;
 PageLogCtx pageLog;pageLog.provider=prov;pageLog.chIdx=chIdx;pageLog.chTotal=chTotal;pageLog.pageTotal=totalPages;
 scfg.onPage=&logDownloadPageEvent;scfg.pageUser=&pageLog;
 scfg.heapUsedKiB=&dlHeapUsedKiB;
 scfg.diagLine=&logDownloadCountDiag;scfg.diagUser=&pageLog;
 if(!session.Begin(tmp,scfg)){
  res.transient=false;res.failStage="open";res.failErrno=writer.LastErrno();
  err=tr("Error al crear el CBZ en la SD.");
  logDownloadFailure(prov,chIdx,chTotal,"open",writer.LastError().c_str(),writer.LastErrno(),0,totalPages,0);
  remove(tmp.c_str());
  return res;
 }
 download_pipeline::OrderedPageQueue&queue=session.Queue();

 download_pipeline::QueueMultiPool chapterPool;
 auto& pool=queuePool?*queuePool:chapterPool;
 CURLM* multi=pool.Acquire(cfg.maxInFlight);
 if(!multi){
  session.Abort();remove(tmp.c_str());
  res.transient=true;res.failStage="curl_init";
  err=tr("No se pudo iniciar la red.");
  logDownloadFailure(prov,chIdx,chTotal,"curl_init","curl_multi_init_failed",0,0,totalPages,0);
  return res;
 }

 struct Slot {
  CURL* h=nullptr;
  int pageIndex=-1;
  int attempt=0;
  string body;
  uint64_t startedMs=0;
  bool busy=false;
 };
 std::vector<Slot> slots((size_t)cfg.maxInFlight);
 const string referer=(prov=='M')?string(MSITE)+"/":chapter;
 for(size_t si=0;si<slots.size();++si){
  CURL* h=curl_easy_init();
  if(!h)break;
  curl_easy_setopt(h,CURLOPT_CAINFO,"romfs:/ca.pem");
  curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https");
  curl_easy_setopt(h,CURLOPT_REDIR_PROTOCOLS_STR,"https");
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,1L);
  curl_easy_setopt(h,CURLOPT_MAXREDIRS,4L);
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,cfg.connectTimeoutMs);
  curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,cfg.transferTimeoutMs);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,cfg.lowSpeedLimit);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,cfg.lowSpeedTimeSec);
  curl_easy_setopt(h,CURLOPT_DNS_CACHE_TIMEOUT,300L);
  curl_easy_setopt(h,CURLOPT_BUFFERSIZE,cfg.curlBufferBytes);
  curl_easy_setopt(h,CURLOPT_TCP_NODELAY,1L);
  curl_easy_setopt(h,CURLOPT_TCP_KEEPALIVE,1L);
  curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(h,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4);
  curl_easy_setopt(h,CURLOPT_USERAGENT,"Manga3DS/0.2.0-R08F-FINAL (manga-cli)");
  curl_easy_setopt(h,CURLOPT_ACCEPT_ENCODING,"gzip, deflate");
  curl_easy_setopt(h,CURLOPT_REFERER,referer.c_str());
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive);
  curl_easy_setopt(h,CURLOPT_NOPROGRESS,1L);
  manga_online::AttachShare(h);
  slots[si].h=h;
 }

 // Ensure at least one curl handle initialized cleanly.
 int usableHandles=0;
 for(const auto& s:slots)if(s.h)++usableHandles;
 if(usableHandles==0){
  pool.Reset();session.Abort();remove(tmp.c_str());
  res.transient=true;res.failStage="curl_init";
  err=tr("No se pudo iniciar la red.");
  logDownloadFailure(prov,chIdx,chTotal,"curl_init","no_curl_handles",0,0,totalPages,0);
  return res;
 }

 std::vector<uint8_t> attempts((size_t)totalPages,0);
 std::vector<uint64_t> retryAfterMs((size_t)totalPages,0);
 std::vector<uint8_t> launched((size_t)totalPages,0);
 int pendingPages=totalPages;
 size_t totalBytes=0;
 int activeCount=0;
 uint64_t lastUiMs=0;
 uint64_t lastFinishMs=dlNowMs();
 bool ok=true;

 auto captureWriterFailure=[&](){
  res.transient=false;
  res.failStage=session.FailStageNameNow();
  res.failErrno=session.FailErrnoNow();
  res.writtenPages=session.CommittedPages();
  const char*stage=res.failStage;
  if(string(stage)=="write")err="Error de escritura. Comprueba la SD.";
  else if(string(stage)=="finish")err="No se pudo cerrar el archivo.";
  else if(string(stage)=="drain"||string(stage)=="count")err="El capitulo quedo incompleto. Comprueba la SD.";
  else err="No se pudo escribir el capitulo.";
  logDownloadFailure(prov,chIdx,chTotal,stage,"writer_failed",res.failErrno,
    session.CommittedPages(),totalPages,totalBytes);
 };

 auto findNextPageToLaunch=[&](uint64_t now)->int{
  const int nextWrite=queue.NextIndex();
  // Prefer the earliest unfinished page so the ordered writer rarely waits.
  for(int i=nextWrite;i<totalPages;++i){
   if(launched[(size_t)i])continue;
   if(retryAfterMs[(size_t)i]>now)continue;
   // If we have held pages and are at memory cap, only allow launching the
   // exact head page needed by the writer.
   if(!session.HeldEmpty()&&i!=nextWrite)return -1;
   return i;
  }
  return -1;
 };

 showUi(0,totalPages,0,0);
 lastUiMs=dlNowMs();

 while(ok&&pendingPages>0){
  if(pollDownloadCancel()){res.cancelled=true;ok=false;res.failStage="cancelled";break;}
  if(session.WriterFailed()){ok=false;captureWriterFailure();break;}

  const uint64_t now=dlNowMs();
  session.Poll();

  // Launch available transfers respecting maxInFlight and memory bound.
  const size_t heldBytes=session.HeldBytes();
  for(auto& slot:slots){
   if(!slot.h||slot.busy)continue;
   const int nextPage=findNextPageToLaunch(now);
   if(nextPage<0||!queue.CanLaunch(nextPage,heldBytes))break;
   slot.pageIndex=nextPage;
   slot.attempt=(int)attempts[(size_t)nextPage];
   slot.body.clear();
   slot.startedMs=dlNowMs();
   slot.busy=true;
   launched[(size_t)nextPage]=1;
   curl_easy_setopt(slot.h,CURLOPT_URL,imgs[(size_t)nextPage].c_str());
   curl_easy_setopt(slot.h,CURLOPT_WRITEDATA,&slot.body);
   const CURLMcode added=curl_multi_add_handle(multi,slot.h);
   if(added!=CURLM_OK){
    slot.busy=false;slot.pageIndex=-1;launched[(size_t)nextPage]=0;
    ok=false;res.transient=true;res.failStage="curl_multi_add";
    err=tr("No se pudo iniciar la red.");
    logDownloadFailure(prov,chIdx,chTotal,"curl_multi_add",curl_multi_strerror(added),0,
      session.CommittedPages(),totalPages,totalBytes);
    break;
   }
   ++activeCount;
  }
  if(!ok)break;

  int running=0;
  const CURLMcode mc=curl_multi_perform(multi,&running);
  if(mc!=CURLM_OK){
   ok=false;res.transient=true;res.failStage="curl_multi";
   err=tr("No se pudo iniciar la red.");
   logDownloadFailure(prov,chIdx,chTotal,"curl_multi",curl_multi_strerror(mc),0,
     session.CommittedPages(),totalPages,totalBytes);
   break;
  }

  int msgsLeft=0;
  CURLMsg* msg=nullptr;
  while((msg=curl_multi_info_read(multi,&msgsLeft))){
   if(msg->msg!=CURLMSG_DONE)continue;
   CURL* eh=msg->easy_handle;
   const CURLcode rc=msg->data.result;
   Slot* s=nullptr;
   for(auto& cand:slots)if(cand.h==eh){s=&cand;break;}
   const bool ownsHandle=s&&s->busy&&s->pageIndex>=0&&s->pageIndex<totalPages;
   const CURLMcode removed=ownsHandle?curl_multi_remove_handle(multi,eh):CURLM_BAD_EASY_HANDLE;
   if(removed!=CURLM_OK){
    ok=false;res.transient=true;res.failStage="curl_multi_remove";
    err=tr("No se pudo iniciar la red.");
    logDownloadFailure(prov,chIdx,chTotal,"curl_multi_remove",ownsHandle?curl_multi_strerror(removed):"unexpected_handle",0,
      session.CommittedPages(),totalPages,totalBytes);
    break;
   }
   const int pg=s->pageIndex;
   const uint64_t doneMs=dlNowMs();
   const uint64_t wallMs=(doneMs>s->startedMs)?(doneMs-s->startedMs):0;
   const uint64_t gapMs=(s->startedMs>lastFinishMs)?(s->startedMs-lastFinishMs):0;
   lastFinishMs=doneMs;
   res.netMs+=wallMs;

   long status=0,newConns=0,redirects=0;
   double dns=0,tcp=0,tls=0,first=0,total=0;
   curl_easy_getinfo(eh,CURLINFO_RESPONSE_CODE,&status);
   curl_easy_getinfo(eh,CURLINFO_NAMELOOKUP_TIME,&dns);
   curl_easy_getinfo(eh,CURLINFO_CONNECT_TIME,&tcp);
   curl_easy_getinfo(eh,CURLINFO_APPCONNECT_TIME,&tls);
   curl_easy_getinfo(eh,CURLINFO_STARTTRANSFER_TIME,&first);
   curl_easy_getinfo(eh,CURLINFO_TOTAL_TIME,&total);
   curl_easy_getinfo(eh,CURLINFO_NUM_CONNECTS,&newConns);
   curl_easy_getinfo(eh,CURLINFO_REDIRECT_COUNT,&redirects);

   const bool reqOk=(rc==CURLE_OK&&status==200&&!s->body.empty());
   const bool isReused=(newConns==0&&reqOk);
   if(newConns>0)res.newConns+=(int)newConns;
   else if(reqOk)res.reusedConns+=1;
   manga_net::RecordHttp((uint64_t)s->body.size(),newConns,redirects,
     rc==CURLE_OPERATION_TIMEDOUT,s->attempt>0,
     long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
     reqOk,rc==CURLE_ABORTED_BY_CALLBACK);

   s->busy=false;
   s->pageIndex=-1;
   --activeCount;

   if(!reqOk){
    attempts[(size_t)pg]+=1;
    if(download_pipeline::ShouldRetryPage((int)attempts[(size_t)pg],(int)rc,status,cancel||stop)){
     launched[(size_t)pg]=0;
     retryAfterMs[(size_t)pg]=doneMs+download_pipeline::PageRetryBackoffMs((int)attempts[(size_t)pg],status);
     ++res.retries;
     s->body.clear();
     continue;
    }
    ok=false;
    res.cancelled=cancel||stop;
    res.transient=!res.cancelled&&(download_pipeline::IsTransientCurlError((int)rc)||
      download_pipeline::IsTransientHttpStatus(status));
    if(!res.cancelled){
     res.failStage="http";res.failPage=pg;res.failErrno=(int)rc;
     if(rc!=CURLE_OK)err=tr("Red: ")+curl_easy_strerror(rc)+" ("+to_string((int)rc)+")";
     else err="HTTP "+to_string(status)+tr(" / respuesta vacia o bloqueada");
     // A 401/403/404/410 or stale signed URL may be fixed by fresh HTML once.
     res.retryFreshUrls=res.usedCache&&(status==401||status==403||status==404||status==410);
     logDownloadFailure(prov,chIdx,chTotal,"http",rc!=CURLE_OK?"curl_error":"http_status",
       (int)rc,session.CommittedPages(),totalPages,totalBytes,status,(int)rc);
    }
    if(audit19::logging23()){
     download_metrics::PageSample ps;
     ps.provider=prov;ps.chapterIndex=chIdx;ps.chapterTotal=chTotal;
     ps.pageIndex=pg+1;ps.pageTotal=totalPages;ps.result=res.cancelled?"cancel":"http";
     ps.httpStatus=status;ps.curlCode=(int)rc;ps.bytes=s->body.size();
     ps.reusedConn=isReused;ps.activeConns=max(1,activeCount+1);ps.retries=(int)attempts[(size_t)pg];
     ps.dnsMs=(uint64_t)max(0L,long(dns*1000));ps.connMs=(uint64_t)max(0L,long(tcp*1000));
     ps.tlsMs=(uint64_t)max(0L,long(tls*1000));ps.ttfbMs=(uint64_t)max(0L,long(first*1000));
     ps.xferMs=(total>first&&first>0)?(uint64_t)long((total-first)*1000):0;
     ps.netWallMs=wallMs;ps.gapMs=gapMs;ps.totalMs=wallMs;
     ps.ramKiB=dlHeapUsedKiB();
     if(ps.ramKiB>res.ramPeakKiB)res.ramPeakKiB=ps.ramKiB;
     audit19::httpf("%s",download_metrics::FormatPage(ps).c_str());
    }
    s->body.clear();
    break;
   }

   // Fast zero-decode image validation.
   const uint64_t v0=dlNowMs();
   const unsigned char* raw=reinterpret_cast<const unsigned char*>(s->body.data());
   const bool jpg=starts(s->body,"\xff\xd8\xff");
   const bool png=starts(s->body,"\x89PNG\r\n\x1a\n");
   const bool validImg=m3::imageCompleteBytes(raw,s->body.size());
   const uint64_t v1=dlNowMs();
   const uint64_t valMs=(v1>v0)?(v1-v0):0;
   res.validateMs+=valMs;
   if(!validImg){
    ok=false;
    err=tr("Pagina ")+to_string(pg+1)+tr(" sin imagen compatible. Prueba otra fuente.");
    res.transient=false;res.failStage="invalid_image";res.failPage=pg;
    res.retryFreshUrls=res.usedCache;
    logDownloadFailure(prov,chIdx,chTotal,"invalid_image","incomplete_image",0,
      session.CommittedPages(),totalPages,totalBytes,status,(int)rc);
    if(audit19::logging23()){
     download_metrics::PageSample ps;
     ps.provider=prov;ps.chapterIndex=chIdx;ps.chapterTotal=chTotal;
     ps.pageIndex=pg+1;ps.pageTotal=totalPages;ps.result="invalid_image";
     ps.httpStatus=status;ps.curlCode=(int)rc;ps.bytes=s->body.size();
     ps.reusedConn=isReused;ps.activeConns=max(1,activeCount+1);ps.retries=(int)attempts[(size_t)pg];
     ps.netWallMs=wallMs;ps.validateMs=valMs;ps.totalMs=wallMs+valMs;
     ps.ramKiB=dlHeapUsedKiB();
     audit19::httpf("%s",download_metrics::FormatPage(ps).c_str());
    }
    s->body.clear();
    break;
   }

   totalBytes+=s->body.size();
   if(totalBytes>policy::kMaxDownloadBytes){
    ok=false;err="Capitulo mayor de 512 MiB.";res.transient=false;
    res.failStage="size";res.failPage=pg;
    logDownloadFailure(prov,chIdx,chTotal,"size","chapter_over_512mib",0,
      session.CommittedPages(),totalPages,totalBytes);
    s->body.clear();
    break;
   }

   download_pipeline::ReadyPage rp;
   rp.index=pg;
   rp.data.swap(s->body);
   char name[24];snprintf(name,sizeof name,"%04u.%s",(unsigned)(pg+1),jpg?"jpg":png?"png":"webp");
   rp.entryName=name;
   rp.httpStatus=status;rp.curlCode=(int)rc;rp.reusedConn=isReused;
   rp.activeConns=max(1,activeCount+1);rp.retries=(int)attempts[(size_t)pg];
   rp.dnsMs=(uint64_t)max(0L,long(dns*1000));
   rp.connMs=(uint64_t)max(0L,long(tcp*1000));
   rp.tlsMs=(uint64_t)max(0L,long(tls*1000));
   rp.ttfbMs=(uint64_t)max(0L,long(first*1000));
   rp.xferMs=(total>first&&first>0)?(uint64_t)long((total-first)*1000):0;
   rp.netWallMs=wallMs;rp.validateMs=valMs;rp.gapMs=gapMs;
   rp.enqueuedAtMs=doneMs;

   --pendingPages;
   if(!session.OfferPage(std::move(rp))){
    ok=false;err="Error de escritura. Comprueba la SD.";res.transient=false;
    res.failStage=session.FailStageNameNow();
    res.failErrno=session.FailErrnoNow();
    logDownloadFailure(prov,chIdx,chTotal,res.failStage,"offer_page_rejected",res.failErrno,
      session.CommittedPages(),totalPages,totalBytes,status,(int)rc);
    break;
   }
   const uint64_t curRam=dlHeapUsedKiB();
   if(curRam>res.ramPeakKiB)res.ramPeakKiB=curRam;
   if(session.PeakRamKiB()>res.ramPeakKiB)res.ramPeakKiB=session.PeakRamKiB();
   if(!session.UsesWriterThread())session.Poll();
  }

  // Throttled UI update (~120 ms) so transfers never stall waiting on VBlank.
  const uint64_t uiNow=dlNowMs();
  if(ok&&(uiNow-lastUiMs>=120||pendingPages==0)){
   const int doneCnt=totalPages-pendingPages;
   showUi(doneCnt,totalPages,totalBytes,totalPages>0?(100*doneCnt/totalPages):0);
   lastUiMs=uiNow;
  }

  if(ok&&pendingPages>0){
   if(activeCount>0){
    int numfds=0;
    curl_multi_wait(multi,nullptr,0,30,&numfds);
    if(numfds==0)svcSleepThread(5000000LL);
   }else{
    // At least one handle exists, but do not spin when the writer is
    // backpressured or an earlier page is waiting for its retry deadline.
    const int eligible=findNextPageToLaunch(dlNowMs());
    const bool memoryBlocked=eligible>=0&&!queue.CanLaunch(eligible,session.HeldBytes());
    const int idleMs=download_pipeline::IdleLaunchDelayMs(usableHandles>0,memoryBlocked,eligible);
    if(idleMs>0)svcSleepThread((s64)idleMs*1000000LL);
   }
  }
 }

 // Remove every chapter-owned easy handle before releasing it. Only a
 // completely successful, detached chapter may leave connections in a queue.
 bool detached=true;
 for(auto& slot:slots){
  if(slot.h&&curl_multi_remove_handle(multi,slot.h)!=CURLM_OK)detached=false;
 }
 if(!detached){
  ok=false;res.transient=true;res.failStage="curl_multi_cleanup";
  err=tr("No se pudo iniciar la red.");
  logDownloadFailure(prov,chIdx,chTotal,"curl_multi_cleanup","detach_failed",0,
    session.CommittedPages(),totalPages,totalBytes);
  // libcurl cleanup detaches associated easy handles; never leave an
  // unhealthy multi in the queue, or destroy easy handles while attached.
  pool.Reset();
 }
 for(auto& slot:slots){
  if(slot.h){curl_easy_cleanup(slot.h);slot.h=nullptr;}
  slot.busy=false;
  string().swap(slot.body);
 }
 if(!ok||res.cancelled||!queuePool)pool.Reset();

 if(ok&&!res.cancelled){
  // Drain every held page into the queue, close it, join the writer thread,
  // verify all expected pages were committed and finalize the ZIP.
  download_pipeline::ChapterCommitSession::Result sres=session.Finalize(&pollDownloadCancel);
  res.writtenPages=sres.writtenPages;
  res.crcMs=sres.stats.crcMs;
  res.writeMs=sres.stats.writeMs;
  res.flushMs=sres.stats.flushMs;
  res.syncMs=sres.stats.syncMs;
  res.closeMs=sres.stats.closeMs;
  res.seeks=sres.stats.seeks;
  res.writeCalls=sres.stats.writeCalls;
  res.writeBytes=sres.stats.writeBytes;
  res.maxWriteCallMs=sres.stats.maxWriteCallMs;
  res.maxWriteCallBytes=sres.stats.maxWriteCallBytes;
  res.writerWaitMs=sres.writerWaitMs;
  res.drainWaitMs=sres.drainWaitMs;
  res.zipBytes=sres.stats.bytesWritten;
  res.zipEntries=sres.stats.entries;
  if(sres.cancelled){
   res.cancelled=true;ok=false;res.failStage="cancelled";
   err=tr("Descarga cancelada.");
  }else if(!sres.ok){
   ok=false;res.transient=false;
   res.failStage=sres.failStage;
   res.failErrno=sres.failErrno;
   res.failPage=sres.failPage;
   const string stage(sres.failStage?sres.failStage:"unknown");
   if(stage=="write")err="Error de escritura. Comprueba la SD.";
   else if(stage=="finish")err="No se pudo cerrar el archivo.";
   else if(stage=="drain"||stage=="count")err="El capitulo quedo incompleto. Comprueba la SD.";
   else err="No se pudo escribir el capitulo.";
   const string detail=(!sres.writeError.empty()?sres.writeError+"|":"")+
                       (!sres.writeSubStage.empty()?sres.writeSubStage:"failed");
   logDownloadFailure(prov,chIdx,chTotal,res.failStage,detail.c_str(),res.failErrno,
     sres.writtenPages,totalPages,totalBytes);
  }
  if(ok&&!res.cancelled){
   const char* reason="ok";int verr=0;
   if(!verifyCompletedCbz(tmp,totalPages,(uint64_t)totalBytes,sres.stats,reason,verr,res.verifyMs)){
    ok=false;res.transient=false;res.failStage="verify";res.failErrno=verr;
    res.failPage=session.FirstMissingPage();
    err="El CBZ descargado no supero la verificacion.";
    logDownloadFailure(prov,chIdx,chTotal,"verify",reason,verr,
      sres.writtenPages,totalPages,totalBytes);
   }else if(!publishCompletedCbz(chapter,file,tmp,sres.stats.bytesWritten,res.renameMs,verr)){
    ok=false;res.transient=false;res.failStage="publish";res.failErrno=verr;
    err="Error al guardar el capitulo.";
    logDownloadFailure(prov,chIdx,chTotal,"publish","rename_or_size_failed",verr,
      sres.writtenPages,totalPages,totalBytes);
   }
  }
 }else{
  session.Abort();
 }
 if(!ok||res.cancelled)remove(tmp.c_str());

 res.bytes=totalBytes;
 res.ok=ok&&!res.cancelled;
 if(!res.ok)pool.Reset(); // includes verify/publish/cancel in final drain
 res.totalMs=dlNowMs()-chStart;

 if(audit19::logging23()){
  download_metrics::ChapterSummary cs;
  cs.provider=prov;cs.chapterIndex=chIdx;cs.chapterTotal=chTotal;
  cs.pages=totalPages;cs.writtenPages=res.writtenPages;cs.bytes=totalBytes;
  cs.zipBytes=res.zipBytes;cs.zipEntries=res.zipEntries;
  cs.mode=session.UsesWriterThread()?"pipe2":(cfg.maxInFlight>1?"multi2":"seq");
  cs.inFlight=cfg.maxInFlight;cs.attempts=1;cs.retries=res.retries;
  cs.cancels=res.cancelled?1:0;cs.newConns=res.newConns;cs.reusedConns=res.reusedConns;
  cs.seeks=res.seeks;cs.resolveMs=res.resolveMs;cs.netMs=res.netMs;
  cs.validateMs=res.validateMs;cs.crcMs=res.crcMs;cs.writeMs=res.writeMs;
  cs.writeCalls=res.writeCalls;cs.writeBytes=res.writeBytes;
  cs.maxWriteCallMs=res.maxWriteCallMs;cs.maxWriteCallBytes=res.maxWriteCallBytes;
  cs.flushMs=res.flushMs;cs.syncMs=res.syncMs;cs.closeMs=res.closeMs;
  cs.verifyMs=res.verifyMs;cs.renameMs=res.renameMs;
  cs.writerWaitMs=res.writerWaitMs;cs.drainWaitMs=res.drainWaitMs;
  cs.uiMs=res.uiMs;cs.totalMs=res.totalMs;cs.ramPeakKiB=res.ramPeakKiB;
  cs.failStage=res.failStage?res.failStage:"ok";
  cs.failErrno=res.failErrno;cs.failPage=res.failPage;
  audit19::httpf("%s",download_metrics::FormatChapter(cs).c_str());
 }
 return res;
}
// Shared single-chapter engine used by single download and the R10/R11 queue.
// Real Network uses the bounded zero-seek pipeline; mock test clients fall
// back to the sequential FastCbzWriter loop.
template<class Client>
DownloadResult downloadImpl(Client&net,const string&chapter,const string&file,DownloadProgressInfo*mgr,const string&parent=""){
 DownloadResult res;
 if(downloadCompleteFile(file)){res.ok=true;return res;}
 if(cancel||stop){res.cancelled=true;res.failStage="cancelled";return res;}
 const char prov=providerLog(providerOf(chapter));
 if(mgr){mgr->status.clear();downloadManagerFrame(*mgr,file,0,0,0,0);}
 else display("Abriendo",{},0,"B  Cancelar",file);
 string html;if(!net.get(chapter,html)){res.cancelled=cancel||stop;res.transient=!res.cancelled;res.failStage=res.cancelled?"cancelled":"resolve";return res;}
 List imgs=fetchPages(net,chapter,html);
 (void)parent;
 res.pages=(int)imgs.size();
 if(imgs.empty()||imgs.size()>policy::kMaxPages){err=tr("No hay paginas compatibles. Prueba otra fuente.");res.transient=false;res.failStage="no_pages";return res;}
 string tmp=path("download.part");
 remove(tmp.c_str());
 fast_cbz::Writer& writer=sharedDownloadWriter();
 writer.SetBufferSize(deviceNew3DS?256u*1024u:128u*1024u);
 writer.SetClock(dlNowMs);
 if(!writer.Open(tmp)){err=tr("Error al crear el CBZ en la SD.");res.failStage="open";res.failErrno=writer.LastErrno();res.transient=false;return res;}
 string data;bool ok=true;size_t total=0;
 for(unsigned i=0;i<imgs.size();i++){
  if(cancel||stop){res.cancelled=true;ok=false;break;}
  if(mgr)downloadManagerFrame(*mgr,file,i+1,(int)imgs.size(),total,100*(int)i/(int)imgs.size());
  else display("Descargando",{},0,"B  Cancelar",file+"   /   "+to_string(i+1)+"/"+to_string(imgs.size())+"   /   "+to_string(total/1024)+" KiB",100*i/imgs.size());
  if(!net.get(imgs[i],data,chapter)&&!net.get(imgs[i],data,chapter)){
   ok=false;res.cancelled=cancel||stop;res.transient=!res.cancelled;
   res.failStage=res.cancelled?"cancelled":"http";res.failPage=(int)i;
   if(res.cancelled)audit19::eventf("download_cancel",(int)i,"total=%d",(int)imgs.size());
   else audit19::eventf("download_error",(int)i,"total=%d reason=http",(int)imgs.size());
   audit19::httpf("download_page provider=%c page=%d/%d result=%s\n",prov,(int)i+1,(int)imgs.size(),res.cancelled?"cancel":"http");
   break;
  }
  const unsigned char*raw=(const unsigned char*)data.data();
  bool jpg=starts(data,"\xff\xd8\xff"),png=starts(data,"\x89PNG\r\n\x1a\n");
  if(!m3::imageCompleteBytes(raw,data.size())){err=tr("Pagina ")+to_string(i+1)+tr(" sin imagen compatible. Prueba otra fuente.");audit19::eventf("download_error",(int)i,"total=%d reason=invalid_image",(int)imgs.size());audit19::httpf("download_page provider=%c page=%d/%d result=invalid_image\n",prov,(int)i+1,(int)imgs.size());res.transient=false;res.failStage="invalid_image";res.failPage=(int)i;ok=false;break;}
  total+=data.size();if(total>policy::kMaxDownloadBytes){err="Capitulo mayor de 512 MiB.";res.transient=false;ok=false;res.failStage="size";res.failPage=(int)i;break;}
  char name[24];snprintf(name,sizeof name,"%04u.%s",i+1,jpg?"jpg":png?"png":"webp");
  if(!writer.AddStoredFile(name,raw,data.size())){ok=false;err="Error de escritura. Comprueba la SD.";res.transient=false;res.failStage="write";res.failErrno=writer.LastErrno();res.failPage=(int)i;break;}
 }
 res.writtenPages=0;
 int perr=0;
 if(ok&&!res.cancelled){
  if(!writer.Finish(true)){
   ok=false;err="No se pudo cerrar el archivo.";res.transient=false;
   res.failStage="finish";res.failErrno=writer.LastErrno();
   logDownloadFailure(prov,1,1,"finish",writer.LastError().c_str(),writer.LastErrno(),0,(int)imgs.size(),total);
  }else{
   res.writtenPages=(int)imgs.size();
   res.writeCalls=writer.GetStats().writeCalls;
   res.writeBytes=writer.GetStats().writeBytes;
   res.flushMs=writer.GetStats().flushMs;
   res.syncMs=writer.GetStats().syncMs;
   res.closeMs=writer.GetStats().closeMs;
   res.seeks=writer.GetStats().seeks;
   res.zipBytes=writer.GetStats().bytesWritten;
   res.zipEntries=writer.GetStats().entries;
   res.crcMs=writer.GetStats().crcMs;
   res.writeMs=writer.GetStats().writeMs;
   const char*reason="ok";
   if(!verifyCompletedCbz(tmp,(int)imgs.size(),(uint64_t)total,writer.GetStats(),reason,perr,res.verifyMs)){
    ok=false;res.transient=false;res.failStage="verify";res.failErrno=perr;
    err="El CBZ descargado no supero la verificacion.";
    logDownloadFailure(prov,1,1,"verify",reason,perr,(int)imgs.size(),(int)imgs.size(),total);
   }
  }
 }else{
  writer.Abort();
 }
 if(ok&&!res.cancelled){
  if(!publishCompletedCbz(chapter,file,tmp,writer.GetStats().bytesWritten,res.renameMs,perr)){ok=false;res.transient=false;res.failStage="publish";res.failErrno=perr;}
 }
 if(!ok||res.cancelled)remove(tmp.c_str());
 res.ok=ok&&!res.cancelled;
 res.bytes=total;
 return res;
}
static inline DownloadResult downloadImpl(Network&net,const string&chapter,const string&file,DownloadProgressInfo*mgr,const string&parent="",download_pipeline::QueueMultiPool*queuePool=nullptr){
 DownloadResult r=downloadChapterPipeline(net,chapter,file,mgr,parent,true,queuePool);
 if(queuePool&&!r.ok)queuePool->Reset(); // failures before pool acquisition too
 // If a cached page-URL index was stale (403/404/invalid image), retry once
 // with a fresh HTML fetch before treating the chapter as failed. Writer,
 // verification and publish failures are permanent and never retried.
 if(r.usedCache&&r.retryFreshUrls&&!r.ok&&!r.cancelled&&!r.transient&&!parent.empty()){
  r=downloadChapterPipeline(net,chapter,file,mgr,parent,false,queuePool);
  if(queuePool&&!r.ok)queuePool->Reset();
 }
 if(!mgr)releaseDownloadWriterBuffer();
 return r;
}
template<class Client> bool download(Client&net,string chapter,string file,const string&parent=""){
 return downloadImpl(net,chapter,file,nullptr,parent).ok;
}
// Only reuse this snapshot on the first menu frame after reading. Refresh
// on normal navigation and invalidate it after any library mutation.
static List previousFiles05;
static bool haveFiles05=false;
List local(bool *complete=nullptr){
 // A caller reconciling persistence needs a real, complete scan, not cache.
 if(complete)*complete=false;
 if(!complete&&manga_reader::options().returning&&haveFiles05)return previousFiles05;
 List out;DIR*d=opendir(paths::GetBookDir().c_str());if(!d){haveFiles05=false;return out;}
 bool good=true;
 for(;;){
  errno=0;auto e=readdir(d);
  if(!e){good=errno==0;break;}
  string s=e->d_name;if(sddelete::SafeCbzBasename(s))out.push_back(s);
 }
 if(closedir(d)!=0)good=false;
 if(complete)*complete=good;
 sort(out.begin(),out.end());
 size_t bytes=0;for(auto &file:out)bytes+=file.size()+48;
 haveFiles05=good&&bytes<=65536;
 if(haveFiles05)previousFiles05=out;else List().swap(previousFiles05);
 return out;
}
string nameOf(string s){
 char p=providerOf(s);
 string title=pretty(p=='I'?seriesIdSlug(s):last(s));
 if(p=='K'||p=='P')title=pretty(last(s));
 return "["+providerLang(s)+"] "+providerLabel(s)+" - "+title;
}
#include "manga_ui.inc"
// ---- R08E unified library adapter (atomic SD writes, migration at boot) ----
struct SdLibraryFs : mig::Fs {
 bool exists(const string&n) override { FILE*f=fopen(path(n).c_str(),"rb"); if(!f)return false; fclose(f); return true; }
 string read(const string&n) override {
  string out;FILE*f=fopen(path(n).c_str(),"rb");if(!f)return out;
  char buf[2048];size_t r;while((r=fread(buf,1,sizeof buf,f))>0)out.append(buf,r);
  fclose(f);return out;
 }
 bool writeAtomic(const string&n,const string&c) override {
  const string file=path(n);
  const bool intermediate=n.size()>4&&n.compare(n.size()-4,4,".new")==0;
  if(intermediate)return writeSyncedText(file,c);
  return atomicReplace(file,c);
 }
 bool remove(const string&n) override { return std::remove(path(n).c_str())==0; }
};
static bool saveUnifiedLibrary();
static void initUnifiedLibrary(){
 if(libraryReady)return;
 SdLibraryFs fs;
 mig::LegacyInputs in;
 auto hist=load("history"),saved=load("saved");
 for(const auto&u:hist){
  if(starts(u,"https://"))in.history.push_back(u);
  else {List ref=load("ref"+idof(u));if(!ref.empty())in.history.push_back(ref.front());}
 }
 for(const auto&u:saved)in.saved.push_back(u);
 bool filesComplete=false;List files=local(&filesComplete);
 // The download owner and chapter are fields of the same ref record.
 // Keep a small, bounded startup-only lookup of successfully read primary
 // refs for the later directory sweep; never suppress fallback recovery.
 map<string,string> primaryRefs;
 size_t primaryRefBytes=0;
 for(const auto&f:files){
  const string key="ref"+idof(f);
  bool primaryComplete=false;auto ref=load(key,&primaryComplete);
  auto oldOwner=owners.find(f);
  if(oldOwner==owners.end())oldOwner=owners.emplace(f,ref.empty()?f:ref.front()).first;
  const string &o=oldOwner->second;
  string chapter;
  if(starts(o,"https://")&&ref.size()>1&&starts(ref[1],"https://"))chapter=ref[1];
  if(starts(o,"https://")){in.downloads.push_back(std::make_pair(f,o));in.downloadChapters.push_back(chapter);}
  if(!ref.empty()&&starts(ref[0],"https://")&&primaryComplete){
   const size_t cost=key.size()+ref[0].size()+96;
   if(primaryRefBytes+cost<=65536&&primaryRefs.emplace(key,ref[0]).second)
    primaryRefBytes+=cost;
  }
 }
 // Legacy ref* files not listed in downloads/history still carry valid URLs.
 if(DIR*d=opendir(paths::GetSdmcBase().c_str())){
  while(auto e=readdir(d)){
   string name=e->d_name;
   if(name.size()<=3||name.compare(0,3,"ref")!=0||name.find('.')!=string::npos)continue;
   const auto known=primaryRefs.find(name);
   if(known!=primaryRefs.end())in.refFiles.push_back(known->second);
   else {auto ref=load(name);if(!ref.empty()&&starts(ref[0],"https://"))in.refFiles.push_back(ref[0]);}
  }
  closedir(d);
 }
 map<string,string>().swap(primaryRefs); // no extra startup lookup retained
 const bool ok=mig::LoadOrMigrate(fs,in,libraryUnified,libraryReport);
 libraryReady=ok;
 // A crash/write failure after unlink can leave stale D records. A complete
 // SD scan repairs availability without deleting the user's read history,
 // favorites, source refs or progress. An unreadable SD never implies absence.
 if(ok&&sddelete::ReconcileAvailability(libraryUnified,files,filesComplete)){
  libraryReport.downloads=0;
  for(const auto &kv:libraryUnified.works)libraryReport.downloads+=(int)kv.second.downloads.size();
  saveUnifiedLibrary();
 }
 audit19::httpf("library_migration ok=%d %s\n",ok?1:0,libraryReport.Summary().c_str());
 // Late discovery must not orphan progress written before the pairing.
 reconcileProgressKeys();
}
static bool saveUnifiedLibrary(){
 if(!libraryReady)return false;
 const unsigned long long start=osGetTime();
 {SdLibraryFs fs;if(mig::SaveLibrary(fs,libraryUnified)){librarySavePending21=false;return true;}}
 {SdLibraryFs retry;if(mig::SaveLibrary(retry,libraryUnified)){
  librarySavePending21=false;
  audit19::httpf("library_save retry_ok works=%lu ms=%llu\n",(unsigned long)libraryUnified.works.size(),osGetTime()-start);
  return true;}}
 librarySavePending21=true;
 audit19::httpf("library_save failed works=%lu pending=1 ms=%llu\n",(unsigned long)libraryUnified.works.size(),osGetTime()-start);
 return false;
}
static void libraryHistory(const string&file){
 if(!libraryReady||file.empty())return;
 const string u=starts(file,"https://")?file:owner(file);
 if(!starts(u,"https://"))return;
 if(mig::UpdateHistory(libraryUnified,u))saveUnifiedLibrary();
}
static void libraryFavorite(const string&u){
 if(!libraryReady||!starts(u,"https://"))return;
 mig::ToggleFavorite(libraryUnified,u);saveUnifiedLibrary();
}
static bool libraryDownloadDirty11=false;
static void libraryDownload(const string&file,const string&u,const string&chapter,bool deferSave){
 if(!libraryReady||file.empty())return;
 // Only write libraryV2 when the entry is really new or gains its chapter URL.
 if(mig::AttachDownload(libraryUnified,file,u,chapter)){
  if(deferSave)libraryDownloadDirty11=true;
  else saveUnifiedLibrary();
 }
}
static void flushLibraryDownloads11(){
 if(!libraryDownloadDirty11)return;
 libraryDownloadDirty11=false;
 saveUnifiedLibrary();
}
extern List results;
#include "manga_search_ui.inc"
#include "manga_prediction.inc"
// Persisted chapter URL index. Metadata only: page images stay in RAM.
static const int kPageIndexMax=8;
static const unsigned long long kPageIndexTtl=6ULL*3600ULL;
static void chomp05(string &s){while(!s.empty()&&(s.back()=='\n'||s.back()=='\r'))s.pop_back();}
static string pageIndexName05(const string &parent,const string &chapter){
 return "pageurls"+idof(parent+"\n"+chapter);
}
static bool pageIndexFresh05(unsigned long long stamp){
 time_t now=time(nullptr);
 return stamp>0&&now>0&&(unsigned long long)now>=stamp&&
   (unsigned long long)now-stamp<=kPageIndexTtl;
}
static bool indexName06(const string &n){
 return n.size()>8 && n.size()<=18 && n.compare(0,8,"pageurls")==0 &&
        n.find_first_not_of("0123456789",8)==string::npos;
}
// R08F2B: chapter key currently known to be persisted on SD. Writing the same
// index again cost ~1.2-1.5 s of blocking microSD work on every reader open
// (fopen+fprintf+fclose+remove+rename+dir scan) right before the first page.
// Pure cache-only writer used by the deferred worker and by host tests.
// It never touches the main-thread pageIndexPersisted05 marker.
static bool trimPageIndex05Pure(){
 DIR*d=opendir(paths::GetSdmcBase().c_str());if(!d)return false;
 std::vector<std::pair<time_t,string>> found;
 while(auto e=readdir(d)){
  string n=e->d_name;if(!indexName06(n))continue;
  struct stat st;if(stat((paths::GetSdmcBase()+"/"+n).c_str(),&st)==0)
   found.push_back(std::make_pair(st.st_mtime,n));
 }
 closedir(d);
 std::sort(found.begin(),found.end());
 size_t extra=found.size()>(size_t)kPageIndexMax?found.size()-(size_t)kPageIndexMax:0;
 for(size_t i=0;i<extra;++i)remove((paths::GetSdmcBase()+"/"+found[i].second).c_str());
 return extra>0;
}
static void trimPageIndex05(){
 if(trimPageIndex05Pure())pageIndexPersisted05.clear();
}
static bool savePageIndex05Pure05(const string &parent,const string &chapter,const List &urls,bool &trimCleared){
 trimCleared=false;
 if(parent.empty()||chapter.empty()||urls.empty()||urls.size()>(size_t)policy::kMaxPages)return false;
 if(parent.find_first_of("\r\n")!=string::npos||chapter.find_first_of("\r\n")!=string::npos)return false;
 for(const auto &u:urls)if(!starts(u,"https://")||u.size()>900||u.find_first_of("\r\n")!=string::npos)return false;
 // The entire comparison (including freshness and all URLs) runs on the
 // deferred writer, never on a reader-opening frame. A key-only RAM
 // marker is insufficient after a source refresh changes its URL list.
 if(samePageIndexOnDisk05(parent,chapter,urls))return true;
 const string file=path(pageIndexName05(parent,chapter)),tmp=file+".new";
 FILE*f=fopen(tmp.c_str(),"w");if(!f)return false;
 bool ok=fprintf(f,"%llu\n%d\n%s\n%s\n",(unsigned long long)time(nullptr),(int)urls.size(),parent.c_str(),chapter.c_str())>=0;
 for(const auto &u:urls)if(fprintf(f,"%s\n",u.c_str())<0)ok=false;
 if(fclose(f)!=0||!ok){remove(tmp.c_str());return false;}
 remove(file.c_str());
 if(rename(tmp.c_str(),file.c_str())!=0){remove(tmp.c_str());return false;}
 trimCleared=trimPageIndex05Pure();
 return true;
}
static bool savePageIndex05(const string &parent,const string &chapter,const List &urls){
 bool trimCleared=false;
 if(!savePageIndex05Pure05(parent,chapter,urls,trimCleared))return false;
 if(trimCleared)pageIndexPersisted05.clear();
 else pageIndexPersisted05=parent+"\n"+chapter;
 return true;
}
static bool loadPageIndex05(const string &parent,const string &chapter,List &urls,int expected){
 urls.clear();
 FILE*f=fopen(path(pageIndexName05(parent,chapter)).c_str(),"r");
 if(!f)return false;
 char line[1024];unsigned long long stamp=0;int count=0;
 if(!fgets(line,sizeof line,f)||sscanf(line,"%llu",&stamp)!=1){fclose(f);return false;}
 if(!fgets(line,sizeof line,f)||sscanf(line,"%d",&count)!=1||count<=0||count>(int)policy::kMaxPages){fclose(f);return false;}
 if(!pageIndexFresh05(stamp)||(expected>0&&count!=expected)){fclose(f);return false;}
 string p,c;
 if(!fgets(line,sizeof line,f)){fclose(f);return false;}p=line;chomp05(p);
 if(!fgets(line,sizeof line,f)){fclose(f);return false;}c=line;chomp05(c);
 if(p!=parent||c!=chapter){fclose(f);return false;}
 while((int)urls.size()<count&&fgets(line,sizeof line,f)){
  string u=line;chomp05(u);
  if(starts(u,"https://")&&u.size()<=900)urls.push_back(move(u));
 }
 fclose(f);
 if((int)urls.size()!=count){urls.clear();return false;}
 pageIndexPersisted05=parent+"\n"+chapter;
 return true;
}
// Pure disk comparison: used on the deferred writer before rewriting a
// reconstructible URL index. No access to main-thread marker or memo.
static bool samePageIndexOnDisk05(const string &parent,const string &chapter,const List &urls){
 if(parent.empty()||chapter.empty()||urls.empty()||urls.size()>(size_t)policy::kMaxPages)return false;
 FILE*f=fopen(path(pageIndexName05(parent,chapter)).c_str(),"r");
 if(!f)return false;
 char line[1024];unsigned long long stamp=0;int count=0;
 bool same=false;
 if(fgets(line,sizeof line,f)&&sscanf(line,"%llu",&stamp)==1&&
    fgets(line,sizeof line,f)&&sscanf(line,"%d",&count)==1&&
    count==(int)urls.size()&&pageIndexFresh05(stamp)){
  string p,c;
  if(fgets(line,sizeof line,f)){p=line;chomp05(p);}
  if(p==parent&&fgets(line,sizeof line,f)){c=line;chomp05(c);}
  if(c==chapter){
   same=true;
   for(size_t i=0;i<urls.size()&&same;++i){
    if(!fgets(line,sizeof line,f)){same=false;break;}
    string u=line;chomp05(u);
    if(u!=urls[i])same=false;
   }
  }
 }
 if(same&&(fgetc(f)!=EOF||ferror(f)))same=false;
 if(fclose(f)!=0)same=false;
 return same;
}
int match12(const string &,const List &,const List &);
Progress12 resolve19(const string &parent,const List &chapters,int pos,const string &file){
 sharedRestorePending21=false;sharedRestoreConflict21=false;sharedRestoreRec21=prog::Record();
 auto saved=readProgress(file);
 unsigned long long localStamp=pageFileStamp("page"+idof(file));
 if(saved.page<0&&!parent.empty()&&pos>=0&&pos<(int)chapters.size()){
  auto mark=load("resume"+idof(parent));
  if(mark.size()>=2&&match12(parent,chapters,mark)==pos){
   saved=readProgress("Online - "+mark[1]);saved.file=file;
   if(saved.page>=0)localStamp=max(localStamp,pageFileStamp("page"+idof("Online - "+mark[1])));
  }
 }
 const string chapter=chapterForOnlineFile(parent,chapters,pos,file,parent);
 if(!chapter.empty()){
  prog::Lookup sh=lookupShared(parent,chapter);
  if(sh.ambiguous){
   audit19::httpf("progress_restore work=%s provider=%c result=ambiguous\n",logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)));
  }else if(sh.found){
   prog::Choice c=prog::Decide(saved.page,saved.count,localStamp,true,sh.rec);
   if(c.conflict){
    audit19::httpf("progress_restore work=%s provider=%c result=%s local=%d/%d shared=%d/%d local_stamp=%llu\n",
     logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),c.source.c_str(),saved.page,saved.count,sh.rec.page,sh.rec.count,localStamp);
   }else if(c.valid&&c.fromShared){
    saved=Progress12{file,c.page,c.count};
    sharedRestorePending21=true;sharedRestoreRec21=sh.rec;
    audit19::httpf("progress_restore work=%s provider=%c from=%c chapter=%s page=%d count=%d stamp=%llu local_stamp=%llu evidence=shared\n",
     logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),sh.rec.provider,chap::Parse(chapter).number.c_str(),
     c.page,c.count,sh.rec.stamp,localStamp);
   }
  }
 }
 return saved;
}
#include "manga_sources23.inc"
#include "manga_recovery21.inc"
Progress12 restored21;
List staged21;
void commit21(){
 const auto &p=shown12();
 if(staged21.size()!=3||p.page<0||p.file!="Online - "+staged21[1])return;
 // Persist the displayed page before replacing the old chapter reference.
 if(save("page"+idof(p.file),{p.file,to_string(p.page),to_string(p.count),to_string(progressNow())})&&
    save("resume"+idof(staged21[0]),staged21)){
     recent(staged21[0]);
  recordLogical(staged21[0],staged21[2],p.page,p.count,"commit");
 } else notice("No se pudo guardar el marcador.");
 staged21.clear();
}
static std::atomic<bool> indexInvalid05(false);
struct Session{
 string lastChapter;
 List lastPages;
 u64 fetchedAt=0;
 string parent;
 List chapters;
 // One session-only chapter index retained by moving a completed grid.
 // Never delay opening a saved chapter to populate this optional cache.
 string recentFullParent;
 List recentFullIndex;
 bool direct=false,single=false,returnHome=false,switchProvider=false;
 string repairedFrom,repairedChapter;
 int pos=0;
 string run(Network&net){

  while(!stop&&!chapters.empty()){
   cancel=false;
   if(indexInvalid05.exchange(false,std::memory_order_acq_rel)){lastPages.clear();lastChapter.clear();fetchedAt=0;}
   if((single||returnHome)&&!direct)break;
   bool fast=direct;direct=false;
   int n=fast?pos:chapterView(parent,chapters,pos,net);
   if(n==-1)break;
   if(n==-5){switchProvider=true;break;}
   if(n==-2){
    List v=load("saved");auto j=find(v.begin(),v.end(),parent);
    bool add=j==v.end();
    if(add)v.insert(v.begin(),parent);
    else {
     v.erase(j);
     const string alt=reliableAlternateFor(parent);
     if(!alt.empty()){
      auto ai=find(v.begin(),v.end(),alt);
      if(ai!=v.end())v.erase(ai);
     }
    }
    if(!save("saved",v)){notice("Error de escritura");continue;}libraryFavorite(parent);nvStart(V4Fx::Favorite);
    notice(add?"Serie guardada":"Serie retirada");continue;
   }
   string file=filename(parent,chapters[pos]);
   if(n==-3&&!single){List index=chapters;index.insert(index.begin(),parent);save("index15"+idof(parent),index);}
   if(n==-3){prediction17.reset();if(download(net,chapters[pos],file,parent)){haveFiles05=false;remember(file,parent,chapters[pos]);recoverLocalCover(file);return file;}notice(err);continue;}
   if(exists(file)){prediction17.reset();remember(file,parent,chapters[pos]);return file;}
   display("Abriendo",{},0,"B  Cancelar",file);
   u64 begin=osGetTime(),deadline=begin+9000;
   string html;List urls;
   auto &pred=prediction17;
   string chapter=chapters[pos];
   string onlineName="Online - "+file;
   restored21=Progress12();
   const string chapterNo=number21(chapter);
   const bool canRepair=single&&!chapterNo.empty()&&series(parent,base(parent));
   if(canRepair)deadline=begin+12000;
   const u64 directEnd=canRepair?begin+budget23(base(parent),begin):deadline;
   audit19::eventf("chapter_route",-1,"provider=%c chapter=%s direct=%d id=%08x",
      providerLog(providerOf(parent)),chapterNo.c_str(),fast?1:0,audit19::urlId(chapter));
   Progress12 saved=resolve19(parent,chapters,pos,onlineName);
   const bool fromShared21=sharedRestorePending21;
   const prog::Record sharedRec21=sharedRestoreRec21;
   audit19::eventf("requested_page",saved.page,"saved_page=%d saved_count=%d",saved.page,saved.count);
   // An immediate A press may come before the menu debounce.
   if(!pred.valid(chapter)&&pred.chapter!=chapter){
    pred.park();
    pred.recover(chapter,saved.page,saved.count);
   }
   if(pred.chapter!=chapter){
    if(!pred.chapter.empty())audit19::prediction("discard",pred.page,audit19::urlId(pred.chapter),"chapter_changed");
    pred.reset();
   }else if(pred.job.prepared.empty()&&pred.job.handle&&pred.job.active==chapter){
    pred.page=saved.page;pred.total=saved.count;
   }
   bool lastReuse=chapter==lastChapter&&!lastPages.empty()&&osGetTime()-fetchedAt<90000;
   bool indexReused=false,indexFromPrediction=false;
   bool ok=false;
   if(lastReuse&&!(pred.valid(chapter)&&pred.job.stamp>fetchedAt)){
    urls=lastPages;ok=true;indexReused=true;
    audit19::eventf("index_ram",saved.page,"source=session pages=%d",(int)urls.size());
    metric("chapter_ram",chapter,begin);
   }else{
    bool predValid=(pred.chapter==chapter&&pred.valid(chapter));
    if(!predValid&&pred.chapter==chapter&&pred.job.handle&&pred.job.prepared.empty()&&pred.job.active==chapter){
     audit19::prediction("index_wait",pred.page,audit19::urlId(chapter),"inflight");
     while(pred.chapter==chapter&&pred.job.handle&&!pred.valid(chapter)&&!stop){
     if(!aptMainLoop()){stop=true;break;}
      hidScanInput();if(hidKeysDown()&KEY_B){cancel=true;break;}
      pred.pump(true);
      if(pred.valid(chapter))break;
      if(osGetTime()>=directEnd||(pred.job.body.empty()&&osGetTime()-begin>3500)){
       audit19::prediction("index_timeout",pred.page,audit19::urlId(chapter),"timeout");
       pred.job.cancelRequest();break;
      }
      int numfds=0;
      if(pred.job.multi)curl_multi_wait(pred.job.multi,nullptr,0,10,&numfds);
      if(!numfds)svcSleepThread(2000000LL);
     }
     if(cancel||stop){
      pred.reset();
      audit19::cancel(stop?"stop":"user_cancel");
      break;
     }
     predValid=pred.valid(chapter);
    }
    if(predValid){
     urls=pred.job.urls;ok=true;indexReused=true;indexFromPrediction=true;
     audit19::eventf("index_ram",saved.page,"source=prediction pages=%d",(int)urls.size());
     metric("chapter_ram",chapter,begin);
    }else{
     if(pred.chapter==chapter&&pred.job.handle&&pred.job.prepared.empty())pred.job.cancelRequest();
     if(loadPageIndex05(parent,chapter,urls,saved.page>=0?saved.count:0)){
      ok=true;indexReused=true;
      audit19::eventf("index_disk",saved.page,"pages=%d",(int)urls.size());
      metric("chapter_disk",chapter,begin);
     }else{
      ok=net.get(chapter,html,"",nullptr,9L,canRepair?directEnd:deadline);
      if(ok&&!cancel&&!stop)urls=fetchPages(net,chapter,html,canRepair?directEnd:deadline,9L);
      audit19::eventf(cancel?"index_cancel":"index_http",saved.page,"ok=%d pages=%d",ok?1:0,(int)urls.size());
      metric(cancel?"chapter_cancel":"chapter_http",chapter,begin);
     }
    }
   }
   if(cancel||stop){
    if(cancel)audit19::cancel("user_cancel");else audit19::cancel("stop");
    pred.reset();break;
   }
   if(urls.empty()||urls.size()>policy::kMaxPages){
    if(cancel||stop)break;
    bool repair=canRepair&&remaining20(deadline,osGetTime())>350;
    Repair21 fix;
    List known;
    if(repair){
     known=load("history");known.insert(known.end(),results.begin(),results.end());
     auto bookmarks=load("saved");known.insert(known.end(),bookmarks.begin(),bookmarks.end());
    }
    if(repair&&!ok&&(net.lastResult!=CURLE_OK||net.lastStatus>=500||net.lastStatus==429)){
     health23(base(parent),false,osGetTime(),result23(net),status23(net));
     switching23(base(parent));
    }
    const bool recoveryLoop=(repairedFrom==parent&&repairedChapter==chapter);
    if(recoveryLoop)audit19::eventf("repair_loop_blocked",saved.page,"provider=%c",providerLog(providerOf(parent)));
    if(repair&&!recoveryLoop&&repair21(net,parent,chapter,saved,deadline,known,fix,
       !ok&&(net.lastResult!=CURLE_OK||net.lastStatus>=500||net.lastStatus==429),true)){
     repairedFrom=parent;repairedChapter=chapter;
     if(parent!=fix.parent&&saved.page>=0&&!usableBookmark19(saved.page,saved.count,(int)fix.urls.size())){
      int choice=0;
      if(saved.page>0&&pick("Paginacion distinta",{"Abrir desde la primera pagina"},choice,
          "A  Abrir    B  Cancelar","Otra fuente / Capitulo "+chapterNo)<0){
       pred.reset();audit19::cancel("alternate_declined");break;
      }
      saved.page=0;saved.count=(int)fix.urls.size();
     }
     pred.reset();parent=fix.parent;chapters=move(fix.chapters);pos=fix.pos;
     chapter=fix.chapter;urls=move(fix.urls);single=false;returnHome=true;
     indexReused=indexFromPrediction=lastReuse=false;
     file=filename(parent,chapter);onlineName="Online - "+file;
     restored21=saved;restored21.file=onlineName;
     staged21={parent,file,chapter};
    }else{
    audit19::eventf("index_failed",saved.page,"status=%ld curl=%d repair=%d",net.lastStatus,(int)net.lastResult,repair?1:0);
    audit19::cancel(cancel?"user_cancel":"index_failed");
    if(!cancel&&!stop)notice(repair?"No se pudo reanudar. Usa Y para ver capitulos.":ok?"No hay paginas compatibles.":err);
    if(cancel||stop)break;
    continue;
    }
   }
   if(!indexReused)health23(base(parent),true,osGetTime());
   if(!indexReused||!lastReuse||indexFromPrediction){
    lastChapter=chapter;lastPages=urls;
    fetchedAt=indexFromPrediction?(pred.job.stamp?pred.job.stamp:osGetTime()):osGetTime();
   }
   const int pageCount=(int)urls.size();
   bool sharedMapped=false;
   if(fromShared21){
    if(usableBookmark19(saved.page,saved.count,pageCount)){
     audit19::httpf("progress_apply work=%s provider=%c from=%c chapter=%s page=%d/%d evidence=pair+chapter+same-pages\n",
      logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),sharedRec21.provider,chap::Parse(chapter).number.c_str(),
      saved.page,pageCount);
    }else{
     // Same reliable chapter but different pagination: never map silently.
     int choice=1;
     const int sel=pick("Paginacion distinta",{"Abrir posicion aproximada","Abrir desde el inicio"},choice,
       "A  Elegir    B  Cancelar","Otra fuente: "+to_string(saved.count)+" -> "+to_string(pageCount)+" paginas");
     if(sel<0){
      audit19::httpf("progress_apply work=%s provider=%c from=%c chapter=%s result=declined old_page=%d/%d new_pages=%d evidence=insufficient\n",
       logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),sharedRec21.provider,chap::Parse(chapter).number.c_str(),
       saved.page,saved.count,pageCount);
      audit19::cancel("shared_pagination_declined");pred.reset();break;
     }
     if(sel==0){
      const int approx=prog::MapApprox(saved.page,saved.count,pageCount);
      audit19::httpf("progress_apply work=%s provider=%c from=%c chapter=%s result=approx old_page=%d/%d new_page=%d/%d evidence=approx\n",
       logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),sharedRec21.provider,chap::Parse(chapter).number.c_str(),
       saved.page,saved.count,approx,pageCount);
      saved.page=approx;saved.count=pageCount;
     }else{
      audit19::httpf("progress_apply work=%s provider=%c from=%c chapter=%s result=start old_page=%d/%d new_pages=%d evidence=declined_approx\n",
       logicalWorkKey(parent).c_str(),providerLog(providerOf(parent)),sharedRec21.provider,chap::Parse(chapter).number.c_str(),
       saved.page,saved.count,pageCount);
      saved.page=0;saved.count=pageCount;
     }
     sharedMapped=true;
    }
   }
   if(canRepair&&saved.page>=0&&saved.count!=pageCount){
    audit19::cancel("resume_count_changed");pred.reset();
    notice("Paginacion distinta. Usa Y para ver capitulos.");break;
   }
   int requestedPage=0;
   if(usableBookmark19(saved.page,saved.count,pageCount))requestedPage=saved.page;
   else if(saved.page>=0)audit19::eventf("saved_page_clamped",saved.page,"saved_count=%d pages=%d",saved.count,pageCount);
   if(fromShared21||sharedMapped){restored21=Progress12{onlineName,requestedPage,pageCount};}
   audit19::eventf("saved_page",requestedPage,"saved=%d count=%d pages=%d",saved.page,saved.count,pageCount);
   const string idxKey=parent+"\n"+chapter;
   // Only the worker compares disk content. Never trust a chapter key
   // alone to prove that freshly downloaded URLs still match its index.
   const bool deferIndex=!urls.empty()&&(!indexReused||indexFromPrediction);
   audit19::eventf("index_save",requestedPage,"ms=0 skipped=%d pages=%d deferred=%d",
      -1,(int)urls.size(),deferIndex?1:0);
   file=onlineName;
   manga_online::Prepare(file,chapter,urls);
   // R08F-FINAL: persist the reconstructible URL index after Prepare/first
   // page setup on the single deferred writer, never before Prepare.
   if(deferIndex)persistEnqueueIndex15(idxKey,parent,chapter,urls);
   const bool predReady=(pred.chapter==chapter&&pred.valid(chapter));
   const string requestedUrl=urls[(size_t)requestedPage];
   bool adopted=false;
   if(predReady&&!manga_online::WarmPage(chapter,requestedUrl)&&pred.job.handle&&!pred.job.active.empty()&&pred.job.active==pred.job.imageUrl&&pred.job.imageUrl==requestedUrl){
    manga_online::AdoptedTransferSource src;
    src.transferId=pred.job.transferId;src.url=pred.job.imageUrl;src.referer=chapter;src.started=pred.job.started;
    src.multi=pred.job.multi;src.handle=pred.job.handle;src.body.swap(pred.job.body);
    if(manga_online::AdoptTransfer(src)){
     pred.job.multi=nullptr;pred.job.handle=nullptr;pred.job.active.clear();
     pred.job.imageUrl.clear();pred.job.body.clear();
     adopted=true;
     audit19::prediction("image_adopted",requestedPage,audit19::urlId(src.url),"inflight",-1,-1,0,src.transferId);
    }else{
     pred.job.body.swap(src.body);
     audit19::prediction("adopt_failed",requestedPage,audit19::urlId(pred.job.imageUrl),"fallback_wait");
     u64 waitStart=osGetTime();
     while(pred.job.handle&&!pred.job.images16.count(requestedUrl)&&!stop){
     if(!aptMainLoop()){stop=true;break;}
      hidScanInput();if(hidKeysDown()&KEY_B){cancel=true;break;}
      pred.pump(true);
      if(pred.job.images16.count(requestedUrl))break;
      if(osGetTime()-waitStart>15000){
       audit19::prediction("image_wait_timeout",requestedPage,audit19::urlId(requestedUrl),"timeout");
       break;
      }
      int numfds=0;
      if(pred.job.multi)curl_multi_wait(pred.job.multi,nullptr,0,10,&numfds);
      if(!numfds)svcSleepThread(2000000LL);
     }
     if(cancel||stop){
      pred.reset();
      audit19::cancel(stop?"stop":"user_cancel");
      break;
     }
    }
   }
   int primes=0,skips=0;
   if(predReady){
    for(auto &pair:pred.job.images16){
     if(pair.first!=requestedUrl){++skips;continue;}
     const size_t pairBytes=pair.second.size();
     if(manga_online::Prime15(chapter,pair.first,std::move(pair.second))){
      ++primes;metric("resume_hit",pair.first,begin);
      audit19::eventf("prediction_cached",requestedPage,"url_id=%08x bytes=%lu",audit19::urlId(pair.first),(unsigned long)pairBytes);
     }else{++skips;metric("resume_skip",pair.first,begin);}
    }
   }
   if(predReady){
    string extra="primes="+to_string(primes)+" skips="+to_string(skips)+" adopted="+to_string(adopted?1:0);
    audit19::prediction(adopted?"image_adopted_ready":(primes>0?"image_cached":"no_prediction_image"),
      pred.page,audit19::urlId(pred.job.imageUrl),"done",200,0,0,0,extra.c_str());
   }else{
    audit19::prediction("no_prediction",saved.page,audit19::urlId(chapter),
      lastReuse?"no_index_prediction":indexFromPrediction?"index_only":"network_index");
   }
   pred.reset();
   return string(manga_online::Folder())+"/"+file;
  }
  if(!manga_reader::options().returning)audit19::cancel("session_end");
  prediction17.reset();
  if(!single&&!chapters.empty()&&chapters.size()<=1000){
   size_t bytes=0;for(const auto& item:chapters)bytes+=item.size()+sizeof(string)+16;
   if(bytes<=(deviceNew3DS?128u:64u)*1024u){recentFullParent=parent;recentFullIndex=move(chapters);}
  }
  returnHome=single=direct=false;chapters.clear();return "";
 }
};
Session session;
static void invalidateIndex05(const string &chapter){
 if(!chapter.empty())if(DIR*d=opendir(paths::GetSdmcBase().c_str())){
  while(auto e=readdir(d)){
   const string n=e->d_name;
   if(!indexName06(n))continue;
   FILE *f=fopen(path(n).c_str(),"r");if(!f)continue;
   char line[1024];bool valid=true;
   for(int i=0;i<4;i++)if(!fgets(line,sizeof line,f)){valid=false;break;}
   fclose(f);
   if(valid){string key=line;chomp05(key);if(key==chapter)remove(path(n).c_str());}
  }
  closedir(d);
 }
 indexInvalid05.store(true,std::memory_order_release);
}
void warmGrid19(Prediction17 &p,const string &parent,const string &chapter){
 if(indexInvalid05.exchange(false,std::memory_order_acq_rel)){session.lastPages.clear();session.lastChapter.clear();session.fetchedAt=0;}
 const auto &s=session;
 const bool exact=s.parent==parent&&s.pos>=0&&s.pos<(int)s.chapters.size()&&s.chapters[s.pos]==chapter;
 const string file="Online - "+filename(parent,chapter);
 auto mark=exact?resolve19(parent,s.chapters,s.pos,file):readProgress(file);
 p.page=mark.page;p.total=mark.count;
 if(p.recover(chapter,mark.page,mark.count))return;
 if(s.lastChapter==chapter&&!s.lastPages.empty()&&osGetTime()-s.fetchedAt<90000)
  p.seed(chapter,s.lastPages,s.fetchedAt);
 else{
  List disk;
  if(loadPageIndex05(parent,chapter,disk,mark.page>=0?mark.count:0)){
   p.page=mark.page;p.total=mark.count;
   p.chapter=chapter;p.tried=true;
   p.seed(chapter,disk,osGetTime());
   audit19::prediction("grid_disk",p.page,audit19::urlId(chapter),"cached",-1,-1,0,p.job.transferId);
  }else p.job.start(chapter);
 }
 audit19::prediction("grid_start",p.page,audit19::urlId(chapter),
   mark.page>=0?"saved_page":"no_saved_page",-1,-1,0,p.job.transferId);
}
#include "manga_home.inc"
#include "manga_passage.inc"
}
void MangaStop15(){m3::persistShutdownMain();manga_online::DropPending();m3::prediction17.reset();m3::prediction17.forget();m3::adjacent15.clear();audit19::flushAll();}
int MangaTick15(){
 // curl_multi_perform, HTML parsing and bookmark I/O must not delay a pan.
 if(!m3::passage15().edge && manga_reader::options().postpone(osGetTime()))return 0;
 m3::commit21();return m3::tick15();
}
void MangaBoot(bool modern){
 m3::deviceNew3DS=modern;
 m3::nvMotionModern=modern;
 const auto motion=m3::load("nocturneMotion");
 if(motion.size()==1&&motion[0].size()==1&&motion[0][0]>='0'&&motion[0][0]<='3')
  m3::nvMotionMode=motion[0][0]-'0';
 nocturne_theme::Set(nocturne_theme::Parse(m3::load("nocturneTheme")));
 m3::nvBoot();
 m3::initUnifiedLibrary();
 manga_online::invalidateHook()=&m3::invalidateIndex05;

 const auto engine=m3::load(modern?"streamGPU04":"streamGPU05Old");
 manga_reader::options().gpuAuto=engine.empty()?modern:engine[0]=="1";
 auto v=m3::load("readerQuality02");
 auto &o=manga_reader::options();
 if(v.size()==2 && v[0].size()==1 && v[1].size()==1 &&
    v[0][0]>='0' && v[0][0]<='3' && v[1][0]>='0' && v[1][0]<='2'){
   o.profile=v[0][0]-'0';o.sharp=v[1][0]-'0';
 }
}
std::string MangaMenuEx(bool transition){
 if(!transition)manga_online::DropPending();
 using namespace m3;
 loadSavedAlternates(); // already reconciles progress keys
 if(librarySavePending21)saveUnifiedLibrary();
 commit21();staged21.clear();
 auto &p=shown12();
 if(!p.file.empty() && p.page<0)session.lastPages.clear();
 if(p.page>=0&&legacyWebpResume().maySave(p.file,p.page,p.count)){
  const string key="page"+idof(p.file);
  // 4th field: monotonic save stamp. FAT32 may report mtime 0, and an old
  // shared marker must never beat a newer local bookmark.
  const List mark={p.file,to_string(p.page),to_string(p.count),to_string(progressNow())};
  const string logParent=session.parent;
  string logChapter;
  if(!logParent.empty()&&session.pos>=0&&session.pos<(int)session.chapters.size())logChapter=session.chapters[session.pos];
  if(logChapter.empty())logChapter=chapterForOnlineFile(logParent,session.chapters,session.pos,p.file,logParent);
  pendingLogParent21=logParent;pendingLogChapter21=logChapter;
  pendingLogPage21=p.page;pendingLogCount21=p.count;
  if(manga_reader::options().returning && autoTarget15.empty()){
   pendingKey05=key;pendingMark05=mark;
   manga_reader::options().saveMark=[](){deferReturnPersist15();};
  }else{
   const List prev=load(key);
   const bool same=prev.size()>=3&&prev[0]==mark[0]&&prev[1]==mark[1]&&prev[2]==mark[2];
   if(!same && !save(key,mark) && !transition)notice("No se pudo guardar la pagina.");
   if(same||load(key)==mark)recordLogical(pendingLogParent21,pendingLogChapter21,pendingLogPage21,pendingLogCount21,"bookmark");
  }
 }
 const string returnFile=p.file;
 p=Progress12();progressLabels.clear();
 adjacent15.clear();
 string target;target.swap(autoTarget15);
 if(target.empty()){
  if(transition)return "";
  if(manga_reader::options().returning)nvExitGuard.BeginReturn(nvNow());
  passage15()=Passage15();target=menu(returnFile);
  // R09C-BOOKVIEW: keep MangaMenuEx from touching book progress or binding a
  // empty target while the Browser loop hands off to custom controls.
  if(manga_reader::options().request_controls)return "";
 }
 if(manga_reader::options().saveMark)manga_reader::options().finishReturn();
 // Drain the deferred return writer before opening/transitioning so the next
 // reader reads fresh progress and any pending index write is serialized.
 if(!target.empty())persistDrainAllMain(false);
 prediction17.reset();prediction17.forget();
 p.file=manga_online::IsVirtual(target)?target.substr(14):target;
 bind15(target);
 requested12()=manga_online::IsVirtual(target)&&restored21.file==p.file&&!p.file.empty()?restored21:manga_online::IsVirtual(target)
  ?resolve19(session.parent,session.chapters,session.pos,p.file):readProgress(p.file);
 restored21=Progress12();
 audit19::eventf("page_restore",requested12().page,"saved=%d count=%d file_id=%08x virtual=%d",
   requested12().page,requested12().count,audit19::urlId(p.file),manga_online::IsVirtual(target)?1:0);
 return target;
}
std::string MangaMenu(){return MangaMenuEx(false);}
std::string MangaMenuTransition(){return MangaMenuEx(true);}
void MangaTransitionAbort15(const std::string &oldFile,int page,int count,bool online){
 using namespace m3;
 prediction17.reset();prediction17.forget();
 adjacent15.clear();
 manga_online::DropPending();
 auto &pass=passage15();
 if(pass.from>=0)session.pos=pass.from;
 pass.from=-1;pass.edge=0;pass.entry=0;pass.fast16=false;pass.restoreZoom=-1;pass.enabled=false;
 auto &p=shown12();p.file=oldFile;p.page=page;p.count=count;
 requested12().file=oldFile;requested12().page=page;requested12().count=count;
 if(!oldFile.empty())bind15(online ? string(manga_online::Folder())+"/"+oldFile : oldFile);
}

void MangaOpenResult(int result, const std::string &target){
 if(result==0)manga_reader::options().quietUntil=osGetTime()+120;
 m3::passage15().entry=0;
 m3::passage15().from=-1;
 audit19::eventf("open_result",0,"result=%d",result);
 if(result!=0){m3::staged21.clear();manga_online::DropPending();audit19::cancel("open_failed");m3::passage15()=m3::Passage15();}
 if(result==0){if(!manga_online::IsVirtual(target))m3::recent(target);else if(!m3::session.parent.empty()){
   auto &s=m3::session;
   if(!m3::staged21.empty()){m3::commit21();return;}
   m3::recent(s.parent);
   if(s.pos>=0 && s.pos<(int)s.chapters.size())
     if(!m3::save("resume"+m3::idof(s.parent),{s.parent,m3::filename(s.parent,s.chapters[s.pos]),s.chapters[s.pos]}))
       m3::notice("No se pudo guardar el capitulo.");
 }}
 else m3::notice(m3::tr("No se pudo abrir el CBZ. Codigo ")+std::to_string(result));
}
