#include "EenkZQuetzal.h"

#include <algorithm>
#include <cstring>

namespace eenk {
namespace {

void pushBE16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v >> 8));
  out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void pushBE32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
  out.push_back(static_cast<uint8_t>(v & 0xFF));
}

uint16_t readBE16(const uint8_t* p) {
  return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t readBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) |
         static_cast<uint32_t>(p[3]);
}

void appendChunk(std::vector<uint8_t>& out, const char id[4], const std::vector<uint8_t>& body) {
  out.insert(out.end(), id, id + 4);
  pushBE32(out, static_cast<uint32_t>(body.size()));
  out.insert(out.end(), body.begin(), body.end());
  if (body.size() & 1u) out.push_back(0);
}

bool match4(const uint8_t* p, const char* id) {
  return p[0] == static_cast<uint8_t>(id[0]) &&
         p[1] == static_cast<uint8_t>(id[1]) &&
         p[2] == static_cast<uint8_t>(id[2]) &&
         p[3] == static_cast<uint8_t>(id[3]);
}

}  // namespace

bool encodeQuetzal(const ZSnapshotState& state,
                   const uint8_t* originalStory,
                   size_t originalSize,
                   std::vector<uint8_t>& outBytes) {
  outBytes.clear();
  if (!originalStory || state.dynamicMem.size() > originalSize) return false;
  if (state.frames.empty()) return false;

  // IFhd chunk (13 bytes)
  std::vector<uint8_t> ifhd;
  ifhd.reserve(13);
  pushBE16(ifhd, state.release);
  ifhd.insert(ifhd.end(), state.serial, state.serial + 6);
  pushBE16(ifhd, state.checksum);
  ifhd.push_back(static_cast<uint8_t>((state.pc >> 16) & 0xFF));
  ifhd.push_back(static_cast<uint8_t>((state.pc >> 8) & 0xFF));
  ifhd.push_back(static_cast<uint8_t>(state.pc & 0xFF));

  // CMem chunk (XOR-compressed dynamic memory against original)
  std::vector<uint8_t> cmem;
  cmem.reserve(state.dynamicMem.size() / 4 + 16);
  size_t dynLen = state.dynamicMem.size();
  // Trim trailing zero XOR bytes (Quetzal 1.4 allows omitted tail)
  while (dynLen > 0 && state.dynamicMem[dynLen - 1] == originalStory[dynLen - 1]) {
    --dynLen;
  }
  size_t i = 0;
  while (i < dynLen) {
    uint8_t diff = static_cast<uint8_t>(state.dynamicMem[i] ^ originalStory[i]);
    if (diff == 0) {
      size_t run = 1;
      while (i + run < dynLen && run < 256 &&
             state.dynamicMem[i + run] == originalStory[i + run]) {
        ++run;
      }
      cmem.push_back(0);
      cmem.push_back(static_cast<uint8_t>(run - 1));
      i += run;
    } else {
      cmem.push_back(diff);
      ++i;
    }
  }

  // Stks chunk
  std::vector<uint8_t> stks;
  stks.reserve(state.frames.size() * 24 + state.evalStack.size() * 2);
  for (size_t fi = 0; fi < state.frames.size(); ++fi) {
    const ZFrame& fr = state.frames[fi];
    uint32_t nextBase = (fi + 1 < state.frames.size())
                            ? state.frames[fi + 1].stackBase
                            : static_cast<uint32_t>(state.evalStack.size());
    if (nextBase < fr.stackBase || nextBase > state.evalStack.size()) return false;
    uint16_t evalCount = static_cast<uint16_t>(nextBase - fr.stackBase);
    uint8_t numLocals = fr.flags & 0x0Fu;

    stks.push_back(static_cast<uint8_t>((fr.returnPC >> 16) & 0xFF));
    stks.push_back(static_cast<uint8_t>((fr.returnPC >> 8) & 0xFF));
    stks.push_back(static_cast<uint8_t>(fr.returnPC & 0xFF));
    stks.push_back(fr.flags);
    stks.push_back(fr.storeVar);
    stks.push_back(fr.argMask);
    pushBE16(stks, evalCount);
    for (uint8_t l = 0; l < numLocals; ++l) {
      pushBE16(stks, fr.locals[l]);
    }
    for (uint32_t si = fr.stackBase; si < nextBase; ++si) {
      pushBE16(stks, state.evalStack[si]);
    }
  }

  std::vector<uint8_t> body;
  body.reserve(4 + ifhd.size() + cmem.size() + stks.size() + 64);
  body.insert(body.end(), {'I', 'F', 'Z', 'S'});
  appendChunk(body, "IFhd", ifhd);
  appendChunk(body, "CMem", cmem);
  appendChunk(body, "Stks", stks);

  outBytes.reserve(8 + body.size());
  outBytes.insert(outBytes.end(), {'F', 'O', 'R', 'M'});
  pushBE32(outBytes, static_cast<uint32_t>(body.size()));
  outBytes.insert(outBytes.end(), body.begin(), body.end());
  return true;
}

bool decodeQuetzal(const uint8_t* data,
                   size_t size,
                   const uint8_t* originalStory,
                   size_t originalSize,
                   size_t dynamicSize,
                   ZSnapshotState& outState) {
  outState = ZSnapshotState{};
  if (!data || size < 12 || !originalStory || dynamicSize > originalSize) return false;
  if (!match4(data, "FORM") || !match4(data + 8, "IFZS")) return false;

  size_t formEnd = 8 + static_cast<size_t>(readBE32(data + 4));
  if (formEnd > size) formEnd = size;

  bool gotIfhd = false;
  bool gotMem = false;
  bool gotStks = false;

  uint16_t expRelease = readBE16(originalStory + 0x02);
  uint16_t expChecksum = readBE16(originalStory + 0x1C);

  size_t pos = 12;
  while (pos + 8 <= formEnd) {
    const uint8_t* hdr = data + pos;
    uint32_t len = readBE32(hdr + 4);
    size_t payload = pos + 8;
    if (payload + len > formEnd) return false;

    if (match4(hdr, "IFhd")) {
      if (len < 13) return false;
      const uint8_t* p = data + payload;
      outState.release = readBE16(p);
      std::memcpy(outState.serial, p + 2, 6);
      outState.checksum = readBE16(p + 8);
      outState.pc = (static_cast<uint32_t>(p[10]) << 16) |
                    (static_cast<uint32_t>(p[11]) << 8) |
                    static_cast<uint32_t>(p[12]);
      if (outState.release != expRelease ||
          outState.checksum != expChecksum ||
          std::memcmp(outState.serial, originalStory + 0x12, 6) != 0) {
        return false;
      }
      gotIfhd = true;
    } else if (match4(hdr, "CMem")) {
      outState.dynamicMem.assign(originalStory, originalStory + dynamicSize);
      const uint8_t* p = data + payload;
      size_t src = 0;
      size_t dst = 0;
      while (src < len) {
        uint8_t b = p[src++];
        if (b == 0) {
          if (src >= len) return false;
          size_t run = static_cast<size_t>(p[src++]) + 1;
          dst += run;
          if (dst > dynamicSize) return false;
        } else {
          if (dst >= dynamicSize) return false;
          outState.dynamicMem[dst] = static_cast<uint8_t>(originalStory[dst] ^ b);
          ++dst;
        }
      }
      gotMem = true;
    } else if (match4(hdr, "UMem")) {
      if (len != dynamicSize) return false;
      outState.dynamicMem.assign(data + payload, data + payload + len);
      gotMem = true;
    } else if (match4(hdr, "Stks")) {
      outState.frames.clear();
      outState.evalStack.clear();
      const uint8_t* p = data + payload;
      size_t off = 0;
      while (off < len) {
        if (off + 8 > len) return false;
        ZFrame fr{};
        fr.returnPC = (static_cast<uint32_t>(p[off]) << 16) |
                      (static_cast<uint32_t>(p[off + 1]) << 8) |
                      static_cast<uint32_t>(p[off + 2]);
        fr.flags = p[off + 3];
        fr.storeVar = p[off + 4];
        fr.argMask = p[off + 5];
        uint16_t evalCount = readBE16(p + off + 6);
        off += 8;

        uint8_t numLocals = fr.flags & 0x0Fu;
        if (numLocals > 15) return false;
        if (off + (static_cast<size_t>(numLocals) + evalCount) * 2 > len) return false;

        for (uint8_t l = 0; l < numLocals; ++l) {
          fr.locals[l] = readBE16(p + off);
          off += 2;
        }
        fr.stackBase = static_cast<uint32_t>(outState.evalStack.size());
        for (uint16_t s = 0; s < evalCount; ++s) {
          outState.evalStack.push_back(readBE16(p + off));
          off += 2;
        }
        outState.frames.push_back(fr);
      }
      gotStks = !outState.frames.empty();
    }

    pos = payload + len + (len & 1u);
  }

  return gotIfhd && gotMem && gotStks;
}

}  // namespace eenk
