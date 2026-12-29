#pragma once
// Read-only logical seek window for CBZ's heavily seek-oriented ZIP index.
#include "shared/zip_buffered_open.h"
#include <climits>
#include <algorithm>
#include <cstring>
#include <new>

namespace zip_cbz_window {
struct Stream {
  FILE *file = NULL;
  unsigned char *window = NULL;
  long position = 0;
  long physical = 0;
  long data_start = 0;
  size_t data_cached = 0;
  long tail_start = -1;
  size_t tail_cached = 0;
  long file_size = -1;
  bool error = false;
  ~Stream(){ if(file) fclose(file); delete[] window; }
};
static const size_t kTail = 32 * 1024;
static const size_t kData = 4 * 1024;
static const size_t kWindow = kTail + kData;
inline voidpf ZCALLBACK OpenFile(voidpf, const char *filename, int mode) {
  if ((mode & ZLIB_FILEFUNC_MODE_READWRITEFILTER) != ZLIB_FILEFUNC_MODE_READ) return NULL;
  Stream *s = new (std::nothrow) Stream;
  if (!s) return NULL;
  s->file = fopen(filename, "rb");
  if (!s->file) { delete s; return NULL; }
  s->window = new (std::nothrow) unsigned char[kWindow];
  if (s->window) {
    if (setvbuf(s->file,NULL,_IONBF,0) != 0) { delete[] s->window; s->window=NULL; }
  }
  if (!s->window) setvbuf(s->file, NULL, _IOFBF, kWindow);
  return s;
}
inline bool MovePhysical(Stream &s,long target) {
  if (s.physical == target) return true;
  if (fseek(s.file,target,SEEK_SET)!=0) { s.error=true; s.physical=-1; return false; }
  s.physical=target;
  return true;
}
inline uLong ZCALLBACK Read(voidpf,voidpf file,void *output,uLong n) {
  Stream &s = *static_cast<Stream*>(file);
  if(!s.window) return (uLong)fread(output,1,n,s.file);
  unsigned char *dst = static_cast<unsigned char*>(output);
  uLong total=0;
  while(total<n) {
    if(s.file_size>=0 && s.position>=s.file_size)break;
    // Central-directory and EOCD lookups repeatedly jump back to the end of
    // the archive between page reads. Keep that small tail pinned rather than
    // evicting it for each payload; typical chapter indexes fit entirely.
    const long tail_base=s.file_size<0?-1:std::max<long>(0,s.file_size-(long)kTail);
    if(tail_base>=0 && s.position>=tail_base){
      if(s.tail_start<0){
        if(!MovePhysical(s,tail_base))break;
        const size_t count=(size_t)(s.file_size-tail_base);
        s.tail_cached=fread(s.window,1,count,s.file);
        s.physical=tail_base+(long)s.tail_cached;
        s.tail_start=tail_base;
        if(ferror(s.file))s.error=true;
      }
      const size_t i=(size_t)(s.position-s.tail_start);
      if(i>=s.tail_cached)break;
      const size_t chunk=(size_t)std::min<uLong>(n-total,s.tail_cached-i);
      memcpy(dst+total,s.window+i,chunk);
      total+=(uLong)chunk;s.position+=(long)chunk;
      continue;
    }
    if(s.position>=s.data_start && (unsigned long)(s.position-s.data_start)<s.data_cached){
      const size_t i=(size_t)(s.position-s.data_start);
      const size_t chunk=(size_t)std::min<uLong>(n-total,s.data_cached-i);
      memcpy(dst+total,s.window+kTail+i,chunk);
      total+=(uLong)chunk;s.position+=(long)chunk;
      continue;
    }
    // Large compressed reads go directly to the decoder's minizip buffer,
    // avoiding another readahead/copy and unnecessary SD bytes.
    if(n-total>=kData){
      size_t count=(size_t)std::min<uLong>(n-total,(uLong)(LONG_MAX-s.position));
      if(!count||!MovePhysical(s,s.position))break;
      const size_t got=fread(dst+total,1,count,s.file);
      s.physical=s.position+(long)got;s.position=s.physical;
      total+=(uLong)got;if(ferror(s.file))s.error=true;
      if(got<count)break;
      continue;
    }
    const long base=s.position-(s.position%(long)kData);
    if(!MovePhysical(s,base))break;
    s.data_start=base;
    const size_t count=(size_t)std::min<unsigned long>(kData,(unsigned long)(LONG_MAX-base));
    s.data_cached=fread(s.window+kTail,1,count,s.file);
    s.physical=base+(long)s.data_cached;
    if(ferror(s.file))s.error=true;
    if(s.data_cached==0||(unsigned long)(s.position-base)>=s.data_cached)break;
  }
  return total;
}
inline long ZCALLBACK Tell(voidpf,voidpf file) {
  Stream &s=*static_cast<Stream*>(file);
  return s.window?s.position:ftell(s.file);
}
inline long ZCALLBACK Seek(voidpf,voidpf file,uLong offset,int origin) {
  Stream &s=*static_cast<Stream*>(file);
  if(!s.window) return fseek(s.file,(long)offset,origin==ZLIB_FILEFUNC_SEEK_END?SEEK_END:origin==ZLIB_FILEFUNC_SEEK_CUR?SEEK_CUR:SEEK_SET);
  const long off=(long)offset;
  long base=0;
  if(origin==ZLIB_FILEFUNC_SEEK_CUR) base=s.position;
  else if(origin==ZLIB_FILEFUNC_SEEK_END) {
    if(s.file_size<0) {
      if(fseek(s.file,0,SEEK_END)!=0) {s.error=true;s.physical=-1;return -1;}
      s.file_size=ftell(s.file);s.physical=s.file_size;
      if(s.file_size<0) {s.error=true;return -1;}
    }
    base=s.file_size;
  } else if(origin!=ZLIB_FILEFUNC_SEEK_SET) return -1;
  if(off>0 && base>LONG_MAX-off) return -1;
  if(off<0 && off<-base) return -1;
  long next=base+off;
  if(next<0) return -1;
  s.position=next;
  return 0;
}
inline uLong ZCALLBACK Write(voidpf,voidpf,const void*,uLong){return 0;}
inline int ZCALLBACK Close(voidpf,voidpf file){Stream *s=static_cast<Stream*>(file);const int rc=fclose(s->file);s->file=NULL;delete s;return rc;}
inline int ZCALLBACK Error(voidpf,voidpf file){Stream &s=*static_cast<Stream*>(file);return s.error||ferror(s.file);}
inline unzFile Open(const char *path) {
#ifdef DSLIBRIS_DEBUG
  if(access("sdmc:/3ds/3dslibris/zipbuf0",F_OK)==0)return unzOpen(path);
#endif
  zlib_filefunc_def def;
  fill_fopen_filefunc(&def);
  def.zopen_file=OpenFile;def.zread_file=Read;def.zwrite_file=Write;
  def.ztell_file=Tell;def.zseek_file=Seek;def.zclose_file=Close;def.zerror_file=Error;
  return unzOpen2(path,&def);
}
}
