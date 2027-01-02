#include "shared/path_constants.h"
#include <cassert>
#include <iostream>
int main(int argc,char**argv){assert(argc==2);assert(paths::GetSdmcBase()==argv[1]);std::cout<<paths::GetSdmcBase()<<" PASS\n";}
