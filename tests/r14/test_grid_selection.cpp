#include "shared/multidownload_utils.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <random>
#include <numeric>
using multidownload::Selection;
static int exact(const std::vector<uint8_t>& v){return std::accumulate(v.begin(),v.end(),0);}
int main(){
 std::mt19937 rng(20261229);Selection s;std::vector<uint8_t> ref;int anchor=-1;
 for(int k=0;k<20000;++k){
  int n=int(ref.size()),idx=int(rng()%(n+12))-6,b=int(rng()%(n+12))-6;
  auto before=s.Revision();auto countBefore=s.Count();bool changed=false;
  switch(rng()%8){
  case 0:{n=int(rng()%1600)-10;s.Reset(n);ref.assign(std::max(0,n),0);anchor=-1;changed=true;break;}
  case 1:s.Toggle(idx);if(idx>=0&&idx<n){ref[idx]^=1;changed=true;}break;
  case 2:s.Select(idx);if(idx>=0&&idx<n&&!ref[idx]){ref[idx]=1;changed=true;}break;
  case 3:s.Clear();std::fill(ref.begin(),ref.end(),0);anchor=-1;changed=true;break;
  case 4:{std::vector<uint8_t> done(rng()%(n+10),0);for(auto& x:done)x=rng()%3==0;s.SelectAllPending(done);for(int i=0;i<n;++i)ref[i]=i>=(int)done.size()||!done[i];changed=true;break;}
  case 5:s.SelectRange(idx,b);if(n){idx=std::max(0,std::min(n-1,idx));b=std::max(0,std::min(n-1,b));if(idx>b)std::swap(idx,b);for(int i=idx;i<=b;++i){if(!ref[i])changed=true;ref[i]=1;}}break;
  case 6:s.SetAnchor(idx);if(idx>=0&&idx<n)anchor=idx;break;
  case 7:s.ClearAnchor();anchor=-1;break;
  }
  assert(s.Total()==(int)ref.size()&&s.Count()==exact(ref)&&s.Anchor()==anchor);
  assert(!changed||s.Revision()!=before);assert(s.Count()==countBefore||s.Revision()!=before);
  auto selected=s.Indices();assert((int)selected.size()==s.Count());
  for(int x:selected)assert(ref[x]);
  assert(!s.Selected(-1)&&!s.Selected(s.Total()));
  auto copy=s;assert(copy.Count()==s.Count()&&copy.Indices()==s.Indices());
 }
 printf("PASS 20000 randomized selection operations, count/index/anchor/revision invariants\n");
}
