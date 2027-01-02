namespace m3 { namespace mig {
inline uid::Library BuildLibraryFromLegacyBefore(Lang uiFallback, const LegacyInputs &in,
                                           Report &report, const vector<string>* historyOverride=nullptr,
                                           const vector<string>* savedOverride=nullptr) {
  (void)uiFallback;
  const auto& history=historyOverride?*historyOverride:in.history;
  const auto& saved=savedOverride?*savedOverride:in.saved;
  uid::Library lib;
  vector<string> urls;
  auto addUnique = [&](const string &u) {
    if (u.empty() || !starts(u, "https://")) return;
    if (!series(u, base(u))) return;
    if (std::find(urls.begin(), urls.end(), u) == urls.end()) urls.push_back(u);
  };
  for (const auto &u : history) addUnique(u);
  for (const auto &u : saved) addUnique(u);
  for (const auto &kv : in.downloads) addUnique(kv.second);
  for (const auto &u : in.refFiles) addUnique(u);

  // Cluster by normalized slug key only when providers differ within the
  // same content language. More than two providers can never happen for the
  // fixed provider map, so any extra candidate stays ungrouped.
  map<string, vector<string>> byKey;
  for (const auto &u : urls) {
    const string k = grp::SeriesKey(u);
    if (k.empty()) continue;
    byKey[k].push_back(u);
  }
  set<string> placed;
  // First pass: deterministic order by original URL order.
  vector<string> primaries;
  for (const auto &u : urls) {
    if (placed.count(u)) continue;
    uid::Work w;
    w.lang = locale::ProviderLang(providerOf(u));
    w.normKey = grp::SeriesKey(u);
    w.canonicalTitle = uid::ProviderSlug(u);
    uid::Ref r;
    r.provider = providerOf(u);
    r.url = u;
    r.slug = uid::ProviderSlug(u);
    uid::AddRef(w, r);
    placed.insert(u);
    const auto &cluster = byKey[w.normKey];
    // Ambiguous cluster: more than one candidate from the same provider.
    // Never auto-merge such works; keep every candidate separate.
    map<char, int> providerCounts;
    for (const auto &x : cluster) providerCounts[providerOf(x)]++;
    bool ambiguous = false;
    for (const auto &kv : providerCounts) if (kv.second > 1) ambiguous = true;
    for (const auto &other : cluster) {
      if (ambiguous || other == u || placed.count(other)) continue;
      if (!grp::ReliableAlternate(u, other)) continue;
      if (providerCounts[providerOf(other)] != 1) continue;
      uid::Ref o;
      o.provider = providerOf(other);
      o.url = other;
      o.slug = uid::ProviderSlug(other);
      uid::AddRef(w, o);
      placed.insert(other);
    }
    w.id = uid::WorkIdForWork(w);
    lib.works[w.id] = w;
    primaries.push_back(w.id);
  }
  // Map each URL to its work id.
  auto findWork = [&](const string &url) -> string {
    for (const auto &kv : lib.works)
      for (const auto &r : kv.second.refs)
        if (r.url == url) return kv.first;
    return "";
  };
  for (const auto &u : history) {
    const string id = findWork(u);
    if (id.empty()) continue;
    auto &h = lib.works[id].history;
    h.erase(std::remove(h.begin(), h.end(), u), h.end());
    h.insert(h.begin(), u);
  }
  for (const auto &u : saved) {
    const string id = findWork(u);
    if (id.empty()) continue;
    auto &f = lib.works[id].favorites;
    if (std::find(f.begin(), f.end(), u) == f.end()) f.push_back(u);
  }
  for (size_t di = 0; di < in.downloads.size(); ++di) {
    const auto &kv = in.downloads[di];
    const string chapter = di < in.downloadChapters.size() ? in.downloadChapters[di] : "";
    if (kv.first.empty()) continue;
    // R08E3: an offline CBZ without URL stays accessible as its own local work.
    if (kv.second.empty() || !starts(kv.second, "https://")) {
      if (!DownloadKnown(lib, kv.first)) AttachLocalDownload(lib, kv.first, chapter);
      continue;
    }
    const string id = findWork(kv.second);
    if (id.empty()) continue;
    auto &d = lib.works[id];
    auto dit = std::find(d.downloads.begin(), d.downloads.end(), kv.first);
    if (dit == d.downloads.end()) {
      d.downloads.push_back(kv.first);
      d.downloadUrls.push_back(chapter);
    } else {
      const size_t idx = (size_t)(dit - d.downloads.begin());
      if (d.downloadUrls.size() <= idx) d.downloadUrls.resize(idx + 1);
      if (d.downloadUrls[idx].empty() && !chapter.empty()) d.downloadUrls[idx] = chapter;
    }
  }
  for (const auto &kv : lib.works) {
    report.works++;
    report.refs += (int)kv.second.refs.size();
    report.history += (int)kv.second.history.size();
    report.favorites += (int)kv.second.favorites.size();
    report.downloads += (int)kv.second.downloads.size();
  }
  return lib;
}
}}
