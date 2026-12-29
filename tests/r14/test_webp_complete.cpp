#include "manga_image_probe.h"
#include <cassert>
#include <vector>
#include <cstring>
#include <iostream>
using namespace m3;
using Bytes=std::vector<unsigned char>;
static void u32(Bytes&b,unsigned v){for(int i=0;i<4;i++)b.push_back((v>>(8*i))&255);}
static void chunk(Bytes&b,const char*tag,unsigned len,const Bytes&data){b.insert(b.end(),tag,tag+4);u32(b,len);b.insert(b.end(),data.begin(),data.end());}
static Bytes riff(Bytes payload){Bytes f={'R','I','F','F'};u32(f,payload.size()+4);f.insert(f.end(),{'W','E','B','P'});f.insert(f.end(),payload.begin(),payload.end());return f;}
static bool valid(const Bytes& b){return imageCompleteBytes(b.data(),b.size());}
int main(){
 Bytes lossless;chunk(lossless,"VP8L",5,{0x2f,0,0,0,0,0});
 assert(valid(riff(lossless)));
 Bytes bad;chunk(bad,"VP8L",30,{0x2f,0,0,0,0,0});
 assert(!valid(riff(bad)));
 Bytes meta;chunk(meta,"VP8X",10,Bytes(10,0));
 assert(!valid(riff(meta)));
 meta.insert(meta.end(),lossless.begin(),lossless.end());
 assert(valid(riff(meta)));
 auto shortPad=lossless;shortPad.pop_back();assert(!valid(riff(shortPad)));
 auto trailing=riff(lossless);trailing.push_back(1);assert(valid(trailing)); // retain old tolerated trailing file bytes
 auto outside=riff({});outside.insert(outside.end(),lossless.begin(),lossless.end());assert(!valid(outside));
 auto huge=riff(lossless);huge[4]=252;huge[5]=255;huge[6]=255;huge[7]=255;assert(!valid(huge));
 std::cout<<"8 WebP RIFF fixtures passed\n";
}
