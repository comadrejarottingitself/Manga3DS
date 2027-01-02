#include "shared/browser_exit_policy.h"
#include <cassert>
#include <iostream>
int main(){using namespace browser_exit_policy;assert(!ShouldExit(true,false,false));assert(ShouldExit(true,true,false));assert(ShouldExit(true,false,true));assert(!ShouldExit(false,false,false));std::cout<<"PASS empty selection does not exit, explicit quit/APT close does\n";}
