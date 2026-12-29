#include <3ds.h>
#include <cassert>
#include <cstdio>
static Thread unavailableThread(void(*)(void*),void*,unsigned,int,int,bool){return nullptr;}
#define threadCreate unavailableThread
#include "manga_persist_writer.h"
#undef threadCreate
static int indexExecutions=0,returnExecutions=0;
static bool exec(const manga_persist::Job&j,manga_persist::Result&r){
 if(j.kind==manga_persist::Kind::Index)++indexExecutions;
 else ++returnExecutions;
 r.ok=true;return true;
}
int main(){
 manga_persist::Writer w;w.setExecutor(exec);
 assert(w.submitIndex("key","https://parent","https://chapter",{"https://img"})==0);
 assert(indexExecutions==0);
 manga_persist::Job ret;ret.kind=manga_persist::Kind::Return;ret.hasBookmark=true;ret.bookmark.path="fixture";
 assert(w.submitReturn(ret)>0);
 assert(returnExecutions==1);
 std::vector<manga_persist::Result> results;w.drainAll(results,false);
 assert(results.size()==1&&results[0].kind==manga_persist::Kind::Return&&results[0].ok);
 w.shutdown(results);
 puts("PASS failed worker creation drops only optional index, preserves durable Return fallback");
}
