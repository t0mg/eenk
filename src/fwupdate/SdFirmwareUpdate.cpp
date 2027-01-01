// eenk — SdFirmwareUpdate implementation.
// See SdFirmwareUpdate.h + src/fwupdate/README.md for provenance and the list
// of deliberate deviations from CrossPoint's SdFirmwareUpdateActivity.
#include "SdFirmwareUpdate.h"
#include "../i18n/I18n.h"

#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_sleep.h>
#include <mbedtls/sha256.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "FirmwareFlasher.h"
#include "HalInit.h"
#include "HalTypes.h"
#include "OtaBootSwitch.h"
#include "os/AppSettings.h"
#include "ui/SystemUI.h"

namespace {

void scanDirRecursive(const char* dirPath, int depth, std::vector<std::string>& out) {
  if (depth > SdFirmwareUpdate::kMaxScanDepth || out.size() >= SdFirmwareUpdate::kMaxEntries) return;

  File dir = SD_FS.open(dirPath);
  if (!dir || !dir.isDirectory()) return;

  const bool isRoot = (strcmp(dirPath, "/") == 0);
  std::vector<std::string> subdirs;

  File f = dir.openNextFile();
  while (f && out.size() < SdFirmwareUpdate::kMaxEntries) {
    String nameStr = f.name();
    const char* rawName = nameStr.c_str();
    const char* slash = strrchr(rawName, '/');
    const char* base = slash ? slash + 1 : rawName;

    char full[256];
    if (rawName[0] == '/') {
      snprintf(full, sizeof(full), "%s", rawName);
    } else if (isRoot) {
      snprintf(full, sizeof(full), "/%s", base);
    } else {
      snprintf(full, sizeof(full), "%s/%s", dirPath, base);
    }

    if (f.isDirectory()) {
      if (base[0] != '.' &&
          strcasecmp(base, "System Volume Information") != 0 &&
          !(isRoot && (strcasecmp(base, "stories") == 0 ||
                       strcasecmp(base, "books") == 0 ||
                       strcasecmp(base, "fonts") == 0))) {
        subdirs.emplace_back(full);
      }
    } else if (base[0] != '.') {
      const size_t len = strlen(base);
      if (len > 4 && strcasecmp(base + len - 4, ".bin") == 0) {
        // Quick ESP32 image magic check (0xE9) to filter out Ink story .bin
        // files (which begin with "eenk") and other non-firmware binaries.
        uint8_t magic = 0;
        if (f.read(&magic, 1) == 1 && magic == 0xE9) {
          out.emplace_back(full);
        }
      }
    }
    f.close();
    f = dir.openNextFile();
  }
  dir.close();

  // Recurse after closing dir/f so open handle count stays <= 2 at any depth.
  for (const auto& sub : subdirs) {
    if (out.size() >= SdFirmwareUpdate::kMaxEntries) break;
    scanDirRecursive(sub.c_str(), depth + 1, out);
  }
}

struct ProgressCtx {
  SystemUI* ui;
  unsigned lastPct;
};

// firmware_flash::ProgressCb. Throttled to 5% steps: each update is an e-ink
// full refresh (~1s), so CrossPoint's per-percent cadence would add minutes.
void onFlashProgress(size_t written, size_t total, void* ctx) {
  auto* p = static_cast<ProgressCtx*>(ctx);
  const unsigned pct = total > 0 ? static_cast<unsigned>((written * 100) / total) : 0;
  if (pct < p->lastPct + 5 && pct != 100) return;
  p->lastPct = pct;
  p->ui->showLoading(I18n::tr(StrId::FW_UPDATING), pct / 100.0f);
}

void drainStaleInput(IInput& input, unsigned long ms) {
  const unsigned long until = millis() + ms;
  while (millis() < until) {
    input.pollInput();
    delay(10);
  }
}

// Power-button sleep from inside the updater. Recovery never returns to the
// caller, so without this a long-press would be swallowed by the modal
// pickers (which ignore SLEEP) and trap the user until the battery dies.
// Sleeping shows the standard cover, arms the power-button wakeup, and
// deep-sleeps; the next power-on (without UP held) boots normally.
[[noreturn]] void sleepNow(IDisplay& display) {
  SystemUI ui(display);
  ui.showSleepCover();
  delay(500);
  HalInit::prepareForSleep();
  esp_deep_sleep_start();
  for (;;) delay(1000);  // unreachable
}

// IInput decorator: deep-sleep on SLEEP instead of returning it, so the
// blocking Menu/Confirm modals (which ignore SLEEP) can't swallow a
// power-button long-press. All other events pass through untouched.
class SleepAwareInput : public IInput {
 public:
  SleepAwareInput(IInput& inner, IDisplay& display) : _inner(inner), _display(display) {}
  ButtonEvent pollInput() override {
    const ButtonEvent ev = _inner.pollInput();
    if (ev == ButtonEvent::SLEEP) sleepNow(_display);
    return ev;
  }
  bool getTouchPosition(int& x, int& y) const override { return _inner.getTouchPosition(x, y); }
  uint32_t getLastActivityTime() const override { return _inner.getLastActivityTime(); }
  void setAutoSleepTimeout(uint16_t seconds) override { _inner.setAutoSleepTimeout(seconds); }
  void resetActivityTimer() override { _inner.resetActivityTimer(); }
  bool isConfirmHeld() override { return _inner.isConfirmHeld(); }

 private:
  IInput& _inner;
  IDisplay& _display;
};

struct PartitionVerifyCtx {
  const esp_partition_t* part;
  mbedtls_sha256_context sha;
};

bool verifyPartRead(void* rawCtx, size_t offset, uint8_t* dst, size_t len) {
  auto* ctx = static_cast<PartitionVerifyCtx*>(rawCtx);
  return esp_partition_read(ctx->part, offset, dst, len) == ESP_OK;
}

void verifyPartShaUpdate(void* rawCtx, const uint8_t* data, size_t len) {
  auto* ctx = static_cast<PartitionVerifyCtx*>(rawCtx);
  mbedtls_sha256_update(&ctx->sha, data, len);
}

void verifyPartShaFinish(void* rawCtx, uint8_t out32[ota_slot::kSha256Size]) {
  auto* ctx = static_cast<PartitionVerifyCtx*>(rawCtx);
  mbedtls_sha256_finish(&ctx->sha, out32);
}

// Verify the entire inactive OTA partition (magic, chip_id, segment bounds,
// XOR checksum, and appended 32-byte SHA-256 trailer) directly from SPI flash
// before flipping otadata. Protects USB-locked devices from ever switching
// into a truncated or corrupted slot left behind by an aborted OTA write.
bool verifyPartitionIntegrity(const esp_partition_t* dest) {
  if (!dest) return false;

  PartitionVerifyCtx ctx{};
  ctx.part = dest;
  mbedtls_sha256_init(&ctx.sha);
  mbedtls_sha256_starts(&ctx.sha, /*is224=*/0);

  ota_slot::VerifyOps ops;
  ops.read = verifyPartRead;
  ops.shaUpdate = verifyPartShaUpdate;
  ops.shaFinish = verifyPartShaFinish;
  ops.ctx = &ctx;

  // Prefer a 4 KB heap buffer for fast SPI reads; fall back to 512 B on stack
  // so low-heap states (ESP32-C3) never fail verification due to OOM.
  std::unique_ptr<uint8_t[]> heapBuf(new (std::nothrow) uint8_t[4096]);
  uint8_t stackBuf[512];
  uint8_t* scratch = heapBuf ? heapBuf.get() : stackBuf;
  const size_t scratchCap = heapBuf ? 4096u : sizeof(stackBuf);

  const uint16_t chipId = firmware_flash::runningPartitionChipId();
  const ota_slot::VerifyResult res =
      ota_slot::verifyImageStream(dest->size, chipId, scratch, scratchCap, ops);

  mbedtls_sha256_free(&ctx.sha);

  if (res != ota_slot::VerifyResult::OK) {
    Serial.printf("[FW] Inactive slot %s integrity check failed: %s\n",
                  dest->label, ota_slot::verifyResultName(res));
    return false;
  }
  return true;
}

}  // namespace

const char* SdFirmwareUpdate::basenameOf(const char* path) {
  const char* slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
}

void SdFirmwareUpdate::formatSize(uint32_t bytes, char* out, size_t outLen) {
  if (bytes < 1024) {
    snprintf(out, outLen, I18n::tr(StrId::SIZE_BYTES_FMT), (unsigned)bytes);
  } else if (bytes < 1024 * 1024) {
    snprintf(out, outLen, I18n::tr(StrId::SIZE_KB_FMT), (unsigned)(bytes / 1024));
  } else {
    snprintf(out, outLen, I18n::tr(StrId::SIZE_MB_FLOAT_FMT), bytes / (1024.0f * 1024.0f));
  }
}

void SdFirmwareUpdate::scanForFirmware(std::vector<std::string>& outPaths) {
  outPaths.clear();
  scanDirRecursive("/", 0, outPaths);
  std::sort(outPaths.begin(), outPaths.end());
}

bool SdFirmwareUpdate::validateFirmware(const std::string& path, std::string& outError) {
  File f = SD_FS.open(path.c_str(), FILE_READ);
  if (!f) {
    outError = I18n::tr(StrId::FW_ERR_OPEN);
    return false;
  }
  const size_t fwSize = f.size();
  f.close();

  // Resolve the next-update partition directly (mirrors CrossPoint: no
  // Update.begin probe, which would erase partition state as a side effect).
  const esp_partition_t* dest = esp_ota_get_next_update_partition(nullptr);
  if (!dest) {
    Serial.println("[FW] no next-update partition available");
    outError = I18n::tr(StrId::FW_ERR_INVALID);
    return false;
  }
  if (fwSize > dest->size) {
    Serial.printf("[FW] firmware (%u bytes) exceeds partition (%u bytes)\n", (unsigned)fwSize,
                  (unsigned)dest->size);
    outError = I18n::tr(StrId::FW_ERR_TOO_LARGE);
    return false;
  }

  const auto vr = firmware_flash::validateImageFile(path.c_str(), dest->size);
  if (vr != firmware_flash::Result::OK) {
    Serial.printf("[FW] image validation failed: %s\n", firmware_flash::resultName(vr));
    if (vr == firmware_flash::Result::TOO_LARGE) {
      outError = I18n::tr(StrId::FW_ERR_TOO_LARGE);
    } else if (vr == firmware_flash::Result::TOO_SMALL) {
      outError = I18n::tr(StrId::FW_ERR_TOO_SMALL);
    } else if (vr == firmware_flash::Result::BAD_CHIP || vr == firmware_flash::Result::WRONG_BOARD) {
      outError = I18n::tr(StrId::FW_ERR_WRONG_DEVICE);
    } else {
      outError = I18n::tr(StrId::FW_ERR_INVALID);
    }
    return false;
  }
  return true;
}

void SdFirmwareUpdate::waitForDismiss(IInput& input, IDisplay& display) {
  delay(300);
  drainStaleInput(input, 100);
  for (;;) {
    const ButtonEvent ev = input.pollInput();
    if (ev == ButtonEvent::SLEEP) sleepNow(display);
    if (ev == ButtonEvent::CONFIRM || ev == ButtonEvent::BACK || ev == ButtonEvent::QUIT) return;
    delay(50);
  }
}

bool SdFirmwareUpdate::probeOtherSlot(ota_slot::OtaSlotInfo& out) {
  // The inactive OTA partition cannot change while eenk is running (a
  // successful flash in SdFirmwareUpdate::run() restarts immediately), so
  // cache the probe result in ~104 B of static storage. Opening the Story Menu
  // or Options then costs zero flash reads and zero stack buffer allocation.
  static bool s_probed = false;
  static bool s_valid = false;
  static ota_slot::OtaSlotInfo s_cached;

  if (s_probed) {
    out = s_cached;
    return s_valid;
  }

  s_probed = true;
  s_valid = false;
  s_cached = ota_slot::OtaSlotInfo{};
  out = ota_slot::OtaSlotInfo{};

  const esp_partition_t* running = esp_ota_get_running_partition();
  const esp_partition_t* dest = esp_ota_get_next_update_partition(nullptr);
  if (!dest || dest == running || dest->size < ota_slot::kProbeBytes) return false;

  uint8_t buf[ota_slot::kProbeBytes];
  if (esp_partition_read(dest, 0, buf, sizeof(buf)) != ESP_OK) return false;
  if (!ota_slot::parseOtaImageHeader(buf, sizeof(buf), s_cached)) return false;

  // Fallback for unmodified Arduino-ESP32 builds ("arduino-lib-builder"):
  // scan the first 128 KB of flash (~4 ms, once per boot) for known User-Agent
  // signatures using a small 512 B stack chunk (C3 stack-friendly).
  if (!s_cached.hasMeaningfulName()) {
    ota_slot::KnownAppScanner scanner;
    uint8_t chunk[512];
    const size_t limit = dest->size < ota_slot::KnownAppScanner::kScanLimitBytes
                             ? dest->size
                             : ota_slot::KnownAppScanner::kScanLimitBytes;
    for (size_t off = ota_slot::kProbeBytes; off < limit; off += sizeof(chunk)) {
      const size_t toRead = (limit - off < sizeof(chunk)) ? (limit - off) : sizeof(chunk);
      if (esp_partition_read(dest, off, chunk, toRead) != ESP_OK) break;
      scanner.feed(chunk, toRead);
    }
    if (const char* name = scanner.detectedName()) {
      strncpy(s_cached.projectName, name, sizeof(s_cached.projectName) - 1);
      s_cached.projectName[sizeof(s_cached.projectName) - 1] = '\0';
      // Version in esp_app_desc is the prebuilt Arduino core hash, not the app's.
      s_cached.version[0] = '\0';
    }
  }

  s_valid = true;
  out = s_cached;
  return true;
}

bool SdFirmwareUpdate::switchToOtherSlotImmediate(IDisplay& display) {
  const esp_partition_t* running = esp_ota_get_running_partition();
  const esp_partition_t* dest = esp_ota_get_next_update_partition(nullptr);
  if (!dest || dest == running) return false;
  if (!verifyPartitionIntegrity(dest)) {
    return false;
  }
  if (!ota_boot::switchTo(dest)) {
    Serial.println("[FW] ota_boot::switchTo failed");
    return false;
  }
  SystemUI ui(display);
  ui.showMessage(I18n::tr(StrId::FW_SWITCHING_TITLE), I18n::tr(StrId::FW_RESTARTING));
  delay(800);
  ESP.restart();
  return true;
}

bool SdFirmwareUpdate::probeFirmwareFile(const std::string& path, ota_slot::OtaSlotInfo& out) {
  out = ota_slot::OtaSlotInfo{};
  File f = SD_FS.open(path.c_str(), FILE_READ);
  if (!f) return false;
  uint8_t buf[ota_slot::kProbeBytes];
  const size_t got = f.read(buf, sizeof(buf));
  f.close();
  if (got < sizeof(buf)) return false;
  return ota_slot::parseOtaImageHeader(buf, got, out);
}

void SdFirmwareUpdate::switchToOtherSlot(IDisplay& display, IInput& input) {
  SystemUI ui(display);
  SleepAwareInput sleepInput(input, display);
  sleepInput.setAutoSleepTimeout(0);
  sleepInput.resetActivityTimer();
  drainStaleInput(sleepInput, 150);

  auto restoreSleep = [&input]() {
    input.setAutoSleepTimeout(AppSettings::load().sleepTimeoutSec);
    input.resetActivityTimer();
  };

  ota_slot::OtaSlotInfo info;
  const esp_partition_t* dest = esp_ota_get_next_update_partition(nullptr);
  if (!dest || !probeOtherSlot(info)) {
    ui.showMessage(I18n::tr(StrId::SET_SWITCH_FIRMWARE), I18n::tr(StrId::FW_NO_VALID_OTHER));
    waitForDismiss(sleepInput, display);
    restoreSleep();
    return;
  }

  std::string prompt;
  if (info.hasMeaningfulName()) {
    std::string name = info.projectName;
    if (info.version[0] != '\0') {
      name += " (";
      name += info.version;
      name += ")";
    }
    prompt = I18n::format(I18n::tr(StrId::FW_BOOT_FMT), name.c_str());
  } else {
    prompt = I18n::tr(StrId::FW_BOOT_OTHER);
  }

  if (!ui.showConfirmDialog(sleepInput, I18n::tr(StrId::FW_SWITCH_ASK_TITLE), prompt.c_str(), "eenk")) {
    restoreSleep();
    return;
  }

  Serial.printf("[FW] Verifying and switching to %s (%s)\n", dest->label,
                info.hasMeaningfulName() ? info.projectName : "other slot");
  if (!verifyPartitionIntegrity(dest)) {
    ui.showMessage(I18n::tr(StrId::FW_SWITCH_FAILED_TITLE), I18n::tr(StrId::FW_CORRUPT_REFLASH));
    waitForDismiss(sleepInput, display);
    restoreSleep();
    return;
  }
  if (!ota_boot::switchTo(dest)) {
    Serial.println("[FW] ota_boot::switchTo failed");
    ui.showMessage(I18n::tr(StrId::FW_SWITCH_FAILED_TITLE), I18n::tr(StrId::FW_OTA_SWITCH_ERROR));
    waitForDismiss(sleepInput, display);
    restoreSleep();
    return;
  }

  ui.showMessage(I18n::tr(StrId::FW_SWITCHING_TITLE), I18n::tr(StrId::FW_RESTARTING));
  delay(800);
  ESP.restart();
}

void SdFirmwareUpdate::run(IDisplay& display, IInput& input, bool recoveryMode) {
  SystemUI ui(display);
  const char* title = recoveryMode ? I18n::tr(StrId::FW_RECOVERY_TITLE) : I18n::tr(StrId::FW_SD_UPDATE_TITLE);
  // Route all input through the sleep-aware decorator so a power long-press
  // deep-sleeps even inside the blocking picker/confirm modals (which ignore
  // SLEEP). Recovery leaves via reboot or power-button sleep; a sleep followed
  // by a power-on without UP boots normally.
  SleepAwareInput sleepInput(input, display);

  // Never auto-sleep inside the updater (mirrors preventAutoSleep); restored
  // on every non-recovery exit below. Recovery only leaves via reboot/sleep.
  sleepInput.setAutoSleepTimeout(0);
  sleepInput.resetActivityTimer();
  drainStaleInput(sleepInput, 150);

  auto restoreSleep = [&input]() {
    input.setAutoSleepTimeout(AppSettings::load().sleepTimeoutSec);
    input.resetActivityTimer();
  };

  for (;;) {
    // ── PICK ──────────────────────────────────────────────────────────────
    ota_slot::OtaSlotInfo otherSlot;
    const bool hasOtherSlot = !recoveryMode && probeOtherSlot(otherSlot);

    std::vector<std::string> paths;
    scanForFirmware(paths);
    if (paths.empty() && !hasOtherSlot) {
      if (!StorageType::isMounted()) {
        ui.showMessage(title, I18n::tr(StrId::FW_SD_NOT_MOUNTED));
      } else {
        ui.showMessage(title, I18n::tr(StrId::FW_NO_BIN_FOUND));
      }
      waitForDismiss(sleepInput, display);
      if (!recoveryMode) {
        restoreSleep();
        return;
      }
      // The card may have been inserted or swapped after boot; unmount and
      // re-mount cleanly before rescanning.
      SD_FS.end();
      StorageType::resetMountState();
      StorageType remount;
      remount.begin();
      continue;
    }

    // Labels: optional instant-switch entry for the inactive OTA slot, followed
    // by "name.bin (3.3 MB)" (with "[cached]" when app_elf_sha256 matches the
    // inactive slot, and parent-dir prefix on basename collisions).
    std::vector<std::string> labels;
    std::vector<bool> isCached;
    labels.reserve(paths.size() + (hasOtherSlot ? 1 : 0));
    isCached.reserve(paths.size());

    if (hasOtherSlot) {
      std::string switchLabel = I18n::format(
          I18n::tr(StrId::FW_SWITCH_INSTANT_FMT),
          otherSlot.hasMeaningfulName() ? otherSlot.projectName : I18n::tr(StrId::FW_OTHER_SLOT));
      labels.push_back(switchLabel);
    }

    for (const auto& p : paths) {
      const char* base = basenameOf(p.c_str());
      int dupes = 0;
      for (const auto& q : paths) {
        if (&p != &q && strcmp(basenameOf(q.c_str()), base) == 0) dupes++;
      }
      std::string label = base;
      if (dupes > 0) {
        // Prefix the parent directory: "/a/fw.bin" + "/b/fw.bin" -> "a/fw.bin".
        const char* end = strrchr(p.c_str(), '/');
        if (end && end > p.c_str()) {
          const char* start = end - 1;
          while (start > p.c_str() && *(start - 1) != '/') start--;
          label = std::string(start, end) + "/" + base;
        }
      }
      File f = SD_FS.open(p.c_str(), FILE_READ);
      if (f) {
        char sizeBuf[16];
        formatSize((uint32_t)f.size(), sizeBuf, sizeof(sizeBuf));
        f.close();
        label += " (";
        label += sizeBuf;
        label += ")";
      }
      bool cached = false;
      if (hasOtherSlot) {
        ota_slot::OtaSlotInfo fileInfo;
        if (probeFirmwareFile(p, fileInfo) && otherSlot.matchesElfSha256(fileInfo)) {
          cached = true;
          label += I18n::tr(StrId::FW_CACHED_SUFFIX);
        }
      }
      isCached.push_back(cached);
      labels.push_back(label);
    }

    const int sel = ui.showMenuModal(sleepInput, I18n::tr(StrId::FW_SELECT_TITLE), labels, 0, "eenk");
    if (sel < 0 || sel >= static_cast<int>(labels.size())) {
      if (recoveryMode) continue;  // cannot escape recovery (mirrors CrossPoint)
      restoreSleep();
      return;
    }

    if (hasOtherSlot && sel == 0) {
      const esp_partition_t* dest = esp_ota_get_next_update_partition(nullptr);
      std::string prompt = otherSlot.hasMeaningfulName()
                               ? I18n::format(I18n::tr(StrId::FW_BOOT_FMT), otherSlot.projectName)
                               : std::string(I18n::tr(StrId::FW_BOOT_OTHER));
      if (!ui.showConfirmDialog(sleepInput, I18n::tr(StrId::FW_SWITCH_ASK_TITLE), prompt.c_str(), "eenk")) {
        restoreSleep();
        return;
      }
      if (!dest || !verifyPartitionIntegrity(dest)) {
        ui.showMessage(I18n::tr(StrId::FW_SWITCH_FAILED_TITLE), I18n::tr(StrId::FW_CORRUPT_SELECT_BIN));
        waitForDismiss(sleepInput, display);
        restoreSleep();
        return;
      }
      if (!ota_boot::switchTo(dest)) {
        ui.showMessage(I18n::tr(StrId::FW_SWITCH_FAILED_TITLE), I18n::tr(StrId::FW_OTA_SWITCH_ERROR));
        waitForDismiss(sleepInput, display);
        restoreSleep();
        return;
      }
      ui.showMessage(I18n::tr(StrId::FW_SWITCHING_TITLE), I18n::tr(StrId::FW_RESTARTING));
      delay(800);
      ESP.restart();
    }

    const size_t pathIdx = static_cast<size_t>(sel - (hasOtherSlot ? 1 : 0));
    const std::string& fwPath = paths[pathIdx];
    const bool cachedHit = isCached[pathIdx];

    // ── VALIDATE ──────────────────────────────────────────────────────────
    ui.showLoading(I18n::tr(StrId::FW_VALIDATING), 0.0f);
    std::string error;
    if (!validateFirmware(fwPath, error)) {
      ui.showMessage(I18n::tr(StrId::FW_UPDATE_FAILED_TITLE), error.c_str());
      waitForDismiss(sleepInput, display);
      if (recoveryMode) continue;
      restoreSleep();
      return;
    }

    // ── CACHE HIT: INSTANT OTA SWITCH (ZERO FLASH WRITES) ─────────────────
    // Only skip flashing if the inactive flash partition passes full-image
    // checksum + SHA-256 verification; if a prior write was interrupted and
    // left a corrupted image with a matching header, fall through and reflash.
    const esp_partition_t* cachedDest = cachedHit ? esp_ota_get_next_update_partition(nullptr) : nullptr;
    if (cachedHit && cachedDest && verifyPartitionIntegrity(cachedDest)) {
      std::string prompt(basenameOf(fwPath.c_str()));
      prompt += I18n::tr(StrId::FW_ALREADY_CACHED);
      if (!ui.showConfirmDialog(sleepInput, I18n::tr(StrId::FW_SWITCH_ASK_TITLE), prompt.c_str(), "eenk")) {
        restoreSleep();
        return;
      }
      if (!ota_boot::switchTo(cachedDest)) {
        ui.showMessage(I18n::tr(StrId::FW_SWITCH_FAILED_TITLE), I18n::tr(StrId::FW_OTA_SWITCH_ERROR));
        waitForDismiss(sleepInput, display);
        restoreSleep();
        return;
      }
      Serial.printf("[FW] Cache hit for %s: verified instant OTA switch to %s\n", fwPath.c_str(), cachedDest->label);
      ui.showMessage(I18n::tr(StrId::FW_SWITCHING_TITLE), I18n::tr(StrId::FW_RESTARTING));
      delay(800);
      ESP.restart();
    } else if (cachedHit) {
      Serial.println("[FW] Cached slot failed integrity check; falling back to full SD flash");
    }

    // ── CONFIRM ───────────────────────────────────────────────────────────
    std::string prompt(basenameOf(fwPath.c_str()));
    prompt += I18n::tr(StrId::FW_DO_NOT_POWER_OFF);
    if (!ui.showConfirmDialog(sleepInput, I18n::tr(StrId::FW_UPDATE_ASK_TITLE), prompt.c_str(), "eenk")) {
      if (recoveryMode) continue;
      restoreSleep();
      return;
    }

    // ── UPDATE ────────────────────────────────────────────────────────────
    Serial.printf("[FW] SD update: %s\n", fwPath.c_str());
    ProgressCtx pctx{&ui, 0};
    ui.showLoading(I18n::tr(StrId::FW_UPDATING), 0.0f);
    // Re-validate at flash time (TOCTOU): SD is removable, so don't trust the
    // pre-confirmation pass (mirrors CrossPoint's performUpdate comment).
    const auto result = firmware_flash::flashFromSdPath(fwPath.c_str(), onFlashProgress, &pctx);
    if (result != firmware_flash::Result::OK) {
      Serial.printf("[FW] flash failed: %s\n", firmware_flash::resultName(result));
      const char* msg = (result == firmware_flash::Result::BAD_CHIP ||
                         result == firmware_flash::Result::WRONG_BOARD)
                            ? I18n::tr(StrId::FW_ERR_WRONG_DEVICE)
                            : I18n::tr(StrId::FW_ERR_WRITE);
      ui.showMessage(I18n::tr(StrId::FW_UPDATE_FAILED_TITLE), msg);
      waitForDismiss(sleepInput, display);
      if (recoveryMode) continue;
      restoreSleep();
      return;
    }

    // ── SUCCESS ───────────────────────────────────────────────────────────
    Serial.println("[FW] SD firmware update complete, restarting");
    ui.showMessage(I18n::tr(StrId::FW_UPDATE_COMPLETE_TITLE), I18n::tr(StrId::FW_RESTARTING));
    delay(1500);
    ESP.restart();
  }
}
