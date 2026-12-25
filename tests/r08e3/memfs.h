// R08E3 in-memory Fs with deterministic fault injection.
// Exercises the real migration/persistence headers, not a simplified model.
#pragma once
#include "manga_migration.h"
#include <map>
#include <set>
#include <string>

namespace r08e3 {
using std::map;
using std::set;
using std::string;

struct MemFs : m3::mig::Fs {
  map<string, string> files;
  set<string> failWrite;          // writeAtomic returns false, target untouched
  set<string> failWriteTruncate;  // target truncated, then returns false
  set<string> failRemove;         // remove() fails
  int writes = 0;
  int removes = 0;

  bool exists(const string &n) override { return files.count(n) != 0; }
  string read(const string &n) override {
    auto it = files.find(n);
    return it == files.end() ? string() : it->second;
  }
  bool writeAtomic(const string &n, const string &c) override {
    ++writes;
    if (failWriteTruncate.count(n)) {
      files[n] = c.substr(0, c.size() / 2);
      return false;
    }
    if (failWrite.count(n)) return false;
    files[n] = c;
    return true;
  }
  bool remove(const string &n) override {
    ++removes;
    if (failRemove.count(n)) return false;
    files.erase(n);
    return true;
  }
};

} // namespace r08e3
