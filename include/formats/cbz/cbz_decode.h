#pragma once

#include "formats/cbz/cbz_types.h"

#include <vector>
#include "formats/common/raster_image_source.h"

struct fz_context;

struct CbzDecodedPage {
  int original_width;
  int original_height;
  CbzBitmap source_bitmap;

  CbzDecodedPage()
      : original_width(0), original_height(0), source_bitmap() {}
};

const char *GetLastCbzDecodeError();
// A malformed/unsupported encoded header cannot be fixed by retrying the
// same bytes at a smaller zoom. Keep the classification per decode thread.
inline bool &CbzDecodeRetryState() {
  static thread_local bool allowed = true;
  return allowed;
}
inline bool CbzDecodeCanRetryLowerZoom() { return CbzDecodeRetryState(); }

// Output size DecodeCbz* uses for a source of src_width x src_height at the
// zoom index (fit to the target box, never above the source size).
void ComputeCbzDecodeTarget(int src_width, int src_height, int zoom_index,
                            int target_width, int target_height,
                            int *out_width, int *out_height);
bool DecodeCbzPageImage(const std::vector<unsigned char> &bytes,
                        int max_zoom_index, int target_width,
                        int target_height, CbzDecodedPage *out, bool online_page = false);
// Each reader/worker owns one context; cover callers may use the temporary API.
// Each decode clears its store before the borrowed entry bytes can expire.
bool DecodeCbzPageImageWithContext(const std::vector<unsigned char> &bytes,
                                  int max_zoom_index, int target_width,
                                  int target_height, CbzDecodedPage *out,
                                  fz_context **context,
                                  const raster_image::Rgb8Sink *sink = NULL,
                                  bool online_page = false);
void ResetCbzDecodeContext(fz_context **context);
using CbzRawDecodeHook=bool (*)(const unsigned char*,size_t,int,int,int,CbzDecodedPage*,fz_context**,const raster_image::Rgb8Sink*,bool);
inline CbzRawDecodeHook &cbzRawDecodeHook(){static CbzRawDecodeHook hook=nullptr;return hook;}
inline bool DecodeCbzPageImageFromMemoryWithContext(const unsigned char*data,size_t size,int max_zoom_index,int target_width,int target_height,CbzDecodedPage*out,fz_context**context,const raster_image::Rgb8Sink*sink=nullptr,bool online_page=false){
 return cbzRawDecodeHook()&&cbzRawDecodeHook()(data,size,max_zoom_index,target_width,target_height,out,context,sink,online_page);
}
inline bool DecodeCbzPageImageFromMemory(const unsigned char*data,size_t size,int max_zoom_index,int target_width,int target_height,CbzDecodedPage*out,bool online_page=false){
 fz_context*context=nullptr;const bool ok=DecodeCbzPageImageFromMemoryWithContext(data,size,max_zoom_index,target_width,target_height,out,&context,nullptr,online_page);ResetCbzDecodeContext(&context);return ok;
}

bool ScaleCbzBitmap(const CbzBitmap &src, int dst_width, int dst_height,
                    bool high_quality, CbzBitmap *out);
