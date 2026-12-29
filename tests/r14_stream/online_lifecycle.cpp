#include "../../source/shared/manga_online.cpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>
#include <chrono>
int main(int argc,char **argv){
 using namespace manga_online;
 assert(argc==2);
 std::ifstream in(argv[1],std::ios::binary);
 std::string bytes((std::istreambuf_iterator<char>(in)),{});
 assert(!bytes.empty());
 const std::string url="https://example.invalid/page.jpg";
 const std::string ch="https://example.invalid/chapter";
 CbzPageEntry p;p.path=url;p.normalized_path=ch;
 Prepare("chapter.cbz",ch,{url});
 assert(Prime15(ch,url,bytes));
 std::vector<unsigned char> data;
 std::atomic<bool> cancel{true};
 assert(!Read(p,&data,bytes.size(),&cancel));assert(data.empty());
 cancel=false;
 assert(Read(p,&data,bytes.size(),&cancel));
 Prepare("other.cbz",ch+"2",{url});assert(Prime15(ch+"2",url,bytes));
 assert(!CachedPage(p));assert(!Read(p,&data,bytes.size()));assert(data.empty());
 p.normalized_path=ch+"2";assert(Read(p,&data,bytes.size()));
 assert(InitNetwork());
 AdoptedTransferSource src;src.url=url;src.referer=ch+"2";src.body=bytes;
 src.handle=curl_easy_init();src.multi=curl_multi_init();assert(src.handle&&src.multi);
 assert(curl_multi_add_handle(static_cast<CURLM*>(src.multi),static_cast<CURL*>(src.handle))==CURLM_OK);
 assert(AdoptTransfer(src));
 assert(adopted19.size()==1);
 // Ordinary transport init during an adjacent transfer must not retire it.
 assert(InitNetwork());assert(adopted19.size()==1);
 Transfer19* t=adopted19.front();t->claimed=true;
 // A pending exit/transition marks a claimed transfer before dropping unclaimed.
 DropPending();assert(adopted19.size()==1);assert(t->retired);
 cancel=true;
 {SharedBytes body;assert(!FinishAdopted(t,p,&body,bytes.size(),&cancel));assert(!body);}assert(adopted19.empty());
 // Claimed transfer during Prepare may not park in the new generation.
 src.handle=curl_easy_init();src.multi=curl_multi_init();src.body=bytes;
 assert(curl_multi_add_handle(static_cast<CURLM*>(src.multi),static_cast<CURL*>(src.handle))==CURLM_OK);
 assert(AdoptTransfer(src));
 t=adopted19.front();t->claimed=true;
 Prepare("next.cbz",ch+"3",{url});assert(t->retired);
 {SharedBytes body;assert(!FinishAdopted(t,p,&body,bytes.size(),&cancel));assert(!body);}assert(adopted19.empty());
 // Waiter is definitely queued in the old generation, even if the exact
 // chapter and URL are reopened. It may not silently adopt new state.
 p.normalized_path=ch+"3";cancel=false;
 const auto before=manga_net::Read().dedupWaits;
 {Guard g(&service().lock);inflight19.insert({generation,UrlHash(url)});}
 bool ok=true;
 std::thread waiter([&]{ok=Read(p,&data,bytes.size(),&cancel);});
 for(int i=0;i<500&&manga_net::Read().dedupWaits==before;++i)
   std::this_thread::sleep_for(std::chrono::milliseconds(2));
 assert(manga_net::Read().dedupWaits>before);
 Prepare("next.cbz",ch+"3",{url});assert(Prime15(ch+"3",url,bytes));
 waiter.join();assert(!ok&&data.empty());
 {Guard g(&service().lock);inflight19.clear();}
 assert(Read(p,&data,bytes.size())); // fresh retry works.
 puts("PASS cancelled cache read, stale referer, preserved adoption, explicit release and generation retirement incl. queued reader");
}
