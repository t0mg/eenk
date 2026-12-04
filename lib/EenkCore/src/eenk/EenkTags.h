#pragma once

#include <string>

namespace eenk {

enum class TagKind {
  None,
  Image,
  Checkpoint,
};

struct ParsedTag {
  TagKind kind = TagKind::None;
  std::string value;  // image path for Image; checkpoint/chapter title (may be "") for Checkpoint
};

// Parse `# CHECKPOINT[: title]` or `# CHAPTER[: title]` (case-insensitive).
bool parseCheckpointTag(const char* rawTag, std::string& outTitle);

// Parse any eenk-recognized Ink tag (`IMAGE: ...`, `CHECKPOINT...`, `CHAPTER...`).
ParsedTag parseTag(const char* rawTag);

// Trim leading and trailing ASCII whitespace (` `, `\t`, `\r`, `\n`).
std::string trimWhitespace(const char* raw);

}  // namespace eenk
