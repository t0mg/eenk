#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "EenkZMachine.h"

namespace eenk {

// Story parser language auto-detected from the Z-machine dictionary table
// (independent of the device's UI locale).
enum class ZStoryLanguage : uint8_t {
  English = 0,
  French  = 1,
  Spanish = 2,
  German  = 3,
  Italian = 4,
};

// One cell of the MOVE / compass palette, localized and dictionary-validated
// for the loaded story.
struct ZCompassSlot {
  const char* label = "";
  std::string command;
};

// Game-agnostic lexicon, room memory, and active-item tracker built strictly from the
// loaded story's Z-machine dictionary table and live prose output (zero game-specific rules,
// zero VM object-tree snooping / zero spoilers).
class ZLexicon {
 public:
  void init(const ZMachine& vm);
  void clear();

  // Auto-detected parser language of the loaded story (EN/FR/ES/DE/IT).
  ZStoryLanguage language() const { return _language; }
  const char* languageCode() const;

  // Normalize a raw UTF-8 prose word token:
  // strips surrounding punctuation (including guillemets/curly quotes), strips English
  // possessive "'s" and French/Italian elisions ("l'", "d'", "qu'", ...), and lowercases
  // UTF-8 Latin letters while preserving accents.
  static std::string normalizeToken(const std::string& raw);

  // Fold UTF-8 Latin text to lowercase ASCII (e.g. "Épée" -> "epee", "straße" -> "strasse").
  static std::string foldAsciiLower(const std::string& s);

  // Language-aware stop-word / direction / trivial-command queries.
  static bool isStopWord(const std::string& cleanWord,
                         ZStoryLanguage lang = ZStoryLanguage::English);
  static bool isDirectionWord(const std::string& cleanWord,
                              ZStoryLanguage lang = ZStoryLanguage::English);
  static bool isTrivialMoveCommand(const std::string& cmd,
                                   ZStoryLanguage lang = ZStoryLanguage::English);

  // Instance helpers automatically using the loaded story's detected language.
  bool isStoryStopWord(const std::string& cleanWord) const {
    return isStopWord(cleanWord, _language);
  }
  bool isStoryDirectionWord(const std::string& cleanWord) const {
    return isDirectionWord(cleanWord, _language);
  }
  bool isStoryTrivialMove(const std::string& cmd) const {
    return isTrivialMoveCommand(cmd, _language);
  }

  // True if `cleanWord` is recognized by the loaded story's Z-dictionary.
  bool isDictionaryWord(const ZMachine& vm, const std::string& cleanWord) const;

  // True if a raw prose token should be highlighted as an interactive content word
  // (known to the story's parser and not a stop-word / direction / verb).
  bool isInteractiveProseWord(const ZMachine& vm, const std::string& rawToken,
                              std::string& outClean) const;

  // Update the current location title (from status bar / upper window) so Room Memory
  // recalls already-read prose words when revisiting rooms in BRIEF mode.
  void observeLocation(const std::string& locationName);

  // Scan newly printed story prose to update recency-ordered context words, per-room
  // memory, prose bigrams (e.g. "trap" -> "door"), and held-item outcomes.
  void observeProse(const ZMachine& vm, const std::string& text);

  // Remember an executed command (substantive history + held/interacted item inference).
  void recordCommand(const ZMachine& vm, const std::string& cmd);
  // Backwards-compatible overload without VM reference.
  void recordCommand(const std::string& cmd);

  // Prefix autocomplete for the last token of the current input buffer (accent-insensitive).
  // Prioritizes held items & room words, then recent prose, then valid verbs, then raw dict.
  // Deduplicates by Z-dictionary address so full prose words suppress truncated Z3 stems.
  std::vector<std::string> autocomplete(const ZMachine& vm, const std::string& prefix,
                                        size_t maxResults = 5) const;

  // Context- and grammar-aware noun ranking for the Smart Strip & WORDS palette.
  // Prioritizes held items after possession verbs / "with", and current room words after
  // environment verbs / "in" / "on" / "to", excluding nouns already in `cmdBuf`.
  std::vector<std::string> suggestNounsForCommand(const ZMachine& vm,
                                                  const std::string& cmdBuf,
                                                  size_t maxResults = 5) const;

  // Verb-aware preposition ranking for the Smart Strip (e.g. "about"/"to" after ask/tell/talk,
  // "de"/"à" after parler/demander, "to"/"à" after give/go/aller, "with"/"avec" after attack/unlock),
  // strictly filtered against story-validated prepositions.
  std::vector<std::string> suggestPrepositionsForCommand(const std::string& cmdBuf,
                                                         size_t maxResults = 4) const;

  // Returns an observed prose bigram follower for `word` (e.g. "trap" -> "door"),
  // or empty string if none observed.
  std::string bigramFollower(const std::string& word) const;

  // Substantive command history ranked for the current room (commands previously used
  // in this room bubble up first, followed by global recency; zero trivial moves).
  std::vector<std::string> rankedHistoryForRoom(size_t maxResults = 8) const;

  // Full ranked WORDS palette list (Room + Held + Recent, deduplicated by dictAddr).
  std::vector<std::string> rankedWordsForPalette(const ZMachine& vm,
                                                 const std::string& cmdBuf) const;

  // True if the prose line looks like a yes/no question in the story's language.
  bool isQuestionPrompt(const std::string& prose) const;

  // True if `cmd` is an undo meta-command in any supported language.
  bool isUndoCommand(const std::string& cmd) const;

  // Accessors for UI palettes (all dynamically filtered against the loaded story).
  const std::vector<ZCompassSlot>& movePalette() const { return _movePalette; }
  const std::vector<std::string>& quickStarterVerbs() const { return _quickStarters; }
  const std::vector<std::string>& coreActions() const { return _coreActions; }
  const std::vector<std::string>& extraActions() const { return _extraActions; }
  const std::vector<std::string>& prepositions() const { return _prepositions; }
  const std::string& yesWord() const { return _yesWord; }
  const std::string& noWord() const { return _noWord; }
  const std::string& lookCommand() const { return _lookCommand; }
  const std::vector<std::string>& recentContextWords() const { return _recentContextWords; }
  const std::vector<std::string>& commandHistory() const { return _commandHistory; }

  // All decoded words from the story's dictionary.
  const std::vector<std::string>& dictionary() const { return _dictWords; }

 private:
  struct ContextWord {
    std::string fullWord;
    uint16_t dictAddr = 0;
  };

  struct RoomMemory {
    std::string locationKey;
    std::vector<ContextWord> pinnedWords;  // Nouns actively interacted with in this room
    std::vector<ContextWord> words;        // Passive prose nouns observed in this room
  };

  struct HistoryEntry {
    std::string cmd;
    std::string locationKey;
  };

  struct BigramEntry {
    std::string first;
    std::string second;
  };

  struct WordSlice {
    uint32_t hash = 0;
    uint16_t off = 0;
    uint16_t len = 0;
  };

  static ZStoryLanguage detectLanguage(const ZMachine& vm);
  void buildFastLookupTables();
  bool inWordIndex(const std::vector<WordSlice>& idx, const char* folded, size_t len) const;
  bool isNonInteractiveFolded(const char* folded, size_t len) const;
  bool isKnownVerb(const std::string& cleanWord) const;
  bool isPrepositionForStory(const std::string& word) const;
  bool isHeldFirstPrompt(const std::string& cmdBuf) const;
  RoomMemory* findOrCreateRoom(const std::string& locKey);
  const RoomMemory* findRoom(const std::string& locKey) const;
  void pushUniqueFront(std::vector<ContextWord>& list, const ContextWord& cw, size_t maxCap);
  void removeByDictAddr(std::vector<ContextWord>& list, uint16_t addr);
  void rebuildRecentStrings();

  ZStoryLanguage _language = ZStoryLanguage::English;
  std::vector<ZCompassSlot> _movePalette;
  std::vector<std::string> _quickStarters;
  std::string _yesWord = "yes";
  std::string _noWord = "no";
  std::string _lookCommand = "look";

  mutable bool _dictLoaded = false;
  mutable std::vector<std::string> _dictWords;
  std::vector<std::string> _coreActions;
  std::vector<std::string> _extraActions;
  std::vector<std::string> _prepositions;
  std::vector<std::string> _allValidVerbs;

  // Pre-folded O(log N) lookup arena built once in init() (eliminates per-word linear scans!).
  std::string _wordArena;
  std::vector<WordSlice> _nonInteractiveIndex;
  std::vector<WordSlice> _validVerbsIndex;

  std::string _currentLocKey;
  std::vector<RoomMemory> _rooms;
  std::vector<ContextWord> _heldItems;
  std::vector<ContextWord> _contextEntries;
  std::vector<std::string> _recentContextWords;
  std::vector<BigramEntry> _bigrams;
  std::vector<std::string> _commandHistory;
  std::vector<HistoryEntry> _historyEntries;

  // Last command parsed for outcome-based held-item & room-pinning inference (zero VM snooping).
  std::string _pendingVerb;
  std::vector<ContextWord> _pendingPrimaryWords;
  std::vector<ContextWord> _pendingSecondaryWords;
  bool _pendingWasInventory = false;
};

}  // namespace eenk
