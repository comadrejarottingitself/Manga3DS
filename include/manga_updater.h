#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
namespace manga_updater {
// No installation API is invoked. Every update is a verified staged download.
constexpr uint64_t MaxAsset = 64ull*1024*1024;
constexpr uint64_t MaxMetadata = 512ull*1024;
constexpr uint64_t MaxChecksums = 64ull*1024;
extern const char* const LatestUrl;
enum class Result { Ok, NoUpdate, Cancelled, Network, Invalid, Disk, Exists };
enum class Kind { Cia, Hbl };
enum class Request { Metadata, Asset };
struct Asset { std::string name,url,digest; uint64_t size=0; bool Valid()const{return size!=0;} };
struct Release { std::string version,tag; Asset cia,hbl,sums; };
using Sink=std::function<bool(const unsigned char*,size_t)>;
// Return true to cancel. Transfer progress is advisory; exact size is verified.
using Progress=std::function<bool(uint64_t,uint64_t)>;
struct Transport {
 virtual ~Transport(){}
 virtual Result Get(const std::string&,Request,uint64_t,const Sink&,const Progress&)=0;
};
class CurlTransport : public Transport {
 public: Result Get(const std::string&,Request,uint64_t,const Sink&,const Progress&) override;
};
bool AllowedRedirect(const std::string&);
Result Check(Transport&,const std::string& installed,Release&,const Progress& = Progress());
// directory is supplied only by the UI's fixed SD staging destinations.
Result Stage(Transport&,const Release&,const std::string& installed,Kind,const std::string& directory,std::string& output,const Progress& = Progress());
// Structural check is in addition to the official-repository SHA256, not a signature check.
bool ValidateArtifact(const std::string&,Kind,uint64_t expectedSize);
}
