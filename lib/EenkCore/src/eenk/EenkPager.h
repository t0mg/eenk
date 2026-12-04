#pragma once

#include <cstddef>
#include <vector>

namespace eenk {

// Abstract height metrics for one laid-out visual narrative line or image.
struct LineMetric {
  int totalHeight = 0;  // advance including any trailing paragraph gap
  int drawHeight = 0;   // ink/image height that must fit inside the viewport
};

// Abstract layout metrics for the choice block list below the narrative.
struct ChoiceListMetrics {
  int marginY = 0;
  int choicePadding = 0;
  int totalHeight = 0;
  std::vector<int> blockHeights;
};

// Fixed-capacity back-stack of visited page-top scrollY positions for exact
// DOWN -> UP round-trip paging (zero heap allocations).
class PageHistory {
 public:
  static constexpr size_t kMaxEntries = 32;

  void push(int scrollY);
  bool pop(int& outScrollY);
  void clear() { _count = 0; }
  void adjust(int delta, int availableHeight);

  size_t count() const { return _count; }
  bool empty() const { return _count == 0; }

 private:
  int _entries[kMaxEntries] = {};
  size_t _count = 0;
};

// Build cumulative start-offset array of size lines.size() + 1 (offsets[0] = 0,
// offsets.back() = total narrative height).
std::vector<int> buildLineStartOffsets(const std::vector<LineMetric>& lines);

// Snap rawTarget downward to the smallest offset >= rawTarget.
int snapDownToLine(const std::vector<int>& offsets, int rawTarget);

// Snap rawTarget upward to the largest offset <= rawTarget.
int snapUpToLine(const std::vector<int>& offsets, int rawTarget);

// Compute next whole-line (or whole-choice) page top when paging forward.
int computeNextPageTop(int scrollY, int maxScrollY, int availHeight, bool choicesRevealed,
                       const std::vector<LineMetric>& lines, const std::vector<int>& offsets,
                       const ChoiceListMetrics& choices);

// Compute previous whole-line (or whole-choice) page top when paging backward
// without page-history entries.
int computePrevPageTop(int scrollY, int availHeight, bool choicesRevealed,
                       const std::vector<LineMetric>& lines, const std::vector<int>& offsets,
                       const ChoiceListMetrics& choices);

}  // namespace eenk
