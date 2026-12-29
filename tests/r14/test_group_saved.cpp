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
 assert(x.rows==y.rows&&x.alts==y.alts&&x.live==y.live&&x.changes==y.changes);
}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 List cases={u(0,"takopi-s-original-sin",1),u(1,"takopii-no-genzai",0),u(1,"takopi-no-genzai",2),u(1,"takopi-no-genzai",2),u(1,"",1),u(1,".",0),u(0,"a",1),u(5,"a",1),u(4,"A",1),"https://invalid/foo","x","","https://mangapill.com/manga/7/a/","https://mangakatana.com/manga/a.7"};
 map<string,string> a={{"previous","keep"}},m={{cases[0],cases[1]},{cases[2],cases[0]},{cases[4],cases[6]},{cases[8],cases[7]}};
 eq(cases,a,m);eq(cases,a,m,true);
 mt19937 rng(17313);
 const vector<string> keys={"a","A","b","bc","takopi-s-original-sin","takopii-no-genzai","unrelated-2",string(500,'q'),"","."};
 for(int t=0;t<500;++t){
  List v;map<string,string> map1,map2;
  for(unsigned i=0,n=rng()%60;i<n;++i){
   if(!v.empty()&&rng()%5==0)v.push_back(v[rng()%v.size()]);
   else{auto x=u(rng()%7,keys[rng()%keys.size()],rng()%6);if(rng()%5==0)x+="/";v.push_back(x);}
  }
  if(!v.empty())for(unsigned i=0,n=rng()%45;i<n;++i){auto x=v[rng()%v.size()],y=v[rng()%v.size()];map1[x]=y;if(rng()%2)map2[y]=x;}
  eq(v,map1,map2);eq(v,map1,map2,true);
 }
 printf("PASS 1002 exact randomized/adversarial grouping, mutable aliases and persistence snapshots\n");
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
