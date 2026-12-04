#include "EenkPager.h"

#include <algorithm>

namespace eenk {

void PageHistory::push(int scrollY) {
  if (_count >= kMaxEntries) {
    for (size_t i = 1; i < kMaxEntries; ++i) {
      _entries[i - 1] = _entries[i];
    }
    _count = kMaxEntries - 1;
  }
  _entries[_count++] = scrollY;
}

bool PageHistory::pop(int& outScrollY) {
  if (_count == 0) return false;
  outScrollY = _entries[--_count];
  return true;
}

void PageHistory::adjust(int delta, int availableHeight) {
  if (delta == 0 || _count == 0) return;
  size_t writeIdx = 0;
  for (size_t i = 0; i < _count; ++i) {
    int v = _entries[i] + delta;
    if (v > -availableHeight) {
      _entries[writeIdx++] = v;
    }
  }
  _count = writeIdx;
}

std::vector<int> buildLineStartOffsets(const std::vector<LineMetric>& lines) {
  std::vector<int> offsets;
  offsets.reserve(lines.size() + 1);
  int acc = 0;
  offsets.push_back(0);
  for (const auto& l : lines) {
    int h = l.totalHeight > 0 ? l.totalHeight : 0;
    acc += h;
    offsets.push_back(acc);
  }
  return offsets;
}

int snapDownToLine(const std::vector<int>& offsets, int rawTarget) {
  if (offsets.empty()) return rawTarget;
  int total = offsets.back();
  if (rawTarget < 0 || rawTarget > total) return rawTarget;
  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] >= rawTarget) return offsets[i];
  }
  return rawTarget;
}

int snapUpToLine(const std::vector<int>& offsets, int rawTarget) {
  if (offsets.empty()) return rawTarget;
  int total = offsets.back();
  if (rawTarget < 0 || rawTarget > total) return rawTarget;
  int best = offsets[0];
  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] <= rawTarget) {
      best = offsets[i];
    } else {
      break;
    }
  }
  return best;
}

int computeNextPageTop(int scrollY, int maxScrollY, int availHeight, bool choicesRevealed,
                       const std::vector<LineMetric>& lines, const std::vector<int>& offsets,
                       const ChoiceListMetrics& choices) {
  if (maxScrollY <= 0) return 0;
  if (scrollY >= maxScrollY) return maxScrollY;
  if (availHeight <= 0) return std::min(maxScrollY, scrollY + 600);

  const int viewportBottom = scrollY + availHeight;
  const size_t n = lines.size();

  // 1. First narrative line/image not completely drawn inside [scrollY, viewportBottom].
  for (size_t i = 0; i < n && i < offsets.size(); ++i) {
    int drawH = lines[i].drawHeight > 0 ? lines[i].drawHeight : 0;
    if (offsets[i] + drawH > viewportBottom) {
      int nextTop = offsets[i];
      if (nextTop <= scrollY) {
        // Single oversized item fills viewport: advance by one viewport height.
        return std::min(maxScrollY, scrollY + availHeight);
      }
      return std::min(maxScrollY, nextTop);
    }
  }

  // 2. All narrative lines fit above viewportBottom.
  if (!choicesRevealed) return maxScrollY;

  // 3. Revealed choices.
  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  const size_t numChoices = choices.blockHeights.size();
  if (numChoices > 0) {
    if (choices.totalHeight <= availHeight) {
      int bottomPinned = std::max(0, narrativeEnd + choices.totalHeight - availHeight);
      int target = std::max(scrollY, bottomPinned);
      return std::min(maxScrollY, target);
    }

    int choiceTop = narrativeEnd + choices.marginY;
    for (size_t i = 0; i < numChoices; ++i) {
      if (i > 0) choiceTop += choices.choicePadding;
      int blockH = choices.blockHeights[i] > 0 ? choices.blockHeights[i] : 0;
      int choiceBottom = choiceTop + blockH;
      if (choiceBottom > viewportBottom) {
        if (i == 0 && scrollY < narrativeEnd) {
          return std::min(maxScrollY, narrativeEnd);
        }
        if (choiceTop <= scrollY) {
          return std::min(maxScrollY, scrollY + availHeight);
        }
        return std::min(maxScrollY, choiceTop);
      }
      choiceTop = choiceBottom;
    }
    return scrollY;
  }

  return maxScrollY;
}

int computePrevPageTop(int scrollY, int availHeight, bool choicesRevealed,
                       const std::vector<LineMetric>& lines, const std::vector<int>& offsets,
                       const ChoiceListMetrics& choices) {
  if (scrollY <= 0) return 0;
  if (availHeight <= 0) return std::max(0, scrollY - 600);

  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  const size_t numChoices = choices.blockHeights.size();

  // If scrolled inside a tall choice list past narrativeEnd, step up by choices.
  if (choicesRevealed && numChoices > 0 && scrollY > narrativeEnd) {
    int ideal = scrollY - availHeight;
    if (ideal <= narrativeEnd) return narrativeEnd;
    int choiceTop = narrativeEnd + choices.marginY;
    for (size_t i = 0; i < numChoices; ++i) {
      if (i > 0) choiceTop += choices.choicePadding;
      if (choiceTop >= ideal && choiceTop < scrollY) return choiceTop;
      int blockH = choices.blockHeights[i] > 0 ? choices.blockHeights[i] : 0;
      choiceTop += blockH;
    }
    return std::max(narrativeEnd, ideal);
  }

  // Last narrative line starting strictly before scrollY lands inside bottom of previous page.
  int targetBottom = scrollY;
  for (size_t i = lines.size(); i > 0; --i) {
    size_t idx = i - 1;
    if (idx < offsets.size() && offsets[idx] < scrollY) {
      int drawH = lines[idx].drawHeight > 0 ? lines[idx].drawHeight : 0;
      targetBottom = offsets[idx] + drawH;
      break;
    }
  }

  int ideal = targetBottom - availHeight;
  if (ideal <= 0) return 0;

  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] >= ideal) {
      if (offsets[i] < scrollY) return offsets[i];
      break;
    }
  }

  // Oversized single line/image immediately above scrollY: pixel step up.
  return std::max(0, scrollY - availHeight);
}

}  // namespace eenk
