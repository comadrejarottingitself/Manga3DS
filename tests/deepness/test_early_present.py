from pathlib import Path
import tempfile,subprocess,sys
root=Path(sys.argv[1]).resolve();s=(root/'source/main.cpp').read_text();i=s.index('static void PresentCurrentFrameToBothBuffers(');j=s.index('//! \\param vblanks',i)
code=s[i:j]
prefix=r'''
#include <cassert>
#include <cstdio>
static bool closed=false,g_early_apt_exiting=false;static int waits=0,swaps=0,after=0,closeAt=0;
static bool aptShouldClose(){return closed;}static bool aptMainLoop(){return !closed;}
struct Text{void BlitToFramebuffer(){if(closed)++after;}};
static void gfxFlushBuffers(){if(closed)++after;}static void gfxSwapBuffers(){if(closed)++after;++swaps;}
static void gspWaitForVBlank(){if(closed)++after;if(++waits==closeAt)closed=true;}
'''
test=r'''
int main(){
 Text t;closed=true;PresentCurrentFrameToBothBuffers(&t);int initially=after;
 closed=false;after=waits=swaps=0;closeAt=1;PresentCurrentFrameToBothBuffers(&t);int interrupted=after,interruptedSwaps=swaps;
 closed=false;after=waits=swaps=0;closeAt=0;PresentCurrentFrameToBothBuffers(&t);
 printf("initial_closed=%d mid_close=%d mid_swaps=%d normal_swaps=%d normal_waits=%d\n",initially,interrupted,interruptedSwaps,swaps,waits);
 return !(initially==0&&interrupted==0&&interruptedSwaps==1&&swaps==2&&waits==2);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(prefix+code+test);subprocess.run(['g++','-std=c++11',str(p/'t.cpp'),'-o',str(p/'t')],check=True);sys.exit(subprocess.run([str(p/'t')]).returncode)
