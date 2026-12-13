/**
 * device-manager/serial-protocol.js
 *
 * Portable USB Serial file transfer protocol for eenk devices (ESP32-C3 / ESP32-S3).
 * Loads cleanly as a browser <script> tag (global EenkSerialProtocol) AND
 * exports { EenkSerialProtocol, crc32_le } in CommonJS environments for unit testing.
 *
 * Protocol:
 *   v1: line-based text commands + binary CHUNK payloads (128 B chunks, whole-file CRC32-LE)
 *   v2: negotiated chunk size (up to 2048 B), per-chunk CRC32-LE with instant chunk retry,
 *       ABORT command for fast resync, atomic temp-file commit on device.
 *
 * CRC32-LE (polynomial 0xEDB88320) matches ESP32 <rom/crc.h>.
 */

// ── CRC32-LE (matches ESP32 <rom/crc.h> implementation) ──────────────────
const makeCRCTable = function () {
    let c;
    const crcTable = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
        c = n;
        for (let k = 0; k < 8; k++) {
            c = ((c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1));
        }
        crcTable[n] = c >>> 0;
    }
    return crcTable;
};
const crcTable = makeCRCTable();

const crc32_le = function (crc, buf) {
    crc = (crc ^ 0xFFFFFFFF) >>> 0;
    for (let i = 0; i < buf.length; i++) {
        crc = ((crc >>> 8) ^ crcTable[(crc ^ buf[i]) & 0xFF]) >>> 0;
    }
    return (crc ^ 0xFFFFFFFF) >>> 0;
};

const toHex8 = (n) => (n >>> 0).toString(16).padStart(8, '0');

// ── Protocol class (global, no ES module export) ─────────────────────────
class EenkSerialProtocol {
    constructor() {
        this.port = null;
        this.reader = null;
        this.writer = null;
        this._chunks = [];
        this._bufferedLength = 0;
        this._waiter = null;
        this._pumpPromise = null;
        this._closing = false;
        this._closed = false;
        this._closeError = null;
        this._lock = Promise.resolve();
        this.protocolVersion = 1;
        this.maxChunkSize = 128;
        this.firmwareVersion = '';
        this._encoder = new TextEncoder();
        this._decoder = new TextDecoder();
    }

    get isConnected() {
        return !!(this.port && !this._closed && !this._closing);
    }

    async connect(existingPort = null) {
        try {
            this._closing = false;
            this._closed = false;
            this._closeError = null;
            this._clearBuffer();

            this.port = existingPort || await navigator.serial.requestPort({
                filters: [
                    { usbVendorId: 0x303a, usbProductId: 0x1001 }, // Espressif native USB JTAG/Serial
                    { usbVendorId: 0x1a86, usbProductId: 0x55d3 }, // WCH CH343 USB-UART bridge (Seeed Sticky)
                ],
            });

            // Web Serial defaults bufferSize to 255 bytes; request 16 KB to
            // prevent host-side RX overruns during fast transfers.
            try {
                await this.port.open({ baudRate: 115200, bufferSize: 16384 });
            } catch (_) {
                await this.port.open({ baudRate: 115200 });
            }

            this._startReadPump();

            // Allow time for device to restart or clear buffers
            await this._sleep(100);
            this._clearBuffer();

            // Send sync multiple times — ESP32 resets on Web Serial connection
            // and takes a couple of seconds to boot and enter MENU mode.
            for (let i = 0; i < 15; i++) {
                if (this._closed) {
                    throw this._closeError || new Error('Serial port closed');
                }
                await this._writeLine('EENK_SYNC');
                const deadline = Date.now() + 600;
                while (Date.now() < deadline) {
                    const remaining = Math.max(10, deadline - Date.now());
                    let response;
                    try {
                        response = await this._readLine(remaining);
                    } catch (err) {
                        if (err.message === 'Read timeout') break;
                        throw err;
                    }
                    if (response.startsWith('OK EENK')) {
                        const parts = response.split(' ');
                        const version = parts[2] || '1';
                        const freeBytes = parseInt(parts[3] || '0', 10);
                        const fwVersion = parts[4] || '';
                        const advertisedChunk = parseInt(parts[5] || '0', 10);

                        this.protocolVersion = parseInt(version, 10) || 1;
                        this.firmwareVersion = fwVersion;
                        if (this.protocolVersion >= 2) {
                            this.maxChunkSize = (advertisedChunk >= 128 && advertisedChunk <= 4096)
                                ? advertisedChunk
                                : 1024;
                        } else {
                            this.maxChunkSize = 128;
                        }

                        // Briefly settle & discard any stray OK lines from earlier EENK_SYNC probes
                        await this._sleep(60);
                        this._clearBuffer();
                        return { version, freeBytes, fwVersion, maxChunkSize: this.maxChunkSize };
                    } else if (response.length > 0) {
                        console.log('Device said:', response);
                    }
                }
            }
            throw new Error('Failed to synchronize with device after multiple attempts.');
        } catch (e) {
            await this.disconnect();
            throw e;
        }
    }

    async disconnect() {
        // Send DISCONNECT *before* setting _closing = true so _writeLine()
        // actually transmits it and waits briefly for the device's OK BYE.
        if (this.port && !this._closed && !this._closing) {
            try {
                await this._writeLine('DISCONNECT');
                if (!this._waiter) {
                    try {
                        await this._readLine(500);
                    } catch (_) { }
                }
            } catch (_) { }
        }

        this._closing = true;
        this._rejectWaiter(new Error('Disconnected'));

        if (this.writer) {
            try { this.writer.releaseLock(); } catch (_) { }
            this.writer = null;
        }

        if (this.reader) {
            try { await this.reader.cancel(); } catch (_) { }
        }
        if (this._pumpPromise) {
            try { await this._pumpPromise; } catch (_) { }
            this._pumpPromise = null;
        }
        if (this.reader) {
            try { this.reader.releaseLock(); } catch (_) { }
            this.reader = null;
        }
        if (this.port) {
            try { await this.port.close(); } catch (_) { }
            this.port = null;
        }
        this._clearBuffer();
        this._closed = true;
    }

    /**
     * Serialize top-level protocol commands so concurrent UI actions cannot
     * interleave on the wire or trigger concurrent serial reads.
     */
    _exclusive(fn) {
        const run = this._lock.then(fn, fn);
        this._lock = run.catch(() => { });
        return run;
    }

    /**
     * Read lines until a protocol response (OK* / ERR*) arrives, skipping
     * blank lines and stray firmware debug logs (e.g. e-ink refresh timing).
     */
    async _readProtocolLine(timeoutMs = 15000) {
        const deadline = Date.now() + timeoutMs;
        while (true) {
            const remaining = Math.max(10, deadline - Date.now());
            const line = await this._readLine(remaining);
            if (line === '') continue;
            if (line.startsWith('OK') || line.startsWith('ERR')) {
                return line;
            }
            console.debug('[serial-protocol] Skipping device log:', line);
            if (Date.now() >= deadline) {
                throw new Error('Read timeout');
            }
        }
    }

    /**
     * Recover a clean command-loop state after a transient transfer error or timeout.
     * Works with both v2 firmware (instant ABORT) and v1 firmware (invalid cmd / timeout exit).
     */
    resync(timeoutMs = 12000) {
        return this._exclusive(() => this._resyncUnlocked(timeoutMs));
    }

    async _resyncUnlocked(timeoutMs = 12000) {
        if (!this.port || this._closed || this._closing) {
            throw this._closeError || new Error('Serial port closed');
        }

        this._clearBuffer();
        try {
            await this._writeLine('ABORT');
        } catch (_) {
            throw this._closeError || new Error('Serial port closed');
        }

        const deadline = Date.now() + timeoutMs;
        while (Date.now() < deadline) {
            if (this._closed || this._closing) {
                throw this._closeError || new Error('Serial port closed');
            }

            await this._writeLine('EENK_SYNC');
            const sliceDeadline = Math.min(deadline, Date.now() + 800);
            while (Date.now() < sliceDeadline) {
                const remaining = Math.max(10, sliceDeadline - Date.now());
                let line;
                try {
                    line = await this._readLine(remaining);
                } catch (err) {
                    if (err.message === 'Read timeout') break;
                    throw err;
                }
                if (/^OK \d+$/.test(line) || line.startsWith('OK EENK')) {
                    await this._sleep(40);
                    this._clearBuffer();
                    return true;
                }
            }
        }
        throw new Error('Failed to resynchronize with device after transfer error.');
    }

    listFiles(path) {
        return this._exclusive(async () => {
            await this._writeLine(`LIST ${path}`);
            const files = [];
            while (true) {
                const line = await this._readLine(15000);
                if (line === 'END') break;
                if (line.startsWith('ERR')) throw new Error(line);
                const parts = line.split(' ');
                if (parts[0] === 'FILE' && parts.length >= 4) {
                    files.push({ type: parts[1], size: parseInt(parts[2], 10), name: parts.slice(3).join(' ') });
                }
            }
            return files;
        });
    }

    deleteFile(path) {
        return this._exclusive(async () => {
            await this._writeLine(`DELETE ${path}`);
            while (true) {
                const response = await this._readLine(30000);
                if (response.startsWith('ERR')) throw new Error(response);
                if (response.startsWith('OK DELETE')) return;
            }
        });
    }

    uploadFile(path, data, onProgress, options = {}) {
        return this._exclusive(async () => {
            const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
            const maxRetries = options.maxRetries ?? 2;
            const maxChunkRetries = options.maxChunkRetries ?? 3;
            const readTimeoutMs = options.readTimeoutMs ?? 15000;

            let lastErr = null;
            for (let attempt = 0; attempt <= maxRetries; attempt++) {
                if (attempt > 0) {
                    console.warn(`[serial-protocol] Retrying upload of ${path} (attempt ${attempt + 1}/${maxRetries + 1}) after error: ${lastErr?.message}`);
                    if (onProgress) onProgress(0, bytes.length);
                    await this._resyncUnlocked();
                }
                try {
                    await this._uploadFileOnce(path, bytes, onProgress, maxChunkRetries, readTimeoutMs);
                    return;
                } catch (err) {
                    lastErr = err;
                    const nonRetryable = this._isNonRetryableError(err);
                    if (nonRetryable || attempt === maxRetries) {
                        // Best-effort resync so the device does not stay stuck in handleUpload()
                        // for any subsequent commands or manual retries.
                        if (!this._closed && !this._closing) {
                            try { await this._resyncUnlocked(3500); } catch (_) { }
                        }
                        throw err;
                    }
                }
            }
            throw lastErr;
        });
    }

    async _uploadFileOnce(path, bytes, onProgress, maxChunkRetries, readTimeoutMs = 15000) {
        const size = bytes.length;
        await this._writeLine(`UPLOAD ${path} ${size}`);

        // Wait for OK READY (allow up to 15s in case SD FAT free-space scan is slow)
        let readyLine;
        while (true) {
            readyLine = await this._readProtocolLine(readTimeoutMs);
            if (readyLine.startsWith('OK READY')) break;
            if (readyLine.startsWith('ERR')) {
                throw new Error(`Device rejected upload: ${readyLine}`);
            }
            // Ignore stray OK <digits> from an earlier EENK_SYNC probe if any
            if (/^OK \d+$/.test(readyLine)) continue;
            throw new Error(`Device not ready: ${readyLine}`);
        }

        const useChunkCrc = this.protocolVersion >= 2;
        const chunkSize = useChunkCrc ? this.maxChunkSize : 128;
        let runningCrc = 0;

        for (let i = 0; i < size; i += chunkSize) {
            const end = Math.min(i + chunkSize, size);
            const chunk = bytes.subarray(i, end);
            const headerStr = useChunkCrc
                ? `CHUNK ${chunk.length} ${toHex8(crc32_le(0, chunk))}\n`
                : `CHUNK ${chunk.length}\n`;
            const headerBytes = this._encoder.encode(headerStr);

            // Send header + payload in a single USB write transaction
            const frame = new Uint8Array(headerBytes.length + chunk.length);
            frame.set(headerBytes, 0);
            frame.set(chunk, headerBytes.length);

            let chunkAccepted = false;
            for (let retry = 0; retry <= maxChunkRetries; retry++) {
                await this._writeBytes(frame);
                const ack = await this._readProtocolLine(readTimeoutMs);

                if (useChunkCrc && ack.startsWith('ERR CHUNK_CRC')) {
                    if (retry < maxChunkRetries) {
                        console.warn(`[serial-protocol] Chunk CRC mismatch at ${i}/${size} (${ack}), retrying chunk (${retry + 1}/${maxChunkRetries})`);
                        continue;
                    }
                    throw new Error(`Chunk CRC failed at ${i}/${size} after ${maxChunkRetries + 1} attempts: ${ack}`);
                }

                if (!ack.startsWith('OK CHUNK')) {
                    throw new Error(`Chunk upload failed at ${i}/${size}: ${ack}`);
                }

                const reportedBytes = parseInt(ack.split(' ')[2], 10);
                if (Number.isFinite(reportedBytes) && reportedBytes !== end) {
                    throw new Error(`Offset mismatch at ${end}/${size}: device reported ${reportedBytes}`);
                }

                chunkAccepted = true;
                break;
            }

            if (!chunkAccepted) {
                throw new Error(`Chunk upload failed at ${i}/${size}`);
            }

            runningCrc = crc32_le(runningCrc, chunk);
            if (onProgress) onProgress(end, size);
        }

        const crcHex = toHex8(runningCrc);
        await this._writeLine(`END ${crcHex}`);
        const finalResp = await this._readProtocolLine(readTimeoutMs);
        if (!finalResp.startsWith('OK UPLOAD')) {
            throw new Error(`Upload finalization failed: ${finalResp}`);
        }
        const echoedCrc = finalResp.split(' ')[2];
        if (echoedCrc && echoedCrc.toLowerCase() !== crcHex) {
            throw new Error(`Upload CRC mismatch: sent ${crcHex}, device confirmed ${echoedCrc}`);
        }
    }

    _isNonRetryableError(err) {
        const msg = err?.message || '';
        return (
            this._closed ||
            this._closing ||
            msg.includes('Serial port closed') ||
            msg.includes('Disconnected') ||
            msg.includes('ERR_NOSPACE') ||
            msg.includes('ERR NOSPACE') ||
            msg.includes('Not enough storage space') ||
            msg.includes('ERR OOM')
        );
    }

    downloadFile(path, onProgress) {
        return this._exclusive(async () => {
            await this._writeLine(`DOWNLOAD ${path}`);
            const response = await this._readProtocolLine(15000);
            if (response.startsWith('ERR')) throw new Error(response);
            const parts = response.split(' ');
            if (parts[0] !== 'OK' || parts[1] !== 'DOWNLOAD') throw new Error(`Unexpected: ${response}`);

            const size = parseInt(parts[2], 10);
            const data = new Uint8Array(size);
            let received = 0, runningCrc = 0;

            while (received < size) {
                let line;
                while (true) {
                    line = await this._readLine(15000);
                    if (line === '') continue;
                    if (line.startsWith('ERR')) throw new Error(line);
                    if (line.startsWith('CHUNK ')) break;
                    console.debug('[serial-protocol] Skipping device log:', line);
                }
                const chunkSize = parseInt(line.split(' ')[1], 10);
                const chunk = await this._readBytes(chunkSize, 15000);
                data.set(chunk, received);
                runningCrc = crc32_le(runningCrc, chunk);
                received += chunkSize;
                if (onProgress) onProgress(received, size);
            }

            let endLine;
            while (true) {
                endLine = await this._readLine(15000);
                if (endLine === '') continue;
                if (endLine.startsWith('ERR')) throw new Error(endLine);
                if (endLine.startsWith('END ')) break;
                console.debug('[serial-protocol] Skipping device log:', endLine);
            }
            const expectedCrc = parseInt(endLine.split(' ')[1], 16) >>> 0;
            if ((runningCrc >>> 0) !== expectedCrc) {
                throw new Error(`CRC mismatch: expected ${toHex8(expectedCrc)}, got ${toHex8(runningCrc)}`);
            }
            return data;
        });
    }

    getInfo() {
        return this._exclusive(async () => {
            await this._writeLine('INFO');
            while (true) {
                const response = await this._readLine(15000);
                if (response.startsWith('ERR')) throw new Error(response);
                const parts = response.split(' ');
                if (parts[0] === 'OK' && parts[1] === 'INFO' && parts.length >= 5) {
                    return { total: parseInt(parts[2], 10), used: parseInt(parts[3], 10), free: parseInt(parts[4], 10) };
                }
            }
        });
    }

    mkdir(path) {
        return this._exclusive(async () => {
            await this._writeLine(`MKDIR ${path}`);
            while (true) {
                const response = await this._readLine(15000);
                if (response.startsWith('ERR')) throw new Error(`mkdir failed: ${response}`);
                if (response.startsWith('OK MKDIR')) return;
            }
        });
    }

    // ── Single-reader background pump & buffer helpers ───────────────────

    _startReadPump() {
        if (!this.port || !this.port.readable) return;
        this.reader = this.port.readable.getReader();
        this._pumpPromise = (async () => {
            try {
                while (!this._closing && this.reader) {
                    const { value, done } = await this.reader.read();
                    if (done) {
                        this._markClosed(new Error('Serial port closed'));
                        break;
                    }
                    if (value && value.length > 0) {
                        this._appendBytes(value);
                    }
                }
            } catch (err) {
                if (!this._closing) {
                    this._markClosed(err instanceof Error ? err : new Error(String(err)));
                }
            } finally {
                if (this.reader) {
                    try { this.reader.releaseLock(); } catch (_) { }
                    this.reader = null;
                }
            }
        })();
    }

    _markClosed(err) {
        this._closed = true;
        this._closeError = err;
        this._rejectWaiter(err);
    }

    _appendBytes(chunk) {
        const copy = chunk instanceof Uint8Array ? chunk : new Uint8Array(chunk);
        if (copy.length === 0) return;
        this._chunks.push(copy);
        this._bufferedLength += copy.length;
        this._checkWaiter();
    }

    _clearBuffer() {
        this._chunks = [];
        this._bufferedLength = 0;
    }

    _tryExtractLine() {
        let totalBeforeNewline = 0;
        let foundChunkIdx = -1;
        let foundOffset = -1;

        for (let c = 0; c < this._chunks.length; c++) {
            const idx = this._chunks[c].indexOf(10); // '\n'
            if (idx !== -1) {
                foundChunkIdx = c;
                foundOffset = idx;
                break;
            }
            totalBeforeNewline += this._chunks[c].length;
        }

        if (foundChunkIdx === -1) {
            return null;
        }

        const lineLen = totalBeforeNewline + foundOffset;
        const lineBytes = new Uint8Array(lineLen);
        let pos = 0;
        for (let c = 0; c < foundChunkIdx; c++) {
            lineBytes.set(this._chunks[c], pos);
            pos += this._chunks[c].length;
        }
        if (foundOffset > 0) {
            lineBytes.set(this._chunks[foundChunkIdx].subarray(0, foundOffset), pos);
        }

        // Consume up through '\n'
        const remaining = this._chunks[foundChunkIdx].subarray(foundOffset + 1);
        if (remaining.length > 0) {
            this._chunks.splice(0, foundChunkIdx + 1, remaining);
        } else {
            this._chunks.splice(0, foundChunkIdx + 1);
        }
        this._bufferedLength -= (lineLen + 1);

        let line = this._decoder.decode(lineBytes);
        if (line.endsWith('\r')) line = line.slice(0, -1);
        return { value: line };
    }

    _tryExtractBytes(count) {
        if (this._bufferedLength < count) {
            return null;
        }
        const out = new Uint8Array(count);
        let needed = count;
        let pos = 0;
        while (needed > 0) {
            const head = this._chunks[0];
            if (head.length <= needed) {
                out.set(head, pos);
                pos += head.length;
                needed -= head.length;
                this._chunks.shift();
            } else {
                out.set(head.subarray(0, needed), pos);
                this._chunks[0] = head.subarray(needed);
                pos += needed;
                needed = 0;
            }
        }
        this._bufferedLength -= count;
        return { value: out };
    }

    _checkWaiter() {
        if (!this._waiter) return;
        const extracted = this._waiter.extract();
        if (extracted !== null) {
            const w = this._waiter;
            this._waiter = null;
            clearTimeout(w.timer);
            w.resolve(extracted.value);
        }
    }

    _rejectWaiter(err) {
        if (!this._waiter) return;
        const w = this._waiter;
        this._waiter = null;
        clearTimeout(w.timer);
        w.reject(err);
    }

    _waitFor(extract, timeoutMs) {
        const immediate = extract();
        if (immediate !== null) {
            return Promise.resolve(immediate.value);
        }
        if (this._closed || this._closing) {
            return Promise.reject(this._closeError || new Error('Serial port closed'));
        }
        if (this._waiter) {
            return Promise.reject(new Error('Concurrent serial read detected'));
        }

        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => {
                if (this._waiter && this._waiter.timer === timer) {
                    this._waiter = null;
                    reject(new Error('Read timeout'));
                }
            }, timeoutMs);

            this._waiter = { extract, resolve, reject, timer };
        });
    }

    async _readLine(timeoutMs = 10000) {
        return this._waitFor(() => this._tryExtractLine(), timeoutMs);
    }

    async _readBytes(count, timeoutMs = 10000) {
        return this._waitFor(() => this._tryExtractBytes(count), timeoutMs);
    }

    async _getWriter() {
        if (!this.writer) this.writer = this.port.writable.getWriter();
        return this.writer;
    }

    async _writeLine(text) {
        await this._writeBytes(this._encoder.encode(text + '\n'));
    }

    async _writeBytes(data) {
        if (!this.port || this._closed || this._closing) {
            throw this._closeError || new Error('Serial port closed');
        }
        const writer = await this._getWriter();
        await writer.write(data);
    }

    _sleep(ms) {
        return new Promise(resolve => setTimeout(resolve, ms));
    }
}

if (typeof module !== 'undefined' && module.exports) {
    module.exports = { EenkSerialProtocol, crc32_le };
}
