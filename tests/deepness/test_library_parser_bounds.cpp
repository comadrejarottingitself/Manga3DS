#include "manga_unified.h"
#include <cassert>
#include <cstdio>
using namespace m3;using namespace m3::uid;using namespace std;
int main(){Library lib;vector<string> skipped;const string h="M3LIB\t2\n";const string w="W\tw\ten\tTitle\\twith\\nnewline\\\\slash\tname\tmain\n";const string r="R\tw\tK\thttps://mangakatana.com/manga/fixture.123\tfixture\tName\tcover\tignored\n";
 assert(ParseLibrary(h+w+r,lib,&skipped)&&skipped.empty()&&lib.works.size()==1&&lib.works.begin()->second.canonicalTitle=="Title\twith\nnewline\\slash"&&lib.works.begin()->second.refs.front().cover=="cover");
 assert(!ParseLibrary(h+w+string(512*1024,'\t')+"\n",lib,&skipped)&&lib.works.empty()&&skipped.empty());
 string many=h;for(int i=0;i<10000;++i)many+="W\tw"+to_string(i)+"\ten\tTitle\tkey\tmain\n";assert(ParseLibrary(many,lib,&skipped)&&lib.works.size()==10000&&skipped.empty());
 string invalid=h+w;for(int i=0;i<1024;++i)invalid+="Z\tunknown\n";assert(ParseLibrary(invalid,lib,&skipped)&&lib.works.size()==1&&skipped.size()==1024);assert(!ParseLibrary(invalid+"Z\tunknown\n",lib,&skipped)&&lib.works.empty()&&skipped.empty());
 puts("PASS library 10000 valid works retained; escapes and extras; malformed oversized or excessive rows fail whole safely");}
