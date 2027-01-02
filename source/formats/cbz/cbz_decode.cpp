#include "formats/cbz/cbz_decode.h"
#include "manga_image_probe.h"
#include "manga_policy.h"
#include "formats/common/raster_image_decode.h"
#include "formats/common/image_buffer.h"
#include "formats/common/raster_rgb565.h"

#include "formats/common/fixed_layout_screen_constants.h"
#include "formats/common/fixed_layout_blit_utils.h"
#include "formats/common/jpeg_scan_utils.h"
#include "formats/common/pdf_view_utils.h"
#include "shared/color_utils.h"
#include "shared/fixed_layout_perf.h"
#include "shared/stb_image_gif_utils.h"

#include "stb_image.h"
#if defined(M3_COVER_CODECS)
extern "C" {
#include <src/webp/decode.h>
}
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdint.h>

#ifdef __3DS__
#include "formats/mupdf/mupdf_common.h"

extern "C" {
#include "mupdf/fitz/buffer.h"
#include "mupdf/fitz/image.h"
#include "mupdf/fitz/compressed-buffer.h"
}
#endif

namespace {
// Borrowed immutable encoded bytes, held by the caller until MuPDF's
// shared buffer and store have been cleared. No ownership conversion.
struct CbzInputView {
 const unsigned char *ptr;size_t len;const void* identity;
 explicit CbzInputView(const std::vector<unsigned char>&b):ptr(b.data()),len(b.size()),identity(&b){}
 CbzInputView(const unsigned char*p,size_t n):ptr(p),len(n),identity(p){}
 const unsigned char* data()const{return ptr;}
 size_t size()const{return len;}
 bool empty()const{return !ptr||!len;}
};

static thread_local char g_last_cbz_decode_error[192] = "";

struct CbzDecodeTargetSize {
  int width;
  int height;
};

inline bool ValidBitmapSize(int width, int height) {
  return width > 0 && height > 0;
}

void SetLastCbzDecodeError(const char *message, bool retry_lower_zoom = true) {
  CbzDecodeRetryState() = retry_lower_zoom;
  if (!message)
    message = "";
  std::snprintf(g_last_cbz_decode_error, sizeof(g_last_cbz_decode_error), "%s",
                message);
}

void ClearDecodedPage(CbzDecodedPage *out) {
  if (!out)
    return;

  out->original_width = 0;
  out->original_height = 0;
  out->source_bitmap.width = 0;
  out->source_bitmap.height = 0;
  out->source_bitmap.pixels.clear();
}

inline int ClampInt(int value, int lo, int hi) {
  if (value < lo)
    return lo;
  if (value > hi)
    return hi;
  return value;
}

CbzDecodeTargetSize ComputeDecodeTargetSize(int src_width, int src_height,
                                            int max_zoom_index,
                                            int target_width,
                                            int target_height) {
  CbzDecodeTargetSize target;
  target.width = 1;
  target.height = 1;

  if (!ValidBitmapSize(src_width, src_height))
    return target;

  const float fit_scale =
      std::min((float)target_width / (float)src_width,
               (float)target_height /
                   (float)src_height);
  const float zoom = pdf_view_utils::MangaZoomForIndex(max_zoom_index);
  const float source_scale =
      std::min(1.0f, std::max(0.0001f, fit_scale * zoom));

  target.width =
      ClampInt((int)std::floor(src_width * source_scale + 0.5f), 1, src_width);
  target.height = ClampInt((int)std::floor(src_height * source_scale + 0.5f), 1,
                           src_height);
  return target;
}

#ifndef __3DS__

struct ScopedStbiImage {
  explicit ScopedStbiImage(unsigned char *ptr) : data(ptr) {}

  ~ScopedStbiImage() {
    if (data)
      stbi_image_free(data);
  }

  unsigned char *data;

private:
  ScopedStbiImage(const ScopedStbiImage &);
  ScopedStbiImage &operator=(const ScopedStbiImage &);
};

bool ResampleRgb8ToBitmap(const unsigned char *src, int src_width,
                          int src_height, int src_components, int dst_width,
                          int dst_height, bool high_quality, CbzBitmap *out) {
  if (!src || !out || !ValidBitmapSize(src_width, src_height) ||
      !ValidBitmapSize(dst_width, dst_height) || src_components < 3) {
    SetLastCbzDecodeError("invalid resample parameters");
    return false;
  }

  out->width = dst_width;
  out->height = dst_height;
  out->pixels.assign((size_t)dst_width * (size_t)dst_height, 0);

  for (int y = 0; y < dst_height; y++) {
    for (int x = 0; x < dst_width; x++) {
      if (!high_quality) {
        const int src_x =
            std::min(src_width - 1, (x * src_width) / std::max(1, dst_width));
        const int src_y = std::min(src_height - 1,
                                   (y * src_height) / std::max(1, dst_height));
        const unsigned char *p =
            src + ((size_t)src_y * (size_t)src_width + (size_t)src_x) *
                      (size_t)src_components;

        out->pixels[(size_t)y * (size_t)dst_width + (size_t)x] =
            RGB565FromU8((float)p[0], (float)p[1], (float)p[2]);
        continue;
      }

      const float src_xf =
          (((float)x + 0.5f) * (float)src_width / (float)dst_width) - 0.5f;
      const float src_yf =
          (((float)y + 0.5f) * (float)src_height / (float)dst_height) - 0.5f;
      const float clamped_x =
          std::max(0.0f, std::min((float)(src_width - 1), src_xf));
      const float clamped_y =
          std::max(0.0f, std::min((float)(src_height - 1), src_yf));

      const int x0 = (int)clamped_x;
      const int y0 = (int)clamped_y;
      const int x1 = std::min(src_width - 1, x0 + 1);
      const int y1 = std::min(src_height - 1, y0 + 1);
      const float tx = clamped_x - (float)x0;
      const float ty = clamped_y - (float)y0;

      const unsigned char *p00 =
          src + ((size_t)y0 * (size_t)src_width + (size_t)x0) *
                    (size_t)src_components;
      const unsigned char *p10 =
          src + ((size_t)y0 * (size_t)src_width + (size_t)x1) *
                    (size_t)src_components;
      const unsigned char *p01 =
          src + ((size_t)y1 * (size_t)src_width + (size_t)x0) *
                    (size_t)src_components;
      const unsigned char *p11 =
          src + ((size_t)y1 * (size_t)src_width + (size_t)x1) *
                    (size_t)src_components;

      const float w00 = (1.0f - tx) * (1.0f - ty);
      const float w10 = tx * (1.0f - ty);
      const float w01 = (1.0f - tx) * ty;
      const float w11 = tx * ty;

      const float r = p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11;
      const float g = p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11;
      const float b = p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11;

      out->pixels[(size_t)y * (size_t)dst_width + (size_t)x] =
          RGB565FromU8(r, g, b);
    }
  }

  return true;
}

#endif

#if defined(M3_COVER_CODECS)
bool DecodeWebpPage(const CbzInputView &bytes, int max_zoom_index,
                    int target_width, int target_height, CbzDecodedPage *out,
                    const raster_image::Rgb8Sink *sink) {
  const unsigned char *d = bytes.data();
  int w = 0, h = 0;
  if (!m3::webpInfo(d, bytes.size(), &w, &h)) {
    SetLastCbzDecodeError("invalid webp dimensions", false);
    ClearDecodedPage(out);
    return false;
  }
  if (!m3::policy::ValidPageSource(w,h)) {
    SetLastCbzDecodeError("webp exceeds safe size", false);
    ClearDecodedPage(out);
    return false;
  }
  out->original_width = w;
  out->original_height = h;
  const CbzDecodeTargetSize target =
      ComputeDecodeTargetSize(w, h, max_zoom_index, target_width, target_height);
  WebPDecoderConfig cfg;
  if (!WebPInitDecoderConfig(&cfg)) {
    SetLastCbzDecodeError("webp decoder config", false);
    ClearDecodedPage(out);
    return false;
  }
  if (target.width != w || target.height != h) {
    cfg.options.use_scaling = 1;
    cfg.options.scaled_width = target.width;
    cfg.options.scaled_height = target.height;
  }
  cfg.output.colorspace = MODE_RGB;
  cfg.output.is_external_memory = 1;
  // The decoder fills every RGB byte. Use the existing fallible buffer rather
  // than an exception-free vector allocation (which can terminate the app).
  image_memory::Bytes rgb;
  if (!rgb.resize((size_t)target.width * (size_t)target.height * 3u, 12u * 1024u * 1024u)) {
    WebPFreeDecBuffer(&cfg.output);
    SetLastCbzDecodeError("webp decode buffer unavailable");
    ClearDecodedPage(out);
    return false;
  }
  cfg.output.u.RGBA.rgba = rgb.mutable_data();
  cfg.output.u.RGBA.stride = target.width * 3;
  cfg.output.u.RGBA.size = rgb.size();
  const VP8StatusCode rc = WebPDecode(d, bytes.size(), &cfg);
  WebPFreeDecBuffer(&cfg.output);
  if (rc != VP8_STATUS_OK) {
    // The compressed stream is unchanged across zoom retries. Keep retries
    // for allocation/scale problems, not confirmed malformed/unsupported data.
    const bool retry = rc != VP8_STATUS_BITSTREAM_ERROR &&
                       rc != VP8_STATUS_UNSUPPORTED_FEATURE &&
                       rc != VP8_STATUS_NOT_ENOUGH_DATA;
    SetLastCbzDecodeError("webp decode failed", retry);
    ClearDecodedPage(out);
    return false;
  }
  // GPU-only success must still describe the resident raster geometry.
  // CbzSourceRenderable uses these dimensions even when CPU pixels are empty.
  out->source_bitmap.width = target.width;
  out->source_bitmap.height = target.height;
#ifdef __3DS__
  if (sink && sink->consume) {
    const raster_image::Rgb8View view = {rgb.data(), rgb.size(), target.width,
                                         target.height, target.width * 3, 3};
    if (sink->consume(sink->user, view, w, h)) return true;
  }
#else
  (void)sink;
#endif
  size_t pixelCount=0;
  if(!raster_rgb565::PixelCount(target.width,target.height,pixelCount)||
     !raster_rgb565::ResizeAllowed(out->source_bitmap.pixels.capacity(),pixelCount)){
    SetLastCbzDecodeError("webp RGB565 buffer unavailable");ClearDecodedPage(out);return false;
  }
  out->source_bitmap.pixels.resize(pixelCount);
  uint16_t *dst=out->source_bitmap.pixels.data();
  for(size_t i=0;i<pixelCount;++i)
    dst[i]=raster_rgb565::Pack(rgb[i*3],rgb[i*3+1],rgb[i*3+2]);
  return true;
}
#endif

#ifdef __3DS__

template<int Components>
static void SubsampleCbzEven2x(unsigned char *samples,int width,int height,int stride) {
  unsigned char *dst=samples;
  for(int row=0;row<height;row+=2){
    const unsigned char *a=samples+(size_t)row*stride;
    const unsigned char *b=a+stride;
    for(int col=0;col<width;col+=2){
      for(int k=0;k<Components;++k)
        dst[k]=(unsigned char)((a[k]+a[k+Components]+b[k]+b[k+Components])>>2);
      dst+=Components;
      a+=2*Components;
      b+=2*Components;
    }
  }
}
static bool TrySubsampleCbz2x(fz_context *ctx,fz_pixmap *pixmap,int factor) {
  if(factor!=1 || !pixmap || !pixmap->samples ||
     pixmap->w<2 || pixmap->h<2 || (pixmap->w&1) || (pixmap->h&1) ||
     pixmap->n<1 || pixmap->n>4 || pixmap->w>INT_MAX/pixmap->n ||
     pixmap->stride>INT_MAX || !(pixmap->flags&FZ_PIXMAP_FLAG_FREE_SAMPLES) ||
     pixmap->stride<(ptrdiff_t)pixmap->w*pixmap->n ||
     (size_t)pixmap->h>SIZE_MAX/(size_t)pixmap->stride)
    return false;
  const int width=pixmap->w,height=pixmap->h,stride=(int)pixmap->stride;
  switch(pixmap->n){
    case 1:SubsampleCbzEven2x<1>(pixmap->samples,width,height,stride);break;
    case 2:SubsampleCbzEven2x<2>(pixmap->samples,width,height,stride);break;
    case 3:SubsampleCbzEven2x<3>(pixmap->samples,width,height,stride);break;
    case 4:SubsampleCbzEven2x<4>(pixmap->samples,width,height,stride);break;
    default:return false;
  }
  pixmap->w=width/2;
  pixmap->h=height/2;
  pixmap->stride=(size_t)pixmap->w*pixmap->n;
  // Same compacting realloc and metadata as fz_subsample_pixmap.
  pixmap->samples=(unsigned char*)fz_realloc(ctx,pixmap->samples,
                           (size_t)pixmap->h*pixmap->stride);
  return true;
}

// libjpeg's smallest DCT scale (1/8) keeps only DC coefficients.
const int kDcOnlyMinL2Factor = 3;

bool DecodeImageToBitmapWithMuPdf(const CbzInputView &bytes,
                                  int max_zoom_index, int target_width,
                                  int target_height, CbzDecodedPage *out,
                                  fz_context **context,
                                  const raster_image::Rgb8Sink *sink, bool online_page) {
  if (!out || !context || bytes.empty()) {
    ClearDecodedPage(out);
    SetLastCbzDecodeError("invalid mupdf image decode parameters");
    return false;
  }

  fz_context *ctx = *context;
  fz_buffer *buffer = NULL;
  fz_image *image = NULL;
  fz_pixmap *pixmap = NULL;
  bool ok = false;
  bool header_validated = false;
  // Owns the reduced stream the shared buffer borrows when the DC-only path
  // is taken; it outlives every image reference (see fz_empty_store below).
  std::vector<unsigned char> dc_only_bytes;

  fz_var(buffer);
  fz_var(image);
  fz_var(pixmap);
  fz_var(header_validated);

  const uint64_t context_start = fixed_perf::Now();
  if (!ctx) {
    InitMuPdfLocks();
    ctx = fz_new_context(NULL, &g_mupdf_locks_ctx, 4u * 1024u * 1024u);
    *context = ctx;
  }
  fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_context",
                     fixed_perf::Now() - context_start, ctx ? 1 : 0);
  if (!ctx) {
    ClearDecodedPage(out);
    SetLastCbzDecodeError("fz_new_context failed");
    return false;
  }

  fz_try(ctx) {
    const uint64_t buffer_start = fixed_perf::Now();
    // All image references, including the context's store, are dropped below
    // before this synchronous call returns. Borrow the caller's immutable
    // entry bytes; the shared buffer never frees the vector's storage.
    buffer = fz_new_buffer_from_shared_data(ctx, bytes.data(), bytes.size());
    fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_buffer",
                       fixed_perf::Now() - buffer_start, 1, bytes.size());
    const uint64_t header_start = fixed_perf::Now();
    image = fz_new_image_from_buffer(ctx, buffer);

    if (!image || image->w <= 0 || image->h <= 0)
      fz_throw(ctx, FZ_ERROR_FORMAT, "invalid image dimensions");

    fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_header",
                       fixed_perf::Now() - header_start, 1, 0, image->w, image->h);
    out->original_width = image->w;
    out->original_height = image->h;

    const bool large_spread = !m3::policy::ValidPageSource(image->w,image->h);
    if (large_spread &&
        (!m3::policy::ValidLargeJpegSampled(bytes.data(),bytes.size(),image->w,image->h,online_page) ||
         fz_compressed_image_type(ctx,image) != FZ_IMAGE_JPEG || image->mask || image->use_colorkey))
      fz_throw(ctx,FZ_ERROR_FORMAT,online_page?"unsupported oversized online image":"page exceeds safe size");
    header_validated = true;
    const CbzDecodeTargetSize target =
        ComputeDecodeTargetSize(image->w, image->h, max_zoom_index,
                                target_width, target_height);

    fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_target", 0, 1,
                       0, target.width, target.height);
    int l2factor = raster_image::SubsampleFactor(
        image->w, image->h, target.width, target.height);
    if (large_spread) l2factor = std::max(l2factor, m3::policy::kSpreadMinL2Factor);

    // At 1/8 scale libjpeg outputs only each block's DC coefficient, but a
    // progressive file still makes it decode every AC scan first (covers took
    // ~0.7 s on New 3DS). Hand MuPDF a copy without the AC scans instead.
    if (l2factor >= kDcOnlyMinL2Factor) {
      const uint64_t dc_start = fixed_perf::Now();
      if (jpeg_scan_utils::BuildProgressiveDcOnlyJpeg(bytes.data(), bytes.size(),
                                                      &dc_only_bytes)) {
        fz_drop_image(ctx, image);
        image = NULL;
        fz_drop_buffer(ctx, buffer);
        buffer = NULL;  // keep the catch path from dropping it twice
        buffer = fz_new_buffer_from_shared_data(ctx, dc_only_bytes.data(),
                                                dc_only_bytes.size());
        image = fz_new_image_from_buffer(ctx, buffer);
        if (!image || image->w != out->original_width ||
            image->h != out->original_height)
          fz_throw(ctx, FZ_ERROR_FORMAT, "DC-only JPEG header mismatch");
        fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_dc_only",
                           fixed_perf::Now() - dc_start, 1,
                           dc_only_bytes.size(), image->w, image->h);
      }
    }

    const uint64_t pixmap_start = fixed_perf::Now();
    pixmap = image->get_pixmap(ctx, image, NULL, target.width, target.height,
                               &l2factor);
    if (!pixmap)
      fz_throw(ctx, FZ_ERROR_FORMAT, "image->get_pixmap failed");
    if (large_spread && (fz_pixmap_width(ctx,pixmap) > (image->w+3)/4 ||
                         fz_pixmap_height(ctx,pixmap) > (image->h+3)/4 ||
                         fz_pixmap_components(ctx,pixmap)>4))
      fz_throw(ctx,FZ_ERROR_FORMAT,"oversized online JPEG sampling mismatch");

    fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_pixmap",
                       fixed_perf::Now() - pixmap_start, 1, 0,
                       fz_pixmap_width(ctx, pixmap), fz_pixmap_height(ctx, pixmap));
    const uint64_t subsample_start = fixed_perf::Now();
    if (l2factor > 0 && !TrySubsampleCbz2x(ctx, pixmap, l2factor))
      fz_subsample_pixmap(ctx, pixmap, l2factor);
    fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_subsample",
                       fixed_perf::Now() - subsample_start, 1, 0,
                       fz_pixmap_width(ctx, pixmap), fz_pixmap_height(ctx, pixmap));

    const int pix_w = fz_pixmap_width(ctx, pixmap);
    const int pix_h = fz_pixmap_height(ctx, pixmap);
    const int stride = fz_pixmap_stride(ctx, pixmap);
    const int comps = fz_pixmap_components(ctx, pixmap);
    unsigned char *samples = fz_pixmap_samples(ctx, pixmap);

    if (!samples || pix_w <= 0 || pix_h <= 0 || stride <= 0 || comps < 1 ||
        (size_t)pix_h>SIZE_MAX/(size_t)stride || (size_t)pix_w>SIZE_MAX/(size_t)comps ||
        (size_t)stride<(size_t)pix_w*comps)
      fz_throw(ctx, FZ_ERROR_FORMAT, "invalid mupdf image pixmap");

    const uint64_t rgb_start = fixed_perf::Now();
    out->source_bitmap.width = pix_w;
    out->source_bitmap.height = pix_h;
    const raster_image::Rgb8View source = {
        samples, (size_t)stride * pix_h, pix_w, pix_h, stride, comps};
    const bool uploaded = sink && sink->consume &&
        sink->consume(sink->user, source, out->original_width, out->original_height);
    if (!uploaded) {
      size_t pixelCount=0;
      if(!raster_rgb565::PixelCount(pix_w,pix_h,pixelCount)||
         !raster_rgb565::ResizeAllowed(out->source_bitmap.pixels.capacity(),pixelCount))
        fz_throw(ctx,FZ_ERROR_SYSTEM,"CBZ bitmap buffer unavailable");
      out->source_bitmap.pixels.resize(pixelCount);
      if(!raster_rgb565::ValidGeometry((size_t)stride*pix_h,stride,pix_w,pix_h,comps,pixelCount))
        fz_throw(ctx,FZ_ERROR_FORMAT,"invalid CBZ RGB565 geometry");
      uint16_t *dst=out->source_bitmap.pixels.data();
      if(comps==1||comps==2)
        raster_rgb565::PackGrayRows(samples,stride,pix_w,pix_h,comps,dst);
      else {
        // Preserve the measured faster original RGB packing loop.
        for(int y=0;y<pix_h;++y){
          const unsigned char*src=samples+(size_t)y*(size_t)stride;
          for(int x=0;x<pix_w;++x){
            *dst++=RGB565FromRgb8(src[0],src[1],src[2]);src+=comps;
          }
        }
      }
    }

    fixed_perf::Record(bytes.identity, -1, max_zoom_index,
                       uploaded ? "cbz.decode_gpu_source" : "cbz.decode_rgb565",
                       fixed_perf::Now() - rgb_start, 1,
                       out->source_bitmap.pixels.size() * sizeof(uint16_t),
                       pix_w, pix_h);
    ok = true;
  }
  fz_catch(ctx) {
    int code = FZ_ERROR_NONE;
    const char *reason = fz_convert_error(ctx, &code);
    // Format/unsupported errors before any target-size work are independent
    // of zoom. Preserve lower-resolution fallback for memory, sampling and
    // post-header decoder failures (even if reported as FORMAT).
    const bool permanent_header = !header_validated &&
        (code == FZ_ERROR_FORMAT || code == FZ_ERROR_SYNTAX ||
         code == FZ_ERROR_UNSUPPORTED || code == FZ_ERROR_ARGUMENT);
    SetLastCbzDecodeError(reason, !permanent_header);
    ClearDecodedPage(out);
    ok = false;
  }

  const uint64_t release_start = fixed_perf::Now();
  fz_drop_pixmap(ctx, pixmap);
  fz_drop_image(ctx, image);
  fz_drop_buffer(ctx, buffer);
  // Store keys can retain the compressed image and its shared input buffer.
  // Empty the store before the caller releases/replaces the ZIP entry bytes.
  fz_empty_store(ctx);
  fixed_perf::Record(bytes.identity, -1, max_zoom_index, "cbz.decode_release",
                     fixed_perf::Now() - release_start, ok ? 1 : 0);

  return ok;
}

#endif

} // namespace

bool ScaleCbzBitmap(const CbzBitmap &src, int dst_width, int dst_height,
                    bool high_quality, CbzBitmap *out) {
  if (!out || !ValidBitmapSize(src.width, src.height) || src.pixels.empty() ||
      !ValidBitmapSize(dst_width, dst_height)) {
    SetLastCbzDecodeError("invalid bitmap scale parameters");
    return false;
  }

  size_t sourceCount=0,targetCount=0;
  if(!raster_rgb565::PixelCount(src.width,src.height,sourceCount)||
     sourceCount>src.pixels.size()||!raster_rgb565::PixelCount(dst_width,dst_height,targetCount)){
    SetLastCbzDecodeError("invalid bitmap size");return false;
  }
  if (src.width == dst_width && src.height == dst_height) {
    if (out != &src){
      if(!raster_rgb565::ResizeAllowed(out->pixels.capacity(),src.pixels.size())){
        SetLastCbzDecodeError("bitmap copy buffer unavailable");return false;
      }
      *out = src;
    }
    return true;
  }

  if(out==&src){SetLastCbzDecodeError("in-place bitmap scaling unavailable");return false;}
  if(!raster_rgb565::ResizeAllowed(out->pixels.capacity(),targetCount)){
    SetLastCbzDecodeError("scale buffer unavailable");return false;
  }
  out->width = dst_width;
  out->height = dst_height;
  out->pixels.assign(targetCount, 0);

  fixed_layout_blit_utils::BlitRgb565SurfaceScaledCrop(
      out->pixels.data(), dst_width, dst_width, dst_height,
      0, 0, dst_width, dst_height, src.pixels.data(), src.pixels.size(),
      src.width, src.height, 0, 0, src.width, src.height, high_quality);

  return true;
}

void ComputeCbzDecodeTarget(int src_width, int src_height, int zoom_index,
                            int target_width, int target_height,
                            int *out_width, int *out_height) {
  const CbzDecodeTargetSize size = ComputeDecodeTargetSize(
      src_width, src_height, zoom_index, target_width, target_height);
  if (out_width)
    *out_width = size.width;
  if (out_height)
    *out_height = size.height;
}

const char *GetLastCbzDecodeError() {
  return g_last_cbz_decode_error;
}

void ResetCbzDecodeContext(fz_context **context) {
  if (!context || !*context)
    return;
#ifdef __3DS__
  fz_drop_context(*context);
#endif
  *context = NULL;
}

bool DecodeCbzPageImage(const std::vector<unsigned char> &bytes,
                        int max_zoom_index, int target_width,
                        int target_height, CbzDecodedPage *out, bool online_page) {
  fz_context *context = NULL;
  const bool ok = DecodeCbzPageImageWithContext(
      bytes, max_zoom_index, target_width, target_height, out, &context, NULL, online_page);
  ResetCbzDecodeContext(&context);
  return ok;
}

static bool DecodeCbzInputWithContext(const CbzInputView &bytes,
                                  int max_zoom_index, int target_width,
                                  int target_height, CbzDecodedPage *out,
                                  fz_context **context,
                                  const raster_image::Rgb8Sink *sink, bool online_page) {
  if (!out || !context) {
    SetLastCbzDecodeError("invalid decode parameters", false);
    return false;
  }

  ClearDecodedPage(out);
  SetLastCbzDecodeError("");

  if (bytes.empty()) {
    SetLastCbzDecodeError("empty image buffer", false);
    return false;
  }
  if (m3::isWebp(bytes.data(), bytes.size())) {
#if defined(M3_COVER_CODECS)
    return DecodeWebpPage(bytes, max_zoom_index, target_width, target_height,
                          out, sink);
#else
    (void)sink;
    (void)max_zoom_index;
    (void)target_width;
    (void)target_height;
    SetLastCbzDecodeError("webp decoder unavailable", false);
    return false;
#endif
  }

#ifdef __3DS__
  return DecodeImageToBitmapWithMuPdf(bytes, max_zoom_index, target_width,
                                      target_height, out, context, sink, online_page);
#else
  (void)sink; // Host reference path keeps its existing resampled bitmap.
  int src_width = 0;
  int src_height = 0;
  int src_components = 0;

  if (!stbi_info_from_memory(bytes.data(), (int)bytes.size(), &src_width,
                             &src_height, &src_components) ||
      !ValidBitmapSize(src_width, src_height)) {
    SetLastCbzDecodeError("stbi_info failed", false);
    return false;
  }

  // Host fallback stb decodes full-resolution pixels. It is not the bounded
  // device JPEG backend, so never make it decode the extended online range.
  if (!m3::policy::ValidPageSource(src_width,src_height)) {
    SetLastCbzDecodeError("sampled online JPEG backend unavailable on host", false);
    return false;
  }
  out->original_width = src_width;
  out->original_height = src_height;

  const CbzDecodeTargetSize target =
      ComputeDecodeTargetSize(src_width, src_height, max_zoom_index,
                              target_width, target_height);

  ScopedStbiImage decoded(stb_image_gif_utils::LoadFromMemory(
      bytes.data(), (int)bytes.size(), &src_width, &src_height, &src_components,
      3));

  if (!decoded.data) {
    ClearDecodedPage(out);
    SetLastCbzDecodeError("stbi_load failed");
    return false;
  }

  return ResampleRgb8ToBitmap(decoded.data, src_width, src_height, 3,
                              target.width, target.height, true,
                              &out->source_bitmap);
#endif
}


bool DecodeCbzPageImageWithContext(const std::vector<unsigned char> &bytes,
 int max_zoom_index,int target_width,int target_height,CbzDecodedPage*out,
 fz_context**context,const raster_image::Rgb8Sink*sink,bool online_page){
 return DecodeCbzInputWithContext(CbzInputView(bytes),max_zoom_index,target_width,target_height,out,context,sink,online_page);
}
namespace {
bool DecodeCbzRawImpl(const unsigned char*data,size_t size,int zoom,int width,int height,CbzDecodedPage*out,fz_context**context,const raster_image::Rgb8Sink*sink,bool online){
 return DecodeCbzInputWithContext(CbzInputView(data,size),zoom,width,height,out,context,sink,online);
}
struct InstallCbzRawDecoder{InstallCbzRawDecoder(){cbzRawDecodeHook()=&DecodeCbzRawImpl;}};
static const InstallCbzRawDecoder installCbzRawDecoder;
}
