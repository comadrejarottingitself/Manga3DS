#include "formats/common/raster_rgb565.h"
#include <cassert>
#include <iostream>
#include <vector>
int main(){
 constexpr int w=57,h=33;
 for(int c=1;c<=6;++c){size_t stride=w*c+7;std::vector<unsigned char> data(stride*h);for(size_t i=0;i<data.size();++i)data[i]=uint8_t(i*17+i/13);
 std::vector<uint16_t> out(w*h+8,0xdead);assert(raster_rgb565::ValidGeometry(data.size(),stride,w,h,c,w*h));
 if(c<3)raster_rgb565::PackGrayRows(data.data(),stride,w,h,c,out.data());else for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto*p=data.data()+y*stride+x*c;out[y*w+x]=raster_rgb565::Pack(p[0],p[1],p[2]);}
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto*p=data.data()+y*stride+x*c;
 uint16_t r=p[0],g=c<3?r:p[1],b=c<3?r:p[2];auto expected=uint16_t((r/8)*2048+(g/4)*32+b/8);assert(out[y*w+x]==expected);}
 for(size_t i=w*h;i<out.size();++i)assert(out[i]==0xdead);
 assert(!raster_rgb565::ValidGeometry(data.size()-stride,stride,w,h,c,w*h));
 assert(!raster_rgb565::ValidGeometry(data.size(),w*c-1,w,h,c,w*h));
 assert(!raster_rgb565::ValidGeometry(data.size(),stride,w,h,c,w*h-1));}
#if defined(MANGA_NETWORK_BUFFER_TEST)
 auto&free=network_buffer_guard::TestAvailableBytes();free.store(network_buffer_guard::kSpareHeapBytes);
 assert(!raster_rgb565::ResizeAllowed(0,1000));assert(raster_rgb565::ResizeAllowed(1000,1000));
 free.store(UINT64_MAX);assert(raster_rgb565::ResizeAllowed(0,1000));
#endif
 std::cout<<"PASS RGB565 exact channels, stride/length validation and guard bytes\n";
}
