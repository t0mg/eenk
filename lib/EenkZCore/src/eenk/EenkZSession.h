#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "EenkZBlorb.h"
#include "EenkZLexicon.h"
#include "EenkZMachine.h"

namespace eenk {

enum class ZParagraphStyle : uint8_t {
  Regular = 0,
  Bold = 1,
  Italic = 2,
  BoldItalic = 3,
};

struct ZParagraph {
  uint32_t id = 0;
  std::string text;
  ZParagraphStyle style = ZParagraphStyle::Regular;
  bool isCommandEcho = false;
  bool isOld = false;
};

// Optional host callbacks invoked during ZSession::advance() / submitCommand() / submitChar().
// Plain function pointers avoid std::function codegen bloat on RV32IM / ESP32.
struct ZSessionCallbacks {
  void* user = nullptr;
  // Called at most once per turn if execution exceeds the initial quiet Z-op slice.
  void (*onBusy)(void* user) = nullptr;
  // Called when the Z-machine executes a SAVE opcode; return true on success.
  bool (*onSave)(void* user) = nullptr;
  // Called when the Z-machine executes a RESTORE opcode; return true on success.
  bool (*onRestore)(void* user) = nullptr;
};

// Freestanding interactive Z-machine session controller shared across eenk-dessen
// (CrossPoint plugin) and standalone eenk firmware. Owns the Z-machine VM,
// game-agnostic lexicon, transcript buffer, command buffer, and grammar-aware
// Smart Strip logic — zero display/input/filesystem dependencies.
class ZSession {
 public:
  static constexpr size_t kMaxParagraphs = 64;

  // Load a raw Z-code or Blorb (.zblorb/.zlb) story buffer. If Blorb, compacts
  // the buffer in-place to just the ZCOD payload so embedded cover art does not
  // occupy runtime heap.
  bool loadFromBuffer(std::vector<uint8_t> bytes, const std::string& fallbackTitle,
                      uint32_t seed, uint8_t screenCols = 50, uint8_t screenRows = 20,
                      size_t maxAutoUndo = 8);
  void unload();

  // Step the VM until waiting for input, quit, or error.
  void advance(const ZSessionCallbacks* cb = nullptr);

  // Submit a player command line (handles universal "undo"/"annuler" meta-command on v1-v4).
  // Returns true if game state changed (caller should persist Quetzal save).
  bool submitCommand(const std::string& rawCmd, const char* undidNote,
                     const ZSessionCallbacks* cb = nullptr);

  // Submit a single ZSCII keypress while in NeedCharInput mode.
  // Returns true if game state changed.
  bool submitChar(uint8_t zscii, const ZSessionCallbacks* cb = nullptr);

  // Perform an auto-undo step (used by Story Menu -> Undo). Returns true on success.
  bool performUndo(const char* undidNote);

  // Reset VM + lexicon + transcript and advance to opening turn.
  void restart(const ZSessionCallbacks* cb = nullptr);

  // Quetzal save/restore wrappers.
  bool exportSave(std::vector<uint8_t>& outQuetzal) const;
  bool importSave(const uint8_t* data, size_t size);

  // Append a styled informational note (e.g. "Resumed from saved game." or "Undid last turn.").
  void appendNote(const std::string& text, ZParagraphStyle style = ZParagraphStyle::Italic);

  // Command buffer & grammar-aware Smart Strip controller.
  void appendToken(const std::string& token);
  void backspaceToken();
  void replaceLastToken(const std::string& replacement);
  void clearCommand() { _cmdBuf.clear(); }

  std::string currentLastToken(bool& endsWithSpace) const;
  bool commandEndsWithVerb() const;
  bool commandHasVerbAndNoun() const;
  bool isSmartStripReplaceMode() const;
  std::vector<std::string> buildSmartStripChips(size_t maxSlots = 4) const;

  // Derived location title (status bar -> upper window line 0 -> story title).
  std::string currentLocation() const;

  // Accessors
  ZMachine& vm() { return _vm; }
  const ZMachine& vm() const { return _vm; }
  ZLexicon& lexicon() { return _lex; }
  const ZLexicon& lexicon() const { return _lex; }
  const std::string& storyTitle() const { return _storyTitle; }
  const std::string& commandBuffer() const { return _cmdBuf; }
  const std::vector<ZParagraph>& paragraphs() const { return _paragraphs; }

 private:
  void ingestOutput(const std::vector<ZOutputChunk>& chunks, bool markPrevOld);

  std::vector<uint8_t> _storyBytes;
  ZMachine _vm;
  ZLexicon _lex;
  std::string _storyTitle;
  std::string _cmdBuf;
  std::vector<ZParagraph> _paragraphs;
  uint32_t _nextParaId = 1;
};

}  // namespace eenk
