#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "EenkIo.h"
#include "EenkMarkup.h"

namespace eenk {

static constexpr uint32_t MAGIC_ENK1 = 0x314B4E45u;  // "ENK1"
static constexpr uint32_t MAGIC_ENK2 = 0x324B4E45u;  // "ENK2"
static constexpr uint32_t MAGIC_ENK3 = 0x334B4E45u;  // "ENK3"

enum class SaveFormat : uint8_t {
  Unknown = 0,
  Enk1 = 1,
  Enk2 = 2,
  Enk3 = 3,
};

// Sanity bounds against corrupt save files (safe under -fno-exceptions).
static constexpr size_t kMaxSaneSnapshotBytes = 8u * 1024u * 1024u;
static constexpr uint16_t kMaxSaneTitleLen = 512;
static constexpr uint16_t kMaxSaneParagraphs = 4096;
static constexpr uint16_t kMaxSaneRunsPerParagraph = 512;
static constexpr uint16_t kMaxSaneRunTextLen = 32768;
static constexpr uint16_t kMaxSaneImagePathLen = 512;
static constexpr uint16_t kMaxSaneCheckpoints = 512;

// ---------------------------------------------------------------------------
// Low-level ENK2 / ENK3 history stream codecs (freestanding, zero-copy skip/copy)
// ---------------------------------------------------------------------------

// Serialize logical styled paragraphs in ENK3 binary format.
bool serializeHistoryEnk3(const std::vector<Paragraph>& history, IWriter& writer);
bool serializeHistoryEnk3(const std::deque<Paragraph>& history, IWriter& writer);

// Deserialize ENK3 history into logical paragraphs.
bool deserializeHistoryEnk3(IReader& reader, std::vector<Paragraph>& out);
bool deserializeHistoryEnk3(const uint8_t*& ptr, size_t& remaining, std::vector<Paragraph>& out);

// Deserialize ENK2 wrapped-line history into logical paragraphs (joining wrapped
// lines up to endOfParagraph for seamless one-way ENK2 -> ENK3 migration).
bool deserializeHistoryEnk2AsParagraphs(IReader& reader, std::vector<Paragraph>& out);

// Skip a serialized history block without allocating (for disk-backed checkpoints).
bool skipHistoryEnk2(IReader& reader);
bool skipHistoryEnk3(IReader& reader);

// Stream-copy raw history bytes from oldReader[historyOffset] to writer without
// materializing a container. Returns bytes copied, or 0 on failure.
size_t copyHistoryBytesEnk2(IReader& oldReader, size_t historyOffset, IWriter& writer);
size_t copyHistoryBytesEnk3(IReader& oldReader, size_t historyOffset, IWriter& writer);

// Convert an on-disk ENK2 history block into ENK3 bytes written to writer.
// Returns bytes written, or 0 on failure.
size_t convertHistoryEnk2ToEnk3(IReader& oldReader, size_t historyOffset, IWriter& writer);

// ---------------------------------------------------------------------------
// High-level freestanding ENK3 SaveStore (reads ENK1/ENK2/ENK3, writes ENK3)
// ---------------------------------------------------------------------------

struct SaveCheckpoint {
  std::string title;  // "" for unnamed checkpoint; non-empty for chapter/milestone
  std::vector<uint8_t> snapshotData;
  const uint8_t* borrowedSnapshot = nullptr;
  SnapshotStreamFn streamFn = nullptr;

  std::vector<Paragraph> history;
  const std::deque<Paragraph>* borrowedHistoryDeque = nullptr;
  const std::vector<Paragraph>* borrowedHistoryVec = nullptr;

  // On-disk location when disk-backed (snapshotData empty).
  size_t fileOffset = 0;
  size_t snapshotLen = 0;
  SaveFormat diskFormat = SaveFormat::Enk3;
};

class SaveStore {
 public:
  SaveStore() = default;

  void init(std::string saveFilePath, uint32_t storyHash);

  const std::string& saveFilePath() const { return _saveFilePath; }
  uint32_t storyHash() const { return _storyHash; }
  SaveFormat lastLoadedFormat() const { return _loadedFormat; }

  // Load save metadata + main progress from storage (supports ENK1, ENK2, ENK3).
  // Checkpoints remain disk-backed until restored.
  bool load(const FileSystemOps& fs);

  // Atomically write ENK3 save file via `<path>.tmp` + rename.
  bool write(const FileSystemOps& fs);

  // Main progress mutators
  bool hasMainProgress() const { return _hasMainProgress; }
  void setMainProgress(const uint8_t* snapData, size_t snapLen, std::vector<Paragraph> history,
                       bool borrowSnapshot = false);
  void setMainProgressStreaming(size_t snapLen, const std::deque<Paragraph>& borrowedHistory,
                                SnapshotStreamFn streamFn);
  void setMainProgressStreaming(size_t snapLen, std::vector<Paragraph> history,
                                SnapshotStreamFn streamFn);
  void clearMainProgress();

  // Checkpoint mutators (title is the deduplication key; named milestones drop history)
  void setCheckpoint(const std::string& title, const uint8_t* snapData, size_t snapLen,
                     const std::vector<Paragraph>& history, bool borrowSnapshot = false);
  void setCheckpointBorrowed(const std::string& title, size_t snapLen,
                             const std::deque<Paragraph>& borrowedHistory,
                             SnapshotStreamFn streamFn);
  void setCheckpointBorrowed(const std::string& title, size_t snapLen,
                             const std::vector<Paragraph>& borrowedHistory,
                             SnapshotStreamFn streamFn);

  bool hasUnnamedCheckpoint() const;
  int unnamedCheckpointIndex() const;
  bool hasNamedCheckpoints() const;
  void namedCheckpoints(std::vector<std::pair<size_t, std::string>>& outNamed) const;

  // Read snapshot + history for main progress (consumes main progress buffer on success).
  bool takeMainProgress(std::vector<uint8_t>& outSnapshot, std::vector<Paragraph>& outHistory);

  // Read snapshot + history for checkpoint[index] (loading from disk if needed)
  // and prune checkpoints chronologically after index.
  bool loadCheckpointAndPrune(size_t index, const FileSystemOps& fs,
                              std::vector<uint8_t>& outSnapshot,
                              std::vector<Paragraph>& outHistory);

  void clearAll(const FileSystemOps& fs);

  const std::vector<SaveCheckpoint>& checkpoints() const { return _checkpoints; }
  const std::vector<uint8_t>& mainSnapshot() const { return _mainSnapshot; }
  const std::vector<Paragraph>& mainHistory() const { return _mainHistory; }

 private:
  bool writeData(IWriter& writer, IReader* oldReader, std::vector<size_t>* outNewOffsets);

  std::string _saveFilePath;
  uint32_t _storyHash = 0;
  SaveFormat _loadedFormat = SaveFormat::Unknown;

  bool _hasMainProgress = false;
  std::vector<uint8_t> _mainSnapshot;
  const uint8_t* _borrowedMainSnapshot = nullptr;
  size_t _borrowedMainSnapLen = 0;
  SnapshotStreamFn _mainStreamFn = nullptr;
  std::vector<Paragraph> _mainHistory;
  const std::deque<Paragraph>* _borrowedMainHistoryDeque = nullptr;

  std::vector<SaveCheckpoint> _checkpoints;
};

}  // namespace eenk
