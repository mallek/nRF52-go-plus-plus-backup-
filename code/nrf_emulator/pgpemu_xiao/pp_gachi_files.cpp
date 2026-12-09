#include "pp_gachi_files.h"

#include <stdio.h>
#include <string.h>

namespace {

constexpr size_t kPathLen = 24;

void pathFor(const char* packId, const char* ext, char* out)
{
  snprintf(out, kPathLen, "/g-%s.%s", packId, ext);
}

// One file read into `out` and checked. Its length, 0 when missing or not a record.
size_t readValid(const PpSaveFs& fs, const char* path, const char* packId, PpSaveCheck check, void* checkCtx,
                 uint8_t* out, size_t cap, uint8_t& version)
{
  const int n = fs.read(fs.ctx, path, out, cap);
  if (n <= 0) {
    return 0;
  }
  const uint8_t v = check(checkCtx, packId, out, static_cast<size_t>(n));
  if (v == 0) {
    return 0;
  }
  version = v;
  return static_cast<size_t>(n);
}

// A .bin that does not read goes to .bad. The first one set aside is never pushed out: a
// later one goes to .bd2.
void setAside(const PpSaveFs& fs, const char* packId, const char* binPath, uint8_t& notes)
{
  if (!fs.exists(fs.ctx, binPath)) {
    return;
  }
  char badPath[kPathLen];
  pathFor(packId, "bad", badPath);
  if (fs.exists(fs.ctx, badPath)) {
    pathFor(packId, "bd2", badPath);
    fs.remove(fs.ctx, badPath);
  }
  if (fs.rename(fs.ctx, binPath, badPath)) {
    notes = static_cast<uint8_t>(notes | PP_SAVEFILE_SET_ASIDE);
  } else {
    notes = static_cast<uint8_t>(notes | PP_SAVEFILE_RENAME_FAILED);
  }
}

}  // namespace

size_t ppSaveFilesLoad(const PpSaveFs& fs, const char* packId, PpSaveCheck check, void* checkCtx, uint8_t* out,
                       size_t cap, uint8_t& version, uint8_t& notes)
{
  version = 0;
  notes = 0;
  char binPath[kPathLen];
  char newPath[kPathLen];
  pathFor(packId, "bin", binPath);
  pathFor(packId, "new", newPath);
  size_t n = readValid(fs, binPath, packId, check, checkCtx, out, cap, version);
  if (n > 0) {
    return n;
  }
  n = readValid(fs, newPath, packId, check, checkCtx, out, cap, version);
  if (n > 0) {
    // Only the .new was good (a swap cut short, or a bad .bin): promote it, so the next
    // save cannot start by deleting the only good copy.
    setAside(fs, packId, binPath, notes);
    if (!fs.exists(fs.ctx, binPath) && fs.rename(fs.ctx, newPath, binPath)) {
      notes = static_cast<uint8_t>(notes | PP_SAVEFILE_PROMOTED);
    } else {
      notes = static_cast<uint8_t>(notes | PP_SAVEFILE_RENAME_FAILED);
    }
    return n;
  }
  // Nothing reads. What is there is kept out of the way of the fresh game's first save.
  setAside(fs, packId, binPath, notes);
  fs.remove(fs.ctx, newPath);
  return 0;
}

bool ppSaveFilesStore(const PpSaveFs& fs, const char* packId, const uint8_t* record, size_t n,
                      uint8_t currentVersion, uint8_t* scratch, size_t scratchCap, uint8_t& notes)
{
  notes = 0;
  if (n == 0 || n > scratchCap) {
    return false;
  }
  char binPath[kPathLen];
  char newPath[kPathLen];
  pathFor(packId, "bin", binPath);
  pathFor(packId, "new", newPath);
  // With no .bin, the .new may hold the last good save (an earlier swap was cut short):
  // make it the .bin before the .new is written over.
  if (!fs.exists(fs.ctx, binPath) && fs.exists(fs.ctx, newPath) && !fs.rename(fs.ctx, newPath, binPath)) {
    notes = static_cast<uint8_t>(notes | PP_SAVEFILE_RENAME_FAILED);
    return false;
  }
  fs.remove(fs.ctx, newPath);
  if (!fs.write(fs.ctx, newPath, record, n)) {
    fs.remove(fs.ctx, newPath);
    return false;
  }
  // Only a record that reads back the same replaces the save.
  const int got = fs.read(fs.ctx, newPath, scratch, scratchCap);
  if (got != static_cast<int>(n) || memcmp(scratch, record, n) != 0) {
    fs.remove(fs.ctx, newPath);
    return false;
  }
  // A .bin of an older layout is the only copy an older firmware can read: keep it.
  const int old = fs.read(fs.ctx, binPath, scratch, scratchCap);
  if (old > 0 && scratch[0] != 0 && scratch[0] < currentVersion) {
    char oldPath[kPathLen];
    char ext[8];
    snprintf(ext, sizeof(ext), "v%u", static_cast<unsigned>(scratch[0]));
    pathFor(packId, ext, oldPath);
    if (!fs.exists(fs.ctx, oldPath)) {
      if (!fs.rename(fs.ctx, binPath, oldPath)) {
        // It stays the save; the new record is dropped and tried again later.
        fs.remove(fs.ctx, newPath);
        notes = static_cast<uint8_t>(notes | PP_SAVEFILE_RENAME_FAILED);
        return false;
      }
      notes = static_cast<uint8_t>(notes | PP_SAVEFILE_KEPT_OLD);
    }
  }
  fs.remove(fs.ctx, binPath);
  if (!fs.rename(fs.ctx, newPath, binPath)) {
    notes = static_cast<uint8_t>(notes | PP_SAVEFILE_RENAME_FAILED);
    return false;
  }
  return true;
}
