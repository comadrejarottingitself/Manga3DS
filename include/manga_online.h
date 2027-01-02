#include <cstdint>
#include <atomic>
#include <cstring>
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <stddef.h>
#include "formats/cbz/cbz_types.h"
namespace manga_online {
const char *Folder();
inline bool IsOnlineFolder(const char *folder) {
 return folder && std::strcmp(folder, Folder()) == 0;
}
// Owned by one worker thread for the lifetime of a chapter.
struct Connection {
 void *handle = nullptr;
 // A synchronous reader retains at most one idle socket on low-memory devices.
 bool singleIdle = false;
 // Optional foreground-only hook. Workers supply an atomic flag instead.
 bool (*mainCancel)() = nullptr;
 bool wasCancelled = false;
 Connection() = default;
 ~Connection();
 Connection(const Connection&) = delete;
 Connection& operator=(const Connection&) = delete;
};
// Ownership handoff for a matching in-flight predictive image transfer.
// The caller must stop touching the CURLM/CURL handles after a true return.
struct AdoptedTransferSource {
 std::string url, referer, body;
 void *multi = nullptr;
 void *handle = nullptr;
 uint32_t transferId=0;
 uint64_t started = 0;
};
bool InitNetwork();
// Device class fixed at boot; Old 3DS retains fewer compressed pages.
void SetLowMemory(bool enabled);
// Attach the process-wide DNS/TLS-session share. Never shares live connections.
void AttachShare(void *handle);
bool IsVirtual(const std::string &path);
// False leaves the previous virtual chapter and cache intact.
bool Prepare(const std::string &file, const std::string &chapter, const std::vector<std::string> &urls, bool retainPrevious=false);
// Transfers the caller-owned list when identity changes; failure leaves it intact.
bool PrepareOwned(const std::string &file,const std::string &chapter,std::vector<std::string>&urls,bool retainPrevious=false);
// An adjacent online transition may fail after Prepare succeeded. Retain
// only its bounded previous URL metadata (not a second encoded cache).
bool RollbackPreparedTransition();
void CommitPreparedTransition();
// Only menu code touches these callbacks. Host-only stubs leave them empty.
using WarmHook = bool (*)(const std::string &,const std::string &);
inline WarmHook &warmHook(){static WarmHook f=nullptr;return f;}
inline bool WarmPage(const std::string &chapter,const std::string &url){
 return warmHook() && warmHook()(chapter,url);
}
using ReleaseHook = void (*)();
inline ReleaseHook &releaseHook(){static ReleaseHook f=nullptr;return f;}
inline void DropPending(){if(releaseHook())releaseHook()();}
using InvalidateHook = void (*)(const std::string &);
inline InvalidateHook &invalidateHook(){static InvalidateHook f=nullptr;return f;}
inline void InvalidateIndex(const std::string &chapter){if(invalidateHook())invalidateHook()(chapter);}
using AdoptHook = bool (*)(AdoptedTransferSource &);
// Inline hook keeps standalone tests that stub manga_online link-compatible.
inline AdoptHook &adoptHook() { static AdoptHook hook = nullptr; return hook; }
inline bool AdoptTransfer(AdoptedTransferSource &src) {
 AdoptHook hook = adoptHook();
 return hook ? hook(src) : false;
}
bool Index(const std::string &path, std::vector<CbzPageEntry> *entries, bool *memoryFailure=nullptr);
bool Prime15(const std::string &chapter,const std::string &url,std::string data);
bool CachedPage(const CbzPageEntry &entry);
using SharedBytes = std::shared_ptr<const std::vector<unsigned char>>;
// Reader gets immutable ownership; safe across cache eviction and Prepare.
bool ReadShared(const CbzPageEntry &entry, SharedBytes *out,size_t max_bytes,const std::atomic<bool> *cancelFlag=nullptr, Connection *connection=nullptr);
// Internal image decoder borrows either cached representation. Predictive
// strings already own immutable compressed bytes, so converting one to a
// full vector before a decode is unnecessary. The legacy API stays intact.
struct EncodedBytes {
 SharedBytes vec;
 std::shared_ptr<const std::string> text;
 explicit operator bool() const { return bool(vec)||bool(text); }
 size_t size() const { return vec?vec->size():text?text->size():0; }
 const unsigned char* data() const {
  return vec?vec->data():text?reinterpret_cast<const unsigned char*>(text->data()):nullptr;
 }
 void reset(){vec.reset();text.reset();}
};
using EncodedReadHook=bool (*)(const CbzPageEntry&,EncodedBytes*,size_t,const std::atomic<bool>*,Connection*);
inline EncodedReadHook &encodedReadHook(){static EncodedReadHook hook=nullptr;return hook;}
inline bool ReadEncoded(const CbzPageEntry &entry,EncodedBytes *out,size_t max_bytes,const std::atomic<bool> *cancelFlag=nullptr,Connection *connection=nullptr){
 if(!out)return false;out->reset();
 // Standalone reader tests use a vector-only transport stub.
 return encodedReadHook()?encodedReadHook()(entry,out,max_bytes,cancelFlag,connection):ReadShared(entry,&out->vec,max_bytes,cancelFlag,connection);
}

bool Read(const CbzPageEntry &entry, std::vector<unsigned char> *out, size_t max_bytes, const std::atomic<bool> *cancelFlag=nullptr, Connection *connection=nullptr);
}
