/**
 * test/test_flasher_ota.js — Automated unit tests for the OTA-slot-aware
 * Web Flasher (tools/flasher/ota-helpers.js + HTML/JS wiring).
 *
 * Run with: node --test test/test_flasher_ota.js
 */
'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const REPO_ROOT = path.resolve(__dirname, '..');
const H = require(path.join(REPO_ROOT, 'tools/flasher/ota-helpers.js'));

// ── Synthetic binary builders ────────────────────────────────────────────────

function writeU32LE(buf, off, val) {
  buf[off] = val & 0xFF;
  buf[off + 1] = (val >>> 8) & 0xFF;
  buf[off + 2] = (val >>> 16) & 0xFF;
  buf[off + 3] = (val >>> 24) & 0xFF;
}

function buildPartitionTableBin(entries) {
  const buf = new Uint8Array(H.PARTITION_TABLE_READ_SIZE);
  buf.fill(0xFF);
  entries.forEach((e, idx) => {
    const off = idx * 32;
    buf[off] = 0xAA;
    buf[off + 1] = 0x50;
    buf[off + 2] = e.type;
    buf[off + 3] = e.subtype;
    writeU32LE(buf, off + 4, e.offset);
    writeU32LE(buf, off + 8, e.size);
    const labelBytes = Buffer.from(e.label, 'ascii');
    buf.set(labelBytes.subarray(0, 15), off + 12);
    buf[off + 12 + Math.min(labelBytes.length, 15)] = 0;
    writeU32LE(buf, off + 28, e.flags || 0);
  });
  // MD5 footer marker after last entry
  const footerOff = entries.length * 32;
  buf[footerOff] = 0xEB;
  buf[footerOff + 1] = 0xEB;
  return buf;
}

const STANDARD_AB_PARTITIONS = [
  { type: 0x01, subtype: 0x02, offset: 0x9000, size: 0x5000, label: 'nvs' },
  { type: 0x01, subtype: 0x00, offset: 0xe000, size: 0x2000, label: 'otadata' },
  { type: 0x00, subtype: 0x10, offset: 0x10000, size: 0x640000, label: 'app0' },
  { type: 0x00, subtype: 0x11, offset: 0x650000, size: 0x640000, label: 'app1' },
  { type: 0x01, subtype: 0x82, offset: 0xc90000, size: 0x360000, label: 'spiffs' },
  { type: 0x01, subtype: 0x03, offset: 0xff0000, size: 0x10000, label: 'coredump' },
];

const CROSSPLAY_S3_PARTITIONS = [
  { type: 0x01, subtype: 0x02, offset: 0x9000, size: 0x5000, label: 'nvs' },
  { type: 0x01, subtype: 0x00, offset: 0xe000, size: 0x2000, label: 'otadata' },
  { type: 0x00, subtype: 0x10, offset: 0x10000, size: 0x7f0000, label: 'app0' },
  { type: 0x00, subtype: 0x11, offset: 0x800000, size: 0x7f0000, label: 'app1' },
];

const LEGACY_01X_PARTITIONS = [
  { type: 0x01, subtype: 0x02, offset: 0x9000, size: 0x5000, label: 'nvs' },
  { type: 0x00, subtype: 0x00, offset: 0x10000, size: 0x300000, label: 'factory' },
  { type: 0x01, subtype: 0x81, offset: 0x800000, size: 0x7e0000, label: 'ink_cache' },
];

function buildAppHeader({ projectName, version, magic = 0xE9, descMagic = 0xABCD5432 }) {
  const buf = new Uint8Array(H.APP_DESC_PROBE_SIZE);
  buf[0] = magic;
  writeU32LE(buf, 0x20, descMagic);
  if (version) buf.set(Buffer.from(version, 'ascii').subarray(0, 31), 0x20 + 0x10);
  if (projectName) buf.set(Buffer.from(projectName, 'ascii').subarray(0, 31), 0x20 + 0x30);
  return buf;
}

function buildOtaDataBin(slot0, slot1) {
  const buf = new Uint8Array(2 * H.OTADATA_SECTOR_SIZE);
  buf.fill(0xFF);
  const writeSlot = (idx, s) => {
    if (!s) return;
    const off = idx * H.OTADATA_SECTOR_SIZE;
    writeU32LE(buf, off, s.seq);
    writeU32LE(buf, off + 24, s.state !== undefined ? s.state : 0xFFFFFFFF);
    writeU32LE(buf, off + 28, s.crc !== undefined ? s.crc : H.computeOtaSeqCrc(s.seq));
  };
  writeSlot(0, slot0);
  writeSlot(1, slot1);
  return buf;
}

// ── Tests ────────────────────────────────────────────────────────────────────

test('computeOtaSeqCrc matches ESP-IDF esp_rom_crc32_le(UINT32_MAX, ...)', () => {
  // Ground-truth values verified directly against Espressif boot_app0.bin
  assert.equal(H.computeOtaSeqCrc(0), 0xFFFFFFFF);
  assert.equal(H.computeOtaSeqCrc(1), 0x4743989A);
  assert.notEqual(H.computeOtaSeqCrc(2), H.computeOtaSeqCrc(1));
});

test('parsePartitionTable parses standard A/B, CrossPlay S3, and legacy 0.1.x layouts', () => {
  const std = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  assert.equal(std.partitions.length, 6);
  assert.equal(std.otaData.offset, 0xe000);
  assert.equal(std.otaData.size, 0x2000);
  assert.equal(std.ota0.offset, 0x10000);
  assert.equal(std.ota1.offset, 0x650000);
  assert.equal(std.hasCachePartition, true);

  const cp = H.parsePartitionTable(buildPartitionTableBin(CROSSPLAY_S3_PARTITIONS));
  assert.equal(cp.ota0.size, 0x7f0000);
  assert.equal(cp.ota1.offset, 0x800000);
  assert.equal(cp.hasCachePartition, false);

  const leg = H.parsePartitionTable(buildPartitionTableBin(LEGACY_01X_PARTITIONS));
  assert.equal(leg.otaData, null);
  assert.equal(leg.ota0, null);
  assert.equal(leg.ota1, null);
  assert.equal(leg.hasCachePartition, true);
});

test('parseOtaData selects highest valid seq and ignores invalid/aborted/bad-CRC entries', () => {
  // Blank otadata defaults to ota_0 (slot 0)
  const blank = new Uint8Array(2 * H.OTADATA_SECTOR_SIZE).fill(0xFF);
  assert.deepEqual(H.parseOtaData(blank), { activeSlotIdx: -1, activeSeq: 0, activeOtaIdx: 0 });

  // Normal boot_app0 state (seq=1 in sector 0)
  assert.deepEqual(H.parseOtaData(buildOtaDataBin({ seq: 1 }, null)), {
    activeSlotIdx: 0,
    activeSeq: 1,
    activeOtaIdx: 0,
  });

  // Sector 1 has higher seq=2 -> ota_1 active
  assert.deepEqual(H.parseOtaData(buildOtaDataBin({ seq: 1 }, { seq: 2 })), {
    activeSlotIdx: 1,
    activeSeq: 2,
    activeOtaIdx: 1,
  });

  // Sector 1 has INVALID state (3) -> falls back to sector 0
  assert.deepEqual(H.parseOtaData(buildOtaDataBin({ seq: 1 }, { seq: 2, state: 3 })), {
    activeSlotIdx: 0,
    activeSeq: 1,
    activeOtaIdx: 0,
  });

  // Sector 1 has ABORTED state (4) -> falls back to sector 0
  assert.deepEqual(H.parseOtaData(buildOtaDataBin({ seq: 1 }, { seq: 2, state: 4 })), {
    activeSlotIdx: 0,
    activeSeq: 1,
    activeOtaIdx: 0,
  });

  // Sector 1 has corrupted CRC -> falls back to sector 0
  assert.deepEqual(H.parseOtaData(buildOtaDataBin({ seq: 1 }, { seq: 2, crc: 0xDEADBEEF })), {
    activeSlotIdx: 0,
    activeSeq: 1,
    activeOtaIdx: 0,
  });
});

test('buildOtaDataSector produces a valid 4 KB sector that round-trips through parseOtaData', () => {
  const sec1 = H.buildOtaDataSector(1);
  const sec2 = H.buildOtaDataSector(2);
  assert.equal(sec1.length, 4096);
  assert.equal(sec2.length, 4096);

  const combined = new Uint8Array(8192);
  combined.set(sec1, 0);
  combined.set(sec2, 4096);
  assert.deepEqual(H.parseOtaData(combined), { activeSlotIdx: 1, activeSeq: 2, activeOtaIdx: 1 });
});

test('parseAppDesc distinguishes eenk, custom names, arduino-lib-builder, and empty flash', () => {
  const eenk = H.parseAppDesc(buildAppHeader({ projectName: 'eenk', version: 'v0.2.1' }));
  assert.equal(eenk.valid, true);
  assert.equal(eenk.isEenk, true);
  assert.equal(eenk.needsSignatureScan, false);
  assert.equal(eenk.shortName, 'eenk');
  assert.equal(eenk.displayName, 'eenk (v0.2.1)');

  const custom = H.parseAppDesc(buildAppHeader({ projectName: 'MicroSlate', version: '1.2' }));
  assert.equal(custom.valid, true);
  assert.equal(custom.isEenk, false);
  assert.equal(custom.needsSignatureScan, false);
  assert.equal(custom.shortName, 'MicroSlate');
  assert.equal(custom.displayName, 'MicroSlate (1.2)');

  const generic = H.parseAppDesc(buildAppHeader({ projectName: 'arduino-lib-builder', version: '1.0' }));
  assert.equal(generic.valid, true);
  assert.equal(generic.isEenk, false);
  assert.equal(generic.needsSignatureScan, true);
  assert.equal(generic.shortName, 'Other firmware');

  const empty = H.parseAppDesc(new Uint8Array(512).fill(0xFF));
  assert.equal(empty.valid, false);
  assert.equal(empty.shortName, 'empty');

  const badMagic = H.parseAppDesc(buildAppHeader({ projectName: 'eenk', descMagic: 0x12345678 }));
  assert.equal(badMagic.valid, false);
});

test('detectKnownFirmwareName and applyKnownFirmwareName prioritize CrossPlay over CrossPoint', () => {
  const enc = (s) => new Uint8Array(Buffer.from(s, 'ascii'));
  assert.equal(H.detectKnownFirmwareName(enc('prefix CrossPoint-ESP32-0.5 suffix')), 'CrossPoint');
  assert.equal(H.detectKnownFirmwareName(enc('CrossPoint-ESP32- and CrossPlay-ESP32-')), 'CrossPlay');
  assert.equal(H.detectKnownFirmwareName(enc('unrelated firmware binary')), '');

  const generic = H.parseAppDesc(buildAppHeader({ projectName: 'arduino-lib-builder', version: '1.0' }));
  const named = H.applyKnownFirmwareName(generic, 'CrossPoint');
  assert.equal(named.shortName, 'CrossPoint');
  assert.equal(named.displayName, 'CrossPoint');
  assert.equal(named.needsSignatureScan, false);
});

test('validatePartitionLayout enforces A/B slots and C3 story cache partition', () => {
  const std = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  const cpS3 = H.parsePartitionTable(buildPartitionTableBin(CROSSPLAY_S3_PARTITIONS));
  const legacy = H.parsePartitionTable(buildPartitionTableBin(LEGACY_01X_PARTITIONS));

  assert.equal(H.validatePartitionLayout({ target: 'X4', partTable: std }).ok, true);
  assert.equal(H.validatePartitionLayout({ target: 'X4Classic', partTable: std }).ok, true);
  assert.equal(H.validatePartitionLayout({ target: 'X4Pro', partTable: std }).ok, true);

  // CrossPlay S3 layout has no spiffs: allowed on X4Pro/X4Classic (PSRAM), rejected on X3/X4 (FlashCache)
  assert.equal(H.validatePartitionLayout({ target: 'X4Classic', partTable: cpS3 }).ok, true);
  assert.equal(H.validatePartitionLayout({ target: 'X4Pro', partTable: cpS3 }).ok, true);
  const c3NoSpiffs = H.validatePartitionLayout({ target: 'X4', partTable: cpS3 });
  assert.equal(c3NoSpiffs.ok, false);
  assert.equal(c3NoSpiffs.needsCleanInstall, true);

  // Legacy 0.1.x layout rejected on all targets
  const legCheck = H.validatePartitionLayout({ target: 'X4', partTable: legacy });
  assert.equal(legCheck.ok, false);
  assert.equal(legCheck.needsCleanInstall, true);
});

test('planOtaInstall: fresh CrossPoint device (dual-boot vs overwrite)', () => {
  const pt = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  const cpSlot = H.applyKnownFirmwareName(
    H.parseAppDesc(buildAppHeader({ projectName: 'arduino-lib-builder', version: '1.0' })),
    'CrossPoint'
  );
  const emptySlot = H.parseAppDesc(new Uint8Array(512).fill(0xFF));
  const otaState = { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 };

  const dual = H.planOtaInstall({
    target: 'X4Pro', partTable: pt, otaState, slot0: cpSlot, slot1: emptySlot,
    appSize: 1_500_000, strategy: 'dualboot',
  });
  assert.equal(dual.ok, true);
  assert.equal(dual.otherFirmwarePresent, true);
  assert.equal(dual.alreadyDualBoot, false);
  assert.equal(dual.detectedOtherShortName, 'CrossPoint');
  assert.equal(dual.targetOtaIdx, 1);
  assert.equal(dual.targetPartition.label, 'app1');
  assert.equal(dual.newSeq, 2);
  assert.equal(dual.otaSectorIdx, 1);
  assert.equal(dual.otaSectorAddr, 0xf000);
  assert.equal(dual.reason, 'install-empty-slot-dualboot');

  const over = H.planOtaInstall({
    target: 'X4Pro', partTable: pt, otaState, slot0: cpSlot, slot1: emptySlot,
    appSize: 1_500_000, strategy: 'overwrite',
  });
  assert.equal(over.ok, true);
  assert.equal(over.reason, 'overwrite-other');
  assert.equal(over.targetOtaIdx, 0);
  assert.equal(over.targetPartition.label, 'app0');
  assert.equal(over.newSeq, 3); // (3 - 1) % 2 === 0 -> app0
  assert.equal(over.otaSectorIdx, 1);
});

test('planOtaInstall: existing dual-boot updates eenk regardless of active slot, or overwrites CrossPoint', () => {
  const pt = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  const cpSlot = H.applyKnownFirmwareName(
    H.parseAppDesc(buildAppHeader({ projectName: 'arduino-lib-builder', version: '1.0' })),
    'CrossPoint'
  );
  const eenkSlot = H.parseAppDesc(buildAppHeader({ projectName: 'eenk', version: 'v0.2.1' }));

  // Booted in CrossPoint (app0) -> dualboot updates eenk in app1
  const fromCp = H.planOtaInstall({
    target: 'X4', partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 3, activeOtaIdx: 0 },
    slot0: cpSlot, slot1: eenkSlot, appSize: 1_200_000, strategy: 'dualboot',
  });
  assert.equal(fromCp.alreadyDualBoot, true);
  assert.equal(fromCp.targetOtaIdx, 1);
  assert.equal(fromCp.newSeq, 4);
  assert.equal(fromCp.reason, 'update-eenk-preserve-other');

  // Booted in eenk (app1) -> dualboot STILL updates eenk in app1 (CrossPoint in app0 untouched)
  const fromEenk = H.planOtaInstall({
    target: 'X4', partTable: pt,
    otaState: { activeSlotIdx: 1, activeSeq: 4, activeOtaIdx: 1 },
    slot0: cpSlot, slot1: eenkSlot, appSize: 1_200_000, strategy: 'dualboot',
  });
  assert.equal(fromEenk.alreadyDualBoot, true);
  assert.equal(fromEenk.targetOtaIdx, 1);
  assert.equal(fromEenk.newSeq, 6); // (6 - 1) % 2 === 1 -> app1
  assert.equal(fromEenk.otaSectorIdx, 0);
  assert.equal(fromEenk.reason, 'update-eenk-preserve-other');

  // Overwrite explicitly replaces CrossPoint in app0
  const over = H.planOtaInstall({
    target: 'X4', partTable: pt,
    otaState: { activeSlotIdx: 1, activeSeq: 4, activeOtaIdx: 1 },
    slot0: cpSlot, slot1: eenkSlot, appSize: 1_200_000, strategy: 'overwrite',
  });
  assert.equal(over.targetOtaIdx, 0);
  assert.equal(over.newSeq, 5); // (5 - 1) % 2 === 0 -> app0
  assert.equal(over.reason, 'overwrite-other');
});

test('planOtaInstall: eenk-only device skips confirmation and oversized binary is rejected', () => {
  const pt = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  const eenkSlot = H.parseAppDesc(buildAppHeader({ projectName: 'eenk', version: 'v0.2.1' }));
  const emptySlot = H.parseAppDesc(new Uint8Array(512).fill(0xFF));

  const solo = H.planOtaInstall({
    target: 'X4Pro', partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 },
    slot0: eenkSlot, slot1: emptySlot, appSize: 1_500_000,
  });
  assert.equal(solo.ok, true);
  assert.equal(solo.otherFirmwarePresent, false);
  assert.equal(solo.targetOtaIdx, 0);

  // Two eenk slots -> A/B update to inactive slot
  const bothEenk = H.planOtaInstall({
    target: 'X4Pro', partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 },
    slot0: eenkSlot, slot1: eenkSlot, appSize: 1_500_000,
  });
  assert.equal(bothEenk.ok, true);
  assert.equal(bothEenk.otherFirmwarePresent, false);
  assert.equal(bothEenk.targetOtaIdx, 1);
  assert.equal(bothEenk.reason, 'update-eenk-ab');

  // Oversized firmware rejected cleanly
  const tooBig = H.planOtaInstall({
    target: 'X4Pro', partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 },
    slot0: eenkSlot, slot1: emptySlot, appSize: 0x640001,
  });
  assert.equal(tooBig.ok, false);
  assert.equal(tooBig.needsCleanInstall, true);
});

test('planOtaSwap: swaps active OTA slot cleanly and rejects empty inactive slot or legacy layout', () => {
  const pt = H.parsePartitionTable(buildPartitionTableBin(STANDARD_AB_PARTITIONS));
  const legacy = H.parsePartitionTable(buildPartitionTableBin(LEGACY_01X_PARTITIONS));
  const cpSlot = H.applyKnownFirmwareName(
    H.parseAppDesc(buildAppHeader({ projectName: 'arduino-lib-builder', version: '1.0' })),
    'CrossPoint'
  );
  const eenkSlot = H.parseAppDesc(buildAppHeader({ projectName: 'eenk', version: 'v0.2.2' }));
  const emptySlot = H.parseAppDesc(new Uint8Array(512).fill(0xFF));

  // CrossPoint active in app0 -> swaps to eenk in app1
  const toEenk = H.planOtaSwap({
    partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 },
    slot0: cpSlot,
    slot1: eenkSlot,
  });
  assert.equal(toEenk.ok, true);
  assert.equal(toEenk.currentPartition.label, 'app0');
  assert.equal(toEenk.targetPartition.label, 'app1');
  assert.equal(toEenk.targetSlot.shortName, 'eenk');
  assert.equal(toEenk.newSeq, 2);
  assert.equal(toEenk.otaSectorAddr, 0xf000);

  // Round-trip written sector through parseOtaData
  const otaAfter = buildOtaDataBin({ seq: 1 }, null);
  otaAfter.set(H.buildOtaDataSector(toEenk.newSeq), toEenk.otaSectorIdx * H.OTADATA_SECTOR_SIZE);
  assert.equal(H.parseOtaData(otaAfter).activeOtaIdx, 1);

  // eenk active in app1 -> swaps back to CrossPoint in app0
  const toCp = H.planOtaSwap({
    partTable: pt,
    otaState: { activeSlotIdx: 1, activeSeq: 2, activeOtaIdx: 1 },
    slot0: cpSlot,
    slot1: eenkSlot,
  });
  assert.equal(toCp.ok, true);
  assert.equal(toCp.currentPartition.label, 'app1');
  assert.equal(toCp.targetPartition.label, 'app0');
  assert.equal(toCp.targetSlot.shortName, 'CrossPoint');
  assert.equal(toCp.newSeq, 3);
  assert.equal(toCp.otaSectorAddr, 0xe000);

  // Blank otadata (defaults to app0) -> swaps to app1 with seq=2 in sector 0
  const fromBlank = H.planOtaSwap({
    partTable: pt,
    otaState: { activeSlotIdx: -1, activeSeq: 0, activeOtaIdx: 0 },
    slot0: cpSlot,
    slot1: eenkSlot,
  });
  assert.equal(fromBlank.ok, true);
  assert.equal(fromBlank.targetOtaIdx, 1);
  assert.equal(fromBlank.newSeq, 2);
  assert.equal(fromBlank.otaSectorAddr, 0xe000);

  // Empty inactive slot rejected safely
  const emptyTarget = H.planOtaSwap({
    partTable: pt,
    otaState: { activeSlotIdx: 0, activeSeq: 1, activeOtaIdx: 0 },
    slot0: eenkSlot,
    slot1: emptySlot,
  });
  assert.equal(emptyTarget.ok, false);

  // Legacy layout rejected safely
  const legacySwap = H.planOtaSwap({
    partTable: legacy,
    otaState: { activeSlotIdx: -1, activeSeq: 0, activeOtaIdx: 0 },
    slot0: eenkSlot,
    slot1: cpSlot,
  });
  assert.equal(legacySwap.ok, false);
});

test('flasher HTML/JS/CSS wiring: valid syntax, all IDs exist, progress activity & scan feedback wired', () => {
  const html = fs.readFileSync(path.join(REPO_ROOT, 'tools/flasher/index.html'), 'utf8');
  const js = fs.readFileSync(path.join(REPO_ROOT, 'tools/flasher/flasher.js'), 'utf8');
  const css = fs.readFileSync(path.join(REPO_ROOT, 'tools/flasher/flasher.css'), 'utf8');

  // Verify flasher.js has valid JS syntax
  assert.doesNotThrow(() => new vm.Script(js, { filename: 'tools/flasher/flasher.js' }));

  const helpersPos = html.indexOf('src="ota-helpers.js"');
  const flasherPos = html.indexOf('src="flasher.js"');
  assert.ok(helpersPos > 0, 'index.html must load ota-helpers.js');
  assert.ok(flasherPos > helpersPos, 'ota-helpers.js must load before flasher.js');

  const idRefs = [...js.matchAll(/\$id\(['"]([^'"]+)['"]\)/g)].map((m) => m[1]);
  assert.ok(idRefs.length > 10, 'Expected flasher.js to query DOM IDs');
  for (const id of idRefs) {
    assert.ok(
      html.includes(`id="${id}"`),
      `tools/flasher/index.html is missing id="${id}" referenced by flasher.js`
    );
  }

  // Verify Intro step (no mandatory disclaimer checkbox), 4 target cards, and 4 mode cards
  assert.ok(!html.includes('id="unlock-confirm"'), 'Step 1 must not require a disclaimer checkbox');
  const targetCards = [...html.matchAll(/data-target="([^"]+)"/g)].map((m) => m[1]);
  assert.deepEqual(targetCards, ['X3', 'X4', 'X4Classic', 'X4Pro'], 'Step 2 must include X3, X4, X4Classic, and X4Pro');
  const modeCards = [...html.matchAll(/data-mode="[^"]+"/g)];
  assert.equal(modeCards.length, 4, 'Step 3 must have exactly 4 mode options');
  assert.ok(html.includes('data-mode="switch"'), 'Step 3 must include switch/restore mode');

  // Verify clean neubrutalist progress bar (no stripes, no spinner)
  assert.ok(css.includes('.progress-bar-fill.indeterminate'), 'CSS must define .progress-bar-fill.indeterminate');
  assert.ok(!css.includes('flasher-stripes'), 'CSS must not use striped progress bar animation');
  assert.ok(!css.includes('progress-spinner'), 'CSS must not define a progress spinner');
  assert.ok(!html.includes('Erases CrossPoint and settings.'), 'Factory mode card must not include removed warning line');

  // Verify scan progress forwarding, user wait messaging, back-button reset, swap mode, and release-specific manifests
  assert.ok(js.includes('loader.readFlash('), 'readFlashWithRetry must call loader.readFlash');
  assert.ok(js.includes('clearInterval(scanTicker)'), 'scan ticker interval must be cleaned up in finally');
  assert.ok(js.includes('resetProgressUI()'), 'step4Back must clear progress and console state');
  assert.ok(js.includes('H.planOtaSwap('), 'flashSwapPartition must use H.planOtaSwap');
  assert.ok(js.includes('/firmware/index.json'), 'loadReleases must read staged firmware/index.json');
  assert.ok(js.includes('/firmware/${enc}/manifest.json'), 'loadManifest must load release-specific manifest');
  assert.ok(js.includes('Manifest version mismatch'), 'loadManifest must reject mismatched release tags');
});
