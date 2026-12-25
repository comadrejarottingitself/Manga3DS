#include "manga_parse.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace m3;
string rd(string n){ifstream f("tests/r07/fixtures/"+n);assert(f);return string(istreambuf_iterator<char>(f),{});}
int main(){
 auto l=links(rd("lc_search.html"),L);assert(l.size()==10);
 auto ch=links(rd("lc_berserk.html"),L,l.front());assert(ch.size()>300);assert(atof(num(ch.front()).c_str())<atof(num(ch.back()).c_str()));
 assert(pages(rd("lc_ch1.html"),L).size()==36);
 auto i=links(rd("in_search2.html"),I);assert(i.size()==1);
 auto ic=inmangaChapters(rd("in_chapters.json"),i.front());std::cout<<"InManga chapters="<<ic.size()<<"\n";assert(ic.size()>300);assert(num(ic.front())=="1" || num(ic.front())=="0");
 auto p=inmangaPageUrls(rd("in_controls.html"),rd("in_ch1.html"),"");assert(p.size()==92);assert(starts(p.front(),"https://cdn1.intomanga.com/i/m/"));
 assert(inmangaPageUrls("<option value='1234567890123456'>",rd("in_ch1.html"),"").empty());
 assert(!chapterOf(L+"/leer/nciqcwcvc2/berserk/foo/1/",l.front()));
 assert(providerOf("https://cdn1.intomanga.com/i/m/x")=='I');
 assert(base("https://cdn1.intomanga.com/i/m/x")==I);
 assert(links("<html><body>sin enlaces</body></html>",I,l.front()).empty());

{
 string s="a\\\"b\\\"c";sub(s,"\\\"","\"");assert(s=="a\"b\"c");
 string t="x/y/x/y";sub(t,"x/y","z");assert(t=="z/z");
}
 cout<<"PASS Spanish fixtures: "<<ch.size()<<" LeerCapitulo chapters, 36 pages, 92 InManga pages\n";
}
