#include "EenkZMachine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace eenk {
namespace {

constexpr const char* kDefaultAlpha0 = "abcdefghijklmnopqrstuvwxyz";
constexpr const char* kDefaultAlpha1 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr const char* kDefaultAlpha2 = " \n0123456789.,!?_#'\"/\\-:()";
constexpr const char* kV1Alpha2      = " 0123456789.,!?_#'\"/\\<-:()";

// Standard Z-machine Unicode translation table for ZSCII 155..223 (69 entries).
static constexpr uint16_t kDefaultUnicode[69] = {
    0x00E4, 0x00F6, 0x00FC, 0x00C4, 0x00D6, 0x00DC, 0x00DF, 0x00BB, 0x00AB,
    0x00EB, 0x00EF, 0x00FF, 0x00CB, 0x00CF, 0x00E1, 0x00E9, 0x00ED, 0x00F3,
    0x00FA, 0x00FD, 0x00C1, 0x00C9, 0x00CD, 0x00D3, 0x00DA, 0x00DD, 0x00E0,
    0x00E8, 0x00EC, 0x00F2, 0x00F9, 0x00C0, 0x00C8, 0x00CC, 0x00D2, 0x00D9,
    0x00E2, 0x00EA, 0x00EE, 0x00F4, 0x00FB, 0x00C2, 0x00CA, 0x00CE, 0x00D4,
    0x00DB, 0x00E5, 0x00C5, 0x00F8, 0x00D8, 0x00E3, 0x00F1, 0x00F5, 0x00C3,
    0x00D1, 0x00D5, 0x00E6, 0x00C6, 0x00E7, 0x00C7, 0x00FE, 0x00F0, 0x00DE,
    0x00D0, 0x00A3, 0x0153, 0x0152, 0x00A1, 0x00BF};

void appendCodepointUtf8(uint32_t cp, std::string& out) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back('?');
  }
}

uint32_t decodeUtf8Codepoint(const char* s, size_t len, size_t& pos) {
  if (pos >= len) return 0;
  uint8_t b0 = static_cast<uint8_t>(s[pos++]);
  if (b0 < 0x80u) return b0;
  if ((b0 & 0xE0u) == 0xC0u && pos < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    if ((b1 & 0xC0u) == 0x80u) {
      ++pos;
      return ((static_cast<uint32_t>(b0 & 0x1Fu)) << 6) | (b1 & 0x3Fu);
    }
  } else if ((b0 & 0xF0u) == 0xE0u && pos + 1 < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    uint8_t b2 = static_cast<uint8_t>(s[pos + 1]);
    if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
      pos += 2;
      return ((static_cast<uint32_t>(b0 & 0x0Fu)) << 12) |
             ((static_cast<uint32_t>(b1 & 0x3Fu)) << 6) | (b2 & 0x3Fu);
    }
  } else if ((b0 & 0xF8u) == 0xF0u && pos + 2 < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    uint8_t b2 = static_cast<uint8_t>(s[pos + 1]);
    uint8_t b3 = static_cast<uint8_t>(s[pos + 2]);
    if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
      pos += 3;
      return ((static_cast<uint32_t>(b0 & 0x07u)) << 18) |
             ((static_cast<uint32_t>(b1 & 0x3Fu)) << 12) |
             ((static_cast<uint32_t>(b2 & 0x3Fu)) << 6) | (b3 & 0x3Fu);
    }
  }
  return b0;
}

uint32_t lowercaseUnicode(uint32_t cp) {
  if (cp >= 'A' && cp <= 'Z') return cp + 32u;
  if ((cp >= 0x00C0u && cp <= 0x00D6u) || (cp >= 0x00D8u && cp <= 0x00DEu)) return cp + 32u;
  if (cp == 0x0152u) return 0x0153u;  // Œ -> œ
  if (cp == 0x0178u) return 0x00FFu;  // Ÿ -> ÿ
  return cp;
}

void foldUnicodeToAscii(uint32_t cp, std::vector<uint8_t>& out) {
  cp = lowercaseUnicode(cp);
  if (cp >= 32u && cp <= 126u) {
    out.push_back(static_cast<uint8_t>(cp));
    return;
  }
  switch (cp) {
    case 0x00E0u: case 0x00E1u: case 0x00E2u: case 0x00E3u: case 0x00E4u: case 0x00E5u:
      out.push_back('a'); break;
    case 0x00E7u:
      out.push_back('c'); break;
    case 0x00E8u: case 0x00E9u: case 0x00EAu: case 0x00EBu:
      out.push_back('e'); break;
    case 0x00ECu: case 0x00EDu: case 0x00EEu: case 0x00EFu:
      out.push_back('i'); break;
    case 0x00F1u:
      out.push_back('n'); break;
    case 0x00F2u: case 0x00F3u: case 0x00F4u: case 0x00F5u: case 0x00F6u: case 0x00F8u:
      out.push_back('o'); break;
    case 0x00F9u: case 0x00FAu: case 0x00FBu: case 0x00FCu:
      out.push_back('u'); break;
    case 0x00FDu: case 0x00FFu:
      out.push_back('y'); break;
    case 0x00DFu:
      out.push_back('s'); out.push_back('s'); break;
    case 0x0153u:
      out.push_back('o'); out.push_back('e'); break;
    case 0x00E6u:
      out.push_back('a'); out.push_back('e'); break;
    case 0x2018u: case 0x2019u:
      out.push_back('\''); break;
    case 0x201Cu: case 0x201Du:
      out.push_back('"'); break;
    default:
      break;
  }
}

uint16_t rawBE16(const uint8_t* p) {
  return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

}  // namespace

ZMachine::ZMachine() = default;
ZMachine::~ZMachine() = default;

bool ZMachine::load(const uint8_t* data, size_t size, uint32_t rngSeed) {
  unload();
  if (!data || size < 64) {
    _error = "Story file too small";
    _status = ZStepStatus::Error;
    return false;
  }

  ZBlorbInfo info{};
  if (!parseZStoryContainer(data, size, info)) {
    _error = "Unsupported or corrupt Z-code / Blorb file";
    _status = ZStepStatus::Error;
    return false;
  }

  _blorb = std::move(info);
  _story = data + _blorb.zcodeOffset;
  _storySize = _blorb.zcodeSize;

  _version = _story[0];
  if (_version < 1 || _version > 8 || _version == 6) {
    _error = "Unsupported Z-machine version";
    unload();
    _status = ZStepStatus::Error;
    return false;
  }

  _release = rawBE16(_story + 0x02);
  std::memcpy(_serial, _story + 0x12, 6);
  _checksum = rawBE16(_story + 0x1C);
  _dynamicSize = rawBE16(_story + 0x0E);
  if (_dynamicSize < 64 || _dynamicSize > _storySize) {
    _error = "Invalid dynamic memory size in header";
    unload();
    _status = ZStepStatus::Error;
    return false;
  }

  _dictAddr = rawBE16(_story + 0x08);
  _objTableAddr = rawBE16(_story + 0x0A);
  _globalsAddr = rawBE16(_story + 0x0C);
  if (_globalsAddr + 480u > _dynamicSize) {
    _error = "Invalid globals table in header";
    unload();
    _status = ZStepStatus::Error;
    return false;
  }
  _abbrevAddr = (_version >= 2) ? rawBE16(_story + 0x18) : 0;
  _routinesOffset = (_version == 7) ? static_cast<uint32_t>(rawBE16(_story + 0x28)) * 8u : 0u;
  _stringsOffset = (_version == 7) ? static_cast<uint32_t>(rawBE16(_story + 0x2A)) * 8u : 0u;
  _alphabetAddr = (_version >= 5) ? rawBE16(_story + 0x34) : 0;

  _unicodeTableAddr = 0;
  if (_version >= 5) {
    uint16_t extAddr = rawBE16(_story + 0x36);
    if (extAddr != 0 && static_cast<size_t>(extAddr) + 8 <= _storySize) {
      uint16_t extWords = rawBE16(_story + extAddr);
      if (extWords >= 3) {
        _unicodeTableAddr = rawBE16(_story + extAddr + 6);
      }
    }
  }

  _storySize32 = static_cast<uint32_t>(_storySize);
  _rngSeed = rngSeed ? rngSeed : 0x1337BEEFu;
  restart();
  return true;
}

void ZMachine::unload() {
  _story = nullptr;
  _storySize = 0;
  _storySize32 = 0;
  _blorb = ZBlorbInfo{};
  _version = 0;
  _dynMem.clear();
  _dynPtr = nullptr;
  _dynSize32 = 0;
  _frames.clear();
  _curFrame = nullptr;
  _evalBuf.clear();
  _evalPtr = nullptr;
  _evalTop = 0;
  _stream3.clear();
  _upperLines.clear();
  _output.clear();
  _nativeUndoStack.clear();
  _autoUndoStack.clear();
  _status = ZStepStatus::Quit;
}

void ZMachine::buildAlphabetLookup() {
  std::memset(_zsciiToAlphaZ, 0, sizeof(_zsciiToAlphaZ));
  for (int a = 0; a < 3; ++a) {
    int startIdx = (a == 2) ? 2 : 0;  // skip A2 z=6 (escape) and z=7 (newline)
    if (_version == 1 && a == 2) startIdx = 1;
    for (int k = startIdx; k < 26; ++k) {
      uint8_t ch = alphabetChar(static_cast<uint8_t>(a), static_cast<uint8_t>(k));
      if (_zsciiToAlphaZ[ch] == 0) {
        _zsciiToAlphaZ[ch] = static_cast<uint8_t>((a << 5) | (k + 6));
      }
    }
  }
}

void ZMachine::setScreenSize(uint8_t cols, uint8_t rows) {
  _screenCols = cols ? cols : 52;
  _screenRows = rows ? rows : 24;
  if (isLoaded()) initHeader();
}

void ZMachine::initHeader() {
  if (_dynMem.size() < 64) return;
  if (_version <= 3) {
    uint8_t f1 = _dynMem[0x01];
    // Bit 4=0 (status line available), Bit 5=1 (screen splitting), Bit 6=1 (var-pitch default)
    f1 &= static_cast<uint8_t>(~0x10u);
    f1 |= 0x60u;
    _dynMem[0x01] = f1;
  } else {
    // Bit 2=bold, Bit 3=italic, Bit 4=fixed-pitch. No colors/pics/sound/timed input.
    _dynMem[0x01] = 0x1Cu;
  }

  if (_version >= 4) {
    _dynMem[0x1E] = 6;     // Interpreter number (IBM PC)
    _dynMem[0x1F] = 'A';   // Interpreter version
    _dynMem[0x20] = _screenRows;
    _dynMem[0x21] = _screenCols;
  }
  if (_version >= 5) {
    writeU16(0x22, _screenCols);
    writeU16(0x24, _screenRows);
    _dynMem[0x26] = 1;  // font width in units
    _dynMem[0x27] = 1;  // font height in units
    _dynMem[0x2C] = 9;  // default bg: white
    _dynMem[0x2D] = 2;  // default fg: black
  }
  // Flags 2: clear unsupported bits (pics/undo? keep undo bit 4 = 1, clear mouse/colors/sound)
  uint16_t f2 = readU16(0x10);
  f2 &= 0x0013u;  // preserve bits 0 (transcript), 1 (fixed), 4 (undo)
  writeU16(0x10, f2);

  // Z-machine Standard 1.1
  writeU16(0x32, 0x0101u);
}

void ZMachine::restart() {
  if (!isLoaded()) return;

  uint16_t preservedFlags2 = 0;
  if (_dynMem.size() >= 0x12) {
    preservedFlags2 = readU16(0x10) & 0x0003u;
  }

  _dynMem.assign(_story, _story + _dynamicSize);
  _dynPtr = _dynMem.data();
  _dynSize32 = static_cast<uint32_t>(_dynMem.size());
  writeU16(0x10, (readU16(0x10) & static_cast<uint16_t>(~0x0003u)) | preservedFlags2);
  initHeader();
  buildAlphabetLookup();

  _frames.clear();
  _frames.reserve(64);
  _evalBuf.resize(1024);
  _evalPtr = _evalBuf.data();
  _evalTop = 0;
  // Quetzal dummy initial frame (returnPC=0, flags=0, stackBase=0)
  _frames.emplace_back();
  _curFrame = &_frames.back();

  _pc = readU16(0x06);
  _currentOpPC = _pc;
  _streamScreen = true;
  _stream3.clear();
  _activeWindow = 0;
  _textStyle = ZSTYLE_ROMAN;
  _upperHeight = 0;
  _cursorRow = 1;
  _cursorCol = 1;
  _upperLines.clear();
  _output.clear();
  _clearScreenFlag = false;
  _nativeUndoStack.clear();
  _autoUndoStack.clear();
  _error.clear();
  _status = ZStepStatus::Running;

  _rngState = _rngSeed;
  _rngPredictable = false;
  _rngPredictLimit = 0;
  _rngPredictCounter = 0;
}

void ZMachine::doBranch(bool condition) {
  uint8_t b1 = readU8(_pc++);
  bool branchOnTrue = (b1 & 0x80u) != 0;
  int16_t offset = 0;
  if (b1 & 0x40u) {
    offset = static_cast<int16_t>(b1 & 0x3Fu);
  } else {
    uint8_t b2 = readU8(_pc++);
    uint16_t u = static_cast<uint16_t>(((b1 & 0x3Fu) << 8) | b2);
    if (u & 0x2000u) u |= 0xC000u;  // sign-extend 14-bit signed offset
    offset = static_cast<int16_t>(u);
  }

  if (condition == branchOnTrue) {
    if (offset == 0) {
      doReturn(0);
    } else if (offset == 1) {
      doReturn(1);
    } else {
      _pc = static_cast<uint32_t>(static_cast<int32_t>(_pc) + offset - 2);
    }
  }
}

void ZMachine::doReturn(uint16_t value) {
  if (_frames.size() <= 1) {
    _status = ZStepStatus::Quit;
    return;
  }
  const ZFrame& fr = _frames.back();
  const uint32_t retPC = fr.returnPC;
  const uint32_t stackBase = fr.stackBase;
  const uint8_t flags = fr.flags;
  const uint8_t storeVar = fr.storeVar;
  _frames.pop_back();
  _curFrame = &_frames.back();
  if (_evalTop > stackBase) {
    _evalTop = stackBase;
  }
  _pc = retPC;
  if ((flags & 0x10u) == 0) {
    writeVar(storeVar, value);
  }
}

// ── Object Tree & Properties ─────────────────────────────────────────────────

uint32_t ZMachine::objectEntryAddr(uint16_t obj) const {
  if (obj == 0) return 0;
  if (_version <= 3) {
    if (obj > 255) return 0;
    return static_cast<uint32_t>(_objTableAddr) + 62u + static_cast<uint32_t>(obj - 1) * 9u;
  }
  return static_cast<uint32_t>(_objTableAddr) + 126u + static_cast<uint32_t>(obj - 1) * 14u;
}

uint16_t ZMachine::getParent(uint16_t obj) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return 0;
  return (_version <= 3) ? readU8(a + 4) : readU16(a + 6);
}

uint16_t ZMachine::getSibling(uint16_t obj) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return 0;
  return (_version <= 3) ? readU8(a + 5) : readU16(a + 8);
}

uint16_t ZMachine::getChild(uint16_t obj) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return 0;
  return (_version <= 3) ? readU8(a + 6) : readU16(a + 10);
}

void ZMachine::setParent(uint16_t obj, uint16_t val) {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return;
  if (_version <= 3) writeU8(a + 4, static_cast<uint8_t>(val));
  else writeU16(a + 6, val);
}

void ZMachine::setSibling(uint16_t obj, uint16_t val) {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return;
  if (_version <= 3) writeU8(a + 5, static_cast<uint8_t>(val));
  else writeU16(a + 8, val);
}

void ZMachine::setChild(uint16_t obj, uint16_t val) {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return;
  if (_version <= 3) writeU8(a + 6, static_cast<uint8_t>(val));
  else writeU16(a + 10, val);
}

void ZMachine::removeObject(uint16_t obj) {
  if (obj == 0) return;
  uint16_t parent = getParent(obj);
  if (parent == 0) return;
  uint16_t sib = getSibling(obj);
  uint16_t first = getChild(parent);
  if (first == obj) {
    setChild(parent, sib);
  } else {
    uint16_t cur = first;
    int guard = 0;
    while (cur != 0 && guard++ < 65535) {
      uint16_t next = getSibling(cur);
      if (next == obj) {
        setSibling(cur, sib);
        break;
      }
      cur = next;
    }
  }
  setParent(obj, 0);
  setSibling(obj, 0);
}

void ZMachine::insertObject(uint16_t obj, uint16_t dest) {
  if (obj == 0 || dest == 0) return;
  removeObject(obj);
  uint16_t oldChild = getChild(dest);
  setParent(obj, dest);
  setSibling(obj, oldChild);
  setChild(dest, obj);
}

bool ZMachine::testAttr(uint16_t obj, uint16_t attr) const {
  uint32_t a = objectEntryAddr(obj);
  uint16_t maxAttr = (_version <= 3) ? 32 : 48;
  if (!a || attr >= maxAttr) return false;
  uint8_t b = readU8(a + (attr >> 3));
  return (b & (0x80u >> (attr & 7))) != 0;
}

void ZMachine::setAttr(uint16_t obj, uint16_t attr, bool on) {
  uint32_t a = objectEntryAddr(obj);
  uint16_t maxAttr = (_version <= 3) ? 32 : 48;
  if (!a || attr >= maxAttr) return;
  uint32_t byteAddr = a + (attr >> 3);
  uint8_t mask = static_cast<uint8_t>(0x80u >> (attr & 7));
  uint8_t b = readU8(byteAddr);
  writeU8(byteAddr, on ? static_cast<uint8_t>(b | mask) : static_cast<uint8_t>(b & ~mask));
}

uint32_t ZMachine::findPropAddr(uint16_t obj, uint16_t prop, uint16_t* outLen) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return 0;
  uint16_t propTable = (_version <= 3) ? readU16(a + 7) : readU16(a + 12);
  uint8_t nameWords = readU8(propTable);
  uint32_t p = static_cast<uint32_t>(propTable) + 1u + static_cast<uint32_t>(nameWords) * 2u;

  int guard = 0;
  while (guard++ < 512) {
    uint8_t sizeByte = readU8(p);
    if (sizeByte == 0) return 0;
    uint16_t pnum = 0;
    uint16_t plen = 0;
    uint32_t dataAddr = 0;
    if (_version <= 3) {
      pnum = sizeByte & 0x1Fu;
      plen = static_cast<uint16_t>((sizeByte >> 5) + 1);
      dataAddr = p + 1;
    } else {
      pnum = sizeByte & 0x3Fu;
      if (sizeByte & 0x80u) {
        uint8_t b2 = readU8(p + 1);
        plen = b2 & 0x3Fu;
        if (plen == 0) plen = 64;
        dataAddr = p + 2;
      } else {
        plen = (sizeByte & 0x40u) ? 2 : 1;
        dataAddr = p + 1;
      }
    }
    if (pnum == prop) {
      if (outLen) *outLen = plen;
      return dataAddr;
    }
    if (pnum < prop) return 0;
    p = dataAddr + plen;
  }
  return 0;
}

uint16_t ZMachine::getProp(uint16_t obj, uint16_t prop) const {
  uint16_t plen = 0;
  uint32_t addr = findPropAddr(obj, prop, &plen);
  if (addr != 0) {
    return (plen == 1) ? readU8(addr) : readU16(addr);
  }
  uint16_t maxProp = (_version <= 3) ? 31 : 63;
  if (prop == 0 || prop > maxProp) return 0;
  return readU16(static_cast<uint32_t>(_objTableAddr) + static_cast<uint32_t>(prop - 1) * 2u);
}

void ZMachine::putProp(uint16_t obj, uint16_t prop, uint16_t val) {
  uint16_t plen = 0;
  uint32_t addr = findPropAddr(obj, prop, &plen);
  if (addr == 0) return;
  if (plen == 1) writeU8(addr, static_cast<uint8_t>(val & 0xFF));
  else writeU16(addr, val);
}

uint16_t ZMachine::getNextProp(uint16_t obj, uint16_t prop) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return 0;
  uint16_t propTable = (_version <= 3) ? readU16(a + 7) : readU16(a + 12);
  uint8_t nameWords = readU8(propTable);
  uint32_t p = static_cast<uint32_t>(propTable) + 1u + static_cast<uint32_t>(nameWords) * 2u;

  if (prop == 0) {
    uint8_t sb = readU8(p);
    if (sb == 0) return 0;
    return (_version <= 3) ? (sb & 0x1Fu) : (sb & 0x3Fu);
  }

  uint16_t plen = 0;
  uint32_t addr = findPropAddr(obj, prop, &plen);
  if (addr == 0) return 0;
  uint8_t sb = readU8(addr + plen);
  if (sb == 0) return 0;
  return (_version <= 3) ? (sb & 0x1Fu) : (sb & 0x3Fu);
}

uint16_t ZMachine::getPropLen(uint16_t propDataAddr) const {
  if (propDataAddr == 0) return 0;
  uint8_t b = readU8(static_cast<uint32_t>(propDataAddr) - 1u);
  if (_version <= 3) return static_cast<uint16_t>((b >> 5) + 1);
  if (b & 0x80u) {
    uint16_t len = b & 0x3Fu;
    return (len == 0) ? 64 : len;
  }
  return (b & 0x40u) ? 2 : 1;
}

std::string ZMachine::objectShortName(uint16_t obj) const {
  uint32_t a = objectEntryAddr(obj);
  if (!a) return {};
  uint16_t propTable = (_version <= 3) ? readU16(a + 7) : readU16(a + 12);
  uint8_t nameWords = readU8(propTable);
  if (nameWords == 0) return {};
  std::string out;
  decodeZString(static_cast<uint32_t>(propTable) + 1u, out);
  return out;
}

// ── Text Decoding, ZSCII & Dictionary ────────────────────────────────────────

uint8_t ZMachine::alphabetChar(uint8_t alpha, uint8_t idx) const {
  if (idx >= 26) return '?';
  if (_version >= 5 && _alphabetAddr != 0) {
    return readU8(static_cast<uint32_t>(_alphabetAddr) + static_cast<uint32_t>(alpha) * 26u + idx);
  }
  if (alpha == 0) return static_cast<uint8_t>(kDefaultAlpha0[idx]);
  if (alpha == 1) return static_cast<uint8_t>(kDefaultAlpha1[idx]);
  return static_cast<uint8_t>((_version == 1) ? kV1Alpha2[idx] : kDefaultAlpha2[idx]);
}

void ZMachine::zsciiToUtf8(uint16_t zscii, std::string& out) const {
  if (zscii == 0) return;
  if (zscii == 13 || zscii == 10) {
    out.push_back('\n');
    return;
  }
  if (zscii == 9) {
    out.push_back(' ');
    return;
  }
  if (zscii >= 32 && zscii <= 126) {
    out.push_back(static_cast<char>(zscii));
    return;
  }
  if (zscii >= 155 && zscii <= 251) {
    uint16_t idx = static_cast<uint16_t>(zscii - 155);
    if (_unicodeTableAddr != 0) {
      uint8_t count = readU8(_unicodeTableAddr);
      if (idx < count) {
        uint16_t cp = readU16(static_cast<uint32_t>(_unicodeTableAddr) + 1u + idx * 2u);
        appendCodepointUtf8(cp, out);
        return;
      }
    } else if (idx < 69) {
      appendCodepointUtf8(kDefaultUnicode[idx], out);
      return;
    }
  }
}

uint32_t ZMachine::decodeZString(uint32_t addr, std::string& out, int abbrDepth) const {
  uint32_t start = addr;
  uint8_t curAlpha = 0;
  uint8_t lockAlpha = 0;
  int abbrevPrefix = 0;
  int zsciiState = 0;
  uint16_t zsciiHi = 0;

  int guard = 0;
  while (guard++ < 16384) {
    uint16_t word = readU16(addr);
    addr += 2;
    uint8_t zc[3] = {
        static_cast<uint8_t>((word >> 10) & 0x1Fu),
        static_cast<uint8_t>((word >> 5) & 0x1Fu),
        static_cast<uint8_t>(word & 0x1Fu),
    };
    for (int i = 0; i < 3; ++i) {
      uint8_t z = zc[i];
      if (zsciiState == 1) {
        zsciiHi = z;
        zsciiState = 2;
        continue;
      }
      if (zsciiState == 2) {
        uint16_t code = static_cast<uint16_t>((zsciiHi << 5) | z);
        zsciiToUtf8(code, out);
        zsciiState = 0;
        curAlpha = lockAlpha;
        continue;
      }
      if (abbrevPrefix != 0) {
        if (abbrDepth < 2 && _abbrevAddr != 0) {
          uint16_t idx = static_cast<uint16_t>(32 * (abbrevPrefix - 1) + z);
          uint16_t waddr = readU16(static_cast<uint32_t>(_abbrevAddr) + static_cast<uint32_t>(idx) * 2u);
          decodeZString(static_cast<uint32_t>(waddr) * 2u, out, abbrDepth + 1);
        }
        abbrevPrefix = 0;
        curAlpha = lockAlpha;
        continue;
      }

      if (z == 0) {
        out.push_back(' ');
        curAlpha = lockAlpha;
      } else if (_version == 1 && z == 1) {
        out.push_back('\n');
        curAlpha = lockAlpha;
      } else if ((_version == 2 && z == 1) || (_version >= 3 && z >= 1 && z <= 3)) {
        abbrevPrefix = z;
      } else if (_version <= 2 && z == 2) {
        curAlpha = static_cast<uint8_t>((curAlpha + 1) % 3);
      } else if (_version <= 2 && z == 3) {
        curAlpha = static_cast<uint8_t>((curAlpha + 2) % 3);
      } else if (_version <= 2 && z == 4) {
        lockAlpha = static_cast<uint8_t>((lockAlpha + 1) % 3);
        curAlpha = lockAlpha;
      } else if (_version <= 2 && z == 5) {
        lockAlpha = static_cast<uint8_t>((lockAlpha + 2) % 3);
        curAlpha = lockAlpha;
      } else if (_version >= 3 && z == 4) {
        curAlpha = 1;
      } else if (_version >= 3 && z == 5) {
        curAlpha = 2;
      } else if (z >= 6) {
        if (curAlpha == 2 && z == 6) {
          zsciiState = 1;
        } else if (curAlpha == 2 && z == 7 && _version >= 2) {
          out.push_back('\n');
          curAlpha = lockAlpha;
        } else {
          uint8_t ch = alphabetChar(curAlpha, static_cast<uint8_t>(z - 6));
          zsciiToUtf8(ch, out);
          curAlpha = lockAlpha;
        }
      }
    }
    if (word & 0x8000u) break;
  }
  return addr - start;
}

uint8_t ZMachine::unicodeToZscii(uint32_t cp) const {
  if (cp == '\n' || cp == '\r') return 13;
  if (cp >= 32u && cp <= 126u) return static_cast<uint8_t>(cp);
  if (cp > 0xFFFFu) return 0;
  const uint16_t u16 = static_cast<uint16_t>(cp);
  if (_unicodeTableAddr != 0) {
    const uint8_t count = readU8(_unicodeTableAddr);
    for (uint8_t i = 0; i < count && (155u + i) <= 251u; ++i) {
      if (readU16(static_cast<uint32_t>(_unicodeTableAddr) + 1u + static_cast<uint32_t>(i) * 2u) == u16) {
        return static_cast<uint8_t>(155u + i);
      }
    }
    return 0;
  }
  for (uint8_t i = 0; i < 69u; ++i) {
    if (kDefaultUnicode[i] == u16) return static_cast<uint8_t>(155u + i);
  }
  return 0;
}

void ZMachine::utf8ToZsciiLower(const char* utf8, size_t len, std::vector<uint8_t>& out) const {
  out.clear();
  if (!utf8 || len == 0) return;
  out.reserve(len);
  size_t pos = 0;
  while (pos < len) {
    uint32_t cp = lowercaseUnicode(decodeUtf8Codepoint(utf8, len, pos));
    if (cp == '\t') {
      out.push_back(' ');
      continue;
    }
    uint8_t z = unicodeToZscii(cp);
    if (z != 0) {
      out.push_back(z);
    } else {
      // Character not in this story's Unicode table: gracefully fold to ASCII (e.g. œ -> oe)
      foldUnicodeToAscii(cp, out);
    }
  }
}

void ZMachine::encodeDictionaryWord(const char* word, size_t len, uint8_t out[6]) const {
  const int maxZ = (_version <= 3) ? 6 : 9;
  uint8_t zchars[9];
  int count = 0;

  for (size_t i = 0; i < len && count < maxZ; ++i) {
    uint8_t c = static_cast<uint8_t>(word[i]);
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<uint8_t>(c + 32u);
    } else if (c >= 155u && c <= 251u) {
      // Lowercase uppercase ZSCII accented letters (e.g. É -> é) using the active Unicode table.
      uint16_t cp = 0;
      const uint16_t idx = static_cast<uint16_t>(c - 155u);
      if (_unicodeTableAddr != 0) {
        const uint8_t ucnt = readU8(_unicodeTableAddr);
        if (idx < ucnt) {
          cp = readU16(static_cast<uint32_t>(_unicodeTableAddr) + 1u + static_cast<uint32_t>(idx) * 2u);
        }
      } else if (idx < 69u) {
        cp = kDefaultUnicode[idx];
      }
      if (cp != 0) {
        const uint32_t low = lowercaseUnicode(cp);
        if (low != cp) {
          const uint8_t lz = unicodeToZscii(low);
          if (lz != 0) c = lz;
        }
      }
    }

    int foundAlpha = -1;
    int foundIdx = -1;
    if (_alphabetAddr == 0 || _alphabetAddr >= _dynamicSize) {
      uint8_t enc = _zsciiToAlphaZ[c];
      if (enc != 0) {
        foundAlpha = enc >> 5;
        foundIdx = (enc & 0x1Fu) - 6;
      }
    } else {
      for (int a = 0; a < 3 && foundAlpha < 0; ++a) {
        int startIdx = (a == 2) ? 2 : 0;  // skip A2 z=6 (escape) and z=7 (newline)
        if (_version == 1 && a == 2) startIdx = 1;
        for (int k = startIdx; k < 26; ++k) {
          if (alphabetChar(static_cast<uint8_t>(a), static_cast<uint8_t>(k)) == c) {
            foundAlpha = a;
            foundIdx = k;
            break;
          }
        }
      }
    }

    if (foundAlpha == 0) {
      zchars[count++] = static_cast<uint8_t>(foundIdx + 6);
    } else if (foundAlpha == 1) {
      if (count < maxZ) zchars[count++] = (_version <= 2) ? 2 : 4;
      if (count < maxZ) zchars[count++] = static_cast<uint8_t>(foundIdx + 6);
    } else if (foundAlpha == 2) {
      if (count < maxZ) zchars[count++] = (_version <= 2) ? 3 : 5;
      if (count < maxZ) zchars[count++] = static_cast<uint8_t>(foundIdx + 6);
    } else {
      // 10-bit ZSCII escape (shift to A2, 6, hi5, lo5)
      if (count < maxZ) zchars[count++] = (_version <= 2) ? 3 : 5;
      if (count < maxZ) zchars[count++] = 6;
      if (count < maxZ) zchars[count++] = static_cast<uint8_t>((c >> 5) & 0x1Fu);
      if (count < maxZ) zchars[count++] = static_cast<uint8_t>(c & 0x1Fu);
    }
  }

  while (count < maxZ) zchars[count++] = 5;

  const int numWords = (_version <= 3) ? 2 : 3;
  std::memset(out, 0, 6);
  for (int w = 0; w < numWords; ++w) {
    uint16_t packed = static_cast<uint16_t>((static_cast<uint16_t>(zchars[w * 3]) << 10) |
                                            (static_cast<uint16_t>(zchars[w * 3 + 1]) << 5) |
                                            static_cast<uint16_t>(zchars[w * 3 + 2]));
    if (w == numWords - 1) packed |= 0x8000u;
    out[w * 2] = static_cast<uint8_t>(packed >> 8);
    out[w * 2 + 1] = static_cast<uint8_t>(packed & 0xFF);
  }
}

uint16_t ZMachine::lookupDictionaryWordZscii(const uint8_t* word, size_t len, uint16_t dictAddr) const {
  if (!isLoaded() || !word || len == 0) return 0;
  uint16_t d = dictAddr ? dictAddr : _dictAddr;
  if (d == 0) return 0;

  uint8_t numSep = readU8(d);
  uint8_t entryLen = readU8(static_cast<uint32_t>(d) + 1u + numSep);
  int16_t rawCount = readS16(static_cast<uint32_t>(d) + 2u + numSep);
  bool sorted = (rawCount >= 0);
  uint16_t count = static_cast<uint16_t>(sorted ? rawCount : -rawCount);
  uint32_t start = static_cast<uint32_t>(d) + 4u + numSep;
  const int keyBytes = (_version <= 3) ? 4 : 6;
  if (count == 0 || entryLen < keyBytes) return 0;

  uint8_t key[6];
  encodeDictionaryWord(reinterpret_cast<const char*>(word), len, key);

  auto cmpAt = [&](uint16_t idx) -> int {
    uint32_t addr = start + static_cast<uint32_t>(idx) * entryLen;
    for (int i = 0; i < keyBytes; ++i) {
      uint8_t b = readU8(addr + i);
      if (key[i] != b) return (key[i] < b) ? -1 : 1;
    }
    return 0;
  };

  if (sorted) {
    int lo = 0;
    int hi = static_cast<int>(count) - 1;
    while (lo <= hi) {
      int mid = lo + (hi - lo) / 2;
      int c = cmpAt(static_cast<uint16_t>(mid));
      if (c == 0) return static_cast<uint16_t>(start + static_cast<uint32_t>(mid) * entryLen);
      if (c < 0) hi = mid - 1;
      else lo = mid + 1;
    }
    return 0;
  }

  for (uint16_t i = 0; i < count; ++i) {
    if (cmpAt(i) == 0) return static_cast<uint16_t>(start + static_cast<uint32_t>(i) * entryLen);
  }
  return 0;
}

uint16_t ZMachine::lookupDictionaryWord(const char* word, size_t len, uint16_t dictAddr) const {
  if (!isLoaded() || !word || len == 0) return 0;

  // Fast path: pure ASCII
  bool hasNonAscii = false;
  for (size_t i = 0; i < len; ++i) {
    if (static_cast<uint8_t>(word[i]) >= 0x80u) {
      hasNonAscii = true;
      break;
    }
  }
  if (!hasNonAscii) {
    return lookupDictionaryWordZscii(reinterpret_cast<const uint8_t*>(word), len, dictAddr);
  }

  // 1. Try native UTF-8 -> lowercase ZSCII lookup (matches accented dict entries like évier / fenêtr / öffne)
  std::vector<uint8_t> zbuf;
  utf8ToZsciiLower(word, len, zbuf);
  if (!zbuf.empty()) {
    uint16_t addr = lookupDictionaryWordZscii(zbuf.data(), zbuf.size(), dictAddr);
    if (addr != 0) return addr;
  }

  // 2. Fallback: accent-folded ASCII stem (InformFR / InformATE / Inform-DE store most words unaccented
  //    and strip diacritics from player input in LanguageToInformese before tokenising!)
  std::vector<uint8_t> folded;
  folded.reserve(len);
  size_t pos = 0;
  while (pos < len) {
    foldUnicodeToAscii(decodeUtf8Codepoint(word, len, pos), folded);
  }
  if (!folded.empty()) {
    return lookupDictionaryWordZscii(folded.data(), folded.size(), dictAddr);
  }
  return 0;
}

void ZMachine::extractDictionaryWords(std::vector<std::string>& outWords) const {
  outWords.clear();
  if (!isLoaded() || _dictAddr == 0) return;

  uint8_t numSep = readU8(_dictAddr);
  uint8_t entryLen = readU8(static_cast<uint32_t>(_dictAddr) + 1u + numSep);
  int16_t rawCount = readS16(static_cast<uint32_t>(_dictAddr) + 2u + numSep);
  uint16_t count = static_cast<uint16_t>((rawCount >= 0) ? rawCount : -rawCount);
  uint32_t start = static_cast<uint32_t>(_dictAddr) + 4u + numSep;
  if (count == 0 || entryLen < 4) return;

  outWords.reserve(count);
  std::string word;
  for (uint16_t i = 0; i < count; ++i) {
    word.clear();
    decodeZString(start + static_cast<uint32_t>(i) * entryLen, word);
    if (!word.empty()) outWords.push_back(word);
  }
}

void ZMachine::tokenise(uint16_t textBuf, uint16_t parseBuf, uint16_t dictAddr, bool skipUnknown) {
  if (parseBuf == 0) return;
  uint16_t d = dictAddr ? dictAddr : _dictAddr;
  uint8_t numSep = readU8(d);
  uint8_t seps[256];
  for (uint8_t i = 0; i < numSep; ++i) seps[i] = readU8(static_cast<uint32_t>(d) + 1u + i);

  auto isSep = [&](uint8_t c) -> bool {
    for (uint8_t i = 0; i < numSep; ++i) {
      if (seps[i] == c) return true;
    }
    return false;
  };

  uint32_t textStart = (_version <= 4) ? (static_cast<uint32_t>(textBuf) + 1u)
                                       : (static_cast<uint32_t>(textBuf) + 2u);
  size_t textLen = 0;
  if (_version <= 4) {
    while (textLen < 255 && readU8(textStart + textLen) != 0) ++textLen;
  } else {
    textLen = readU8(static_cast<uint32_t>(textBuf) + 1u);
  }

  uint8_t maxTokens = readU8(parseBuf);
  uint8_t tokCount = 0;
  size_t pos = 0;

  while (pos < textLen && tokCount < maxTokens) {
    while (pos < textLen && readU8(textStart + pos) == ' ') ++pos;
    if (pos >= textLen) break;

    size_t tokStart = pos;
    size_t tokLen = 0;
    if (isSep(readU8(textStart + pos))) {
      tokLen = 1;
      ++pos;
    } else {
      while (pos < textLen) {
        uint8_t ch = readU8(textStart + pos);
        if (ch == ' ' || isSep(ch)) break;
        ++pos;
      }
      tokLen = pos - tokStart;
    }

    uint8_t wordBuf[64];
    size_t copyLen = std::min(tokLen, sizeof(wordBuf));
    for (size_t k = 0; k < copyLen; ++k) {
      wordBuf[k] = readU8(textStart + tokStart + k);
    }

    uint16_t found = lookupDictionaryWordZscii(wordBuf, copyLen, d);
    uint32_t entryAddr = static_cast<uint32_t>(parseBuf) + 2u + static_cast<uint32_t>(tokCount) * 4u;
    if (found != 0 || !skipUnknown) {
      writeU16(entryAddr, found);
      writeU8(entryAddr + 2, static_cast<uint8_t>(tokLen));
      writeU8(entryAddr + 3, static_cast<uint8_t>((_version <= 4 ? 1u : 2u) + tokStart));
    }
    ++tokCount;
  }

  writeU8(static_cast<uint32_t>(parseBuf) + 1u, tokCount);
}

// ── Output & Windows ─────────────────────────────────────────────────────────

void ZMachine::appendLowerUtf8(const char* s, size_t len) {
  if (!s || len == 0) return;
  if (_output.empty() || _output.back().style != _textStyle) {
    _output.push_back(ZOutputChunk{std::string(s, len), _textStyle});
  } else {
    _output.back().text.append(s, len);
  }
}

void ZMachine::appendUpperUtf8(const char* utf8, size_t len) {
  if (_upperHeight == 0 || !utf8 || len == 0) return;
  size_t pos = 0;
  while (pos < len) {
    const size_t charStart = pos;
    const uint32_t cp = decodeUtf8Codepoint(utf8, len, pos);
    if (cp == '\n' || cp == '\r') {
      _cursorCol = 1;
      if (_cursorRow < _upperHeight) ++_cursorRow;
      continue;
    }
    if (_cursorRow < 1 || _cursorRow > _upperHeight) continue;
    if (_upperLines.size() < _upperHeight) _upperLines.resize(_upperHeight);
    if (_cursorCol < 1 || _cursorCol > _screenCols) continue;

    std::string& line = _upperLines[_cursorRow - 1];
    // Locate the byte range of the (_cursorCol - 1)-th UTF-8 character in `line`.
    size_t bytePos = 0;
    uint8_t colIdx = 0;
    while (bytePos < line.size() && colIdx + 1 < _cursorCol) {
      size_t tmp = bytePos;
      (void)decodeUtf8Codepoint(line.data(), line.size(), tmp);
      bytePos = tmp;
      ++colIdx;
    }
    while (colIdx + 1 < _cursorCol) {
      line.push_back(' ');
      bytePos = line.size();
      ++colIdx;
    }
    if (bytePos < line.size()) {
      size_t charEnd = bytePos;
      (void)decodeUtf8Codepoint(line.data(), line.size(), charEnd);
      line.replace(bytePos, charEnd - bytePos, utf8 + charStart, pos - charStart);
    } else {
      line.append(utf8 + charStart, pos - charStart);
    }
    ++_cursorCol;
  }
}

void ZMachine::emitChar(uint16_t zscii) {
  if (!_stream3.empty()) {
    auto& f = _stream3.back();
    writeU8(static_cast<uint32_t>(f.tableAddr) + f.writeOffset,
            static_cast<uint8_t>((zscii == 10) ? 13 : (zscii & 0xFF)));
    ++f.writeOffset;
    return;
  }
  if (!_streamScreen) return;

  std::string utf8;
  zsciiToUtf8(zscii, utf8);
  if (utf8.empty()) return;

  if (_activeWindow == 1) {
    appendUpperUtf8(utf8.data(), utf8.size());
  } else {
    appendLowerUtf8(utf8.data(), utf8.size());
  }
}

void ZMachine::emitUtf8(const char* s, size_t len) {
  if (!s || len == 0) return;
  if (!_stream3.empty()) {
    auto& f = _stream3.back();
    std::vector<uint8_t> zbuf;
    size_t pos = 0;
    while (pos < len) {
      uint32_t cp = decodeUtf8Codepoint(s, len, pos);
      uint8_t z = unicodeToZscii(cp);
      if (z == 0) z = '?';
      writeU8(static_cast<uint32_t>(f.tableAddr) + f.writeOffset, z);
      ++f.writeOffset;
    }
    return;
  }
  if (!_streamScreen) return;
  if (_activeWindow == 1) {
    appendUpperUtf8(s, len);
  } else {
    appendLowerUtf8(s, len);
  }
}

void ZMachine::emitString(const std::string& s) {
  emitUtf8(s.data(), s.size());
}

std::vector<ZOutputChunk> ZMachine::takeOutput() {
  std::vector<ZOutputChunk> out;
  out.swap(_output);
  return out;
}

bool ZMachine::takeClearScreenFlag() {
  bool f = _clearScreenFlag;
  _clearScreenFlag = false;
  return f;
}

ZStatusLine ZMachine::getStatusLine() const {
  ZStatusLine st{};
  if (!isLoaded() || _version > 3) return st;
  st.valid = true;
  st.isTimeGame = (_dynMem[0x01] & 0x02u) != 0;
  uint16_t locObj = readU16(_globalsAddr);
  st.location = objectShortName(locObj);
  st.scoreOrHours = readS16(static_cast<uint32_t>(_globalsAddr) + 2u);
  st.movesOrMins = readS16(static_cast<uint32_t>(_globalsAddr) + 4u);
  return st;
}

// ── RNG ──────────────────────────────────────────────────────────────────────

uint16_t ZMachine::nextRandom(int16_t range) {
  if (range < 0) {
    _rngPredictable = true;
    _rngPredictLimit = static_cast<uint16_t>(-range);
    _rngPredictCounter = 0;
    return 0;
  }
  if (range == 0) {
    _rngPredictable = false;
    _rngState ^= 0x9E3779B9u;
    if (_rngState == 0) _rngState = 1;
    return 0;
  }
  if (_rngPredictable && _rngPredictLimit > 0) {
    uint16_t v = static_cast<uint16_t>((_rngPredictCounter % _rngPredictLimit) + 1);
    ++_rngPredictCounter;
    return static_cast<uint16_t>(((v - 1) % static_cast<uint16_t>(range)) + 1);
  }
  // Xorshift32
  uint32_t x = _rngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  _rngState = x ? x : 1;
  return static_cast<uint16_t>((_rngState % static_cast<uint32_t>(range)) + 1u);
}

// ── Snapshots, Quetzal & Undo ────────────────────────────────────────────────

ZSnapshotState ZMachine::captureState(uint32_t pcOverride) const {
  ZSnapshotState st{};
  st.release = _release;
  std::memcpy(st.serial, _serial, 6);
  st.checksum = _checksum;
  st.pc = pcOverride;
  st.dynamicMem = _dynMem;
  st.frames = _frames;
  if (_evalPtr && _evalTop > 0) {
    st.evalStack.assign(_evalPtr, _evalPtr + _evalTop);
  }
  return st;
}

bool ZMachine::restoreState(const ZSnapshotState& st) {
  if (!isLoaded() || st.dynamicMem.size() != _dynamicSize || st.frames.empty()) return false;
  uint16_t preservedFlags2 = readU16(0x10) & 0x0003u;
  _dynMem = st.dynamicMem;
  _dynPtr = _dynMem.data();
  _dynSize32 = static_cast<uint32_t>(_dynMem.size());
  writeU16(0x10, (readU16(0x10) & static_cast<uint16_t>(~0x0003u)) | preservedFlags2);
  initHeader();
  buildAlphabetLookup();
  _frames = st.frames;
  _frames.reserve(64);
  _curFrame = &_frames.back();
  _evalBuf.resize(std::max<size_t>(1024u, st.evalStack.size()));
  _evalPtr = _evalBuf.data();
  _evalTop = static_cast<uint32_t>(std::min<size_t>(st.evalStack.size(), _evalBuf.size()));
  if (_evalTop > 0) {
    std::memcpy(_evalPtr, st.evalStack.data(), _evalTop * sizeof(uint16_t));
  }
  _pc = st.pc;
  _stream3.clear();
  _status = ZStepStatus::Running;
  return true;
}

void ZMachine::pushAutoUndo(uint32_t promptOpcodePC) {
  if (_maxAutoUndo == 0) return;
  if (_autoUndoStack.size() >= _maxAutoUndo) {
    _autoUndoStack.erase(_autoUndoStack.begin());
  }
  _autoUndoStack.push_back(UndoEntry{captureState(promptOpcodePC), true});
}

bool ZMachine::performAutoUndo() {
  if (_autoUndoStack.empty()) return false;
  UndoEntry e = std::move(_autoUndoStack.back());
  _autoUndoStack.pop_back();
  if (!restoreState(e.state)) return false;
  // Re-step the prompt opcode so VM returns cleanly to NeedLineInput.
  step(16);
  return true;
}

bool ZMachine::exportQuetzal(std::vector<uint8_t>& outBytes) const {
  if (!isLoaded()) return false;
  // At NeedSave, _pc is already at the save instruction's branch/store byte (Quetzal 1.4).
  // At NeedLineInput / NeedCharInput (auto-save / sleep resume), save _pendingPromptPC so restoring re-enters the prompt!
  uint32_t savePC = (_status == ZStepStatus::NeedLineInput || _status == ZStepStatus::NeedCharInput)
                        ? _pendingPromptPC
                        : _pc;
  return encodeQuetzal(captureState(savePC), _story, _storySize, outBytes);
}

bool ZMachine::importQuetzal(const uint8_t* data, size_t size) {
  if (!isLoaded()) return false;
  ZSnapshotState st{};
  if (!decodeQuetzal(data, size, _story, _storySize, _dynamicSize, st)) return false;
  if (!restoreState(st)) return false;
  // If we were inside @restore (story-initiated restore), Quetzal 1.4 expects us to
  // execute the branch/store at restored PC (true / 2). If restored externally from UI
  // (at NeedLineInput / startup resume), the saved PC is the prompt opcode itself!
  if (_status == ZStepStatus::Running && _pendingSaveBranch) {
    // Only reached via completeRestore() below; external callers resume from prompt PC directly.
  }
  return true;
}

void ZMachine::completeSave(bool ok) {
  if (_status != ZStepStatus::NeedSave) return;
  _status = ZStepStatus::Running;
  if (_version <= 3) {
    doBranch(ok);
  } else {
    uint8_t sv = readU8(_pc++);
    writeVar(sv, ok ? 1 : 0);
  }
}

void ZMachine::completeRestore(bool ok) {
  if (_status != ZStepStatus::NeedRestore && _status != ZStepStatus::Running) return;
  _status = ZStepStatus::Running;
  if (_version <= 3) {
    doBranch(ok);
  } else {
    uint8_t sv = readU8(_pc++);
    writeVar(sv, ok ? 2 : 0);
  }
}

// ── Input Submission ─────────────────────────────────────────────────────────

bool ZMachine::submitLine(const std::string& line) {
  if (_status != ZStepStatus::NeedLineInput) return false;

  pushAutoUndo(_pendingPromptPC);

  std::vector<uint8_t> zline;
  utf8ToZsciiLower(line.data(), line.size(), zline);

  uint8_t maxChars = readU8(_pendingTextBuf);
  if (maxChars == 0) maxChars = 60;
  size_t n = std::min(zline.size(), static_cast<size_t>(maxChars));

  if (_version <= 4) {
    for (size_t i = 0; i < n; ++i) {
      writeU8(static_cast<uint32_t>(_pendingTextBuf) + 1u + i, zline[i]);
    }
    writeU8(static_cast<uint32_t>(_pendingTextBuf) + 1u + n, 0);
    tokenise(_pendingTextBuf, _pendingParseBuf, 0, false);
  } else {
    writeU8(static_cast<uint32_t>(_pendingTextBuf) + 1u, static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; ++i) {
      writeU8(static_cast<uint32_t>(_pendingTextBuf) + 2u + i, zline[i]);
    }
    if (_pendingParseBuf != 0) {
      tokenise(_pendingTextBuf, _pendingParseBuf, 0, false);
    }
    writeVar(_pendingStoreVar, 13);  // Enter terminating key
  }

  _status = ZStepStatus::Running;
  return true;
}

bool ZMachine::submitChar(uint8_t zscii) {
  if (_status != ZStepStatus::NeedCharInput) return false;
  writeVar(_pendingStoreVar, zscii);
  _status = ZStepStatus::Running;
  return true;
}

// ── Execution Loop & Opcode Dispatch ─────────────────────────────────────────

__attribute__((optimize("O2")))
ZStepStatus ZMachine::step(uint32_t maxSteps) {
  if (!isLoaded()) {
    _status = ZStepStatus::Error;
    _error = "No Z-code story loaded";
    return _status;
  }
  if (_status != ZStepStatus::Running) return _status;

  uint32_t pc = _pc;
  const uint8_t* const rom = _story;
  uint8_t* dyn = _dynPtr;
  uint32_t dynSz = _dynSize32;
  const uint32_t romSz = _storySize32;
  const uint32_t globals = _globalsAddr;
  const uint8_t ver = _version;
  const uint32_t objBase = static_cast<uint32_t>(_objTableAddr) + (ver <= 3 ? 62u : 126u);
  const uint16_t maxAttr = (ver <= 3) ? 32u : 48u;
  uint16_t* evalPtr = _evalPtr;
  uint32_t evalTop = _evalTop;
  const uint32_t evalCap = static_cast<uint32_t>(_evalBuf.size());
  uint16_t* locals = _curFrame ? _curFrame->locals : nullptr;
  uint32_t stackBase = _curFrame ? _curFrame->stackBase : 0;

  auto memU8 = [&](uint32_t a) __attribute__((always_inline)) -> uint8_t {
    return (a < dynSz) ? dyn[a] : ((a < romSz) ? rom[a] : 0);
  };
  auto memU16 = [&](uint32_t a) -> uint16_t {
    const uint8_t* p = (a + 1u < dynSz) ? dyn : ((a >= dynSz && a + 1u < romSz) ? rom : nullptr);
    return __builtin_expect(p != nullptr, 1)
               ? static_cast<uint16_t>((static_cast<uint16_t>(p[a]) << 8) | p[a + 1u])
               : readU16(a);
  };
  auto memW8 = [&](uint32_t a, uint8_t v) {
    if (a < dynSz) dyn[a] = v;
  };
  auto memW16 = [&](uint32_t a, uint16_t v) {
    if (a + 1u < dynSz) {
      dyn[a] = static_cast<uint8_t>(v >> 8);
      dyn[a + 1u] = static_cast<uint8_t>(v & 0xFF);
    } else {
      writeU16(a, v);
    }
  };
  auto fetchU8 = [&]() __attribute__((always_inline)) -> uint8_t {
    uint32_t p = pc++;
    return __builtin_expect(p >= dynSz, 1) ? rom[p] : dyn[p];
  };
  auto fetchU16 = [&]() __attribute__((always_inline)) -> uint16_t {
    uint32_t p = pc;
    pc += 2;
    const uint8_t* b = __builtin_expect(p >= dynSz, 1) ? rom : dyn;
    return static_cast<uint16_t>((static_cast<uint16_t>(b[p]) << 8) | b[p + 1u]);
  };
  auto getVar = [&](uint8_t v) __attribute__((always_inline)) -> uint16_t {
    if (v == 0) return (evalTop > stackBase) ? evalPtr[--evalTop] : 0;
    if (v <= 15) return locals[v - 1];
    uint32_t ga = globals + static_cast<uint32_t>(v - 16) * 2u;
    return static_cast<uint16_t>((static_cast<uint16_t>(dyn[ga]) << 8) | dyn[ga + 1u]);
  };
  auto setVar = [&](uint8_t v, uint16_t val) {
    if (v == 0) {
      if (evalTop < evalCap) evalPtr[evalTop++] = val;
      return;
    }
    if (v <= 15) {
      locals[v - 1] = val;
      return;
    }
    uint32_t ga = globals + static_cast<uint32_t>(v - 16) * 2u;
    dyn[ga] = static_cast<uint8_t>(val >> 8);
    dyn[ga + 1u] = static_cast<uint8_t>(val & 0xFF);
  };
  auto getVarInd = [&](uint8_t v) -> uint16_t {
    if (v == 0) return (evalTop > stackBase) ? evalPtr[evalTop - 1u] : 0;
    if (v <= 15) return locals[v - 1];
    return memU16(globals + static_cast<uint32_t>(v - 16) * 2u);
  };
  auto setVarInd = [&](uint8_t v, uint16_t val) {
    if (v == 0) {
      if (evalTop > stackBase) evalPtr[evalTop - 1u] = val;
      else if (evalTop < evalCap) evalPtr[evalTop++] = val;
      return;
    }
    if (v <= 15) {
      locals[v - 1] = val;
      return;
    }
    memW16(globals + static_cast<uint32_t>(v - 16) * 2u, val);
  };
  auto objAddr = [&](uint16_t obj) -> uint32_t {
    if (obj == 0) return 0;
    if (ver <= 3) return (obj <= 255) ? (objBase + static_cast<uint32_t>(obj - 1) * 9u) : 0;
    return objBase + static_cast<uint32_t>(obj - 1) * 14u;
  };
  auto syncOut = [&](uint32_t opPC) {
    _pc = pc;
    _evalTop = evalTop;
    _currentOpPC = opPC;
  };
  auto syncIn = [&]() {
    pc = _pc;
    evalTop = _evalTop;
    dyn = _dynPtr;
    dynSz = _dynSize32;
    evalPtr = _evalPtr;
    if (_curFrame) {
      locals = _curFrame->locals;
      stackBase = _curFrame->stackBase;
    }
  };

  uint16_t args[8];
  uint8_t argc = 0;
  uint8_t op = 0;
  uint32_t opPC = 0;
  bool brCond = false;
  uint16_t storeVal = 0;
  uint16_t retVal = 0;
  uint16_t callAddr = 0;
  const uint16_t* callArgs = nullptr;
  uint8_t callArgc = 0;
  bool callStore = false;
  uint8_t callStoreVar = 0;

  for (uint32_t stepIdx = 0; stepIdx < maxSteps; ++stepIdx) {
    if (__builtin_expect(pc >= romSz, 0)) {
      _error = "PC out of bounds";
      _status = ZStepStatus::Error;
      break;
    }
    opPC = pc;
    const uint8_t opcode = fetchU8();

    if (opcode < 0x80u) {
      // Long form 2OP (most frequent Z-machine instruction form)
      args[0] = (opcode & 0x40u) ? getVar(fetchU8()) : fetchU8();
      args[1] = (opcode & 0x20u) ? getVar(fetchU8()) : fetchU8();
      argc = 2;
      op = opcode & 0x1Fu;
      goto dispatch_2op;
    }

    if (opcode < 0xC0u) {
      uint8_t opType = (opcode >> 4) & 3u;
      op = opcode & 0x0Fu;
      if (opType == 3) {
        // Short 0OP (0xB0..0xBF) + Extended (0xBE in v5+)
        switch (op) {
          case 0x00: retVal = 1; goto do_return;  // rtrue
          case 0x01: retVal = 0; goto do_return;  // rfalse
          case 0x04: continue;                    // nop
          case 0x08:                              // ret_popped
            retVal = (evalTop > stackBase) ? evalPtr[--evalTop] : 0;
            goto do_return;
          case 0x09:  // pop (v1-4) / catch (v5+)
            if (ver <= 4) {
              if (evalTop > stackBase) --evalTop;
              continue;
            }
            storeVal = static_cast<uint16_t>(_frames.size());
            goto do_store;
          default: {
            if (opcode == 0xBEu && ver >= 5) {
              uint8_t extOp = fetchU8();
              uint8_t types = fetchU8();
              argc = 0;
              for (int i = 3; i >= 0; --i) {
                uint8_t t = (types >> (i * 2)) & 3u;
                if (t == 3) break;
                args[argc++] = (t == 0) ? fetchU16() : (t == 1) ? fetchU8() : getVar(fetchU8());
              }
              syncOut(opPC);
              bool ok = executeEXT(extOp, args, argc);
              syncIn();
              if (!ok || _status != ZStepStatus::Running) goto done;
              continue;
            }
            syncOut(opPC);
            bool ok = execute0OP(op);
            syncIn();
            if (!ok || _status != ZStepStatus::Running) goto done;
            continue;
          }
        }
      }
      // Short 1OP (0x80..0xAF)
      uint16_t a0 = (opType == 0) ? fetchU16() : (opType == 1) ? fetchU8() : getVar(fetchU8());
      switch (op) {
        case 0x00: brCond = (a0 == 0); goto do_branch;  // jz
        case 0x01: {  // get_sibling
          uint32_t oa = objAddr(a0);
          uint16_t s = oa ? ((ver <= 3) ? memU8(oa + 5) : memU16(oa + 8)) : 0;
          setVar(fetchU8(), s);
          brCond = (s != 0);
          goto do_branch;
        }
        case 0x02: {  // get_child
          uint32_t oa = objAddr(a0);
          uint16_t c = oa ? ((ver <= 3) ? memU8(oa + 6) : memU16(oa + 10)) : 0;
          setVar(fetchU8(), c);
          brCond = (c != 0);
          goto do_branch;
        }
        case 0x03: {  // get_parent
          uint32_t oa = objAddr(a0);
          storeVal = oa ? ((ver <= 3) ? memU8(oa + 4) : memU16(oa + 6)) : 0;
          goto do_store;
        }
        case 0x05: {  // inc
          uint8_t vn = static_cast<uint8_t>(a0);
          setVarInd(vn, static_cast<uint16_t>(getVarInd(vn) + 1));
          continue;
        }
        case 0x06: {  // dec
          uint8_t vn = static_cast<uint8_t>(a0);
          setVarInd(vn, static_cast<uint16_t>(getVarInd(vn) - 1));
          continue;
        }
        case 0x08:  // call_1s
          callAddr = a0; callArgs = nullptr; callArgc = 0; callStore = true; callStoreVar = fetchU8();
          goto do_call;
        case 0x0B: retVal = a0; goto do_return;  // ret
        case 0x0C:  // jump
          pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + static_cast<int16_t>(a0) - 2);
          continue;
        case 0x0E:  // load
          storeVal = getVarInd(static_cast<uint8_t>(a0));
          goto do_store;
        case 0x0F:  // not (v1-4) / call_1n (v5+)
          if (ver <= 4) {
            storeVal = static_cast<uint16_t>(~a0);
            goto do_store;
          }
          callAddr = a0; callArgs = nullptr; callArgc = 0; callStore = false; callStoreVar = 0;
          goto do_call;
        default: {
          syncOut(opPC);
          bool ok = execute1OP(op, a0);
          syncIn();
          if (!ok || _status != ZStepStatus::Running) goto done;
          continue;
        }
      }
    }

    // Variable form: 0xC0..0xDF (2OP) or 0xE0..0xFF (VAR)
    {
      const bool isVar = (opcode & 0x20u) != 0;
      op = opcode & 0x1Fu;
      const bool doubleVar = isVar && (op == 0x0Cu || op == 0x1Au);
      uint8_t tbs[2] = {fetchU8(), doubleVar ? fetchU8() : uint8_t(0xFFu)};
      const int nBytes = doubleVar ? 2 : 1;
      argc = 0;
      bool more = true;
      for (int bi = 0; bi < nBytes && more; ++bi) {
        uint8_t tb = tbs[bi];
        for (int sh = 6; sh >= 0; sh -= 2) {
          uint8_t t = (tb >> sh) & 3u;
          if (t == 3) { more = false; break; }
          args[argc++] = (t == 0) ? fetchU16() : (t == 1) ? fetchU8() : getVar(fetchU8());
        }
      }
      if (!isVar) goto dispatch_2op;

      switch (op) {
        case 0x00:  // call_vs
        case 0x0C:  // call_vs2
          callAddr = (argc > 0) ? args[0] : 0;
          callArgs = (argc > 1) ? &args[1] : nullptr;
          callArgc = (argc > 1) ? static_cast<uint8_t>(argc - 1) : 0;
          callStore = true;
          callStoreVar = fetchU8();
          goto do_call;
        case 0x01:  // storew
          if (argc >= 3) memW16(static_cast<uint16_t>(args[0] + args[1] * 2u), args[2]);
          continue;
        case 0x02:  // storeb
          if (argc >= 3) memW8(static_cast<uint16_t>(args[0] + args[1]), static_cast<uint8_t>(args[2] & 0xFF));
          continue;
        case 0x08:  // push
          if (evalTop < evalCap) evalPtr[evalTop++] = (argc > 0) ? args[0] : 0;
          continue;
        case 0x09: {  // pull
          uint16_t v = (evalTop > stackBase) ? evalPtr[--evalTop] : 0;
          setVarInd(static_cast<uint8_t>(argc > 0 ? args[0] : 0), v);
          continue;
        }
        case 0x18:  // not (v5+)
          storeVal = static_cast<uint16_t>(~(argc > 0 ? args[0] : 0));
          goto do_store;
        case 0x19:  // call_vn
        case 0x1A:  // call_vn2
          callAddr = (argc > 0) ? args[0] : 0;
          callArgs = (argc > 1) ? &args[1] : nullptr;
          callArgc = (argc > 1) ? static_cast<uint8_t>(argc - 1) : 0;
          callStore = false;
          callStoreVar = 0;
          goto do_call;
        case 0x1F: {  // check_arg_count
          uint16_t n = (argc > 0) ? args[0] : 0;
          brCond = (_curFrame && n >= 1 && n <= 7) && ((_curFrame->argMask & (1u << (n - 1))) != 0);
          goto do_branch;
        }
        default: {
          syncOut(opPC);
          bool ok = executeVAR(op, args, argc);
          syncIn();
          if (!ok || _status != ZStepStatus::Running) goto done;
          continue;
        }
      }
    }

  dispatch_2op: {
    const uint16_t a0 = (argc > 0) ? args[0] : 0;
    const uint16_t a1 = (argc > 1) ? args[1] : 0;
    switch (op) {
      case 0x01: {  // je (1..4 args)
        brCond = false;
        for (uint8_t i = 1; i < argc; ++i) {
          if (a0 == args[i]) { brCond = true; break; }
        }
        goto do_branch;
      }
      case 0x02: brCond = static_cast<int16_t>(a0) < static_cast<int16_t>(a1); goto do_branch;
      case 0x03: brCond = static_cast<int16_t>(a0) > static_cast<int16_t>(a1); goto do_branch;
      case 0x04: {  // dec_chk
        int16_t v = static_cast<int16_t>(getVarInd(static_cast<uint8_t>(a0)) - 1);
        setVarInd(static_cast<uint8_t>(a0), static_cast<uint16_t>(v));
        brCond = v < static_cast<int16_t>(a1);
        goto do_branch;
      }
      case 0x05: {  // inc_chk
        int16_t v = static_cast<int16_t>(getVarInd(static_cast<uint8_t>(a0)) + 1);
        setVarInd(static_cast<uint8_t>(a0), static_cast<uint16_t>(v));
        brCond = v > static_cast<int16_t>(a1);
        goto do_branch;
      }
      case 0x06: {  // jin
        uint32_t oa = objAddr(a0);
        uint16_t par = oa ? ((ver <= 3) ? memU8(oa + 4) : memU16(oa + 6)) : 0;
        brCond = (par == a1);
        goto do_branch;
      }
      case 0x07: brCond = ((a0 & a1) == a1); goto do_branch;
      case 0x08: storeVal = static_cast<uint16_t>(a0 | a1); goto do_store;
      case 0x09: storeVal = static_cast<uint16_t>(a0 & a1); goto do_store;
      case 0x0A: {  // test_attr
        uint32_t oa = objAddr(a0);
        brCond = (oa && a1 < maxAttr) && ((memU8(oa + (a1 >> 3)) & (0x80u >> (a1 & 7))) != 0);
        goto do_branch;
      }
      case 0x0D: setVarInd(static_cast<uint8_t>(a0), a1); continue;  // store
      case 0x0F: storeVal = memU16(static_cast<uint16_t>(a0 + a1 * 2u)); goto do_store;  // loadw
      case 0x10: storeVal = memU8(static_cast<uint16_t>(a0 + a1)); goto do_store;        // loadb
      case 0x14: storeVal = static_cast<uint16_t>(static_cast<int16_t>(a0) + static_cast<int16_t>(a1)); goto do_store;
      case 0x15: storeVal = static_cast<uint16_t>(static_cast<int16_t>(a0) - static_cast<int16_t>(a1)); goto do_store;
      case 0x16: storeVal = static_cast<uint16_t>(static_cast<int32_t>(static_cast<int16_t>(a0)) * static_cast<int32_t>(static_cast<int16_t>(a1))); goto do_store;
      case 0x19:
        callAddr = a0; callArgs = &args[1]; callArgc = 1; callStore = true; callStoreVar = fetchU8();
        goto do_call;
      case 0x1A:
        callAddr = a0; callArgs = &args[1]; callArgc = 1; callStore = false; callStoreVar = 0;
        goto do_call;
      default: {
        syncOut(opPC);
        bool ok = execute2OP(op, args, argc);
        syncIn();
        if (!ok || _status != ZStepStatus::Running) goto done;
        continue;
      }
    }
  }

  do_store:
    setVar(fetchU8(), storeVal);
    continue;

  do_branch: {
    uint8_t b1 = fetchU8();
    bool branchOnTrue = (b1 & 0x80u) != 0;
    int16_t offset;
    if (b1 & 0x40u) {
      offset = static_cast<int16_t>(b1 & 0x3Fu);
    } else {
      uint8_t b2 = fetchU8();
      uint16_t u = static_cast<uint16_t>(((b1 & 0x3Fu) << 8) | b2);
      if (u & 0x2000u) u |= 0xC000u;
      offset = static_cast<int16_t>(u);
    }
    if (brCond == branchOnTrue) {
      if (offset == 0) { retVal = 0; goto do_return; }
      if (offset == 1) { retVal = 1; goto do_return; }
      pc = static_cast<uint32_t>(static_cast<int32_t>(pc) + offset - 2);
    }
    continue;
  }

  do_call: {
    if (callAddr == 0) {
      if (callStore) setVar(callStoreVar, 0);
      continue;
    }
    uint32_t addr = (ver <= 3)   ? (static_cast<uint32_t>(callAddr) * 2u)
                    : (ver <= 5) ? (static_cast<uint32_t>(callAddr) * 4u)
                    : (ver == 7) ? (static_cast<uint32_t>(callAddr) * 4u + _routinesOffset)
                                 : (static_cast<uint32_t>(callAddr) * 8u);
    uint8_t numLocals = memU8(addr++);
    if (numLocals > 15) {
      _error = "Routine local count > 15";
      _status = ZStepStatus::Error;
      goto done;
    }
    if (_frames.size() >= 256) {
      _error = "Z-machine call stack overflow";
      _status = ZStepStatus::Error;
      goto done;
    }
    _frames.emplace_back();
    ZFrame& fr = _frames.back();
    _curFrame = &fr;
    locals = fr.locals;
    stackBase = evalTop;
    fr.returnPC = pc;
    fr.flags = static_cast<uint8_t>((callStore ? 0u : 0x10u) | (numLocals & 0x0Fu));
    fr.storeVar = callStore ? callStoreVar : 0;
    uint8_t clamped = (callArgc > 7) ? 7 : callArgc;
    fr.argMask = static_cast<uint8_t>((1u << clamped) - 1u);
    fr.stackBase = evalTop;
    if (ver <= 4) {
      for (uint8_t k = 0; k < numLocals; ++k) {
        uint16_t defVal = memU16(addr);
        addr += 2;
        locals[k] = (k < callArgc) ? callArgs[k] : defVal;
      }
    } else {
      for (uint8_t k = 0; k < numLocals; ++k) {
        locals[k] = (k < callArgc) ? callArgs[k] : 0;
      }
    }
    pc = addr;
    continue;
  }

  do_return: {
    if (_frames.size() <= 1) {
      _status = ZStepStatus::Quit;
      goto done;
    }
    const ZFrame& fr = _frames.back();
    const uint32_t retPC = fr.returnPC;
    const uint32_t sb = fr.stackBase;
    const uint8_t flags = fr.flags;
    const uint8_t sv = fr.storeVar;
    _frames.pop_back();
    _curFrame = &_frames.back();
    locals = _curFrame->locals;
    stackBase = _curFrame->stackBase;
    if (evalTop > sb) evalTop = sb;
    pc = retPC;
    if ((flags & 0x10u) == 0) setVar(sv, retVal);
    continue;
  }
  }

done:
  _pc = pc;
  _evalTop = evalTop;
  return _status;
}

bool ZMachine::execute2OP(uint8_t op, const uint16_t* a, uint8_t argc) {
  const uint16_t a0 = (argc > 0) ? a[0] : 0;
  const uint16_t a1 = (argc > 1) ? a[1] : 0;
  switch (op) {
    case 0x0B: setAttr(a0, a1, true); return true;                                            // set_attr
    case 0x0C: setAttr(a0, a1, false); return true;                                           // clear_attr
    case 0x0E: insertObject(a0, a1); return true;                                             // insert_obj
    case 0x11: writeVar(readU8(_pc++), getProp(a0, a1)); return true;                         // get_prop
    case 0x12: writeVar(readU8(_pc++), static_cast<uint16_t>(findPropAddr(a0, a1))); return true;   // get_prop_addr
    case 0x13: writeVar(readU8(_pc++), getNextProp(a0, a1)); return true;                     // get_next_prop
    case 0x17: {  // div
      if (a1 == 0) { _error = "Division by zero"; _status = ZStepStatus::Error; return false; }
      int32_t q = static_cast<int32_t>(static_cast<int16_t>(a0)) / static_cast<int32_t>(static_cast<int16_t>(a1));
      writeVar(readU8(_pc++), static_cast<uint16_t>(q));
      return true;
    }
    case 0x18: {  // mod
      if (a1 == 0) { _error = "Modulo by zero"; _status = ZStepStatus::Error; return false; }
      int32_t r = static_cast<int32_t>(static_cast<int16_t>(a0)) % static_cast<int32_t>(static_cast<int16_t>(a1));
      writeVar(readU8(_pc++), static_cast<uint16_t>(r));
      return true;
    }
    case 0x1B: return true;  // set_colour (monochrome e-ink no-op)
    case 0x1C: {  // throw (v5+)
      size_t targetDepth = a1;
      if (targetDepth < 1 || targetDepth > _frames.size()) {
        _error = "Invalid throw stack frame";
        _status = ZStepStatus::Error;
        return false;
      }
      while (_frames.size() > targetDepth) {
        uint32_t poppedBase = _frames.back().stackBase;
        _frames.pop_back();
        if (_evalTop > poppedBase) _evalTop = poppedBase;
      }
      _curFrame = &_frames.back();
      doReturn(a0);
      return true;
    }
    default: {
      char buf[48];
      std::snprintf(buf, sizeof(buf), "Unknown 2OP 0x%02X at 0x%X", op, static_cast<unsigned>(_currentOpPC));
      _error = buf;
      _status = ZStepStatus::Error;
      return false;
    }
  }
}

bool ZMachine::execute1OP(uint8_t op, uint16_t a0) {
  switch (op) {
    case 0x04: writeVar(readU8(_pc++), getPropLen(a0)); return true;    // get_prop_len
    case 0x07: {  // print_addr
      std::string s;
      decodeZString(a0, s);
      emitString(s);
      return true;
    }
    case 0x09: removeObject(a0); return true;  // remove_obj
    case 0x0A: emitString(objectShortName(a0)); return true;  // print_obj
    case 0x0D: {  // print_paddr
      std::string s;
      decodeZString(unpackStringAddr(a0), s);
      emitString(s);
      return true;
    }
    default: {
      char buf[48];
      std::snprintf(buf, sizeof(buf), "Unknown 1OP 0x%02X at 0x%X", op, static_cast<unsigned>(_currentOpPC));
      _error = buf;
      _status = ZStepStatus::Error;
      return false;
    }
  }
}

bool ZMachine::execute0OP(uint8_t op) {
  switch (op) {
    case 0x02: {  // print
      std::string s;
      _pc += decodeZString(_pc, s);
      emitString(s);
      return true;
    }
    case 0x03: {  // print_ret
      std::string s;
      _pc += decodeZString(_pc, s);
      emitString(s);
      emitChar(13);
      doReturn(1);
      return true;
    }
    case 0x05: {  // save (v1-4)
      _status = ZStepStatus::NeedSave;
      return false;
    }
    case 0x06: {  // restore (v1-4)
      _status = ZStepStatus::NeedRestore;
      return false;
    }
    case 0x07: restart(); return true;  // restart
    case 0x0A: _status = ZStepStatus::Quit; return false;  // quit
    case 0x0B: emitChar(13); return true;  // new_line
    case 0x0C: return true;  // show_status (host queries getStatusLine())
    case 0x0D: {  // verify
      uint32_t fileLen = rawBE16(_story + 0x1A);
      if (_version <= 3) fileLen *= 2u;
      else if (_version <= 5) fileLen *= 4u;
      else fileLen *= 8u;
      if (fileLen == 0 || fileLen > _storySize) fileLen = static_cast<uint32_t>(_storySize);
      uint16_t sum = 0;
      for (uint32_t i = 0x40; i < fileLen; ++i) sum = static_cast<uint16_t>(sum + _story[i]);
      doBranch(sum == _checksum);
      return true;
    }
    case 0x0F: doBranch(true); return true;  // piracy (always genuine)
    default: {
      char buf[48];
      std::snprintf(buf, sizeof(buf), "Unknown 0OP 0x%02X at 0x%X", op, static_cast<unsigned>(_currentOpPC));
      _error = buf;
      _status = ZStepStatus::Error;
      return false;
    }
  }
}

bool ZMachine::executeVAR(uint8_t op, const uint16_t* a, uint8_t argc) {
  switch (op) {
    case 0x03:  // put_prop
      if (argc >= 3) putProp(a[0], a[1], a[2]);
      return true;
    case 0x04: {  // sread / aread
      _pendingPromptPC = _currentOpPC;
      _pendingTextBuf = (argc > 0) ? a[0] : 0;
      _pendingParseBuf = (argc > 1) ? a[1] : 0;
      _pendingStoreVar = (_version >= 5) ? readU8(_pc++) : 0;
      _status = ZStepStatus::NeedLineInput;
      return false;
    }
    case 0x05:  // print_char
      if (argc >= 1) emitChar(a[0]);
      return true;
    case 0x06: {  // print_num
      char buf[16];
      int n = std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(static_cast<int16_t>(argc > 0 ? a[0] : 0)));
      if (n > 0) emitUtf8(buf, static_cast<size_t>(n));
      return true;
    }
    case 0x07: {  // random
      int16_t r = static_cast<int16_t>(argc > 0 ? a[0] : 0);
      writeVar(readU8(_pc++), nextRandom(r));
      return true;
    }
    case 0x0A: {  // split_window
      uint8_t lines = static_cast<uint8_t>(argc > 0 ? a[0] : 0);
      _upperHeight = lines;
      _upperLines.resize(lines);
      if (_version == 3) {
        for (auto& l : _upperLines) l.clear();
      }
      if (_cursorRow > _upperHeight) { _cursorRow = 1; _cursorCol = 1; }
      return true;
    }
    case 0x0B: {  // set_window
      _activeWindow = static_cast<uint8_t>(argc > 0 ? (a[0] & 1u) : 0);
      if (_activeWindow == 1) { _cursorRow = 1; _cursorCol = 1; }
      return true;
    }
    case 0x0D: {  // erase_window
      int16_t win = static_cast<int16_t>(argc > 0 ? a[0] : 0);
      if (win == -1) {
        _upperHeight = 0;
        _upperLines.clear();
        _activeWindow = 0;
        _clearScreenFlag = true;
      } else if (win == -2) {
        for (auto& l : _upperLines) l.clear();
        _clearScreenFlag = true;
      } else if (win == 0) {
        _clearScreenFlag = true;
      } else if (win == 1) {
        for (auto& l : _upperLines) l.clear();
        _cursorRow = 1;
        _cursorCol = 1;
      }
      return true;
    }
    case 0x0E: {  // erase_line
      if (_activeWindow == 1 && _cursorRow >= 1 && _cursorRow <= _upperLines.size()) {
        std::string& line = _upperLines[_cursorRow - 1];
        if (_cursorCol >= 1 && static_cast<size_t>(_cursorCol - 1) < line.size()) {
          line.resize(static_cast<size_t>(_cursorCol - 1));
        }
      }
      return true;
    }
    case 0x0F: {  // set_cursor
      if (_activeWindow == 1 && argc >= 2) {
        _cursorRow = static_cast<uint8_t>(a[0]);
        _cursorCol = static_cast<uint8_t>(a[1]);
      }
      return true;
    }
    case 0x10: {  // get_cursor
      if (argc >= 1) {
        writeU16(a[0], _cursorRow);
        writeU16(static_cast<uint16_t>(a[0] + 2u), _cursorCol);
      }
      return true;
    }
    case 0x11: {  // set_text_style
      uint8_t st = static_cast<uint8_t>(argc > 0 ? a[0] : 0);
      if (st == 0) _textStyle = ZSTYLE_ROMAN;
      else _textStyle |= st;
      return true;
    }
    case 0x12: return true;  // buffer_mode (host handles word wrapping)
    case 0x13: {  // output_stream
      int16_t num = static_cast<int16_t>(argc > 0 ? a[0] : 0);
      if (num == 1) _streamScreen = true;
      else if (num == -1) _streamScreen = false;
      else if (num == 2) writeU16(0x10, readU16(0x10) | 1u);
      else if (num == -2) writeU16(0x10, readU16(0x10) & static_cast<uint16_t>(~1u));
      else if (num == 3 && argc >= 2) {
        if (_stream3.size() < 16) {
          _stream3.push_back(Stream3Frame{a[1], 2});
        }
      } else if (num == -3) {
        if (!_stream3.empty()) {
          Stream3Frame f = _stream3.back();
          _stream3.pop_back();
          writeU16(f.tableAddr, static_cast<uint16_t>(f.writeOffset - 2));
        }
      }
      return true;
    }
    case 0x14: return true;  // input_stream (keyboard only)
    case 0x15: return true;  // sound_effect (silent on e-ink)
    case 0x16: {  // read_char
      _pendingPromptPC = _currentOpPC;
      _pendingStoreVar = readU8(_pc++);
      _status = ZStepStatus::NeedCharInput;
      return false;
    }
    case 0x17: {  // scan_table
      uint16_t x = (argc > 0) ? a[0] : 0;
      uint16_t table = (argc > 1) ? a[1] : 0;
      uint16_t len = (argc > 2) ? a[2] : 0;
      uint8_t form = static_cast<uint8_t>((argc > 3) ? a[3] : 0x82u);
      bool isWord = (form & 0x80u) != 0;
      uint8_t stride = form & 0x7Fu;
      uint16_t found = 0;
      for (uint16_t i = 0; i < len; ++i) {
        uint16_t addr = static_cast<uint16_t>(table + i * stride);
        uint16_t val = isWord ? readU16(addr) : readU8(addr);
        if (val == x) { found = addr; break; }
      }
      writeVar(readU8(_pc++), found);
      doBranch(found != 0);
      return true;
    }
    case 0x1B:  // tokenise (v5+)
      if (argc >= 2) {
        tokenise(a[0], a[1], (argc > 2) ? a[2] : 0, (argc > 3) ? (a[3] != 0) : false);
      }
      return true;
    case 0x1C: {  // encode_text (v5+)
      if (argc >= 4) {
        char buf[64];
        size_t n = std::min<size_t>(a[1], sizeof(buf));
        for (size_t i = 0; i < n; ++i) buf[i] = static_cast<char>(readU8(static_cast<uint32_t>(a[0]) + a[2] + i));
        uint8_t enc[6];
        encodeDictionaryWord(buf, n, enc);
        for (int i = 0; i < 6; ++i) writeU8(static_cast<uint32_t>(a[3]) + i, enc[i]);
      }
      return true;
    }
    case 0x1D: {  // copy_table (v5+)
      if (argc >= 3) {
        uint16_t first = a[0];
        uint16_t second = a[1];
        int16_t sz = static_cast<int16_t>(a[2]);
        if (second == 0) {
          uint16_t n = static_cast<uint16_t>(sz < 0 ? -sz : sz);
          for (uint16_t i = 0; i < n; ++i) writeU8(static_cast<uint32_t>(first) + i, 0);
        } else if (sz < 0) {
          uint16_t n = static_cast<uint16_t>(-sz);
          for (uint16_t i = 0; i < n; ++i) writeU8(static_cast<uint32_t>(second) + i, readU8(static_cast<uint32_t>(first) + i));
        } else {
          uint16_t n = static_cast<uint16_t>(sz);
          if (second > first && second < first + n) {
            for (uint16_t i = n; i > 0; --i) writeU8(static_cast<uint32_t>(second) + i - 1, readU8(static_cast<uint32_t>(first) + i - 1));
          } else {
            for (uint16_t i = 0; i < n; ++i) writeU8(static_cast<uint32_t>(second) + i, readU8(static_cast<uint32_t>(first) + i));
          }
        }
      }
      return true;
    }
    case 0x1E: {  // print_table (v5+)
      if (argc >= 2) {
        uint32_t addr = a[0];
        uint16_t width = a[1];
        uint16_t height = (argc > 2) ? a[2] : 1;
        uint16_t skip = (argc > 3) ? a[3] : 0;
        uint8_t startCol = _cursorCol;
        for (uint16_t r = 0; r < height; ++r) {
          if (r > 0) {
            if (_activeWindow == 1) {
              ++_cursorRow;
              _cursorCol = startCol;
            } else {
              emitChar(13);
            }
          }
          for (uint16_t c = 0; c < width; ++c) emitChar(readU8(addr++));
          addr += skip;
        }
      }
      return true;
    }
    default: {
      char buf[48];
      std::snprintf(buf, sizeof(buf), "Unknown VAR 0x%02X at 0x%X", op, static_cast<unsigned>(_currentOpPC));
      _error = buf;
      _status = ZStepStatus::Error;
      return false;
    }
  }
}

bool ZMachine::executeEXT(uint8_t op, const uint16_t* a, uint8_t argc) {
  switch (op) {
    case 0x00: {  // save (v5+)
      if (argc >= 2) {
        // Partial table save not supported on bare sandbox; report 0 (failed).
        writeVar(readU8(_pc++), 0);
        return true;
      }
      _status = ZStepStatus::NeedSave;
      return false;
    }
    case 0x01: {  // restore (v5+)
      if (argc >= 2) {
        writeVar(readU8(_pc++), 0);
        return true;
      }
      _status = ZStepStatus::NeedRestore;
      return false;
    }
    case 0x02: {  // log_shift
      uint16_t num = (argc > 0) ? a[0] : 0;
      int16_t places = static_cast<int16_t>(argc > 1 ? a[1] : 0);
      uint16_t res = 0;
      if (places >= 0) res = (places >= 16) ? 0 : static_cast<uint16_t>(num << places);
      else res = (-places >= 16) ? 0 : static_cast<uint16_t>(num >> (-places));
      writeVar(readU8(_pc++), res);
      return true;
    }
    case 0x03: {  // art_shift
      int16_t num = static_cast<int16_t>(argc > 0 ? a[0] : 0);
      int16_t places = static_cast<int16_t>(argc > 1 ? a[1] : 0);
      int16_t res = 0;
      if (places >= 0) res = (places >= 16) ? 0 : static_cast<int16_t>(static_cast<uint16_t>(num) << places);
      else res = (-places >= 16) ? (num < 0 ? -1 : 0) : static_cast<int16_t>(num >> (-places));
      writeVar(readU8(_pc++), static_cast<uint16_t>(res));
      return true;
    }
    case 0x04: {  // set_font (1=normal, 4=fixed; return previous=1 or 0 unsupported)
      uint16_t f = (argc > 0) ? a[0] : 0;
      writeVar(readU8(_pc++), (f == 0 || f == 1 || f == 4) ? 1 : 0);
      return true;
    }
    case 0x09: {  // save_undo
      uint32_t storeVarPC = _pc;
      uint8_t sv = readU8(_pc++);
      if (_nativeUndoStack.size() >= 8) _nativeUndoStack.erase(_nativeUndoStack.begin());
      _nativeUndoStack.push_back(UndoEntry{captureState(storeVarPC), false});
      writeVar(sv, 1);
      return true;
    }
    case 0x0A: {  // restore_undo
      uint8_t sv = readU8(_pc++);
      if (_nativeUndoStack.empty()) {
        writeVar(sv, 0);
        return true;
      }
      UndoEntry e = std::move(_nativeUndoStack.back());
      _nativeUndoStack.pop_back();
      restoreState(e.state);
      uint8_t restoredSv = readU8(_pc++);
      writeVar(restoredSv, 2);
      return true;
    }
    case 0x0B: {  // print_unicode
      if (argc >= 1) {
        std::string u;
        appendCodepointUtf8(a[0], u);
        emitString(u);
      }
      return true;
    }
    case 0x0C: {  // check_unicode
      writeVar(readU8(_pc++), 0x03u);  // can print + input
      return true;
    }
    case 0x0D: return true;  // set_true_colour (monochrome e-ink no-op)
    default: {
      char buf[48];
      std::snprintf(buf, sizeof(buf), "Unknown EXT 0x%02X at 0x%X", op, static_cast<unsigned>(_currentOpPC));
      _error = buf;
      _status = ZStepStatus::Error;
      return false;
    }
  }
}

}  // namespace eenk
