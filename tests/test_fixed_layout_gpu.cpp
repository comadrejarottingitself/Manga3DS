#include "formats/common/fixed_layout_gpu_renderer.h"
#include "shared/network_buffer_guard.h"
#include "formats/common/fixed_layout_gpu_upload.h"
#include "shared/fixed_layout_perf.h"
#include "ui/text.h"
#include <memory>
#include <string>
#include <cstdio>
GpuBoundary gpu;
enum class AppMode { Browser, Book };
struct App {
  struct {
    bool IsSuspended() const {
      return false;
    }
    bool IsExitRequested() const { return false; }
  } lifecycle_state_;
  struct {
    AppMode mode = AppMode::Book;
  } nav_;
  std::unique_ptr<Text> ts{new Text};
  bool PresentIfDirty();
};
#define PERF_TURN_SCOPE(slot) ((void)0)
#include "gpu_present_under_test.inc"
#include "stream.inc"
using namespace fixed_layout_gpu;
int main(int argc, char **argv) {
  const std::string mode = argc > 1 ? argv[1] : "reset";
  App app;
  if(mode=="preview_heap"){
#ifdef MANGA_NETWORK_BUFFER_TEST
    TextureCache old;std::vector<u16>pixels(120*160,456);
    assert(old.Upload(app.ts.get(),pixels.data(),pixels.size(),120,160,120,1));
    std::vector<unsigned char>rgb(120*160*3,90);
    raster_image::Rgb8View source={rgb.data(),rgb.size(),120,160,120*3,3};
    DecodedUpload load(app.ts.get(),2,85,115,&old);
    auto sink=load.Sink();size_t transfers=gpu.transfers.size();
    network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes);
    bool accepted=sink.consume(sink.user,source,120,160);
    bool safe=!accepted&&old.Matches(1)&&load.preview.empty()&&!load.attempted&&gpu.transfers.size()==transfers;
    fprintf(stderr,"preview guard accepted=%d old_valid=%d preview=%zu attempted=%d transfers=%zu %s\n",accepted,old.Matches(1),load.preview.size(),load.attempted,gpu.transfers.size()-transfers,safe?"PASS":"FAIL");
    network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
    if(!safe){old.Reset();load.texture.Reset();Shutdown(app.ts.get());return 1;}
    assert(sink.consume(sink.user,source,120,160)&&load.texture.Matches(2)&&!old.Valid());
    assert(!load.preview.empty()&&load.preview[0]==((11<<11)|(22<<5)|11));
    // A zoom upgrade gives the new upload its own cache, not the current
    // same-page texture; forced VRAM allocation failure leaves it drawable.
    TextureCache samePage;
    assert(samePage.Upload(app.ts.get(),pixels.data(),pixels.size(),120,160,120,3));
    DecodedUpload upgrade(app.ts.get(),4,0,0,nullptr);
    auto nextSink=upgrade.Sink();gpu.fail_after=0;gpu.allocation_attempts=0;
    assert(!nextSink.consume(nextSink.user,source,120,160)&&samePage.Matches(3));
    gpu.fail_after=-1;assert(nextSink.consume(nextSink.user,source,120,160)&&upgrade.texture.Matches(4)&&samePage.Matches(3));
    samePage.Reset();upgrade.texture.Reset();load.texture.Reset();Shutdown(app.ts.get());
    assert(gpu.live_textures==0&&gpu.linear_blocks.empty());
    puts("PASS decoder preview reserve, same-page texture retention and exact retry");
#endif
    return 0;
  }
  if(mode=="upload_lifecycle"){
    bool ok=true;std::vector<u16>pixels(600*750,456);
    auto clearFlags=[&](){gpu.closed=gpu.inactive=gpu.close_on_texinit=gpu.close_on_texcopy=gpu.suspend_on_flush=gpu.close_on_flush=false;gpu.post_gpu_calls=0;};
    for(int stage=0;stage<4;++stage){
      clearFlags();TextureCache cache;
      if(stage==0)gpu.closed=true;
      else if(stage==1)gpu.close_on_texinit=true;
      else if(stage==2)gpu.close_on_texcopy=true;
      else gpu.suspend_on_flush=true;
      bool r=cache.Upload(app.ts.get(),pixels.data(),pixels.size(),600,750,600,1);
      bool rejected=!r&&!cache.Valid()&&gpu.post_gpu_calls==0&&gpu.live_textures==0&&gpu.linear_blocks.empty();
      fprintf(stderr,"cache stage=%d result=%d post_work=%d live=%d %s\n",stage,r,gpu.post_gpu_calls,gpu.live_textures,rejected?"PASS":"FAIL");ok&=rejected;
      clearFlags();bool retry=cache.Upload(app.ts.get(),pixels.data(),pixels.size(),600,750,600,1)&&cache.Matches(1);
      fprintf(stderr,"cache same-generation retry=%d %s\n",retry,retry?"PASS":"FAIL");ok&=retry;
      cache.Reset();Shutdown(app.ts.get());
    }
    clearFlags();TileTexture tile;gpu.closed=true;bool create=tile.Create(app.ts.get(),64,64);bool createOk=!create&&!tile.Valid()&&gpu.post_gpu_calls==0;
    fprintf(stderr,"tile create closed=%d post_work=%d %s\n",create,gpu.post_gpu_calls,createOk?"PASS":"FAIL");ok&=createOk;clearFlags();tile.Reset();
    assert(tile.Create(app.ts.get(),256,256));
    void*rgb=linearMemAlign(256u*256u*3u,128);assert(rgb);memset(rgb,123,256u*256u*3u);
    for(int st=0;st<2;++st){
      clearFlags();if(st==0)gpu.closed=true;else gpu.close_on_flush=true;
      bool r=tile.UploadHardware(rgb,256,256);bool safe=!r&&gpu.post_gpu_calls==0;
      fprintf(stderr,"hardware upload stage=%d result=%d post_work=%d %s\n",st,r,gpu.post_gpu_calls,safe?"PASS":"FAIL");ok&=safe;
    }
    clearFlags();assert(tile.UploadHardware(rgb,256,256));
    raster_image::Rgb8View source={(const unsigned char*)rgb,256u*256u*3u,256,256,256*3,3};
    gpu.close_on_texcopy=true;bool r=tile.UploadRgb8(source);bool safe=!r&&gpu.post_gpu_calls==0;
    fprintf(stderr,"tile CPU upload cancelled=%d post_work=%d %s\n",!r,gpu.post_gpu_calls,safe?"PASS":"FAIL");ok&=safe;
    clearFlags();assert(tile.UploadRgb8(source));linearFree(rgb);tile.Reset();Shutdown(app.ts.get());
    ok&=gpu.live_textures==0&&gpu.linear_blocks.empty();
    puts(ok?"PASS GPU upload lifecycle and exact retry":"FAIL GPU upload lifecycle");
    return !ok;
  }
  if(mode=="heap_guard"){
#ifdef MANGA_NETWORK_BUFFER_TEST
    const auto low=network_buffer_guard::kSpareHeapBytes;
    TextureCache old,next;std::vector<u16>pixels(360*568,456);
    assert(old.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,1));
    const int live=gpu.live_textures;
    // Refuse a new optional texture plan before destroying the previous one.
    network_buffer_guard::TestAvailableBytes().store(low);
    const int allocs=gpu.allocation_attempts,transfers=gpu.transfers.size();
    bool r=old.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,2);
    bool keep=!r&&old.Matches(1)&&gpu.live_textures==live&&gpu.allocation_attempts==allocs&&gpu.transfers.size()==(size_t)transfers;
    fprintf(stderr,"new upload under heap pressure result=%d prior_retained=%d %s\n",r,keep,keep?"PASS":"FAIL");
    bool plan=next.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,1);
    bool planOk=!plan&&!next.Valid();
    fprintf(stderr,"new cache under heap pressure result=%d %s\n",plan,planOk?"PASS":"FAIL");
    TileTexture tile;bool tr=tile.Create(app.ts.get(),64,64);bool tileOk=!tr&&!tile.Valid();
    fprintf(stderr,"new tile under heap pressure result=%d %s\n",tr,tileOk?"PASS":"FAIL");
    std::vector<fixed_layout_tiles::Tile> grid;size_t bytes=0;
    bool g=fixed_layout_tiles::BuildGrid(360,568,&grid,&bytes),gridOk=!g&&grid.empty()&&bytes==0;
    fprintf(stderr,"tile grid under heap pressure result=%d %s\n",g,gridOk?"PASS":"FAIL");
    bool q=Queue(app.ts.get(),old,{0,0,1,1},{0,0,1,1},{0,0,240,400});
    bool qOk=!q;
    fprintf(stderr,"new draw list under heap pressure result=%d %s\n",q,qOk?"PASS":"FAIL");
    network_buffer_guard::TestAvailableBytes().store(UINT64_MAX);
    // Retry same generation is valid; cached previous generation stays usable until then.
    bool retry=old.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,2)&&old.Matches(2)&&next.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,1)&&tile.Create(app.ts.get(),64,64)&&Queue(app.ts.get(),old,{0,0,1,1},{0,0,1,1},{0,0,240,400})&&Present(app.ts.get());
    fprintf(stderr,"heap freed exact retry=%d %s\n",retry,retry?"PASS":"FAIL");
    // Valid GPU texture dimensions have a hardware upper bound, not merely POT.
    TileTexture oversized;const int allocBefore=gpu.allocation_attempts;bool huge=oversized.Create(app.ts.get(),2048,8);
    bool hugeOk=!huge&&gpu.allocation_attempts==allocBefore;
    fprintf(stderr,"oversized tile result=%d allocations=%d %s\n",huge,gpu.allocation_attempts-allocBefore,hugeOk?"PASS":"FAIL");
    old.Reset();next.Reset();tile.Reset();oversized.Reset();Shutdown(app.ts.get());
    bool ok=keep&&planOk&&tileOk&&gridOk&&qOk&&retry&&hugeOk&&gpu.live_textures==0&&gpu.linear_blocks.empty();
    puts(ok?"PASS GPU optional allocation guard":"FAIL GPU optional allocation guard");
    return !ok;
#else
    return 2;
#endif
  }
  if(mode=="framebuffer_guard"){
    TextureCache cache;gpu.wide=false;
    std::vector<u16> pixels(360*568,456);
    assert(cache.Upload(app.ts.get(),pixels.data(),pixels.size(),360,568,360,1));
    auto queue=[&](){return Queue(app.ts.get(),cache,{0,0,1,1},{0,0,1,1},{0,0,240,400});};
    bool ok=true;
    for(int scenario=0;scenario<5;++scenario){
      assert(queue());const int before=gpu.copies,frames=gpu.frames;
      if(scenario==0)gpu.no_framebuffer=true;
      if(scenario==1)gpu.overridden_height=800;
      if(scenario==2)gpu.overridden_width=239;
      if(scenario==3)gpu.closed=true;
      if(scenario==4)gpu.close_on_frame_end=true;
      bool r=Present(app.ts.get());
      bool correct=!r&&gpu.copies==before&&gpu.bad_copies==0&&gpu.frames==(scenario==4?frames+1:frames);
      fprintf(stderr,"pending=%d result=%d copy_delta=%d bad=%d frames=%d syncs=%d %s\n",scenario,r,gpu.copies-before,gpu.bad_copies,gpu.frames-frames,gpu.frame_syncs,correct?"PASS":"FAIL");
      ok&=correct;
      gpu.no_framebuffer=false;gpu.overridden_height=gpu.overridden_width=0;gpu.closed=false;gpu.bad_copies=0;
      // The unpresented frame may be withdrawn, but must be queueable again.
      assert(queue());assert(Present(app.ts.get()));
    }
    for(int scenario=0;scenario<4;++scenario){
      assert(queue());assert(Present(app.ts.get()));gfxSwapBuffers();
      const int before=gpu.copies,restores=gpu.restores;
      if(scenario==0)gpu.no_framebuffer=true;
      if(scenario==1)gpu.overridden_height=800;
      if(scenario==2)gpu.overridden_width=239;
      if(scenario==3)gpu.inactive=true;
      bool need=NeedsPresent(app.ts.get()),r=Present(app.ts.get());
      Software(app.ts.get(),false);
      bool correct=!need&&!r&&gpu.copies==before&&gpu.bad_copies==0&&gpu.restores==restores;
      fprintf(stderr,"retained=%d need=%d result=%d copy_delta=%d bad=%d snapshots=%d %s\n",scenario,need,r,gpu.copies-before,gpu.bad_copies,gpu.restores-restores,correct?"PASS":"FAIL");ok&=correct;
      gpu.no_framebuffer=gpu.inactive=false;gpu.overridden_height=gpu.overridden_width=0;gpu.bad_copies=0;
    }
    assert(queue());assert(Present(app.ts.get()));gfxSwapBuffers();assert(NeedsPresent(app.ts.get())&&Present(app.ts.get()));
    Shutdown(app.ts.get());
    puts(ok?"PASS framebuffer guard and normal retry":"FAIL framebuffer guard");
    return !ok;
  }
  if(mode=="old05"){
    TextureCache stream;
    gpu.wide=false;
    std::vector<u16> bmp(360*568,456);
    assert(!QueueStream04(app.ts.get(),stream,1,bmp,360,568,{0,0,1,1},240,400,1024));
    for(int i=0;i<180;++i){
      const auto count=gpu.transfers.size();
      assert(QueueStream04(app.ts.get(),stream,1,bmp,360,568,{0,i/360.f,1,0.5f},240,400,2u<<20));
      assert(Present(app.ts.get()));
      if(i)assert(gpu.transfers.size()==count);
    }
    stream.Reset();Software(app.ts.get(),true);Shutdown(app.ts.get());
    assert(bmp.front()==456 && gpu.live_textures==0 && gpu.linear_blocks.empty());
    puts("PASS Old 400, 180 frames, budget rejection, retained CPU pixels");
    return 0;
  }
  if(mode=="stream04"){
    TextureCache stream;
    gpu.wide=true;
    std::vector<u16> pages(540*853,123);
    for(int generation=1;generation<=3;++generation){
      for(int i=0;i<120;++i){
        const auto n=gpu.transfers.size();
        assert(QueueStream04(app.ts.get(),stream,generation,pages,540,853,
          {i/240.f,0.12f,0.5f,0.6f},240,400));
        assert(Present(app.ts.get()));
        assert(stream.Matches(generation));
        if(i)assert(gpu.transfers.size()==n);
        if(i==0)assert(gpu.transfers.size()>n);
      }
    }
    assert(!QueueStream04(app.ts.get(),stream,4,pages,540,852,{0,0,1,1},240,400));
    assert(pages.size()==540*853 && pages.front()==123);
    stream.Reset();Software(app.ts.get(),true);
    Shutdown(app.ts.get());
    assert(gpu.live_textures==0 && gpu.linear_blocks.empty());
    puts("PASS 360 stream frames, 3 generations, no repeated texture copies");
    return 0;
  }
  if (mode == "decoded_retry") {
    std::vector<unsigned char> samples(2048u * 2048u * 3u, 90);
    DecodedUpload upload(app.ts.get(), 7, 85, 115);
    const auto sink = upload.Sink();
    const raster_image::Rgb8View large = {
        samples.data(), samples.size(), 2048, 2048, 2048*3, 3};
    assert(!sink.consume(sink.user, large, 240, 400));
    // Preview aspect follows the document, not native/Wide pixel density.
    assert(upload.preview_width == 69 && upload.preview_height == 115);
    assert(upload.preview[0] == ((11 << 11) | (22 << 5) | 11));
    // A raster retry can reduce coverage/density within the same logical
    // generation. A failed large upload must not block that smaller attempt.
    upload.preview_box_width = upload.preview_box_height = 0;
    const raster_image::Rgb8View small = {
        samples.data(), samples.size(), 8, 8, 8*3, 3};
    assert(sink.consume(sink.user, small, 240, 400));
    assert(upload.texture.Matches(7));
    upload.texture.Reset();
    Shutdown(app.ts.get());
    assert(gpu.live_textures == 0 && gpu.linear_blocks.empty());
    puts("GPU smaller-raster upload retry and document-aspect preview passed");
    return 0;
  }
  {
    TextureCache cache;
    const int width = mode == "failure" ? 1200 : 960;
    std::vector<u16> pixels((size_t)width * 1000);
    for (size_t i = 0; i < pixels.size(); ++i)
      pixels[i] = (u16)(i * 1739 + 27);
    if (mode == "failure")
      gpu.fail_after = 1;
    if (mode == "low_memory")
      gpu.linear_free = 1024u * 1024u + 64u * 1024u;
    if (mode == "fragmented")
      gpu.max_linear_block = 64u * 1024u;
    std::vector<unsigned char> rgb;
    if (mode == "rgb_upload") {
      rgb.resize((size_t)width * 1000 * 3);
      for (size_t i = 0; i < pixels.size(); ++i) {
        rgb[3*i] = (pixels[i] >> 11) << 3;
        rgb[3*i+1] = ((pixels[i] >> 5) & 63) << 2;
        rgb[3*i+2] = (pixels[i] & 31) << 3;
      }
    }
    const bool ok = mode == "rgb_upload"
        ? cache.UploadRgb(app.ts.get(), {rgb.data(), rgb.size(), width, 1000, width*3, 3}, 1)
        : cache.Upload(app.ts.get(), pixels.data(), pixels.size(), width, 1000, width, 1);
    if (mode == "failure") {
      assert(!ok && gpu.live_textures == 0 && gpu.linear_blocks.empty());
    } else {
      assert(ok);
      if (mode == "upload" || mode == "rgb_upload" || mode == "low_memory" || mode == "fragmented") {
        const size_t limit = (mode == "upload" || mode == "rgb_upload") ? 8 : 32;
        assert(gpu.transfers.size() <= limit &&
               "bounded staging must group adjacent transfers");
        if (mode == "low_memory" || mode == "fragmented")
          assert(gpu.transfers.size() == 32);
        const size_t calls = gpu.transfers.size();
        assert(cache.Upload(app.ts.get(), nullptr, 0, 960, 1000, 960, 1));
        assert(gpu.transfers.size() == calls);
        const auto &allocation = *gpu.textures.begin();
        const u16 *tiled = (const u16 *)allocation.first;
        for (unsigned y : {1u, 500u, 1000u})
          for (unsigned x : {1u, 500u, 960u})
            assert(tiled[fixed_layout_tiles::MortonOffset(x, y, 1024)] ==
                   pixels[(y - 1) * 960 + x - 1]);
      } else {
        assert(Queue(app.ts.get(), cache, {0, 0, 1, 1}, {0, 0, 1, 1},
                     {0, 0, 240, 400}));
        if (mode == "rotation") {
          for(int orientation=0;orientation<3;++orientation) for(bool wide:{false,true}) for(int turn=0;turn<4;++turn) {
            app.ts->orientation=orientation;gpu.wide=wide;
            const int w=orientation==2 ? 400 : 240,h=orientation==2 ? 240 : 400;
            assert(Queue(app.ts.get(),cache,{0,0,1,1},{0,0,1,1},
                         {0,0,(float)(turn%2 ? h : w),(float)(turn%2 ? w : h)},turn));
            const size_t transfers=gpu.transfers.size();gpu.draw_views.clear();
            assert(Present(app.ts.get()));assert(gpu.draw_views.size()>1);
            const auto bg=gpu.draw_views.front(),m=gpu.draw_views.back();
            // Source origin moves to the appropriate screen corner; background
            // origin stays fixed. Both then share the global reader transform.
            const int x[]={0,w,w,0},y[]={0,0,h,h};
            assert(m.x==bg.a*x[turn]+bg.c*y[turn]+bg.x);
            assert(m.y==bg.b*x[turn]+bg.d*y[turn]+bg.y);
            const int a[]={1,0,-1,0},b[]={0,1,0,-1};
            assert(m.a==bg.a*a[turn]+bg.c*b[turn]);
            assert(m.b==bg.b*a[turn]+bg.d*b[turn]);
            assert(gpu.transfers.size()==transfers);
          }
        } else if (mode == "resize") {
          assert(Present(app.ts.get()));
          // The source stays resident; the stale background must make room
          // before the larger target is allocated.
          gpu.target_max_textures = 1;
          gpu.wide = true;
          assert(Queue(app.ts.get(), cache, {0, 0, 1, 1}, {0, 0, 1, 1},
                       {0, 0, 240, 400}));
          assert(gpu.restores == 0 && "replacing a full GPU target needs no CPU readback");
          assert(Present(app.ts.get()));
        } else if (mode == "reset") {
          const int frames = gpu.frames;
          cache.Reset();
          assert(gpu.restores == 0 && gpu.frames == frames &&
                 "discarding a pending source must not render/read back its "
                 "old frame");
          assert(!Active(app.ts.get()));
        } else {
          app.ts->dirty_bottom = true;
          const int before = gpu.full_flushes + gpu.framebuffer_flushes;
          if (mode == "frame_failure")
            gpu.fail_frame = true;
          assert(app.PresentIfDirty());
          assert(gpu.full_flushes + gpu.framebuffer_flushes == before + 1 &&
                 "each frame needs one coherent flush, including a failed "
                 "FrameBegin");
          gpu.fail_frame = false;
          if (mode == "flush") {
            // Both backbuffers must still receive the retained top, and a
            // bottom-only frame needs its CPU flush even without a GPU draw.
            app.ts->dirty_bottom = true;
            const int frames = gpu.frames;
            const int flushes = gpu.framebuffer_flushes;
            assert(app.PresentIfDirty());
            assert(gpu.frames == frames &&
                   gpu.framebuffer_flushes == flushes + 1);
            const int restores = gpu.restores;
            cache.Reset();
            assert(gpu.restores == restores && Active(app.ts.get()));
            Software(app.ts.get());
            assert(gpu.restores == restores + 1 && !Active(app.ts.get()));
            // A cancelled first GPU frame after software mode must not revive
            // the old target/framebuffer as though it were still current.
            assert(cache.Upload(app.ts.get(), pixels.data(), pixels.size(), 960,
                                1000, 960, 2));
            assert(Queue(app.ts.get(), cache, {0, 0, 1, 1}, {0, 0, 1, 1},
                         {0, 0, 240, 400}));
            cache.Reset();
            assert(!Active(app.ts.get()) && gpu.restores == restores + 1);
          }
        }
      }
    }
  }
  Shutdown(app.ts.get());
  assert(gpu.live_textures == 0 && gpu.linear_blocks.empty());
  std::printf(
      "GPU source lifetime, presentation and upload boundary: %s passed\n",
      mode.c_str());
}
