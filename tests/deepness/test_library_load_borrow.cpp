#include "manga_migration.h"
#include "library_load_before.inc"
#include <cassert>
#include <random>
#include <cstdio>
using namespace m3;using namespace std;
struct Mem:mig::Fs{
 map<string,string> files;set<string> failRead,failWrite;
 bool exists(const string&n)override{return files.count(n)!=0;}
 string read(const string&n)override{auto it=files.find(n);return it==files.end()?string():it->second;}
 mig::ReadState readChecked(const string&n,string&out)override{out.clear();if(failRead.count(n))return mig::ReadState::Error;if(!exists(n))return mig::ReadState::Missing;out=read(n);return mig::ReadState::Valid;}
 bool writeAtomic(const string&n,const string&c)override{if(failWrite.count(n))return false;files[n]=c;return true;}
 bool remove(const string&n)override{return files.erase(n)!=0;}
};
int main(){
 mt19937 rng(7775);
 for(int trial=0;trial<400;++trial){
  mig::LegacyInputs inputs;Mem a;uid::Library seed;vector<string> parents;
  for(int n=0;n<12;++n){
   const string url=K+"/manga/fixture-"+to_string(n)+"."+to_string(n+1);parents.push_back(url);
   if(rng()%2)inputs.history.push_back(url);if(rng()%2)inputs.saved.push_back(url);
   if(rng()%2){inputs.downloads.emplace_back("file-"+to_string(n)+".cbz",url);inputs.downloadChapters.push_back(url+"/c1");inputs.downloadVerified.push_back(0);}
   if(rng()%2)inputs.refFiles.push_back(url);
  }
  mig::Report rr;seed=mig::BuildLibraryFromLegacy(locale::Lang::En,inputs,rr);
  const string valid=uid::SerializeLibrary(seed);
  if(trial%3==0)inputs.history.clear();
  if(trial%5==0)inputs.saved.clear();
  if(trial%7!=0)a.files["history"]=parents[1]+"\r\n"+parents[0]+"\n";
  if(trial%4!=0)a.files["saved"]=parents[2]+"\n";
  switch(trial%6){
   case 0:a.files["libraryV2"]=valid;break;
   case 1:a.files["libraryV2"]="malformed\n";a.files["libraryV2.old"]=valid;break;
   case 2:a.files["libraryV2"]=valid+"unknown row\n";break;
   case 3:a.files["libraryV2"]="broken\n";a.files["libraryV2.old"]="also broken\n";break;
   case 4:a.files["libraryV2.old"]=valid;break;
   default:break;
  }
  if(trial%13==0)a.failRead.insert("libraryV2");
  if(trial%17==0)a.failWrite.insert("libraryV2.unknown");
  if(trial%19==0)a.failWrite.insert("libraryV2");
  if(trial%23==0)a.failWrite.insert("libraryV2.corrupt");
  if(trial%29==0)a.failWrite.insert("libraryV2.old");
  Mem b=a;uid::Library x,y;mig::Report p,q;
  const bool u=mig::LoadOrMigrateBefore(a,inputs,x,p),v=mig::LoadOrMigrate(b,inputs,y,q);
  assert(u==v&&uid::SerializeLibrary(x)==uid::SerializeLibrary(y)&&p.Summary()==q.Summary()&&a.files==b.files);
 }
 puts("PASS 400 randomized exact library-load/migration cases incl fallback, recovery, unknown rows, write and read faults");
}
