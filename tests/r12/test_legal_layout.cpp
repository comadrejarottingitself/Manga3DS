#include "visual/nocturne_legal_layout.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <sstream>
using namespace nocturne_legal;
int main(int argc,char**argv){
 auto advance=[](const std::string&,size_t,size_t){return 6;};
 auto v=wrap("a b c\n\nlongwordwithoutspaces\nРусский язык",18,advance);
 assert(v.size()>6);assert(v[0]=="a ");assert(v[1]=="b c");assert(v[2].empty());
 bool cyr=false;for(auto &l:v){for(size_t p=0;p<l.size();){assert((static_cast<unsigned char>(l[p])&0xc0)!=0x80);auto n=next(l,p);if(n-p>1)cyr=true;p=n;}}
 assert(cyr);assert(pageCount(1)==1&&pageCount(PageLines)==1&&pageCount(PageLines+1)==2);
 assert(stepPage(0,-1,2)==0&&stepPage(0,1,2)==1&&stepPage(1,1,2)==1);
 for(int a=1;a<argc;++a){std::ifstream f(argv[a]);assert(f);std::stringstream ss;ss<<f.rdbuf();std::string txt=ss.str();auto doc=wrap(txt,300,advance);assert(doc.size()>0);for(auto &l:doc){int width=0;for(size_t p=0;p<l.size();p=next(l,p)){width+=6;}assert(width<=300);}
 // Wrapping adds visual line boundaries only; filtering CR/LF alone preserves all content bytes.
 std::string reconstructed;for(auto &l:doc)reconstructed+=l;
 std::string expected;for(auto ch:txt)if(ch!='\n'&&ch!='\r')expected+=ch;
 assert(reconstructed==expected);std::cout<<argv[a]<<": "<<doc.size()<<" lines / "<<pageCount(doc.size())<<" pages\n";}
 std::puts("PASS: full license text preserved under wrap, UTF-8 bounds, page clamp");
}
