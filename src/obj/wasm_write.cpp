// WebAssembly 3.0 binary encoder and section layout calculator.
module ycxx.obj.wasm;

import std;

namespace ycxx::obj::wasm {

void append_uleb32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  do {
    std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7Fu);
    value >>= 7;
    if (value != 0) byte |= 0x80u;
    out.push_back(byte);
  } while (value != 0);
}

void append_uleb64(std::vector<std::uint8_t>& out, std::uint64_t value) {
  do {
    std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7Fu);
    value >>= 7;
    if (value != 0) byte |= 0x80u;
    out.push_back(byte);
  } while (value != 0);
}

void append_sleb32(std::vector<std::uint8_t>& out, std::int32_t value) {
  std::int64_t v = value;
  bool more = true;
  while (more) {
    std::uint8_t byte = static_cast<std::uint8_t>(v & 0x7F);
    v >>= 7;
    const bool sign_bit = (byte & 0x40u) != 0;
    if ((v == 0 && !sign_bit) || (v == -1 && sign_bit)) {
      more = false;
    } else {
      byte |= 0x80u;
    }
    out.push_back(byte);
  }
}

void append_sleb33(std::vector<std::uint8_t>& out, std::int64_t value) {
  append_sleb64(out, value);
}

void append_sleb64(std::vector<std::uint8_t>& out, std::int64_t value) {
  bool more = true;
  while (more) {
    std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7F);
    value >>= 7;
    const bool sign_bit = (byte & 0x40u) != 0;
    if ((value == 0 && !sign_bit) || (value == -1 && sign_bit)) {
      more = false;
    } else {
      byte |= 0x80u;
    }
    out.push_back(byte);
  }
}

void append_uleb32_padded5(std::vector<std::uint8_t>& out, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    out.push_back(static_cast<std::uint8_t>((value & 0x7Fu) | 0x80u));
    value >>= 7;
  }
  out.push_back(static_cast<std::uint8_t>(value & 0x0Fu));
}

void append_sleb32_padded5(std::vector<std::uint8_t>& out, std::int32_t value) {
  std::int64_t v = value;
  for (int i = 0; i < 4; ++i) {
    out.push_back(static_cast<std::uint8_t>((v & 0x7F) | 0x80));
    v >>= 7;
  }
  out.push_back(static_cast<std::uint8_t>(v & 0x7F));
}

void append_uleb64_padded10(std::vector<std::uint8_t>& out, std::uint64_t value) {
  for (int i = 0; i < 9; ++i) {
    out.push_back(static_cast<std::uint8_t>((value & 0x7Fu) | 0x80u));
    value >>= 7;
  }
  out.push_back(static_cast<std::uint8_t>(value & 0x01u));
}

void append_sleb64_padded10(std::vector<std::uint8_t>& out, std::int64_t value) {
  for (int i = 0; i < 9; ++i) {
    out.push_back(static_cast<std::uint8_t>((value & 0x7F) | 0x80));
    value >>= 7;
  }
  out.push_back(static_cast<std::uint8_t>(value & 0x7F));
}

namespace {

using bytes = std::vector<std::uint8_t>;

bool is_valid_abs_heap_type(std::int64_t ht) noexcept {
  return ht >= -23 && ht <= -12;  // 0x69 (exn) .. 0x74 (noexn)
}

bool is_valid_val_kind(val_kind k) noexcept {
  switch (k) {
    case val_kind::i32:
    case val_kind::i64:
    case val_kind::f32:
    case val_kind::f64:
    case val_kind::v128:
    case val_kind::noexn:
    case val_kind::nofunc:
    case val_kind::noextern:
    case val_kind::none:
    case val_kind::funcref:
    case val_kind::externref:
    case val_kind::anyref:
    case val_kind::eqref:
    case val_kind::i31ref:
    case val_kind::structref:
    case val_kind::arrayref:
    case val_kind::exnref:
    case val_kind::ref_null:
    case val_kind::ref: return true;
  }
  return false;
}

void append_name(bytes& out, std::string_view name) {
  append_uleb32(out, static_cast<std::uint32_t>(name.size()));
  out.insert(out.end(), name.begin(), name.end());
}

void append_section(bytes& out, section_id id, const bytes& payload) {
  out.push_back(static_cast<std::uint8_t>(id));
  append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
  out.insert(out.end(), payload.begin(), payload.end());
}

void append_custom_section(bytes& out, std::string_view name, const bytes& payload) {
  bytes wrapped;
  wrapped.reserve(name.size() + 5 + payload.size());
  append_name(wrapped, name);
  wrapped.insert(wrapped.end(), payload.begin(), payload.end());
  append_section(out, section_id::custom, wrapped);
}

std::expected<void, std::string> append_val_type(bytes& out, const val_type& vt) {
  if (!is_valid_val_kind(vt.kind)) return std::unexpected("invalid WebAssembly value type");
  out.push_back(static_cast<std::uint8_t>(vt.kind));
  if (vt.kind == val_kind::ref_null || vt.kind == val_kind::ref) {
    if (vt.heap_type < 0) {
      if (!is_valid_abs_heap_type(vt.heap_type))
        return std::unexpected("invalid abstract heap type in typed reference");
    } else if (vt.heap_type > std::int64_t{0xFFFFFFFF}) {
      return std::unexpected("concrete heap type index exceeds 32 bits");
    }
    append_sleb33(out, vt.heap_type);
  }
  return {};
}

std::expected<void, std::string> append_limits(bytes& out, const limits& lim) {
  if ((lim.flags & ~limits_flags::valid_mask) != 0)
    return std::unexpected("invalid WebAssembly limits flags");
  if (lim.has_max() != lim.max.has_value())
    return std::unexpected("WebAssembly limits has_max flag disagrees with max value");
  if (lim.is_shared() && !lim.has_max())
    return std::unexpected("WebAssembly shared limits must specify a maximum");
  if (lim.max && lim.min > *lim.max)
    return std::unexpected("WebAssembly limits minimum exceeds maximum");
  if (!lim.is_64()) {
    constexpr std::uint64_t max32 = std::numeric_limits<std::uint32_t>::max();
    if (lim.min > max32 || (lim.max && *lim.max > max32))
      return std::unexpected("32-bit WebAssembly limits exceed 32-bit range");
  }
  out.push_back(lim.flags);
  if (lim.is_64()) {
    append_uleb64(out, lim.min);
    if (lim.max) append_uleb64(out, *lim.max);
  } else {
    append_uleb32(out, static_cast<std::uint32_t>(lim.min));
    if (lim.max) append_uleb32(out, static_cast<std::uint32_t>(*lim.max));
  }
  return {};
}

std::expected<void, std::string> append_table_type(bytes& out, const table_type& tab, bool allow_init_expr) {
  if (tab.lim.is_shared())
    return std::unexpected("WebAssembly table limits cannot be shared");
  if (tab.init_expr) {
    if (!allow_init_expr) return std::unexpected("imported WebAssembly table cannot have an init expression");
    out.push_back(0x40);
    out.push_back(0x00);
  }
  if (!tab.elem_type.is_ref()) return std::unexpected("WebAssembly table element type must be a reference type");
  if (auto r = append_val_type(out, tab.elem_type); !r) return r;
  if (auto r = append_limits(out, tab.lim); !r) return r;
  if (tab.init_expr) {
    if (tab.init_expr->empty() || tab.init_expr->back() != 0x0B)
      return std::unexpected("WebAssembly table init expression must end with 0x0B");
    out.insert(out.end(), tab.init_expr->begin(), tab.init_expr->end());
  }
  return {};
}

std::expected<void, std::string> append_global_type(bytes& out, const global_type& g) {
  if (auto r = append_val_type(out, g.type); !r) return r;
  out.push_back(g.is_mutable ? 0x01 : 0x00);
  return {};
}

std::expected<void, std::string> append_const_expr(bytes& out, const bytes& expr, std::string_view context) {
  if (expr.empty() || expr.back() != 0x0B)
    return std::unexpected(std::format("WebAssembly {} expression must end with 0x0B", context));
  out.insert(out.end(), expr.begin(), expr.end());
  return {};
}

void append_linking_subsection(bytes& out, std::uint8_t type, const bytes& payload) {
  out.push_back(type);
  append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
  out.insert(out.end(), payload.begin(), payload.end());
}

std::expected<bytes, std::string> encode_linking(const module& m, const linking_info& link,
                                                 std::size_t total_sections) {
  if (link.version != linking_version)
    return std::unexpected(std::format("unsupported WebAssembly linking version {}", link.version));

  const std::uint32_t max_align = m.is_wasm64() ? 63u : 31u;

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

  bytes out;
  append_uleb32(out, link.version);

  // 1. WASM_SEGMENT_INFO (5)
  if (!link.segments.empty()) {
    if (link.segments.size() != m.data.size())
      return std::unexpected("WASM_SEGMENT_INFO count does not match data segment count");
    bytes sub;
    append_uleb32(sub, static_cast<std::uint32_t>(link.segments.size()));
    for (const auto& seg : link.segments) {
      if (seg.alignment_log2 > max_align)
        return std::unexpected("WebAssembly segment alignment exceeds address width");
      append_name(sub, seg.name);
      append_uleb32(sub, seg.alignment_log2);
      append_uleb32(sub, seg.flags);
    }
    append_linking_subsection(out, static_cast<std::uint8_t>(linking_subsection_id::segment_info), sub);
  }

  // 2. WASM_SYMBOL_TABLE (8) -- emitted BEFORE WASM_INIT_FUNCS (6).
  if (!link.symbols.empty()) {
    bytes sub;
    append_uleb32(sub, static_cast<std::uint32_t>(link.symbols.size()));
    for (const auto& sym : link.symbols) {
      if (sym.is_common()) {
        if (sym.kind != symbol_kind::data)
          return std::unexpected("WASM_SYM_BINDING_COMMON is only valid for data symbols");
        if (sym.is_undefined())
          return std::unexpected("WASM_SYM_BINDING_COMMON cannot be combined with WASM_SYM_UNDEFINED");
        if (sym.common_alignment_log2 > max_align)
          return std::unexpected("WebAssembly COMMON symbol alignment exceeds address width");
      }
      sub.push_back(static_cast<std::uint8_t>(sym.kind));
      append_uleb32(sub, sym.flags);
      switch (sym.kind) {
        case symbol_kind::function:
        case symbol_kind::global:
        case symbol_kind::event:
        case symbol_kind::table:
          append_uleb32(sub, sym.index);
          if (!sym.is_undefined() || sym.has_explicit_name()) append_name(sub, sym.name);
          break;
        case symbol_kind::data:
          append_name(sub, sym.name);
          if (!sym.is_undefined()) {
            if (sym.is_common()) {
              append_uleb32(sub, sym.size);
              sub.push_back(sym.common_alignment_log2);
            } else {
              append_uleb32(sub, sym.segment);
              append_uleb32(sub, sym.offset);
              append_uleb32(sub, sym.size);
            }
          }
          break;
        case symbol_kind::section:
          append_uleb32(sub, sym.index);
          break;
        default: return std::unexpected("invalid WebAssembly symbol kind");
      }
    }
    append_linking_subsection(out, static_cast<std::uint8_t>(linking_subsection_id::symbol_table), sub);
  }

  // 3. WASM_INIT_FUNCS (6) -- MUST appear after WASM_SYMBOL_TABLE.
  if (!link.init_funcs.empty()) {
    if (link.symbols.empty())
      return std::unexpected("WASM_INIT_FUNCS requires a non-empty WASM_SYMBOL_TABLE");
    bytes sub;
    append_uleb32(sub, static_cast<std::uint32_t>(link.init_funcs.size()));
    for (const auto& f : link.init_funcs) {
      if (f.symbol_index >= link.symbols.size())
        return std::unexpected("WASM_INIT_FUNCS symbol index out of range");
      if (link.symbols[f.symbol_index].kind != symbol_kind::function)
        return std::unexpected("WASM_INIT_FUNCS symbol must be a function symbol");
      append_uleb32(sub, f.priority);
      append_uleb32(sub, f.symbol_index);
    }
    append_linking_subsection(out, static_cast<std::uint8_t>(linking_subsection_id::init_funcs), sub);
  }

  // 4. WASM_COMDAT_INFO (7)
  if (!link.comdats.empty()) {
    bytes sub;
    append_uleb32(sub, static_cast<std::uint32_t>(link.comdats.size()));
    for (const auto& c : link.comdats) {
      append_name(sub, c.name);
      append_uleb32(sub, c.flags);
      append_uleb32(sub, static_cast<std::uint32_t>(c.symbols.size()));
      for (const auto& s : c.symbols) {
        switch (s.kind) {
          case comdat_kind::data:
            if (s.index >= m.data.size())
              return std::unexpected("WASM_COMDAT_INFO data segment index out of range");
            break;
          case comdat_kind::function:
            if (s.index < imported_funcs || s.index >= total_funcs)
              return std::unexpected("WASM_COMDAT_INFO function index out of range");
            break;
          case comdat_kind::global:
            if (s.index < imported_globals || s.index >= total_globals)
              return std::unexpected("WASM_COMDAT_INFO global index out of range");
            break;
          case comdat_kind::event:
            if (s.index < imported_tags || s.index >= total_tags)
              return std::unexpected("WASM_COMDAT_INFO event index out of range");
            break;
          case comdat_kind::table:
            if (s.index < imported_tables || s.index >= total_tables)
              return std::unexpected("WASM_COMDAT_INFO table index out of range");
            break;
          case comdat_kind::section:
            if (s.index >= total_sections)
              return std::unexpected("WASM_COMDAT_INFO section index out of range");
            break;
          default: return std::unexpected("invalid WebAssembly COMDAT symbol kind");
        }
        sub.push_back(static_cast<std::uint8_t>(s.kind));
        append_uleb32(sub, s.index);
      }
    }
    append_linking_subsection(out, static_cast<std::uint8_t>(linking_subsection_id::comdat_info), sub);
  }

  // 5. WASM_TARGET_ARCH (9)
  if (link.target_arch) {
    if (*link.target_arch != "wasm32" && *link.target_arch != "wasm64")
      return std::unexpected(std::format("unsupported WebAssembly target_arch '{}'", *link.target_arch));
    bytes sub;
    append_name(sub, *link.target_arch);
    append_linking_subsection(out, static_cast<std::uint8_t>(linking_subsection_id::target_arch), sub);
  }

  // 6. Preserved unknown subsections.
  for (const auto& extra : link.extra_subsections)
    append_linking_subsection(out, extra.type, extra.payload);

  return out;
}

std::expected<bytes, std::string> encode_reloc_section(const reloc_section& sec) {
  bytes out;
  append_uleb32(out, sec.target_section_index);
  append_uleb32(out, static_cast<std::uint32_t>(sec.entries.size()));
  for (const auto& r : sec.entries) {
    if (static_cast<std::uint8_t>(r.type) > max_reloc_type)
      return std::unexpected("invalid WebAssembly relocation type");
    out.push_back(static_cast<std::uint8_t>(r.type));
    append_uleb32(out, r.offset);
    append_uleb32(out, r.index);
    if (has_addend(r.type)) {
      if (is_reloc_64(r.type)) {
        append_sleb64(out, r.addend);
      } else {
        if (r.addend < std::numeric_limits<std::int32_t>::min() ||
            r.addend > std::numeric_limits<std::int32_t>::max())
          return std::unexpected("32-bit WebAssembly relocation addend out of int32 range");
        append_sleb32(out, static_cast<std::int32_t>(r.addend));
      }
    }
  }
  return out;
}

std::expected<bytes, std::string> encode_target_features(std::span<const target_feature> features) {
  bytes out;
  append_uleb32(out, static_cast<std::uint32_t>(features.size()));
  for (std::size_t i = 0; i < features.size(); ++i) {
    const auto& feat = features[i];
    if (feat.prefix != feature_prefix::used && feat.prefix != feature_prefix::disallowed)
      return std::unexpected("invalid WebAssembly target_features prefix");
    for (std::size_t j = 0; j < i; ++j) {
      if (features[j].name == feat.name)
        return std::unexpected(std::format("duplicate target_features entry '{}'", feat.name));
    }
    out.push_back(static_cast<std::uint8_t>(feat.prefix));
    append_name(out, feat.name);
  }
  return out;
}

constexpr std::uint16_t valid_empty_standard_mask =
    static_cast<std::uint16_t>((1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) |
                               (1u << 7) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 13));

bool is_valid_slot(section_slot s) noexcept {
  return static_cast<std::uint8_t>(s) <= static_cast<std::uint8_t>(section_slot::after_features);
}

bool is_post_linking_slot(section_slot s) noexcept {
  return static_cast<std::uint8_t>(s) >= static_cast<std::uint8_t>(section_slot::after_linking) &&
         is_valid_slot(s);
}

enum class emitted_kind : std::uint8_t {
  standard,
  linking,
  target_features,
  custom,
  reloc,
};

struct emitted_section {
  emitted_kind kind = emitted_kind::standard;
  section_id std_id = section_id::custom;
  std::size_t index = 0;
};

struct ordered_item {
  emitted_section sec;
  std::uint32_t order = 0;
  std::uint8_t canonical_rank = 0;
  std::size_t seq = 0;
};

// Single deterministic section emission plan shared by compute_section_layout and write_module.
std::vector<emitted_section> build_section_plan(const module& m) {
  std::vector<emitted_section> plan;
  plan.reserve(16 + m.custom_sections.size() + m.relocs.size());

  auto has_std = [&](section_id id, bool non_empty) {
    return non_empty || ((m.explicit_empty_standard_mask & (1u << static_cast<std::uint8_t>(id))) != 0);
  };

  auto sort_and_append = [&](std::vector<ordered_item>& items) {
    std::ranges::stable_sort(items, [](const ordered_item& a, const ordered_item& b) {
      const bool a_ord = a.order > 0;
      const bool b_ord = b.order > 0;
      if (a_ord != b_ord) return a_ord;
      if (a_ord && a.order != b.order) return a.order < b.order;
      if (a.canonical_rank != b.canonical_rank) return a.canonical_rank < b.canonical_rank;
      return a.seq < b.seq;
    });
    for (const auto& it : items) plan.push_back(it.sec);
  };

  auto emit_pre_slot = [&](section_slot slot) {
    std::vector<ordered_item> items;
    for (std::size_t i = 0; i < m.custom_sections.size(); ++i) {
      if (m.custom_sections[i].slot == slot)
        items.push_back({{emitted_kind::custom, section_id::custom, i}, m.custom_sections[i].order, 0, i});
    }
    if (m.target_features && m.target_features_slot == slot)
      items.push_back({{emitted_kind::target_features, section_id::custom, 0}, m.target_features_order, 1, 0});
    if (!items.empty()) sort_and_append(items);
  };

  emit_pre_slot(section_slot::before_type);
  if (has_std(section_id::type, !m.types.empty())) plan.push_back({emitted_kind::standard, section_id::type, 0});
  emit_pre_slot(section_slot::after_type);
  if (has_std(section_id::import, !m.imports.empty())) plan.push_back({emitted_kind::standard, section_id::import, 0});
  emit_pre_slot(section_slot::after_import);
  if (has_std(section_id::function, !m.functions.empty()))
    plan.push_back({emitted_kind::standard, section_id::function, 0});
  emit_pre_slot(section_slot::after_function);
  if (has_std(section_id::table, !m.tables.empty())) plan.push_back({emitted_kind::standard, section_id::table, 0});
  emit_pre_slot(section_slot::after_table);
  if (has_std(section_id::memory, !m.memories.empty())) plan.push_back({emitted_kind::standard, section_id::memory, 0});
  emit_pre_slot(section_slot::after_memory);
  if (has_std(section_id::tag, !m.tags.empty())) plan.push_back({emitted_kind::standard, section_id::tag, 0});
  emit_pre_slot(section_slot::after_tag);
  if (has_std(section_id::global, !m.globals.empty())) plan.push_back({emitted_kind::standard, section_id::global, 0});
  emit_pre_slot(section_slot::after_global);
  if (has_std(section_id::export_sec, !m.exports.empty()))
    plan.push_back({emitted_kind::standard, section_id::export_sec, 0});
  emit_pre_slot(section_slot::after_export);
  if (m.start_func) plan.push_back({emitted_kind::standard, section_id::start, 0});
  emit_pre_slot(section_slot::after_start);
  if (has_std(section_id::element, !m.elements.empty()))
    plan.push_back({emitted_kind::standard, section_id::element, 0});
  emit_pre_slot(section_slot::after_element);
  if (m.data_count) plan.push_back({emitted_kind::standard, section_id::data_count, 0});
  emit_pre_slot(section_slot::after_data_count);
  if (has_std(section_id::code, !m.code.empty())) plan.push_back({emitted_kind::standard, section_id::code, 0});
  emit_pre_slot(section_slot::after_code);
  if (has_std(section_id::data, !m.data.empty())) plan.push_back({emitted_kind::standard, section_id::data, 0});
  emit_pre_slot(section_slot::after_data);

  if (m.linking) plan.push_back({emitted_kind::linking, section_id::custom, 0});

  // Post-linking region: custom sections, reloc.* sections, and post-linking target_features.
  auto post_custom_rank = [](section_slot s) -> std::uint8_t {
    switch (s) {
      case section_slot::after_linking: return 0;
      case section_slot::after_relocs: return 2;
      case section_slot::after_late_relocs: return 4;
      case section_slot::after_features: return 7;
      default: return 9;
    }
  };
  auto post_reloc_rank = [](section_slot s) -> std::uint8_t {
    switch (s) {
      case section_slot::after_linking: return 1;
      case section_slot::after_relocs: return 3;
      case section_slot::after_late_relocs: return 5;
      case section_slot::after_features: return 8;
      default: return 9;
    }
  };
  auto post_features_rank = [](section_slot s) -> std::uint8_t {
    switch (s) {
      case section_slot::after_linking: return 0;
      case section_slot::after_relocs: return 2;
      case section_slot::after_late_relocs: return 6;
      case section_slot::after_features: return 9;
      default: return 6;
    }
  };

  std::vector<ordered_item> post_items;
  for (std::size_t i = 0; i < m.custom_sections.size(); ++i) {
    if (is_post_linking_slot(m.custom_sections[i].slot)) {
      post_items.push_back({{emitted_kind::custom, section_id::custom, i}, m.custom_sections[i].order,
                            post_custom_rank(m.custom_sections[i].slot), i});
    }
  }
  for (std::size_t i = 0; i < m.relocs.size(); ++i) {
    if (is_post_linking_slot(m.relocs[i].slot)) {
      post_items.push_back({{emitted_kind::reloc, section_id::custom, i}, m.relocs[i].order,
                            post_reloc_rank(m.relocs[i].slot), i});
    }
  }
  if (m.target_features && is_post_linking_slot(m.target_features_slot)) {
    post_items.push_back({{emitted_kind::target_features, section_id::custom, 0}, m.target_features_order,
                          post_features_rank(m.target_features_slot), m.custom_sections.size()});
  }
  if (!post_items.empty()) sort_and_append(post_items);

  return plan;
}

}  // namespace

std::string_view symbol_display_name(const module& m, const symbol_info& sym) noexcept {
  if (sym.kind == symbol_kind::section) return {};
  if (!sym.name.empty() || !sym.is_undefined() || sym.has_explicit_name() || sym.kind == symbol_kind::data)
    return sym.name;
  external_kind want = external_kind::func;
  switch (sym.kind) {
    case symbol_kind::function: want = external_kind::func; break;
    case symbol_kind::global: want = external_kind::global; break;
    case symbol_kind::event: want = external_kind::tag; break;
    case symbol_kind::table: want = external_kind::table; break;
    case symbol_kind::data:
    case symbol_kind::section: return {};
  }
  std::uint32_t import_index = 0;
  for (const auto& imp : m.imports) {
    if (imp.kind != want) continue;
    if (import_index == sym.index) return imp.field_name;
    ++import_index;
  }
  return {};
}

section_layout compute_section_layout(const module& m) {
  section_layout layout;
  layout.custom_indices.resize(m.custom_sections.size(), 0);
  layout.reloc_indices.resize(m.relocs.size(), 0);
  const auto plan = build_section_plan(m);
  for (std::uint32_t idx = 0; idx < plan.size(); ++idx) {
    const auto& entry = plan[idx];
    switch (entry.kind) {
      case emitted_kind::standard:
        switch (entry.std_id) {
          case section_id::type: layout.type = idx; break;
          case section_id::import: layout.import_sec = idx; break;
          case section_id::function: layout.function = idx; break;
          case section_id::table: layout.table = idx; break;
          case section_id::memory: layout.memory = idx; break;
          case section_id::tag: layout.tag = idx; break;
          case section_id::global: layout.global = idx; break;
          case section_id::export_sec: layout.export_sec = idx; break;
          case section_id::start: layout.start = idx; break;
          case section_id::element: layout.element = idx; break;
          case section_id::data_count: layout.data_count = idx; break;
          case section_id::code: layout.code = idx; break;
          case section_id::data: layout.data = idx; break;
          case section_id::custom: break;
        }
        break;
      case emitted_kind::linking: layout.linking = idx; break;
      case emitted_kind::target_features: layout.target_features = idx; break;
      case emitted_kind::custom: layout.custom_indices[entry.index] = idx; break;
      case emitted_kind::reloc: layout.reloc_indices[entry.index] = idx; break;
    }
  }
  layout.total_sections = static_cast<std::uint32_t>(plan.size());
  return layout;
}

namespace {

std::uint32_t uleb32_size(std::uint32_t value) noexcept {
  std::uint32_t n = 1;
  while (value >= 0x80u) {
    value >>= 7;
    ++n;
  }
  return n;
}

std::uint32_t sleb64_size(std::int64_t value) noexcept {
  std::uint32_t n = 0;
  bool more = true;
  while (more) {
    const std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7F);
    value >>= 7;
    const bool sign_bit = (byte & 0x40u) != 0;
    if ((value == 0 && !sign_bit) || (value == -1 && sign_bit)) more = false;
    ++n;
  }
  return n;
}

std::uint32_t val_type_size(const val_type& vt) noexcept {
  if (vt.kind == val_kind::ref_null || vt.kind == val_kind::ref) return 1u + sleb64_size(vt.heap_type);
  return 1u;
}

}  // namespace

std::vector<code_body_span> compute_code_layout(const module& m) {
  std::vector<code_body_span> spans;
  spans.reserve(m.code.size());
  std::uint32_t off = uleb32_size(static_cast<std::uint32_t>(m.code.size()));
  for (const auto& body : m.code) {
    const std::uint32_t body_offset = off;
    std::uint32_t locals_size = uleb32_size(static_cast<std::uint32_t>(body.locals.size()));
    for (const auto& loc : body.locals)
      locals_size += uleb32_size(loc.count) + val_type_size(loc.type);
    const std::uint32_t expr_size = static_cast<std::uint32_t>(body.expr.size());
    const std::uint32_t body_len = locals_size + expr_size;
    const std::uint32_t expr_offset = body_offset + uleb32_size(body_len) + locals_size;
    spans.push_back({body_offset, expr_offset, expr_size});
    off = expr_offset + expr_size;
  }
  return spans;
}

std::vector<data_segment_span> compute_data_layout(const module& m) {
  std::vector<data_segment_span> spans;
  spans.reserve(m.data.size());
  std::uint32_t off = uleb32_size(static_cast<std::uint32_t>(m.data.size()));
  for (const auto& seg : m.data) {
    const std::uint32_t header_offset = off;
    off += uleb32_size(static_cast<std::uint32_t>(seg.mode));
    if (seg.mode == data_mode::active_mem) off += uleb32_size(seg.memory_index);
    const std::uint32_t offset_expr_offset = off;
    if (seg.mode != data_mode::passive) off += static_cast<std::uint32_t>(seg.offset_expr.size());
    const std::uint32_t bytes_size = static_cast<std::uint32_t>(seg.bytes.size());
    off += uleb32_size(bytes_size);
    const std::uint32_t bytes_offset = off;
    spans.push_back({header_offset, offset_expr_offset, bytes_offset, bytes_size});
    off += bytes_size;
  }
  return spans;
}

std::expected<std::vector<std::uint8_t>, std::string> write_module(const module& m) {
  if (m.functions.size() != m.code.size())
    return std::unexpected("WebAssembly function section and code section counts disagree");
  if (m.data_count && *m.data_count != m.data.size())
    return std::unexpected("WebAssembly data_count section disagrees with data segment count");
  if (!m.relocs.empty() && !m.linking)
    return std::unexpected("WebAssembly relocation sections require a linking section");
  if ((m.explicit_empty_standard_mask & ~valid_empty_standard_mask) != 0)
    return std::unexpected("invalid WebAssembly explicit_empty_standard_mask");
  if (m.linking && m.linking->target_arch && *m.linking->target_arch == "wasm32" && m.has_wasm64_features())
    return std::unexpected("WebAssembly target_arch 'wasm32' contradicts 64-bit module features");
  for (const auto& sec : m.custom_sections) {
    if (!is_valid_slot(sec.slot))
      return std::unexpected("invalid WebAssembly custom section slot");
  }
  if (m.target_features && !is_valid_slot(m.target_features_slot))
    return std::unexpected("invalid WebAssembly target_features section slot");
  for (const auto& sec : m.relocs) {
    if (!is_post_linking_slot(sec.slot))
      return std::unexpected("WebAssembly relocation section must be placed in a post-linking slot");
  }

  const auto plan = build_section_plan(m);
  bytes out = {0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00};

  for (const auto& entry : plan) {
    switch (entry.kind) {
      case emitted_kind::standard:
        switch (entry.std_id) {
          case section_id::type: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.types.size()));
            for (const auto& ft : m.types) {
              payload.push_back(0x60);
              append_uleb32(payload, static_cast<std::uint32_t>(ft.params.size()));
              for (const auto& p : ft.params)
                if (auto r = append_val_type(payload, p); !r) return std::unexpected(std::move(r.error()));
              append_uleb32(payload, static_cast<std::uint32_t>(ft.results.size()));
              for (const auto& res : ft.results)
                if (auto r = append_val_type(payload, res); !r) return std::unexpected(std::move(r.error()));
            }
            append_section(out, section_id::type, payload);
            break;
          }
          case section_id::import: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.imports.size()));
            for (const auto& imp : m.imports) {
              append_name(payload, imp.module_name);
              append_name(payload, imp.field_name);
              payload.push_back(static_cast<std::uint8_t>(imp.kind));
              switch (imp.kind) {
                case external_kind::func:
                  append_uleb32(payload, imp.type_index);
                  break;
                case external_kind::table:
                  if (auto r = append_table_type(payload, imp.table, false); !r)
                    return std::unexpected(std::move(r.error()));
                  break;
                case external_kind::memory:
                  if (auto r = append_limits(payload, imp.memory); !r)
                    return std::unexpected(std::move(r.error()));
                  break;
                case external_kind::global:
                  if (auto r = append_global_type(payload, imp.global); !r)
                    return std::unexpected(std::move(r.error()));
                  break;
                case external_kind::tag:
                  if (imp.tag.attribute != 0x00)
                    return std::unexpected("invalid WebAssembly tag attribute");
                  payload.push_back(imp.tag.attribute);
                  append_uleb32(payload, imp.tag.type_index);
                  break;
                default: return std::unexpected("invalid WebAssembly import kind");
              }
            }
            append_section(out, section_id::import, payload);
            break;
          }
          case section_id::function: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.functions.size()));
            for (std::uint32_t type_idx : m.functions) append_uleb32(payload, type_idx);
            append_section(out, section_id::function, payload);
            break;
          }
          case section_id::table: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.tables.size()));
            for (const auto& tab : m.tables)
              if (auto r = append_table_type(payload, tab, true); !r) return std::unexpected(std::move(r.error()));
            append_section(out, section_id::table, payload);
            break;
          }
          case section_id::memory: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.memories.size()));
            for (const auto& mem : m.memories)
              if (auto r = append_limits(payload, mem); !r) return std::unexpected(std::move(r.error()));
            append_section(out, section_id::memory, payload);
            break;
          }
          case section_id::tag: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.tags.size()));
            for (const auto& tag : m.tags) {
              if (tag.attribute != 0x00)
                return std::unexpected("invalid WebAssembly tag attribute");
              payload.push_back(tag.attribute);
              append_uleb32(payload, tag.type_index);
            }
            append_section(out, section_id::tag, payload);
            break;
          }
          case section_id::global: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.globals.size()));
            for (const auto& g : m.globals) {
              if (auto r = append_global_type(payload, g.type); !r) return std::unexpected(std::move(r.error()));
              if (auto r = append_const_expr(payload, g.init_expr, "global init"); !r)
                return std::unexpected(std::move(r.error()));
            }
            append_section(out, section_id::global, payload);
            break;
          }
          case section_id::export_sec: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.exports.size()));
            for (const auto& exp : m.exports) {
              append_name(payload, exp.name);
              if (static_cast<std::uint8_t>(exp.kind) > static_cast<std::uint8_t>(external_kind::tag))
                return std::unexpected("invalid WebAssembly export kind");
              payload.push_back(static_cast<std::uint8_t>(exp.kind));
              append_uleb32(payload, exp.index);
            }
            append_section(out, section_id::export_sec, payload);
            break;
          }
          case section_id::start: {
            bytes payload;
            append_uleb32(payload, *m.start_func);
            append_section(out, section_id::start, payload);
            break;
          }
          case section_id::element: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.elements.size()));
            for (const auto& elem : m.elements) {
              if (elem.flags > 7) return std::unexpected("invalid WebAssembly element segment flags");
              append_uleb32(payload, elem.flags);
              const bool active = (elem.flags & 1u) == 0;
              const bool has_table_idx = active && ((elem.flags & 2u) != 0);
              const bool uses_exprs = (elem.flags & 4u) != 0;
              const bool has_kind_or_type = elem.flags != 0 && elem.flags != 4;

              if (has_table_idx) append_uleb32(payload, elem.table_index);
              if (active) {
                if (auto r = append_const_expr(payload, elem.offset_expr, "element offset"); !r)
                  return std::unexpected(std::move(r.error()));
              }
              if (has_kind_or_type) {
                if (uses_exprs) {
                  if (!elem.ref_type.is_ref())
                    return std::unexpected("WebAssembly element segment type must be a reference type");
                  if (auto r = append_val_type(payload, elem.ref_type); !r)
                    return std::unexpected(std::move(r.error()));
                } else {
                  if (elem.elem_kind != 0x00)
                    return std::unexpected("invalid WebAssembly element kind");
                  payload.push_back(elem.elem_kind);
                }
              }
              if (uses_exprs) {
                append_uleb32(payload, static_cast<std::uint32_t>(elem.init_exprs.size()));
                for (const auto& expr : elem.init_exprs)
                  if (auto r = append_const_expr(payload, expr, "element init"); !r)
                    return std::unexpected(std::move(r.error()));
              } else {
                append_uleb32(payload, static_cast<std::uint32_t>(elem.func_indices.size()));
                for (std::uint32_t fi : elem.func_indices) append_uleb32(payload, fi);
              }
            }
            append_section(out, section_id::element, payload);
            break;
          }
          case section_id::data_count: {
            bytes payload;
            append_uleb32(payload, *m.data_count);
            append_section(out, section_id::data_count, payload);
            break;
          }
          case section_id::code: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.code.size()));
            for (const auto& body : m.code) {
              if (body.expr.empty() || body.expr.back() != 0x0B)
                return std::unexpected("WebAssembly function body must end with 0x0B");
              bytes encoded_body;
              append_uleb32(encoded_body, static_cast<std::uint32_t>(body.locals.size()));
              std::uint64_t total_locals = 0;
              for (const auto& loc : body.locals) {
                total_locals += loc.count;
                if (total_locals > std::numeric_limits<std::uint32_t>::max())
                  return std::unexpected("WebAssembly function local count exceeds 32-bit limit");
                append_uleb32(encoded_body, loc.count);
                if (auto r = append_val_type(encoded_body, loc.type); !r)
                  return std::unexpected(std::move(r.error()));
              }
              encoded_body.insert(encoded_body.end(), body.expr.begin(), body.expr.end());
              append_uleb32(payload, static_cast<std::uint32_t>(encoded_body.size()));
              payload.insert(payload.end(), encoded_body.begin(), encoded_body.end());
            }
            append_section(out, section_id::code, payload);
            break;
          }
          case section_id::data: {
            bytes payload;
            append_uleb32(payload, static_cast<std::uint32_t>(m.data.size()));
            for (const auto& seg : m.data) {
              const auto mode_u = static_cast<std::uint32_t>(seg.mode);
              if (mode_u > 2) return std::unexpected("invalid WebAssembly data segment mode");
              append_uleb32(payload, mode_u);
              if (seg.mode == data_mode::active_mem) append_uleb32(payload, seg.memory_index);
              if (seg.mode != data_mode::passive) {
                if (auto r = append_const_expr(payload, seg.offset_expr, "data offset"); !r)
                  return std::unexpected(std::move(r.error()));
              }
              append_uleb32(payload, static_cast<std::uint32_t>(seg.bytes.size()));
              payload.insert(payload.end(), seg.bytes.begin(), seg.bytes.end());
            }
            append_section(out, section_id::data, payload);
            break;
          }
          case section_id::custom: break;
        }
        break;
      case emitted_kind::linking: {
        auto payload = encode_linking(m, *m.linking, plan.size());
        if (!payload) return std::unexpected(std::move(payload.error()));
        append_custom_section(out, "linking", *payload);
        break;
      }
      case emitted_kind::target_features: {
        auto payload = encode_target_features(*m.target_features);
        if (!payload) return std::unexpected(std::move(payload.error()));
        append_custom_section(out, "target_features", *payload);
        break;
      }
      case emitted_kind::custom: {
        const auto& sec = m.custom_sections[entry.index];
        append_custom_section(out, sec.name, sec.payload);
        break;
      }
      case emitted_kind::reloc: {
        const auto& sec = m.relocs[entry.index];
        auto payload = encode_reloc_section(sec);
        if (!payload) return std::unexpected(std::move(payload.error()));
        append_custom_section(out, std::format("reloc.{}", sec.name), *payload);
        break;
      }
    }
  }

  return out;
}

std::expected<std::vector<std::uint8_t>, std::string> write_object(const object& o) {
  if (!is_wasm(o.arch))
    return std::unexpected(std::format("{}: expected a wasm32 or wasm64 object", o.name));
  if (!o.wasm)
    return std::unexpected(std::format("{}: WebAssembly object is missing module payload", o.name));
  if (o.arch == target::wasm32 && o.wasm->is_wasm64())
    return std::unexpected(std::format("{}: wasm32 object contains wasm64 module features", o.name));
  if (o.arch == target::wasm64 && o.wasm->linking && o.wasm->linking->target_arch &&
      *o.wasm->linking->target_arch == "wasm32")
    return std::unexpected(std::format("{}: wasm64 object declares wasm32 target_arch", o.name));
  auto encoded = write_module(*o.wasm);
  if (!encoded) return std::unexpected(std::format("{}: {}", o.name, encoded.error()));
  return encoded;
}

}  // namespace ycxx::obj::wasm
