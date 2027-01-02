#include "manga_grouping.h"
#include "manga_search_unified.h"
#include "manga_sd_delete.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <random>
using namespace m3;
using namespace std;
using locale::Lang;
static map<string,string> unifiedAlternates,localLabels,owners;
static map<string,int> progressLabels;
static set<string> present;
static List rawHistory,trace;
static bool exists(const string&f){trace.push_back("exists:"+f);return present.count(f)>0;}
static string owner(const string&f){trace.push_back("owner:"+f);auto it=owners.find(f);return it==owners.end()?f:it->second;}
static List load(const string&n){trace.push_back("load:"+n);assert(n=="history");return rawHistory;}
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
struct Result{List rows;map<string,string> alts,live,locals,labels;map<string,int> progress;List calls;};
static Result run(bool candidate,const List&v,const map<string,string>&a,const map<string,string>&m,bool alias,bool projection){
 unifiedAlternates=m;localLabels={{"stale","old.cbz"}};progressLabels={{"old",3}};trace.clear();
 map<string,string> alts=a,locals={{"stale","old.cbz"}};
 map<string,string>&out=alias?unifiedAlternates:alts;
 rawHistory=v;
 List r=projection?(candidate?history12(out,locals):history12Before(out,locals)):(candidate?groupedHistory(v,out):groupedHistoryBefore(v,out));
 return {r,out,unifiedAlternates,locals,localLabels,progressLabels,trace};
}
static void eq(const List&v,const map<string,string>&a,const map<string,string>&m,bool alias=false,bool projection=false){
 auto x=run(false,v,a,m,alias,projection),y=run(true,v,a,m,alias,projection);
 assert(x.rows==y.rows&&x.alts==y.alts&&x.live==y.live&&x.locals==y.locals&&x.labels==y.labels&&x.progress==y.progress&&x.calls==y.calls);
}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 List cases={u(0,"takopi-s-original-sin",1),u(1,"takopii-no-genzai",0),u(1,"takopi-no-genzai",2),u(1,"takopi-no-genzai",2),u(1,"",1),u(1,".",0),u(0,"a",1),u(5,"a",1),u(4,"A",1),"https://invalid/foo","x","","https://mangapill.com/manga/7/a/","https://mangakatana.com/manga/a.7","linked.cbz","deleted.cbz","offline.cbz","ghost.cbz"};
 map<string,string> a={{"previous","keep"}},m={{cases[0],cases[1]},{cases[2],cases[0]},{cases[4],cases[6]},{cases[8],cases[7]}};
 owners["linked.cbz"]=cases[0];owners["deleted.cbz"]=u(0,"deleted-work",10);present={"linked.cbz","offline.cbz"};
 for(bool alias:{false,true})for(bool projection:{false,true})eq(cases,a,m,alias,projection);
 mt19937 rng(17313);
 const vector<string> keys={"a","A","b","bc","takopi-s-original-sin","takopii-no-genzai","unrelated-2",string(500,'q'),"","."};
 #ifdef M3_HISTORY_GROUP_INDEX_BASELINE
 for(int t=0;t<300;++t){
#else
 for(int t=0;t<400;++t){
#endif
  List v;map<string,string> map1,map2;
  #ifdef M3_HISTORY_GROUP_INDEX_BASELINE
  unsigned n=(t%2==0?128+rng()%300:rng()%60);
#else
  unsigned n=rng()%60;
#endif
  for(unsigned i=0;i<n;++i){
   if(!v.empty()&&rng()%5==0)v.push_back(v[rng()%v.size()]);
   else if(rng()%5==0)v.push_back(cases[14+rng()%4]);
   else{auto x=u(rng()%7,keys[rng()%keys.size()],rng()%6);if(rng()%5==0)x+="/";v.push_back(x);}
  }
  #ifdef M3_HISTORY_GROUP_INDEX_BASELINE
  n=(t%2==0?100+rng()%180:rng()%45);
#else
  n=rng()%45;
#endif
  if(!v.empty())for(unsigned i=0;i<n;++i){auto x=v[rng()%v.size()],y=v[rng()%v.size()];map1[x]=y;if(rng()%2)map2[y]=x;}
  for(bool alias:{false,true})for(bool projection:{false,true})eq(v,map1,map2,alias,projection);
 }
#ifdef M3_HISTORY_GROUP_INDEX_BASELINE
 List pressure;map<string,string> edges;
 for(int i=0;i<256;++i)pressure.push_back(u(i%2,"pressure-"+to_string(i/2),i));
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);
 for(bool alias:{false,true})for(bool projection:{false,true})eq(pressure,a,edges,alias,projection);
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
 for(bool alias:{false,true})for(bool projection:{false,true})eq(pressure,a,edges,alias,projection);
 puts("PASS 256 paired row low-heap fallback and retry");
 puts("PASS 1204 exact randomized/adversarial history projection cases including 600 large, aliases and owner/exists traces");
#else
 puts("PASS 1604 exact randomized/adversarial groupedHistory/history12 cases, local/deletion projection, alias maps, exact owner/exists/load traces");
#endif
 for(int n:{240,1000})for(int mode=0;mode<3;++mode){
  List v;map<string,string> m;
  for(int i=0;i<n;++i){
   const int p=i%6;string key="synthetic-history-"+to_string(mode==0?i:mode==1?i/2:i/4);
   v.push_back(u(p,key,i));
  }
  if(mode==2)for(int i=0;i+1<n;i+=11)m[v[i+1]]=v[i];
  eq(v,a,m,false,true);
  const int repeats=n==240?4:2;
  auto s=us();for(int k=0;k<repeats;k++)run(false,v,a,m,false,true);const double base=double(us()-s)/repeats;
  s=us();for(int k=0;k<repeats;k++)run(true,v,a,m,false,true);const double fast=double(us()-s)/repeats;
  printf("%d history records mode=%d old %.2f ms new %.2f ms speedup %.2fx\n",n,mode,base/1000,fast/1000,base/fast);
 }
}
