#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "GfxRenderer.h"
#include "hal/IStorage.h"
#include "InkDisplayManager.h"
#include <eenk/EenkSave.h>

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
  eenk::SaveFormat diskFormat = eenk::SaveFormat::Enk2;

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
  static constexpr uint32_t MAGIC_ENK1 = eenk::MAGIC_ENK1; // "ENK1"
  static constexpr uint32_t MAGIC_ENK2 = eenk::MAGIC_ENK2; // "ENK2"
  static constexpr uint32_t MAGIC_ENK3 = eenk::MAGIC_ENK3; // "ENK3"

  // ESP32-C3 (no PSRAM) keeps writing ENK2 for minimal RAM overhead.
  // ESP32-S3 (BOARD_HAS_PSRAM) and desktop native write ENK3 (styled logical
  // paragraphs, shared with CrossPlay). All targets read ENK1, ENK2, and ENK3.
  static constexpr eenk::SaveFormat defaultWriteFormat() {
#if defined(BOARD_HAS_PSRAM) || defined(PLATFORM_NATIVE)
    return eenk::SaveFormat::Enk3;
#else
    return eenk::SaveFormat::Enk2;
#endif
  }

  StorySaveManager();
  ~StorySaveManager();

  void init(const std::string &saveFilePath, uint32_t storyHash);

  void setWriteFormat(eenk::SaveFormat fmt) { _writeFormat = fmt; }
  eenk::SaveFormat getWriteFormat() const { return _writeFormat; }
  eenk::SaveFormat getLastLoadedFormat() const { return _loadedFormat; }

  const std::string &getSaveFilePath() const { return _saveFilePath; }
  uint32_t getStoryHash() const { return _storyHash; }

  // Load save file from storage (supports ENK3, ENK2, and backward-compat ENK1)
  bool loadSaveFile(IStorage &storage, InkStoryManager *storyMgr = nullptr);

  // Write save file to storage (ENK3 on PSRAM/native, ENK2 on ESP32-C3)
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
                               class IFileWriter &writer,
                               eenk::SaveFormat fmt = defaultWriteFormat());
  static void serializeHistory(const std::deque<WrappedLine> &history,
                               std::vector<uint8_t> &out,
                               eenk::SaveFormat fmt = defaultWriteFormat());
  static bool deserializeHistory(class IFileReader &reader,
                                 std::deque<WrappedLine> &out,
                                 InkStoryManager *storyMgr = nullptr,
                                 eenk::SaveFormat fmt = eenk::SaveFormat::Enk2);
  static bool deserializeHistory(const uint8_t *&ptr, size_t &remaining,
                                 std::deque<WrappedLine> &out,
                                 InkStoryManager *storyMgr = nullptr,
                                 eenk::SaveFormat fmt = eenk::SaveFormat::Enk2);

  static std::vector<eenk::Paragraph> wrappedLinesToParagraphs(
      const std::deque<WrappedLine> &history);

private:
  static constexpr size_t kMaxSaneSnapshotBytes = eenk::kMaxSaneSnapshotBytes;
  static constexpr uint16_t kMaxSaneTitleLen = eenk::kMaxSaneTitleLen;

  bool writeSaveData(class IFileWriter &writer, class IFileReader *oldReader,
                     std::vector<size_t> *outNewOffsets = nullptr);
  static bool skipHistory(class IFileReader &reader, eenk::SaveFormat fmt);
  static size_t copyHistoryBytes(class IFileReader &oldReader,
                                 size_t historyOffset,
                                 eenk::SaveFormat srcFmt,
                                 eenk::SaveFormat dstFmt,
                                 class IFileWriter &writer);
  static bool loadCheckpointHistoryFromDisk(
      IStorage &storage, const std::string &savePath, size_t historyOffset,
      eenk::SaveFormat fmt, std::deque<WrappedLine> &out,
      InkStoryManager *storyMgr);

  std::string _saveFilePath;
  uint32_t _storyHash = 0;
  eenk::SaveFormat _writeFormat = defaultWriteFormat();
  eenk::SaveFormat _loadedFormat = eenk::SaveFormat::Unknown;

  bool _hasMainProgress = false;
  std::vector<uint8_t> _mainSnapshot;
  const uint8_t *_borrowedMainSnapshot = nullptr;
  size_t _borrowedMainSnapLen = 0;
  SnapshotStreamFn _mainStreamFn = nullptr;
  std::deque<WrappedLine> _mainHistory;
  eenk::SaveFormat _mainHistoryFormat = eenk::SaveFormat::Enk2;
  std::vector<uint8_t> _mainHistorySerialized;
  eenk::SaveFormat _mainHistorySerializedFormat = defaultWriteFormat();

  std::vector<CheckpointEntry> _checkpoints;
};
