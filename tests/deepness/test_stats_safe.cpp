#include "stats/reading_stats.h"
#include "shared/network_buffer_guard.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>
#include <sys/stat.h>
using namespace reading_stats;using namespace std;
static string read(const string&p){ifstream i(p,ios::binary);return string(istreambuf_iterator<char>(i),{});}
static void write(const string&p,const string&s){ofstream o(p,ios::binary);o.write(s.data(),s.size());assert(o);}
int main(){char temp[]="/tmp/m3stats-safe-XXXXXX";assert(mkdtemp(temp));string p=string(temp)+"/stats",b=p+".bak",t=p+".tmp";Store s;
 assert(!s.Load(p,b)&&s.CanTrack()&&!s.NeedsLoadRetry());s.GetOrCreate("work")->pages_read=10;s.AddSeconds(1,100);assert(s.Save(p,t,b));string first=read(p);s.AddSeconds(1,200);assert(s.Save(p,t,b)&&read(b)==first);write(p,"corrupt");
 Store recovered;assert(recovered.Load(p,b)&&recovered.total_seconds()==100&&recovered.CanTrack()&&read(p)==first&&read(b)==first&&read(p+".corrupt")=="corrupt");
 recovered.AddSeconds(1,30);assert(recovered.Save(p,t,b));assert(read(b)==first);string good=read(p);
 puts("PASS corrupt primary preserved separately; verified backup restored and retained after save");
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);Store limited;assert(!limited.Load(p,b)&&!limited.CanTrack()&&limited.NeedsLoadRetry());limited.AddSeconds(1,5);assert(!limited.Save(p,t,b)&&read(p)==good&&read(b)==first);
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes+good.size()+32);assert(!limited.Load(p,b)&&!limited.CanTrack()&&limited.NeedsLoadRetry()&&read(p)==good);
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);assert(limited.Load(p,b)&&limited.CanTrack()&&limited.total_seconds()==130);limited.AddSeconds(1,5);
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);assert(!limited.Save(p,t,b)&&limited.dirty()&&read(p)==good&&read(b)==first);
 network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);assert(limited.Save(p,t,b)&&read(b)==good);
 puts("PASS low-heap raw read/parse/save refusal, no overwrites, exact retry");
 write(p,"corrupt again");const string lastbackup=read(b);assert(mkdir((p+".restore.new").c_str(),0700)==0);
 Store blocked;assert(blocked.Load(p,b)&&!blocked.CanTrack()&&blocked.NeedsLoadRetry()&&read(p)=="corrupt again"&&read(b)==lastbackup);blocked.AddSeconds(1,1);assert(!blocked.Save(p,t,b)&&read(b)==lastbackup);
 assert(rmdir((p+".restore.new").c_str())==0);assert(blocked.Load(p,b)&&blocked.CanTrack()&&read(p)==lastbackup&&read(p+".corrupt.2")=="corrupt again");
 write(p,"external modification");blocked.AddSeconds(1,1);assert(!blocked.Save(p,t,b)&&read(p)=="external modification"&&read(b)==lastbackup);
 puts("PASS blocked restore preserves both, exact retry, external conflict refused");
 write(p,"bad");write(b,"bad backup");Store damaged;assert(!damaged.Load(p,b)&&!damaged.CanTrack()&&!damaged.NeedsLoadRetry());damaged.AddSeconds(1,1);assert(!damaged.Save(p,t,b)&&read(p)=="bad"&&read(b)=="bad backup");
 puts("PASS both corrupt stay read-only, no destructive recovery");
 for(auto&n:{p,b,t,p+".old",p+".corrupt",p+".corrupt.2",p+".restore.new"})unlink(n.c_str());rmdir(temp);
}
