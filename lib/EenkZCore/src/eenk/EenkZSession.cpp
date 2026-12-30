#include "EenkZSession.h"

#include <cctype>
#include <cstring>

namespace eenk {
namespace {

std::string trimWs(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

}  // namespace

bool ZSession::loadFromBuffer(std::vector<uint8_t> bytes, const std::string& fallbackTitle,
                              uint32_t seed, uint8_t screenCols, uint8_t screenRows,
                              size_t maxAutoUndo) {
  unload();
  if (bytes.size() < 64) return false;

  _storyBytes = std::move(bytes);

  // If Blorb, extract title metadata and compact _storyBytes down to just ZCOD
  // so embedded cover art never sits in runtime heap.
  std::string blorbTitle;
  ZBlorbInfo bi{};
  if (parseZStoryContainer(_storyBytes.data(), _storyBytes.size(), bi) && bi.isBlorb &&
      bi.zcodeSize > 0 && bi.zcodeOffset + bi.zcodeSize <= _storyBytes.size()) {
    blorbTitle = std::move(bi.title);
    if (bi.zcodeOffset > 0) {
      std::memmove(_storyBytes.data(), _storyBytes.data() + bi.zcodeOffset, bi.zcodeSize);
    }
    _storyBytes.resize(bi.zcodeSize);
    _storyBytes.shrink_to_fit();
  }

  if (seed == 0) seed = 0x1337BEEFu;
  if (!_vm.load(_storyBytes.data(), _storyBytes.size(), seed)) {
    unload();
    return false;
  }
  _vm.setScreenSize(screenCols, screenRows);
  _vm.setMaxAutoUndo(maxAutoUndo);
  _lex.init(_vm);

  if (!blorbTitle.empty()) {
    _storyTitle = std::move(blorbTitle);
  } else if (!_vm.blorbInfo().title.empty()) {
    _storyTitle = _vm.blorbInfo().title;
  } else {
    _storyTitle = fallbackTitle.empty() ? std::string("Story") : fallbackTitle;
  }
  return true;
}

void ZSession::unload() {
  _vm.unload();
  _lex.clear();
  _storyBytes.clear();
  _storyBytes.shrink_to_fit();
  _storyTitle.clear();
  _cmdBuf.clear();
  _paragraphs.clear();
}

void ZSession::ingestOutput(const std::vector<ZOutputChunk>& chunks, bool markPrevOld) {
  if (markPrevOld) {
    for (auto& p : _paragraphs) p.isOld = true;
  }

  std::string fullProse;
  for (const auto& c : chunks) fullProse += c.text;
  if (fullProse.empty()) return;

  // Strip trailing Z-machine prompt marker (e.g. "\n>", "> ") since our input bar shows ">".
  while (!fullProse.empty() && static_cast<unsigned char>(fullProse.back()) <= 0x20) {
    fullProse.pop_back();
  }
  while (!fullProse.empty() && fullProse.back() == '>') {
    fullProse.pop_back();
    while (!fullProse.empty() && static_cast<unsigned char>(fullProse.back()) <= 0x20) {
      fullProse.pop_back();
    }
  }
  if (fullProse.empty()) return;

  // Sync location before observing prose so Room Memory indexes this room accurately.
  auto sl = _vm.getStatusLine();
  if (sl.valid && !sl.location.empty()) {
    _lex.observeLocation(sl.location);
  } else if (!_vm.upperWindowLines().empty()) {
    std::string u0 = trimWs(_vm.upperWindowLines()[0]);
    if (!u0.empty()) _lex.observeLocation(u0);
  }
  _lex.observeProse(_vm, fullProse);

  size_t pos = 0;
  bool lastWasBlank = false;
  while (pos <= fullProse.size()) {
    size_t nl = fullProse.find('\n', pos);
    std::string line = (nl == std::string::npos)
                           ? fullProse.substr(pos)
                           : fullProse.substr(pos, nl - pos);
    while (!line.empty() && line.back() == '\r') line.pop_back();

    std::string trimmed = trimWs(line);
    if (trimmed.empty()) {
      if (!_paragraphs.empty() && !lastWasBlank) {
        ZParagraph blank{};
        blank.id = _nextParaId++;
        blank.isOld = false;
        _paragraphs.push_back(std::move(blank));
        lastWasBlank = true;
      }
    } else if (trimmed != ">") {
      ZParagraph pe{};
      pe.id = _nextParaId++;
      pe.text = std::move(trimmed);
      pe.style = ZParagraphStyle::Regular;
      pe.isOld = false;
      _paragraphs.push_back(std::move(pe));
      lastWasBlank = false;
    }

    if (nl == std::string::npos) break;
    pos = nl + 1;
  }

  if (_paragraphs.size() > kMaxParagraphs) {
    _paragraphs.erase(
        _paragraphs.begin(),
        _paragraphs.begin() + static_cast<ptrdiff_t>(_paragraphs.size() - kMaxParagraphs));
  }
}

void ZSession::advance(const ZSessionCallbacks* cb) {
  static constexpr uint32_t kInitialQuietSteps = 12000;
  static constexpr uint32_t kFollowupSliceSteps = 200000;

  const bool hasBusy = (cb && cb->onBusy != nullptr);
  bool busyShown = false;
  for (int guard = 0; guard < 17; ++guard) {
    const uint32_t budget = (hasBusy && !busyShown) ? kInitialQuietSteps : kFollowupSliceSteps;
    auto st = _vm.step(budget);
    if (_vm.takeClearScreenFlag()) {
      _paragraphs.clear();
    }
    auto chunks = _vm.takeOutput();
    if (!chunks.empty()) {
      ingestOutput(chunks, /*markPrevOld=*/false);
    }
    if (st == ZStepStatus::NeedSave) {
      bool ok = (cb && cb->onSave) ? cb->onSave(cb->user) : false;
      _vm.completeSave(ok);
      continue;
    }
    if (st == ZStepStatus::NeedRestore) {
      bool ok = (cb && cb->onRestore) ? cb->onRestore(cb->user) : false;
      _vm.completeRestore(ok);
      continue;
    }
    if (st != ZStepStatus::Running) break;
    if (hasBusy && !busyShown) {
      cb->onBusy(cb->user);
      busyShown = true;
    }
  }
}

bool ZSession::submitCommand(const std::string& rawCmd, const char* undidNote,
                             const ZSessionCallbacks* cb) {
  std::string cmd = trimWs(rawCmd);
  if (cmd.empty()) return false;

  if (_lex.isUndoCommand(cmd) && _vm.version() <= 4) {
    if (performUndo(undidNote)) {
      _cmdBuf.clear();
      return true;
    }
  }

  for (auto& p : _paragraphs) p.isOld = true;

  ZParagraph echo{};
  echo.id = _nextParaId++;
  echo.text = "> " + cmd;
  echo.style = ZParagraphStyle::Bold;
  echo.isCommandEcho = true;
  echo.isOld = false;
  _paragraphs.push_back(std::move(echo));

  _lex.recordCommand(_vm, cmd);
  _cmdBuf.clear();

  if (_vm.submitLine(cmd)) {
    advance(cb);
    return true;
  }
  return false;
}

bool ZSession::submitChar(uint8_t zscii, const ZSessionCallbacks* cb) {
  if (_vm.submitChar(zscii)) {
    for (auto& p : _paragraphs) p.isOld = true;
    advance(cb);
    return true;
  }
  return false;
}

bool ZSession::performUndo(const char* undidNote) {
  if (!_vm.performAutoUndo()) return false;
  for (auto& p : _paragraphs) p.isOld = true;
  if (undidNote && undidNote[0]) {
    appendNote(undidNote, ZParagraphStyle::Italic);
  }
  return true;
}

void ZSession::restart(const ZSessionCallbacks* cb) {
  _paragraphs.clear();
  _cmdBuf.clear();
  _vm.restart();
  _lex.init(_vm);
  advance(cb);
}

bool ZSession::exportSave(std::vector<uint8_t>& outQuetzal) const {
  return _vm.isLoaded() && _vm.exportQuetzal(outQuetzal) && !outQuetzal.empty();
}

bool ZSession::importSave(const uint8_t* data, size_t size) {
  return _vm.isLoaded() && data && size > 0 && _vm.importQuetzal(data, size);
}

void ZSession::appendNote(const std::string& text, ZParagraphStyle style) {
  if (text.empty()) return;
  ZParagraph note{};
  note.id = _nextParaId++;
  note.text = text;
  note.style = style;
  note.isOld = false;
  _paragraphs.push_back(std::move(note));
}

void ZSession::appendToken(const std::string& token) {
  if (token.empty()) return;
  if (!_cmdBuf.empty() && _cmdBuf.back() != ' ') _cmdBuf.push_back(' ');
  _cmdBuf += token;
}

void ZSession::backspaceToken() {
  if (_cmdBuf.empty()) return;
  while (!_cmdBuf.empty() && _cmdBuf.back() == ' ') _cmdBuf.pop_back();
  size_t sp = _cmdBuf.find_last_of(' ');
  if (sp == std::string::npos) {
    _cmdBuf.clear();
  } else {
    _cmdBuf.resize(sp);
  }
}

void ZSession::replaceLastToken(const std::string& replacement) {
  bool endsWithSpace = false;
  (void)currentLastToken(endsWithSpace);
  if (_cmdBuf.empty() || endsWithSpace) {
    appendToken(replacement);
    return;
  }
  size_t sp = _cmdBuf.find_last_of(' ');
  if (sp == std::string::npos) {
    _cmdBuf = replacement;
  } else {
    _cmdBuf.resize(sp + 1);
    _cmdBuf += replacement;
  }
}

std::string ZSession::currentLastToken(bool& endsWithSpace) const {
  endsWithSpace = !_cmdBuf.empty() && _cmdBuf.back() == ' ';
  if (_cmdBuf.empty() || endsWithSpace) return {};
  size_t sp = _cmdBuf.find_last_of(' ');
  return (sp == std::string::npos) ? _cmdBuf : _cmdBuf.substr(sp + 1);
}

bool ZSession::commandEndsWithVerb() const {
  std::string t = trimWs(_cmdBuf);
  if (t.empty()) return false;
  for (const auto& v : _lex.coreActions()) {
    if (t == v) return true;
  }
  for (const auto& v : _lex.extraActions()) {
    if (t == v) return true;
  }
  size_t sp = t.find_last_of(' ');
  if (sp != std::string::npos) {
    std::string last = t.substr(sp + 1);
    for (const auto& pr : _lex.prepositions()) {
      if (last == pr) return true;
    }
  }
  return false;
}

bool ZSession::commandHasVerbAndNoun() const {
  std::string t = trimWs(_cmdBuf);
  if (t.empty()) return false;
  if (commandEndsWithVerb()) return false;
  return t.find(' ') != std::string::npos;
}

bool ZSession::isSmartStripReplaceMode() const {
  bool endsWithSpace = false;
  std::string last = currentLastToken(endsWithSpace);
  return (!last.empty() && !commandEndsWithVerb() &&
          !(commandHasVerbAndNoun() && _lex.isDictionaryWord(_vm, last)));
}

std::vector<std::string> ZSession::buildSmartStripChips(size_t maxSlots) const {
  std::vector<std::string> chips;
  if (maxSlots == 0) return chips;

  bool endsWithSpace = false;
  std::string last = currentLastToken(endsWithSpace);

  // 1. Partial word or verb+noun progression
  if (!last.empty() && !commandEndsWithVerb()) {
    if (commandHasVerbAndNoun() && _lex.isDictionaryWord(_vm, last)) {
      std::string follower = _lex.bigramFollower(last);
      if (!follower.empty()) {
        chips.push_back(follower);
      }
      if (chips.size() < maxSlots) {
        for (const auto& pr :
             _lex.suggestPrepositionsForCommand(_cmdBuf, maxSlots - chips.size())) {
          chips.push_back(pr);
        }
      }
      return chips;
    }
    auto ac = _lex.autocomplete(_vm, last, maxSlots);
    if (!ac.empty()) {
      return ac;
    }
  }

  // 2. Ends with verb or preposition -> grammar-ranked nouns
  if (commandEndsWithVerb()) {
    return _lex.suggestNounsForCommand(_vm, _cmdBuf, maxSlots);
  }

  // 3. Empty buffer: if latest prose asked a question, surface 1-tap localized yes/no
  for (auto it = _paragraphs.rbegin(); it != _paragraphs.rend(); ++it) {
    if (it->text.empty() || it->isCommandEcho) continue;
    if (_lex.isQuestionPrompt(it->text)) {
      chips.push_back(_lex.yesWord());
      if (chips.size() < maxSlots) chips.push_back(_lex.noWord());
    }
    break;
  }

  // Fill remaining slots with story-validated starter verbs
  for (const auto& q : _lex.quickStarterVerbs()) {
    if (chips.size() >= maxSlots) break;
    chips.push_back(q);
  }
  return chips;
}

std::string ZSession::currentLocation() const {
  auto sl = _vm.getStatusLine();
  if (sl.valid && !sl.location.empty()) return sl.location;
  if (!_vm.upperWindowLines().empty()) {
    std::string u0 = trimWs(_vm.upperWindowLines()[0]);
    if (!u0.empty()) return u0;
  }
  return _storyTitle;
}

}  // namespace eenk
