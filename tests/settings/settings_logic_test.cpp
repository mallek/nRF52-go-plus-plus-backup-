// Host tests for pp_settings_logic. Build + run from this folder (WSL or any g++):
//   g++ -std=c++17 -Wall -Wextra -Werror -I../../code/nrf_emulator/pgpemu_xiao
//       settings_logic_test.cpp ../../code/nrf_emulator/pgpemu_xiao/pp_settings_logic.cpp -o t
//   ./t

#include <cstdio>
#include <cstring>

#include "pp_settings_logic.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static void testDefaults()
{
  PpSettings d = ppSettingsDefaults();
  CHECK(d.animations == true);
  CHECK(d.pokegachi == false);
  CHECK(d.screenSleep == 1);
  CHECK(ppSettingsScreenSleepMs(d) == 30000);
}

static void testRoundTrip()
{
  PpSettings s = { false, true, 3, 1, "" };
  uint8_t buf[PP_SETTINGS_MAX_RECORD];
  size_t n = ppSettingsPack(s, buf, sizeof(buf));
  CHECK(n == 15);  // version, len=12, 4 fields, 8 pack bytes, checksum
  CHECK(buf[0] == PP_SETTINGS_VERSION);
  CHECK(buf[1] == 12);
  PpSettings out = ppSettingsDefaults();
  CHECK(ppSettingsUnpack(buf, n, out));
  CHECK(out.animations == false && out.pokegachi == true);
  CHECK(out.screenSleep == 3);
}

static void sealRecord(uint8_t* rec, size_t n)
{
  uint8_t sum = 0;
  for (size_t i = 0; i + 1 < n; ++i) {
    sum = static_cast<uint8_t>(sum + rec[i]);
  }
  rec[n - 1] = static_cast<uint8_t>(sum ^ 0xA5);
}

static void testPackIdRoundTrips()
{
  PpSettings s = ppSettingsDefaults();
  std::strcpy(s.pack, "standin");
  s.screenSleep = 2;
  uint8_t buf[PP_SETTINGS_MAX_RECORD];
  size_t n = ppSettingsPack(s, buf, sizeof(buf));
  CHECK(n == 15);
  PpSettings out = ppSettingsDefaults();
  CHECK(ppSettingsUnpack(buf, n, out));
  CHECK(std::strcmp(out.pack, "standin") == 0);
  CHECK(out.screenSleep == 2);
  // all 8 characters
  std::strcpy(s.pack, "ab12cd34");
  n = ppSettingsPack(s, buf, sizeof(buf));
  CHECK(ppSettingsUnpack(buf, n, out));
  CHECK(std::strcmp(out.pack, "ab12cd34") == 0);
  // a bad character anywhere drops the whole id, not just the tail
  std::strcpy(s.pack, "ab!cd");
  n = ppSettingsPack(s, buf, sizeof(buf));
  std::strcpy(out.pack, "junk");
  CHECK(ppSettingsUnpack(buf, n, out));
  CHECK(std::strcmp(out.pack, "") == 0);
}

static void testOlderRecordKeepsEmptyPack()
{
  uint8_t rec[6] = { PP_SETTINGS_VERSION, 3, 0, 1, 2, 0 };
  sealRecord(rec, sizeof(rec));
  PpSettings out = ppSettingsDefaults();
  std::strcpy(out.pack, "junk");
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.pack[0] == '\0');
  CHECK(out.pokegachi == true && out.screenSleep == 2);
}

static void testBadPackBytesBecomeEmpty()
{
  const uint8_t bad[3] = { 'A', 0x80, 'a' };
  for (int k = 0; k < 3; ++k) {
    PpSettings s = ppSettingsDefaults();
    s.pokegachi = true;
    s.screenSleep = 3;
    std::strcpy(s.pack, k < 2 ? "standin" : "ab");
    uint8_t buf[PP_SETTINGS_MAX_RECORD];
    size_t n = ppSettingsPack(s, buf, sizeof(buf));
    if (k < 2) {
      buf[2 + 3 + 2] = bad[k];       // a bad byte inside the id
    } else {
      buf[2 + 3 + 6] = 'x';          // a byte after the terminating zero
    }
    sealRecord(buf, n);
    PpSettings out = ppSettingsDefaults();
    std::strcpy(out.pack, "junk");
    CHECK(ppSettingsUnpack(buf, n, out));
    CHECK(out.pack[0] == '\0');
    CHECK(out.pokegachi == true && out.screenSleep == 3);
  }
}

static void testPackTooSmall()
{
  uint8_t buf[5];
  CHECK(ppSettingsPack(ppSettingsDefaults(), buf, sizeof(buf)) == 0);
}

static void testRejects()
{
  PpSettings s = { false, true, 0, 1, "" };
  uint8_t buf[PP_SETTINGS_MAX_RECORD];
  size_t n = ppSettingsPack(s, buf, sizeof(buf));
  PpSettings out = { false, true, 0, 1, "" };
  CHECK(!ppSettingsUnpack(buf, 0, out));  // empty file
  CHECK(out.animations == true && out.pokegachi == false);
  CHECK(!ppSettingsUnpack(buf, n - 1, out));  // truncated
  buf[n - 1] ^= 0x01;
  CHECK(!ppSettingsUnpack(buf, n, out));  // bad checksum
  buf[n - 1] ^= 0x01;
  buf[0] = PP_SETTINGS_VERSION + 1;
  CHECK(!ppSettingsUnpack(buf, n, out));  // wrong version
  uint8_t lie[4] = { PP_SETTINGS_VERSION, 200, 0, 0 };
  CHECK(!ppSettingsUnpack(lie, sizeof(lie), out));  // length byte past the data
}

static void testOlderShortRecord()
{
  // A record written when only `animations` existed.
  uint8_t rec[4] = { PP_SETTINGS_VERSION, 1, 0, 0 };
  rec[3] = static_cast<uint8_t>((rec[0] + rec[1] + rec[2]) ^ 0xA5);
  PpSettings out = { true, true, 0, 1, "" };
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.animations == false);
  CHECK(out.pokegachi == false);  // default for the missing field
}

static void testOutOfRangeFieldKeepsDefault()
{
  uint8_t rec[5] = { PP_SETTINGS_VERSION, 2, 7, 1, 0 };
  rec[4] = static_cast<uint8_t>((rec[0] + rec[1] + rec[2] + rec[3]) ^ 0xA5);
  PpSettings out = ppSettingsDefaults();
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.animations == true);  // 7 is not 0 or 1
  CHECK(out.pokegachi == true);
}

static void testScreenSleep()
{
  CHECK(PP_SCREEN_SLEEP_COUNT == 4);
  PpSettings s = ppSettingsDefaults();
  s.screenSleep = 0;
  CHECK(ppSettingsScreenSleepMs(s) == 10000);
  s.screenSleep = 2;
  CHECK(ppSettingsScreenSleepMs(s) == 60000);
  s.screenSleep = 3;
  CHECK(ppSettingsScreenSleepMs(s) == 120000);
  s.screenSleep = 200;  // a bad value in memory still gives a sane time
  CHECK(ppSettingsScreenSleepMs(s) == 30000);

  // A saved value past the last choice keeps the default.
  uint8_t rec[6] = { PP_SETTINGS_VERSION, 3, 1, 0, 9, 0 };
  rec[5] = static_cast<uint8_t>((rec[0] + rec[1] + rec[2] + rec[3] + rec[4]) ^ 0xA5);
  PpSettings out = ppSettingsDefaults();
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.screenSleep == 1);

  // A record saved by the first menu build (two fields) loads, with the
  // default screen sleep.
  uint8_t old[5] = { PP_SETTINGS_VERSION, 2, 0, 1, 0 };
  old[4] = static_cast<uint8_t>((old[0] + old[1] + old[2] + old[3]) ^ 0xA5);
  PpSettings out2 = { true, false, 3, 1, "" };
  CHECK(ppSettingsUnpack(old, sizeof(old), out2));
  CHECK(out2.animations == false && out2.pokegachi == true);
  CHECK(out2.screenSleep == 1);
}

// A record exactly as today's CLUE build writes it: version 1, payload length 11
// (three fields then the 8 pack id bytes), checksum. It must keep loading.
static uint8_t handChecksum(const uint8_t* b, size_t n)
{
  uint8_t sum = 0;
  for (size_t i = 0; i < n; ++i) {
    sum = static_cast<uint8_t>(sum + b[i]);
  }
  return static_cast<uint8_t>(sum ^ 0xA5);
}

static void testVersionOneRecordFromTheClueBuild()
{
  uint8_t rec[14] = { 1, 11, 0, 1, 2, 's', 'h', 'a', 'p', 'e', 's', 0, 0, 0 };
  rec[13] = handChecksum(rec, 13);
  PpSettings out = ppSettingsDefaults();
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.animations == false);
  CHECK(out.pokegachi == true);
  CHECK(out.screenSleep == 2);
  CHECK(out.backlight == 1);
  CHECK(std::strcmp(out.pack, "shapes") == 0);
}

static void testBacklight()
{
  PpSettings d = ppSettingsDefaults();
  CHECK(d.backlight == 1);
  CHECK(PP_BACKLIGHT_COUNT == 3);
  CHECK(ppSettingsBacklightLevel(d) == 130);
  for (uint8_t b = 0; b < PP_BACKLIGHT_COUNT; ++b) {
    PpSettings s = ppSettingsDefaults();
    s.backlight = b;
    std::strcpy(s.pack, "abc12");
    uint8_t buf[PP_SETTINGS_MAX_RECORD];
    size_t n = ppSettingsPack(s, buf, sizeof(buf));
    CHECK(n == 15);
    CHECK(buf[1] == 12);
    PpSettings out = ppSettingsDefaults();
    CHECK(ppSettingsUnpack(buf, n, out));
    CHECK(out.backlight == b);
    CHECK(std::strcmp(out.pack, "abc12") == 0);
    CHECK(out.screenSleep == 1);
  }
  PpSettings s = ppSettingsDefaults();
  s.backlight = 0;
  CHECK(ppSettingsBacklightLevel(s) == 40);
  s.backlight = 2;
  CHECK(ppSettingsBacklightLevel(s) == 255);
  s.backlight = 9;
  CHECK(ppSettingsBacklightLevel(s) == 130);
  // A saved backlight of 9 is refused: the default stays.
  uint8_t rec[15] = { PP_SETTINGS_VERSION, 12, 1, 0, 1, 9, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
  rec[14] = handChecksum(rec, 14);
  PpSettings out = { false, true, 3, 0, "" };
  CHECK(ppSettingsUnpack(rec, sizeof(rec), out));
  CHECK(out.backlight == 1);
  CHECK(out.animations == true);
}

int main()
{
  testDefaults();
  testRoundTrip();
  testPackIdRoundTrips();
  testOlderRecordKeepsEmptyPack();
  testBadPackBytesBecomeEmpty();
  testPackTooSmall();
  testRejects();
  testOlderShortRecord();
  testOutOfRangeFieldKeepsDefault();
  testScreenSleep();
  testVersionOneRecordFromTheClueBuild();
  testBacklight();
  if (failures == 0) {
    std::printf("settings_logic: all passed\n");
    return 0;
  }
  std::printf("settings_logic: %d failure(s)\n", failures);
  return 1;
}
