#include "shared/path_constants.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include "bootdirs-under-test.inc"
int main(int argc,char**argv){
 assert(argc==2);
 std::string mode=argv[1], root;
 if(mode=="config"){
  mkdir("sdmc:/config",0777);mkdir(paths::kConfigSdmcBase,0777);
  mkdir("sdmc:/config/manga3ds/book",0777); root=paths::kConfigSdmcBase;
 }else if(mode=="legacy"){
  mkdir("sdmc:/3ds",0777);mkdir(paths::kLegacySdmcBase,0777);
  mkdir("sdmc:/3ds/manga3ds/resources",0777); root=paths::kLegacySdmcBase;
 }else{root=paths::kLegacySdmcBase;}
 const std::string file=root+"/history";
 if(mode!="fresh"){FILE*f=fopen(file.c_str(),"wb");assert(f);fputs("keep\n",f);fclose(f);}
 InitializeSdDirectories();
 assert(paths::GetSdmcBase()==root);
 for(const char *n:{"","/book","/font","/resources","/cache","/cache/covers"})
  assert(paths::PathExists((root+n).c_str(),true));
 if(mode=="config")assert(!paths::PathExists(paths::kLegacySdmcBase,true));
 if(mode=="legacy")assert(!paths::PathExists(paths::kConfigSdmcBase,true));
 if(mode!="fresh"){char text[20]={0};FILE*f=fopen(file.c_str(),"rb");assert(f);assert(fgets(text,sizeof text,f));assert(!strcmp(text,"keep\n"));fclose(f);}
 // The real boot writes libraryV2 to this directory. It must now be writable.
 FILE*f=fopen((root+"/libraryV2.new").c_str(),"wb");assert(f);fputs("fixture",f);fclose(f);
 printf("PASS: %s boot root initialized, existing history untouched\n",argv[1]);
}
