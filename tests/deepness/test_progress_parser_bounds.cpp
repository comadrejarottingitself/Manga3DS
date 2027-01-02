#include "manga_shared_progress.h"
#include <cassert>
#include <cstdio>
using namespace m3;using namespace std;
int main(){vector<prog::Record> rows;vector<string>bad;const string header="M3PROG\t1\n";
 const string row="work\thttps://mangakatana.com/manga/fixture.123/c1\tK\tOnline - fixture.cbz\t1\t8\t1000\tbookmark";
 assert(prog::Parse(header+row+"\r\n",rows,bad)&&rows.size()==1&&bad.empty()&&rows.front().page==1);
 assert(prog::Parse(header+row+"\told-extra\n",rows,bad)&&rows.size()==1&&rows.front().evidence=="bookmark");
 string many=header;for(int i=0;i<10000;++i)many+=row+"\n";assert(prog::Parse(many,rows,bad)&&rows.size()==10000&&bad.empty());
 assert(!prog::Parse(header+row+"\n"+string(512*1024,'\t')+"\n",rows,bad)&&rows.empty()&&bad.empty());
 string invalid=header;for(size_t i=0;i<prog::kMaxBadProgressRows;++i)invalid+="bad\n";assert(prog::Parse(invalid,rows,bad)&&bad.size()==prog::kMaxBadProgressRows);assert(!prog::Parse(invalid+"bad\n",rows,bad)&&rows.empty()&&bad.empty());
 for(const string &r:{string("work\thttps://example.invalid/c1\tK\tlocal.cbz\t2147483648\t8\t10\te"),string("work\thttps://example.invalid/c1\tK\tlocal.cbz\t1\t8\t18446744073709551616\te"),string("work\thttps://example.invalid/c1\tK\tlocal.cbz\t1x\t8\t10\te"),string("work\thttps://example.invalid/c1\tK\tlocal.cbz\t-1\t8\t10\te")})assert(prog::Parse(header+r+"\n",rows,bad)&&rows.empty()&&bad.size()==1);
 string suspect=row;const auto where=suspect.find("\t1000\t");assert(where!=string::npos);suspect.replace(where,6,"\t18446744073709551615\t");
 assert(prog::Parse(header+suspect+"\n",rows,bad)&&rows.size()==1&&rows[0].page==1&&rows[0].stamp==0&&bad.size()==1&&bad[0]==suspect);
 assert(prog::NextProgressStamp(ULLONG_MAX,1234)==1234);
 assert(prog::NextProgressStamp(2000,1000)==2001&&prog::NextProgressStamp(prog::kMaxProgressStamp,1)==prog::kMaxProgressStamp);
 puts("PASS valid 10000 rows kept; CRLF and legacy extras; oversized/many bad rows reject whole; invalid numeric values preserved");}
