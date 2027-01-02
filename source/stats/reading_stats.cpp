/*
    3dslibris - reading_stats.cpp
    See include/stats/reading_stats.h.
*/

#include "stats/reading_stats.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <sys/stat.h>
#include <cerrno>
#include <unistd.h>
#include "shared/network_buffer_guard.h"

#include "settings/prefs_file_utils.h"

namespace reading_stats {

namespace {

const uint32_t kSecondsPerDay = 86400;
const unsigned char kMagic[4] = {'3', 'D', 'R', 'S'};
const uint16_t kFormatVersion = 1;
const size_t kHeaderSize = 16;
const size_t kMaxFileSize = 4u * 1024u * 1024u;
const uint32_t kMaxBooks = 100000;
const uint32_t kMaxKeyLen = 2048;

uint32_t Fnv1a(const unsigned char *data, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) {
    h ^= data[i];
    h *= 16777619u;
  }
  return h;
}

void PutU8(std::string *o, uint32_t v) { o->push_back((char)(v & 0xFF)); }
void PutU16(std::string *o, uint32_t v) {
  PutU8(o, v);
  PutU8(o, v >> 8);
}
void PutU32(std::string *o, uint32_t v) {
  PutU16(o, v);
  PutU16(o, v >> 16);
}

struct Reader {
  const unsigned char *p;
  size_t left;
  bool ok;
  bool Need(size_t n) {
    if (left < n)
      ok = false;
    return ok;
  }
  uint32_t U8() {
    if (!Need(1))
      return 0;
    left--;
    return *p++;
  }
  uint32_t U16() {
    const uint32_t lo = U8();
    return lo | (U8() << 8);
  }
  uint32_t U32() {
    const uint32_t lo = U16();
    return lo | (U16() << 16);
  }
};

enum class ReadState { Missing,Unavailable,Bytes };
bool Missing(const std::string&path){struct stat st{};errno=0;return stat(path.c_str(),&st)!=0&&errno==ENOENT;}
ReadState ReadWholeFile(const std::string &path, std::string *out) {
  out->clear();FILE *fp = fopen(path.c_str(), "rb");
  if (!fp) { std::string().swap(*out);return Missing(path)?ReadState::Missing:ReadState::Unavailable; }
  struct stat info{};
  if (fstat(fileno(fp), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0 ||
      uint64_t(info.st_size) > kMaxFileSize ||
      !network_buffer_guard::Allow(out->capacity(),(size_t)info.st_size,kMaxFileSize,true)) {
    fclose(fp);std::string().swap(*out);return ReadState::Unavailable;
  }
  out->reserve((size_t)info.st_size);
  char buf[4096];bool ok=true;
  for(;;){
    const size_t n=fread(buf,1,sizeof(buf),fp);
    if(n){if(n>kMaxFileSize-out->size()||!network_buffer_guard::Allow(out->capacity(),out->size()+n,kMaxFileSize,true)){ok=false;break;}out->append(buf,n);}
    if(n<sizeof(buf)){ok=ferror(fp)==0&&feof(fp);break;}
  }
  if(out->size()!=(size_t)info.st_size)ok=false;
  if(fclose(fp)!=0)ok=false;
  if(!ok){std::string().swap(*out);return ReadState::Unavailable;}
  return ReadState::Bytes;
}
bool ExactFile(const std::string&path,const std::string&expected){
 FILE*f=fopen(path.c_str(),"rb");if(!f)return false;char buf[4096];size_t at=0;bool ok=true;
 while(at<expected.size()){size_t want=std::min(sizeof buf,expected.size()-at),n=fread(buf,1,want,f);if(n!=want||expected.compare(at,n,buf,n)!=0){ok=false;break;}at+=n;}
 if(ok&&(fgetc(f)!=EOF||ferror(f)))ok=false;if(fclose(f)!=0)ok=false;return ok;
}
uint64_t Fingerprint(const std::string&bytes){uint64_t h=14695981039346656037ull;for(unsigned char c:bytes)h=(h^c)*1099511628211ull;return h;}
bool FingerprintMatches(const std::string&path,size_t size,uint64_t expected){
 FILE*f=fopen(path.c_str(),"rb");if(!f)return false;char buf[4096];size_t total=0;uint64_t h=14695981039346656037ull;bool ok=true;
 for(;;){size_t n=fread(buf,1,sizeof(buf),f);if(n>size-total){ok=false;break;}total+=n;for(size_t i=0;i<n;++i)h=(h^(unsigned char)buf[i])*1099511628211ull;if(n<sizeof(buf)){ok=feof(f)&&ferror(f)==0;break;}}
 if(fclose(f)!=0)ok=false;return ok&&total==size&&h==expected;
}
bool RestorePrimary(const std::string&path,const std::string&backup,ReadState state,const std::string&raw,const std::string&valid){
 if(state!=ReadState::Missing&&state!=ReadState::Bytes)return false;
 auto unchanged=[&](){return state==ReadState::Missing?Missing(path):ExactFile(path,raw);};
 if(!unchanged()||!ExactFile(backup,valid))return false;
 const std::string tmp=path+".restore.new";struct stat st{};errno=0;
 if(stat(tmp.c_str(),&st)==0){if(!S_ISREG(st.st_mode))return false;}else if(errno!=ENOENT)return false;
 FILE*f=fopen(tmp.c_str(),"wb");if(!f)return false;
 bool ok=fwrite(valid.data(),1,valid.size(),f)==valid.size()&&fflush(f)==0;
 #ifdef __3DS__
 if(ok&&fsync(fileno(f))!=0)ok=false;
 #endif
 if(fclose(f)!=0)ok=false;
 if(!ok||!ExactFile(tmp,valid)||!unchanged()||!ExactFile(backup,valid)){remove(tmp.c_str());return false;}
 if(state==ReadState::Bytes){
  bool preserved=false;
  for(int n=1;n<=10;++n){const std::string name=path+".corrupt"+(n==1?std::string():"."+std::to_string(n));
   if(!Missing(name))continue;
   if(rename(path.c_str(),name.c_str())!=0)break;
   preserved=ExactFile(name,raw);break;
  }
  if(!preserved){remove(tmp.c_str());return false;}
 }
 if(rename(tmp.c_str(),path.c_str())!=0){remove(tmp.c_str());return false;}
 return ExactFile(path,valid)&&ExactFile(backup,valid);
}

}  // namespace

uint32_t DayOf(uint32_t wall) { return wall / kSecondsPerDay; }

void CivilFromDay(uint32_t day, int *year, int *month, int *mday) {
  // Howard Hinnant's civil_from_days.
  const int64_t z = (int64_t)day + 719468;
  const int64_t era = z / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe =
      (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t y = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t d = doy - (153 * mp + 2) / 5 + 1;
  const int64_t m = mp < 10 ? mp + 3 : mp - 9;
  if (m <= 2)
    y++;
  if (year)
    *year = (int)y;
  if (month)
    *month = (int)m;
  if (mday)
    *mday = (int)d;
}

int YearOfDay(uint32_t day) {
  int y = 0;
  CivilFromDay(day, &y, NULL, NULL);
  return y;
}

void FormatDuration(uint32_t seconds, char *buf, size_t n) {
  const uint32_t minutes = seconds / 60;
  if (minutes >= 60)
    snprintf(buf, n, "%uh %02um", (unsigned)(minutes / 60),
             (unsigned)(minutes % 60));
  else if (minutes > 0)
    snprintf(buf, n, "%um", (unsigned)minutes);
  else
    snprintf(buf, n, "<1m");
}

void FormatDate(uint32_t wall, char *buf, size_t n) {
  if (wall == 0) {
    snprintf(buf, n, "-");
    return;
  }
  int y, m, d;
  CivilFromDay(DayOf(wall), &y, &m, &d);
  snprintf(buf, n, "%04d-%02d-%02d", y, m, d);
}

int RemainingMinutes(uint32_t pages, uint32_t seconds_per_page) {
  if (pages == 0)
    return 0;
  if (seconds_per_page == 0)
    return -1;
  const uint64_t total = (uint64_t)pages * seconds_per_page;
  const int64_t minutes = (int64_t)((total + 59) / 60);
  return minutes < 1 ? 1 : (int)(minutes > 99999 ? 99999 : minutes);
}

uint32_t FirstDayOfYear(int year) {
  int64_t y = year - 1;  // January counts as part of the previous year
  const int64_t era = y / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * 10 + 2) / 5;  // January: m + 9 = 10
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = era * 146097 + doe - 719468;
  return days < 0 ? 0 : (uint32_t)days;
}

bool IsFinishedPosition(int position, int page_count) {
  if (page_count < 2 || position < 0)
    return false;
  return (int64_t)(position + 1) * 100 >=
         (int64_t)page_count * kFinishedPercent;
}

uint16_t ProgressPermille(int position, int page_count) {
  if (page_count <= 0 || position < 0)
    return 0;
  if (page_count == 1)
    return 1000;
  if (position >= page_count - 1)
    return 1000;
  return (uint16_t)((int64_t)position * 1000 / (page_count - 1));
}

Store::Store()
    : total_seconds_(0), total_pages_(0), total_sessions_(0), best_streak_(0),
      dirty_(false) {}

std::string Store::KeyFor(const char *folder, const char *filename) {
  return std::string(folder ? folder : "") + "\n" +
         std::string(filename ? filename : "");
}

BookStats *Store::Find(const std::string &key) {
  std::map<std::string, BookStats>::iterator it = books_.find(key);
  return it == books_.end() ? NULL : &it->second;
}

const BookStats *Store::Find(const std::string &key) const {
  std::map<std::string, BookStats>::const_iterator it = books_.find(key);
  return it == books_.end() ? NULL : &it->second;
}

BookStats *Store::GetOrCreate(const std::string &key) {
  auto it=books_.find(key);if(it!=books_.end())return &it->second;
  if(key.size()>kMaxKeyLen||books_.size()>=kMaxBooks||
     !network_buffer_guard::Allow(0,key.size()+128,kMaxKeyLen+128,false))return nullptr;
  return &books_[key];
}

void Store::Clear() {
  books_.clear();
  days_.clear();
  total_seconds_ = total_pages_ = total_sessions_ = best_streak_ = 0;
  dirty_ = false;
}

uint32_t Store::SecondsOnDay(uint32_t day) const {
  for (size_t i = days_.size(); i-- > 0;) {
    if (days_[i].day == day)
      return days_[i].seconds;
    if (days_[i].day < day)
      break;
  }
  return 0;
}

uint32_t Store::SecondsInRange(uint32_t first_day, uint32_t last_day) const {
  uint32_t sum = 0;
  for (size_t i = 0; i < days_.size(); i++)
    if (days_[i].day >= first_day && days_[i].day <= last_day)
      sum += days_[i].seconds;
  return sum;
}

void Store::AddSeconds(uint32_t day, uint32_t seconds) {
  if (seconds == 0)
    return;
  total_seconds_ += seconds;
  dirty_ = true;
  size_t i = days_.size();
  while (i > 0 && days_[i - 1].day > day)
    i--;
  uint32_t day_total;
  if (i > 0 && days_[i - 1].day == day) {
    days_[i - 1].seconds += seconds;
    day_total = days_[i - 1].seconds;
  } else {
    DayEntry e;
    e.day = day;
    e.seconds = seconds;
    days_.insert(days_.begin() + i, e);
    day_total = seconds;
    if (days_.size() > kMaxDayHistory)
      days_.erase(days_.begin(), days_.begin() + (days_.size() - kMaxDayHistory));
  }
  // Keep the best streak even after old days leave the history window. Only
  // the moment a day reaches the threshold can extend a streak.
  if (day_total >= kStreakDayMinSeconds &&
      day_total - seconds < kStreakDayMinSeconds) {
    uint32_t current = 0, best = 0;
    Streaks(day, &current, &best);
    if (current > best_streak_)
      best_streak_ = current;
  }
}

void Store::Streaks(uint32_t today, uint32_t *current, uint32_t *best) const {
  uint32_t cur = 0;
  uint32_t last = SecondsOnDay(today) >= kStreakDayMinSeconds ? today : today - 1;
  if (today > 0) {
    for (uint32_t d = last;; d--) {
      if (SecondsOnDay(d) < kStreakDayMinSeconds)
        break;
      cur++;
      if (d == 0)
        break;
    }
  }
  uint32_t run = 0, longest = 0, prev = 0;
  for (size_t i = 0; i < days_.size(); i++) {
    if (days_[i].seconds < kStreakDayMinSeconds)
      continue;
    if (run > 0 && days_[i].day == prev + 1)
      run++;
    else
      run = 1;
    prev = days_[i].day;
    if (run > longest)
      longest = run;
  }
  if (best_streak_ > longest)
    longest = best_streak_;
  if (cur > longest)
    longest = cur;
  if (current)
    *current = cur;
  if (best)
    *best = longest;
}

uint32_t Store::BooksFinishedInYear(int year) const {
  const uint32_t first = FirstDayOfYear(year);
  const uint32_t next = FirstDayOfYear(year + 1);
  uint32_t n = 0;
  for (std::map<std::string, BookStats>::const_iterator it = books_.begin();
       it != books_.end(); ++it) {
    if (!it->second.finished)
      continue;
    const uint32_t day = DayOf(it->second.finished_at);
    if (day >= first && day < next)
      n++;
  }
  return n;
}

uint32_t Store::BooksFinishedTotal() const {
  uint32_t n = 0;
  for (std::map<std::string, BookStats>::const_iterator it = books_.begin();
       it != books_.end(); ++it)
    if (it->second.finished)
      n++;
  return n;
}

int Store::AveragePagesPerHour() const {
  // Ten minutes of reading and a few pages before the figure means anything.
  if (total_seconds_ < 600 || total_pages_ < 5)
    return -1;
  return (int)(((uint64_t)total_pages_ * 3600 + total_seconds_ / 2) /
               total_seconds_);
}

uint32_t Store::SecondsPerPage(const BookStats &b) {
  if (b.pages_read < 5 || b.total_seconds < 60)
    return 0;
  const uint32_t v = (b.total_seconds + b.pages_read / 2) / b.pages_read;
  return v ? v : 1;
}

bool Store::SetFinished(const std::string &key, bool finished, uint32_t wall) {
  BookStats *b = GetOrCreate(key);if(!b)return false;
  if (finished) {
    if (!b->finished) {
      b->finished = 1;
      b->finished_at = wall;
      if (b->furthest_permille < 1000)
        b->furthest_permille = 1000;
    }
  } else {
    b->finished = 0;
    b->finished_at = 0;
  }
  dirty_ = true;return true;
}

void Store::Serialize(std::string *out) const {
  // Build the payload directly in its final buffer, then fill the header.
  // Avoid a second potentially multi-megabyte string at Old 3DS save time.
  out->clear();out->append((const char *)kMagic,4);PutU16(out,kFormatVersion);PutU16(out,0);PutU32(out,0);PutU32(out,0);
  PutU32(out, total_seconds_);
  PutU32(out, total_pages_);
  PutU32(out, total_sessions_);
  PutU32(out, best_streak_);
  PutU32(out, (uint32_t)days_.size());
  for (size_t i = 0; i < days_.size(); i++) {
    PutU32(out, days_[i].day);
    PutU32(out, days_[i].seconds);
  }
  PutU32(out, (uint32_t)books_.size());
  for (std::map<std::string, BookStats>::const_iterator it = books_.begin();
       it != books_.end(); ++it) {
    const BookStats &b = it->second;
    const std::string &k = it->first;
    const uint32_t klen = k.size() > kMaxKeyLen ? kMaxKeyLen : (uint32_t)k.size();
    PutU16(out, klen);
    out->append(k, 0, klen);
    PutU32(out, b.total_seconds);
    PutU32(out, b.sessions);
    PutU32(out, b.pages_read);
    PutU32(out, b.first_read);
    PutU32(out, b.last_read);
    PutU32(out, b.finished_at);
    PutU16(out, b.progress_permille);
    PutU16(out, b.furthest_permille);
    PutU8(out, b.finished);
  }
  const uint32_t length=(uint32_t)(out->size()-kHeaderSize);
  const uint32_t checksum=Fnv1a((const unsigned char*)out->data()+kHeaderSize,length);
  for(unsigned i=0;i<4;i++){(*out)[8+i]=(char)(length>>(8*i));(*out)[12+i]=(char)(checksum>>(8*i));}
}

bool Store::Parse(const unsigned char *data, size_t size) {
  Clear();parse_deferred_=false;
  if (!data || size < kHeaderSize || size > kMaxFileSize ||
      memcmp(data, kMagic, 4) != 0)
    return false;
  Reader h = {data + 4, size - 4, true};
  const uint32_t version = h.U16();
  h.U16();
  const uint32_t payload_len = h.U32();
  const uint32_t checksum = h.U32();
  if (!h.ok || version != kFormatVersion ||
      payload_len != size - kHeaderSize)
    return false;
  const unsigned char *payload = data + kHeaderSize;
  if (Fnv1a(payload, payload_len) != checksum)
    return false;

  Reader r = {payload, payload_len, true};
  total_seconds_ = r.U32();
  total_pages_ = r.U32();
  total_sessions_ = r.U32();
  best_streak_ = r.U32();
  const uint32_t day_count = r.U32();
  if (!r.ok || day_count > kMaxDayHistory * 2 || r.left < day_count * 8ull) {
    Clear();
    return false;
  }
  Reader probe=r;probe.p+=day_count*8u;probe.left-=day_count*8u;
  const uint32_t declared_books=probe.U32();
  if(!probe.ok||declared_books>kMaxBooks||declared_books>probe.left/31u){Clear();return false;}
  const size_t needed=payload_len+(size_t)declared_books*112u+(size_t)day_count*16u+4096u;
  const size_t ceiling=kMaxFileSize+(size_t)kMaxBooks*112u+(size_t)kMaxDayHistory*32u+4096u;
  if(!network_buffer_guard::Allow(0,needed,ceiling,false)){Clear();parse_deferred_=true;return false;}
  days_.reserve(day_count);
  for (uint32_t i = 0; i < day_count; i++) {
    DayEntry e;
    e.day = r.U32();
    e.seconds = r.U32();
    if (!days_.empty() && e.day <= days_.back().day) {
      Clear();
      return false;
    }
    days_.push_back(e);
  }
  const uint32_t book_count = r.U32();
  if (!r.ok || book_count > kMaxBooks || book_count > r.left / 31u) {
    Clear();
    return false;
  }
  for (uint32_t i = 0; i < book_count && r.ok; i++) {
    const uint32_t klen = r.U16();
    if (!r.ok || klen > kMaxKeyLen || !r.Need(klen)) {
      Clear();
      return false;
    }
    std::string key((const char *)r.p, klen);
    r.p += klen;
    r.left -= klen;
    BookStats b;
    b.total_seconds = r.U32();
    b.sessions = r.U32();
    b.pages_read = r.U32();
    b.first_read = r.U32();
    b.last_read = r.U32();
    b.finished_at = r.U32();
    b.progress_permille = (uint16_t)r.U16();
    b.furthest_permille = (uint16_t)r.U16();
    b.finished = r.U8() ? 1 : 0;
    if (!r.ok)
      break;
    if (b.progress_permille > 1000)
      b.progress_permille = 1000;
    if (b.furthest_permille > 1000)
      b.furthest_permille = 1000;
    if (!books_.emplace(key, b).second) {
      Clear();
      return false;
    }
  }
  if (!r.ok || r.left != 0) {
    Clear();
    return false;
  }
  dirty_ = false;
  return true;
}

bool Store::Load(const std::string &path, const std::string &backup) {
  disk_ready_=false;load_retry_=false;primary_known_=false;tracked_path_=path;
  Clear();std::string raw;
  const auto primary=ReadWholeFile(path,&raw);
  auto remember=[&](const std::string&bytes){disk_ready_=true;primary_known_=true;primary_size_=bytes.size();primary_hash_=Fingerprint(bytes);};
  if(primary==ReadState::Unavailable){load_retry_=true;return false;}
  if(primary==ReadState::Bytes){
   if(Parse((const unsigned char*)raw.data(),raw.size())){remember(raw);return true;}
   if(parse_deferred_){load_retry_=true;return false;}
  }
  std::string bytes;const auto secondary=ReadWholeFile(backup,&bytes);
  if(secondary==ReadState::Unavailable){load_retry_=true;Clear();return false;}
  if(secondary==ReadState::Bytes){
   if(Parse((const unsigned char*)bytes.data(),bytes.size())){
    if(RestorePrimary(path,backup,primary,raw,bytes))remember(bytes);
    else load_retry_=true; // readable backup, no writes until safely restored
    return true;
   }
   if(parse_deferred_)load_retry_=true;
  }
  Clear();disk_ready_=primary==ReadState::Missing&&secondary==ReadState::Missing;
  return false;
}

bool Store::Save(const std::string &path, const std::string &temp,
                 const std::string &backup) {
  if(!disk_ready_&&tracked_path_==path)return false;
  // Refuse to allocate or replace a valid on-disk snapshot with a file larger
  // than the parser will ever accept. The live store remains dirty for retry.
  if (books_.size()>kMaxBooks || days_.size()>kMaxDayHistory*2u) return false;
  size_t encoded=kHeaderSize+24u+days_.size()*8u;
  for(const auto& item:books_){
    const size_t entry=31u+std::min(item.first.size(),(size_t)kMaxKeyLen);
    if(encoded>kMaxFileSize || entry>kMaxFileSize-encoded)return false;
    encoded+=entry;
  }
  if(!network_buffer_guard::Allow(0,encoded,kMaxFileSize,true))return false;
  if(tracked_path_==path){
   if(primary_known_?!FingerprintMatches(path,primary_size_,primary_hash_):!Missing(path))return false;
  }else if(!Missing(path))return false;
  std::string bytes;bytes.reserve(encoded);
  Serialize(&bytes);
  // Rewrite the existing temporary in place and rotate with renames: on a
  // nearly full card creating a new file costs seconds.
  if (!prefs_file_utils::CommitBytes(bytes.data(), bytes.size(), path, temp,
                                     path + ".old", backup))
    return false;
  if(!ExactFile(path,bytes))return false;
  tracked_path_=path;primary_known_=true;primary_size_=bytes.size();primary_hash_=Fingerprint(bytes);disk_ready_=true;
  dirty_ = false;
  return true;
}

ProgressKind ProgressLabel(const Store *store, const char *folder,
                           const char *filename, char *buf, size_t n) {
  if (buf && n)
    buf[0] = 0;
  if (!store || !buf || n < 6)
    return kProgressUnknown;
  const BookStats *b = store->Find(Store::KeyFor(folder, filename));
  if (!b)
    return kProgressUnknown;
  if (b->finished) {
    snprintf(buf, n, "Done");
    return kProgressDone;
  }
  if (b->progress_permille == 0)
    return kProgressUnknown;
  snprintf(buf, n, "%u%%", (unsigned)(b->progress_permille / 10));
  return kProgressPercent;
}

SessionTracker::SessionTracker(Store *store)
    : store_(store), book_(NULL), active_(false), paused_for_idle_(false),
      flush_requested_(false), retry_pending_(false), retry_at_ms_(0),
      last_input_ms_(0), last_tick_ms_(0),
      last_page_ms_(0), last_flush_ms_(0), pending_ms_(0),
      session_seconds_(0), session_pages_(0), last_pos_(-1), last_count_(0) {}

void SessionTracker::Start(const BookView &v, uint64_t now_ms) {
  const size_t len=v.key?strlen(v.key):0;
  if(len>kMaxKeyLen||!network_buffer_guard::Allow(key_.capacity(),len,kMaxKeyLen,true)){book_=nullptr;active_=false;start_retry_ms_=now_ms+5000;return;}
  key_.assign(v.key?v.key:"",len);
  book_ = store_->GetOrCreate(key_);
  if(!book_){active_=false;start_retry_ms_=now_ms+5000;return;}
  start_retry_ms_=0;active_ = true;
  paused_for_idle_ = false;
  last_input_ms_ = last_tick_ms_ = last_page_ms_ = now_ms;
  if (last_flush_ms_ == 0)
    last_flush_ms_ = now_ms;
  pending_ms_ = 0;
  session_seconds_ = 0;
  session_pages_ = 0;
  last_pos_ = v.position;
  last_count_ = v.page_count;
}

void SessionTracker::Credit(uint64_t ms, uint32_t wall) {
  pending_ms_ += (uint32_t)(ms > 3600000u ? 3600000u : ms);
  const uint32_t whole = pending_ms_ / 1000;
  if (whole == 0)
    return;
  pending_ms_ -= whole * 1000;
  book_->total_seconds += whole;
  book_->last_read = wall;
  session_seconds_ += whole;
  store_->AddSeconds(DayOf(wall), whole);
}

void SessionTracker::UpdateProgress(int position, int page_count) {
  const uint16_t pm = ProgressPermille(position, page_count);
  book_->progress_permille = pm;
  if (pm > book_->furthest_permille)
    book_->furthest_permille = pm;
}

void SessionTracker::EndSession(uint64_t now_ms, uint32_t wall) {
  if (!active_)
    return;
  const uint64_t deadline = last_input_ms_ + kIdleThresholdMs;
  const uint64_t end = now_ms < deadline ? now_ms : deadline;
  if (end > last_tick_ms_)
    Credit(end - last_tick_ms_, wall);
  if (session_seconds_ >= kMinSessionSeconds || session_pages_ > 0) {
    book_->sessions++;
    store_->AddSession();
  }
  book_->last_read = wall;
  store_->MarkDirty();
  flush_requested_ = true;
  active_ = false;
  book_ = NULL;
  pending_ms_ = 0;
  last_pos_ = -1;
}

void SessionTracker::Tick(uint64_t now_ms, uint32_t wall, const BookView *view,
                          bool input) {
  if (!view || !view->key || view->page_count <= 0) {
    EndSession(now_ms, wall);
    paused_for_idle_ = false;start_retry_ms_=0;
    return;
  }
  if (active_ && key_ != view->key) {
    EndSession(now_ms, wall);
    paused_for_idle_ = false;
  }
  if (active_ && now_ms >= last_input_ms_ + kIdleThresholdMs) {
    // The clock stops at the deadline; any new input opens a new session.
    EndSession(now_ms, wall);
    paused_for_idle_ = !input;
  }
  if (!active_) {
    if ((paused_for_idle_ && !input)||now_ms<start_retry_ms_)
      return;
    Start(*view, now_ms);
    if(!active_)return;
    if (book_->first_read == 0)
      book_->first_read = wall;
    book_->last_read = wall;
    UpdateProgress(view->position, view->page_count);
    store_->MarkDirty();
    return;
  }

  Credit(now_ms > last_tick_ms_ ? now_ms - last_tick_ms_ : 0, wall);
  last_tick_ms_ = now_ms;
  if (input)
    last_input_ms_ = now_ms;

  if (view->page_count != last_count_) {
    // Relayout or late page count: positions are not comparable.
    last_count_ = view->page_count;
    last_pos_ = view->position;
    last_page_ms_ = now_ms;
    // Progress follows the new pagination; no page counted, nothing finished.
    UpdateProgress(view->position, view->page_count);
    store_->MarkDirty();
  } else if (view->position != last_pos_) {
    if (view->position == last_pos_ + 1 &&
        now_ms - last_page_ms_ >= kMinPageDwellMs) {
      book_->pages_read++;
      session_pages_++;
      store_->AddPages(1);
    }
    last_pos_ = view->position;
    last_page_ms_ = now_ms;
    UpdateProgress(view->position, view->page_count);
    if (!book_->finished &&
        IsFinishedPosition(view->position, view->page_count)) {
      book_->finished = 1;
      book_->finished_at = wall;
    }
    store_->MarkDirty();
  }
}

bool SessionTracker::ShouldFlush(uint64_t now_ms) const {
  if (!store_->dirty())
    return false;
  if (retry_pending_)
    return now_ms >= retry_at_ms_;
  if (flush_requested_)
    return true;
  return active_ && now_ms - last_flush_ms_ >= kPeriodicFlushMs;
}

void SessionTracker::FlushDone(uint64_t now_ms) {
  flush_requested_ = false;
  retry_pending_ = false;
  last_flush_ms_ = now_ms;
}

void SessionTracker::FlushFailed(uint64_t now_ms) {
  flush_requested_ = false;
  retry_pending_ = true;
  retry_at_ms_ = now_ms + kPeriodicFlushMs;
  last_flush_ms_ = now_ms;
}

}  // namespace reading_stats
