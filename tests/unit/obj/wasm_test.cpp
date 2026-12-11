// Unit tests and black-box oracle fixture generator/parser for ycxx.obj.wasm and Wasm GNU archives.
import std;
import ycxx.engine;
import ycxx.hash;
import ycxx.obj;
import ycxx.obj.archive;
import ycxx.obj.elf;
import ycxx.obj.wasm;
import ycxx.unit;

using ycxx::unit::check;
namespace obj = ycxx::obj;
namespace wasm = ycxx::obj::wasm;

// Hard compile-time gates: obj::object and wasm::module MUST remain P2996 reflection-compatible.
static_assert(ycxx::fingerprintable<obj::object>);
static_assert(ycxx::engine::serializable<obj::object>);
static_assert(ycxx::fingerprintable<wasm::module>);
static_assert(ycxx::engine::serializable<wasm::module>);

namespace {

using bytes = std::vector<std::uint8_t>;

bytes i32_const_expr(std::int32_t v) {
  bytes out = {0x41};
  wasm::append_sleb32(out, v);
  out.push_back(0x0B);
  return out;
}

bytes i64_const_expr(std::int64_t v) {
  bytes out = {0x42};
  wasm::append_sleb64(out, v);
  out.push_back(0x0B);
  return out;
}

std::uint32_t uleb32_len(std::uint32_t v) {
  bytes tmp;
  wasm::append_uleb32(tmp, v);
  return static_cast<std::uint32_t>(tmp.size());
}

// Compute the byte offset of each body's `expr[0]` within the encoded Code section payload.
std::vector<std::uint32_t> code_expr_offsets(const wasm::module& m) {
  std::vector<std::uint32_t> offsets;
  offsets.reserve(m.code.size());
  std::uint32_t pos = uleb32_len(static_cast<std::uint32_t>(m.code.size()));
  for (const auto& body : m.code) {
    bytes locals_enc;
    wasm::append_uleb32(locals_enc, static_cast<std::uint32_t>(body.locals.size()));
    for (const auto& loc : body.locals) {
      wasm::append_uleb32(locals_enc, loc.count);
      locals_enc.push_back(static_cast<std::uint8_t>(loc.type.kind));
      if (loc.type.kind == wasm::val_kind::ref_null || loc.type.kind == wasm::val_kind::ref)
        wasm::append_sleb33(locals_enc, loc.type.heap_type);
    }
    const auto body_size = static_cast<std::uint32_t>(locals_enc.size() + body.expr.size());
    pos += uleb32_len(body_size);
    pos += static_cast<std::uint32_t>(locals_enc.size());
    offsets.push_back(pos);
    pos += static_cast<std::uint32_t>(body.expr.size());
  }
  return offsets;
}

// Compute the byte offset of each segment's `bytes[0]` within the encoded Data section payload.
std::vector<std::uint32_t> data_bytes_offsets(const wasm::module& m) {
  std::vector<std::uint32_t> offsets;
  offsets.reserve(m.data.size());
  std::uint32_t pos = uleb32_len(static_cast<std::uint32_t>(m.data.size()));
  for (const auto& seg : m.data) {
    pos += uleb32_len(static_cast<std::uint32_t>(seg.mode));
    if (seg.mode == wasm::data_mode::active_mem) pos += uleb32_len(seg.memory_index);
    if (seg.mode != wasm::data_mode::passive) pos += static_cast<std::uint32_t>(seg.offset_expr.size());
    pos += uleb32_len(static_cast<std::uint32_t>(seg.bytes.size()));
    offsets.push_back(pos);
    pos += static_cast<std::uint32_t>(seg.bytes.size());
  }
  return offsets;
}

void test_leb128() {
  // uleb32 minimal + 5-byte padded
  const std::array<std::uint32_t, 8> u32_vals = {0u, 1u, 127u, 128u, 16383u, 16384u, 0x7FFFFFFFu, 0xFFFFFFFFu};
  for (std::uint32_t v : u32_vals) {
    bytes buf;
    wasm::append_uleb32(buf, v);
    std::size_t off = 0;
    auto dec = wasm::decode_uleb32(buf, off);
    check(dec.has_value() && *dec == v && off == buf.size(), "minimal uleb32 round-trip");

    bytes pad;
    wasm::append_uleb32_padded5(pad, v);
    check(pad.size() == 5, "padded uleb32 is exactly 5 bytes");
    off = 0;
    auto dec_pad = wasm::decode_uleb32(pad, off);
    check(dec_pad.has_value() && *dec_pad == v && off == 5, "padded uleb32 round-trip");
  }

  // Exact known padded encodings
  {
    bytes b;
    wasm::append_uleb32_padded5(b, 3u);
    check(b == bytes{0x83, 0x80, 0x80, 0x80, 0x00}, "uleb32_padded5(3)");
    b.clear();
    wasm::append_sleb32_padded5(b, -1);
    check(b == bytes{0xFF, 0xFF, 0xFF, 0xFF, 0x7F}, "sleb32_padded5(-1)");
    b.clear();
    wasm::append_sleb64_padded10(b, -1);
    check(b == bytes{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F}, "sleb64_padded10(-1)");
  }

  // uleb64 minimal + 10-byte padded
  const std::array<std::uint64_t, 7> u64_vals = {
      0ull, 1ull, 127ull, 128ull, 0xFFFFFFFFull, 0x100000000ull, std::numeric_limits<std::uint64_t>::max()};
  for (std::uint64_t v : u64_vals) {
    bytes buf;
    wasm::append_uleb64(buf, v);
    std::size_t off = 0;
    auto dec = wasm::decode_uleb64(buf, off);
    check(dec.has_value() && *dec == v && off == buf.size(), "minimal uleb64 round-trip");

    bytes pad;
    wasm::append_uleb64_padded10(pad, v);
    check(pad.size() == 10, "padded uleb64 is exactly 10 bytes");
    off = 0;
    auto dec_pad = wasm::decode_uleb64(pad, off);
    check(dec_pad.has_value() && *dec_pad == v && off == 10, "padded uleb64 round-trip");
  }

  // sleb32 minimal + 5-byte padded
  const std::array<std::int32_t, 9> s32_vals = {
      0, 1, -1, 63, -64, 64, -65, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()};
  for (std::int32_t v : s32_vals) {
    bytes buf;
    wasm::append_sleb32(buf, v);
    std::size_t off = 0;
    auto dec = wasm::decode_sleb32(buf, off);
    check(dec.has_value() && *dec == v && off == buf.size(), "minimal sleb32 round-trip");

    bytes pad;
    wasm::append_sleb32_padded5(pad, v);
    check(pad.size() == 5, "padded sleb32 is exactly 5 bytes");
    off = 0;
    auto dec_pad = wasm::decode_sleb32(pad, off);
    check(dec_pad.has_value() && *dec == v && off == 5, "padded sleb32 round-trip");
  }

  // sleb33 boundaries (abstract heap types + 32-bit concrete type indices)
  const std::array<std::int64_t, 7> s33_vals = {
      -23, -16, -12, 0, 64, 0x7FFFFFFFLL, 0xFFFFFFFFLL};
  for (std::int64_t v : s33_vals) {
    bytes buf;
    wasm::append_sleb33(buf, v);
    std::size_t off = 0;
    auto dec = wasm::decode_sleb33(buf, off);
    check(dec.has_value() && *dec == v && off == buf.size(), "sleb33 round-trip");
  }
  {
    bytes b;
    wasm::append_sleb33(b, -16);
    check(b == bytes{0x70}, "sleb33(-16) encodes to funcref 0x70");
  }

  // sleb64 minimal + 10-byte padded
  const std::array<std::int64_t, 10> s64_vals = {
      0, 1, -1, 63, -64, 0x100000000LL, -0x100000001LL,
      std::numeric_limits<std::int32_t>::min(),
      std::numeric_limits<std::int64_t>::min(),
      std::numeric_limits<std::int64_t>::max()};
  for (std::int64_t v : s64_vals) {
    bytes buf;
    wasm::append_sleb64(buf, v);
    std::size_t off = 0;
    auto dec = wasm::decode_sleb64(buf, off);
    check(dec.has_value() && *dec == v && off == buf.size(), "minimal sleb64 round-trip");

    bytes pad;
    wasm::append_sleb64_padded10(pad, v);
    check(pad.size() == 10, "padded sleb64 is exactly 10 bytes");
    off = 0;
    auto dec_pad = wasm::decode_sleb64(pad, off);
    check(dec_pad.has_value() && *dec_pad == v && off == 10, "padded sleb64 round-trip");
  }

  // Malformed LEB128/SLEB128 rejection
  auto reject_u32 = [](bytes b, std::string_view label) {
    std::size_t off = 0;
    check(!wasm::decode_uleb32(b, off).has_value(), label);
  };
  auto reject_u64 = [](bytes b, std::string_view label) {
    std::size_t off = 0;
    check(!wasm::decode_uleb64(b, off).has_value(), label);
  };
  auto reject_s32 = [](bytes b, std::string_view label) {
    std::size_t off = 0;
    check(!wasm::decode_sleb32(b, off).has_value(), label);
  };
  auto reject_s33 = [](bytes b, std::string_view label) {
    std::size_t off = 0;
    check(!wasm::decode_sleb33(b, off).has_value(), label);
  };
  auto reject_s64 = [](bytes b, std::string_view label) {
    std::size_t off = 0;
    check(!wasm::decode_sleb64(b, off).has_value(), label);
  };

  reject_u32({}, "empty uleb32");
  reject_u32({0x80}, "truncated uleb32");
  reject_u32({0x80, 0x80, 0x80, 0x80, 0x80, 0x00}, "6-byte uleb32");
  reject_u32({0x80, 0x80, 0x80, 0x80, 0x10}, "uleb32 bad high bits");
  reject_u64({0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x02}, "uleb64 bad high bits");
  reject_u64({0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x00}, "11-byte uleb64");
  reject_s32({0x80, 0x80, 0x80, 0x80, 0x08}, "sleb32 bad positive high bit");
  reject_s32({0x80, 0x80, 0x80, 0x80, 0x70}, "sleb32 bad negative high bit");
  reject_s33({0x80, 0x80, 0x80, 0x80, 0x20}, "sleb33 bad high bits");
  reject_s64({0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01}, "sleb64 bad high byte 0x01");
  reject_s64({0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x7E}, "sleb64 bad high byte 0x7E");
}

void test_wasm3_canonical_and_relocs() {
  // Build a comprehensive Wasm 3.0 + memory64 + table64 + linking v2 + all 27 relocs module.
  wasm::module m;
  m.types.push_back({{wasm::val_type::i32(), wasm::val_type::i64(), wasm::val_type::f32(),
                      wasm::val_type::f64(), wasm::val_type::v128()},
                     {wasm::val_type::funcref(), wasm::val_type::externref()}});
  m.types.push_back({{wasm::val_type::ref_null(0), wasm::val_type::ref(-16)}, {wasm::val_type::i64()}});
  m.types.push_back({{}, {}});

  // All 5 import kinds
  m.imports.push_back({"env", "imp_fn", wasm::external_kind::func, 2, {}, {}, {}, {}});
  m.imports.push_back({"env", "__indirect_function_table", wasm::external_kind::table, 0,
                       {wasm::val_type::funcref(), wasm::limits::make_64(1, 64), std::nullopt}, {}, {}, {}});
  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       wasm::limits::make_64(1, 16, true), {}, {}});
  m.imports.push_back({"env", "__stack_pointer", wasm::external_kind::global, 0, {}, {},
                       {wasm::val_type::i64(), true}, {}});
  m.imports.push_back({"env", "cpp_exc", wasm::external_kind::tag, 0, {}, {}, {}, {0, 2}});

  // Functions
  m.functions = {2, 1};

  // Tables: standard 32-bit + Wasm 3.0 extended init-expr table64
  m.tables.push_back({wasm::val_type::externref(), wasm::limits::make_32(2, 10), std::nullopt});
  m.tables.push_back({wasm::val_type::funcref(), wasm::limits::make_64(1), bytes{0xD0, 0x70, 0x0B}});

  // Memories: 32-bit shared + 64-bit unshared
  m.memories.push_back(wasm::limits::make_32(1, 4, true));
  m.memories.push_back(wasm::limits::make_64(2));

  // Tag (ID 13 -- must appear BEFORE Global ID 6!)
  m.tags.push_back({0, 2});

  // Globals (including constant expr containing immediate byte 0x0B and extended-const i32.add!)
  m.globals.push_back({{wasm::val_type::i32(), false}, bytes{0x41, 0x0B, 0x41, 0x01, 0x6A, 0x0B}});
  m.globals.push_back({{wasm::val_type::i64(), true}, i64_const_expr(0x123456789LL)});

  // Exports (all 5 kinds)
  m.exports.push_back({"f0", wasm::external_kind::func, 1});
  m.exports.push_back({"t0", wasm::external_kind::table, 1});
  m.exports.push_back({"m0", wasm::external_kind::memory, 0});
  m.exports.push_back({"g0", wasm::external_kind::global, 1});
  m.exports.push_back({"e0", wasm::external_kind::tag, 1});

  // Start
  m.start_func = 1;

  // Elements: ALL 8 flags 0..7!
  m.elements.push_back({0, 0, i64_const_expr(1), 0, wasm::val_type::funcref(), {1}, {}});
  m.elements.push_back({1, 0, {}, 0, wasm::val_type::funcref(), {1, 2}, {}});
  m.elements.push_back({2, 0, i64_const_expr(2), 0, wasm::val_type::funcref(), {2}, {}});
  m.elements.push_back({3, 0, {}, 0, wasm::val_type::funcref(), {1}, {}});
  m.elements.push_back({4, 0, i64_const_expr(3), 0, wasm::val_type::funcref(), {}, {bytes{0xD2, 0x01, 0x0B}}});
  m.elements.push_back({5, 0, {}, 0, wasm::val_type::externref(), {}, {bytes{0xD0, 0x6F, 0x0B}}});
  m.elements.push_back({6, 1, i32_const_expr(0), 0, wasm::val_type::externref(), {}, {bytes{0xD0, 0x6F, 0x0B}}});
  m.elements.push_back({7, 0, {}, 0, wasm::val_type::funcref(), {}, {bytes{0xD2, 0x02, 0x0B}}});

  // Code: enough bytes in body 0 to cover offsets for all 27 relocs (27 * 10 = 270 bytes of nop + end)
  bytes big_body(280, 0x01);  // nop
  big_body.push_back(0x0B);   // end
  m.code.push_back({{{2, wasm::val_type::i64()}, {1, wasm::val_type::ref_null(0)}}, big_body});
  m.code.push_back({{}, {0x42, 0x2A, 0x0B}});

  // Data: active mem 0, passive 1, active mem x 2
  m.data.push_back({wasm::data_mode::active_mem0, 0, i64_const_expr(0), bytes(32, 0xAA)});
  m.data.push_back({wasm::data_mode::passive, 0, {}, bytes{1, 2, 3, 4, 5, 6, 7, 8}});
  m.data.push_back({wasm::data_mode::active_mem, 1, i32_const_expr(16), bytes(16, 0x55)});
  m.data_count = static_cast<std::uint32_t>(m.data.size());

  // Custom sections: .debug_info after Data (relocatable!), producers before target_features, extra after features
  m.custom_sections.push_back({".debug_info", bytes(16, 0x00), wasm::section_slot::after_data});
  m.custom_sections.push_back({"producers", bytes{0x00}, wasm::section_slot::after_relocs});
  m.custom_sections.push_back({"name", bytes{0x01, 0x00}, wasm::section_slot::after_features});

  // Compute section layout BEFORE adding relocs so target_section_index & SYMTAB_SECTION are exact!
  m.linking.emplace();
  m.target_features = std::vector<wasm::target_feature>{
      {wasm::feature_prefix::used, "memory64"},
      {wasm::feature_prefix::used, "mutable-globals"},
      {wasm::feature_prefix::disallowed, "atomics"},
  };
  const auto layout = wasm::compute_section_layout(m);
  check(layout.tag && layout.global && *layout.tag < *layout.global, "Tag (13) emitted before Global (6)");
  check(layout.data_count && layout.code && *layout.data_count < *layout.code, "DataCount (12) emitted before Code (10)");

  // Linking v2 subsections 5..9 + unknown subsection 99
  auto& link = *m.linking;
  link.segments = {
      {".data.a", 3, wasm::segment_flags::retain},
      {".rodata.str", 0, wasm::segment_flags::strings},
      {".tdata.x", 4, wasm::segment_flags::tls},
  };
  using namespace wasm::symbol_flags;
  link.symbols = {
      // 0: undefined function without explicit name (name from import 0 "imp_fn")
      {wasm::symbol_kind::function, binding_global | undefined, {}, 0, 0, 0, 0, 0},
      // 1: undefined function WITH explicit name
      {wasm::symbol_kind::function, binding_weak | undefined | explicit_name, "imp_alias", 0, 0, 0, 0, 0},
      // 2: defined function (exported, no_strip)
      {wasm::symbol_kind::function, binding_global | exported | no_strip, "def_fn", 1, 0, 0, 0, 0},
      // 3: defined data (segment 0)
      {wasm::symbol_kind::data, binding_global | visibility_hidden, "def_data", 0, 0, 0, 16, 0},
      // 4: undefined data
      {wasm::symbol_kind::data, binding_weak | undefined, "undef_data", 0, 0, 0, 0, 0},
      // 5: COMMON data (spec Linking.md: size + align_log2 u8)
      {wasm::symbol_kind::data, binding_common, "common_data", 0, 0, 0, 64, 4},
      // 6: ABSOLUTE data
      {wasm::symbol_kind::data, binding_global | absolute, "abs_sym", 0, 0, 0x1000, 0, 0},
      // 7: TLS data
      {wasm::symbol_kind::data, binding_local | tls, "tls_sym", 0, 2, 0, 8, 0},
      // 8: defined global
      {wasm::symbol_kind::global, binding_global, "def_glob", 1, 0, 0, 0, 0},
      // 9: section symbol (.debug_info)
      {wasm::symbol_kind::section, binding_local, {}, layout.custom_indices[0], 0, 0, 0, 0},
      // 10: defined event (tag 1)
      {wasm::symbol_kind::event, binding_global, "def_tag", 1, 0, 0, 0, 0},
      // 11: undefined table (import table 0)
      {wasm::symbol_kind::table, binding_global | undefined, {}, 0, 0, 0, 0, 0},
  };
  link.init_funcs = {{65535, 2}};
  link.comdats = {{"grp_comdat", 0, {{wasm::comdat_kind::function, 1}, {wasm::comdat_kind::data, 0}}}};
  link.target_arch = "wasm64";
  link.extra_subsections = {{99, bytes{0xDE, 0xAD, 0xBE, 0xEF}}};

  // Reloc section covering ALL 27 relocation types (0..26), including 64-bit positive & negative addends!
  wasm::reloc_section code_relocs{"CODE", *layout.code, {}, wasm::section_slot::after_linking};
  const auto expr_offs = code_expr_offsets(m);
  std::uint32_t cur_off = expr_offs[0];
  for (std::uint8_t t = 0; t <= wasm::max_reloc_type; ++t) {
    const auto rt = static_cast<wasm::reloc_type>(t);
    std::uint32_t idx = 2;  // function sym by default
    std::int64_t addend = 0;
    if (rt == wasm::reloc_type::type_index_leb) idx = 1;
    else if (rt == wasm::reloc_type::global_index_leb || rt == wasm::reloc_type::global_index_i32) idx = 8;
    else if (rt == wasm::reloc_type::section_offset_i32) idx = 9;
    else if (rt == wasm::reloc_type::event_index_leb) idx = 10;
    else if (rt == wasm::reloc_type::table_number_leb) idx = 11;
    else if (rt == wasm::reloc_type::memory_addr_leb || rt == wasm::reloc_type::memory_addr_sleb ||
             rt == wasm::reloc_type::memory_addr_i32 || rt == wasm::reloc_type::memory_addr_rel_sleb ||
             rt == wasm::reloc_type::memory_addr_leb64 || rt == wasm::reloc_type::memory_addr_sleb64 ||
             rt == wasm::reloc_type::memory_addr_i64 || rt == wasm::reloc_type::memory_addr_rel_sleb64 ||
             rt == wasm::reloc_type::memory_addr_tls_sleb || rt == wasm::reloc_type::memory_addr_locrel_i32 ||
             rt == wasm::reloc_type::memory_addr_tls_sleb64) {
      idx = 3;
    }
    if (wasm::has_addend(rt)) {
      if (rt == wasm::reloc_type::memory_addr_sleb64) addend = 0x100000000LL;
      else if (rt == wasm::reloc_type::memory_addr_i64) addend = -0x100000001LL;
      else addend = -12 + static_cast<std::int64_t>(t);
    }
    code_relocs.entries.push_back({rt, cur_off, idx, addend});
    cur_off += wasm::reloc_patch_width(rt);
  }
  m.relocs.push_back(std::move(code_relocs));
  // Custom section relocation: offset 0 is relative to custom payload AFTER ".debug_info" name!
  m.relocs.push_back({".debug_info", layout.custom_indices[0],
                      {{wasm::reloc_type::section_offset_i32, 0, 9, 4}},
                      wasm::section_slot::after_linking});

  obj::object obj_in;
  obj_in.name = "full_wasm64.o";
  obj_in.arch = obj::target::wasm64;
  obj_in.wasm = m;

  auto encoded = wasm::write_object(obj_in);
  check(encoded.has_value(), encoded ? "write full wasm64 object" : encoded.error());
  if (!encoded) return;

  // Verify raw wire section ID order (Tag 13 before Global 6, DataCount 12 before Code 10)
  {
    std::vector<std::uint8_t> sec_ids;
    std::size_t off = 8;
    while (off < encoded->size()) {
      const std::uint8_t id = (*encoded)[off++];
      auto len = wasm::decode_uleb32(*encoded, off);
      check(len.has_value(), "section length decodes");
      if (!len) break;
      sec_ids.push_back(id);
      off += *len;
    }
    const std::vector<std::uint8_t> expected_std_prefix = {1, 2, 3, 4, 5, 13, 6, 7, 8, 9, 12, 10, 11};
    check(sec_ids.size() >= expected_std_prefix.size() &&
              std::equal(expected_std_prefix.begin(), expected_std_prefix.end(), sec_ids.begin()),
          "canonical Wasm 3.0 section ID order (Tag 13 < Global 6, DataCount 12 < Code 10)");
  }

  auto decoded = wasm::read_object(*encoded, "full_wasm64.o");
  check(decoded.has_value(), decoded ? "read full wasm64 object" : decoded.error());
  if (!decoded) return;
  check(decoded->arch == obj::target::wasm64, "decoded target is wasm64");
  check(decoded->wasm.has_value() && *decoded->wasm == m, "decoded wasm::module matches input exactly");
  check(wasm::symbol_display_name(*decoded->wasm, decoded->wasm->linking->symbols[0]) == "imp_fn",
        "implicit import name resolved for undefined function symbol");
  check(wasm::symbol_display_name(*decoded->wasm, decoded->wasm->linking->symbols[1]) == "imp_alias",
        "explicit name preserved for undefined function symbol");

  // Re-encode and verify byte-for-byte + object equality + fingerprint equality
  auto reencoded = wasm::write_object(*decoded);
  check(reencoded.has_value() && *reencoded == *encoded, "byte-identical round-trip emission");
  auto redecoded = wasm::read_object(*reencoded, "full_wasm64.o");
  check(redecoded.has_value() && *redecoded == *decoded, "obj::object operator== round-trip");
  check(ycxx::fingerprint(*redecoded) == ycxx::fingerprint(*decoded), "ycxx::fingerprint round-trip");

  // Verify ycxx::engine::serialize / deserialize runtime round-trip
  ycxx::engine::Sink sink;
  ycxx::engine::serialize(sink, *decoded);
  ycxx::engine::Source src(sink.bytes());
  const auto deserialized = ycxx::engine::deserialize<obj::object>(src);
  check(!src.failed() && src.done(), "engine::deserialize consumes all bytes cleanly");
  check(deserialized == *decoded, "engine::serialize/deserialize obj::object round-trip");
  check(ycxx::fingerprint(deserialized) == ycxx::fingerprint(*decoded),
        "engine::deserialize preserves ycxx::fingerprint");

  // Verify has_addend count == 14 across 0..26
  int addend_count = 0;
  for (std::uint8_t t = 0; t <= wasm::max_reloc_type; ++t)
    if (wasm::has_addend(static_cast<wasm::reloc_type>(t))) ++addend_count;
  check(addend_count == 14, "exactly 14 of 27 relocation types carry an addend");
}

void test_malformed_inputs() {
  auto expect_err = [](const bytes& b, std::string_view label) {
    auto r = wasm::read_module(b, "bad.o");
    check(!r.has_value(), label);
  };

  expect_err({}, "empty input rejected");
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00}, "truncated 7-byte header rejected");
  expect_err({0x7F, 'E', 'L', 'F', 0x01, 0x00, 0x00, 0x00}, "bad magic rejected");
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x02, 0x00, 0x00, 0x00}, "version 2 rejected");
  // Unknown section ID 14
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 14, 0}, "unknown section id 14 rejected");
  // Duplicate Type section
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 1, 1, 0, 1, 1, 0}, "duplicate Type section rejected");
  // Global (6) before Tag (13) -- out of order!
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 6, 1, 0, 13, 1, 0}, "Global before Tag rejected");
  // Code (10) before DataCount (12) -- out of order!
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 10, 1, 0, 12, 1, 0}, "Code before DataCount rejected");
  // Invalid limits flags 0x08 in Memory section
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 5, 3, 1, 0x08, 0}, "limits flags 0x08 rejected");
  // Linking version 1 rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 0, 9, 7, 'l', 'i', 'n', 'k', 'i', 'n', 'g', 1},
             "linking version 1 rejected");
  // WASM_INIT_FUNCS (6) before WASM_SYMBOL_TABLE (8) rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 0, 12, 7, 'l', 'i', 'n', 'k', 'i', 'n', 'g', 2, 6, 1, 0},
             "WASM_INIT_FUNCS before WASM_SYMBOL_TABLE rejected");
  // reloc.CODE before linking rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 0, 13, 10, 'r', 'e', 'l', 'o', 'c', '.', 'C', 'O', 'D',
              'E', 0, 0},
             "reloc section before linking rejected");
  // target_features with disallowed '=' prefix (0x3D) rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 0, 21, 15, 't', 'a', 'r', 'g', 'e', 't', '_', 'f', 'e',
              'a', 't', 'u', 'r', 'e', 's', 1, 0x3D, 2, 'o', 'k'},
             "target_features '=' prefix rejected");
  // target_features duplicate name rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, 0, 24, 15, 't', 'a', 'r', 'g', 'e', 't', '_', 'f', 'e',
              'a', 't', 'u', 'r', 'e', 's', 2, 0x2B, 1, 'a', 0x2D, 1, 'a'},
             "duplicate target_features rejected");
  // Unknown reloc type 27 rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
              10, 5, 1, 3, 0, 0x01, 0x0B,  // (missing function section caught earlier; use valid empty data instead)
              11, 6, 1, 1, 4, 1, 2, 3, 4},
             "code without function section rejected");
  // Valid data section + linking + reloc with unknown type 27
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
              11, 7, 1, 1, 4, 1, 2, 3, 4,  // section 0: Data (7 bytes payload)
              0, 9, 7, 'l', 'i', 'n', 'k', 'i', 'n', 'g', 2,  // section 1: linking v2
              0, 16, 10, 'r', 'e', 'l', 'o', 'c', '.', 'D', 'A', 'T', 'A', 0, 1, 27, 0, 0},
             "unknown reloc type 27 rejected");
  // Reloc offset past end of target section payload rejected
  expect_err({0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
              11, 7, 1, 1, 4, 1, 2, 3, 4,
              0, 20, 7, 'l', 'i', 'n', 'k', 'i', 'n', 'g', 2, 8, 9, 1, 1, 0, 1, 'x', 0, 0, 4,
              0, 17, 10, 'r', 'e', 'l', 'o', 'c', '.', 'D', 'A', 'T', 'A', 0, 1, 5, 4, 0, 0},
             "reloc offset + width past target section rejected");

  // write_object validation
  obj::object bad_obj;
  bad_obj.name = "bad.o";
  bad_obj.arch = obj::target::x86_64_linux;
  check(!wasm::write_object(bad_obj).has_value(), "write_object rejects non-wasm arch");
  bad_obj.arch = obj::target::wasm32;
  check(!wasm::write_object(bad_obj).has_value(), "write_object rejects missing wasm payload");
  bad_obj.wasm.emplace();
  bad_obj.wasm->memories.push_back(wasm::limits::make_64(1));
  check(!wasm::write_object(bad_obj).has_value(), "write_object rejects wasm64 features in wasm32 object");

  // Helper builders for raw Wasm binary crafting in negative tests
  auto make_sec = [](std::uint8_t sid, const bytes& payload) {
    bytes out = {sid};
    wasm::append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
  };
  auto make_name = [](std::string_view s) {
    bytes out;
    wasm::append_uleb32(out, static_cast<std::uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
    return out;
  };
  auto make_custom = [&](std::string_view cname, const bytes& payload) {
    bytes full = make_name(cname);
    full.insert(full.end(), payload.begin(), payload.end());
    return make_sec(0, full);
  };
  auto make_mod = [](std::initializer_list<bytes> secs) {
    bytes out = {0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00};
    for (const auto& s : secs) out.insert(out.end(), s.begin(), s.end());
    return out;
  };
  auto make_link_sub = [](std::uint8_t stype, const bytes& payload) {
    bytes out = {stype};
    wasm::append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
  };
  auto make_linking = [&](std::initializer_list<bytes> subs) {
    bytes p = {2};
    for (const auto& s : subs) p.insert(p.end(), s.begin(), s.end());
    return make_custom("linking", p);
  };
  const bytes u32_max = {0xFF, 0xFF, 0xFF, 0xFF, 0x0F};

  // --- [P0] All 22+ 0xFFFFFFFF vector count OOM rejections ---
  expect_err(make_mod({make_sec(1, u32_max)}), "OOM guard: type count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(1, {1, 0x60, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})}), "OOM guard: type params 0xFFFFFFFF");
  expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})}), "OOM guard: type results 0xFFFFFFFF");
  expect_err(make_mod({make_sec(2, u32_max)}), "OOM guard: import count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(3, u32_max)}), "OOM guard: function count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(4, u32_max)}), "OOM guard: table count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(5, u32_max)}), "OOM guard: memory count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(13, u32_max)}), "OOM guard: tag count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(6, u32_max)}), "OOM guard: global count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(7, u32_max)}), "OOM guard: export count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(9, u32_max)}), "OOM guard: element count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(9, {1, 0, 0x41, 0, 0x0B, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})}),
             "OOM guard: element func_indices 0xFFFFFFFF");
  expect_err(make_mod({make_sec(9, {1, 4, 0x41, 0, 0x0B, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})}),
             "OOM guard: element init_exprs 0xFFFFFFFF");
  expect_err(make_mod({make_sec(10, u32_max)}), "OOM guard: code count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}),
                       make_sec(10, {1, 6, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0B})}),
             "OOM guard: code locals count 0xFFFFFFFF");
  expect_err(make_mod({make_sec(11, u32_max)}), "OOM guard: data count 0xFFFFFFFF");
  expect_err(make_mod({make_linking({make_link_sub(5, u32_max)})}), "OOM guard: WASM_SEGMENT_INFO 0xFFFFFFFF");
  expect_err(make_mod({make_linking({make_link_sub(8, u32_max)})}), "OOM guard: WASM_SYMBOL_TABLE 0xFFFFFFFF");
  expect_err(make_mod({make_linking({make_link_sub(8, {0}), make_link_sub(6, u32_max)})}),
             "OOM guard: WASM_INIT_FUNCS 0xFFFFFFFF");
  expect_err(make_mod({make_linking({make_link_sub(7, u32_max)})}), "OOM guard: WASM_COMDAT_INFO 0xFFFFFFFF");
  expect_err(make_mod({make_linking({make_link_sub(7, {1, 1, 'c', 0, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})})}),
             "OOM guard: WASM_COMDAT_INFO symbols 0xFFFFFFFF");
  expect_err(make_mod({make_sec(11, {1, 1, 4, 1, 2, 3, 4}), make_linking({}),
                       make_custom("reloc.DATA", {0, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F})}),
             "OOM guard: reloc entries 0xFFFFFFFF");
  expect_err(make_mod({make_custom("target_features", u32_max)}), "OOM guard: target_features 0xFFFFFFFF");

  // --- Code locals u32 cumulative overflow (read + write) ---
  expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}),
                       make_sec(10, {1, 10, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x7F, 1, 0x7F, 0x0B})}),
             "code locals u32 cumulative overflow rejected on read");
  {
    wasm::module bad;
    bad.types.push_back({{}, {}});
    bad.functions = {0};
    bad.code.push_back({{{0xFFFFFFFFu, wasm::val_type::i32()}, {1u, wasm::val_type::i32()}}, {0x0B}});
    check(!wasm::write_module(bad).has_value(), "code locals u32 cumulative overflow rejected on write");
  }

  // --- Limits validation (min > max, shared without max, shared table, 32-bit overflow) ---
  expect_err(make_mod({make_sec(5, {1, 0x01, 10, 5})}), "read: 32-bit limits min > max rejected");
  expect_err(make_mod({make_sec(5, {1, 0x05, 10, 5})}), "read: 64-bit limits min > max rejected");
  expect_err(make_mod({make_sec(5, {1, 0x02, 1})}), "read: shared 32-bit limits without max rejected");
  expect_err(make_mod({make_sec(5, {1, 0x06, 1})}), "read: shared 64-bit limits without max rejected");
  expect_err(make_mod({make_sec(4, {1, 0x70, 0x03, 1, 2})}), "read: shared defined table rejected");
  expect_err(make_mod({make_sec(4, {1, 0x70, 0x07, 1, 2})}), "read: shared 64-bit defined table rejected");
  expect_err(make_mod({make_sec(2, {1, 1, 'e', 1, 't', 1, 0x70, 0x03, 1, 2})}), "read: shared imported table rejected");
  {
    wasm::module bad;
    bad.memories.push_back(wasm::limits::make_32(10, 5));
    check(!wasm::write_module(bad).has_value(), "write: 32-bit limits min > max rejected");
    bad.memories[0] = wasm::limits::make_64(10, 5);
    check(!wasm::write_module(bad).has_value(), "write: 64-bit limits min > max rejected");
    bad.memories[0] = wasm::limits{wasm::limits_flags::shared, 1, std::nullopt};
    check(!wasm::write_module(bad).has_value(), "write: shared limits without max rejected");
    bad.memories[0] = wasm::limits{0, 0x100000000ULL, std::nullopt};
    check(!wasm::write_module(bad).has_value(), "write: 32-bit limits exceeding uint32_t rejected");
    bad.memories.clear();
    bad.tables.push_back({wasm::val_type::funcref(), wasm::limits::make_32(1, 2, true), std::nullopt});
    check(!wasm::write_module(bad).has_value(), "write: shared defined table rejected");
    bad.tables.clear();
    bad.imports.push_back({"e", "t", wasm::external_kind::table, 0,
                           {wasm::val_type::funcref(), wasm::limits::make_64(1, 2, true), std::nullopt}, {}, {}, {}});
    check(!wasm::write_module(bad).has_value(), "write: shared imported table rejected");
  }

  // --- WASM_COMDAT_INFO index & import validation (all 6 kinds, read + write) ---
  {
    const bytes base_type = make_sec(1, {1, 0x60, 0, 0});
    // 1 import of each kind: func 0, table 0, global 0, tag 0
    const bytes base_imp = make_sec(2, {4,
        1, 'e', 1, 'f', 0, 0,
        1, 'e', 1, 't', 1, 0x70, 0, 1,
        1, 'e', 1, 'g', 3, 0x7F, 0,
        1, 'e', 1, 'x', 4, 0, 0});
    const bytes base_fn = make_sec(3, {1, 0});
    const bytes base_tab = make_sec(4, {1, 0x70, 0, 1});
    const bytes base_tag = make_sec(13, {1, 0, 0});
    const bytes base_glob = make_sec(6, {1, 0x7F, 0, 0x41, 0, 0x0B});
    const bytes base_code = make_sec(10, {1, 2, 0, 0x0B});
    const bytes base_data = make_sec(11, {1, 1, 1, 0xAA});
    auto comdat_mod = [&](std::uint8_t ckind, std::uint32_t idx) {
      bytes sub = {1, 1, 'c', 0, 1, ckind};
      wasm::append_uleb32(sub, idx);
      return make_mod({base_type, base_imp, base_fn, base_tab, base_tag, base_glob, base_code, base_data,
                       make_linking({make_link_sub(7, sub)})});
    };
    expect_err(comdat_mod(0, 1), "read: COMDAT data index OOB rejected");
    expect_err(comdat_mod(1, 0), "read: COMDAT imported function index rejected");
    expect_err(comdat_mod(1, 2), "read: COMDAT function index OOB rejected");
    expect_err(comdat_mod(2, 0), "read: COMDAT imported global index rejected");
    expect_err(comdat_mod(2, 2), "read: COMDAT global index OOB rejected");
    expect_err(comdat_mod(3, 0), "read: COMDAT imported event index rejected");
    expect_err(comdat_mod(3, 2), "read: COMDAT event index OOB rejected");
    expect_err(comdat_mod(4, 0), "read: COMDAT imported table index rejected");
    expect_err(comdat_mod(4, 2), "read: COMDAT table index OOB rejected");
    expect_err(comdat_mod(5, 9), "read: COMDAT section index OOB rejected");
    // Valid indices pass!
    check(wasm::read_module(comdat_mod(0, 0), "ok").has_value(), "read: COMDAT valid data index accepted");
    check(wasm::read_module(comdat_mod(1, 1), "ok").has_value(), "read: COMDAT valid defined func index accepted");
    check(wasm::read_module(comdat_mod(5, 8), "ok").has_value(), "read: COMDAT valid section index accepted");

    // Matching write_module checks
    wasm::module wm;
    wm.types.push_back({{}, {}});
    wm.imports.push_back({"e", "f", wasm::external_kind::func, 0, {}, {}, {}, {}});
    wm.functions = {0};
    wm.code.push_back({{}, {0x0B}});
    wm.linking.emplace();
    wm.linking->comdats = {{"c", 0, {{wasm::comdat_kind::function, 0}}}};
    check(!wasm::write_module(wm).has_value(), "write: COMDAT imported function rejected");
    wm.linking->comdats = {{"c", 0, {{wasm::comdat_kind::data, 0}}}};
    check(!wasm::write_module(wm).has_value(), "write: COMDAT OOB data rejected");
    wm.linking->comdats = {{"c", 0, {{wasm::comdat_kind::section, 99}}}};
    check(!wasm::write_module(wm).has_value(), "write: COMDAT OOB section rejected");
  }

  // --- Duplicate linking subsections 5..9 ---
  expect_err(make_mod({make_sec(11, {1, 1, 1, 0}),
                       make_linking({make_link_sub(5, {1, 1, 'a', 0, 0}), make_link_sub(5, {1, 1, 'b', 0, 0})})}),
             "duplicate WASM_SEGMENT_INFO rejected");
  expect_err(make_mod({make_linking({make_link_sub(8, {0}), make_link_sub(8, {0})})}),
             "duplicate WASM_SYMBOL_TABLE rejected");
  expect_err(make_mod({make_linking({make_link_sub(8, {0}), make_link_sub(6, {0}), make_link_sub(6, {0})})}),
             "duplicate WASM_INIT_FUNCS rejected");
  expect_err(make_mod({make_linking({make_link_sub(7, {0}), make_link_sub(7, {0})})}),
             "duplicate WASM_COMDAT_INFO rejected");
  expect_err(make_mod({make_linking({make_link_sub(9, make_name("wasm32")), make_link_sub(9, make_name("wasm64"))})}),
             "duplicate WASM_TARGET_ARCH rejected");

  // --- COMMON symbol validation & alignment bounds (read + write) ---
  expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}), make_sec(10, {1, 2, 0, 0x0B}),
                       make_linking({make_link_sub(8, {1, 0, 0x03, 0, 1, 'f'})})}),
             "read: COMMON on function symbol rejected");
  expect_err(make_mod({make_linking({make_link_sub(8, {1, 1, 0x13, 1, 'x'})})}),
             "read: COMMON | UNDEFINED data symbol rejected");
  expect_err(make_mod({make_linking({make_link_sub(8, {1, 1, 0x03, 1, 'x', 4, 32})})}),
             "read: COMMON align=32 on wasm32 rejected");
  expect_err(make_mod({make_sec(5, {1, 0x04, 1}),
                       make_linking({make_link_sub(8, {1, 1, 0x03, 1, 'x', 4, 64})})}),
             "read: COMMON align=64 on wasm64 rejected");
  expect_err(make_mod({make_sec(11, {1, 1, 4, 0, 0, 0, 0}),
                       make_linking({make_link_sub(5, {1, 1, 'd', 32, 0})})}),
             "read: segment align=32 on wasm32 rejected");
  {
    wasm::module wm;
    wm.linking.emplace();
    wm.linking->symbols.push_back({wasm::symbol_kind::function, wasm::symbol_flags::binding_common, "f", 0, 0, 0, 0, 0});
    check(!wasm::write_module(wm).has_value(), "write: COMMON on function rejected");
    wm.linking->symbols[0] = {wasm::symbol_kind::data,
                              wasm::symbol_flags::binding_common | wasm::symbol_flags::undefined, "d", 0, 0, 0, 0, 0};
    check(!wasm::write_module(wm).has_value(), "write: COMMON | UNDEFINED rejected");
    wm.linking->symbols[0] = {wasm::symbol_kind::data, wasm::symbol_flags::binding_common, "d", 0, 0, 0, 4, 32};
    check(!wasm::write_module(wm).has_value(), "write: COMMON align=32 on wasm32 rejected");
    wm.linking->target_arch = "arm64";
    wm.linking->symbols.clear();
    check(!wasm::write_module(wm).has_value(), "write: invalid target_arch 'arm64' rejected");
  }

  // --- Contradictory target_arch == "wasm32" + wasm64 features ---
  expect_err(make_mod({make_sec(5, {1, 0x04, 1}), make_linking({make_link_sub(9, make_name("wasm32"))})}),
             "read: contradictory target_arch 'wasm32' + memory64 rejected");
  expect_err(make_mod({make_linking({make_link_sub(9, make_name("wasm32"))}),
                       make_custom("target_features", {1, 0x2B, 8, 'm', 'e', 'm', 'o', 'r', 'y', '6', '4'})}),
             "read: contradictory target_arch 'wasm32' + +memory64 feature rejected");
  {
    wasm::module wm;
    wm.memories.push_back(wasm::limits::make_64(1));
    wm.linking.emplace();
    wm.linking->target_arch = "wasm32";
    check(wm.is_wasm64(), "is_wasm64() does not short-circuit on target_arch=='wasm32'");
    check(!wasm::write_module(wm).has_value(), "write_module rejects target_arch=='wasm32' + memory64");
    obj::object o;
    o.name = "contra.o";
    o.arch = obj::target::wasm32;
    o.wasm = wm;
    check(!wasm::write_object(o).has_value(), "write_object rejects contradictory wasm32 + memory64");
  }

  // --- Invalid reloc_section::slot, tag.attribute, elem_kind, duplicate target_features, 32-bit reloc addend ---
  {
    wasm::module wm;
    wm.linking.emplace();
    wm.relocs.push_back({"CODE", 0, {}, wasm::section_slot::after_code});
    check(!wasm::write_module(wm).has_value(), "write_module rejects reloc in pre-linking slot");
    wm.relocs.clear();
    wm.tags.push_back({1, 0});
    check(!wasm::write_module(wm).has_value(), "write_module rejects non-zero tag attribute");
    wm.tags.clear();
    wm.elements.push_back({1, 0, {}, 1, wasm::val_type::funcref(), {}, {}});
    check(!wasm::write_module(wm).has_value(), "write_module rejects non-zero element elem_kind");
    wm.elements.clear();
    wm.target_features = std::vector<wasm::target_feature>{
        {wasm::feature_prefix::used, "simd128"}, {wasm::feature_prefix::disallowed, "simd128"}};
    check(!wasm::write_module(wm).has_value(), "write_module rejects duplicate target_features");
    wm.target_features.reset();
    wm.relocs.push_back({"DATA", 0, {{wasm::reloc_type::memory_addr_i32, 0, 0, 0x100000000LL}},
                         wasm::section_slot::after_linking});
    check(!wasm::write_module(wm).has_value(), "write_module rejects >32-bit addend on 32-bit reloc");
  }
  // 32-bit relocation with >32-bit SLEB64 addend rejected on read
  {
    bytes rp = {0, 1, static_cast<std::uint8_t>(wasm::reloc_type::memory_addr_i32), 0, 0};
    wasm::append_sleb64(rp, 0x100000000LL);
    expect_err(make_mod({make_sec(11, {1, 1, 4, 0, 0, 0, 0}),
                         make_linking({make_link_sub(8, {1, 1, 0, 1, 'x', 0, 0, 4})}),
                         make_custom("reloc.DATA", rp)}),
               "read: >32-bit addend on 32-bit reloc rejected");
  }

  // --- uint32_t wraparound, WASM_INIT_FUNCS non-func, SYMTAB_FUNCTION OOB, R_WASM_TYPE_INDEX_LEB OOB ---
  {
    bytes sym_wrap = {1, 1, 0, 1, 'x', 0};
    wasm::append_uleb32(sym_wrap, 0xFFFFFFFCu);
    wasm::append_uleb32(sym_wrap, 8u);
    expect_err(make_mod({make_sec(11, {1, 1, 4, 0, 0, 0, 0}), make_linking({make_link_sub(8, sym_wrap)})}),
               "read: SYMTAB_DATA uint32 offset+size wraparound rejected");

    bytes rel_wrap = {0, 1, static_cast<std::uint8_t>(wasm::reloc_type::memory_addr_leb)};
    wasm::append_uleb32(rel_wrap, 0xFFFFFFFCu);
    wasm::append_uleb32(rel_wrap, 0u);
    wasm::append_sleb32(rel_wrap, 0);
    expect_err(make_mod({make_sec(11, {1, 1, 4, 0, 0, 0, 0}),
                         make_linking({make_link_sub(8, {1, 1, 0, 1, 'x', 0, 0, 4})}),
                         make_custom("reloc.DATA", rel_wrap)}),
               "read: reloc uint32 offset+width wraparound rejected");

    expect_err(make_mod({make_sec(11, {1, 1, 4, 0, 0, 0, 0}),
                         make_linking({make_link_sub(8, {1, 1, 0, 1, 'x', 0, 0, 4}),
                                       make_link_sub(6, {1, 100, 0})})}),
               "read: WASM_INIT_FUNCS referencing non-function symbol rejected");

    expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0}),
                         make_sec(2, {1, 1, 'e', 1, 'f', 0, 0}),
                         make_linking({make_link_sub(8, {1, 0, 0, 0, 1, 'f'})})}),
               "read: defined SYMTAB_FUNCTION referencing import index rejected");

    expect_err(make_mod({make_sec(1, {1, 0x60, 0, 0}),
                         make_sec(11, {1, 1, 8, 0, 0, 0, 0, 0, 0, 0, 0}),
                         make_linking({}),
                         make_custom("reloc.DATA", {1, 1, static_cast<std::uint8_t>(wasm::reloc_type::type_index_leb), 0, 1})}),
               "read: R_WASM_TYPE_INDEX_LEB out-of-range type index rejected");
  }

  // --- Constant expressions: v128.const with 0x0B bytes, GC opcodes 0xFB 26..28, unterminated ---
  {
    bytes g_v128 = {1, 0x7B, 0, 0xFD, 12};
    g_v128.insert(g_v128.end(), 16, 0x0B);  // 16 bytes of 0x0B inside v128.const immediate!
    g_v128.push_back(0x0B);                 // real end
    auto ok_v128 = wasm::read_module(make_mod({make_sec(6, g_v128)}), "v128.o");
    check(ok_v128.has_value() && ok_v128->globals.size() == 1 && ok_v128->globals[0].init_expr.size() == 19,
          "read_const_expr parses v128.const containing 0x0B bytes");

    // GC 0xFB 26 (any.convert_extern), 27 (extern.convert_any), 28 (ref.i31)
    bytes g_gc = {1, 0x6E, 0, 0x41, 7, 0xFB, 28, 0xFB, 27, 0xFB, 26, 0x0B};
    auto ok_gc = wasm::read_module(make_mod({make_sec(6, g_gc)}), "gc.o");
    check(ok_gc.has_value() && ok_gc->globals.size() == 1, "read_const_expr parses GC 0xFB 26/27/28");

    // Unterminated constant expression
    expect_err(make_mod({make_sec(6, {1, 0x7F, 0, 0x41, 1})}), "unterminated global const expr rejected");
  }
}

void test_section_ordering_and_empty_sections() {
  auto make_sec = [](std::uint8_t sid, const bytes& payload) {
    bytes out = {sid};
    wasm::append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
  };
  auto make_name = [](std::string_view s) {
    bytes out;
    wasm::append_uleb32(out, static_cast<std::uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
    return out;
  };
  auto make_custom = [&](std::string_view cname, const bytes& payload) {
    bytes full = make_name(cname);
    full.insert(full.end(), payload.begin(), payload.end());
    return make_sec(0, full);
  };
  auto make_mod = [](std::initializer_list<bytes> secs) {
    bytes out = {0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00};
    for (const auto& s : secs) out.insert(out.end(), s.begin(), s.end());
    return out;
  };
  auto make_link_sub = [](std::uint8_t stype, const bytes& payload) {
    bytes out = {stype};
    wasm::append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
  };
  auto make_linking = [&](std::initializer_list<bytes> subs) {
    bytes p = {2};
    for (const auto& s : subs) p.insert(p.end(), s.begin(), s.end());
    return make_custom("linking", p);
  };
  auto check_round_trip = [](const bytes& raw, std::string_view label) {
    auto o1 = wasm::read_object(raw, std::string(label));
    check(o1.has_value(), o1 ? label : std::format("{}: {}", label, o1.error()));
    if (!o1) return;
    auto enc = wasm::write_object(*o1);
    check(enc.has_value(), enc ? label : std::format("{}: re-encode: {}", label, enc.error()));
    if (!enc) return;
    auto o2 = wasm::read_object(*enc, std::string(label));
    check(o2.has_value(), o2 ? label : std::format("{}: re-parse: {}", label, o2.error()));
    if (!o2) return;
    check(*o1 == *o2, std::format("{}: obj::object equality", label));
    check(*enc == raw, std::format("{}: byte-identical round-trip", label));
  };

  // 1. Empty standard Type section (id=1, count=0) before Data + linking + reloc.DATA (target=1, offset=40)
  {
    bytes data_p = {1, 1, 64};
    data_p.insert(data_p.end(), 64, 0);
    const bytes sym = {1, 1, 0, 1, 'd', 0, 0, 64};
    const bytes rel = {1, 1, static_cast<std::uint8_t>(wasm::reloc_type::memory_addr_i32), 40, 0, 0};
    check_round_trip(make_mod({make_sec(1, {0}), make_sec(11, data_p),
                               make_linking({make_link_sub(8, sym)}), make_custom("reloc.DATA", rel)}),
                     "empty_type_section_roundtrip");
  }

  // 2. Interleaved reloc.CODE + 2 custom/reloc pairs (.custom_a, reloc..custom_a, .custom_b, reloc..custom_b)
  {
    const bytes sym = {1, 0, 0, 0, 3, 'f', 'o', 'o'};
    const bytes rel_a = {5, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 0, 0, 0};
    const bytes rel_b = {7, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 0, 0, 0};
    check_round_trip(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}), make_sec(10, {1, 2, 0, 0x0B}),
                               make_linking({make_link_sub(8, sym)}),
                               make_custom("reloc.CODE", {2, 0}),
                               make_custom(".custom_a", bytes(4, 0)), make_custom("reloc..custom_a", rel_a),
                               make_custom(".custom_b", bytes(4, 0)), make_custom("reloc..custom_b", rel_b)}),
                     "interleaved_2_custom_reloc_after_code_reloc");
  }

  // 3. 3 interleaved custom/reloc pairs after linking (with 16-byte .c3 and reloc at offset 12)
  {
    const bytes sym = {1, 0, 0, 0, 3, 'f', 'o', 'o'};
    const bytes r1 = {4, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 0, 0, 0};
    const bytes r2 = {6, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 0, 0, 0};
    const bytes r3 = {8, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 12, 0, 0};
    check_round_trip(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}), make_sec(10, {1, 2, 0, 0x0B}),
                               make_linking({make_link_sub(8, sym)}),
                               make_custom(".c1", bytes(4, 0)), make_custom("reloc..c1", r1),
                               make_custom(".c2", bytes(4, 0)), make_custom("reloc..c2", r2),
                               make_custom(".c3", bytes(16, 0)), make_custom("reloc..c3", r3)}),
                     "interleaved_3_custom_reloc_pairs");
  }

  // 4. 2 interleaved custom/reloc pairs AFTER target_features (.custom_b = 16B, reloc at offset 12)
  {
    const bytes sym = {1, 0, 0, 0, 3, 'f', 'o', 'o'};
    const bytes ra = {5, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 0, 0, 0};
    const bytes rb = {7, 1, static_cast<std::uint8_t>(wasm::reloc_type::function_offset_i32), 12, 0, 0};
    check_round_trip(make_mod({make_sec(1, {1, 0x60, 0, 0}), make_sec(3, {1, 0}), make_sec(10, {1, 2, 0, 0x0B}),
                               make_linking({make_link_sub(8, sym)}),
                               make_custom("target_features", {0}),
                               make_custom(".custom_a", bytes(4, 0)), make_custom("reloc..custom_a", ra),
                               make_custom(".custom_b", bytes(16, 0)), make_custom("reloc..custom_b", rb)}),
                     "interleaved_post_target_features");
  }

  // 5. target_features BEFORE linking (both at index 0 and sandwiched between custom sections)
  {
    const bytes sym1 = {1, 3, 2, 1};  // SYMTAB_SECTION index 1
    const bytes rel1 = {1, 1, static_cast<std::uint8_t>(wasm::reloc_type::section_offset_i32), 40, 0, 0};
    check_round_trip(make_mod({make_custom("target_features", {0}),
                               make_custom(".dbg", bytes(64, 0)),
                               make_linking({make_link_sub(8, sym1)}),
                               make_custom("reloc..dbg", rel1)}),
                     "target_features_before_linking_at_0");

    const bytes sym2 = {1, 3, 2, 2};  // SYMTAB_SECTION index 2
    const bytes rel2 = {2, 1, static_cast<std::uint8_t>(wasm::reloc_type::section_offset_i32), 40, 0, 0};
    check_round_trip(make_mod({make_custom(".c0", bytes(4, 0)),
                               make_custom("target_features", {0}),
                               make_custom(".dbg", bytes(64, 0)),
                               make_linking({make_link_sub(8, sym2)}),
                               make_custom("reloc..dbg", rel2)}),
                     "target_features_between_pre_linking_customs");
  }
}

// Helper to create a minimal valid relocatable Wasm object with custom defined/undefined/local symbols.
bytes make_simple_wasm_obj(bool is64, std::string_view def_name, std::uint32_t sym_flags,
                           std::string_view extra_local = {}, std::string_view extra_undef = {}) {
  wasm::module m;
  m.types.push_back({{is64 ? wasm::val_type::i64() : wasm::val_type::i32()},
                     {is64 ? wasm::val_type::i64() : wasm::val_type::i32()}});
  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       is64 ? wasm::limits::make_64(0) : wasm::limits::make_32(0), {}, {}});
  if (!extra_undef.empty())
    m.imports.push_back({"env", std::string(extra_undef), wasm::external_kind::func, 0, {}, {}, {}, {}});
  const std::uint32_t first_def = extra_undef.empty() ? 0u : 1u;
  m.functions.push_back(0);
  m.code.push_back({{}, {0x20, 0x00, 0x0B}});  // return arg0
  if (!extra_local.empty()) {
    m.functions.push_back(0);
    m.code.push_back({{}, {0x20, 0x00, 0x0B}});
  }
  m.linking.emplace();
  m.linking->target_arch = is64 ? "wasm64" : "wasm32";
  if (!extra_undef.empty())
    m.linking->symbols.push_back({wasm::symbol_kind::function, wasm::symbol_flags::undefined, {}, 0, 0, 0, 0, 0});
  m.linking->symbols.push_back({wasm::symbol_kind::function, sym_flags, std::string(def_name), first_def, 0, 0, 0, 0});
  if (!extra_local.empty())
    m.linking->symbols.push_back({wasm::symbol_kind::function, wasm::symbol_flags::binding_local,
                                  std::string(extra_local), first_def + 1, 0, 0, 0, 0});
  if (is64) m.target_features = std::vector<wasm::target_feature>{{wasm::feature_prefix::used, "memory64"}};

  obj::object o;
  o.name = std::string(def_name) + ".o";
  o.arch = is64 ? obj::target::wasm64 : obj::target::wasm32;
  o.wasm = std::move(m);
  auto out = wasm::write_object(o);
  check(out.has_value(), out ? "encode simple wasm object" : out.error());
  return out.value_or(bytes{});
}

void test_wasm_archives() {
  const auto b1 = make_simple_wasm_obj(false, "fn_strong", wasm::symbol_flags::binding_global, "fn_local", "fn_ext");
  const auto b2 = make_simple_wasm_obj(false, "fn_weak", wasm::symbol_flags::binding_weak);
  const auto b64 = make_simple_wasm_obj(true, "fn_64", wasm::symbol_flags::binding_global);

  auto as_sv = [](const bytes& b) { return std::string_view(reinterpret_cast<const char*>(b.data()), b.size()); };

  const std::array<obj::archive::member_input, 2> w32_inputs = {{{"a.o", as_sv(b1)}, {"b.o", as_sv(b2)}}};
  auto ar1 = obj::archive::write(w32_inputs);
  auto ar2 = obj::archive::write(w32_inputs);
  check(ar1.has_value(), ar1 ? "archive::write wasm32" : ar1.error());
  check(ar1.has_value() && ar2.has_value() && *ar1 == *ar2, "archive::write wasm32 is deterministic");

  if (ar1) {
    auto parsed = obj::archive::read(*ar1, "libw32.a", obj::archive::flavor::gnu);
    check(parsed.has_value(), parsed ? "archive::read wasm32" : parsed.error());
    if (parsed) {
      check(parsed->members.size() == 2, "wasm32 archive has 2 members");
      check(parsed->symbols.size() == 2, "wasm32 archive indexes only defined nonlocal symbols");
      check(parsed->symbols.count("fn_strong") == 1 && parsed->symbols.find("fn_strong")->second == 0,
            "fn_strong maps to member 0");
      check(parsed->symbols.count("fn_weak") == 1 && parsed->symbols.find("fn_weak")->second == 1,
            "fn_weak maps to member 1");
      check(parsed->symbols.count("fn_local") == 0, "local symbol excluded from archive index");
      check(parsed->symbols.count("fn_ext") == 0, "undefined symbol excluded from archive index");
    }
  }

  // wasm64 archive
  const std::array<obj::archive::member_input, 1> w64_inputs = {{{"c64.o", as_sv(b64)}}};
  auto ar64 = obj::archive::write(w64_inputs);
  check(ar64.has_value(), ar64 ? "archive::write wasm64" : ar64.error());

  // Mixed wasm32 + wasm64 rejected
  const std::array<obj::archive::member_input, 2> mixed_w = {{{"a.o", as_sv(b1)}, {"c64.o", as_sv(b64)}}};
  check(!obj::archive::write(mixed_w).has_value(), "archive::write rejects mixing wasm32 and wasm64");

  // Mixed ELF + Wasm rejected
  obj::object elf_obj;
  elf_obj.name = "e.o";
  elf_obj.arch = obj::target::x86_64_linux;
  const auto text = elf_obj.add_section(obj::standard_section::text);
  elf_obj.define("elf_fn", obj::binding::global, text);
  elf_obj.sections[text].emit(std::array<std::uint8_t, 1>{0xC3});
  auto elf_bytes = obj::elf::write_object(elf_obj);
  check(elf_bytes.has_value(), "write minimal ELF object for mixed-archive test");
  if (elf_bytes) {
    const std::array<obj::archive::member_input, 2> mixed_ew = {{{"e.o", as_sv(*elf_bytes)}, {"a.o", as_sv(b1)}}};
    check(!obj::archive::write(mixed_ew).has_value(), "archive::write rejects mixing ELF and Wasm");
  }

  // Non-relocatable Wasm (no linking section) rejected
  wasm::module standalone;
  auto standalone_bytes = wasm::write_module(standalone);
  check(standalone_bytes.has_value(), "write empty standalone wasm");
  if (standalone_bytes) {
    const std::array<obj::archive::member_input, 1> bad_nr = {{{"standalone.wasm", as_sv(*standalone_bytes)}}};
    check(!obj::archive::write(bad_nr).has_value(), "archive::write rejects non-relocatable wasm");
  }

  // Empty nonlocal Wasm symbol name rejected
  const auto empty_sym = make_simple_wasm_obj(false, "", wasm::symbol_flags::binding_global);
  const std::array<obj::archive::member_input, 1> bad_name = {{{"empty.o", as_sv(empty_sym)}}};
  auto empty_err = obj::archive::write(bad_name);
  check(!empty_err.has_value() && empty_err.error().contains("empty name for nonlocal WebAssembly symbol"),
        "archive::write rejects empty nonlocal Wasm symbol name");

  // Preserve exact ELF diagnostic messages
  const std::array<obj::archive::member_input, 1> trunc_elf = {{{"trunc.o", "truncated"}}};
  auto trunc_err = obj::archive::write(trunc_elf);
  check(!trunc_err.has_value() && trunc_err.error().contains("truncated ELF header"),
        "archive::write preserves truncated ELF header diagnostic");

  // COMMON and visibility_hidden defined symbols ARE indexed; symbol_kind::section is excluded.
  {
    wasm::module m;
    m.types.push_back({{}, {}});
    m.functions = {0};
    m.code.push_back({{}, {0x0B}});
    m.custom_sections.push_back({".dbg", bytes(4, 0), wasm::section_slot::after_data});
    m.linking.emplace();
    const auto layout = wasm::compute_section_layout(m);
    using namespace wasm::symbol_flags;
    m.linking->symbols = {
        {wasm::symbol_kind::function, binding_global | visibility_hidden, "fn_hidden", 0, 0, 0, 0, 0},
        {wasm::symbol_kind::data, binding_common, "data_common", 0, 0, 0, 16, 2},
        {wasm::symbol_kind::section, binding_local, {}, layout.custom_indices[0], 0, 0, 0, 0},
    };
    obj::object o;
    o.name = "vis.o";
    o.arch = obj::target::wasm32;
    o.wasm = std::move(m);
    auto encoded = wasm::write_object(o);
    check(encoded.has_value(), "encode hidden/common/section wasm object");
    if (encoded) {
      const std::array<obj::archive::member_input, 1> in = {{{"vis.o", as_sv(*encoded)}}};
      auto ar = obj::archive::write(in);
      check(ar.has_value(), ar ? "archive::write hidden/common/section" : ar.error());
      if (ar) {
        auto parsed = obj::archive::read(*ar, "vis.a", obj::archive::flavor::gnu);
        check(parsed.has_value(), "archive::read hidden/common/section");
        if (parsed) {
          check(parsed->symbols.size() == 2, "hidden + common indexed, section excluded");
          check(parsed->symbols.count("fn_hidden") == 1, "visibility_hidden symbol indexed in archive");
          check(parsed->symbols.count("data_common") == 1, "binding_common symbol indexed in archive");
        }
      }
    }
  }

  // Embedded NUL byte in nonlocal Wasm symbol name rejected
  {
    std::string nul_name("bad\0sym", 7);
    const auto nul_obj = make_simple_wasm_obj(false, nul_name, wasm::symbol_flags::binding_global);
    const std::array<obj::archive::member_input, 1> bad_nul = {{{"nul.o", as_sv(nul_obj)}}};
    auto nul_err = obj::archive::write(bad_nul);
    check(!nul_err.has_value() && nul_err.error().contains("NUL"),
          "archive::write rejects embedded NUL in nonlocal Wasm symbol name");
  }
}

// Build oracle wasm32 relocatable object:
// - imports: env.__linear_memory (32-bit), env.ext_fn (i32)->(i32)
// - defines: our_compute(i32)->i32 = ext_fn(arg) + my_val (40),
//            read_ptr()->i32 = **(&my_ptr) (= my_val = 40),
//            data: my_val = 40, my_ptr = &my_val (R_WASM_MEMORY_ADDR_I32).
std::expected<bytes, std::string> build_oracle_wasm32_obj() {
  wasm::module m;
  m.types.push_back({{wasm::val_type::i32()}, {wasm::val_type::i32()}});  // type 0
  m.types.push_back({{}, {wasm::val_type::i32()}});                       // type 1

  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       wasm::limits::make_32(0), {}, {}});
  m.imports.push_back({"env", "ext_fn", wasm::external_kind::func, 0, {}, {}, {}, {}});  // func 0

  m.functions = {0, 1};  // func 1 = our_compute, func 2 = read_ptr

  // Body 0 (our_compute): ext_fn(arg0) + *(i32*)(&my_val)
  bytes body0;
  body0.push_back(0x20);
  body0.push_back(0x00);  // local.get 0
  body0.push_back(0x10);  // call
  const auto call_rel_off = static_cast<std::uint32_t>(body0.size());
  wasm::append_uleb32_padded5(body0, 0);
  body0.push_back(0x41);  // i32.const
  const auto val_rel_off = static_cast<std::uint32_t>(body0.size());
  wasm::append_sleb32_padded5(body0, 0);
  body0.insert(body0.end(), {0x28, 0x02, 0x00, 0x6A, 0x0B});  // i32.load align=2 off=0; i32.add; end

  // Body 1 (read_ptr): **(i32**)(&my_ptr)
  bytes body1;
  body1.push_back(0x41);  // i32.const
  const auto ptr_rel_off = static_cast<std::uint32_t>(body1.size());
  wasm::append_sleb32_padded5(body1, 0);
  body1.insert(body1.end(), {0x28, 0x02, 0x00, 0x28, 0x02, 0x00, 0x0B});  // i32.load; i32.load; end

  m.code.push_back({{}, std::move(body0)});
  m.code.push_back({{}, std::move(body1)});

  // Data: seg 0 = my_val (40), seg 1 = my_ptr (&my_val)
  m.data.push_back({wasm::data_mode::active_mem0, 0, i32_const_expr(0), {40, 0, 0, 0}});
  m.data.push_back({wasm::data_mode::active_mem0, 0, i32_const_expr(4), {0, 0, 0, 0}});

  m.linking.emplace();
  m.linking->segments = {{".data.my_val", 2, 0}, {".data.my_ptr", 2, 0}};
  using namespace wasm::symbol_flags;
  m.linking->symbols = {
      {wasm::symbol_kind::function, binding_global | undefined, {}, 0, 0, 0, 0, 0},       // 0: ext_fn
      {wasm::symbol_kind::function, binding_global, "our_compute", 1, 0, 0, 0, 0},       // 1: our_compute
      {wasm::symbol_kind::function, binding_global, "read_ptr", 2, 0, 0, 0, 0},          // 2: read_ptr
      {wasm::symbol_kind::data, binding_global, "my_val", 0, 0, 0, 4, 0},                // 3: my_val
      {wasm::symbol_kind::data, binding_global, "my_ptr", 0, 1, 0, 4, 0},                // 4: my_ptr
  };
  m.linking->target_arch = "wasm32";

  m.target_features = std::vector<wasm::target_feature>{
      {wasm::feature_prefix::used, "mutable-globals"},
      {wasm::feature_prefix::used, "sign-ext"},
  };

  const auto layout = wasm::compute_section_layout(m);
  const auto c_offs = code_expr_offsets(m);
  const auto d_offs = data_bytes_offsets(m);

  m.relocs.push_back({"CODE", *layout.code,
                      {{wasm::reloc_type::function_index_leb, c_offs[0] + call_rel_off, 0, 0},
                       {wasm::reloc_type::memory_addr_sleb, c_offs[0] + val_rel_off, 3, 0},
                       {wasm::reloc_type::memory_addr_sleb, c_offs[1] + ptr_rel_off, 4, 0}},
                      wasm::section_slot::after_linking});
  m.relocs.push_back({"DATA", *layout.data,
                      {{wasm::reloc_type::memory_addr_i32, d_offs[1], 3, 0}},
                      wasm::section_slot::after_linking});

  obj::object o;
  o.name = "ycxx_w32.o";
  o.arch = obj::target::wasm32;
  o.wasm = std::move(m);
  return wasm::write_object(o);
}

// Build oracle wasm32 archive member: lib_add_ten(i32)->i32 = arg + 10.
std::expected<bytes, std::string> build_oracle_wasm32_lib_member() {
  wasm::module m;
  m.types.push_back({{wasm::val_type::i32()}, {wasm::val_type::i32()}});
  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       wasm::limits::make_32(0), {}, {}});
  m.functions = {0};
  m.code.push_back({{}, {0x20, 0x00, 0x41, 10, 0x6A, 0x0B}});  // local.get 0; i32.const 10; i32.add; end
  m.linking.emplace();
  m.linking->symbols = {{wasm::symbol_kind::function, wasm::symbol_flags::binding_global, "lib_add_ten", 0, 0, 0, 0, 0}};
  m.target_features = std::vector<wasm::target_feature>{
      {wasm::feature_prefix::used, "mutable-globals"},
      {wasm::feature_prefix::used, "sign-ext"},
  };
  obj::object o;
  o.name = "lib_w32_member.o";
  o.arch = obj::target::wasm32;
  o.wasm = std::move(m);
  return wasm::write_object(o);
}

// Build oracle wasm64 relocatable object exercising memory64, table64, call_indirect, __stack_pointer,
// WASM_INIT_FUNCS, WASM_COMDAT_INFO, WASM_SYM_EXPLICIT_NAME, R_WASM_MEMORY_ADDR_I64/SLEB64,
// R_WASM_TABLE_INDEX_SLEB64, R_WASM_TABLE_NUMBER_LEB, R_WASM_TYPE_INDEX_LEB, R_WASM_GLOBAL_INDEX_LEB.
std::expected<bytes, std::string> build_oracle_wasm64_obj() {
  wasm::module m;
  m.types.push_back({{wasm::val_type::i64()}, {wasm::val_type::i64()}});  // type 0
  m.types.push_back({{}, {}});                                            // type 1
  m.types.push_back({{}, {wasm::val_type::i64()}});                       // type 2

  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       wasm::limits::make_64(0), {}, {}});
  m.imports.push_back({"env", "__indirect_function_table", wasm::external_kind::table, 0,
                       {wasm::val_type::funcref(), wasm::limits::make_64(0), std::nullopt}, {}, {}, {}});
  m.imports.push_back({"env", "__stack_pointer", wasm::external_kind::global, 0, {}, {},
                       {wasm::val_type::i64(), true}, {}});
  m.imports.push_back({"env", "ext_inc_wire", wasm::external_kind::func, 0, {}, {}, {}, {}});  // func 0

  // func 1: my_ctor() -> ()
  // func 2: target_fn(i64) -> i64
  // func 3: comdat_val() -> i64
  // func 4: test_all64(i64) -> i64
  m.functions = {1, 0, 2, 0};

  // Body 0 (my_ctor): ctor_flag = 500
  bytes body0;
  body0.push_back(0x42);  // i64.const
  const auto ctor_flag_off0 = static_cast<std::uint32_t>(body0.size());
  wasm::append_sleb64_padded10(body0, 0);
  body0.push_back(0x42);  // i64.const 500
  wasm::append_sleb64(body0, 500);
  body0.insert(body0.end(), {0x37, 0x03, 0x00, 0x0B});  // i64.store align=3 off=0; end

  // Body 1 (target_fn): arg0 + 7
  bytes body1 = {0x20, 0x00, 0x42, 0x07, 0x7C, 0x0B};

  // Body 2 (comdat_val): return 11
  bytes body2 = {0x42, 0x0B, 0x0B};

  // Body 3 (test_all64):
  //   ext_inc(call_indirect(target_fn, arg0) + ctor_flag) + comdat_val() + *ptr64 + (__stack_pointer != 0)
  bytes body3;
  body3.insert(body3.end(), {0x20, 0x00});  // local.get 0
  body3.push_back(0x42);                    // i64.const (table64 index of target_fn)
  const auto tbl_idx_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_sleb64_padded10(body3, 0);
  body3.push_back(0x11);  // call_indirect
  const auto type_idx_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_uleb32_padded5(body3, 0);
  const auto tbl_num_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_uleb32_padded5(body3, 0);

  // + ctor_flag
  body3.push_back(0x42);
  const auto ctor_flag_off3 = static_cast<std::uint32_t>(body3.size());
  wasm::append_sleb64_padded10(body3, 0);
  body3.insert(body3.end(), {0x29, 0x03, 0x00, 0x7C});  // i64.load align=3 off=0; i64.add

  // ext_inc(...)
  body3.push_back(0x10);
  const auto ext_inc_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_uleb32_padded5(body3, 0);

  // + comdat_val()
  body3.push_back(0x10);
  const auto comdat_call_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_uleb32_padded5(body3, 3);
  body3.push_back(0x7C);  // i64.add

  // + *ptr64 (ptr64 holds 64-bit address of ctor_flag via R_WASM_MEMORY_ADDR_I64)
  body3.push_back(0x42);
  const auto ptr64_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_sleb64_padded10(body3, 0);
  body3.insert(body3.end(), {0x29, 0x03, 0x00, 0x29, 0x03, 0x00, 0x7C});  // i64.load; i64.load; i64.add

  // + (__stack_pointer != 0 ? 1 : 0)
  body3.push_back(0x23);  // global.get
  const auto sp_glob_off = static_cast<std::uint32_t>(body3.size());
  wasm::append_uleb32_padded5(body3, 0);
  body3.insert(body3.end(), {0x42, 0x00, 0x52, 0xAD, 0x7C, 0x0B});  // i64.const 0; i64.ne; i64.extend_i32_u; i64.add; end

  m.code.push_back({{}, std::move(body0)});
  m.code.push_back({{}, std::move(body1)});
  m.code.push_back({{}, std::move(body2)});
  m.code.push_back({{}, std::move(body3)});

  // Data: seg 0 = ctor_flag (8 zero bytes), seg 1 = ptr64 (8 bytes relocated to &ctor_flag)
  m.data.push_back({wasm::data_mode::active_mem0, 0, i64_const_expr(0), bytes(8, 0)});
  m.data.push_back({wasm::data_mode::active_mem0, 0, i64_const_expr(8), bytes(8, 0)});

  m.linking.emplace();
  m.linking->segments = {{".data.ctor_flag", 3, 0}, {".data.ptr64", 3, 0}};
  using namespace wasm::symbol_flags;
  m.linking->symbols = {
      {wasm::symbol_kind::function, binding_global | undefined | explicit_name, "ext_inc", 0, 0, 0, 0, 0},  // 0
      {wasm::symbol_kind::function, binding_local, "my_ctor", 1, 0, 0, 0, 0},                               // 1
      {wasm::symbol_kind::function, binding_local, "target_fn", 2, 0, 0, 0, 0},                             // 2
      {wasm::symbol_kind::function, binding_weak, "comdat_val", 3, 0, 0, 0, 0},                             // 3
      {wasm::symbol_kind::function, binding_global, "test_all64", 4, 0, 0, 0, 0},                           // 4
      {wasm::symbol_kind::data, binding_global, "ctor_flag", 0, 0, 0, 8, 0},                                // 5
      {wasm::symbol_kind::data, binding_global, "ptr64", 0, 1, 0, 8, 0},                                    // 6
      {wasm::symbol_kind::global, binding_global | undefined, {}, 0, 0, 0, 0, 0},                           // 7: __stack_pointer
      {wasm::symbol_kind::table, binding_global | undefined, {}, 0, 0, 0, 0, 0},                            // 8: __indirect_function_table
  };
  m.linking->init_funcs = {{65535, 1}};
  m.linking->comdats = {{"comdat_fn", 0, {{wasm::comdat_kind::function, 3}}}};
  m.linking->target_arch = "wasm64";

  m.target_features = std::vector<wasm::target_feature>{
      {wasm::feature_prefix::used, "memory64"},
      {wasm::feature_prefix::used, "mutable-globals"},
      {wasm::feature_prefix::used, "sign-ext"},
  };

  const auto layout = wasm::compute_section_layout(m);
  const auto c_offs = code_expr_offsets(m);
  const auto d_offs = data_bytes_offsets(m);

  m.relocs.push_back({"CODE", *layout.code,
                      {{wasm::reloc_type::memory_addr_sleb64, c_offs[0] + ctor_flag_off0, 5, 0},
                       {wasm::reloc_type::table_index_sleb64, c_offs[3] + tbl_idx_off, 2, 0},
                       {wasm::reloc_type::type_index_leb, c_offs[3] + type_idx_off, 0, 0},
                       {wasm::reloc_type::table_number_leb, c_offs[3] + tbl_num_off, 8, 0},
                       {wasm::reloc_type::memory_addr_sleb64, c_offs[3] + ctor_flag_off3, 5, 0},
                       {wasm::reloc_type::function_index_leb, c_offs[3] + ext_inc_off, 0, 0},
                       {wasm::reloc_type::function_index_leb, c_offs[3] + comdat_call_off, 3, 0},
                       {wasm::reloc_type::memory_addr_sleb64, c_offs[3] + ptr64_off, 6, 0},
                       {wasm::reloc_type::global_index_leb, c_offs[3] + sp_glob_off, 7, 0}},
                      wasm::section_slot::after_linking});
  m.relocs.push_back({"DATA", *layout.data,
                      {{wasm::reloc_type::memory_addr_i64, d_offs[1], 5, 0}},
                      wasm::section_slot::after_linking});

  obj::object o;
  o.name = "ycxx_w64.o";
  o.arch = obj::target::wasm64;
  o.wasm = std::move(m);
  return wasm::write_object(o);
}

// Build oracle wasm64 archive member: lib_add_hundred64(i64)->i64 = arg + 100.
std::expected<bytes, std::string> build_oracle_wasm64_lib_member() {
  wasm::module m;
  m.types.push_back({{wasm::val_type::i64()}, {wasm::val_type::i64()}});
  m.imports.push_back({"env", "__linear_memory", wasm::external_kind::memory, 0, {},
                       wasm::limits::make_64(0), {}, {}});
  m.functions = {0};
  bytes expr = {0x20, 0x00, 0x42};
  wasm::append_sleb64(expr, 100);
  expr.insert(expr.end(), {0x7C, 0x0B});
  m.code.push_back({{}, std::move(expr)});
  m.linking.emplace();
  m.linking->symbols = {
      {wasm::symbol_kind::function, wasm::symbol_flags::binding_global, "lib_add_hundred64", 0, 0, 0, 0, 0}};
  m.linking->target_arch = "wasm64";
  m.target_features = std::vector<wasm::target_feature>{
      {wasm::feature_prefix::used, "memory64"},
      {wasm::feature_prefix::used, "mutable-globals"},
      {wasm::feature_prefix::used, "sign-ext"},
  };
  obj::object o;
  o.name = "lib_w64_member.o";
  o.arch = obj::target::wasm64;
  o.wasm = std::move(m);
  return wasm::write_object(o);
}

bool write_file(const std::filesystem::path& path, std::span<const std::uint8_t> data) {
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return out.good();
}

bool write_file(const std::filesystem::path& path, std::string_view data) {
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(data.data(), static_cast<std::streamsize>(data.size()));
  return out.good();
}

int emit_oracle_fixtures(const std::filesystem::path& dir) {
  std::filesystem::create_directories(dir);
  const auto w32 = build_oracle_wasm32_obj();
  const auto w32_lib_member = build_oracle_wasm32_lib_member();
  const auto w64 = build_oracle_wasm64_obj();
  const auto w64_lib_member = build_oracle_wasm64_lib_member();
  if (!w32 || !w32_lib_member || !w64 || !w64_lib_member) {
    const std::string& err = !w32 ? w32.error()
                           : !w32_lib_member ? w32_lib_member.error()
                           : !w64 ? w64.error()
                                  : w64_lib_member.error();
    std::println(std::cerr, "failed to encode oracle object: {}", err);
    return 1;
  }

  auto as_sv = [](const bytes& b) { return std::string_view(reinterpret_cast<const char*>(b.data()), b.size()); };
  const std::array<obj::archive::member_input, 1> w32_ar_in = {{{"lib_w32_member.o", as_sv(*w32_lib_member)}}};
  const std::array<obj::archive::member_input, 1> w64_ar_in = {{{"lib_w64_member.o", as_sv(*w64_lib_member)}}};
  auto w32_ar = obj::archive::write(w32_ar_in);
  auto w64_ar = obj::archive::write(w64_ar_in);
  if (!w32_ar || !w64_ar) {
    std::println(std::cerr, "failed to build oracle archive: {}", !w32_ar ? w32_ar.error() : w64_ar.error());
    return 1;
  }

  if (!write_file(dir / "ycxx_w32.o", *w32) || !write_file(dir / "libycxx_w32.a", *w32_ar) ||
      !write_file(dir / "ycxx_w64.o", *w64) || !write_file(dir / "libycxx_w64.a", *w64_ar)) {
    std::println(std::cerr, "failed to write oracle fixtures to {}", dir.native());
    return 1;
  }
  return 0;
}

int parse_oracle_files(int argc, char** argv) {
  std::size_t total_objects = 0;
  for (int i = 2; i < argc; ++i) {
    const std::string path = argv[i];
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      std::println(std::cerr, "cannot open '{}'", path);
      return 1;
    }
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    auto verify_one = [&](std::string_view raw, std::string label) -> bool {
      const auto span = std::span(reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size());
      auto obj1 = wasm::read_object(span, label);
      if (!obj1) {
        std::println(std::cerr, "parse failed: {}", obj1.error());
        return false;
      }
      auto enc = wasm::write_object(*obj1);
      if (!enc) {
        std::println(std::cerr, "re-encode failed: {}", enc.error());
        return false;
      }
      auto obj2 = wasm::read_object(*enc, label);
      if (!obj2) {
        std::println(std::cerr, "re-parse failed: {}", obj2.error());
        return false;
      }
      if (*obj1 != *obj2) {
        std::println(std::cerr, "{}: round-trip obj::object mismatch", label);
        return false;
      }
      ++total_objects;
      return true;
    };

    if (data.starts_with("!<arch>\n")) {
      auto ar = obj::archive::read(data, path, obj::archive::flavor::gnu);
      if (!ar) {
        std::println(std::cerr, "archive read failed: {}", ar.error());
        return 1;
      }
      for (const auto& mem : ar->members) {
        if (!verify_one(mem.data, std::format("{}({})", path, mem.name))) return 1;
      }
      std::println("parsed archive '{}': {} members, {} indexed symbols", path, ar->members.size(), ar->symbols.size());
    } else {
      if (!verify_one(data, path)) return 1;
      std::println("parsed object '{}'", path);
    }
  }
  std::println("verified {} WebAssembly object(s) cleanly", total_objects);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string_view(argv[1]) == "--emit-oracle") return emit_oracle_fixtures(argv[2]);
  if (argc >= 3 && std::string_view(argv[1]) == "--parse") return parse_oracle_files(argc, argv);

  test_leb128();
  test_wasm3_canonical_and_relocs();
  test_malformed_inputs();
  test_section_ordering_and_empty_sections();
  test_wasm_archives();
  return ycxx::unit::result("unit.wasm_obj");
}
