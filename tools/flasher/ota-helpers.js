/**
 * ota-helpers.js — Pure ESP32 partition-table, otadata, and esp_app_desc helpers
 * for OTA-slot-aware dual-boot installation in the eenk Web Serial Flasher.
 *
 * Zero dependencies. Works both in the browser (window.EenkOtaHelpers) and
 * in Node.js (module.exports) for unit testing.
 */
(function (root, factory) {
  const api = factory();
  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }
  if (root) {
    root.EenkOtaHelpers = api;
  }
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
  'use strict';

  const PARTITION_TABLE_OFFSET = 0x8000;
  const PARTITION_TABLE_READ_SIZE = 4096;
  const PARTITION_ENTRY_SIZE = 32;
  const PARTITION_MAGIC_0 = 0xAA;
  const PARTITION_MAGIC_1 = 0x50;
  const PARTITION_MD5_0 = 0xEB;
  const PARTITION_MD5_1 = 0xEB;

  const PART_TYPE_APP = 0x00;
  const PART_TYPE_DATA = 0x01;
  const PART_SUBTYPE_APP_OTA_0 = 0x10;
  const PART_SUBTYPE_APP_OTA_1 = 0x11;
  const PART_SUBTYPE_DATA_OTA = 0x00;
  const PART_SUBTYPE_DATA_FAT = 0x81;
  const PART_SUBTYPE_DATA_SPIFFS = 0x82;

  const OTADATA_SECTOR_SIZE = 4096;
  const OTA_IMG_INVALID = 3;
  const OTA_IMG_ABORTED = 4;
  const OTA_IMG_UNDEFINED = 0xFFFFFFFF;

  const IMAGE_MAGIC = 0xE9;
  const APP_DESC_OFFSET = 0x20;
  const APP_DESC_MAGIC = 0xABCD5432;
  const APP_DESC_PROBE_SIZE = 512; // >= 32 + 256 = 288 bytes, 4-byte aligned
  const KNOWN_FW_SCAN_SIZE = 128 * 1024; // Covers CrossPoint (~27 KB) & CrossPlay (~95 KB)

  function readU32LE(buf, off) {
    return (
      (buf[off]) |
      (buf[off + 1] << 8) |
      (buf[off + 2] << 16) |
      (buf[off + 3] << 24)
    ) >>> 0;
  }

  function writeU32LE(buf, off, val) {
    buf[off] = val & 0xFF;
    buf[off + 1] = (val >>> 8) & 0xFF;
    buf[off + 2] = (val >>> 16) & 0xFF;
    buf[off + 3] = (val >>> 24) & 0xFF;
  }

  function readCleanAscii(buf, off, maxLen) {
    let out = '';
    for (let i = 0; i < maxLen && off + i < buf.length; i++) {
      const c = buf[off + i];
      if (c === 0) break;
      if (c >= 0x20 && c < 0x7F) out += String.fromCharCode(c);
    }
    return out;
  }

  function indexOfAscii(buf, needle) {
    if (!buf || !needle || buf.length < needle.length) return -1;
    const nLen = needle.length;
    const first = needle.charCodeAt(0);
    const limit = buf.length - nLen;
    for (let i = 0; i <= limit; i++) {
      if (buf[i] !== first) continue;
      let match = true;
      for (let j = 1; j < nLen; j++) {
        if (buf[i + j] !== needle.charCodeAt(j)) {
          match = false;
          break;
        }
      }
      if (match) return i;
    }
    return -1;
  }

  /**
   * ESP-IDF ROM CRC32-LE with init = UINT32_MAX over the 4-byte LE ota_seq.
   * Matches esp_rom_crc32_le(UINT32_MAX, &seq, 4) and boot_app0.bin verbatim.
   */
  function computeOtaSeqCrc(seq) {
    let crc = 0; // ~0xFFFFFFFF === 0
    for (let i = 0; i < 4; i++) {
      crc ^= (seq >>> (i * 8)) & 0xFF;
      for (let b = 0; b < 8; b++) {
        crc = (crc & 1) ? ((crc >>> 1) ^ 0xEDB88320) : (crc >>> 1);
      }
    }
    return (~crc) >>> 0;
  }

  /**
   * Parse an ESP32 binary partition table (read from 0x8000).
   */
  function parsePartitionTable(buf) {
    const partitions = [];
    let otaData = null;
    let ota0 = null;
    let ota1 = null;
    let hasCachePartition = false;

    const maxEntries = Math.floor(Math.min(buf.length, 3072) / PARTITION_ENTRY_SIZE);
    for (let i = 0; i < maxEntries; i++) {
      const off = i * PARTITION_ENTRY_SIZE;
      const m0 = buf[off];
      const m1 = buf[off + 1];
      if (m0 === 0xFF && m1 === 0xFF) break;
      if (m0 === PARTITION_MD5_0 && m1 === PARTITION_MD5_1) break;
      if (m0 !== PARTITION_MAGIC_0 || m1 !== PARTITION_MAGIC_1) break;

      const entry = {
        type: buf[off + 2],
        subtype: buf[off + 3],
        offset: readU32LE(buf, off + 4),
        size: readU32LE(buf, off + 8),
        label: readCleanAscii(buf, off + 12, 16),
        flags: readU32LE(buf, off + 28),
      };
      partitions.push(entry);

      if (entry.type === PART_TYPE_DATA && entry.subtype === PART_SUBTYPE_DATA_OTA && !otaData) {
        otaData = entry;
      } else if (entry.type === PART_TYPE_APP && entry.subtype === PART_SUBTYPE_APP_OTA_0 && !ota0) {
        ota0 = entry;
      } else if (entry.type === PART_TYPE_APP && entry.subtype === PART_SUBTYPE_APP_OTA_1 && !ota1) {
        ota1 = entry;
      }

      if (
        entry.type === PART_TYPE_DATA &&
        ((entry.subtype === PART_SUBTYPE_DATA_SPIFFS && entry.label === 'spiffs') ||
          (entry.subtype === PART_SUBTYPE_DATA_FAT && entry.label === 'ink_cache'))
      ) {
        hasCachePartition = true;
      }
    }

    return { partitions, otaData, ota0, ota1, hasCachePartition };
  }

  /**
   * Parse the 8 KB otadata partition (two 4 KB sectors).
   * Mirrors src/fwupdate/OtaBootSwitch.cpp.
   */
  function parseOtaData(buf) {
    let activeSlotIdx = -1;
    let activeSeq = 0;

    for (let i = 0; i < 2; i++) {
      const off = i * OTADATA_SECTOR_SIZE;
      if (off + 32 > buf.length) continue;
      const otaSeq = readU32LE(buf, off);
      const otaState = readU32LE(buf, off + 24);
      const crc = readU32LE(buf, off + 28);

      if (otaSeq === 0xFFFFFFFF || otaSeq === 0) continue;
      if (crc !== computeOtaSeqCrc(otaSeq)) continue;
      if (otaState === OTA_IMG_INVALID || otaState === OTA_IMG_ABORTED) continue;

      if (activeSlotIdx < 0 || otaSeq > activeSeq) {
        activeSlotIdx = i;
        activeSeq = otaSeq;
      }
    }

    // Blank otadata defaults to ota_0 in ESP-IDF's bootloader.
    const activeOtaIdx = activeSlotIdx < 0 ? 0 : ((activeSeq - 1) % 2);
    return { activeSlotIdx, activeSeq, activeOtaIdx };
  }

  /**
   * Build a 4 KB otadata sector selecting the OTA slot matching newSeq.
   * Uses ESP_OTA_IMG_UNDEFINED (0xFFFFFFFF), matching Espressif's boot_app0.bin.
   */
  function buildOtaDataSector(newSeq) {
    const sector = new Uint8Array(OTADATA_SECTOR_SIZE);
    sector.fill(0xFF);
    writeU32LE(sector, 0, newSeq >>> 0);
    // bytes [4..23] remain 0xFF (seq_label)
    writeU32LE(sector, 24, OTA_IMG_UNDEFINED);
    writeU32LE(sector, 28, computeOtaSeqCrc(newSeq >>> 0));
    return sector;
  }

  /**
   * Parse the esp_image_header_t + esp_app_desc_t prefix of an app slot.
   * Mirrors src/fwupdate/OtaSlotDesc.h.
   */
  function parseAppDesc(buf) {
    const empty = {
      valid: false,
      projectName: '',
      version: '',
      isEenk: false,
      needsSignatureScan: false,
      shortName: 'empty',
      displayName: 'empty',
    };
    if (!buf || buf.length < APP_DESC_OFFSET + 256) return empty;
    if (buf[0] !== IMAGE_MAGIC) return empty;

    const magic = readU32LE(buf, APP_DESC_OFFSET);
    if (magic !== APP_DESC_MAGIC) return empty;

    const version = readCleanAscii(buf, APP_DESC_OFFSET + 0x10, 32);
    const projectName = readCleanAscii(buf, APP_DESC_OFFSET + 0x30, 32);
    const isEenk = projectName === 'eenk';
    const hasMeaningfulName = projectName.length > 0 && projectName !== 'arduino-lib-builder';

    let shortName;
    let displayName;
    if (isEenk) {
      shortName = 'eenk';
      displayName = version ? `eenk (${version})` : 'eenk';
    } else if (hasMeaningfulName) {
      shortName = projectName;
      displayName = version ? `${projectName} (${version})` : projectName;
    } else {
      shortName = 'Other firmware';
      displayName = 'Other firmware';
    }

    return {
      valid: true,
      projectName,
      version,
      isEenk,
      needsSignatureScan: !isEenk && !hasMeaningfulName,
      shortName,
      displayName,
    };
  }

  /**
   * Scan the first ~128 KB of an unmodified Arduino-ESP32 firmware image for
   * known firmware markers (CrossPlay before CrossPoint since CrossPlay is a fork).
   * Mirrors KnownAppScanner in src/fwupdate/OtaSlotDesc.h.
   */
  function detectKnownFirmwareName(buf) {
    if (indexOfAscii(buf, 'CrossPlay-ESP32-') >= 0) return 'CrossPlay';
    if (indexOfAscii(buf, 'CrossPoint-ESP32-') >= 0) return 'CrossPoint';
    return '';
  }

  /**
   * Apply a detected fallback name (e.g. 'CrossPoint' / 'CrossPlay') to a slot info object.
   */
  function applyKnownFirmwareName(slotInfo, detectedName) {
    if (!slotInfo || !slotInfo.valid || !detectedName) return slotInfo;
    return {
      ...slotInfo,
      projectName: detectedName,
      needsSignatureScan: false,
      shortName: detectedName,
      displayName: detectedName,
    };
  }

  /**
   * Validate partition table compatibility before downloading or prompting.
   */
  function validatePartitionLayout({ target, partTable }) {
    if (!partTable || !partTable.otaData || partTable.otaData.size < 2 * OTADATA_SECTOR_SIZE ||
        !partTable.ota0 || !partTable.ota1) {
      return {
        ok: false,
        needsCleanInstall: true,
        error: 'Incompatible or legacy partition table detected (e.g. eenk 0.1.x). Go back and choose "Clean Install (Erase All)" to upgrade to the shared A/B layout.',
      };
    }

    const isC3 = (target === 'X3' || target === 'X4');
    if (isC3 && !partTable.hasCachePartition) {
      return {
        ok: false,
        needsCleanInstall: true,
        error: 'This X3/X4 partition table has no story cache partition (spiffs). Go back and choose "Clean Install (Erase All)" to install the standard A/B layout.',
      };
    }

    return { ok: true };
  }

  /**
   * Decide which OTA slot to write and compute the updated otadata sector.
   *
   * strategy:
   *   - 'dualboot' (default): preserve non-eenk firmware in the other slot
   *   - 'overwrite': overwrite the detected non-eenk firmware slot directly
   *
   * Also reports `otherFirmwarePresent` so the UI knows when to ask the user
   * whether they want dual-boot or overwrite before writing flash.
   */
  function planOtaInstall({ target, partTable, otaState, slot0, slot1, appSize = 0, strategy = 'dualboot' }) {
    const layoutCheck = validatePartitionLayout({ target, partTable });
    if (!layoutCheck.ok) return layoutCheck;

    const slots = [slot0, slot1];
    const parts = [partTable.ota0, partTable.ota1];
    const hasOther0 = slot0.valid && !slot0.isEenk;
    const hasOther1 = slot1.valid && !slot1.isEenk;
    const otherFirmwarePresent = hasOther0 || hasOther1;
    const alreadyDualBoot = (slot0.isEenk && hasOther1) || (slot1.isEenk && hasOther0);

    // Pick default (dual-boot-preserving) target slot and alternative (overwrite) slot.
    let dualBootTargetIdx;
    let overwriteTargetIdx;
    let baseReason;

    if (slot0.isEenk && !slot1.isEenk) {
      dualBootTargetIdx = 0;
      overwriteTargetIdx = hasOther1 ? 1 : 0;
      baseReason = hasOther1 ? 'update-eenk-preserve-other' : 'update-eenk-single';
    } else if (slot1.isEenk && !slot0.isEenk) {
      dualBootTargetIdx = 1;
      overwriteTargetIdx = hasOther0 ? 0 : 1;
      baseReason = hasOther0 ? 'update-eenk-preserve-other' : 'update-eenk-single';
    } else if (slot0.isEenk && slot1.isEenk) {
      dualBootTargetIdx = 1 - otaState.activeOtaIdx;
      overwriteTargetIdx = dualBootTargetIdx;
      baseReason = 'update-eenk-ab';
    } else if (!slot0.valid && slot1.valid) {
      dualBootTargetIdx = 0;
      overwriteTargetIdx = 1;
      baseReason = 'install-empty-slot-dualboot';
    } else if (slot0.valid && !slot1.valid) {
      dualBootTargetIdx = 1;
      overwriteTargetIdx = 0;
      baseReason = 'install-empty-slot-dualboot';
    } else if (!slot0.valid && !slot1.valid) {
      dualBootTargetIdx = 0;
      overwriteTargetIdx = 0;
      baseReason = 'install-fresh';
    } else {
      // Both slots have valid non-"eenk" images (e.g. CrossPoint + Stock).
      // Dual-boot preserves the active firmware; overwrite replaces the active firmware.
      dualBootTargetIdx = 1 - otaState.activeOtaIdx;
      overwriteTargetIdx = otaState.activeOtaIdx;
      baseReason = 'install-inactive-dualboot';
    }

    const useOverwrite = (strategy === 'overwrite' && otherFirmwarePresent);
    const targetOtaIdx = useOverwrite ? overwriteTargetIdx : dualBootTargetIdx;
    const reason = useOverwrite ? 'overwrite-other' : baseReason;

    const targetPartition = parts[targetOtaIdx];
    const targetSlot = slots[targetOtaIdx];
    const otherOtaIdx = 1 - targetOtaIdx;
    const otherPartition = parts[otherOtaIdx];
    const otherSlot = slots[otherOtaIdx];

    // Identify the "other" firmware being preserved (dualboot) or replaced (overwrite) for UI copy.
    const detectedOtherIdx = hasOther0 && hasOther1 ? otaState.activeOtaIdx : (hasOther0 ? 0 : (hasOther1 ? 1 : -1));
    const detectedOtherSlot = detectedOtherIdx >= 0 ? slots[detectedOtherIdx] : null;
    const detectedOtherPartition = detectedOtherIdx >= 0 ? parts[detectedOtherIdx] : null;

    if (appSize > 0 && appSize > targetPartition.size) {
      return {
        ok: false,
        needsCleanInstall: true,
        error: `Firmware (${(appSize / 1024).toFixed(0)} KB) exceeds ${targetPartition.label} size (${(targetPartition.size / 1024).toFixed(0)} KB). Go back and choose "Clean Install (Erase All)".`,
      };
    }

    let newSeq = otaState.activeSeq + 1;
    while (((newSeq - 1) % 2) !== targetOtaIdx) {
      newSeq++;
    }

    const otaSectorIdx = (otaState.activeSlotIdx === 0) ? 1 : 0;
    const otaSectorAddr = partTable.otaData.offset + otaSectorIdx * OTADATA_SECTOR_SIZE;

    return {
      ok: true,
      strategy: useOverwrite ? 'overwrite' : 'dualboot',
      otherFirmwarePresent,
      alreadyDualBoot,
      detectedOtherIdx,
      detectedOtherPartition,
      detectedOtherShortName: detectedOtherSlot ? detectedOtherSlot.shortName : '',
      detectedOtherDisplayName: detectedOtherSlot ? detectedOtherSlot.displayName : '',
      dualBootTargetPartition: parts[dualBootTargetIdx],
      overwriteTargetPartition: parts[overwriteTargetIdx],
      targetOtaIdx,
      targetPartition,
      targetSlot,
      otherOtaIdx,
      otherPartition,
      otherValid: otherSlot.valid,
      otherShortName: otherSlot.shortName,
      otherDisplayName: otherSlot.displayName,
      reason,
      newSeq,
      otaSectorIdx,
      otaSectorAddr,
    };
  }

  /**
   * Plan an instant OTA boot-slot swap (flipping otadata to the other slot without
   * erasing or writing either app partition).
   */
  function planOtaSwap({ partTable, otaState, slot0, slot1 }) {
    if (!partTable || !partTable.otaData || partTable.otaData.size < 2 * OTADATA_SECTOR_SIZE ||
        !partTable.ota0 || !partTable.ota1) {
      return {
        ok: false,
        error: 'Incompatible or legacy partition table detected. This device does not have dual A/B OTA slots to switch between.',
      };
    }

    const slots = [slot0, slot1];
    const parts = [partTable.ota0, partTable.ota1];
    const currentOtaIdx = otaState.activeOtaIdx === 1 ? 1 : 0;
    const targetOtaIdx = 1 - currentOtaIdx;

    const currentPartition = parts[currentOtaIdx];
    const currentSlot = slots[currentOtaIdx];
    const targetPartition = parts[targetOtaIdx];
    const targetSlot = slots[targetOtaIdx];

    if (!targetSlot || !targetSlot.valid) {
      return {
        ok: false,
        error: `Cannot switch: the inactive slot (${targetPartition.label}) is empty or does not contain a valid firmware image.`,
      };
    }

    let newSeq = otaState.activeSeq + 1;
    while (((newSeq - 1) % 2) !== targetOtaIdx) {
      newSeq++;
    }

    const otaSectorIdx = (otaState.activeSlotIdx === 0) ? 1 : 0;
    const otaSectorAddr = partTable.otaData.offset + otaSectorIdx * OTADATA_SECTOR_SIZE;

    return {
      ok: true,
      currentOtaIdx,
      currentPartition,
      currentSlot,
      targetOtaIdx,
      targetPartition,
      targetSlot,
      newSeq,
      otaSectorIdx,
      otaSectorAddr,
    };
  }

  return {
    PARTITION_TABLE_OFFSET,
    PARTITION_TABLE_READ_SIZE,
    OTADATA_SECTOR_SIZE,
    APP_DESC_PROBE_SIZE,
    KNOWN_FW_SCAN_SIZE,
    computeOtaSeqCrc,
    parsePartitionTable,
    parseOtaData,
    buildOtaDataSector,
    parseAppDesc,
    detectKnownFirmwareName,
    applyKnownFirmwareName,
    validatePartitionLayout,
    planOtaInstall,
    planOtaSwap,
  };
}));
