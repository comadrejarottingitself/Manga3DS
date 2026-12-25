#include "manga_sd_delete.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>

using namespace m3;
using namespace m3::sddelete;
using std::string;
using std::vector;

static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)){ std::cerr << __FILE__ << ':' << __LINE__ << " failed: " #x << '\n'; std::abort(); } }while(false)

int main(int argc, char **argv){
  CHECK(argc==2); const string dir=argv[1];
  const string a="https://mangapill.com/manga/1234/series-a", b="https://mangapill.com/manga/5678/series-b";
  const string one="Series A - 1 P-abc.cbz", two="Series A - 2 P-def.cbz", three="Series B - 1 P-ghi.cbz", local="My local comic.cbz";
  const std::map<string,string> refs={{one,a},{two,a},{three,b},{"../escape.cbz",a},{"bad:cbz.cbz",a}};
  const auto owner=[&](const string &f){auto i=refs.find(f);return i==refs.end()?f:i->second;};
  const auto isSeries=[](const string &u){return m3::series(u,m3::base(u));};
  CHECK(isSeries(a)&&isSeries(b));
  CHECK(!isSeries("https://example.invalid/manga/1234/series-a"));
  const vector<string> files={one,two,three,local,one,"../escape.cbz","bad:cbz.cbz","wrong.txt","/abs.cbz","a\\b.cbz"};
  CHECK(Plan(files,one,false,owner,isSeries)==vector<string>{one});
  CHECK(Plan(files,one,true,owner,isSeries)==(vector<string>{one,two}));
  CHECK(Plan(files,local,true,owner,isSeries)==vector<string>{local});
  CHECK(Plan(files,"not present.cbz",true,owner,isSeries).empty());
  CHECK(Plan(files,"../escape.cbz",true,owner,isSeries).empty());
  CHECK(!SafeCbzBasename("ab\ncd.cbz"));
  CHECK(!SafeCbzBasename("ab:cd.cbz"));
  CHECK(!SafeCbzBasename("ab\\cd.cbz"));
  CHECK(!SafeCbzBasename("/ab.cbz"));
  CHECK(!SafeCbzBasename(".cbz"));
  CHECK(!SafeCbzBasename("wrong.txt"));
  CHECK(SafeCbzBasename("読書 capítulo.cbz"));

  const auto fakeSize=[&](const string &f,uint64_t &n){n=f==one?12345:67890;return f==one||f==two;};
  auto measured=Measure({one,one,two},fakeSize);
  CHECK(measured.complete&&measured.bytes==80235);
  CHECK(!Measure({one,"../escape.cbz"},fakeSize).complete);
  CHECK(!Measure({one,three},fakeSize).complete);
  SizeEstimate overflow;overflow.Add(UINT64_MAX,true);overflow.Add(1,true);
  CHECK(!overflow.complete&&overflow.bytes==UINT64_MAX);
  const auto partialMeasured=ExecuteMeasured({one,two,two,three},fakeSize,[&](const string&f){return f==one;});
  CHECK(partialMeasured.result.removed==vector<string>{one}&&partialMeasured.result.failed==2);
  CHECK(partialMeasured.size.complete&&partialMeasured.size.bytes==12345);
  const auto unknown=ExecuteMeasured({three},fakeSize,[](const string&){return true;});
  CHECK(!unknown.size.complete&&unknown.result.removed.size()==1);

  // Simulate SD contents and persistence markers with real temporary files.
  for(const auto &name:vector<string>{one,two,three,local,"history","progressV2","page1","resume1","saved","ref1"}){
    std::ofstream f(dir+"/"+name);f<<"immutable-"<<name;CHECK(bool(f));
  }
  auto present=[&](const string &f){return access((dir+"/"+f).c_str(),F_OK)==0;};
  auto read=[&](const string &f){std::ifstream in(dir+"/"+f);return string(std::istreambuf_iterator<char>(in),{});};
  auto unlinkFile=[&](const string &f){return unlink((dir+"/"+f).c_str())==0;};
  auto p=ProjectHistory(one,present,owner,isSeries);CHECK(p.key==a&&p.local==one);
  p=ProjectHistory(local,present,owner,isSeries);CHECK(p.key==local&&p.local==local);
  p=ProjectHistory(a,present,owner,isSeries);CHECK(p.key==a&&p.local.empty());

  // Cancel: planning is side-effect-free, no unlink callback invoked.
  auto plan=Plan(files,one,true,owner,isSeries);CHECK(present(one)&&present(two));
  const auto partial=Execute(plan,[&](const string &f){return f==two?false:unlinkFile(f);});
  CHECK(partial.removed==vector<string>{one}&&partial.failed==1);
  CHECK(!present(one)&&present(two)&&present(three)&&present(local));
  p=ProjectHistory(one,present,owner,isSeries);CHECK(p.key==a&&p.local.empty());
  CHECK(ProjectHistory("../escape.cbz",present,owner,isSeries).key.empty());
  CHECK(ProjectHistory("unlinked.cbz",present,owner,isSeries).key.empty());
  for(const auto &name:vector<string>{"history","progressV2","page1","resume1","saved","ref1"})CHECK(read(name)=="immutable-"+name);

  // D entries and parallel chapter URLs remain aligned after partial success.
  uid::Library lib; auto &work=lib.works["A"];work.id="A";work.canonicalTitle="Series A";
  uid::Ref ref;ref.provider='P';ref.url=a;work.refs={ref};work.history={a};work.favorites={a};
  work.downloads={one,two};work.downloadUrls={"chapter-one","chapter-two"};
  auto &workB=lib.works["B"];workB.id="B";workB.downloads={three};workB.downloadUrls={"chapter-three"};
  auto &offline=lib.works["local"];offline.id="local";offline.downloads={local};offline.downloadUrls={""};
  const auto orig=uid::SerializeLibrary(lib);
  CHECK(!ReconcileAvailability(lib,{two,three,local},false));CHECK(uid::SerializeLibrary(lib)==orig);
  CHECK(DetachRemoved(lib,partial.removed));CHECK(work.downloads==vector<string>{two});
  CHECK(work.downloadUrls==vector<string>{"chapter-two"});
  CHECK(work.history==vector<string>{a}&&work.favorites==vector<string>{a}&&work.refs.size()==1&&work.refs.front().url==a);
  CHECK(workB.downloads==vector<string>{three}&&workB.downloadUrls==vector<string>{"chapter-three"});
  CHECK(!DetachRemoved(lib,partial.removed));

  // Reopen persists remaining D entries exactly; stale record after simulated
  // interruption is repaired on a complete SD scan, never on a failed scan.
  uid::Library reopened;CHECK(uid::ParseLibrary(uid::SerializeLibrary(lib),reopened));
  CHECK(reopened.works.at("A").downloads==vector<string>{two});
  CHECK(reopened.works.at("A").downloadUrls==vector<string>{"chapter-two"});
  CHECK(reopened.works.at("A").history==vector<string>{a});
  CHECK(uid::ParseLibrary(orig,reopened));
  CHECK(ReconcileAvailability(reopened,{two,three,local},true));
  CHECK(reopened.works.at("A").downloads==vector<string>{two});
  CHECK(reopened.works.at("A").downloadUrls==vector<string>{"chapter-two"});
  CHECK(reopened.works.at("A").history==vector<string>{a}&&reopened.works.at("A").favorites==vector<string>{a});

  // Raw offline marker can be restored by re-adding exactly the same file,
  // but must not appear as an openable fake or unrelated online work meanwhile.
  auto offlineDeleted=Execute(Plan(files,local,true,owner,isSeries),unlinkFile);
  CHECK(offlineDeleted.removed==vector<string>{local}&&offlineDeleted.failed==0);
  CHECK(ProjectHistory(local,present,owner,isSeries).key.empty());
  CHECK(DetachRemoved(lib,offlineDeleted.removed));CHECK(offline.downloads.empty());
  std::ofstream(dir+"/"+local)<<"restored";
  p=ProjectHistory(local,present,owner,isSeries);CHECK(p.key==local&&p.local==local);

  // Duplicate and path traversal injection do not cause repeated/unsafe unlink.
  unsigned calls=0;
  auto unsafe=Execute({"../escape.cbz","/test.cbz",two,two},[&](const string &f){++calls;return unlinkFile(f);});
  CHECK(calls==1&&unsafe.failed==2&&unsafe.removed==vector<string>{two});
  CHECK(!present(two)&&present(three));
  CHECK(DetachRemoved(lib,unsafe.removed));CHECK(work.downloads.empty()&&work.downloadUrls.empty());
  CHECK(work.history==vector<string>{a}&&work.favorites==vector<string>{a});
  CHECK(mkdir((dir+"/directory.cbz").c_str(),0700)==0);
  CHECK(Execute({"directory.cbz"},unlinkFile).failed==1&&present("directory.cbz"));
  // Nonparallel legacy data cannot shift the remaining URL to another file.
  work.downloads={one,two,three};work.downloadUrls={"chapter-one"};
  CHECK(DetachRemoved(lib,{one}));CHECK(work.downloads==(vector<string>{two,three}));
  CHECK(work.downloadUrls.empty()||(work.downloadUrls.size()==1&&work.downloadUrls.front().empty()));
  for(const auto &name:vector<string>{"history","progressV2","page1","resume1","saved","ref1"})CHECK(read(name)=="immutable-"+name);
  std::cout << "R12 SD deletion: " << checks << " checks passed\n";
}
