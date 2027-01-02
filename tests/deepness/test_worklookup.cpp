#include "manga_work_preferences.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace std;using namespace m3;
static workprefs::Value slow(const workprefs::Store&s,const vector<string>&keys,workprefs::Field f){
 workprefs::Value v;for(const auto&k:keys){auto it=s.values.find({k,f});if(it!=s.values.end()&&it->second.seq>v.seq)v=it->second;}return v;
}
int main(){
 mt19937 rng(62761);size_t queries=0;
 vector<string> refs;for(int n=0;n<150;++n)refs.push_back("https://mangakatana.com/manga/"+to_string(n)+string(n%100,'q')+".1");
 for(int trial=0;trial<100;++trial){
  workprefs::Store s;
  for(unsigned n=0,limit=rng()%600;n<limit;++n){int f=rng()%4,v=(int)(rng()%7)-1;uint64_t seq=rng()%9;auto&r=refs[rng()%refs.size()];s.values[{r,(workprefs::Field)f}]={v,seq,refs[rng()%refs.size()]};}
  for(int test=0;test<100;++test){
   vector<string> keys;for(unsigned i=0,n=rng()%5;i<n;++i)keys.push_back(rng()%5==0?"https://missing.invalid/"+to_string(rng()):refs[rng()%refs.size()]);
   if(test%7==0&&!keys.empty())keys.push_back(keys.front());
   auto numbers=workprefs::GetNumbers(s,keys);
   for(int f=0;f<4;++f){auto field=(workprefs::Field)f;auto original=slow(s,keys,field),actual=workprefs::Get(s,keys,field);
    assert(actual.value==original.value&&actual.seq==original.seq&&actual.ref==original.ref);
    assert(workprefs::GetNumber(s,keys,field)==original.value);
    assert(numbers.value[f]==original.value&&numbers.seq[f]==original.seq);}
   ++queries;
  }
 }
 cout<<"PASS "<<queries<<" work option queries, exact ties/missing/duplicates/reset/ref, scalar and batch"<<endl;
}
