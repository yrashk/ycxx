// Native static WebAssembly linker implementation (wasm32 & wasm64, memory64 & table64,
// Tool Conventions linking v2, all 27 relocation types, COMDAT, GC, target_features, GNU ar).
module ycxx.link.wasm;

import std;
import ycxx.obj.wasm;
import ycxx.obj.archive;

namespace ycxx::link::wasm {
namespace {

namespace ow = ycxx::obj::wasm;

inline constexpr std::uint32_t none_idx = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::uint64_t wasm_page_size = 65536;
inline constexpr std::uint32_t first_table_slot = 1;

std::unexpected<std::string> obj_err(const obj::object& o, std::string_view msg) {
  return std::unexpected(std::format("{}: {}", o.name.empty() ? "WebAssembly input" : o.name, msg));
}

std::expected<std::uint64_t, std::string> align_up(std::uint64_t value, std::uint64_t alignment) {
  if (alignment <= 1) return value;
  const std::uint64_t mask = alignment - 1;
  if (value > std::numeric_limits<std::uint64_t>::max() - mask)
    return std::unexpected("WebAssembly linear memory address overflow during alignment");
  return (value + mask) & ~mask;
}

// Exact mathematical sum (base + addend - sub) checked to fit in [lo, hi] (with lo <= 0 <= hi <= INT64_MAX),
// avoiding signed overflow UB even on wasm64 addresses >= 2^63.
std::optional<std::int64_t> checked_reloc_sum(std::uint64_t base, std::int64_t addend, std::uint64_t sub,
                                              std::int64_t lo, std::int64_t hi) noexcept {
  bool neg = base < sub;
  std::uint64_t mag = neg ? (sub - base) : (base - sub);
  const bool a_neg = addend < 0;
  const std::uint64_t a_mag =
      a_neg ? (static_cast<std::uint64_t>(-(addend + 1)) + 1) : static_cast<std::uint64_t>(addend);
  if (neg == a_neg) {
    if (mag > std::numeric_limits<std::uint64_t>::max() - a_mag) return std::nullopt;
    mag += a_mag;
  } else if (mag >= a_mag) {
    mag -= a_mag;
  } else {
    mag = a_mag - mag;
    neg = a_neg;
  }
  if (!neg) {
    if (mag > static_cast<std::uint64_t>(hi)) return std::nullopt;
    return static_cast<std::int64_t>(mag);
  }
  if (mag == 0) return 0;
  if (lo >= 0) return std::nullopt;
  const std::uint64_t lo_mag = static_cast<std::uint64_t>(-(lo + 1)) + 1;
  if (mag > lo_mag) return std::nullopt;
  if (mag == lo_mag) return lo;
  return -static_cast<std::int64_t>(mag);
}

void write_le32(std::span<std::uint8_t> dst, std::uint32_t v) noexcept {
  dst[0] = static_cast<std::uint8_t>(v & 0xFFu);
  dst[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
  dst[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
  dst[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
}

void write_le64(std::span<std::uint8_t> dst, std::uint64_t v) noexcept {
  for (std::size_t i = 0; i < 8; ++i) dst[i] = static_cast<std::uint8_t>((v >> (i * 8)) & 0xFFu);
}

void write_uleb32_padded5(std::span<std::uint8_t> dst, std::uint32_t v) noexcept {
  for (std::size_t i = 0; i < 4; ++i) {
    dst[i] = static_cast<std::uint8_t>((v & 0x7Fu) | 0x80u);
    v >>= 7;
  }
  dst[4] = static_cast<std::uint8_t>(v & 0x0Fu);
}

void write_sleb32_padded5(std::span<std::uint8_t> dst, std::int32_t value) noexcept {
  std::int64_t v = value;
  for (std::size_t i = 0; i < 4; ++i) {
    dst[i] = static_cast<std::uint8_t>((v & 0x7F) | 0x80);
    v >>= 7;
  }
  dst[4] = static_cast<std::uint8_t>(v & 0x7F);
}

void write_uleb64_padded10(std::span<std::uint8_t> dst, std::uint64_t v) noexcept {
  for (std::size_t i = 0; i < 9; ++i) {
    dst[i] = static_cast<std::uint8_t>((v & 0x7Fu) | 0x80u);
    v >>= 7;
  }
  dst[9] = static_cast<std::uint8_t>(v & 0x01u);
}

void write_sleb64_padded10(std::span<std::uint8_t> dst, std::int64_t v) noexcept {
  for (std::size_t i = 0; i < 9; ++i) {
    dst[i] = static_cast<std::uint8_t>((v & 0x7F) | 0x80);
    v >>= 7;
  }
  dst[9] = static_cast<std::uint8_t>(v & 0x7F);
}

std::vector<std::uint8_t> make_const_addr_expr(bool is_64, std::uint64_t value) {
  std::vector<std::uint8_t> expr;
  if (is_64) {
    expr.push_back(0x42);  // i64.const
    ow::append_sleb64(expr, static_cast<std::int64_t>(value));
  } else {
    expr.push_back(0x41);  // i32.const
    ow::append_sleb32(expr, static_cast<std::int32_t>(static_cast<std::uint32_t>(value)));
  }
  expr.push_back(0x0B);  // end
  return expr;
}

bool is_table_index_reloc(ow::reloc_type t) noexcept {
  switch (t) {
    case ow::reloc_type::table_index_sleb:
    case ow::reloc_type::table_index_i32:
    case ow::reloc_type::table_index_rel_sleb:
    case ow::reloc_type::table_index_sleb64:
    case ow::reloc_type::table_index_i64:
    case ow::reloc_type::table_index_rel_sleb64: return true;
    default: return false;
  }
}

bool is_global_index_reloc(ow::reloc_type t) noexcept {
  return t == ow::reloc_type::global_index_leb || t == ow::reloc_type::global_index_i32;
}

struct import_counts {
  std::vector<std::uint32_t> funcs;
  std::vector<std::uint32_t> tables;
  std::vector<std::uint32_t> memories;
  std::vector<std::uint32_t> globals;
  std::vector<std::uint32_t> tags;
};

import_counts count_imports(const ow::module& m) {
  import_counts c;
  for (std::uint32_t i = 0; i < m.imports.size(); ++i) {
    switch (m.imports[i].kind) {
      case ow::external_kind::func: c.funcs.push_back(i); break;
      case ow::external_kind::table: c.tables.push_back(i); break;
      case ow::external_kind::memory: c.memories.push_back(i); break;
      case ow::external_kind::global: c.globals.push_back(i); break;
      case ow::external_kind::tag: c.tags.push_back(i); break;
    }
  }
  return c;
}

struct comdat_discard_mask {
  std::vector<bool> data;
  std::vector<bool> func;
  std::vector<bool> global;
  std::vector<bool> tag;
  std::vector<bool> table;
  std::vector<bool> custom;
};

std::expected<comdat_discard_mask, std::string> compute_comdat_discards(
    const obj::object& o, const ow::module& m, const import_counts& ic, const ow::section_layout& sl,
    std::set<std::string, std::less<>>& seen_comdats) {
  comdat_discard_mask mask;
  mask.data.assign(m.data.size(), false);
  mask.func.assign(m.functions.size(), false);
  mask.global.assign(m.globals.size(), false);
  mask.tag.assign(m.tags.size(), false);
  mask.table.assign(m.tables.size(), false);
  mask.custom.assign(m.custom_sections.size(), false);

  for (const auto& comdat : m.linking->comdats) {
    const bool keep = seen_comdats.insert(comdat.name).second;
    for (const auto& cs : comdat.symbols) {
      switch (cs.kind) {
        case ow::comdat_kind::data:
          if (cs.index >= m.data.size()) return obj_err(o, "COMDAT data segment index out of range");
          if (!keep) mask.data[cs.index] = true;
          break;
        case ow::comdat_kind::function:
          if (cs.index < ic.funcs.size() || cs.index - ic.funcs.size() >= m.functions.size())
            return obj_err(o, "COMDAT function index does not refer to a defined function");
          if (!keep) mask.func[cs.index - ic.funcs.size()] = true;
          break;
        case ow::comdat_kind::global:
          if (cs.index < ic.globals.size() || cs.index - ic.globals.size() >= m.globals.size())
            return obj_err(o, "COMDAT global index does not refer to a defined global");
          if (!keep) mask.global[cs.index - ic.globals.size()] = true;
          break;
        case ow::comdat_kind::event:
          if (cs.index < ic.tags.size() || cs.index - ic.tags.size() >= m.tags.size())
            return obj_err(o, "COMDAT event index does not refer to a defined tag");
          if (!keep) mask.tag[cs.index - ic.tags.size()] = true;
          break;
        case ow::comdat_kind::table:
          if (cs.index < ic.tables.size() || cs.index - ic.tables.size() >= m.tables.size())
            return obj_err(o, "COMDAT table index does not refer to a defined table");
          if (!keep) mask.table[cs.index - ic.tables.size()] = true;
          break;
        case ow::comdat_kind::section: {
          bool found = false;
          for (std::size_t ci = 0; ci < sl.custom_indices.size(); ++ci) {
            if (sl.custom_indices[ci] == cs.index) {
              if (!keep) mask.custom[ci] = true;
              found = true;
              break;
            }
          }
          if (!found) return obj_err(o, "COMDAT section index does not refer to a custom section");
          break;
        }
      }
    }
  }
  return mask;
}

bool symbol_in_discarded_comdat(const ow::symbol_info& sym, const import_counts& ic,
                                const ow::section_layout& sl, const comdat_discard_mask& mask) noexcept {
  if (sym.is_undefined() || sym.is_common() || sym.is_absolute()) return false;
  switch (sym.kind) {
    case ow::symbol_kind::data:
      return sym.segment < mask.data.size() && mask.data[sym.segment];
    case ow::symbol_kind::function:
      return sym.index >= ic.funcs.size() && (sym.index - ic.funcs.size()) < mask.func.size() &&
             mask.func[sym.index - ic.funcs.size()];
    case ow::symbol_kind::global:
      return sym.index >= ic.globals.size() && (sym.index - ic.globals.size()) < mask.global.size() &&
             mask.global[sym.index - ic.globals.size()];
    case ow::symbol_kind::event:
      return sym.index >= ic.tags.size() && (sym.index - ic.tags.size()) < mask.tag.size() &&
             mask.tag[sym.index - ic.tags.size()];
    case ow::symbol_kind::table:
      return sym.index >= ic.tables.size() && (sym.index - ic.tables.size()) < mask.table.size() &&
             mask.table[sym.index - ic.tables.size()];
    case ow::symbol_kind::section:
      for (std::size_t ci = 0; ci < sl.custom_indices.size(); ++ci)
        if (sl.custom_indices[ci] == sym.index) return mask.custom[ci];
      return false;
  }
  return false;
}

std::expected<void, std::string> validate_relocatable_object(const obj::object& o, bool expected_64) {
  if (!obj::is_wasm(o.arch)) return obj_err(o, "expected a WebAssembly object");
  const bool obj_64 = o.arch == obj::target::wasm64;
  if (obj_64 != expected_64) return obj_err(o, "cannot mix wasm32 and wasm64 objects");
  if (!o.wasm) return obj_err(o, "missing WebAssembly module payload");
  const ow::module& m = *o.wasm;
  if (!m.linking) return obj_err(o, "missing WebAssembly linking section (not a relocatable object)");
  if (m.linking->version != ow::linking_version)
    return obj_err(o, std::format("unsupported WebAssembly linking version {}", m.linking->version));
  if (m.functions.size() != m.code.size())
    return obj_err(o, "WebAssembly function section and code section counts disagree");
  if (m.is_wasm64() != expected_64)
    return obj_err(o, "WebAssembly object pointer width disagrees with module metadata");
  if (m.linking->target_arch && *m.linking->target_arch != (expected_64 ? "wasm64" : "wasm32"))
    return obj_err(o, "WebAssembly target_arch disagrees with link pointer width");
  if (!m.linking->segments.empty() && m.linking->segments.size() != m.data.size())
    return obj_err(o, "WASM_SEGMENT_INFO count disagrees with data section count");

  if (m.start_func.has_value())
    return obj_err(o, "relocatable WebAssembly object cannot contain a Start section");

  const import_counts ic = count_imports(m);
  if (ic.memories.size() + m.memories.size() > 1)
    return obj_err(o, "multiple WebAssembly memories are not supported");

  for (const auto& dseg : m.data) {
    if (dseg.mode == ow::data_mode::active_mem && dseg.memory_index != 0)
      return obj_err(o, "active data segment targeting non-zero memory index is not supported");
  }

  for (const auto& elem : m.elements) {
    // Active table-0 Element placeholders are emitted by some toolchains (e.g. wasi-libc) for
    // __indirect_function_table and are reconstructed from table relocations; reject all other Element forms.
    if (!(elem.flags == 0 || (elem.flags == 2 && elem.table_index == 0)))
      return obj_err(o, "unsupported Element segment in relocatable WebAssembly object");
  }

  const std::uint32_t max_align = expected_64 ? 63u : 31u;
  for (const auto& seg : m.linking->segments) {
    if (seg.alignment_log2 > max_align)
      return obj_err(o, "WebAssembly segment alignment exceeds address width");
  }

  const ow::section_layout sl = ow::compute_section_layout(m);
  for (const auto& sym : m.linking->symbols) {
    if (sym.is_common()) {
      if (sym.kind != ow::symbol_kind::data || sym.is_undefined())
        return obj_err(o, "COMMON binding is only valid on defined data symbols");
      if (sym.common_alignment_log2 > max_align)
        return obj_err(o, "WebAssembly COMMON symbol alignment exceeds address width");
    }
    if (sym.kind == ow::symbol_kind::section) {
      if (sym.index >= sl.total_sections) return obj_err(o, "SYMTAB_SECTION index out of range");
      continue;
    }
    if (sym.is_local()) {
      if (sym.is_undefined()) return obj_err(o, "local WebAssembly symbol cannot be undefined");
      if (sym.is_common()) return obj_err(o, "local WebAssembly symbol cannot be COMMON");
      switch (sym.kind) {
        case ow::symbol_kind::function:
          if (sym.index < ic.funcs.size() || sym.index - ic.funcs.size() >= m.functions.size())
            return obj_err(o, "local function symbol index out of range");
          break;
        case ow::symbol_kind::global:
          if (sym.index < ic.globals.size() || sym.index - ic.globals.size() >= m.globals.size())
            return obj_err(o, "local global symbol index out of range");
          break;
        case ow::symbol_kind::table:
          if (sym.index < ic.tables.size() || sym.index - ic.tables.size() >= m.tables.size())
            return obj_err(o, "local table symbol index out of range");
          break;
        case ow::symbol_kind::event:
          if (sym.index < ic.tags.size() || sym.index - ic.tags.size() >= m.tags.size())
            return obj_err(o, "local event symbol index out of range");
          break;
        case ow::symbol_kind::data:
          if (!sym.is_absolute()) {
            if (sym.segment >= m.data.size()) return obj_err(o, "local data symbol segment index out of range");
            const std::size_t seg_sz = m.data[sym.segment].bytes.size();
            if (sym.offset > seg_sz || sym.size > seg_sz - sym.offset)
              return obj_err(o, "local data symbol range exceeds segment size");
          }
          break;
        case ow::symbol_kind::section: break;
      }
    }
  }

  for (const auto& imp : m.imports) {
    if (imp.kind == ow::external_kind::memory && imp.memory.is_64() != expected_64)
      return obj_err(o, "imported memory address width disagrees with link pointer width");
    if (imp.kind == ow::external_kind::table && imp.module_name == "env" &&
        imp.field_name == "__indirect_function_table" && imp.table.lim.is_64() != expected_64)
      return obj_err(o, "imported __indirect_function_table address width disagrees with link pointer width");
    if (imp.kind == ow::external_kind::global && imp.module_name == "env" && imp.field_name == "__stack_pointer") {
      const auto want_type = expected_64 ? ow::val_type::i64() : ow::val_type::i32();
      if (imp.global.type != want_type || !imp.global.is_mutable)
        return obj_err(o, "__stack_pointer import has incompatible global type");
    }
    if (imp.kind == ow::external_kind::func && imp.type_index >= m.types.size())
      return obj_err(o, "imported function type index out of range");
    if (imp.kind == ow::external_kind::tag && imp.tag.type_index >= m.types.size())
      return obj_err(o, "imported tag type index out of range");
  }
  for (const auto& mem : m.memories)
    if (mem.is_64() != expected_64)
      return obj_err(o, "defined memory address width disagrees with link pointer width");
  for (std::uint32_t ti : m.functions)
    if (ti >= m.types.size()) return obj_err(o, "defined function type index out of range");
  for (const auto& tag : m.tags)
    if (tag.type_index >= m.types.size()) return obj_err(o, "defined tag type index out of range");

  if (!expected_64) {
    for (const auto& rsec : m.relocs) {
      for (const auto& r : rsec.entries) {
        if (ow::is_reloc_64(r.type))
          return obj_err(o, "64-bit WebAssembly relocation in wasm32 object");
      }
    }
  }
  return {};
}

// Constant expression scanner / remapper for global and table init_exprs.
// Supports all WebAssembly 3.0 constant expression opcodes (including extended-const).
template <typename OnGlobal, typename OnFunc>
std::expected<std::vector<std::uint8_t>, std::string> walk_const_expr(
    std::span<const std::uint8_t> expr, bool emit_remapped, OnGlobal&& on_global, OnFunc&& on_func) {
  std::vector<std::uint8_t> out;
  if (emit_remapped) out.reserve(expr.size());
  std::size_t pos = 0;
  bool saw_end = false;

  while (pos < expr.size()) {
    const std::uint8_t op = expr[pos++];
    if (op == 0x0B) {
      if (emit_remapped) out.push_back(0x0B);
      saw_end = true;
      break;
    }
    switch (op) {
      case 0x41: {  // i32.const
        const std::size_t start = pos;
        auto v = ow::decode_sleb32(expr, pos);
        if (!v) return std::unexpected(std::move(v.error()));
        if (emit_remapped) {
          out.push_back(op);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(start),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos));
        }
        break;
      }
      case 0x42: {  // i64.const
        const std::size_t start = pos;
        auto v = ow::decode_sleb64(expr, pos);
        if (!v) return std::unexpected(std::move(v.error()));
        if (emit_remapped) {
          out.push_back(op);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(start),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos));
        }
        break;
      }
      case 0x43: {  // f32.const
        if (expr.size() - pos < 4) return std::unexpected("truncated f32.const in init expression");
        if (emit_remapped) {
          out.push_back(op);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(pos),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos + 4));
        }
        pos += 4;
        break;
      }
      case 0x44: {  // f64.const
        if (expr.size() - pos < 8) return std::unexpected("truncated f64.const in init expression");
        if (emit_remapped) {
          out.push_back(op);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(pos),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos + 8));
        }
        pos += 8;
        break;
      }
      case 0xFD: {  // v128.const (0xFD 0x0C <16 bytes>)
        auto sub = ow::decode_uleb32(expr, pos);
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub != 12u || expr.size() - pos < 16)
          return std::unexpected("unsupported SIMD opcode in init expression");
        if (emit_remapped) {
          out.push_back(0xFD);
          ow::append_uleb32(out, *sub);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(pos),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos + 16));
        }
        pos += 16;
        break;
      }
      case 0xD0: {  // ref.null <heaptype>
        const std::size_t start = pos;
        auto ht = ow::decode_sleb33(expr, pos);
        if (!ht) return std::unexpected(std::move(ht.error()));
        if (emit_remapped) {
          out.push_back(op);
          out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(start),
                     expr.begin() + static_cast<std::ptrdiff_t>(pos));
        }
        break;
      }
      case 0xD2: {  // ref.func <funcidx>
        auto fidx = ow::decode_uleb32(expr, pos);
        if (!fidx) return std::unexpected(std::move(fidx.error()));
        auto mapped = on_func(*fidx);
        if (!mapped) return std::unexpected(std::move(mapped.error()));
        if (emit_remapped) {
          out.push_back(op);
          ow::append_uleb32(out, *mapped);
        }
        break;
      }
      case 0x23: {  // global.get <globalidx>
        auto gidx = ow::decode_uleb32(expr, pos);
        if (!gidx) return std::unexpected(std::move(gidx.error()));
        auto mapped = on_global(*gidx);
        if (!mapped) return std::unexpected(std::move(mapped.error()));
        if (emit_remapped) {
          out.push_back(op);
          ow::append_uleb32(out, *mapped);
        }
        break;
      }
      case 0x6A:  // i32.add
      case 0x6B:  // i32.sub
      case 0x6C:  // i32.mul
      case 0x7C:  // i64.add
      case 0x7D:  // i64.sub
      case 0x7E:  // i64.mul
        if (emit_remapped) out.push_back(op);
        break;
      default:
        return std::unexpected(std::format("unsupported opcode 0x{:02X} in constant init expression", op));
    }
  }
  if (!saw_end || pos != expr.size())
    return std::unexpected("malformed constant init expression");
  return out;
}

// WebAssembly 3.0 instruction scanner & passive data segment index rewriter.
// Invoked on live functions in input objects that contain passive data segments or a DataCount
// section, to discover GC liveness and validate/remap memory.init / data.drop / array.new_data /
// array.init_data indices.
template <typename OnDataIdx>
std::expected<std::vector<std::uint8_t>, std::string> scan_or_rewrite_passive_data_refs(
    std::span<const std::uint8_t> expr, bool emit_remapped, OnDataIdx&& on_data_idx) {
  std::vector<std::uint8_t> out;
  if (emit_remapped) out.reserve(expr.size());

  auto skip_valtype = [&](std::size_t& pos) -> std::expected<void, std::string> {
    if (pos >= expr.size()) return std::unexpected("truncated valtype in function body");
    const std::uint8_t b = expr[pos++];
    if (b == 0x63 || b == 0x64) {
      auto ht = ow::decode_sleb33(expr, pos);
      if (!ht) return std::unexpected(std::move(ht.error()));
    }
    return {};
  };

  auto skip_blocktype = [&](std::size_t& pos) -> std::expected<void, std::string> {
    if (pos >= expr.size()) return std::unexpected("truncated blocktype in function body");
    const std::uint8_t b = expr[pos];
    if (b == 0x63 || b == 0x64) {
      ++pos;
      auto ht = ow::decode_sleb33(expr, pos);
      if (!ht) return std::unexpected(std::move(ht.error()));
      return {};
    }
    auto bt = ow::decode_sleb33(expr, pos);
    if (!bt) return std::unexpected(std::move(bt.error()));
    return {};
  };

  auto skip_memarg = [&](std::size_t& pos) -> std::expected<void, std::string> {
    auto align = ow::decode_uleb32(expr, pos);
    if (!align) return std::unexpected(std::move(align.error()));
    if ((*align & 0x40u) != 0) {
      auto memidx = ow::decode_uleb32(expr, pos);
      if (!memidx) return std::unexpected(std::move(memidx.error()));
    }
    auto off = ow::decode_uleb64(expr, pos);
    if (!off) return std::unexpected(std::move(off.error()));
    return {};
  };

  auto copy_verbatim = [&](std::size_t start, std::size_t end) {
    if (emit_remapped) {
      out.insert(out.end(), expr.begin() + static_cast<std::ptrdiff_t>(start),
                 expr.begin() + static_cast<std::ptrdiff_t>(end));
    }
  };

  std::size_t pos = 0;
  std::size_t depth = 1;

  while (pos < expr.size() && depth > 0) {
    const std::size_t inst_start = pos;
    const std::uint8_t op = expr[pos++];

    if (op == 0x0B) {  // end
      --depth;
      copy_verbatim(inst_start, pos);
      continue;
    }

    if (op >= 0x45 && op <= 0xC4) {  // numeric & sign-ext (zero immediates)
      copy_verbatim(inst_start, pos);
      continue;
    }

    if (op >= 0x28 && op <= 0x3E) {  // load / store memarg
      if (auto r = skip_memarg(pos); !r) return std::unexpected(std::move(r.error()));
      copy_verbatim(inst_start, pos);
      continue;
    }

    switch (op) {
      case 0x00:  // unreachable
      case 0x01:  // nop
      case 0x05:  // else
      case 0x0A:  // throw_ref
      case 0x0F:  // return
      case 0x19:  // catch_all (legacy EH)
      case 0x1A:  // drop
      case 0x1B:  // select
      case 0xD1:  // ref.is_null
      case 0xD3:  // ref.eq
      case 0xD4:  // ref.as_non_null
        copy_verbatim(inst_start, pos);
        break;

      case 0x02:  // block
      case 0x03:  // loop
      case 0x04:  // if
      case 0x06:  // try (legacy EH)
        ++depth;
        if (auto r = skip_blocktype(pos); !r) return std::unexpected(std::move(r.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x1F: {  // try_table
        ++depth;
        if (auto r = skip_blocktype(pos); !r) return std::unexpected(std::move(r.error()));
        auto n = ow::decode_uleb32(expr, pos);
        if (!n) return std::unexpected(std::move(n.error()));
        for (std::uint32_t i = 0; i < *n; ++i) {
          if (pos >= expr.size()) return std::unexpected("truncated try_table catch clause");
          const std::uint8_t ckind = expr[pos++];
          if (ckind == 0x00 || ckind == 0x01) {
            if (auto t = ow::decode_uleb32(expr, pos); !t) return std::unexpected(std::move(t.error()));
            if (auto l = ow::decode_uleb32(expr, pos); !l) return std::unexpected(std::move(l.error()));
          } else if (ckind == 0x02 || ckind == 0x03) {
            if (auto l = ow::decode_uleb32(expr, pos); !l) return std::unexpected(std::move(l.error()));
          } else {
            return std::unexpected(std::format("invalid try_table catch kind 0x{:02X}", ckind));
          }
        }
        copy_verbatim(inst_start, pos);
        break;
      }

      case 0x07:  // catch (legacy EH)
      case 0x08:  // throw
      case 0x09:  // rethrow (legacy EH)
      case 0x0C:  // br
      case 0x0D:  // br_if
      case 0x10:  // call
      case 0x12:  // return_call
      case 0x14:  // call_ref
      case 0x15:  // return_call_ref
      case 0x20:  // local.get
      case 0x21:  // local.set
      case 0x22:  // local.tee
      case 0x23:  // global.get
      case 0x24:  // global.set
      case 0x25:  // table.get
      case 0x26:  // table.set
      case 0x3F:  // memory.size
      case 0x40:  // memory.grow
      case 0xD2:  // ref.func
      case 0xD5:  // br_on_null
      case 0xD6:  // br_on_non_null
        if (auto idx = ow::decode_uleb32(expr, pos); !idx) return std::unexpected(std::move(idx.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x18:  // delegate (legacy EH, ends try block)
        --depth;
        if (auto idx = ow::decode_uleb32(expr, pos); !idx) return std::unexpected(std::move(idx.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x0E: {  // br_table
        auto count = ow::decode_uleb32(expr, pos);
        if (!count) return std::unexpected(std::move(count.error()));
        for (std::uint64_t i = 0; i <= *count; ++i) {
          if (auto l = ow::decode_uleb32(expr, pos); !l) return std::unexpected(std::move(l.error()));
        }
        copy_verbatim(inst_start, pos);
        break;
      }

      case 0x11:  // call_indirect
      case 0x13:  // return_call_indirect
        if (auto ti = ow::decode_uleb32(expr, pos); !ti) return std::unexpected(std::move(ti.error()));
        if (auto tb = ow::decode_uleb32(expr, pos); !tb) return std::unexpected(std::move(tb.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x1C: {  // select t*
        auto count = ow::decode_uleb32(expr, pos);
        if (!count) return std::unexpected(std::move(count.error()));
        for (std::uint32_t i = 0; i < *count; ++i) {
          if (auto r = skip_valtype(pos); !r) return std::unexpected(std::move(r.error()));
        }
        copy_verbatim(inst_start, pos);
        break;
      }

      case 0x41:  // i32.const
        if (auto v = ow::decode_sleb32(expr, pos); !v) return std::unexpected(std::move(v.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x42:  // i64.const
        if (auto v = ow::decode_sleb64(expr, pos); !v) return std::unexpected(std::move(v.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0x43:  // f32.const
        if (expr.size() - pos < 4) return std::unexpected("truncated f32.const in function body");
        pos += 4;
        copy_verbatim(inst_start, pos);
        break;

      case 0x44:  // f64.const
        if (expr.size() - pos < 8) return std::unexpected("truncated f64.const in function body");
        pos += 8;
        copy_verbatim(inst_start, pos);
        break;

      case 0xD0:  // ref.null
        if (auto ht = ow::decode_sleb33(expr, pos); !ht) return std::unexpected(std::move(ht.error()));
        copy_verbatim(inst_start, pos);
        break;

      case 0xFC: {  // saturating trunc + bulk memory + table ops + wide arithmetic
        auto sub = ow::decode_uleb32(expr, pos);
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub <= 7u || (*sub >= 19u && *sub <= 22u)) {
          copy_verbatim(inst_start, pos);
        } else if (*sub == 8u) {  // memory.init <dataidx> <memidx>
          auto data_idx = ow::decode_uleb32(expr, pos);
          if (!data_idx) return std::unexpected(std::move(data_idx.error()));
          auto mem_idx = ow::decode_uleb32(expr, pos);
          if (!mem_idx) return std::unexpected(std::move(mem_idx.error()));
          auto mapped = on_data_idx(*data_idx);
          if (!mapped) return std::unexpected(std::move(mapped.error()));
          if (emit_remapped) {
            out.push_back(0xFC);
            ow::append_uleb32(out, 8u);
            ow::append_uleb32(out, *mapped);
            ow::append_uleb32(out, *mem_idx);
          }
        } else if (*sub == 9u) {  // data.drop <dataidx>
          auto data_idx = ow::decode_uleb32(expr, pos);
          if (!data_idx) return std::unexpected(std::move(data_idx.error()));
          auto mapped = on_data_idx(*data_idx);
          if (!mapped) return std::unexpected(std::move(mapped.error()));
          if (emit_remapped) {
            out.push_back(0xFC);
            ow::append_uleb32(out, 9u);
            ow::append_uleb32(out, *mapped);
          }
        } else if (*sub == 10u || *sub == 12u || *sub == 14u) {  // memory.copy, table.init, table.copy
          if (auto a = ow::decode_uleb32(expr, pos); !a) return std::unexpected(std::move(a.error()));
          if (auto b = ow::decode_uleb32(expr, pos); !b) return std::unexpected(std::move(b.error()));
          copy_verbatim(inst_start, pos);
        } else if (*sub == 11u || *sub == 13u || (*sub >= 15u && *sub <= 17u)) {
          if (auto a = ow::decode_uleb32(expr, pos); !a) return std::unexpected(std::move(a.error()));
          copy_verbatim(inst_start, pos);
        } else {
          return std::unexpected(std::format("unsupported 0xFC sub-opcode {} while remapping passive data", *sub));
        }
        break;
      }

      case 0xFD: {  // SIMD128 + Relaxed SIMD
        auto sub = ow::decode_uleb32(expr, pos);
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub <= 11u || *sub == 92u || *sub == 93u) {
          if (auto r = skip_memarg(pos); !r) return std::unexpected(std::move(r.error()));
        } else if (*sub == 12u || *sub == 13u) {
          if (expr.size() - pos < 16) return std::unexpected("truncated v128 immediate in function body");
          pos += 16;
        } else if (*sub >= 21u && *sub <= 34u) {
          if (pos >= expr.size()) return std::unexpected("truncated SIMD lane immediate in function body");
          ++pos;
        } else if (*sub >= 84u && *sub <= 91u) {
          if (auto r = skip_memarg(pos); !r) return std::unexpected(std::move(r.error()));
          if (pos >= expr.size()) return std::unexpected("truncated SIMD load/store lane immediate");
          ++pos;
        } else if (*sub > 275u) {
          return std::unexpected(std::format("unsupported SIMD sub-opcode {} while remapping passive data", *sub));
        }
        copy_verbatim(inst_start, pos);
        break;
      }

      case 0xFE: {  // Atomics
        auto sub = ow::decode_uleb32(expr, pos);
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub == 0x03u) {
          if (pos >= expr.size()) return std::unexpected("truncated atomic.fence immediate");
          ++pos;
        } else if (*sub <= 0x02u || (*sub >= 0x10u && *sub <= 0x4Eu)) {
          if (auto r = skip_memarg(pos); !r) return std::unexpected(std::move(r.error()));
        } else {
          return std::unexpected(std::format("unsupported atomic sub-opcode {} while remapping passive data", *sub));
        }
        copy_verbatim(inst_start, pos);
        break;
      }

      case 0xFB: {  // Wasm 3.0 GC
        auto sub = ow::decode_uleb32(expr, pos);
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub == 9u || *sub == 18u) {  // array.new_data / array.init_data <typeidx> <dataidx>
          auto type_idx = ow::decode_uleb32(expr, pos);
          if (!type_idx) return std::unexpected(std::move(type_idx.error()));
          auto data_idx = ow::decode_uleb32(expr, pos);
          if (!data_idx) return std::unexpected(std::move(data_idx.error()));
          auto mapped = on_data_idx(*data_idx);
          if (!mapped) return std::unexpected(std::move(mapped.error()));
          if (emit_remapped) {
            out.push_back(0xFB);
            ow::append_uleb32(out, *sub);
            ow::append_uleb32(out, *type_idx);
            ow::append_uleb32(out, *mapped);
          }
        } else if (*sub == 0u || *sub == 1u || *sub == 6u || *sub == 7u || (*sub >= 11u && *sub <= 14u) ||
                   *sub == 16u) {
          if (auto a = ow::decode_uleb32(expr, pos); !a) return std::unexpected(std::move(a.error()));
          copy_verbatim(inst_start, pos);
        } else if ((*sub >= 2u && *sub <= 5u) || *sub == 8u || *sub == 10u || *sub == 17u || *sub == 19u) {
          if (auto a = ow::decode_uleb32(expr, pos); !a) return std::unexpected(std::move(a.error()));
          if (auto b = ow::decode_uleb32(expr, pos); !b) return std::unexpected(std::move(b.error()));
          copy_verbatim(inst_start, pos);
        } else if (*sub == 15u || (*sub >= 26u && *sub <= 30u)) {
          copy_verbatim(inst_start, pos);
        } else if (*sub >= 20u && *sub <= 23u) {
          if (auto ht = ow::decode_sleb33(expr, pos); !ht) return std::unexpected(std::move(ht.error()));
          copy_verbatim(inst_start, pos);
        } else if (*sub == 24u || *sub == 25u) {
          if (pos >= expr.size()) return std::unexpected("truncated br_on_cast flags");
          ++pos;
          if (auto l = ow::decode_uleb32(expr, pos); !l) return std::unexpected(std::move(l.error()));
          if (auto ht1 = ow::decode_sleb33(expr, pos); !ht1) return std::unexpected(std::move(ht1.error()));
          if (auto ht2 = ow::decode_sleb33(expr, pos); !ht2) return std::unexpected(std::move(ht2.error()));
          copy_verbatim(inst_start, pos);
        } else {
          return std::unexpected(std::format("unsupported GC sub-opcode {} while remapping passive data", *sub));
        }
        break;
      }

      default:
        return std::unexpected(std::format("unsupported opcode 0x{:02X} while scanning passive data references", op));
    }
  }

  if (depth != 0 || pos != expr.size())
    return std::unexpected("malformed function body while scanning passive data references");
  return out;
}

// Categorization of linker-synthesized symbols.
enum class synth_kind : std::uint8_t {
  none = 0,
  stack_pointer,
  memory_base,
  table_base,
  tls_base,
  tls_size,
  tls_align,
  indirect_table,
  call_ctors,
  stack_low,
  stack_high,
  global_base,
  data_end,
  heap_base,
  heap_end,
  first_page_end,
  dso_handle,
  section_start,
  section_stop,
};

enum class sym_state : std::uint8_t {
  undef_weak = 0,
  undef_strong = 1,
  defined_common = 2,
  defined_weak = 3,
  defined_strong = 4,
};

struct global_symbol {
  std::string name;
  ow::symbol_kind kind = ow::symbol_kind::function;
  sym_state state = sym_state::undef_weak;
  synth_kind synth = synth_kind::none;
  std::string synth_section_name;  // for __start_<sec> / __stop_<sec>

  // Winning definition (when state >= defined_weak, or defined_common's first obj for diagnostics).
  std::uint32_t def_obj = none_idx;
  std::uint32_t def_sym = none_idx;

  // Merged flags across non-discarded inputs.
  bool exported = false;
  bool no_strip = false;
  bool hidden = false;
  bool is_tls = false;

  // Type / signature metadata for validation and emission.
  ow::func_type func_sig{};
  ow::global_type glob_type{};
  bool has_conflicting_undef_mutability = false;
  ow::table_type tab_type{};
  std::uint8_t tag_attr = 0;

  // Undefined import metadata (when unresolved).
  bool has_import_info = false;
  bool has_explicit_name = false;
  std::string import_module = "env";
  std::string import_field;

  // COMMON data symbol merged fields.
  std::uint32_t common_size = 0;
  std::uint8_t common_align_log2 = 0;
  std::uint64_t common_vaddr = 0;

  // Live & output mapping.
  bool live = false;
  std::uint32_t referencing_obj = none_idx;  // first object with a live use
  bool is_host_import = false;
  bool needs_weak_undef_stub = false;
  std::uint32_t out_index = none_idx;
  std::uint32_t exported_data_global_idx = none_idx;
};

struct mapped_reloc {
  std::uint32_t local_offset = 0;
  ow::relocation reloc{};
};

struct input_object {
  const obj::object* obj = nullptr;
  const ow::module* mod = nullptr;
  import_counts ic{};
  ow::section_layout sl{};
  std::vector<ow::code_body_span> code_spans;
  std::vector<ow::data_segment_span> data_spans;
  comdat_discard_mask comdat_discarded{};

  // Symbol table mapping: none_idx means local (or section) symbol handled via local entity.
  std::vector<std::uint32_t> sym_to_global;
  std::vector<bool> sym_comdat_discarded;

  // Grouped relocations per defined entity.
  std::vector<std::vector<mapped_reloc>> code_relocs;
  std::vector<std::vector<mapped_reloc>> data_relocs;
  std::vector<std::vector<mapped_reloc>> custom_relocs;

  // Quick maps from imported/defined entity index -> symtab index (for init_expr global.get / ref.func).
  std::vector<std::uint32_t> imp_func_to_sym;
  std::vector<std::uint32_t> imp_global_to_sym;
  std::vector<std::uint32_t> def_func_to_sym;
  std::vector<std::uint32_t> def_global_to_sym;
  bool has_passive_data = false;

  // GC liveness per defined entity.
  bool is_from_archive = false;
  bool object_live = false;
  bool retained_enqueued = false;
  bool init_funcs_enqueued = false;
  std::vector<bool> func_live;
  std::vector<bool> seg_live;
  std::vector<bool> glob_live;
  std::vector<bool> tag_live;
  std::vector<bool> tab_live;

  // Output indices / addresses.
  std::vector<std::uint32_t> func_out_idx;
  std::vector<std::uint32_t> func_out_def_idx;
  std::vector<std::uint32_t> glob_out_idx;
  std::vector<std::uint32_t> tag_out_idx;
  std::vector<std::uint32_t> tab_out_idx;

  std::vector<std::uint64_t> seg_vaddr;
  std::vector<std::uint64_t> seg_tls_offset;
  std::vector<bool> seg_is_tls;
  std::vector<bool> seg_is_zero_omitted;
  std::vector<std::uint32_t> seg_out_data_idx;
  std::vector<std::vector<std::uint8_t>> seg_patched_bytes;

  // Custom section contribution offset inside merged output custom section (or nullopt if dropped).
  std::vector<std::optional<std::uint32_t>> custom_out_offset;
};

bool is_known_synth_global(std::string_view name, synth_kind& out_kind) noexcept {
  if (name == "__stack_pointer") { out_kind = synth_kind::stack_pointer; return true; }
  if (name == "__memory_base") { out_kind = synth_kind::memory_base; return true; }
  if (name == "__table_base") { out_kind = synth_kind::table_base; return true; }
  if (name == "__tls_base") { out_kind = synth_kind::tls_base; return true; }
  if (name == "__tls_size") { out_kind = synth_kind::tls_size; return true; }
  if (name == "__tls_align") { out_kind = synth_kind::tls_align; return true; }
  return false;
}

bool is_known_synth_data(std::string_view name, synth_kind& out_kind, std::string& out_sec) {
  if (name == "__stack_low") { out_kind = synth_kind::stack_low; return true; }
  if (name == "__stack_high") { out_kind = synth_kind::stack_high; return true; }
  if (name == "__global_base") { out_kind = synth_kind::global_base; return true; }
  if (name == "__data_end") { out_kind = synth_kind::data_end; return true; }
  if (name == "__heap_base") { out_kind = synth_kind::heap_base; return true; }
  if (name == "__heap_end") { out_kind = synth_kind::heap_end; return true; }
  if (name == "__wasm_first_page_end") { out_kind = synth_kind::first_page_end; return true; }
  if (name == "__dso_handle") { out_kind = synth_kind::dso_handle; return true; }
  if (name.starts_with("__start_") && name.size() > 8) {
    out_kind = synth_kind::section_start;
    out_sec = std::string(name.substr(8));
    return true;
  }
  if (name.starts_with("__stop_") && name.size() > 7) {
    out_kind = synth_kind::section_stop;
    out_sec = std::string(name.substr(7));
    return true;
  }
  return false;
}

}  // namespace

std::expected<std::vector<obj::object>, std::string> select_archive_members(
    std::span<const static_operand> operands, std::span<const std::string> undefined) {
  std::vector<obj::object> selected;
  std::optional<obj::target> target_arch;
  std::set<std::string, std::less<>> defined_any;
  std::set<std::string, std::less<>> outstanding;
  std::set<std::string, std::less<>> seen_comdats;

  for (const std::string& sym : undefined) {
    if (!sym.empty()) outstanding.insert(sym);
  }

  auto record_object = [&](const obj::object& o,
                           std::string_view required_symbol) -> std::expected<std::vector<std::string>, std::string> {
    if (!obj::is_wasm(o.arch)) return obj_err(o, "expected a WebAssembly object");
    if (!target_arch) target_arch = o.arch;
    else if (o.arch != *target_arch) return obj_err(o, "cannot mix wasm32 and wasm64 objects");
    const bool is_64 = *target_arch == obj::target::wasm64;
    if (auto ok = validate_relocatable_object(o, is_64); !ok) return std::unexpected(std::move(ok.error()));

    const ow::module& m = *o.wasm;
    const import_counts ic = count_imports(m);
    const ow::section_layout sl = ow::compute_section_layout(m);
    auto discard_mask = compute_comdat_discards(o, m, ic, sl, seen_comdats);
    if (!discard_mask) return std::unexpected(std::move(discard_mask.error()));

    bool defines_required = required_symbol.empty();
    std::vector<std::string> newly_outstanding;
    std::vector<std::string> obj_undefs;

    for (const auto& sym : m.linking->symbols) {
      if (sym.is_local() || sym.kind == ow::symbol_kind::section) continue;
      if (symbol_in_discarded_comdat(sym, ic, sl, *discard_mask)) continue;
      const std::string_view name = ow::symbol_display_name(m, sym);
      if (name.empty()) continue;

      if (!sym.is_undefined()) {
        if (name == required_symbol) defines_required = true;
        defined_any.insert(std::string(name));
        outstanding.erase(std::string(name));
      } else if (!sym.is_weak()) {
        obj_undefs.emplace_back(name);
      }
    }

    if (!defines_required) {
      return std::unexpected(
          std::format("{}: archive index symbol '{}' is not defined by the member", o.name, required_symbol));
    }

    for (const auto& uname : obj_undefs) {
      if (!defined_any.contains(uname) && outstanding.insert(uname).second) {
        newly_outstanding.push_back(uname);
      }
    }
    return newly_outstanding;
  };

  struct parsed_archive {
    std::string name;
    obj::archive::contents archive;
    std::multimap<std::string, std::size_t, std::less<>> fallback_symbols;
    std::vector<std::optional<obj::object>> cached_members;
    std::vector<bool> member_selected;
    bool use_fallback = false;
  };
  std::vector<parsed_archive> parsed_archives;

  for (const auto& operand : operands) {
    if (const auto* obj_ref = std::get_if<std::reference_wrapper<const obj::object>>(&operand)) {
      const obj::object& o = obj_ref->get();
      if (auto added = record_object(o, {}); !added) return std::unexpected(std::move(added.error()));
      selected.push_back(o);
      continue;
    }

    const archive_input& ar_in = std::get<std::reference_wrapper<const archive_input>>(operand).get();
    auto archive = obj::archive::read(ar_in.bytes(), ar_in.name, obj::archive::flavor::gnu, /*allow_missing_index=*/true);
    if (!archive) return std::unexpected(std::move(archive.error()));

    parsed_archive pa;
    pa.name = ar_in.name;
    pa.archive = std::move(*archive);
    pa.cached_members.resize(pa.archive.members.size());
    pa.member_selected.assign(pa.archive.members.size(), false);
    // GNU binutils `ar rcs` does not understand WebAssembly `.o` files and therefore omits the `/`
    // symbol index. Match wasm-ld by scanning Wasm members directly when no index is present.
    pa.use_fallback = pa.archive.symbols.empty() && !pa.archive.members.empty();
    if (pa.use_fallback) {
      for (std::size_t mi = 0; mi < pa.archive.members.size(); ++mi) {
        const auto& mem = pa.archive.members[mi];
        const std::string member_label = std::format("{}({})", pa.name, mem.name);
        const auto raw = std::as_bytes(std::span<const char>(mem.data.data(), mem.data.size()));
        auto parsed = ow::read_object(raw, member_label);
        if (!parsed) return std::unexpected(std::move(parsed.error()));
        if (parsed->wasm && parsed->wasm->linking) {
          for (const auto& sym : parsed->wasm->linking->symbols) {
            if (sym.is_local() || sym.is_undefined()) continue;
            const std::string_view sname = ow::symbol_display_name(*parsed->wasm, sym);
            if (!sname.empty()) pa.fallback_symbols.emplace(std::string(sname), mi);
          }
        }
        pa.cached_members[mi] = std::move(*parsed);
      }
    }
    parsed_archives.push_back(std::move(pa));
  }

  using candidate = std::pair<std::size_t, std::string>;
  bool progress = true;
  while (progress) {
    progress = false;
    for (std::size_t ai = 0; ai < parsed_archives.size(); ++ai) {
      if (outstanding.empty()) break;
      auto& pa = parsed_archives[ai];
      std::priority_queue<candidate, std::vector<candidate>, std::greater<>> queue;

      auto enqueue_symbol = [&](std::string_view sym) {
        if (pa.use_fallback) {
          auto [first, last] = pa.fallback_symbols.equal_range(sym);
          for (auto it = first; it != last; ++it) {
            if (!pa.member_selected[it->second]) queue.emplace(it->second, std::string(sym));
          }
        } else {
          auto [first, last] = pa.archive.symbols.equal_range(sym);
          for (auto it = first; it != last; ++it) {
            if (!pa.member_selected[it->second]) queue.emplace(it->second, std::string(sym));
          }
        }
      };

      for (const std::string& sym : outstanding) enqueue_symbol(sym);

      bool restart = false;
      while (!queue.empty()) {
        auto [member_idx, sym_name] = queue.top();
        queue.pop();
        if (pa.member_selected[member_idx] || !outstanding.contains(sym_name)) continue;

        obj::object member_obj;
        if (pa.cached_members[member_idx]) {
          member_obj = std::move(*pa.cached_members[member_idx]);
          pa.cached_members[member_idx].reset();
        } else {
          const auto& mem = pa.archive.members[member_idx];
          const std::string member_label = std::format("{}({})", pa.name, mem.name);
          const auto raw = std::as_bytes(std::span<const char>(mem.data.data(), mem.data.size()));
          auto parsed = ow::read_object(raw, member_label);
          if (!parsed) return std::unexpected(std::move(parsed.error()));
          member_obj = std::move(*parsed);
        }

        auto added = record_object(member_obj, sym_name);
        if (!added) return std::unexpected(std::move(added.error()));

        pa.member_selected[member_idx] = true;
        progress = true;
        selected.push_back(std::move(member_obj));
        if (ai > 0 && !added->empty()) {
          // Offer newly undefined symbols to earlier archives first so override archives
          // (e.g. libc-printscan-long-double.a before libc.a) win for transitive dependencies.
          restart = true;
          break;
        }
        for (const std::string& newly : *added) enqueue_symbol(newly);
      }
      if (restart) break;
    }
  }

  return selected;
}

std::expected<std::vector<std::uint8_t>, std::string> link(std::span<const obj::object> objects, const options& opts) {
  return link_with_diagnostics(objects, opts).transform_error(
      [](ycxx::link::error failure) { return std::move(failure.message); });
}

std::expected<std::vector<std::uint8_t>, ycxx::link::error> link_with_diagnostics(
    std::span<const obj::object> objects, const options& opts) {
  if (objects.empty()) return std::unexpected("no WebAssembly input objects");
  if (!obj::is_wasm(objects.front().arch)) return obj_err(objects.front(), "expected a WebAssembly object");
  const bool is_64 = objects.front().arch == obj::target::wasm64;
  const ow::val_type addr_val_type = is_64 ? ow::val_type::i64() : ow::val_type::i32();

  if (opts.initial_memory % wasm_page_size != 0)
    return std::unexpected("initial_memory must be a multiple of 65536");
  if (opts.max_memory && (*opts.max_memory % wasm_page_size != 0))
    return std::unexpected("max_memory must be a multiple of 65536");

  // Phase 1: Validate objects, compute section/code/data layouts, COMDAT deduplication, and map relocations.
  std::vector<input_object> inputs(objects.size());
  std::set<std::string, std::less<>> seen_comdats;
  std::set<std::string, std::less<>> all_segment_names;

  // Target features tracking across all input objects.
  std::map<std::string, std::string, std::less<>> used_features;        // feat -> first object name
  std::map<std::string, std::string, std::less<>> disallowed_features;  // feat -> first object name

  for (std::uint32_t oi = 0; oi < objects.size(); ++oi) {
    const obj::object& o = objects[oi];
    if (auto ok = validate_relocatable_object(o, is_64); !ok) return std::unexpected(std::move(ok.error()));
    const ow::module& m = *o.wasm;

    input_object& in = inputs[oi];
    in.obj = &o;
    in.mod = &m;
    in.is_from_archive = opts.direct_object_count && oi >= *opts.direct_object_count;
    in.object_live = !in.is_from_archive;
    in.ic = count_imports(m);
    in.sl = ow::compute_section_layout(m);
    in.code_spans = ow::compute_code_layout(m);
    in.data_spans = ow::compute_data_layout(m);

    auto mask = compute_comdat_discards(o, m, in.ic, in.sl, seen_comdats);
    if (!mask) return std::unexpected(std::move(mask.error()));
    in.comdat_discarded = std::move(*mask);

    for (std::size_t si = 0; si < m.linking->segments.size(); ++si) {
      if (!in.comdat_discarded.data[si] && !m.linking->segments[si].name.empty())
        all_segment_names.insert(m.linking->segments[si].name);
    }

    if (m.target_features) {
      for (const auto& tf : *m.target_features) {
        if (tf.prefix == ow::feature_prefix::used)
          used_features.try_emplace(tf.name, o.name);
        else
          disallowed_features.try_emplace(tf.name, o.name);
      }
    }

    in.has_passive_data =
        std::ranges::any_of(m.data, [](const ow::data_segment& s) { return s.mode == ow::data_mode::passive; });

    in.sym_to_global.assign(m.linking->symbols.size(), none_idx);
    in.sym_comdat_discarded.assign(m.linking->symbols.size(), false);
    in.imp_func_to_sym.assign(in.ic.funcs.size(), none_idx);
    in.imp_global_to_sym.assign(in.ic.globals.size(), none_idx);
    in.def_func_to_sym.assign(m.functions.size(), none_idx);
    in.def_global_to_sym.assign(m.globals.size(), none_idx);

    auto sym_rank = [](const ow::symbol_info& s) noexcept -> int {
      if (s.is_local()) return 1;
      if (s.is_weak()) return 2;
      return 3;  // strong global
    };

    for (std::uint32_t si = 0; si < m.linking->symbols.size(); ++si) {
      const auto& sym = m.linking->symbols[si];
      in.sym_comdat_discarded[si] = symbol_in_discarded_comdat(sym, in.ic, in.sl, in.comdat_discarded);
      if (sym.is_undefined()) {
        if (sym.kind == ow::symbol_kind::function && sym.index < in.imp_func_to_sym.size())
          in.imp_func_to_sym[sym.index] = si;
        if (sym.kind == ow::symbol_kind::global && sym.index < in.imp_global_to_sym.size())
          in.imp_global_to_sym[sym.index] = si;
      } else {
        if (sym.kind == ow::symbol_kind::function && sym.index >= in.ic.funcs.size()) {
          const std::uint32_t d = sym.index - static_cast<std::uint32_t>(in.ic.funcs.size());
          if (d < in.def_func_to_sym.size() &&
              (in.def_func_to_sym[d] == none_idx ||
               sym_rank(sym) > sym_rank(m.linking->symbols[in.def_func_to_sym[d]]))) {
            in.def_func_to_sym[d] = si;
          }
        }
        if (sym.kind == ow::symbol_kind::global && sym.index >= in.ic.globals.size()) {
          const std::uint32_t g = sym.index - static_cast<std::uint32_t>(in.ic.globals.size());
          if (g < in.def_global_to_sym.size() &&
              (in.def_global_to_sym[g] == none_idx ||
               sym_rank(sym) > sym_rank(m.linking->symbols[in.def_global_to_sym[g]]))) {
            in.def_global_to_sym[g] = si;
          }
        }
      }
    }

    // Group relocations into their owning defined code body / data segment / custom section.
    in.code_relocs.resize(m.code.size());
    in.data_relocs.resize(m.data.size());
    in.custom_relocs.resize(m.custom_sections.size());

    for (const auto& rsec : m.relocs) {
      const bool is_code = in.sl.code && rsec.target_section_index == *in.sl.code;
      const bool is_data = in.sl.data && rsec.target_section_index == *in.sl.data;
      std::optional<std::size_t> custom_idx;
      if (!is_code && !is_data) {
        for (std::size_t ci = 0; ci < in.sl.custom_indices.size(); ++ci) {
          if (in.sl.custom_indices[ci] == rsec.target_section_index) {
            custom_idx = ci;
            break;
          }
        }
      }
      if (!is_code && !is_data && !custom_idx)
        return obj_err(o, std::format("relocation section '{}' targets unsupported section index {}", rsec.name,
                                      rsec.target_section_index));

      for (const auto& r : rsec.entries) {
        const std::uint32_t width = ow::reloc_patch_width(r.type);
        if (r.type == ow::reloc_type::type_index_leb) {
          if (r.index >= m.types.size()) return obj_err(o, "R_WASM_TYPE_INDEX_LEB type index out of range");
        } else {
          if (r.index >= m.linking->symbols.size()) return obj_err(o, "relocation symbol index out of range");
        }

        if (is_code) {
          auto it = std::ranges::upper_bound(in.code_spans, r.offset, {}, &ow::code_body_span::expr_offset);
          if (it == in.code_spans.begin())
            return obj_err(o, "CODE relocation offset falls outside any function body expression");
          const auto bi = static_cast<std::size_t>(std::prev(it) - in.code_spans.begin());
          const auto& span = in.code_spans[bi];
          const std::uint32_t local_off = r.offset - span.expr_offset;
          if (span.expr_size == 0 || std::uint64_t{local_off} + width > std::uint64_t{span.expr_size} - 1)
            return obj_err(o, "CODE relocation exceeds function body expression bounds or overwrites end opcode");
          in.code_relocs[bi].push_back({local_off, r});
        } else if (is_data) {
          auto it = std::ranges::upper_bound(in.data_spans, r.offset, {}, &ow::data_segment_span::bytes_offset);
          if (it == in.data_spans.begin())
            return obj_err(o, "DATA relocation offset falls outside any data segment payload");
          const auto si = static_cast<std::size_t>(std::prev(it) - in.data_spans.begin());
          const auto& span = in.data_spans[si];
          const std::uint32_t local_off = r.offset - span.bytes_offset;
          if (std::uint64_t{local_off} + width > span.bytes_size)
            return obj_err(o, "DATA relocation exceeds data segment bounds");
          in.data_relocs[si].push_back({local_off, r});
        } else {
          const auto ci = *custom_idx;
          if (std::uint64_t{r.offset} + width > m.custom_sections[ci].payload.size())
            return obj_err(o, "custom section relocation exceeds section payload bounds");
          in.custom_relocs[ci].push_back({r.offset, r});
        }
      }
    }

    in.func_live.assign(m.functions.size(), false);
    in.seg_live.assign(m.data.size(), false);
    in.glob_live.assign(m.globals.size(), false);
    in.tag_live.assign(m.tags.size(), false);
    in.tab_live.assign(m.tables.size(), false);
  }

  // Phase 2: Target features validation.
  if (opts.check_features) {
    for (const auto& [feat, used_obj] : used_features) {
      if (auto it = disallowed_features.find(feat); it != disallowed_features.end()) {
        return std::unexpected(std::format("target feature conflict for '{}': used by '{}' but disallowed by '{}'",
                                           feat, used_obj, it->second));
      }
    }
    if (!is_64 && used_features.contains("memory64"))
      return std::unexpected("target feature 'memory64' is not allowed in wasm32 link");
    if (is_64 && disallowed_features.contains("memory64"))
      return std::unexpected("target feature 'memory64' cannot be disallowed in wasm64 link");
  }

  // Phase 3: Global symbol resolution.
  std::vector<global_symbol> global_syms;
  std::map<std::string, std::uint32_t, std::less<>> global_by_name;

  auto get_sym_func_sig = [&](const input_object& in, const ow::symbol_info& sym)
      -> std::expected<ow::func_type, std::string> {
    const ow::module& m = *in.mod;
    if (sym.is_undefined()) {
      if (sym.index >= in.ic.funcs.size()) return obj_err(*in.obj, "undefined function symbol index out of range");
      return m.types[m.imports[in.ic.funcs[sym.index]].type_index];
    }
    if (sym.index < in.ic.funcs.size() || sym.index - in.ic.funcs.size() >= m.functions.size())
      return obj_err(*in.obj, "defined function symbol index out of range");
    return m.types[m.functions[sym.index - in.ic.funcs.size()]];
  };

  auto get_sym_global_type = [&](const input_object& in, const ow::symbol_info& sym)
      -> std::expected<ow::global_type, std::string> {
    const ow::module& m = *in.mod;
    if (sym.is_undefined()) {
      if (sym.index >= in.ic.globals.size()) return obj_err(*in.obj, "undefined global symbol index out of range");
      return m.imports[in.ic.globals[sym.index]].global;
    }
    if (sym.index < in.ic.globals.size() || sym.index - in.ic.globals.size() >= m.globals.size())
      return obj_err(*in.obj, "defined global symbol index out of range");
    return m.globals[sym.index - in.ic.globals.size()].type;
  };

  auto get_sym_table_type = [&](const input_object& in, const ow::symbol_info& sym)
      -> std::expected<ow::table_type, std::string> {
    const ow::module& m = *in.mod;
    if (sym.is_undefined()) {
      if (sym.index >= in.ic.tables.size()) return obj_err(*in.obj, "undefined table symbol index out of range");
      return m.imports[in.ic.tables[sym.index]].table;
    }
    if (sym.index < in.ic.tables.size() || sym.index - in.ic.tables.size() >= m.tables.size())
      return obj_err(*in.obj, "defined table symbol index out of range");
    return m.tables[sym.index - in.ic.tables.size()];
  };

  auto get_sym_tag_sig = [&](const input_object& in, const ow::symbol_info& sym)
      -> std::expected<std::pair<std::uint8_t, ow::func_type>, std::string> {
    const ow::module& m = *in.mod;
    if (sym.is_undefined()) {
      if (sym.index >= in.ic.tags.size()) return obj_err(*in.obj, "undefined event symbol index out of range");
      const auto& tag = m.imports[in.ic.tags[sym.index]].tag;
      return std::pair{tag.attribute, m.types[tag.type_index]};
    }
    if (sym.index < in.ic.tags.size() || sym.index - in.ic.tags.size() >= m.tags.size())
      return obj_err(*in.obj, "defined event symbol index out of range");
    const auto& tag = m.tags[sym.index - in.ic.tags.size()];
    return std::pair{tag.attribute, m.types[tag.type_index]};
  };

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;

    for (std::uint32_t si = 0; si < m.linking->symbols.size(); ++si) {
      const auto& sym = m.linking->symbols[si];
      if (sym.kind == ow::symbol_kind::section) continue;
      if (sym.is_local()) {
        if (sym.is_undefined()) return obj_err(*in.obj, "local WebAssembly symbol cannot be undefined");
        continue;
      }

      const std::string_view name_sv = ow::symbol_display_name(m, sym);
      if (name_sv.empty()) return obj_err(*in.obj, "non-local WebAssembly symbol has empty name");

      // Extract type/signature and import info for validation.
      ow::func_type func_sig{};
      ow::global_type glob_type{};
      ow::table_type tab_type{};
      std::uint8_t tag_attr = 0;
      std::string imp_mod = "env";
      std::string imp_field(name_sv);
      bool has_imp_info = false;

      if (sym.kind == ow::symbol_kind::function) {
        auto ft = get_sym_func_sig(in, sym);
        if (!ft) return std::unexpected(std::move(ft.error()));
        func_sig = std::move(*ft);
        if (sym.is_undefined()) {
          const auto& imp = m.imports[in.ic.funcs[sym.index]];
          imp_mod = imp.module_name;
          imp_field = imp.field_name;
          has_imp_info = true;
        }
      } else if (sym.kind == ow::symbol_kind::global) {
        auto gt = get_sym_global_type(in, sym);
        if (!gt) return std::unexpected(std::move(gt.error()));
        glob_type = *gt;
        if (sym.is_undefined()) {
          const auto& imp = m.imports[in.ic.globals[sym.index]];
          imp_mod = imp.module_name;
          imp_field = imp.field_name;
          has_imp_info = true;
        }
      } else if (sym.kind == ow::symbol_kind::table) {
        auto tt = get_sym_table_type(in, sym);
        if (!tt) return std::unexpected(std::move(tt.error()));
        tab_type = std::move(*tt);
        if (sym.is_undefined()) {
          const auto& imp = m.imports[in.ic.tables[sym.index]];
          imp_mod = imp.module_name;
          imp_field = imp.field_name;
          has_imp_info = true;
        }
      } else if (sym.kind == ow::symbol_kind::event) {
        auto ts = get_sym_tag_sig(in, sym);
        if (!ts) return std::unexpected(std::move(ts.error()));
        tag_attr = ts->first;
        func_sig = std::move(ts->second);
        if (sym.is_undefined()) {
          const auto& imp = m.imports[in.ic.tags[sym.index]];
          imp_mod = imp.module_name;
          imp_field = imp.field_name;
          has_imp_info = true;
        }
      } else if (sym.kind == ow::symbol_kind::data && !sym.is_undefined() && !sym.is_common() && !sym.is_absolute()) {
        if (sym.segment >= m.data.size()) return obj_err(*in.obj, "data symbol segment index out of range");
        if (std::uint64_t{sym.offset} + sym.size > m.data[sym.segment].bytes.size())
          return obj_err(*in.obj, "data symbol range exceeds segment size");
      }

      const bool comdat_discarded = in.sym_comdat_discarded[si];
      sym_state incoming_state = sym_state::undef_weak;
      if (comdat_discarded) {
        // Redirect references in this object to the winning global symbol by name without defining;
        // preserve strong vs weak binding so a strong symbol omitted by a mismatched winning COMDAT
        // still diagnoses as an undefined symbol if referenced by live code.
        incoming_state = sym.is_weak() ? sym_state::undef_weak : sym_state::undef_strong;
      } else if (sym.is_undefined()) {
        incoming_state = sym.is_weak() ? sym_state::undef_weak : sym_state::undef_strong;
      } else if (sym.is_common()) {
        incoming_state = sym_state::defined_common;
      } else if (sym.is_weak()) {
        incoming_state = sym_state::defined_weak;
      } else {
        incoming_state = sym_state::defined_strong;
      }

      auto it = global_by_name.find(name_sv);
      if (it == global_by_name.end()) {
        const auto gid = static_cast<std::uint32_t>(global_syms.size());
        global_by_name.emplace(std::string(name_sv), gid);
        global_symbol gs;
        gs.name = std::string(name_sv);
        gs.kind = sym.kind;
        gs.state = incoming_state;
        gs.func_sig = std::move(func_sig);
        gs.glob_type = glob_type;
        gs.tab_type = std::move(tab_type);
        gs.tag_attr = tag_attr;
        if (has_imp_info) {
          gs.has_import_info = true;
          gs.has_explicit_name = sym.has_explicit_name();
          gs.import_module = std::move(imp_mod);
          gs.import_field = std::move(imp_field);
        }
        if (!comdat_discarded) {
          if (!sym.is_undefined()) {
            gs.def_obj = oi;
            gs.def_sym = si;
            if (sym.is_common()) {
              gs.common_size = sym.size;
              gs.common_align_log2 = sym.common_alignment_log2;
            }
          }
          gs.exported = !sym.is_undefined() && sym.is_exported();
          gs.no_strip = !sym.is_undefined() && sym.is_no_strip();
          gs.hidden = sym.is_hidden();
          gs.is_tls = sym.is_tls();
        }
        global_syms.push_back(std::move(gs));
        in.sym_to_global[si] = gid;
        continue;
      }

      const std::uint32_t gid = it->second;
      in.sym_to_global[si] = gid;
      global_symbol& gs = global_syms[gid];

      if (gs.kind != sym.kind)
        return obj_err(*in.obj, std::format("symbol kind mismatch for '{}'", gs.name));
      if (gs.kind == ow::symbol_kind::function && gs.func_sig != func_sig)
        return obj_err(*in.obj, std::format("function signature mismatch for '{}'", gs.name));
      if (gs.kind == ow::symbol_kind::global) {
        synth_kind sk = synth_kind::none;
        const bool both_undef_const_synth =
            gs.state < sym_state::defined_common && incoming_state < sym_state::defined_common &&
            sym.is_undefined() && is_known_synth_global(gs.name, sk) && sk != synth_kind::stack_pointer;
        if (both_undef_const_synth) {
          if (gs.glob_type.type != glob_type.type)
            return obj_err(*in.obj, std::format("global type mismatch for '{}'", gs.name));
          if (gs.glob_type.is_mutable != glob_type.is_mutable)
            gs.has_conflicting_undef_mutability = true;
        } else if (gs.glob_type != glob_type || gs.has_conflicting_undef_mutability) {
          return obj_err(*in.obj, std::format("global type mismatch for '{}'", gs.name));
        }
      }
      if (gs.kind == ow::symbol_kind::table &&
          (gs.tab_type.elem_type != tab_type.elem_type || gs.tab_type.lim.is_64() != tab_type.lim.is_64()))
        return obj_err(*in.obj, std::format("table type mismatch for '{}'", gs.name));
      if (gs.kind == ow::symbol_kind::event && (gs.tag_attr != tag_attr || gs.func_sig != func_sig))
        return obj_err(*in.obj, std::format("event signature mismatch for '{}'", gs.name));

      if (comdat_discarded) {
        if (gs.state == sym_state::undef_weak && incoming_state == sym_state::undef_strong)
          gs.state = sym_state::undef_strong;
        continue;
      }

      gs.hidden |= sym.is_hidden();
      gs.is_tls |= sym.is_tls();
      if (has_imp_info) {
        const bool incoming_explicit = imp_mod != "env" || sym.has_explicit_name();
        const bool existing_explicit = gs.has_import_info && (gs.import_module != "env" || gs.has_explicit_name);
        if (!gs.has_import_info || (incoming_explicit && !existing_explicit)) {
          gs.has_import_info = true;
          gs.has_explicit_name = sym.has_explicit_name();
          gs.import_module = std::move(imp_mod);
          gs.import_field = std::move(imp_field);
        } else if (incoming_explicit && existing_explicit &&
                   (gs.import_module != imp_mod || gs.import_field != imp_field)) {
          return obj_err(*in.obj, std::format("conflicting import module/name for '{}'", gs.name));
        }
      }

      if (gs.state == sym_state::defined_strong && incoming_state == sym_state::defined_strong) {
        const auto& first = inputs[gs.def_obj].obj->name;
        const auto& second = in.obj->name;
        ycxx::link::error failure(std::format("duplicate symbol: '{}' (defined in '{}' and '{}')", gs.name, first, second));
        failure.competing_definitions = ycxx::link::duplicate_symbol{
            gs.name, {first, gs.def_obj}, {second, oi}, in.obj->arch};
        return std::unexpected(std::move(failure));
      }
      if (gs.state == sym_state::defined_common && incoming_state == sym_state::defined_common) {
        gs.common_size = std::max(gs.common_size, sym.size);
        gs.common_align_log2 = std::max(gs.common_align_log2, sym.common_alignment_log2);
        gs.exported |= sym.is_exported();
        gs.no_strip |= sym.is_no_strip();
        continue;
      }
      // Precedence: defined_strong > defined_weak (first wins) > defined_common > undef_strong > undef_weak.
      if (incoming_state > gs.state) {
        gs.state = incoming_state;
        if (incoming_state >= sym_state::defined_common) {
          gs.def_obj = oi;
          gs.def_sym = si;
          gs.exported = sym.is_exported();
          gs.no_strip = sym.is_no_strip();
          if (incoming_state == sym_state::defined_common) {
            gs.common_size = sym.size;
            gs.common_align_log2 = sym.common_alignment_log2;
          }
        }
      }
    }
  }

  // Validate all non-COMDAT-discarded WASM_INIT_FUNCS entries up front (independent of __wasm_call_ctors liveness).
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (const auto& init : in.mod->linking->init_funcs) {
      if (init.symbol_index >= in.mod->linking->symbols.size())
        return obj_err(*in.obj, "WASM_INIT_FUNCS symbol index out of range");
      if (in.sym_comdat_discarded[init.symbol_index]) continue;
      const auto& sym = in.mod->linking->symbols[init.symbol_index];
      if (sym.kind != ow::symbol_kind::function)
        return obj_err(*in.obj, "WASM_INIT_FUNCS entry does not reference a function symbol");
      auto sig = get_sym_func_sig(in, sym);
      if (!sig) return std::unexpected(std::move(sig.error()));
      if (!sig->params.empty() || !sig->results.empty())
        return obj_err(*in.obj, "WASM_INIT_FUNCS target function must have signature () -> ()");
    }
  }

  // Phase 4: Recognize linker-synthesized symbols for unresolved references.
  for (auto& gs : global_syms) {
    if (gs.state >= sym_state::defined_common) continue;
    if (gs.kind == ow::symbol_kind::global) {
      synth_kind sk = synth_kind::none;
      if (is_known_synth_global(gs.name, sk)) {
        if (gs.glob_type.type != addr_val_type)
          return std::unexpected(std::format("linker-synthesized global '{}' has incompatible value type", gs.name));
        if (sk == synth_kind::stack_pointer && !gs.glob_type.is_mutable)
          return std::unexpected("__stack_pointer must be mutable");
        gs.glob_type.is_mutable = (sk == synth_kind::stack_pointer);
        gs.synth = sk;
      }
    } else if (gs.kind == ow::symbol_kind::table && gs.name == "__indirect_function_table") {
      if (gs.tab_type.elem_type != ow::val_type::funcref() || gs.tab_type.lim.is_64() != is_64)
        return std::unexpected("__indirect_function_table has incompatible table type");
      gs.synth = synth_kind::indirect_table;
    } else if (gs.kind == ow::symbol_kind::function && gs.name == "__wasm_call_ctors") {
      if (!gs.func_sig.params.empty() || !gs.func_sig.results.empty())
        return std::unexpected("__wasm_call_ctors must have signature () -> ()");
      gs.synth = synth_kind::call_ctors;
    } else if (gs.kind == ow::symbol_kind::data) {
      synth_kind sk = synth_kind::none;
      std::string sec_name;
      if (is_known_synth_data(gs.name, sk, sec_name)) {
        if ((sk == synth_kind::section_start || sk == synth_kind::section_stop) &&
            !all_segment_names.contains(sec_name)) {
          continue;  // Only synthesize __start_<sec>/__stop_<sec> if a segment with that name exists.
        }
        gs.synth = sk;
        gs.synth_section_name = std::move(sec_name);
      }
    }
  }

  // Helper to ensure a synthesized symbol exists when requested explicitly by opts.exports or opts.entry.
  auto find_or_synthesize_root = [&](std::string_view name) -> std::optional<std::uint32_t> {
    if (auto it = global_by_name.find(name); it != global_by_name.end()) return it->second;
    synth_kind sk = synth_kind::none;
    std::string sec_name;
    if (name == "__wasm_call_ctors") {
      const auto gid = static_cast<std::uint32_t>(global_syms.size());
      global_by_name.emplace(std::string(name), gid);
      global_symbol gs;
      gs.name = std::string(name);
      gs.kind = ow::symbol_kind::function;
      gs.state = sym_state::undef_strong;
      gs.synth = synth_kind::call_ctors;
      global_syms.push_back(std::move(gs));
      return gid;
    }
    if (is_known_synth_global(name, sk)) {
      const auto gid = static_cast<std::uint32_t>(global_syms.size());
      global_by_name.emplace(std::string(name), gid);
      global_symbol gs;
      gs.name = std::string(name);
      gs.kind = ow::symbol_kind::global;
      gs.state = sym_state::undef_strong;
      gs.synth = sk;
      gs.glob_type = {addr_val_type, sk == synth_kind::stack_pointer};
      global_syms.push_back(std::move(gs));
      return gid;
    }
    if (name == "__indirect_function_table") {
      const auto gid = static_cast<std::uint32_t>(global_syms.size());
      global_by_name.emplace(std::string(name), gid);
      global_symbol gs;
      gs.name = std::string(name);
      gs.kind = ow::symbol_kind::table;
      gs.state = sym_state::undef_strong;
      gs.synth = synth_kind::indirect_table;
      gs.tab_type = {ow::val_type::funcref(), is_64 ? ow::limits::make_64(1) : ow::limits::make_32(1), std::nullopt};
      global_syms.push_back(std::move(gs));
      return gid;
    }
    if (is_known_synth_data(name, sk, sec_name)) {
      if ((sk == synth_kind::section_start || sk == synth_kind::section_stop) &&
          !all_segment_names.contains(sec_name))
        return std::nullopt;
      const auto gid = static_cast<std::uint32_t>(global_syms.size());
      global_by_name.emplace(std::string(name), gid);
      global_symbol gs;
      gs.name = std::string(name);
      gs.kind = ow::symbol_kind::data;
      gs.state = sym_state::undef_strong;
      gs.synth = sk;
      gs.synth_section_name = std::move(sec_name);
      global_syms.push_back(std::move(gs));
      return gid;
    }
    return std::nullopt;
  };

  // Validate entry and explicit export roots up front.
  std::optional<std::uint32_t> entry_gid;
  if (!opts.no_entry) {
    entry_gid = find_or_synthesize_root(opts.entry);
    if (!entry_gid) return std::unexpected(std::format("undefined entry symbol '{}'", opts.entry));
    const auto& eg = global_syms[*entry_gid];
    if (eg.kind != ow::symbol_kind::function)
      return std::unexpected(std::format("entry symbol '{}' is not a function", opts.entry));
    if (eg.state < sym_state::defined_weak && eg.synth != synth_kind::call_ctors)
      return std::unexpected(std::format("undefined entry symbol '{}'", opts.entry));
  }

  std::vector<std::uint32_t> explicit_export_gids;
  explicit_export_gids.reserve(opts.exports.size());
  for (const std::string& exp_name : opts.exports) {
    auto gid = find_or_synthesize_root(exp_name);
    if (!gid) return std::unexpected(std::format("undefined exported symbol '{}'", exp_name));
    explicit_export_gids.push_back(*gid);
  }
  for (const std::string& exp_name : opts.export_if_defined) {
    auto gid = find_or_synthesize_root(exp_name);
    if (!gid) continue;
    const auto& gs = global_syms[*gid];
    if (gs.state >= sym_state::defined_common || gs.synth != synth_kind::none)
      explicit_export_gids.push_back(*gid);
  }

  // Phase 5: Reachability / GC (BFS).
  enum class work_kind : std::uint8_t { func, seg, glob, tag, tab };
  struct work_item {
    work_kind kind;
    std::uint32_t oi;
    std::uint32_t idx;
  };
  std::vector<work_item> worklist;
  std::size_t work_head = 0;

  bool need_indirect_table = opts.export_table;
  bool need_stack_pointer = false;
  bool need_memory_base = false;
  bool need_table_base = false;
  bool need_tls_base = false;
  bool need_tls_size = false;
  bool need_tls_align = false;
  bool call_ctors_live = false;

  auto mark_func = [&](std::uint32_t oi, std::uint32_t d) {
    if (!inputs[oi].comdat_discarded.func[d] && !inputs[oi].func_live[d]) {
      inputs[oi].func_live[d] = true;
      inputs[oi].object_live = true;
      worklist.push_back({work_kind::func, oi, d});
    }
  };
  auto mark_seg = [&](std::uint32_t oi, std::uint32_t s) {
    if (!inputs[oi].comdat_discarded.data[s] && !inputs[oi].seg_live[s]) {
      inputs[oi].seg_live[s] = true;
      inputs[oi].object_live = true;
      worklist.push_back({work_kind::seg, oi, s});
    }
  };
  auto mark_glob = [&](std::uint32_t oi, std::uint32_t g) {
    if (!inputs[oi].comdat_discarded.global[g] && !inputs[oi].glob_live[g]) {
      inputs[oi].glob_live[g] = true;
      inputs[oi].object_live = true;
      worklist.push_back({work_kind::glob, oi, g});
    }
  };
  auto mark_tag = [&](std::uint32_t oi, std::uint32_t t) {
    if (!inputs[oi].comdat_discarded.tag[t] && !inputs[oi].tag_live[t]) {
      inputs[oi].tag_live[t] = true;
      inputs[oi].object_live = true;
      worklist.push_back({work_kind::tag, oi, t});
    }
  };
  auto mark_tab = [&](std::uint32_t oi, std::uint32_t tb) {
    if (!inputs[oi].comdat_discarded.table[tb] && !inputs[oi].tab_live[tb]) {
      inputs[oi].tab_live[tb] = true;
      inputs[oi].object_live = true;
      worklist.push_back({work_kind::tab, oi, tb});
    }
  };

  auto mark_local_sym = [&](std::uint32_t oi, std::uint32_t si) -> std::expected<void, std::string> {
    const input_object& in = inputs[oi];
    const auto& sym = in.mod->linking->symbols[si];
    if (in.sym_comdat_discarded[si])
      return obj_err(*in.obj, "live reference to local symbol in discarded COMDAT group");
    if (sym.is_absolute() || sym.is_common() || sym.is_undefined() || sym.kind == ow::symbol_kind::section)
      return {};
    switch (sym.kind) {
      case ow::symbol_kind::function:
        if (sym.index < in.ic.funcs.size() || sym.index - in.ic.funcs.size() >= in.mod->functions.size())
          return obj_err(*in.obj, "local function symbol index out of range");
        mark_func(oi, sym.index - static_cast<std::uint32_t>(in.ic.funcs.size()));
        break;
      case ow::symbol_kind::data:
        if (sym.segment >= in.mod->data.size()) return obj_err(*in.obj, "local data symbol segment out of range");
        mark_seg(oi, sym.segment);
        break;
      case ow::symbol_kind::global:
        if (sym.index < in.ic.globals.size() || sym.index - in.ic.globals.size() >= in.mod->globals.size())
          return obj_err(*in.obj, "local global symbol index out of range");
        mark_glob(oi, sym.index - static_cast<std::uint32_t>(in.ic.globals.size()));
        break;
      case ow::symbol_kind::event:
        if (sym.index < in.ic.tags.size() || sym.index - in.ic.tags.size() >= in.mod->tags.size())
          return obj_err(*in.obj, "local event symbol index out of range");
        mark_tag(oi, sym.index - static_cast<std::uint32_t>(in.ic.tags.size()));
        break;
      case ow::symbol_kind::table:
        if (sym.index < in.ic.tables.size() || sym.index - in.ic.tables.size() >= in.mod->tables.size())
          return obj_err(*in.obj, "local table symbol index out of range");
        mark_tab(oi, sym.index - static_cast<std::uint32_t>(in.ic.tables.size()));
        break;
      case ow::symbol_kind::section: break;
    }
    return {};
  };

  std::function<std::expected<void, std::string>(std::uint32_t)> mark_global;
  const auto mark_reference = [&](std::uint32_t gid, std::uint32_t oi, std::uint32_t si) {
    auto& symbol = global_syms[gid];
    if (symbol.state == sym_state::undef_strong && symbol.referencing_obj == none_idx &&
        !inputs[oi].mod->linking->symbols[si].is_weak())
      symbol.referencing_obj = oi;
    return mark_global(gid);
  };

  auto enqueue_retained_for_live = [&]() -> std::expected<void, std::string> {
    for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
      input_object& in = inputs[oi];
      if (!in.object_live || in.retained_enqueued) continue;
      in.retained_enqueued = true;
      const ow::module& m = *in.mod;
      for (std::uint32_t si = 0; si < m.linking->symbols.size(); ++si) {
        const auto& sym = m.linking->symbols[si];
        if (in.sym_comdat_discarded[si]) continue;
        if (!sym.is_undefined() && sym.is_no_strip()) {
          if (in.sym_to_global[si] != none_idx) {
            const auto& gs = global_syms[in.sym_to_global[si]];
            if (gs.def_obj == oi && gs.def_sym == si) {
              if (auto r = mark_global(in.sym_to_global[si]); !r) return r;
            }
          } else {
            if (auto r = mark_local_sym(oi, si); !r) return r;
          }
        }
      }
      for (std::uint32_t s = 0; s < m.linking->segments.size(); ++s) {
        if ((m.linking->segments[s].flags & ow::segment_flags::retain) != 0) mark_seg(oi, s);
      }
    }
    return {};
  };

  auto enqueue_init_funcs = [&]() -> std::expected<void, std::string> {
    for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
      input_object& in = inputs[oi];
      if (!in.object_live || in.init_funcs_enqueued) continue;
      in.init_funcs_enqueued = true;
      for (const auto& init : in.mod->linking->init_funcs) {
        if (init.symbol_index >= in.mod->linking->symbols.size())
          return obj_err(*in.obj, "WASM_INIT_FUNCS symbol index out of range");
        if (in.sym_comdat_discarded[init.symbol_index]) continue;
        const std::uint32_t gid = in.sym_to_global[init.symbol_index];
        if (gid != none_idx) {
          if (auto r = mark_reference(gid, oi, init.symbol_index); !r) return r;
        } else {
          if (auto r = mark_local_sym(oi, init.symbol_index); !r) return r;
        }
      }
    }
    return {};
  };

  mark_global = [&](std::uint32_t gid) -> std::expected<void, std::string> {
    global_symbol& gs = global_syms[gid];
    if (gs.live) return {};
    gs.live = true;

    if (gs.state >= sym_state::defined_weak) {
      const input_object& def_in = inputs[gs.def_obj];
      const auto& sym = def_in.mod->linking->symbols[gs.def_sym];
      if (!sym.is_absolute()) {
        switch (gs.kind) {
          case ow::symbol_kind::function:
            mark_func(gs.def_obj, sym.index - static_cast<std::uint32_t>(def_in.ic.funcs.size()));
            break;
          case ow::symbol_kind::data: mark_seg(gs.def_obj, sym.segment); break;
          case ow::symbol_kind::global:
            mark_glob(gs.def_obj, sym.index - static_cast<std::uint32_t>(def_in.ic.globals.size()));
            break;
          case ow::symbol_kind::event:
            mark_tag(gs.def_obj, sym.index - static_cast<std::uint32_t>(def_in.ic.tags.size()));
            break;
          case ow::symbol_kind::table:
            mark_tab(gs.def_obj, sym.index - static_cast<std::uint32_t>(def_in.ic.tables.size()));
            break;
          case ow::symbol_kind::section: break;
        }
      }
      return {};
    }

    switch (gs.synth) {
      case synth_kind::stack_pointer: need_stack_pointer = true; break;
      case synth_kind::memory_base: need_memory_base = true; break;
      case synth_kind::table_base: need_table_base = true; break;
      case synth_kind::tls_base: need_tls_base = true; break;
      case synth_kind::tls_size: need_tls_size = true; break;
      case synth_kind::tls_align: need_tls_align = true; break;
      case synth_kind::indirect_table: need_indirect_table = true; break;
      case synth_kind::call_ctors:
        call_ctors_live = true;
        if (auto r = enqueue_init_funcs(); !r) return r;
        break;
      case synth_kind::section_start:
      case synth_kind::section_stop:
        for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
          const auto& segs = inputs[oi].mod->linking->segments;
          for (std::uint32_t s = 0; s < segs.size(); ++s) {
            if (segs[s].name == gs.synth_section_name) mark_seg(oi, s);
          }
        }
        break;
      default: break;
    }
    return {};
  };

  auto visit_relocs = [&](std::uint32_t oi, std::span<const mapped_reloc> relocs) -> std::expected<void, std::string> {
    const input_object& in = inputs[oi];
    for (const auto& mr : relocs) {
      const auto& r = mr.reloc;
      if (r.type == ow::reloc_type::type_index_leb) {
        // call_indirect references a type index; ensure indirect table exists if object imports/uses table 0.
        need_indirect_table = true;
        continue;
      }
      const std::uint32_t gid = in.sym_to_global[r.index];
      if (is_table_index_reloc(r.type)) need_indirect_table = true;
      if (is_global_index_reloc(r.type)) {
        const ow::symbol_kind sk =
            (gid != none_idx) ? global_syms[gid].kind : in.mod->linking->symbols[r.index].kind;
        if (sk == ow::symbol_kind::function) need_indirect_table = true;
      }
      if (gid != none_idx) {
        if (auto res = mark_reference(gid, oi, r.index); !res) return res;
        if ((r.type == ow::reloc_type::function_index_leb || r.type == ow::reloc_type::function_index_i32) &&
            global_syms[gid].kind == ow::symbol_kind::function &&
            global_syms[gid].state == sym_state::undef_weak && global_syms[gid].synth == synth_kind::none) {
          global_syms[gid].needs_weak_undef_stub = true;
        }
      } else {
        if (auto res = mark_local_sym(oi, r.index); !res) return res;
      }
    }
    return {};
  };

  auto visit_init_expr = [&](std::uint32_t oi, std::span<const std::uint8_t> expr) -> std::expected<void, std::string> {
    const input_object& in = inputs[oi];
    auto res = walk_const_expr(
        expr, false,
        [&](std::uint32_t gidx) -> std::expected<std::uint32_t, std::string> {
          if (gidx < in.ic.globals.size()) {
            const std::uint32_t si = in.imp_global_to_sym[gidx];
            if (si != none_idx && in.sym_to_global[si] != none_idx) {
              if (auto r = mark_reference(in.sym_to_global[si], oi, si); !r) return std::unexpected(std::move(r.error()));
            }
          } else {
            const std::uint32_t def = gidx - static_cast<std::uint32_t>(in.ic.globals.size());
            if (def >= in.mod->globals.size())
              return std::unexpected("global.get index out of range in init expression");
            const std::uint32_t si = in.def_global_to_sym[def];
            if (si != none_idx && in.sym_to_global[si] != none_idx) {
              if (auto r = mark_reference(in.sym_to_global[si], oi, si); !r) return std::unexpected(std::move(r.error()));
            } else {
              if (in.comdat_discarded.global[def])
                return std::unexpected("live init_expr global.get references discarded COMDAT global");
              mark_glob(oi, def);
            }
          }
          return 0u;
        },
        [&](std::uint32_t fidx) -> std::expected<std::uint32_t, std::string> {
          auto mark_func_gid = [&](std::uint32_t gid, std::uint32_t si) -> std::expected<void, std::string> {
            if (auto r = mark_reference(gid, oi, si); !r) return r;
            if (global_syms[gid].kind == ow::symbol_kind::function &&
                global_syms[gid].state == sym_state::undef_weak && global_syms[gid].synth == synth_kind::none) {
              global_syms[gid].needs_weak_undef_stub = true;
            }
            return {};
          };
          if (fidx < in.ic.funcs.size()) {
            const std::uint32_t si = in.imp_func_to_sym[fidx];
            if (si != none_idx && in.sym_to_global[si] != none_idx) {
              if (auto r = mark_func_gid(in.sym_to_global[si], si); !r) return std::unexpected(std::move(r.error()));
            }
          } else {
            const std::uint32_t def = fidx - static_cast<std::uint32_t>(in.ic.funcs.size());
            if (def >= in.mod->functions.size())
              return std::unexpected("ref.func index out of range in init expression");
            const std::uint32_t si = in.def_func_to_sym[def];
            if (si != none_idx && in.sym_to_global[si] != none_idx) {
              if (auto r = mark_func_gid(in.sym_to_global[si], si); !r) return std::unexpected(std::move(r.error()));
            } else {
              if (in.comdat_discarded.func[def])
                return std::unexpected("live init_expr ref.func references discarded COMDAT function");
              mark_func(oi, def);
            }
          }
          return 0u;
        });
    if (!res) return obj_err(*in.obj, res.error());
    return {};
  };

  // Seed GC roots.
  if (entry_gid) {
    if (auto r = mark_global(*entry_gid); !r) return std::unexpected(std::move(r.error()));
  }
  for (std::uint32_t gid : explicit_export_gids) {
    if (auto r = mark_global(gid); !r) return std::unexpected(std::move(r.error()));
  }
  for (const std::string& uname : opts.undefined) {
    if (auto it = global_by_name.find(uname); it != global_by_name.end()) {
      const auto& gs = global_syms[it->second];
      if (gs.state >= sym_state::defined_common || gs.synth != synth_kind::none) {
        if (auto r = mark_global(it->second); !r) return std::unexpected(std::move(r.error()));
      }
    }
  }
  if (opts.export_all) {
    for (std::uint32_t gid = 0; gid < global_syms.size(); ++gid) {
      if (global_syms[gid].state >= sym_state::defined_common) {
        if (auto r = mark_global(gid); !r) return std::unexpected(std::move(r.error()));
      }
    }
    if (auto cgid = find_or_synthesize_root("__wasm_call_ctors")) {
      if (auto r = mark_global(*cgid); !r) return std::unexpected(std::move(r.error()));
    }
  }
  if (opts.export_dynamic) {
    for (std::uint32_t gid = 0; gid < global_syms.size(); ++gid) {
      const auto& gs = global_syms[gid];
      if (!gs.hidden && gs.state >= sym_state::defined_common) {
        if (auto r = mark_global(gid); !r) return std::unexpected(std::move(r.error()));
      }
    }
  }
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    for (std::uint32_t si = 0; si < m.linking->symbols.size(); ++si) {
      const auto& sym = m.linking->symbols[si];
      if (in.sym_comdat_discarded[si]) continue;
      if (!sym.is_undefined() && sym.is_exported()) {
        if (in.sym_to_global[si] != none_idx) {
          const auto& gs = global_syms[in.sym_to_global[si]];
          if (gs.def_obj == oi && gs.def_sym == si) {
            if (auto r = mark_global(in.sym_to_global[si]); !r) return std::unexpected(std::move(r.error()));
          }
        } else {
          if (auto r = mark_local_sym(oi, si); !r) return std::unexpected(std::move(r.error()));
        }
      }
    }
    if (!opts.gc_sections) {
      inputs[oi].object_live = true;
      for (std::uint32_t d = 0; d < m.functions.size(); ++d) mark_func(oi, d);
      for (std::uint32_t s = 0; s < m.data.size(); ++s) mark_seg(oi, s);
      for (std::uint32_t g = 0; g < m.globals.size(); ++g) mark_glob(oi, g);
      for (std::uint32_t t = 0; t < m.tags.size(); ++t) mark_tag(oi, t);
      for (std::uint32_t tb = 0; tb < m.tables.size(); ++tb) mark_tab(oi, tb);
    }
  }
  if (auto r = enqueue_retained_for_live(); !r) return std::unexpected(std::move(r.error()));
  if (!opts.gc_sections) {
    for (std::uint32_t gid = 0; gid < global_syms.size(); ++gid) {
      if (global_syms[gid].state >= sym_state::defined_common) {
        if (auto r = mark_global(gid); !r) return std::unexpected(std::move(r.error()));
      }
    }
    if (auto r = enqueue_init_funcs(); !r) return std::unexpected(std::move(r.error()));
  }

  // Run BFS worklist (repeating until no newly live archive object adds retained chunks or WASM_INIT_FUNCS).
  auto drain_worklist = [&]() -> std::expected<void, std::string> {
    while (true) {
      while (work_head < worklist.size()) {
        const work_item w = worklist[work_head++];
        switch (w.kind) {
          case work_kind::func: {
            if (auto r = visit_relocs(w.oi, inputs[w.oi].code_relocs[w.idx]); !r)
              return std::unexpected(std::move(r.error()));
            if (inputs[w.oi].has_passive_data || inputs[w.oi].mod->data_count.has_value()) {
              const input_object& in = inputs[w.oi];
              auto scan = scan_or_rewrite_passive_data_refs(
                  in.mod->code[w.idx].expr, false,
                  [&](std::uint32_t data_idx) -> std::expected<std::uint32_t, std::string> {
                    if (data_idx >= in.mod->data.size())
                      return std::unexpected("memory.init/data.drop data segment index out of range");
                    if (in.comdat_discarded.data[data_idx])
                      return std::unexpected("live passive data instruction references discarded COMDAT segment");
                    if (in.mod->data[data_idx].mode != ow::data_mode::passive)
                      return std::unexpected("memory.init/data.drop targeting non-passive data segment is not supported");
                    mark_seg(w.oi, data_idx);
                    return data_idx;
                  });
              if (!scan) return obj_err(*in.obj, scan.error());
            }
            break;
          }
          case work_kind::seg:
            if (auto r = visit_relocs(w.oi, inputs[w.oi].data_relocs[w.idx]); !r)
              return std::unexpected(std::move(r.error()));
            break;
          case work_kind::glob:
            if (auto r = visit_init_expr(w.oi, inputs[w.oi].mod->globals[w.idx].init_expr); !r)
              return std::unexpected(std::move(r.error()));
            break;
          case work_kind::tab:
            if (const auto& ie = inputs[w.oi].mod->tables[w.idx].init_expr) {
              if (auto r = visit_init_expr(w.oi, *ie); !r) return std::unexpected(std::move(r.error()));
            }
            break;
          case work_kind::tag: break;
        }
      }
      const std::size_t before = worklist.size();
      if (auto r = enqueue_retained_for_live(); !r) return std::unexpected(std::move(r.error()));
      if (call_ctors_live) {
        if (auto r = enqueue_init_funcs(); !r) return std::unexpected(std::move(r.error()));
      }
      if (worklist.size() == before) break;
    }
    return {};
  };
  if (auto r = drain_worklist(); !r) return std::unexpected(std::move(r.error()));

  // WebAssembly Tool Conventions command-export wrapper: when non-COMDAT-discarded WASM_INIT_FUNCS
  // exist in live objects alongside exported functions and __wasm_call_ctors is not explicitly
  // referenced or exported, synthesize __wasm_call_ctors, mark constructors and their dependencies
  // live, and wrap each exported function entry so internal and indirect calls remain unwrapped.
  bool auto_wrap_ctor_exports = false;
  bool call_ctors_explicit = call_ctors_live;
  if (!call_ctors_explicit) {
    if (auto it = global_by_name.find("__wasm_call_ctors"); it != global_by_name.end()) {
      if (global_syms[it->second].live) call_ctors_explicit = true;
    }
  }
  if (!call_ctors_explicit) {
    bool has_live_init_funcs = false;
    for (const auto& in : inputs) {
      if (!in.object_live) continue;
      for (const auto& init : in.mod->linking->init_funcs) {
        if (!in.sym_comdat_discarded[init.symbol_index]) {
          has_live_init_funcs = true;
          break;
        }
      }
      if (has_live_init_funcs) break;
    }
    if (has_live_init_funcs) {
      bool has_exported_func = false;
      if (entry_gid && global_syms[*entry_gid].live &&
          global_syms[*entry_gid].kind == ow::symbol_kind::function) {
        has_exported_func = true;
      }
      for (std::uint32_t gid : explicit_export_gids) {
        if (global_syms[gid].live && global_syms[gid].kind == ow::symbol_kind::function) {
          has_exported_func = true;
          break;
        }
      }
      if (!has_exported_func) {
        for (const auto& gs : global_syms) {
          if (!gs.live || gs.kind != ow::symbol_kind::function) continue;
          if (gs.exported || (opts.export_all && gs.state >= sym_state::defined_common) ||
              (opts.export_dynamic && !gs.hidden && gs.state >= sym_state::defined_common)) {
            has_exported_func = true;
            break;
          }
        }
      }
      if (!has_exported_func) {
        for (const auto& in : inputs) {
          for (std::uint32_t si = 0; si < in.mod->linking->symbols.size(); ++si) {
            const auto& sym = in.mod->linking->symbols[si];
            if (!sym.is_local() || !sym.is_exported() || in.sym_comdat_discarded[si]) continue;
            if (sym.kind == ow::symbol_kind::function && sym.index >= in.ic.funcs.size() &&
                !ow::symbol_display_name(*in.mod, sym).empty() &&
                in.func_live[sym.index - in.ic.funcs.size()]) {
              has_exported_func = true;
              break;
            }
          }
          if (has_exported_func) break;
        }
      }
      if (has_exported_func) {
        auto_wrap_ctor_exports = true;
        call_ctors_live = true;
        if (auto r = enqueue_init_funcs(); !r) return std::unexpected(std::move(r.error()));
        if (auto r = drain_worklist(); !r) return std::unexpected(std::move(r.error()));
      }
    }
  }

  // Phase 6: Check unresolved strong undefined symbols and classify live host imports.
  std::set<std::string_view> allow_undef_set;
  for (const auto& s : opts.allow_undefined_symbols) allow_undef_set.insert(s);
  const auto undefined = [&](const global_symbol& symbol) {
    const std::string object = symbol.referencing_obj == none_idx ? std::string{} : inputs[symbol.referencing_obj].obj->name;
    return std::unexpected(ycxx::link::error{std::format("undefined symbol: '{}'", symbol.name),
                                            ycxx::link::undefined_symbol{symbol.name, object, objects.front().arch}});
  };

  for (auto& gs : global_syms) {
    if (!gs.live) continue;
    if (gs.state >= sym_state::defined_common || gs.synth != synth_kind::none) continue;
    if (gs.state == sym_state::undef_weak) continue;

    // Live strong undefined non-synthesized symbol.
    if (gs.kind == ow::symbol_kind::data)
      return undefined(gs);

    const bool allow_host_import =
        (gs.has_import_info && (gs.import_module != "env" || gs.has_explicit_name)) || opts.allow_undefined ||
        allow_undef_set.contains(gs.name);
    if (!allow_host_import)
      return undefined(gs);
    gs.is_host_import = true;
  }

  // Phase 7: Linear memory layout.
  struct seg_ref {
    std::uint32_t oi = 0;
    std::uint32_t s = 0;
    std::uint64_t align = 1;
    std::string name;
  };
  std::vector<seg_ref> rodata_segs, data_segs, tdata_segs, tbss_segs, bss_segs, passive_segs;
  std::uint64_t max_tls_align = 1;

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.seg_vaddr.assign(m.data.size(), 0);
    in.seg_tls_offset.assign(m.data.size(), 0);
    in.seg_is_tls.assign(m.data.size(), false);
    in.seg_is_zero_omitted.assign(m.data.size(), false);
    in.seg_out_data_idx.assign(m.data.size(), none_idx);
    in.seg_patched_bytes.resize(m.data.size());

    for (std::uint32_t s = 0; s < m.data.size(); ++s) {
      if (!in.seg_live[s]) continue;
      const auto& dseg = m.data[s];
      std::string sname;
      std::uint32_t align_log2 = 0;
      std::uint32_t sflags = 0;
      if (s < m.linking->segments.size()) {
        sname = m.linking->segments[s].name;
        align_log2 = m.linking->segments[s].alignment_log2;
        sflags = m.linking->segments[s].flags;
      }
      if (align_log2 >= (is_64 ? 64u : 32u))
        return obj_err(*in.obj, "WebAssembly segment alignment exceeds address width");
      const std::uint64_t align = std::uint64_t{1} << align_log2;
      seg_ref ref{oi, s, align, sname};

      if (dseg.mode == ow::data_mode::passive) {
        in.seg_patched_bytes[s] = dseg.bytes;
        passive_segs.push_back(std::move(ref));
        continue;
      }

      const bool is_tls =
          (sflags & ow::segment_flags::tls) != 0 || sname.starts_with(".tdata") || sname.starts_with(".tbss");
      const bool all_zero = std::ranges::all_of(dseg.bytes, [](std::uint8_t b) { return b == 0; });
      const bool has_relocs = !in.data_relocs[s].empty();

      if (is_tls) {
        in.seg_is_tls[s] = true;
        max_tls_align = std::max(max_tls_align, align);
        if (sname.starts_with(".tbss") && all_zero && !has_relocs) {
          in.seg_is_zero_omitted[s] = true;
          tbss_segs.push_back(std::move(ref));
        } else {
          in.seg_patched_bytes[s] = dseg.bytes;
          tdata_segs.push_back(std::move(ref));
        }
      } else if (sname.starts_with(".bss") && all_zero && !has_relocs) {
        in.seg_is_zero_omitted[s] = true;
        bss_segs.push_back(std::move(ref));
      } else if (sname.starts_with(".rodata")) {
        in.seg_patched_bytes[s] = dseg.bytes;
        rodata_segs.push_back(std::move(ref));
      } else {
        in.seg_patched_bytes[s] = dseg.bytes;
        data_segs.push_back(std::move(ref));
      }
    }
  }

  // Collect custom segment names referenced by live __start_<sec> / __stop_<sec> so they are placed contiguously.
  std::set<std::string, std::less<>> bounded_section_names;
  for (const auto& gs : global_syms) {
    if (gs.live && (gs.synth == synth_kind::section_start || gs.synth == synth_kind::section_stop))
      bounded_section_names.insert(gs.synth_section_name);
  }
  if (!bounded_section_names.empty()) {
    std::map<std::string, std::vector<seg_ref>, std::less<>> grouped_custom_segs;
    std::map<std::string, std::vector<seg_ref>, std::less<>> grouped_tls_segs;
    auto extract_bounded = [&](std::vector<seg_ref>& vec,
                               std::map<std::string, std::vector<seg_ref>, std::less<>>& groups) {
      std::vector<seg_ref> kept;
      kept.reserve(vec.size());
      for (auto& sr : vec) {
        if (bounded_section_names.contains(sr.name))
          groups[sr.name].push_back(std::move(sr));
        else
          kept.push_back(std::move(sr));
      }
      vec = std::move(kept);
    };
    extract_bounded(rodata_segs, grouped_custom_segs);
    extract_bounded(data_segs, grouped_custom_segs);
    extract_bounded(bss_segs, grouped_custom_segs);
    for (auto& [_, group] : grouped_custom_segs) {
      const bool all_zero_omitted = std::ranges::all_of(
          group, [&](const seg_ref& sr) { return inputs[sr.oi].seg_is_zero_omitted[sr.s]; });
      auto& target = all_zero_omitted ? bss_segs : data_segs;
      for (auto& sr : group) target.push_back(std::move(sr));
    }
    extract_bounded(tdata_segs, grouped_tls_segs);
    extract_bounded(tbss_segs, grouped_tls_segs);
    for (auto& [_, group] : grouped_tls_segs) {
      const bool all_zero_omitted = std::ranges::all_of(
          group, [&](const seg_ref& sr) { return inputs[sr.oi].seg_is_zero_omitted[sr.s]; });
      auto& target = all_zero_omitted ? tbss_segs : tdata_segs;
      for (auto& sr : group) target.push_back(std::move(sr));
    }
  }

  const std::uint64_t max_addr_limit =
      is_64 ? std::numeric_limits<std::uint64_t>::max() : std::numeric_limits<std::uint32_t>::max();
  auto check_addr = [&](std::uint64_t addr) -> std::expected<void, std::string> {
    if (addr > max_addr_limit)
      return std::unexpected("WebAssembly linear memory layout exceeds 32-bit address space");
    return {};
  };

  auto stack_size_aligned_v = align_up(opts.stack_size, 16);
  if (!stack_size_aligned_v) return std::unexpected(std::move(stack_size_aligned_v.error()));
  const std::uint64_t stack_size_aligned = *stack_size_aligned_v;
  if (auto r = check_addr(stack_size_aligned); !r) return std::unexpected(std::move(r.error()));

  std::uint64_t stack_low = 0;
  std::uint64_t stack_high = 0;
  std::uint64_t global_base = 0;
  if (opts.stack_first) {
    stack_low = 0;
    stack_high = stack_size_aligned;
    global_base = (stack_size_aligned > 0) ? std::max(stack_high, opts.global_base)
                                           : std::max<std::uint64_t>(16, opts.global_base);
  } else {
    global_base = opts.global_base;
  }
  if (auto r = check_addr(global_base); !r) return std::unexpected(std::move(r.error()));

  std::uint64_t cursor = global_base;
  std::map<std::string, std::pair<std::uint64_t, std::uint64_t>, std::less<>> section_bounds;

  auto place_seg_list = [&](const std::vector<seg_ref>& list,
                            std::optional<std::uint64_t> tls_origin) -> std::expected<void, std::string> {
    for (const auto& sr : list) {
      auto aligned = align_up(cursor, sr.align);
      if (!aligned) return std::unexpected(std::move(aligned.error()));
      cursor = *aligned;
      const std::uint64_t seg_size = inputs[sr.oi].mod->data[sr.s].bytes.size();
      if (cursor > max_addr_limit || seg_size > max_addr_limit - cursor)
        return std::unexpected("WebAssembly linear memory layout overflow");
      inputs[sr.oi].seg_vaddr[sr.s] = cursor;
      if (tls_origin) inputs[sr.oi].seg_tls_offset[sr.s] = cursor - *tls_origin;
      if (!sr.name.empty()) {
        auto [it, inserted] = section_bounds.try_emplace(sr.name, cursor, cursor + seg_size);
        if (!inserted) {
          it->second.first = std::min(it->second.first, cursor);
          it->second.second = std::max(it->second.second, cursor + seg_size);
        }
      }
      cursor += seg_size;
    }
    return {};
  };

  if (auto r = place_seg_list(rodata_segs, std::nullopt); !r) return std::unexpected(std::move(r.error()));
  if (auto r = place_seg_list(data_segs, std::nullopt); !r) return std::unexpected(std::move(r.error()));

  std::uint64_t tls_base = cursor;
  std::uint64_t tls_size = 0;
  std::uint64_t tls_align = 1;
  if (!tdata_segs.empty() || !tbss_segs.empty() || need_tls_base || need_tls_size || need_tls_align) {
    tls_align = max_tls_align;
    auto aligned = align_up(cursor, tls_align);
    if (!aligned) return std::unexpected(std::move(aligned.error()));
    cursor = *aligned;
    if (auto r = check_addr(cursor); !r) return std::unexpected(std::move(r.error()));
    tls_base = cursor;
    if (auto r = place_seg_list(tdata_segs, tls_base); !r) return std::unexpected(std::move(r.error()));
    if (auto r = place_seg_list(tbss_segs, tls_base); !r) return std::unexpected(std::move(r.error()));
    tls_size = cursor - tls_base;
  }

  if (auto r = place_seg_list(bss_segs, std::nullopt); !r) return std::unexpected(std::move(r.error()));

  // Place live COMMON symbols in deterministic global_syms order.
  for (auto& gs : global_syms) {
    if (!gs.live || gs.state != sym_state::defined_common) continue;
    if (gs.common_align_log2 >= (is_64 ? 64u : 32u))
      return std::unexpected("WebAssembly COMMON symbol alignment exceeds address width");
    const std::uint64_t align = std::uint64_t{1} << gs.common_align_log2;
    auto aligned = align_up(cursor, align);
    if (!aligned) return std::unexpected(std::move(aligned.error()));
    cursor = *aligned;
    if (cursor > max_addr_limit || gs.common_size > max_addr_limit - cursor)
      return std::unexpected("WebAssembly linear memory layout overflow");
    gs.common_vaddr = cursor;
    cursor += gs.common_size;
  }

  const std::uint64_t data_end = cursor;
  std::uint64_t heap_base = 0;
  if (opts.stack_first) {
    auto hb = align_up(data_end, 16);
    if (!hb) return std::unexpected(std::move(hb.error()));
    heap_base = *hb;
    if (auto r = check_addr(heap_base); !r) return std::unexpected(std::move(r.error()));
  } else {
    auto sl_v = align_up(data_end, 16);
    if (!sl_v) return std::unexpected(std::move(sl_v.error()));
    stack_low = *sl_v;
    if (stack_low > max_addr_limit || stack_size_aligned > max_addr_limit - stack_low)
      return std::unexpected("WebAssembly stack overflow");
    auto sh_v = align_up(stack_low + stack_size_aligned, 16);
    if (!sh_v) return std::unexpected(std::move(sh_v.error()));
    stack_high = *sh_v;
    if (auto r = check_addr(stack_high); !r) return std::unexpected(std::move(r.error()));
    heap_base = stack_high;
  }

  const std::uint64_t min_bytes = std::max(heap_base, opts.initial_memory);
  // Cap wasm32 at 65535 pages and wasm64 at (2^48 - 1) pages so heap_end = initial_pages * 65536
  // never wraps the target address type (uint32_t / uint64_t) to 0.
  const std::uint64_t max_pages_limit = is_64 ? ((std::uint64_t{1} << 48) - 1) : std::uint64_t{65535};
  const std::uint64_t initial_pages =
      (min_bytes == 0) ? 1ULL : (((min_bytes - 1) / wasm_page_size) + 1ULL);
  if (initial_pages > max_pages_limit)
    return std::unexpected("initial WebAssembly memory exceeds architecture page limit");
  std::optional<std::uint64_t> max_pages;
  if (opts.max_memory) {
    const std::uint64_t mp = *opts.max_memory / wasm_page_size;
    if (mp < initial_pages) return std::unexpected("max_memory is smaller than required initial memory");
    if (mp > max_pages_limit) return std::unexpected("max_memory exceeds architecture page limit");
    max_pages = mp;
  }
  const std::uint64_t heap_end = initial_pages * wasm_page_size;
  const std::uint64_t dso_handle = global_base;
  const std::uint64_t first_page_end = wasm_page_size;
  const std::uint64_t memory_base_val = 0;
  const std::uint64_t table_base_val = first_table_slot;

  // Helper for synthesized data symbol addresses.
  auto synth_data_addr = [&](const global_symbol& gs) -> std::uint64_t {
    switch (gs.synth) {
      case synth_kind::stack_low: return stack_low;
      case synth_kind::stack_high: return stack_high;
      case synth_kind::global_base: return global_base;
      case synth_kind::data_end: return data_end;
      case synth_kind::heap_base: return heap_base;
      case synth_kind::heap_end: return heap_end;
      case synth_kind::first_page_end: return first_page_end;
      case synth_kind::dso_handle: return dso_handle;
      case synth_kind::section_start:
        if (auto it = section_bounds.find(gs.synth_section_name); it != section_bounds.end())
          return it->second.first;
        return data_end;
      case synth_kind::section_stop:
        if (auto it = section_bounds.find(gs.synth_section_name); it != section_bounds.end())
          return it->second.second;
        return data_end;
      default: return 0;
    }
  };

  // Phase 8: Build output module structure, deduplicate types, assign all output indices.
  ow::module out;
  auto intern_type = [&](const ow::func_type& ft) -> std::uint32_t {
    for (std::uint32_t i = 0; i < out.types.size(); ++i) {
      if (out.types[i] == ft) return i;
    }
    const auto idx = static_cast<std::uint32_t>(out.types.size());
    out.types.push_back(ft);
    return idx;
  };

  std::uint32_t next_func_idx = 0;
  std::uint32_t next_tab_idx = 0;
  std::uint32_t next_glob_idx = 0;
  std::uint32_t next_tag_idx = 0;

  // 8.1 Host imports (deterministic global_syms order).
  std::vector<bool> out_imported_glob_mutable;
  for (auto& gs : global_syms) {
    if (!gs.is_host_import) continue;
    ow::import_entry imp;
    imp.module_name = gs.import_module;
    imp.field_name = gs.import_field.empty() ? gs.name : gs.import_field;
    switch (gs.kind) {
      case ow::symbol_kind::function:
        imp.kind = ow::external_kind::func;
        imp.type_index = intern_type(gs.func_sig);
        gs.out_index = next_func_idx++;
        break;
      case ow::symbol_kind::global:
        imp.kind = ow::external_kind::global;
        imp.global = gs.glob_type;
        gs.out_index = next_glob_idx++;
        out_imported_glob_mutable.push_back(gs.glob_type.is_mutable);
        break;
      case ow::symbol_kind::table:
        imp.kind = ow::external_kind::table;
        imp.table = gs.tab_type;
        imp.table.init_expr = std::nullopt;
        gs.out_index = next_tab_idx++;
        break;
      case ow::symbol_kind::event:
        imp.kind = ow::external_kind::tag;
        imp.tag = {gs.tag_attr, intern_type(gs.func_sig)};
        gs.out_index = next_tag_idx++;
        break;
      case ow::symbol_kind::data:
      case ow::symbol_kind::section: continue;
    }
    out.imports.push_back(std::move(imp));
  }
  const std::uint32_t out_imported_funcs = next_func_idx;
  const std::uint32_t out_imported_globals = next_glob_idx;
  const std::uint32_t out_imported_tables = next_tab_idx;

  // 8.2 Defined functions (live input bodies + __wasm_call_ctors + weak-undefined stubs).
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.func_out_idx.assign(m.functions.size(), none_idx);
    in.func_out_def_idx.assign(m.functions.size(), none_idx);
    for (std::uint32_t d = 0; d < m.functions.size(); ++d) {
      if (!in.func_live[d]) continue;
      in.func_out_def_idx[d] = static_cast<std::uint32_t>(out.functions.size());
      in.func_out_idx[d] = next_func_idx++;
      out.functions.push_back(intern_type(m.types[m.functions[d]]));
      out.code.push_back(m.code[d]);
    }
  }

  std::uint32_t call_ctors_out_idx = none_idx;
  std::uint32_t call_ctors_def_idx = none_idx;
  if (call_ctors_live) {
    call_ctors_def_idx = static_cast<std::uint32_t>(out.functions.size());
    call_ctors_out_idx = next_func_idx++;
    out.functions.push_back(intern_type(ow::func_type{{}, {}}));
    out.code.push_back(ow::code_body{{}, {0x0B}});
  }

  for (auto& gs : global_syms) {
    if (!gs.needs_weak_undef_stub) continue;
    gs.out_index = next_func_idx++;
    out.functions.push_back(intern_type(gs.func_sig));
    out.code.push_back(ow::code_body{{}, {0x00, 0x0B}});  // unreachable; end
  }

  // 8.3 Memory.
  out.memories.push_back(is_64 ? ow::limits::make_64(initial_pages, max_pages)
                               : ow::limits::make_32(static_cast<std::uint32_t>(initial_pages),
                                                     max_pages
                                                         ? std::optional<std::uint32_t>{static_cast<std::uint32_t>(*max_pages)}
                                                         : std::nullopt));

  // 8.4 Tables (__indirect_function_table first among defined tables).
  std::uint32_t indirect_table_out_idx = none_idx;
  std::uint32_t indirect_table_def_idx = none_idx;
  if (need_indirect_table) {
    indirect_table_def_idx = static_cast<std::uint32_t>(out.tables.size());
    indirect_table_out_idx = next_tab_idx++;
    out.tables.push_back({ow::val_type::funcref(),
                          is_64 ? ow::limits::make_64(1) : ow::limits::make_32(1), std::nullopt});
  }
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.tab_out_idx.assign(m.tables.size(), none_idx);
    for (std::uint32_t tb = 0; tb < m.tables.size(); ++tb) {
      if (!in.tab_live[tb]) continue;
      in.tab_out_idx[tb] = next_tab_idx++;
      out.tables.push_back(m.tables[tb]);
    }
  }

  // 8.5 Tags.
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.tag_out_idx.assign(m.tags.size(), none_idx);
    for (std::uint32_t t = 0; t < m.tags.size(); ++t) {
      if (!in.tag_live[t]) continue;
      in.tag_out_idx[t] = next_tag_idx++;
      out.tags.push_back({m.tags[t].attribute, intern_type(m.types[m.tags[t].type_index])});
    }
  }

  // 8.6 Globals (synthesized globals first, then live defined globals).
  // In static non-shared-memory executables, __stack_pointer is mutable and all other
  // linker-synthesized globals (__memory_base, __table_base, __tls_base, __tls_size, __tls_align)
  // are deterministically immutable regardless of input object order.
  auto add_synth_global = [&](bool is_mut, std::uint64_t init_val) -> std::uint32_t {
    const std::uint32_t idx = next_glob_idx++;
    out.globals.push_back({{addr_val_type, is_mut}, make_const_addr_expr(is_64, init_val)});
    return idx;
  };

  std::uint32_t sp_glob_idx = none_idx;
  std::uint32_t mem_base_glob_idx = none_idx;
  std::uint32_t tab_base_glob_idx = none_idx;
  std::uint32_t tls_base_glob_idx = none_idx;
  std::uint32_t tls_size_glob_idx = none_idx;
  std::uint32_t tls_align_glob_idx = none_idx;

  if (need_stack_pointer) sp_glob_idx = add_synth_global(true, stack_high);
  if (need_memory_base) mem_base_glob_idx = add_synth_global(false, memory_base_val);
  if (need_table_base) tab_base_glob_idx = add_synth_global(false, table_base_val);
  if (need_tls_base) tls_base_glob_idx = add_synth_global(false, tls_base);
  if (need_tls_size) tls_size_glob_idx = add_synth_global(false, tls_size);
  if (need_tls_align) tls_align_glob_idx = add_synth_global(false, tls_align);

  // Topologically sort live defined globals on global.get dependencies so every referenced
  // defined global precedes its dependent, preserving deterministic (oi, g) order via min-heap Kahn's sort.
  struct live_glob_node {
    std::uint32_t oi = 0;
    std::uint32_t g = 0;
  };
  std::vector<live_glob_node> live_globs;
  std::vector<std::vector<std::uint32_t>> glob_node_id(inputs.size());
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.glob_out_idx.assign(m.globals.size(), none_idx);
    glob_node_id[oi].assign(m.globals.size(), none_idx);
    for (std::uint32_t g = 0; g < m.globals.size(); ++g) {
      if (!in.glob_live[g]) continue;
      glob_node_id[oi][g] = static_cast<std::uint32_t>(live_globs.size());
      live_globs.push_back({oi, g});
    }
  }

  std::vector<std::vector<std::uint32_t>> glob_adj(live_globs.size());
  std::vector<std::uint32_t> glob_indeg(live_globs.size(), 0);
  for (std::uint32_t k = 0; k < live_globs.size(); ++k) {
    const auto [oi, g] = live_globs[k];
    const input_object& in = inputs[oi];
    std::set<std::uint32_t> deps_for_k;

    auto resolve_dep_gid = [&](std::uint32_t gid) -> std::expected<void, std::string> {
      const global_symbol& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::global)
        return obj_err(*in.obj, std::format("expected global symbol for '{}'", gs.name));
      if (gs.is_host_import) {
        if (gs.glob_type.is_mutable)
          return obj_err(*in.obj, "global.get in constant init expression cannot reference mutable global");
        return {};
      }
      if (gs.synth != synth_kind::none) {
        if (gs.synth == synth_kind::stack_pointer)
          return obj_err(*in.obj, "global.get in constant init expression cannot reference mutable global");
        return {};
      }
      if (gs.state >= sym_state::defined_weak) {
        const input_object& def_in = inputs[gs.def_obj];
        const auto& def_sym = def_in.mod->linking->symbols[gs.def_sym];
        const std::uint32_t def_g = def_sym.index - static_cast<std::uint32_t>(def_in.ic.globals.size());
        if (def_in.mod->globals[def_g].type.is_mutable)
          return obj_err(*in.obj, "global.get in constant init expression cannot reference mutable global");
        const std::uint32_t dep_k = glob_node_id[gs.def_obj][def_g];
        if (dep_k == none_idx)
          return obj_err(*in.obj, std::format("global.get references dead global '{}'", gs.name));
        if (deps_for_k.insert(dep_k).second) {
          glob_adj[dep_k].push_back(k);
          ++glob_indeg[k];
        }
        return {};
      }
      return obj_err(*in.obj, std::format("unresolved global symbol '{}'", gs.name));
    };

    auto walk = walk_const_expr(
        in.mod->globals[g].init_expr, false,
        [&](std::uint32_t gidx) -> std::expected<std::uint32_t, std::string> {
          if (gidx < in.ic.globals.size()) {
            const std::uint32_t si = in.imp_global_to_sym[gidx];
            if (si == none_idx || in.sym_to_global[si] == none_idx)
              return obj_err(*in.obj, "global.get references imported global with no symbol");
            if (auto r = resolve_dep_gid(in.sym_to_global[si]); !r) return std::unexpected(std::move(r.error()));
            return 0u;
          }
          const std::uint32_t def = gidx - static_cast<std::uint32_t>(in.ic.globals.size());
          if (def >= in.mod->globals.size())
            return obj_err(*in.obj, "global.get index out of range in init expression");
          const std::uint32_t si = in.def_global_to_sym[def];
          if (si != none_idx && in.sym_to_global[si] != none_idx) {
            if (auto r = resolve_dep_gid(in.sym_to_global[si]); !r) return std::unexpected(std::move(r.error()));
            return 0u;
          }
          if (in.mod->globals[def].type.is_mutable)
            return obj_err(*in.obj, "global.get in constant init expression cannot reference mutable global");
          const std::uint32_t dep_k = glob_node_id[oi][def];
          if (dep_k == none_idx)
            return obj_err(*in.obj, "global.get references dead or out-of-range global");
          if (deps_for_k.insert(dep_k).second) {
            glob_adj[dep_k].push_back(k);
            ++glob_indeg[k];
          }
          return 0u;
        },
        [&](std::uint32_t) -> std::expected<std::uint32_t, std::string> { return 0u; });
    if (!walk) return std::unexpected(std::move(walk.error()));
  }

  std::priority_queue<std::uint32_t, std::vector<std::uint32_t>, std::greater<>> ready_globs;
  for (std::uint32_t k = 0; k < live_globs.size(); ++k) {
    if (glob_indeg[k] == 0) ready_globs.push(k);
  }
  std::size_t emitted_globs = 0;
  while (!ready_globs.empty()) {
    const std::uint32_t k = ready_globs.top();
    ready_globs.pop();
    const auto [oi, g] = live_globs[k];
    inputs[oi].glob_out_idx[g] = next_glob_idx++;
    out.globals.push_back(inputs[oi].mod->globals[g]);
    ++emitted_globs;
    for (std::uint32_t dep : glob_adj[k]) {
      if (--glob_indeg[dep] == 0) ready_globs.push(dep);
    }
  }
  if (emitted_globs != live_globs.size())
    return std::unexpected("cyclic global initializer dependency");

  // Finalize global_syms[gid].out_index for all resolved symbols (including unreferenced global aliases on live entities).
  for (auto& gs : global_syms) {
    if (gs.is_host_import || gs.needs_weak_undef_stub) continue;
    if (gs.state >= sym_state::defined_weak) {
      const input_object& def_in = inputs[gs.def_obj];
      const auto& sym = def_in.mod->linking->symbols[gs.def_sym];
      switch (gs.kind) {
        case ow::symbol_kind::function:
          gs.out_index = def_in.func_out_idx[sym.index - def_in.ic.funcs.size()];
          break;
        case ow::symbol_kind::global:
          gs.out_index = def_in.glob_out_idx[sym.index - def_in.ic.globals.size()];
          break;
        case ow::symbol_kind::event:
          gs.out_index = def_in.tag_out_idx[sym.index - def_in.ic.tags.size()];
          break;
        case ow::symbol_kind::table:
          gs.out_index = def_in.tab_out_idx[sym.index - def_in.ic.tables.size()];
          break;
        case ow::symbol_kind::data:
        case ow::symbol_kind::section: break;
      }
    } else {
      switch (gs.synth) {
        case synth_kind::stack_pointer: gs.out_index = sp_glob_idx; break;
        case synth_kind::memory_base: gs.out_index = mem_base_glob_idx; break;
        case synth_kind::table_base: gs.out_index = tab_base_glob_idx; break;
        case synth_kind::tls_base: gs.out_index = tls_base_glob_idx; break;
        case synth_kind::tls_size: gs.out_index = tls_size_glob_idx; break;
        case synth_kind::tls_align: gs.out_index = tls_align_glob_idx; break;
        case synth_kind::indirect_table: gs.out_index = indirect_table_out_idx; break;
        case synth_kind::call_ctors: gs.out_index = call_ctors_out_idx; break;
        default: break;
      }
    }
  }

  // Resolution helpers for any (oi, sym_idx).
  auto resolve_func_idx = [&](std::uint32_t oi, std::uint32_t si) -> std::expected<std::optional<std::uint32_t>, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx) {
      const auto& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::function)
        return obj_err(*in.obj, std::format("expected function symbol for '{}'", gs.name));
      if (gs.out_index == none_idx) return std::optional<std::uint32_t>{std::nullopt};
      return std::optional<std::uint32_t>{gs.out_index};
    }
    const auto& sym = in.mod->linking->symbols[si];
    if (sym.kind != ow::symbol_kind::function)
      return obj_err(*in.obj, "relocation expected local function symbol");
    if (in.sym_comdat_discarded[si]) return std::optional<std::uint32_t>{std::nullopt};
    const std::uint32_t out_f = in.func_out_idx[sym.index - in.ic.funcs.size()];
    if (out_f == none_idx) return std::optional<std::uint32_t>{std::nullopt};
    return std::optional<std::uint32_t>{out_f};
  };

  auto resolve_is_weak_undef_func = [&](std::uint32_t oi, std::uint32_t si) noexcept -> bool {
    const std::uint32_t gid = inputs[oi].sym_to_global[si];
    if (gid == none_idx) return false;
    const auto& gs = global_syms[gid];
    return gs.kind == ow::symbol_kind::function && gs.state == sym_state::undef_weak && gs.synth == synth_kind::none;
  };

  struct resolved_data_sym {
    std::uint64_t vaddr = 0;
    std::uint64_t tls_offset = 0;
    bool is_tls = false;
    bool is_weak_undef = false;
  };

  auto resolve_data_addr_and_tls = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<resolved_data_sym>, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx) {
      const auto& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::data)
        return obj_err(*in.obj, std::format("expected data symbol for '{}'", gs.name));
      if (gs.state == sym_state::undef_weak && gs.synth == synth_kind::none)
        return std::optional<resolved_data_sym>{resolved_data_sym{0ULL, 0ULL, false, true}};
      if (gs.synth != synth_kind::none)
        return std::optional<resolved_data_sym>{resolved_data_sym{synth_data_addr(gs), 0ULL, false, false}};
      if (gs.state == sym_state::defined_common) {
        if (!gs.live) return std::optional<resolved_data_sym>{std::nullopt};
        return std::optional<resolved_data_sym>{resolved_data_sym{gs.common_vaddr, 0ULL, false, false}};
      }
      if (gs.state < sym_state::defined_weak || gs.def_obj == none_idx)
        return std::optional<resolved_data_sym>{std::nullopt};
      const input_object& def_in = inputs[gs.def_obj];
      const auto& sym = def_in.mod->linking->symbols[gs.def_sym];
      if (sym.is_absolute())
        return std::optional<resolved_data_sym>{resolved_data_sym{std::uint64_t{sym.offset}, 0ULL, false, false}};
      if (def_in.comdat_discarded.data[sym.segment] || !def_in.seg_live[sym.segment])
        return std::optional<resolved_data_sym>{std::nullopt};
      return std::optional<resolved_data_sym>{
          resolved_data_sym{def_in.seg_vaddr[sym.segment] + sym.offset,
                            def_in.seg_tls_offset[sym.segment] + sym.offset,
                            def_in.seg_is_tls[sym.segment], false}};
    }
    const auto& sym = in.mod->linking->symbols[si];
    if (sym.kind != ow::symbol_kind::data) return obj_err(*in.obj, "relocation expected local data symbol");
    if (in.sym_comdat_discarded[si]) return std::optional<resolved_data_sym>{std::nullopt};
    if (sym.is_absolute())
      return std::optional<resolved_data_sym>{resolved_data_sym{std::uint64_t{sym.offset}, 0ULL, false, false}};
    if (!in.seg_live[sym.segment]) return std::optional<resolved_data_sym>{std::nullopt};
    return std::optional<resolved_data_sym>{
        resolved_data_sym{in.seg_vaddr[sym.segment] + sym.offset,
                          in.seg_tls_offset[sym.segment] + sym.offset,
                          in.seg_is_tls[sym.segment], false}};
  };

  auto resolve_global_idx = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx) {
      const auto& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::global)
        return obj_err(*in.obj, std::format("expected global symbol for '{}'", gs.name));
      if (gs.out_index == none_idx) return std::optional<std::uint32_t>{std::nullopt};
      return std::optional<std::uint32_t>{gs.out_index};
    }
    const auto& sym = in.mod->linking->symbols[si];
    if (sym.kind != ow::symbol_kind::global) return obj_err(*in.obj, "relocation expected local global symbol");
    if (in.sym_comdat_discarded[si]) return std::optional<std::uint32_t>{std::nullopt};
    const std::uint32_t out_g = in.glob_out_idx[sym.index - in.ic.globals.size()];
    if (out_g == none_idx) return std::optional<std::uint32_t>{std::nullopt};
    return std::optional<std::uint32_t>{out_g};
  };

  auto resolve_table_idx = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx) {
      const auto& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::table)
        return obj_err(*in.obj, std::format("expected table symbol for '{}'", gs.name));
      if (gs.out_index == none_idx) return std::optional<std::uint32_t>{std::nullopt};
      return std::optional<std::uint32_t>{gs.out_index};
    }
    const auto& sym = in.mod->linking->symbols[si];
    if (sym.kind != ow::symbol_kind::table) return obj_err(*in.obj, "relocation expected local table symbol");
    if (in.sym_comdat_discarded[si]) return std::optional<std::uint32_t>{std::nullopt};
    const std::uint32_t out_tb = in.tab_out_idx[sym.index - in.ic.tables.size()];
    if (out_tb == none_idx) return std::optional<std::uint32_t>{std::nullopt};
    return std::optional<std::uint32_t>{out_tb};
  };

  auto resolve_tag_idx = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx) {
      const auto& gs = global_syms[gid];
      if (gs.kind != ow::symbol_kind::event)
        return obj_err(*in.obj, std::format("expected event symbol for '{}'", gs.name));
      if (gs.out_index == none_idx) return std::optional<std::uint32_t>{std::nullopt};
      return std::optional<std::uint32_t>{gs.out_index};
    }
    const auto& sym = in.mod->linking->symbols[si];
    if (sym.kind != ow::symbol_kind::event) return obj_err(*in.obj, "relocation expected local event symbol");
    if (in.sym_comdat_discarded[si]) return std::optional<std::uint32_t>{std::nullopt};
    const std::uint32_t out_t = in.tag_out_idx[sym.index - in.ic.tags.size()];
    if (out_t == none_idx) return std::optional<std::uint32_t>{std::nullopt};
    return std::optional<std::uint32_t>{out_t};
  };

  // Phase 9: Indirect function table slot allocation (slot 0 = null; active Element segment starts at 1).
  std::map<std::uint32_t, std::uint32_t> func_to_table_slot;
  std::vector<std::uint32_t> indirect_funcs;

  auto alloc_table_slot = [&](std::uint32_t oi, std::uint32_t si) -> std::expected<std::uint32_t, std::string> {
    if (resolve_is_weak_undef_func(oi, si)) return 0u;
    auto fidx = resolve_func_idx(oi, si);
    if (!fidx) return std::unexpected(std::move(fidx.error()));
    if (!*fidx) return 0u;
    auto [it, inserted] =
        func_to_table_slot.try_emplace(**fidx, first_table_slot + static_cast<std::uint32_t>(indirect_funcs.size()));
    if (inserted) indirect_funcs.push_back(**fidx);
    return it->second;
  };

  auto reloc_sym_kind = [&](std::uint32_t oi, std::uint32_t si) noexcept -> ow::symbol_kind {
    const std::uint32_t gid = inputs[oi].sym_to_global[si];
    return (gid != none_idx) ? global_syms[gid].kind : inputs[oi].mod->linking->symbols[si].kind;
  };
  auto needs_table_slot = [&](std::uint32_t oi, const ow::relocation& r) noexcept -> bool {
    if (is_table_index_reloc(r.type)) return true;
    return is_global_index_reloc(r.type) && reloc_sym_kind(oi, r.index) == ow::symbol_kind::function;
  };

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::uint32_t d = 0; d < in.mod->code.size(); ++d) {
      if (!in.func_live[d]) continue;
      for (const auto& mr : in.code_relocs[d]) {
        if (needs_table_slot(oi, mr.reloc)) {
          if (auto slot = alloc_table_slot(oi, mr.reloc.index); !slot)
            return std::unexpected(std::move(slot.error()));
        }
      }
    }
    for (std::uint32_t s = 0; s < in.mod->data.size(); ++s) {
      if (!in.seg_live[s]) continue;
      for (const auto& mr : in.data_relocs[s]) {
        if (needs_table_slot(oi, mr.reloc)) {
          if (auto slot = alloc_table_slot(oi, mr.reloc.index); !slot)
            return std::unexpected(std::move(slot.error()));
        }
      }
    }
  }

  if (need_indirect_table) {
    const std::uint64_t table_size = first_table_slot + indirect_funcs.size();
    const std::optional<std::uint64_t> table_max =
        opts.growable_table ? std::nullopt : std::optional<std::uint64_t>{table_size};
    out.tables[indirect_table_def_idx].lim =
        is_64 ? ow::limits::make_64(table_size, table_max)
              : ow::limits::make_32(static_cast<std::uint32_t>(table_size),
                                    table_max ? std::optional<std::uint32_t>{static_cast<std::uint32_t>(*table_max)}
                                              : std::nullopt);
    if (!indirect_funcs.empty()) {
      ow::element_segment elem;
      if (indirect_table_out_idx == 0) {
        elem.flags = 0;
      } else {
        elem.flags = 2;
        elem.table_index = indirect_table_out_idx;
        elem.elem_kind = 0x00;
      }
      elem.offset_expr = make_const_addr_expr(is_64, first_table_slot);
      elem.func_indices = indirect_funcs;
      out.elements.push_back(std::move(elem));
    }
  }

  auto lookup_table_slot = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    if (resolve_is_weak_undef_func(oi, si)) return std::optional<std::uint32_t>{0u};
    auto fidx = resolve_func_idx(oi, si);
    if (!fidx) return std::unexpected(std::move(fidx.error()));
    if (!*fidx) return std::optional<std::uint32_t>{std::nullopt};
    if (auto it = func_to_table_slot.find(**fidx); it != func_to_table_slot.end())
      return std::optional<std::uint32_t>{it->second};
    return std::optional<std::uint32_t>{std::nullopt};
  };

  // Phase 9.5: Synthesize deduplicated immutable internal static GOT globals for live
  // R_WASM_GLOBAL_INDEX_LEB / R_WASM_GLOBAL_INDEX_I32 relocations targeting data or function symbols.
  struct got_key {
    bool is_global = false;
    std::uint32_t a = 0;  // gid if is_global, else oi
    std::uint32_t b = 0;  // 0 if is_global, else si
    auto operator<=>(const got_key&) const = default;
  };
  std::map<got_key, std::uint32_t> got_globals;

  auto make_got_key = [&](std::uint32_t oi, std::uint32_t si) noexcept -> got_key {
    const std::uint32_t gid = inputs[oi].sym_to_global[si];
    if (gid != none_idx) return {true, gid, 0};
    return {false, oi, si};
  };

  auto ensure_got_global = [&](std::uint32_t oi, std::uint32_t si, bool allow_missing)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    const input_object& in = inputs[oi];
    const got_key key = make_got_key(oi, si);
    if (auto it = got_globals.find(key); it != got_globals.end())
      return std::optional<std::uint32_t>{it->second};

    const ow::symbol_kind sk = reloc_sym_kind(oi, si);
    if (sk == ow::symbol_kind::data) {
      if (key.is_global && !global_syms[key.a].live) {
        if (allow_missing) return std::optional<std::uint32_t>{std::nullopt};
        return obj_err(*in.obj, "GOT relocation references dead data symbol");
      }
      auto at = resolve_data_addr_and_tls(oi, si);
      if (!at) return std::unexpected(std::move(at.error()));
      if (!*at) {
        if (allow_missing) return std::optional<std::uint32_t>{std::nullopt};
        return obj_err(*in.obj, "GOT relocation references dead or unresolved data symbol");
      }
      const std::uint32_t gidx = add_synth_global(false, (*at)->vaddr);
      got_globals.emplace(key, gidx);
      if (key.is_global && global_syms[key.a].exported_data_global_idx == none_idx) {
        global_syms[key.a].exported_data_global_idx = gidx;
      }
      return std::optional<std::uint32_t>{gidx};
    }
    if (sk == ow::symbol_kind::function) {
      if (key.is_global && !global_syms[key.a].live) {
        if (allow_missing) return std::optional<std::uint32_t>{std::nullopt};
        return obj_err(*in.obj, "GOT relocation references dead function symbol");
      }
      auto slot = lookup_table_slot(oi, si);
      if (!slot) return std::unexpected(std::move(slot.error()));
      if (!*slot) {
        if (allow_missing) return std::optional<std::uint32_t>{std::nullopt};
        return obj_err(*in.obj, "GOT relocation references dead or missing function table slot");
      }
      const std::uint32_t gidx = add_synth_global(false, **slot);
      got_globals.emplace(key, gidx);
      return std::optional<std::uint32_t>{gidx};
    }
    if (key.is_global)
      return obj_err(*in.obj, std::format("expected global, data, or function symbol for '{}'", global_syms[key.a].name));
    return obj_err(*in.obj, "relocation expected local global, data, or function symbol");
  };

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::uint32_t d = 0; d < in.mod->code.size(); ++d) {
      if (!in.func_live[d]) continue;
      for (const auto& mr : in.code_relocs[d]) {
        if (is_global_index_reloc(mr.reloc.type)) {
          const ow::symbol_kind sk = reloc_sym_kind(oi, mr.reloc.index);
          if (sk == ow::symbol_kind::data || sk == ow::symbol_kind::function) {
            if (auto gidx = ensure_got_global(oi, mr.reloc.index, false); !gidx)
              return std::unexpected(std::move(gidx.error()));
          }
        }
      }
    }
    for (std::uint32_t s = 0; s < in.mod->data.size(); ++s) {
      if (!in.seg_live[s]) continue;
      for (const auto& mr : in.data_relocs[s]) {
        if (is_global_index_reloc(mr.reloc.type)) {
          const ow::symbol_kind sk = reloc_sym_kind(oi, mr.reloc.index);
          if (sk == ow::symbol_kind::data || sk == ow::symbol_kind::function) {
            if (auto gidx = ensure_got_global(oi, mr.reloc.index, false); !gidx)
              return std::unexpected(std::move(gidx.error()));
          }
        }
      }
    }
  }

  // Phase 10: Build __wasm_call_ctors body from priority-sorted live WASM_INIT_FUNCS.
  if (call_ctors_live) {
    struct ctor_entry {
      std::uint32_t priority = 65535;
      std::uint32_t func_idx = 0;
    };
    std::vector<ctor_entry> ctors;
    for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
      const input_object& in = inputs[oi];
      if (!in.object_live) continue;
      for (const auto& init : in.mod->linking->init_funcs) {
        if (in.sym_comdat_discarded[init.symbol_index]) continue;
        // Validate () -> () signature.
        const auto& sym = in.mod->linking->symbols[init.symbol_index];
        if (sym.kind != ow::symbol_kind::function)
          return obj_err(*in.obj, "WASM_INIT_FUNCS entry does not reference a function symbol");
        auto sig = get_sym_func_sig(in, sym);
        if (!sig) return std::unexpected(std::move(sig.error()));
        if (!sig->params.empty() || !sig->results.empty())
          return obj_err(*in.obj, "WASM_INIT_FUNCS target function must have signature () -> ()");

        auto fidx = resolve_func_idx(oi, init.symbol_index);
        if (!fidx) return std::unexpected(std::move(fidx.error()));
        if (*fidx) ctors.push_back({init.priority, **fidx});
      }
    }
    std::ranges::stable_sort(ctors, [](const ctor_entry& a, const ctor_entry& b) {
      return a.priority < b.priority;
    });
    std::vector<std::uint8_t> expr;
    for (const auto& c : ctors) {
      expr.push_back(0x10);  // call
      ow::append_uleb32(expr, c.func_idx);
    }
    expr.push_back(0x0B);  // end
    out.code[call_ctors_def_idx].expr = std::move(expr);
  }

  // Phase 11: Remap global and table init_exprs containing global.get / ref.func.
  auto remap_init_expr = [&](std::uint32_t oi, std::span<const std::uint8_t> expr,
                             std::optional<std::uint32_t> current_glob_out_idx)
      -> std::expected<std::vector<std::uint8_t>, std::string> {
    const input_object& in = inputs[oi];
    return walk_const_expr(
        expr, true,
        [&](std::uint32_t gidx) -> std::expected<std::uint32_t, std::string> {
          std::uint32_t out_gidx = none_idx;
          if (gidx < in.ic.globals.size()) {
            const std::uint32_t si = in.imp_global_to_sym[gidx];
            if (si == none_idx) return obj_err(*in.obj, "global.get references imported global with no symbol");
            auto resolved = resolve_global_idx(oi, si);
            if (!resolved) return std::unexpected(std::move(resolved.error()));
            if (!*resolved) return obj_err(*in.obj, "global.get references dead or unresolved global");
            out_gidx = **resolved;
          } else {
            const std::uint32_t def = gidx - static_cast<std::uint32_t>(in.ic.globals.size());
            if (def >= in.glob_out_idx.size())
              return obj_err(*in.obj, "global.get references out-of-range global");
            const std::uint32_t si = in.def_global_to_sym[def];
            if (si != none_idx && in.sym_to_global[si] != none_idx) {
              auto resolved = resolve_global_idx(oi, si);
              if (!resolved) return std::unexpected(std::move(resolved.error()));
              if (!*resolved) return obj_err(*in.obj, "global.get references dead or unresolved global");
              out_gidx = **resolved;
            } else {
              if (in.glob_out_idx[def] == none_idx)
                return obj_err(*in.obj, "global.get references dead or out-of-range global");
              out_gidx = in.glob_out_idx[def];
            }
          }
          const bool target_is_mut =
              (out_gidx < out_imported_globals)
                  ? out_imported_glob_mutable[out_gidx]
                  : out.globals[out_gidx - out_imported_globals].type.is_mutable;
          if (target_is_mut)
            return obj_err(*in.obj, "global.get in constant init expression cannot reference mutable global");
          if (!current_glob_out_idx && out_gidx >= out_imported_globals)
            return obj_err(*in.obj, "table init_expr global.get can only reference an imported global");
          if (current_glob_out_idx && out_gidx >= *current_glob_out_idx)
            return obj_err(*in.obj, "global.get references non-preceding global in init expression");
          return out_gidx;
        },
        [&](std::uint32_t fidx) -> std::expected<std::uint32_t, std::string> {
          if (fidx < in.ic.funcs.size()) {
            const std::uint32_t si = in.imp_func_to_sym[fidx];
            if (si == none_idx) return obj_err(*in.obj, "ref.func references imported function with no symbol");
            auto resolved = resolve_func_idx(oi, si);
            if (!resolved) return std::unexpected(std::move(resolved.error()));
            if (!*resolved) return obj_err(*in.obj, "ref.func references unresolved function");
            return **resolved;
          }
          const std::uint32_t def = fidx - static_cast<std::uint32_t>(in.ic.funcs.size());
          if (def >= in.func_out_idx.size())
            return obj_err(*in.obj, "ref.func references out-of-range function");
          const std::uint32_t si = in.def_func_to_sym[def];
          if (si != none_idx && in.sym_to_global[si] != none_idx) {
            auto resolved = resolve_func_idx(oi, si);
            if (!resolved) return std::unexpected(std::move(resolved.error()));
            if (!*resolved) return obj_err(*in.obj, "ref.func references dead or unresolved function");
            return **resolved;
          }
          if (in.func_out_idx[def] == none_idx)
            return obj_err(*in.obj, "ref.func references dead or out-of-range function");
          return in.func_out_idx[def];
        });
  };

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::uint32_t g = 0; g < in.mod->globals.size(); ++g) {
      if (!in.glob_live[g]) continue;
      auto remapped = remap_init_expr(oi, in.mod->globals[g].init_expr, in.glob_out_idx[g]);
      if (!remapped) return std::unexpected(std::move(remapped.error()));
      out.globals[in.glob_out_idx[g] - out_imported_globals].init_expr = std::move(*remapped);
    }
    for (std::uint32_t tb = 0; tb < in.mod->tables.size(); ++tb) {
      if (!in.tab_live[tb] || !in.mod->tables[tb].init_expr) continue;
      auto remapped = remap_init_expr(oi, *in.mod->tables[tb].init_expr, std::nullopt);
      if (!remapped) return std::unexpected(std::move(remapped.error()));
      out.tables[in.tab_out_idx[tb] - out_imported_tables].init_expr = std::move(*remapped);
    }
  }

  // Phase 12: Merge surviving custom sections (omitting per-object metadata and stripped debug).
  struct merged_custom {
    std::string name;
    std::vector<std::uint8_t> payload;
  };
  std::vector<merged_custom> merged_customs;
  std::map<std::string, std::size_t, std::less<>> merged_custom_by_name;

  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    const ow::module& m = *in.mod;
    in.custom_out_offset.assign(m.custom_sections.size(), std::nullopt);
    for (std::size_t ci = 0; ci < m.custom_sections.size(); ++ci) {
      if (in.comdat_discarded.custom[ci]) continue;
      const auto& csec = m.custom_sections[ci];
      if (csec.name == "producers" || csec.name == "name") continue;
      if (opts.strip_debug && csec.name.starts_with(".debug_")) continue;
      auto [it, inserted] = merged_custom_by_name.try_emplace(csec.name, merged_customs.size());
      if (inserted) merged_customs.push_back({csec.name, {}});
      auto& dst = merged_customs[it->second].payload;
      in.custom_out_offset[ci] = static_cast<std::uint32_t>(dst.size());
      dst.insert(dst.end(), csec.payload.begin(), csec.payload.end());
    }
  }

  // Pre-compute active segment coalescing count so each passive data segment's exact output Data index
  // is known before rewriting memory.init / data.drop instructions in Phase 13.
  std::vector<const seg_ref*> init_active;
  init_active.reserve(rodata_segs.size() + data_segs.size() + tdata_segs.size());
  for (const auto& sr : rodata_segs) init_active.push_back(&sr);
  for (const auto& sr : data_segs) init_active.push_back(&sr);
  for (const auto& sr : tdata_segs) init_active.push_back(&sr);

  std::uint32_t num_coalesced_active_segs = 0;
  {
    std::optional<std::uint64_t> cur_start;
    std::uint64_t cur_len = 0;
    for (const seg_ref* sr : init_active) {
      const std::uint64_t seg_len = inputs[sr->oi].seg_patched_bytes[sr->s].size();
      if (seg_len == 0) continue;
      const std::uint64_t vaddr = inputs[sr->oi].seg_vaddr[sr->s];
      if (cur_start) {
        const std::uint64_t cur_end = *cur_start + cur_len;
        if (vaddr >= cur_end && vaddr - cur_end <= 256) {
          cur_len += (vaddr - cur_end) + seg_len;
          continue;
        }
        ++num_coalesced_active_segs;
      }
      cur_start = vaddr;
      cur_len = seg_len;
    }
    if (cur_start && cur_len > 0) ++num_coalesced_active_segs;
  }
  for (std::uint32_t pi = 0; pi < passive_segs.size(); ++pi) {
    inputs[passive_segs[pi].oi].seg_out_data_idx[passive_segs[pi].s] = num_coalesced_active_segs + pi;
  }

  // Phase 13: Apply all 27 relocations (and rewrite passive data segment indices before computing
  // final out_code_layout for DWARF/custom R_WASM_FUNCTION_OFFSET_* relocations).
  auto out_code_layout = ow::compute_code_layout(out);

  auto resolve_func_code_offset = [&](std::uint32_t oi, std::uint32_t si)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    if (resolve_is_weak_undef_func(oi, si)) return std::optional<std::uint32_t>{std::nullopt};
    auto fidx = resolve_func_idx(oi, si);
    if (!fidx) return std::unexpected(std::move(fidx.error()));
    if (!*fidx || **fidx < out_imported_funcs) return std::optional<std::uint32_t>{std::nullopt};
    const std::uint32_t out_def = **fidx - out_imported_funcs;
    if (out_def >= out_code_layout.size()) return std::optional<std::uint32_t>{std::nullopt};
    return std::optional<std::uint32_t>{out_code_layout[out_def].body_offset};
  };

  auto resolve_global_reloc_idx = [&](std::uint32_t oi, std::uint32_t si, bool allow_dead_tombstone)
      -> std::expected<std::optional<std::uint32_t>, std::string> {
    const ow::symbol_kind sk = reloc_sym_kind(oi, si);
    if (sk == ow::symbol_kind::global) return resolve_global_idx(oi, si);
    if (sk == ow::symbol_kind::data || sk == ow::symbol_kind::function)
      return ensure_got_global(oi, si, allow_dead_tombstone);
    const input_object& in = inputs[oi];
    const std::uint32_t gid = in.sym_to_global[si];
    if (gid != none_idx)
      return obj_err(*in.obj, std::format("expected global, data, or function symbol for '{}'", global_syms[gid].name));
    return obj_err(*in.obj, "relocation expected local global, data, or function symbol");
  };

  auto apply_reloc = [&](std::uint32_t oi, std::span<std::uint8_t> buf, std::uint32_t local_off,
                         const ow::relocation& r, std::optional<std::uint64_t> data_site_vaddr,
                         bool allow_dead_tombstone) -> std::expected<void, std::string> {
    const input_object& in = inputs[oi];
    const std::uint32_t width = ow::reloc_patch_width(r.type);
    const auto dst = buf.subspan(local_off, width);
    const std::int64_t A = r.addend;

    constexpr std::int64_t i32_min = std::numeric_limits<std::int32_t>::min();
    constexpr std::int64_t i32_max = std::numeric_limits<std::int32_t>::max();
    constexpr std::int64_t u32_max = std::numeric_limits<std::uint32_t>::max();

    switch (r.type) {
      case ow::reloc_type::function_index_leb: {
        auto fidx = resolve_func_idx(oi, r.index);
        if (!fidx) return std::unexpected(std::move(fidx.error()));
        if (!*fidx) {
          if (allow_dead_tombstone) {
            write_uleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_FUNCTION_INDEX_LEB references unresolved function");
        }
        write_uleb32_padded5(dst, **fidx);
        return {};
      }
      case ow::reloc_type::function_index_i32: {
        auto fidx = resolve_func_idx(oi, r.index);
        if (!fidx) return std::unexpected(std::move(fidx.error()));
        if (!*fidx) {
          if (allow_dead_tombstone) {
            write_le32(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_FUNCTION_INDEX_I32 references unresolved function");
        }
        write_le32(dst, **fidx);
        return {};
      }
      case ow::reloc_type::table_index_sleb: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_sleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_SLEB references dead or missing table slot");
        }
        if (**slot > static_cast<std::uint32_t>(i32_max))
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_SLEB overflow");
        write_sleb32_padded5(dst, static_cast<std::int32_t>(**slot));
        return {};
      }
      case ow::reloc_type::table_index_i32: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_le32(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_I32 references dead or missing table slot");
        }
        write_le32(dst, **slot);
        return {};
      }
      case ow::reloc_type::table_index_rel_sleb: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_sleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_REL_SLEB references dead or missing table slot");
        }
        const std::int64_t val = static_cast<std::int64_t>(**slot) - static_cast<std::int64_t>(table_base_val);
        if (val < i32_min || val > i32_max) return obj_err(*in.obj, "R_WASM_TABLE_INDEX_REL_SLEB overflow");
        write_sleb32_padded5(dst, static_cast<std::int32_t>(val));
        return {};
      }
      case ow::reloc_type::table_index_sleb64: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_sleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_SLEB64 references dead or missing table slot");
        }
        write_sleb64_padded10(dst, static_cast<std::int64_t>(**slot));
        return {};
      }
      case ow::reloc_type::table_index_i64: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_le64(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_I64 references dead or missing table slot");
        }
        write_le64(dst, **slot);
        return {};
      }
      case ow::reloc_type::table_index_rel_sleb64: {
        auto slot = lookup_table_slot(oi, r.index);
        if (!slot) return std::unexpected(std::move(slot.error()));
        if (!*slot) {
          if (allow_dead_tombstone) {
            write_sleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_INDEX_REL_SLEB64 references dead or missing table slot");
        }
        const std::int64_t val = static_cast<std::int64_t>(**slot) - static_cast<std::int64_t>(table_base_val);
        write_sleb64_padded10(dst, val);
        return {};
      }
      case ow::reloc_type::memory_addr_leb: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_uleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LEB references dead or unresolved data symbol");
        }
        const auto val = checked_reloc_sum((*at)->vaddr, A, 0, 0, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LEB out of 32-bit unsigned range");
        write_uleb32_padded5(dst, static_cast<std::uint32_t>(*val));
        return {};
      }
      case ow::reloc_type::memory_addr_sleb: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_SLEB references dead or unresolved data symbol");
        }
        const auto val = checked_reloc_sum((*at)->vaddr, A, 0, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_SLEB out of 32-bit range");
        write_sleb32_padded5(dst, static_cast<std::int32_t>(static_cast<std::uint32_t>(*val)));
        return {};
      }
      case ow::reloc_type::memory_addr_i32: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_le32(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_I32 references dead or unresolved data symbol");
        }
        const auto val = checked_reloc_sum((*at)->vaddr, A, 0, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_I32 out of 32-bit range");
        write_le32(dst, static_cast<std::uint32_t>(*val));
        return {};
      }
      case ow::reloc_type::memory_addr_rel_sleb: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_REL_SLEB references dead or unresolved data symbol");
        }
        const auto val = checked_reloc_sum((*at)->vaddr, A, memory_base_val, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_REL_SLEB out of 32-bit range");
        write_sleb32_padded5(dst, static_cast<std::int32_t>(static_cast<std::uint32_t>(*val)));
        return {};
      }
      case ow::reloc_type::memory_addr_leb64: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_uleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LEB64 references dead or unresolved data symbol");
        }
        const std::uint64_t base = (*at)->vaddr;
        if (A < 0) {
          const std::uint64_t neg = static_cast<std::uint64_t>(-(A + 1)) + 1;
          if (neg > base) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LEB64 underflow");
          write_uleb64_padded10(dst, base - neg);
        } else {
          const auto pos = static_cast<std::uint64_t>(A);
          if (base > std::numeric_limits<std::uint64_t>::max() - pos)
            return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LEB64 overflow");
          write_uleb64_padded10(dst, base + pos);
        }
        return {};
      }
      case ow::reloc_type::memory_addr_sleb64: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_SLEB64 references dead or unresolved data symbol");
        }
        const std::uint64_t val = (*at)->vaddr + static_cast<std::uint64_t>(A);
        write_sleb64_padded10(dst, static_cast<std::int64_t>(val));
        return {};
      }
      case ow::reloc_type::memory_addr_i64: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_le64(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_I64 references dead or unresolved data symbol");
        }
        const std::uint64_t val = (*at)->vaddr + static_cast<std::uint64_t>(A);
        write_le64(dst, val);
        return {};
      }
      case ow::reloc_type::memory_addr_rel_sleb64: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_REL_SLEB64 references dead or unresolved data symbol");
        }
        const std::uint64_t val = (*at)->vaddr + static_cast<std::uint64_t>(A) - memory_base_val;
        write_sleb64_padded10(dst, static_cast<std::int64_t>(val));
        return {};
      }
      case ow::reloc_type::memory_addr_tls_sleb: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_TLS_SLEB references dead or unresolved data symbol");
        }
        if (!(*at)->is_weak_undef && !(*at)->is_tls)
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_TLS_SLEB targets a non-TLS data symbol");
        const auto val = checked_reloc_sum((*at)->tls_offset, A, 0, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_TLS_SLEB out of 32-bit range");
        write_sleb32_padded5(dst, static_cast<std::int32_t>(static_cast<std::uint32_t>(*val)));
        return {};
      }
      case ow::reloc_type::memory_addr_tls_sleb64: {
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) {
          if (allow_dead_tombstone) {
            write_sleb64_padded10(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_TLS_SLEB64 references dead or unresolved data symbol");
        }
        if (!(*at)->is_weak_undef && !(*at)->is_tls)
          return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_TLS_SLEB64 targets a non-TLS data symbol");
        const std::uint64_t val = (*at)->tls_offset + static_cast<std::uint64_t>(A);
        write_sleb64_padded10(dst, static_cast<std::int64_t>(val));
        return {};
      }
      case ow::reloc_type::memory_addr_locrel_i32: {
        if (!data_site_vaddr) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LOCREL_I32 is only valid in Data sections");
        auto at = resolve_data_addr_and_tls(oi, r.index);
        if (!at) return std::unexpected(std::move(at.error()));
        if (!*at) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LOCREL_I32 references dead or unresolved data symbol");
        const auto val = checked_reloc_sum((*at)->vaddr, A, *data_site_vaddr, i32_min, i32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_MEMORY_ADDR_LOCREL_I32 out of signed 32-bit range");
        write_le32(dst, static_cast<std::uint32_t>(static_cast<std::int32_t>(*val)));
        return {};
      }
      case ow::reloc_type::type_index_leb: {
        const std::uint32_t ti = intern_type(in.mod->types[r.index]);
        write_uleb32_padded5(dst, ti);
        return {};
      }
      case ow::reloc_type::global_index_leb: {
        auto gidx = resolve_global_reloc_idx(oi, r.index, allow_dead_tombstone);
        if (!gidx) return std::unexpected(std::move(gidx.error()));
        if (!*gidx) {
          if (allow_dead_tombstone) {
            write_uleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_GLOBAL_INDEX_LEB references dead or unresolved global");
        }
        write_uleb32_padded5(dst, **gidx);
        return {};
      }
      case ow::reloc_type::global_index_i32: {
        auto gidx = resolve_global_reloc_idx(oi, r.index, allow_dead_tombstone);
        if (!gidx) return std::unexpected(std::move(gidx.error()));
        if (!*gidx) {
          if (allow_dead_tombstone) {
            write_le32(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_GLOBAL_INDEX_I32 references dead or unresolved global");
        }
        write_le32(dst, **gidx);
        return {};
      }
      case ow::reloc_type::table_number_leb: {
        auto tidx = resolve_table_idx(oi, r.index);
        if (!tidx) return std::unexpected(std::move(tidx.error()));
        if (!*tidx) {
          if (allow_dead_tombstone) {
            write_uleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_TABLE_NUMBER_LEB references dead or unresolved table");
        }
        write_uleb32_padded5(dst, **tidx);
        return {};
      }
      case ow::reloc_type::event_index_leb: {
        auto eidx = resolve_tag_idx(oi, r.index);
        if (!eidx) return std::unexpected(std::move(eidx.error()));
        if (!*eidx) {
          if (allow_dead_tombstone) {
            write_uleb32_padded5(dst, 0);
            return {};
          }
          return obj_err(*in.obj, "R_WASM_EVENT_INDEX_LEB references dead or unresolved event");
        }
        write_uleb32_padded5(dst, **eidx);
        return {};
      }
      case ow::reloc_type::function_offset_i32: {
        auto off = resolve_func_code_offset(oi, r.index);
        if (!off) return std::unexpected(std::move(off.error()));
        if (!*off) {
          write_le32(dst, 0);
          return {};
        }
        const auto val = checked_reloc_sum(**off, A, 0, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_FUNCTION_OFFSET_I32 out of 32-bit range");
        write_le32(dst, static_cast<std::uint32_t>(*val));
        return {};
      }
      case ow::reloc_type::function_offset_i64: {
        auto off = resolve_func_code_offset(oi, r.index);
        if (!off) return std::unexpected(std::move(off.error()));
        if (!*off) {
          write_le64(dst, 0);
          return {};
        }
        const std::uint64_t val = static_cast<std::uint64_t>(**off) + static_cast<std::uint64_t>(A);
        write_le64(dst, val);
        return {};
      }
      case ow::reloc_type::section_offset_i32: {
        const auto& sym = in.mod->linking->symbols[r.index];
        if (sym.kind != ow::symbol_kind::section)
          return obj_err(*in.obj, "R_WASM_SECTION_OFFSET_I32 requires a SYMTAB_SECTION symbol");
        std::optional<std::uint32_t> base_off;
        for (std::size_t ci = 0; ci < in.sl.custom_indices.size(); ++ci) {
          if (in.sl.custom_indices[ci] == sym.index) {
            base_off = in.custom_out_offset[ci];
            break;
          }
        }
        if (!base_off) {
          write_le32(dst, 0);
          return {};
        }
        const auto val = checked_reloc_sum(*base_off, A, 0, i32_min, u32_max);
        if (!val) return obj_err(*in.obj, "R_WASM_SECTION_OFFSET_I32 out of 32-bit range");
        write_le32(dst, static_cast<std::uint32_t>(*val));
        return {};
      }
    }
    return obj_err(*in.obj, "unsupported WebAssembly relocation type");
  };

  // Patch live Code bodies.
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::uint32_t d = 0; d < in.mod->code.size(); ++d) {
      if (!in.func_live[d]) continue;
      auto& expr = out.code[in.func_out_def_idx[d]].expr;
      for (const auto& mr : in.code_relocs[d]) {
        if (auto res = apply_reloc(oi, expr, mr.local_offset, mr.reloc, std::nullopt, false); !res)
          return std::unexpected(std::move(res.error()));
      }
    }
  }

  // Scan/rewrite passive data segment indices (memory.init / data.drop / array.new_data / array.init_data)
  // in live functions of objects with passive data or a DataCount section, then recompute out_code_layout.
  bool any_passive_rewritten = false;
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    if (!in.has_passive_data && !in.mod->data_count.has_value()) continue;
    for (std::uint32_t d = 0; d < in.mod->code.size(); ++d) {
      if (!in.func_live[d]) continue;
      auto& expr = out.code[in.func_out_def_idx[d]].expr;
      auto rewritten = scan_or_rewrite_passive_data_refs(
          expr, in.has_passive_data,
          [&](std::uint32_t data_idx) -> std::expected<std::uint32_t, std::string> {
            if (data_idx >= in.seg_out_data_idx.size() || in.seg_out_data_idx[data_idx] == none_idx)
              return std::unexpected("memory.init/data.drop references dead or non-passive data segment");
            return in.seg_out_data_idx[data_idx];
          });
      if (!rewritten) return obj_err(*in.obj, rewritten.error());
      if (in.has_passive_data) {
        expr = std::move(*rewritten);
        any_passive_rewritten = true;
      }
    }
  }
  if (any_passive_rewritten) {
    out_code_layout = ow::compute_code_layout(out);
  }

  // Patch live Data segments (initialized active + passive).
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    input_object& in = inputs[oi];
    for (std::uint32_t s = 0; s < in.mod->data.size(); ++s) {
      if (!in.seg_live[s] || in.seg_is_zero_omitted[s]) continue;
      const bool is_passive = in.mod->data[s].mode == ow::data_mode::passive;
      auto& buf = in.seg_patched_bytes[s];
      for (const auto& mr : in.data_relocs[s]) {
        const std::optional<std::uint64_t> site_vaddr =
            is_passive ? std::nullopt : std::optional<std::uint64_t>{in.seg_vaddr[s] + mr.local_offset};
        if (auto res = apply_reloc(oi, buf, mr.local_offset, mr.reloc, site_vaddr, false); !res)
          return std::unexpected(std::move(res.error()));
      }
    }
  }

  // Patch surviving custom sections.
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::size_t ci = 0; ci < in.mod->custom_sections.size(); ++ci) {
      if (!in.custom_out_offset[ci]) continue;
      const std::size_t mci = merged_custom_by_name.at(in.mod->custom_sections[ci].name);
      auto& dst_payload = merged_customs[mci].payload;
      const std::uint32_t contrib_base = *in.custom_out_offset[ci];
      for (const auto& mr : in.custom_relocs[ci]) {
        if (auto res = apply_reloc(oi, dst_payload, contrib_base + mr.local_offset, mr.reloc, std::nullopt, true);
            !res)
          return std::unexpected(std::move(res.error()));
      }
    }
  }

  // Phase 14: Coalesce active initialized Data segments into out.data, then append passive segments.
  std::optional<std::uint64_t> cur_start;
  std::vector<std::uint8_t> cur_bytes;
  auto flush_active = [&]() {
    if (!cur_start || cur_bytes.empty()) {
      cur_start = std::nullopt;
      cur_bytes.clear();
      return;
    }
    ow::data_segment dseg;
    dseg.mode = ow::data_mode::active_mem0;
    dseg.offset_expr = make_const_addr_expr(is_64, *cur_start);
    dseg.bytes = std::move(cur_bytes);
    out.data.push_back(std::move(dseg));
    cur_start = std::nullopt;
    cur_bytes.clear();
  };

  for (const seg_ref* sr : init_active) {
    const auto& bytes = inputs[sr->oi].seg_patched_bytes[sr->s];
    if (bytes.empty()) continue;
    const std::uint64_t vaddr = inputs[sr->oi].seg_vaddr[sr->s];
    if (cur_start) {
      const std::uint64_t cur_end = *cur_start + cur_bytes.size();
      if (vaddr >= cur_end && vaddr - cur_end <= 256) {
        cur_bytes.resize(cur_bytes.size() + static_cast<std::size_t>(vaddr - cur_end), 0);
        cur_bytes.insert(cur_bytes.end(), bytes.begin(), bytes.end());
        continue;
      }
      flush_active();
    }
    cur_start = vaddr;
    cur_bytes = bytes;
  }
  flush_active();

  for (const auto& sr : passive_segs) {
    ow::data_segment dseg;
    dseg.mode = ow::data_mode::passive;
    dseg.bytes = inputs[sr.oi].seg_patched_bytes[sr.s];
    out.data.push_back(std::move(dseg));
  }

  // Phase 15: DataCount section.
  const bool has_passive = !passive_segs.empty();
  const bool bulk_memory_disallowed = disallowed_features.contains("bulk-memory");
  if (has_passive && bulk_memory_disallowed)
    return std::unexpected("passive data segment requires bulk-memory feature which is disallowed");
  bool any_live_had_data_count = false;
  for (const auto& in : inputs) {
    if (!in.mod->data_count) continue;
    if (std::ranges::any_of(in.func_live, [](bool b) { return b; })) {
      any_live_had_data_count = true;
      break;
    }
  }
  if (!out.data.empty() && (has_passive || any_live_had_data_count) && !bulk_memory_disallowed) {
    out.data_count = static_cast<std::uint32_t>(out.data.size());
  }

  // Phase 16: Exports (deduplicated; exported data symbols synthesize immutable globals).
  std::map<std::uint32_t, std::uint32_t> ctor_export_wrappers;
  auto get_or_make_ctor_wrapper = [&](std::uint32_t target_fidx) -> std::uint32_t {
    if (auto it = ctor_export_wrappers.find(target_fidx); it != ctor_export_wrappers.end())
      return it->second;
    std::uint32_t type_idx = 0;
    if (target_fidx < out_imported_funcs) {
      std::uint32_t seen = 0;
      for (const auto& imp : out.imports) {
        if (imp.kind != ow::external_kind::func) continue;
        if (seen == target_fidx) {
          type_idx = imp.type_index;
          break;
        }
        ++seen;
      }
    } else {
      type_idx = out.functions[target_fidx - out_imported_funcs];
    }
    const std::uint32_t param_count = static_cast<std::uint32_t>(out.types[type_idx].params.size());
    const std::uint32_t wrapper_idx = next_func_idx++;
    out.functions.push_back(type_idx);
    std::vector<std::uint8_t> expr;
    expr.push_back(0x10);  // call __wasm_call_ctors
    ow::append_uleb32(expr, call_ctors_out_idx);
    for (std::uint32_t p = 0; p < param_count; ++p) {
      expr.push_back(0x20);  // local.get p
      ow::append_uleb32(expr, p);
    }
    expr.push_back(0x10);  // call original function
    ow::append_uleb32(expr, target_fidx);
    expr.push_back(0x0B);  // end
    out.code.push_back(ow::code_body{{}, std::move(expr)});
    ctor_export_wrappers.emplace(target_fidx, wrapper_idx);
    return wrapper_idx;
  };

  std::map<std::string, std::pair<ow::external_kind, std::uint32_t>, std::less<>> exported_map;
  auto add_export = [&](std::string_view name, ow::external_kind kind,
                        std::uint32_t idx) -> std::expected<void, std::string> {
    if (auto_wrap_ctor_exports && kind == ow::external_kind::func && idx != call_ctors_out_idx) {
      idx = get_or_make_ctor_wrapper(idx);
    }
    auto [it, inserted] = exported_map.try_emplace(std::string(name), kind, idx);
    if (!inserted) {
      if (it->second.first != kind || it->second.second != idx)
        return std::unexpected(std::format("duplicate conflicting export name '{}'", name));
      return {};
    }
    out.exports.push_back({std::string(name), kind, idx});
    return {};
  };

  auto emit_symbol_exports = [&](const input_object* def_in, const ow::symbol_info* def_sym,
                                 std::string_view fallback_name, ow::external_kind kind,
                                 std::uint32_t out_idx) -> std::expected<void, std::string> {
    if (def_in && def_sym && !def_in->mod->exports.empty()) {
      bool matched = false;
      for (const ow::export_entry& ex : def_in->mod->exports) {
        if (ex.kind == kind && ex.index == def_sym->index) {
          matched = true;
          if (auto r = add_export(ex.name, kind, out_idx); !r) return std::unexpected(std::move(r.error()));
        }
      }
      if (matched) return {};
    }
    return add_export(fallback_name, kind, out_idx);
  };

  auto export_global_sym = [&](std::uint32_t gid) -> std::expected<void, std::string> {
    global_symbol& gs = global_syms[gid];
    const input_object* def_in =
        (gs.state >= sym_state::defined_weak && gs.def_obj != none_idx && gs.def_sym != none_idx)
            ? &inputs[gs.def_obj]
            : nullptr;
    const ow::symbol_info* def_sym = def_in ? &def_in->mod->linking->symbols[gs.def_sym] : nullptr;
    switch (gs.kind) {
      case ow::symbol_kind::function:
        if (gs.out_index == none_idx)
          return std::unexpected(std::format("cannot export unresolved function '{}'", gs.name));
        return emit_symbol_exports(def_in, def_sym, gs.name, ow::external_kind::func, gs.out_index);
      case ow::symbol_kind::global:
        if (gs.out_index == none_idx)
          return std::unexpected(std::format("cannot export unresolved global '{}'", gs.name));
        return emit_symbol_exports(def_in, def_sym, gs.name, ow::external_kind::global, gs.out_index);
      case ow::symbol_kind::table:
        if (gs.out_index == none_idx)
          return std::unexpected(std::format("cannot export unresolved table '{}'", gs.name));
        return emit_symbol_exports(def_in, def_sym, gs.name, ow::external_kind::table, gs.out_index);
      case ow::symbol_kind::event:
        if (gs.out_index == none_idx)
          return std::unexpected(std::format("cannot export unresolved event '{}'", gs.name));
        return emit_symbol_exports(def_in, def_sym, gs.name, ow::external_kind::tag, gs.out_index);
      case ow::symbol_kind::data: {
        if (gs.exported_data_global_idx == none_idx) {
          std::uint64_t addr = 0;
          if (gs.synth != synth_kind::none) {
            addr = synth_data_addr(gs);
          } else if (gs.state == sym_state::defined_common) {
            addr = gs.common_vaddr;
          } else if (gs.state >= sym_state::defined_weak) {
            const input_object& def_in = inputs[gs.def_obj];
            const auto& sym = def_in.mod->linking->symbols[gs.def_sym];
            addr = sym.is_absolute() ? std::uint64_t{sym.offset} : def_in.seg_vaddr[sym.segment] + sym.offset;
          } else if (gs.state == sym_state::undef_weak) {
            addr = 0;
          } else {
            return std::unexpected(std::format("cannot export unresolved data symbol '{}'", gs.name));
          }
          gs.exported_data_global_idx = add_synth_global(false, addr);
        }
        return add_export(gs.name, ow::external_kind::global, gs.exported_data_global_idx);
      }
      case ow::symbol_kind::section: return {};
    }
    return {};
  };

  if (opts.export_memory) {
    if (auto r = add_export("memory", ow::external_kind::memory, 0); !r) return std::unexpected(std::move(r.error()));
  }
  if (opts.export_table && need_indirect_table) {
    if (auto r = add_export("__indirect_function_table", ow::external_kind::table, indirect_table_out_idx); !r)
      return std::unexpected(std::move(r.error()));
  }
  if (entry_gid) {
    if (auto r = export_global_sym(*entry_gid); !r) return std::unexpected(std::move(r.error()));
  }
  for (std::uint32_t gid = 0; gid < global_syms.size(); ++gid) {
    const auto& gs = global_syms[gid];
    if (!gs.live) continue;
    const bool want =
        gs.exported ||
        (opts.export_all && (gs.state >= sym_state::defined_common || gs.synth == synth_kind::call_ctors)) ||
        (opts.export_dynamic && !gs.hidden && gs.state >= sym_state::defined_common);
    if (want) {
      if (auto r = export_global_sym(gid); !r) return std::unexpected(std::move(r.error()));
    }
  }
  for (std::uint32_t oi = 0; oi < inputs.size(); ++oi) {
    const input_object& in = inputs[oi];
    for (std::uint32_t si = 0; si < in.mod->linking->symbols.size(); ++si) {
      const auto& sym = in.mod->linking->symbols[si];
      if (!sym.is_local() || !sym.is_exported() || in.sym_comdat_discarded[si]) continue;
      const std::string_view ename = ow::symbol_display_name(*in.mod, sym);
      if (ename.empty()) continue;
      switch (sym.kind) {
        case ow::symbol_kind::function: {
          const std::uint32_t out_f = in.func_out_idx[sym.index - in.ic.funcs.size()];
          if (out_f != none_idx) {
            if (auto r = emit_symbol_exports(&in, &sym, ename, ow::external_kind::func, out_f); !r)
              return std::unexpected(std::move(r.error()));
          }
          break;
        }
        case ow::symbol_kind::global: {
          const std::uint32_t out_g = in.glob_out_idx[sym.index - in.ic.globals.size()];
          if (out_g != none_idx) {
            if (auto r = emit_symbol_exports(&in, &sym, ename, ow::external_kind::global, out_g); !r)
              return std::unexpected(std::move(r.error()));
          }
          break;
        }
        case ow::symbol_kind::table: {
          const std::uint32_t out_tb = in.tab_out_idx[sym.index - in.ic.tables.size()];
          if (out_tb != none_idx) {
            if (auto r = emit_symbol_exports(&in, &sym, ename, ow::external_kind::table, out_tb); !r)
              return std::unexpected(std::move(r.error()));
          }
          break;
        }
        case ow::symbol_kind::event: {
          const std::uint32_t out_t = in.tag_out_idx[sym.index - in.ic.tags.size()];
          if (out_t != none_idx) {
            if (auto r = emit_symbol_exports(&in, &sym, ename, ow::external_kind::tag, out_t); !r)
              return std::unexpected(std::move(r.error()));
          }
          break;
        }
        case ow::symbol_kind::data: {
          if (!sym.is_absolute() && !in.seg_live[sym.segment]) break;
          const got_key key{false, oi, si};
          std::uint32_t gidx = none_idx;
          if (auto it = got_globals.find(key); it != got_globals.end()) {
            gidx = it->second;
          } else {
            const std::uint64_t addr =
                sym.is_absolute() ? std::uint64_t{sym.offset} : in.seg_vaddr[sym.segment] + sym.offset;
            gidx = add_synth_global(false, addr);
          }
          if (auto r = add_export(ename, ow::external_kind::global, gidx); !r)
            return std::unexpected(std::move(r.error()));
          break;
        }
        case ow::symbol_kind::section: break;
      }
    }
  }
  for (std::uint32_t gid : explicit_export_gids) {
    if (auto r = export_global_sym(gid); !r) return std::unexpected(std::move(r.error()));
  }

  // Phase 17: Attach merged custom sections and target_features, emit standalone binary.
  for (auto& mc : merged_customs) {
    out.custom_sections.push_back({std::move(mc.name), std::move(mc.payload), ow::section_slot::after_relocs, 0});
  }

  if (opts.emit_target_features) {
    std::set<std::string, std::less<>> out_feats;
    for (const auto& [feat, _] : used_features) out_feats.insert(feat);
    if (is_64) out_feats.insert("memory64");
    if (!out_feats.empty()) {
      std::vector<ow::target_feature> tfs;
      tfs.reserve(out_feats.size());
      for (const auto& f : out_feats) tfs.push_back({ow::feature_prefix::used, f});
      out.target_features = std::move(tfs);
      out.target_features_slot = ow::section_slot::after_late_relocs;
    }
  }

  out.linking = std::nullopt;
  out.relocs.clear();
  return ow::write_module(out);
}

}  // namespace ycxx::link::wasm
