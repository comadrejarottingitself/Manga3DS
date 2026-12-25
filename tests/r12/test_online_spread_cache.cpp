// Real online module with host 3DS shim, exact cache/generation paths.
#include "../../source/shared/manga_online.cpp"
#include <cassert>
#include <fstream>
#include <iterator>
int main(int argc,char **argv){
 assert(argc==3);
 using namespace manga_online;
 const std::string chapter="https://example.invalid/chapter", url="https://example.invalid/spread";
 const std::string other=url+"-other";
 std::ifstream in(argv[1],std::ios::binary), bad(argv[2],std::ios::binary);
 assert(in.good()&&bad.good());
 std::string jpeg((std::istreambuf_iterator<char>(in)),{}), progressive((std::istreambuf_iterator<char>(bad)),{});
 Prepare("spread.cbz",chapter,{url,other});
 unsigned gen=generation;
 CbzPageEntry page;page.path=url;page.normalized_path=chapter;
 assert(!Prime15(chapter,url,progressive));
 // The exact marking performed by both successful HTTP/header rejection paths.
 {Guard g(&service().lock);RejectDimensionsLocked(gen,url);assert(DimensionsRejectedLocked(url));assert(!DimensionsRejectedLocked(other));}
 std::vector<unsigned char> data;
 // A rejection is returned before service initialization/HTTP, even with ample cap.
 assert(!Read(page,&data,8*1024*1024));assert(data.empty()&&!service().ready);
 assert(!Read(page,&data,8*1024*1024));assert(data.empty()&&!service().ready);
 Prepare("spread.cbz",chapter,{url,other});
 {Guard g(&service().lock);assert(!DimensionsRejectedLocked(url));RejectDimensionsLocked(gen,url);assert(!DimensionsRejectedLocked(url));}
 assert(Prime15(chapter,url,jpeg));assert(Read(page,&data,jpeg.size()));assert(std::string(data.begin(),data.end())==jpeg);
 assert(!Read(page,&data,jpeg.size()-1)); // existing caller byte limit unchanged
 Prepare("spread.cbz",chapter,{url,other});
 assert(CachedPage(page));assert(Read(page,&data,jpeg.size())); // warm reopen
 Prepare("spread.cbz",chapter+"-new",{url,other});assert(!CachedPage(page));
 puts("PASS exact online cache prime/read, negative-cache generation/no transfer, warm reopen and byte limit");
}
