#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
namespace m3 {
inline bool isWebp(const unsigned char *d,size_t n){
 return d&&n>=16&&d[0]=='R'&&d[1]=='I'&&d[2]=='F'&&d[3]=='F'&&
        d[8]=='W'&&d[9]=='E'&&d[10]=='B'&&d[11]=='P';
}
inline bool webpInfo(const unsigned char *d,size_t n,int *w,int *h){
 if(!w||!h||!isWebp(d,n))return false;
 const unsigned char *p=d+12;size_t left=n-12;
 while(left>=8){
  const unsigned char *c=p;uint32_t sz=(uint32_t)c[4]|((uint32_t)c[5]<<8)|((uint32_t)c[6]<<16)|((uint32_t)c[7]<<24);
  if(!memcmp(c,"VP8X",4)){
   if(sz<10||left<18)return false;
   const unsigned char *q=c+8;
   *w=1+((int)q[4]|((int)q[5]<<8)|((int)q[6]<<16));
   *h=1+((int)q[7]|((int)q[8]<<8)|((int)q[9]<<16));
   return *w>0&&*h>0&&*w<=16384&&*h<=16384;
  }
  if(!memcmp(c,"VP8L",4)){
   if(sz<5||left<13||c[8]!=0x2f)return false;
   const unsigned char *q=c+9;
   uint32_t bits=(uint32_t)q[0]|((uint32_t)q[1]<<8)|((uint32_t)q[2]<<16)|((uint32_t)q[3]<<24);
   *w=1+(int)(bits&0x3fff);*h=1+(int)((bits>>14)&0x3fff);
   return *w>0&&*h>0&&*w<=16384&&*h<=16384;
  }
  if(!memcmp(c,"VP8 ",4)){
   if(sz<10||left<18)return false;
   const unsigned char *q=c+8;
   if(!(q[3]==0x9d&&q[4]==0x01&&q[5]==0x2a))return false;
   *w=(int)((q[6]|(q[7]<<8))&0x3fff);*h=(int)((q[8]|(q[9]<<8))&0x3fff);
   return *w>0&&*h>0&&*w<=16384&&*h<=16384;
  }
  // Unknown chunk: bound payload and padding by subtraction before
  // constructing the step. On ARM32, 0xfffffff8 + 8 wrapped to zero.
  const size_t payloadLeft=left-8;
  if(uint64_t(sz)>uint64_t(payloadLeft)||(sz&1u&&uint64_t(sz)==uint64_t(payloadLeft)))break;
  const size_t step=8+(size_t)sz+(sz&1u);
  p+=step;left-=step;
 }
 return false;
}
inline bool validWebpBytes(const unsigned char *d,size_t n){
 if(!isWebp(d,n))return false;
 uint32_t riff=(uint32_t)d[4]|((uint32_t)d[5]<<8)|((uint32_t)d[6]<<16)|((uint32_t)d[7]<<24);
 // Subtraction avoids unsigned overflow on the 32-bit ARM target.
 if(riff<12||uint64_t(riff)>uint64_t(n-8))return false;
 const size_t end=(size_t)riff+8;
 size_t pos=12;bool imagePayload=false;
 while(pos<end){
  if(end-pos<8)return false;
  const unsigned char *c=d+pos;
  const uint32_t len=(uint32_t)c[4]|((uint32_t)c[5]<<8)|
    ((uint32_t)c[6]<<16)|((uint32_t)c[7]<<24);
  pos+=8;
  const size_t left=end-pos;
  if(uint64_t(len)>uint64_t(left)||(len&1u&&uint64_t(len)==uint64_t(left)))return false;
  if((!memcmp(c,"VP8 ",4)&&len>=10)||(!memcmp(c,"VP8L",4)&&len>=5)||
     (!memcmp(c,"ANMF",4)&&len>=16))imagePayload=true;
  pos+=(size_t)len+(len&1u);
 }
 int w=0,h=0;return imagePayload&&webpInfo(d,end,&w,&h);
}
inline bool hasJpegEoi(const unsigned char *d,size_t n){
 if(!d||n<4)return false;
 // Scan backward from EOF: complete JPEGs hit FF D9 in the last few bytes
 // (O(1) instead of scanning the entire 1-3 MiB buffer). Also rejects
 // truncated files whose only FF D9 lies inside an EXIF header thumbnail.
 const size_t frac=n/64u;
 const size_t maxTail=frac>4096u?frac:4096u;
 const size_t minIdx=(n>maxTail+2)?(n-maxTail-2):2u;
 for(size_t i=n-2;i>=minIdx;--i){
  if(d[i]==0xff&&d[i+1]==0xd9)return true;
  if(i==2)break;
 }
 return false;
}
inline bool hasPngIend(const unsigned char *d,size_t n){
 if(!d||n<12)return false;
 // Fast path: standard PNG ends with [len=0][IEND][CRC32] (12 bytes).
 if(d[n-8]=='I'&&d[n-7]=='E'&&d[n-6]=='N'&&d[n-5]=='D')return true;
 // Fallback backward scan (handles trailing padding bytes safely).
 const size_t frac=n/64u;
 const size_t maxTail=frac>4096u?frac:4096u;
 const size_t minIdx=(n>maxTail+12)?(n-maxTail-12):8u;
 for(size_t i=n-4;i>=minIdx;--i){
  if(d[i]=='I'&&d[i+1]=='E'&&d[i+2]=='N'&&d[i+3]=='D')return true;
  if(i==8)break;
 }
 return false;
}
// A body counts as a complete image only when the transfer finished the file:
// JPEG needs EOI, PNG needs IEND and WEBP must parse. GIF has no marker.
inline bool imageCompleteBytes(const unsigned char *d,size_t n){
 if(!d)return false;
 bool jpg=n>=3&&d[0]==0xff&&d[1]==0xd8&&d[2]==0xff;
 bool png=n>=8&&d[0]==0x89&&d[1]=='P'&&d[2]=='N'&&d[3]=='G'&&d[4]=='\r'&&d[5]=='\n'&&d[6]==0x1a&&d[7]=='\n';
 bool webp=isWebp(d,n);
 if((jpg&&!hasJpegEoi(d,n))||(png&&!hasPngIend(d,n))||(webp&&!validWebpBytes(d,n))||(!jpg&&!png&&!webp))return false;
 return true;
}
}
