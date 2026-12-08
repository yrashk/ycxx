// WebAssembly 3.0 binary decoder (core sections, memory64, table64, linking v2, reloc.*, target_features).
module ycxx.obj.wasm;

import std;

namespace ycxx::obj::wasm {

std::expected<std::uint32_t, std::string> decode_uleb32(std::span<const std::uint8_t> bytes, std::size_t& offset) {
  std::uint32_t result = 0;
  std::uint32_t shift = 0;
  for (int i = 0; i < 5; ++i) {
    if (offset >= bytes.size()) return std::unexpected("truncated uleb32");
    const std::uint8_t byte = bytes[offset++];
    if (i == 4) {
      if ((byte & 0x80u) != 0) return std::unexpected("uleb32 exceeds 5 bytes");
      if ((byte & 0x70u) != 0) return std::unexpected("uleb32 overflow in final byte");
      result |= static_cast<std::uint32_t>(byte & 0x0Fu) << 28;
      return result;
    }
    result |= static_cast<std::uint32_t>(byte & 0x7Fu) << shift;
    if ((byte & 0x80u) == 0) return result;
    shift += 7;
  }
  return std::unexpected("uleb32 exceeds 5 bytes");
}

std::expected<std::uint64_t, std::string> decode_uleb64(std::span<const std::uint8_t> bytes, std::size_t& offset) {
  std::uint64_t result = 0;
  std::uint32_t shift = 0;
  for (int i = 0; i < 10; ++i) {
    if (offset >= bytes.size()) return std::unexpected("truncated uleb64");
    const std::uint8_t byte = bytes[offset++];
    if (i == 9) {
      if ((byte & 0x80u) != 0) return std::unexpected("uleb64 exceeds 10 bytes");
      if (byte > 0x01u) return std::unexpected("uleb64 overflow in final byte");
      result |= static_cast<std::uint64_t>(byte & 0x01u) << 63;
      return result;
    }
    result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
    if ((byte & 0x80u) == 0) return result;
    shift += 7;
  }
  return std::unexpected("uleb64 exceeds 10 bytes");
}

std::expected<std::int32_t, std::string> decode_sleb32(std::span<const std::uint8_t> bytes, std::size_t& offset) {
  std::uint64_t result = 0;
  std::uint32_t shift = 0;
  for (int i = 0; i < 5; ++i) {
    if (offset >= bytes.size()) return std::unexpected("truncated sleb32");
    const std::uint8_t byte = bytes[offset++];
    if (i == 4) {
      if ((byte & 0x80u) != 0) return std::unexpected("sleb32 exceeds 5 bytes");
      const std::uint8_t sign_bits = byte & 0x78u;
      if (sign_bits != 0x00u && sign_bits != 0x78u)
        return std::unexpected("sleb32 invalid sign bits in final byte");
      result |= static_cast<std::uint64_t>(byte & 0x0Fu) << 28;
      return static_cast<std::int32_t>(static_cast<std::uint32_t>(result));
    }
    result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
    shift += 7;
    if ((byte & 0x80u) == 0) {
      if ((byte & 0x40u) != 0) result |= (~std::uint64_t{0} << shift);
      return static_cast<std::int32_t>(static_cast<std::uint32_t>(result));
    }
  }
  return std::unexpected("sleb32 exceeds 5 bytes");
}

std::expected<std::int64_t, std::string> decode_sleb33(std::span<const std::uint8_t> bytes, std::size_t& offset) {
  std::uint64_t result = 0;
  std::uint32_t shift = 0;
  for (int i = 0; i < 5; ++i) {
    if (offset >= bytes.size()) return std::unexpected("truncated sleb33");
    const std::uint8_t byte = bytes[offset++];
    if (i == 4) {
      if ((byte & 0x80u) != 0) return std::unexpected("sleb33 exceeds 5 bytes");
      const std::uint8_t sign_bits = byte & 0x70u;
      if (sign_bits != 0x00u && sign_bits != 0x70u)
        return std::unexpected("sleb33 invalid sign bits in final byte");
      result |= static_cast<std::uint64_t>(byte & 0x1Fu) << 28;
      if ((byte & 0x10u) != 0) result |= (~std::uint64_t{0} << 33);
      return static_cast<std::int64_t>(result);
    }
    result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
    shift += 7;
    if ((byte & 0x80u) == 0) {
      if ((byte & 0x40u) != 0) result |= (~std::uint64_t{0} << shift);
      return static_cast<std::int64_t>(result);
    }
  }
  return std::unexpected("sleb33 exceeds 5 bytes");
}

std::expected<std::int64_t, std::string> decode_sleb64(std::span<const std::uint8_t> bytes, std::size_t& offset) {
  std::uint64_t result = 0;
  std::uint32_t shift = 0;
  for (int i = 0; i < 10; ++i) {
    if (offset >= bytes.size()) return std::unexpected("truncated sleb64");
    const std::uint8_t byte = bytes[offset++];
    if (i == 9) {
      if ((byte & 0x80u) != 0) return std::unexpected("sleb64 exceeds 10 bytes");
      if (byte != 0x00u && byte != 0x7Fu)
        return std::unexpected("sleb64 invalid sign bits in final byte");
      result |= static_cast<std::uint64_t>(byte & 0x01u) << 63;
      return static_cast<std::int64_t>(result);
    }
    result |= static_cast<std::uint64_t>(byte & 0x7Fu) << shift;
    shift += 7;
    if ((byte & 0x80u) == 0) {
      if ((byte & 0x40u) != 0) result |= (~std::uint64_t{0} << shift);
      return static_cast<std::int64_t>(result);
    }
  }
  return std::unexpected("sleb64 exceeds 10 bytes");
}

namespace {

using byte_span = std::span<const std::uint8_t>;

struct reader {
  byte_span data;
  std::size_t pos = 0;

  bool at_end() const noexcept { return pos == data.size(); }
  std::size_t remaining() const noexcept { return data.size() - pos; }

  std::expected<std::uint8_t, std::string> u8() {
    if (pos >= data.size()) return std::unexpected("unexpected end of WebAssembly input");
    return data[pos++];
  }

  std::expected<byte_span, std::string> take(std::size_t n) {
    if (n > remaining()) return std::unexpected("unexpected end of WebAssembly input");
    auto out = data.subspan(pos, n);
    pos += n;
    return out;
  }

  std::expected<std::uint32_t, std::string> u32() { return decode_uleb32(data, pos); }
  std::expected<std::uint64_t, std::string> u64() { return decode_uleb64(data, pos); }
  std::expected<std::int32_t, std::string> s32() { return decode_sleb32(data, pos); }
  std::expected<std::int64_t, std::string> s33() { return decode_sleb33(data, pos); }
  std::expected<std::int64_t, std::string> s64() { return decode_sleb64(data, pos); }

  std::expected<std::uint32_t, std::string> count(std::size_t min_elem_bytes = 1) {
    auto n = u32();
    if (!n) return std::unexpected(std::move(n.error()));
    if (std::size_t{*n} > remaining() / min_elem_bytes)
      return std::unexpected("WebAssembly vector count exceeds remaining section bytes");
    return *n;
  }

  std::expected<std::string, std::string> name() {
    auto len = u32();
    if (!len) return std::unexpected(std::move(len.error()));
    auto slice = take(*len);
    if (!slice) return std::unexpected(std::move(slice.error()));
    return std::string(reinterpret_cast<const char*>(slice->data()), slice->size());
  }
};

std::expected<std::int64_t, std::string> read_heap_type(reader& r) {
  auto ht = r.s33();
  if (!ht) return std::unexpected(std::move(ht.error()));
  if (*ht < 0) {
    if (*ht < -23 || *ht > -12) return std::unexpected("invalid WebAssembly abstract heap type");
  } else if (*ht > std::int64_t{0xFFFFFFFF}) {
    return std::unexpected("WebAssembly heap type index exceeds 32 bits");
  }
  return *ht;
}

std::expected<val_type, std::string> read_val_type(reader& r) {
  auto b = r.u8();
  if (!b) return std::unexpected(std::move(b.error()));
  switch (*b) {
    case 0x7F:
    case 0x7E:
    case 0x7D:
    case 0x7C:
    case 0x7B:
    case 0x74:
    case 0x73:
    case 0x72:
    case 0x71:
    case 0x70:
    case 0x6F:
    case 0x6E:
    case 0x6D:
    case 0x6C:
    case 0x6B:
    case 0x6A:
    case 0x69: return val_type{static_cast<val_kind>(*b), 0};
    case 0x63:
    case 0x64: {
      auto ht = read_heap_type(r);
      if (!ht) return std::unexpected(std::move(ht.error()));
      return val_type{static_cast<val_kind>(*b), *ht};
    }
    default: return std::unexpected(std::format("invalid WebAssembly value type byte 0x{:02X}", *b));
  }
}

std::expected<val_type, std::string> read_ref_type(reader& r) {
  auto vt = read_val_type(r);
  if (!vt) return vt;
  if (!vt->is_ref()) return std::unexpected("expected WebAssembly reference type");
  return vt;
}

std::expected<limits, std::string> read_limits(reader& r) {
  auto flags = r.u8();
  if (!flags) return std::unexpected(std::move(flags.error()));
  if ((*flags & ~limits_flags::valid_mask) != 0)
    return std::unexpected(std::format("invalid WebAssembly limits flags 0x{:02X}", *flags));
  limits lim;
  lim.flags = *flags;
  if (lim.is_shared() && !lim.has_max())
    return std::unexpected("WebAssembly shared limits must specify a maximum");
  if (lim.is_64()) {
    auto min_v = r.u64();
    if (!min_v) return std::unexpected(std::move(min_v.error()));
    lim.min = *min_v;
    if (lim.has_max()) {
      auto max_v = r.u64();
      if (!max_v) return std::unexpected(std::move(max_v.error()));
      lim.max = *max_v;
    }
  } else {
    auto min_v = r.u32();
    if (!min_v) return std::unexpected(std::move(min_v.error()));
    lim.min = *min_v;
    if (lim.has_max()) {
      auto max_v = r.u32();
      if (!max_v) return std::unexpected(std::move(max_v.error()));
      lim.max = *max_v;
    }
  }
  if (lim.max && lim.min > *lim.max)
    return std::unexpected("WebAssembly limits minimum exceeds maximum");
  return lim;
}

std::expected<global_type, std::string> read_global_type(reader& r) {
  auto vt = read_val_type(r);
  if (!vt) return std::unexpected(std::move(vt.error()));
  auto mut = r.u8();
  if (!mut) return std::unexpected(std::move(mut.error()));
  if (*mut != 0x00 && *mut != 0x01)
    return std::unexpected(std::format("invalid WebAssembly global mutability 0x{:02X}", *mut));
  return global_type{*vt, *mut == 0x01};
}

// Parse a WebAssembly 3.0 constant expression instruction-by-instruction until 0x0B (end).
std::expected<std::vector<std::uint8_t>, std::string> read_const_expr(reader& r) {
  const std::size_t start = r.pos;
  while (true) {
    auto op = r.u8();
    if (!op) return std::unexpected("unterminated WebAssembly constant expression");
    switch (*op) {
      case 0x0B:  // end
        return std::vector<std::uint8_t>(r.data.begin() + static_cast<std::ptrdiff_t>(start),
                                         r.data.begin() + static_cast<std::ptrdiff_t>(r.pos));
      case 0x41:  // i32.const
        if (auto v = r.s32(); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0x42:  // i64.const
        if (auto v = r.s64(); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0x43:  // f32.const
        if (auto v = r.take(4); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0x44:  // f64.const
        if (auto v = r.take(8); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0x23:  // global.get
      case 0xD2:  // ref.func
        if (auto v = r.u32(); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0xD0:  // ref.null
        if (auto v = read_heap_type(r); !v) return std::unexpected(std::move(v.error()));
        break;
      case 0x6A:  // i32.add
      case 0x6B:  // i32.sub
      case 0x6C:  // i32.mul
      case 0x7C:  // i64.add
      case 0x7D:  // i64.sub
      case 0x7E:  // i64.mul
        break;
      case 0xFD: {  // SIMD prefix
        auto sub = r.u32();
        if (!sub) return std::unexpected(std::move(sub.error()));
        if (*sub != 12)  // v128.const
          return std::unexpected(std::format("unsupported SIMD opcode {} in constant expression", *sub));
        if (auto v = r.take(16); !v) return std::unexpected(std::move(v.error()));
        break;
      }
      case 0xFB: {  // GC prefix
        auto sub = r.u32();
        if (!sub) return std::unexpected(std::move(sub.error()));
        switch (*sub) {
          case 0:  // struct.new
          case 1:  // struct.new_default
          case 6:  // array.new
          case 7:  // array.new_default
            if (auto v = r.u32(); !v) return std::unexpected(std::move(v.error()));
            break;
          case 8:  // array.new_fixed
            if (auto v = r.u32(); !v) return std::unexpected(std::move(v.error()));
            if (auto v = r.u32(); !v) return std::unexpected(std::move(v.error()));
            break;
          case 26:  // any.convert_extern
          case 27:  // extern.convert_any
          case 28:  // ref.i31
            break;
          default:
            return std::unexpected(std::format("unsupported GC opcode {} in constant expression", *sub));
        }
        break;
      }
      default:
        return std::unexpected(std::format("unsupported opcode 0x{:02X} in constant expression", *op));
    }
  }
}

std::expected<table_type, std::string> read_table_type(reader& r, bool allow_init_expr) {
  table_type tab;
  bool has_init = false;
  if (allow_init_expr && !r.at_end() && r.data[r.pos] == 0x40) {
    (void)r.u8();
    auto zero = r.u8();
    if (!zero || *zero != 0x00) return std::unexpected("expected 0x00 after 0x40 in WebAssembly table");
    has_init = true;
  }
  auto elem = read_ref_type(r);
  if (!elem) return std::unexpected(std::move(elem.error()));
  auto lim = read_limits(r);
  if (!lim) return std::unexpected(std::move(lim.error()));
  if (lim->is_shared()) return std::unexpected("WebAssembly table limits cannot be shared");
  tab.elem_type = *elem;
  tab.lim = *lim;
  if (has_init) {
    auto expr = read_const_expr(r);
    if (!expr) return std::unexpected(std::move(expr.error()));
    tab.init_expr = std::move(*expr);
  }
  return tab;
}

// Canonical order rank for standard section IDs (1..13).
// Tag (13) appears before Global (6); DataCount (12) appears before Code (10).
std::optional<std::uint8_t> standard_section_rank(std::uint8_t id) noexcept {
  switch (id) {
    case 1: return 1;   // Type
    case 2: return 2;   // Import
    case 3: return 3;   // Function
    case 4: return 4;   // Table
    case 5: return 5;   // Memory
    case 13: return 6;  // Tag
    case 6: return 7;   // Global
    case 7: return 8;   // Export
    case 8: return 9;   // Start
    case 9: return 10;  // Element
    case 12: return 11; // DataCount
    case 10: return 12; // Code
    case 11: return 13; // Data
    default: return std::nullopt;
  }
}

section_slot slot_after_standard_rank(std::uint8_t rank) noexcept {
  return static_cast<section_slot>(rank);
}

struct section_record {
  std::uint8_t id = 0;
  std::size_t reloc_payload_size = 0;  // standard payload size, or custom payload size AFTER custom name
};

std::expected<linking_info, std::string> parse_linking_section(byte_span payload, const module& m) {
  reader r{payload};
  auto ver = r.u32();
  if (!ver) return std::unexpected(std::move(ver.error()));
  if (*ver != linking_version)
    return std::unexpected(std::format("unsupported WebAssembly linking version {} (expected 2)", *ver));

  std::uint32_t imported_funcs = 0, imported_tables = 0, imported_globals = 0, imported_tags = 0;
  for (const auto& imp : m.imports) {
    switch (imp.kind) {
      case external_kind::func: ++imported_funcs; break;
      case external_kind::table: ++imported_tables; break;
      case external_kind::global: ++imported_globals; break;
      case external_kind::tag: ++imported_tags; break;
      case external_kind::memory: break;
    }
  }
  const std::uint64_t total_funcs = std::uint64_t{imported_funcs} + m.functions.size();
  const std::uint64_t total_tables = std::uint64_t{imported_tables} + m.tables.size();
  const std::uint64_t total_globals = std::uint64_t{imported_globals} + m.globals.size();
  const std::uint64_t total_tags = std::uint64_t{imported_tags} + m.tags.size();

  linking_info link;
  link.version = *ver;
  bool seen_segment_info = false;
  bool seen_init_funcs = false;
  bool seen_comdat_info = false;
  bool seen_symtab = false;
  bool seen_target_arch = false;

  while (!r.at_end()) {
    auto sub_type = r.u8();
    if (!sub_type) return std::unexpected(std::move(sub_type.error()));
    auto sub_len = r.u32();
    if (!sub_len) return std::unexpected(std::move(sub_len.error()));
    auto sub_bytes = r.take(*sub_len);
    if (!sub_bytes) return std::unexpected(std::move(sub_bytes.error()));
    reader sr{*sub_bytes};

    switch (*sub_type) {
      case static_cast<std::uint8_t>(linking_subsection_id::segment_info): {
        if (std::exchange(seen_segment_info, true))
          return std::unexpected("duplicate WASM_SEGMENT_INFO subsection");
        auto count = sr.count(3);
        if (!count) return std::unexpected(std::move(count.error()));
        if (*count != m.data.size())
          return std::unexpected("WASM_SEGMENT_INFO count does not match data segment count");
        link.segments.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto seg_name = sr.name();
          if (!seg_name) return std::unexpected(std::move(seg_name.error()));
          auto align = sr.u32();
          if (!align) return std::unexpected(std::move(align.error()));
          if (*align >= 64)
            return std::unexpected("WebAssembly segment alignment exceeds address width");
          auto flags = sr.u32();
          if (!flags) return std::unexpected(std::move(flags.error()));
          link.segments.push_back({std::move(*seg_name), *align, *flags});
        }
        if (!sr.at_end()) return std::unexpected("trailing bytes in WASM_SEGMENT_INFO");
        break;
      }
      case static_cast<std::uint8_t>(linking_subsection_id::symbol_table): {
        if (std::exchange(seen_symtab, true))
          return std::unexpected("duplicate WASM_SYMBOL_TABLE subsection");
        auto count = sr.count(3);
        if (!count) return std::unexpected(std::move(count.error()));
        link.symbols.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto kind_u = sr.u8();
          if (!kind_u) return std::unexpected(std::move(kind_u.error()));
          if (*kind_u > static_cast<std::uint8_t>(symbol_kind::table))
            return std::unexpected(std::format("invalid WebAssembly symbol kind {}", *kind_u));
          auto flags = sr.u32();
          if (!flags) return std::unexpected(std::move(flags.error()));

          symbol_info sym;
          sym.kind = static_cast<symbol_kind>(*kind_u);
          sym.flags = *flags;

          if (sym.is_common()) {
            if (sym.kind != symbol_kind::data)
              return std::unexpected("WASM_SYM_BINDING_COMMON is only valid for data symbols");
            if (sym.is_undefined())
              return std::unexpected("WASM_SYM_BINDING_COMMON cannot be combined with WASM_SYM_UNDEFINED");
          }

          switch (sym.kind) {
            case symbol_kind::function:
            case symbol_kind::global:
            case symbol_kind::event:
            case symbol_kind::table: {
              auto idx = sr.u32();
              if (!idx) return std::unexpected(std::move(idx.error()));
              sym.index = *idx;
              std::uint32_t imported = 0;
              std::uint64_t total = 0;
              if (sym.kind == symbol_kind::function) {
                imported = imported_funcs;
                total = total_funcs;
              } else if (sym.kind == symbol_kind::global) {
                imported = imported_globals;
                total = total_globals;
              } else if (sym.kind == symbol_kind::event) {
                imported = imported_tags;
                total = total_tags;
              } else {
                imported = imported_tables;
                total = total_tables;
              }
              if (sym.is_undefined()) {
                if (sym.index >= imported)
                  return std::unexpected("undefined WebAssembly symbol index does not reference an import");
              } else {
                if (sym.index < imported || sym.index >= total)
                  return std::unexpected("defined WebAssembly symbol index out of range");
              }
              if (!sym.is_undefined() || sym.has_explicit_name()) {
                auto sym_name = sr.name();
                if (!sym_name) return std::unexpected(std::move(sym_name.error()));
                sym.name = std::move(*sym_name);
              }
              break;
            }
            case symbol_kind::data: {
              auto sym_name = sr.name();
              if (!sym_name) return std::unexpected(std::move(sym_name.error()));
              sym.name = std::move(*sym_name);
              if (!sym.is_undefined()) {
                if (sym.is_common()) {
                  auto sz = sr.u32();
                  if (!sz) return std::unexpected(std::move(sz.error()));
                  auto align = sr.u8();
                  if (!align) return std::unexpected(std::move(align.error()));
                  if (*align >= 64)
                    return std::unexpected("WebAssembly COMMON symbol alignment exceeds address width");
                  sym.size = *sz;
                  sym.common_alignment_log2 = *align;
                } else {
                  auto seg = sr.u32();
                  if (!seg) return std::unexpected(std::move(seg.error()));
                  auto off = sr.u32();
                  if (!off) return std::unexpected(std::move(off.error()));
                  auto sz = sr.u32();
                  if (!sz) return std::unexpected(std::move(sz.error()));
                  if (!sym.is_absolute()) {
                    if (*seg >= m.data.size())
                      return std::unexpected("WebAssembly data symbol segment index out of range");
                    if (std::uint64_t{*off} + std::uint64_t{*sz} > m.data[*seg].bytes.size())
                      return std::unexpected("WebAssembly data symbol range exceeds data segment size");
                  }
                  sym.segment = *seg;
                  sym.offset = *off;
                  sym.size = *sz;
                }
              }
              break;
            }
            case symbol_kind::section: {
              auto sec_idx = sr.u32();
              if (!sec_idx) return std::unexpected(std::move(sec_idx.error()));
              sym.index = *sec_idx;
              break;
            }
          }
          link.symbols.push_back(std::move(sym));
        }
        if (!sr.at_end()) return std::unexpected("trailing bytes in WASM_SYMBOL_TABLE");
        break;
      }
      case static_cast<std::uint8_t>(linking_subsection_id::init_funcs): {
        if (std::exchange(seen_init_funcs, true))
          return std::unexpected("duplicate WASM_INIT_FUNCS subsection");
        if (!seen_symtab) return std::unexpected("WASM_INIT_FUNCS must appear after WASM_SYMBOL_TABLE");
        auto count = sr.count(2);
        if (!count) return std::unexpected(std::move(count.error()));
        link.init_funcs.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto prio = sr.u32();
          if (!prio) return std::unexpected(std::move(prio.error()));
          auto sym_idx = sr.u32();
          if (!sym_idx) return std::unexpected(std::move(sym_idx.error()));
          if (*sym_idx >= link.symbols.size())
            return std::unexpected("WASM_INIT_FUNCS symbol index out of range");
          if (link.symbols[*sym_idx].kind != symbol_kind::function)
            return std::unexpected("WASM_INIT_FUNCS symbol must be a function symbol");
          link.init_funcs.push_back({*prio, *sym_idx});
        }
        if (!sr.at_end()) return std::unexpected("trailing bytes in WASM_INIT_FUNCS");
        break;
      }
      case static_cast<std::uint8_t>(linking_subsection_id::comdat_info): {
        if (std::exchange(seen_comdat_info, true))
          return std::unexpected("duplicate WASM_COMDAT_INFO subsection");
        auto count = sr.count(3);
        if (!count) return std::unexpected(std::move(count.error()));
        link.comdats.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto cname = sr.name();
          if (!cname) return std::unexpected(std::move(cname.error()));
          auto flags = sr.u32();
          if (!flags) return std::unexpected(std::move(flags.error()));
          auto sym_count = sr.count(2);
          if (!sym_count) return std::unexpected(std::move(sym_count.error()));
          comdat_info ci{std::move(*cname), *flags, {}};
          ci.symbols.reserve(*sym_count);
          for (std::uint32_t j = 0; j < *sym_count; ++j) {
            auto ck = sr.u8();
            if (!ck) return std::unexpected(std::move(ck.error()));
            if (*ck > static_cast<std::uint8_t>(comdat_kind::section))
              return std::unexpected(std::format("invalid WebAssembly COMDAT symbol kind {}", *ck));
            auto idx = sr.u32();
            if (!idx) return std::unexpected(std::move(idx.error()));
            const auto kind = static_cast<comdat_kind>(*ck);
            switch (kind) {
              case comdat_kind::data:
                if (*idx >= m.data.size())
                  return std::unexpected("WASM_COMDAT_INFO data segment index out of range");
                break;
              case comdat_kind::function:
                if (*idx < imported_funcs || *idx >= total_funcs)
                  return std::unexpected("WASM_COMDAT_INFO function index out of range");
                break;
              case comdat_kind::global:
                if (*idx < imported_globals || *idx >= total_globals)
                  return std::unexpected("WASM_COMDAT_INFO global index out of range");
                break;
              case comdat_kind::event:
                if (*idx < imported_tags || *idx >= total_tags)
                  return std::unexpected("WASM_COMDAT_INFO event index out of range");
                break;
              case comdat_kind::table:
                if (*idx < imported_tables || *idx >= total_tables)
                  return std::unexpected("WASM_COMDAT_INFO table index out of range");
                break;
              case comdat_kind::section: break;  // validated post-loop once section count is final
            }
            ci.symbols.push_back({kind, *idx});
          }
          link.comdats.push_back(std::move(ci));
        }
        if (!sr.at_end()) return std::unexpected("trailing bytes in WASM_COMDAT_INFO");
        break;
      }
      case static_cast<std::uint8_t>(linking_subsection_id::target_arch): {
        if (std::exchange(seen_target_arch, true))
          return std::unexpected("duplicate WASM_TARGET_ARCH subsection");
        auto arch = sr.name();
        if (!arch) return std::unexpected(std::move(arch.error()));
        if (*arch != "wasm32" && *arch != "wasm64")
          return std::unexpected(std::format("unsupported WebAssembly target_arch '{}'", *arch));
        link.target_arch = std::move(*arch);
        if (!sr.at_end()) return std::unexpected("trailing bytes in WASM_TARGET_ARCH");
        break;
      }
      default:
        link.extra_subsections.push_back({*sub_type, std::vector<std::uint8_t>(sub_bytes->begin(), sub_bytes->end())});
        break;
    }
  }

  return link;
}

std::expected<reloc_section, std::string> parse_reloc_section(
    std::string suffix, byte_span payload, const module& m,
    const std::vector<section_record>& sections, section_slot slot,
    std::optional<std::uint32_t> code_section_idx, std::optional<std::uint32_t> data_section_idx,
    const std::vector<code_body_span>& actual_code_spans,
    const std::vector<data_segment_span>& actual_data_spans) {
  if (!m.linking) return std::unexpected("relocation section appears before linking section");
  reader r{payload};
  auto target_idx = r.u32();
  if (!target_idx) return std::unexpected(std::move(target_idx.error()));
  if (*target_idx >= sections.size())
    return std::unexpected("relocation target section index out of range");
  const std::size_t target_size = sections[*target_idx].reloc_payload_size;

  std::vector<code_body_span> canonical_code;
  bool rebase_code = false;
  if (code_section_idx && *target_idx == *code_section_idx && !actual_code_spans.empty()) {
    canonical_code = compute_code_layout(m);
    if (canonical_code.size() == actual_code_spans.size()) {
      for (std::size_t i = 0; i < canonical_code.size(); ++i) {
        if (canonical_code[i].expr_offset != actual_code_spans[i].expr_offset) {
          rebase_code = true;
          break;
        }
      }
    }
  }

  std::vector<data_segment_span> canonical_data;
  bool rebase_data = false;
  if (data_section_idx && *target_idx == *data_section_idx && !actual_data_spans.empty()) {
    canonical_data = compute_data_layout(m);
    if (canonical_data.size() == actual_data_spans.size()) {
      for (std::size_t i = 0; i < canonical_data.size(); ++i) {
        if (canonical_data[i].bytes_offset != actual_data_spans[i].bytes_offset ||
            canonical_data[i].offset_expr_offset != actual_data_spans[i].offset_expr_offset) {
          rebase_data = true;
          break;
        }
      }
    }
  }

  auto count = r.count(3);
  if (!count) return std::unexpected(std::move(count.error()));
  reloc_section sec{std::move(suffix), *target_idx, {}, slot, 0};
  sec.entries.reserve(*count);

  for (std::uint32_t i = 0; i < *count; ++i) {
    auto type_u = r.u8();
    if (!type_u) return std::unexpected(std::move(type_u.error()));
    if (*type_u > max_reloc_type)
      return std::unexpected(std::format("unknown WebAssembly relocation type {}", *type_u));
    const auto rtype = static_cast<reloc_type>(*type_u);
    auto offset = r.u32();
    if (!offset) return std::unexpected(std::move(offset.error()));
    auto index = r.u32();
    if (!index) return std::unexpected(std::move(index.error()));
    std::int64_t addend = 0;
    if (has_addend(rtype)) {
      if (is_reloc_64(rtype)) {
        auto a = r.s64();
        if (!a) return std::unexpected(std::move(a.error()));
        addend = *a;
      } else {
        auto a = r.s32();
        if (!a) return std::unexpected(std::move(a.error()));
        addend = *a;
      }
    }
    const std::uint32_t width = reloc_patch_width(rtype);
    if (std::uint64_t{*offset} + std::uint64_t{width} > target_size)
      return std::unexpected("relocation offset exceeds target section payload size");
    if (rtype == reloc_type::type_index_leb) {
      if (*index >= m.types.size())
        return std::unexpected("R_WASM_TYPE_INDEX_LEB type index out of range");
    } else {
      if (*index >= m.linking->symbols.size())
        return std::unexpected("relocation symbol index out of range");
    }
    std::uint32_t out_offset = *offset;
    if (rebase_code) {
      auto it = std::ranges::upper_bound(actual_code_spans, *offset, {}, &code_body_span::expr_offset);
      if (it == actual_code_spans.begin())
        return std::unexpected("relocation offset falls outside function body expression");
      const auto bi = static_cast<std::size_t>(std::prev(it) - actual_code_spans.begin());
      const auto& actual = actual_code_spans[bi];
      if (std::uint64_t{*offset} + width > std::uint64_t{actual.expr_offset} + actual.expr_size)
        return std::unexpected("relocation offset falls outside function body expression");
      out_offset = canonical_code[bi].expr_offset + (*offset - actual.expr_offset);
    } else if (rebase_data) {
      auto it = std::ranges::upper_bound(actual_data_spans, *offset, {}, &data_segment_span::header_offset);
      if (it == actual_data_spans.begin())
        return std::unexpected("relocation offset falls outside data segment payload");
      const auto si = static_cast<std::size_t>(std::prev(it) - actual_data_spans.begin());
      const auto& actual = actual_data_spans[si];
      if (*offset >= actual.bytes_offset &&
          std::uint64_t{*offset} + width <= std::uint64_t{actual.bytes_offset} + actual.bytes_size) {
        out_offset = canonical_data[si].bytes_offset + (*offset - actual.bytes_offset);
      } else if (m.data[si].mode != data_mode::passive && *offset >= actual.offset_expr_offset &&
                 std::uint64_t{*offset} + width <=
                     std::uint64_t{actual.offset_expr_offset} + m.data[si].offset_expr.size()) {
        out_offset = canonical_data[si].offset_expr_offset + (*offset - actual.offset_expr_offset);
      } else {
        return std::unexpected("relocation offset falls outside data segment payload");
      }
    }
    sec.entries.push_back({rtype, out_offset, *index, addend});
  }
  if (!r.at_end()) return std::unexpected("trailing bytes in relocation section");
  return sec;
}

std::expected<std::vector<target_feature>, std::string> parse_target_features(byte_span payload) {
  reader r{payload};
  auto count = r.count(2);
  if (!count) return std::unexpected(std::move(count.error()));
  std::vector<target_feature> features;
  features.reserve(*count);
  for (std::uint32_t i = 0; i < *count; ++i) {
    auto prefix = r.u8();
    if (!prefix) return std::unexpected(std::move(prefix.error()));
    if (*prefix != static_cast<std::uint8_t>(feature_prefix::used) &&
        *prefix != static_cast<std::uint8_t>(feature_prefix::disallowed))
      return std::unexpected(std::format("invalid target_features prefix 0x{:02X}", *prefix));
    auto fname = r.name();
    if (!fname) return std::unexpected(std::move(fname.error()));
    for (const auto& existing : features)
      if (existing.name == *fname)
        return std::unexpected(std::format("duplicate target_features entry '{}'", *fname));
    features.push_back({static_cast<feature_prefix>(*prefix), std::move(*fname)});
  }
  if (!r.at_end()) return std::unexpected("trailing bytes in target_features section");
  return features;
}

}  // namespace

std::expected<module, std::string> read_module(std::span<const std::byte> bytes, std::string_view name) {
  auto fail = [&](std::string_view msg) -> std::unexpected<std::string> {
    return std::unexpected(std::format("{}: {}", name, msg));
  };

  if (bytes.size() < 8) return fail("truncated WebAssembly header");
  const auto raw = byte_span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
  if (raw[0] != 0x00 || raw[1] != 0x61 || raw[2] != 0x73 || raw[3] != 0x6D)
    return fail("invalid WebAssembly magic");
  if (raw[4] != 0x01 || raw[5] != 0x00 || raw[6] != 0x00 || raw[7] != 0x00)
    return fail("unsupported WebAssembly binary version");

  reader r{raw, 8};
  wasm::module m;
  std::uint8_t last_std_rank = 0;
  section_slot current_custom_slot = section_slot::before_type;
  section_slot current_reloc_slot = section_slot::after_linking;
  bool seen_primary_reloc = false;
  bool seen_late_custom = false;
  bool seen_late_reloc = false;
  bool target_features_after_linking = false;
  std::uint32_t section_seq = 0;
  std::vector<std::uint32_t> custom_parsed_idx;
  std::vector<std::uint32_t> custom_parsed_seq;
  std::vector<std::uint32_t> reloc_parsed_idx;
  std::vector<std::uint32_t> reloc_parsed_seq;
  std::uint32_t target_features_parsed_idx = 0;
  std::uint32_t target_features_parsed_seq = 0;
  std::vector<section_record> sections;
  std::optional<std::uint32_t> code_section_idx;
  std::optional<std::uint32_t> data_section_idx;
  std::vector<code_body_span> actual_code_spans;
  std::vector<data_segment_span> actual_data_spans;

  while (!r.at_end()) {
    auto id_v = r.u8();
    if (!id_v) return fail(id_v.error());
    auto len_v = r.u32();
    if (!len_v) return fail(len_v.error());
    auto payload_v = r.take(*len_v);
    if (!payload_v) return fail(payload_v.error());

    const std::uint8_t id = *id_v;
    const byte_span payload = *payload_v;

    if (id == 0) {
      reader cr{payload};
      auto cname = cr.name();
      if (!cname) return fail(cname.error());
      const byte_span custom_payload = payload.subspan(cr.pos);
      const auto this_sec_idx = static_cast<std::uint32_t>(sections.size());

      if (*cname == "linking") {
        if (m.linking) return fail("duplicate linking section");
        auto link = parse_linking_section(custom_payload, m);
        if (!link) return fail(link.error());
        m.linking = std::move(*link);
        current_custom_slot = section_slot::after_linking;
        current_reloc_slot = section_slot::after_linking;
      } else if (cname->starts_with("reloc.")) {
        section_slot rslot = current_reloc_slot;
        if (m.target_features && target_features_after_linking) {
          rslot = section_slot::after_features;
        } else if (current_reloc_slot == section_slot::after_late_relocs) {
          rslot = section_slot::after_late_relocs;
        } else if (seen_late_custom) {
          rslot = section_slot::after_relocs;
          seen_late_reloc = true;
          current_custom_slot = section_slot::after_late_relocs;
        } else {
          rslot = section_slot::after_linking;
          seen_primary_reloc = true;
          current_custom_slot = section_slot::after_relocs;
        }
        auto rsec = parse_reloc_section(cname->substr(6), custom_payload, m, sections, rslot, code_section_idx,
                                        data_section_idx, actual_code_spans, actual_data_spans);
        if (!rsec) return fail(rsec.error());
        m.relocs.push_back(std::move(*rsec));
        reloc_parsed_idx.push_back(this_sec_idx);
        reloc_parsed_seq.push_back(++section_seq);
      } else if (*cname == "target_features") {
        if (m.target_features) return fail("duplicate target_features section");
        auto feats = parse_target_features(custom_payload);
        if (!feats) return fail(feats.error());
        m.target_features = std::move(*feats);
        target_features_parsed_idx = this_sec_idx;
        target_features_parsed_seq = ++section_seq;
        if (m.linking) {
          m.target_features_slot = section_slot::after_late_relocs;
          target_features_after_linking = true;
          current_custom_slot = section_slot::after_features;
          current_reloc_slot = section_slot::after_features;
        } else {
          m.target_features_slot = current_custom_slot;
        }
      } else {
        section_slot cslot = current_custom_slot;
        if (m.linking) {
          if (m.target_features && target_features_after_linking) {
            cslot = section_slot::after_features;
          } else if (seen_late_reloc) {
            cslot = section_slot::after_late_relocs;
            current_reloc_slot = section_slot::after_late_relocs;
          } else if (seen_primary_reloc) {
            cslot = section_slot::after_relocs;
            seen_late_custom = true;
          }
        }
        m.custom_sections.push_back(
            {std::move(*cname), std::vector<std::uint8_t>(custom_payload.begin(), custom_payload.end()), cslot, 0});
        custom_parsed_idx.push_back(this_sec_idx);
        custom_parsed_seq.push_back(++section_seq);
      }
      sections.push_back({0, custom_payload.size()});
      continue;
    }

    auto rank = standard_section_rank(id);
    if (!rank) return fail(std::format("unknown WebAssembly section id {}", id));
    if (*rank <= last_std_rank)
      return fail(std::format("out-of-order or duplicate WebAssembly section id {}", id));
    if (m.linking)
      return fail(std::format("standard WebAssembly section id {} cannot appear after linking section", id));
    last_std_rank = *rank;
    current_custom_slot = slot_after_standard_rank(*rank);

    reader sr{payload};
    switch (static_cast<section_id>(id)) {
      case section_id::type: {
        auto count = sr.count(3);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.types.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto form = sr.u8();
          if (!form) return fail(form.error());
          if (*form != 0x60) return fail(std::format("unsupported WebAssembly type form 0x{:02X}", *form));
          func_type ft;
          auto pcount = sr.count(1);
          if (!pcount) return fail(pcount.error());
          ft.params.reserve(*pcount);
          for (std::uint32_t p = 0; p < *pcount; ++p) {
            auto vt = read_val_type(sr);
            if (!vt) return fail(vt.error());
            ft.params.push_back(*vt);
          }
          auto rcount = sr.count(1);
          if (!rcount) return fail(rcount.error());
          ft.results.reserve(*rcount);
          for (std::uint32_t res = 0; res < *rcount; ++res) {
            auto vt = read_val_type(sr);
            if (!vt) return fail(vt.error());
            ft.results.push_back(*vt);
          }
          m.types.push_back(std::move(ft));
        }
        break;
      }
      case section_id::import: {
        auto count = sr.count(4);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.imports.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto mod_name = sr.name();
          if (!mod_name) return fail(mod_name.error());
          auto field_name = sr.name();
          if (!field_name) return fail(field_name.error());
          auto kind_u = sr.u8();
          if (!kind_u) return fail(kind_u.error());
          if (*kind_u > static_cast<std::uint8_t>(external_kind::tag))
            return fail(std::format("invalid WebAssembly import kind {}", *kind_u));

          import_entry imp;
          imp.module_name = std::move(*mod_name);
          imp.field_name = std::move(*field_name);
          imp.kind = static_cast<external_kind>(*kind_u);

          switch (imp.kind) {
            case external_kind::func: {
              auto ti = sr.u32();
              if (!ti) return fail(ti.error());
              if (*ti >= m.types.size()) return fail("import function type index out of range");
              imp.type_index = *ti;
              break;
            }
            case external_kind::table: {
              auto tab = read_table_type(sr, false);
              if (!tab) return fail(tab.error());
              imp.table = std::move(*tab);
              break;
            }
            case external_kind::memory: {
              auto lim = read_limits(sr);
              if (!lim) return fail(lim.error());
              imp.memory = *lim;
              break;
            }
            case external_kind::global: {
              auto g = read_global_type(sr);
              if (!g) return fail(g.error());
              imp.global = *g;
              break;
            }
            case external_kind::tag: {
              auto attr = sr.u8();
              if (!attr) return fail(attr.error());
              if (*attr != 0x00) return fail("invalid WebAssembly tag attribute");
              auto ti = sr.u32();
              if (!ti) return fail(ti.error());
              if (*ti >= m.types.size()) return fail("import tag type index out of range");
              imp.tag = {*attr, *ti};
              break;
            }
          }
          m.imports.push_back(std::move(imp));
        }
        break;
      }
      case section_id::function: {
        auto count = sr.count(1);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.functions.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto ti = sr.u32();
          if (!ti) return fail(ti.error());
          if (*ti >= m.types.size()) return fail("function type index out of range");
          m.functions.push_back(*ti);
        }
        break;
      }
      case section_id::table: {
        auto count = sr.count(3);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.tables.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto tab = read_table_type(sr, true);
          if (!tab) return fail(tab.error());
          m.tables.push_back(std::move(*tab));
        }
        break;
      }
      case section_id::memory: {
        auto count = sr.count(2);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.memories.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto lim = read_limits(sr);
          if (!lim) return fail(lim.error());
          m.memories.push_back(*lim);
        }
        break;
      }
      case section_id::tag: {
        auto count = sr.count(2);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.tags.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto attr = sr.u8();
          if (!attr) return fail(attr.error());
          if (*attr != 0x00) return fail("invalid WebAssembly tag attribute");
          auto ti = sr.u32();
          if (!ti) return fail(ti.error());
          if (*ti >= m.types.size()) return fail("tag type index out of range");
          m.tags.push_back({*attr, *ti});
        }
        break;
      }
      case section_id::global: {
        auto count = sr.count(3);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.globals.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto gt = read_global_type(sr);
          if (!gt) return fail(gt.error());
          auto expr = read_const_expr(sr);
          if (!expr) return fail(expr.error());
          m.globals.push_back({*gt, std::move(*expr)});
        }
        break;
      }
      case section_id::export_sec: {
        auto count = sr.count(3);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.exports.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto ename = sr.name();
          if (!ename) return fail(ename.error());
          auto kind_u = sr.u8();
          if (!kind_u) return fail(kind_u.error());
          if (*kind_u > static_cast<std::uint8_t>(external_kind::tag))
            return fail(std::format("invalid WebAssembly export kind {}", *kind_u));
          auto idx = sr.u32();
          if (!idx) return fail(idx.error());
          m.exports.push_back({std::move(*ename), static_cast<external_kind>(*kind_u), *idx});
        }
        break;
      }
      case section_id::start: {
        auto fi = sr.u32();
        if (!fi) return fail(fi.error());
        m.start_func = *fi;
        break;
      }
      case section_id::element: {
        auto count = sr.count(2);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.elements.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          auto flags = sr.u32();
          if (!flags) return fail(flags.error());
          if (*flags > 7) return fail(std::format("invalid WebAssembly element flags {}", *flags));

          element_segment seg;
          seg.flags = *flags;
          const bool active = (*flags & 1u) == 0;
          const bool has_table_idx = active && ((*flags & 2u) != 0);
          const bool uses_exprs = (*flags & 4u) != 0;
          const bool has_kind_or_type = *flags != 0 && *flags != 4;

          if (has_table_idx) {
            auto ti = sr.u32();
            if (!ti) return fail(ti.error());
            seg.table_index = *ti;
          }
          if (active) {
            auto off = read_const_expr(sr);
            if (!off) return fail(off.error());
            seg.offset_expr = std::move(*off);
          }
          if (has_kind_or_type) {
            if (uses_exprs) {
              auto rt = read_ref_type(sr);
              if (!rt) return fail(rt.error());
              seg.ref_type = *rt;
            } else {
              auto ek = sr.u8();
              if (!ek) return fail(ek.error());
              if (*ek != 0x00) return fail(std::format("invalid WebAssembly element kind 0x{:02X}", *ek));
              seg.elem_kind = *ek;
            }
          }
          if (uses_exprs) {
            auto n = sr.count(1);
            if (!n) return fail(n.error());
            seg.init_exprs.reserve(*n);
            for (std::uint32_t j = 0; j < *n; ++j) {
              auto expr = read_const_expr(sr);
              if (!expr) return fail(expr.error());
              seg.init_exprs.push_back(std::move(*expr));
            }
          } else {
            auto n = sr.count(1);
            if (!n) return fail(n.error());
            seg.func_indices.reserve(*n);
            for (std::uint32_t j = 0; j < *n; ++j) {
              auto fi = sr.u32();
              if (!fi) return fail(fi.error());
              seg.func_indices.push_back(*fi);
            }
          }
          m.elements.push_back(std::move(seg));
        }
        break;
      }
      case section_id::data_count: {
        auto dc = sr.u32();
        if (!dc) return fail(dc.error());
        m.data_count = *dc;
        break;
      }
      case section_id::code: {
        code_section_idx = static_cast<std::uint32_t>(sections.size());
        auto count = sr.count(2);
        if (!count) return fail(count.error());
        if (*count != m.functions.size())
          return fail("WebAssembly code section count disagrees with function section");
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.code.reserve(*count);
        actual_code_spans.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          const auto body_offset = static_cast<std::uint32_t>(sr.pos);
          auto body_len = sr.u32();
          if (!body_len) return fail(body_len.error());
          const auto body_payload_start = static_cast<std::uint32_t>(sr.pos);
          auto body_bytes = sr.take(*body_len);
          if (!body_bytes) return fail(body_bytes.error());
          reader br{*body_bytes};
          auto loc_count = br.count(2);
          if (!loc_count) return fail(loc_count.error());
          code_body body;
          body.locals.reserve(*loc_count);
          std::uint64_t total_locals = 0;
          for (std::uint32_t j = 0; j < *loc_count; ++j) {
            auto n = br.u32();
            if (!n) return fail(n.error());
            total_locals += *n;
            if (total_locals > std::numeric_limits<std::uint32_t>::max())
              return fail("WebAssembly function local count exceeds 32-bit limit");
            auto vt = read_val_type(br);
            if (!vt) return fail(vt.error());
            body.locals.push_back({*n, *vt});
          }
          const auto expr_offset = body_payload_start + static_cast<std::uint32_t>(br.pos);
          const byte_span expr_bytes = body_bytes->subspan(br.pos);
          if (expr_bytes.empty() || expr_bytes.back() != 0x0B)
            return fail("WebAssembly function body does not end with 0x0B");
          actual_code_spans.push_back({body_offset, expr_offset, static_cast<std::uint32_t>(expr_bytes.size())});
          body.expr.assign(expr_bytes.begin(), expr_bytes.end());
          m.code.push_back(std::move(body));
        }
        break;
      }
      case section_id::data: {
        data_section_idx = static_cast<std::uint32_t>(sections.size());
        auto count = sr.count(2);
        if (!count) return fail(count.error());
        if (*count == 0) m.explicit_empty_standard_mask |= static_cast<std::uint16_t>(1u << id);
        m.data.reserve(*count);
        actual_data_spans.reserve(*count);
        for (std::uint32_t i = 0; i < *count; ++i) {
          const auto header_offset = static_cast<std::uint32_t>(sr.pos);
          auto mode_u = sr.u32();
          if (!mode_u) return fail(mode_u.error());
          if (*mode_u > 2) return fail(std::format("invalid WebAssembly data segment mode {}", *mode_u));
          data_segment seg;
          seg.mode = static_cast<data_mode>(*mode_u);
          if (seg.mode == data_mode::active_mem) {
            auto mi = sr.u32();
            if (!mi) return fail(mi.error());
            seg.memory_index = *mi;
          }
          const auto offset_expr_offset = static_cast<std::uint32_t>(sr.pos);
          if (seg.mode != data_mode::passive) {
            auto off = read_const_expr(sr);
            if (!off) return fail(off.error());
            seg.offset_expr = std::move(*off);
          }
          auto blen = sr.u32();
          if (!blen) return fail(blen.error());
          const auto bytes_offset = static_cast<std::uint32_t>(sr.pos);
          auto bslice = sr.take(*blen);
          if (!bslice) return fail(bslice.error());
          actual_data_spans.push_back(
              {header_offset, offset_expr_offset, bytes_offset, static_cast<std::uint32_t>(bslice->size())});
          seg.bytes.assign(bslice->begin(), bslice->end());
          m.data.push_back(std::move(seg));
        }
        break;
      }
      case section_id::custom: break;
    }

    if (!sr.at_end())
      return fail(std::format("trailing bytes in WebAssembly section id {}", id));
    sections.push_back({id, payload.size()});
  }

  if (m.functions.size() != m.code.size())
    return fail("WebAssembly function section has no matching code section");
  if (m.data_count && *m.data_count != m.data.size())
    return fail("WebAssembly data_count disagrees with data segment count");
  if (m.linking && m.linking->target_arch && *m.linking->target_arch == "wasm32" && m.has_wasm64_features())
    return fail("WebAssembly target_arch 'wasm32' contradicts 64-bit module features");

  if (m.linking) {
    const std::uint32_t max_align = m.is_wasm64() ? 63u : 31u;
    for (const auto& seg : m.linking->segments) {
      if (seg.alignment_log2 > max_align)
        return fail("WebAssembly segment alignment exceeds address width");
    }
    for (const auto& sym : m.linking->symbols) {
      if (sym.is_common() && sym.common_alignment_log2 > max_align)
        return fail("WebAssembly COMMON symbol alignment exceeds address width");
      if (sym.kind == symbol_kind::section && sym.index >= sections.size())
        return fail("SYMTAB_SECTION index out of range");
    }
    for (const auto& comdat : m.linking->comdats) {
      for (const auto& cs : comdat.symbols) {
        if (cs.kind == comdat_kind::section) {
          if (cs.index >= sections.size())
            return fail("WASM_COMDAT_INFO section index out of range");
          if (sections[cs.index].id != static_cast<std::uint8_t>(section_id::custom))
            return fail("WASM_COMDAT_INFO section index does not refer to a custom section");
        }
      }
    }
  }

  // Reconcile custom/reloc/target_features section ordering so exact section indices always round-trip.
  auto layout_matches = [&](const section_layout& layout) {
    for (std::size_t i = 0; i < m.custom_sections.size(); ++i)
      if (layout.custom_indices[i] != custom_parsed_idx[i]) return false;
    for (std::size_t i = 0; i < m.relocs.size(); ++i)
      if (layout.reloc_indices[i] != reloc_parsed_idx[i]) return false;
    if (m.target_features &&
        (!layout.target_features || *layout.target_features != target_features_parsed_idx))
      return false;
    return true;
  };

  if (!m.linking && m.target_features && m.target_features_slot != section_slot::after_late_relocs) {
    const section_slot saved_slot = m.target_features_slot;
    m.target_features_slot = section_slot::after_late_relocs;
    if (!layout_matches(compute_section_layout(m))) m.target_features_slot = saved_slot;
  }

  if (!layout_matches(compute_section_layout(m))) {
    for (std::size_t i = 0; i < m.custom_sections.size(); ++i)
      m.custom_sections[i].order = custom_parsed_seq[i];
    for (std::size_t i = 0; i < m.relocs.size(); ++i)
      m.relocs[i].order = reloc_parsed_seq[i];
    if (m.target_features) m.target_features_order = target_features_parsed_seq;
  }

  return m;
}

std::expected<object, std::string> read_object(std::span<const std::byte> bytes, std::string name) {
  auto mod = read_module(bytes, name);
  if (!mod) return std::unexpected(std::move(mod.error()));

  object o;
  o.name = std::move(name);
  o.arch = mod->is_wasm64() ? target::wasm64 : target::wasm32;

  if (mod->linking) {
    o.symbols.reserve(mod->linking->symbols.size());
    for (const auto& ws : mod->linking->symbols) {
      if (ws.kind == symbol_kind::section) continue;
      symbol s;
      s.name = std::string(symbol_display_name(*mod, ws));
      if (ws.is_local()) s.bind = binding::local;
      else if (ws.is_hidden()) s.bind = binding::hidden;
      else s.bind = binding::global;
      s.weak = ws.is_weak();
      if (!ws.is_undefined()) {
        if (ws.kind == symbol_kind::data) {
          s.section = ws.is_common() ? 0u : ws.segment;
          s.offset = ws.is_common() ? 0u : ws.offset;
          s.object_size = ws.size;
        } else {
          s.section = 0u;
          s.offset = ws.index;
          if (ws.kind == symbol_kind::function) s.function_size = 0u;
        }
      }
      o.symbols.push_back(std::move(s));
    }
  }

  o.wasm = std::move(*mod);
  return o;
}

}  // namespace ycxx::obj::wasm
