#pragma once
#include "manga_policy.h"
#include "visual/hero_cover.h"
#include "stb_image.h"
#include <cstring>
#include <memory>
#ifdef M3_COVER_CODECS
#include <src/webp/decode.h>
#include <avif/avif.h>
#endif
namespace m3 {
using Pixels=std::vector<unsigned char>;
inline bool scaleCover(const unsigned char *p,int w,int h,Pixels &out,int tw,int th) {
 if(!p||!policy::ValidCoverSource(w,h)||tw<=0||th<=0||tw>hero_cover::Width||th>hero_cover::Height)return false;
 out.resize(size_t(tw)*th*3);
 for(int y=0;y<th;++y){
  const int a=y*h/th,b=std::max(a+1,(y+1)*h/th);
  for(int x=0;x<tw;++x){
   const int l=x*w/tw,r=std::max(l+1,(x+1)*w/tw);
   unsigned sums[3]={};
   for(int j=a;j<b;++j)for(int i=l;i<r;++i)
    for(int c=0;c<3;++c)sums[c]+=p[(j*w+i)*3+c];
   for(int c=0;c<3;++c)out[(y*tw+x)*3+c]=sums[c]/((r-l)*(b-a));
  }
 }
 return true;
}
inline bool thumbnail(const unsigned char *p,int w,int h,Pixels &out) {
 return scaleCover(p,w,h,out,policy::kThumbWidth,policy::kThumbHeight);
}
inline bool highSource(int w,int h){return w>=hero_cover::Width&&h>=hero_cover::Height;}
inline bool optionalSource(int w,int h){return highSource(w,h)&&uint64_t(w)*uint64_t(h)<=hero_cover::OptionalMaxPixels;}
inline bool bothFromRGB(const unsigned char*p,int w,int h,Pixels&out,Pixels* high,bool qualityOnly=false){
 if(qualityOnly)return high&&optionalSource(w,h)&&scaleCover(p,w,h,*high,hero_cover::Width,hero_cover::Height);
 const bool ok=thumbnail(p,w,h,out);
 if(ok&&high&&highSource(w,h))scaleCover(p,w,h,*high,hero_cover::Width,hero_cover::Height);
 return ok;
}
#ifdef M3_COVER_CODECS
inline bool webpScaled(const unsigned char*d,size_t bytes,Pixels& out,int tw,int th){
 WebPDecoderConfig cfg;
 if(!WebPInitDecoderConfig(&cfg))return false;
 cfg.options.use_scaling=1;cfg.options.scaled_width=tw;cfg.options.scaled_height=th;
 cfg.output.colorspace=MODE_RGB;out.resize(size_t(tw)*th*3);
 cfg.output.is_external_memory=1;cfg.output.u.RGBA.rgba=out.data();
 cfg.output.u.RGBA.stride=3*tw;cfg.output.u.RGBA.size=out.size();
 const bool ok=WebPDecode(d,bytes,&cfg)==VP8_STATUS_OK;
 WebPFreeDecBuffer(&cfg.output);if(!ok)out.clear();return ok;
}
#endif
inline bool makeThumbnailBytes(const unsigned char *d,size_t size,Pixels &out,Pixels* high=nullptr,bool qualityOnly=false){
 out.clear();if(high)high->clear();
 if(qualityOnly&&!high)return false;
 if(!d||size<12||size>policy::kMaxCoverBytes)return false;
 int w=0,h=0,n=0;
#ifdef M3_COVER_CODECS
 if(!memcmp(d,"RIFF",4)&&!memcmp(d+8,"WEBP",4)){
  if(!WebPGetInfo(d,size,&w,&h)||!policy::ValidCoverSource(w,h))return false;
  if(qualityOnly)return optionalSource(w,h)&&webpScaled(d,size,*high,hero_cover::Width,hero_cover::Height);
  const bool ok=webpScaled(d,size,out,policy::kThumbWidth,policy::kThumbHeight);
  if(ok&&high&&highSource(w,h))webpScaled(d,size,*high,hero_cover::Width,hero_cover::Height);
  return ok;
 }
 if(!memcmp(d+4,"ftyp",4)){
  std::unique_ptr<avifDecoder,decltype(&avifDecoderDestroy)> dec(avifDecoderCreate(),avifDecoderDestroy);
  if(!dec)return false;
  dec->maxThreads=1;dec->ignoreExif=AVIF_TRUE;dec->ignoreXMP=AVIF_TRUE;
  dec->imageDimensionLimit=policy::kCoverMaxHeight;
  dec->imageSizeLimit=qualityOnly?hero_cover::OptionalMaxPixels:policy::kCoverMaxPixels;dec->imageCountLimit=1;
  if(avifDecoderSetIOMemory(dec.get(),d,size)!=AVIF_RESULT_OK ||
     avifDecoderParse(dec.get())!=AVIF_RESULT_OK ||
     !policy::ValidCoverSource(dec->image->width,dec->image->height)||
     (qualityOnly&&!optionalSource(dec->image->width,dec->image->height))||
     dec->image->depth!=8 || avifDecoderNextImage(dec.get())!=AVIF_RESULT_OK)return false;
  avifRGBImage rgb;
  avifRGBImageSetDefaults(&rgb,dec->image);
  rgb.format=AVIF_RGB_FORMAT_RGB;rgb.depth=8;rgb.maxThreads=1;
  if(!policy::ValidCoverSource(rgb.width,rgb.height)||avifRGBImageAllocatePixels(&rgb)!=AVIF_RESULT_OK)return false;
  bool ok=avifImageYUVToRGB(dec->image,&rgb)==AVIF_RESULT_OK &&
          rgb.rowBytes==rgb.width*3 && bothFromRGB(rgb.pixels,rgb.width,rgb.height,out,high,qualityOnly);
  avifRGBImageFreePixels(&rgb);
  return ok;
 }
#endif
 if(!stbi_info_from_memory(d,size,&w,&h,&n)||!policy::ValidCoverSource(w,h)||(qualityOnly&&!optionalSource(w,h)))return false;
 auto p=stbi_load_from_memory(d,size,&w,&h,&n,3);
 bool ok=bothFromRGB(p,w,h,out,high,qualityOnly);
 stbi_image_free(p);
 return ok;
}
inline bool makeThumbnail(const std::string &bytes,Pixels &out,Pixels* high=nullptr,bool qualityOnly=false){
 return makeThumbnailBytes(reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size(),out,high,qualityOnly);
}
}
