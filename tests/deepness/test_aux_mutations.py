#!/usr/bin/env python3
from pathlib import Path
import tempfile,subprocess,os,sys
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path(__file__).resolve().parents[2];proposal=root/'include'
src=(root/'source/manga.cpp').read_text();i=src.index('static const size_t kMaxMetadataBytes');j=src.index('// Local page markers are small',i)
w=(proposal/'manga_work_preferences_store.inc').read_text()
a=w.index('static vector<string> workKeys03');b=w.index('static bool auxLowHeap03=');e=w.index('static bool manageCollections03')
c=(proposal/'manga_collections_store.inc').read_text()
enum=next(x for x in (root/"include/manga_home.inc").read_text().splitlines() if x.startswith("enum class WorkRead03"))
chunks=src[i:j]+"\n"+enum+"\n"+next(x for x in src.splitlines() if x.startswith('static bool metadataMissing15('))+"\n"+w[:a]+"\nstatic vector<string> workKeys03(const string&u){return {u};}\n"+w[b:e]+"\n"+c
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
using namespace std;using namespace m3;using u64=uint64_t;using List=vector<string>;
static string path(const string&name){return name;}static void persistDrainReturnMain(){}
static u64 fakeNow=100;static u64 osGetTime(){return fakeNow;}
static bool stop=false;static bool aptMainLoop(){return true;}
static string base(const string&u){return u;}static bool series(const string&u,const string&){return u.compare(0,8,"https://")==0;}
static char providerOf(const string&u){return series(u,u)?'K':0;}static string tr(const string&s){return s;}
static vector<int> selections;static vector<string> notices;static size_t sel=0;
static int pick(const string&,const List&,int&,const string&,const string& = ""){assert(sel<selections.size());return selections[sel++];}
static string keyinput(){return "New name";}static void notice(const string&s){notices.push_back(s);}
static List results;static string query;static int cursor[5]={},tab=0;
'''
test=r'''
int main(){
 workprefs::Store work;collections::Store coll;
 const string u="https://mangakatana.com/manga/primary.1";
 for(int i=0;i<256;++i){string r=i==0?u:"https://mangakatana.com/manga/"+to_string(i)+string(90,'q')+".1";work.values[{r,workprefs::Field::Status}]={0,(uint64_t)i+1,r};work.seq=i+1;}
 coll.lists.emplace_back(1,"Small");coll.lists[0].refs.push_back(u);
 coll.lists.emplace_back(2,"Large");for(int i=0;i<511;++i)coll.lists[1].refs.push_back("https://mangakatana.com/manga/"+to_string(i)+string(90,'q')+".1");
 const string wbefore=workprefs::Serialize(work),cbefore=collections::Serialize(coll);
 assert(wbefore.size()==workprefs::SerializedSize(work)&&cbefore.size()==collections::SerializedSize(coll));
 assert(writeSyncedText("workPrefs03",wbefore)&&writeSyncedText("collections03",cbefore));
 loadWork03();loadCollections03();assert(workLoaded03&&workWritable03&&collLoaded03&&collWritable03);
 const uint64_t narrow=network_buffer_guard::kSpareHeapBytes+1024;
 network_buffer_guard::TestAvailableBytes().store(narrow);
 assert(!writeWork03(u,workprefs::Field::Status,1)&&auxLowHeap03&&workWritable03&&fileMatchesText("workPrefs03",wbefore)&&metadataMissing15("workPrefs03.old"));
 // Small collection opens without copying the entire 512-ref store even
 // when the same heap budget refuses to stage a mutation.
 selections={0,0};sel=0;notices.clear();assert(!manageCollections03("")&&sel==2&&results==List{u}&&query=="Small"&&tab==1&&notices.empty());
 selections={0,-1};sel=0;notices.clear();assert(!manageCollections03(u)&&sel==2&&notices==vector<string>{"Memoria insuficiente"}&&fileMatchesText("collections03",cbefore));
 collections::Store next=coll;assert(collections::Toggle(next,1,u));const string cafter=collections::Serialize(next);
 assert(!commitCollections03(next)&&auxLowHeap03&&collWritable03&&fileMatchesText("collections03",cbefore)&&metadataMissing15("collections03.old"));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
 workprefs::Store expected;assert(workprefs::Stage(work,{u},workprefs::Field::Status,1,u,expected));
 const string wafter=workprefs::Serialize(expected);
 assert(writeWork03(u,workprefs::Field::Status,1)&&!auxLowHeap03&&fileMatchesText("workPrefs03",wafter)&&fileMatchesText("workPrefs03.old",wbefore)&&workText03==wafter);
 assert(commitCollections03(next)&&!auxLowHeap03&&fileMatchesText("collections03",cafter)&&fileMatchesText("collections03.old",cbefore)&&collText03==cafter);
 puts("PASS actual staged mutations refused without discarding live state, small read-only collection opens, exact retry and backups");
 const string external="unexpected bytes";
 assert(writeSyncedText("workPrefs03",external)&&writeSyncedText("collections03",external));
 assert(!writeWork03(u,workprefs::Field::Status,2)&&!workWritable03&&fileMatchesText("workPrefs03",external)&&fileMatchesText("workPrefs03.old",wbefore));
 collections::Store c;assert(!commitCollections03(c)&&!collWritable03&&fileMatchesText("collections03",external)&&fileMatchesText("collections03.old",cbefore));
 puts("PASS exact conflict detection retains external bytes and last valid backup");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(headers+chunks+test)
 subprocess.run(['g++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-no-pie','-DMANGA_NETWORK_BUFFER_TEST','-I'+str(proposal),'-I'+str(root/'include'),str(p/'t.cpp'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],cwd=p,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'},check=True)
