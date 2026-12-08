#include "pp_gachi_art.h"

#include "pp_gachi_roles.h"

namespace {

constexpr uint16_t kMajor = 2;
constexpr uint8_t kTooWide = 0x80;   // in PpArtAnim.flags: taken out by ppArtLimitReach

uint16_t rd16(const uint8_t* b)
{
  return static_cast<uint16_t>(b[0] | (b[1] << 8));
}

uint32_t rd32(const uint8_t* b)
{
  return static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) | (static_cast<uint32_t>(b[2]) << 16) |
         (static_cast<uint32_t>(b[3]) << 24);
}

bool inside(uint32_t off, uint64_t len, uint32_t total)
{
  return static_cast<uint64_t>(off) + len <= total;
}

bool readAt(const PpPackSource& src, uint32_t off, void* out, uint32_t len)
{
  if (src.read == nullptr || !inside(off, len, src.length)) {
    return false;
  }
  return src.read(src.ctx, off, out, len);
}

void copyText(char* out, const uint8_t* in, uint8_t max)
{
  uint8_t n = 0;
  while (n < max && in[n] != 0) {
    out[n] = static_cast<char>(in[n]);
    ++n;
  }
  out[n] = 0;
}

// A role nothing plays goes to the first animation whose rule offers to stand in.
void fillEmptyPools(PpArt& art)
{
  for (uint8_t role = 0; role < PP_ROLE_COUNT; ++role) {
    bool filled = false;
    for (uint8_t i = 0; i < art.animCount && !filled; ++i) {
      filled = ((art.anim[i].roles >> role) & 1u) != 0;
    }
    for (uint8_t i = 0; i < art.animCount && !filled; ++i) {
      const PpAnimRule* rule = ppAnimRule(art.anim[i].name);
      const PpArtAnim& a = art.anim[i];
      // Not one the reach limit took out.
      if (rule != nullptr && ((rule->fallback >> role) & 1u) != 0 && (a.flags & kTooWide) == 0) {
        art.anim[i].roles |= 1u << role;
        filled = true;
      }
    }
  }
}

}  // namespace

void ppArtClear(PpArt& out)
{
  out = PpArt();
  out.ok = false;
}

PpArtError ppArtReadId(const PpPackSource& src, PpArtId& out)
{
  out = PpArtId();
  uint8_t h[32];
  if (src.length < PP_ART_HEADER_SIZE) {
    return PP_ART_TOO_SHORT;
  }
  if (!readAt(src, 0, h, sizeof(h))) {
    return PP_ART_READ_FAILED;
  }
  if (h[0] != 'P' || h[1] != 'G' || h[2] != 'A' || h[3] != 'R') {
    return PP_ART_BAD_MAGIC;
  }
  if (rd16(h + 4) != kMajor) {
    return PP_ART_TOO_NEW;
  }
  const uint32_t length = rd32(h + 8);
  if (length < PP_ART_HEADER_SIZE || length > src.length || length > PP_ART_MAX_FILE) {
    return PP_ART_BAD_LENGTH;
  }
  copyText(out.set, h + 16, PP_ART_SET_MAX);
  out.number = rd16(h + 24);
  out.shiny = h[26] != 0;
  out.length = length;
  out.crc = rd32(h + 12);
  if (out.set[0] == 0 || h[27] == 0 || h[27] > PP_ART_MAX_ANIMS) {
    return PP_ART_BAD_LAYOUT;
  }
  return PP_ART_OK;
}

bool ppArtSameId(const PpArtId& a, const PpArtId& b)
{
  if (a.number != b.number || a.shiny != b.shiny || a.length != b.length || a.crc != b.crc) {
    return false;
  }
  for (uint8_t i = 0; i <= PP_ART_SET_MAX; ++i) {
    if (a.set[i] != b.set[i]) {
      return false;
    }
    if (a.set[i] == 0) {
      break;
    }
  }
  return true;
}

PpArtError ppArtOpen(const PpPackSource& src, PpArt& out)
{
  ppArtClear(out);
  PpArtId id;
  PpArtError e = ppArtReadId(src, id);
  if (e != PP_ART_OK) {
    return e;
  }
  uint8_t h[PP_ART_HEADER_SIZE];
  if (!readAt(src, 0, h, sizeof(h))) {
    return PP_ART_READ_FAILED;
  }
  const uint8_t count = h[27];
  if (!inside(PP_ART_HEADER_SIZE, static_cast<uint64_t>(count) * PP_ART_ANIM_REC, id.length)) {
    return PP_ART_BAD_LAYOUT;
  }
  for (uint8_t i = 0; i < 16; ++i) {
    out.palette[i] = rd16(h + 32 + 2 * i);
  }
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t r[PP_ART_ANIM_REC];
    if (!readAt(src, PP_ART_HEADER_SIZE + PP_ART_ANIM_REC * i, r, sizeof(r))) {
      ppArtClear(out);
      return PP_ART_READ_FAILED;
    }
    PpArtAnim& a = out.anim[i];
    copyText(a.name, r, PP_ART_NAME_MAX);
    a.facings = r[16];
    a.frames = r[17];
    a.w = r[18];
    a.h = r[19];
    a.originX = static_cast<int8_t>(r[20]);
    a.baseline = r[21];
    const PpAnimRule* rule = ppAnimRule(a.name);
    a.roles = rule != nullptr ? rule->roles : 0;
    a.holdMs = rule != nullptr ? rule->holdMs : 0;
    a.flags = rule != nullptr ? rule->flags : 0;
    a.msAt = rd32(r + 24);
    a.pixAt = rd32(r + 28);
    const bool shape = (a.facings == 1 || a.facings == PP_FACING_COUNT) && a.frames >= 1 &&
                       a.frames <= PP_ART_MAX_FRAMES && a.w >= 1 && a.h >= 1;
    if (!shape || !inside(a.msAt, (2ull + a.facings) * a.frames, id.length) ||
        !inside(a.pixAt, static_cast<uint64_t>(ppArtFacingBytes(a)) * a.facings, id.length)) {
      ppArtClear(out);
      return PP_ART_BAD_LAYOUT;
    }
  }
  out.src = src;
  out.src.length = id.length;
  out.id = id;
  out.animCount = count;
  out.ok = true;
  fillEmptyPools(out);
  return PP_ART_OK;
}

void ppArtLimitReach(PpArt& art, uint8_t maxReach)
{
  if (!art.ok) {
    return;
  }
  for (uint8_t i = 0; i < art.animCount; ++i) {
    PpArtAnim& a = art.anim[i];
    const int16_t left = a.originX;
    const int16_t right = static_cast<int16_t>(a.w - a.originX);
    if (left > maxReach || right > maxReach) {
      a.roles = 0;
      a.flags |= kTooWide;
    }
  }
  fillEmptyPools(art);
}

void ppArtCrcBegin(PpArtCrc& c, uint32_t length)
{
  c.length = length;
  c.pos = 0;
  c.crc = 0;
}

bool ppArtCrcStep(PpArtCrc& c, const PpPackSource& src, uint32_t budget)
{
  uint8_t buf[256];
  while (budget > 0 && c.pos < c.length) {
    uint32_t n = c.length - c.pos;
    if (n > sizeof(buf)) {
      n = sizeof(buf);
    }
    if (n > budget) {
      n = budget;
    }
    if (!readAt(src, c.pos, buf, n)) {
      return false;
    }
    // The stored checksum (bytes 12..15) counts as zero.
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t at = c.pos + i;
      if (at >= 12 && at < 16) {
        buf[i] = 0;
      }
    }
    c.crc = ppPackCrc32(buf, n, c.crc);
    c.pos += n;
    budget -= n;
  }
  return true;
}

uint32_t ppArtFrameBytes(const PpArtAnim& a)
{
  return static_cast<uint32_t>(a.h) * ((static_cast<uint32_t>(a.w) + 1u) / 2u);
}

uint32_t ppArtFacingBytes(const PpArtAnim& a)
{
  return ppArtFrameBytes(a) * a.frames;
}

bool ppArtReadTimes(const PpArt& art, uint8_t index, uint16_t* out, uint8_t cap)
{
  if (!art.ok || index >= art.animCount || out == nullptr) {
    return false;
  }
  const PpArtAnim& a = art.anim[index];
  if (a.frames > cap) {
    return false;
  }
  uint8_t raw[2 * PP_ART_MAX_FRAMES];
  if (!readAt(art.src, a.msAt, raw, 2u * a.frames)) {
    return false;
  }
  for (uint8_t i = 0; i < a.frames; ++i) {
    uint16_t ms = rd16(raw + 2 * i);
    if ((a.flags & PP_ANIM_KEEP_TIMES) == 0 && ms < PP_ANIM_MIN_FRAME_MS) {
      ms = PP_ANIM_MIN_FRAME_MS;
    }
    out[i] = ms != 0 ? ms : 1;
  }
  const uint32_t last = static_cast<uint32_t>(out[a.frames - 1]) + a.holdMs;
  out[a.frames - 1] = last > 0xFFFFu ? 0xFFFFu : static_cast<uint16_t>(last);
  return true;
}

bool ppArtReadLift(const PpArt& art, uint8_t index, uint8_t facing, uint8_t* out, uint8_t cap)
{
  if (!art.ok || index >= art.animCount || out == nullptr) {
    return false;
  }
  const PpArtAnim& a = art.anim[index];
  if (a.frames > cap) {
    return false;
  }
  if ((a.flags & PP_ANIM_GROUNDED) == 0) {
    for (uint8_t i = 0; i < a.frames; ++i) {
      out[i] = 0;
    }
    return true;
  }
  const uint8_t f = facing < a.facings ? facing : 0;
  return readAt(art.src, a.msAt + 2u * a.frames + static_cast<uint32_t>(f) * a.frames, out, a.frames);
}

bool ppArtReadPixels(const PpArt& art, uint8_t index, uint8_t facing, uint8_t* out, uint32_t cap)
{
  if (!art.ok || index >= art.animCount || out == nullptr) {
    return false;
  }
  const PpArtAnim& a = art.anim[index];
  const uint32_t bytes = ppArtFacingBytes(a);
  if (bytes > cap) {
    return false;
  }
  const uint8_t f = facing < a.facings ? facing : 0;
  return readAt(art.src, a.pixAt + bytes * f, out, bytes);
}

uint8_t ppArtPoolSize(const PpArt& art, PpAnimRole role)
{
  if (!art.ok || role >= PP_ROLE_COUNT) {
    return 0;
  }
  uint8_t n = 0;
  for (uint8_t i = 0; i < art.animCount; ++i) {
    if ((art.anim[i].roles >> role) & 1u) {
      ++n;
    }
  }
  return n;
}

int16_t ppArtPick(const PpArt& art, PpAnimRole role, int16_t last, uint32_t& rng)
{
  const uint8_t size = ppArtPoolSize(art, role);
  if (size == 0) {
    return -1;
  }
  const bool lastInPool = last >= 0 && last < art.animCount && ((art.anim[last].roles >> role) & 1u);
  const uint8_t choices = (size > 1 && lastInPool) ? static_cast<uint8_t>(size - 1) : size;
  uint32_t x = rng == 0 ? 0x9E3779B9u : rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng = x;
  uint8_t want = static_cast<uint8_t>(x % choices);
  for (uint8_t i = 0; i < art.animCount; ++i) {
    if (((art.anim[i].roles >> role) & 1u) == 0) {
      continue;
    }
    if (choices != size && i == last) {
      continue;
    }
    if (want == 0) {
      return i;
    }
    --want;
  }
  return -1;
}
