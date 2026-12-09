#include "pp_gachi_pack.h"

// Layout constants of format 1.x (see the pack file layout in the plan header). 1.1 adds
// the roster (no sprite records, every creature's sprite index is NO_SPRITE, flag 4 says
// its art has a shiny file) and the BRCH section. A newer minor version still opens.
static constexpr uint32_t HEADER_SIZE = 40;
static constexpr uint32_t DIR_ENTRY = 12;
static constexpr uint16_t CREATURE_REC = 28;
static constexpr uint16_t LINE_REC = 6;
static constexpr uint16_t SPRITE_REC = 84;
static constexpr uint32_t ANIM_REC = 16;
static constexpr uint16_t NO_SPRITE = 0xFFFF;

static uint16_t rd16(const uint8_t* b) {
  return (uint16_t)(b[0] | (b[1] << 8));
}

static uint32_t rd32(const uint8_t* b) {
  return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

// ---- memory source -------------------------------------------------------
// The callbacks get no length (ctx is just the bytes), so they trust the caller; the reader
// checks every offset and length against src.length before it calls them.

static bool memRead(void* ctx, uint32_t offset, void* out, uint32_t len) {
  const uint8_t* bytes = static_cast<const uint8_t*>(ctx);
  uint8_t* dst = static_cast<uint8_t*>(out);
  for (uint32_t i = 0; i < len; ++i) {
    dst[i] = bytes[offset + i];
  }
  return true;
}

static const uint8_t* memView(void* ctx, uint32_t offset, uint32_t) {
  return static_cast<const uint8_t*>(ctx) + offset;
}

PpPackSource ppPackMemorySource(const uint8_t* bytes, uint32_t length) {
  PpPackSource s;
  s.read = memRead;
  s.view = memView;
  s.ctx = const_cast<uint8_t*>(bytes);
  s.length = length;
  return s;
}

// ---- crc -----------------------------------------------------------------

uint32_t ppPackCrc32(const uint8_t* bytes, uint32_t length, uint32_t crc) {
  static const uint32_t kNibble[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
  crc = ~crc;
  for (uint32_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    crc = (crc >> 4) ^ kNibble[crc & 15u];
    crc = (crc >> 4) ^ kNibble[crc & 15u];
  }
  return ~crc;
}

// ---- open ----------------------------------------------------------------

void ppPackClear(PpPack& out) {
  out.ok = false;
  out.src.read = nullptr;
  out.src.view = nullptr;
  out.src.ctx = nullptr;
  out.src.length = 0;
  out.id[0] = 0;
  out.name[0] = 0;
  out.stageScale = 0;
  out.creatureCount = 0;
  out.lineCount = 0;
  out.creaturesAt = 0;
  out.creatureStride = 0;
  out.linesAt = 0;
  out.lineStride = 0;
  out.spritesAt = 0;
  out.spriteStride = 0;
  out.spriteCount = 0;
  out.richSet[0] = 0;
  out.richAt = 0;
  out.richCount = 0;
  out.branchAt = 0;
  out.branchCount = 0;
}

static void copyText(char* dst, const uint8_t* src, uint8_t max) {
  uint8_t n = 0;
  while (n < max && src[n] != 0) {
    dst[n] = (char)src[n];
    ++n;
  }
  dst[n] = 0;
}

static bool inside(uint32_t off, uint64_t len, uint32_t total) {
  return (uint64_t)off + len <= total;
}

static bool crcOfSource(const PpPackSource& src, uint32_t& crc) {
  uint8_t buf[64];
  uint32_t c = 0;
  for (uint32_t pos = 0; pos < src.length;) {
    uint32_t n = src.length - pos;
    if (n > sizeof(buf)) {
      n = sizeof(buf);
    }
    if (!src.read(src.ctx, pos, buf, n)) {
      return false;
    }
    for (uint32_t i = 0; i < n; ++i) {
      if (pos + i >= 12 && pos + i < 16) {
        buf[i] = 0;
      }
    }
    c = ppPackCrc32(buf, n, c);
    pos += n;
  }
  crc = c;
  return true;
}

// One sprite record's blocks must all lie inside the file and start on a 4-byte boundary.
static bool spriteInside(const uint8_t* rec, uint32_t total) {
  if (!inside(rd32(rec), 32, total) || (rd32(rec) & 3u) != 0) {
    return false;
  }
  for (uint32_t k = 0; k < PP_SANIM_COUNT; ++k) {
    const uint8_t* a = rec + 4 + ANIM_REC * k;
    uint32_t frames = a[2];
    if (frames == 0) {
      continue;
    }
    uint64_t size = (uint64_t)frames * a[1] * ((a[0] + 1u) / 2u);
    if (!inside(rd32(a + 8), 2ull * frames, total) || !inside(rd32(a + 12), size, total)) {
      return false;
    }
    if ((rd32(a + 8) & 3u) != 0 || (rd32(a + 12) & 3u) != 0) {
      return false;   // the layout puts every block on a 4-byte boundary
    }
  }
  return true;
}

static PpPackError openChecked(const PpPackSource& src, PpPack& out) {
  if (src.read == nullptr || src.length < HEADER_SIZE) {
    return PP_PACK_TOO_SHORT;
  }
  uint8_t h[HEADER_SIZE];
  if (!src.read(src.ctx, 0, h, HEADER_SIZE)) {
    return PP_PACK_TOO_SHORT;
  }
  if (h[0] != 'P' || h[1] != 'G' || h[2] != 'P' || h[3] != 'K') {
    return PP_PACK_BAD_MAGIC;
  }
  if (rd16(h + 4) != 1) {
    return PP_PACK_TOO_NEW;
  }
  if (rd32(h + 8) != src.length) {
    return PP_PACK_BAD_LENGTH;
  }
  uint32_t crc = 0;
  if (!crcOfSource(src, crc) || crc != rd32(h + 12)) {
    return PP_PACK_BAD_CHECKSUM;
  }

  uint32_t secCount = rd16(h + 36);
  if (!inside(HEADER_SIZE, (uint64_t)DIR_ENTRY * secCount, src.length)) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint32_t crtrOff = 0, crtrLen = 0, sprtOff = 0, sprtLen = 0, rartOff = 0, rartLen = 0;
  uint32_t brchOff = 0, brchLen = 0;
  bool haveCrtr = false, haveSprt = false;
  for (uint32_t i = 0; i < secCount; ++i) {
    uint8_t e[DIR_ENTRY];
    if (!src.read(src.ctx, HEADER_SIZE + DIR_ENTRY * i, e, DIR_ENTRY)) {
      return PP_PACK_BAD_LAYOUT;
    }
    uint32_t off = rd32(e + 4), len = rd32(e + 8);
    if (!inside(off, len, src.length)) {
      return PP_PACK_BAD_LAYOUT;
    }
    if (e[0] == 'C' && e[1] == 'R' && e[2] == 'T' && e[3] == 'R' && !haveCrtr) {
      crtrOff = off; crtrLen = len; haveCrtr = true;
    } else if (e[0] == 'S' && e[1] == 'P' && e[2] == 'R' && e[3] == 'T' && !haveSprt) {
      sprtOff = off; sprtLen = len; haveSprt = true;
    } else if (e[0] == 'R' && e[1] == 'A' && e[2] == 'R' && e[3] == 'T' && rartLen == 0) {
      rartOff = off; rartLen = len;
    } else if (e[0] == 'B' && e[1] == 'R' && e[2] == 'C' && e[3] == 'H' && brchLen == 0) {
      brchOff = off; brchLen = len;
    }
  }
  if (!haveCrtr || !haveSprt) {
    return PP_PACK_BAD_LAYOUT;
  }

  // Sprites first, so the creature indices can be checked.
  if (sprtLen < 4) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint8_t sh[4];
  if (!src.read(src.ctx, sprtOff, sh, 4)) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint16_t sCount = rd16(sh), sSize = rd16(sh + 2);
  if (sCount != 0 && sSize < SPRITE_REC) {
    return PP_PACK_BAD_LAYOUT;
  }
  if (4ull + (uint64_t)sCount * sSize > sprtLen) {
    return PP_PACK_BAD_LAYOUT;
  }
  for (uint32_t i = 0; i < sCount; ++i) {
    uint8_t rec[SPRITE_REC];
    if (!src.read(src.ctx, sprtOff + 4 + i * (uint32_t)sSize, rec, SPRITE_REC) || !spriteInside(rec, src.length)) {
      return PP_PACK_BAD_LAYOUT;
    }
  }

  if (crtrLen < 8) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint8_t ch[8];
  if (!src.read(src.ctx, crtrOff, ch, 8)) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint16_t cCount = rd16(ch), cSize = rd16(ch + 2), lCount = rd16(ch + 4), lSize = rd16(ch + 6);
  if (cCount == 0 || cCount > PP_CREATURE_ID_MAX || lCount > PP_CREATURE_ID_MAX) {
    return PP_PACK_BAD_LAYOUT;
  }
  if (cSize < CREATURE_REC || (lCount != 0 && lSize < LINE_REC)) {
    return PP_PACK_BAD_LAYOUT;
  }
  if (8ull + (uint64_t)cCount * cSize + (uint64_t)lCount * lSize > crtrLen) {
    return PP_PACK_BAD_LAYOUT;
  }
  uint32_t creaturesAt = crtrOff + 8;
  uint32_t linesAt = creaturesAt + (uint32_t)cCount * cSize;
  for (uint32_t i = 0; i < cCount; ++i) {
    uint8_t r[CREATURE_REC];
    if (!src.read(src.ctx, creaturesAt + i * (uint32_t)cSize, r, CREATURE_REC)) {
      return PP_PACK_BAD_LAYOUT;
    }
    uint16_t id = rd16(r), evo = rd16(r + 2), base = rd16(r + 4);
    uint16_t ns = rd16(r + 22), ss = rd16(r + 24);
    if (id < 1 || id > PP_CREATURE_ID_MAX || base < 1 || base > PP_CREATURE_ID_MAX || evo > PP_CREATURE_ID_MAX) {
      return PP_PACK_BAD_LAYOUT;
    }
    if (sCount == 0) {
      // A roster: no creature has a picture.
      if (ns != NO_SPRITE || ss != NO_SPRITE) {
        return PP_PACK_BAD_LAYOUT;
      }
    } else if (ns >= sCount || (ss != NO_SPRITE && ss >= sCount)) {
      return PP_PACK_BAD_LAYOUT;
    }
  }
  for (uint32_t i = 0; i < lCount; ++i) {
    uint8_t r[LINE_REC];
    if (!src.read(src.ctx, linesAt + i * (uint32_t)lSize, r, LINE_REC)) {
      return PP_PACK_BAD_LAYOUT;
    }
    uint16_t b = rd16(r), f = rd16(r + 2);
    if (b < 1 || b > PP_CREATURE_ID_MAX || f < 1 || f > PP_CREATURE_ID_MAX) {
      return PP_PACK_BAD_LAYOUT;
    }
  }

  out.ok = true;
  out.src = src;
  copyText(out.id, h + 16, PP_PACK_ID_MAX);
  copyText(out.name, h + 24, PP_PACK_NAME_MAX);
  out.stageScale = h[38];
  out.creatureCount = cCount;
  out.lineCount = lCount;
  out.creaturesAt = creaturesAt;
  out.creatureStride = cSize;
  out.linesAt = linesAt;
  out.lineStride = lSize;
  out.spritesAt = sprtOff + 4;
  out.spriteStride = sSize;
  out.spriteCount = sCount;
  // RART: char set[8], u16 count, u16 zero, then count x (u16 creature id, u16 number).
  // A section that does not add up is left out: the pack still plays, without rich art.
  if (rartLen >= 12) {
    uint8_t rh[12];
    if (src.read(src.ctx, rartOff, rh, 12)) {
      uint16_t n = rd16(rh + 8);
      if (rh[0] != 0 && 12ull + 4ull * n <= rartLen) {
        copyText(out.richSet, rh, PP_PACK_ID_MAX);
        out.richAt = rartOff + 12;
        out.richCount = n;
      }
    }
  }
  // BRCH: u16 count, u16 zero, then count x (u16 from, u16 to). Unlike RART this one
  // changes the game's rules, so a section that does not add up refuses the pack.
  if (brchLen != 0) {
    uint8_t bh[4];
    if (brchLen < 4 || !src.read(src.ctx, brchOff, bh, 4)) {
      return PP_PACK_BAD_LAYOUT;
    }
    uint16_t n = rd16(bh);
    if (4ull + 4ull * n > brchLen) {
      return PP_PACK_BAD_LAYOUT;
    }
    for (uint16_t i = 0; i < n; ++i) {
      uint8_t r[4];
      if (!src.read(src.ctx, brchOff + 4 + 4u * i, r, 4)) {
        return PP_PACK_BAD_LAYOUT;
      }
      if (ppPackCreatureIndex(out, rd16(r)) < 0 || ppPackCreatureIndex(out, rd16(r + 2)) < 0) {
        return PP_PACK_BAD_LAYOUT;
      }
    }
    out.branchAt = brchOff + 4;
    out.branchCount = n;
  }
  return PP_PACK_OK;
}

PpPackError ppPackOpen(const PpPackSource& src, PpPack& out) {
  ppPackClear(out);
  PpPackError e = openChecked(src, out);
  if (e != PP_PACK_OK) {
    ppPackClear(out);
  }
  return e;
}

// ---- lookups -------------------------------------------------------------

static bool readCreatureRec(const PpPack& p, uint16_t index, uint8_t* rec) {
  if (!p.ok || index >= p.creatureCount) {
    return false;
  }
  return p.src.read(p.src.ctx, p.creaturesAt + (uint32_t)index * p.creatureStride, rec, CREATURE_REC);
}

bool ppPackIsRoster(const PpPack& p) {
  return p.ok && p.spriteCount == 0;
}

// The rows of BRCH for one creature, in file order. Returns how many there are and, when
// `n` is one of them, its target in `out`.
static uint8_t branchRows(const PpPack& p, PpCreatureId id, uint8_t n, PpCreatureId& out) {
  uint8_t found = 0;
  for (uint16_t i = 0; i < p.branchCount; ++i) {
    uint8_t r[4];
    if (!p.src.read(p.src.ctx, p.branchAt + 4u * i, r, 4)) {
      break;
    }
    if (rd16(r) == id) {
      if (found == n) {
        out = rd16(r + 2);
      }
      if (found < 255) {
        ++found;
      }
    }
  }
  return found;
}

uint8_t ppPackBranchCount(const PpPack& p, PpCreatureId id) {
  PpCreature c;
  if (!ppPackCreatureById(p, id, c)) {
    return 0;
  }
  PpCreatureId unused = 0;
  uint8_t rows = branchRows(p, id, 255, unused);
  if (rows != 0) {
    return rows;
  }
  return c.evolvesTo != 0 ? 1 : 0;
}

PpCreatureId ppPackBranchAt(const PpPack& p, PpCreatureId id, uint8_t n) {
  PpCreature c;
  if (!ppPackCreatureById(p, id, c)) {
    return 0;
  }
  PpCreatureId target = 0;
  uint8_t rows = branchRows(p, id, n, target);
  if (rows != 0) {
    return n < rows ? target : 0;
  }
  return n == 0 ? c.evolvesTo : 0;
}

bool ppPackRichArt(const PpPack& p, PpCreatureId creatureId, uint16_t& number) {
  if (!p.ok || p.richSet[0] == 0 || creatureId == 0) {
    return false;
  }
  for (uint16_t i = 0; i < p.richCount; ++i) {
    uint8_t r[4];
    if (!p.src.read(p.src.ctx, p.richAt + 4u * i, r, 4)) {
      return false;
    }
    if (rd16(r) == creatureId) {
      number = rd16(r + 2);
      return true;
    }
  }
  return false;
}

bool ppPackCreatureAt(const PpPack& p, uint16_t index, PpCreature& out) {
  uint8_t r[CREATURE_REC];
  if (!readCreatureRec(p, index, r)) {
    return false;
  }
  out.id = rd16(r);
  out.evolvesTo = rd16(r + 2);
  out.lineBase = rd16(r + 4);
  out.carePoints = r[6];
  out.starter = (r[7] & 1) != 0;
  out.hasShiny = (r[7] & (2 | 4)) != 0;   // a shiny picture, or for a roster a shiny art file
  out.stage = r[8];
  out.stages = r[9];
  copyText(out.name, r + 10, PP_CREATURE_NAME_MAX);
  return true;
}

int16_t ppPackCreatureIndex(const PpPack& p, PpCreatureId id) {
  if (!p.ok || id == 0) {
    return -1;
  }
  for (uint16_t i = 0; i < p.creatureCount; ++i) {
    uint8_t r[CREATURE_REC];
    if (readCreatureRec(p, i, r) && rd16(r) == id) {
      return (int16_t)i;
    }
  }
  return -1;
}

bool ppPackCreatureById(const PpPack& p, PpCreatureId id, PpCreature& out) {
  int16_t i = ppPackCreatureIndex(p, id);
  return i >= 0 && ppPackCreatureAt(p, (uint16_t)i, out);
}

bool ppPackLineAt(const PpPack& p, uint16_t line, PpPackLine& out) {
  if (!p.ok || line >= p.lineCount) {
    return false;
  }
  uint8_t r[LINE_REC];
  if (!p.src.read(p.src.ctx, p.linesAt + (uint32_t)line * p.lineStride, r, LINE_REC)) {
    return false;
  }
  out.baseId = rd16(r);
  out.finalId = rd16(r + 2);
  out.starter = r[4] != 0;
  return true;
}

bool ppPackSprite(const PpPack& p, PpCreatureId id, bool shiny, PpGachiSprite& out) {
  if (!p.ok || p.src.view == nullptr) {
    return false;
  }
  int16_t index = ppPackCreatureIndex(p, id);
  uint8_t r[CREATURE_REC];
  if (index < 0 || !readCreatureRec(p, (uint16_t)index, r)) {
    return false;
  }
  uint16_t sprite = rd16(r + 22);
  uint16_t shinySprite = rd16(r + 24);
  bool useShiny = shiny && shinySprite != NO_SPRITE;
  if (useShiny) {
    sprite = shinySprite;
  }
  if (sprite >= p.spriteCount) {
    return false;
  }
  uint8_t rec[SPRITE_REC];
  if (!p.src.read(p.src.ctx, p.spritesAt + (uint32_t)sprite * p.spriteStride, rec, SPRITE_REC)) {
    return false;
  }
  PpGachiSprite s;
  s.dex = id;
  s.shiny = useShiny;
  uint32_t palOff = rd32(rec);
  if ((palOff & 1u) != 0) {
    return false;
  }
  s.palette = reinterpret_cast<const uint16_t*>(p.src.view(p.src.ctx, palOff, 32));
  if (s.palette == nullptr) {
    return false;
  }
  for (uint32_t k = 0; k < PP_SANIM_COUNT; ++k) {
    const uint8_t* a = rec + 4 + ANIM_REC * k;
    PpGachiAnim& d = s.anim[k];
    d.w = a[0];
    d.h = a[1];
    d.frames = a[2];
    d.originX = (int8_t)a[3];
    d.baseline = a[4];
    d.ms = nullptr;
    d.pixels = nullptr;
    if (d.frames == 0) {
      continue;
    }
    uint32_t msOff = rd32(a + 8), pixOff = rd32(a + 12);
    uint32_t size = (uint32_t)d.frames * d.h * ((d.w + 1u) / 2u);
    if ((msOff & 1u) != 0) {
      return false;
    }
    d.ms = reinterpret_cast<const uint16_t*>(p.src.view(p.src.ctx, msOff, 2u * d.frames));
    d.pixels = p.src.view(p.src.ctx, pixOff, size);
    if (d.ms == nullptr || d.pixels == nullptr) {
      return false;
    }
  }
  out = s;
  return true;
}
