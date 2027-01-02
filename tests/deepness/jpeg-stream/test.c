#include "mupdf/fitz.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
int main(int argc,char**argv){
 fz_context*ctx=fz_new_context(NULL,NULL,4*1024*1024);
 if(!ctx)return 2;
 const size_t chunks[]={1,3,7,256,1023,4096,4097,65536};
 int ok=1;
 for(int k=1;k<argc;k++){
  FILE*f=fopen(argv[k],"rb");if(!f)return 3;fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);unsigned char*b=malloc(n);if(!b||fread(b,1,n,f)!=n)return 4;fclose(f);
  for(unsigned int trunc=0;trunc<2;trunc++)for(int l=0;l<=2;l++)for(unsigned c=0;c<sizeof(chunks)/sizeof(*chunks);c++){
   fz_stream *mem=NULL,*dct=NULL;unsigned char* buf=malloc(chunks[c]);if(!buf)return 5;uint64_t h=14695981039346656037ull;size_t total=0;int error=0;fz_var(mem);fz_var(dct);fz_var(h);fz_var(total);fz_var(error);
   fz_try(ctx){
    mem=fz_open_memory(ctx,b,trunc?n/2:n);
    dct=fz_open_dctd(ctx,mem,-1,1,l,NULL);
    size_t r;while((r=fz_read(ctx,dct,buf,chunks[c]))){for(size_t i=0;i<r;i++){h^=buf[i];h*=1099511628211ull;}total+=r; if(total>16000000){ok=0;break;}}
   }
   fz_always(ctx){fz_drop_stream(ctx,dct);fz_drop_stream(ctx,mem);}
   fz_catch(ctx){error=fz_caught(ctx);}
   fprintf(stdout,"%s %u %d %zu %d %zu %016llx\n",strrchr(argv[k],'/')+1,trunc,l,chunks[c],error,total,(unsigned long long)h);
   free(buf);
  }
  free(b);
 }
 fz_drop_context(ctx);return !ok;
}
