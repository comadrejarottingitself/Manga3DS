// R08E unified identity, library serialization and migration fixtures.
#include "manga_migration.h"
#include <cassert>
#include <iostream>
#include <map>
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
  const char *es2 = "https://inmanga.com/ver/manga/el-nino/abcdefghijklmnopqrstuvwxyz";
  const char *ru1 = "https://remanga.org/titles/berserk-test";
  const char *ru2 = "https://mangalib.me/manga/berserk-test";

  // Stable per-provider identity, independent of title/cover/URL formatting.
  const std::string r1 = RefId('P', en1);
  assert(!r1.empty() && r1[0] == 'R' && r1[1] == 'P');
  assert(r1 == RefId('P', "https://mangapill.com/manga/1/chainsaw-man/"));
  assert(r1 != RefId('K', en2));
  assert(RefId('R', ru1) != RefId('M', ru2));
  assert(RefId('R', ru1) == RefId('R', "https://remanga.org/titles/berserk-test/"));
  // P slug is numeric but provider is part of the id, so no collision.
  assert(RefId('P', "https://mangapill.com/manga/1/a") !=
         RefId('P', "https://mangapill.com/manga/2/b"));

  // Logical identity deterministic for a set of refs, order independent.
  std::vector<std::string> idsA = {r1, RefId('K', en2)};
  std::vector<std::string> idsB = {RefId('K', en2), r1};
  assert(LogicalId(idsA, locale::Lang::En) == LogicalId(idsB, locale::Lang::En));
  assert(LogicalId(idsA, locale::Lang::En) != LogicalId(idsA, locale::Lang::Ru));
  assert(LogicalId({RefId('L', es1), RefId('I', es2)}, locale::Lang::Es)[1] == 'e');
  assert(LogicalId({RefId('R', ru1), RefId('M', ru2)}, locale::Lang::Ru)[1] == 'r');

  // Work keeps one ref per provider and both alternate references.
  Work w;
  w.lang = locale::Lang::En;
  Ref a; a.provider = 'P'; a.url = en1; a.slug = ProviderSlug(en1); a.title = "Chainsaw Man";
  Ref b; b.provider = 'K'; b.url = en2; b.slug = ProviderSlug(en2); b.title = "Chainsaw Man";
  assert(AddRef(w, a));
  assert(AddRef(w, b));
  assert(!AddRef(w, a)); // idempotent
  w.id = WorkIdForWork(w);
  w.canonicalTitle = "Chainsaw Man";

  // Serialization round-trip with Spanish and Cyrillic text and tabs.
  Library lib;
  lib.works[w.id] = w;
  Work ru;
  ru.lang = locale::Lang::Ru;
  ru.canonicalTitle = "\u0411\u0435\u0440\u0441\u0435\u0440\u043a\tTab";
  Ref rr; rr.provider = 'R'; rr.url = ru1; rr.slug = ProviderSlug(ru1);
  Ref rm; rm.provider = 'M'; rm.url = ru2; rm.slug = ProviderSlug(ru2);
  AddRef(ru, rr); AddRef(ru, rm);
  ru.history = {ru1, ru2};
  ru.favorites = {ru2};
  ru.downloads = {"Berserk - 1.cbz"};
  ru.downloadUrls = {""};
  ru.id = WorkIdForWork(ru);
  lib.works[ru.id] = ru;
  const std::string text = SerializeLibrary(lib);
  Library back;
  assert(ParseLibrary(text, back));
  assert(back.works.size() == 2);
  assert(back.works[w.id].refs.size() == 2);
  assert(back.works[w.id].refs[0].url == en1);
  assert(back.works[ru.id].canonicalTitle == "\u0411\u0435\u0440\u0441\u0435\u0440\u043a\tTab");
  assert(back.works[ru.id].history.size() == 2);
  assert(back.works[ru.id].favorites.size() == 1);
  assert(back.works[ru.id].downloads.size() == 1);
  // Malformed input is rejected.
  Library bad;
  assert(!ParseLibrary("M3LIB\t1\nW\tx\n", bad));
  assert(!ParseLibrary("garbage", bad));
  // R08E2: unknown records are preserved as skipped, valid records survive.
  vector<string> skipped;
  Library withUnknown;
  assert(ParseLibrary(text + "X\tbroken\n", withUnknown, &skipped));
  assert(skipped.size() == 1 && skipped[0] == "X\tbroken");
  assert(withUnknown.works.size() == lib.works.size());

  // ---- Migration from R08D / 0.1.1 legacy line files ----
  MemFs fs;
  fs.files["history"] = std::string(en1) + "\n" + std::string(en2) + "\n" +
                        std::string(es1) + "\n" + std::string(ru1) + "\n" +
                        std::string(ru2) + "\n" + "Local - 1.cbz\n";
  fs.files["saved"] = std::string(en1) + "\n" + std::string(en2) + "\n" +
                      std::string(es1) + "\n";
  fs.files["prefEn"] = "K\n";
  fs.files["language"] = "es\n";
  fs.files["contentLang"] = "ru\n";
  fs.files["page1234"] = "Online - x.cbz\n3\n40\n";
  fs.files["resume123"] = std::string(en1) + "\nSeries - 2.cbz\nchapter\n";
  fs.files["ref123"] = std::string(en1) + "\n";
  fs.files["feedR"] = std::string(ru1) + "\n";
  fs.files["libraryV2.new"] = "M3LIB\t2\nW\tpartial"; // interrupted before rename
  LegacyInputs in;
  Report rep;
  Library migrated;
  assert(LoadOrMigrate(fs, in, migrated, rep));
  assert(rep.migrated && !rep.idempotentHit);
  assert(rep.works == 3); // EN pair grouped, ES single, RU pair grouped
  assert(rep.favorites == 3);
  assert(rep.downloads == 0);
  // Original legacy files untouched and backed up once.
  assert(fs.read("prefEn") == "K\n" && fs.read("language") == "es\n");
  assert(fs.read("page1234") == "Online - x.cbz\n3\n40\n");
  assert(fs.exists("preR08E-history") && fs.read("preR08E-history") == fs.read("history"));
  assert(fs.exists("preR08E-saved"));
  // Interrupted temp ignored.
  assert(fs.read("libraryV2") == SerializeLibrary(migrated));
  // Every original URL is preserved in refs/history/favorites.
  auto hasUrl = [&](const std::string &u) {
    for (const auto &kv : migrated.works)
      for (const auto &r : kv.second.refs)
        if (r.url == u) return true;
    return false;
  };
  for (const char *u : {en1, en2, es1, ru1, ru2}) assert(hasUrl(u));
  // Grouped work keeps both provider references and both favorites.
  bool foundEn = false, foundRu = false;
  for (const auto &kv : migrated.works) {
    if (kv.second.lang == locale::Lang::En && kv.second.refs.size() == 2) {
      foundEn = kv.second.favorites.size() == 2 && kv.second.history.size() == 2;
    }
    if (kv.second.lang == locale::Lang::Ru && kv.second.refs.size() == 2)
      foundRu = true;
  }
  assert(foundEn && foundRu);
  // Ambiguous legacy favorites: two candidates of the same provider -> no group.
  {
    MemFs amb;
    amb.files["history"] = std::string(en1) + "\n" +
                           "https://mangapill.com/manga/2/chainsaw-man\n" + en2 + "\n";
    amb.files["saved"] = amb.files["history"];
    Library l2;
    Report r2;
    assert(LoadOrMigrate(amb, LegacyInputs(), l2, r2));
    assert(l2.works.size() == 3);
    (void)foundEn;
  }

  // Idempotent second run: same content, no rewrite/migration.
  const std::string before = fs.read("libraryV2");
  Report rep2;
  Library again;
  assert(LoadOrMigrate(fs, in, again, rep2));
  assert(rep2.idempotentHit && !rep2.migrated);
  assert(fs.read("libraryV2") == before);
  Report rep3;
  Library third;
  assert(LoadOrMigrate(fs, in, third, rep3));
  assert(fs.read("libraryV2") == before);

  // Corrupt unified file: preserved, legacy used to repair.
  fs.files["libraryV2"] = "M3LIB\t2\nBROKEN\tline\n";
  Report rep4;
  Library fixed;
  assert(LoadOrMigrate(fs, in, fixed, rep4));
  assert(rep4.repaired && rep4.migrated);
  assert(fs.exists("libraryV2.corrupt"));
  assert(fixed.works.size() == 3);
  assert(fs.exists("preR08E-history"));

  // Write failure leaves no valid library but never destroys originals.
  MemFs fail;
  fail.files["history"] = std::string(en1) + "\n";
  fail.files["saved"] = std::string(en1) + "\n";
  fail.failWrites = 3;
  Report rf;
  Library lf;
  assert(!LoadOrMigrate(fail, LegacyInputs(), lf, rf));
  assert(fail.read("history") == std::string(en1) + "\n");
  assert(fail.read("saved") == std::string(en1) + "\n");
  // Retry after the transient failure succeeds (recovery after interruption).
  Report rf2;
  assert(LoadOrMigrate(fail, LegacyInputs(), lf, rf2));
  assert(rf2.migrated && lf.works.size() == 1);

  // New history/favorites/download updates keep refs and are idempotent.
  Report rUpd;
  Library live;
  assert(LoadOrMigrate(fs, in, live, rUpd));
  assert(UpdateHistory(live, en1));
  const std::string wid = live.works.begin()->first;
  (void)wid;
  // find the work for en1/en2 group and attach a download without renaming.
  AttachDownload(live, "Series - 2.cbz", en1);
  bool hasDownload = false;
  for (const auto &kv : live.works)
    for (const auto &d : kv.second.downloads)
      if (d == "Series - 2.cbz") hasDownload = true;
  assert(hasDownload);
  assert(ToggleFavorite(live, es1)); // removes existing favorite
  bool esFav = true;
  for (const auto &kv : live.works)
    if (kv.second.lang == locale::Lang::Es)
      esFav = !kv.second.favorites.empty();
  assert(esFav == false);
  assert(SaveLibrary(fs, live));
  Report rFinal;
  Library finalLib;
  assert(LoadOrMigrate(fs, in, finalLib, rFinal));
  assert(rFinal.idempotentHit && finalLib.works.size() == live.works.size());

  std::cout << "PASS r08e unified identity, serialization and migration\n";
  return 0;
}
