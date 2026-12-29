#include "manga_updater.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <vector>
#include <iterator>
#include <sys/stat.h>
#include <dirent.h>
#include <openssl/sha.h>
using namespace manga_updater;using namespace std;
const string repo="https://api.github.com/repos/comadrejarottingitself/Manga3DS/releases",web="https://github.com/comadrejarottingitself/Manga3DS/releases",tag="v0.2.2",ciaName="Manga3DS-0.2.2.cia",hblName="Manga3DS-0.2.2.3dsx";
string assetUrl(string name,string t=tag){return web+"/download/"+t+"/"+name;}
string digest(const string&s){unsigned char d[32];SHA256((const unsigned char*)s.data(),s.size(),d);char b[3];string out;for(unsigned char x:d){snprintf(b,sizeof b,"%02x",x);out+=b;}return out;}
void le(string&s,size_t pos,uint64_t v,int n){for(int i=0;i<n;++i)s[pos+i]=(char)(v>>(i*8));}
void be(string&s,size_t pos,uint64_t v,int n){for(int i=0;i<n;++i)s[pos+i]=(char)(v>>((n-1-i)*8));}
uint64_t align64(uint64_t n){return (n+63)&~63ull;}
string ciaFixture(uint64_t id=0x000400000F4A7300ull){uint64_t start=align64(align64(align64(0x2020)+64)+64),tmd=0xc00,base=start+0x140,body=align64(start+tmd),size=0x400;string s(body+size,'\0');le(s,0,0x2020,4);le(s,8,64,4);le(s,12,64,4);le(s,16,tmd,4);le(s,24,size,8);be(s,start,0x10004,4);be(s,base+76,id,8);be(s,base+0x9c,61,2);be(s,base+0x9e,1,2);be(s,base+0x9c4+8,size,8);s.replace(body+0x100,4,"NCCH");le(s,body+0x118,id,8);return s;}
string hblFixture(){string s(128,'\0');s.replace(0,4,"3DSX");le(s,4,32,2);le(s,6,8,2);le(s,16,24,4);le(s,20,16,4);le(s,24,16,4);le(s,28,8,4);return s;}
string asset(string name,uint64_t size,string sha,string t=tag,int id=8){return "{\"id\":"+to_string(id)+",\"name\":\""+name+"\",\"state\":\"uploaded\",\"size\":"+to_string(size)+",\"url\":\""+repo+"/assets/"+to_string(id)+"\",\"browser_download_url\":\""+assetUrl(name,t)+"\",\"digest\":"+(sha.empty()?"null":"\"sha256:"+sha+"\"")+"}";}
string release(string assets,string t=tag){return "{\"id\":42,\"url\":\""+repo+"/42\",\"assets_url\":\""+repo+"/42/assets\",\"html_url\":\""+web+"/tag/"+t+"\",\"tag_name\":\""+t+"\",\"draft\":false,\"prerelease\":false,\"published_at\":\"2030-01-01T00:00:00Z\",\"body\":\"synthetic \\u03a9\",\"assets\":["+assets+"]}";}
string replaceOne(string s,string a,string b){size_t p=s.find(a);assert(p!=string::npos);s.replace(p,a.size(),b);return s;}
struct Fixture:Transport{map<string,string> bodies;vector<string> calls;Result Get(const string&url,Request kind,uint64_t cap,const Sink&sink,const Progress&p)override{calls.push_back(url);if(kind==Request::Metadata)assert(url==LatestUrl&&cap==MaxMetadata);else assert(url.find(web+"/download/")==0);auto it=bodies.find(url);if(it==bodies.end())return Result::Network;uint64_t done=0;for(size_t i=0;i<it->second.size();i+=1024){if(p&&p(done,cap))return Result::Cancelled;size_t n=min<size_t>(1024,it->second.size()-i);if(!sink((const unsigned char*)it->second.data()+i,n))return Result::Network;done+=n;}return Result::Ok;}};
int files(const string&dir){DIR*d=opendir(dir.c_str());if(!d)return 0;int n=0;while(auto*e=readdir(d))if(strcmp(e->d_name,".")&&strcmp(e->d_name,".."))++n;closedir(d);return n;}
string read(const string&p){ifstream in(p,ios::binary);return string((istreambuf_iterator<char>(in)),{});}
int main(int argc,char**argv){assert(argc==2||argc==4);const string root=argv[1],cia=ciaFixture(),hbl=hblFixture();assert(digest("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");Fixture f;Release r;string out;
 const string both=asset(ciaName,cia.size(),digest(cia))+","+asset(hblName,hbl.size(),digest(hbl),tag,9);const string good=release(both);auto check=[&](const string&json,Result expect,string current="0.2.1"){f.bodies[LatestUrl]=json;assert(Check(f,current,r)==expect);};
 check(good,Result::Ok);assert(r.version=="0.2.2"&&r.cia.Valid()&&r.hbl.Valid());check(good,Result::NoUpdate,"0.2.2");check(good,Result::NoUpdate,"0.10.0");check(good,Result::Invalid,"0.2.1-beta");check(release("","v0.2.2-beta"),Result::Invalid);check(release("","v00.2.2"),Result::Invalid);check(release("","v18446744073709551616.2.2"),Result::Invalid);check(release(asset("Manga3DS-0.10.0.cia",cia.size(),digest(cia),"v0.10.0"),"v0.10.0"),Result::Ok,"0.2.99");
 for(const string &x:{replaceOne(good,"\"draft\":false","\"draft\":true"),replaceOne(good,"\"prerelease\":false","\"prerelease\":true"),replaceOne(good,"comadrejarottingitself/Manga3DS","other/Manga3DS"),replaceOne(good,"\"draft\":false","\"draft\":false,\"draft\":false"),good+" garbage",good.substr(0,good.size()-1),replaceOne(good,"\\u03a9","\\ud800"),replaceOne(good,"/download/v0.2.2/","/download/v0.2.3/"),replaceOne(good,"\"state\":\"uploaded\"","\"state\":\"new\""),replaceOne(good,"sha256:","sha1:"),release(asset(ciaName,MaxAsset+1,digest(cia))),release(asset(ciaName,cia.size(),digest(cia))+","+asset(ciaName,cia.size(),digest(cia))),release(asset("Manga3DS-private.cia",cia.size(),digest(cia))),release(asset(ciaName,cia.size(),"")),string(MaxMetadata+1,'x')})check(x,Result::Invalid);
 assert(AllowedRedirect("https://release-assets.githubusercontent.com/path?token=x"));assert(AllowedRedirect("https://objects.githubusercontent.com/path"));for(auto u:{"http://release-assets.githubusercontent.com/a","https://release-assets.githubusercontent.com.evil/a","https://release-assets.githubusercontent.com@evil/a","https://release-assets.githubusercontent.com:443/a","https://release-assets.githubusercontent.com/a#fragment","https://release-assets.githubusercontent.com\\@evil/a","https://github.com/other/repo"})assert(!AllowedRedirect(u));
 CurlTransport real;assert(real.Get("https://example.invalid/a",Request::Metadata,1024,[](const unsigned char*,size_t){return true;},Progress())==Result::Invalid); // fails before any network call
 assert(real.Get(web+"/download/v0.2.2/../arbitrary",Request::Asset,1024,[](const unsigned char*,size_t){return true;},Progress())==Result::Invalid);
 check(good,Result::Ok);f.bodies[assetUrl(ciaName)]=cia;f.bodies[assetUrl(hblName)]=hbl;const string ciadir=root+"/cia",hbldir=root+"/hbl";
 assert(Stage(f,r,"0.2.1",Kind::Cia,ciadir,out)==Result::Ok&&out==ciadir+"/"+ciaName&&read(out)==cia&&files(ciadir)==1);string first=out;assert(Stage(f,r,"0.2.1",Kind::Cia,ciadir,out)==Result::Exists&&out.empty()&&read(first)==cia&&files(ciadir)==1);
 assert(Stage(f,r,"0.2.1",Kind::Hbl,hbldir,out)==Result::Ok&&read(out)==hbl&&files(hbldir)==1);assert(Stage(f,r,"0.2.2",Kind::Hbl,root+"/old",out)==Result::Invalid&&files(root+"/old")==0);
 const string badDir=root+"/bad";f.bodies[assetUrl(ciaName)]=cia;f.bodies[assetUrl(ciaName)][50]^=1;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);f.bodies[assetUrl(ciaName)]=cia.substr(0,cia.size()-1);assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);f.bodies[assetUrl(ciaName)]=cia+"extra";assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);f.bodies[assetUrl(ciaName)]=cia;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out,[](uint64_t n,uint64_t){return n>2000;})==Result::Cancelled&&files(badDir)==0);
 int calls=0;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out,[&](uint64_t,uint64_t){return ++calls>25;})!=Result::Ok&&files(badDir)==0);
 // Authentic digest of a structurally wrong artifact still cannot stage.
 const string wrong=ciaFixture(0x0004000000000000ull);check(release(asset(ciaName,wrong.size(),digest(wrong))),Result::Ok);f.bodies[assetUrl(ciaName)]=wrong;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);
 string corrupt=cia;corrupt[16]=0xff;check(release(asset(ciaName,corrupt.size(),digest(corrupt))),Result::Ok);f.bodies[assetUrl(ciaName)]=corrupt;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);
 check(release(asset(hblName,cia.size(),digest(cia))),Result::Ok);f.bodies[assetUrl(hblName)]=cia;assert(Stage(f,r,"0.2.1",Kind::Hbl,badDir,out)==Result::Invalid&&files(badDir)==0);
 // published checksum fallback, exact named line and size, optional API digest
 const string sums=digest(cia)+"  "+ciaName+"\n";const string noDigest=asset(ciaName,cia.size(),"");check(release(noDigest+","+asset("SHA256SUMS",sums.size(),digest(sums),tag,9)),Result::Ok);f.bodies[assetUrl(ciaName)]=cia;f.bodies[assetUrl("SHA256SUMS")]=sums;assert(Stage(f,r,"0.2.1",Kind::Cia,root+"/sums",out)==Result::Ok&&read(out)==cia);
 for(auto x:{sums+sums,digest(cia)+"  another.cia\n",string("invalid\n")}){check(release(noDigest+","+asset("SHA256SUMS",x.size(),"",tag,9)),Result::Ok);f.bodies[assetUrl("SHA256SUMS")]=x;assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);}
 check(good,Result::Ok);r.cia.url="https://example.invalid/evil";assert(Stage(f,r,"0.2.1",Kind::Cia,badDir,out)==Result::Invalid&&files(badDir)==0);
 if(argc==4){struct stat x,y;assert(stat(argv[2],&x)==0&&stat(argv[3],&y)==0);assert(ValidateArtifact(argv[2],Kind::Cia,x.st_size)&&ValidateArtifact(argv[3],Kind::Hbl,y.st_size));puts("PASS exact locally built R24P CIA and 3DSX structurally validated");}
 puts("PASS strict semver/repo/release/assets/host, digest fallback, exact sizes, wrong title/type, overflow/hash/cancel cleanup, no overwrite and atomic staged bytes");
}
