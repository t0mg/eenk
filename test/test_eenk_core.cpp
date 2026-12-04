#ifdef PLATFORM_NATIVE

#include <eenk/EenkIo.h>
#include <eenk/EenkMarkup.h>
#include <eenk/EenkMeta.h>
#include <eenk/EenkPackage.h>
#include <eenk/EenkPager.h>
#include <eenk/EenkSave.h>
#include <eenk/EenkStory.h>
#include <eenk/EenkTags.h>

#include "engine/StorySaveManager.h"
#include "hal/sdl/SDLStorage.h"

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <unity.h>
#include <vector>

namespace {

class MemReader final : public eenk::IReader {
public:
  explicit MemReader(const std::vector<uint8_t> &buf) : _buf(buf) {}
  size_t read(void *dest, size_t size) override {
    if (_pos >= _buf.size())
      return 0;
    size_t avail = _buf.size() - _pos;
    size_t n = size < avail ? size : avail;
    std::memcpy(dest, _buf.data() + _pos, n);
    _pos += n;
    return n;
  }
  bool seek(size_t offset) override {
    if (offset > _buf.size())
      return false;
    _pos = offset;
    return true;
  }
  size_t tell() const override { return _pos; }
  size_t size() const override { return _buf.size(); }

private:
  const std::vector<uint8_t> &_buf;
  size_t _pos = 0;
};

class MemWriter final : public eenk::IWriter {
public:
  explicit MemWriter(std::vector<uint8_t> &buf) : _buf(buf) {}
  bool write(const void *data, size_t size) override {
    if (size == 0)
      return true;
    const auto *b = static_cast<const uint8_t *>(data);
    _buf.insert(_buf.end(), b, b + size);
    return true;
  }

private:
  std::vector<uint8_t> &_buf;
};

struct MemFs {
  std::map<std::string, std::vector<uint8_t>> files;

  eenk::FileSystemOps ops() {
    eenk::FileSystemOps fs;
    fs.fileExists = [this](const char *p) { return files.count(p) > 0; };
    fs.readStream = [this](const char *p,
                           const std::function<bool(eenk::IReader &)> &fn) {
      auto it = files.find(p);
      if (it == files.end())
        return false;
      MemReader r(it->second);
      return fn(r);
    };
    fs.writeStream = [this](const char *p,
                            const std::function<bool(eenk::IWriter &)> &fn) {
      std::vector<uint8_t> buf;
      MemWriter w(buf);
      if (!fn(w))
        return false;
      files[p] = std::move(buf);
      return true;
    };
    fs.renameFile = [this](const char *oldP, const char *newP) {
      auto it = files.find(oldP);
      if (it == files.end())
        return false;
      files[newP] = std::move(it->second);
      files.erase(it);
      return true;
    };
    fs.deleteFile = [this](const char *p) { return files.erase(p) > 0; };
    return fs;
  }
};

} // namespace

void test_eenk_core_markup_and_tags() {
  auto runs = eenk::parseMarkup(
      "Plain <b>bold</b> and <i>ital</i> ***both***<br />next");
  TEST_ASSERT_EQUAL(7, (int)runs.size());
  TEST_ASSERT_EQUAL_STRING("Plain ", runs[0].text.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::Regular),
                    static_cast<int>(runs[0].style));
  TEST_ASSERT_EQUAL_STRING("bold", runs[1].text.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::Bold),
                    static_cast<int>(runs[1].style));
  TEST_ASSERT_EQUAL_STRING("ital", runs[3].text.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::Italic),
                    static_cast<int>(runs[3].style));
  TEST_ASSERT_EQUAL_STRING("both", runs[5].text.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::BoldItalic),
                    static_cast<int>(runs[5].style));
  TEST_ASSERT_EQUAL_STRING("\nnext", runs[6].text.c_str());

  auto tImg = eenk::parseTag("  image:  art/cover.png  ");
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TagKind::Image),
                    static_cast<int>(tImg.kind));
  TEST_ASSERT_EQUAL_STRING("art/cover.png", tImg.value.c_str());

  auto tCp = eenk::parseTag("  CHAPTER :  Act II - Escape \r\n");
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TagKind::Checkpoint),
                    static_cast<int>(tCp.kind));
  TEST_ASSERT_EQUAL_STRING("Act II - Escape", tCp.value.c_str());

  auto tUnnamed = eenk::parseTag("checkpoint");
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TagKind::Checkpoint),
                    static_cast<int>(tUnnamed.kind));
  TEST_ASSERT_TRUE(tUnnamed.value.empty());

  auto tNone = eenk::parseTag("class: centered");
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TagKind::None),
                    static_cast<int>(tNone.kind));
}

void test_eenk_core_meta_and_media_index() {
  std::string base, dir;
  eenk::parseStoryPath("/stories/my_game/story.bin", base, dir);
  TEST_ASSERT_EQUAL_STRING("story", base.c_str());
  TEST_ASSERT_EQUAL_STRING("/stories/my_game", dir.c_str());

  TEST_ASSERT_EQUAL_STRING("/stories/my_game/story.media",
                           eenk::mediaPathForStory("/stories/my_game/story.bin").c_str());

  char savePath[128] = {};
  eenk::StoryMetadata::getSavePath("/stories/my_game/story.bin", savePath,
                                   sizeof(savePath));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/my_game.sav", savePath);

  // Build a minimal ENKM sidecar in memory with 1 entry.
  std::vector<uint8_t> media;
  auto pushU32 = [&](uint32_t v) {
    media.push_back(v & 0xFF);
    media.push_back((v >> 8) & 0xFF);
    media.push_back((v >> 16) & 0xFF);
    media.push_back((v >> 24) & 0xFF);
  };
  media.insert(media.end(), {'E', 'N', 'K', 'M'});
  pushU32(1); // count
  pushU32(eenk::fnv1a32("hero.png"));
  pushU32(28);  // offset
  pushU32(128); // size
  pushU32(320); // width
  pushU32(200); // height

  MemReader reader(media);
  eenk::MediaIndex idx;
  TEST_ASSERT_TRUE(idx.load(reader));
  TEST_ASSERT_EQUAL(1, (int)idx.size());
  TEST_ASSERT_EQUAL(200, idx.getImageHeight("hero.png"));
  TEST_ASSERT_EQUAL(280, idx.getImageHeight("missing.png"));
}

void test_eenk_core_package_planner() {
  TEST_ASSERT_EQUAL_STRING(
      "lone_wolf_1_flight_from_the_dark",
      eenk::folderNameFromTitle("Lone Wolf 1: Flight from the Dark!").c_str());
  TEST_ASSERT_EQUAL_STRING(
      "my_story",
      eenk::folderNameFromTitle("", "My Story.eenk").c_str());
  TEST_ASSERT_EQUAL_STRING("story", eenk::folderNameFromTitle("!!!").c_str());

  auto eBin = eenk::planPackageEntry("main.bin", eenk::TargetHost::CrossPlay);
  TEST_ASSERT_TRUE(eBin.shouldExtract);
  TEST_ASSERT_EQUAL_STRING("story.bin", eBin.destFileName.c_str());

  auto eEpdOnCp =
      eenk::planPackageEntry("custom.epdfont", eenk::TargetHost::CrossPlay);
  TEST_ASSERT_FALSE(eEpdOnCp.shouldExtract);

  auto eEpdOnEenk =
      eenk::planPackageEntry("custom.epdfont", eenk::TargetHost::Eenk);
  TEST_ASSERT_TRUE(eEpdOnEenk.shouldExtract);
  TEST_ASSERT_EQUAL_STRING("custom.epdfont", eEpdOnEenk.destFileName.c_str());

  auto eTtfOnCp =
      eenk::planPackageEntry("fonts/Literata.ttf", eenk::TargetHost::CrossPlay);
  TEST_ASSERT_TRUE(eTtfOnCp.shouldExtract);
  TEST_ASSERT_EQUAL_STRING("Literata.ttf", eTtfOnCp.destFileName.c_str());

  auto eTtfOnEenk =
      eenk::planPackageEntry("fonts/Literata.ttf", eenk::TargetHost::Eenk);
  TEST_ASSERT_FALSE(eTtfOnEenk.shouldExtract);

  // Path traversal & macOS junk rejected
  TEST_ASSERT_FALSE(
      eenk::planPackageEntry("../evil.bin", eenk::TargetHost::CrossPlay)
          .shouldExtract);
  TEST_ASSERT_FALSE(
      eenk::planPackageEntry("/abs.bin", eenk::TargetHost::CrossPlay)
          .shouldExtract);
  TEST_ASSERT_FALSE(
      eenk::planPackageEntry("__MACOSX/._story.bin", eenk::TargetHost::CrossPlay)
          .shouldExtract);
}

void test_eenk_core_pager() {
  std::vector<eenk::LineMetric> lines;
  for (int i = 0; i < 20; ++i) {
    lines.push_back({30, 26});
  }
  auto offsets = eenk::buildLineStartOffsets(lines);
  TEST_ASSERT_EQUAL(21, (int)offsets.size());
  TEST_ASSERT_EQUAL(600, offsets.back());
  TEST_ASSERT_EQUAL(60, eenk::snapDownToLine(offsets, 45));
  TEST_ASSERT_EQUAL(30, eenk::snapUpToLine(offsets, 45));

  eenk::ChoiceListMetrics noChoices;
  // Viewport 100px: lines 0(0..26), 1(30..56), 2(60..86) fit; line 3(90..116) clips -> next=90
  int next = eenk::computeNextPageTop(0, 500, 100, false, lines, offsets, noChoices);
  TEST_ASSERT_EQUAL(90, next);
  int prev = eenk::computePrevPageTop(90, 100, false, lines, offsets, noChoices);
  TEST_ASSERT_EQUAL(0, prev);

  eenk::PageHistory ph;
  ph.push(0);
  ph.push(90);
  ph.adjust(-30, 100);
  int out = -1;
  TEST_ASSERT_TRUE(ph.pop(out));
  TEST_ASSERT_EQUAL(60, out);
}

void test_eenk_core_save_store_enk3_and_enk2_upgrade() {
  MemFs memFs;
  auto fs = memFs.ops();

  // 1. Write a pure ENK3 save with styled paragraphs + image + checkpoints
  eenk::SaveStore store;
  store.init("/.eenk_saves/demo.sav", 0xCAFEBABE);

  std::vector<eenk::Paragraph> mainHist;
  mainHist.push_back(eenk::Paragraph::makeText(
      {eenk::StyledRun("Hello ", eenk::TextStyle::Regular),
       eenk::StyledRun("bold", eenk::TextStyle::Bold),
       eenk::StyledRun(" world", eenk::TextStyle::Italic)},
      true));
  mainHist.push_back(eenk::Paragraph::makeImage("scene.png", false));

  uint8_t snapMain[] = {1, 2, 3, 4};
  uint8_t snapCp[] = {9, 8, 7};
  store.setMainProgress(snapMain, sizeof(snapMain), mainHist);
  store.setCheckpoint("", snapCp, sizeof(snapCp), mainHist);
  store.setCheckpoint("Act I", snapCp, sizeof(snapCp), mainHist);
  TEST_ASSERT_TRUE(store.write(fs));

  // Verify ENK3 magic written
  TEST_ASSERT_EQUAL('E', memFs.files["/.eenk_saves/demo.sav"][0]);
  TEST_ASSERT_EQUAL('N', memFs.files["/.eenk_saves/demo.sav"][1]);
  TEST_ASSERT_EQUAL('K', memFs.files["/.eenk_saves/demo.sav"][2]);
  TEST_ASSERT_EQUAL('3', memFs.files["/.eenk_saves/demo.sav"][3]);

  // Reload into fresh SaveStore: styled runs + images survive intact
  eenk::SaveStore store2;
  store2.init("/.eenk_saves/demo.sav", 0xCAFEBABE);
  TEST_ASSERT_TRUE(store2.load(fs));
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::SaveFormat::Enk3),
                    static_cast<int>(store2.lastLoadedFormat()));
  TEST_ASSERT_EQUAL(2, (int)store2.mainHistory().size());
  TEST_ASSERT_EQUAL(3, (int)store2.mainHistory()[0].runs.size());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::Bold),
                    static_cast<int>(store2.mainHistory()[0].runs[1].style));
  TEST_ASSERT_TRUE(store2.mainHistory()[1].isImage);
  TEST_ASSERT_EQUAL_STRING("scene.png",
                           store2.mainHistory()[1].imagePath.c_str());

  // Restore disk-backed unnamed checkpoint & verify pruning of "Act I"
  std::vector<uint8_t> cpSnap;
  std::vector<eenk::Paragraph> cpHist;
  TEST_ASSERT_TRUE(store2.loadCheckpointAndPrune(0, fs, cpSnap, cpHist));
  TEST_ASSERT_EQUAL(3, (int)cpSnap.size());
  TEST_ASSERT_EQUAL(2, (int)cpHist.size());
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::TextStyle::Italic),
                    static_cast<int>(cpHist[0].runs[2].style));
  TEST_ASSERT_EQUAL(1, (int)store2.checkpoints().size());

  // 2. One-way ENK2 -> ENK3 migration with StorySaveManager on disk
  SDLStorage storage;
  const char *migPath = "test/story/scratch_enk2_to_enk3.sav";
  storage.deleteFile(migPath);
  storage.deleteFile("test/story/scratch_enk2_to_enk3.sav.tmp");

  StorySaveManager c3Writer;
  c3Writer.setWriteFormat(eenk::SaveFormat::Enk2);
  c3Writer.init(migPath, 0x11223344);
  std::deque<WrappedLine> c3Hist;
  c3Hist.push_back({TextBlock("First wrapped"), true, false, "", 0, false});
  c3Hist.push_back({TextBlock("line end."), true, false, "", 0, true});
  uint8_t snap1[] = {11, 22, 33};
  c3Writer.saveCheckpoint("", snap1, sizeof(snap1), c3Hist);
  c3Writer.saveMainProgress(snap1, sizeof(snap1), c3Hist);
  TEST_ASSERT_TRUE(c3Writer.writeSaveFile(storage));

  // Load legacy ENK2 in an ENK3 S3 manager, add a new chapter, and write (upgrades file to ENK3)
  StorySaveManager s3Mgr;
  s3Mgr.setWriteFormat(eenk::SaveFormat::Enk3);
  s3Mgr.init(migPath, 0x11223344);
  TEST_ASSERT_TRUE(s3Mgr.loadSaveFile(storage));
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::SaveFormat::Enk2),
                    static_cast<int>(s3Mgr.getLastLoadedFormat()));
  TEST_ASSERT_EQUAL(1, (int)s3Mgr.getCheckpoints().size());

  uint8_t snap2[] = {44, 55};
  s3Mgr.saveCheckpoint("Chapter 2", snap2, sizeof(snap2), {});
  TEST_ASSERT_TRUE(s3Mgr.writeSaveFile(storage));

  // Verify the upgraded file is now ENK3 AND the old ENK2 checkpoint's history
  // was converted cleanly to an ENK3 paragraph ("First wrapped line end.")
  StorySaveManager s3Reload;
  s3Reload.setWriteFormat(eenk::SaveFormat::Enk3);
  s3Reload.init(migPath, 0x11223344);
  TEST_ASSERT_TRUE(s3Reload.loadSaveFile(storage));
  TEST_ASSERT_EQUAL(static_cast<int>(eenk::SaveFormat::Enk3),
                    static_cast<int>(s3Reload.getLastLoadedFormat()));
  TEST_ASSERT_EQUAL(2, (int)s3Reload.getCheckpoints().size());

  // Also load the upgraded file through freestanding eenk::SaveStore!
  size_t rawSz = 0;
  const uint8_t *rawBytes = storage.readFileBinary(migPath, &rawSz);
  TEST_ASSERT_NOT_NULL(rawBytes);
  MemFs checkFs;
  checkFs.files[migPath].assign(rawBytes, rawBytes + rawSz);
  storage.freeBuffer(rawBytes);

  eenk::SaveStore coreCheck;
  coreCheck.init(migPath, 0x11223344);
  TEST_ASSERT_TRUE(coreCheck.load(checkFs.ops()));
  std::vector<uint8_t> loadedSnap;
  std::vector<eenk::Paragraph> loadedHist;
  TEST_ASSERT_TRUE(
      coreCheck.loadCheckpointAndPrune(0, checkFs.ops(), loadedSnap, loadedHist));
  TEST_ASSERT_EQUAL(1, (int)loadedHist.size());
  TEST_ASSERT_EQUAL_STRING("First wrapped line end.",
                           loadedHist[0].plainText().c_str());

  storage.deleteFile(migPath);
  storage.deleteFile("test/story/scratch_enk2_to_enk3.sav.tmp");
}

void test_eenk_core_story_runner() {
  SDLStorage storage;

  // 1. Minimal story with image + story-ended
  {
    size_t sz = 0;
    const uint8_t *buf = storage.readFileBinary("test/story/story.bin", &sz);
    TEST_ASSERT_NOT_NULL(buf);

    eenk::StoryRunner runner;
    eenk::StoryMetadata meta;
    TEST_ASSERT_TRUE(runner.loadFromBuffer(buf, sz, meta, 42));
    TEST_ASSERT_EQUAL_STRING("Test Story", meta.title);
    TEST_ASSERT_EQUAL_STRING("eenk", meta.author);

    eenk::TurnResult turn;
    runner.stepTurn(turn);
    TEST_ASSERT_FALSE(turn.runtimeError);
    TEST_ASSERT_TRUE(turn.storyEnded);
    TEST_ASSERT_EQUAL(2, (int)turn.paragraphs.size());
    TEST_ASSERT_EQUAL_STRING("Hello world",
                             turn.paragraphs[0].plainText().c_str());
    TEST_ASSERT_TRUE(turn.paragraphs[1].isImage);
    TEST_ASSERT_EQUAL_STRING("thumbnail.jpg",
                             turn.paragraphs[1].imagePath.c_str());

    runner.unload();
    storage.freeBuffer(buf);
  }

  // 2. Interactive choice story: stepTurn -> snapshot -> choose -> stepTurn -> rewind
  {
    const char *path = "docs/assets-webonly/stories/the_intercept/story.bin";
    size_t sz = 0;
    const uint8_t *buf = storage.readFileBinary(path, &sz);
    TEST_ASSERT_NOT_NULL(buf);

    eenk::StoryRunner runner;
    eenk::StoryMetadata meta;
    TEST_ASSERT_TRUE(runner.loadFromBuffer(buf, sz, meta, 99));

    eenk::TurnResult turn1;
    runner.stepTurn(turn1);
    TEST_ASSERT_FALSE(turn1.runtimeError);
    TEST_ASSERT_FALSE(turn1.storyEnded);
    TEST_ASSERT_GREATER_THAN(0, (int)turn1.paragraphs.size());
    TEST_ASSERT_GREATER_THAN(0, (int)turn1.choices.size());

    std::vector<uint8_t> snap;
    TEST_ASSERT_TRUE(runner.createSnapshotBytes(snap));
    TEST_ASSERT_GREATER_THAN(0, (int)snap.size());

    std::string firstChoiceBefore = turn1.choices[0].rawText;
    size_t numChoicesBefore = turn1.choices.size();

    auto chosen = runner.choose(0);
    TEST_ASSERT_TRUE(chosen.ok);
    TEST_ASSERT_FALSE(chosen.runtimeError);

    eenk::TurnResult turn2;
    runner.stepTurn(turn2);
    TEST_ASSERT_FALSE(turn2.runtimeError);
    TEST_ASSERT_GREATER_THAN(0, (int)turn2.paragraphs.size());

    // Rewind to pre-choice snapshot: same choices are immediately available again
    TEST_ASSERT_TRUE(runner.loadSnapshot(snap.data(), snap.size()));
    std::vector<eenk::ChoiceInfo> restoredChoices;
    runner.collectChoices(restoredChoices);
    TEST_ASSERT_EQUAL(numChoicesBefore, restoredChoices.size());
    TEST_ASSERT_EQUAL_STRING(firstChoiceBefore.c_str(),
                             restoredChoices[0].rawText.c_str());

    runner.unload();
    storage.freeBuffer(buf);
  }
}

#endif // PLATFORM_NATIVE
