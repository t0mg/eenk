#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "GfxRenderer.h"
#include "hal/IStorage.h"
#include "InkDisplayManager.h"

class InkStoryManager;

using SnapshotStreamFn = std::function<size_t(class IFileWriter&)>;

struct CheckpointEntry {
  std::string title; // "" for unnamed checkpoint, non-empty for named milestone
  std::vector<uint8_t> snapshotData; // In-memory snapshot payload (cleared once persisted to disk)
  const uint8_t *borrowedSnapshot = nullptr; // Non-owning pointer to snapshot payload while writing
  SnapshotStreamFn streamFn = nullptr; // Streaming snapshot callback while writing
  std::deque<WrappedLine> history;
  // Non-owning history during write (zero-copy save): points at display history
  // which must stay alive until writeSaveFile completes. Cleared after write;
  // persisted checkpoints are disk-backed (history empty in RAM, loaded from SD
  // on demand during restoreCheckpoint).
  const std::deque<WrappedLine> *borrowedHistory = nullptr;

  // On-disk location in save file when snapshotData is empty
  size_t fileOffset = 0;
  size_t snapshotLen = 0;

  CheckpointEntry() = default;
  CheckpointEntry(std::string t, std::vector<uint8_t> snap, std::deque<WrappedLine> hist)
      : title(std::move(t)), snapshotData(std::move(snap)), borrowedSnapshot(nullptr), history(std::move(hist)) {}
  CheckpointEntry(const CheckpointEntry &) = default;
  CheckpointEntry(CheckpointEntry &&) noexcept = default;
  CheckpointEntry &operator=(const CheckpointEntry &) = default;
  CheckpointEntry &operator=(CheckpointEntry &&) noexcept = default;
};

class StorySaveManager {
public:
  static constexpr uint32_t MAGIC_ENK1 = 0x314B4E45; // "ENK1"
  static constexpr uint32_t MAGIC_ENK2 = 0x324B4E45; // "ENK2"

  StorySaveManager();
  ~StorySaveManager();

  void init(const std::string &saveFilePath, uint32_t storyHash);

  const std::string &getSaveFilePath() const { return _saveFilePath; }
  uint32_t getStoryHash() const { return _storyHash; }

  // Load save file from storage (supports ENK2 and backward-compat ENK1)
  bool loadSaveFile(IStorage &storage, InkStoryManager *storyMgr = nullptr);

  // Write ENK2 save file to storage
  bool writeSaveFile(IStorage &storage);

  // Main progress management
  bool hasMainProgress() const { return _hasMainProgress; }
  void saveMainProgress(const uint8_t *snapData, size_t snapLen,
                        const std::deque<WrappedLine> &history,
                        bool borrowSnapshot = false);
  void saveMainProgressStreaming(size_t snapLen,
                                 const std::deque<WrappedLine> &history,
                                 SnapshotStreamFn streamFn);
  void saveMainProgressStreaming(size_t snapLen,
                                 std::deque<WrappedLine> &&history,
                                 SnapshotStreamFn streamFn);
  void saveMainProgressStreaming(size_t snapLen,
                                 std::vector<uint8_t> &&serializedHistory,
                                 SnapshotStreamFn streamFn);
  void clearMainProgress();
  bool restoreMainProgress(InkStoryManager &story, InkDisplayManager &display,
                           IStorage *storage = nullptr);

  // Checkpoint management (universal key rule: title is the key)
  void saveCheckpoint(const std::string &title, const uint8_t *snapData,
                      size_t snapLen, const std::deque<WrappedLine> &history,
                      bool borrowSnapshot = false);
  void saveCheckpointStreaming(const std::string &title, size_t snapLen,
                               const std::deque<WrappedLine> &history,
                               SnapshotStreamFn streamFn);
  // Zero-copy variant: borrows history (no deque duplication) during the
  // immediate writeSaveFile(). Caller must keep `history` alive until write
  // completes. After a successful write the entry becomes disk-backed (no RAM
  // history). Prefer over saveCheckpointStreaming on memory-constrained devices.
  void saveCheckpointBorrowed(const std::string &title, size_t snapLen,
                              const std::deque<WrappedLine> &history,
                              SnapshotStreamFn streamFn);

  bool hasUnnamedCheckpoint() const;
  int getUnnamedCheckpointIndex() const;

  bool hasNamedCheckpoints() const;
  void getNamedCheckpoints(
      std::vector<std::pair<size_t, std::string>> &outNamed) const;

  bool restoreCheckpoint(size_t index, InkStoryManager &story,
                         InkDisplayManager &display,
                         IStorage *storage = nullptr);

  // Restart / wipe
  void clearAll(IStorage &storage);

  // Accessors
  const std::vector<CheckpointEntry> &getCheckpoints() const {
    return _checkpoints;
  }
  const std::vector<uint8_t> &getMainSnapshot() const {
    return _mainSnapshot;
  }
  const std::deque<WrappedLine> &getMainHistory() const { return _mainHistory; }

  // Serialization helpers (public for testing/utilities)
  static bool serializeHistory(const std::deque<WrappedLine> &history,
                               class IFileWriter &writer);
  static void serializeHistory(const std::deque<WrappedLine> &history,
                               std::vector<uint8_t> &out);
  static bool deserializeHistory(class IFileReader &reader,
                                 std::deque<WrappedLine> &out,
                                 InkStoryManager *storyMgr = nullptr);
  static bool deserializeHistory(const uint8_t *&ptr, size_t &remaining,
                                 std::deque<WrappedLine> &out,
                                 InkStoryManager *storyMgr = nullptr);

private:
  static constexpr size_t kMaxSaneSnapshotBytes = 8u * 1024u * 1024u;
  static constexpr uint16_t kMaxSaneTitleLen = 512;

  bool writeSaveData(class IFileWriter &writer, class IFileReader *oldReader,
                     std::vector<size_t> *outNewOffsets = nullptr);
  // Skip a serialized history in a reader without allocating (for disk-backed
  // checkpoint loads). Returns false on truncation.
  static bool skipHistory(class IFileReader &reader);
  // Stream-copy a serialized history from oldReader (at historyOffset) to
  // writer without materializing a deque (for truncation / rewrite persists).
  // Returns bytes copied, or 0 on failure (empty history is 2 bytes, so 0
  // unambiguously means failure).
  static size_t copyHistoryBytes(class IFileReader &oldReader,
                                 size_t historyOffset,
                                 class IFileWriter &writer);
  // Load a disk-backed checkpoint history on demand (historyOffset =
  // fileOffset + snapshotLen). Returns false on truncation.
  static bool loadCheckpointHistoryFromDisk(
      IStorage &storage, const std::string &savePath, size_t historyOffset,
      std::deque<WrappedLine> &out, InkStoryManager *storyMgr);

  std::string _saveFilePath;
  uint32_t _storyHash = 0;

  bool _hasMainProgress = false;
  std::vector<uint8_t> _mainSnapshot;
  const uint8_t *_borrowedMainSnapshot = nullptr;
  size_t _borrowedMainSnapLen = 0;
  SnapshotStreamFn _mainStreamFn = nullptr;
  std::deque<WrappedLine> _mainHistory;
  std::vector<uint8_t> _mainHistorySerialized;

  std::vector<CheckpointEntry> _checkpoints;
};
