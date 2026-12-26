/**
 * flasher.js — eenk Web Serial Flasher
 *
 * Portable zero-dependency module. Works in:
 *   - Chrome / Edge browser (GitHub Pages)
 *   - Electron (eenky Device Manager iframe)
 *
 * Assumes esptool-js UMD bundle is loaded before this script.
 * Global: window.ESPLoader, window.Transport (from esptool.bundle.js)
 *
 * Manifest format (fetched per release from GitHub):
 *   manifest.json → { targets: { X4: { factory: { chip, binaries: [{offset, url}] }, ... } } }
 */

'use strict';

/* ── Constants ─────────────────────────────────────────────────── */
const GITHUB_REPO = 't0mg/eenk';
const RELEASES_API = `https://api.github.com/repos/${GITHUB_REPO}/releases`;
const PAGES_BASE = 'https://t0mg.github.io/eenk';
const FLASH_BAUD = 921600;

/* ── Context Detection ──────────────────────────────────────────── */
const IS_ELECTRON = (
  (typeof window !== 'undefined' && typeof window.electronBridge !== 'undefined') ||
  (typeof navigator !== 'undefined' && /Electron/.test(navigator.userAgent))
);

const IS_IFRAME = typeof window !== 'undefined' && window.self !== window.top;

if (IS_ELECTRON) {
  document.body.classList.add('electron-embed');
}
if (IS_IFRAME) {
  document.body.classList.add('iframe-embed');
}

/** Emit anonymous metric to parent GH Pages frame (no-op in Electron or standalone). */
function emitMetric(e, d1 = '', d2 = '', d3 = '') {
  if (IS_ELECTRON || !IS_IFRAME) return;
  try {
    window.parent.postMessage({ type: 'eenk-metric', e, d1, d2, d3 }, window.location.origin);
  } catch (_) { }
}

/* ── State ──────────────────────────────────────────────────────── */
const TARGET_LABELS = {
  X3: 'Xteink X3',
  X4: 'Xteink X4',
  X4Classic: 'Xteink X4 Classic',
  X4Pro: 'Xteink X4 Pro',
};

function formatTargetLabel(target) {
  return TARGET_LABELS[target] || target || '—';
}

const state = {
  step: 1,
  target: null,   // 'X3' | 'X4' | 'X4Classic' | 'X4Pro'
  mode: null,   // 'install' | 'factory' | 'backup' | 'switch'
  releaseTag: null,
  manifest: null,
  port: null,
  transport: null,
  loader: null,
  flashing: false,
  showAllReleases: false,
  stableReleases: [],
  allReleases: [],
};

/* ── DOM references ─────────────────────────────────────────────── */
const $id = id => document.getElementById(id);

// Step panels & sidebar
const stepPanels = [1, 2, 3, 4].map(n => $id(`step-${n}`));
const sidebarSteps = [1, 2, 3, 4].map(n => $id(`sidebar-step-${n}`));

// Step 1
const step1Next = $id('step1-next');

// Step 2
const targetCards = document.querySelectorAll('[data-target]');
const step2Back = $id('step2-back');
const step2Next = $id('step2-next');

// Step 3
const modeCards = document.querySelectorAll('[data-mode]');
const step3Back = $id('step3-back');
const step3Next = $id('step3-next');

// Step 4
const versionSelect = $id('version-select');
const showAllBtn = $id('show-all-versions');
const versionError = $id('version-error');
const versionSection = $id('version-section');
const switchRestoreSection = $id('switch-restore-section');
const connectRow = $id('connect-row');
const connectBtn = $id('connect-btn');
const disconnectBtn = $id('disconnect-btn');
const portBadge = $id('port-badge');
const flashBtn = $id('flash-btn');
const step4Back = $id('step4-back');
const progressSection = $id('progress-section');
const progressBarWrap = $id('progress-bar-wrap');
const progressBar = $id('progress-bar');
const progressLabel = $id('progress-label-text');
const progressPct = $id('progress-pct');
const flashLog = $id('flash-log');
const flashDone = $id('flash-done');
const doneDualbootTip = $id('done-dualboot-tip');
const doneDualbootText = $id('done-dualboot-text');
const doneDownloadBin = $id('done-download-bin');
const flashAgainBtn = $id('flash-again-btn');
const summaryTarget = $id('summary-target');
const summaryMode = $id('summary-mode');
const slotConfirmBox = $id('slot-confirm-box');
const slotConfirmHeading = $id('slot-confirm-heading-text');
const confirmChoiceDualboot = $id('confirm-choice-dualboot');
const confirmChoiceOverwrite = $id('confirm-choice-overwrite');
const dualbootOptionTitle = $id('dualboot-option-title');
const dualbootOptionDesc = $id('dualboot-option-desc');
const overwriteOptionTitle = $id('overwrite-option-title');
const overwriteOptionDesc = $id('overwrite-option-desc');
const slotConfirmCancel = $id('slot-confirm-cancel');
const slotConfirmProceed = $id('slot-confirm-proceed');
const swapConfirmBox = $id('swap-confirm-box');
const swapCurrentSlot = $id('swap-current-slot');
const swapTargetSlot = $id('swap-target-slot');
const swapConfirmCancel = $id('swap-confirm-cancel');
const swapConfirmProceed = $id('swap-confirm-proceed');
const swapConfirmProceedLabel = $id('swap-confirm-proceed-label');

/* ── Navigation ─────────────────────────────────────────────────── */
function goToStep(n) {
  state.step = n;

  stepPanels.forEach((p, i) => {
    p.classList.toggle('active', i + 1 === n);
  });

  sidebarSteps.forEach((s, i) => {
    const stepN = i + 1;
    s.classList.remove('active', 'done');
    if (stepN === n) s.classList.add('active');
    else if (stepN < n) s.classList.add('done');
  });

  if (n === 4) renderStep4();
}

/* ── Step 1: Intro ──────────────────────────────────────────────── */
step1Next.addEventListener('click', () => goToStep(2));

/* ── Step 2: Target ─────────────────────────────────────────────── */
targetCards.forEach(card => {
  card.addEventListener('click', () => {
    targetCards.forEach(c => {
      c.classList.remove('selected');
      c.setAttribute('aria-checked', 'false');
    });
    card.classList.add('selected');
    card.setAttribute('aria-checked', 'true');
    state.target = card.dataset.target;
    step2Next.disabled = false;
  });
});

step2Back.addEventListener('click', () => goToStep(1));
step2Next.addEventListener('click', () => goToStep(3));

/* ── Step 3: Mode ───────────────────────────────────────────────── */
modeCards.forEach(card => {
  card.addEventListener('click', () => {
    modeCards.forEach(c => {
      c.classList.remove('selected');
      c.setAttribute('aria-checked', 'false');
    });
    card.classList.add('selected');
    card.setAttribute('aria-checked', 'true');
    state.mode = card.dataset.mode;
    step3Next.disabled = false;
  });
});

step3Back.addEventListener('click', () => goToStep(2));
step3Next.addEventListener('click', () => goToStep(4));

/* ── Step 4: Render ─────────────────────────────────────────────── */
function renderStep4() {
  summaryTarget.textContent = formatTargetLabel(state.target);
  summaryMode.textContent = {
    install: 'Install or Update eenk',
    factory: 'Clean Install (Erase All)',
    switch: 'Switch / Restore Firmware',
    backup: 'Backup Full Flash',
  }[state.mode] || '—';

  const isSwitch = state.mode === 'switch';
  const isBackup = state.mode === 'backup';
  versionSection.style.display = (isSwitch || isBackup) ? 'none' : '';
  if (switchRestoreSection) switchRestoreSection.style.display = isSwitch ? '' : 'none';

  if (connectRow) connectRow.style.display = '';
  flashBtn.style.display = '';

  if (isBackup) {
    flashBtn.innerHTML = '<span class="material-symbols-outlined">download</span> Backup Now';
  } else if (isSwitch) {
    flashBtn.innerHTML = '<span class="material-symbols-outlined">swap_horiz</span> Swap Boot Partition';
  } else {
    flashBtn.innerHTML = '<span class="material-symbols-outlined">bolt</span> Flash Now';
  }

  if (slotConfirmBox) slotConfirmBox.style.display = 'none';
  if (swapConfirmBox) swapConfirmBox.style.display = 'none';

  if (!isSwitch && !isBackup) {
    loadReleases();
  }

  updateFlashButton();
}

async function fetchJsonFirstOk(urls) {
  for (const url of urls) {
    try {
      const res = await fetch(url, { cache: 'no-cache' });
      if (res && res.ok) {
        return { url, data: await res.json() };
      }
    } catch (_) { }
  }
  return null;
}

/* ── Releases API ───────────────────────────────────────────────── */
async function loadReleases() {
  if (state.allReleases.length > 0) {
    populateVersionDropdown();
    return;
  }
  versionSelect.innerHTML = '<option value="">Loading releases…</option>';
  try {
    let all = null;
    // Prefer the staged Pages index so every listed version has CORS-free binaries.
    const staged = await fetchJsonFirstOk([
      '../firmware/index.json',
      'firmware/index.json',
      `${PAGES_BASE}/firmware/index.json`,
    ]);
    if (staged && Array.isArray(staged.data?.releases) && staged.data.releases.length > 0) {
      all = staged.data.releases;
    } else {
      const res = await fetch(RELEASES_API);
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      all = await res.json();
    }
    state.allReleases = all.filter(r => !r.draft);
    state.stableReleases = state.allReleases.filter(r => !r.prerelease);
    populateVersionDropdown();
  } catch (err) {
    versionError.style.display = '';
    versionSelect.innerHTML = '<option value="">Failed to load</option>';
    log(`${mi('warning')} Could not fetch releases: ${err.message}`, 'error');
  }
}

function populateVersionDropdown() {
  const releases = state.showAllReleases ? state.allReleases : state.stableReleases;
  versionError.style.display = 'none';

  if (releases.length === 0) {
    versionSelect.innerHTML = '<option value="">No releases found</option>';
    state.releaseTag = null;
    state.manifest = null;
    updateFlashButton();
    return;
  }

  const prevTag = state.releaseTag;
  const selectedTag = releases.some(r => r.tag_name === prevTag) ? prevTag : releases[0].tag_name;

  versionSelect.innerHTML = releases.map((r) => {
    const label = r.prerelease ? `${r.tag_name} (pre-release)` : r.tag_name;
    return `<option value="${r.tag_name}" ${r.tag_name === selectedTag ? 'selected' : ''}>${label}</option>`;
  }).join('');

  if (state.releaseTag !== versionSelect.value) {
    state.manifest = null;
  }
  state.releaseTag = versionSelect.value;
  updateFlashButton();
}

versionSelect.addEventListener('change', () => {
  state.releaseTag = versionSelect.value;
  state.manifest = null;  // reset cached manifest on version change
  updateFlashButton();
});

showAllBtn.addEventListener('click', () => {
  state.showAllReleases = !state.showAllReleases;
  showAllBtn.setAttribute('aria-pressed', state.showAllReleases.toString());
  showAllBtn.textContent = state.showAllReleases ? 'Stable only' : 'Show all';
  state.releaseTag = null;
  state.manifest = null;
  populateVersionDropdown();
});

/* ── Connect / Disconnect ───────────────────────────────────────── */
connectBtn.addEventListener('click', async () => {
  if (!('serial' in navigator)) {
    alert('Web Serial API is not available.\nPlease use Chrome or Edge (version 89+), or the eenky app.');
    return;
  }
  try {
    state.port = await navigator.serial.requestPort({
      filters: [
        { usbVendorId: 0x303a, usbProductId: 0x1001 }, // Espressif native USB JTAG/Serial
        { usbVendorId: 0x1a86, usbProductId: 0x55d3 }, // WCH CH343 USB-UART bridge (Seeed Sticky)
      ],
    });
    state.transport = new Transport(state.port, false);
    portBadge.textContent = `Connected`;
    portBadge.classList.add('connected');
    connectBtn.style.display = 'none';
    disconnectBtn.style.display = '';
    log(`${mi('usb')} Serial port selected.`, 'info');
    updateFlashButton();
  } catch (err) {
    if (err.name !== 'NotFoundError') {
      log(`${mi('error')} Connect failed: ${err.message}`, 'error');
    }
  }
});

disconnectBtn.addEventListener('click', async () => {
  await closePort();
  portBadge.textContent = 'Not connected';
  portBadge.classList.remove('connected');
  connectBtn.style.display = '';
  disconnectBtn.style.display = 'none';
  updateFlashButton();
});

async function closePort() {
  try {
    if (state.transport) await state.transport.disconnect();
    if (state.port) await state.port.close();
  } catch (_) { }
  state.transport = null;
  state.port = null;
  state.loader = null;
}

/* ── Flash Button State ─────────────────────────────────────────── */
function updateFlashButton() {
  if (state.flashing) { flashBtn.disabled = true; return; }
  const hasPort = !!state.port;
  const hasTarget = !!state.target;
  const hasMode = !!state.mode;
  const hasVersion = (state.mode === 'switch' || state.mode === 'backup') ? true : !!versionSelect.value;
  flashBtn.disabled = !(hasPort && hasTarget && hasMode && hasVersion);
}

function resetProgressUI() {
  flashDone.style.display = 'none';
  if (doneDualbootTip) doneDualbootTip.style.display = 'none';
  progressSection.style.display = 'none';
  if (slotConfirmBox) slotConfirmBox.style.display = 'none';
  if (swapConfirmBox) swapConfirmBox.style.display = 'none';
  clearProgressActivity();
  progressBar.style.width = '0%';
  progressBar.setAttribute('aria-valuenow', 0);
  if (progressBarWrap) progressBarWrap.setAttribute('aria-valuenow', 0);
  progressBar.classList.remove('complete');
  progressLabel.textContent = 'Flashing…';
  progressPct.textContent = '';
  flashLog.textContent = '';
}

step4Back.addEventListener('click', () => {
  resetProgressUI();
  goToStep(3);
});

/* ── Flash Sequence ─────────────────────────────────────────────── */
flashBtn.addEventListener('click', startFlash);
flashAgainBtn.addEventListener('click', () => {
  resetProgressUI();
  updateFlashButton();
});

async function initLoader() {
  if (!state.loader) {
    const terminal = {
      clean: () => { flashLog.textContent = ''; },
      writeLine: (s) => log(s),
      write: (s) => log(s, 'raw'),
    };
    const baudrate = state.mode === 'backup' ? 115200 : FLASH_BAUD;
    state.loader = new ESPLoader({
      transport: state.transport,
      baudrate,
      romBaudrate: 115200,
      terminal,
    });
  } else if (state.mode === 'backup') {
    state.loader.baudrate = 115200;
  } else {
    state.loader.baudrate = FLASH_BAUD;
  }
  return state.loader;
}

async function startFlash() {
  if (state.flashing) return;
  state.flashing = true;
  flashBtn.disabled = true;
  step4Back.disabled = true;
  flashDone.style.display = 'none';
  if (slotConfirmBox) slotConfirmBox.style.display = 'none';
  if (swapConfirmBox) swapConfirmBox.style.display = 'none';
  progressSection.style.display = '';
  flashLog.textContent = '';
  setIndeterminateProgress('Connecting to device…');

  try {
    // Detect chip
    log(`${mi('bolt')} Connecting to chip…`, 'info');
    const loader = await initLoader();
    const chip = await loader.main();
    log(`${mi('check_circle')} Chip detected: ${chip || 'connected'}`, 'info');

    let cancelled = false;
    let flashResult = null;
    if (state.mode === 'switch') {
      flashResult = await flashSwapPartition(loader);
      if (flashResult && flashResult.cancelled) cancelled = true;
    } else if (state.mode === 'backup') {
      await backupFullFlash(loader);
    } else {
      flashResult = await flashFromManifest(loader);
      if (flashResult && flashResult.cancelled) cancelled = true;
    }

    if (cancelled) {
      clearProgressActivity();
      progressBar.style.width = '0%';
      progressBar.setAttribute('aria-valuenow', 0);
      if (progressBarWrap) progressBarWrap.setAttribute('aria-valuenow', 0);
      progressLabel.textContent = 'Cancelled';
      progressPct.textContent = '';
      flashBtn.disabled = false;
      await closePort();
      portBadge.textContent = 'Not connected';
      portBadge.classList.remove('connected');
      connectBtn.style.display = '';
      disconnectBtn.style.display = 'none';
      return;
    }

    clearProgressActivity();
    progressBar.style.width = '100%';
    progressBar.setAttribute('aria-valuenow', 100);
    if (progressBarWrap) progressBarWrap.setAttribute('aria-valuenow', 100);
    progressBar.classList.add('complete');
    progressLabel.textContent = 'Done!';
    progressPct.textContent = '100%';

    const doneTitle = $id('done-title');
    const doneDesc = $id('done-desc');
    if (state.mode === 'backup') {
      if (doneTitle) doneTitle.textContent = 'Flash backup created successfully!';
      if (doneDesc) doneDesc.textContent = 'The backup file has been saved to your downloads.';
      if (flashAgainBtn) flashAgainBtn.textContent = 'Backup Again';
      log(`${mi('check_circle')} Flash backup complete! You may now close or disconnect.`, 'success');
    } else if (state.mode === 'switch' && flashResult?.swappedTo) {
      if (doneTitle) doneTitle.textContent = `Switched boot partition to ${flashResult.swappedTo}!`;
      if (doneDesc) {
        doneDesc.textContent =
          `The device is rebooting into ${flashResult.swappedTo} (${flashResult.swappedPartition}). You may disconnect it now.`;
      }
      if (flashAgainBtn) flashAgainBtn.textContent = 'Swap Again';
      log(`${mi('check_circle')} Boot partition switched to ${flashResult.swappedTo}. Device is rebooting.`, 'success');
    } else {
      if (doneTitle) doneTitle.textContent = 'Firmware flashed successfully!';
      if (doneDesc) doneDesc.textContent = 'The device is rebooting. You may disconnect it now.';
      if (flashAgainBtn) flashAgainBtn.textContent = 'Flash Again';
      log(`${mi('check_circle')} All done! Device is rebooting.`, 'success');
    }

    if (doneDualbootTip && flashResult?.dualBootOtherName) {
      const other = flashResult.dualBootOtherName;
      if (doneDualbootText) {
        doneDualbootText.textContent =
          `Dual-boot with ${other}: switch to ${other} anytime from Options → Switch Firmware in eenk. ` +
          `To switch back from ${other} to eenk, use Switch / Restore Firmware here over USB, ` +
          `or keep the eenk .bin on your MicroSD card (outside /stories, /books, and /fonts) and run ${other}'s SD Firmware Update.`;
      }
      if (doneDownloadBin && flashResult.appUrl) {
        doneDownloadBin.href = flashResult.appUrl;
        doneDownloadBin.setAttribute('download', flashResult.appUrl.split('/').pop() || 'eenk-firmware.bin');
        doneDownloadBin.style.display = '';
      } else if (doneDownloadBin) {
        doneDownloadBin.style.display = 'none';
      }
      doneDualbootTip.style.display = '';
    } else if (doneDualbootTip) {
      doneDualbootTip.style.display = 'none';
    }
    flashDone.style.display = '';

    const metricRelease = (state.mode === 'switch' || state.mode === 'backup') ? '' : (state.releaseTag || '');
    emitMetric('flash_complete', state.target || '', state.mode || '', metricRelease);

    await closePort();
    portBadge.textContent = 'Not connected';
    portBadge.classList.remove('connected');
    connectBtn.style.display = '';
    disconnectBtn.style.display = 'none';

  } catch (err) {
    clearProgressActivity();
    const opLabel = state.mode === 'backup' ? 'Backup' : (state.mode === 'switch' ? 'Switch' : 'Flash');
    progressLabel.textContent = `${opLabel} failed`;
    const metricRelease = (state.mode === 'switch' || state.mode === 'backup') ? '' : (state.releaseTag || '');
    emitMetric('flash_error', state.target || '', state.mode || '', metricRelease);
    log(`${mi('error')} ${opLabel} failed: ${err.message}`, 'error');
    console.error(err);
    flashBtn.disabled = false;
  } finally {
    state.flashing = false;
    step4Back.disabled = false;
    if (slotConfirmBox) slotConfirmBox.style.display = 'none';
    if (swapConfirmBox) swapConfirmBox.style.display = 'none';
    updateFlashButton();
  }
}

async function readFlashWithRetry(loader, offset, size, onProgress = null) {
  let attempts = 0;
  while (attempts < 3) {
    try {
      return await loader.readFlash(
        offset,
        size,
        onProgress ? (_pkt, bytesRead, total) => onProgress(bytesRead, total) : null
      );
    } catch (err) {
      attempts++;
      if (attempts >= 3) throw err;
      log(`${mi('warning')} Read retry at 0x${offset.toString(16)} (${attempts}/3): ${err.message}`, 'info');
      await new Promise(r => setTimeout(r, 200));
    }
  }
}

function normalizeChipName(name) {
  return String(name || '').toLowerCase().replace(/[^a-z0-9]/g, '');
}

async function loadManifest(releaseTag = state.releaseTag) {
  const tag = (releaseTag || '').trim();
  if (state.manifest && (!tag || state.manifest.release === tag)) {
    return state.manifest;
  }

  setIndeterminateProgress(`Fetching manifest${tag ? ` (${tag})` : ''}…`);
  log(`${mi('download')} Fetching manifest${tag ? ` for ${tag}` : ''}…`, 'info');

  let found = null;
  if (tag) {
    const enc = encodeURIComponent(tag);
    found = await fetchJsonFirstOk([
      `../firmware/${enc}/manifest.json`,
      `firmware/${enc}/manifest.json`,
      `${PAGES_BASE}/firmware/${enc}/manifest.json`,
    ]);
  }

  // Fallback to top-level manifest only if it matches the requested tag (or no tag was requested).
  if (!found) {
    const legacy = await fetchJsonFirstOk([
      '../manifest.json',
      'manifest.json',
      `${PAGES_BASE}/manifest.json`,
    ]);
    if (legacy && (!tag || legacy.data?.release === tag)) {
      found = legacy;
    }
  }

  if (!found || !found.data) {
    throw new Error(
      tag
        ? `Firmware ${tag} is not staged for web flashing. Select a recent version or download it from GitHub Releases.`
        : 'Failed to fetch manifest.json'
    );
  }

  if (tag && found.data.release && found.data.release !== tag) {
    throw new Error(`Manifest version mismatch: requested ${tag}, got ${found.data.release}.`);
  }

  state.manifest = found.data;
  log(`${mi('check_circle')} Loaded firmware manifest: ${state.manifest.release || tag}`, 'info');
  return state.manifest;
}

function verifyChipMatchesEntry(loader, entry) {
  const detectedChip = loader.chip?.CHIP_NAME;
  if (!detectedChip || !entry?.chip) return;
  const normDetected = normalizeChipName(detectedChip);
  const normExpected = normalizeChipName(entry.chip);
  if (normDetected && normExpected && !normDetected.startsWith(normExpected) && !normExpected.startsWith(normDetected)) {
    throw new Error(
      `Wrong hardware target selected: connected chip is ${detectedChip}, ` +
      `but ${formatTargetLabel(state.target)} expects ${entry.chip.toUpperCase()}. Go back to Step 2 and select the right device.`
    );
  }
}

async function scanSlotKnownName(loader, partition, slotInfo, H, onProgress = null) {
  if (!slotInfo.needsSignatureScan) return slotInfo;
  const scanLen = Math.min(H.KNOWN_FW_SCAN_SIZE, partition.size);
  const chunkSize = 64 * 1024;
  const buf = new Uint8Array(scanLen);
  let offset = 0;
  try {
    while (offset < scanLen) {
      const len = Math.min(chunkSize, scanLen - offset);
      const baseOffset = offset;
      const chunk = await readFlashWithRetry(
        loader,
        partition.offset + offset,
        len,
        onProgress ? (chunkRead) => onProgress(Math.min(scanLen, baseOffset + chunkRead), scanLen) : null
      );
      buf.set(chunk, offset);
      offset += len;
      if (onProgress) onProgress(offset, scanLen);
    }
    const detected = H.detectKnownFirmwareName(buf);
    return detected ? H.applyKnownFirmwareName(slotInfo, detected) : slotInfo;
  } catch (_) {
    return slotInfo;
  }
}

function promptSlotStrategy(previewPlan) {
  return new Promise((resolve) => {
    const otherName = previewPlan.detectedOtherShortName || 'Other firmware';

    if (previewPlan.alreadyDualBoot) {
      slotConfirmHeading.textContent = `Dual-boot detected (${otherName} + eenk)`;
      dualbootOptionTitle.textContent = `Update eenk & keep ${otherName}`;
      dualbootOptionDesc.textContent =
        `Updates eenk while keeping ${otherName} installed. Switch to ${otherName} from Options → Switch Firmware; ` +
        `return to eenk via ${otherName}'s SD Firmware Update (or USB).`;
    } else {
      slotConfirmHeading.textContent = `${otherName} detected`;
      dualbootOptionTitle.textContent = `Dual-boot with ${otherName}`;
      dualbootOptionDesc.textContent =
        `Install eenk alongside ${otherName}. Switch to ${otherName} from Options → Switch Firmware; ` +
        `return to eenk via ${otherName}'s SD Firmware Update (or USB).`;
    }

    overwriteOptionTitle.textContent = `Overwrite ${otherName}`;
    overwriteOptionDesc.textContent =
      `Replace ${otherName} with eenk. Your SD card files are not affected.`;

    const radios = slotConfirmBox.querySelectorAll('input[name="slot-strategy"]');
    const syncSelectedClass = () => {
      const checkedVal = slotConfirmBox.querySelector('input[name="slot-strategy"]:checked')?.value || 'dualboot';
      confirmChoiceDualboot.classList.toggle('selected', checkedVal === 'dualboot');
      confirmChoiceOverwrite.classList.toggle('selected', checkedVal === 'overwrite');
    };

    // Reset default selection to dual-boot
    radios.forEach((r) => { r.checked = (r.value === 'dualboot'); });
    syncSelectedClass();

    const onRadioChange = () => syncSelectedClass();
    radios.forEach((r) => r.addEventListener('change', onRadioChange));

    const cleanup = (result) => {
      radios.forEach((r) => r.removeEventListener('change', onRadioChange));
      slotConfirmCancel.removeEventListener('click', onCancel);
      slotConfirmProceed.removeEventListener('click', onProceed);
      slotConfirmBox.style.display = 'none';
      resolve(result);
    };

    const onCancel = () => cleanup(null);
    const onProceed = () => {
      const choice = slotConfirmBox.querySelector('input[name="slot-strategy"]:checked')?.value || 'dualboot';
      cleanup(choice);
    };

    slotConfirmCancel.addEventListener('click', onCancel);
    slotConfirmProceed.addEventListener('click', onProceed);

    slotConfirmBox.style.display = '';
    slotConfirmBox.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
  });
}

function promptSwapConfirm(plan) {
  return new Promise((resolve) => {
    swapCurrentSlot.textContent = `${plan.currentSlot.displayName} (${plan.currentPartition.label})`;
    swapTargetSlot.textContent = `${plan.targetSlot.displayName} (${plan.targetPartition.label})`;
    swapConfirmProceedLabel.textContent = `Switch to ${plan.targetSlot.shortName}`;

    const cleanup = (confirmed) => {
      swapConfirmCancel.removeEventListener('click', onCancel);
      swapConfirmProceed.removeEventListener('click', onProceed);
      swapConfirmBox.style.display = 'none';
      resolve(confirmed);
    };

    const onCancel = () => cleanup(false);
    const onProceed = () => cleanup(true);

    swapConfirmCancel.addEventListener('click', onCancel);
    swapConfirmProceed.addEventListener('click', onProceed);

    swapConfirmBox.style.display = '';
    swapConfirmBox.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
  });
}

async function inspectOtaSlots(loader, H, { validateForTarget = false, progressBase = 2, progressEnd = 15 } = {}) {
  const stepPct = (frac) => Math.round(progressBase + frac * (progressEnd - progressBase));

  setProgress(stepPct(0), 'Reading partition table…');
  log(`${mi('search')} Reading partition table and OTA slots (this can take up to 20 seconds)…`, 'info');

  const partBuf = await readFlashWithRetry(loader, H.PARTITION_TABLE_OFFSET, H.PARTITION_TABLE_READ_SIZE);
  const partTable = H.parsePartitionTable(partBuf);

  if (validateForTarget) {
    const layoutCheck = H.validatePartitionLayout({ target: state.target, partTable });
    if (!layoutCheck.ok) {
      throw new Error(layoutCheck.error);
    }
  } else if (!partTable.otaData || partTable.otaData.size < 2 * H.OTADATA_SECTOR_SIZE ||
      !partTable.ota0 || !partTable.ota1) {
    throw new Error('Incompatible or legacy partition table detected. This device does not have dual A/B OTA slots.');
  }

  setProgress(stepPct(0.15), 'Reading boot slot state (otadata)…');
  const otaDataBuf = await readFlashWithRetry(loader, partTable.otaData.offset, 2 * H.OTADATA_SECTOR_SIZE);
  const otaState = H.parseOtaData(otaDataBuf);

  setProgress(stepPct(0.25), `Reading ${partTable.ota0.label} & ${partTable.ota1.label} headers…`);
  const slot0Buf = await readFlashWithRetry(loader, partTable.ota0.offset, H.APP_DESC_PROBE_SIZE);
  const slot1Buf = await readFlashWithRetry(loader, partTable.ota1.offset, H.APP_DESC_PROBE_SIZE);
  let slot0 = H.parseAppDesc(slot0Buf);
  let slot1 = H.parseAppDesc(slot1Buf);

  const scanTargets = [];
  if (slot0.needsSignatureScan) scanTargets.push({ idx: 0, part: partTable.ota0, info: slot0 });
  if (slot1.needsSignatureScan) scanTargets.push({ idx: 1, part: partTable.ota1, info: slot1 });

  if (scanTargets.length > 0) {
    const totalScanBytes = scanTargets.reduce(
      (sum, t) => sum + Math.min(H.KNOWN_FW_SCAN_SIZE, t.part.size),
      0
    );
    const totalScanKb = Math.round(totalScanBytes / 1024);
    const slotList = scanTargets.map((t) => t.part.label).join(' & ');
    const estText = scanTargets.length > 1 ? '~20–30 seconds' : '~15–20 seconds';
    log(
      `${mi('search')} Identifying existing firmware in ${slotList} ` +
      `(${totalScanKb} KB — takes ${estText}, please wait)…`,
      'info'
    );

    const scanStartTime = Date.now();
    let completedScanBytes = 0;
    let activeSlotLabel = scanTargets[0].part.label;
    let activeSlotRead = 0;
    let activeSlotTotal = Math.min(H.KNOWN_FW_SCAN_SIZE, scanTargets[0].part.size);
    const statusLine = log(
      `${mi('hourglass_top')} Scanning ${activeSlotLabel}: 0 / ${Math.round(activeSlotTotal / 1024)} KB (0%) — 0s`,
      'info'
    );

    const renderScanStatus = () => {
      const overallRead = Math.min(totalScanBytes, completedScanBytes + activeSlotRead);
      const overallFrac = totalScanBytes > 0 ? overallRead / totalScanBytes : 1;
      const barPct = stepPct(0.3 + overallFrac * 0.7);
      const slotPct = activeSlotTotal > 0 ? Math.min(100, Math.round((activeSlotRead / activeSlotTotal) * 100)) : 100;
      const slotKbRead = Math.round(activeSlotRead / 1024);
      const slotKbTotal = Math.round(activeSlotTotal / 1024);
      const elapsed = formatTime(Date.now() - scanStartTime);

      setProgress(
        barPct,
        `Identifying firmware in ${activeSlotLabel} (${slotKbRead} / ${slotKbTotal} KB · ${elapsed})…`
      );
      updateLogLine(
        statusLine,
        `${mi('hourglass_top')} Scanning ${activeSlotLabel}: ${slotKbRead} / ${slotKbTotal} KB (${slotPct}%) — ${elapsed}`
      );
    };

    renderScanStatus();
    const scanTicker = setInterval(renderScanStatus, 1000);
    try {
      for (const t of scanTargets) {
        activeSlotLabel = t.part.label;
        activeSlotRead = 0;
        activeSlotTotal = Math.min(H.KNOWN_FW_SCAN_SIZE, t.part.size);
        renderScanStatus();

        const scanned = await scanSlotKnownName(loader, t.part, t.info, H, (bytesRead, slotTotal) => {
          activeSlotRead = bytesRead;
          activeSlotTotal = slotTotal;
          renderScanStatus();
        });
        if (t.idx === 0) slot0 = scanned;
        else slot1 = scanned;

        activeSlotRead = activeSlotTotal;
        renderScanStatus();
        completedScanBytes += activeSlotTotal;
      }
      const totalElapsed = formatTime(Date.now() - scanStartTime);
      updateLogLine(
        statusLine,
        `${mi('check_circle')} Finished scanning ${slotList} (${totalScanKb} KB in ${totalElapsed}).`
      );
    } finally {
      clearInterval(scanTicker);
    }
  }

  const s0Tag = otaState.activeOtaIdx === 0 ? ' [active]' : '';
  const s1Tag = otaState.activeOtaIdx === 1 ? ' [active]' : '';
  log(
    `${mi('info')} Detected A/B layout: ${partTable.ota0.label} = ${slot0.displayName}${s0Tag} · ` +
    `${partTable.ota1.label} = ${slot1.displayName}${s1Tag}`,
    'info'
  );

  return { partTable, otaState, slot0, slot1 };
}

async function flashSwapPartition(loader) {
  const H = window.EenkOtaHelpers;
  if (!H) {
    throw new Error('Internal error: OTA helper module failed to load.');
  }

  const { partTable, otaState, slot0, slot1 } = await inspectOtaSlots(loader, H, {
    validateForTarget: false,
    progressBase: 5,
    progressEnd: 55,
  });

  const plan = H.planOtaSwap({ partTable, otaState, slot0, slot1 });
  if (!plan.ok) {
    throw new Error(plan.error);
  }

  setProgress(60, `Ready to switch from ${plan.currentSlot.shortName} to ${plan.targetSlot.shortName}. Confirm below…`);
  log(
    `${mi('help')} Ready to switch boot slot: ${plan.currentSlot.displayName} (${plan.currentPartition.label}) → ` +
    `${plan.targetSlot.displayName} (${plan.targetPartition.label}). Waiting for confirmation…`,
    'info'
  );

  const confirmed = await promptSwapConfirm(plan);
  if (!confirmed) {
    log(`${mi('info')} Cancelled by user. Rebooting device…`, 'info');
    await loader.hardReset();
    return { cancelled: true };
  }

  const otaSectorBytes = H.buildOtaDataSector(plan.newSeq);
  const sectorHex = `0x${plan.otaSectorAddr.toString(16)}`;
  setProgress(80, `Updating boot slot to ${plan.targetSlot.shortName} (${plan.targetPartition.label})…`);
  log(`${mi('bolt')} Writing otadata sector at ${sectorHex} (seq=${plan.newSeq} → ${plan.targetPartition.label})…`, 'info');

  await loader.writeFlash({
    fileArray: [{ data: loader.ui8ToBstr(otaSectorBytes), address: plan.otaSectorAddr }],
    flashSize: 'keep',
    eraseAll: false,
    compress: true,
    reportProgress: (_fileIdx, written, total) => {
      const frac = total > 0 ? Math.min(1, written / total) : 1;
      setProgress(Math.round(80 + frac * 20), `Updating boot slot to ${plan.targetSlot.shortName}…`);
    },
  });

  await loader.hardReset();
  return {
    cancelled: false,
    swappedTo: plan.targetSlot.displayName,
    swappedPartition: plan.targetPartition.label,
  };
}

async function flashOtaInstall(loader, entry, releaseLabel = '') {
  const H = window.EenkOtaHelpers;
  if (!H) {
    throw new Error('Internal error: OTA helper module failed to load.');
  }

  // 1. Inspect device partition table, otadata, and both OTA slot headers.
  const { partTable, otaState, slot0, slot1 } = await inspectOtaSlots(loader, H, {
    validateForTarget: true,
    progressBase: 2,
    progressEnd: 15,
  });

  // 2. Preview install plan and ask user to confirm Dual-Boot vs Overwrite when another firmware is present.
  const previewPlan = H.planOtaInstall({
    target: state.target,
    partTable,
    otaState,
    slot0,
    slot1,
    strategy: 'dualboot',
  });
  if (!previewPlan.ok) {
    throw new Error(previewPlan.error);
  }

  let strategy = 'dualboot';
  if (previewPlan.otherFirmwarePresent) {
    setProgress(15, `Detected ${previewPlan.detectedOtherShortName}. Choose Dual-Boot or Overwrite below…`);
    log(`${mi('help')} ${previewPlan.detectedOtherShortName} detected. Waiting for your confirmation…`, 'info');
    const chosen = await promptSlotStrategy(previewPlan);
    if (!chosen) {
      log(`${mi('info')} Cancelled by user. Rebooting device…`, 'info');
      await loader.hardReset();
      return { cancelled: true };
    }
    strategy = chosen;
  }

  // 3. Download app-only firmware binary.
  const { url } = entry.binaries[0];
  const verSuffix = releaseLabel ? ` ${releaseLabel}` : '';
  log(`${mi('download')} Downloading eenk${verSuffix} firmware…`, 'info');
  const buffer = await fetchBinaryAsArrayBuffer(url, (pct) => {
    setProgress(Math.round(15 + pct * 0.25), `Downloading eenk${verSuffix} (${pct}%)…`);
  });
  const appBytes = new Uint8Array(buffer);

  // 4. Finalize plan with exact binary size and chosen strategy.
  const plan = H.planOtaInstall({
    target: state.target,
    partTable,
    otaState,
    slot0,
    slot1,
    appSize: appBytes.length,
    strategy,
  });
  if (!plan.ok) {
    throw new Error(plan.error);
  }

  const targetHex = `0x${plan.targetPartition.offset.toString(16)}`;
  if (plan.reason === 'overwrite-other') {
    log(
      `${mi('bolt')} Overwriting ${plan.targetSlot.displayName} in ${plan.targetPartition.label} (${targetHex}) with eenk…`,
      'info'
    );
  } else if (plan.reason === 'update-eenk-preserve-other') {
    log(
      `${mi('check_circle')} Updating eenk in ${plan.targetPartition.label} (${targetHex}), ` +
      `preserving ${plan.otherDisplayName} in ${plan.otherPartition.label}.`,
      'success'
    );
  } else if (plan.reason === 'install-empty-slot-dualboot' || plan.reason === 'install-inactive-dualboot') {
    log(
      `${mi('check_circle')} Installing eenk in ${plan.targetPartition.label} (${targetHex}), ` +
      `preserving ${plan.otherDisplayName} in ${plan.otherPartition.label} (dual-boot).`,
      'success'
    );
  } else {
    log(`${mi('bolt')} Flashing eenk to ${plan.targetPartition.label} (${targetHex})…`, 'info');
  }

  const otaSectorBytes = H.buildOtaDataSector(plan.newSeq);
  const fileArray = [
    { data: loader.ui8ToBstr(appBytes), address: plan.targetPartition.offset },
    { data: loader.ui8ToBstr(otaSectorBytes), address: plan.otaSectorAddr },
  ];

  // Weight progress by uncompressed byte size (handles compressed reportProgress cleanly).
  const fileSizes = [appBytes.length, otaSectorBytes.length];
  const totalBytes = fileSizes[0] + fileSizes[1];
  const priorBytes = [0, fileSizes[0]];

  log(`${mi('bolt')} Writing firmware and updating boot slot…`, 'info');
  setProgress(40, `Writing eenk to ${plan.targetPartition.label}…`);
  await loader.writeFlash({
    fileArray,
    flashSize: 'keep',
    eraseAll: false,
    compress: true,
    reportProgress: (fileIdx, written, total) => {
      const fileFrac = total > 0 ? Math.min(1, written / total) : 0;
      const doneBytes = (priorBytes[fileIdx] || 0) + fileFrac * (fileSizes[fileIdx] || 0);
      const frac = totalBytes > 0 ? Math.min(1, doneBytes / totalBytes) : 0;
      const overall = Math.round(40 + frac * 60);
      const label = fileIdx === 0
        ? `Flashing eenk to ${plan.targetPartition.label} (${Math.round(fileFrac * 100)}%)…`
        : 'Updating boot slot (otadata)…';
      setProgress(Math.min(100, overall), label);
    }
  });

  log(`${mi('check_circle')} eenk flashed to ${plan.targetPartition.label} and set as active boot slot.`, 'success');
  await loader.hardReset();
  const isDualBoot = (
    plan.strategy === 'dualboot' &&
    plan.otherFirmwarePresent &&
    plan.otherShortName &&
    plan.otherShortName !== 'empty'
  );
  return {
    cancelled: false,
    dualBootOtherName: isDualBoot ? plan.otherShortName : '',
    appUrl: url,
  };
}

async function flashFromManifest(loader) {
  const manifest = await loadManifest(state.releaseTag);
  const manifestMode = (state.mode === 'install') ? 'update' : state.mode;
  const entry = manifest?.targets?.[state.target]?.[manifestMode];
  if (!entry || !entry.binaries?.length) {
    const rel = manifest.release || state.releaseTag || 'this release';
    throw new Error(
      `${formatTargetLabel(state.target)} is not included in ${rel}. ` +
      `Select a newer release (click "Show all" to include pre-releases/nightlies).`
    );
  }

  verifyChipMatchesEntry(loader, entry);

  const releaseLabel = manifest.release || state.releaseTag || '';
  if (state.mode === 'install') {
    return await flashOtaInstall(loader, entry, releaseLabel);
  }

  const fileArray = [];
  const totalBinaries = entry.binaries.length;

  for (let i = 0; i < totalBinaries; i++) {
    const { offset, url } = entry.binaries[i];
    const verSuffix = releaseLabel ? ` (${releaseLabel})` : '';
    log(`${mi('download')} Downloading binary ${i + 1}/${totalBinaries}${verSuffix}…`, 'info');
    const buffer = await fetchBinaryAsArrayBuffer(url, (pct) => {
      const overall = ((i / totalBinaries) + (pct / 100 / totalBinaries)) * 40;
      setProgress(Math.round(overall), `Downloading ${i + 1}/${totalBinaries}…`);
    });
    fileArray.push({
      data: loader.ui8ToBstr(new Uint8Array(buffer)),
      address: typeof offset === 'string' ? parseInt(offset, 16) : offset
    });
  }

  log(`${mi('bolt')} Erasing flash and writing factory image…`, 'info');
  setProgress(40, state.mode === 'factory' ? 'Erasing flash (this may take a moment)…' : 'Writing firmware…');
  await loader.writeFlash({
    fileArray,
    flashSize: 'keep',
    eraseAll: state.mode === 'factory',
    compress: true,
    reportProgress: (fileIdx, written, total) => {
      const filePct = total > 0 ? (written / total) : 0;
      const overall = 40 + ((fileIdx / totalBinaries) + (filePct / totalBinaries)) * 60;
      setProgress(Math.min(100, Math.round(overall)), `Flashing ${fileIdx + 1}/${totalBinaries}…`);
    }
  });

  log(`${mi('check_circle')} All binaries written.`, 'success');
  await loader.hardReset();
}

async function backupFullFlash(loader) {
  setIndeterminateProgress('Detecting flash size…');
  log(`${mi('download')} Detecting flash size…`, 'info');
  let flashSizeBytes = 16 * 1024 * 1024;
  try {
    const flashSizeKb = await loader.getFlashSize();
    if (flashSizeKb && flashSizeKb > 0) {
      flashSizeBytes = flashSizeKb * 1024;
    }
  } catch (err) {
    log(`${mi('warning')} Flash size autodetection failed: ${err.message}. Defaulting to 16 MB.`, 'info');
  }

  if (state.transport) state.transport.tracing = false;
  const sizeMb = (flashSizeBytes / (1024 * 1024)).toFixed(0);
  log(`${mi('hard_drive')} Reading full ${sizeMb} MB flash memory from device (at 115,200 baud)…`, 'info');
  log(`${mi('info')} This process takes ~20–25 minutes over USB. Please keep device connected and tab active.`, 'info');
  setProgress(0, `Reading flash: 0.0 / ${sizeMb}.0 MB (0%)`);

  const CHUNK_SIZE = 64 * 1024; // 64 KB chunks to prevent JS memory reallocation thrashing
  const flashData = new Uint8Array(flashSizeBytes);
  let bytesRead = 0;
  const startTime = Date.now();

  for (let offset = 0; offset < flashSizeBytes; offset += CHUNK_SIZE) {
    const currentChunkSize = Math.min(CHUNK_SIZE, flashSizeBytes - offset);
    let attempts = 0;
    let chunkBuffer = null;

    while (attempts < 3) {
      try {
        chunkBuffer = await loader.readFlash(offset, currentChunkSize);
        break;
      } catch (err) {
        attempts++;
        log(`${mi('warning')} Read error at 0x${offset.toString(16)} (attempt ${attempts}/3): ${err.message}`, 'info');
        if (attempts >= 3) throw err;
        await new Promise(r => setTimeout(r, 200));
      }
    }

    flashData.set(chunkBuffer, offset);
    bytesRead += currentChunkSize;

    const pct = Math.round((bytesRead / flashSizeBytes) * 100);
    const readMb = (bytesRead / (1024 * 1024)).toFixed(1);
    const totalMbStr = (flashSizeBytes / (1024 * 1024)).toFixed(1);
    const elapsedStr = formatTime(Date.now() - startTime);
    setProgress(pct, `Reading flash: ${readMb} / ${totalMbStr} MB (${pct}%) — ${elapsedStr} elapsed`);
  }

  const elapsedStrFinal = formatTime(Date.now() - startTime);
  log(`${mi('check_circle')} Read ${sizeMb} MB flash in ${elapsedStrFinal}.`, 'success');
  log(`${mi('download')} Saving backup file…`, 'info');

  const filename = `eenk-${state.target || 'device'}-full-flash-backup.bin`;
  const blob = new Blob([flashData], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  setTimeout(() => URL.revokeObjectURL(url), 10000);

  log(`${mi('check_circle')} Download triggered for ${filename}`, 'success');
}

/* ── Fetch binary with progress ─────────────────────────────────── */
async function fetchBinaryAsArrayBuffer(url, onProgress) {
  const res = await fetch(url);
  if (!res.ok) throw new Error(`Failed to fetch ${url.split('/').pop()}: HTTP ${res.status}`);
  const total = parseInt(res.headers.get('content-length') || '0', 10);
  const reader = res.body.getReader();
  const chunks = [];
  let received = 0;

  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    received += value.length;
    if (total > 0 && onProgress) onProgress(Math.round(received / total * 100));
  }

  const buffer = new Uint8Array(received);
  let pos = 0;
  for (const chunk of chunks) {
    buffer.set(chunk, pos);
    pos += chunk.length;
  }
  return buffer.buffer;
}

function arrayBufferToBase64(buffer) {
  const bytes = new Uint8Array(buffer);
  let binary = '';
  for (let i = 0; i < bytes.byteLength; i++) binary += String.fromCharCode(bytes[i]);
  return btoa(binary);
}

/* ── Log & Progress helpers ─────────────────────────────────────── */
function mi(icon) {
  return `<span class="material-symbols-outlined" style="font-size:1.05em;vertical-align:-2px;margin-right:4px;">${icon}</span>`;
}

function log(msg, type = 'default') {
  const line = document.createElement('span');
  line.innerHTML = msg + '\n';
  if (type === 'success') line.className = 'log-success';
  else if (type === 'error') line.className = 'log-error';
  else if (type === 'info') line.className = 'log-info';
  flashLog.appendChild(line);
  flashLog.scrollTop = flashLog.scrollHeight;
  return line;
}

function updateLogLine(line, msg) {
  if (!line) return;
  line.innerHTML = msg + '\n';
  flashLog.scrollTop = flashLog.scrollHeight;
}

function formatTime(ms) {
  const totalSec = Math.floor(ms / 1000);
  const mins = Math.floor(totalSec / 60);
  const secs = totalSec % 60;
  return mins > 0 ? `${mins}m ${secs}s` : `${secs}s`;
}

function setProgress(pct, label) {
  const clamped = Math.max(0, Math.min(100, pct));
  progressBar.classList.remove('indeterminate', 'complete');
  progressBar.style.width = `${clamped}%`;
  progressBar.setAttribute('aria-valuenow', clamped);
  if (progressBarWrap) progressBarWrap.setAttribute('aria-valuenow', clamped);
  if (label !== undefined) progressLabel.textContent = label;
  progressPct.textContent = `${clamped}%`;
}

function setIndeterminateProgress(label) {
  progressBar.classList.remove('complete');
  progressBar.classList.add('indeterminate');
  progressBar.style.width = '';
  progressBar.removeAttribute('aria-valuenow');
  if (progressBarWrap) progressBarWrap.removeAttribute('aria-valuenow');
  if (label !== undefined) progressLabel.textContent = label;
  progressPct.textContent = '';
}

function clearProgressActivity() {
  progressBar.classList.remove('indeterminate');
}

/* ── Theme sync with eenky ──────────────────────────────────────── */
if (IS_ELECTRON) {
  // Listen for theme messages from eenky parent frame
  window.addEventListener('message', (e) => {
    if (e.data?.type === 'change-theme') {
      document.body.classList.remove('theme-dark', 'theme-light');
      document.body.classList.add(`theme-${e.data.theme}`);
    }
  });
}

/* ── Init ───────────────────────────────────────────────────────── */
(function init() {
  goToStep(1);

  // Check Web Serial availability and warn if missing
  if (!('serial' in navigator)) {
    const warning = document.createElement('div');
    warning.style.cssText = 'background:#FF4D00;color:#fff;padding:0.75rem 1.5rem;font-size:0.85rem;border-bottom:2px solid #111;font-family:Inter,sans-serif;';
    warning.innerHTML = `${mi('warning')} Web Serial API not available in this browser. Please use Chrome or Edge (v89+), or open this page from the eenky app.`;
    document.body.prepend(warning);
    connectBtn.disabled = true;
  }
  // Track clicks on GitHub Releases links inside the Flasher iframe
  document.addEventListener('click', (ev) => {
    const link = ev.target.closest('a[href]');
    if (!link) return;
    const href = link.getAttribute('href') || '';
    const relMatch = href.match(/^https?:\/\/github\.com\/t0mg\/([a-zA-Z0-9._-]+)\/releases(?:\/|$)/i);
    if (relMatch) {
      emitMetric('release_click', relMatch[1].toLowerCase(), 'flasher');
    }
  });
})();
