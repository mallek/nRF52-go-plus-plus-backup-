// Host tests for pp_gachi_files (which save file is read, and how one is replaced). Run from tests/gachi:
//   bash tests/run.sh gachifiles
// The file system is a map in memory, with failures that can be switched on.

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "pp_gachi_files.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

typedef std::vector<uint8_t> Bytes;

struct FakeFs {
  std::map<std::string, Bytes> files;
  int failRenameAt = -1;     // the n-th rename fails (from 0)
  int renames = 0;
  bool failWrite = false;
  bool corruptWrite = false; // what is written differs from what was asked
  int writes = 0;
};

static bool fsExists(void* ctx, const char* path) {
  return static_cast<FakeFs*>(ctx)->files.count(path) != 0;
}

static bool fsRemove(void* ctx, const char* path) {
  return static_cast<FakeFs*>(ctx)->files.erase(path) != 0;
}

static bool fsRename(void* ctx, const char* from, const char* to) {
  FakeFs* f = static_cast<FakeFs*>(ctx);
  if (f->renames++ == f->failRenameAt || f->files.count(from) == 0 || f->files.count(to) != 0) {
    return false;
  }
  f->files[to] = f->files[from];
  f->files.erase(from);
  return true;
}

static int fsRead(void* ctx, const char* path, uint8_t* out, size_t cap) {
  FakeFs* f = static_cast<FakeFs*>(ctx);
  auto it = f->files.find(path);
  if (it == f->files.end()) {
    return -1;
  }
  size_t n = it->second.size() < cap ? it->second.size() : cap;
  std::memcpy(out, it->second.data(), n);
  return static_cast<int>(n);
}

static bool fsWrite(void* ctx, const char* path, const uint8_t* data, size_t n) {
  FakeFs* f = static_cast<FakeFs*>(ctx);
  ++f->writes;
  if (f->failWrite) {
    return false;
  }
  Bytes b(data, data + n);
  if (f->corruptWrite && n > 0) {
    b[n - 1] ^= 1;
  }
  f->files[path] = b;
  return true;
}

static PpSaveFs fsOf(FakeFs& f) {
  PpSaveFs fs;
  fs.exists = fsExists;
  fs.remove = fsRemove;
  fs.rename = fsRename;
  fs.read = fsRead;
  fs.write = fsWrite;
  fs.ctx = &f;
  return fs;
}

// A record here is its version, the letter K, then anything. Anything else does not read.
static uint8_t checkRecord(void*, const char*, const uint8_t* rec, size_t n) {
  return (n >= 2 && rec[1] == 'K' && (rec[0] == 2 || rec[0] == 3)) ? rec[0] : 0;
}

static Bytes rec(uint8_t version, const char* body) {
  Bytes b;
  b.push_back(version);
  b.push_back('K');
  for (const char* p = body; *p != 0; ++p) {
    b.push_back(static_cast<uint8_t>(*p));
  }
  return b;
}

static const Bytes kJunk = {9, 9, 9, 9};
static const uint8_t kNow = 3;

static size_t load(FakeFs& f, Bytes& out, uint8_t& version, uint8_t& notes) {
  uint8_t buf[64];
  PpSaveFs fs = fsOf(f);
  size_t n = ppSaveFilesLoad(fs, "pk", checkRecord, nullptr, buf, sizeof(buf), version, notes);
  out.assign(buf, buf + n);
  return n;
}

static bool store(FakeFs& f, const Bytes& r, uint8_t& notes) {
  uint8_t scratch[64];
  PpSaveFs fs = fsOf(f);
  return ppSaveFilesStore(fs, "pk", r.data(), r.size(), kNow, scratch, sizeof(scratch), notes);
}

static void testLoad() {
  Bytes out;
  uint8_t version = 9;
  uint8_t notes = 9;
  {
    FakeFs f;
    CHECK(load(f, out, version, notes) == 0 && version == 0 && notes == 0 && f.files.empty());
  }
  {
    FakeFs f;
    f.files["/g-pk.bin"] = rec(3, "good");
    f.files["/g-pk.new"] = rec(3, "other");
    CHECK(load(f, out, version, notes) > 0 && out == rec(3, "good") && version == 3 && notes == 0);
    CHECK(f.files.size() == 2);   // a readable .bin: nothing is touched
  }
  {
    // A bad .bin and a good .new (a swap cut short): the .new is read and made the .bin.
    FakeFs f;
    f.files["/g-pk.bin"] = kJunk;
    f.files["/g-pk.new"] = rec(3, "newer");
    CHECK(load(f, out, version, notes) > 0 && out == rec(3, "newer") && version == 3);
    CHECK((notes & PP_SAVEFILE_PROMOTED) != 0 && (notes & PP_SAVEFILE_SET_ASIDE) != 0);
    CHECK(f.files.size() == 2 && f.files["/g-pk.bin"] == rec(3, "newer") && f.files["/g-pk.bad"] == kJunk);
  }
  {
    // Only a .new (power cut between the remove and the rename).
    FakeFs f;
    f.files["/g-pk.new"] = rec(3, "newer");
    CHECK(load(f, out, version, notes) > 0 && out == rec(3, "newer"));
    CHECK(f.files.size() == 1 && f.files.count("/g-pk.bin") == 1);
    // And when that rename fails the record is still read, and the .new kept.
    FakeFs g;
    g.files["/g-pk.new"] = rec(3, "newer");
    g.failRenameAt = 0;
    CHECK(load(g, out, version, notes) > 0 && out == rec(3, "newer") && (notes & PP_SAVEFILE_RENAME_FAILED) != 0);
    CHECK(g.files.count("/g-pk.new") == 1);
  }
  {
    // Neither reads: the .bin is set aside, never deleted, and a fresh game starts.
    FakeFs f;
    f.files["/g-pk.bin"] = kJunk;
    CHECK(load(f, out, version, notes) == 0 && version == 0 && (notes & PP_SAVEFILE_SET_ASIDE) != 0);
    CHECK(f.files.count("/g-pk.bin") == 0 && f.files["/g-pk.bad"] == kJunk);
    // The fresh game is saved: the set-aside file is still there.
    CHECK(store(f, rec(3, "fresh"), notes));
    CHECK(f.files["/g-pk.bin"] == rec(3, "fresh") && f.files["/g-pk.bad"] == kJunk);
    // A later unreadable save does not push the first one out.
    f.files["/g-pk.bin"] = {7, 7};
    CHECK(load(f, out, version, notes) == 0);
    CHECK(f.files["/g-pk.bad"] == kJunk);
    CHECK(f.files.count("/g-pk.bin") == 0 && f.files["/g-pk.bd2"] == Bytes({7, 7}));
  }
  {
    // An older record reads, and says it is older. Reading changes nothing on flash.
    FakeFs f;
    f.files["/g-pk.bin"] = rec(2, "old");
    CHECK(load(f, out, version, notes) > 0 && out == rec(2, "old") && version == 2 && notes == 0);
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(2, "old"));
  }
}

static void testStore() {
  uint8_t notes = 9;
  {
    FakeFs f;
    CHECK(store(f, rec(3, "one"), notes) && notes == 0);
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(3, "one"));
    CHECK(store(f, rec(3, "two"), notes));
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(3, "two"));
  }
  {
    // The write fails, or does not read back the same: the old save stays.
    FakeFs f;
    f.files["/g-pk.bin"] = rec(3, "one");
    f.failWrite = true;
    CHECK(!store(f, rec(3, "two"), notes));
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(3, "one"));
    f.failWrite = false;
    f.corruptWrite = true;
    CHECK(!store(f, rec(3, "two"), notes));
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(3, "one"));
  }
  {
    // With no .bin, a .new may be the last good save: it becomes the .bin before it is written over.
    FakeFs f;
    f.files["/g-pk.new"] = rec(3, "last");
    f.failWrite = true;
    CHECK(!store(f, rec(3, "two"), notes));
    CHECK(f.files.size() == 1 && f.files["/g-pk.bin"] == rec(3, "last"));
    // And if that rename fails nothing is written at all.
    FakeFs g;
    g.files["/g-pk.new"] = rec(3, "last");
    g.failRenameAt = 0;
    CHECK(!store(g, rec(3, "two"), notes) && g.writes == 0);
    CHECK(g.files.size() == 1 && g.files["/g-pk.new"] == rec(3, "last"));
  }
  {
    // The final rename fails: the new record is on the .new, and a load finds it.
    FakeFs f;
    f.files["/g-pk.bin"] = rec(3, "one");
    f.failRenameAt = 0;
    CHECK(!store(f, rec(3, "two"), notes) && (notes & PP_SAVEFILE_RENAME_FAILED) != 0);
    Bytes out;
    uint8_t version = 0;
    f.failRenameAt = -1;
    CHECK(load(f, out, version, notes) > 0 && out == rec(3, "two"));
  }
}

// The first save over an older record keeps that record, for good.
static void testOlderRecordIsKept() {
  uint8_t notes = 9;
  FakeFs f;
  f.files["/g-pk.bin"] = rec(2, "old");
  CHECK(store(f, rec(3, "conv"), notes) && (notes & PP_SAVEFILE_KEPT_OLD) != 0);
  CHECK(f.files["/g-pk.bin"] == rec(3, "conv") && f.files["/g-pk.v2"] == rec(2, "old"));
  CHECK(f.files.size() == 2);
  CHECK(store(f, rec(3, "later"), notes) && (notes & PP_SAVEFILE_KEPT_OLD) == 0);
  CHECK(f.files["/g-pk.bin"] == rec(3, "later") && f.files["/g-pk.v2"] == rec(2, "old"));
  // An older record turning up again never replaces the one already kept.
  f.files["/g-pk.bin"] = rec(2, "again");
  CHECK(store(f, rec(3, "conv2"), notes));
  CHECK(f.files["/g-pk.bin"] == rec(3, "conv2") && f.files["/g-pk.v2"] == rec(2, "old"));

  // The old record cannot be moved aside: the save is refused and the old record stays the save.
  FakeFs g;
  g.files["/g-pk.bin"] = rec(2, "old");
  g.failRenameAt = 0;
  CHECK(!store(g, rec(3, "conv"), notes));
  Bytes out;
  uint8_t version = 0;
  g.failRenameAt = -1;
  g.files.erase("/g-pk.new");   // as after a restart whose load prefers the readable .bin
  CHECK(load(g, out, version, notes) > 0 && out == rec(2, "old") && version == 2);

  // Power lost right after the old record was moved aside: the new one is on the .new.
  FakeFs h;
  h.files["/g-pk.bin"] = rec(2, "old");
  h.failRenameAt = 1;
  CHECK(!store(h, rec(3, "conv"), notes));
  h.failRenameAt = -1;
  CHECK(h.files["/g-pk.v2"] == rec(2, "old"));
  CHECK(load(h, out, version, notes) > 0 && out == rec(3, "conv") && version == 3);
}

int main() {
  testLoad();
  testStore();
  testOlderRecordIsKept();
  if (failures == 0) {
    std::printf("gachi_files: all passed\n");
    return 0;
  }
  std::printf("gachi_files: %d failure(s)\n", failures);
  return 1;
}
