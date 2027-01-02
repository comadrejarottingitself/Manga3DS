#!/usr/bin/env python3
from pathlib import Path
import tempfile,subprocess,os,sys
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path(__file__).resolve().parents[2]
src=(root/'source/manga.cpp').read_text();i=src.index('static const size_t kMaxMetadataBytes');j=src.index('// Local page markers are small',i)
w=(root/'include/manga_work_preferences_store.inc').read_text();b=w.index('static vector<string> workKeys03')
c=(root/'include/manga_collections_store.inc').read_text()
enum=next(x for x in (root/"include/manga_home.inc").read_text().splitlines() if x.startswith("enum class WorkRead03"))
chunks=src[i:j]+"\n"+enum+"\n"+next(x for x in src.splitlines() if x.startswith('static bool metadataMissing15('))+"\n"+w[:b]+"\n"+"\n".join(c.splitlines()[:3])
headers=r'''
#include <string>
#include <cstdio>
#include <cstdint>
#include <cerrno>
#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <cstring>
#include "shared/network_buffer_guard.h"
#include "manga_work_preferences.h"
#include "manga_collections.h"
using namespace std;
using namespace m3;
static string path(const string&name){return name;}
static void persistDrainReturnMain(){}
using u64=uint64_t;static u64 fakeNow=100;static u64 osGetTime(){return fakeNow;}
'''
test=r'''
template<typename Store,typename Reader>
void check(const string&seed,Reader read,const string&valid,const string&invalid,size_t cap){
 for(int mode=0;mode<7;++mode){
  string name=seed+to_string(mode),old=name+".old",raw=invalid,backup=valid;
  if(mode==2)assert(mkdir((name+".restore.new").c_str(),0700)==0);
  if(mode==3)for(int n=1;n<=10;n++)assert(writeSyncedText(name+".corrupt"+(n==1?string():"."+to_string(n)),"occupied"));
  if(mode==4)raw=string(cap+1,'X');
  if(mode==5)backup=invalid;
  if(mode==6)raw=valid;
  if(mode!=1)assert(writeSyncedText(name,raw));
  assert(writeSyncedText(old,backup));
  Store state;string text;bool primary=false,writable=false;
  loadAuxStore03(name,state,text,primary,writable,read);
  assert(writable==(mode==0||mode==1||mode==6));assert(primary==writable);
  if(mode==0||mode==1||mode==6){
   assert(text==valid&&fileMatchesText(name,valid)&&fileMatchesText(old,valid));
   if(mode==0)assert(fileMatchesText(name+".corrupt",raw));else assert(metadataMissing15(name+".corrupt"));
   assert(atomicReplace(name,valid,true));assert(fileMatchesText(old,valid));
  }else{
   assert(fileMatchesText(name,raw)&&fileMatchesText(old,backup));
   if(mode==4)assert(metadataMissing15(name+".corrupt"));
   if(mode==2){struct stat st{};assert(stat((name+".restore.new").c_str(),&st)==0&&S_ISDIR(st.st_mode));}
  }
 }
 string name=seed+"budget";assert(writeSyncedText(name,valid));
 string text;Store state;bool primary=false,writable=false;
 network_buffer_guard::TestAvailableBytes().store(4*1024*1024);
 loadAuxStore03(name,state,text,primary,writable,read);assert(!primary&&!writable&&fileMatchesText(name,valid));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
 loadAuxStore03(name,state,text,primary,writable,read);assert(primary&&writable&&text==valid&&fileMatchesText(name,valid));
}
int main(){
 const string ref="https://mangakatana.com/manga/fixture.123";
 check<workprefs::Store>("work",readWork03,"M3WORK\t2\n"+ref+"\t1\t2\t1\t"+ref+"\n","M3WORK\t2\ninvalid\n",workprefs::MaxBytes);
 check<collections::Store>("coll",readCollections03,"M3COLL\t1\nL\t1\tPsychological\nR\t1\t"+ref+"\n","M3COLL\t1\ninvalid\n",collections::MaxBytes);

 const string wvalid="M3WORK\t2\n"+ref+"\t1\t2\t1\t"+ref+"\n",cvalid="M3COLL\t1\nL\t1\tPsychological\nR\t1\t"+ref+"\n";
 assert(writeSyncedText("workPrefs03",wvalid)&&writeSyncedText("collections03",cvalid));
 const uint64_t narrow=network_buffer_guard::kSpareHeapBytes+max(wvalid.size(),cvalid.size())+16;
 network_buffer_guard::TestAvailableBytes().store(narrow);
 string raw;workprefs::Store work;collections::Store coll;
 assert(readWork03("workPrefs03",raw,work)==WorkRead03::Unavailable&&raw.empty()&&work.values.empty());
 assert(readCollections03("collections03",raw,coll)==WorkRead03::Unavailable&&raw.empty()&&coll.lists.empty());
 loadWork03();loadCollections03();
 assert(!workLoaded03&&!collLoaded03&&!workWritable03&&!collWritable03&&workRetryAt03==5100&&collRetryAt03==5100);
 assert(fileMatchesText("workPrefs03",wvalid)&&fileMatchesText("collections03",cvalid));
 assert(metadataMissing15("workPrefs03.corrupt")&&metadataMissing15("collections03.corrupt"));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);fakeNow=5099;
 loadWork03();loadCollections03();assert(!workLoaded03&&!collLoaded03);
 fakeNow=5100;loadWork03();loadCollections03();
 assert(workLoaded03&&collLoaded03&&workWritable03&&collWritable03);
 assert(workprefs::Serialize(workPrefs03)==wvalid&&collections::Serialize(collections03)==cvalid);
 puts("PASS raw read within budget, parse refusal classified unavailable, exact timed retry in both live loaders");
 // Restore only when both the original and backup can be read/validated.
 workLoaded03=collLoaded03=false;workRetryAt03=collRetryAt03=0;workPrefs03=workprefs::Store{};collections03=collections::Store{};
 assert(writeSyncedText("workPrefs03.old",wvalid)&&writeSyncedText("collections03.old",cvalid));
 const string wbad="M3WORK\t2\nbad\n",cbad="M3COLL\t1\nbad\n";
 assert(writeSyncedText("workPrefs03",wbad)&&writeSyncedText("collections03",cbad));
 network_buffer_guard::TestAvailableBytes().store(narrow);fakeNow=6000;loadWork03();loadCollections03();
 assert(!workLoaded03&&!collLoaded03&&!workWritable03&&!collWritable03);
 assert(fileMatchesText("workPrefs03",wbad)&&fileMatchesText("collections03",cbad));
 assert(fileMatchesText("workPrefs03.old",wvalid)&&fileMatchesText("collections03.old",cvalid));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);fakeNow=11000;loadWork03();loadCollections03();
 assert(workLoaded03&&collLoaded03&&workWritable03&&collWritable03);
 assert(fileMatchesText("workPrefs03",wvalid)&&fileMatchesText("collections03",cvalid));
 assert(fileMatchesText("workPrefs03.corrupt",wbad)&&fileMatchesText("collections03.corrupt",cbad));
 assert(fileMatchesText("workPrefs03.old",wvalid)&&fileMatchesText("collections03.old",cvalid));
 puts("PASS deferred backup restoration, exact corrupted primary kept");
 puts("PASS actual auxiliary metadata recovery: valid, malformed, missing, blocked temp, occupied slots, oversized, invalid backup, low heap and retry");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(headers+chunks+test)
 subprocess.run(['g++','-std=c++11','-O1','-g','-fsanitize=address,undefined','-no-pie','-DMANGA_NETWORK_BUFFER_TEST','-I'+str(root/'include'),str(p/'t.cpp'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],cwd=p,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=True)
