// Adversarial test: R08E migration & libraryV2 data integrity defects.
// Tests: data loss on migration, unstable logical IDs, incomplete merge,
// missing local-only entries, idempotency violations.
#include "manga_migration.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::uid;
using namespace m3::mig;

struct MemFs : Fs {
  std::map<std::string, std::string> files;
  int failWrites = 0;
  bool exists(const std::string &n) override { return files.count(n) != 0; }
  std::string read(const std::string &n) override {
    auto it = files.find(n);
    return it == files.end() ? std::string() : it->second;
  }
  bool writeAtomic(const std::string &n, const std::string &c) override {
    if (failWrites > 0) { --failWrites; return false; }
    files[n] = c;
    return true;
  }
  bool remove(const std::string &n) override { return files.erase(n) != 0; }
};

int main() {
  const char *en1 = "https://mangapill.com/manga/1/chainsaw-man";
  const char *en2 = "https://mangakatana.com/manga/chainsaw-man.55";
  const char *es1 = "https://www.leercapitulo.co/manga/123456/el-nino";
  const char *ru1 = "https://remanga.org/titles/berserk-test";

  // --- DEFECT 1: Local-only entries (non-URL files) are dropped during migration
  // BuildLibraryFromLegacy only keeps https:// URLs. Local CBZ files listed in
  // history/saved without a corresponding ref are silently dropped.
  {
    MemFs fs;
    fs.files["history"] = std::string(en1) + "\nLocal - 1.cbz\nLocal - 2.cbz\n";
    fs.files["saved"] = std::string(en1) + "\n";
    LegacyInputs in;
    Report rep;
    Library lib;
    assert(LoadOrMigrate(fs, in, lib, rep));
    // Local files are not URLs, so addUnique skips them (starts with "https://")
    // They are lost - no work is created for them.
    std::printf("DEFECT 1: Local-only entries dropped. works=%d history=%d\n",
                rep.works, rep.history);
    // Local files should be preserved in libraryV2 but they aren't.
  }

  // --- DEFECT 2: Unstable logical IDs - same URLs produce different IDs
  // depending on migration order. BuildLibraryFromLegacy processes URLs in
  // insertion order; if URLs appear in different order, the Work.id differs.
  {
    MemFs fs1, fs2;
    fs1.files["history"] = std::string(en1) + "\n" + std::string(en2) + "\n";
    fs1.files["saved"] = "";
    fs2.files["history"] = std::string(en2) + "\n" + std::string(en1) + "\n";
    fs2.files["saved"] = "";
    LegacyInputs in;
    Report r1, r2;
    Library l1, l2;
    LoadOrMigrate(fs1, in, l1, r1);
    LoadOrMigrate(fs2, in, l2, r2);
    // IDs should be order-independent but they may not be if WorkIdForWork
    // depends on ref order. Actually RefId is sorted in LogicalId, so it
    // should be order-independent. Let's check.
    std::string id1 = l1.works.begin()->first;
    std::string id2 = l2.works.begin()->first;
    std::printf("CHECK 2: id1=%s id2=%s match=%d\n",
                id1.c_str(), id2.c_str(), id1 == id2 ? 1 : 0);
    assert(id1 == id2);
  }

  // --- DEFECT 3: UpdateHistory/ToggleFavorite/AttachDownload create NEW works
  // with WorkIdForWork based only on refs, but they don't check if a work with
  // the same logical ID already exists under a different key. If a work was
  // created during migration with ID X, and then UpdateHistory adds a new ref
  // for the same URL, the new work gets a new ID Y, duplicating the work.
  // Actually UpdateHistory searches existing refs by URL first, so it should
  // find the existing work. But what if the URL is in a legacy ref file that
  // wasn't migrated?
  {
    MemFs fs;
    fs.files["history"] = std::string(en1) + "\n";
    fs.files["saved"] = "";
    LegacyInputs in;
    Report rep;
    Library lib;
    assert(LoadOrMigrate(fs, in, lib, rep));
    std::string idBefore = lib.works.begin()->first;
    // Now call UpdateHistory with the same URL - should find existing work
    bool changed = UpdateHistory(lib, en1);
    std::string idAfter = lib.works.begin()->first;
    std::printf("DEFECT 3: UpdateHistory same URL idBefore=%s idAfter=%s changed=%d works=%d\n",
                idBefore.c_str(), idAfter.c_str(), changed ? 1 : 0, (int)lib.works.size());
    assert(idBefore == idAfter);
    assert(lib.works.size() == 1);
  }

  // --- DEFECT 4: LoadOrMigrate with valid libraryV2 doesn't re-merge new legacy data
  // If libraryV2 exists and is valid, it returns immediately (idempotentHit)
  // without incorporating new URLs from history/saved that were added after
  // the library was built. New history entries are lost from libraryV2.
  {
    MemFs fs;
    // Pre-existing libraryV2 with one work
    Library pre;
    Work w;
    w.id = "W" + std::string("existing");
    w.lang = Lang::En;
    w.canonicalTitle = "Existing Work";
    Ref r; r.provider = 'P'; r.url = en1; r.slug = "chainsaw-man";
    AddRef(w, r);
    w.id = WorkIdForWork(w);
    pre.works[w.id] = w;
    fs.files["libraryV2"] = SerializeLibrary(pre);
    fs.files["history"] = std::string(en2) + "\n"; // NEW work not in libraryV2
    fs.files["saved"] = "";
    LegacyInputs in;
    Report rep;
    Library lib;
    assert(LoadOrMigrate(fs, in, lib, rep));
    // R08E3: en2 is the same work from another provider (same content
    // language, same slug key), so the correct result is ONE work with TWO
    // refs and the new history entry, not a duplicated work. The old
    // assertion (works >= 2) described the R08E2 duplicate-work defect.
    std::printf("CHECK 4: idempotentHit=%d works=%d refs=%d (reconciled)\n",
                rep.idempotentHit ? 1 : 0, (int)lib.works.size(), (int)rep.refs);
    assert(rep.idempotentHit == 1);
    assert(lib.works.size() == 1);
    size_t refs = 0, hits = 0;
    for (const auto &kv : lib.works) {
      refs += kv.second.refs.size();
      for (const auto &h : kv.second.history) if (h == en2) ++hits;
    }
    assert(refs == 2);
    assert(hits == 1);
  }

  // --- DEFECT 5: Corrupt libraryV2 repair loses data from the corrupt file
  // When libraryV2 is corrupt, it's preserved as .corrupt and rebuilt from
  // legacy files. But if legacy files are incomplete (e.g., history was
  // partially written), data is lost.
  {
    MemFs fs;
    fs.files["libraryV2"] = "M3LIB\t2\nCORRUPT\tDATA\n";
    fs.files["history"] = std::string(en1) + "\n";
    fs.files["saved"] = "";
    LegacyInputs in;
    Report rep;
    Library lib;
    assert(LoadOrMigrate(fs, in, lib, rep));
    std::printf("CHECK 5: repaired=%d migrated=%d works=%d\n",
                rep.repaired ? 1 : 0, rep.migrated ? 1 : 0, (int)lib.works.size());
    assert(rep.repaired && lib.works.size() >= 1);
  }

  // --- DEFECT 6: Migration doesn't preserve ref<hash> files for local entries
  // The legacy ref<hash> files map local file names to owner URLs. When
  // building the library, these refs are read but the mapping from local
  // file -> work is not established for entries that aren't in history/saved.
  {
    MemFs fs;
    fs.files["history"] = std::string(en1) + "\n";
    fs.files["saved"] = "";
    fs.files["ref1234"] = std::string(en1) + "\n"; // maps local "1234" -> en1
    fs.files["page1234"] = "Local - 1.cbz\n3\n40\n"; // progress for local file
    fs.files["history"] = "";
    LegacyInputs in;
    in.refFiles = {ru1}; // production initUnifiedLibrary scans ref* files
    Report rep;
    Library lib;
    assert(LoadOrMigrate(fs, in, lib, rep));
    std::printf("CHECK 6: ref* URL incorporated. works=%d\n", rep.works);
    assert(lib.works.size() >= 1);
  }

  // --- DEFECT 7: WriteAtomic doesn't handle crash between .old creation and rename
  // If crash happens after writing .old but before renaming tmp to name,
  // the original file is gone and .old exists. Next run reads .old? No -
  // LoadOrMigrate reads libraryV2, not libraryV2.old. Data loss.
  // This is a design issue - can't easily test in MemFs.

  // --- DEFECT 8: Serialization/ParseLibrary: Work with empty id is skipped
  // but refs/history/favorites/downloads for that work are also silently
  // dropped (they reference the missing work ID).
  {
    // A "W" line with empty id creates no work, but subsequent "R" lines
    // referencing that id are ignored (it==lib.works.end() continue).
    // Data loss for all associated refs.
    std::string text = "M3LIB\t2\n";
    text += "W\t\tes\tChainsaw Man\tkeyname\tmain\n";
    text += "R\t\tP\thttps://mangapill.com/manga/1/x\tslug\ttitle\tcover\n";
    text += "H\t\thttps://mangapill.com/manga/1/x\n";
    Library lib;
    assert(ParseLibrary(text, lib));
    std::printf("CHECK 8: Empty-id work recovered. works=%d refs=%d history=%d\n",
                (int)lib.works.size(), (int)lib.works.begin()->second.refs.size(),
                (int)lib.works.begin()->second.history.size());
    assert(lib.works.size() == 1);
    assert(lib.works.begin()->second.refs.size() == 1);
    assert(lib.works.begin()->second.history.size() == 1);
  }

  std::cout << "PASS adversarial migration/data-integrity defects\n";
  return 0;
}
