#include "manga_work_preferences.h"
#include "manga_collections.h"
#include "shared/multidownload_utils.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <new>
using namespace std;
static bool track=false;static size_t maxAlloc=0;
void* operator new(size_t n){if(track)maxAlloc=max(maxAlloc,n);void*p=malloc(n?n:1);if(!p)throw bad_alloc();return p;}
void operator delete(void*p) noexcept {free(p);}
template<typename Fn>void fail(const char*label,Fn f){maxAlloc=0;track=true;bool result=f();track=false;assert(!result);printf("%s max=%zu\n",label,maxAlloc);
assert(maxAlloc<4096);
}
int main(){
 m3::workprefs::Store w; m3::collections::Store c; vector<multidownload::QueueItem> q;
 string ref="https://"+string(504,'a'),longref="https://"+string(1016,'b');
 string ww="M3WORK\t2\n"+ref+"\t00000000000000000000\t00000000000000000000\t18446744073709551615\t"+ref+"\n";
 assert(m3::workprefs::Parse(ww,w)&&w.values.size()==1);
 string cc="M3COLL\t1\nL\t00000000000000000001\tA\nR\t00000000000000000001\t"+ref+"\n";assert(m3::collections::Parse(cc,c)&&c.lists[0].refs.size()==1);
 string qq="M3QUEUE\t1\n"+longref+"\t"+longref+"\r\n";assert(multidownload::DecodeQueueStrict(qq,q)&&q.size()==1);
 string bw="M3WORK\t2\n"+string(500000,'x')+"\t0\t0\t1\t"+ref+"\n";
 string bc="M3COLL\t1\nL\t1\t"+string(290000,'x')+"\n";
 string bq="M3QUEUE\t1\n"+string(610000,'x')+"\t"+longref+"\n";
 fail("work",[&]{return m3::workprefs::Parse(bw,w);});assert(w.values.size()==1);
 fail("collection",[&]{return m3::collections::Parse(bc,c);});assert(c.lists.size()==1);
 fail("queue",[&]{return multidownload::DecodeQueueStrict(bq,q);});assert(q.size()==1);
}
