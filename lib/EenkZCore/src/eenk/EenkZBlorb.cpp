#include "EenkZBlorb.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

namespace eenk {
namespace {

uint16_t readBE16(const uint8_t* p) {
  return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t readBE32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) |
         static_cast<uint32_t>(p[3]);
}

bool match4(const uint8_t* p, const char* id) {
  return p[0] == static_cast<uint8_t>(id[0]) &&
         p[1] == static_cast<uint8_t>(id[1]) &&
         p[2] == static_cast<uint8_t>(id[2]) &&
         p[3] == static_cast<uint8_t>(id[3]);
}

std::string decodeXmlEntities(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '&') {
      if (s.compare(i, 5, "&amp;") == 0) { out.push_back('&'); i += 4; continue; }
      if (s.compare(i, 4, "&lt;") == 0) { out.push_back('<'); i += 3; continue; }
      if (s.compare(i, 4, "&gt;") == 0) { out.push_back('>'); i += 3; continue; }
      if (s.compare(i, 6, "&quot;") == 0) { out.push_back('"'); i += 5; continue; }
      if (s.compare(i, 6, "&apos;") == 0) { out.push_back('\''); i += 5; continue; }
    }
    out.push_back(s[i]);
  }
  return out;
}

std::string extractXmlTag(const std::string& xml, const char* tag) {
  std::string open = std::string("<") + tag + ">";
  std::string close = std::string("</") + tag + ">";
  size_t a = xml.find(open);
  if (a == std::string::npos) return {};
  a += open.size();
  size_t b = xml.find(close, a);
  if (b == std::string::npos || b <= a) return {};
  std::string raw = xml.substr(a, b - a);
  // Collapse internal whitespace/newlines cleanly and strip simple inner tags (e.g. <br/>)
  std::string clean;
  bool prevSpace = true;
  for (size_t i = 0; i < raw.size(); ++i) {
    char c = raw[i];
    if (c == '<') {
      size_t endTag = raw.find('>', i);
      if (endTag != std::string::npos) {
        if (!prevSpace) {
          clean.push_back(' ');
          prevSpace = true;
        }
        i = endTag;
        continue;
      }
    }
    if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
      if (!prevSpace) {
        clean.push_back(' ');
        prevSpace = true;
      }
    } else {
      clean.push_back(c);
      prevSpace = false;
    }
  }
  while (!clean.empty() && clean.back() == ' ') clean.pop_back();
  return decodeXmlEntities(clean);
}

bool validRawZHeader(const uint8_t* data, size_t size) {
  if (!data || size < 64) return false;
  uint8_t ver = data[0];
  if (ver < 1 || ver > 8 || ver == 6) return false;
  uint16_t staticBase = readBE16(data + 0x0E);
  if (staticBase < 64 || staticBase > size) return false;
  return true;
}

void parseIfmdXml(const std::string& xml, std::string& title, std::string& author,
                  std::string& headline, std::string& description, std::string& ifid) {
  title = extractXmlTag(xml, "title");
  author = extractXmlTag(xml, "author");
  headline = extractXmlTag(xml, "headline");
  description = extractXmlTag(xml, "description");
  ifid = extractXmlTag(xml, "ifid");
}

struct RIdxEntry {
  uint32_t number = 0;
  uint32_t start = 0;
};

struct MemReaderCtx {
  const uint8_t* data;
  size_t size;
};

size_t memReadAt(void* user, size_t offset, uint8_t* dst, size_t len) {
  const auto* ctx = static_cast<const MemReaderCtx*>(user);
  if (!ctx || !ctx->data || offset >= ctx->size || len == 0) return 0;
  size_t avail = ctx->size - offset;
  size_t take = (len < avail) ? len : avail;
  std::memcpy(dst, ctx->data + offset, take);
  return take;
}

}  // namespace

std::string computeZCodeIfid(const uint8_t* zHdr64) {
  if (!zHdr64) return {};
  uint16_t rel = readBE16(zHdr64 + 0x02);
  uint16_t chk = readBE16(zHdr64 + 0x1C);
  char ser[7];
  for (int i = 0; i < 6; ++i) {
    char c = static_cast<char>(zHdr64[0x12 + i]);
    ser[i] = (c >= 0x20 && c < 0x7F) ? c : '-';
  }
  ser[6] = '\0';
  char buf[48];
  if (chk != 0) {
    std::snprintf(buf, sizeof(buf), "ZCODE-%u-%s-%04X", static_cast<unsigned>(rel), ser,
                  static_cast<unsigned>(chk));
  } else {
    std::snprintf(buf, sizeof(buf), "ZCODE-%u-%s", static_cast<unsigned>(rel), ser);
  }
  return buf;
}

bool probeZStoryMetadata(ZReadAtFn readAt, void* user, size_t fileSize, ZStoryProbe& out) {
  out = ZStoryProbe{};
  if (!readAt) return false;

  uint8_t head[64];
  const size_t gotHead = readAt(user, 0, head, sizeof(head));
  if (gotHead < 64) return false;

  auto populateZHeader = [&](const uint8_t* zh) {
    out.zVersion = zh[0];
    out.release = readBE16(zh + 0x02);
    for (int i = 0; i < 6; ++i) {
      char c = static_cast<char>(zh[0x12 + i]);
      out.serial[i] = (c >= 0x20 && c < 0x7F) ? c : '\0';
    }
    out.serial[6] = '\0';
    out.checksum = readBE16(zh + 0x1C);
    if (out.ifid.empty()) {
      out.ifid = computeZCodeIfid(zh);
    }
  };

  if (match4(head, "FORM") && match4(head + 8, "IFRS")) {
    out.isBlorb = true;
    const uint32_t formSize = readBE32(head + 4);
    size_t formEnd = 8u + static_cast<size_t>(formSize);
    if (fileSize > 0 && formEnd > fileSize) formEnd = fileSize;

    bool foundZcod = false;
    bool hasFspc = false;
    uint32_t fspcNum = 0;
    std::vector<RIdxEntry> pictEntries;

    size_t pos = 12;
    int chunksGuard = 0;
    while (pos + 8 <= formEnd && chunksGuard++ < 256) {
      uint8_t ch[8];
      if (readAt(user, pos, ch, 8) < 8) break;
      const uint32_t chunkLen = readBE32(ch + 4);
      const size_t payload = pos + 8;
      if (payload + chunkLen > formEnd) break;

      if (match4(ch, "ZCOD")) {
        if (chunkLen >= 64) {
          uint8_t zh[64];
          if (readAt(user, payload, zh, 64) == 64 && validRawZHeader(zh, chunkLen)) {
            foundZcod = true;
            populateZHeader(zh);
          }
        }
      } else if (match4(ch, "RIdx")) {
        if (chunkLen >= 4) {
          uint8_t cntBuf[4];
          if (readAt(user, payload, cntBuf, 4) == 4) {
            uint32_t count = readBE32(cntBuf);
            if (count > 128) count = 128;
            for (uint32_t i = 0; i < count && 4u + (i + 1u) * 12u <= chunkLen; ++i) {
              uint8_t ent[12];
              if (readAt(user, payload + 4u + i * 12u, ent, 12) < 12) break;
              if (match4(ent, "Pict")) {
                pictEntries.push_back(RIdxEntry{readBE32(ent + 4), readBE32(ent + 8)});
              }
            }
          }
        }
      } else if (match4(ch, "Fspc") || match4(ch, "FSPC")) {
        if (chunkLen >= 4) {
          uint8_t fbuf[4];
          if (readAt(user, payload, fbuf, 4) == 4) {
            hasFspc = true;
            fspcNum = readBE32(fbuf);
          }
        }
      } else if (match4(ch, "IFmd")) {
        const size_t xmlLen = (chunkLen > 16384u) ? 16384u : static_cast<size_t>(chunkLen);
        std::string xml(xmlLen, '\0');
        const size_t n = readAt(user, payload, reinterpret_cast<uint8_t*>(&xml[0]), xmlLen);
        xml.resize(n);
        std::string ifid;
        parseIfmdXml(xml, out.title, out.author, out.headline, out.description, ifid);
        if (!ifid.empty()) out.ifid = std::move(ifid);
      }

      pos = payload + chunkLen + (chunkLen & 1u);
    }

    if (hasFspc) {
      for (const auto& pe : pictEntries) {
        if (pe.number == fspcNum && static_cast<size_t>(pe.start) + 8 <= formEnd) {
          uint8_t ph[8];
          if (readAt(user, pe.start, ph, 8) == 8) {
            const uint32_t plen = readBE32(ph + 4);
            if ((match4(ph, "PNG ") || match4(ph, "JPEG")) &&
                static_cast<size_t>(pe.start) + 8u + plen <= formEnd) {
              out.coverOffset = static_cast<size_t>(pe.start) + 8u;
              out.coverSize = plen;
              out.coverIsPng = match4(ph, "PNG ");
            }
          }
          break;
        }
      }
    }

    return foundZcod;
  }

  const size_t checkSize = (fileSize > 0) ? fileSize : 65536u;
  if (validRawZHeader(head, checkSize)) {
    out.isBlorb = false;
    populateZHeader(head);
    return true;
  }
  return false;
}

bool parseZStoryContainer(const uint8_t* data, size_t size, ZBlorbInfo& out) {
  out = ZBlorbInfo{};
  if (!data || size < 64) return false;

  if (size >= 12 && match4(data, "FORM") && match4(data + 8, "IFRS")) {
    out.isBlorb = true;
    size_t pos = 12;
    size_t formEnd = 8 + static_cast<size_t>(readBE32(data + 4));
    if (formEnd > size) formEnd = size;

    while (pos + 8 <= formEnd) {
      const uint8_t* hdr = data + pos;
      uint32_t chunkLen = readBE32(hdr + 4);
      size_t payload = pos + 8;
      if (payload + chunkLen > formEnd) break;

      if (match4(hdr, "ZCOD")) {
        if (validRawZHeader(data + payload, chunkLen)) {
          out.zcodeOffset = payload;
          out.zcodeSize = chunkLen;
        }
      }
      pos = payload + chunkLen + (chunkLen & 1u);
    }
    if (out.zcodeSize < 64) return false;

    // Reuse streaming probe over memory buffer for IFmd + cover art (zero code duplication).
    MemReaderCtx ctx{data, size};
    ZStoryProbe probe{};
    if (probeZStoryMetadata(memReadAt, &ctx, size, probe)) {
      out.title = std::move(probe.title);
      out.author = std::move(probe.author);
      out.headline = std::move(probe.headline);
      out.description = std::move(probe.description);
      out.ifid = std::move(probe.ifid);
      out.coverOffset = probe.coverOffset;
      out.coverSize = probe.coverSize;
      out.coverIsPng = probe.coverIsPng;
    }
    return true;
  }

  if (validRawZHeader(data, size)) {
    out.isBlorb = false;
    out.zcodeOffset = 0;
    out.zcodeSize = size;
    out.ifid = computeZCodeIfid(data);
    return true;
  }
  return false;
}

bool isZStoryFilename(const char* path) {
  if (!path) return false;
  const char* dot = std::strrchr(path, '.');
  if (!dot || dot[1] == '\0') return false;
  std::string ext;
  for (const char* p = dot + 1; *p && ext.size() < 8; ++p) {
    ext.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
  }
  if (ext == "zblorb" || ext == "zlb") return true;
  if (ext.size() == 2 && ext[0] == 'z' && ext[1] >= '1' && ext[1] <= '8' && ext[1] != '6') {
    return true;
  }
  return false;
}

}  // namespace eenk
