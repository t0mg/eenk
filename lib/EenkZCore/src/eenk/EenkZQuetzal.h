#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace eenk {

struct ZFrame {
  uint32_t returnPC = 0;
  uint8_t flags = 0;        // bit 4 = discard result (1), bits 0..3 = local count
  uint8_t storeVar = 0;
  uint8_t argMask = 0;      // bit i = argument i supplied
  uint16_t locals[15] = {};
  uint32_t stackBase = 0;   // index into VM evalStack where this frame's eval stack begins
};

struct ZSnapshotState {
  uint16_t release = 0;
  uint8_t serial[6] = {};
  uint16_t checksum = 0;
  uint32_t pc = 0;
  std::vector<uint8_t> dynamicMem;
  std::vector<ZFrame> frames;
  std::vector<uint16_t> evalStack;
};

// Serialize a Z-machine snapshot into standard Quetzal 1.4 IFF ("FORM....IFZS")
// using CMem (XOR-compressed against originalStory dynamic memory) + IFhd + Stks.
bool encodeQuetzal(const ZSnapshotState& state,
                   const uint8_t* originalStory,
                   size_t originalSize,
                   std::vector<uint8_t>& outBytes);

// Deserialize a Quetzal 1.4 IFF save into `outState`, verifying IFhd matches
// the loaded story (release, serial, checksum) and reconstructing dynamicMem.
bool decodeQuetzal(const uint8_t* data,
                   size_t size,
                   const uint8_t* originalStory,
                   size_t originalSize,
                   size_t dynamicSize,
                   ZSnapshotState& outState);

}  // namespace eenk
