#include "shared/download_pipeline.h"
#include <cassert>
#include <iostream>
using namespace download_pipeline;
static ReadyPage page(int i,size_t n){ReadyPage p;p.index=i;p.data.resize(n,'x');return p;}
int main(){const size_t MiB=1024*1024,cap=12*MiB,body=6750000,head=8*MiB;
 OrderedPageQueue q(2,cap);q.SetExpected(5);
 assert(q.Offer(page(1,body))==PushResult::Accepted);
 auto future=page(2,body);assert(q.Offer(std::move(future))==PushResult::Full);
 assert(future.data.size()==body);
 assert(LaunchMemoryBlocked(q.BufferedBytes(),future.data.size(),cap,q.ReadyCount()));
 assert(q.CanLaunch(0,future.data.size()));assert(!q.CanLaunch(3,future.data.size()));
 assert(q.Offer(page(0,head))==PushResult::Accepted);
 assert(q.PeakBytes()==body+head);assert(!q.CanLaunch(0,future.data.size()));assert(!q.CanLaunch(3,future.data.size()));
 ReadyPage result;assert(q.PopWait(result)&&result.index==0);assert(q.PopWait(result)&&result.index==1);
 assert(q.Offer(std::move(future))==PushResult::Accepted);assert(q.PopWait(result)&&result.index==2);
 assert(q.CanLaunch(3,0));q.Cancel();assert(!q.CanLaunch(3,0));
 std::cout<<"PASS head-only launch under pressure; queue+held peak="<<2*body+head<<" (cap+two bounded responses; head admitted exactly once); order/cancel preserved\\n";
}
