#include "shared/multidownload_utils.h"
#include <cassert>
#include <iostream>
using namespace multidownload;
int main(){const std::string a="https://mangakatana.com/manga/a.1",b="https://mangapill.com/manga/1/b";std::vector<QueueItem>x={{a,a+"/c1"},{b,b+"/c2"}},y,z;assert(DecodeQueueStrict(EncodeQueue(x),y)&&y.size()==2);assert(!DecodeQueueStrict("bad",y)&&y.size()==2);assert(!DecodeQueueStrict(EncodeQueue(x)+EncodeQueue(x),y));assert(ReplaceParentStrict(x,a,{},z)&&z.size()==1&&z[0].parent==b);assert(DecodeQueueStrict("M3QUEUE\t1\n",z)&&z.empty());assert(!ReplaceParentStrict(x,a,{{b,b+"/c3"}},z));std::vector<QueueItem> big;for(int i=0;i<300;i++)big.push_back({b,b+"/c"+std::to_string(i)});assert(!ReplaceParentStrict(big,a,{{a,a+"/c1"}},z));std::cout<<"PASS strict queue, explicit clear, other series preserved, capacity checked\n";}
