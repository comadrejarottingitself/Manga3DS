#include "manga_migration.h"
#include "library_build_before_chapter.inc"
#include "library_load_before_chapter.inc"
#include <cassert>
#include <cstdio>
using namespace m3;using namespace std;
struct Mem:mig::Fs{
 map<string,string> files;bool exists(const string&n)override{return files.count(n)!=0;}
 string read(const string&n)override{auto it=files.find(n);return it==files.end()?string():it->second;}
 bool writeAtomic(const string&n,const string&c)override{files[n]=c;return true;}
 bool remove(const string&n)override{return files.erase(n)!=0;}
};
static string chapter(const uid::Library&lib,const string&parent,const string&file){
 for(const auto&kv:lib.works)for(const auto&r:kv.second.refs)if(r.url==parent)
  for(size_t i=0;i<kv.second.downloads.size();++i)if(kv.second.downloads[i]==file)return i<kv.second.downloadUrls.size()?kv.second.downloadUrls[i]:"";
 return "not-found";
}
int main(){
 const string a=K+"/manga/work-a.123",b=K+"/manga/work-b.456",ac=a+"/c1",bc=b+"/c2";
 mig::LegacyInputs v;v.history={a,b};v.saved={a,b};v.downloads={{"shared.cbz",a},{"shared.cbz",b},{"wrong.cbz",a},{"later.cbz",a},{"later.cbz",a},{"offline.cbz",""}};v.downloadChapters={"",bc,bc,"",ac,bc};
 Mem oldFs,newFs;uid::Library old,now;mig::Report x,y;
 assert(mig::LoadOrMigrateBeforeChapter(oldFs,v,old,x)&&mig::LoadOrMigrate(newFs,v,now,y));
 assert(chapter(old,a,"shared.cbz")==bc); // reproduced incorrect cross-owner fill
 assert(chapter(now,a,"shared.cbz").empty()&&chapter(now,b,"shared.cbz")==bc);
 assert(chapter(now,a,"wrong.cbz").empty()&&chapter(now,a,"later.cbz")==ac);
 bool offline=false;for(const auto&kv:now.works)for(size_t i=0;i<kv.second.downloads.size();++i)if(kv.second.downloads[i]=="offline.cbz"){offline=true;assert(kv.second.downloadUrls[i].empty());}
 assert(offline);assert(y.history==x.history&&y.favorites==x.favorites&&y.downloads==x.downloads);
 // Canonical proof for a duplicate is sufficient to remove only its stale
 // D availability, never other metadata. Unproven duplicates stay.
 v.downloadVerified={0,1,0,0,0,0};
 Mem proofFs;uid::Library proof;mig::Report rp;assert(mig::LoadOrMigrate(proofFs,v,proof,rp));
 assert(chapter(proof,a,"shared.cbz")=="not-found"&&chapter(proof,b,"shared.cbz")==bc&&rp.history==y.history&&rp.favorites==y.favorites&&rp.downloads==y.downloads-1);
 // Valid same-owner online and independent offline records are exactly
 // identical to preceding migration including output files and report.
 mig::LegacyInputs good;good.history={a,b};good.saved={a};good.downloads={{"a.cbz",a},{"b.cbz",b},{"local.cbz",""},{"same.cbz",a},{"same.cbz",a}};good.downloadChapters={ac,bc,"","",ac};
 Mem p,q;uid::Library u,w;mig::Report pr,qr;assert(mig::LoadOrMigrateBeforeChapter(p,good,u,pr)&&mig::LoadOrMigrate(q,good,w,qr));assert(uid::SerializeLibrary(u)==uid::SerializeLibrary(w)&&p.files==q.files&&pr.Summary()==qr.Summary());
 puts("PASS wrong cross-owner chapter reproduced and refused; valid migration exact, proven duplicate correction, offline preserved");
}
