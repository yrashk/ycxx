// ycxx.org/try (#3671): compact WebAssembly binary -> WAT disassembler for the Compiler Inspector.
// Decodes standard WebAssembly MVP, sign-extension, bulk-memory, and memory64 modules into
// per-function WAT listings so wasm32/wasm64 builds show readable instructions in the browser.

const dec = new TextDecoder();

const VAL_TYPES = {
  0x7f: 'i32',
  0x7e: 'i64',
  0x7d: 'f32',
  0x7c: 'f64',
  0x7b: 'v128',
  0x70: 'funcref',
  0x6f: 'externref',
};

const SIMPLE_OPS = {
  0x00: 'unreachable',
  0x01: 'nop',
  0x05: 'else',
  0x0b: 'end',
  0x0f: 'return',
  0x1a: 'drop',
  0x1b: 'select',
  0x45: 'i32.eqz', 0x46: 'i32.eq', 0x47: 'i32.ne', 0x48: 'i32.lt_s', 0x49: 'i32.lt_u',
  0x4a: 'i32.gt_s', 0x4b: 'i32.gt_u', 0x4c: 'i32.le_s', 0x4d: 'i32.le_u', 0x4e: 'i32.ge_s', 0x4f: 'i32.ge_u',
  0x50: 'i64.eqz', 0x51: 'i64.eq', 0x52: 'i64.ne', 0x53: 'i64.lt_s', 0x54: 'i64.lt_u',
  0x55: 'i64.gt_s', 0x56: 'i64.gt_u', 0x57: 'i64.le_s', 0x58: 'i64.le_u', 0x59: 'i64.ge_s', 0x5a: 'i64.ge_u',
  0x5b: 'f32.eq', 0x5c: 'f32.ne', 0x5d: 'f32.lt', 0x5e: 'f32.gt', 0x5f: 'f32.le', 0x60: 'f32.ge',
  0x61: 'f64.eq', 0x62: 'f64.ne', 0x63: 'f64.lt', 0x64: 'f64.gt', 0x65: 'f64.le', 0x66: 'f64.ge',
  0x67: 'i32.clz', 0x68: 'i32.ctz', 0x69: 'i32.popcnt', 0x6a: 'i32.add', 0x6b: 'i32.sub',
  0x6c: 'i32.mul', 0x6d: 'i32.div_s', 0x6e: 'i32.div_u', 0x6f: 'i32.rem_s', 0x70: 'i32.rem_u',
  0x71: 'i32.and', 0x72: 'i32.or', 0x73: 'i32.xor', 0x74: 'i32.shl', 0x75: 'i32.shr_s',
  0x76: 'i32.shr_u', 0x77: 'i32.rotl', 0x78: 'i32.rotr',
  0x79: 'i64.clz', 0x7a: 'i64.ctz', 0x7b: 'i64.popcnt', 0x7c: 'i64.add', 0x7d: 'i64.sub',
  0x7e: 'i64.mul', 0x7f: 'i64.div_s', 0x80: 'i64.div_u', 0x81: 'i64.rem_s', 0x82: 'i64.rem_u',
  0x83: 'i64.and', 0x84: 'i64.or', 0x85: 'i64.xor', 0x86: 'i64.shl', 0x87: 'i64.shr_s',
  0x88: 'i64.shr_u', 0x89: 'i64.rotl', 0x8a: 'i64.rotr',
  0x8b: 'f32.abs', 0x8c: 'f32.neg', 0x8d: 'f32.ceil', 0x8e: 'f32.floor', 0x8f: 'f32.trunc',
  0x90: 'f32.nearest', 0x91: 'f32.sqrt', 0x92: 'f32.add', 0x93: 'f32.sub', 0x94: 'f32.mul',
  0x95: 'f32.div', 0x96: 'f32.min', 0x97: 'f32.max', 0x98: 'f32.copysign',
  0x99: 'f64.abs', 0x9a: 'f64.neg', 0x9b: 'f64.ceil', 0x9c: 'f64.floor', 0x9d: 'f64.trunc',
  0x9e: 'f64.nearest', 0x9f: 'f64.sqrt', 0xa0: 'f64.add', 0xa1: 'f64.sub', 0xa2: 'f64.mul',
  0xa3: 'f64.div', 0xa4: 'f64.min', 0xa5: 'f64.max', 0xa6: 'f64.copysign',
  0xa7: 'i32.wrap_i64', 0xa8: 'i32.trunc_f32_s', 0xa9: 'i32.trunc_f32_u',
  0xaa: 'i32.trunc_f64_s', 0xab: 'i32.trunc_f64_u',
  0xac: 'i64.extend_i32_s', 0xad: 'i64.extend_i32_u', 0xae: 'i64.trunc_f32_s',
  0xaf: 'i64.trunc_f32_u', 0xb0: 'i64.trunc_f64_s', 0xb1: 'i64.trunc_f64_u',
  0xb2: 'f32.convert_i32_s', 0xb3: 'f32.convert_i32_u', 0xb4: 'f32.convert_i64_s',
  0xb5: 'f32.convert_i64_u', 0xb6: 'f32.demote_f64',
  0xb7: 'f64.convert_i32_s', 0xb8: 'f64.convert_i32_u', 0xb9: 'f64.convert_i64_s',
  0xba: 'f64.convert_i64_u', 0xbb: 'f64.promote_f32',
  0xbc: 'i32.reinterpret_f32', 0xbd: 'i64.reinterpret_f64',
  0xbe: 'f32.reinterpret_i32', 0xbf: 'f64.reinterpret_i64',
  0xc0: 'i32.extend8_s', 0xc1: 'i32.extend16_s',
  0xc2: 'i64.extend8_s', 0xc3: 'i64.extend16_s', 0xc4: 'i64.extend32_s',
};

const MEM_OPS = {
  0x28: 'i32.load', 0x29: 'i64.load', 0x2a: 'f32.load', 0x2b: 'f64.load',
  0x2c: 'i32.load8_s', 0x2d: 'i32.load8_u', 0x2e: 'i32.load16_s', 0x2f: 'i32.load16_u',
  0x30: 'i64.load8_s', 0x31: 'i64.load8_u', 0x32: 'i64.load16_s', 0x33: 'i64.load16_u',
  0x34: 'i64.load32_s', 0x35: 'i64.load32_u',
  0x36: 'i32.store', 0x37: 'i64.store', 0x38: 'f32.store', 0x39: 'f64.store',
  0x3a: 'i32.store8', 0x3b: 'i32.store16', 0x3c: 'i64.store8', 0x3d: 'i64.store16', 0x3e: 'i64.store32',
};

const FC_OPS = {
  0: 'i32.trunc_sat_f32_s', 1: 'i32.trunc_sat_f32_u',
  2: 'i32.trunc_sat_f64_s', 3: 'i32.trunc_sat_f64_u',
  4: 'i64.trunc_sat_f32_s', 5: 'i64.trunc_sat_f32_u',
  6: 'i64.trunc_sat_f64_s', 7: 'i64.trunc_sat_f64_u',
  10: 'memory.copy', 11: 'memory.fill',
};

class Reader {
  constructor(bytes, start = 0, end = bytes.length) {
    this.b = bytes;
    this.dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    this.pos = start;
    this.end = end;
  }

  eof() { return this.pos >= this.end; }
  u8() { return this.b[this.pos++]; }

  u32() {
    let res = 0, shift = 0;
    while (this.pos < this.end) {
      const byte = this.b[this.pos++];
      res |= (byte & 0x7f) << shift;
      if ((byte & 0x80) === 0) return res >>> 0;
      shift += 7;
    }
    return res >>> 0;
  }

  u64() {
    let res = 0n, shift = 0n;
    while (this.pos < this.end) {
      const byte = BigInt(this.b[this.pos++]);
      res |= (byte & 0x7fn) << shift;
      if ((byte & 0x80n) === 0n) return res;
      shift += 7n;
    }
    return res;
  }

  s32() {
    let res = 0, shift = 0, byte = 0;
    while (this.pos < this.end) {
      byte = this.b[this.pos++];
      res |= (byte & 0x7f) << shift;
      shift += 7;
      if ((byte & 0x80) === 0) break;
    }
    if (shift < 32 && (byte & 0x40)) res |= (~0 << shift);
    return res | 0;
  }

  s64() {
    let res = 0n, shift = 0n, byte = 0n;
    while (this.pos < this.end) {
      byte = BigInt(this.b[this.pos++]);
      res |= (byte & 0x7fn) << shift;
      shift += 7n;
      if ((byte & 0x80n) === 0n) break;
    }
    if (shift < 64n && (byte & 0x40n)) res |= (~0n << shift);
    return res;
  }

  f32() { const v = this.dv.getFloat32(this.pos, true); this.pos += 4; return v; }
  f64() { const v = this.dv.getFloat64(this.pos, true); this.pos += 8; return v; }

  str() {
    const len = this.u32();
    const s = dec.decode(this.b.subarray(this.pos, this.pos + len));
    this.pos += len;
    return s;
  }

  skipLimits() {
    const flags = this.u8();
    const is64 = (flags & 0x04) !== 0;
    if (is64) this.u64(); else this.u32();
    if (flags & 0x01) { if (is64) this.u64(); else this.u32(); }
  }
}

function fmtType(t) { return VAL_TYPES[t] || `0x${t.toString(16)}`; }

function fmtSig(sig) {
  if (!sig) return '';
  const parts = [];
  if (sig.params.length) parts.push(`(param ${sig.params.join(' ')})`);
  if (sig.results.length) parts.push(`(result ${sig.results.join(' ')})`);
  return parts.join(' ');
}

function decodeBody(r, funcNames, types) {
  const localGroups = r.u32();
  const locals = [];
  for (let i = 0; i < localGroups; i += 1) {
    const count = r.u32();
    const t = fmtType(r.u8());
    locals.push(count > 1 ? `${count}x ${t}` : t);
  }
  const lines = [];
  if (locals.length) lines.push(`  (local ${locals.join(' ')})`);
  let depth = 1;

  while (!r.eof()) {
    const op = r.u8();
    if (op === 0x0b) {
      depth = Math.max(0, depth - 1);
      if (depth === 0) break;
      lines.push(`${'  '.repeat(depth)}end`);
      continue;
    }
    if (op === 0x05) {
      lines.push(`${'  '.repeat(Math.max(1, depth - 1))}else`);
      continue;
    }
    const ind = '  '.repeat(depth);
    if (op === 0x02 || op === 0x03 || op === 0x04) {
      const name = op === 0x02 ? 'block' : op === 0x03 ? 'loop' : 'if';
      const bt = r.b[r.pos];
      let btStr = '';
      if (bt === 0x40) {
        r.pos += 1;
      } else if (VAL_TYPES[bt]) {
        r.pos += 1;
        btStr = ` (result ${VAL_TYPES[bt]})`;
      } else {
        const idx = r.s32();
        btStr = idx >= 0 && types[idx] ? ` ${fmtSig(types[idx])}` : ` (type ${idx})`;
      }
      lines.push(`${ind}${name}${btStr}`);
      depth += 1;
    } else if (op === 0x0c || op === 0x0d) {
      lines.push(`${ind}${op === 0x0c ? 'br' : 'br_if'} ${r.u32()}`);
    } else if (op === 0x0e) {
      const n = r.u32();
      const targets = [];
      for (let i = 0; i < n; i += 1) targets.push(r.u32());
      const def = r.u32();
      lines.push(`${ind}br_table ${targets.join(' ')} ${def}`);
    } else if (op === 0x10) {
      const idx = r.u32();
      const fn = funcNames.get(idx);
      lines.push(`${ind}call ${fn ? `$${fn}` : idx}`);
    } else if (op === 0x11) {
      const ty = r.u32();
      const tbl = r.u32();
      lines.push(`${ind}call_indirect (type ${ty})${tbl ? ` (table ${tbl})` : ''}`);
    } else if (op === 0x1c) {
      const n = r.u32();
      const ts = [];
      for (let i = 0; i < n; i += 1) ts.push(fmtType(r.u8()));
      lines.push(`${ind}select (result ${ts.join(' ')})`);
    } else if (op >= 0x20 && op <= 0x24) {
      const names = ['local.get', 'local.set', 'local.tee', 'global.get', 'global.set'];
      lines.push(`${ind}${names[op - 0x20]} ${r.u32()}`);
    } else if (MEM_OPS[op]) {
      const align = r.u32();
      const hasMemIdx = (align & 0x40) !== 0;
      const memIdx = hasMemIdx ? r.u32() : 0;
      const offset = r.u64();
      const parts = [MEM_OPS[op]];
      if (memIdx) parts.push(`${memIdx}`);
      if (offset !== 0n) parts.push(`offset=${offset}`);
      const a = align & 0x3f;
      if (a) parts.push(`align=${1 << a}`);
      lines.push(`${ind}${parts.join(' ')}`);
    } else if (op === 0x3f || op === 0x40) {
      const idx = r.u32();
      lines.push(`${ind}${op === 0x3f ? 'memory.size' : 'memory.grow'}${idx ? ` ${idx}` : ''}`);
    } else if (op === 0x41) {
      lines.push(`${ind}i32.const ${r.s32()}`);
    } else if (op === 0x42) {
      lines.push(`${ind}i64.const ${r.s64()}`);
    } else if (op === 0x43) {
      lines.push(`${ind}f32.const ${r.f32()}`);
    } else if (op === 0x44) {
      lines.push(`${ind}f64.const ${r.f64()}`);
    } else if (op === 0xfc) {
      const sub = r.u32();
      if (sub === 10) {
        const d = r.u32(), s = r.u32();
        lines.push(`${ind}memory.copy${d || s ? ` ${d} ${s}` : ''}`);
      } else if (sub === 11) {
        const d = r.u32();
        lines.push(`${ind}memory.fill${d ? ` ${d}` : ''}`);
      } else {
        lines.push(`${ind}${FC_OPS[sub] || `0xfc.${sub}`}`);
      }
    } else if (SIMPLE_OPS[op]) {
      lines.push(`${ind}${SIMPLE_OPS[op]}`);
    } else {
      lines.push(`${ind};; opcode 0x${op.toString(16).padStart(2, '0')}`);
      break;
    }
  }
  return lines;
}

export function disassembleWasm(bytes) {
  if (!bytes || bytes.length < 8 || bytes[0] !== 0x00 || bytes[1] !== 0x61 || bytes[2] !== 0x73 || bytes[3] !== 0x6d) {
    return { functions: [] };
  }
  const r = new Reader(bytes, 8, bytes.length);
  const types = [];
  const funcTypes = [];
  const funcNames = new Map();
  let importedFuncs = 0;
  let codeBodies = [];

  while (!r.eof()) {
    const id = r.u8();
    const size = r.u32();
    const secEnd = Math.min(r.end, r.pos + size);
    const sr = new Reader(bytes, r.pos, secEnd);
    r.pos = secEnd;

    if (id === 1) {
      const n = sr.u32();
      for (let i = 0; i < n; i += 1) {
        sr.u8(); // 0x60
        const pn = sr.u32();
        const params = [];
        for (let j = 0; j < pn; j += 1) params.push(fmtType(sr.u8()));
        const rn = sr.u32();
        const results = [];
        for (let j = 0; j < rn; j += 1) results.push(fmtType(sr.u8()));
        types.push({ params, results });
      }
    } else if (id === 2) {
      const n = sr.u32();
      for (let i = 0; i < n; i += 1) {
        const mod = sr.str();
        const field = sr.str();
        const kind = sr.u8();
        if (kind === 0) {
          sr.u32();
          funcNames.set(importedFuncs, `${mod}.${field}`);
          importedFuncs += 1;
        } else if (kind === 1) { sr.u8(); sr.skipLimits(); }
        else if (kind === 2) { sr.skipLimits(); }
        else if (kind === 3) { sr.u8(); sr.u8(); }
      }
    } else if (id === 3) {
      const n = sr.u32();
      for (let i = 0; i < n; i += 1) funcTypes.push(sr.u32());
    } else if (id === 7) {
      const n = sr.u32();
      for (let i = 0; i < n; i += 1) {
        const name = sr.str();
        const kind = sr.u8();
        const idx = sr.u32();
        if (kind === 0 && !funcNames.has(idx)) funcNames.set(idx, name);
      }
    } else if (id === 10) {
      const n = sr.u32();
      for (let i = 0; i < n; i += 1) {
        const bodyLen = sr.u32();
        codeBodies.push({ start: sr.pos, end: Math.min(sr.end, sr.pos + bodyLen) });
        sr.pos += bodyLen;
      }
    } else if (id === 0) {
      const secName = sr.str();
      if (secName === 'name') {
        while (!sr.eof()) {
          const subId = sr.u8();
          const subLen = sr.u32();
          const subEnd = Math.min(sr.end, sr.pos + subLen);
          if (subId === 1) {
            const nr = new Reader(bytes, sr.pos, subEnd);
            const cnt = nr.u32();
            for (let i = 0; i < cnt; i += 1) {
              const idx = nr.u32();
              const nm = nr.str();
              if (nm) funcNames.set(idx, nm);
            }
          }
          sr.pos = subEnd;
        }
      }
    }
  }

  const functions = [];
  for (let i = 0; i < codeBodies.length; i += 1) {
    const idx = importedFuncs + i;
    const name = funcNames.get(idx) || `func_${idx}`;
    const sig = types[funcTypes[i]];
    const sigText = fmtSig(sig);
    const bodyLines = decodeBody(new Reader(bytes, codeBodies[i].start, codeBodies[i].end), funcNames, types);
    const header = `(func $${name}${sigText ? ' ' + sigText : ''}`;
    functions.push({
      index: idx,
      name,
      signature: sigText,
      wat: `${header}\n${bodyLines.join('\n')}\n)`,
    });
  }
  return { functions };
}

export function matchWasmDisasm(disasm, traceName) {
  if (!disasm?.functions?.length) return null;
  const clean = traceName.replace(/^\(anonymous\)::/, '');
  const exact = disasm.functions.find((f) =>
    f.name === traceName ||
    f.name === clean ||
    (traceName === 'main' && f.name === '__original_main')
  );
  if (exact) return exact;
  // Match Itanium-mangled symbol containing the unqualified function identifier.
  const base = clean.split('::').pop().replace(/<.*$/, '');
  if (!base) return null;
  const needle = `${base.length}${base}`;
  return disasm.functions.find((f) => f.name.includes(needle)) || null;
}
