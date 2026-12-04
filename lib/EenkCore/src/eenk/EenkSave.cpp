#include "EenkSave.h"

#include <algorithm>
#include <cstring>

namespace eenk {

namespace {

constexpr uint8_t kEnk3FlagOld = 1u << 0;
constexpr uint8_t kEnk3FlagImage = 1u << 1;

bool writeU8(IWriter& w, uint8_t v) { return w.write(&v, 1); }

bool writeU16(IWriter& w, uint16_t v) {
  uint8_t b[2] = {static_cast<uint8_t>(v & 0xFFu), static_cast<uint8_t>((v >> 8) & 0xFFu)};
  return w.write(b, 2);
}

bool writeU32(IWriter& w, uint32_t v) {
  uint8_t b[4] = {
      static_cast<uint8_t>(v & 0xFFu),
      static_cast<uint8_t>((v >> 8) & 0xFFu),
      static_cast<uint8_t>((v >> 16) & 0xFFu),
      static_cast<uint8_t>((v >> 24) & 0xFFu),
  };
  return w.write(b, 4);
}

bool readU8(IReader& r, uint8_t& v) { return r.read(&v, 1) == 1; }

bool readU16(IReader& r, uint16_t& v) {
  uint8_t b[2];
  if (r.read(b, 2) != 2) return false;
  v = static_cast<uint16_t>(b[0]) | static_cast<uint16_t>(static_cast<uint16_t>(b[1]) << 8);
  return true;
}

bool readU32(IReader& r, uint32_t& v) {
  uint8_t b[4];
  if (r.read(b, 4) != 4) return false;
  v = static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) |
      (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
  return true;
}

bool writeParagraphEnk3(const Paragraph& p, IWriter& w) {
  uint8_t flags = (p.isOld ? kEnk3FlagOld : 0u) | (p.isImage ? kEnk3FlagImage : 0u);
  if (!writeU8(w, flags)) return false;

  if (p.isImage) {
    uint16_t pathLen = static_cast<uint16_t>(
        std::min<size_t>(p.imagePath.size(), kMaxSaneImagePathLen));
    if (!writeU16(w, pathLen)) return false;
    if (pathLen > 0 && !w.write(p.imagePath.data(), pathLen)) return false;
    return true;
  }

  uint16_t runCount = static_cast<uint16_t>(
      std::min<size_t>(p.runs.size(), kMaxSaneRunsPerParagraph));
  if (!writeU16(w, runCount)) return false;
  for (uint16_t i = 0; i < runCount; ++i) {
    const auto& run = p.runs[i];
    uint8_t style = static_cast<uint8_t>(run.style);
    if (style > static_cast<uint8_t>(TextStyle::BoldItalic)) {
      style = static_cast<uint8_t>(TextStyle::Regular);
    }
    if (!writeU8(w, style)) return false;
    uint16_t len = static_cast<uint16_t>(
        std::min<size_t>(run.text.size(), kMaxSaneRunTextLen));
    if (!writeU16(w, len)) return false;
    if (len > 0 && !w.write(run.text.data(), len)) return false;
  }
  return true;
}

template <typename Container>
bool serializeHistoryEnk3Impl(const Container& history, IWriter& writer) {
  uint16_t count = static_cast<uint16_t>(
      std::min<size_t>(history.size(), kMaxSaneParagraphs));
  if (!writeU16(writer, count)) return false;
  uint16_t idx = 0;
  for (const auto& p : history) {
    if (idx++ >= count) break;
    if (!writeParagraphEnk3(p, writer)) return false;
  }
  return true;
}

bool streamCopyBytes(IReader& src, size_t count, IWriter& dst, size_t& bytesCopied) {
  uint8_t chunk[256];
  size_t remaining = count;
  while (remaining > 0) {
    size_t n = std::min(remaining, sizeof(chunk));
    if (src.read(chunk, n) != n) return false;
    if (!dst.write(chunk, n)) return false;
    bytesCopied += n;
    remaining -= n;
  }
  return true;
}

class CountingWriter final : public IWriter {
 public:
  explicit CountingWriter(IWriter& inner) : _inner(inner) {}
  bool write(const void* data, size_t size) override {
    if (!_inner.write(data, size)) return false;
    _written += size;
    return true;
  }
  size_t written() const { return _written; }

 private:
  IWriter& _inner;
  size_t _written = 0;
};

}  // namespace

bool serializeHistoryEnk3(const std::vector<Paragraph>& history, IWriter& writer) {
  return serializeHistoryEnk3Impl(history, writer);
}

bool serializeHistoryEnk3(const std::deque<Paragraph>& history, IWriter& writer) {
  return serializeHistoryEnk3Impl(history, writer);
}

bool deserializeHistoryEnk3(IReader& reader, std::vector<Paragraph>& out) {
  out.clear();
  uint16_t count = 0;
  if (!readU16(reader, count)) return false;
  if (count > kMaxSaneParagraphs) return false;
  out.reserve(count);

  for (uint16_t i = 0; i < count; ++i) {
    uint8_t flags = 0;
    if (!readU8(reader, flags)) return false;
    Paragraph p;
    p.isOld = (flags & kEnk3FlagOld) != 0;
    p.isImage = (flags & kEnk3FlagImage) != 0;

    if (p.isImage) {
      uint16_t pathLen = 0;
      if (!readU16(reader, pathLen) || pathLen > kMaxSaneImagePathLen) return false;
      if (pathLen > 0) {
        p.imagePath.resize(pathLen);
        if (reader.read(&p.imagePath[0], pathLen) != pathLen) return false;
      }
    } else {
      uint16_t runCount = 0;
      if (!readU16(reader, runCount) || runCount > kMaxSaneRunsPerParagraph) return false;
      p.runs.reserve(runCount);
      for (uint16_t r = 0; r < runCount; ++r) {
        uint8_t styleByte = 0;
        uint16_t textLen = 0;
        if (!readU8(reader, styleByte) || !readU16(reader, textLen)) return false;
        if (textLen > kMaxSaneRunTextLen) return false;
        TextStyle style = (styleByte <= static_cast<uint8_t>(TextStyle::BoldItalic))
                              ? static_cast<TextStyle>(styleByte)
                              : TextStyle::Regular;
        std::string txt;
        if (textLen > 0) {
          txt.resize(textLen);
          if (reader.read(&txt[0], textLen) != textLen) return false;
        }
        p.runs.emplace_back(std::move(txt), style);
      }
    }
    out.push_back(std::move(p));
  }
  return true;
}

bool deserializeHistoryEnk3(const uint8_t*& ptr, size_t& remaining, std::vector<Paragraph>& out) {
  out.clear();
  if (remaining < 2) return false;
  uint16_t count = static_cast<uint16_t>(ptr[0]) | static_cast<uint16_t>(ptr[1] << 8);
  ptr += 2;
  remaining -= 2;
  if (count > kMaxSaneParagraphs) return false;
  out.reserve(count);

  for (uint16_t i = 0; i < count; ++i) {
    if (remaining < 1) return false;
    uint8_t flags = *ptr++;
    remaining -= 1;

    Paragraph p;
    p.isOld = (flags & kEnk3FlagOld) != 0;
    p.isImage = (flags & kEnk3FlagImage) != 0;

    if (p.isImage) {
      if (remaining < 2) return false;
      uint16_t pathLen = static_cast<uint16_t>(ptr[0]) | static_cast<uint16_t>(ptr[1] << 8);
      ptr += 2;
      remaining -= 2;
      if (pathLen > kMaxSaneImagePathLen || remaining < pathLen) return false;
      p.imagePath.assign(reinterpret_cast<const char*>(ptr), pathLen);
      ptr += pathLen;
      remaining -= pathLen;
    } else {
      if (remaining < 2) return false;
      uint16_t runCount = static_cast<uint16_t>(ptr[0]) | static_cast<uint16_t>(ptr[1] << 8);
      ptr += 2;
      remaining -= 2;
      if (runCount > kMaxSaneRunsPerParagraph) return false;
      p.runs.reserve(runCount);
      for (uint16_t r = 0; r < runCount; ++r) {
        if (remaining < 3) return false;
        uint8_t styleByte = ptr[0];
        uint16_t textLen = static_cast<uint16_t>(ptr[1]) | static_cast<uint16_t>(ptr[2] << 8);
        ptr += 3;
        remaining -= 3;
        if (textLen > kMaxSaneRunTextLen || remaining < textLen) return false;
        TextStyle style = (styleByte <= static_cast<uint8_t>(TextStyle::BoldItalic))
                              ? static_cast<TextStyle>(styleByte)
                              : TextStyle::Regular;
        p.runs.emplace_back(std::string(reinterpret_cast<const char*>(ptr), textLen), style);
        ptr += textLen;
        remaining -= textLen;
      }
    }
    out.push_back(std::move(p));
  }
  return true;
}

bool deserializeHistoryEnk2AsParagraphs(IReader& reader, std::vector<Paragraph>& out) {
  out.clear();
  uint16_t lineCount = 0;
  if (!readU16(reader, lineCount)) return false;
  if (lineCount > kMaxSaneParagraphs) return false;

  std::string accum;
  bool accumActive = false;
  bool accumOld = false;

  auto flushAccum = [&]() {
    if (!accumActive) return;
    out.push_back(Paragraph::makePlain(std::move(accum), accumOld));
    accum.clear();
    accumActive = false;
  };

  for (uint16_t i = 0; i < lineCount; ++i) {
    uint16_t lineLen = 0;
    if (!readU16(reader, lineLen)) return false;
    if (lineLen > kMaxSaneRunTextLen) return false;
    std::string str;
    if (lineLen > 0) {
      str.resize(lineLen);
      if (reader.read(&str[0], lineLen) != lineLen) return false;
    }
    uint8_t flags = 0;
    if (!readU8(reader, flags)) return false;

    bool isOld = (flags & 1u) != 0;
    bool endOfParagraph = (flags & 2u) != 0;

    if (str.size() > 7 && str.compare(0, 6, "\x1B[IMG:") == 0 && str.back() == ']') {
      flushAccum();
      out.push_back(Paragraph::makeImage(str.substr(6, str.size() - 7), isOld));
      continue;
    }

    if (accumActive && accumOld != isOld) {
      flushAccum();
    }

    if (!accumActive) {
      accumActive = true;
      accumOld = isOld;
      accum = std::move(str);
    } else if (!str.empty()) {
      if (!accum.empty() && accum.back() != ' ' && str.front() != ' ') {
        accum.push_back(' ');
      }
      accum += str;
    }

    if (endOfParagraph) {
      flushAccum();
    }
  }
  flushAccum();
  return true;
}

bool skipHistoryEnk2(IReader& reader) {
  uint16_t lineCount = 0;
  if (!readU16(reader, lineCount)) return false;
  for (uint16_t i = 0; i < lineCount; ++i) {
    uint16_t lineLen = 0;
    if (!readU16(reader, lineLen)) return false;
    size_t next = reader.tell() + lineLen + 1;
    if (next > reader.size()) return false;
    if (!reader.seek(next)) return false;
  }
  return true;
}

bool skipHistoryEnk3(IReader& reader) {
  uint16_t count = 0;
  if (!readU16(reader, count)) return false;
  if (count > kMaxSaneParagraphs) return false;
  for (uint16_t i = 0; i < count; ++i) {
    uint8_t flags = 0;
    if (!readU8(reader, flags)) return false;
    if ((flags & kEnk3FlagImage) != 0) {
      uint16_t pathLen = 0;
      if (!readU16(reader, pathLen) || pathLen > kMaxSaneImagePathLen) return false;
      size_t next = reader.tell() + pathLen;
      if (next > reader.size() || !reader.seek(next)) return false;
    } else {
      uint16_t runCount = 0;
      if (!readU16(reader, runCount) || runCount > kMaxSaneRunsPerParagraph) return false;
      for (uint16_t r = 0; r < runCount; ++r) {
        uint8_t hdr[3];
        if (reader.read(hdr, 3) != 3) return false;
        uint16_t textLen = static_cast<uint16_t>(hdr[1]) | static_cast<uint16_t>(hdr[2] << 8);
        if (textLen > kMaxSaneRunTextLen) return false;
        size_t next = reader.tell() + textLen;
        if (next > reader.size() || !reader.seek(next)) return false;
      }
    }
  }
  return true;
}

size_t copyHistoryBytesEnk2(IReader& oldReader, size_t historyOffset, IWriter& writer) {
  size_t bytesCopied = 0;
  if (!oldReader.seek(historyOffset)) return 0;
  uint8_t szBuf[2];
  if (oldReader.read(szBuf, 2) != 2) return 0;
  if (!writer.write(szBuf, 2)) return 0;
  bytesCopied += 2;
  uint16_t lineCount = static_cast<uint16_t>(szBuf[0]) | static_cast<uint16_t>(szBuf[1] << 8);
  for (uint16_t i = 0; i < lineCount; ++i) {
    uint8_t lenBuf[2];
    if (oldReader.read(lenBuf, 2) != 2) return 0;
    if (!writer.write(lenBuf, 2)) return 0;
    bytesCopied += 2;
    uint16_t lineLen = static_cast<uint16_t>(lenBuf[0]) | static_cast<uint16_t>(lenBuf[1] << 8);
    if (!streamCopyBytes(oldReader, static_cast<size_t>(lineLen) + 1, writer, bytesCopied)) {
      return 0;
    }
  }
  return bytesCopied;
}

size_t copyHistoryBytesEnk3(IReader& oldReader, size_t historyOffset, IWriter& writer) {
  size_t bytesCopied = 0;
  if (!oldReader.seek(historyOffset)) return 0;
  uint8_t cntBuf[2];
  if (oldReader.read(cntBuf, 2) != 2) return 0;
  if (!writer.write(cntBuf, 2)) return 0;
  bytesCopied += 2;
  uint16_t count = static_cast<uint16_t>(cntBuf[0]) | static_cast<uint16_t>(cntBuf[1] << 8);
  if (count > kMaxSaneParagraphs) return 0;

  for (uint16_t i = 0; i < count; ++i) {
    uint8_t flags = 0;
    if (!readU8(oldReader, flags)) return 0;
    if (!writer.write(&flags, 1)) return 0;
    bytesCopied += 1;
    if ((flags & kEnk3FlagImage) != 0) {
      uint8_t lenBuf[2];
      if (oldReader.read(lenBuf, 2) != 2) return 0;
      if (!writer.write(lenBuf, 2)) return 0;
      bytesCopied += 2;
      uint16_t pathLen = static_cast<uint16_t>(lenBuf[0]) | static_cast<uint16_t>(lenBuf[1] << 8);
      if (pathLen > kMaxSaneImagePathLen) return 0;
      if (!streamCopyBytes(oldReader, pathLen, writer, bytesCopied)) return 0;
    } else {
      uint8_t rcBuf[2];
      if (oldReader.read(rcBuf, 2) != 2) return 0;
      if (!writer.write(rcBuf, 2)) return 0;
      bytesCopied += 2;
      uint16_t runCount = static_cast<uint16_t>(rcBuf[0]) | static_cast<uint16_t>(rcBuf[1] << 8);
      if (runCount > kMaxSaneRunsPerParagraph) return 0;
      for (uint16_t r = 0; r < runCount; ++r) {
        uint8_t hdr[3];
        if (oldReader.read(hdr, 3) != 3) return 0;
        if (!writer.write(hdr, 3)) return 0;
        bytesCopied += 3;
        uint16_t textLen = static_cast<uint16_t>(hdr[1]) | static_cast<uint16_t>(hdr[2] << 8);
        if (textLen > kMaxSaneRunTextLen) return 0;
        if (!streamCopyBytes(oldReader, textLen, writer, bytesCopied)) return 0;
      }
    }
  }
  return bytesCopied;
}

size_t convertHistoryEnk2ToEnk3(IReader& oldReader, size_t historyOffset, IWriter& writer) {
  if (!oldReader.seek(historyOffset)) return 0;
  std::vector<Paragraph> paragraphs;
  if (!deserializeHistoryEnk2AsParagraphs(oldReader, paragraphs)) return 0;
  CountingWriter cw(writer);
  if (!serializeHistoryEnk3(paragraphs, cw)) return 0;
  return cw.written();
}

// ---------------------------------------------------------------------------
// SaveStore implementation
// ---------------------------------------------------------------------------

void SaveStore::init(std::string saveFilePath, uint32_t storyHash) {
  _saveFilePath = std::move(saveFilePath);
  _storyHash = storyHash;
  _loadedFormat = SaveFormat::Unknown;
  clearMainProgress();
  _checkpoints.clear();
  _checkpoints.shrink_to_fit();
}

void SaveStore::clearMainProgress() {
  _hasMainProgress = false;
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = 0;
  _mainStreamFn = nullptr;
  _borrowedMainHistoryDeque = nullptr;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _mainHistory.clear();
  _mainHistory.shrink_to_fit();
}

bool SaveStore::load(const FileSystemOps& fs) {
  if (_saveFilePath.empty() || !fs.fileExists || !fs.readStream) return false;

  std::string tmpPath = _saveFilePath + ".tmp";
  if (!fs.fileExists(_saveFilePath.c_str())) {
    if (fs.fileExists(tmpPath.c_str())) {
      if (!fs.renameFile || !fs.renameFile(tmpPath.c_str(), _saveFilePath.c_str())) {
        return false;
      }
    } else {
      return false;
    }
  } else if (fs.fileExists(tmpPath.c_str()) && fs.deleteFile) {
    fs.deleteFile(tmpPath.c_str());
  }

  clearMainProgress();
  _checkpoints.clear();
  _loadedFormat = SaveFormat::Unknown;

  return fs.readStream(_saveFilePath.c_str(), [&](IReader& reader) -> bool {
    size_t fileSize = reader.size();
    if (fileSize < 8) return false;

    uint32_t magic = 0;
    uint32_t fileStoryHash = 0;
    if (!readU32(reader, magic) || !readU32(reader, fileStoryHash)) return false;

    if (_storyHash != 0 && fileStoryHash != _storyHash) return false;

    if (magic == MAGIC_ENK1) {
      _loadedFormat = SaveFormat::Enk1;
      uint32_t snapSize = 0;
      if (!readU32(reader, snapSize) || snapSize > kMaxSaneSnapshotBytes) return false;
      if (snapSize > 0) {
        _mainSnapshot.resize(snapSize);
        if (reader.read(_mainSnapshot.data(), snapSize) != snapSize) return false;
        _hasMainProgress = true;
        deserializeHistoryEnk2AsParagraphs(reader, _mainHistory);
      }
      return _hasMainProgress;
    }

    if (magic != MAGIC_ENK2 && magic != MAGIC_ENK3) return false;
    const SaveFormat fmt = (magic == MAGIC_ENK3) ? SaveFormat::Enk3 : SaveFormat::Enk2;
    _loadedFormat = fmt;

    uint8_t hasMain = 0;
    if (!readU8(reader, hasMain)) return false;
    _hasMainProgress = (hasMain != 0);

    if (_hasMainProgress) {
      uint32_t snapSize = 0;
      if (!readU32(reader, snapSize) || snapSize > kMaxSaneSnapshotBytes) return false;
      _mainSnapshot.resize(snapSize);
      if (snapSize > 0 && reader.read(_mainSnapshot.data(), snapSize) != snapSize) return false;
      bool histOk = (fmt == SaveFormat::Enk3)
                        ? deserializeHistoryEnk3(reader, _mainHistory)
                        : deserializeHistoryEnk2AsParagraphs(reader, _mainHistory);
      if (!histOk) return false;
    }

    if (reader.tell() + 2 <= fileSize) {
      uint16_t cpCount = 0;
      if (readU16(reader, cpCount)) {
        if (cpCount > kMaxSaneCheckpoints) cpCount = kMaxSaneCheckpoints;
        _checkpoints.reserve(cpCount);
        for (uint16_t i = 0; i < cpCount; ++i) {
          uint16_t titleLen = 0;
          if (!readU16(reader, titleLen) || titleLen > kMaxSaneTitleLen) break;
          std::string title;
          if (titleLen > 0) {
            title.resize(titleLen);
            if (reader.read(&title[0], titleLen) != titleLen) break;
          }
          uint32_t snapLen = 0;
          if (!readU32(reader, snapLen) || snapLen > kMaxSaneSnapshotBytes) break;
          size_t snapOffset = reader.tell();
          if (snapOffset + snapLen > fileSize || !reader.seek(snapOffset + snapLen)) break;

          bool skipped = (fmt == SaveFormat::Enk3) ? skipHistoryEnk3(reader) : skipHistoryEnk2(reader);
          if (!skipped) break;

          SaveCheckpoint cp;
          cp.title = std::move(title);
          cp.fileOffset = snapOffset;
          cp.snapshotLen = snapLen;
          cp.diskFormat = fmt;
          _checkpoints.push_back(std::move(cp));
        }
      }
    }

    return true;
  });
}

bool SaveStore::writeData(IWriter& writer, IReader* oldReader,
                          std::vector<size_t>* outNewOffsets) {
  CountingWriter cw(writer);

  if (!writeU32(cw, MAGIC_ENK3)) return false;
  if (!writeU32(cw, _storyHash)) return false;

  // Section 1: Main progress
  if (!writeU8(cw, _hasMainProgress ? 1u : 0u)) return false;
  if (_hasMainProgress) {
    uint32_t snapLen = static_cast<uint32_t>(
        _mainStreamFn ? _borrowedMainSnapLen
                      : (_borrowedMainSnapshot ? _borrowedMainSnapLen : _mainSnapshot.size()));
    if (!writeU32(cw, snapLen)) return false;
    if (snapLen > 0) {
      if (_mainStreamFn) {
        size_t written = _mainStreamFn(cw);
        if (written != snapLen) return false;
      } else {
        const uint8_t* ptr = _borrowedMainSnapshot ? _borrowedMainSnapshot : _mainSnapshot.data();
        if (!cw.write(ptr, snapLen)) return false;
      }
    }
    bool histOk = _borrowedMainHistoryDeque
                      ? serializeHistoryEnk3(*_borrowedMainHistoryDeque, cw)
                      : serializeHistoryEnk3(_mainHistory, cw);
    if (!histOk) return false;
  }

  // Section 2: Checkpoints
  uint16_t cpCount = static_cast<uint16_t>(
      std::min<size_t>(_checkpoints.size(), kMaxSaneCheckpoints));
  if (!writeU16(cw, cpCount)) return false;
  if (outNewOffsets) {
    outNewOffsets->clear();
    outNewOffsets->reserve(cpCount);
  }

  for (uint16_t i = 0; i < cpCount; ++i) {
    auto& cp = _checkpoints[i];
    uint16_t titleLen = static_cast<uint16_t>(
        std::min<size_t>(cp.title.size(), kMaxSaneTitleLen));
    if (!writeU16(cw, titleLen)) return false;
    if (titleLen > 0 && !cw.write(cp.title.data(), titleLen)) return false;

    uint32_t snapLen = static_cast<uint32_t>(
        cp.streamFn ? cp.snapshotLen
                    : (cp.borrowedSnapshot ? cp.snapshotLen
                                           : (!cp.snapshotData.empty() ? cp.snapshotData.size()
                                                                       : cp.snapshotLen)));
    if (!writeU32(cw, snapLen)) return false;

    size_t newOffset = cw.written();
    if (cp.streamFn) {
      if (cp.streamFn(cw) != snapLen) return false;
    } else if (cp.borrowedSnapshot) {
      if (snapLen > 0 && !cw.write(cp.borrowedSnapshot, snapLen)) return false;
    } else if (!cp.snapshotData.empty()) {
      if (!cw.write(cp.snapshotData.data(), snapLen)) return false;
    } else if (oldReader && cp.fileOffset > 0 && snapLen > 0) {
      if (!oldReader->seek(cp.fileOffset)) return false;
      size_t copied = 0;
      if (!streamCopyBytes(*oldReader, snapLen, cw, copied) || copied != snapLen) return false;
    } else if (snapLen > 0) {
      return false;
    }

    size_t oldFileOffset = cp.fileOffset;
    if (outNewOffsets) {
      outNewOffsets->push_back(newOffset);
    } else {
      cp.fileOffset = newOffset;
    }
    cp.snapshotLen = snapLen;

    if (cp.borrowedHistoryDeque) {
      if (!serializeHistoryEnk3(*cp.borrowedHistoryDeque, cw)) return false;
    } else if (cp.borrowedHistoryVec) {
      if (!serializeHistoryEnk3(*cp.borrowedHistoryVec, cw)) return false;
    } else if (!cp.history.empty()) {
      if (!serializeHistoryEnk3(cp.history, cw)) return false;
    } else if (oldReader && oldFileOffset > 0) {
      size_t oldHistOffset = oldFileOffset + snapLen;
      size_t copied = (cp.diskFormat == SaveFormat::Enk3)
                          ? copyHistoryBytesEnk3(*oldReader, oldHistOffset, cw)
                          : convertHistoryEnk2ToEnk3(*oldReader, oldHistOffset, cw);
      if (copied == 0) return false;
    } else {
      if (!writeU16(cw, 0)) return false;
    }
  }

  return true;
}

bool SaveStore::write(const FileSystemOps& fs) {
  if (_saveFilePath.empty() || !fs.writeStream || !fs.fileExists || !fs.renameFile || !fs.deleteFile) {
    return false;
  }

  auto cleanupTransient = [&](bool dropUnpersisted) {
    for (auto& cp : _checkpoints) {
      cp.borrowedSnapshot = nullptr;
      cp.streamFn = nullptr;
      cp.borrowedHistoryDeque = nullptr;
      cp.borrowedHistoryVec = nullptr;
      if (!dropUnpersisted) {
        cp.snapshotData.clear();
        cp.snapshotData.shrink_to_fit();
        cp.history.clear();
        cp.history.shrink_to_fit();
        cp.diskFormat = SaveFormat::Enk3;
      }
    }
    if (dropUnpersisted) {
      _checkpoints.erase(
          std::remove_if(_checkpoints.begin(), _checkpoints.end(),
                         [](const SaveCheckpoint& cp) {
                           return cp.snapshotData.empty() && cp.fileOffset == 0;
                         }),
          _checkpoints.end());
    }
    _borrowedMainSnapshot = nullptr;
    _borrowedMainSnapLen = 0;
    _mainStreamFn = nullptr;
    _borrowedMainHistoryDeque = nullptr;
  };

  bool hasDiskCheckpoints = false;
  for (const auto& cp : _checkpoints) {
    bool hasNewSnap = (cp.streamFn != nullptr) || (cp.borrowedSnapshot != nullptr) ||
                      !cp.snapshotData.empty();
    if (!hasNewSnap && cp.fileOffset > 0 && cp.snapshotLen > 0) {
      hasDiskCheckpoints = true;
      break;
    }
  }

  std::vector<size_t> newOffsets;
  std::string tmpPath = _saveFilePath + ".tmp";
  bool exists = fs.fileExists(_saveFilePath.c_str());

  bool ok = false;
  if (exists && hasDiskCheckpoints && fs.readStream) {
    ok = fs.readStream(_saveFilePath.c_str(), [&](IReader& oldReader) -> bool {
      return fs.writeStream(tmpPath.c_str(), [&](IWriter& writer) -> bool {
        return writeData(writer, &oldReader, &newOffsets);
      });
    });
  } else {
    ok = fs.writeStream(tmpPath.c_str(), [&](IWriter& writer) -> bool {
      return writeData(writer, nullptr, &newOffsets);
    });
  }

  if (!ok) {
    fs.deleteFile(tmpPath.c_str());
    cleanupTransient(true);
    return false;
  }

  if (exists) {
    fs.deleteFile(_saveFilePath.c_str());
  }
  if (!fs.renameFile(tmpPath.c_str(), _saveFilePath.c_str())) {
    cleanupTransient(true);
    return false;
  }

  for (size_t i = 0; i < _checkpoints.size() && i < newOffsets.size(); ++i) {
    _checkpoints[i].fileOffset = newOffsets[i];
  }
  _loadedFormat = SaveFormat::Enk3;
  cleanupTransient(false);
  return true;
}

void SaveStore::setMainProgress(const uint8_t* snapData, size_t snapLen,
                                std::vector<Paragraph> history, bool borrowSnapshot) {
  if (!snapData || snapLen == 0) return;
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
  _borrowedMainHistoryDeque = nullptr;
  _mainHistory = std::move(history);
  _hasMainProgress = true;
}

void SaveStore::setMainProgressStreaming(size_t snapLen,
                                         const std::deque<Paragraph>& borrowedHistory,
                                         SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn) return;
  _hasMainProgress = true;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = snapLen;
  _mainStreamFn = std::move(streamFn);
  _mainHistory.clear();
  _mainHistory.shrink_to_fit();
  _borrowedMainHistoryDeque = &borrowedHistory;
}

void SaveStore::setMainProgressStreaming(size_t snapLen, std::vector<Paragraph> history,
                                         SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn) return;
  _hasMainProgress = true;
  _mainSnapshot.clear();
  _mainSnapshot.shrink_to_fit();
  _borrowedMainSnapshot = nullptr;
  _borrowedMainSnapLen = snapLen;
  _mainStreamFn = std::move(streamFn);
  _borrowedMainHistoryDeque = nullptr;
  _mainHistory = std::move(history);
}

void SaveStore::setCheckpoint(const std::string& title, const uint8_t* snapData, size_t snapLen,
                              const std::vector<Paragraph>& history, bool borrowSnapshot) {
  if (!snapData || snapLen == 0) return;
  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }
  SaveCheckpoint cp;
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

void SaveStore::setCheckpointBorrowed(const std::string& title, size_t snapLen,
                                      const std::deque<Paragraph>& borrowedHistory,
                                      SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn) return;
  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }
  SaveCheckpoint cp;
  cp.title = title;
  cp.snapshotLen = snapLen;
  cp.streamFn = std::move(streamFn);
  if (title.empty()) {
    cp.borrowedHistoryDeque = &borrowedHistory;
  }
  _checkpoints.push_back(std::move(cp));
}

void SaveStore::setCheckpointBorrowed(const std::string& title, size_t snapLen,
                                      const std::vector<Paragraph>& borrowedHistory,
                                      SnapshotStreamFn streamFn) {
  if (snapLen == 0 || !streamFn) return;
  for (auto it = _checkpoints.begin(); it != _checkpoints.end(); ++it) {
    if (it->title == title) {
      _checkpoints.erase(it);
      break;
    }
  }
  SaveCheckpoint cp;
  cp.title = title;
  cp.snapshotLen = snapLen;
  cp.streamFn = std::move(streamFn);
  if (title.empty()) {
    cp.borrowedHistoryVec = &borrowedHistory;
  }
  _checkpoints.push_back(std::move(cp));
}

bool SaveStore::hasUnnamedCheckpoint() const { return unnamedCheckpointIndex() >= 0; }

int SaveStore::unnamedCheckpointIndex() const {
  for (int i = static_cast<int>(_checkpoints.size()) - 1; i >= 0; --i) {
    if (_checkpoints[i].title.empty()) return i;
  }
  return -1;
}

bool SaveStore::hasNamedCheckpoints() const {
  for (const auto& cp : _checkpoints) {
    if (!cp.title.empty()) return true;
  }
  return false;
}

void SaveStore::namedCheckpoints(std::vector<std::pair<size_t, std::string>>& outNamed) const {
  outNamed.clear();
  for (size_t i = 0; i < _checkpoints.size(); ++i) {
    if (!_checkpoints[i].title.empty()) {
      outNamed.emplace_back(i, _checkpoints[i].title);
    }
  }
}

bool SaveStore::takeMainProgress(std::vector<uint8_t>& outSnapshot,
                                 std::vector<Paragraph>& outHistory) {
  outSnapshot.clear();
  outHistory.clear();
  if (!_hasMainProgress) return false;
  if (_borrowedMainSnapshot && _borrowedMainSnapLen > 0) {
    outSnapshot.assign(_borrowedMainSnapshot, _borrowedMainSnapshot + _borrowedMainSnapLen);
  } else if (!_mainSnapshot.empty()) {
    outSnapshot = std::move(_mainSnapshot);
  } else {
    return false;
  }
  outHistory = std::move(_mainHistory);
  clearMainProgress();
  return true;
}

bool SaveStore::loadCheckpointAndPrune(size_t index, const FileSystemOps& fs,
                                       std::vector<uint8_t>& outSnapshot,
                                       std::vector<Paragraph>& outHistory) {
  outSnapshot.clear();
  outHistory.clear();
  if (index >= _checkpoints.size()) return false;

  const auto& cp = _checkpoints[index];
  if (!cp.snapshotData.empty()) {
    outSnapshot = cp.snapshotData;
    if (!cp.history.empty()) {
      outHistory = cp.history;
    } else if (cp.borrowedHistoryVec) {
      outHistory = *cp.borrowedHistoryVec;
    } else if (cp.borrowedHistoryDeque) {
      outHistory.assign(cp.borrowedHistoryDeque->begin(), cp.borrowedHistoryDeque->end());
    }
  } else if (cp.fileOffset > 0 && cp.snapshotLen > 0 && fs.readStream) {
    if (cp.snapshotLen > kMaxSaneSnapshotBytes) return false;
    bool loaded = false;
    size_t offset = cp.fileOffset;
    size_t snapLen = cp.snapshotLen;
    SaveFormat fmt = cp.diskFormat;
    fs.readStream(_saveFilePath.c_str(), [&](IReader& reader) -> bool {
      if (!reader.seek(offset)) return false;
      outSnapshot.resize(snapLen);
      if (reader.read(outSnapshot.data(), snapLen) != snapLen) {
        outSnapshot.clear();
        return false;
      }
      // History immediately follows snapshot bytes on disk.
      bool histOk = (fmt == SaveFormat::Enk3)
                        ? deserializeHistoryEnk3(reader, outHistory)
                        : deserializeHistoryEnk2AsParagraphs(reader, outHistory);
      if (!histOk) outHistory.clear();
      loaded = true;
      return true;
    });
    if (!loaded) return false;
  } else {
    return false;
  }

  clearMainProgress();
  if (index + 1 < _checkpoints.size()) {
    _checkpoints.erase(_checkpoints.begin() + static_cast<ptrdiff_t>(index + 1),
                       _checkpoints.end());
    _checkpoints.shrink_to_fit();
  }
  return true;
}

void SaveStore::clearAll(const FileSystemOps& fs) {
  clearMainProgress();
  _checkpoints.clear();
  _checkpoints.shrink_to_fit();
  _loadedFormat = SaveFormat::Unknown;
  if (!_saveFilePath.empty() && fs.fileExists && fs.deleteFile) {
    if (fs.fileExists(_saveFilePath.c_str())) {
      fs.deleteFile(_saveFilePath.c_str());
    }
    std::string tmpPath = _saveFilePath + ".tmp";
    if (fs.fileExists(tmpPath.c_str())) {
      fs.deleteFile(tmpPath.c_str());
    }
  }
}

}  // namespace eenk
