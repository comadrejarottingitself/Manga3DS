#include "manga_work_preferences.h"
#include <cassert>
#include <iostream>
using namespace m3::workprefs;
int main(){const string a="https://mangakatana.com/manga/fixture.1",b="https://mangapill.com/manga/1/fixture";Store x,y,z;assert(Stage(x,{a,b},Field::Mode,2,a,y));assert(Get(y,{a,b},Field::Mode).value==2);assert(Stage(y,{b,a},Field::Mode,-1,b,z));assert(Get(z,{a,b},Field::Mode).value==-1);assert(Parse(Serialize(z),x));assert(x.seq==2);assert(!Parse("M3WORK\t2\ninvalid\n",x));assert(x.seq==2);assert(!Stage(x,{a},Field::Direction,9,a,y));assert(Stage(x,{a},Field::Zoom,6,a,y));assert(Get(y,{b,a},Field::Mode).value==-1);std::cout<<"PASS strict work preference, independent fields, alias reset and malformed preservation\n";}
