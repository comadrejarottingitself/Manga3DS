#include "manga_collections.h"
#include <cassert>
#include <iostream>
using namespace m3::collections;
int main(){Store a,b;unsigned id2,id1;assert(Create(a,"Favorites 2",id1));assert(Create(a,"Drames",id2));assert(!Create(a,"Drames",id2));const string r="https://mangakatana.com/manga/fixture.1";assert(Toggle(a,id1,r));assert(Toggle(a,id2,r));assert(Parse(Serialize(a),b));assert(Count(b)==2);assert(Remove(b,id1));assert(Count(b)==1);assert(!Parse("M3COLL\t1\nL\t0\tinvalid\n",b));assert(Count(b)==1);assert(!Toggle(b,id2,"invalid"));assert(Rename(b,id2,"Manga"));assert(Toggle(b,id2,r));assert(Count(b)==0);std::cout<<"PASS independent collections, member toggle, bounded parse and malformed retention\n";}
