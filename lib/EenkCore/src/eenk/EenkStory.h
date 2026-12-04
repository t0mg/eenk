#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "EenkIo.h"
#include "EenkMarkup.h"
#include "EenkMeta.h"

namespace eenk {

struct ChoiceInfo {
  std::string rawText;
  std::vector<StyledRun> runs;
};

struct TurnResult {
  std::vector<Paragraph> paragraphs;
  std::vector<ChoiceInfo> choices;
  bool storyEnded = false;
  bool runtimeError = false;
  std::string errorMessage;
};

struct ChooseResult {
  bool ok = false;
  bool hasCheckpointTag = false;
  std::string checkpointTitle;
  bool runtimeError = false;
  std::string errorMessage;
};

// Freestanding wrapper around the inkcpp runtime.
// Caller owns the story binary buffer (PSRAM, flash mmap, or heap); StoryRunner
// holds a non-owning view of it until unload() or destruction.
class StoryRunner {
 public:
  StoryRunner();
  ~StoryRunner();

  StoryRunner(const StoryRunner&) = delete;
  StoryRunner& operator=(const StoryRunner&) = delete;

  // Load a compiled .bin story from caller-owned memory. Strips optional
  // 128-byte eenk StoryMetadata header into outMeta and creates a fresh runner.
  bool loadFromBuffer(const uint8_t* data, size_t size, StoryMetadata& outMeta,
                      uint32_t rngSeed = 1337);

  void unload();
  bool isLoaded() const;
  bool hasRunner() const;

  void resetRunner();
  bool createFreshRunner(uint32_t rngSeed);

  // Snapshot serialization / deserialization (zero-exception, setjmp-guarded).
  size_t computeSnapshotSize() const;
  size_t streamSnapshotTo(IWriter& writer);
  bool createSnapshotBytes(std::vector<uint8_t>& out);
  bool loadSnapshot(const uint8_t* data, size_t length);

  // Execute narrative until choices appear or the story ends.
  // If onCheckpoint is supplied, it is invoked at the exact line where a
  // # CHECKPOINT / # CHAPTER tag appears (after appending that line to
  // out.paragraphs) so callers can snapshot the exact runner state mid-turn.
  void stepTurn(TurnResult& out,
                const std::function<void(const std::string& title)>& onCheckpoint = nullptr);

  // Collect currently available choices without advancing the story.
  void collectChoices(std::vector<ChoiceInfo>& out) const;
  bool hasChoices() const;
  size_t numChoices() const;

  // Pick choice[index]. Inspects choice tags for # CHECKPOINT / # CHAPTER.
  ChooseResult choose(size_t index);

 private:
  struct Impl;
  std::unique_ptr<Impl> _impl;
};

}  // namespace eenk
