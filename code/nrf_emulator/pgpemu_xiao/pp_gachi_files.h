#pragma once
// Which save file of a pack is read, and how a save is replaced, so that a good save is
// never lost: not to a write cut short, not to a file that does not read, and not to a
// newer firmware writing its own layout over an older record.
//
// Files of a pack: /g-<id>.bin  the save
//                  /g-<id>.new  the save being written
//                  /g-<id>.bad  a save that did not read, set aside (.bd2: a later one)
//                  /g-<id>.v<n> the last record of an older layout n, kept for good
//
// Pure: no Arduino, no allocation. The file system is a function table, so host tests run
// all of it against memory.

#include <stddef.h>
#include <stdint.h>

struct PpSaveFs {
  bool (*exists)(void* ctx, const char* path);
  bool (*remove)(void* ctx, const char* path);
  bool (*rename)(void* ctx, const char* from, const char* to);   // `to` does not exist
  int (*read)(void* ctx, const char* path, uint8_t* out, size_t cap);   // bytes read, 0 or less: none
  bool (*write)(void* ctx, const char* path, const uint8_t* data, size_t n);   // a whole new file
  void* ctx;
};

// The layout version of a record that reads as a game of the pack; 0 when it does not read.
typedef uint8_t (*PpSaveCheck)(void* ctx, const char* packId, const uint8_t* record, size_t n);

// What happened, for the log.
enum : uint8_t {
  PP_SAVEFILE_PROMOTED = 1,        // only the .new was good: it is the .bin now
  PP_SAVEFILE_RENAME_FAILED = 2,   // a rename failed; the .new file was kept
  PP_SAVEFILE_SET_ASIDE = 4,       // a save that did not read was set aside
  PP_SAVEFILE_KEPT_OLD = 8         // an older layout's record was kept as .v<n>
};

// Reads the pack's save into `out`: the .bin, else the .new. Returns its length, 0 when
// there is none that reads; then a .bin that is there is set aside, never deleted.
// `version` is the record's layout version (0 with none).
size_t ppSaveFilesLoad(const PpSaveFs& fs, const char* packId, PpSaveCheck check, void* checkCtx, uint8_t* out,
                       size_t cap, uint8_t& version, uint8_t& notes);

// Replaces the pack's save with `record`. The record is whole on the .new file, and read
// back the same, before the .bin is touched. A .bin of an older layout than
// `currentVersion` is not deleted but kept as .v<n> (the first such record wins). False
// when the save was not replaced; the save that was there still reads.
// `scratch` holds at least n bytes.
bool ppSaveFilesStore(const PpSaveFs& fs, const char* packId, const uint8_t* record, size_t n,
                      uint8_t currentVersion, uint8_t* scratch, size_t scratchCap, uint8_t& notes);
