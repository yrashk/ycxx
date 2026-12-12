// ycxx.org/try (#3671): Godbolt-style compiler explorer helpers, --trace-engine=json parser,
// IR/ASM/WAT/diagnostic highlighters, and bottom-split VM terminal for the ~/samples browser.

import { disassembleWasm, matchWasmDisasm } from './wasm-disasm.js';

export const HOST_TARGET = 'aarch64-unknown-linux-gnu';

export const TARGETS = [
  { id: 'aarch64-unknown-linux-gnu', label: 'aarch64-unknown-linux-gnu (VM native)', kind: 'native' },
  { id: 'aarch64-linux-ycxx', label: 'aarch64-linux-ycxx (static ELF, VM native)', kind: 'native' },
  { id: 'x86_64-pc-linux-gnu', label: 'x86_64-pc-linux-gnu (cross ELF, box64)', kind: 'cross' },
  { id: 'x86_64-linux-ycxx', label: 'x86_64-linux-ycxx (cross static ELF, box64)', kind: 'cross' },
  { id: 'arm64-apple-darwin', label: 'arm64-apple-darwin (cross Mach-O)', kind: 'cross' },
  { id: 'wasm32-unknown-unknown', label: 'wasm32-unknown-unknown (browser)', kind: 'wasm' },
  { id: 'wasm64-unknown-unknown', label: 'wasm64-unknown-unknown (browser)', kind: 'wasm' },
  { id: 'wasm32-wasip1', label: 'wasm32-wasip1', kind: 'wasm' },
  { id: 'wasm64-wasip1', label: 'wasm64-wasip1', kind: 'wasm' },
];

export const HOSTED_CROSS_TARGETS = [
  HOST_TARGET,
  'x86_64-pc-linux-gnu',
  'arm64-apple-darwin',
];

const dec = new TextDecoder();
const enc = new TextEncoder();

export function escapeHtml(s) {
  return String(s)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

export function shellQuote(s) {
  return /^[A-Za-z0-9_./:-]+$/.test(s) ? s : `'${String(s).replace(/'/g, "'\\''")}'`;
}

export function formatNs(ns) {
  if (!ns || ns < 1000) return `${ns || 0} ns`;
  if (ns < 1e6) return `${(ns / 1e3).toFixed(1)} µs`;
  if (ns < 1e9) return `${(ns / 1e6).toFixed(1)} ms`;
  return `${(ns / 1e9).toFixed(2)} s`;
}

export function formatBytes(n) {
  if (!n) return '0 B';
  if (n < 1024) return `${n} B`;
  if (n < 1048576) return `${(n / 1024).toFixed(1)} KiB`;
  return `${(n / 1048576).toFixed(1)} MiB`;
}

function shortKind(kind) {
  const parts = String(kind || '').split('::');
  return parts[parts.length - 1];
}

function cleanCodegenValue(text) {
  const lines = [];
  for (const raw of String(text || '').split('\n')) {
    if (raw.startsWith('tuning_fingerprint=') || raw.startsWith('tuning_graph=')) continue;
    if (raw.startsWith('code_hex=')) {
      const hex = raw.slice('code_hex='.length).trim();
      for (let off = 0; off < hex.length; off += 32) {
        const chunk = hex.slice(off, off + 32).match(/.{1,2}/g) || [];
        const addr = (off / 2).toString(16).padStart(4, '0');
        lines.push(`  ${addr}:  ${chunk.join(' ')}`);
      }
      continue;
    }
    lines.push(raw);
  }
  return lines.join('\n').trimEnd();
}

const STAGE_MAP = {
  FunctionIr: 'l1',
  Lower: 'l2',
  Codegen: 'code',
};

const TRACE_RELEVANT_RE = /"(?:FunctionIr|Lower|Codegen|summary|exit_status|restart|CheckPolicies|CheckEffect|EffectBound|EffectCalls|PolicyDeclarations|PolicyRegistry|Invocation)"|"outcome":"(?:failed|cutoff)"/;
const STAGE_LINE_RE = /"(?:FunctionIr|Lower|Codegen)"/;

export function parseEngineTrace(text, sourceName = '') {
  const byFn = new Map();
  const queryLog = [];
  let summary = null;
  let result = null;
  let eventCount = 0;
  const baseName = sourceName ? sourceName.split('/').pop() : '';

  const src = String(text || '');
  let start = 0;
  while (start < src.length) {
    let end = src.indexOf('\n', start);
    if (end === -1) end = src.length;
    const line = src.slice(start, end).trim();
    start = end + 1;
    if (!line.startsWith('{')) continue;
    eventCount += 1;
    if (!TRACE_RELEVANT_RE.test(line)) continue;
    // Skip JSON.parse on giant IR/Codegen blobs belonging to system headers.
    if (baseName && STAGE_LINE_RE.test(line) && line.includes('"file":"') && !line.includes(baseName)) {
      continue;
    }

    let obj;
    try { obj = JSON.parse(line); } catch { continue; }
    if ('kind' in obj && 'outcome' in obj) {
      const kind = shortKind(obj.kind);
      const stage = STAGE_MAP[kind];
      const span = obj.span || {};
      const inSource = !baseName || !span.file || span.file.endsWith(baseName);

      if (stage && obj.value && inSource) {
        const lineNo = span.line || 0;
        const id = `${obj.key}@${lineNo}`;
        let fn = byFn.get(id);
        if (!fn) {
          fn = {
            id,
            name: obj.key,
            line: lineNo,
            endLine: span.end_line || lineNo,
            l1: null,
            l2: null,
            code: null,
            annotations: {},
            outcomes: {},
            durations: {},
            _cache: {},
          };
          byFn.set(id, fn);
        }
        if (span.end_line && span.end_line > fn.endLine) fn.endLine = span.end_line;
        fn[stage] = stage === 'code' ? cleanCodegenValue(obj.value) : String(obj.value).trimEnd();
        if (obj.value_annotations && Array.isArray(obj.value_annotations.spans) && obj.value_annotations.spans.length) {
          fn.annotations[stage] = obj.value_annotations;
        }
        fn.outcomes[stage] = obj.outcome;
        fn.durations[stage] = obj.duration_ns || 0;
      }

      if (obj.outcome !== 'input' && queryLog.length < 120) {
        if (obj.outcome === 'executed' || obj.outcome === 'cutoff' || obj.outcome === 'failed' ||
            (stage && inSource) || kind.includes('Policy') || kind.includes('Effect')) {
          queryLog.push({
            kind,
            key: String(obj.key || '').slice(0, 120),
            outcome: obj.outcome,
            line: inSource ? (span.line || 0) : 0,
            ns: obj.duration_ns || 0,
          });
        }
      }
    } else if ('summary' in obj) {
      summary = obj.summary;
    } else if ('exit_status' in obj) {
      result = obj;
    } else if ('restart' in obj) {
      byFn.clear();
      queryLog.length = 0;
      summary = null;
    }
  }

  const functions = [...byFn.values()].sort((a, b) => (a.line - b.line) || a.name.localeCompare(b.name));
  const nameCounts = new Map();
  for (const f of functions) nameCounts.set(f.name, (nameCounts.get(f.name) || 0) + 1);
  for (const f of functions) {
    f.label = (nameCounts.get(f.name) > 1 && f.line) ? `${f.name} (L${f.line})` : f.name;
  }

  return {
    functions,
    summary,
    exitStatus: result ? result.exit_status : null,
    diagnostics: result?.diagnostics || '',
    queryLog,
    eventCount,
  };
}

export function attachWasmDisasm(parsed, wasmBytes) {
  const disasm = disassembleWasm(wasmBytes);
  if (!disasm.functions.length) return;
  for (const fn of parsed.functions) {
    const m = matchWasmDisasm(disasm, fn.name);
    if (m) {
      fn.wat = m.wat;
      fn.wasmName = m.name;
    }
  }
  parsed.wasmFunctions = disasm.functions;
}

// ---- Syntax highlighters for IR, ASM, WAT, and Diagnostics --------------------------------------

export const MAX_PREVIEW_CHARS = 48 * 1024;
export const MAX_HIGHLIGHT_CHARS = 128 * 1024;

function shortFileName(path) {
  const s = String(path || '');
  const slash = s.lastIndexOf('/');
  return slash >= 0 ? s.slice(slash + 1) : s;
}

function formatAnnotationBadge(a, files) {
  switch (a.kind) {
    case 'source_span': {
      const f = files[a.file] ? `${shortFileName(files[a.file])}:` : '';
      const ln = a.src_line ?? a.line ?? 0;
      const col = a.src_column ?? a.column ?? 0;
      const endLn = a.src_end_line ?? a.end_line ?? ln;
      const endCol = a.src_end_column ?? a.end_column ?? col;
      const loc = ln ? (col ? `${ln}:${col}` : `${ln}`) : '';
      return { cls: 'sb-ann-src', text: `${f}${loc}`, tip: `source ${files[a.file] || ''}:${ln}:${col}–${endLn}:${endCol}` };
    }
    case 'origin': {
      const fn = a.function ? `${a.function}#` : '';
      return { cls: 'sb-ann-orig', text: `${a.from_stage}:${fn}${a.node}`, tip: `origin ${a.from_stage} ${a.function || 'current'} node #${a.node}` };
    }
    case 'node_ref': {
      const id = a.stage === 'asm' ? `@0x${Number(a.pc_begin || 0).toString(16)}` : `${a.stage}#${a.id}`;
      return { cls: 'sb-ann-ref', text: id, tip: `${a.stage} ${a.node_kind} #${a.id}` };
    }
    case 'tuning': {
      const lbl = a.rule || a.decision || 'tuning';
      const delta = a.saved_bytes ? ` (${a.saved_bytes > 0 ? '-' : '+'}${Math.abs(a.saved_bytes)}B)` : '';
      return { cls: 'sb-ann-tune', text: `${lbl}:${a.outcome || ''}${delta}`, tip: `tuning ${a.decision || ''} rule=${a.rule || '-'} outcome=${a.outcome || ''} saved=${a.saved_bytes || 0}B` };
    }
    case 'codegen': {
      const lbl = a.detail ? `${a.fact}:${a.detail}` : a.fact;
      return { cls: 'sb-ann-cg', text: lbl, tip: `codegen ${a.fact} ${a.detail || ''}`.trim() };
    }
    case 'metric': {
      const unit = a.unit === 'bytes' ? 'B' : a.unit === 'cycles' ? 'cy' : a.unit === 'ns' ? 'ns' : '';
      return { cls: 'sb-ann-met', text: `${a.name}=${a.value}${unit}`, tip: `metric ${a.name}: ${a.value} ${a.unit || ''}`.trim() };
    }
    case 'note': {
      const cat = a.category ? `${a.category}: ` : '';
      return { cls: `sb-ann-note sb-ann-sev-${a.severity || 'info'}`, text: `${cat}${a.message || ''}`, tip: `${a.severity || 'info'} ${cat}${a.message || ''}` };
    }
    default:
      return null;
  }
}

export function renderStageCode(raw, highlighter, { full = false, annotations = null } = {}) {
  if (!raw) return { html: '<span class="t-c">; not emitted</span>', truncated: false, totalChars: 0 };
  const totalChars = raw.length;
  let shown = raw;
  let truncated = false;
  if (!full && totalChars > MAX_PREVIEW_CHARS) {
    let cut = raw.lastIndexOf('\n', MAX_PREVIEW_CHARS);
    if (cut < MAX_PREVIEW_CHARS / 2) cut = MAX_PREVIEW_CHARS;
    shown = raw.slice(0, cut);
    truncated = true;
  }
  const hasAnns = annotations && Array.isArray(annotations.spans) && annotations.spans.length > 0 && shown.length <= MAX_HIGHLIGHT_CHARS;
  if (!hasAnns) {
    const html = shown.length > MAX_HIGHLIGHT_CHARS ? escapeHtml(shown) : highlighter(shown);
    return { html, truncated, shownChars: shown.length, totalChars };
  }

  const files = Array.isArray(annotations.files) ? annotations.files : [];
  const byLine = new Map();
  for (const a of annotations.spans) {
    const ln = Number(a.line || 0);
    if (ln <= 0) continue;
    let list = byLine.get(ln);
    if (!list) {
      list = [];
      byLine.set(ln, list);
    }
    list.push(a);
  }

  const lines = shown.split('\n');
  const out = [];
  for (let i = 0; i < lines.length; i += 1) {
    const lineNo = i + 1;
    const codeHtml = highlighter(lines[i]);
    const list = byLine.get(lineNo);
    if (!list || !list.length) {
      out.push(codeHtml);
      continue;
    }
    let srcLine = 0;
    let srcEnd = 0;
    const badges = [];
    const seen = new Set();
    for (const a of list) {
      if (a.kind === 'source_span' && !srcLine && (a.src_line || a.line)) {
        srcLine = a.src_line || a.line;
        srcEnd = a.src_end_line || a.end_line || srcLine;
      }
      // Show compact badges; skip redundant node_ref when other annotations exist unless alone.
      if (a.kind === 'node_ref' && list.length > 1) continue;
      const b = formatAnnotationBadge(a, files);
      if (!b) continue;
      const key = `${b.cls}:${b.text}`;
      if (seen.has(key)) continue;
      seen.add(key);
      badges.push(`<span class="sb-ann ${b.cls}" title="${escapeHtml(b.tip)}">${escapeHtml(b.text)}</span>`);
    }
    const attrs = srcLine
      ? ` class="sb-ann-line" data-src-line="${srcLine}" data-src-end="${srcEnd}"`
      : ' class="sb-ann-line"';
    const badgeHtml = badges.length ? `<span class="sb-ann-group">${badges.join('')}</span>` : '';
    out.push(`<span${attrs}><span class="sb-ann-code">${codeHtml}</span>${badgeHtml}</span>`);
  }
  return { html: out.join('\n'), truncated, shownChars: shown.length, totalChars };
}

const IR_TOKEN = /(?<c>;[^\n]*)|(?<lbl>\^\d+)|(?<val>%\d+)|(?<sym>\[[@#][^\]]+\])|(?<ty>!state\b|\b(?:i1|i8|i16|i32|i64|f32|f64|ptr|void|T\d+)\b)|(?<kw>\b(?:func|alloca|alloc|load|store|call|ret|br|cond_br|switch|phi|const|add|sub|mul|sdiv|udiv|srem|urem|and|or|xor|shl|ashr|lshr|icmp|fcmp|trunc|zext|sext|bitcast|ptr_member|gep|select|unreachable|not_constexpr|nsw|nuw|obj\.begin|obj\.end|automatic|indeterminate)\b)|(?<n>\b-?\d+\b)/g;

export function highlightIr(text) {
  const s = String(text || '');
  const out = [];
  let pos = 0;
  for (const m of s.matchAll(IR_TOKEN)) {
    if (m.index > pos) out.push(escapeHtml(s.slice(pos, m.index)));
    const g = m.groups;
    let cls = null;
    if (g.c) cls = 't-c';
    else if (g.lbl || g.kw) cls = 't-k';
    else if (g.val) cls = 't-v';
    else if (g.ty || g.sym) cls = 't-s';
    else if (g.n) cls = 't-n';
    out.push(cls ? `<span class="${cls}">${escapeHtml(m[0])}</span>` : escapeHtml(m[0]));
    pos = m.index + m[0].length;
  }
  if (pos < s.length) out.push(escapeHtml(s.slice(pos)));
  return out.join('');
}

const ASM_TOKEN = /(?<c>;[^\n]*|\/\/[^\n]*)|(?<addr>^\s*[0-9a-f]+:)|(?<imm>#-?(?:0x[0-9a-f]+|\d+))|(?<reg>\b(?:x(?:[0-9]|[12][0-9]|30|zr)|w(?:[0-9]|[12][0-9]|30|zr)|[sdqhv](?:[0-9]|[12][0-9]|3[01])|sp|lr|fp|pc|r(?:ax|bx|cx|dx|si|di|bp|sp|[89]|1[0-5])|e(?:ax|bx|cx|dx|si|di|bp|sp)|xmm\d+)\b)|(?<op>\b(?:stp|ldp|str[bh]?|ldr[bh]?|stur|ldur|add[s]?|sub[s]?|mul|sdiv|udiv|madd|msub|mov[zk]?|orr|and|eor|lsl|lsr|asr|cmp|cmn|tst|cset|csel|adrp?|bl[r]?|br|ret|cbn?z|tbn?z|b(?:\.[a-z]{2})?|fadd|fsub|fmul|fdiv|fcmp|fmov|scvtf|fcvtzs|push|pop|lea|call|jmp|j[a-z]{1,2}|nop)\b)|(?<sym><[^>]+>)/gm;

export function highlightAsm(text) {
  const s = String(text || '');
  const out = [];
  let pos = 0;
  for (const m of s.matchAll(ASM_TOKEN)) {
    if (m.index > pos) out.push(escapeHtml(s.slice(pos, m.index)));
    const g = m.groups;
    let cls = null;
    if (g.c || g.addr) cls = 't-c';
    else if (g.op) cls = 't-k';
    else if (g.reg) cls = 't-v';
    else if (g.imm) cls = 't-n';
    else if (g.sym) cls = 't-s';
    out.push(cls ? `<span class="${cls}">${escapeHtml(m[0])}</span>` : escapeHtml(m[0]));
    pos = m.index + m[0].length;
  }
  if (pos < s.length) out.push(escapeHtml(s.slice(pos)));
  return out.join('');
}

const WAT_TOKEN = /(?<c>;;[^\n]*)|(?<sym>\$[A-Za-z0-9_.$:<>\-]+)|(?<ty>\b(?:i32|i64|f32|f64|v128|funcref|externref)(?![.\w]))|(?<op>\b(?:func|param|result|local|block|loop|if|else|end|br|br_if|br_table|return|call|call_indirect|drop|select|nop|unreachable|local\.[a-z]+|global\.[a-z]+|memory\.[a-z]+|(?:i32|i64|f32|f64)\.[a-z0-9_]+)\b)|(?<n>\b-?(?:0x[0-9a-f]+|\d+(?:\.\d+)?)\b)/g;

export function highlightWat(text) {
  const s = String(text || '');
  const out = [];
  let pos = 0;
  for (const m of s.matchAll(WAT_TOKEN)) {
    if (m.index > pos) out.push(escapeHtml(s.slice(pos, m.index)));
    const g = m.groups;
    let cls = null;
    if (g.c) cls = 't-c';
    else if (g.op) cls = 't-k';
    else if (g.sym) cls = 't-v';
    else if (g.ty) cls = 't-s';
    else if (g.n) cls = 't-n';
    out.push(cls ? `<span class="${cls}">${escapeHtml(m[0])}</span>` : escapeHtml(m[0]));
    pos = m.index + m[0].length;
  }
  if (pos < s.length) out.push(escapeHtml(s.slice(pos)));
  return out.join('');
}

export function highlightDiagnostics(text) {
  return String(text || '').split('\n').map((line) => {
    const esc = escapeHtml(line);
    if (/:\s*error:/.test(line) || /^error:/.test(line) || /^ycxx:\s*error:/.test(line)) {
      return esc.replace(/(error:)/, '<span class="sb-d-err">$1</span>');
    }
    if (/:\s*warning:/.test(line) || /^warning:/.test(line)) {
      return esc.replace(/(warning:)/, '<span class="sb-d-warn">$1</span>');
    }
    if (/:\s*note:/.test(line) || /^note:/.test(line)) {
      return esc.replace(/(note:)/, '<span class="sb-d-note">$1</span>');
    }
    if (/^\s*help:/.test(line)) {
      return esc.replace(/(help:)/, '<span class="sb-d-help">$1</span>');
    }
    if (/^\s*\|\s*\^+~*/.test(line)) {
      return esc.replace(/(\^+~*)/, '<span class="sb-d-err">$1</span>');
    }
    return esc;
  }).join('\n');
}

// ---- Command planning from sample metadata ------------------------------------------------------

export function allowedTargetsFor(meta) {
  const allIds = TARGETS.map((t) => t.id);
  const spec = meta?.targets;
  if (!spec || spec === 'all') return allIds;
  if (spec === 'host') return [...HOSTED_CROSS_TARGETS];
  if (Array.isArray(spec)) return spec.filter((t) => allIds.includes(t));
  return [...HOSTED_CROSS_TARGETS];
}

export function defaultTargetFor(meta) {
  const allowed = allowedTargetsFor(meta);
  if (meta?.default_target && allowed.includes(meta.default_target)) return meta.default_target;
  return allowed[0] || HOST_TARGET;
}

export function buildCompilerInvocation({ entry, action, target, srcPath, outPath }) {
  const meta = entry.try || {};
  const isWasm = target.startsWith('wasm');
  const isHost = target === HOST_TARGET;
  const isLinuxYcxx = target.endsWith('-linux-ycxx');
  const extraFlags = [...(meta.flags || [])];

  if (action === 'policy') {
    const policyFlags = meta.policy_flags?.length ? meta.policy_flags : ['-I/opt/ycxx/include'];
    const args = ['cxx', '-fcheck-policies', '-fsyntax-only', ...policyFlags, '--trace-engine=json', srcPath];
    return { args, mode: 'policy', link: false };
  }

  if (action === 'syntax') {
    const args = ['cxx', `--target=${target}`, '-fsyntax-only', ...extraFlags.filter((f) => !f.startsWith('-Wl,')), '--trace-engine=json', srcPath];
    return { args, mode: 'syntax', link: false };
  }

  // Compile or Compile & Run
  if (isWasm) {
    const hasNoStdlib = extraFlags.includes('-nostdlib');
    const isFreestanding = target.endsWith('-unknown-unknown');
    const link = action === 'run' || isFreestanding;
    const args = ['cxx', `--target=${target}`];
    if (link) {
      if (isFreestanding && !hasNoStdlib) args.push('-nostdlib');
      args.push(...extraFlags);
      if (isFreestanding && !extraFlags.some((f) => f.startsWith('-Wl,--no-entry'))) args.push('-Wl,--no-entry');
      if (isFreestanding && !extraFlags.some((f) => f.startsWith('-Wl,--export'))) args.push('-Wl,--export-dynamic');
      args.push('--trace-engine=json', srcPath, '-o', outPath);
    } else {
      args.push(...extraFlags.filter((f) => !f.startsWith('-Wl,')), '-c', '--trace-engine=json', srcPath, '-o', outPath);
    }
    return { args, mode: action, link, isWasm: true };
  }

  const isLinuxX86 = target === 'x86_64-pc-linux-gnu';
  if ((isHost || isLinuxYcxx || isLinuxX86) && !meta.compile_only) {
    const args = ['cxx', `--target=${target}`, ...extraFlags, '--trace-engine=json', srcPath, '-o', outPath];
    return { args, mode: action, link: true, isWasm: false };
  }

  // Cross target (e.g. arm64-apple-darwin) or library translation unit: -c
  const args = ['cxx', `--target=${target}`, ...extraFlags.filter((f) => !f.startsWith('-Wl,')), '-c', '--trace-engine=json', srcPath, '-o', outPath];
  return { args, mode: action, link: false, isWasm: false };
}

export async function saveSampleToVm(getVm, relPath, text) {
  const vm = await getVm();
  const absPath = `/home/user/samples/${relPath}`;
  const res = await vm.exec('/bin/sh', ['-c', 'mkdir -p "$(dirname "$1")" && cat > "$1"', '--', absPath], {
    input: enc.encode(text),
  });
  if (res.exitCode !== 0) {
    throw new Error((res.stderr || `cannot write ${absPath}`).trim());
  }
  return absPath;
}

export async function runCompilerInVm({ getVm, entry, action, target }) {
  const vm = await getVm();
  const relPath = entry.path;
  const stem = relPath.split('/').pop().replace(/\.[^.]+$/, '');
  const isWasm = target.startsWith('wasm');
  const isLinuxYcxx = target.endsWith('-linux-ycxx');
  const srcPath = `/home/user/samples/${relPath}`;

  const outDir = isWasm ? '/mnt/browser' : '/tmp/ycxx-explorer/out';
  if (!isWasm) await vm.exec('/bin/mkdir', ['-p', outDir]);
  const isCrossLinkedElf = isLinuxYcxx || target === 'x86_64-pc-linux-gnu';
  const linkedElf = (target === HOST_TARGET || isCrossLinkedElf) && !(entry.try || {}).compile_only;
  const ext = isWasm ? '.wasm' : (linkedElf ? (isCrossLinkedElf ? `.${target}.elf` : '') : `.${target}.o`);
  const outPath = `${outDir}/${stem}${ext}`;

  const inv = buildCompilerInvocation({ entry, action, target, srcPath, outPath });
  const t0 = performance.now();
  const res = await vm.exec('/usr/local/bin/ycxx', inv.args, { cwd: '/home/user/samples' });
  const wallMs = performance.now() - t0;

  const stderrText = typeof res.stderr === 'string' ? res.stderr : dec.decode(res.stderr || new Uint8Array(0));
  const stdoutText = typeof res.stdout === 'string' ? res.stdout : dec.decode(res.stdout || new Uint8Array(0));
  const parsed = parseEngineTrace(stderrText, relPath);
  const exitCode = parsed.exitStatus ?? res.exitCode;

  // Fallback diagnostics if ycxx exited before emitting JSON trace.
  if (!parsed.diagnostics && exitCode !== 0) {
    const plain = stderrText.split('\n').filter((l) => !l.trim().startsWith('{')).join('\n').trim();
    if (plain) parsed.diagnostics = plain;
  }

  let wasmBytes = null;
  let artifactBytes = null;
  let artifactName = outPath.split('/').pop();
  if (exitCode === 0 && action !== 'syntax' && action !== 'policy') {
    const cat = await vm.exec('/bin/cat', [outPath], { encoding: 'buffer' });
    if (cat.exitCode === 0 && cat.stdout?.byteLength > 0) {
      artifactBytes = cat.stdout;
      if (isWasm && cat.stdout.byteLength >= 8) {
        wasmBytes = cat.stdout;
        attachWasmDisasm(parsed, wasmBytes);
      }
    }
  }

  return {
    cmdDisplay: `ycxx ${inv.args.map(shellQuote).join(' ')}`,
    exitCode,
    wallMs,
    stdout: stdoutText,
    outPath,
    srcPath,
    wasmBytes,
    artifactBytes,
    artifactName,
    parsed,
    link: inv.link,
  };
}

// ---- Embedded bottom-split terminal (shares VM, isolated from top desktop terminals) ------------

export class SplitTerminal {
  constructor(container, { getVm, engine }) {
    this.container = container;
    this.getVm = getVm;
    this.engine = engine;
    this.body = container?.querySelector('.sb-term-body') || null;
    this.statusEl = container?.querySelector('.sb-term-status') || null;
    this.term = null;
    this.fit = null;
    this.pty = null;
    this.readyPromise = null;
    this.resizeObs = null;
    this.openState = false;
    this._fitRaf = 0;
    this._lastW = 0;
    this._lastH = 0;
  }

  isOpen() { return this.openState; }

  show() {
    if (!this.container) return;
    this.openState = true;
    this.container.hidden = false;
    this.ensureStarted();
    this._scheduleFit(true);
  }

  hide() {
    if (!this.container) return;
    this.openState = false;
    this.container.hidden = true;
  }

  toggle() {
    if (this.openState) this.hide();
    else this.show();
  }

  clear() {
    if (this.term?.clear) this.term.clear();
    if (this.pty) this.pty.write('\x0c');
  }

  _scheduleFit(force = false) {
    if (!this.fit || !this.openState || !this.body) return;
    if (this._fitRaf) return;
    this._fitRaf = requestAnimationFrame(() => {
      this._fitRaf = 0;
      if (!this.openState || !this.body) return;
      const w = this.body.clientWidth;
      const h = this.body.clientHeight;
      if (!w || !h) return;
      if (!force && w === this._lastW && h === this._lastH) return;
      this._lastW = w;
      this._lastH = h;
      try {
        this.fit.fit();
        if (this.pty && this.term) this.pty.resize?.(this.term.cols, this.term.rows);
      } catch { /* container hidden or initializing */ }
    });
  }

  ensureStarted() {
    if (this.readyPromise) return this.readyPromise;
    if (!this.body || !this.engine) return Promise.resolve(false);
    this.readyPromise = (async () => {
      if (this.statusEl) this.statusEl.textContent = 'starting shell…';
      const dark = document.documentElement.dataset.theme === 'dark' ||
        (document.documentElement.dataset.theme !== 'light' && matchMedia('(prefers-color-scheme: dark)').matches);
      const theme = dark
        ? { background: '#0d1116', foreground: '#dce3ea', cursor: '#ffa23a', selectionBackground: '#264f78' }
        : { background: '#ffffff', foreground: '#14171c', cursor: '#b85800', selectionBackground: '#d7e3f5' };

      const term = new this.engine.Terminal({
        fontFamily: '"Martian Mono", ui-monospace, "SF Mono", Menlo, Consolas, monospace',
        fontSize: 12.5,
        cursorBlink: true,
        scrollback: 2000,
        theme,
      });
      const fit = new this.engine.FitAddon();
      term.loadAddon(fit);
      term.open(this.body);
      this.term = term;
      this.fit = fit;
      try { fit.fit(); } catch { /* ignore */ }

      const vm = await this.getVm();
      const env = { YCXX_PLAYGROUND: '1', MC_SKIN: 'modarin256-defbg' };
      const pty = await vm.spawn(undefined, undefined, {
        cols: Math.max(40, term.cols || 80),
        rows: Math.max(8, term.rows || 14),
        env,
      });
      this.pty = pty;
      if (this.statusEl) {
        this.statusEl.textContent = pty.pts != null ? `pts/${pty.pts} · same VM` : 'ready · same VM';
      }

      const reader = pty.output.getReader();
      const text = this.engine.wantsText ? new TextDecoder() : null;
      (async () => {
        try {
          for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            const chunk = text ? text.decode(value, { stream: true }) : value;
            await new Promise((resolve) => term.write(chunk, resolve));
          }
        } catch { /* pty closed */ }
      })();

      if (pty.ended) {
        pty.ended.then(() => {
          if (this.pty !== pty) return;
          this.readyPromise = null;
          this.pty = null;
          if (this.statusEl) this.statusEl.textContent = 'shell exited (click Terminal to restart)';
          term.write('\r\n\x1b[2m── shell exited ──\x1b[0m\r\n');
        }).catch(() => {});
      }

      this._send = (data) => { if (this.pty) this.pty.write(data); };
      term.onData((data) => { if (this.pty) this.pty.write(data); });
      term.onResize?.(({ cols, rows }) => { if (this.pty) this.pty.resize?.(cols, rows); });

      if (typeof ResizeObserver === 'function') {
        this.resizeObs = new ResizeObserver(() => this._scheduleFit());
        this.resizeObs.observe(this.body);
      }

      this._scheduleFit();
      // Give bash a brief moment to print its initial prompt before sending automated commands.
      await new Promise((r) => setTimeout(r, 250));
      return true;
    })().catch((err) => {
      this.readyPromise = null;
      if (this.statusEl) this.statusEl.textContent = `error: ${err.message}`;
      return false;
    });
    return this.readyPromise;
  }

  async runCommand(cmd) {
    this.show();
    const ok = await this.ensureStarted();
    if (!ok || !this._send) return false;
    this._send(`${cmd}\r`);
    return true;
  }
}

// ---- Interactive engine trace terminal (--trace-engine=interactive on right inspector tab) -----

export function buildInteractiveTraceInvocation({ entry, target, watch = true }) {
  const meta = entry?.try || {};
  const relPath = entry?.path || '';
  const ext = (entry?.ext || '').toLowerCase();
  const isProject = Boolean(
    meta.project_dir &&
    (meta.mode === 'project' || ext === 'toml' || ext === 'ycxx' || ext === 'md' || ext === 'h' || ext === 'hpp'),
  );

  if (isProject) {
    const projDir = meta.project_dir || relPath.split('/')[0];
    const targetExe = meta.project_targets?.[0] || 'app';
    const args = ['build', targetExe, ...(watch ? ['--watch'] : []), '--trace-engine=interactive'];
    const cwd = `/home/user/samples/${projDir}`;
    return {
      unsupported: false,
      cwd,
      label: `${projDir} (${targetExe})`,
      cmdDisplay: `ycxx ${args.map(shellQuote).join(' ')}`,
      shellCmd: `cd ${shellQuote(cwd)} && exec /usr/local/bin/ycxx ${args.map(shellQuote).join(' ')}`,
    };
  }

  const compilableExts = new Set(['cpp', 'cc', 'cxx', 'c', 'h', 'hpp', 'hh', 'ixx', 'cppm']);
  if (!compilableExts.has(ext)) {
    return {
      unsupported: true,
      reason: 'Select a C++ sample or project file to launch --trace-engine=interactive.',
    };
  }

  const stem = relPath.split('/').pop().replace(/\.[^.]+$/, '');
  const isWasm = target.startsWith('wasm');
  const srcPath = `/home/user/samples/${relPath}`;
  const outDir = isWasm ? '/mnt/browser' : '/tmp/ycxx-explorer/out';
  const outExt = isWasm ? '.wasm' : (target === HOST_TARGET ? '' : '.o');
  const outPath = `${outDir}/${stem}${outExt}`;
  const action = meta.mode === 'policy' ? 'policy' : 'compile';
  const inv = buildCompilerInvocation({ entry, action, target, srcPath, outPath });
  const args = inv.args.map((a) => (a === '--trace-engine=json' ? '--trace-engine=interactive' : a));
  if (watch && args[0] === 'cxx') args.splice(1, 0, '--watch');

  const prep = isWasm ? '' : `mkdir -p ${shellQuote(outDir)} && `;
  return {
    unsupported: false,
    cwd: '/home/user/samples',
    label: relPath.split('/').pop(),
    cmdDisplay: `ycxx ${args.map(shellQuote).join(' ')}`,
    shellCmd: `${prep}cd /home/user/samples && exec /usr/local/bin/ycxx ${args.map(shellQuote).join(' ')}`,
  };
}

export class InteractiveTraceTerminal {
  constructor(container, { getVm, engine, onActivity } = {}) {
    this.container = container;
    this.getVm = getVm;
    this.engine = engine;
    this.onActivity = onActivity || null;
    this.body = container?.querySelector('.sb-itrace-body') || null;
    this.metaEl = container?.querySelector('.sb-itrace-meta') || null;
    this.term = null;
    this.fit = null;
    this.pty = null;
    this.resizeObs = null;
    this.visible = false;
    this.fontSize = 11;
    this.sessionKey = null;
    this.sessionPath = null;
    this.statusLabel = 'idle';
    this._launchSeq = 0;
    this._activityTimer = 0;
    this._fitRaf = 0;
    this._lastW = 0;
    this._lastH = 0;
  }

  _updateMeta() {
    if (!this.metaEl) return;
    const cols = this.term?.cols || 0;
    const rows = this.term?.rows || 0;
    const dims = cols && rows ? ` · ${cols}×${rows}` : '';
    const hint = cols > 0 && cols < 100 ? ' (click Wide or A− for split pane)' : '';
    this.metaEl.textContent = `${this.statusLabel}${dims}${hint}`;
  }

  _ensureTerm() {
    if (this.term || !this.body || !this.engine) return Boolean(this.term);
    const dark = document.documentElement.dataset.theme === 'dark' ||
      (document.documentElement.dataset.theme !== 'light' && matchMedia('(prefers-color-scheme: dark)').matches);
    const theme = dark
      ? { background: '#0d1116', foreground: '#dce3ea', cursor: '#ffa23a', selectionBackground: '#264f78' }
      : { background: '#ffffff', foreground: '#14171c', cursor: '#b85800', selectionBackground: '#d7e3f5' };

    const term = new this.engine.Terminal({
      fontFamily: '"Martian Mono", ui-monospace, "SF Mono", Menlo, Consolas, monospace',
      fontSize: this.fontSize,
      lineHeight: 1.15,
      cursorBlink: true,
      scrollback: 1000,
      theme,
    });
    const fit = new this.engine.FitAddon();
    term.loadAddon(fit);
    term.open(this.body);
    term.onData((data) => { if (this.pty) this.pty.write(data); });
    term.onBinary?.((d) => {
      if (this.pty) this.pty.write(Uint8Array.from(d, (c) => c.charCodeAt(0)));
    });
    term.onResize?.(({ cols, rows }) => {
      if (this.pty) this.pty.resize?.(cols, rows);
      this._updateMeta();
    });

    this.term = term;
    this.fit = fit;

    if (typeof ResizeObserver === 'function') {
      this.resizeObs = new ResizeObserver(() => this.scheduleFit());
      this.resizeObs.observe(this.body);
    }
    return true;
  }

  fitNow() {
    if (!this.fit || !this.visible || !this.body) return;
    const w = this.body.clientWidth;
    const h = this.body.clientHeight;
    if (!w || !h) return;
    this._lastW = w;
    this._lastH = h;
    try {
      this.fit.fit();
      if (this.pty && this.term) this.pty.resize?.(this.term.cols, this.term.rows);
    } catch { /* container hidden or initializing */ }
    this._updateMeta();
  }

  scheduleFit(force = false) {
    if (!this.fit || !this.visible || !this.body) return;
    if (this._fitRaf) return;
    this._fitRaf = requestAnimationFrame(() => {
      this._fitRaf = 0;
      if (!this.visible || !this.body) return;
      const w = this.body.clientWidth;
      const h = this.body.clientHeight;
      if (!w || !h) return;
      if (!force && w === this._lastW && h === this._lastH) return;
      this.fitNow();
    });
  }

  setVisible(on) {
    this.visible = Boolean(on);
    if (this.container) this.container.hidden = !this.visible;
    if (this.visible) {
      this._ensureTerm();
      this.scheduleFit(true);
    }
  }

  setFontSize(nextSize) {
    const clamped = Math.max(9, Math.min(15, nextSize));
    if (clamped === this.fontSize) return;
    this.fontSize = clamped;
    if (this.term) {
      this.term.options.fontSize = clamped;
      this.scheduleFit(true);
    }
  }

  isRunningFor(key) {
    return Boolean(this.pty && this.sessionKey === key);
  }

  stop(label = 'stopped · click Restart') {
    this._launchSeq += 1;
    if (this._activityTimer) {
      clearTimeout(this._activityTimer);
      this._activityTimer = 0;
    }
    const prev = this.pty;
    this.pty = null;
    this.sessionKey = null;
    this.sessionPath = null;
    this.statusLabel = label;
    if (prev) {
      try { prev.close?.().catch?.(() => {}); } catch { /* ignore */ }
    }
    this._updateMeta();
  }

  async launch({ entry, target, watch = true, force = false }) {
    if (!this.container || !this.engine) return false;
    this._ensureTerm();
    const key = `${entry?.path || ''}|${target || ''}|${watch ? 1 : 0}`;
    if (!force && this.isRunningFor(key)) {
      this.scheduleFit(true);
      return true;
    }

    const inv = buildInteractiveTraceInvocation({ entry, target, watch });
    this.stop('starting…');
    const seq = this._launchSeq;

    // Wait one animation frame so the widened right pane is laid out before measuring cols/rows.
    await new Promise((resolve) => requestAnimationFrame(resolve));
    if (seq !== this._launchSeq) return false;
    this.fitNow();

    this.term?.reset?.();
    if (inv.unsupported) {
      this.statusLabel = 'select a C++ sample';
      this.term?.write(`\x1b[2m${inv.reason}\x1b[0m\r\n`);
      this._updateMeta();
      return false;
    }

    this.statusLabel = `starting ${inv.label}…`;
    this._updateMeta();
    this.term?.write(`\x1b[2m$ ${inv.cmdDisplay}\x1b[0m\r\n`);

    try {
      const vm = await this.getVm();
      if (seq !== this._launchSeq) return false;
      this.fitNow();
      const cols = Math.max(80, this.term?.cols || 110);
      const rows = Math.max(20, this.term?.rows || 36);
      const env = {
        YCXX_PLAYGROUND: '1',
        TERM: 'xterm-256color',
        COLORTERM: 'truecolor',
      };
      const pty = await vm.spawn('/bin/sh', ['-c', inv.shellCmd], { cols, rows, env });
      if (seq !== this._launchSeq) {
        try { pty.close?.().catch?.(() => {}); } catch { /* ignore */ }
        return false;
      }

      this.pty = pty;
      this.sessionKey = key;
      this.sessionPath = entry?.path || null;
      this.statusLabel = watch ? `watching ${inv.label}` : `tracing ${inv.label}`;
      this._updateMeta();

      // Sync dimensions in case layout settled while VM was booting/spawning.
      if (this.term && (pty.cols !== this.term.cols || pty.rows !== this.term.rows)) {
        pty.resize?.(this.term.cols, this.term.rows);
      }

      const startedAt = performance.now();
      const reader = pty.output.getReader();
      const text = this.engine.wantsText ? new TextDecoder() : null;
      (async () => {
        try {
          for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            if (seq !== this._launchSeq) break;
            const chunk = text ? text.decode(value, { stream: true }) : value;
            await new Promise((resolve) => this.term.write(chunk, resolve));
            if (watch && this.onActivity && performance.now() - startedAt > 1200) {
              if (this._activityTimer) clearTimeout(this._activityTimer);
              const path = this.sessionPath;
              this._activityTimer = setTimeout(() => {
                this._activityTimer = 0;
                if (seq === this._launchSeq) this.onActivity?.(path);
              }, 450);
            }
          }
        } catch { /* pty closed */ }
      })();

      if (pty.ended) {
        pty.ended.then(() => {
          if (this.pty !== pty) return;
          this.pty = null;
          this.sessionKey = null;
          this.sessionPath = null;
          if (this._activityTimer) { clearTimeout(this._activityTimer); this._activityTimer = 0; }
          this.statusLabel = 'exited · click Restart';
          this._updateMeta();
          this.term?.write('\r\n\x1b[2m── interactive trace exited (click Restart to relaunch) ──\x1b[0m\r\n');
        }).catch(() => {});
      }
      return true;
    } catch (err) {
      if (seq !== this._launchSeq) return false;
      this.statusLabel = `error: ${err.message}`;
      this._updateMeta();
      this.term?.write(`\r\n\x1b[31mFailed to launch interactive trace: ${err.message}\x1b[0m\r\n`);
      return false;
    }
  }
}

