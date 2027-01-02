#include "manga_migration.h"
#include <cassert>
#include <cstdio>
#include <random>
#include "download_identity_before.inc"
using namespace m3;using namespace std;
static uid::Work work(const string&id,const string&url){
 uid::Work w;w.id=id;w.lang=locale::ProviderLang(providerOf(url));w.normKey=id;w.canonicalTitle=id;
 uid::Ref r;r.url=url;r.provider=providerOf(url);r.slug=id;w.refs.push_back(r);w.history.push_back(url);w.favorites.push_back(url);return w;
}
int main(){
 const string a=K+"/manga/target.123",b=K+"/manga/other.456",c=a+"/c2",d=a+"/c3";
 uid::Library lib;lib.works["right"]=work("right",a);lib.works["wrong"]=work("wrong",b);
 auto&right=lib.works["right"];auto&wrong=lib.works["wrong"];
 right.downloads={"file.cbz","file.cbz","other.cbz"};right.downloadUrls={d,c,a+"/c9"};
 wrong.downloads={"unrelated.cbz","file.cbz","legacy.cbz"};wrong.downloadUrls={b+"/c1",b+"/c5",b+"/c7"};
 const auto beforeRepair=lib;
 auto rHistory=right.history,rFavorites=right.favorites,wHistory=wrong.history,wFavorites=wrong.favorites;
 mig::LegacyInputs inputs;inputs.downloads={{"file.cbz",a},{"legacy.cbz",a}};inputs.downloadChapters={c,a+"/c4"};inputs.downloadVerified={1,0};
 assert(mig::RepairVerifiedDownloads(lib,inputs));
 assert((right.downloads==vector<string>{"file.cbz","other.cbz"})&&(right.downloadUrls==vector<string>{c,a+"/c9"}));
 assert((wrong.downloads==vector<string>{"unrelated.cbz","legacy.cbz"})&&(wrong.downloadUrls==vector<string>{b+"/c1",b+"/c7"}));
 assert(right.history==rHistory&&right.favorites==rFavorites&&wrong.history==wHistory&&wrong.favorites==wFavorites);
 const string stable=uid::SerializeLibrary(lib);assert(!mig::RepairVerifiedDownloads(lib,inputs)&&uid::SerializeLibrary(lib)==stable);
 auto missing=lib;missing.works["right"].downloads.clear();missing.works["right"].downloadUrls.clear();missing.works["wrong"].downloads.push_back("file.cbz");missing.works["wrong"].downloadUrls.push_back(b+"/c5");
 const string m=uid::SerializeLibrary(missing);assert(!mig::RepairVerifiedDownloads(missing,inputs)&&uid::SerializeLibrary(missing)==m);
 auto amb=lib;amb.works["duplicate"]=work("duplicate",a);amb.works["wrong"].downloads.push_back("file.cbz");amb.works["wrong"].downloadUrls.push_back(b+"/c5");
 const string am=uid::SerializeLibrary(amb);assert(!mig::RepairVerifiedDownloads(amb,inputs)&&uid::SerializeLibrary(amb)==am);
 auto ambiguousInput=inputs;ambiguousInput.downloads.push_back({"file.cbz",b});ambiguousInput.downloadChapters.push_back(b+"/c1");ambiguousInput.downloadVerified.push_back(1);
 const string m2=uid::SerializeLibrary(missing);assert(!mig::RepairVerifiedDownloads(missing,ambiguousInput)&&uid::SerializeLibrary(missing)==m2);
 // Randomized malformed and contradictory input against preceding exact
 // production implementation; test same flags and serialized library bytes.
 mt19937 rng(908561);for(int trial=0;trial<1000;++trial){
  uid::Library aLib;vector<string> urls;
  for(int n=0;n<20;++n){
   const string url=K+"/manga/fixture-"+to_string(n)+"."+to_string(n+1);urls.push_back(url);
   auto w=work("work-"+to_string(n),url);if(n&&rng()%8==0)w.refs.push_back(aLib.works["work-"+to_string(n-1)].refs.front());
   for(int f=0;f<int(rng()%5);++f){
    w.downloads.push_back("file-"+to_string(rng()%32)+".cbz");if(rng()%5)w.downloadUrls.push_back(url+"/c"+to_string(rng()%5));
   }
   aLib.works[w.id]=w;
  }
  mig::LegacyInputs rand;
  for(int i=0;i<50;++i){const string&u=urls[rng()%urls.size()];rand.downloads.emplace_back("file-"+to_string(rng()%32)+".cbz",u);rand.downloadChapters.push_back(rng()%8?u+"/c"+to_string(rng()%5):"bad");rand.downloadVerified.push_back(rng()%2);}
  auto bLib=aLib;const bool x=mig::RepairVerifiedDownloadsBefore(aLib,rand),y=mig::RepairVerifiedDownloads(bLib,rand);assert(x==y&&uid::SerializeLibrary(aLib)==uid::SerializeLibrary(bLib));
 }
 #if defined(MANGA_NETWORK_BUFFER_TEST)
 auto pressure=beforeRepair;const auto before=uid::SerializeLibrary(pressure);network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);
 assert(!mig::RepairVerifiedDownloads(pressure,inputs)&&uid::SerializeLibrary(pressure)==before);
 #endif
 puts("PASS verified downloads only: exact correction, duplicate removal, unrelated records, idempotence, absent and ambiguous target");
}
