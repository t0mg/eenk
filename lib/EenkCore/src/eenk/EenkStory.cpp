// Include <cmath> first so GCC 15's special-math headers emit at global scope
// rather than inside ink::runtime.
#include <cmath>

#include "EenkStory.h"
#include "EenkTags.h"

#include <inkcpp/include/choice.h>
#include <inkcpp/include/globals.h>
#include <inkcpp/include/runner.h>
#include <inkcpp/include/snapshot.h>
#include <inkcpp/include/story.h>

#include <csetjmp>
#include <cstring>
#include <new>

namespace eenk {

namespace {

class WriterAdapter final : public ink::runtime::snapshot::writer {
 public:
  explicit WriterAdapter(IWriter& w) : _w(w) {}
  bool write(const void* data, ink::size_t len) override {
    return _w.write(data, static_cast<size_t>(len));
  }

 private:
  IWriter& _w;
};

class VectorWriter final : public IWriter {
 public:
  explicit VectorWriter(std::vector<uint8_t>& out) : _out(out) {}
  bool write(const void* data, size_t size) override {
    if (size == 0) return true;
    const auto* bytes = static_cast<const uint8_t*>(data);
    _out.insert(_out.end(), bytes, bytes + size);
    return true;
  }

 private:
  std::vector<uint8_t>& _out;
};

}  // namespace

struct StoryRunner::Impl {
  ink::runtime::story* story = nullptr;
  ink::runtime::globals globals = nullptr;
  ink::runtime::runner runner = nullptr;

  ~Impl() {
    runner = nullptr;
    globals = nullptr;
    delete story;
    story = nullptr;
  }
};

StoryRunner::StoryRunner() : _impl(new (std::nothrow) Impl()) {}
StoryRunner::~StoryRunner() = default;

bool StoryRunner::loadFromBuffer(const uint8_t* data, size_t size, StoryMetadata& outMeta,
                                 uint32_t rngSeed) {
  unload();
  if (!_impl || !data || size == 0) return false;

  const uint8_t* payload = data;
  size_t payloadSize = size;

  std::memset(&outMeta, 0, sizeof(outMeta));
  if (payloadSize >= StoryMetadata::SIZE && StoryMetadata::hasHeader(payload, payloadSize)) {
    StoryMetadata::parse(payload, payloadSize, &outMeta);
    payload += StoryMetadata::SIZE;
    payloadSize -= StoryMetadata::SIZE;
  }
  if (payloadSize == 0) return false;

  // Keep payload pointers volatile across setjmp so -Wclobbered stays clean at -O1/-Os.
  const uint8_t* volatile guardedPayload = payload;
  volatile size_t guardedSize = payloadSize;

  ink::g_ink_has_jmp_buf = true;
  if (setjmp(ink::g_ink_jmp_buf) != 0) {
    ink::g_ink_has_jmp_buf = false;
    unload();
    return false;
  }

  _impl->story = ink::runtime::story::from_binary(guardedPayload, guardedSize, false);
  ink::g_ink_has_jmp_buf = false;
  if (!_impl->story) return false;

  if (!createFreshRunner(rngSeed)) {
    unload();
    return false;
  }
  return true;
}

void StoryRunner::unload() {
  if (!_impl) return;
  _impl->runner = nullptr;
  _impl->globals = nullptr;
  delete _impl->story;
  _impl->story = nullptr;
}

bool StoryRunner::isLoaded() const { return _impl && _impl->story != nullptr; }
bool StoryRunner::hasRunner() const { return _impl && static_cast<bool>(_impl->runner); }

void StoryRunner::resetRunner() {
  if (!_impl) return;
  _impl->runner = nullptr;
  _impl->globals = nullptr;
}

bool StoryRunner::createFreshRunner(uint32_t rngSeed) {
  resetRunner();
  if (!_impl || !_impl->story) return false;
  volatile uint32_t seed = (rngSeed == 0) ? 1337u : rngSeed;

  ink::g_ink_has_jmp_buf = true;
  if (setjmp(ink::g_ink_jmp_buf) != 0) {
    ink::g_ink_has_jmp_buf = false;
    resetRunner();
    return false;
  }

  _impl->globals = _impl->story->new_globals();
  _impl->runner = _impl->story->new_runner(_impl->globals);
  if (_impl->runner) {
    _impl->runner->set_rng_seed(seed);
  }
  ink::g_ink_has_jmp_buf = false;
  return static_cast<bool>(_impl->runner);
}

size_t StoryRunner::computeSnapshotSize() const {
  if (!hasRunner()) return 0;
  return _impl->runner->compute_snapshot_size();
}

size_t StoryRunner::streamSnapshotTo(IWriter& writer) {
  if (!hasRunner()) return 0;
  WriterAdapter adapter(writer);
  return _impl->runner->stream_snapshot_to(adapter);
}

bool StoryRunner::createSnapshotBytes(std::vector<uint8_t>& out) {
  out.clear();
  size_t expected = computeSnapshotSize();
  if (expected == 0) return false;
  out.reserve(expected);
  VectorWriter vw(out);
  size_t written = streamSnapshotTo(vw);
  if (written != expected) {
    out.clear();
    return false;
  }
  return true;
}

bool StoryRunner::loadSnapshot(const uint8_t* data, size_t length) {
  if (!_impl || !_impl->story || !data || length == 0) return false;

  resetRunner();

  ink::g_ink_has_jmp_buf = true;
  if (setjmp(ink::g_ink_jmp_buf) != 0) {
    ink::g_ink_has_jmp_buf = false;
    resetRunner();
    return false;
  }

  ink::runtime::snapshot* snap = ink::runtime::snapshot::from_binary(data, length, false);
  if (!snap) {
    ink::g_ink_has_jmp_buf = false;
    return false;
  }

  _impl->globals = _impl->story->new_globals_from_snapshot(*snap);
  if (!_impl->globals) {
    delete snap;
    ink::g_ink_has_jmp_buf = false;
    return false;
  }

  _impl->runner = _impl->story->new_runner_from_snapshot(*snap, _impl->globals);
  delete snap;
  ink::g_ink_has_jmp_buf = false;
  if (!_impl->runner) {
    _impl->globals = nullptr;
    return false;
  }
  return true;
}

void StoryRunner::collectChoices(std::vector<ChoiceInfo>& out) const {
  out.clear();
  if (!hasRunner()) return;
  auto& runner = _impl->runner;
  for (const ink::runtime::choice* c = runner->begin(); c != runner->end(); ++c) {
    ChoiceInfo info;
    info.rawText = trimWhitespace(c->text());
    info.runs = parseMarkup(info.rawText.c_str());
    out.push_back(std::move(info));
  }
}

bool StoryRunner::hasChoices() const { return hasRunner() && _impl->runner->has_choices(); }
size_t StoryRunner::numChoices() const { return hasRunner() ? _impl->runner->num_choices() : 0; }

void StoryRunner::stepTurn(TurnResult& out,
                           const std::function<void(const std::string& title)>& onCheckpoint) {
  out = TurnResult{};
  if (!hasRunner()) {
    out.runtimeError = true;
    out.errorMessage = "Runner not initialized";
    return;
  }

  auto& runner = _impl->runner;
  while (true) {
    ink::g_ink_has_jmp_buf = true;
    if (setjmp(ink::g_ink_jmp_buf) != 0) {
      ink::g_ink_has_jmp_buf = false;
      out.runtimeError = true;
      out.errorMessage = ink::g_ink_last_error[0] ? ink::g_ink_last_error : "Unknown runtime assert";
      return;
    }

    bool canContinue = runner->can_continue();
    const char* rawLine = canContinue ? runner->getline_alloc() : nullptr;
    ink::g_ink_has_jmp_buf = false;

    if (!canContinue) break;

    if (rawLine) {
      std::string trimmed = trimWhitespace(rawLine);

      bool hasImage = false;
      std::string imagePath;
      bool hasCheckpointTag = false;
      std::string checkpointTitle;

      auto inspectTag = [&](const char* rawTag) {
        ParsedTag pt = parseTag(rawTag);
        if (pt.kind == TagKind::Image) {
          hasImage = true;
          imagePath = std::move(pt.value);
        } else if (pt.kind == TagKind::Checkpoint) {
          hasCheckpointTag = true;
          checkpointTitle = std::move(pt.value);
        }
      };

      if (runner->has_tags()) {
        for (size_t i = 0; i < runner->num_tags(); ++i) {
          inspectTag(runner->get_tag(i));
        }
      }
      if (runner->has_knot_tags()) {
        for (size_t i = 0; i < runner->num_knot_tags(); ++i) {
          inspectTag(runner->get_knot_tag(i));
        }
      }

      if (hasImage) {
        out.paragraphs.push_back(Paragraph::makeImage(std::move(imagePath), false));
      }
      if (!trimmed.empty()) {
        out.paragraphs.push_back(Paragraph::makeText(parseMarkup(trimmed.c_str()), false));
      }

      if (hasCheckpointTag && onCheckpoint) {
        onCheckpoint(checkpointTitle);
      }
    }
  }

  if (runner->has_choices()) {
    collectChoices(out.choices);
    out.storyEnded = false;
  } else {
    out.storyEnded = true;
  }
}

ChooseResult StoryRunner::choose(size_t index) {
  ChooseResult res;
  if (!hasRunner() || index >= _impl->runner->num_choices()) {
    return res;
  }

  auto& runner = _impl->runner;
  const ink::runtime::choice* c = runner->get_choice(index);
  if (c && c->has_tags()) {
    for (size_t ti = 0; ti < c->num_tags(); ++ti) {
      std::string title;
      if (parseCheckpointTag(c->get_tag(ti), title)) {
        res.hasCheckpointTag = true;
        res.checkpointTitle = std::move(title);
        break;
      }
    }
  }

  ink::g_ink_has_jmp_buf = true;
  if (setjmp(ink::g_ink_jmp_buf) != 0) {
    ink::g_ink_has_jmp_buf = false;
    res.ok = false;
    res.runtimeError = true;
    res.errorMessage = ink::g_ink_last_error[0] ? ink::g_ink_last_error : "Unknown runtime assert";
    return res;
  }

  runner->choose(index);
  ink::g_ink_has_jmp_buf = false;
  res.ok = true;
  return res;
}

}  // namespace eenk
