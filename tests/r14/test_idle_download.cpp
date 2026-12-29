#include "shared/download_pipeline.h"
#include "manga_image_probe.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <chrono>
#include <thread>
using namespace download_pipeline;
int main(){
 assert(!LaunchMemoryBlocked(0,0,4,0));
 assert(!LaunchMemoryBlocked(4,4,4,0));
 assert(!LaunchMemoryBlocked(2,1,4,1));
 assert(LaunchMemoryBlocked(2,2,4,1));
 assert(LaunchMemoryBlocked(4,0,4,1));
 assert(LaunchMemoryBlocked(std::numeric_limits<size_t>::max(),1,4,1));
 assert(IdleLaunchDelayMs(true,false,0)==0);
 assert(IdleLaunchDelayMs(true,false,50)==0);
 assert(IdleLaunchDelayMs(true,false,-1)==15);
 assert(IdleLaunchDelayMs(true,true,0)==15);
 assert(IdleLaunchDelayMs(false,false,0)==15);
 // Real production pure scheduling predicate under deterministic 24 pages.
 // This is removed artificial timer budget, not actual network timing.
 int oldOne=0,newOne=0,oldTwo=0,newTwo=0;
 for(int page=1;page<24;++page){oldOne+=15;newOne+=IdleLaunchDelayMs(true,false,page);}
 for(int page=2;page<24;page+=2){oldTwo+=15;newTwo+=IdleLaunchDelayMs(true,false,page);}
 assert(oldOne==345&&newOne==0&&oldTwo==165&&newTwo==0);
 // A 15 ms poll still occurs when waiting for backoff, writer pressure, or no handle.
 assert(IdleLaunchDelayMs(true,false,-1)+IdleLaunchDelayMs(true,true,12)==30);
 // Malformed unknown RIFF chunk length caused step=0 on 32-bit.
 unsigned char bad[20]={'R','I','F','F',12,0,0,0,'W','E','B','P','J','U','N','K',0xf8,0xff,0xff,0xff};
 int w=0,h=0;assert(!m3::webpInfo(bad,sizeof bad,&w,&h));
 assert(!m3::webpInfo(nullptr,20,&w,&h)); assert(!m3::imageCompleteBytes(nullptr,20));
 // Preserve partial VP8 header probing despite incomplete compressed body.
 unsigned char partial[32]={'R','I','F','F',99,0,0,0,'W','E','B','P','V','P','8',' ',90,0,0,0,0,0,0,0x9d,1,0x2a,0x10,0,0x20,0};
 assert(m3::webpInfo(partial,sizeof partial,&w,&h)&&w==16&&h==32);
 printf("PASS immediate launch, bounded memory/backoff and WebP partial/oversized chunks; 24 page timer budget old=%dms/new=%dms (one conn), old=%dms/new=%dms (two conns)\n",oldOne,newOne,oldTwo,newTwo);
}
