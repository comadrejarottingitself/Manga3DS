#include "formats/common/fixed_layout_blit_utils.h"
#include "formats/common/pdf_view_utils.h"
#include "formats/common/fixed_layout_preview_constants.h"
#include "shared/dual_screen_utils.h"
#include "shared/book_view_utils.h"
#include <cassert>
#include <fstream>
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
using std::vector;using std::string;
constexpr int pw=582,ph=900;
struct Surface {
 int w,h;vector<u16> data;
 Surface(int w,int h):w(w),h(h),data(w*h+8,0xdead){std::fill(data.begin()+4,data.end()-4,0x0000);}
 u16* pixels(){return data.data()+4;}
 void check()const{for(int i=0;i<4;i++){assert(data[i]==0xdead);assert(data[data.size()-1-i]==0xdead);}}
 void crop(const vector<u16>&p,int x,int y,int dw,int dh,int cx,int cy,int cw,int ch){
  fixed_layout_blit_utils::BlitRgb565SurfaceScaledCrop(pixels(),w,w,h,x,y,dw,dh,p.data(),p.size(),pw,ph,cx,cy,cw,ch,true);
  check();
 }
 void fit(const vector<u16>&p){
  auto g=pdf_view_utils::ComputePreviewLayout(pw,ph,w,h);
  crop(p,g.x,g.y,g.width,g.height,0,0,pw,ph);
 }
 void preview(const vector<u16>&p,int tw,int th){
  const int pad=fixed_layout_preview::kPadding;
  const auto g=pdf_view_utils::ComputePreviewLayoutInBounds(pw,ph,pad,pad,w-2*pad,h-2*pad);
  crop(p,g.x,g.y,g.width,g.height,0,0,pw,ph);
  auto v=pdf_view_utils::ComputeViewportRect(pw,ph,1.0f,tw,th,.5f,.5f);
  auto outline=[&](int x,int y,int rw,int rh,u16 color){
   assert(x>=0&&y>=0&&x+rw<w&&y+rh<h);
   for(int i=x;i<=x+rw;i++){pixels()[y*w+i]=color;pixels()[(y+rh)*w+i]=color;}
   for(int j=y;j<=y+rh;j++){pixels()[j*w+x]=color;pixels()[j*w+x+rw]=color;}
  };
  outline(g.x,g.y,g.width,g.height,fixed_layout_preview::kFrame);
  outline(g.x+int(v.left*g.width+.5f),g.y+int(v.top*g.height+.5f),
          std::max(1,int(v.width*g.width+.5f)),std::max(1,int(v.height*g.height+.5f)),
          fixed_layout_preview::kViewportAccent);
  check();
 }
 void save(const string&p){check();std::ofstream f(p,std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
  for(int i=0;i<w*h;i++){auto v=pixels()[i];f.put(((v>>11)&31)*255/31);f.put(((v>>5)&63)*255/63);f.put((v&31)*255/31);}assert(f.good());}
};
vector<u16> read(const string&p){vector<u16> v(pw*ph);std::ifstream f(p,std::ios::binary);f.read((char*)v.data(),v.size()*2);assert(f.gcount()==(long)v.size()*2);return v;}
int main(int argc,char**argv){
 assert(argc==3);string in=argv[1],out=argv[2];auto p=read(in+"/01.rgb565"),q=read(in+"/02.rgb565");
 // Normal/Horizontal use the same contain geometry and software blitter
 // called by BlitCbzViewport; Book View uses these for distinct pages.
 Surface normal(240,400),normalBottom(240,320),landscape(400,240),landscapeBottom(320,240),bookTop(240,400),bookBottom(240,320),dualTop(400,240),dualBottom(320,240);
 normal.fit(p);landscape.fit(q);normalBottom.preview(p,240,400);landscapeBottom.preview(q,400,240);
 auto pair=book_view_utils::ResolvePair(0,2);assert(pair.first==0&&pair.second==1&&pair.has_second);
 bookTop.fit(p);bookBottom.fit(q);assert(bookTop.data==normal.data);
 // Actual dual geometry and source-crop rounding used by DrawCbzDualScreen.
 auto geom=dual_screen_utils::ComputeGeometry(400,240,320,240);
 dual_screen_utils::Slice slices[2];assert(dual_screen_utils::ComputeSlices(geom,pw,ph,1.0f,.5f,.5f,slices));
 assert(slices[0].visible&&slices[1].visible);
 assert(slices[0].page_top+slices[0].page_height>slices[1].page_top);
 Surface* targets[]={&dualTop,&dualBottom};
 for(int i=0;i<2;i++){
  auto s=slices[i];int cx=std::max(0,std::min(pw-1,(int)std::floor(s.page_left*pw+0.5f)));
  int cy=std::max(0,std::min(ph-1,(int)std::floor(s.page_top*ph+0.5f)));
  int cw=std::max(1,std::min(pw-cx,(int)std::floor(s.page_width*pw+0.5f)));
  int ch=std::max(1,std::min(ph-cy,(int)std::floor(s.page_height*ph+0.5f)));
  targets[i]->crop(q,s.x,s.y,s.w,s.h,cx,cy,cw,ch);
 }
 normal.save(out+"/normal.ppm");normalBottom.save(out+"/normal_bottom.ppm");landscape.save(out+"/horizontal.ppm");landscapeBottom.save(out+"/horizontal_bottom.ppm");
 bookTop.save(out+"/book_top.ppm");bookBottom.save(out+"/book_bottom.ppm");
 dualTop.save(out+"/dual_top.ppm");dualBottom.save(out+"/dual_bottom.ppm");
 puts("PASS native reader geometry/scaler captures: 4 modes, 2 distinct pages in Book View, overlapping dual slices, guarded surfaces");
}
