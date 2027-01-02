#include "stats/reading_stats.h"
#include "shared/network_buffer_guard.h"
#include <cassert>
#include <iostream>
using namespace reading_stats;using namespace std;
int main(){Store s;BookStats*prior=s.GetOrCreate("existing");assert(prior);prior->pages_read=2;
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);
 assert(s.GetOrCreate("existing")==prior&&s.GetOrCreate("new")==nullptr&&!s.SetFinished("new",true,10)&&s.BookCount()==1);
 SessionTracker tracker(&s);BookView v={"new",0,10};tracker.Tick(100,100000,&v,true);
 assert(!tracker.active()&&s.BookCount()==1&&!s.Find("new"));
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);tracker.Tick(5099,100004,&v,true);assert(!tracker.active()&&!s.Find("new"));
 tracker.Tick(5100,100005,&v,true);assert(tracker.active()&&s.Find("new")&&s.BookCount()==2);
 tracker.EndSession(7000,100007);assert(!tracker.active());
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);BookView e={"existing",0,5};tracker.Tick(8000,100008,&e,true);assert(tracker.active());tracker.Tick(11000,100011,&e,true);assert(prior->total_seconds==3);tracker.EndSession(11000,100011);
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);assert(!s.GetOrCreate(string(2049,'x'))&&s.BookCount()==2);
 cout<<"PASS low-heap new record refusal, no null dereference, exact timed retry, existing stats continue and oversize key rejected"<<endl;
}
