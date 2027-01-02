// Manga3DS R08E unified search coordinator. Pure state machine: the network
// layer feeds per-provider updates with a generation token. Stale responses
// are dropped, results merge progressively and selection anchors survive.
#pragma once
#include "manga_grouping.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace m3 {
namespace suni {
using std::map;
using std::set;
using std::string;
using std::vector;
using locale::Lang;

struct Item {
  char provider = 0;
  string url, title, altTitle, cover;
  string author, artist, year, format, status, externalId;
  int rank = 0;
};

struct Update {
  enum Kind { Started = 0, Results = 1, Failed = 2, Done = 3, Cancelled = 4 };
  Kind kind = Started;
  char provider = 0;
  uint32_t generation = 0;
  vector<Item> items;
  long latencyMs = 0;
  string error;
};

struct Entry {
  string id;
  char primary = 0;
  string primaryUrl;
  string title;
  string cover;
  bool coverClaimed = false;
  vector<std::pair<char, string>> refs; // provider, url
  vector<Item> items;
};

struct Change {
  enum Kind { Added = 0, Updated = 1, Unchanged = 2 };
  Kind kind = Unchanged;
  int index = -1;
  string id;
};

struct Metrics {
  long ttfrMs = -1;
  long totalMs = -1;
  map<char, long> providerMs;
  map<char, int> providerCount;
  map<char, string> providerError;
  int providerResults = 0;
  int grouped = 0;
  int rejected = 0;
  map<string, int> rejectReasons;
  int staleDropped = 0;
  int cancellations = 0;
  int coverDownloadsSaved = 0;
  int merges = 0;
};

struct ProviderPlan {
  char provider = 0;
  string label;
};

inline vector<ProviderPlan> PlanFor(Lang lang) {
  vector<ProviderPlan> out;
  for (const auto &b : locale::ProvidersFor(lang)) {
    ProviderPlan p;
    p.provider = providerOf(b);
    p.label = providerLabel(b);
    out.push_back(p);
  }
  return out;
}

class UnifiedSearch {
 public:
  uint32_t Begin(Lang lang, const string &query, uint64_t nowMs) {
    if (active_) ++metrics_.cancellations;
    ++generation_;
    if (generation_ == 0) generation_ = 1;
    active_ = true;
    finished_ = false;
    cancelled_ = false;
    lang_ = lang;
    query_ = query;
    startMs_ = nowMs;
    raw_.clear();
    errors_.clear();
    latency_.clear();
    pending_.clear();
    done_.clear();
    entries_.clear();
    metrics_ = Metrics();
    for (const auto &p : PlanFor(lang)) pending_.insert(p.provider);
    return generation_;
  }

  // Cancels the active search. Returns true when a search was active.
  bool Cancel(uint64_t nowMs) {
    (void)nowMs;
    if (!active_) return false;
    ++metrics_.cancellations;
    ++generation_;
    if (generation_ == 0) generation_ = 1;
    active_ = false;
    cancelled_ = true;
    pending_.clear();
    return true;
  }

  // Ends the current search early keeping the entries already received.
  void FinishNow(uint64_t nowMs) {
    if (!active_) return;
    active_ = false;
    finished_ = true;
    pending_.clear();
    metrics_.totalMs = (long)(nowMs - startMs_);
  }

  bool Active() const { return active_; }
  bool Finished() const { return finished_; }
  bool Cancelled() const { return cancelled_; }
  uint32_t Generation() const { return generation_; }
  const string &Query() const { return query_; }
  Lang ContentLanguage() const { return lang_; }
  const vector<Entry> &Entries() const { return entries_; }
  const Metrics &GetMetrics() const { return metrics_; }
  Metrics &MutableMetrics() { return metrics_; }

  bool IsPending(char provider) const { return pending_.count(provider) != 0; }
  bool ProviderDone(char provider) const { return done_.count(provider) != 0; }

  // Accepts an update only for the current generation and a planned provider.
  // Returns false for stale or out-of-order updates (dropped, never mixed).
  bool Apply(const Update &u, uint64_t nowMs, vector<Change> *changes = nullptr) {
    if (u.generation != generation_ || !active_) {
      ++metrics_.staleDropped;
      return false;
    }
    if (!pending_.count(u.provider) && u.kind != Update::Cancelled) {
      if (u.kind == Update::Done && done_.count(u.provider)) return true;
      ++metrics_.staleDropped;
      return false;
    }
    if (u.kind == Update::Cancelled) {
      pending_.erase(u.provider);
      done_.insert(u.provider);
      ++metrics_.staleDropped;
    } else if (u.kind == Update::Started) {
      // Nothing to do; request already planned.
    } else if (u.kind == Update::Results) {
      if (metrics_.ttfrMs < 0 && !u.items.empty())
        metrics_.ttfrMs = (long)(nowMs - startMs_);
      latency_[u.provider] = u.latencyMs;
      metrics_.providerMs[u.provider] = u.latencyMs;
      errors_.erase(u.provider);
      metrics_.providerError.erase(u.provider);
      vector<Item> kept;
      for (const auto &it : u.items) {
        if ((int)kept.size() >= kMaxPerProvider) break;
        if (it.url.empty()) { ++metrics_.rejected; ++metrics_.rejectReasons["url"]; continue; }
        Item copy = it;
        copy.provider = u.provider;
        copy.rank = (int)kept.size();
        kept.push_back(copy);
      }
      raw_[u.provider] = kept;
      metrics_.providerCount[u.provider] = (int)kept.size();
      Rebuild(changes);
    } else if (u.kind == Update::Failed) {
      latency_[u.provider] = u.latencyMs;
      metrics_.providerMs[u.provider] = u.latencyMs;
      errors_[u.provider] = u.error;
      metrics_.providerError[u.provider] = u.error;
      raw_.erase(u.provider);
      pending_.erase(u.provider);
      done_.insert(u.provider);
      Rebuild(changes);
    } else if (u.kind == Update::Done) {
      if (u.latencyMs > 0 && !latency_.count(u.provider))
        latency_[u.provider] = u.latencyMs;
      pending_.erase(u.provider);
      done_.insert(u.provider);
    }
    if (pending_.empty() && !finished_) {
      finished_ = true;
      active_ = false;
      metrics_.totalMs = (long)(nowMs - startMs_);
      for (const auto &kv : latency_) metrics_.providerMs[kv.first] = kv.second;
      for (const auto &kv : raw_) metrics_.providerCount[kv.first] = (int)kv.second.size();
      metrics_.providerError = errors_;
    }
    return true;
  }

  // Selection anchor: keep the same logical entry selected when the list is
  // extended by a second provider. Falls back to the clamped old index.
  static int ResolveAnchor(const vector<Entry> &entries, const string &id, int oldIndex) {
    if (!id.empty()) {
      for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].id == id) return (int)i;
    }
    if (entries.empty()) return 0;
    if (oldIndex < 0) return 0;
    if (oldIndex >= (int)entries.size()) return (int)entries.size() - 1;
    return oldIndex;
  }

  // Returns the cover URL to download for an entry. Once an entry has a valid
  // cover, no second provider cover is requested. Marks the cover as claimed.
  string ClaimCover(Entry &e) {
    if (e.cover.empty()) return "";
    if (e.coverClaimed) return "";
    e.coverClaimed = true;
    return e.cover;
  }

  // Production hook: claims every merged work once so no second provider
  // cover is downloaded. Counts covers avoided by using one valid cover.
  int ClaimAllCovers() {
    int saved = 0;
    for (auto &e : entries_) {
      if (e.cover.empty() || e.coverClaimed) continue;
      e.coverClaimed = true;
      for (const auto &it : e.items)
        if (!it.cover.empty() && it.cover != e.cover) ++saved;
    }
    metrics_.coverDownloadsSaved += saved;
    return saved;
  }

 private:
  static const int kMaxPerProvider = 30;

  void Rebuild(vector<Change> *changes) {
    vector<Entry> old;
    old.swap(entries_);
    // oldIndex keeps the last occurrence per id (same as the reference
    // map assignment); oldFirstById reproduces its linear scan that selected
    // the first old entry with a given id; previousIdByUrl keeps the last id
    // assigned to a URL.
    std::unordered_map<string, size_t> oldIndex;
    oldIndex.reserve(old.size() * 2 + 1);
    std::unordered_map<string, size_t> oldFirstById;
    oldFirstById.reserve(old.size() * 2 + 1);
    std::unordered_map<string, string> previousIdByUrl;
    previousIdByUrl.reserve(old.size() * 4 + 1);
    for (size_t oi = 0; oi < old.size(); ++oi) {
      oldIndex[old[oi].id] = oi;
      oldFirstById.emplace(old[oi].id, oi);
      for (const auto &r : old[oi].items)
        previousIdByUrl[r.url] = old[oi].id;
    }
    vector<Item> all;
    for (const auto &plan : PlanFor(lang_)) {
      auto it = raw_.find(plan.provider);
      if (it == raw_.end()) continue;
      all.insert(all.end(), it->second.begin(), it->second.end());
    }
    std::unordered_map<string, size_t> allIndex;
    allIndex.reserve(all.size() * 2 + 1);
    vector<grp::Candidate> cands;
    cands.reserve(all.size());
    for (size_t ai = 0; ai < all.size(); ++ai) {
      const auto &it = all[ai];
      string key;
      key.reserve(it.url.size() + 2);
      key += it.provider;
      key += '\x1f';
      key += it.url;
      allIndex.emplace(std::move(key), ai);
      grp::Candidate c;
      c.provider = it.provider;
      c.url = it.url;
      c.title = it.title;
      c.altTitle = it.altTitle;
      c.cover = it.cover;
      c.author = it.author;
      c.artist = it.artist;
      c.year = it.year;
      c.format = it.format;
      c.status = it.status;
      c.externalId = it.externalId;
      cands.push_back(std::move(c));
    }
    grp::GroupOutcome outcome = grp::GroupCandidates(cands, lang_);
    metrics_.providerResults = (int)all.size();
    metrics_.grouped = (int)outcome.groups.size();
    metrics_.rejected = outcome.rejected;
    metrics_.rejectReasons = outcome.rejectReasons;
    metrics_.merges = 0;
    vector<Entry> next;
    next.reserve(outcome.groups.size());
    // Indices of next entries per id, in order, to prune the stable-order
    // pass exactly like the reference nested search (first untaken match).
    std::unordered_map<string, vector<size_t>> nextIndices;
    nextIndices.reserve(outcome.groups.size() * 2 + 1);
    // Build groups, then keep the previous order and primary reference of
    // every existing entry so a late provider never replaces the card URL,
    // its cover or its grid position.
    string lookupKey;
    for (const auto &g : outcome.groups) {
      Entry e;
      e.id = g.id;
      e.title = g.title;
      e.items.reserve(g.members.size());
      e.refs.reserve(g.members.size());
      for (const auto &c : g.members) {
        lookupKey.clear();
        lookupKey += c.provider;
        lookupKey += '\x1f';
        lookupKey += c.url;
        auto fit = allIndex.find(lookupKey);
        if (fit == allIndex.end()) continue;
        const Item &item = all[fit->second];
        e.items.push_back(item);
        e.refs.push_back(std::make_pair(c.provider, c.url));
        if (e.primary == 0) { e.primary = c.provider; e.primaryUrl = c.url; }
      }
      if (e.items.empty()) continue;
      // Stable id: reuse the previous id of any known member, so adding a
      // second provider never changes the logical id of an existing entry.
      const Entry *prev = nullptr;
      for (const auto &it : e.items) {
        auto pit = previousIdByUrl.find(it.url);
        if (pit == previousIdByUrl.end()) continue;
        auto fit = oldFirstById.find(pit->second);
        if (fit != oldFirstById.end()) {
          prev = &old[fit->second];
          e.id = prev->id;
          break;
        }
      }
      if (prev && !prev->primaryUrl.empty()) {
        // Keep the provider that is already on screen as primary.
        for (size_t k = 0; k < e.items.size(); ++k) {
          if (e.items[k].url != prev->primaryUrl || e.items[k].provider != prev->primary) continue;
          if (k != 0) std::swap(e.items[0], e.items[k]);
          e.primary = e.items[0].provider;
          e.primaryUrl = e.items[0].url;
          break;
        }
      }
      // Cover preservation: keep existing cover when entering from old entry.
      if (prev && !prev->cover.empty()) {
        e.cover = prev->cover;
        e.coverClaimed = prev->coverClaimed;
      } else {
        for (const auto &it : e.items)
          if (!it.cover.empty()) { e.cover = it.cover; break; }
      }
      if (prev && prev->items.size() < e.items.size()) ++metrics_.merges;
      // Count covers from extra providers that will not be downloaded.
      if (e.coverClaimed) {
        for (const auto &it : e.items)
          if (!it.cover.empty() && it.cover != e.cover) ++metrics_.coverDownloadsSaved;
      }
      nextIndices[e.id].push_back(next.size());
      next.push_back(std::move(e));
    }
    // Keep existing cards in place; only truly new entries are appended.
    {
      vector<Entry> ordered;
      ordered.reserve(next.size());
      vector<char> taken(next.size(), 0);
      for (const auto &oe : old) {
        auto nit = nextIndices.find(oe.id);
        if (nit == nextIndices.end()) continue;
        for (size_t idx : nit->second) {
          if (!taken[idx]) {
            ordered.push_back(std::move(next[idx]));
            taken[idx] = 1;
            break;
          }
        }
      }
      for (size_t i = 0; i < next.size(); ++i)
        if (!taken[i]) ordered.push_back(std::move(next[i]));
      next.swap(ordered);
    }
    entries_.swap(next);
    if (changes) {
      changes->clear();
      changes->reserve(entries_.size());
      for (size_t i = 0; i < entries_.size(); ++i) {
        Change ch;
        ch.index = (int)i;
        ch.id = entries_[i].id;
        auto it = oldIndex.find(ch.id);
        if (it == oldIndex.end()) ch.kind = Change::Added;
        else {
          const Entry &o = old[it->second];
          const Entry &n = entries_[i];
          bool same = o.refs == n.refs && o.cover == n.cover && o.title == n.title;
          ch.kind = same ? Change::Unchanged : Change::Updated;
        }
        changes->push_back(std::move(ch));
      }
    }
  }

  Lang lang_ = Lang::En;
  string query_;
  uint32_t generation_ = 0;
  uint64_t startMs_ = 0;
  bool active_ = false;
  bool finished_ = false;
  bool cancelled_ = false;
  map<char, vector<Item>> raw_;
  map<char, string> errors_;
  map<char, long> latency_;
  set<char> pending_, done_;
  vector<Entry> entries_;
  Metrics metrics_;
};

// Two provider URLs can represent the same work only inside one content
// language and across different providers. Used by the UI to trust pairs
// produced by the unified grouping without re-checking slugs.
inline bool CompatiblePair(const string &a, const string &b) {
  if (a.empty() || b.empty() || a == b) return false;
  if (!series(a, base(a)) || !series(b, base(b))) return false;
  const char pa = providerOf(a), pb = providerOf(b);
  if (pa == pb) return false;
  return locale::ProviderLang(pa) == locale::ProviderLang(pb);
}

// Only a successfully completed, empty search is a definitive no-result.
inline const char* EmptySearchKey(size_t planned,size_t failures,bool timedOut){
 if(planned==0)return "No se pudo iniciar la busqueda.";
 if(failures>=planned)return timedOut?"Tiempo agotado al buscar.":"Fallaron todas las fuentes.";
 if(failures||timedOut)return "Sin resultados en fuentes disponibles.";
 return "Sin resultados";
}

// Copies the unified entries into the original grid model without resetting
// the screen: result URLs keep their order, merges add/update alternates and
// covers in place and the selection stays on the same logical work.
// `covers`, `fallback` and `alts` are additive maps shared with the old UI.
inline bool SyncGridView(const UnifiedSearch &s, std::vector<string> &results,
                         map<string, string> &alts,
                         map<string, string> &covers,
                         map<string, string> &fallback, int &selection,
                         const string &anchorId) {
  std::vector<string> nr;
  nr.reserve(s.Entries().size());
  for (const auto &e : s.Entries()) {
    if (e.primaryUrl.empty()) continue;
    nr.push_back(e.primaryUrl);
  }
  map<string, string> na;
  for (const auto &e : s.Entries()) {
    if (e.primaryUrl.empty()) continue;
    const string &u = e.primaryUrl;
    string chosen = covers.count(u) && !covers[u].empty() ? covers[u] : e.cover;
    if (chosen.empty()) {
      for (const auto &it : e.items)
        if (!it.cover.empty()) { chosen = it.cover; break; }
      if (!chosen.empty()) chosen = chosen;
    }
    if (covers[u].empty() && !chosen.empty()) covers[u] = chosen;
    for (const auto &r : e.refs) {
      if (r.second == u) continue;
      na[u] = r.second;
      na[r.second] = u;
      // Restore the same valid cover for every verified reference of the work.
      if (!chosen.empty() && covers[r.second].empty()) covers[r.second] = chosen;
    }
    // Keep one valid alternate cover in case the primary image fails.
    for (const auto &it : e.items) {
      if (it.cover.empty() || it.cover == covers[u]) continue;
      if (fallback[u].empty()) fallback[u] = it.cover;
      break;
    }
  }
  bool changed = nr != results;
  if (changed) results.swap(nr);
  if (alts != na) { alts.swap(na); changed = true; }
  const int next = UnifiedSearch::ResolveAnchor(s.Entries(), anchorId, selection);
  if (next != selection) { selection = next; changed = true; }
  if (!s.Entries().empty() && selection >= (int)s.Entries().size())
    selection = (int)s.Entries().size() - 1;
  if (selection < 0) selection = 0;
  return changed;
}

} // namespace suni
} // namespace m3
