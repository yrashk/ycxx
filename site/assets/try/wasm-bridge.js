// ycxx.org/try (#3565): bridges the unkernel Linux VM and the visitor's browser WebAssembly engine.
//
// Provides:
//   1. A shared MemoryFs mounted at /mnt/browser (symlinked at ~/browser) for bidirectional file
//      transfer between the VM and the browser page.
//   2. Host commands registered with unkernel's createKernel({ commands }):
//        wasm-run          compile-in-VM, run-in-browser (freestanding exports, canvas, WASI, --in/--out)
//        browser-download  download any VM file (or stdin) to the visitor's machine
//        browser-upload    pick file(s) from the visitor's machine and write them into the VM
//   3. An interactive Browser Files & Wasm Runner panel under the playground: drag-and-drop upload,
//      one-click download, live <canvas> runner with snapshot-back-to-VM, and export caller.

export const MOUNT_PATH = '/mnt/browser';
const HOME_ALIAS = '/home/user/browser';

const enc = new TextEncoder();
const dec = new TextDecoder();

export function formatBytes(n) {
  if (n < 1024) return `${n} B`;
  if (n < 1048576) return `${(n / 1024).toFixed(1)} KiB`;
  return `${(n / 1048576).toFixed(1)} MiB`;
}

export function normalizePath(p, cwd = '/home/user', home = '/home/user') {
  if (!p) return cwd;
  let s = p;
  if (s === '~') s = home;
  else if (s.startsWith('~/')) s = `${home}/${s.slice(2)}`;
  if (!s.startsWith('/')) s = `${cwd.replace(/\/+$/, '')}/${s}`;
  const parts = [];
  for (const part of s.split('/')) {
    if (!part || part === '.') continue;
    if (part === '..') parts.pop();
    else parts.push(part);
  }
  return '/' + parts.join('/');
}

export function mountRelPath(absPath) {
  for (const prefix of [MOUNT_PATH, HOME_ALIAS]) {
    if (absPath === prefix) return '/';
    if (absPath.startsWith(prefix + '/')) return absPath.slice(prefix.length);
  }
  return null;
}

export function isCanvasModule(exports) {
  return (
    exports &&
    exports.memory instanceof WebAssembly.Memory &&
    typeof exports.width === 'function' &&
    typeof exports.height === 'function' &&
    typeof exports.framebuffer === 'function' &&
    (typeof exports.step === 'function' || typeof exports.render === 'function')
  );
}

export function encodePpm(rgba, width, height) {
  const header = enc.encode(`P6\n${width} ${height}\n255\n`);
  const out = new Uint8Array(header.length + width * height * 3);
  out.set(header, 0);
  let o = header.length;
  for (let i = 0; i < width * height * 4; i += 4) {
    out[o++] = rgba[i];
    out[o++] = rgba[i + 1];
    out[o++] = rgba[i + 2];
  }
  return out;
}

export function parseWasmRunArgs(argv) {
  const opts = {
    help: false,
    list: false,
    canvas: false,
    invoke: null,
    inputFile: null,
    outputFile: null,
    file: null,
    fnArgs: [],
    error: null,
  };
  const pos = [];
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '-h' || a === '--help') { opts.help = true; return opts; }
    if (a === '--list' || a === '--exports') { opts.list = true; continue; }
    if (a === '--canvas') { opts.canvas = true; continue; }
    if (a === '--invoke' || a === '-i') {
      if (i + 1 >= argv.length) { opts.error = `${a} requires a function name`; return opts; }
      opts.invoke = argv[++i];
      continue;
    }
    if (a.startsWith('--invoke=')) { opts.invoke = a.slice(9); continue; }
    if (a === '--in') {
      if (i + 1 >= argv.length) { opts.error = '--in requires a file path'; return opts; }
      opts.inputFile = argv[++i];
      continue;
    }
    if (a.startsWith('--in=')) { opts.inputFile = a.slice(5); continue; }
    if (a === '--out' || a === '-o') {
      if (i + 1 >= argv.length) { opts.error = `${a} requires a file path`; return opts; }
      opts.outputFile = argv[++i];
      continue;
    }
    if (a.startsWith('--out=')) { opts.outputFile = a.slice(6); continue; }
    if (a === '--') { pos.push(...argv.slice(i + 1)); break; }
    if (a.startsWith('-') && a !== '-') { opts.error = `unknown option: ${a}`; return opts; }
    pos.push(a);
  }
  if (pos.length > 0) opts.file = pos[0];
  if (!opts.invoke && pos.length > 1) {
    opts.invoke = pos[1];
    opts.fnArgs = pos.slice(2);
  } else if (pos.length > 1) {
    opts.fnArgs = pos.slice(1);
  }
  return opts;
}

class WasiExit extends Error {
  constructor(code) {
    super(`WASI exit ${code}`);
    this.code = code;
  }
}

// Lightweight browser WASI Preview 1 shim (supports wasm32 and Memory64/BigInt pointers).
export function createWasiImports({ args = ['app.wasm'], env = {}, stdin = new Uint8Array(0), onStdout, onStderr } = {}) {
  let memory = null;
  let stdinPos = 0;
  const argBytes = args.map((s) => enc.encode(s + '\0'));
  const envBytes = Object.entries(env).map(([k, v]) => enc.encode(`${k}=${v}\0`));
  const ESUCCESS = 0, EBADF = 8, EINVAL = 28;
  const num = (v) => (typeof v === 'bigint' ? Number(v) : v);
  const view = () => new DataView(memory.buffer);
  const u8 = () => new Uint8Array(memory.buffer);

  const writeSize = (dv, off, val, is64) => {
    if (is64) dv.setBigUint64(off, BigInt(val), true);
    else dv.setUint32(off, val >>> 0, true);
  };
  const readSize = (dv, off, is64) => (is64 ? Number(dv.getBigUint64(off, true)) : dv.getUint32(off, true));

  const wasi = {
    args_sizes_get(argcPtr, argvBufSizePtr) {
      const is64 = typeof argcPtr === 'bigint';
      const dv = view();
      const total = argBytes.reduce((s, b) => s + b.length, 0);
      writeSize(dv, num(argcPtr), argBytes.length, is64);
      writeSize(dv, num(argvBufSizePtr), total, is64);
      return ESUCCESS;
    },
    args_get(argvPtr, argvBufPtr) {
      const is64 = typeof argvPtr === 'bigint';
      const stride = is64 ? 8 : 4;
      const dv = view(), mem = u8();
      let p = num(argvPtr), b = num(argvBufPtr);
      for (const item of argBytes) {
        writeSize(dv, p, b, is64);
        p += stride;
        mem.set(item, b);
        b += item.length;
      }
      return ESUCCESS;
    },
    environ_sizes_get(countPtr, bufSizePtr) {
      const is64 = typeof countPtr === 'bigint';
      const dv = view();
      const total = envBytes.reduce((s, b) => s + b.length, 0);
      writeSize(dv, num(countPtr), envBytes.length, is64);
      writeSize(dv, num(bufSizePtr), total, is64);
      return ESUCCESS;
    },
    environ_get(envPtr, envBufPtr) {
      const is64 = typeof envPtr === 'bigint';
      const stride = is64 ? 8 : 4;
      const dv = view(), mem = u8();
      let p = num(envPtr), b = num(envBufPtr);
      for (const item of envBytes) {
        writeSize(dv, p, b, is64);
        p += stride;
        mem.set(item, b);
        b += item.length;
      }
      return ESUCCESS;
    },
    fd_write(fd, iovsPtr, iovsLen, nwrittenPtr) {
      if (fd !== 1 && fd !== 2) return EBADF;
      const is64 = typeof iovsPtr === 'bigint';
      const elem = is64 ? 16 : 8, half = is64 ? 8 : 4;
      const dv = view(), mem = u8();
      let written = 0;
      const base = num(iovsPtr), count = num(iovsLen);
      for (let i = 0; i < count; i++) {
        const ptr = readSize(dv, base + i * elem, is64);
        const len = readSize(dv, base + i * elem + half, is64);
        const slice = mem.slice(ptr, ptr + len);
        if (fd === 1) onStdout?.(slice);
        else onStderr?.(slice);
        written += len;
      }
      writeSize(dv, num(nwrittenPtr), written, is64);
      return ESUCCESS;
    },
    fd_read(fd, iovsPtr, iovsLen, nreadPtr) {
      if (fd !== 0) return EBADF;
      const is64 = typeof iovsPtr === 'bigint';
      const elem = is64 ? 16 : 8, half = is64 ? 8 : 4;
      const dv = view(), mem = u8();
      let total = 0;
      const base = num(iovsPtr), count = num(iovsLen);
      for (let i = 0; i < count && stdinPos < stdin.length; i++) {
        const ptr = readSize(dv, base + i * elem, is64);
        const len = readSize(dv, base + i * elem + half, is64);
        const n = Math.min(len, stdin.length - stdinPos);
        mem.set(stdin.subarray(stdinPos, stdinPos + n), ptr);
        stdinPos += n;
        total += n;
      }
      writeSize(dv, num(nreadPtr), total, is64);
      return ESUCCESS;
    },
    fd_close() { return ESUCCESS; },
    fd_fdstat_get(fd, bufPtr) {
      if (fd < 0 || fd > 2) return EBADF;
      const dv = view(), p = num(bufPtr);
      dv.setUint8(p, 2); // FILETYPE_CHARACTER_DEVICE
      dv.setUint16(p + 2, 0, true);
      dv.setBigUint64(p + 8, 0xfffffffn, true);
      dv.setBigUint64(p + 16, 0xfffffffn, true);
      return ESUCCESS;
    },
    fd_prestat_get() { return EBADF; },
    fd_prestat_dir_name() { return EBADF; },
    fd_seek() { return EINVAL; },
    clock_time_get(id, _precision, timePtr) {
      const dv = view();
      const ns = id === 0
        ? BigInt(Date.now()) * 1000000n
        : BigInt(Math.round(performance.now() * 1e6));
      dv.setBigUint64(num(timePtr), ns, true);
      return ESUCCESS;
    },
    random_get(bufPtr, bufLen) {
      const len = num(bufLen);
      const target = u8().subarray(num(bufPtr), num(bufPtr) + len);
      for (let off = 0; off < len; off += 65536) {
        crypto.getRandomValues(target.subarray(off, Math.min(len, off + 65536)));
      }
      return ESUCCESS;
    },
    proc_exit(code) { throw new WasiExit(num(code)); },
    sched_yield() { return ESUCCESS; },
  };

  return {
    imports: { wasi_snapshot_preview1: wasi },
    setMemory(m) { memory = m; },
  };
}

function parseNumericArg(raw, useBigInt = false) {
  const s = String(raw).trim();
  if (useBigInt) return BigInt(s);
  if (/^-?(0x[0-9a-f]+|\d+)$/i.test(s)) return Number(s);
  const f = Number(s);
  if (!Number.isNaN(f)) return f;
  throw new Error(`expected numeric argument, got ${JSON.stringify(raw)}`);
}

function callExport(fn, rawArgs) {
  const numArgs = rawArgs.map((a) => parseNumericArg(a, false));
  try {
    return fn(...numArgs);
  } catch (err) {
    if (err instanceof TypeError && /BigInt/i.test(err.message)) {
      const bigArgs = rawArgs.map((a) => parseNumericArg(a, true));
      return fn(...bigArgs);
    }
    throw err;
  }
}

async function readStreamAll(stream) {
  const reader = stream.getReader();
  const chunks = [];
  let total = 0;
  while (true) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    total += value.byteLength;
  }
  const out = new Uint8Array(total);
  let off = 0;
  for (const c of chunks) { out.set(c, off); off += c.byteLength; }
  return out;
}

async function writeText(stream, text) {
  const w = stream.getWriter();
  await w.write(text);
  w.releaseLock();
}

const WASM_RUN_HELP = `Usage: wasm-run [options] <file.wasm | -> [fn [args...]]

Run a WebAssembly module natively in your browser's WebAssembly engine.

Options:
  --invoke <fn>   Call exported function <fn> with numeric arguments
  --canvas        Open the live browser canvas runner for framebuffer exports
  --in <file>     Load VM file into input_ptr()/process() (or WASI stdin)
  --out <file>    Save output bytes/result back into the VM (e.g. ~/browser/out.txt)
  --list          List module imports and exports without running
  -h, --help      Show this help

Examples:
  wasm-run ~/browser/life.wasm
  wasm-run ~/browser/transform.wasm fib 20
  wasm-run --in ~/samples/hello.cpp --out ~/browser/report.txt ~/browser/transform.wasm
`;

export function createWasmBridge({ panel, getVm, browserFs }) {
  let active = null; // { name, bytes, instance, exports, canvasLoop, running, isCanvas }
  const logs = [];

  const log = (msg) => {
    const ts = new Date().toLocaleTimeString([], { hour12: false, hour: '2-digit', minute: '2-digit', second: '2-digit' });
    logs.push(`[${ts}] ${msg}`);
    if (logs.length > 80) logs.splice(0, logs.length - 80);
    renderLog();
  };

  async function readGuestFile(absPath) {
    const rel = mountRelPath(absPath);
    if (rel && rel !== '/' && browserFs.exists(rel)) {
      return browserFs.readFile(rel);
    }
    const vm = await getVm();
    const res = await vm.exec('/bin/cat', [absPath], { encoding: 'buffer' });
    if (res.exitCode !== 0) {
      const msg = res.stderr ? dec.decode(res.stderr).trim() : `cannot read ${absPath}`;
      throw new Error(msg || `cannot read ${absPath}`);
    }
    return res.stdout;
  }

  async function writeGuestFile(absPath, bytes) {
    const rel = mountRelPath(absPath);
    if (rel && rel !== '/') {
      browserFs.writeFile(rel, bytes);
      renderFiles();
      return;
    }
    const vm = await getVm();
    const res = await vm.exec('/bin/sh', ['-c', 'mkdir -p "$(dirname "$1")" && cat > "$1"', '--', absPath], { input: bytes });
    if (res.exitCode !== 0) {
      throw new Error((res.stderr || `cannot write ${absPath}`).trim());
    }
  }

  function triggerDownload(name, bytes) {
    const blob = new Blob([bytes], { type: name.endsWith('.wasm') ? 'application/wasm' : 'application/octet-stream' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = name;
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 5000);
  }

  function pickBrowserFiles({ multiple = true, promptText = null, signal = null } = {}) {
    return new Promise((resolve) => {
      const input = document.createElement('input');
      input.type = 'file';
      input.multiple = multiple;
      input.style.display = 'none';
      let settled = false;
      let banner = null;
      const done = (files) => {
        if (settled) return;
        settled = true;
        banner?.remove();
        input.remove();
        resolve(files);
      };
      if (signal) signal.addEventListener('abort', () => done([]), { once: true });
      input.addEventListener('change', () => done(Array.from(input.files || [])));
      input.addEventListener('cancel', () => done([]));
      document.body.append(input);

      if (promptText && panel && ui.body) {
        setOpen(true);
        banner = document.createElement('div');
        banner.className = 'pg-b-prompt';
        const span = document.createElement('span');
        span.textContent = promptText;
        const choose = document.createElement('button');
        choose.type = 'button';
        choose.className = 'pg-b-btn pg-b-pri';
        choose.textContent = 'Choose file…';
        choose.addEventListener('click', () => input.click());
        const cancel = document.createElement('button');
        cancel.type = 'button';
        cancel.className = 'pg-b-btn';
        cancel.textContent = 'Cancel';
        cancel.addEventListener('click', () => done([]));
        banner.append(span, choose, cancel);
        ui.body.prepend(banner);
        if (typeof navigator !== 'undefined' && navigator.userActivation?.isActive) {
          try { input.click(); } catch { /* user can click Choose file… */ }
        }
        return;
      }
      input.click();
    });
  }

  async function instantiateModule(bytes, { args = ['app.wasm'], stdin = new Uint8Array(0), onStdout, onStderr } = {}) {
    const mod = await WebAssembly.compile(bytes);
    const imports = WebAssembly.Module.imports(mod);
    const exportsDesc = WebAssembly.Module.exports(mod);
    const needsWasi = imports.some((i) => i.module === 'wasi_snapshot_preview1');
    const wasi = needsWasi ? createWasiImports({ args, stdin, onStdout, onStderr }) : null;
    const instance = await WebAssembly.instantiate(mod, wasi ? wasi.imports : {});
    if (wasi && instance.exports.memory instanceof WebAssembly.Memory) {
      wasi.setMemory(instance.exports.memory);
    }
    return { mod, imports, exportsDesc, instance, needsWasi };
  }

  function stopCanvasLoop() {
    if (active?.rafId) {
      cancelAnimationFrame(active.rafId);
      active.rafId = 0;
    }
    if (active) active.running = false;
  }

  function drawCanvasFrame() {
    if (!active?.isCanvas || !ui.canvas) return;
    const e = active.exports;
    const w = Number(e.width()), h = Number(e.height());
    const ptr = Number(e.framebuffer());
    if (ui.canvas.width !== w || ui.canvas.height !== h) {
      ui.canvas.width = w;
      ui.canvas.height = h;
    }
    const ctx = ui.canvas.getContext('2d');
    const rgba = new Uint8ClampedArray(e.memory.buffer, ptr, w * h * 4).slice();
    ctx.putImageData(new ImageData(rgba, w, h), 0, 0);
    const parts = [`${w}×${h}`];
    if (typeof e.generation === 'function') parts.push(`gen ${e.generation()}`);
    if (typeof e.live_cells === 'function') parts.push(`${e.live_cells()} live`);
    ui.canvasMeta.textContent = parts.join(' · ');
  }

  function startCanvasLoop() {
    if (!active?.isCanvas) return;
    active.running = true;
    if (ui.playBtn) ui.playBtn.textContent = 'Pause';
    if (typeof requestAnimationFrame !== 'function') return;
    let last = 0;
    const tick = (now) => {
      if (!active?.running) return;
      if (now - last >= 55) {
        last = now;
        try {
          if (typeof active.exports.step === 'function') active.exports.step();
          else if (typeof active.exports.render === 'function') active.exports.render(now);
          drawCanvasFrame();
        } catch (err) {
          stopCanvasLoop();
          log(`canvas error: ${err.message}`);
          return;
        }
      }
      active.rafId = requestAnimationFrame(tick);
    };
    active.rafId = requestAnimationFrame(tick);
  }

  function saveCanvasSnapshot() {
    if (!active?.isCanvas) return null;
    const e = active.exports;
    const w = Number(e.width()), h = Number(e.height());
    const ptr = Number(e.framebuffer());
    const rgba = new Uint8ClampedArray(e.memory.buffer, ptr, w * h * 4);
    const stem = active.name.replace(/\.wasm$/, '');
    const ppmName = `${stem}-frame.ppm`;
    const stateName = `${stem}-state.txt`;
    browserFs.writeFile(`/${ppmName}`, encodePpm(rgba, w, h));
    const lines = [
      `module: ${active.name}`,
      `dimensions: ${w}x${h}`,
      ...(typeof e.generation === 'function' ? [`generation: ${e.generation()}`] : []),
      ...(typeof e.live_cells === 'function' ? [`live_cells: ${e.live_cells()}`] : []),
      ...(typeof e.checksum === 'function' ? [`checksum: 0x${(Number(e.checksum()) >>> 0).toString(16).padStart(8, '0')}`] : []),
    ];
    browserFs.writeFile(`/${stateName}`, enc.encode(lines.join('\n') + '\n'));
    renderFiles();
    log(`Saved snapshot back to VM: ~/browser/${ppmName} and ~/browser/${stateName}`);
    return { ppmName, stateName };
  }

  async function loadIntoRunner(name, bytes, { openPanel = true, autoPlay = true } = {}) {
    stopCanvasLoop();
    const { imports, exportsDesc, instance, needsWasi } = await instantiateModule(bytes, {
      args: [name],
      onStdout: (chunk) => log(`${name} stdout: ${dec.decode(chunk).trimEnd()}`),
      onStderr: (chunk) => log(`${name} stderr: ${dec.decode(chunk).trimEnd()}`),
    });
    const exports = instance.exports;
    const canvas = isCanvasModule(exports);
    active = { name, bytes, instance, exports, exportsDesc, imports, needsWasi, isCanvas: canvas, running: false, rafId: 0 };
    if (openPanel && ui.body) setOpen(true);
    renderRunner();
    if (canvas) {
      if (typeof exports.init === 'function') exports.init();
      drawCanvasFrame();
      saveCanvasSnapshot();
      if (autoPlay) startCanvasLoop();
      log(`Loaded ${name} (${formatBytes(bytes.byteLength)}) into browser canvas`);
    } else {
      log(`Loaded ${name} (${formatBytes(bytes.byteLength)}, ${exportsDesc.filter((x) => x.kind === 'function').length} exported functions)`);
    }
    return active;
  }

  // ---- Registered unkernel host commands --------------------------------------------------------

  const commands = {
    'wasm-run': async (c) => {
      const opts = parseWasmRunArgs(c.args);
      if (opts.help) return WASM_RUN_HELP;
      if (opts.error) {
        await writeText(c.stderr, `wasm-run: ${opts.error}\nTry 'wasm-run --help'.\n`);
        return 2;
      }
      const home = c.env.HOME || '/home/user';
      let bytes, label;
      try {
        if (!opts.file || opts.file === '-') {
          if (c.isTTY.stdin && !opts.file) {
            await writeText(c.stderr, 'wasm-run: missing .wasm file\nTry \'wasm-run --help\'.\n');
            return 2;
          }
          bytes = await readStreamAll(c.stdin);
          label = 'stdin.wasm';
        } else {
          const abs = normalizePath(opts.file, c.cwd, home);
          bytes = await readGuestFile(abs);
          label = abs.split('/').pop() || 'module.wasm';
        }
      } catch (err) {
        await writeText(c.stderr, `wasm-run: ${err.message}\n`);
        return 1;
      }

      if (bytes.byteLength < 8 || bytes[0] !== 0x00 || bytes[1] !== 0x61 || bytes[2] !== 0x73 || bytes[3] !== 0x6d) {
        await writeText(c.stderr, `wasm-run: ${label} is not a WebAssembly binary\n`);
        return 1;
      }

      let inBytes = null;
      if (opts.inputFile) {
        try {
          inBytes = await readGuestFile(normalizePath(opts.inputFile, c.cwd, home));
        } catch (err) {
          await writeText(c.stderr, `wasm-run: --in: ${err.message}\n`);
          return 1;
        }
      }

      const stdoutChunks = [];
      let stdoutWriter = null;
      const emitOut = (chunk) => {
        stdoutChunks.push(chunk);
        if (!stdoutWriter) stdoutWriter = c.stdout.getWriter();
        stdoutWriter.write(chunk).catch(() => {});
      };
      let stderrWriter = null;
      const emitErr = (chunk) => {
        if (!stderrWriter) stderrWriter = c.stderr.getWriter();
        stderrWriter.write(chunk).catch(() => {});
      };

      try {
        const loaded = await instantiateModule(bytes, {
          args: [label, ...opts.fnArgs],
          stdin: inBytes || new Uint8Array(0),
          onStdout: emitOut,
          onStderr: emitErr,
        });
        const { imports, exportsDesc, instance, needsWasi } = loaded;
        const exports = instance.exports;

        if (opts.list) {
          const lines = [`Module: ${label} (${formatBytes(bytes.byteLength)})`];
          if (imports.length) {
            lines.push('Imports:');
            for (const im of imports) lines.push(`  ${im.module}.${im.name} (${im.kind})`);
          }
          lines.push('Exports:');
          for (const ex of exportsDesc) lines.push(`  ${ex.name} (${ex.kind})`);
          return lines.join('\n') + '\n';
        }

        // Buffer round-trip mode (--in with input_ptr / output_ptr / process exports)
        if (inBytes && !opts.invoke && typeof exports.input_ptr === 'function' &&
            typeof exports.output_ptr === 'function' && typeof exports.process === 'function' &&
            exports.memory instanceof WebAssembly.Memory) {
          const cap = typeof exports.input_cap === 'function' ? Number(exports.input_cap()) : inBytes.byteLength;
          const n = Math.min(inBytes.byteLength, cap);
          const inPtr = Number(exports.input_ptr());
          new Uint8Array(exports.memory.buffer).set(inBytes.subarray(0, n), inPtr);
          const t0 = performance.now();
          const outLen = Number(exports.process(n));
          const ms = (performance.now() - t0).toFixed(2);
          const outPtr = Number(exports.output_ptr());
          const outBytes = new Uint8Array(exports.memory.buffer).slice(outPtr, outPtr + Math.max(0, outLen));
          log(`wasm-run ${label}: process(${n} B) -> ${outBytes.byteLength} B in ${ms} ms`);
          if (opts.outputFile) {
            const outAbs = normalizePath(opts.outputFile, c.cwd, home);
            await writeGuestFile(outAbs, outBytes);
            return `Browser Wasm ran ${label}: processed ${n} B -> ${outBytes.byteLength} B in ${ms} ms, saved to ${opts.outputFile}\n`;
          }
          return outBytes;
        }

        // Live canvas mode (explicit --canvas or auto-detected framebuffer exports when no fn specified)
        if (opts.canvas || (!opts.invoke && isCanvasModule(exports))) {
          if (!isCanvasModule(exports)) {
            await writeText(c.stderr, `wasm-run: ${label} does not export width(), height(), framebuffer(), and step()/render()\n`);
            return 1;
          }
          await loadIntoRunner(label, bytes, { openPanel: true, autoPlay: true });
          const w = Number(exports.width()), h = Number(exports.height());
          const stem = label.replace(/\.wasm$/, '');
          return `Running ${label} (${w}x${h}) in the browser canvas below.\n` +
                 `Saved initial snapshot to ~/browser/${stem}-frame.ppm and ~/browser/${stem}-state.txt; click "Save snapshot to VM" anytime to update.\n`;
        }

        // Explicit export call
        if (opts.invoke) {
          const fn = exports[opts.invoke];
          if (typeof fn !== 'function') {
            const avail = exportsDesc.filter((x) => x.kind === 'function').map((x) => x.name).join(', ');
            await writeText(c.stderr, `wasm-run: ${label} has no exported function '${opts.invoke}' (exports: ${avail || 'none'})\n`);
            return 1;
          }
          const t0 = performance.now();
          const res = callExport(fn, opts.fnArgs);
          const ms = (performance.now() - t0).toFixed(2);
          const text = res === undefined ? '' : `${res}\n`;
          log(`wasm-run ${label} ${opts.invoke}(${opts.fnArgs.join(', ')}) => ${res} (${ms} ms)`);
          if (opts.outputFile) {
            const outAbs = normalizePath(opts.outputFile, c.cwd, home);
            await writeGuestFile(outAbs, enc.encode(text));
          }
          return text;
        }

        // WASI _start or freestanding main
        if (typeof exports._start === 'function') {
          let exitCode = 0;
          const t0 = performance.now();
          try {
            exports._start();
          } catch (err) {
            if (err instanceof WasiExit) exitCode = err.code;
            else throw err;
          }
          const ms = (performance.now() - t0).toFixed(2);
          log(`wasm-run ${label} _start() exited ${exitCode} (${ms} ms)`);
          if (opts.outputFile) {
            const merged = new Uint8Array(stdoutChunks.reduce((s, b) => s + b.byteLength, 0));
            let off = 0;
            for (const b of stdoutChunks) { merged.set(b, off); off += b.byteLength; }
            await writeGuestFile(normalizePath(opts.outputFile, c.cwd, home), merged);
          }
          return exitCode;
        }

        if (typeof exports.main === 'function') {
          const t0 = performance.now();
          let code = 0;
          try {
            code = Number(exports.main(0, 0) ?? 0);
          } catch (err) {
            if (err instanceof WasiExit) code = err.code;
            else throw err;
          }
          const ms = (performance.now() - t0).toFixed(2);
          log(`wasm-run ${label} main() returned ${code} (${ms} ms)`);
          return code;
        }

        // Fallback: load into browser export-caller panel
        await loadIntoRunner(label, bytes, { openPanel: true, autoPlay: false });
        const fns = exportsDesc.filter((x) => x.kind === 'function').map((x) => x.name).join(', ');
        return `Loaded ${label} in the Browser Wasm Runner below (exports: ${fns || 'none'}${needsWasi ? ', WASI' : ''}).\n`;
      } catch (err) {
        await writeText(c.stderr, `wasm-run: ${err.message}\n`);
        return 1;
      } finally {
        stdoutWriter?.releaseLock();
        stderrWriter?.releaseLock();
      }
    },

    'browser-download': async (c) => {
      if (!c.args.length || c.args[0] === '-h' || c.args[0] === '--help') {
        return 'Usage: browser-download <file | -> [download-name]\nDownload a file from the Linux VM to your computer.\n';
      }
      const home = c.env.HOME || '/home/user';
      try {
        let bytes, name;
        if (c.args[0] === '-') {
          bytes = await readStreamAll(c.stdin);
          name = c.args[1] || 'download.bin';
        } else {
          const abs = normalizePath(c.args[0], c.cwd, home);
          bytes = await readGuestFile(abs);
          name = c.args[1] || abs.split('/').pop() || 'download.bin';
        }
        triggerDownload(name, bytes);
        log(`Downloaded ${name} (${formatBytes(bytes.byteLength)})`);
        return `Downloaded ${name} (${formatBytes(bytes.byteLength)})\n`;
      } catch (err) {
        await writeText(c.stderr, `browser-download: ${err.message}\n`);
        return 1;
      }
    },

    'browser-upload': async (c) => {
      if (c.args[0] === '-h' || c.args[0] === '--help') {
        return 'Usage: browser-upload [dest-path]\nPick file(s) from your computer and place them in ~/browser/ (or dest-path).\n';
      }
      const home = c.env.HOME || '/home/user';
      const destArg = c.args[0] || null;
      const files = await pickBrowserFiles({
        multiple: !destArg,
        promptText: destArg ? `VM requested a file for ${destArg}` : 'VM requested file(s) to load into ~/browser/',
        signal: c.signal,
      });
      if (!files.length) return { exitCode: 1 };
      const lines = [];
      for (const file of files) {
        const bytes = new Uint8Array(await file.arrayBuffer());
        const target = destArg ? normalizePath(destArg, c.cwd, home) : `${MOUNT_PATH}/${file.name}`;
        await writeGuestFile(target, bytes);
        log(`Uploaded ${file.name} (${formatBytes(bytes.byteLength)}) -> ${target}`);
        lines.push(`${target} (${formatBytes(bytes.byteLength)})`);
      }
      return lines.join('\n') + '\n';
    },
  };

  // ---- Interactive Browser Files & Wasm Runner UI -----------------------------------------------

  const ui = {};
  let isOpen = false;

  function setOpen(open) {
    isOpen = open;
    if (!panel) return;
    panel.dataset.open = open ? 'true' : 'false';
    ui.body.hidden = !open;
    ui.toggleBtn.setAttribute('aria-expanded', String(open));
    ui.toggleBtn.textContent = open ? 'Hide panel' : 'Open Browser Wasm & Files';
  }

  function listSharedFiles(dir = '/') {
    const out = [];
    for (const name of browserFs.list(dir)) {
      const full = dir === '/' ? `/${name}` : `${dir}/${name}`;
      const st = browserFs.stat(full);
      if (!st) continue;
      if (st.type === 'dir') out.push(...listSharedFiles(full));
      else if (st.type === 'file') out.push({ path: full, name: full.slice(1), size: st.size });
    }
    return out.sort((a, b) => a.name.localeCompare(b.name));
  }

  function renderLog() {
    if (!ui.logEl) return;
    ui.logEl.textContent = logs.length ? logs.join('\n') : 'No browser runs yet. Compile a .wasm to ~/browser/ or run wasm-run from the terminal.';
    ui.logEl.scrollTop = ui.logEl.scrollHeight;
  }

  function renderFiles() {
    if (!panel) return;
    const files = listSharedFiles('/');
    ui.countEl.textContent = files.length ? `${files.length} file${files.length === 1 ? '' : 's'} in ~/browser` : '~/browser is empty';
    ui.fileList.innerHTML = '';
    if (!files.length) {
      const empty = document.createElement('li');
      empty.className = 'pg-b-empty';
      empty.textContent = 'Write files to ~/browser in the VM (e.g. -o ~/browser/life.wasm) or drop files here to load them into the VM.';
      ui.fileList.append(empty);
      return;
    }
    for (const f of files) {
      const li = document.createElement('li');
      li.className = 'pg-b-file';
      const nameSpan = document.createElement('span');
      nameSpan.className = 'pg-b-fname';
      nameSpan.textContent = f.name;
      const sizeSpan = document.createElement('span');
      sizeSpan.className = 'pg-b-fsize';
      sizeSpan.textContent = formatBytes(f.size);
      const actions = document.createElement('span');
      actions.className = 'pg-b-factions';

      if (f.name.endsWith('.wasm')) {
        const runBtn = document.createElement('button');
        runBtn.type = 'button';
        runBtn.className = 'pg-b-btn pg-b-pri';
        runBtn.textContent = 'Run in browser';
        runBtn.addEventListener('click', async () => {
          try {
            await loadIntoRunner(f.name, browserFs.readFile(f.path), { openPanel: true, autoPlay: true });
          } catch (err) {
            log(`Failed to load ${f.name}: ${err.message}`);
          }
        });
        actions.append(runBtn);
      }

      const dlBtn = document.createElement('button');
      dlBtn.type = 'button';
      dlBtn.className = 'pg-b-btn';
      dlBtn.textContent = 'Download';
      dlBtn.addEventListener('click', () => {
        const bytes = browserFs.readFile(f.path);
        triggerDownload(f.name.split('/').pop(), bytes);
        log(`Downloaded ${f.name} (${formatBytes(bytes.byteLength)})`);
      });
      actions.append(dlBtn);

      const rmBtn = document.createElement('button');
      rmBtn.type = 'button';
      rmBtn.className = 'pg-b-btn pg-b-del';
      rmBtn.title = 'Remove from ~/browser';
      rmBtn.textContent = '×';
      rmBtn.addEventListener('click', () => {
        browserFs.rm(f.path, { force: true });
        renderFiles();
      });
      actions.append(rmBtn);

      li.append(nameSpan, sizeSpan, actions);
      ui.fileList.append(li);
    }
  }

  function renderRunner() {
    if (!panel) return;
    if (!active) {
      ui.runnerTitle.textContent = 'No .wasm module loaded';
      ui.canvasWrap.hidden = true;
      ui.callWrap.hidden = true;
      return;
    }
    ui.runnerTitle.textContent = `${active.name} (${formatBytes(active.bytes.byteLength)})`;
    ui.canvasWrap.hidden = !active.isCanvas;
    const fns = active.exportsDesc.filter((x) => x.kind === 'function');
    ui.callWrap.hidden = fns.length === 0;
    ui.fnSelect.innerHTML = '';
    for (const fn of fns) {
      const opt = document.createElement('option');
      opt.value = fn.name;
      opt.textContent = fn.name;
      ui.fnSelect.append(opt);
    }
  }

  async function importFileList(fileList) {
    for (const file of fileList) {
      const bytes = new Uint8Array(await file.arrayBuffer());
      browserFs.writeFile(`/${file.name}`, bytes);
      log(`Loaded ${file.name} (${formatBytes(bytes.byteLength)}) -> ~/browser/${file.name}`);
    }
    renderFiles();
  }

  if (panel) {
    panel.innerHTML = `
      <div class="pg-b-bar">
        <div class="pg-b-lead">
          <span class="pg-b-tag">Wasm ↔ VM</span>
          <span class="pg-b-count">~/browser is empty</span>
        </div>
        <div class="pg-b-bar-actions">
          <button type="button" class="pg-b-btn" data-b="upload">Load file into VM</button>
          <button type="button" class="pg-b-btn pg-b-pri" data-b="toggle" aria-expanded="false">Open Browser Wasm &amp; Files</button>
        </div>
      </div>
      <div class="pg-b-body" hidden>
        <div class="pg-b-col pg-b-files-col">
          <div class="pg-b-head">
            <h4>Shared folder <code>~/browser</code></h4>
            <button type="button" class="pg-b-btn" data-b="upload2">Upload…</button>
          </div>
          <div class="pg-b-drop" tabindex="0">Drop files here to copy them into <code>~/browser/</code> inside the VM.</div>
          <ul class="pg-b-list"></ul>
        </div>
        <div class="pg-b-col pg-b-runner-col">
          <div class="pg-b-head">
            <h4>Browser WebAssembly Runner</h4>
            <span class="pg-b-rtitle">No .wasm module loaded</span>
          </div>
          <div class="pg-b-canvas-wrap" hidden>
            <canvas class="pg-b-canvas" width="96" height="64"></canvas>
            <div class="pg-b-controls">
              <button type="button" class="pg-b-btn pg-b-pri" data-b="play">Pause</button>
              <button type="button" class="pg-b-btn" data-b="step">Step</button>
              <button type="button" class="pg-b-btn" data-b="reset">Reset</button>
              <button type="button" class="pg-b-btn" data-b="snapshot">Save snapshot to VM</button>
              <span class="pg-b-cmeta"></span>
            </div>
          </div>
          <div class="pg-b-call-wrap" hidden>
            <select class="pg-b-select" aria-label="Exported function"></select>
            <input type="text" class="pg-b-args" placeholder="args (e.g. 20)">
            <button type="button" class="pg-b-btn pg-b-pri" data-b="call">Call</button>
            <span class="pg-b-result"></span>
          </div>
          <pre class="pg-b-log"></pre>
        </div>
      </div>`;

    ui.countEl = panel.querySelector('.pg-b-count');
    ui.body = panel.querySelector('.pg-b-body');
    ui.toggleBtn = panel.querySelector('[data-b="toggle"]');
    ui.fileList = panel.querySelector('.pg-b-list');
    ui.drop = panel.querySelector('.pg-b-drop');
    ui.runnerTitle = panel.querySelector('.pg-b-rtitle');
    ui.canvasWrap = panel.querySelector('.pg-b-canvas-wrap');
    ui.canvas = panel.querySelector('.pg-b-canvas');
    ui.canvasMeta = panel.querySelector('.pg-b-cmeta');
    ui.playBtn = panel.querySelector('[data-b="play"]');
    ui.callWrap = panel.querySelector('.pg-b-call-wrap');
    ui.fnSelect = panel.querySelector('.pg-b-select');
    ui.argsInput = panel.querySelector('.pg-b-args');
    ui.resultEl = panel.querySelector('.pg-b-result');
    ui.logEl = panel.querySelector('.pg-b-log');

    ui.toggleBtn.addEventListener('click', () => setOpen(!isOpen));
    for (const b of panel.querySelectorAll('[data-b="upload"],[data-b="upload2"]')) {
      b.addEventListener('click', async () => {
        const files = await pickBrowserFiles({ multiple: true });
        if (files.length) {
          await importFileList(files);
          setOpen(true);
        }
      });
    }

    ui.drop.addEventListener('dragover', (e) => { e.preventDefault(); ui.drop.classList.add('pg-b-over'); });
    ui.drop.addEventListener('dragleave', () => ui.drop.classList.remove('pg-b-over'));
    ui.drop.addEventListener('drop', async (e) => {
      e.preventDefault();
      ui.drop.classList.remove('pg-b-over');
      if (e.dataTransfer?.files?.length) await importFileList(Array.from(e.dataTransfer.files));
    });

    ui.playBtn.addEventListener('click', () => {
      if (!active?.isCanvas) return;
      if (active.running) { stopCanvasLoop(); ui.playBtn.textContent = 'Play'; }
      else startCanvasLoop();
    });
    panel.querySelector('[data-b="step"]').addEventListener('click', () => {
      if (!active?.isCanvas) return;
      stopCanvasLoop();
      ui.playBtn.textContent = 'Play';
      if (typeof active.exports.step === 'function') active.exports.step();
      drawCanvasFrame();
    });
    panel.querySelector('[data-b="reset"]').addEventListener('click', () => {
      if (!active?.isCanvas) return;
      if (typeof active.exports.init === 'function') active.exports.init();
      drawCanvasFrame();
    });
    panel.querySelector('[data-b="snapshot"]').addEventListener('click', () => {
      saveCanvasSnapshot();
    });
    ui.canvas.addEventListener('click', (ev) => {
      if (!active?.isCanvas || typeof active.exports.on_click !== 'function') return;
      const rect = ui.canvas.getBoundingClientRect();
      const x = Math.floor(((ev.clientX - rect.left) / rect.width) * ui.canvas.width);
      const y = Math.floor(((ev.clientY - rect.top) / rect.height) * ui.canvas.height);
      active.exports.on_click(x, y);
      drawCanvasFrame();
    });
    panel.querySelector('[data-b="call"]').addEventListener('click', () => {
      if (!active) return;
      const name = ui.fnSelect.value;
      const fn = active.exports[name];
      if (typeof fn !== 'function') return;
      const rawArgs = ui.argsInput.value.trim() ? ui.argsInput.value.trim().split(/[\s,]+/) : [];
      try {
        const t0 = performance.now();
        const res = callExport(fn, rawArgs);
        const ms = (performance.now() - t0).toFixed(2);
        ui.resultEl.textContent = `${name}(${rawArgs.join(', ')}) => ${res} (${ms} ms)`;
        log(`${active.name}: ${name}(${rawArgs.join(', ')}) => ${res} (${ms} ms)`);
      } catch (err) {
        ui.resultEl.textContent = `error: ${err.message}`;
      }
    });

    browserFs.onChange(() => renderFiles());
    renderFiles();
    renderRunner();
    renderLog();
  }

  return { commands, loadIntoRunner, renderFiles };
}
