#pragma once
#include <cstdint>
#include <cstddef>
namespace manga_detail {
inline uint16_t pixel(unsigned c,int g,int prev,int up,int right,int down,int strength){
      const int limit=strength==1?4:7;
      if(g<=1 || g>=62)return c;
      const int r=c>>11,b=c&31;
      if(r*2-g>3 || g-r*2>3 || b*2-g>3 || g-b*2>3)return c;
      int edge=4*g-prev-up-right-down;
      int delta=strength==1?edge/8:edge/4;
      if(!delta)return c;
      delta=delta>limit?limit:delta< -limit?-limit:delta;
      int v=g+delta;
      v=v<0?0:v>63?63:v;
      return (uint16_t)(((v>>1)*2049)|(v<<5));
}
// Single grayscale line of history, no heap allocation. Keep borders and
// saturated colours unchanged. Green is a 6-bit luminance proxy for ink.
inline bool sharpen(uint16_t *p,size_t count,int width,int height,int strength) {
  if(!strength || !p || width<3 || height<3 || width>2048 ||
     count/width<(size_t)height || count>2048u*2048u)return false;
  unsigned char above[2048];
  for(int x=0;x<width;++x) above[x]=(p[x]>>5)&63;

  for(int y=1;y<height-1;++y){
    uint16_t *row=p+(size_t)y*width;
    int left=(row[0]>>5)&63;
    for(int x=1;x<width-1;++x){
      const unsigned c=row[x];
      const int g=(c>>5)&63, prev=left, up=above[x];
      above[x]=left=g;
      row[x]=pixel(c,g,prev,up,(row[x+1]>>5)&63,(row[x+width]>>5)&63,strength);
    }
  }
  return true;
}
}
