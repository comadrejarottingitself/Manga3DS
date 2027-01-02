#include "manga_chapters.h"
#include <cassert>
#include <random>
#include <cstdio>
using namespace m3;using namespace std;
static int legacy(const vector<chap::Key>&known,const chap::Key&target){
 if(target.kind==chap::Kind::Unknown)return -1;
 int same=0,ambiguous=0;
 for(size_t i=0;i<known.size();++i){auto m=chap::Compare(known[i],target);if(m==chap::Match::Same){++same;if(same>1)return -2;}else if(m==chap::Match::Ambiguous)++ambiguous;}
 if(same==1)return ambiguous>0?-2:(int)(find_if(known.begin(),known.end(),[&](const chap::Key&k){return chap::Compare(k,target)==chap::Match::Same;})-known.begin());
 return ambiguous>0?-2:-1;
}
int main(){
 vector<chap::Key> pool;
 for(const string &x:{string("1"),string("01"),string("2.1"),string("2.10"),string("3"),string("4"),string("0"),string("bad")}) pool.push_back(chap::Parse(K+"/manga/chapter.42/c"+x));
 for(int v=0;v<=2;++v)for(int n=0;n<6;++n){chap::Key k=chap::Parse(K+"/manga/chapter.42/c"+to_string(n));k.volume=v?to_string(v):"";pool.push_back(k);}
 mt19937 rng(102938);for(int i=0;i<10000;++i){vector<chap::Key>known;for(size_t n=rng()%60;n--;){known.push_back(pool[rng()%pool.size()]);}auto t=pool[rng()%pool.size()];assert(legacy(known,t)==chap::FindEquivalent(known,t));}
 puts("PASS 10000 exact differential chapter matches");
}
