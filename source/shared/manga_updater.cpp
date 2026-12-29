#include "manga_updater.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>
#include <curl/curl.h>
#ifdef __3DS__
#include <mbedtls/sha256.h>
#else
#include <openssl/evp.h>
#endif
namespace manga_updater {
const char*const LatestUrl="https://api.github.com/repos/comadrejarottingitself/Manga3DS/releases/latest";
namespace {
const std::string RepoApi="https://api.github.com/repos/comadrejarottingitself/Manga3DS/releases";
const std::string RepoPage="https://github.com/comadrejarottingitself/Manga3DS/releases";
bool cancelled(const Progress&p,uint64_t n=0,uint64_t total=0){return p&&p(n,total);}
bool starts(const std::string&s,const std::string&p){return s.compare(0,p.size(),p)==0;}
bool cleanUrl(const std::string&s){if(s.size()>8192||s.empty())return false;for(unsigned char c:s)if(c<33||c>126||c=='\\'||c=='#')return false;return true;}
bool digit(char c){return c>='0'&&c<='9';}
bool decimal(const std::string&s,uint64_t&v){if(s.empty()||(s.size()>1&&s[0]=='0'))return false;v=0;for(char c:s){if(!digit(c)||v>(UINT64_MAX-(unsigned)(c-'0'))/10)return false;v=v*10+(unsigned)(c-'0');}return true;}
struct Version{std::array<uint64_t,3> n{};std::string text;};
bool parseVersion(std::string s,Version&v){
 if(!s.empty()&&s[0]=='v')s.erase(0,1);if(s.empty()||s.size()>32)return false;
 size_t pos=0;for(int i=0;i<3;++i){size_t end=s.find('.',pos);if((end==std::string::npos)!=(i==2))return false;if(!decimal(s.substr(pos,end==std::string::npos?end:end-pos),v.n[i])||v.n[i]>999999)return false;pos=end+1;}v.text=s;return true;
}
bool assetUrl(const std::string&s){const std::string prefix=RepoPage+"/download/";if(!cleanUrl(s)||!starts(s,prefix))return false;const size_t slash=s.find('/',prefix.size());if(slash==std::string::npos)return false;Version v;if(!parseVersion(s.substr(prefix.size(),slash-prefix.size()),v))return false;const std::string name=s.substr(slash+1);return name=="SHA256SUMS"||name=="Manga3DS-"+v.text+".cia"||name=="Manga3DS-"+v.text+".3dsx";}
bool newer(const std::string&tag,const std::string&installed,std::string&out){Version a,b;if(!parseVersion(tag,a)||!parseVersion(installed,b)||a.n<=b.n)return false;out=a.text;return true;}
int hex(unsigned char c){return digit(c)?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
bool hexDigest(std::string s,std::string&out){if(s.size()!=64)return false;for(char&c:s){if(hex(c)<0)return false;if(c>='A'&&c<='F')c=(char)(c-'A'+'a');}out=s;return true;}
// A small bounded RFC 8259 parser, restricted to data (no execution). Strict
// types, duplicate object keys rejected, complete input, depth/node ceilings.
struct Json {
 enum Type{Null,Boolean,Number,String,Array,Object} type=Null;
 bool b=false; std::string s; std::vector<Json>a; std::map<std::string,Json>o;
 const Json* field(const char*k)const{auto i=o.find(k);return i==o.end()?nullptr:&i->second;}
};
class Parser {
 const std::string&s;size_t p=0,nodes=0;
 void ws(){while(p<s.size()&&(s[p]==' '||s[p]=='\t'||s[p]=='\r'||s[p]=='\n'))++p;}
 bool take(char c){ws();if(p==s.size()||s[p]!=c)return false;++p;return true;}
 bool literal(const char*t){size_t n=std::strlen(t);if(s.compare(p,n,t))return false;p+=n;return true;}
 static void utf8(std::string&o,uint32_t c){if(c<0x80)o+=(char)c;else if(c<0x800){o+=(char)(0xc0|(c>>6));o+=(char)(0x80|(c&63));}else if(c<0x10000){o+=(char)(0xe0|(c>>12));o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}else{o+=(char)(0xf0|(c>>18));o+=(char)(0x80|((c>>12)&63));o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}}
 bool h4(uint32_t&c){if(s.size()-p<4)return false;c=0;for(int i=0;i<4;i++){int x=hex(s[p++]);if(x<0)return false;c=(c<<4)|x;}return true;}
 bool text(std::string&o){if(!take('"'))return false;while(p<s.size()){
  unsigned char c=s[p++];if(c=='"')return true;if(c<32)return false;
  if(c=='\\'){if(p==s.size())return false;char q=s[p++];switch(q){case '"':case '\\':case '/':o+=q;break;case 'b':o+='\b';break;case 'f':o+='\f';break;case 'n':o+='\n';break;case 'r':o+='\r';break;case 't':o+='\t';break;case 'u':{uint32_t x;if(!h4(x))return false;if(x>=0xd800&&x<=0xdbff){if(s.compare(p,2,"\\u"))return false;p+=2;uint32_t y;if(!h4(y)||y<0xdc00||y>0xdfff)return false;x=0x10000+((x-0xd800)<<10)+(y-0xdc00);}else if(x>=0xdc00&&x<=0xdfff)return false;utf8(o,x);break;}default:return false;}continue;}
  if(c<0x80){o+=(char)c;continue;}int rest=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:-1;if(rest<0||s.size()-p<(size_t)rest)return false;uint32_t cp=c&((1u<<(6-rest))-1);for(int i=0;i<rest;i++){unsigned char b=s[p++];if((b&0xc0)!=0x80)return false;cp=(cp<<6)|(b&63);}if(cp<(rest==1?0x80u:rest==2?0x800u:0x10000u)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;utf8(o,cp);
 }return false;}
 bool number(std::string&o){size_t a=p;if(p<s.size()&&s[p]=='-')++p;if(p==s.size()||!digit(s[p]))return false;if(s[p++]!='0')while(p<s.size()&&digit(s[p]))++p;if(p<s.size()&&s[p]=='.'){++p;if(p==s.size()||!digit(s[p]))return false;while(p<s.size()&&digit(s[p]))++p;}if(p<s.size()&&(s[p]=='e'||s[p]=='E')){++p;if(p<s.size()&&(s[p]=='+'||s[p]=='-'))++p;if(p==s.size()||!digit(s[p]))return false;while(p<s.size()&&digit(s[p]))++p;}o=s.substr(a,p-a);return true;}
 bool val(Json&j,int depth){ws();if(p==s.size()||depth>32||++nodes>8192)return false;char c=s[p];
  if(c=='"'){j.type=Json::String;return text(j.s);}if(c=='t'||c=='f'){j.type=Json::Boolean;j.b=c=='t';return literal(c=='t'?"true":"false");}if(c=='n'){j.type=Json::Null;return literal("null");}if(c=='-'||digit(c)){j.type=Json::Number;return number(j.s);}
  if(c=='['){++p;j.type=Json::Array;if(take(']'))return true;do{Json item;if(!val(item,depth+1))return false;j.a.push_back(std::move(item));if(take(']'))return true;}while(take(','));return false;}
  if(c=='{'){++p;j.type=Json::Object;if(take('}'))return true;do{std::string k;Json item;if(!text(k)||!take(':')||!val(item,depth+1)||!j.o.emplace(k,std::move(item)).second)return false;if(take('}'))return true;}while(take(','));return false;}return false;
 }
 public:explicit Parser(const std::string&x):s(x){}bool parse(Json&j){if(s.size()>MaxMetadata||!val(j,0))return false;ws();return p==s.size();}
};
bool fieldString(const Json&j,const char*k,std::string&out){const Json*p=j.field(k);if(!p||p->type!=Json::String)return false;out=p->s;return true;}
bool fieldUInt(const Json&j,const char*k,uint64_t&out){const Json*p=j.field(k);return p&&p->type==Json::Number&&decimal(p->s,out);}
bool falseField(const Json&j,const char*k){const Json*p=j.field(k);return p&&p->type==Json::Boolean&&!p->b;}
bool matchAsset(const Asset&a,const std::string&tag,const std::string&name,uint64_t max){return a.name==name&&a.url==RepoPage+"/download/"+tag+"/"+name&&a.size>0&&a.size<=max&&assetUrl(a.url);}
bool parseAsset(const Json&j,const std::string&tag,const std::string&name,uint64_t cap,Asset&out){
 std::string api,state;uint64_t id=0;if(j.type!=Json::Object||!fieldString(j,"name",out.name)||!fieldString(j,"browser_download_url",out.url)||!fieldString(j,"url",api)||!fieldString(j,"state",state)||state!="uploaded"||!fieldUInt(j,"id",id)||!id||api!=RepoApi+"/assets/"+std::to_string(id)||!fieldUInt(j,"size",out.size)||!matchAsset(out,tag,name,cap))return false;
 const Json*d=j.field("digest");if(d&&d->type!=Json::Null){if(d->type!=Json::String||!starts(d->s,"sha256:")||!hexDigest(d->s.substr(7),out.digest))return false;}return true;
}
std::string assetName(const std::string&ver,Kind k){return "Manga3DS-"+ver+(k==Kind::Cia?".cia":".3dsx");}
Result readBounded(Transport&t,const std::string&url,Request kind,uint64_t max,std::string&out,const Progress&progress){
 out.clear();bool overflow=false;auto r=t.Get(url,kind,max,[&](const unsigned char*p,size_t n){if((uint64_t)n>max-out.size()){overflow=true;return false;}out.append(reinterpret_cast<const char*>(p),n);return true;},progress);return overflow?Result::Invalid:r;
}
class Sha256 {
 bool ok=false;
#ifdef __3DS__
 mbedtls_sha256_context ctx;
#else
 EVP_MD_CTX *ctx=nullptr;
#endif
 public:Sha256(){
#ifdef __3DS__
 mbedtls_sha256_init(&ctx);ok=mbedtls_sha256_starts_ret(&ctx,0)==0;
#else
 ctx=EVP_MD_CTX_new();ok=ctx&&EVP_DigestInit_ex(ctx,EVP_sha256(),nullptr)==1;
#endif
 }~Sha256(){
#ifdef __3DS__
 mbedtls_sha256_free(&ctx);
#else
 EVP_MD_CTX_free(ctx);
#endif
 }bool add(const unsigned char*p,size_t n){if(!ok)return false;
#ifdef __3DS__
 return ok=mbedtls_sha256_update_ret(&ctx,p,n)==0;
#else
 return ok=EVP_DigestUpdate(ctx,p,n)==1;
#endif
 }bool finish(std::string&out){unsigned char hash[32];if(!ok)return false;
#ifdef __3DS__
 if(mbedtls_sha256_finish_ret(&ctx,hash)!=0)return false;
#else
 unsigned int n=0;if(EVP_DigestFinal_ex(ctx,hash,&n)!=1||n!=32)return false;
#endif
 static const char digits[]="0123456789abcdef";out.clear();for(unsigned char x:hash){out+=digits[x>>4];out+=digits[x&15];}return true;
 }
};
bool checksum(const std::string&s,const std::string&name,std::string&out){size_t p=0;bool got=false;while(p<s.size()){
 size_t end=s.find('\n',p);if(end==std::string::npos)end=s.size();std::string line=s.substr(p,end-p);p=end+1;if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;
 if(line.size()<67||line.size()>512||line[64]!=' '||(line[65]!=' '&&line[65]!='*'))return false;std::string d;if(!hexDigest(line.substr(0,64),d))return false;const std::string fn=line.substr(66);if(fn.empty()||fn.find_first_of("/\\\r\n\t")!=std::string::npos)return false;if(fn==name){if(got)return false;got=true;out=d;}
 }return got;}
uint16_t le16(const unsigned char*p){return (uint16_t)(p[0]|(p[1]<<8));}
uint32_t le32(const unsigned char*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
uint64_t le64(const unsigned char*p){return le32(p)|((uint64_t)le32(p+4)<<32);}
uint16_t be16(const unsigned char*p){return (uint16_t)((p[0]<<8)|p[1]);}
uint32_t be32(const unsigned char*p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
uint64_t be64(const unsigned char*p){return ((uint64_t)be32(p)<<32)|be32(p+4);}
uint64_t align64(uint64_t n){return (n+63)&~63ull;}
bool readAt(FILE*f,uint64_t off,unsigned char*p,size_t n,uint64_t len){return off<=len&&n<=len-off&&off<=MaxAsset&&fseek(f,(long)off,SEEK_SET)==0&&fread(p,1,n,f)==n;}
bool cia(FILE*f,uint64_t len){unsigned char h[32];if(!readAt(f,0,h,sizeof h,len)||le32(h)!=0x2020||le16(h+4)||le16(h+6))return false;
 uint64_t cert=le32(h+8),ticket=le32(h+12),tmd=le32(h+16),meta=le32(h+20),size=le64(h+24);if(!cert||!ticket||!tmd||!size||size>len)return false;
 uint64_t start=align64(align64(align64(0x2020)+cert)+ticket);if(start>len||tmd>len-start)return false;uint64_t body=align64(start+tmd);if(body>len||size>len-body||align64(body+size)>len||meta>len-align64(body+size)||align64(body+size)+meta!=len)return false;
 unsigned char sig[4];if(!readAt(f,start,sig,4,len))return false;uint32_t sigType=be32(sig);uint64_t sigLen=sigType==0x10004?0x140:sigType==0x10003?0x240:sigType==0x10005?0x80:0;if(!sigLen||sigLen+0x9c4+48>tmd)return false;
 uint64_t base=start+sigLen;unsigned char fields[0xa0];if(!readAt(f,base,fields,sizeof fields,len)||be64(fields+76)!=0x000400000F4A7300ull||be16(fields+0x9c)==0||be16(fields+0x9e)!=1)return false;
 unsigned char record[16];if(!readAt(f,base+0x9c4,record,sizeof record,len)||be16(record+4)!=0||be64(record+8)!=size)return false;
 unsigned char ncch[32];return size>=0x200&&readAt(f,body+0x100,ncch,sizeof ncch,len)&&!std::memcmp(ncch,"NCCH",4)&&le64(ncch+0x18)==0x000400000F4A7300ull;
}
bool hbl(FILE*f,uint64_t len){unsigned char h[44];if(!readAt(f,0,h,32,len)||std::memcmp(h,"3DSX",4))return false;uint64_t head=le16(h+4),reloc=le16(h+6),code=le32(h+16),ro=le32(h+20),data=le32(h+24),bss=le32(h+28);if(head<32||head>len||reloc<8||reloc%4||le32(h+8)||le32(h+12)||!code||bss>data||head+3*reloc+code+ro+data-bss>len)return false;
 if(head>=44){if(!readAt(f,0,h,44,len))return false;uint64_t icon=le32(h+32),iconsz=le32(h+36),romfs=le32(h+40);if(icon>len||iconsz>len-icon||romfs>len)return false;}return true;
}
Result hashFile(const std::string&path,uint64_t expected,const std::string&digest,const Progress&progress){FILE*f=fopen(path.c_str(),"rb");if(!f)return Result::Disk;Sha256 sha;uint64_t total=0;unsigned char buf[16384];Result r=Result::Ok;while(true){if(cancelled(progress,total,expected)){r=Result::Cancelled;break;}size_t n=fread(buf,1,sizeof buf,f);if(n){if(n>expected-total||!sha.add(buf,n)){r=Result::Invalid;break;}total+=n;}if(n<sizeof buf){if(ferror(f))r=Result::Disk;break;}}if(fclose(f)!=0&&r==Result::Ok)r=Result::Disk;std::string actual;if(r==Result::Ok&&(total!=expected||!sha.finish(actual)||actual!=digest))r=Result::Invalid;return r;}
struct Temp{std::string path;FILE*f=nullptr;~Temp(){if(f)fclose(f);if(!path.empty())unlink(path.c_str());}};
}
bool AllowedRedirect(const std::string&s){return cleanUrl(s)&&(starts(s,"https://release-assets.githubusercontent.com/")||starts(s,"https://objects.githubusercontent.com/"));}
Result Check(Transport&t,const std::string&installed,Release&out,const Progress&progress){
 out=Release();std::string raw;Result r=readBounded(t,LatestUrl,Request::Metadata,MaxMetadata,raw,progress);if(r!=Result::Ok)return r;
 Json j;std::string tag,api,html,assetsUrl,published;uint64_t id=0;Version a,b;
 if(!Parser(raw).parse(j)||j.type!=Json::Object||!falseField(j,"draft")||!falseField(j,"prerelease")||!fieldString(j,"tag_name",tag)||!parseVersion(tag,a)||!parseVersion(installed,b)||!fieldUInt(j,"id",id)||!id||!fieldString(j,"url",api)||api!=RepoApi+"/"+std::to_string(id)||!fieldString(j,"html_url",html)||html!=RepoPage+"/tag/"+tag||!fieldString(j,"assets_url",assetsUrl)||assetsUrl!=api+"/assets"||!fieldString(j,"published_at",published)||published.empty())return Result::Invalid;
 if(a.n<=b.n)return Result::NoUpdate;
 const Json*assets=j.field("assets");if(!assets||assets->type!=Json::Array||assets->a.size()>64)return Result::Invalid;
 Release release;release.tag=tag;release.version=a.text;
 for(const auto&item:assets->a){std::string name;if(!fieldString(item,"name",name))return Result::Invalid;Asset*target=nullptr;uint64_t cap=MaxAsset;
  if(name==assetName(a.text,Kind::Cia))target=&release.cia;else if(name==assetName(a.text,Kind::Hbl))target=&release.hbl;else if(name=="SHA256SUMS"){target=&release.sums;cap=MaxChecksums;}
  if(target&&(target->Valid()||!parseAsset(item,tag,name,cap,*target)))return Result::Invalid;
 }
 if(release.cia.Valid()&&release.cia.digest.empty()&&!release.sums.Valid())release.cia=Asset();
 if(release.hbl.Valid()&&release.hbl.digest.empty()&&!release.sums.Valid())release.hbl=Asset();
 if(!release.cia.Valid()&&!release.hbl.Valid())return Result::Invalid;
 out=std::move(release);return Result::Ok;
}
bool ValidateArtifact(const std::string&path,Kind k,uint64_t expected){if(!expected||expected>MaxAsset)return false;struct stat st;if(stat(path.c_str(),&st)!=0||!S_ISREG(st.st_mode)||(uint64_t)st.st_size!=expected)return false;FILE*f=fopen(path.c_str(),"rb");if(!f)return false;bool ok=k==Kind::Cia?cia(f,expected):hbl(f,expected);return fclose(f)==0&&ok;}
Result Stage(Transport&t,const Release&r,const std::string&installed,Kind k,const std::string&dir,std::string&out,const Progress&progress){
 out.clear();std::string v,digest;const Asset&a=k==Kind::Cia?r.cia:r.hbl;if(!newer(r.tag,installed,v)||v!=r.version||!matchAsset(a,r.tag,assetName(v,k),MaxAsset))return Result::Invalid;
 const uint64_t totalWork=a.size*2;
 if(cancelled(progress,0,totalWork))return Result::Cancelled;
 const Progress checksumProgress=[&](uint64_t,uint64_t){return cancelled(progress,0,totalWork);};
 const Progress receiveProgress=[&](uint64_t n,uint64_t){return cancelled(progress,n,totalWork);};
 const Progress verifyProgress=[&](uint64_t n,uint64_t){return cancelled(progress,a.size+n,totalWork);};
 if(!a.digest.empty()){if(!hexDigest(a.digest,digest))return Result::Invalid;}else{
  if(!matchAsset(r.sums,r.tag,"SHA256SUMS",MaxChecksums))return Result::Invalid;std::string raw;auto status=readBounded(t,r.sums.url,Request::Asset,r.sums.size,raw,checksumProgress);if(status!=Result::Ok)return status;if(raw.size()!=r.sums.size)return Result::Invalid;
  if(!r.sums.digest.empty()){Sha256 sha;std::string actual,expect;if(!hexDigest(r.sums.digest,expect)||!sha.add(reinterpret_cast<const unsigned char*>(raw.data()),raw.size())||!sha.finish(actual)||actual!=expect)return Result::Invalid;}
  if(!checksum(raw,a.name,digest))return Result::Invalid;
 }
 if(dir.empty())return Result::Disk;struct stat st;if(mkdir(dir.c_str(),0777)!=0&&errno!=EEXIST)return Result::Disk;if(stat(dir.c_str(),&st)!=0||!S_ISDIR(st.st_mode))return Result::Disk;
 const std::string final=dir+"/"+a.name;if(stat(final.c_str(),&st)==0)return Result::Exists;if(errno!=ENOENT)return Result::Disk;
 std::string pattern=dir+"/."+a.name+".part-XXXXXX";std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);int fd=mkstemp(tmp.data());if(fd<0)return Result::Disk;Temp file;file.path=tmp.data();file.f=fdopen(fd,"wb");if(!file.f){close(fd);return Result::Disk;}
 uint64_t bytes=0;bool overflow=false,disk=false,aborted=false;auto status=t.Get(a.url,Request::Asset,a.size,[&](const unsigned char*p,size_t n){if(cancelled(progress,bytes,totalWork)){aborted=true;return false;}if(n>a.size-bytes){overflow=true;return false;}if(fwrite(p,1,n,file.f)!=n){disk=true;return false;}bytes+=n;return true;},receiveProgress);
 if(aborted||status==Result::Cancelled)return Result::Cancelled;if(disk)return Result::Disk;if(overflow||bytes!=a.size)return status==Result::Ok||overflow?Result::Invalid:status;if(status!=Result::Ok)return status;
 bool flushed=fflush(file.f)==0&&fsync(fileno(file.f))==0;if(fclose(file.f)!=0)flushed=false;file.f=nullptr;if(!flushed)return Result::Disk;
 status=hashFile(file.path,a.size,digest,verifyProgress);if(status!=Result::Ok)return status;if(!ValidateArtifact(file.path,k,a.size))return Result::Invalid;if(cancelled(progress,totalWork,totalWork))return Result::Cancelled;
 if(stat(final.c_str(),&st)==0)return Result::Exists;if(errno!=ENOENT||rename(file.path.c_str(),final.c_str())!=0)return Result::Disk;
 file.path.clear();out=final;return Result::Ok;
}
namespace {
struct CurlState{const Sink&sink;const Progress&progress;uint64_t cap,written=0,ignored=0;long code=0;bool aborted=false,overflow=false;CurlState(const Sink&s,const Progress&p,uint64_t l):sink(s),progress(p),cap(l){}};
size_t curlHeader(char*p,size_t a,size_t b,void*opaque){auto&s=*static_cast<CurlState*>(opaque);if(a&&b>SIZE_MAX/a)return 0;size_t n=a*b;if(n>5&&std::memcmp(p,"HTTP/",5)==0){size_t i=5;while(i<n&&p[i]!=' ')++i;if(i+4>n||!digit(p[i+1])||!digit(p[i+2])||!digit(p[i+3]))return 0;s.code=(p[i+1]-'0')*100+(p[i+2]-'0')*10+p[i+3]-'0';}return n;}
size_t curlWrite(char*p,size_t a,size_t b,void*opaque){auto&s=*static_cast<CurlState*>(opaque);if(a&&b>SIZE_MAX/a){s.overflow=true;return 0;}size_t n=a*b;if(!n)return 0;
 if(cancelled(s.progress,s.written,s.cap)){s.aborted=true;return 0;}
 // Redirect/error bodies are never delivered to the update file or metadata parser.
 if(s.code!=200){if(n>MaxChecksums-s.ignored){s.overflow=true;return 0;}s.ignored+=n;return n;}
 if(n>s.cap-s.written){s.overflow=true;return 0;}if(!s.sink(reinterpret_cast<const unsigned char*>(p),n))return 0;s.written+=n;return n;
}
int curlProgress(void*opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t){auto&s=*static_cast<CurlState*>(opaque);if(cancelled(s.progress,s.written,s.cap)){s.aborted=true;return 1;}return 0;}
}
Result CurlTransport::Get(const std::string&initial,Request kind,uint64_t limit,const Sink&sink,const Progress&progress){
 if(!sink||!limit||limit>(kind==Request::Metadata?MaxMetadata:MaxAsset)||(kind==Request::Metadata?initial!=LatestUrl:!assetUrl(initial)))return Result::Invalid;
 std::string url=initial;for(int hop=0;hop<=3;++hop){if(cancelled(progress,0,limit))return Result::Cancelled;
  CURL*h=curl_easy_init();if(!h)return Result::Network;struct Cleanup{CURL*h;~Cleanup(){curl_easy_cleanup(h);}}cleanup{h};CurlState state(sink,progress,limit);
  // Disable auto-redirection: validate destination host/path BEFORE requesting.
  // Never send cookies, credentials, referer or provider headers to GitHub/CDN.
  if(curl_easy_setopt(h,CURLOPT_URL,url.c_str())!=CURLE_OK||curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https")!=CURLE_OK||curl_easy_setopt(h,CURLOPT_REDIR_PROTOCOLS_STR,"https")!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_SSLVERSION,CURL_SSLVERSION_TLSv1_2)!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_CAINFO,"romfs:/ca.pem")!=CURLE_OK||curl_easy_setopt(h,CURLOPT_PROXY,"")!=CURLE_OK||curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4)!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_USERAGENT,"Manga3DS public updater")!=CURLE_OK||curl_easy_setopt(h,CURLOPT_ACCEPT_ENCODING,"identity")!=CURLE_OK||curl_easy_setopt(h,CURLOPT_HTTP_CONTENT_DECODING,0L)!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,8L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_TIMEOUT,kind==Request::Metadata?25L:1200L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1024L)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,15L)!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_HEADERFUNCTION,curlHeader)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_HEADERDATA,&state)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,curlWrite)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_WRITEDATA,&state)!=CURLE_OK||
     curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,curlProgress)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_XFERINFODATA,&state)!=CURLE_OK||curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L)!=CURLE_OK)return Result::Network;
  struct Headers{curl_slist*p=nullptr;~Headers(){curl_slist_free_all(p);}} headers;
  if(kind==Request::Metadata){headers.p=curl_slist_append(nullptr,"Accept: application/vnd.github+json");if(!headers.p||curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.p)!=CURLE_OK)return Result::Network;}
  CURLcode rc=curl_easy_perform(h);long status=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);if(state.aborted||cancelled(progress,state.written,limit))return Result::Cancelled;if(state.overflow)return Result::Invalid;if(rc!=CURLE_OK)return Result::Network;
  if(status==200&&state.code==200)return Result::Ok;
  if(kind!=Request::Asset||hop==3||(status!=301&&status!=302&&status!=303&&status!=307&&status!=308))return Result::Network;
  char*next=nullptr;if(curl_easy_getinfo(h,CURLINFO_REDIRECT_URL,&next)!=CURLE_OK||!next||!AllowedRedirect(next)||state.written)return Result::Invalid;url=next;
 }return Result::Network;
}
}
