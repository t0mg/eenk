#include "StorySaveManager.h"
#include "InkDisplayManager.h"
#include "InkStoryManager.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

class EenkWriterAdapter final : public eenk::IWriter {
public:
  explicit EenkWriterAdapter(IFileWriter &w) : _w(w) {}
  bool write(const void *data, size_t size) override {
    if (!_w.write(data, size))
      return false;
    _written += size;
    return true;
  }
  size_t written() const { return _written; }

private:
  IFileWriter &_w;
  size_t _written = 0;
};

class EenkReaderAdapter final : public eenk::IReader {
public:
  explicit EenkReaderAdapter(IFileReader &r) : _r(r) {}
  size_t read(void *dest, size_t size) override { return _r.read(dest, size); }
  bool seek(size_t offset) override { return _r.seek(offset); }
  size_t tell() const override { return _r.tell(); }
  size_t size() const override { return _r.size(); }

private:
  IFileReader &_r;
};

class VectorEenkWriter final : public eenk::IWriter {
public:
  explicit VectorEenkWriter(std::vector<uint8_t> &out) : _out(out) {}
  bool write(const void *data, size_t size) override {
    if (size == 0)
      return true;
    const auto *b = static_cast<const uint8_t *>(data);
    _out.insert(_out.end(), b, b + size);
    return true;
  }

private:
  std::vector<uint8_t> &_out;
};

eenk::TextStyle fromEpdStyle(EpdFontFamily::Style style) {
  switch (style) {
  case EpdFontFamily::BOLD:
    return eenk::TextStyle::Bold;
  case EpdFontFamily::ITALIC:
    return eenk::TextStyle::Italic;
  case EpdFontFamily::BOLD_ITALIC:
    return eenk::TextStyle::BoldItalic;
  default:
    return eenk::TextStyle::Regular;
  }
}

EpdFontFamily::Style toEpdStyle(eenk::TextStyle style) {
  switch (style) {
  case eenk::TextStyle::Bold:
    return EpdFontFamily::BOLD;
  case eenk::TextStyle::Italic:
    return EpdFontFamily::ITALIC;
  case eenk::TextStyle::BoldItalic:
    return EpdFontFamily::BOLD_ITALIC;
  default:
    return EpdFontFamily::REGULAR;
  }
}

void appendStyledRun(std::vector<eenk::StyledRun> &runs, const std::string &text,
                     eenk::TextStyle style) {
  if (text.empty())
    return;
  if (!runs.empty() && runs.back().style == style) {
    runs.back().text += text;
  } else {
    runs.emplace_back(text, style);
  }
}

void paragraphsToWrappedLines(const std::vector<eenk::Paragraph> &paragraphs,
                              std::deque<WrappedLine> &out,
                              InkStoryManager *storyMgr) {
  out.clear();
  for (const auto &p : paragraphs) {
    WrappedLine wl;
    wl.isOld = p.isOld;
    wl.isImage = p.isImage;
    wl.imagePath = p.imagePath;
    wl.imageHeight = (p.isImage && storyMgr)
                         ? storyMgr->getImageHeight(p.imagePath.c_str())
                         : (p.isImage ? 280 : 0);
    wl.endOfParagraph = true;
    if (!p.isImage) {
      for (const auto &r : p.runs) {
        wl.block.addRun(r.text, toEpdStyle(r.style));
      }
    }
    out.push_back(std::move(wl));
  }
}

void restoreLinesIntoDisplay(const std::deque<WrappedLine> &lines,
                             eenk::SaveFormat fmt, InkDisplayManager &display) {
  if (fmt == eenk::SaveFormat::Enk3) {
    for (const auto &l : lines) {
      eenk::Paragraph p;
      p.isOld = l.isOld;
      p.isImage = l.isImage;
      p.imagePath = l.imagePath;
      if (!l.isImage) {
        for (const auto &r : l.block.runs) {
          p.runs.emplace_back(r.text, fromEpdStyle(r.style));
        }
      }
      display.addParagraph(p, l.imageHeight);
    }
  } else {
    for (const auto &l : lines) {
      display.addWrappedLine(l);
    }
  }
}

} // namespace

StorySaveManager::StorySaveManager() {}

StorySaveManager::~StorySaveManager() {}

void StorySaveManager::init(const std::string &saveFilePath,
                            uint32_t storyHash) {
  _saveFilePath = saveFilePath;
  _storyHash = storyHash;
  _loadedFormat = eenk::SaveFormat::Unknown;
  _hasMainProgress = false;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _mainHistory.clear();
  _mainHistory.shrink_to_fit();
  _mainHistoryFormat = eenk::SaveFormat::Enk2;
  _mainHistorySerialized.clear();
  _mainHistorySerialized.shrink_to_fit();
  _mainHistorySerializedFormat = _writeFormat;
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = 0;
  _mainStreamFn = nullptr;
  _checkpoints.clear();
  _checkpoints.shrink_to_fit();
}

std::vector<eenk::Paragraph> StorySaveManager::wrappedLinesToParagraphs(
    const std::deque<WrappedLine> &history) {
  std::vector<eenk::Paragraph> out;
  eenk::Paragraph current;
  bool active = false;

  auto flush = [&]() {
    if (!active)
      return;
    out.push_back(std::move(current));
    current = eenk::Paragraph{};
    active = false;
  };

  for (const auto &line : history) {
    if (line.isImage) {
      flush();
      out.push_back(eenk::Paragraph::makeImage(line.imagePath, line.isOld));
      continue;
    }

    if (active && current.isOld != line.isOld) {
      flush();
    }

    if (!active) {
      active = true;
      current = eenk::Paragraph{};
      current.isOld = line.isOld;
    } else if (!line.block.runs.empty() && !current.runs.empty()) {
      const std::string &prevText = current.runs.back().text;
      const std::string &nextText = line.block.runs.front().text;
      if (!prevText.empty() && !nextText.empty() && prevText.back() != ' ' &&
          prevText.back() != '\n' && nextText.front() != ' ' &&
          nextText.front() != '\n') {
        current.runs.back().text.push_back(' ');
      }
    }

    for (const auto &r : line.block.runs) {
      appendStyledRun(current.runs, r.text, fromEpdStyle(r.style));
    }

    if (line.endOfParagraph) {
      flush();
    }
  }
  flush();
  return out;
}

bool StorySaveManager::serializeHistory(const std::deque<WrappedLine> &history,
                                        IFileWriter &writer,
                                        eenk::SaveFormat fmt) {
  if (fmt == eenk::SaveFormat::Enk3) {
    std::vector<eenk::Paragraph> paragraphs = wrappedLinesToParagraphs(history);
    EenkWriterAdapter adapter(writer);
    return eenk::serializeHistoryEnk3(paragraphs, adapter);
  }

  uint16_t historySize = static_cast<uint16_t>(history.size());
  uint8_t szBuf[2] = {static_cast<uint8_t>(historySize & 0xFF),
                      static_cast<uint8_t>((historySize >> 8) & 0xFF)};
  if (!writer.write(szBuf, 2))
    return false;

  for (const auto &line : history) {
    std::string text = line.block.getText();
    if (line.isImage) {
      text = "\x1B[IMG:" + line.imagePath + "]";
    }
    uint16_t len = static_cast<uint16_t>(text.length());
    uint8_t lenBuf[2] = {static_cast<uint8_t>(len & 0xFF),
                         static_cast<uint8_t>((len >> 8) & 0xFF)};
    if (!writer.write(lenBuf, 2))
      return false;

    if (len > 0) {
      if (!writer.write(text.data(), len))
        return false;
    }

    uint8_t flags = (line.isOld ? 1 : 0) | (line.endOfParagraph ? 2 : 0);
    if (!writer.write(&flags, 1))
      return false;
  }
  return true;
}

void StorySaveManager::serializeHistory(const std::deque<WrappedLine> &history,
                                        std::vector<uint8_t> &out,
                                        eenk::SaveFormat fmt) {
  out.clear();
  size_t estimate = 2 + history.size() * 64;
  if (estimate > 256 * 1024) {
    estimate = 256 * 1024;
  }
  out.reserve(estimate);

  if (fmt == eenk::SaveFormat::Enk3) {
    std::vector<eenk::Paragraph> paragraphs = wrappedLinesToParagraphs(history);
    VectorEenkWriter vw(out);
    eenk::serializeHistoryEnk3(paragraphs, vw);
    return;
  }

  uint16_t historySize = static_cast<uint16_t>(history.size());
  out.push_back(static_cast<uint8_t>(historySize & 0xFF));
  out.push_back(static_cast<uint8_t>((historySize >> 8) & 0xFF));

  for (const auto &line : history) {
    std::string text = line.block.getText();
    if (line.isImage) {
      text = "\x1B[IMG:" + line.imagePath + "]";
    }
    uint16_t len = static_cast<uint16_t>(text.length());
    out.push_back(static_cast<uint8_t>(len & 0xFF));
    out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));

    const uint8_t *textBytes =
        reinterpret_cast<const uint8_t *>(text.c_str());
    out.insert(out.end(), textBytes, textBytes + len);

    uint8_t flags = (line.isOld ? 1 : 0) | (line.endOfParagraph ? 2 : 0);
    out.push_back(flags);
  }
}

bool StorySaveManager::deserializeHistory(const uint8_t *&ptr,
                                          size_t &remaining,
                                          std::deque<WrappedLine> &out,
                                          InkStoryManager *storyMgr,
                                          eenk::SaveFormat fmt) {
  if (fmt == eenk::SaveFormat::Enk3) {
    std::vector<eenk::Paragraph> paragraphs;
    if (!eenk::deserializeHistoryEnk3(ptr, remaining, paragraphs))
      return false;
    paragraphsToWrappedLines(paragraphs, out, storyMgr);
    return true;
  }

  out.clear();
  if (remaining < 2)
    return false;

  uint16_t historySize = ptr[0] | (static_cast<uint16_t>(ptr[1]) << 8);
  ptr += 2;
  remaining -= 2;

  for (uint16_t i = 0; i < historySize; i++) {
    if (remaining < 2)
      return false;
    uint16_t lineLen = ptr[0] | (static_cast<uint16_t>(ptr[1]) << 8);
    ptr += 2;
    remaining -= 2;

    if (remaining < lineLen)
      return false;
    std::string str(reinterpret_cast<const char *>(ptr), lineLen);
    ptr += lineLen;
    remaining -= lineLen;

    if (remaining < 1)
      return false;
    uint8_t flags = *ptr++;
    remaining -= 1;

    bool isOld = (flags & 1) != 0;
    bool endOfParagraph = (flags & 2) != 0;
    bool isImage = false;
    std::string imagePath = "";

    if (str.length() > 7 && str.substr(0, 6) == "\x1B[IMG:") {
      isImage = true;
      imagePath = str.substr(6, str.length() - 7);
      str = "";
    }

    WrappedLine wl;
    wl.block = TextBlock(str);
    wl.isOld = isOld;
    wl.isImage = isImage;
    wl.imagePath = imagePath;
    wl.imageHeight = (isImage && storyMgr)
                         ? storyMgr->getImageHeight(imagePath.c_str())
                         : (isImage ? 280 : 0);
    wl.endOfParagraph = endOfParagraph;
    out.push_back(wl);
  }

  return true;
}

bool StorySaveManager::deserializeHistory(IFileReader &reader,
                                          std::deque<WrappedLine> &out,
                                          InkStoryManager *storyMgr,
                                          eenk::SaveFormat fmt) {
  if (fmt == eenk::SaveFormat::Enk3) {
    EenkReaderAdapter adapter(reader);
    std::vector<eenk::Paragraph> paragraphs;
    if (!eenk::deserializeHistoryEnk3(adapter, paragraphs))
      return false;
    paragraphsToWrappedLines(paragraphs, out, storyMgr);
    return true;
  }

  out.clear();
  uint8_t szBuf[2];
  if (reader.read(szBuf, 2) != 2)
    return false;

  uint16_t historySize = szBuf[0] | (static_cast<uint16_t>(szBuf[1]) << 8);

  for (uint16_t i = 0; i < historySize; i++) {
    uint8_t lenBuf[2];
    if (reader.read(lenBuf, 2) != 2)
      return false;
    uint16_t lineLen = lenBuf[0] | (static_cast<uint16_t>(lenBuf[1]) << 8);

    std::string str;
    if (lineLen > 0) {
      str.resize(lineLen);
      if (reader.read(&str[0], lineLen) != lineLen)
        return false;
    }

    uint8_t flags = 0;
    if (reader.read(&flags, 1) != 1)
      return false;

    bool isOld = (flags & 1) != 0;
    bool endOfParagraph = (flags & 2) != 0;
    bool isImage = false;
    std::string imagePath = "";

    if (str.length() > 7 && str.substr(0, 6) == "\x1B[IMG:") {
      isImage = true;
      imagePath = str.substr(6, str.length() - 7);
      str = "";
    }

    WrappedLine wl;
    wl.block = TextBlock(str);
    wl.isOld = isOld;
    wl.isImage = isImage;
    wl.imagePath = imagePath;
    wl.imageHeight = (isImage && storyMgr)
                         ? storyMgr->getImageHeight(imagePath.c_str())
                         : (isImage ? 280 : 0);
    wl.endOfParagraph = endOfParagraph;
    out.push_back(wl);
  }

  return true;
}

bool StorySaveManager::skipHistory(IFileReader &reader, eenk::SaveFormat fmt) {
  EenkReaderAdapter adapter(reader);
  if (fmt == eenk::SaveFormat::Enk3) {
    return eenk::skipHistoryEnk3(adapter);
  }
  return eenk::skipHistoryEnk2(adapter);
}

size_t StorySaveManager::copyHistoryBytes(IFileReader &oldReader,
                                          size_t historyOffset,
                                          eenk::SaveFormat srcFmt,
                                          eenk::SaveFormat dstFmt,
                                          IFileWriter &writer) {
  EenkReaderAdapter rAdapter(oldReader);
  EenkWriterAdapter wAdapter(writer);
  if (srcFmt == dstFmt) {
    if (dstFmt == eenk::SaveFormat::Enk3) {
      return eenk::copyHistoryBytesEnk3(rAdapter, historyOffset, wAdapter);
    }
    return eenk::copyHistoryBytesEnk2(rAdapter, historyOffset, wAdapter);
  }
  if (srcFmt == eenk::SaveFormat::Enk2 && dstFmt == eenk::SaveFormat::Enk3) {
    return eenk::convertHistoryEnk2ToEnk3(rAdapter, historyOffset, wAdapter);
  }
  // Cross-format fallback (ENK3 -> ENK2): materialize and re-serialize.
  if (!oldReader.seek(historyOffset))
    return 0;
  std::deque<WrappedLine> temp;
  if (!deserializeHistory(oldReader, temp, nullptr, srcFmt))
    return 0;
  EenkWriterAdapter counter(writer);
  if (!serializeHistory(temp, writer, dstFmt))
    return 0;
  return 1; // non-zero sentinel; writeSaveData tracks currentOffset directly when needed
}

bool StorySaveManager::loadCheckpointHistoryFromDisk(
    IStorage &storage, const std::string &savePath, size_t historyOffset,
    eenk::SaveFormat fmt, std::deque<WrappedLine> &out,
    InkStoryManager *storyMgr) {
  bool ok = false;
  storage.readStream(savePath.c_str(), [&](IFileReader &reader) -> bool {
    if (historyOffset >= reader.size()) {
      return false;
    }
    if (!reader.seek(historyOffset)) {
      return false;
    }
    if (!deserializeHistory(reader, out, storyMgr, fmt)) {
      return false;
    }
    ok = true;
    return true;
  });
  return ok;
}

bool StorySaveManager::loadSaveFile(IStorage &storage,
                                    InkStoryManager *storyMgr) {
  if (_saveFilePath.empty()) {
    return false;
  }

  std::string tmpPath = _saveFilePath + ".tmp";
  if (!storage.fileExists(_saveFilePath.c_str())) {
    if (storage.fileExists(tmpPath.c_str())) {
      printf("[StorySaveManager] Recovering save file from %s\n",
             tmpPath.c_str());
      if (!storage.renameFile(tmpPath.c_str(), _saveFilePath.c_str())) {
        return false;
      }
    } else {
      return false;
    }
  } else if (storage.fileExists(tmpPath.c_str())) {
    storage.deleteFile(tmpPath.c_str());
  }

  _hasMainProgress = false;
  _loadedFormat = eenk::SaveFormat::Unknown;
  _mainSnapshot.clear();
  _mainHistory.clear();
  _mainHistoryFormat = eenk::SaveFormat::Enk2;
  _checkpoints.clear();

  return storage.readStream(
      _saveFilePath.c_str(), [&](IFileReader &reader) -> bool {
        size_t fileSize = reader.size();
        if (fileSize < 8)
          return false;

        auto readU8 = [&](uint8_t &val) -> bool {
          return reader.read(&val, 1) == 1;
        };
        auto readU16 = [&](uint16_t &val) -> bool {
          uint8_t buf[2];
          if (reader.read(buf, 2) != 2)
            return false;
          val = buf[0] | (static_cast<uint16_t>(buf[1]) << 8);
          return true;
        };
        auto readU32 = [&](uint32_t &val) -> bool {
          uint8_t buf[4];
          if (reader.read(buf, 4) != 4)
            return false;
          val = buf[0] | (static_cast<uint32_t>(buf[1]) << 8) |
                (static_cast<uint32_t>(buf[2]) << 16) |
                (static_cast<uint32_t>(buf[3]) << 24);
          return true;
        };

        uint32_t magic = 0;
        if (!readU32(magic))
          return false;

        uint32_t fileStoryHash = 0;
        if (!readU32(fileStoryHash))
          return false;

        if (_storyHash != 0 && fileStoryHash != _storyHash) {
          printf("[StorySaveManager] Story hash mismatch! Expected 0x%08X, got "
                 "0x%08X\n",
                 (unsigned)_storyHash, (unsigned)fileStoryHash);
          return false;
        }

        if (magic == MAGIC_ENK1) {
          _loadedFormat = eenk::SaveFormat::Enk1;
          uint32_t snapSize = 0;
          if (!readU32(snapSize))
            return false;
          if (snapSize > kMaxSaneSnapshotBytes)
            return false;
          if (snapSize > 0) {
            _mainSnapshot.resize(snapSize);
            if (reader.read(_mainSnapshot.data(), snapSize) != snapSize)
              return false;
            _hasMainProgress = true;
            _mainHistoryFormat = eenk::SaveFormat::Enk2;
            deserializeHistory(reader, _mainHistory, storyMgr,
                               eenk::SaveFormat::Enk2);
          }
          return _hasMainProgress;
        } else if (magic == MAGIC_ENK2 || magic == MAGIC_ENK3) {
          const eenk::SaveFormat fmt = (magic == MAGIC_ENK3)
                                           ? eenk::SaveFormat::Enk3
                                           : eenk::SaveFormat::Enk2;
          _loadedFormat = fmt;

          // Section 1: Main progress
          uint8_t hasMain = 0;
          if (!readU8(hasMain))
            return false;
          _hasMainProgress = (hasMain != 0);

          if (_hasMainProgress) {
            uint32_t snapSize = 0;
            if (!readU32(snapSize))
              return false;
            if (snapSize > kMaxSaneSnapshotBytes)
              return false;
            _mainSnapshot.resize(snapSize);
            if (snapSize > 0) {
              if (reader.read(_mainSnapshot.data(), snapSize) != snapSize)
                return false;
            }
            _mainHistoryFormat = fmt;
            if (!deserializeHistory(reader, _mainHistory, storyMgr, fmt))
              return false;
          }

          // Section 2: Unified checkpoints list
          if (reader.tell() + 2 <= fileSize) {
            uint16_t cpCount = 0;
            if (readU16(cpCount)) {
              _checkpoints.reserve(cpCount);
              for (uint16_t i = 0; i < cpCount; i++) {
                uint16_t titleLen = 0;
                if (!readU16(titleLen))
                  break;
                std::string title;
                if (titleLen > 0) {
                  if (titleLen > kMaxSaneTitleLen)
                    break;
                  title.resize(titleLen);
                  if (reader.read(&title[0], titleLen) != titleLen)
                    break;
                }

                uint32_t snapLen = 0;
                if (!readU32(snapLen))
                  break;
                if (snapLen > kMaxSaneSnapshotBytes)
                  break;
                size_t snapOffset = reader.tell();

                if (!reader.seek(snapOffset + snapLen))
                  break;

                if (!skipHistory(reader, fmt))
                  break;

                CheckpointEntry cp;
                cp.title = std::move(title);
                cp.fileOffset = snapOffset;
                cp.snapshotLen = snapLen;
                cp.diskFormat = fmt;
                _checkpoints.push_back(std::move(cp));
              }
            }
          }
          return true;
        }

        return false;
      });
}

bool StorySaveManager::writeSaveData(IFileWriter &writer,
                                     IFileReader *oldReader,
                                     std::vector<size_t> *outNewOffsets) {
  const eenk::SaveFormat targetFmt =
      (_writeFormat == eenk::SaveFormat::Enk3) ? eenk::SaveFormat::Enk3
                                               : eenk::SaveFormat::Enk2;
  const uint32_t targetMagic =
      (targetFmt == eenk::SaveFormat::Enk3) ? MAGIC_ENK3 : MAGIC_ENK2;

  size_t currentOffset = 0;

  class CountedFileWriter final : public IFileWriter {
  public:
    CountedFileWriter(IFileWriter &inner, size_t &offset)
        : _inner(inner), _offset(offset) {}
    bool write(const void *data, size_t size) override {
      if (!_inner.write(data, size))
        return false;
      _offset += size;
      return true;
    }

  private:
    IFileWriter &_inner;
    size_t &_offset;
  };

  CountedFileWriter countedWriter(writer, currentOffset);

  auto writeData = [&](const void *data, size_t size) -> bool {
    return countedWriter.write(data, size);
  };
  auto writeU8 = [&](uint8_t val) -> bool { return writeData(&val, 1); };
  auto writeU16 = [&](uint16_t val) -> bool {
    uint8_t buf[2] = {static_cast<uint8_t>(val & 0xFF),
                      static_cast<uint8_t>((val >> 8) & 0xFF)};
    return writeData(buf, 2);
  };
  auto writeU32 = [&](uint32_t val) -> bool {
    uint8_t buf[4] = {static_cast<uint8_t>(val & 0xFF),
                      static_cast<uint8_t>((val >> 8) & 0xFF),
                      static_cast<uint8_t>((val >> 16) & 0xFF),
                      static_cast<uint8_t>((val >> 24) & 0xFF)};
    return writeData(buf, 4);
  };

  // Header: magic (4), storyHash (4)
  if (!writeU32(targetMagic))
    return false;
  if (!writeU32(_storyHash))
    return false;

  // Section 1: Main progress
  if (!writeU8(_hasMainProgress ? 1 : 0))
    return false;
  if (_hasMainProgress) {
    uint32_t snapLen = static_cast<uint32_t>(
        _mainStreamFn ? _borrowedMainSnapLen
                      : (_borrowedMainSnapshot != nullptr ? _borrowedMainSnapLen
                                                          : _mainSnapshot.size()));
    if (!writeU32(snapLen))
      return false;
    if (snapLen > 0) {
      if (_mainStreamFn) {
        size_t written = _mainStreamFn(countedWriter);
        if (written != snapLen)
          return false;
      } else {
        const uint8_t *dataPtr = _borrowedMainSnapshot != nullptr
                                     ? _borrowedMainSnapshot
                                     : _mainSnapshot.data();
        if (!writeData(dataPtr, snapLen))
          return false;
      }
    }

    if (!_mainHistorySerialized.empty() &&
        _mainHistorySerializedFormat == targetFmt) {
      if (!writeData(_mainHistorySerialized.data(),
                     _mainHistorySerialized.size()))
        return false;
    } else if (!_mainHistorySerialized.empty()) {
      // Pre-serialized in a different format: decode and re-encode in targetFmt.
      const uint8_t *p = _mainHistorySerialized.data();
      size_t rem = _mainHistorySerialized.size();
      std::deque<WrappedLine> decoded;
      if (!deserializeHistory(p, rem, decoded, nullptr,
                              _mainHistorySerializedFormat))
        return false;
      if (!serializeHistory(decoded, countedWriter, targetFmt))
        return false;
    } else {
      if (!serializeHistory(_mainHistory, countedWriter, targetFmt))
        return false;
    }
  }

  // Section 2: Unified Checkpoints List
  uint16_t cpCount = static_cast<uint16_t>(_checkpoints.size());
  if (!writeU16(cpCount))
    return false;

  if (outNewOffsets) {
    outNewOffsets->clear();
    outNewOffsets->reserve(_checkpoints.size());
  }

  for (auto &cp : _checkpoints) {
    uint16_t titleLen = static_cast<uint16_t>(cp.title.length());
    if (!writeU16(titleLen))
      return false;
    if (titleLen > 0) {
      if (!writeData(cp.title.data(), titleLen))
        return false;
    }

    uint32_t snapLen = static_cast<uint32_t>(
        cp.streamFn ? cp.snapshotLen
                    : (cp.borrowedSnapshot != nullptr
                           ? cp.snapshotLen
                           : (!cp.snapshotData.empty() ? cp.snapshotData.size()
                                                       : cp.snapshotLen)));
    if (!writeU32(snapLen))
      return false;

    size_t newOffset = currentOffset;

    if (cp.streamFn) {
      size_t written = cp.streamFn(countedWriter);
      if (written != snapLen)
        return false;
    } else if (cp.borrowedSnapshot != nullptr) {
      if (!writeData(cp.borrowedSnapshot, snapLen))
        return false;
    } else if (!cp.snapshotData.empty()) {
      if (!writeData(cp.snapshotData.data(), snapLen))
        return false;
    } else if (oldReader && cp.fileOffset > 0 && snapLen > 0) {
      if (!oldReader->seek(cp.fileOffset))
        return false;
      uint8_t chunkBuf[512];
      size_t remaining = snapLen;
      while (remaining > 0) {
        size_t toRead = std::min(remaining, sizeof(chunkBuf));
        if (oldReader->read(chunkBuf, toRead) != toRead)
          return false;
        if (!writeData(chunkBuf, toRead))
          return false;
        remaining -= toRead;
      }
    } else if (snapLen > 0) {
      printf("[StorySaveManager] Missing snapshot payload for checkpoint '%s' "
             "(%u bytes claimed)\n",
             cp.title.c_str(), (unsigned)snapLen);
      return false;
    }

    size_t oldFileOffset = cp.fileOffset;
    if (outNewOffsets) {
      outNewOffsets->push_back(newOffset);
    } else {
      cp.fileOffset = newOffset;
    }
    cp.snapshotLen = snapLen;

    const std::deque<WrappedLine> *histSrc = nullptr;
    if (cp.borrowedHistory != nullptr) {
      histSrc = cp.borrowedHistory;
    } else if (!cp.history.empty()) {
      histSrc = &cp.history;
    }
    if (histSrc != nullptr) {
      if (!serializeHistory(*histSrc, countedWriter, targetFmt))
        return false;
    } else if (oldReader && oldFileOffset > 0) {
      size_t oldHistOffset = oldFileOffset + snapLen;
      size_t copied = copyHistoryBytes(*oldReader, oldHistOffset, cp.diskFormat,
                                       targetFmt, countedWriter);
      if (copied == 0)
        return false;
    } else {
      if (!writeU16(0))
        return false;
    }
  }

  return true;
}

bool StorySaveManager::writeSaveFile(IStorage &storage) {
  if (_saveFilePath.empty())
    return false;

  const eenk::SaveFormat targetFmt =
      (_writeFormat == eenk::SaveFormat::Enk3) ? eenk::SaveFormat::Enk3
                                               : eenk::SaveFormat::Enk2;

  auto cleanupTransient = [&](bool dropUnpersisted) {
    for (auto &cp : _checkpoints) {
      cp.borrowedSnapshot = nullptr;
      cp.streamFn = nullptr;
      cp.borrowedHistory = nullptr;
      if (!dropUnpersisted) {
        cp.snapshotData.clear();
        cp.snapshotData.shrink_to_fit();
        cp.history.clear();
        cp.history.shrink_to_fit();
        cp.diskFormat = targetFmt;
      }
    }
    if (dropUnpersisted) {
      _checkpoints.erase(
          std::remove_if(_checkpoints.begin(), _checkpoints.end(),
                         [](const CheckpointEntry &cp) {
                           return cp.snapshotData.empty() && cp.fileOffset == 0;
                         }),
          _checkpoints.end());
    }
    _borrowedMainSnapshot = nullptr;
    _borrowedMainSnapLen = 0;
    _mainStreamFn = nullptr;
  };

  bool hasDiskCheckpoints = false;
  for (const auto &cp : _checkpoints) {
    bool hasNewSnapshot = (cp.streamFn != nullptr) ||
                          (cp.borrowedSnapshot != nullptr) ||
                          !cp.snapshotData.empty();
    if (!hasNewSnapshot && cp.fileOffset > 0 && cp.snapshotLen > 0) {
      hasDiskCheckpoints = true;
      break;
    }
  }

  std::vector<size_t> newOffsets;

  if (storage.fileExists(_saveFilePath.c_str())) {
    std::string tmpPath = _saveFilePath + ".tmp";
    bool ok = false;

    if (hasDiskCheckpoints) {
      ok = storage.readStream(
          _saveFilePath.c_str(), [&](IFileReader &oldReader) -> bool {
            return storage.writeStream(
                tmpPath.c_str(), [&](IFileWriter &writer) -> bool {
                  return writeSaveData(writer, &oldReader, &newOffsets);
                });
          });
    } else {
      ok = storage.writeStream(
          tmpPath.c_str(), [&](IFileWriter &writer) -> bool {
            return writeSaveData(writer, nullptr, &newOffsets);
          });
    }

    if (!ok) {
      storage.deleteFile(tmpPath.c_str());
      cleanupTransient(true);
      return false;
    }

    storage.deleteFile(_saveFilePath.c_str());
    if (!storage.renameFile(tmpPath.c_str(), _saveFilePath.c_str())) {
      cleanupTransient(true);
      return false;
    }

    for (size_t i = 0; i < _checkpoints.size(); ++i) {
      if (i < newOffsets.size()) {
        _checkpoints[i].fileOffset = newOffsets[i];
      }
    }
    _loadedFormat = targetFmt;
    cleanupTransient(false);
    return true;
  }

  bool ok = storage.writeStream(
      _saveFilePath.c_str(), [&](IFileWriter &writer) -> bool {
        return writeSaveData(writer, nullptr, &newOffsets);
      });

  if (ok) {
    for (size_t i = 0; i < _checkpoints.size(); ++i) {
      if (i < newOffsets.size()) {
        _checkpoints[i].fileOffset = newOffsets[i];
      }
    }
    _loadedFormat = targetFmt;
  } else {
    storage.deleteFile(_saveFilePath.c_str());
  }
  cleanupTransient(!ok);
  return ok;
}

void StorySaveManager::saveMainProgress(const uint8_t *snapData, size_t snapLen,
                                        const std::deque<WrappedLine> &history,
                                        bool borrowSnapshot) {
  if (snapData && snapLen > 0) {
    if (borrowSnapshot) {
      _borrowedMainSnapshot = snapData;
      _borrowedMainSnapLen = snapLen;
      _mainSnapshot.clear();
      _mainSnapshot.shrink_to_fit();
    } else {
      _borrowedMainSnapshot = nullptr;
      _borrowedMainSnapLen = 0;
      _mainSnapshot.assign(snapData, snapData + snapLen);
    }
    _mainStreamFn = nullptr;
    _mainHistory = history;
    _mainHistoryFormat = eenk::SaveFormat::Enk2;
    _hasMainProgress = true;
  }
}

void StorySaveManager::saveMainProgressStreaming(
    size_t snapLen, const std::deque<WrappedLine> &history,
    SnapshotStreamFn streamFn) {
  if (snapLen > 0 && streamFn) {
    _hasMainProgress = true;
    _mainStreamFn = std::move(streamFn);
    _borrowedMainSnapshot = nullptr;
    _borrowedMainSnapLen = snapLen;
    _mainSnapshot.clear();
    _mainSnapshot.shrink_to_fit();
    _mainHistory = history;
    _mainHistoryFormat = eenk::SaveFormat::Enk2;
  }
}

void StorySaveManager::saveMainProgressStreaming(
    size_t snapLen, std::deque<WrappedLine> &&history,
    SnapshotStreamFn streamFn) {
  _hasMainProgress = true;
  _mainSnapshot.clear();
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = snapLen;
  _mainHistorySerialized.clear();
  _mainHistory = std::move(history);
  _mainHistoryFormat = eenk::SaveFormat::Enk2;
  _mainStreamFn = streamFn;
}

void StorySaveManager::saveMainProgressStreaming(
    size_t snapLen, std::vector<uint8_t> &&serializedHistory,
    SnapshotStreamFn streamFn) {
  _hasMainProgress = true;
  _mainSnapshot.clear();
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = snapLen;
  _mainHistory.clear();
  _mainHistorySerialized = std::move(serializedHistory);
  _mainHistorySerializedFormat = defaultWriteFormat();
  _mainStreamFn = streamFn;
}

void StorySaveManager::clearMainProgress() {
  _hasMainProgress = false;
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = 0;
  _mainStreamFn = nullptr;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _mainHistory.clear();
  _mainHistory.shrink_to_fit();
  _mainHistoryFormat = eenk::SaveFormat::Enk2;
  _mainHistorySerialized.clear();
  _mainHistorySerialized.shrink_to_fit();
}

bool StorySaveManager::restoreMainProgress(InkStoryManager &story,
                                           InkDisplayManager &display,
                                           IStorage *storage) {
  const uint8_t *dataPtr = _borrowedMainSnapshot != nullptr
                               ? _borrowedMainSnapshot
                               : _mainSnapshot.data();
  size_t dataLen = _borrowedMainSnapshot != nullptr ? _borrowedMainSnapLen
                                                    : _mainSnapshot.size();

  if (!_hasMainProgress || dataLen == 0) {
    if (!_checkpoints.empty()) {
      return restoreCheckpoint(_checkpoints.size() - 1, story, display, storage);
    }
    return false;
  }

  display.clearHistory();
  display.clearChoices();
  display.setScrollY(0);
  display.clearFontCache();

  if (!story.loadSnapshot(dataPtr, dataLen)) {
    if (!story.runner()) {
      story.createFreshRunner();
    }
    return false;
  }

  restoreLinesIntoDisplay(_mainHistory, _mainHistoryFormat, display);

  clearMainProgress();
  return true;
}

void StorySaveManager::saveCheckpoint(const std::string &title,
                                      const uint8_t *snapData, size_t snapLen,
                                      const std::deque<WrappedLine> &history,
                                      bool borrowSnapshot) {
  if (!snapData || snapLen == 0)
    return;

  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }

  CheckpointEntry cp;
  cp.title = title;
  cp.snapshotLen = snapLen;
  if (borrowSnapshot) {
    cp.borrowedSnapshot = snapData;
  } else {
    cp.snapshotData.assign(snapData, snapData + snapLen);
  }
  if (title.empty()) {
    cp.history = history;
  }
  _checkpoints.push_back(std::move(cp));
}

void StorySaveManager::saveCheckpointStreaming(
    const std::string &title, size_t snapLen,
    const std::deque<WrappedLine> &history, SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn)
    return;

  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }

  CheckpointEntry cp;
  cp.title = title;
  cp.snapshotLen = snapLen;
  cp.streamFn = std::move(streamFn);
  if (title.empty()) {
    cp.history = history;
  }
  _checkpoints.push_back(std::move(cp));
}

void StorySaveManager::saveCheckpointBorrowed(
    const std::string &title, size_t snapLen,
    const std::deque<WrappedLine> &history, SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn)
    return;

  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }

  CheckpointEntry cp;
  cp.title = title;
  cp.snapshotLen = snapLen;
  cp.streamFn = std::move(streamFn);
  if (title.empty()) {
    cp.borrowedHistory = &history;
  }
  _checkpoints.push_back(std::move(cp));
}

bool StorySaveManager::hasUnnamedCheckpoint() const {
  return getUnnamedCheckpointIndex() >= 0;
}

int StorySaveManager::getUnnamedCheckpointIndex() const {
  for (int i = static_cast<int>(_checkpoints.size()) - 1; i >= 0; --i) {
    if (_checkpoints[i].title.empty()) {
      return i;
    }
  }
  return -1;
}

bool StorySaveManager::hasNamedCheckpoints() const {
  for (const auto &cp : _checkpoints) {
    if (!cp.title.empty())
      return true;
  }
  return false;
}

void StorySaveManager::getNamedCheckpoints(
    std::vector<std::pair<size_t, std::string>> &outNamed) const {
  outNamed.clear();
  for (size_t i = 0; i < _checkpoints.size(); ++i) {
    if (!_checkpoints[i].title.empty()) {
      outNamed.push_back({i, _checkpoints[i].title});
    }
  }
}

bool StorySaveManager::restoreCheckpoint(size_t index, InkStoryManager &story,
                                         InkDisplayManager &display,
                                         IStorage *storage) {
  if (index >= _checkpoints.size())
    return false;

  size_t cpFileOffset = _checkpoints[index].fileOffset;
  size_t cpSnapLen = _checkpoints[index].snapshotLen;
  eenk::SaveFormat cpDiskFmt = _checkpoints[index].diskFormat;
  bool hasRamHistory = !_checkpoints[index].history.empty();
  const std::deque<WrappedLine> *borrowedHist =
      _checkpoints[index].borrowedHistory;
  bool hasInMemSnapshot = !_checkpoints[index].snapshotData.empty();
  const uint8_t *memSnapData =
      hasInMemSnapshot ? _checkpoints[index].snapshotData.data() : nullptr;
  size_t memSnapLen =
      hasInMemSnapshot ? _checkpoints[index].snapshotData.size() : 0;

  display.clearHistory();
  display.clearChoices();
  display.setScrollY(0);
  display.clearFontCache();
  clearMainProgress();
  story.resetRunner();

  if (hasInMemSnapshot) {
    if (!story.loadSnapshot(memSnapData, memSnapLen)) {
      if (!story.runner()) {
        story.createFreshRunner();
      }
      return false;
    }
  } else if (cpFileOffset > 0 && cpSnapLen > 0 && storage) {
    bool loaded = false;
    storage->readStream(
        _saveFilePath.c_str(), [&](IFileReader &reader) -> bool {
          if (!reader.seek(cpFileOffset))
            return false;
          if (cpSnapLen > kMaxSaneSnapshotBytes)
            return false;
          uint8_t *snapBuf = (uint8_t *)malloc(cpSnapLen);
          if (!snapBuf) {
            printf("[StorySaveManager] Failed to allocate %u bytes for "
                   "checkpoint snapshot\n",
                   (unsigned)cpSnapLen);
            return false;
          }
          if (reader.read(snapBuf, cpSnapLen) != cpSnapLen) {
            free(snapBuf);
            return false;
          }
          bool ok = story.loadSnapshot(snapBuf, cpSnapLen);
          free(snapBuf);
          if (!ok) {
            if (!story.runner()) {
              story.createFreshRunner();
            }
            return false;
          }
          loaded = true;
          return true;
        });
    if (!loaded) {
      if (!story.runner()) {
        story.createFreshRunner();
      }
      return false;
    }
  } else {
    if (!story.runner()) {
      story.createFreshRunner();
    }
    return false;
  }

  if (hasRamHistory) {
    for (const auto &l : _checkpoints[index].history) {
      display.addWrappedLine(l);
    }
  } else if (borrowedHist != nullptr) {
    for (const auto &l : *borrowedHist) {
      display.addWrappedLine(l);
    }
  } else if (cpFileOffset > 0 && cpSnapLen > 0 && storage) {
    size_t histOffset = cpFileOffset + cpSnapLen;
    std::deque<WrappedLine> loaded;
    if (!loadCheckpointHistoryFromDisk(*storage, _saveFilePath, histOffset,
                                       cpDiskFmt, loaded, &story)) {
      display.clearHistory();
      printf("[StorySaveManager] Checkpoint history load failed, continuing "
             "with empty history\n");
    } else {
      restoreLinesIntoDisplay(loaded, cpDiskFmt, display);
    }
  }

  if (index + 1 < _checkpoints.size()) {
    _checkpoints.erase(_checkpoints.begin() + index + 1, _checkpoints.end());
    _checkpoints.shrink_to_fit();
  }

  return true;
}

void StorySaveManager::clearAll(IStorage &storage) {
  _hasMainProgress = false;
  _loadedFormat = eenk::SaveFormat::Unknown;
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = 0;
  _mainStreamFn = nullptr;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _mainHistory.clear();
  _mainHistory.shrink_to_fit();
  _mainHistoryFormat = eenk::SaveFormat::Enk2;
  _mainHistorySerialized.clear();
  _mainHistorySerialized.shrink_to_fit();
  _checkpoints.clear();
  _checkpoints.shrink_to_fit();
  if (!_saveFilePath.empty()) {
    if (storage.fileExists(_saveFilePath.c_str())) {
      storage.deleteFile(_saveFilePath.c_str());
    }
    std::string tmpPath = _saveFilePath + ".tmp";
    if (storage.fileExists(tmpPath.c_str())) {
      storage.deleteFile(tmpPath.c_str());
    }
  }
}
