/**
 * device-manager/serial-protocol.js
 *
 * Extracted verbatim from tools/eenky/app/renderer/src/core/serialProtocol.js
 * Single change: removed ES module `export` keyword → plain global class
 * so it loads as a <script> tag with no bundler required.
 *
 * Protocol: line-based text commands + binary payload over USB Serial at 115200 baud.
 * CRC32-LE (polynomial 0xEDB88320) used for transfer integrity verification.
 */

// ── CRC32-LE (matches ESP32 <rom/crc.h> implementation) ──────────────────
const makeCRCTable = function () {
    let c;
    const crcTable = [];
    for (let n = 0; n < 256; n++) {
        c = n;
        for (let k = 0; k < 8; k++) {
            c = ((c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1));
        }
        crcTable[n] = c;
    }
    return crcTable;
};
const crcTable = makeCRCTable();

const crc32_le = function (crc, buf) {
    crc = crc ^ (-1);
    for (let i = 0; i < buf.length; i++) {
        crc = (crc >>> 8) ^ crcTable[(crc ^ buf[i]) & 0xFF];
    }
    return (crc ^ (-1)) >>> 0;
};

// ── Protocol class (global, no export) ───────────────────────────────────
//
// Reading model: a single background "pump" owns the stream reader and appends
// everything to _readBuffer. _readLine/_readBytes only look at that buffer and
// wait for the pump to signal new data, so a timed-out read never leaves an
// orphaned reader.read() behind that would later swallow someone else's reply.
//
// The device shares the serial port with its debug log, and it answers SYNCs
// that were queued while it was busy (e.g. booting or refreshing the e-ink
// "USB Connected" screen) with stray "OK <free>" lines. So every command waits
// for its own reply prefix and skips anything else; commands are serialised so
// two callers can never interleave on the wire.
const SYNC_WINDOW_MS = 15000;   // device may still be booting when the port opens
const SYNC_ATTEMPT_MS = 1000;
const BARRIER_TIMEOUT_MS = 15000; // covers the ~4 s e-ink refresh after sync

class EenkSerialProtocol {
    constructor() {
        this.port = null;
        this.reader = null;
        this.writer = null;
        this._readBuffer = new Uint8Array(0);
        this._waiters = [];
        this._pump = null;
        this._closed = false;
        this._lock = Promise.resolve();
    }

    async connect() {
        try {
            this.port = await navigator.serial.requestPort({
                filters: [{ usbVendorId: 12346, usbProductId: 4097 }],
            });
            await this.port.open({ baudRate: 115200 });
            this._closed = false;
            this._startPump();

            // Allow time for device to restart or clear buffers
            await new Promise(resolve => setTimeout(resolve, 100));
            this._readBuffer = new Uint8Array(0);

            // Send SYNC until the device answers. It may still be booting, and
            // the library loop only polls for SYNC between screen updates.
            let hello = null;
            const syncDeadline = Date.now() + SYNC_WINDOW_MS;
            while (!hello && Date.now() < syncDeadline) {
                await this._writeLine('EENK_SYNC');
                try {
                    hello = await this._readUntil(l => l.startsWith('OK EENK'), SYNC_ATTEMPT_MS, false);
                } catch (e) {
                    if (e.message !== 'Read timeout') throw e;
                }
            }
            if (!hello) throw new Error('Failed to synchronize with device after multiple attempts.');

            const parts = hello.split(' ');
            const version = parts[2] || '1';
            const freeBytes = parseInt(parts[3] || '0', 10);

            // Barrier: any extra SYNCs we sent are answered before this INFO,
            // so once its reply arrives the stream is clean.
            await this._writeLine('INFO');
            await this._readUntil(l => l.startsWith('OK INFO'), BARRIER_TIMEOUT_MS);
            return { version, freeBytes };
        } catch (e) {
            await this.disconnect();
            throw e;
        }
    }

    async disconnect() {
        if (this.writer) {
            try { await this._writeLine('DISCONNECT'); } catch (_) { }
            try { this.writer.releaseLock(); } catch (_) { }
            this.writer = null;
        }
        this._closed = true;
        if (this.reader) {
            try { await this.reader.cancel(); } catch (_) { }
        }
        if (this._pump) {
            try { await this._pump; } catch (_) { }
            this._pump = null;
        }
        if (this.port) {
            try { await this.port.close(); } catch (_) { }
            this.port = null;
        }
        this._readBuffer = new Uint8Array(0);
        this._notify();
    }

    listFiles(path) {
        return this._exclusive(async () => {
            await this._writeLine(`LIST ${path}`);
            const files = [];
            while (true) {
                const line = await this._readUntil(l => l === 'END' || l.startsWith('FILE '));
                if (line === 'END') break;
                const parts = line.split(' ');
                if (parts.length >= 4) {
                    files.push({ type: parts[1], size: parseInt(parts[2], 10), name: parts.slice(3).join(' ') });
                }
            }
            return files;
        });
    }

    deleteFile(path) {
        return this._exclusive(async () => {
            await this._writeLine(`DELETE ${path}`);
            await this._readUntil(l => l.startsWith('OK DELETE'));
        });
    }

    uploadFile(path, data, onProgress) {
        return this._exclusive(async () => {
            const size = data.length;
            await this._writeLine(`UPLOAD ${path} ${size}`);
            try {
                await this._readUntil(l => l.startsWith('OK READY'));
            } catch (e) {
                throw new Error(`Device not ready: ${e.message}`);
            }

            const chunkSize = 128; // Prevents ESP32 USB CDC RX buffer overflow
            let runningCrc = 0;

            for (let i = 0; i < size; i += chunkSize) {
                const chunk = data.slice(i, i + chunkSize);
                await this._writeLine(`CHUNK ${chunk.length}`);
                await this._writeBytes(chunk);
                runningCrc = crc32_le(runningCrc, chunk);
                try {
                    await this._readUntil(l => l.startsWith('OK CHUNK'));
                } catch (e) {
                    throw new Error(`Chunk upload failed: ${e.message}`);
                }
                if (onProgress) onProgress(i + chunk.length, size);
            }

            const crcHex = (runningCrc >>> 0).toString(16).padStart(8, '0');
            await this._writeLine(`END ${crcHex}`);
            try {
                await this._readUntil(l => l.startsWith('OK UPLOAD'), 5000);
            } catch (e) {
                throw new Error(`Upload failed: ${e.message}`);
            }
        });
    }

    downloadFile(path, onProgress) {
        return this._exclusive(async () => {
            await this._writeLine(`DOWNLOAD ${path}`);
            const response = await this._readUntil(l => l.startsWith('OK DOWNLOAD'));
            const size = parseInt(response.split(' ')[2], 10);
            const data = new Uint8Array(size);
            let received = 0, runningCrc = 0;

            while (received < size) {
                const line = await this._readUntil(l => l.startsWith('CHUNK '));
                const chunkSize = parseInt(line.split(' ')[1], 10);
                const chunk = await this._readBytes(chunkSize);
                data.set(chunk, received);
                runningCrc = crc32_le(runningCrc, chunk);
                received += chunkSize;
                if (onProgress) onProgress(received, size);
            }

            const endLine = await this._readUntil(l => l.startsWith('END '));
            const expectedCrc = parseInt(endLine.split(' ')[1], 16);
            if (runningCrc !== expectedCrc) {
                throw new Error(`CRC mismatch: expected ${expectedCrc.toString(16)}, got ${runningCrc.toString(16)}`);
            }
            return data;
        });
    }

    getInfo() {
        return this._exclusive(async () => {
            await this._writeLine('INFO');
            const parts = (await this._readUntil(l => l.startsWith('OK INFO '))).split(' ');
            return { total: parseInt(parts[2], 10), used: parseInt(parts[3], 10), free: parseInt(parts[4], 10) };
        });
    }

    mkdir(path) {
        return this._exclusive(async () => {
            await this._writeLine(`MKDIR ${path}`);
            try {
                await this._readUntil(l => l.startsWith('OK MKDIR'));
            } catch (e) {
                throw new Error(`mkdir failed: ${e.message}`);
            }
        });
    }

    // ── Internal helpers ─────────────────────────────────────────────────

    /** Run fn after any in-flight command finishes, so replies can't interleave. */
    _exclusive(fn) {
        const run = this._lock.then(fn, fn);
        this._lock = run.catch(() => { });
        return run;
    }

    _startPump() {
        this.reader = this.port.readable.getReader();
        this._pump = (async () => {
            try {
                while (true) {
                    const { value, done } = await this.reader.read();
                    if (done) break;
                    if (value && value.length) {
                        const newBuf = new Uint8Array(this._readBuffer.length + value.length);
                        newBuf.set(this._readBuffer);
                        newBuf.set(value, this._readBuffer.length);
                        this._readBuffer = newBuf;
                        this._notify();
                    }
                }
            } catch (_) {
                // Port lost or reader cancelled; readers see _closed below.
            } finally {
                this._closed = true;
                try { this.reader.releaseLock(); } catch (_) { }
                this.reader = null;
                this._notify();
            }
        })();
    }

    _notify() {
        const waiters = this._waiters;
        this._waiters = [];
        waiters.forEach(resolve => resolve());
    }

    /** Wait until the pump delivers more data or the deadline passes. */
    _waitForData(deadline) {
        return new Promise(resolve => {
            const timer = setTimeout(resolve, Math.max(0, deadline - Date.now()));
            this._waiters.push(() => { clearTimeout(timer); resolve(); });
        });
    }

    /**
     * Read lines until one satisfies `match`, skipping debug-log noise and
     * stale replies. A line starting with "ERR" fails the command (unless
     * errorsFail is false, as during sync when stale errors may be in flight).
     */
    async _readUntil(match, timeoutMs = 10000, errorsFail = true) {
        const deadline = Date.now() + timeoutMs;
        while (true) {
            const line = await this._readLine(Math.max(1, deadline - Date.now()));
            if (match(line)) return line;
            if (errorsFail && line.startsWith('ERR')) throw new Error(line);
            if (line) console.debug('[eenk serial] skipped:', line);
        }
    }

    async _readLine(timeoutMs = 10000) {
        const deadline = Date.now() + timeoutMs;
        while (true) {
            const newlineIdx = this._readBuffer.indexOf(10);
            if (newlineIdx !== -1) {
                const lineBytes = this._readBuffer.slice(0, newlineIdx);
                this._readBuffer = this._readBuffer.slice(newlineIdx + 1);
                let line = new TextDecoder().decode(lineBytes);
                if (line.endsWith('\r')) line = line.slice(0, -1);
                return line;
            }
            if (this._closed) throw new Error('Serial port closed');
            if (Date.now() >= deadline) throw new Error('Read timeout');
            await this._waitForData(deadline);
        }
    }

    async _readBytes(count, timeoutMs = 10000) {
        const deadline = Date.now() + timeoutMs;
        while (this._readBuffer.length < count) {
            if (this._closed) throw new Error('Serial port closed');
            if (Date.now() >= deadline) throw new Error('Read timeout');
            await this._waitForData(deadline);
        }
        const result = this._readBuffer.slice(0, count);
        this._readBuffer = this._readBuffer.slice(count);
        return result;
    }

    async _writeLine(text) {
        await this._writeBytes(new TextEncoder().encode(text + '\n'));
    }

    async _writeBytes(data) {
        if (!this.writer) this.writer = this.port.writable.getWriter();
        await this.writer.write(data);
    }
}
