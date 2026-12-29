#include "manga_updater.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <curl/curl.h>
using namespace manga_updater;
static std::string port;
extern "C" CURLcode __real_curl_easy_perform(CURL*);
// Link-time test-only routing to local TLS. Real production URLs, trust store,
// host verification, TLS minimum and redirect validation remain untouched.
// A request to any other host cannot escape the local fixture.
extern "C" CURLcode __wrap_curl_easy_perform(CURL*h){
 char*url=nullptr;curl_easy_getinfo(h,CURLINFO_EFFECTIVE_URL,&url);assert(url);
 std::string u(url);bool approved=false;curl_slist*routes=nullptr;
 for(const auto*name:{"api.github.com","github.com","release-assets.githubusercontent.com","objects.githubusercontent.com"}){
  const std::string prefix=std::string("https://")+name+"/";
  if(u.compare(0,prefix.size(),prefix)==0)approved=true;
  const std::string route=std::string(name)+":443:127.0.0.1:"+port;routes=curl_slist_append(routes,route.c_str());
 }
 assert(approved);assert(curl_easy_setopt(h,CURLOPT_CONNECT_TO,routes)==CURLE_OK);
 CURLcode code=__real_curl_easy_perform(h);curl_easy_setopt(h,CURLOPT_CONNECT_TO,nullptr);curl_slist_free_all(routes);return code;
}
int main(int argc,char**argv){assert(argc==3);port=argv[1];std::string mode=argv[2];assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);CurlTransport t;Release r;auto rc=Check(t,"0.2.1",r);if(mode=="wrongcert"){assert(rc==Result::Network);puts("PASS real HTTPS hostname verification rejects trusted wrong-host cert");}else{assert(rc==Result::Ok);std::string out;auto result=Stage(t,r,"0.2.1",Kind::Cia,"stage",out);if(mode=="denyredirect"){assert(result==Result::Invalid&&out.empty());puts("PASS real HTTPS rejects unapproved redirect before request");}else{assert(mode=="ok"&&result==Result::Ok&&!out.empty());puts("PASS real HTTPS API and allowed CDN redirect; SHA/size/title/atomic staged file");}}curl_global_cleanup();}
