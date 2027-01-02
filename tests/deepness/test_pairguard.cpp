#include "pairguard_old.h"
#include "manga_registered_pairs.h"
#include "shared/network_buffer_guard.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace std;using namespace m3;
static uid::Ref ref(int p,int n){uid::Ref r;const auto k=to_string(n);r.url=p==0?"https://mangakatana.com/manga/fixture-"+k+"."+k:p==1?"https://mangapill.com/manga/"+k+"/fixture-"+k:p==2?"https://remanga.org/titles/fixture-"+k:"https://invalid.invalid/"+k;return r;}
static void eq(const uid::Library&lib,const vector<string>&queries){
 RegisteredPairOld before(lib);RegisteredPairIndex03 after(lib);assert(before.complete()==after.complete());
 for(const auto&u:queries){auto*a=before.Find(u),*b=after.Find(u);assert(bool(a)==bool(b));if(a)assert(*a==*b);}
}
int main(){uid::Library empty;eq(empty,{"none"});RegisteredPairIndex03 disabled(empty,false);assert(!disabled.complete()&&!disabled.Find("none"));
 mt19937 rng(7891);size_t queries=0;
 for(int trial=0;trial<100;++trial){uid::Library lib;vector<string> q;for(unsigned i=0,n=20+rng()%300;i<n;++i){auto&w=lib.works[to_string(i)];for(unsigned j=0,k=rng()%7;j<k;++j){auto r=ref(rng()%4,rng()%100);w.refs.push_back(r);q.push_back(r.url);}}q.push_back("absent");eq(lib,q);queries+=q.size();}
 uid::Library big;vector<string> q;for(int i=0;i<1025;++i){auto&w=big.works[to_string(i)];auto a=ref(0,i),b=ref(1,i);w.refs={a,b};q.push_back(a.url);}
 eq(big,q);RegisteredPairIndex03 over(big);assert(!over.complete()&&!over.Find(q.front()));
 big.works.erase("1024");eq(big,q);RegisteredPairIndex03 cap(big);assert(cap.complete());
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);RegisteredPairIndex03 low(big);assert(!low.complete()&&!low.Find(q.front()));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);eq(big,q);RegisteredPairIndex03 retry(big);assert(retry.complete()&&retry.Find(q.front()));
 cout<<"PASS "<<queries<<" randomized duplicate/incompatible queries; empty, disabled, cap, low-heap and retry"<<endl;
}
