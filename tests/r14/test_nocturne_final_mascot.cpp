#include "visual/nocturne_polish_art.h"
#include <cassert>
#include <vector>
#include <fstream>
#include <iostream>
#include <string>
using namespace nocturne_polish_art;
struct Sink{int size;std::vector<uint32_t> v;std::vector<bool> seen; Sink(int n):size(n),v(n*n,0),seen(n*n,false){} void pixel(int x,int y,int c,int a){assert(x>=0&&y>=0&&x<size&&y<size&&a>0&&a<=255);int i=y*size+x;assert(!seen[i]);seen[i]=true;v[i]=(uint32_t(a)<<24)|uint32_t(c);}};
static void check(Pose p,int dim,int opacity,const std::string& path){Sink s(dim);if(dim==136)Draw(s,p,0,0,opacity);else DrawSmall(s,p,0,0,dim);std::ifstream f(path,std::ios::binary);assert(f.good());for(int i=0;i<dim*dim;i++){unsigned char q[2];f.read((char*)q,2);assert(f.gcount()==2);unsigned v=q[0]|(unsigned(q[1])<<8);unsigned a=((v>>12)&15u)*17u*unsigned(opacity)/255u;const unsigned c=((((v>>8)&15u)*17u)<<16)|((((v>>4)&15u)*17u)<<8)|((v&15u)*17u);assert(s.v[i]==(a?((a<<24)|c):0u));}assert(f.peek()==EOF);}
int main(int argc,char**argv){assert(argc==2);const char*names[]={"original","reading","welcome","talk","smile","surprise","think","left","right","celebrate","sad","sleep","page","blink","carry"};static_assert(sizeof(names)/sizeof(names[0])==unsigned(Pose::Count),"pose count");unsigned tests=0;for(unsigned i=0;i<unsigned(Pose::Count);i++)for(int a:{255,123,1,0}){check(Pose(i),136,a,std::string(argv[1])+"/"+names[i]+"-136.raw");tests++;}for(int size:{40,80})for(Pose p:{Pose::Original,Pose::Reading,Pose::Blink}){check(p,size,255,std::string(argv[1])+"/"+names[unsigned(p)]+"-"+std::to_string(size)+".raw");tests++;}std::cout<<"PASS "<<tests<<" exact packed sprite variants, alpha/crossfade and guarded coordinates\n";}
