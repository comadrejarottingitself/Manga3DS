// R08E3 persistence fault injection. Real include/manga_migration.h with an
// in-memory Fs that injects open/write/truncate/remove failures.
#include "memfs.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace m3;
using namespace m3::mig;
using namespace m3::uid;
using namespace r08e3;

static const char *P_URL = "https://mangapill.com/manga/1/chainsaw-man";
static const char *K_URL = "https://mangakatana.com/manga/chainsaw-man.55";

static size_t WorkCount(const Library &l) { return l.works.size(); }

int main() {
  // 1. Backup write failure must abort the save and keep both files.
  {
    MemFs fs;
    std::vector<string> dummy;
    Report r;
    Library lib;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    const string good = fs.files["libraryV2"];
    fs.failWrite.insert("libraryV2.old");
    const bool hadOld = fs.files.count("libraryV2.old") != 0;
    bool saved = SaveLibrary(fs, lib); // unchanged content: no write needed
    assert(saved);
    // Force a real change with a failing backup target.
    Library other = lib;
    Work w;
    w.id = "Wextra";
    w.lang = Lang::En;
    Ref rr; rr.provider = 'K'; rr.url = K_URL; rr.slug = "chainsaw-man";
    AddRef(w, rr);
    w.id = WorkIdForWork(w);
    other.works[w.id] = w;
    saved = SaveLibrary(fs, other);
    assert(!saved);                          // real failure reported
    assert(fs.files["libraryV2"] == good);   // primary untouched
    assert((fs.files.count("libraryV2.old") != 0) == hadOld);
    std::printf("PASS backup-write failure keeps primary and reports false\n");
  }

  // 2. Primary write failure rolls back to the previous valid version.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    const string good = fs.files["libraryV2"];
    fs.failWriteTruncate.insert("libraryV2");
    Library changed = lib;
    Work w; w.id = "W2"; w.lang = Lang::En;
    Ref rr; rr.provider = 'K'; rr.url = K_URL; rr.slug = "chainsaw-man";
    AddRef(w, rr); w.id = WorkIdForWork(w);
    changed.works[w.id] = w;
    assert(!SaveLibrary(fs, changed));       // real failure reported
    // A persistent write fault can leave the primary unusable. The guarantee
    // is that the previous valid version survives as .old and is recovered.
    assert(fs.files["libraryV2.old"] == good);
    Library back;
    Report r2;
    assert(LoadOrMigrate(fs, in, back, r2));
    assert(WorkCount(back) == WorkCount(lib));
    std::printf("PASS primary write failure reported and backup keeps the data\n");
  }

  // 3. Empty primary (power cut) recovers the .old backup.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    const string good = fs.files["libraryV2"];
    const size_t works = WorkCount(lib);
    fs.files["libraryV2"] = "";
    fs.files["libraryV2.old"] = good;
    Library back;
    Report r2;
    assert(LoadOrMigrate(fs, in, back, r2));
    assert(WorkCount(back) == works);
    assert(r2.notes.find("recovered-old") != string::npos);
    std::printf("PASS empty primary recovered from .old\n");
  }

  // 4. Corrupt primary with valid .old: use the backup, do not rebuild empty.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    fs.files["libraryV2.old"] = fs.files["libraryV2"];
    fs.files["libraryV2"] = "M3LIB\t2\nW\tbroken\n";
    Library back;
    Report r2;
    assert(LoadOrMigrate(fs, in, back, r2));
    assert(WorkCount(back) == 1);
    assert(r2.repaired == true);
    assert(r2.notes.find("recovered-old") != string::npos);
    std::printf("PASS corrupt primary recovered from .old\n");
  }

  // 5. Two different corruptions are both preserved.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    fs.files["libraryV2"] = "M3LIB\t2\nW\tone\n";
    Library a; Report ra;
    assert(LoadOrMigrate(fs, in, a, ra));
    fs.files["libraryV2"] = "M3LIB\t2\nW\ttwo\n";
    Library b; Report rb;
    assert(LoadOrMigrate(fs, in, b, rb));
    assert(fs.files["libraryV2.corrupt"].find("one") != string::npos);
    assert(fs.files["libraryV2.corrupt.2"].find("two") != string::npos);
    std::printf("PASS distinct corruptions preserved\n");
  }

  // 6. Offline CBZ without URL stays accessible and stays idempotent.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    in.downloads.push_back(std::make_pair(string("Serie - 1.cbz"), string("")));
    in.downloadChapters.push_back("");
    assert(LoadOrMigrate(fs, in, lib, r));
    bool hasLocal = false;
    for (const auto &kv : lib.works) {
      for (const auto &d : kv.second.downloads)
        if (d == "Serie - 1.cbz") hasLocal = true;
    }
    assert(hasLocal);
    const string first = fs.files["libraryV2"];
    Library again;
    Report r2;
    assert(LoadOrMigrate(fs, in, again, r2));
    assert(fs.files["libraryV2"] == first); // idempotent, no duplicate
    size_t local = 0;
    for (const auto &kv : again.works)
      if (kv.first.rfind("Wlocal-", 0) == 0) ++local;
    assert(local == 1);
    std::printf("PASS offline CBZ preserved without URL\n");
  }

  // 7. A compatible ref for another provider attaches to the existing work.
  {
    MemFs fs;
    Library lib;
    Report r;
    LegacyInputs in;
    in.history.push_back(P_URL);
    assert(LoadOrMigrate(fs, in, lib, r));
    assert(WorkCount(lib) == 1);
    const string id = WorkForUrl(lib, K_URL);
    assert(!id.empty());
    assert(WorkCount(lib) == 1); // not a duplicate work
    size_t refs = 0;
    for (const auto &ref : lib.works[id].refs) { (void)ref; ++refs; }
    assert(refs == 2);
    std::printf("PASS compatible ref attaches to existing work\n");
  }

  // 8. Download keeps the chapter URL parallel to its file.
  {
    Library lib;
    const string id = WorkForUrl(lib, P_URL);
    const string chapter = "https://mangapill.com/chapters/1-7/series-chapter-7";
    AttachDownload(lib, "file.cbz", P_URL, chapter);
    auto &w = lib.works[id];
    assert(w.downloads.size() == 1 && w.downloadUrls.size() == 1);
    assert(w.downloadUrls[0] == chapter);
    AttachDownload(lib, "file.cbz", P_URL, "");
    assert(w.downloadUrls[0] == chapter); // empty never overwrites known URL
    std::printf("PASS download chapter metadata kept\n");
  }

  std::printf("PASS R08E3 persistence fault injection\n");
  return 0;
}
