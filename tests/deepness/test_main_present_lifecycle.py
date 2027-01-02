from pathlib import Path
import tempfile,subprocess,sys
root=Path(sys.argv[1]).resolve();s=(root/'source/app/app.cpp').read_text();i=s.index('bool App::PresentIfDirty()');j=s.index('// NOTE:',i);code=s[i:j]
prefix=r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <initializer_list>
enum class Stage{None,Initial,Dirty,Blit,Needs,WillDraw,Flush,Present};
static Stage stage;
static bool systemClose,hookClose,susp,active,gpu,blit,needs,gpuSuccess;
static bool closeHook,closeSuspend;
static int after,blits,flushes,presents,swaps,marks;
static bool stopped(){return systemClose||hookClose||susp||!active;}
static void work(){if(stopped())++after;}
static void fire(Stage s){if(stage==s){if(closeSuspend){susp=true;active=false;}else if(closeHook)hookClose=true;else systemClose=true;}}
static bool aptShouldClose(){return systemClose;}
static bool aptIsActive(){return active;}
static void gfxFlushBuffers(){work();++flushes;fire(Stage::Flush);}
static void gfxSwapBuffers(){work();++swaps;}
struct Text{
 bool HasDirtyScreens(){work();fire(Stage::Dirty);return true;}
 bool BlitToFramebuffer(){work();++blits;fire(Stage::Blit);return blit;}
 void MarkAllScreensDirty(){++marks;}
};
namespace fixed_perf{bool NeedsPresentationTiming(){return false;}uint64_t Now(){return 0;}template<class...T>void ViewStage(T...){}void Presented(){}}
namespace fixed_layout_gpu{
 bool NeedsPresent(Text*){work();fire(Stage::Needs);return needs;}
 bool WillDraw(Text*){work();fire(Stage::WillDraw);return gpu;}
 bool Present(Text*){work();++presents;fire(Stage::Present);return gpuSuccess;}
}
#define PERF_TURN_SCOPE(...)
enum class AppMode{Browser,Book,Quit};
struct App{
 struct{bool IsSuspended()const{return susp;}bool IsExitRequested()const{return hookClose;}}lifecycle_state_;
 struct{AppMode mode=AppMode::Book;}nav_;
 std::unique_ptr<Text>ts{new Text};
 bool PresentIfDirty();
};
'''
test=r'''
int main(){
 bool failed=false;
 for(bool isHook:{false,true})for(bool suspend:{false,true})for(Stage event:{Stage::Initial,Stage::Dirty,Stage::Blit,Stage::Needs,Stage::WillDraw,Stage::Flush,Stage::Present}){
  stage=event;closeHook=isHook;closeSuspend=suspend;systemClose=hookClose=susp=false;active=true;gpu=false;blit=event!=Stage::Needs;needs=true;gpuSuccess=true;
  after=blits=flushes=presents=swaps=marks=0;
  if(stage==Stage::Initial)fire(Stage::Initial);
  App a;bool r=a.PresentIfDirty();
  bool ok=!r&&after==0&&swaps==0&&(!suspend||event==Stage::Initial||marks==1);
  printf("event=%d hook=%d suspend=%d result=%d post_work=%d swaps=%d marks=%d %s\n",(int)event,isHook,suspend,r,after,swaps,marks,ok?"PASS":"FAIL");
  failed|=!ok;
 }
 for(bool mode:{false,true})for(bool success:{false,true}){
  stage=Stage::None;systemClose=hookClose=susp=false;active=true;gpu=mode;blit=true;needs=true;gpuSuccess=success;after=blits=flushes=presents=swaps=marks=0;
  App a;bool r=a.PresentIfDirty();bool ok=r&&after==0&&blits==1&&presents==1&&swaps==1&&flushes==(!gpu||!success?1:0);
  printf("normal gpu=%d gpu_success=%d flushes=%d swaps=%d %s\n",gpu,success,flushes,swaps,ok?"PASS":"FAIL");failed|=!ok;
 }
 return failed;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(prefix+code+test)
 subprocess.run(['g++','-std=c++11','-g','-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie',str(p/'t.cpp'),'-o',str(p/'t')],check=True)
 sys.exit(subprocess.run([str(p/'t')]).returncode)
