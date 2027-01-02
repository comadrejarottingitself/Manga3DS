#include "manga_policy.h"
#include "formats/common/format_limits.h"
#include <cassert>
#include <iostream>
int main(){using namespace m3::policy;unsigned char bogus[]={0xff,0xd8,0xff,0xc0};assert(ValidLocalPageSource(bogus,sizeof bogus,1200,1885));assert(ValidLocalPageSource(bogus,sizeof bogus,1600,2400));assert(!ValidLocalPageSource(bogus,sizeof bogus,3072,4096));assert(!ValidLocalPageSource(bogus,sizeof bogus,40000,40000));assert(!ValidOnlinePageSource(bogus,sizeof bogus,2000,3000));assert(format_limits::SafeLocalCbzEntryBytes(false)==12u*1024*1024);assert(format_limits::SafeLocalCbzEntryBytes(true)==24u*1024*1024);std::cout<<"PASS bounded local ZIP and oversized raster guard; normal manga retained\n";}
