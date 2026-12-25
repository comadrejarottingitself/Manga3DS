// R08E2 consolidated pure integration tests: providers, grouping, chapters,
// migration, covers, shared logical progress and adversarial cases.
#include "manga_grouping.h"
#include "manga_chapters.h"
#include "manga_migration.h"
#include "manga_search_unified.h"
#include "manga_shared_progress.h"
#include "manga_progress.h"
#include <cassert>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>
using namespace std;
using namespace m3;
using namespace m3::grp;
using namespace m3::locale;
using namespace m3::uid;
using namespace m3::mig;
using namespace m3::suni;

struct MemFs : Fs {
  map<string, string> files;
  bool exists(const string &n) override { return files.count(n) != 0; }
  string read(const string &n) override { return exists(n) ? files[n] : ""; }
  bool writeAtomic(const string &n, const string &c) override { files[n] = c; return true; }
  bool remove(const string &n) override { return files.erase(n) != 0; }
};

static Candidate C(char p, const string &url, const string &title,
                   const string &author = "", const string &year = "") {
  Candidate c;
  c.provider = p;
  c.url = url;
  c.title = title;
  c.author = author;
  c.year = year;
  return c;
}
static bool grouped(const GroupOutcome &o, char a, char b) {
  for (const auto &g : o.groups) {
    bool ha = false, hb = false;
    for (const auto &m : g.members) { if (m.provider == a) ha = true; if (m.provider == b) hb = true; }
    if (ha && hb) return true;
  }
  return false;
}
static prog::Record R(const string &w, const string &ch, char p,
                      const string &file, int page, int count,
                      unsigned long long stamp) {
  prog::Record r;
  r.workKey = w; r.chapterUrl = ch; r.provider = p; r.file = file;
  r.page = page; r.count = count; r.stamp = stamp; r.evidence = "test";
  return r;
}

int main() {
  // ---- 1. Provider keys and explicit bases (all six).
  assert(baseOfProvider('K') == K && baseOfProvider('P') == P);
  assert(baseOfProvider('L') == L && baseOfProvider('I') == I);
  assert(baseOfProvider('R') == RSITE && baseOfProvider('M') == MSITE);
  assert(providerOf("https://unknown.example/x") == 0);
  assert(providerOf(K + "/manga/x") == 'K' && providerOf(P + "/manga/1/x") == 'P');
  assert(providerOf(L + "/manga/a/b/") == 'L' && providerOf(I + "/ver/manga/x/y") == 'I');
  assert(providerOf(RSITE + "/titles/x") == 'R' && providerOf(MSITE + "/manga/x") == 'M');
  for (char p : {'K', 'P', 'L', 'I', 'R', 'M'})
    assert(providerOf(baseOfProvider(p)) == p);

  // ---- 2. Grouping: unique corroborated homonym, variants and ambiguity.
  {
    vector<Candidate> c = {
      C('P', P + "/manga/1/berserk", "Berserk", "Kentaro Miura", "1989"),
      C('P', P + "/manga/2/berserk", "Berserk", "Other Author", "2020"),
      C('K', K + "/manga/berserk.1", "Berserk", "Kentaro Miura", "1989"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    assert(grouped(o, 'P', 'K'));
    int merged = 0; for (const auto &g : o.groups) if (g.members.size() == 2) ++merged;
    assert(merged == 1 && o.groups.size() == 2);
    // Verify the merged group is the 1989 Miura ref, not the homonym.
    for (const auto &g : o.groups) if (g.members.size() == 2)
      for (const auto &m : g.members) assert(m.year == "1989");
  }
  {
    // Homonyms with identical metadata stay ambiguous (no arbitrary merge).
    vector<Candidate> c = {
      C('R', RSITE + "/titles/nana", "Nana", "", "2000"),
      C('R', RSITE + "/titles/nana-2", "Nana", "", "2000"),
      C('M', MSITE + "/manga/nana", "Nana", "", "2000"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    assert(!grouped(o, 'R', 'M') && o.rejected <= (int)c.size());
  }
  {
    // Clear one-to-one pair is grouped.
    vector<Candidate> c = {
      C('K', K + "/manga/nana.1", "NANA"),
      C('P', P + "/manga/10/nana", "Nana"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    assert(grouped(o, 'P', 'K') && o.groups.size() == 1 && o.rejected == 0);
  }
  {
    // Variants and cross-language are never merged.
    vector<Candidate> c = {
      C('P', P + "/manga/1/berserk", "Berserk"),
      C('K', K + "/manga/berserk-2.2", "Berserk II"),
      C('K', K + "/manga/berserk-remake.3", "Berserk Remake"),
      C('R', RSITE + "/titles/berserk", "Berserk"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    assert(!grouped(o, 'P', 'K') && !grouped(o, 'P', 'R'));
    for (const auto &g : o.groups) for (const auto &m : g.members) assert(m.provider != 'R');
  }
  {
    // Rejection metric never exceeds candidates with many duplicates.
    vector<Candidate> c;
    for (int i = 0; i < 5; ++i) c.push_back(C('R', RSITE + "/titles/nana-" + to_string(i), "Nana"));
    for (int i = 0; i < 3; ++i) c.push_back(C('M', MSITE + "/manga/nana-" + to_string(i), "Nana"));
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    assert(o.rejected <= (int)c.size());
    assert(o.groups.size() == c.size());
  }

  // ---- 3. Unified search: cover claim in production hook + refs covers.
  {
    UnifiedSearch s;
    unsigned long long t = 1000;
    s.Begin(Lang::En, "berserk", t);
    suni::Update u; u.kind = suni::Update::Results; u.provider = 'P'; u.generation = s.Generation();
    suni::Item a; a.provider = 'P'; a.url = P + "/manga/1/berserk"; a.title = "Berserk"; a.cover = "https://img/p.jpg";
    u.items = {a}; vector<suni::Change> ch; s.Apply(u, ++t, &ch);
    suni::Update u2 = u; u2.provider = 'K';
    suni::Item b = a; b.provider = 'K'; b.url = K + "/manga/berserk.1"; b.cover = "https://img/k.jpg";
    u2.items = {b}; s.Apply(u2, ++t, &ch);
    assert(s.Entries().size() == 1 && s.Entries()[0].refs.size() == 2);
    // Same call the production poll/finishLog hooks perform in search_ui.inc.
    assert(s.ClaimAllCovers() >= 1);
    assert(s.GetMetrics().coverDownloadsSaved >= 1);
    assert(s.ClaimAllCovers() == 0); // idempotent
    vector<string> results; map<string, string> alts, covers, fallback; int sel = 0;
    suni::SyncGridView(s, results, alts, covers, fallback, sel, s.Entries()[0].id);
    assert(results.size() == 1 && alts.count(b.url) && alts[b.url] == a.url);
    assert(covers[a.url] == "https://img/p.jpg" && covers[b.url] == "https://img/p.jpg");
    assert(fallback[a.url] == "https://img/k.jpg");
  }

  // ---- 4. Chapters: comma decimal, parts vs whole, ambiguity, specials.
  {
    assert(chap::NormalizeNumber("2,5") == "2.5"); // legitimate decimal comma
    assert(chap::Compare(chap::Parse("https://x/ch/2.5"), chap::Parse("https://x/ch/2,5")) == chap::Match::Same);
    const auto whole = chap::Parse(P + "/chapters/1-1/series-chapter-20");
    const auto part = chap::Parse(P + "/chapters/1-1/series-chapter-20", "Chapter 20 (1/2)");
    assert(part.part == 1 && part.parts == 2);
    assert(chap::Compare(part, whole) == chap::Match::Ambiguous);
    assert(chap::Compare(whole, part) == chap::Match::Ambiguous);
    vector<chap::Key> known = {whole};
    assert(chap::FindEquivalent(known, part) == -2); // ambiguous is not auto mapped
    assert(chap::Compare(chap::Parse(P + "/chapters/1-1/series-chapter-1"), chap::Parse(P + "/chapters/1-9/series-chapter-2")) == chap::Match::Different);
    vector<chap::Key> two = {chap::Parse(P + "/chapters/1-1/series-chapter-5"), chap::Parse(P + "/chapters/1-2/series-chapter-5")};
    assert(chap::FindEquivalent(two, chap::Parse(P + "/chapters/1-1/series-chapter-5")) == -2);
  }

  // ---- 5. Shared logical progress across providers, restarts and old marks.
  {
    const string work = "work-nana";
    const string rch = remangaChapterUrl("nana", "1", "100");
    const string mch = mangaLibChapterUrl("nana", "1", "1");
    vector<prog::Record> recs;
    // ReManga read to page 2 of 40; old bookmark in MangaLib at page 5/57.
    prog::Upsert(recs, R(work, rch, 'R', "Online - Nana R.cbz", 2, 40, 1000));
    auto sh = prog::FindLatest(recs, work, chap::Parse(mch));
    assert(sh.found && !sh.ambiguous && sh.rec.page == 2 && sh.rec.provider == 'R');
    prog::Choice c = prog::Decide(5, 57, 500, true, sh.rec); // local MangaLib old mark
    assert(c.valid && c.fromShared && c.page == 2 && c.count == 40);
    // Restart: serialize/parse preserves both providers and newest record.
    prog::Upsert(recs, R(work, mch, 'M', "Online - Nana M.cbz", 4, 40, 2000));
    string text = prog::Serialize(recs);
    vector<prog::Record> back; vector<string> bad;
    assert(prog::Parse(text, back, bad) && bad.empty() && back.size() == 2);
    sh = prog::FindLatest(back, work, chap::Parse(rch));
    assert(sh.found && sh.rec.provider == 'M' && sh.rec.page == 4);
    c = prog::Decide(2, 40, 1000, true, sh.rec);
    assert(c.fromShared && c.page == 4);
    // Advance in ReManga to page 7; newest wins over older MangaLib.
    prog::Upsert(back, R(work, rch, 'R', "Online - Nana R.cbz", 7, 40, 3000));
    sh = prog::FindLatest(back, work, chap::Parse(mch));
    assert(sh.rec.provider == 'R' && sh.rec.page == 7);
    c = prog::Decide(4, 40, 2000, true, sh.rec);
    assert(c.fromShared && c.page == 7);
    // Pagination difference: decision supplies old page/count; app asks user.
    assert(!usableBookmark19(30, 40, 60));
    assert(prog::MapApprox(30, 40, 60) == 45);
    assert(prog::MapApprox(39, 40, 60) < 60);
    // Equal stamps with different values are a conflict: no automatic restore.
    prog::Choice conflict = prog::Decide(2, 40, 5000, true, R(work, mch, 'M', "Online - M.cbz", 5, 40, 5000));
    assert(conflict.conflict && !conflict.valid);
    // Malformed progress lines are preserved for diagnosis.
    vector<prog::Record> parsed; vector<string> badLines;
    const string body = text.find("M3PROG\t1\n") == 0 ? text.substr(9) : text;
    assert(prog::Parse("M3PROG\t1\nbrokenline\n" + body, parsed, badLines));
    assert(badLines.size() == 1 && parsed.size() == back.size());
    // Ambiguous chapter parts are never selected automatically.
    prog::Record partRec = R(work, rch, 'R', "Online - R.cbz", 9, 40, 4000);
    partRec.chapterUrl = P + "/chapters/1-1/series-chapter-20";
    vector<prog::Record> amb = {partRec};
    auto ambLook = prog::FindLatest(amb, work, chap::Parse(P + "/chapters/1-1/series-chapter-20", "Chapter 20 (1/2)"));
    assert(!ambLook.found && !ambLook.ambiguous); // Compare Ambiguous -> not Same

    // English (P<->K) and Spanish (L<->I) pairs, both directions + restart.
    struct Pair { const char *work; string a, b; char pa, pb; };
    const Pair pairs[] = {
      {"work-en", P + "/chapters/1-1/series-chapter-20", K + "/manga/berserk.1/c20", 'P', 'K'},
      {"work-es", L + "/manga/123456/el-nino/20", I + "/ver/manga/el-nino/20/abcdef", 'L', 'I'},
    };
    for (const Pair &pr : pairs) {
      assert(chap::Compare(chap::Parse(pr.a), chap::Parse(pr.b)) == chap::Match::Same);
      vector<prog::Record> v;
      prog::Upsert(v, R(pr.work, pr.a, pr.pa, "Online - a.cbz", 3, 50, 1000));
      auto sa = prog::FindLatest(v, pr.work, chap::Parse(pr.b));
      assert(sa.found && !sa.ambiguous && sa.rec.provider == pr.pa && sa.rec.page == 3);
      prog::Upsert(v, R(pr.work, pr.b, pr.pb, "Online - b.cbz", 8, 50, 2000));
      auto sb = prog::FindLatest(v, pr.work, chap::Parse(pr.a));
      assert(sb.found && sb.rec.provider == pr.pb && sb.rec.page == 8);
      vector<prog::Record> rt; vector<string> rbad;
      assert(prog::Parse(prog::Serialize(v), rt, rbad) && rbad.empty());
      sb = prog::FindLatest(rt, pr.work, chap::Parse(pr.a));
      assert(sb.found && sb.rec.page == 8 && sb.rec.provider == pr.pb);
      prog::Choice keep = prog::Decide(3, 50, 1000, true, sb.rec);
      assert(keep.valid && keep.fromShared && keep.page == 8);
    }
  }

  // ---- 6. Migration and persistence: no loss, idempotency, reconciliation.
  {
    const string en1 = P + "/manga/1/berserk", en2 = P + "/manga/2/nana", en3 = K + "/manga/nana.2";
    const string ru1 = RSITE + "/titles/berserk";
    MemFs fs;
    fs.files["history"] = en1 + "\n" + en2 + "\nLocal - 1.cbz\n";
    fs.files["saved"] = en1 + "\n" + en2 + "\n";
    LegacyInputs in;
    in.history = {en1, en2, "Local - 1.cbz"};
    in.saved = {en1, en2};
    in.downloads.push_back({"Local - 1.cbz", en2});
    in.downloadChapters.push_back(P + "/chapters/2-10");
    in.refFiles = {ru1};
    Library lib; Report rep;
    assert(LoadOrMigrate(fs, in, lib, rep));
    assert(rep.migrated && rep.idempotentHit == false);
    assert(fs.exists("libraryV2") && lib.works.size() >= 3);
    // Download chapter URL preserved and owner associated (H-05).
    bool foundDl = false;
    for (const auto &kv : lib.works) {
      Work w = kv.second;
      for (size_t i = 0; i < w.downloads.size(); ++i) if (w.downloads[i] == "Local - 1.cbz") {
        foundDl = true;
        assert(i < w.downloadUrls.size() && w.downloadUrls[i] == P + "/chapters/2-10");
      }
    }
    assert(foundDl);
    // ref* URL produced a work (H-04).
    bool foundRef = false;
    for (const auto &kv : lib.works) for (const auto &r : kv.second.refs) if (r.url == ru1) foundRef = true;
    assert(foundRef);
    // No duplicate works after repeated migration.
    Library again; Report rep2; LegacyInputs empty;
    assert(LoadOrMigrate(fs, empty, again, rep2));
    assert(rep2.idempotentHit && again.works.size() == lib.works.size());
    // New legacy entry added after migration is adopted (H-03).
    LegacyInputs in3; in3.history = {en3}; in3.saved = {en3};
    Library lib3; Report rep3;
    assert(LoadOrMigrate(fs, in3, lib3, rep3));
    bool foundNew = false, inHistory = false, inFav = false;
    for (const auto &kv : lib3.works) {
      for (const auto &r : kv.second.refs) if (r.url == en3) foundNew = true;
      for (const auto &u : kv.second.history) if (u == en3) inHistory = true;
      for (const auto &u : kv.second.favorites) if (u == en3) inFav = true;
    }
    assert(foundNew && inHistory && inFav);
    // Deleted favorite is not resurrected when app removed it from library
    // and legacy saved list also no longer has it.
    fs.files["saved"] = en1 + "\n";
    Library libDel = lib3;
    ToggleFavorite(libDel, en3); // removes it (works via libraryFavorite)
    assert(SaveLibrary(fs, libDel));
    LegacyInputs inRemoved; inRemoved.history = {en1}; inRemoved.saved = {en1};
    Library libR; Report repR;
    assert(LoadOrMigrate(fs, inRemoved, libR, repR));
    bool en3Back = false;
    for (const auto &kv : libR.works) for (const auto &u : kv.second.favorites) if (u == en3) en3Back = true;
    assert(!en3Back);
  }
  {
    // Empty-id W preserves refs/history/favorites/downloads (M-04).
    string text = "M3LIB\t2\n";
    text += "W\t\tes\tChainsaw Man\tkeyname\tmain\n";
    text += string("R\t\tP\t") + P + "/manga/1/x\tslug\ttitle\tcover\n";
    text += string("H\t\t") + P + "/manga/1/x\n";
    text += string("F\t\t") + P + "/manga/1/x\n";
    text += string("D\t\t") + "file.cbz" + "\t" + P + "/chapters/1-1\n";
    Library lib;
    assert(ParseLibrary(text, lib));
    assert(lib.works.size() == 1);
    const Work &w = lib.works.begin()->second;
    assert(w.refs.size() == 1 && w.history.size() == 1 && w.favorites.size() == 1);
    assert(w.downloads.size() == 1 && w.downloadUrls.size() == 1 &&
           w.downloadUrls[0] == P + "/chapters/1-1");
  }
  {
    // Unknown lines are skipped and reported, not destructive.
    Library good; assert(ParseLibrary(SerializeLibrary(Library()), good));
    string text = SerializeLibrary(Library()) + "Z\tfuture-record\n";
    Library out; vector<string> skipped;
    assert(ParseLibrary(text, out, &skipped) && skipped.size() == 1);
  }
  {
    // Corrupt library is backed up and rebuilt from legacy.
    MemFs fs;
    fs.files["libraryV2"] = "M3LIB\t2\nW\tbroken\n";
    fs.files["history"] = string(P) + "/manga/1/x\n";
    LegacyInputs in; Library lib; Report rep;
    assert(LoadOrMigrate(fs, in, lib, rep));
    assert(rep.repaired && fs.exists("libraryV2.corrupt") && lib.works.size() == 1);
  }
  {
    // AttachDownload records chapter URL; UpdateHistory does not duplicate work.
    Library lib;
    const string u = P + "/manga/1/x";
    assert(UpdateHistory(lib, u));
    const string id = lib.works.begin()->first;
    assert(UpdateHistory(lib, u) == false && lib.works.size() == 1 && lib.works.begin()->first == id);
    AttachDownload(lib, "file.cbz", u, P + "/chapters/1-7");
    const Work &w = lib.works.begin()->second;
    assert(w.downloads.size() == 1 && w.downloadUrls[0] == P + "/chapters/1-7");
  }

  cout << "PASS R08E2 platform (providers, grouping, covers, chapters, progress, migration)\n";
  return 0;
}
