#include "manga_grouping.h"
#include "manga_search_unified.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <random>
using namespace m3;
using namespace std;
using locale::Lang;
static map<string,string> unifiedAlternates;
static vector<pair<string,string>> effects;
static vector<map<string,string>> snapshots;
static void persistAlternates(){snapshots.push_back(unifiedAlternates);}
static void reconcileProgressKeys(){assert(!snapshots.empty()&&snapshots.back()==unifiedAlternates);}
#include "common.inc"
#include "before.inc"
#include "after.inc"
static string u(int p,string k,int id){
 switch(p){
 case 0:return P+"/manga/"+to_string(id+1)+"/"+k;
 case 1:return K+"/manga/"+k+"."+to_string(id+1);
 case 2:return L+"/manga/ABCDEF"+to_string(id)+"/"+k;
 case 3:return I+"/ver/manga/"+k+"/00000000-0000-0000-0000-"+to_string(id+100000000000ULL);
 case 4:return RSITE+"/titles/"+k;
 case 5:return MSITE+"/manga/"+k;
 default:return "SD:/"+k;
 }
}
struct Result{List rows;map<string,string> alts,live;vector<map<string,string>> changes;};
static Result run(bool candidate,const List&v,const map<string,string>&a,const map<string,string>&m,bool alias){
 unifiedAlternates=m;snapshots.clear();map<string,string> alts=a;
 map<string,string>&out=alias?unifiedAlternates:alts;
 List r=candidate?groupReliable(v,out):groupReliableBefore(v,out);
 return {r,out,unifiedAlternates,snapshots};
}
static void eq(const List&v,const map<string,string>&a,const map<string,string>&m,bool alias=false){
 auto x=run(false,v,a,m,alias),y=run(true,v,a,m,alias);
 assert(x.rows==y.rows&&x.alts==y.alts&&x.live==y.live);
 #ifdef M3_SAVED_GROUP_BATCH_BASELINE
 assert(y.changes==x.changes);
 #endif
 assert(y.changes.size()<=x.changes.size());
 if(x.changes.empty())assert(y.changes.empty());
 else {
  assert(!y.changes.empty()&&x.changes.back()==y.changes.back());
  size_t i=0;for(const auto&snap:y.changes){while(i<x.changes.size()&&x.changes[i]!=snap)++i;assert(i<x.changes.size());++i;}
 }
}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 List cases={u(0,"takopi-s-original-sin",1),u(1,"takopii-no-genzai",0),u(1,"takopi-no-genzai",2),u(1,"takopi-no-genzai",2),u(1,"",1),u(1,".",0),u(0,"a",1),u(5,"a",1),u(4,"A",1),"https://invalid/foo","x","","https://mangapill.com/manga/7/a/","https://mangakatana.com/manga/a.7"};
 map<string,string> a={{"previous","keep"}},m={{cases[0],cases[1]},{cases[2],cases[0]},{cases[4],cases[6]},{cases[8],cases[7]}};
 eq(cases,a,m);eq(cases,a,m,true);
 mt19937 rng(17313);
 const vector<string> keys={"a","A","b","bc","takopi-s-original-sin","takopii-no-genzai","unrelated-2",string(500,'q'),"","."};
 #ifdef M3_SAVED_GROUP_INDEX_BASELINE
 for(int t=0;t<400;++t){
#else
 for(int t=0;t<500;++t){
#endif
  List v;map<string,string> map1,map2;
  #ifdef M3_SAVED_GROUP_INDEX_BASELINE
  unsigned n=(t%2==0?128+rng()%300:rng()%60);
#else
  unsigned n=rng()%60;
#endif
  for(unsigned i=0;i<n;++i){
   if(!v.empty()&&rng()%5==0)v.push_back(v[rng()%v.size()]);
   else{auto x=u(rng()%7,keys[rng()%keys.size()],rng()%6);if(rng()%5==0)x+="/";v.push_back(x);}
  }
  #ifdef M3_SAVED_GROUP_INDEX_BASELINE
  n=(t%2==0?100+rng()%180:rng()%45);
#else
  n=rng()%45;
#endif
  if(!v.empty())for(unsigned i=0;i<n;++i){auto x=v[rng()%v.size()],y=v[rng()%v.size()];map1[x]=y;if(rng()%2)map2[y]=x;}
  eq(v,map1,map2);eq(v,map1,map2,true);
 }
 List disjoint;for(int n=0;n<100;n++){const string key="batch-pair-"+to_string(n);disjoint.push_back(u(0,key,n));disjoint.push_back(u(1,key,n));}
 auto immediate=run(false,disjoint,{}, {},false),batched=run(true,disjoint,{}, {},false);
 #ifdef M3_SAVED_GROUP_BATCH_BASELINE
 assert(immediate.changes==batched.changes&&batched.changes.size()==1);
 for(int n:{30,240,1000})for(int shape=0;shape<3;++shape){
  List rows;map<string,string> edges;
  for(int i=0;i<n;++i){int prov=shape==0?0:shape==1?2*(i%3):i%2;rows.push_back(u(prov,"single-source-"+to_string(i),i));}
  for(size_t i=1;i<rows.size();i+=17){edges[rows[i]]=rows[i-1];edges[rows[i-1]]=rows[i];}
  eq(rows,a,edges);eq(rows,a,edges,true);
  auto x=run(false,rows,a,edges,false),y=run(true,rows,a,edges,false);
  assert(x.changes==y.changes);
 }
 puts("PASS 18 homogeneous/mixed and alias edge fixtures, exact snapshots");
#ifdef M3_SAVED_GROUP_INDEX_BASELINE
 List pressure;map<string,string> edges;
 for(int i=0;i<256;++i)pressure.push_back(u(i%2,"pressure-"+to_string(i/2),i));
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);
 eq(pressure,a,edges);eq(pressure,a,edges,true);
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
 eq(pressure,a,edges);eq(pressure,a,edges,true);
 puts("PASS 256 paired rows with low-heap index disabled then restored");
#endif
#else
 assert(immediate.changes.size()==100&&batched.changes.size()==1&&immediate.changes.back()==batched.changes.back());
#endif
#ifdef M3_SAVED_GROUP_BATCH_BASELINE
 puts("PASS 100 disjoint pairs: single durable write unchanged");
#else
 printf("PASS 100 disjoint pairs: 100 immediate persistence calls become one, final state identical\n");
#endif
#ifdef M3_SAVED_GROUP_INDEX_BASELINE
 puts("PASS 802 exact randomized/adversarial grouping, including 400 index-enabled scenarios");
#else
 printf("PASS 1002 exact randomized/adversarial grouping, mutable aliases and ordered durable snapshots\n");
#endif
 for(int n:{240,1000})for(int mode=0;mode<3;++mode){
  List v;map<string,string> m;
  for(int i=0;i<n;++i){
   const int p=i%6;string key="synthetic-favorite-"+to_string(mode==0?i:mode==1?i/2:i/4);
   v.push_back(u(p,key,i));
  }
  if(mode==2)for(int i=0;i+1<n;i+=11)m[v[i+1]]=v[i];
  eq(v,a,m);
  const int repeats=n==240?10:3;
  auto s=us();for(int k=0;k<repeats;k++)run(false,v,a,m,false);const double base=double(us()-s)/repeats;
  s=us();for(int k=0;k<repeats;k++)run(true,v,a,m,false);const double fast=double(us()-s)/repeats;
  printf("%d entries mode=%d old %.2f ms new %.2f ms speedup %.2fx\n",n,mode,base/1000,fast/1000,base/fast);
 }
}
