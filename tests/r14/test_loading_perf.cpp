#include "manga_migration.h"
#include "manga_sd_delete.h"
#include "manga_policy.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <thread>
#include <atomic>
using namespace m3;
using namespace std;
using u64=unsigned long long;
namespace paths { string GetSdmcBase(){ return "fixture"; } }
static string path(string n){return paths::GetSdmcBase()+"/"+n;}
static map<string,List> memo04;
static string pendingKey05,pageIndexPersisted05;
static List pendingMark05;
static map<string,string> owners;
static int refReads=0,refWrites=0,indexReads=0,writeRefCalls=0;
static FILE* counted_open(const char* name,const char* mode){
 string p=name;
 if(p.find("/ref")!=string::npos){
  if(mode[0]=='r')++refReads;
  else ++refWrites;
 }
 if(p.find("/pageurls")!=string::npos&&mode[0]=='r')++indexReads;
 return std::fopen(name,mode);
}
static string serializeList15(const List&v){string out;for(auto&s:v)out+=s+"\n";return out;}
static bool save(string key,const List&v){++writeRefCalls;FILE*f=fopen(path(key).c_str(),"wb");if(!f)return false;fputs(serializeList15(v).c_str(),f);return fclose(f)==0;}
static bool libraryReady=false;
static uid::Library libraryUnified;
static mig::Report libraryReport;
static List fixtureFiles;
static List local(bool *complete){*complete=true;return fixtureFiles;}
static void reconcileProgressKeys(){}
static void persistDrainReturnMain(){}
static void libraryDownload(const string&,const string&,const string&,bool){}
namespace audit19{template<typename... T> void httpf(const char*,T...){} template<typename... T>void eventf(const char*,T...){}}
struct SdLibraryFs:mig::Fs {
 bool exists(const string&n)override{return access(path(n).c_str(),F_OK)==0;}
 string read(const string&n)override{ifstream f(path(n));return string(istreambuf_iterator<char>(f),{});}
 bool writeAtomic(const string&n,const string&c)override{ofstream f(path(n));f<<c;return bool(f);}
 bool remove(const string&n)override{return std::remove(path(n).c_str())==0;}
};
static bool saveUnifiedLibrary(){SdLibraryFs fs;return mig::SaveLibrary(fs,libraryUnified);}
static unsigned long long osGetTime(){return chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
#define fopen counted_open
#include "load.inc"
#include "ref.inc"
static const int kPageIndexMax=8;
static const unsigned long long kPageIndexTtl=6ULL*3600ULL;
#include "index.inc"
#include "boot.inc"
#undef fopen
static string readFile(string key){SdLibraryFs fs;return fs.read(key);}
static void writeFile(string key,string data){SdLibraryFs fs;assert(fs.writeAtomic(key,data));}
static bool openDecision(const string&parent,const string&chapter,const List&urls,bool indexReused,bool indexFromPrediction){
 int requestedPage=0;
 #include "open.inc"
 return deferIndex;
}
int main(){
 assert(mkdir("fixture",0777)==0);
 // Use fictitious metadata under recognized provider URL grammar; no network.
 const string parent="https://mangapill.com/manga/7/fixture-title";
 for(int i=1;i<=200;++i){
  string file="Fixture-"+to_string(i)+".cbz";
  fixtureFiles.push_back(file);
  string chapter="https://mangapill.com/chapters/7-"+to_string(i)+"/fixture-chapter-"+to_string(i);
  writeFile("ref"+idof(file),parent+"\n"+chapter+"\n");
 }
 // Backup-only downloaded ref and orphan primary ref must still be preserved.
 const string fallback="Fallback.cbz";
 fixtureFiles.push_back(fallback);
 writeFile("ref"+idof(fallback)+".old",parent+"\nhttps://mangapill.com/chapters/7-999/fixture-chapter-999\n");
 writeFile("ref900000000","https://mangapill.com/manga/8/other-fixture\n");
 writeFile("history",parent+"\n"); writeFile("saved",parent+"\n");
 auto t0=osGetTime();initUnifiedLibrary();auto bootms=osGetTime()-t0;
 assert(libraryReady);
 const string library=uid::SerializeLibrary(libraryUnified);
 assert(library.find("Fallback.cbz")!=string::npos&&library.find("other-fixture")!=string::npos);
 assert(libraryReport.downloads==201);
 printf("boot ref fopen=%d host_ms=%llu library_bytes=%zu library_hash=%s\n",refReads,bootms,library.size(),idof(library).c_str());
 #ifndef BASELINE
 assert(refReads==203); // 200 primaries, fallback's two attempts, orphan
 #else
 assert(refReads==605); // 200*3, fallback four attempts, orphan
 #endif
 const string chapter="https://mangapill.com/chapters/7-1/fixture-chapter-1";
 remember("Fixture-1.cbz",parent,chapter);
 #ifndef BASELINE
 assert(writeRefCalls==0);
 int warmReads=refReads;
 remember("Fixture-1.cbz",parent,chapter);
 assert(refReads==warmReads+1&&writeRefCalls==0);
 // Ref keys intentionally have no persistent RAM memo. A changed primary,
 // including malformed external data, must be detected on the next call.
 writeFile("ref"+idof("Fixture-1.cbz"),parent+"\n");
 remember("Fixture-1.cbz",parent,chapter);
 assert(writeRefCalls==1);
 #else
 assert(writeRefCalls==1);
 #endif
 assert(readFile("ref"+idof("Fixture-1.cbz"))==parent+"\n"+chapter+"\n");
 int before=writeRefCalls;
 remember("Fallback.cbz",parent,chapter);
 assert(writeRefCalls==before+1);
 assert(readFile("ref"+idof("Fallback.cbz"))==parent+"\n"+chapter+"\n");
 List urls;
 for(int i=0;i<200;++i)urls.push_back("https://images.example.test/"+to_string(i)+"/"+string(500,'a')+".jpg");
 bool trimmed=false;
 assert(savePageIndex05Pure05(parent,chapter,urls,trimmed));
 const string key=pageIndexName05(parent,chapter);
 // Fresh identical compare must skip a rewrite (file inode metadata not bumped).
 const string fresh=readFile(key);
 indexReads=0;
 bool queued=openDecision(parent,chapter,urls,true,true);
 printf("prediction opening synchronous index opens=%d deferred=%d index_bytes=%zu\n",indexReads,queued,fresh.size());
 #ifndef BASELINE
 assert(queued&&indexReads==0);
 assert(savePageIndex05Pure05(parent,chapter,urls,trimmed));
 assert(readFile(key)==fresh);
 #else
 assert(!queued&&indexReads==1);
 #endif
 // A matching key alone must not prevent changed URLs and stale TTL refresh.
 pageIndexPersisted05=parent+"\n"+chapter;
 urls[0]="https://images.example.test/new.jpg";
 queued=openDecision(parent,chapter,urls,false,false);
 #ifndef BASELINE
 assert(queued);
 assert(savePageIndex05Pure05(parent,chapter,urls,trimmed));
 List reread;assert(loadPageIndex05(parent,chapter,reread,0)&&reread==urls);
 const string current=readFile(key);
 writeFile(key,current+"https://images.example.test/unexpected.jpg\n");
 assert(!samePageIndexOnDisk05(parent,chapter,urls));
 assert(savePageIndex05Pure05(parent,chapter,urls,trimmed));
 assert(readFile(key).find("unexpected")==string::npos);
 writeFile(key,"1"+current.substr(current.find('\n')));
 assert(!samePageIndexOnDisk05(parent,chapter,urls));
 assert(savePageIndex05Pure05(parent,chapter,urls,trimmed));
 assert(loadPageIndex05(parent,chapter,reread,0)&&reread==urls);
 // Source identity and count checked; invalid URL lists never replace index.
 const string valid=readFile(key);
 List invalid=urls;invalid[0]="file:///bad";
 assert(!savePageIndex05Pure05(parent,chapter,invalid,trimmed));
 assert(readFile(key)==valid);
 #else
 assert(!queued);
 #endif
 puts("PASS startup metadata, offline ref and deferred online index contracts");
}
