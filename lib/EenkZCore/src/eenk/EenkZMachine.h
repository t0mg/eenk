#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "EenkZBlorb.h"
#include "EenkZQuetzal.h"

namespace eenk {

enum class ZStepStatus : uint8_t {
  Running,        // Step budget reached; call step() again
  NeedLineInput,  // Blocked on sread / aread; call submitLine()
  NeedCharInput,  // Blocked on read_char; call submitChar()
  NeedSave,       // Story invoked @save; host may call exportQuetzal() then completeSave(ok)
  NeedRestore,    // Story invoked @restore; host may call importQuetzal() then completeRestore(ok)
  Quit,           // Story executed @quit
  Error           // Fatal VM error (see errorMessage())
};

enum ZTextStyleFlags : uint8_t {
  ZSTYLE_ROMAN   = 0,
  ZSTYLE_REVERSE = 1,
  ZSTYLE_BOLD    = 2,
  ZSTYLE_ITALIC  = 4,
  ZSTYLE_FIXED   = 8
};

struct ZOutputChunk {
  std::string text;
  uint8_t style = ZSTYLE_ROMAN;
};

struct ZStatusLine {
  bool valid = false;
  bool isTimeGame = false;
  std::string location;
  int16_t scoreOrHours = 0;
  int16_t movesOrMins = 0;
};

// Freestanding Z-machine (v1-v5, v7-v8) interpreter with step/yield execution.
// Caller owns the immutable story buffer (or copies it via loadFromBuffer).
// Pure integer C++17: no exceptions, no RTTI, no floats, no platform I/O.
class ZMachine {
 public:
  ZMachine();
  ~ZMachine();

  ZMachine(const ZMachine&) = delete;
  ZMachine& operator=(const ZMachine&) = delete;

  // Load a raw Z-code (.z1-.z5, .z7-.z8) or Blorb (.zblorb) buffer.
  // Stores a non-owning pointer to `data` (caller must keep `data` alive until unload()).
  bool load(const uint8_t* data, size_t size, uint32_t rngSeed = 0x1337BEEFu);
  void unload();
  bool isLoaded() const { return _story != nullptr && _storySize >= 64; }

  // Reset the VM to the initial state (preserves Flags 2 bits 0-1 as required by spec).
  void restart();

  // Configure screen dimensions reported in the Z-machine header (chars).
  void setScreenSize(uint8_t cols, uint8_t rows);

  // Execute up to `maxSteps` Z-machine instructions until input, save/restore, quit, or error.
  ZStepStatus step(uint32_t maxSteps = 200000);

  // Provide input after NeedLineInput or NeedCharInput.
  bool submitLine(const std::string& line);
  bool submitChar(uint8_t zscii);

  // Complete @save / @restore requests from the story.
  void completeSave(bool ok);
  void completeRestore(bool ok);

  // Quetzal 1.4 snapshot export/import (works both at @save and at NeedLineInput prompt!).
  bool exportQuetzal(std::vector<uint8_t>& outBytes) const;
  bool importQuetzal(const uint8_t* data, size_t size);

  // Auto-undo ring buffer (works for ALL versions including v1-v3 like Zork!).
  void setMaxAutoUndo(size_t maxSlots) { _maxAutoUndo = maxSlots; }
  bool canAutoUndo() const { return !_autoUndoStack.empty(); }
  bool performAutoUndo();

  // Drain accumulated lower-window output chunks since the last drain.
  std::vector<ZOutputChunk> takeOutput();
  bool takeClearScreenFlag();

  // Current status bar (v1-v3) and upper window text grid (v4-v8).
  ZStatusLine getStatusLine() const;
  const std::vector<std::string>& upperWindowLines() const { return _upperLines; }
  uint8_t upperWindowHeight() const { return _upperHeight; }

  // Story & header inspection (used by EenkZLexicon and UI).
  uint8_t version() const { return _version; }
  uint16_t release() const { return _release; }
  const ZBlorbInfo& blorbInfo() const { return _blorb; }
  const uint8_t* storyData() const { return _story; }
  size_t storySize() const { return _storySize; }
  size_t dynamicSize() const { return _dynamicSize; }
  const std::string& errorMessage() const { return _error; }
  ZStepStatus status() const { return _status; }

  // Memory read helpers (safe across dynamic + static/high memory; inlined in hot VM paths).
  inline uint8_t readU8(uint32_t addr) const {
    if (addr < _dynSize32) return _dynPtr[addr];
    if (addr < _storySize32) return _story[addr];
    return 0;
  }
  inline uint16_t readU16(uint32_t addr) const {
    if (addr + 1u < _dynSize32) {
      return static_cast<uint16_t>((static_cast<uint16_t>(_dynPtr[addr]) << 8) | _dynPtr[addr + 1u]);
    }
    if (addr >= _dynSize32 && addr + 1u < _storySize32) {
      return static_cast<uint16_t>((static_cast<uint16_t>(_story[addr]) << 8) | _story[addr + 1u]);
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(readU8(addr)) << 8) | readU8(addr + 1u));
  }
  inline int16_t readS16(uint32_t addr) const {
    return static_cast<int16_t>(readU16(addr));
  }

  // Decode a Z-encoded string at byte address `addr` (stops at end bit).
  // Returns number of bytes consumed.
  uint32_t decodeZString(uint32_t addr, std::string& out, int abbrDepth = 0) const;

  // Encode a ZSCII word into Z-machine dictionary format (4B v1-3, 6B v4-8).
  void encodeDictionaryWord(const char* word, size_t len, uint8_t out[6]) const;

  // Look up a UTF-8 word in the story's primary dictionary (returns byte addr or 0).
  // Converts UTF-8 -> lowercase ZSCII first; if unmatched and accented, also probes
  // the ASCII accent-folded stem (InformFR/InformATE/Inform-DE dictionary compatibility).
  uint16_t lookupDictionaryWord(const char* word, size_t len, uint16_t dictAddr = 0) const;

  // Decode all entries in the story's primary dictionary (for autocomplete / lexicon).
  void extractDictionaryWords(std::vector<std::string>& outWords) const;

  // Inspect object names currently inside the player / current room?
  // NOTE: Never used for game-specific hacks; exposed only for debugging if needed.
  std::string objectShortName(uint16_t obj) const;

 private:
  struct Stream3Frame {
    uint16_t tableAddr = 0;
    uint16_t writeOffset = 2;
  };

  struct UndoEntry {
    ZSnapshotState state;
    bool wasAutoPrompt = false;
  };

  void initHeader();
  void buildAlphabetLookup();

  inline void writeU8(uint32_t addr, uint8_t val) {
    if (addr < _dynSize32) _dynPtr[addr] = val;
  }
  inline void writeU16(uint32_t addr, uint16_t val) {
    if (addr + 1u < _dynSize32) {
      _dynPtr[addr] = static_cast<uint8_t>(val >> 8);
      _dynPtr[addr + 1u] = static_cast<uint8_t>(val & 0xFF);
    } else {
      writeU8(addr, static_cast<uint8_t>(val >> 8));
      writeU8(addr + 1u, static_cast<uint8_t>(val & 0xFF));
    }
  }

  inline uint32_t unpackRoutineAddr(uint16_t packed) const {
    if (_version <= 3) return static_cast<uint32_t>(packed) * 2u;
    if (_version <= 5) return static_cast<uint32_t>(packed) * 4u;
    if (_version == 7) return static_cast<uint32_t>(packed) * 4u + _routinesOffset;
    return static_cast<uint32_t>(packed) * 8u;
  }
  inline uint32_t unpackStringAddr(uint16_t packed) const {
    if (_version <= 3) return static_cast<uint32_t>(packed) * 2u;
    if (_version <= 5) return static_cast<uint32_t>(packed) * 4u;
    if (_version == 7) return static_cast<uint32_t>(packed) * 4u + _stringsOffset;
    return static_cast<uint32_t>(packed) * 8u;
  }

  inline void pushEval(uint16_t val) {
    if (_evalTop < _evalBuf.size()) _evalPtr[_evalTop++] = val;
  }
  inline uint16_t popEval() {
    if (!_curFrame || _evalTop <= _curFrame->stackBase) return 0;
    return _evalPtr[--_evalTop];
  }
  inline uint16_t peekEval() const {
    if (!_curFrame || _evalTop <= _curFrame->stackBase) return 0;
    return _evalPtr[_evalTop - 1u];
  }

  inline uint16_t readVar(uint8_t var) {
    if (var == 0) return popEval();
    if (var <= 15) return _curFrame ? _curFrame->locals[var - 1] : 0;
    return readU16(static_cast<uint32_t>(_globalsAddr) + static_cast<uint32_t>(var - 16) * 2u);
  }
  inline void writeVar(uint8_t var, uint16_t val) {
    if (var == 0) {
      pushEval(val);
      return;
    }
    if (var <= 15) {
      if (_curFrame) _curFrame->locals[var - 1] = val;
      return;
    }
    writeU16(static_cast<uint32_t>(_globalsAddr) + static_cast<uint32_t>(var - 16) * 2u, val);
  }
  inline uint16_t readVarIndirect(uint8_t var) {
    if (var == 0) return peekEval();
    return readVar(var);
  }
  inline void writeVarIndirect(uint8_t var, uint16_t val) {
    if (var == 0) {
      if (_curFrame && _evalTop > _curFrame->stackBase) {
        _evalPtr[_evalTop - 1u] = val;
      } else {
        pushEval(val);
      }
      return;
    }
    writeVar(var, val);
  }

  void doBranch(bool condition);
  void doReturn(uint16_t value);

  // Object tree & properties
  uint32_t objectEntryAddr(uint16_t obj) const;
  uint16_t getParent(uint16_t obj) const;
  uint16_t getSibling(uint16_t obj) const;
  uint16_t getChild(uint16_t obj) const;
  void setParent(uint16_t obj, uint16_t val);
  void setSibling(uint16_t obj, uint16_t val);
  void setChild(uint16_t obj, uint16_t val);
  void removeObject(uint16_t obj);
  void insertObject(uint16_t obj, uint16_t dest);
  bool testAttr(uint16_t obj, uint16_t attr) const;
  void setAttr(uint16_t obj, uint16_t attr, bool on);
  uint32_t findPropAddr(uint16_t obj, uint16_t prop, uint16_t* outLen = nullptr) const;
  uint16_t getProp(uint16_t obj, uint16_t prop) const;
  void putProp(uint16_t obj, uint16_t prop, uint16_t val);
  uint16_t getNextProp(uint16_t obj, uint16_t prop) const;
  uint16_t getPropLen(uint16_t propDataAddr) const;

  // Text & output
  void emitChar(uint16_t zscii);
  void emitUtf8(const char* s, size_t len);
  void emitString(const std::string& s);
  void appendLowerUtf8(const char* s, size_t len);
  void appendUpperUtf8(const char* utf8, size_t len);
  void zsciiToUtf8(uint16_t zscii, std::string& out) const;
  uint8_t unicodeToZscii(uint32_t cp) const;
  void utf8ToZsciiLower(const char* utf8, size_t len, std::vector<uint8_t>& out) const;
  uint16_t lookupDictionaryWordZscii(const uint8_t* word, size_t len, uint16_t dictAddr) const;
  uint8_t alphabetChar(uint8_t alpha, uint8_t idx) const;
  void tokenise(uint16_t textBuf, uint16_t parseBuf, uint16_t dictAddr, bool skipUnknown);

  // RNG
  uint16_t nextRandom(int16_t range);

  // Snapshot helpers
  ZSnapshotState captureState(uint32_t pcOverride) const;
  bool restoreState(const ZSnapshotState& st);
  void pushAutoUndo(uint32_t promptOpcodePC);

  // Cold fallback opcode handlers (hot opcodes execute inline in step()).
  bool execute2OP(uint8_t op, const uint16_t* args, uint8_t argc);
  bool execute1OP(uint8_t op, uint16_t arg);
  bool execute0OP(uint8_t op);
  bool executeVAR(uint8_t op, const uint16_t* args, uint8_t argc);
  bool executeEXT(uint8_t op, const uint16_t* args, uint8_t argc);

  const uint8_t* _story = nullptr;
  size_t _storySize = 0;
  uint32_t _storySize32 = 0;
  ZBlorbInfo _blorb{};

  uint8_t _version = 0;
  uint16_t _release = 0;
  uint8_t _serial[6] = {};
  uint16_t _checksum = 0;
  size_t _dynamicSize = 0;
  uint32_t _dynSize32 = 0;
  uint8_t* _dynPtr = nullptr;
  uint16_t _dictAddr = 0;
  uint16_t _objTableAddr = 0;
  uint16_t _globalsAddr = 0;
  uint16_t _abbrevAddr = 0;
  uint32_t _routinesOffset = 0;
  uint32_t _stringsOffset = 0;
  uint16_t _alphabetAddr = 0;
  uint16_t _unicodeTableAddr = 0;
  uint8_t _zsciiToAlphaZ[256] = {};

  uint8_t _screenCols = 52;
  uint8_t _screenRows = 24;

  std::vector<uint8_t> _dynMem;
  std::vector<ZFrame> _frames;
  ZFrame* _curFrame = nullptr;
  std::vector<uint16_t> _evalBuf;
  uint16_t* _evalPtr = nullptr;
  uint32_t _evalTop = 0;
  uint32_t _pc = 0;
  uint32_t _currentOpPC = 0;

  // Streams & windows
  bool _streamScreen = true;
  std::vector<Stream3Frame> _stream3;
  uint8_t _activeWindow = 0;  // 0 = lower, 1 = upper
  uint8_t _textStyle = ZSTYLE_ROMAN;
  uint8_t _upperHeight = 0;
  uint8_t _cursorRow = 1;  // 1-based
  uint8_t _cursorCol = 1;  // 1-based
  std::vector<std::string> _upperLines;
  std::vector<ZOutputChunk> _output;
  bool _clearScreenFlag = false;

  // Pending yield state
  ZStepStatus _status = ZStepStatus::Quit;
  std::string _error;
  uint32_t _pendingPromptPC = 0;
  uint16_t _pendingTextBuf = 0;
  uint16_t _pendingParseBuf = 0;
  uint8_t _pendingStoreVar = 0;
  bool _pendingSaveBranch = false;

  // RNG state
  uint32_t _rngSeed = 0x1337BEEFu;
  uint32_t _rngState = 0x1337BEEFu;
  bool _rngPredictable = false;
  uint16_t _rngPredictLimit = 0;
  uint16_t _rngPredictCounter = 0;

  // Undo buffers (native @save_undo + automatic pre-prompt undo)
  std::vector<UndoEntry> _nativeUndoStack;
  std::vector<UndoEntry> _autoUndoStack;
  size_t _maxAutoUndo = 8;
};

}  // namespace eenk
