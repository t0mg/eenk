#if defined(PLATFORM_NATIVE) && defined(EENK_ENABLE_ZCODE)

#include <eenk/EenkZBlorb.h>
#include <eenk/EenkZLexicon.h>
#include <eenk/EenkZMachine.h>
#include <eenk/EenkZQuetzal.h>
#include <eenk/EenkZSession.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <unity.h>
#include <vector>

namespace {

void writeBE16(std::vector<uint8_t>& buf, size_t off, uint16_t v) {
  buf[off] = static_cast<uint8_t>(v >> 8);
  buf[off + 1] = static_cast<uint8_t>(v & 0xFFu);
}

void writeBE32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off] = static_cast<uint8_t>(v >> 24);
  buf[off + 1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  buf[off + 2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  buf[off + 3] = static_cast<uint8_t>(v & 0xFFu);
}

// Encode ASCII lowercase + space/newline/punctuation into v3 Z-characters (2-byte packed words).
std::vector<uint8_t> encodeZStringV3(const std::string& s) {
  static const char* kA0 = "abcdefghijklmnopqrstuvwxyz";
  static const char* kA1 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  static const char* kA2 = " \n0123456789.,!?_#'\"/\\-:()";

  std::vector<uint8_t> zc;
  for (char c : s) {
    if (c == ' ') {
      zc.push_back(0);
    } else if (c == '\n') {
      zc.push_back(5);
      zc.push_back(7);
    } else if (const char* p0 = std::strchr(kA0, c)) {
      zc.push_back(static_cast<uint8_t>(6 + (p0 - kA0)));
    } else if (const char* p1 = std::strchr(kA1, c)) {
      zc.push_back(4);
      zc.push_back(static_cast<uint8_t>(6 + (p1 - kA1)));
    } else if (const char* p2 = std::strchr(kA2, c)) {
      zc.push_back(5);
      zc.push_back(static_cast<uint8_t>(6 + (p2 - kA2)));
    } else {
      zc.push_back(0);
    }
  }
  while (zc.empty() || (zc.size() % 3) != 0) zc.push_back(5);

  std::vector<uint8_t> out;
  for (size_t i = 0; i < zc.size(); i += 3) {
    uint16_t word = static_cast<uint16_t>(((zc[i] & 0x1Fu) << 10) |
                                          ((zc[i + 1] & 0x1Fu) << 5) |
                                          (zc[i + 2] & 0x1Fu));
    if (i + 3 == zc.size()) word |= 0x8000u;
    out.push_back(static_cast<uint8_t>(word >> 8));
    out.push_back(static_cast<uint8_t>(word & 0xFFu));
  }
  return out;
}

// Encode a 4-byte v3 dictionary entry word (6 Z-chars padded with 5).
void encodeDictWordV3(const char* word, uint8_t out4[4]) {
  uint8_t zc[6] = {5, 5, 5, 5, 5, 5};
  size_t n = 0;
  for (size_t i = 0; word[i] && n < 6; ++i) {
    char c = word[i];
    if (c >= 'a' && c <= 'z') zc[n++] = static_cast<uint8_t>(6 + (c - 'a'));
  }
  uint16_t w0 = static_cast<uint16_t>((zc[0] << 10) | (zc[1] << 5) | zc[2]);
  uint16_t w1 = static_cast<uint16_t>(0x8000u | (zc[3] << 10) | (zc[4] << 5) | zc[5]);
  out4[0] = static_cast<uint8_t>(w0 >> 8);
  out4[1] = static_cast<uint8_t>(w0 & 0xFFu);
  out4[2] = static_cast<uint8_t>(w1 >> 8);
  out4[3] = static_cast<uint8_t>(w1 & 0xFFu);
}

}  // namespace

// Build a valid self-contained Z-machine v3 binary that prints an opening room
// description, loops on SREAD with a dictionary of common verbs/nouns, and
// echoes a response on each command. Used by both EenkZCore unit tests and
// ZMachineEngine golden screenshot tests (zero external fixtures required).
std::vector<uint8_t> buildSyntheticZ3Story() {
  // Memory map:
  //   0x0000..0x003F  Header (64B)
  //   0x0040..0x007F  Dynamic buffers (text buffer @ 0x40, parse buffer @ 0x80)
  //   0x00C0..0x01BF  Globals table (240*2 = 480B -> 0x00C0..0x029F)
  //   0x02A0..0x033F  Object table (31 defaults @ 0x2A0..0x2DD + obj #1 @ 0x2DE)
  //   0x0340..0x035F  Object #1 short name ("West of House")
  //   0x0380..0x047F  Static memory: Dictionary (sorted alphabetically)
  //   0x0500..        High memory: Main routine (print + loop sread + print)
  std::vector<uint8_t> mem(0x0900, 0);

  constexpr uint16_t kTextBuf = 0x0040;
  constexpr uint16_t kParseBuf = 0x0080;
  constexpr uint16_t kGlobals = 0x00C0;
  constexpr uint16_t kObjTable = 0x02A0;
  constexpr uint16_t kObj1Props = 0x0340;
  constexpr uint16_t kDictAddr = 0x0380;
  constexpr uint16_t kStaticMem = 0x0380;
  constexpr uint16_t kHighMem = 0x0500;
  constexpr uint16_t kInitialPC = 0x0500;

  // Header
  mem[0x00] = 3;  // Version 3
  writeBE16(mem, 0x02, 42);  // Release 42
  writeBE16(mem, 0x04, kHighMem);
  writeBE16(mem, 0x06, kInitialPC);
  writeBE16(mem, 0x08, kDictAddr);
  writeBE16(mem, 0x0A, kObjTable);
  writeBE16(mem, 0x0C, kGlobals);
  writeBE16(mem, 0x0E, kStaticMem);
  std::memcpy(&mem[0x12], "260101", 6);  // Serial

  // Text/parse buffer headers
  mem[kTextBuf] = 60;
  mem[kParseBuf] = 10;

  // Global 0 (location object = 1), Global 1 (score = 12), Global 2 (turns = 3)
  writeBE16(mem, kGlobals + 0, 1);
  writeBE16(mem, kGlobals + 2, 12);
  writeBE16(mem, kGlobals + 4, 3);

  // Object #1 entry at kObjTable + 62 (31*2 defaults)
  const size_t obj1 = kObjTable + 62;
  writeBE16(mem, obj1 + 7, kObj1Props);
  auto roomName = encodeZStringV3("West of House");
  mem[kObj1Props] = static_cast<uint8_t>(roomName.size() / 2);
  std::memcpy(&mem[kObj1Props + 1], roomName.data(), roomName.size());

  // Dictionary (strictly sorted ASCII order for binary search)
  static const char* kWords[] = {
      "door", "drop", "east", "examin", "house", "invent", "lamp",
      "look", "mailbo", "north", "open", "put", "read", "south",
      "take", "west",
  };
  constexpr size_t kWordCount = sizeof(kWords) / sizeof(kWords[0]);
  size_t dp = kDictAddr;
  mem[dp++] = 3;  // 3 word separators
  mem[dp++] = '.';
  mem[dp++] = ',';
  mem[dp++] = '"';
  mem[dp++] = 7;  // Entry length (4 bytes word + 3 bytes data)
  writeBE16(mem, dp, static_cast<uint16_t>(kWordCount));
  dp += 2;
  for (size_t i = 0; i < kWordCount; ++i) {
    encodeDictWordV3(kWords[i], &mem[dp]);
    dp += 7;
  }

  // Code at kInitialPC:
  //   print "West of House\nYou are standing in an open field west of a white house, with a boarded front door.\nThere is a small mailbox here.\n"
  //   loop:
  //     sread kTextBuf, kParseBuf
  //     print "Opening the small mailbox reveals a brass lamp.\n"
  //     jump back to loop
  size_t pc = kInitialPC;
  // 0OP:2 (print) = 0xB2
  mem[pc++] = 0xB2;
  auto intro = encodeZStringV3(
      "West of House\n"
      "You are standing in an open field west of a white house, with a boarded front door.\n"
      "There is a small mailbox here.\n");
  std::memcpy(&mem[pc], intro.data(), intro.size());
  pc += intro.size();

  const size_t loopPc = pc;
  // VAR:4 (sread) = 0xE4, operand types: 0b00_00_11_11 = 0x0F (2 large constants)
  mem[pc++] = 0xE4;
  mem[pc++] = 0x0F;
  writeBE16(mem, pc, kTextBuf);
  pc += 2;
  writeBE16(mem, pc, kParseBuf);
  pc += 2;

  // Increment turns global (global #2 = variable 0x12): 1OP:5 (inc) = 0x95 (small const 0x12)
  mem[pc++] = 0x95;
  mem[pc++] = 0x12;

  // 0OP:2 (print) reply
  mem[pc++] = 0xB2;
  auto reply = encodeZStringV3("Opening the small mailbox reveals a brass lamp.\n");
  std::memcpy(&mem[pc], reply.data(), reply.size());
  pc += reply.size();

  // 1OP:12 (jump) = 0x8C with 16-bit signed offset: dest = next_pc + offset - 2
  mem[pc++] = 0x8C;
  const int32_t nextPc = static_cast<int32_t>(pc + 2);
  const int16_t rel = static_cast<int16_t>(static_cast<int32_t>(loopPc) - nextPc + 2);
  writeBE16(mem, pc, static_cast<uint16_t>(rel));
  pc += 2;

  // Update file length (v3: size / 2) and checksum
  writeBE16(mem, 0x1A, static_cast<uint16_t>(mem.size() / 2));
  uint16_t chk = 0;
  for (size_t i = 0x40; i < mem.size(); ++i) chk = static_cast<uint16_t>(chk + mem[i]);
  writeBE16(mem, 0x1C, chk);

  return mem;
}

void test_eenk_zcore_blorb_probe_and_ifid() {
  TEST_ASSERT_TRUE(eenk::isZStoryFilename("zork1.z3"));
  TEST_ASSERT_TRUE(eenk::isZStoryFilename("Galatea.zblorb"));
  TEST_ASSERT_TRUE(eenk::isZStoryFilename("STORY.Z8"));
  TEST_ASSERT_FALSE(eenk::isZStoryFilename("arthur.z6"));
  TEST_ASSERT_FALSE(eenk::isZStoryFilename("story.bin"));

  auto z3 = buildSyntheticZ3Story();
  std::string ifid = eenk::computeZCodeIfid(z3.data());
  TEST_ASSERT_TRUE(ifid.rfind("ZCODE-42-260101-", 0) == 0);

  // Wrap in a synthetic Z-Blorb with RIdx + ZCOD + PNG  + Fspc + IFmd
  auto makeChunk = [](const char id[4], const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> c(8 + payload.size() + (payload.size() & 1u), 0);
    std::memcpy(c.data(), id, 4);
    writeBE32(c, 4, static_cast<uint32_t>(payload.size()));
    std::memcpy(c.data() + 8, payload.data(), payload.size());
    return c;
  };

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::string xmlStr =
      "<?xml version=\"1.0\"?><ifindex><story>"
      "<identification><ifid>ZCODE-42-260101-ABCD</ifid></identification>"
      "<bibliographic><title>House &amp; Mailbox</title><author>Test Author</author>"
      "<headline>A tiny parser test</headline>"
      "<description>Explore the field.<br/>Open the mailbox.</description></bibliographic>"
      "</story></ifindex>";
  std::vector<uint8_t> xml(xmlStr.begin(), xmlStr.end());
  std::vector<uint8_t> fspc(4, 0);
  writeBE32(fspc, 0, 1);

  auto cZcod = makeChunk("ZCOD", z3);
  auto cPng = makeChunk("PNG ", png);
  auto cFspc = makeChunk("Fspc", fspc);
  auto cIfmd = makeChunk("IFmd", xml);

  std::vector<uint8_t> ridxPayload(4 + 24, 0);
  writeBE32(ridxPayload, 0, 2);
  const uint32_t zcodOff = 12 + 8 + static_cast<uint32_t>(ridxPayload.size());
  const uint32_t pngOff = zcodOff + static_cast<uint32_t>(cZcod.size());
  std::memcpy(ridxPayload.data() + 4, "Exec", 4);
  writeBE32(ridxPayload, 8, 0);
  writeBE32(ridxPayload, 12, zcodOff);
  std::memcpy(ridxPayload.data() + 16, "Pict", 4);
  writeBE32(ridxPayload, 20, 1);
  writeBE32(ridxPayload, 24, pngOff);
  auto cRidx = makeChunk("RIdx", ridxPayload);

  std::vector<uint8_t> blorb;
  const uint32_t bodyLen = static_cast<uint32_t>(4 + cRidx.size() + cZcod.size() +
                                                 cPng.size() + cFspc.size() + cIfmd.size());
  blorb.resize(12, 0);
  std::memcpy(blorb.data(), "FORM", 4);
  writeBE32(blorb, 4, bodyLen);
  std::memcpy(blorb.data() + 8, "IFRS", 4);
  for (const auto* ch : {&cRidx, &cZcod, &cPng, &cFspc, &cIfmd}) {
    blorb.insert(blorb.end(), ch->begin(), ch->end());
  }

  eenk::ZBlorbInfo info{};
  TEST_ASSERT_TRUE(eenk::parseZStoryContainer(blorb.data(), blorb.size(), info));
  TEST_ASSERT_TRUE(info.isBlorb);
  TEST_ASSERT_EQUAL_UINT32(z3.size(), info.zcodeSize);
  TEST_ASSERT_EQUAL_STRING("House & Mailbox", info.title.c_str());
  TEST_ASSERT_EQUAL_STRING("Test Author", info.author.c_str());
  TEST_ASSERT_EQUAL_STRING("A tiny parser test", info.headline.c_str());
  TEST_ASSERT_EQUAL_STRING("ZCODE-42-260101-ABCD", info.ifid.c_str());
  TEST_ASSERT_EQUAL_UINT32(png.size(), info.coverSize);
  TEST_ASSERT_TRUE(info.coverIsPng);
}

void test_eenk_zcore_session_quetzal_and_undo() {
  eenk::ZSession session;
  TEST_ASSERT_TRUE(session.loadFromBuffer(buildSyntheticZ3Story(), "House", 42u));
  session.advance();

  TEST_ASSERT_EQUAL_INT(static_cast<int>(eenk::ZStepStatus::NeedLineInput),
                        static_cast<int>(session.vm().status()));
  TEST_ASSERT_EQUAL_STRING("West of House", session.currentLocation().c_str());
  TEST_ASSERT_FALSE(session.paragraphs().empty());

  // Smart Strip should suggest core verbs when empty, then room nouns after a verb
  auto chips0 = session.buildSmartStripChips(4);
  TEST_ASSERT_FALSE(chips0.empty());
  session.appendToken("open");
  auto chips1 = session.buildSmartStripChips(4);
  TEST_ASSERT_FALSE(chips1.empty());
  session.clearCommand();

  // Submit command -> turns increment (3 -> 4), reply printed, auto-undo available
  TEST_ASSERT_TRUE(session.submitCommand("open mailbox", "[Undid]"));
  auto slAfter = session.vm().getStatusLine();
  TEST_ASSERT_TRUE(slAfter.valid);
  TEST_ASSERT_EQUAL_INT(4, slAfter.movesOrMins);
  TEST_ASSERT_TRUE(session.vm().canAutoUndo());

  // Export Quetzal save and restore into a second ZSession
  std::vector<uint8_t> qtz;
  TEST_ASSERT_TRUE(session.exportSave(qtz));
  TEST_ASSERT_TRUE(qtz.size() > 32);

  eenk::ZSession restored;
  TEST_ASSERT_TRUE(restored.loadFromBuffer(buildSyntheticZ3Story(), "House", 42u));
  TEST_ASSERT_TRUE(restored.importSave(qtz.data(), qtz.size()));
  auto slRestored = restored.vm().getStatusLine();
  TEST_ASSERT_EQUAL_INT(4, slRestored.movesOrMins);

  // Auto-undo reverts turn count back to 3
  TEST_ASSERT_TRUE(session.performUndo("[Undid]"));
  auto slUndid = session.vm().getStatusLine();
  TEST_ASSERT_EQUAL_INT(3, slUndid.movesOrMins);
}

#endif  // PLATFORM_NATIVE && EENK_ENABLE_ZCODE
