// Exhaustive unit tests and CLI driver for ycxx.link.wasm (native static WebAssembly linker).
import std;
import ycxx.obj;
import ycxx.obj.wasm;
import ycxx.obj.archive;
import ycxx.link;
import ycxx.link.wasm;
import ycxx.unit;

namespace {

namespace ow = ycxx::obj::wasm;
namespace lw = ycxx::link::wasm;
using bytes = std::vector<std::uint8_t>;
using ycxx::unit::check;

bytes i32_const_expr(std::int32_t v) {
  bytes b = {0x41};
  ow::append_sleb32(b, v);
  b.push_back(0x0B);
  return b;
}

bytes i64_const_expr(std::int64_t v) {
  bytes b = {0x42};
  ow::append_sleb64(b, v);
  b.push_back(0x0B);
  return b;
}

std::uint32_t read_le32(std::span<const std::uint8_t> s, std::size_t off = 0) {
  return std::uint32_t(s[off]) | (std::uint32_t(s[off + 1]) << 8) | (std::uint32_t(s[off + 2]) << 16) |
         (std::uint32_t(s[off + 3]) << 24);
}

std::uint64_t read_le64(std::span<const std::uint8_t> s, std::size_t off = 0) {
  std::uint64_t v = 0;
  for (std::size_t i = 0; i < 8; ++i) v |= std::uint64_t(s[off + i]) << (i * 8);
  return v;
}

std::int64_t decode_const_global(const ow::global_entry& g) {
  std::size_t pos = 0;
  const std::uint8_t op = g.init_expr[pos++];
  if (op == 0x41) return *ow::decode_sleb32(g.init_expr, pos);
  if (op == 0x42) return *ow::decode_sleb64(g.init_expr, pos);
  return -1;
}

const ow::export_entry* find_export(const ow::module& m, std::string_view name) {
  for (const auto& e : m.exports)
    if (e.name == name) return &e;
  return nullptr;
}

std::uint32_t count_imported_kind(const ow::module& m, ow::external_kind kind) {
  std::uint32_t n = 0;
  for (const auto& imp : m.imports)
    if (imp.kind == kind) ++n;
  return n;
}

std::optional<std::int64_t> exported_global_value(const ow::module& m, std::string_view name) {
  const auto* exp = find_export(m, name);
  if (!exp || exp->kind != ow::external_kind::global) return std::nullopt;
  const std::uint32_t imp_g = count_imported_kind(m, ow::external_kind::global);
  if (exp->index < imp_g || exp->index - imp_g >= m.globals.size()) return std::nullopt;
  return decode_const_global(m.globals[exp->index - imp_g]);
}

ycxx::obj::object make_obj(std::string name, bool is_64, ow::module m) {
  ycxx::obj::object o;
  o.name = std::move(name);
  o.arch = is_64 ? ycxx::obj::target::wasm64 : ycxx::obj::target::wasm32;
  if (m.linking && !m.linking->target_arch) m.linking->target_arch = is_64 ? "wasm64" : "wasm32";
  o.wasm = std::move(m);
  return o;
}

// Helper: make a minimal wasm32/wasm64 object defining one ()->() or ()->i32 function.
ycxx::obj::object make_simple_fn_obj(std::string name, std::string fn_name, std::int32_t ret_val,
                                     std::uint32_t sym_flags = ow::symbol_flags::binding_global, bool is_64 = false) {
  ow::module m;
  m.types.push_back({{}, {ow::val_type::i32()}});
  m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                       is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
  m.functions = {0};
  bytes body = {0x41};
  ow::append_sleb32(body, ret_val);
  body.push_back(0x0B);
  m.code.push_back({{}, std::move(body)});
  m.linking.emplace();
  m.linking->symbols = {{ow::symbol_kind::function, sym_flags, std::move(fn_name), 0, 0, 0, 0, 0}};
  return make_obj(std::move(name), is_64, std::move(m));
}

// Helper: make a wasm32/wasm64 object defining `fn_name` which calls `callee_name` (both ()->i32) and adds `delta`.
ycxx::obj::object make_caller_fn_obj(std::string name, std::string fn_name, std::string callee_name,
                                     std::int32_t delta, std::uint32_t fn_flags = ow::symbol_flags::binding_global,
                                     std::uint32_t callee_flags = ow::symbol_flags::binding_global |
                                                                  ow::symbol_flags::undefined,
                                     bool is_64 = false) {
  ow::module m;
  m.types.push_back({{}, {ow::val_type::i32()}});
  m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                       is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
  m.imports.push_back({"env", callee_name, ow::external_kind::func, 0, {}, {}, {}, {}});
  m.functions = {0};
  bytes body;
  body.push_back(0x10);  // call
  const auto rel_off = static_cast<std::uint32_t>(body.size());
  ow::append_uleb32_padded5(body, 0);
  body.push_back(0x41);
  ow::append_sleb32(body, delta);
  body.push_back(0x6A);  // i32.add
  body.push_back(0x0B);  // end
  m.code.push_back({{}, std::move(body)});
  m.linking.emplace();
  m.linking->symbols = {
      {ow::symbol_kind::function, callee_flags, "", 0, 0, 0, 0, 0},
      {ow::symbol_kind::function, fn_flags, std::move(fn_name), 1, 0, 0, 0, 0},
  };
  const auto sl = ow::compute_section_layout(m);
  const auto cl = ow::compute_code_layout(m);
  m.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::function_index_leb, cl[0].expr_offset + rel_off, 0, 0}},
                      ow::section_slot::after_linking});
  return make_obj(std::move(name), is_64, std::move(m));
}

std::expected<ow::module, std::string> link_and_decode(std::span<const ycxx::obj::object> objs,
                                                       const lw::options& opts = {}) {
  auto bin = lw::link(objs, opts);
  if (!bin) return std::unexpected(std::move(bin.error()));
  return ow::read_module(*bin, "linked.wasm");
}

// ============================================================================
// Group 1: COMDAT deduplication (all 6 kinds, redirect, local reject, init_func skip)
// ============================================================================
void test_comdat() {
  using namespace ow::symbol_flags;
  auto make_comdat_obj = [](std::string name, std::int32_t fn_ret, std::uint8_t data_byte, std::int32_t glob_init,
                            std::uint8_t custom_byte, bool include_entry, bool include_ctor) {
    ow::module m;
    m.types.push_back({{}, {ow::val_type::i32()}});  // 0: ()->i32
    m.types.push_back({{}, {}});                     // 1: ()->()
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    // Defined funcs: 0=comdat_fn, 1=comdat_ctor (if include_ctor), last=entry (if include_entry)
    m.functions.push_back(0);
    bytes f0 = {0x41};
    ow::append_sleb32(f0, fn_ret);
    f0.push_back(0x0B);
    m.code.push_back({{}, std::move(f0)});

    std::uint32_t ctor_idx = 0;
    if (include_ctor) {
      ctor_idx = static_cast<std::uint32_t>(m.functions.size());
      m.functions.push_back(1);
      m.code.push_back({{}, {0x0B}});
    }

    m.tables.push_back({ow::val_type::funcref(), ow::limits::make_32(1, 1), std::nullopt});
    m.tags.push_back({0, 1});
    m.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(glob_init)});
    m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {data_byte, 0, 0, 0}});
    m.custom_sections.push_back({".note.comdat", {custom_byte}, ow::section_slot::after_data, 0});

    std::uint32_t entry_call_off = 0;
    if (include_entry) {
      m.functions.push_back(0);
      bytes eb;
      eb.push_back(0x10);  // call comdat_fn (must redirect to winning COMDAT!)
      entry_call_off = static_cast<std::uint32_t>(eb.size());
      ow::append_uleb32_padded5(eb, 0);
      eb.push_back(0x0B);
      m.code.push_back({{}, std::move(eb)});
    }

    m.linking.emplace();
    m.linking->segments = {{".data.comdat", 2, 0}};
    const auto sl = ow::compute_section_layout(m);
    const std::uint32_t custom_sec_idx = sl.custom_indices[0];

    m.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "comdat_fn", 0, 0, 0, 0, 0},    // 0
        {ow::symbol_kind::data, binding_global, "comdat_data", 0, 0, 0, 4, 0},      // 1
        {ow::symbol_kind::global, binding_global, "comdat_glob", 0, 0, 0, 0, 0},    // 2
        {ow::symbol_kind::event, binding_global, "comdat_tag", 0, 0, 0, 0, 0},      // 3
        {ow::symbol_kind::table, binding_global, "comdat_tab", 0, 0, 0, 0, 0},      // 4
        {ow::symbol_kind::section, binding_local, "", custom_sec_idx, 0, 0, 0, 0},  // 5
    };
    ow::comdat_info ci;
    ci.name = "grp_all6";
    ci.symbols = {
        {ow::comdat_kind::data, 0},
        {ow::comdat_kind::function, 0},
        {ow::comdat_kind::global, 0},
        {ow::comdat_kind::event, 0},
        {ow::comdat_kind::table, 0},
        {ow::comdat_kind::section, custom_sec_idx},
    };
    if (include_ctor) {
      const auto ctor_sym = static_cast<std::uint32_t>(m.linking->symbols.size());
      m.linking->symbols.push_back({ow::symbol_kind::function, binding_local, "comdat_ctor", ctor_idx, 0, 0, 0, 0});
      ci.symbols.push_back({ow::comdat_kind::function, ctor_idx});
      m.linking->init_funcs.push_back({100, ctor_sym});
    }
    m.linking->comdats.push_back(std::move(ci));

    if (include_entry) {
      const auto entry_idx = static_cast<std::uint32_t>(m.functions.size() - 1);
      m.linking->symbols.push_back({ow::symbol_kind::function, binding_global, "caller_in_obj2", entry_idx, 0, 0, 0, 0});
      const auto sl2 = ow::compute_section_layout(m);
      const auto cl = ow::compute_code_layout(m);
      m.relocs.push_back({"CODE", *sl2.code,
                          {{ow::reloc_type::function_index_leb, cl[entry_idx].expr_offset + entry_call_off, 0, 0}},
                          ow::section_slot::after_linking});
    }
    return make_obj(std::move(name), false, std::move(m));
  };

  auto o1 = make_comdat_obj("c1.o", 11, 0xAA, 101, 0x11, false, true);
  auto o2 = make_comdat_obj("c2.o", 22, 0xBB, 202, 0x22, true, true);

  {
    auto prevailing = o1;
    prevailing.wasm->linking->symbols[2].name = "prevailing_global";
    auto dependent = o2;
    auto& module = *dependent.wasm;
    module.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0, 0x0B}});  // global.get 0; end
    module.linking->symbols.push_back({ow::symbol_kind::global, binding_global, "read_discarded", 1, 0, 0, 0, 0});
    const lw::options read{.no_entry = true, .exports = {"read_discarded"}};
    const auto failure = lw::link_with_diagnostics(std::array{prevailing, dependent}, read);
    check(!failure && failure.error().missing_definition ==
                          ycxx::link::undefined_symbol{"comdat_glob", "c2.o", ycxx::obj::target::wasm32},
          "a live initializer cites its own input when its global was lost with a COMDAT group");
  }

  lw::options opts;
  opts.no_entry = true;
  opts.exports = {"caller_in_obj2", "comdat_data", "comdat_glob", "comdat_tag", "comdat_tab", "__wasm_call_ctors"};
  auto linked = link_and_decode(std::array{o1, o2}, opts);
  check(linked.has_value(), "COMDAT dedup across all 6 kinds links cleanly");
  if (linked) {
    // Only o1's comdat_fn (returns 11), o1's comdat_data (0xAA), o1's comdat_glob (101), o1's custom (0x11) survive.
    check(linked->tables.size() == 1, "COMDAT table deduplicated to 1");
    check(linked->tags.size() == 1, "COMDAT tag/event deduplicated to 1");
    check(exported_global_value(*linked, "comdat_glob") == 101, "COMDAT winning global from first object kept");
    check(linked->data.size() == 1 && !linked->data[0].bytes.empty() && linked->data[0].bytes[0] == 0xAA,
          "COMDAT winning data segment from first object kept");
    check(linked->custom_sections.size() == 1 && linked->custom_sections[0].payload == bytes{0x11},
          "COMDAT winning custom section from first object kept");
    // __wasm_call_ctors must have only 1 call (o2's discarded COMDAT ctor was skipped!).
    const auto* ctors_exp = find_export(*linked, "__wasm_call_ctors");
    check(ctors_exp != nullptr, "__wasm_call_ctors exported");
    if (ctors_exp) {
      const auto& cexpr = linked->code[ctors_exp->index].expr;
      std::size_t call_count = 0;
      for (std::uint8_t b : cexpr)
        if (b == 0x10) ++call_count;
      check(call_count == 1, "COMDAT-discarded WASM_INIT_FUNCS entry skipped (1 ctor call, not 2)");
    }
    // caller_in_obj2's call target must point to o1's comdat_fn (index 0).
    const auto* caller_exp = find_export(*linked, "caller_in_obj2");
    check(caller_exp != nullptr, "caller_in_obj2 exported");
    if (caller_exp) {
      const auto& expr = linked->code[caller_exp->index].expr;
      std::size_t pos = 1;
      auto target = ow::decode_uleb32(expr, pos);
      check(target.has_value() && *target == 0u, "live reference in object 2 redirected to winning COMDAT func 0");
    }
  }

  // Live reference to a LOCAL symbol inside a discarded COMDAT must be rejected.
  {
    ow::module m2;
    m2.types.push_back({{}, {}});
    m2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m2.functions = {0, 0};
    m2.code.push_back({{}, {0x0B}});  // func 0: local inside discarded comdat
    bytes b1 = {0x10};
    ow::append_uleb32_padded5(b1, 0);
    b1.push_back(0x0B);
    m2.code.push_back({{}, std::move(b1)});  // func 1: calls local func 0
    m2.linking.emplace();
    m2.linking->symbols = {
        {ow::symbol_kind::function, binding_local, "local_in_comdat", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
    };
    m2.linking->comdats = {{"grp_all6", 0, {{ow::comdat_kind::function, 0}}}};
    const auto sl = ow::compute_section_layout(m2);
    const auto cl = ow::compute_code_layout(m2);
    m2.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::function_index_leb, cl[1].expr_offset + 1, 0, 0}},
                         ow::section_slot::after_linking});
    auto bad_o2 = make_obj("bad_local_comdat.o", false, std::move(m2));
    auto res = lw::link(std::array{o1, bad_o2});
    check(!res.has_value(), "live reference to local symbol in discarded COMDAT rejected");
  }
}

// ============================================================================
// Group 2: Symbol resolution (strong/weak/dup/local/common/alias/absolute/undef/mismatch)
// ============================================================================
void test_symbol_resolution() {
  using namespace ow::symbol_flags;

  // Strong beats weak; weak+weak first wins; duplicate strong fails.
  {
    auto weak1 = make_simple_fn_obj("w1.o", "foo", 1, binding_weak);
    auto weak2 = make_simple_fn_obj("w2.o", "foo", 2, binding_weak);
    auto strong1 = make_simple_fn_obj("s1.o", "foo", 3, binding_global);
    auto strong2 = make_simple_fn_obj("s2.o", "foo", 4, binding_global);
    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"foo"};

    auto r_sw = link_and_decode(std::array{weak1, strong1}, opts);
    check(r_sw.has_value() && r_sw->code.size() == 1 && r_sw->code[0].expr[1] == 3,
          "strong overrides weak definition");

    auto r_ww = link_and_decode(std::array{weak1, weak2}, opts);
    check(r_ww.has_value() && r_ww->code.size() == 1 && r_ww->code[0].expr[1] == 1,
          "weak+weak selects first definition");

    auto r_ss = lw::link(std::array{strong1, strong2}, opts);
    check(!r_ss && r_ss.error() == "duplicate symbol: 'foo' (defined in 's1.o' and 's2.o')",
          "duplicate strong symbol preserves the legacy error");
    auto duplicate = lw::link_with_diagnostics(std::array{weak1, strong1, strong2}, opts);
    check(!duplicate && duplicate.error().competing_definitions ==
                            ycxx::link::duplicate_symbol{"foo", {"s1.o", 1}, {"s2.o", 2}, ycxx::obj::target::wasm32},
          "duplicate strong symbol reports both defining objects rather than the earlier weak input");

    strong2.name = strong1.name;
    auto same_name = lw::link_with_diagnostics(std::array{strong1, strong2}, opts);
    check(!same_name && same_name.error().competing_definitions ==
                            ycxx::link::duplicate_symbol{"foo", {"s1.o", 0}, {"s1.o", 1}, ycxx::obj::target::wasm32},
          "two inputs with the same object name have distinct identities");

    auto& symbols = strong1.wasm->linking->symbols;
    auto repeated = symbols.front();
    symbols.push_back(std::move(repeated));
    auto one_input = lw::link_with_diagnostics(std::array{strong1}, opts);
    check(!one_input && one_input.error().competing_definitions ==
                            ycxx::link::duplicate_symbol{"foo", {"s1.o", 0}, {"s1.o", 0}, ycxx::obj::target::wasm32},
          "a single input with two definitions of the same name retains one input identity");
  }

  // Local isolation + local WASM_SYM_EXPORTED.
  {
    auto l1 = make_simple_fn_obj("l1.o", "helper", 10, binding_local | exported);
    auto l2 = make_simple_fn_obj("l2.o", "helper", 20, binding_local);
    lw::options opts;
    opts.no_entry = true;
    auto r = link_and_decode(std::array{l1, l2}, opts);
    check(r.has_value() && find_export(*r, "helper") != nullptr && r->code.size() == 1,
          "local symbols stay isolated and local WASM_SYM_EXPORTED is exported");
  }

  // Multi-symbol entity aliasing (main + weak __main_void on same body, overridden weak alias).
  {
    ow::module m1;
    m1.types.push_back({{}, {ow::val_type::i32()}});
    m1.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m1.functions = {0};
    m1.code.push_back({{}, {0x41, 42, 0x0B}});
    m1.linking.emplace();
    m1.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "main", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_weak, "__main_void", 0, 0, 0, 0, 0},
    };
    auto o1 = make_obj("alias1.o", false, std::move(m1));
    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"main", "__main_void"};
    auto r1 = link_and_decode(std::array{o1}, opts);
    check(r1.has_value() && r1->code.size() == 1 &&
              find_export(*r1, "main")->index == find_export(*r1, "__main_void")->index,
          "aliased symbols share single emitted function body");

    auto o2 = make_simple_fn_obj("alias2.o", "__main_void", 99, binding_global);
    auto r2 = link_and_decode(std::array{o1, o2}, opts);
    check(r2.has_value() && r2->code.size() == 2 &&
              find_export(*r2, "main")->index != find_export(*r2, "__main_void")->index,
          "overriding weak alias preserves strong alias body without collision");
  }

  // COMMON merging (max size & align) + strong override of COMMON + WASM_SYM_ABSOLUTE.
  {
    auto make_common = [](std::string name, std::uint32_t sz, std::uint8_t align_l2) {
      ow::module m;
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.linking.emplace();
      m.linking->symbols = {
          {ow::symbol_kind::data, binding_common, "comm_var", 0, 0, 0, sz, align_l2},
          {ow::symbol_kind::data, binding_global | absolute, "abs_sym", 0, 0, 0x1234, 0, 0},
      };
      return make_obj(std::move(name), false, std::move(m));
    };
    auto c1 = make_common("comm1.o", 12, 2);  // align 4, size 12
    ow::module m2;
    m2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m2.linking.emplace();
    m2.linking->symbols = {{ow::symbol_kind::data, binding_common, "comm_var", 0, 0, 0, 64, 5}};  // align 32, size 64
    auto c2 = make_obj("comm2.o", false, std::move(m2));
    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"comm_var", "abs_sym", "__data_end"};
    auto r = link_and_decode(std::array{c1, c2}, opts);
    check(r.has_value(), "COMMON + ABSOLUTE link succeeded");
    if (r) {
      const auto cv = exported_global_value(*r, "comm_var");
      const auto de = exported_global_value(*r, "__data_end");
      const auto av = exported_global_value(*r, "abs_sym");
      check(cv.has_value() && (*cv % 32 == 0), "COMMON merged alignment honored (32-byte aligned)");
      check(cv.has_value() && de.has_value() && (*de - *cv >= 64), "COMMON merged max size honored (64 bytes)");
      check(av == 0x1234, "WASM_SYM_ABSOLUTE resolves to exact offset 0x1234");
      check(r->data.empty(), "COMMON data is zero-omitted from Data section");
    }
  }

  // Undefined strong data error; undefined env func error vs allow_undefined vs allow_undefined_symbols
  // vs non-env import vs EXPLICIT_NAME import.
  {
    auto caller = make_caller_fn_obj("u.o", "_start", "missing_fn", 1);
    check(!lw::link(std::array{caller}).has_value(), "undefined strong env function rejected by default");

    lw::options forced;
    forced.no_entry = true;
    forced.exports = {"run", "missing_fn"};
    auto root = make_simple_fn_obj("root.o", "run", 0);
    const auto forced_failure = lw::link_with_diagnostics(std::array{caller, root}, forced);
    check(!forced_failure && forced_failure.error().missing_definition ==
              ycxx::link::undefined_symbol{"missing_fn", "", ycxx::obj::target::wasm32},
          "an explicit export of an undefined symbol does not cite a discarded caller");

    auto weak = make_caller_fn_obj("weak-ref.o", "weak_entry", "missing_fn", 1, binding_global, binding_weak | undefined);
    lw::options weak_only;
    weak_only.no_entry = true;
    weak_only.exports = {"weak_entry"};
    check(lw::link(std::array{weak}, weak_only).has_value(), "a live weak reference alone does not require a definition");
    auto both = weak_only;
    both.exports.push_back("_start");
    const auto both_failure = lw::link_with_diagnostics(std::array{weak, caller}, both);
    check(!both_failure && both_failure.error().missing_definition ==
              ycxx::link::undefined_symbol{"missing_fn", "u.o", ycxx::obj::target::wasm32},
          "the undefined report cites the live strong caller even when it visits the weak caller first");

    lw::options opts_allow;
    opts_allow.allow_undefined = true;
    auto r_allow = link_and_decode(std::array{caller}, opts_allow);
    check(r_allow.has_value() && r_allow->imports.size() == 1 && r_allow->imports[0].module_name == "env" &&
              r_allow->imports[0].field_name == "missing_fn",
          "allow_undefined turns unresolved env func into host import");

    lw::options opts_sym;
    opts_sym.allow_undefined_symbols = {"missing_fn"};
    auto r_sym = link_and_decode(std::array{caller}, opts_sym);
    check(r_sym.has_value() && r_sym->imports.size() == 1, "allow_undefined_symbols allows named host import");

    // Non-env import (wasi_snapshot_preview1) + EXPLICIT_NAME env import allowed by default!
    ow::module m_imp;
    m_imp.types.push_back({{}, {}});
    m_imp.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m_imp.imports.push_back({"wasi_snapshot_preview1", "proc_exit", ow::external_kind::func, 0, {}, {}, {}, {}});
    m_imp.imports.push_back({"env", "host_hook", ow::external_kind::func, 0, {}, {}, {}, {}});
    m_imp.functions = {0};
    bytes b = {0x10};
    ow::append_uleb32_padded5(b, 0);
    b.push_back(0x10);
    ow::append_uleb32_padded5(b, 1);
    b.push_back(0x0B);
    m_imp.code.push_back({{}, std::move(b)});
    m_imp.linking.emplace();
    m_imp.linking->symbols = {
        {ow::symbol_kind::function, binding_global | undefined | explicit_name, "__imported_wasi_proc_exit", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global | undefined | explicit_name, "my_hook", 1, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 2, 0, 0, 0, 0},
    };
    const auto sl = ow::compute_section_layout(m_imp);
    const auto cl = ow::compute_code_layout(m_imp);
    m_imp.relocs.push_back({"CODE", *sl.code,
                            {{ow::reloc_type::function_index_leb, cl[0].expr_offset + 1, 0, 0},
                             {ow::reloc_type::function_index_leb, cl[0].expr_offset + 7, 1, 0}},
                            ow::section_slot::after_linking});
    auto o_imp = make_obj("imp.o", false, std::move(m_imp));
    auto r_imp = link_and_decode(std::array{o_imp});
    check(r_imp.has_value() && r_imp->imports.size() == 2 &&
              r_imp->imports[0].module_name == "wasi_snapshot_preview1" &&
              r_imp->imports[0].field_name == "proc_exit" && r_imp->imports[1].module_name == "env" &&
              r_imp->imports[1].field_name == "host_hook",
          "non-env and EXPLICIT_NAME imports preserved with wire (module, field) names");

    // Undefined strong data symbol always fails even with allow_undefined.
    ow::module m_udata;
    m_udata.types.push_back({{}, {ow::val_type::i32()}});
    m_udata.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m_udata.functions = {0};
    bytes bd = {0x41};
    ow::append_sleb32_padded5(bd, 0);
    bd.push_back(0x0B);
    m_udata.code.push_back({{}, std::move(bd)});
    m_udata.linking.emplace();
    m_udata.linking->symbols = {
        {ow::symbol_kind::data, binding_global | undefined, "missing_data", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},
    };
    const auto sld = ow::compute_section_layout(m_udata);
    const auto cld = ow::compute_code_layout(m_udata);
    m_udata.relocs.push_back({"CODE", *sld.code, {{ow::reloc_type::memory_addr_sleb, cld[0].expr_offset + 1, 0, 0}},
                              ow::section_slot::after_linking});
    auto o_udata = make_obj("udata.o", false, std::move(m_udata));
    check(!lw::link(std::array{o_udata}, opts_allow).has_value(),
          "undefined strong data symbol rejected even with allow_undefined");
  }

  // Weak undefined data (0) and weak undefined function (table slot 0 + unreachable stub).
  {
    ow::module m;
    m.types.push_back({{}, {ow::val_type::i32()}});
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m.imports.push_back({"env", "weak_fn", ow::external_kind::func, 0, {}, {}, {}, {}});
    m.functions = {0};
    bytes b;
    b.push_back(0x41);  // i32.const weak_data -> 0
    const auto d_off = static_cast<std::uint32_t>(b.size());
    ow::append_sleb32_padded5(b, 0);
    b.push_back(0x41);  // i32.const table_idx(weak_fn) -> 0
    const auto t_off = static_cast<std::uint32_t>(b.size());
    ow::append_sleb32_padded5(b, 0);
    b.push_back(0x6A);  // i32.add
    b.push_back(0x10);  // call weak_fn -> unreachable stub
    const auto c_off = static_cast<std::uint32_t>(b.size());
    ow::append_uleb32_padded5(b, 0);
    b.push_back(0x6A);
    b.push_back(0x0B);
    m.code.push_back({{}, std::move(b)});
    m.linking.emplace();
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_weak | undefined, "", 0, 0, 0, 0, 0},       // 0: weak_fn
        {ow::symbol_kind::data, binding_weak | undefined, "weak_data", 0, 0, 0, 0, 0},  // 1: weak_data
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},           // 2: _start
    };
    const auto sl = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    m.relocs.push_back({"CODE", *sl.code,
                        {{ow::reloc_type::memory_addr_sleb, cl[0].expr_offset + d_off, 1, 0},
                         {ow::reloc_type::table_index_sleb, cl[0].expr_offset + t_off, 0, 0},
                         {ow::reloc_type::function_index_leb, cl[0].expr_offset + c_off, 0, 0}},
                        ow::section_slot::after_linking});
    auto o = make_obj("weak_undef.o", false, std::move(m));
    auto r = link_and_decode(std::array{o});
    check(r.has_value(), "weak undefined data & function link cleanly");
    if (r) {
      check(r->imports.empty(), "weak undefined function does not become host import");
      check(r->code.size() == 2 && r->code[1].expr == bytes{0x00, 0x0B},
            "weak undefined direct-called function gets synthesized unreachable;end stub");
      check(r->elements.empty(), "weak undefined function does not allocate indirect table slot");
      std::size_t p1 = d_off, p2 = t_off, p3 = c_off;
      check(*ow::decode_sleb32(r->code[0].expr, p1) == 0, "weak undefined data patches to 0");
      check(*ow::decode_sleb32(r->code[0].expr, p2) == 0, "weak undefined table index patches to 0");
      check(*ow::decode_uleb32(r->code[0].expr, p3) == 1u, "weak undefined call patches to stub func 1");
    }
  }

  // Function signature mismatch & symbol kind mismatch rejected.
  {
    auto f1 = make_simple_fn_obj("sig1.o", "f", 1, binding_global);  // ()->i32
    ow::module m2;
    m2.types.push_back({{}, {}});  // ()->()
    m2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m2.imports.push_back({"env", "f", ow::external_kind::func, 0, {}, {}, {}, {}});
    m2.functions = {0};
    m2.code.push_back({{}, {0x0B}});
    m2.linking.emplace();
    m2.linking->symbols = {
        {ow::symbol_kind::function, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
    };
    auto f2 = make_obj("sig2.o", false, std::move(m2));
    check(!lw::link(std::array{f1, f2}).has_value(), "function signature mismatch rejected");

    ow::module m3;
    m3.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m3.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
    m3.linking.emplace();
    m3.linking->segments = {{".data", 2, 0}};
    m3.linking->symbols = {{ow::symbol_kind::data, binding_global, "f", 0, 0, 0, 4, 0}};
    auto f3 = make_obj("kind3.o", false, std::move(m3));
    lw::options opts;
    opts.no_entry = true;
    check(!lw::link(std::array{f1, f3}, opts).has_value(), "symbol kind mismatch (func vs data) rejected");
  }
}

// ============================================================================
// Group 3: Linear memory layout (stack-first, no-stack-first, BSS, TLS, __start_/__stop_)
// ============================================================================
void test_memory_layout() {
  using namespace ow::symbol_flags;
  ow::module m;
  m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
  // seg 0: .rodata (4 bytes), seg 1: .data (8 bytes), seg 2: .tdata (4 bytes, align 8),
  // seg 3: .tbss (8 zero bytes, align 4), seg 4: .bss (16 zero bytes, align 4),
  // seg 5: .bss.nonzero (4 non-zero bytes -> preserved!), seg 6: custom_arr (4 bytes)
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {'A', 'B', 'C', 0}});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4, 5, 6, 7, 8}});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {9, 0, 0, 0}});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 0)});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(16, 0)});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {0x7F, 0, 0, 0}});
  m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {0xDE, 0xAD, 0xBE, 0xEF}});
  m.linking.emplace();
  m.linking->segments = {
      {".rodata.str", 2, ow::segment_flags::strings | ow::segment_flags::retain},
      {".data.g", 3, ow::segment_flags::retain},
      {".tdata.x", 3, ow::segment_flags::tls | ow::segment_flags::retain},
      {".tbss.y", 2, ow::segment_flags::tls | ow::segment_flags::retain},
      {".bss.zero", 2, ow::segment_flags::retain},
      {".bss.nonzero", 2, ow::segment_flags::retain},
      {"my_custom_sec", 2, 0},
  };
  m.linking->symbols = {
      {ow::symbol_kind::data, binding_global, "d_ro", 0, 0, 0, 4, 0},
      {ow::symbol_kind::data, binding_global, "d_bss", 0, 4, 0, 16, 0},
      {ow::symbol_kind::data, binding_global, "d_bss_nz", 0, 5, 0, 4, 0},
  };
  auto o = make_obj("mem.o", false, std::move(m));

  // Default --stack-first
  {
    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"__stack_low", "__stack_high", "__global_base", "__data_end", "__heap_base", "__heap_end",
                    "__wasm_first_page_end", "__dso_handle", "__tls_base", "__tls_size", "__tls_align",
                    "__start_my_custom_sec", "__stop_my_custom_sec", "__stack_pointer", "d_bss", "d_bss_nz"};
    auto r = link_and_decode(std::array{o}, opts);
    check(r.has_value(), "--stack-first layout links cleanly");
    if (r) {
      const auto sl = *exported_global_value(*r, "__stack_low");
      const auto sh = *exported_global_value(*r, "__stack_high");
      const auto gb = *exported_global_value(*r, "__global_base");
      const auto de = *exported_global_value(*r, "__data_end");
      const auto hb = *exported_global_value(*r, "__heap_base");
      const auto he = *exported_global_value(*r, "__heap_end");
      const auto fpe = *exported_global_value(*r, "__wasm_first_page_end");
      const auto dso = *exported_global_value(*r, "__dso_handle");
      const auto sp = *exported_global_value(*r, "__stack_pointer");
      const auto tb = *exported_global_value(*r, "__tls_base");
      const auto ts = *exported_global_value(*r, "__tls_size");
      const auto ta = *exported_global_value(*r, "__tls_align");
      const auto sc_s = *exported_global_value(*r, "__start_my_custom_sec");
      const auto sc_e = *exported_global_value(*r, "__stop_my_custom_sec");

      check(sl == 0 && sh == 65536 && sp == 65536, "stack-first: __stack_low=0, __stack_high=__stack_pointer=65536");
      check(gb == 65536 && dso == 65536 && fpe == 65536, "stack-first: __global_base=__dso_handle=__wasm_first_page_end=65536");
      check(gb < de && de <= hb && (hb % 16 == 0) && hb <= he, "stack-first: global_base < data_end <= heap_base <= heap_end");
      check(he == 131072 && r->memories[0].min == 2, "stack-first: initial_pages = 2 (131072 bytes)");
      check(ta == 8 && (tb % 8 == 0) && ts == 12, "TLS block aligned to 8 with size 12 (.tdata 4 + .tbss 8)");
      check(sc_e - sc_s == 4, "__start_my_custom_sec/__stop_my_custom_sec bracket 4-byte segment");
      // Non-zero .bss.nonzero must be present in emitted Data bytes, while pure .bss.zero is omitted!
      check(r->data.size() == 1, "active initialized segments coalesced into 1 segment");
      const auto bss_addr = *exported_global_value(*r, "d_bss");
      const auto bss_nz_addr = *exported_global_value(*r, "d_bss_nz");
      check(bss_nz_addr < bss_addr, "non-zero .bss placed in initialized data before zero-omitted .bss");
      const std::int64_t seg_end = gb + static_cast<std::int64_t>(r->data[0].bytes.size());
      check(seg_end <= bss_addr, "pure zero .bss omitted from emitted Data payload");
    }
  }

  // --no-stack-first + custom initial/max memory
  {
    lw::options opts;
    opts.no_entry = true;
    opts.stack_first = false;
    opts.stack_size = 4096;
    opts.global_base = 1024;
    opts.initial_memory = 131072;
    opts.max_memory = 262144;
    opts.exports = {"__stack_low", "__stack_high", "__global_base", "__data_end", "__heap_base", "__heap_end",
                    "__wasm_first_page_end"};
    auto r = link_and_decode(std::array{o}, opts);
    check(r.has_value(), "--no-stack-first with custom memory limits links cleanly");
    if (r) {
      const auto gb = *exported_global_value(*r, "__global_base");
      const auto de = *exported_global_value(*r, "__data_end");
      const auto sl = *exported_global_value(*r, "__stack_low");
      const auto sh = *exported_global_value(*r, "__stack_high");
      const auto hb = *exported_global_value(*r, "__heap_base");
      const auto he = *exported_global_value(*r, "__heap_end");
      const auto fpe = *exported_global_value(*r, "__wasm_first_page_end");
      check(gb == 1024 && de > 1024 && sl >= de && (sl % 16 == 0) && sh == sl + 4096 && hb == sh,
            "no-stack-first: global_base=1024 < data_end <= stack_low < stack_high == heap_base");
      check(he == 131072 && r->memories[0].min == 2 && r->memories[0].max == 4 && fpe == 65536,
            "custom initial_memory=2 pages, max_memory=4 pages, __wasm_first_page_end=65536");
    }
    opts.max_memory = 65536;  // smaller than initial_memory
    check(!lw::link(std::array{o}, opts).has_value(), "max_memory < initial_memory rejected");
    opts.max_memory = 70000;  // not page multiple
    check(!lw::link(std::array{o}, opts).has_value(), "non-page-multiple max_memory rejected");
  }
}

// ============================================================================
// Group 4: Priority-ordered __wasm_call_ctors synthesis
// ============================================================================
void test_init_funcs() {
  using namespace ow::symbol_flags;
  auto make_ctor_obj = [](std::string name, std::vector<std::pair<std::uint32_t, std::string>> ctors) {
    ow::module m;
    m.types.push_back({{}, {}});
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m.linking.emplace();
    for (std::uint32_t i = 0; i < ctors.size(); ++i) {
      m.functions.push_back(0);
      m.code.push_back({{}, {0x0B}});
      m.linking->symbols.push_back({ow::symbol_kind::function, binding_global, ctors[i].second, i, 0, 0, 0, 0});
      m.linking->init_funcs.push_back({ctors[i].first, i});
    }
    return make_obj(std::move(name), false, std::move(m));
  };
  auto o1 = make_ctor_obj("init1.o", {{200, "c200_a"}, {50, "c50"}});
  auto o2 = make_ctor_obj("init2.o", {{65535, "c65535"}, {200, "c200_b"}, {60, "c60"}});
  lw::options opts;
  opts.no_entry = true;
  opts.exports = {"__wasm_call_ctors", "c50", "c60", "c200_a", "c200_b", "c65535"};
  auto r = link_and_decode(std::array{o1, o2}, opts);
  check(r.has_value(), "multi-object priority-ordered __wasm_call_ctors links cleanly");
  if (r) {
    check(!r->start_func.has_value(), "linker does NOT set Wasm start section for __wasm_call_ctors");
    const std::uint32_t expected_order[5] = {
        find_export(*r, "c50")->index, find_export(*r, "c60")->index, find_export(*r, "c200_a")->index,
        find_export(*r, "c200_b")->index, find_export(*r, "c65535")->index};
    const auto& expr = r->code[find_export(*r, "__wasm_call_ctors")->index].expr;
    std::vector<std::uint32_t> actual;
    std::size_t pos = 0;
    while (pos < expr.size() && expr[pos] == 0x10) {
      ++pos;
      actual.push_back(*ow::decode_uleb32(expr, pos));
    }
    check(actual.size() == 5 && std::ranges::equal(actual, expected_order),
          "__wasm_call_ctors calls ctors in exact ascending priority & stable tie-break order");
  }

  {
    ow::module module;
    module.types.push_back({{}, {}});
    module.imports.push_back({"env", "missing_ctor", ow::external_kind::func, 0, {}, {}, {}, {}});
    module.functions = {0};
    module.code.push_back({{}, {0x0B}});
    module.linking.emplace();
    module.linking->symbols = {
        {ow::symbol_kind::function, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "run", 1, 0, 0, 0, 0},
    };
    module.linking->init_funcs = {{100, 0}};
    auto input = make_obj("init-ref.o", false, std::move(module));
    lw::options missing;
    missing.no_entry = true;
    missing.exports = {"run"};
    const auto failure = lw::link_with_diagnostics(std::array{std::move(input)}, missing);
    check(!failure && failure.error().missing_definition ==
              ycxx::link::undefined_symbol{"missing_ctor", "init-ref.o", ycxx::obj::target::wasm32},
          "an unresolved live initializer names the object containing its initializer record");
  }

  // Automatic WASM_INIT_FUNCS export wrapping when __wasm_call_ctors is not explicitly referenced
  // or exported (freestanding --no-entry / custom --entry), on both wasm32 and wasm64.
  for (bool is_64 : {false, true}) {
    const std::string tag = is_64 ? "wasm64" : "wasm32";
    ow::module m;
    m.types.push_back({{}, {}});                                                   // 0: () -> ()
    m.types.push_back({{ow::val_type::i32(), ow::val_type::i64()}, {ow::val_type::i64()}});  // 1: (i32, i64) -> i64
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                         is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
    // func 0: ctor -> calls helper (func 1)
    // func 1: helper -> nop
    // func 2: exported add_fn(i32, i64) -> i64
    m.functions = {0, 0, 1};
    bytes ctor_body = {0x10};
    ow::append_uleb32_padded5(ctor_body, 1);
    ctor_body.push_back(0x0B);
    m.code.push_back({{}, std::move(ctor_body)});
    m.code.push_back({{}, {0x0B}});
    m.code.push_back({{}, {0x20, 0x01, 0x0B}});  // local.get 1; end
    m.linking.emplace();
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_local, "ctor_fn", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_local, "ctor_helper", 1, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global | exported, "add_fn", 2, 0, 0, 0, 0},
    };
    m.linking->init_funcs = {{65535, 0}};
    const auto sl = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    m.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::function_index_leb, cl[0].expr_offset + 1, 1, 0}},
                        ow::section_slot::after_linking});
    auto obj = make_obj("auto_ctor_" + tag + ".o", is_64, std::move(m));

    lw::options auto_opts;
    auto_opts.no_entry = true;
    auto ar = link_and_decode(std::array{obj}, auto_opts);
    check(ar.has_value(), "auto-ctor export wrap (" + tag + ") links cleanly");
    if (ar) {
      // Defined funcs: ctor_fn (0), ctor_helper (1), add_fn (2), __wasm_call_ctors (3), wrapper (4).
      check(ar->functions.size() == 5, "auto-ctor (" + tag + ") emits ctor, helper, orig, __wasm_call_ctors, wrapper");
      const auto* add_exp = find_export(*ar, "add_fn");
      check(add_exp != nullptr && add_exp->kind == ow::external_kind::func && add_exp->index == 4,
            "auto-ctor (" + tag + ") points export 'add_fn' to synthesized wrapper");
      check(find_export(*ar, "__wasm_call_ctors") == nullptr,
            "auto-ctor (" + tag + ") does not export __wasm_call_ctors");
      if (add_exp && add_exp->index < ar->code.size()) {
        // Wrapper body: call 3 (__wasm_call_ctors); local.get 0; local.get 1; call 2 (orig add_fn); end
        const bytes want = {0x10, 0x03, 0x20, 0x00, 0x20, 0x01, 0x10, 0x02, 0x0B};
        check(ar->code[add_exp->index].expr == want,
              "auto-ctor (" + tag + ") wrapper calls __wasm_call_ctors then forwards params to unwrapped target");
      }
      if (ar->code.size() > 3) {
        const bytes want_ctors = {0x10, 0x00, 0x0B};
        check(ar->code[3].expr == want_ctors,
              "auto-ctor (" + tag + ") __wasm_call_ctors invokes live ctor_fn");
      }
    }

    // Opt-out: explicitly exporting __wasm_call_ctors leaves 'add_fn' unwrapped.
    lw::options optout_opts;
    optout_opts.no_entry = true;
    optout_opts.exports = {"__wasm_call_ctors"};
    auto or_res = link_and_decode(std::array{obj}, optout_opts);
    check(or_res.has_value(), "auto-ctor opt-out (" + tag + ") links cleanly");
    if (or_res) {
      check(or_res->functions.size() == 4, "auto-ctor opt-out (" + tag + ") emits no export wrapper");
      const auto* add_exp = find_export(*or_res, "add_fn");
      check(add_exp != nullptr && add_exp->index == 2,
            "auto-ctor opt-out (" + tag + ") exports unwrapped add_fn directly");
    }

    // Archive-extracted member with init_func and zero live chunks must NOT trigger auto-ctor wrapping
    // or pull constructor dependencies under --gc-sections (matching wasm-ld), while --no-gc-sections does.
    {
      ow::module m_direct;
      m_direct.types.push_back({{}, {ow::val_type::i32()}});
      m_direct.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                                  is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m_direct.functions = {0};
      m_direct.code.push_back({{}, i32_const_expr(7)});
      m_direct.linking.emplace();
      m_direct.linking->symbols = {
          {ow::symbol_kind::function, binding_global | exported, "ping", 0, 0, 0, 0, 0},
      };
      auto direct_obj = make_obj("direct_" + tag + ".o", is_64, std::move(m_direct));

      ow::module m_ar;
      m_ar.types.push_back({{}, {}});
      m_ar.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                              is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m_ar.functions = {0};
      m_ar.code.push_back({{}, {0x0B}});
      m_ar.data.push_back({ow::data_mode::active_mem0, 0, is_64 ? i64_const_expr(0) : i32_const_expr(0), {1, 2, 3, 4}});
      m_ar.linking.emplace();
      m_ar.linking->segments = {{".rodata.marker", 2, 0}};
      m_ar.linking->symbols = {
          {ow::symbol_kind::function, binding_local, "ar_ctor", 0, 0, 0, 0, 0},
          {ow::symbol_kind::data, binding_local | no_strip, "ar_marker", 0, 0, 0, 4, 0},
      };
      m_ar.linking->init_funcs = {{65535, 0}};
      auto ar_obj = make_obj("libar.a(ar_" + tag + ".o)", is_64, std::move(m_ar));

      lw::options gc_opts;
      gc_opts.no_entry = true;
      gc_opts.direct_object_count = 1;
      auto gr = link_and_decode(std::array{direct_obj, ar_obj}, gc_opts);
      check(gr.has_value(), "dead archive init_func (" + tag + ") links cleanly");
      if (gr) {
        check(gr->functions.size() == 1,
              "dead archive init_func (" + tag + ") emits no __wasm_call_ctors or export wrapper under --gc-sections");
        const auto* ping_exp = find_export(*gr, "ping");
        check(ping_exp != nullptr && ping_exp->index == 0,
              "dead archive init_func (" + tag + ") exports unwrapped ping directly");
      }

      lw::options nogc_opts = gc_opts;
      nogc_opts.gc_sections = false;
      auto ngr = link_and_decode(std::array{direct_obj, ar_obj}, nogc_opts);
      check(ngr.has_value(), "archive init_func --no-gc-sections (" + tag + ") links cleanly");
      if (ngr) {
        check(ngr->functions.size() == 4,
              "archive init_func --no-gc-sections (" + tag + ") emits ping, ar_ctor, __wasm_call_ctors, wrapper");
      }
    }
  }
}

// ============================================================================
// Group 5: table32 (wasm32) and table64 (wasm64) indirect table & element segments
// ============================================================================
void test_tables_32_and_64() {
  using namespace ow::symbol_flags;
  auto test_width = [](bool is_64) {
    ow::module m;
    m.types.push_back({{}, {ow::val_type::i32()}});
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                         is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
    m.imports.push_back({"env", "__indirect_function_table", ow::external_kind::table, 0,
                         {ow::val_type::funcref(), is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), std::nullopt},
                         {}, {}, {}});
    m.functions = {0, 0, 0};  // 0: target_a, 1: target_b, 2: _start (takes addr of a, b, a)
    m.code.push_back({{}, {0x41, 1, 0x0B}});
    m.code.push_back({{}, {0x41, 2, 0x0B}});
    bytes sb;
    const auto rtype = is_64 ? ow::reloc_type::table_index_sleb64 : ow::reloc_type::table_index_sleb;
    auto push_tref = [&]() -> std::uint32_t {
      sb.push_back(is_64 ? 0x42 : 0x41);
      const auto off = static_cast<std::uint32_t>(sb.size());
      if (is_64) ow::append_sleb64_padded10(sb, 0);
      else ow::append_sleb32_padded5(sb, 0);
      sb.push_back(0x1A);  // drop
      return off;
    };
    const auto off_a1 = push_tref();
    const auto off_b = push_tref();
    const auto off_a2 = push_tref();
    sb.insert(sb.end(), {0x41, 0, 0x0B});
    m.code.push_back({{}, std::move(sb)});
    m.linking.emplace();
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "target_a", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "target_b", 1, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 2, 0, 0, 0, 0},
        {ow::symbol_kind::table, binding_global | undefined, "", 0, 0, 0, 0, 0},
    };
    const auto sl = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    m.relocs.push_back({"CODE", *sl.code,
                        {{rtype, cl[2].expr_offset + off_a1, 0, 0},
                         {rtype, cl[2].expr_offset + off_b, 1, 0},
                         {rtype, cl[2].expr_offset + off_a2, 0, 0}},
                        ow::section_slot::after_linking});
    auto o = make_obj(is_64 ? "t64.o" : "t32.o", is_64, std::move(m));

    lw::options opts;
    opts.export_table = true;
    auto r = link_and_decode(std::array{o}, opts);
    check(r.has_value(), is_64 ? "table64 link succeeds" : "table32 link succeeds");
    if (r) {
      check(r->tables.size() == 1 && r->tables[0].lim.is_64() == is_64 && r->tables[0].lim.min == 3 &&
                r->tables[0].lim.max == 3,
            is_64 ? "table64 limits has is_64=true and size=3 (null+2 funcs)" : "table32 limits size=3 (null+2 funcs)");
      check(find_export(*r, "__indirect_function_table") != nullptr, "__indirect_function_table exported");
      check(r->elements.size() == 1 && r->elements[0].func_indices.size() == 2,
            "duplicate table refs deduplicated to 2 element slots");
      const bytes expected_off = is_64 ? i64_const_expr(1) : i32_const_expr(1);
      check(r->elements[0].offset_expr == expected_off,
            is_64 ? "table64 Element offset_expr is i64.const 1" : "table32 Element offset_expr is i32.const 1");
    }

    opts.growable_table = true;
    auto rg = link_and_decode(std::array{o}, opts);
    check(rg.has_value() && !rg->tables[0].lim.has_max(),
          is_64 ? "table64 growable_table omits max" : "table32 growable_table omits max");
  };
  test_width(false);
  test_width(true);
}

// ============================================================================
// Group 6: Archive lazy extraction (backward/cyclic, weak-not-pulled, strong override, -u, mixed-arch)
// ============================================================================
void test_archive_extraction() {
  using namespace ow::symbol_flags;
  auto encode_member = [](const ycxx::obj::object& o) -> std::string {
    auto b = ow::write_object(o);
    return std::string(reinterpret_cast<const char*>(b->data()), b->size());
  };

  // Backward dependency in archive: member 0 defines `leaf`, member 1 defines `mid` -> `leaf`,
  // member 2 defines `entry_helper` -> `mid`, member 3 defines `unused`.
  auto m_leaf = make_simple_fn_obj("leaf.o", "leaf", 7);
  auto m_mid = make_caller_fn_obj("mid.o", "mid", "leaf", 3);
  auto m_helper = make_caller_fn_obj("helper.o", "entry_helper", "mid", 5);
  auto m_unused = make_simple_fn_obj("unused.o", "unused", 99);
  auto m_weak_override = make_simple_fn_obj("strong_w.o", "weak_sym", 55);
  // Member that defines BOTH strong `weak_sym` and `pull_me` (tests strong override when pulled for another sym).
  ow::module mw;
  mw.types.push_back({{}, {ow::val_type::i32()}});
  mw.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
  mw.functions = {0, 0};
  mw.code.push_back({{}, {0x41, 77, 0x0B}});
  mw.code.push_back({{}, {0x41, 88, 0x0B}});
  mw.linking.emplace();
  mw.linking->symbols = {
      {ow::symbol_kind::function, binding_global, "weak_sym", 0, 0, 0, 0, 0},
      {ow::symbol_kind::function, binding_global, "pull_me", 1, 0, 0, 0, 0},
  };
  auto m_both = make_obj("both.o", false, std::move(mw));

  const std::string s0 = encode_member(m_leaf);
  const std::string s1 = encode_member(m_mid);
  const std::string s2 = encode_member(m_helper);
  const std::string s3 = encode_member(m_unused);
  const std::string s4 = encode_member(m_both);

  std::vector<ycxx::obj::archive::member_input> mems = {
      {"leaf.o", s0}, {"mid.o", s1}, {"helper.o", s2}, {"unused.o", s3}, {"both.o", s4},
  };
  auto ar_bytes = ycxx::obj::archive::write(mems);
  check(ar_bytes.has_value(), "archive::write builds Wasm GNU archive");
  lw::archive_input ar_in("libtest.a", *ar_bytes);

  // Case 1: Backward rescanning pulls helper -> mid -> leaf, skips unused & both.
  auto main_obj = make_caller_fn_obj("main.o", "_start", "entry_helper", 1);
  auto weak_obj = make_simple_fn_obj("weak_def.o", "weak_sym", 12, binding_weak);
  {
    std::vector<lw::static_operand> ops = {std::cref(main_obj), std::cref(weak_obj), std::cref(ar_in)};
    auto sel = lw::select_archive_members(ops);
    check(sel.has_value() && sel->size() == 5,
          "backward archive rescan pulls helper+mid+leaf (5 total), skips unused and weak-already-defined both.o");
    if (sel) {
      auto linked = link_and_decode(*sel);
      check(linked.has_value(), "selected archive members link cleanly");
    }
  }

  // Case 2: Seeding -u pull_me extracts both.o, whose strong weak_sym overrides weak_def.o's weak_sym!
  {
    std::vector<lw::static_operand> ops = {std::cref(main_obj), std::cref(weak_obj), std::cref(ar_in)};
    std::vector<std::string> undef = {"pull_me"};
    auto sel = lw::select_archive_members(ops, undef);
    check(sel.has_value() && sel->size() == 6, "-u pull_me extracts both.o (6 total)");
    if (sel) {
      lw::options opts;
      opts.exports = {"weak_sym"};
      auto linked = link_and_decode(*sel, opts);
      check(linked.has_value(), "link with extracted strong override succeeds");
      if (linked) {
        const auto* ws = find_export(*linked, "weak_sym");
        check(ws != nullptr && linked->code[ws->index].expr[1] == 77,
              "strong weak_sym from archive member pulled for pull_me overrides weak definition");
      }
    }
  }

  // Case 3: Mixed wasm64 + wasm32 archive rejection.
  {
    auto o64 = make_caller_fn_obj("m64.o", "_start", "entry_helper", 1, binding_global, binding_global | undefined, true);
    std::vector<lw::static_operand> ops = {std::cref(o64), std::cref(ar_in)};
    check(!lw::select_archive_members(ops).has_value(), "select_archive_members rejects mixed wasm64/wasm32 archive");
  }

  // Case 4: Multi-pass cross-archive cycle (libA <-> libB) resolves in either archive order.
  {
    auto m_a1 = make_caller_fn_obj("a1.o", "fn_a1", "fn_b1", 1);
    auto m_a2 = make_simple_fn_obj("a2.o", "fn_a2", 2);
    auto m_b1 = make_caller_fn_obj("b1.o", "fn_b1", "fn_a2", 3);
    const std::string sa1 = encode_member(m_a1);
    const std::string sa2 = encode_member(m_a2);
    const std::string sb1 = encode_member(m_b1);
    std::vector<ycxx::obj::archive::member_input> mems_a = {{"a1.o", sa1}, {"a2.o", sa2}};
    std::vector<ycxx::obj::archive::member_input> mems_b = {{"b1.o", sb1}};
    auto ar_a_bytes = ycxx::obj::archive::write(mems_a);
    auto ar_b_bytes = ycxx::obj::archive::write(mems_b);
    check(ar_a_bytes.has_value() && ar_b_bytes.has_value(), "cross-archive cycle archives build");
    lw::archive_input ar_a("libA.a", *ar_a_bytes);
    lw::archive_input ar_b("libB.a", *ar_b_bytes);
    auto entry = make_caller_fn_obj("entry.o", "_start", "fn_a1", 0);

    for (bool reverse_order : {false, true}) {
      std::vector<lw::static_operand> ops = reverse_order
                                                ? std::vector<lw::static_operand>{std::cref(entry), std::cref(ar_b), std::cref(ar_a)}
                                                : std::vector<lw::static_operand>{std::cref(entry), std::cref(ar_a), std::cref(ar_b)};
      auto sel = lw::select_archive_members(ops);
      check(sel.has_value() && sel->size() == 4,
            reverse_order ? "multi-pass cross-archive cycle resolves in reversed order [libB, libA]"
                          : "multi-pass cross-archive cycle resolves in forward order [libA, libB]");
      if (sel) {
        auto linked = link_and_decode(*sel);
        check(linked.has_value(), "cross-archive cycle selected objects link cleanly");
      }
    }
  }

  // Case 5: Empty 8-byte GNU archive ("!<arch>\n", e.g. WASI libm.a stub) is accepted cleanly.
  {
    lw::archive_input empty_ar("libempty.a", std::string("!<arch>\n"));
    auto entry = make_simple_fn_obj("only.o", "_start", 0);
    std::vector<lw::static_operand> ops = {std::cref(entry), std::cref(empty_ar)};
    auto sel = lw::select_archive_members(ops);
    check(sel.has_value() && sel->size() == 1, "empty 8-byte GNU archive accepted cleanly");
  }

  // Case 6 [BUG-T5-B1]: Earlier override archive wins for transitive dependencies pulled by a later
  // archive (e.g. libc-printscan-long-double.a before libc.a), on both wasm32 and wasm64, and for
  // both indexed archives and unindexed fallback archives.
  for (bool is_64 : {false, true}) {
    auto caller = make_caller_fn_obj("caller.o", "_start", "base_entry", 0, binding_global,
                                     binding_global | undefined, is_64);
    auto base_entry = make_caller_fn_obj("base_entry.o", "base_entry", "helper", 100, binding_global,
                                         binding_global | undefined, is_64);
    auto base_helper = make_simple_fn_obj("base_helper.o", "helper", 1, binding_global, is_64);
    auto ov_helper = make_simple_fn_obj("ov_helper.o", "helper", 42, binding_global, is_64);

    const std::string s_be = encode_member(base_entry);
    const std::string s_bh = encode_member(base_helper);
    const std::string s_oh = encode_member(ov_helper);

    std::vector<ycxx::obj::archive::member_input> mems_ov = {{"ov_helper.o", s_oh}};
    std::vector<ycxx::obj::archive::member_input> mems_base = {{"base_entry.o", s_be}, {"base_helper.o", s_bh}};
    auto ar_ov_bytes = ycxx::obj::archive::write(mems_ov);
    auto ar_base_bytes = ycxx::obj::archive::write(mems_base);
    check(ar_ov_bytes.has_value() && ar_base_bytes.has_value(), "override/base archives build");
    lw::archive_input ar_ov("liboverride.a", *ar_ov_bytes);
    lw::archive_input ar_base("libbase.a", *ar_base_bytes);

    std::vector<lw::static_operand> ops = {std::cref(caller), std::cref(ar_ov), std::cref(ar_base)};
    auto sel = lw::select_archive_members(ops);
    check(sel.has_value() && sel->size() == 3,
          is_64 ? "wasm64 override archive extracts caller + base_entry + ov_helper"
                : "wasm32 override archive extracts caller + base_entry + ov_helper");
    if (sel) {
      lw::options opts;
      opts.exports = {"helper"};
      auto linked = link_and_decode(*sel, opts);
      check(linked.has_value(), "override archive selection links cleanly");
      if (linked) {
        const auto* h = find_export(*linked, "helper");
        check(h != nullptr && linked->code[h->index].expr[1] == 42,
              is_64 ? "wasm64 earlier override archive wins transitive helper (42, not 1)"
                    : "wasm32 earlier override archive wins transitive helper (42, not 1)");
      }
    }

    // Unindexed GNU archive (no `/` symbol table) still honours override archive precedence.
    auto make_unindexed_ar = [](std::string_view member_name, std::string_view payload) {
      std::string out = "!<arch>\n";
      std::string hdr = std::format("{:<16}0           0     0     100644  {:<10}`\n",
                                    std::string(member_name) + "/", payload.size());
      out += hdr;
      out += payload;
      if (payload.size() % 2 != 0) out.push_back('\n');
      return out;
    };
    lw::archive_input ar_ov_unidx("liboverride_unidx.a", make_unindexed_ar("ov_helper.o", s_oh));
    std::vector<lw::static_operand> ops_u = {std::cref(caller), std::cref(ar_ov_unidx), std::cref(ar_base)};
    auto sel_u = lw::select_archive_members(ops_u);
    check(sel_u.has_value() && sel_u->size() == 3, "unindexed override archive extracts 3 members");
    if (sel_u) {
      lw::options opts;
      opts.exports = {"helper"};
      auto linked = link_and_decode(*sel_u, opts);
      check(linked.has_value(), "unindexed override archive links cleanly");
      if (linked) {
        const auto* h = find_export(*linked, "helper");
        check(h != nullptr && linked->code[h->index].expr[1] == 42,
              "unindexed earlier override archive wins transitive helper (42, not 1)");
      }
    }
  }

  // Case 7 [BUG-T5-A3]: Chained CRT archive (_start -> __main_void -> __main_argc_argv -> main)
  // extracts user archive defining __main_argc_argv ahead of CRT fallback, and diagnoses missing main.
  {
    auto crt_start = make_caller_fn_obj("crt_start.o", "_start", "__main_void", 0, binding_global,
                                        binding_global | undefined, true);
    auto crt_mv = make_caller_fn_obj("crt_mv.o", "__main_void", "__main_argc_argv", 0, binding_global,
                                     binding_global | undefined, true);
    auto crt_ma = make_caller_fn_obj("crt_ma.o", "__main_argc_argv", "main", 0, binding_global,
                                     binding_global | undefined, true);
    auto user_m2 = make_simple_fn_obj("user_m2.o", "__main_argc_argv", 42, binding_global, true);

    const std::string s_cs = encode_member(crt_start);
    const std::string s_mv = encode_member(crt_mv);
    const std::string s_ma = encode_member(crt_ma);
    const std::string s_um = encode_member(user_m2);

    std::vector<ycxx::obj::archive::member_input> crt_mems = {
        {"crt_start.o", s_cs}, {"crt_mv.o", s_mv}, {"crt_ma.o", s_ma}};
    std::vector<ycxx::obj::archive::member_input> user_mems = {{"user_m2.o", s_um}};
    auto ar_crt_b = ycxx::obj::archive::write(crt_mems);
    auto ar_usr_b = ycxx::obj::archive::write(user_mems);
    check(ar_crt_b.has_value() && ar_usr_b.has_value(), "chained CRT and user archives build");
    lw::archive_input ar_crt("libcrt.a", *ar_crt_b);
    lw::archive_input ar_usr("libmain.a", *ar_usr_b);

    std::vector<std::string> undef = {"_start"};
    std::vector<lw::static_operand> ops_ok = {std::cref(ar_usr), std::cref(ar_crt)};
    auto sel_ok = lw::select_archive_members(ops_ok, undef);
    check(sel_ok.has_value() && sel_ok->size() == 3,
          "chained CRT extracts crt_start + crt_mv + user libmain.a(__main_argc_argv)");
    if (sel_ok) {
      lw::options opts;
      opts.exports = {"__main_argc_argv"};
      auto linked = link_and_decode(*sel_ok, opts);
      check(linked.has_value(), "chained CRT + user archive links cleanly");
      if (linked) {
        const auto* ma = find_export(*linked, "__main_argc_argv");
        check(ma != nullptr && linked->code[ma->index].expr[1] == 42,
              "user archive __main_argc_argv (42) selected over CRT fallback");
      }
    }

    auto helper_only = make_simple_fn_obj("helper.o", "helper_only", 1, binding_global, true);
    std::vector<lw::static_operand> ops_miss = {std::cref(helper_only), std::cref(ar_crt)};
    auto sel_miss = lw::select_archive_members(ops_miss, undef);
    check(sel_miss.has_value(), "missing-main selection succeeds before link check");
    if (sel_miss) {
      auto linked_miss = lw::link(*sel_miss);
      check(!linked_miss.has_value() && linked_miss.error().find("main") != std::string::npos,
            "missing main produces undefined symbol diagnostic naming 'main'");
    }
  }
}

// ============================================================================
// Group 7: Target features merging & arch mismatch rejection
// ============================================================================
void test_target_features_and_arch() {
  auto o1 = make_simple_fn_obj("tf1.o", "_start", 1);
  o1.wasm->target_features = std::vector<ow::target_feature>{
      {ow::feature_prefix::used, "sign-ext"},
      {ow::feature_prefix::used, "mutable-globals"},
      {ow::feature_prefix::disallowed, "shared-mem"},
  };
  auto o2 = make_simple_fn_obj("tf2.o", "aux", 2);
  o2.wasm->target_features = std::vector<ow::target_feature>{
      {ow::feature_prefix::used, "bulk-memory"},
      {ow::feature_prefix::disallowed, "shared-mem"},
  };
  auto r = link_and_decode(std::array{o1, o2});
  check(r.has_value() && r->target_features.has_value() && r->target_features->size() == 3 &&
            (*r->target_features)[0].name == "bulk-memory" &&
            (*r->target_features)[1].name == "mutable-globals" &&
            (*r->target_features)[2].name == "sign-ext",
        "target_features merges sorted unique '+' features and omits non-conflicting '-' features");

  // Conflict: +shared-mem vs -shared-mem
  o2.wasm->target_features->push_back({ow::feature_prefix::used, "shared-mem"});
  auto conflict = lw::link(std::array{o1, o2});
  check(!conflict.has_value() && conflict.error().find("shared-mem") != std::string::npos,
        "conflicting +/- target_features rejected with feature name");

  // Disabling check_features bypasses conflict
  lw::options no_chk;
  no_chk.check_features = false;
  check(lw::link(std::array{o1, o2}, no_chk).has_value(), "check_features=false permits feature mismatch");

  // wasm64 enforces +memory64 and rejects -memory64; mixed wasm32/wasm64 rejected.
  auto o64 = make_simple_fn_obj("w64.o", "_start", 1, ow::symbol_flags::binding_global, true);
  auto r64 = link_and_decode(std::array{o64});
  check(r64.has_value() && r64->target_features.has_value() && (*r64->target_features)[0].name == "memory64",
        "wasm64 link emits +memory64 target_feature");
  o64.wasm->target_features = std::vector<ow::target_feature>{{ow::feature_prefix::disallowed, "memory64"}};
  check(!lw::link(std::array{o64}).has_value(), "wasm64 rejects disallowed -memory64");

  o64.wasm->target_features = std::nullopt;
  check(!lw::link(std::array{o1, o64}).has_value(), "mixed wasm32 and wasm64 objects rejected");
}

// ============================================================================
// Group 8: ALL 27 relocation types (0..26) + init_expr remapping + padded-LEB reloc rebasing
// ============================================================================
void test_all_27_relocations_and_padded_leb() {
  using namespace ow::symbol_flags;

  // --- Part A: All wasm32 relocation types (0..13, 20, 21, 23, 26) + global init_expr remap ---
  {
    ow::module m;
    m.types.push_back({{}, {ow::val_type::i32()}});  // 0: ()->i32
    m.types.push_back({{}, {}});                     // 1: ()->()
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m.imports.push_back({"env", "__indirect_function_table", ow::external_kind::table, 0,
                         {ow::val_type::funcref(), ow::limits::make_32(0), std::nullopt}, {}, {}, {}});
    m.imports.push_back({"env", "__memory_base", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
    m.imports.push_back({"env", "__table_base", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
    m.imports.push_back({"env", "ext_g", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});

    // Defined tag 0, defined global 0 (init_expr = global.get ext_g; end), defined func 0 (`target`), func 1 (`_start`)
    m.tags.push_back({0, 1});
    m.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x02, 0x0B}});  // global.get 2 (ext_g) -> remapped!
    m.functions = {0, 0};
    m.code.push_back({{}, {0x41, 5, 0x0B}});  // func 0: target

    // func 1 (_start): exercises Code relocs 0, 1, 3, 4, 6, 7, 10, 11, 12, 20, 21 (with negative addends!)
    bytes expr;
    auto push5 = [&](std::uint8_t op) -> std::uint32_t {
      expr.push_back(op);
      const auto off = static_cast<std::uint32_t>(expr.size());
      ow::append_uleb32_padded5(expr, 0);
      return off;
    };
    const auto off_fn_leb = push5(0x10);      // 0: function_index_leb (call target)
    expr.push_back(0x1A);                     // drop
    const auto off_tbl_sleb = push5(0x41);    // 1: table_index_sleb
    expr.push_back(0x1A);
    const auto off_mem_sleb = push5(0x41);    // 4: memory_addr_sleb (addend -4)
    expr.push_back(0x28);                     // i32.load
    expr.push_back(0x02);                     // align=2
    const auto off_mem_leb = static_cast<std::uint32_t>(expr.size());
    ow::append_uleb32_padded5(expr, 0);       // 3: memory_addr_leb (addend +4)
    expr.push_back(0x1A);
    const auto off_rel_mem = push5(0x41);     // 11: memory_addr_rel_sleb (addend +2)
    expr.push_back(0x1A);
    const auto off_rel_tbl = push5(0x41);     // 12: table_index_rel_sleb
    expr.push_back(0x1A);
    const auto off_tls_sleb = push5(0x41);    // 21: memory_addr_tls_sleb (addend +4)
    expr.push_back(0x1A);
    const auto off_glob_leb = push5(0x23);    // 7: global_index_leb (my_glob)
    expr.push_back(0x1A);
    expr.push_back(0x41);
    expr.push_back(0x01);                     // i32.const 1
    expr.push_back(0x11);                     // call_indirect
    const auto off_type_leb = static_cast<std::uint32_t>(expr.size());
    ow::append_uleb32_padded5(expr, 0);       // 6: type_index_leb (type 0)
    const auto off_tnum_leb = static_cast<std::uint32_t>(expr.size());
    ow::append_uleb32_padded5(expr, 0);       // 20: table_number_leb
    expr.push_back(0x1A);
    const auto off_ev_leb = push5(0x08);      // 10: event_index_leb (throw tag 0)
    expr.push_back(0x0B);
    m.code.push_back({{}, std::move(expr)});

    // Data segments: seg 0 (.data, 20 bytes) holds Data relocs: 2 (table_index_i32), 5 (memory_addr_i32),
    // 23 (memory_addr_locrel_i32), 13 (global_index_i32), 26 (function_index_i32).
    // seg 1 (.tdata, 8 bytes) for TLS reloc 21.
    m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(20, 0)});
    m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4, 5, 6, 7, 8}});
    // Custom section ".meta32" (12 bytes) holds relocs: 8 (function_offset_i32), 9 (section_offset_i32), 26 (function_index_i32).
    m.custom_sections.push_back({".meta32", bytes(12, 0), ow::section_slot::after_data, 0});

    m.linking.emplace();
    m.linking->segments = {{".data.d32", 2, 0}, {".tdata.t32", 2, ow::segment_flags::tls}};
    const auto sl = ow::compute_section_layout(m);
    const std::uint32_t custom_sec_idx = sl.custom_indices[0];
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "target", 0, 0, 0, 0, 0},                 // 0
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},                 // 1
        {ow::symbol_kind::data, binding_global, "d32", 0, 0, 8, 12, 0},                       // 2 (offset 8 in seg 0)
        {ow::symbol_kind::data, binding_global | tls, "t32", 0, 1, 4, 4, 0},                  // 3 (offset 4 in .tdata)
        {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},             // 4: __memory_base
        {ow::symbol_kind::global, binding_global | undefined, "", 1, 0, 0, 0, 0},             // 5: __table_base
        {ow::symbol_kind::global, binding_global | undefined | explicit_name, "ext_g", 2, 0, 0, 0, 0},  // 6: ext_g
        {ow::symbol_kind::global, binding_global, "my_glob", 3, 0, 0, 0, 0},                  // 7: defined global 0
        {ow::symbol_kind::table, binding_global | undefined, "", 0, 0, 0, 0, 0},              // 8: __indirect_function_table
        {ow::symbol_kind::event, binding_global, "my_tag", 0, 0, 0, 0, 0},                    // 9: defined tag 0
        {ow::symbol_kind::section, binding_local, "", custom_sec_idx, 0, 0, 0, 0},            // 10: .meta32
    };
    const auto sl2 = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    const auto dl = ow::compute_data_layout(m);

    m.relocs.push_back({"CODE", *sl2.code,
                        {{ow::reloc_type::function_index_leb, cl[1].expr_offset + off_fn_leb, 0, 0},
                         {ow::reloc_type::table_index_sleb, cl[1].expr_offset + off_tbl_sleb, 0, 0},
                         {ow::reloc_type::memory_addr_sleb, cl[1].expr_offset + off_mem_sleb, 2, -4},
                         {ow::reloc_type::memory_addr_leb, cl[1].expr_offset + off_mem_leb, 2, 4},
                         {ow::reloc_type::memory_addr_rel_sleb, cl[1].expr_offset + off_rel_mem, 2, 2},
                         {ow::reloc_type::table_index_rel_sleb, cl[1].expr_offset + off_rel_tbl, 0, 0},
                         {ow::reloc_type::memory_addr_tls_sleb, cl[1].expr_offset + off_tls_sleb, 3, 4},
                         {ow::reloc_type::global_index_leb, cl[1].expr_offset + off_glob_leb, 7, 0},
                         {ow::reloc_type::type_index_leb, cl[1].expr_offset + off_type_leb, 0, 0},
                         {ow::reloc_type::table_number_leb, cl[1].expr_offset + off_tnum_leb, 8, 0},
                         {ow::reloc_type::event_index_leb, cl[1].expr_offset + off_ev_leb, 9, 0}},
                        ow::section_slot::after_linking});
    m.relocs.push_back({"DATA", *sl2.data,
                        {{ow::reloc_type::table_index_i32, dl[0].bytes_offset + 0, 0, 0},
                         {ow::reloc_type::memory_addr_i32, dl[0].bytes_offset + 4, 2, 4},
                         {ow::reloc_type::memory_addr_locrel_i32, dl[0].bytes_offset + 8, 2, 4},  // d32+4 - (seg0+8) = +4
                         {ow::reloc_type::global_index_i32, dl[0].bytes_offset + 12, 7, 0},
                         {ow::reloc_type::function_index_i32, dl[0].bytes_offset + 16, 0, 0}},
                        ow::section_slot::after_linking});
    m.relocs.push_back({".meta32", custom_sec_idx,
                        {{ow::reloc_type::function_offset_i32, 0, 0, 2},
                         {ow::reloc_type::section_offset_i32, 4, 10, 6},
                         {ow::reloc_type::function_index_i32, 8, 0, 0}},
                        ow::section_slot::after_relocs});
    auto o = make_obj("rel32.o", false, std::move(m));
    lw::options opts;
    opts.exports = {"d32", "my_glob"};
    auto r = link_and_decode(std::array{o}, opts);
    check(r.has_value(), "all 18 wasm32 relocation types link cleanly");
    if (r) {
      const auto d32_addr = static_cast<std::uint32_t>(*exported_global_value(*r, "d32"));
      const auto my_glob_idx = find_export(*r, "my_glob")->index;
      const auto& ce = r->code[1].expr;
      auto dec_u = [&](std::uint32_t off) { std::size_t p = off; return *ow::decode_uleb32(ce, p); };
      auto dec_s = [&](std::uint32_t off) { std::size_t p = off; return *ow::decode_sleb32(ce, p); };

      check(dec_u(off_fn_leb) == 0u, "R_WASM_FUNCTION_INDEX_LEB patched");
      check(dec_s(off_tbl_sleb) == 1, "R_WASM_TABLE_INDEX_SLEB patched to slot 1");
      check(static_cast<std::uint32_t>(dec_s(off_mem_sleb)) == d32_addr - 4,
            "R_WASM_MEMORY_ADDR_SLEB with negative addend -4 patched");
      check(dec_u(off_mem_leb) == d32_addr + 4, "R_WASM_MEMORY_ADDR_LEB with +4 patched");
      check(static_cast<std::uint32_t>(dec_s(off_rel_mem)) == d32_addr + 2, "R_WASM_MEMORY_ADDR_REL_SLEB patched");
      check(dec_s(off_rel_tbl) == 0, "R_WASM_TABLE_INDEX_REL_SLEB patched relative to __table_base=1");
      check(dec_s(off_tls_sleb) == 8, "R_WASM_MEMORY_ADDR_TLS_SLEB patched (offset 4 + addend 4 = 8)");
      check(dec_u(off_glob_leb) == my_glob_idx, "R_WASM_GLOBAL_INDEX_LEB patched");
      check(dec_u(off_type_leb) == 0u, "R_WASM_TYPE_INDEX_LEB patched");
      check(dec_u(off_tnum_leb) == 0u, "R_WASM_TABLE_NUMBER_LEB patched");
      check(dec_u(off_ev_leb) == 0u, "R_WASM_EVENT_INDEX_LEB patched");

      // Check Data relocs (2, 5, 23, 13, 26)
      const auto& db = r->data[0].bytes;
      check(read_le32(db, 0) == 1u, "R_WASM_TABLE_INDEX_I32 patched to 1");
      check(read_le32(db, 4) == d32_addr + 4, "R_WASM_MEMORY_ADDR_I32 patched");
      check(static_cast<std::int32_t>(read_le32(db, 8)) == 4, "R_WASM_MEMORY_ADDR_LOCREL_I32 patched to +4");
      check(read_le32(db, 12) == my_glob_idx, "R_WASM_GLOBAL_INDEX_I32 patched");
      check(read_le32(db, 16) == 0u, "R_WASM_FUNCTION_INDEX_I32 in Data patched");

      // Check Custom section relocs (8, 9, 26)
      const auto out_cl = ow::compute_code_layout(*r);
      check(r->custom_sections.size() == 1 && r->custom_sections[0].name == ".meta32", ".meta32 preserved");
      if (!r->custom_sections.empty()) {
        const auto& cb = r->custom_sections[0].payload;
        check(read_le32(cb, 0) == out_cl[0].body_offset + 2, "R_WASM_FUNCTION_OFFSET_I32 patched");
        check(read_le32(cb, 4) == 6u, "R_WASM_SECTION_OFFSET_I32 patched");
        check(read_le32(cb, 8) == 0u, "R_WASM_FUNCTION_INDEX_I32 in custom section patched");
      }

      // Check global init_expr global.get remapping (ext_g is imported global 0 in out!)
      const std::uint32_t imp_g = count_imported_kind(*r, ow::external_kind::global);
      const auto& my_g = r->globals[my_glob_idx - imp_g];
      std::size_t gp = 1;
      check(my_g.init_expr[0] == 0x23 && *ow::decode_uleb32(my_g.init_expr, gp) == 0u,
            "defined global init_expr global.get remapped to output global index 0");
    }
  }

  // --- Part B: All 9 wasm64 relocation types (14..19, 22, 24, 25) ---
  {
    ow::module m;
    m.types.push_back({{}, {}});
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_64(0), {}, {}});
    m.imports.push_back({"env", "__indirect_function_table", ow::external_kind::table, 0,
                         {ow::val_type::funcref(), ow::limits::make_64(0), std::nullopt}, {}, {}, {}});
    m.functions = {0, 0};
    m.code.push_back({{}, {0x0B}});  // func 0: target64

    bytes expr;
    auto push10 = [&](std::uint8_t op) -> std::uint32_t {
      expr.push_back(op);
      const auto off = static_cast<std::uint32_t>(expr.size());
      ow::append_sleb64_padded10(expr, 0);
      return off;
    };
    const auto off_sleb64 = push10(0x42);     // 15: memory_addr_sleb64 (-4)
    expr.push_back(0x28);                     // i32.load
    expr.push_back(0x02);
    const auto off_leb64 = static_cast<std::uint32_t>(expr.size());
    ow::append_uleb64_padded10(expr, 0);      // 14: memory_addr_leb64 (+8)
    expr.push_back(0x1A);
    const auto off_rel64 = push10(0x42);      // 17: memory_addr_rel_sleb64 (+4)
    expr.push_back(0x1A);
    const auto off_tsleb64 = push10(0x42);    // 18: table_index_sleb64
    expr.push_back(0x1A);
    const auto off_trel64 = push10(0x42);     // 24: table_index_rel_sleb64
    expr.push_back(0x1A);
    const auto off_tls64 = push10(0x42);      // 25: memory_addr_tls_sleb64 (+4)
    expr.push_back(0x1A);
    expr.push_back(0x0B);
    m.code.push_back({{}, std::move(expr)});

    // seg 0 (.data, 16 bytes): reloc 16 (memory_addr_i64) at 0, reloc 19 (table_index_i64) at 8
    // seg 1 (.tdata, 8 bytes): TLS target
    m.data.push_back({ow::data_mode::active_mem0, 0, i64_const_expr(0), bytes(16, 0)});
    m.data.push_back({ow::data_mode::active_mem0, 0, i64_const_expr(0), {1, 2, 3, 4, 5, 6, 7, 8}});
    m.custom_sections.push_back({".meta64", bytes(8, 0), ow::section_slot::after_data, 0});

    m.linking.emplace();
    m.linking->segments = {{".data.d64", 3, 0}, {".tdata.t64", 3, ow::segment_flags::tls}};
    const auto sl = ow::compute_section_layout(m);
    const std::uint32_t custom_sec_idx = sl.custom_indices[0];
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "target64", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global, "d64", 0, 0, 8, 8, 0},
        {ow::symbol_kind::data, binding_global | tls, "t64", 0, 1, 4, 4, 0},
    };
    const auto sl2 = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    const auto dl = ow::compute_data_layout(m);
    m.relocs.push_back({"CODE", *sl2.code,
                        {{ow::reloc_type::memory_addr_sleb64, cl[1].expr_offset + off_sleb64, 2, -4},
                         {ow::reloc_type::memory_addr_leb64, cl[1].expr_offset + off_leb64, 2, 8},
                         {ow::reloc_type::memory_addr_rel_sleb64, cl[1].expr_offset + off_rel64, 2, 4},
                         {ow::reloc_type::table_index_sleb64, cl[1].expr_offset + off_tsleb64, 0, 0},
                         {ow::reloc_type::table_index_rel_sleb64, cl[1].expr_offset + off_trel64, 0, 0},
                         {ow::reloc_type::memory_addr_tls_sleb64, cl[1].expr_offset + off_tls64, 3, 4}},
                        ow::section_slot::after_linking});
    m.relocs.push_back({"DATA", *sl2.data,
                        {{ow::reloc_type::memory_addr_i64, dl[0].bytes_offset + 0, 2, 16},
                         {ow::reloc_type::table_index_i64, dl[0].bytes_offset + 8, 0, 0}},
                        ow::section_slot::after_linking});
    m.relocs.push_back({".meta64", custom_sec_idx,
                        {{ow::reloc_type::function_offset_i64, 0, 0, 3}}, ow::section_slot::after_relocs});

    auto o = make_obj("rel64.o", true, std::move(m));
    lw::options opts;
    opts.exports = {"d64"};
    auto r = link_and_decode(std::array{o}, opts);
    check(r.has_value(), "all 9 wasm64 relocation types link cleanly");
    if (r) {
      const auto d64_addr = static_cast<std::uint64_t>(*exported_global_value(*r, "d64"));
      const auto& ce = r->code[1].expr;
      auto dec_u64 = [&](std::uint32_t off) { std::size_t p = off; return *ow::decode_uleb64(ce, p); };
      auto dec_s64 = [&](std::uint32_t off) { std::size_t p = off; return *ow::decode_sleb64(ce, p); };

      check(static_cast<std::uint64_t>(dec_s64(off_sleb64)) == d64_addr - 4, "R_WASM_MEMORY_ADDR_SLEB64 patched");
      check(dec_u64(off_leb64) == d64_addr + 8, "R_WASM_MEMORY_ADDR_LEB64 patched");
      check(static_cast<std::uint64_t>(dec_s64(off_rel64)) == d64_addr + 4, "R_WASM_MEMORY_ADDR_REL_SLEB64 patched");
      check(dec_s64(off_tsleb64) == 1, "R_WASM_TABLE_INDEX_SLEB64 patched to 1");
      check(dec_s64(off_trel64) == 0, "R_WASM_TABLE_INDEX_REL_SLEB64 patched relative to __table_base=1");
      check(dec_s64(off_tls64) == 8, "R_WASM_MEMORY_ADDR_TLS_SLEB64 patched to 8");

      const auto& db = r->data[0].bytes;
      check(read_le64(db, 0) == d64_addr + 16, "R_WASM_MEMORY_ADDR_I64 patched");
      check(read_le64(db, 8) == 1ULL, "R_WASM_TABLE_INDEX_I64 patched to 1");

      const auto out_cl = ow::compute_code_layout(*r);
      check(read_le64(r->custom_sections[0].payload, 0) == out_cl[0].body_offset + 3,
            "R_WASM_FUNCTION_OFFSET_I64 patched");
    }
  }

  // --- Part C: Padded-LEB128 Code/Data header relocation rebasing ---
  {
    auto make_sec = [](std::uint8_t sid, const bytes& payload) {
      bytes out = {sid};
      ow::append_uleb32(out, static_cast<std::uint32_t>(payload.size()));
      out.insert(out.end(), payload.begin(), payload.end());
      return out;
    };
    auto make_custom = [&](std::string_view cname, const bytes& payload) {
      bytes full;
      ow::append_uleb32(full, static_cast<std::uint32_t>(cname.size()));
      full.insert(full.end(), cname.begin(), cname.end());
      full.insert(full.end(), payload.begin(), payload.end());
      return make_sec(0, full);
    };

    // Build raw Wasm object with 5-byte PADDED body_len in Code and 5-byte PADDED blen in Data!
    bytes s_type = make_sec(1, {1, 0x60, 0, 1, 0x7F});  // sec 0: ()->i32
    bytes s_imp = make_sec(2, {1, 3, 'e', 'n', 'v', 15, '_', '_', 'l', 'i', 'n', 'e', 'a', 'r', '_', 'm', 'e', 'm', 'o',
                               'r', 'y', 2, 0, 0});      // sec 1
    bytes s_fn = make_sec(3, {1, 0});                    // sec 2

    // sec 3 (Code): count=1 (1B), padded5 body_len=8 (5B!), locals=0 (1B), expr = i32.const <5B>; end (7B)
    // Raw expr_offset = 1 + 5 + 1 = 7; reloc at 7 + 1 = 8. Canonical expr_offset = 1 + 1 + 1 = 3; rebased = 4!
    bytes code_payload = {1};
    ow::append_uleb32_padded5(code_payload, 8);
    code_payload.push_back(0);     // 0 locals
    code_payload.push_back(0x41);  // i32.const
    ow::append_sleb32_padded5(code_payload, 0);
    code_payload.push_back(0x0B);
    bytes s_code = make_sec(10, code_payload);

    // sec 4 (Data): count=1 (1B), mode=0 (1B), i32.const 0; end (3B), padded5 blen=4 (5B!), bytes={0,0,0,0} (4B)
    // Raw bytes_offset = 1 + 1 + 3 + 5 = 10; reloc at 10. Canonical bytes_offset = 1 + 1 + 3 + 1 = 6; rebased = 6!
    bytes data_payload = {1, 0, 0x41, 0, 0x0B};
    ow::append_uleb32_padded5(data_payload, 4);
    data_payload.insert(data_payload.end(), {0, 0, 0, 0});
    bytes s_data = make_sec(11, data_payload);

    // sec 5 (linking): segment ".data" + symbols [0: _start (func 0), 1: ptr_d (data seg 0 off 0 sz 4)]
    bytes seg_sub = {1, 5, '.', 'd', 'a', 't', 'a', 2, 0};
    bytes sym_sub = {2, 0, 0, 0, 6, '_', 's', 't', 'a', 'r', 't', 1, 0, 5, 'p', 't', 'r', '_', 'd', 0, 0, 4};
    bytes link_p = {2, 5};
    ow::append_uleb32(link_p, static_cast<std::uint32_t>(seg_sub.size()));
    link_p.insert(link_p.end(), seg_sub.begin(), seg_sub.end());
    link_p.push_back(8);
    ow::append_uleb32(link_p, static_cast<std::uint32_t>(sym_sub.size()));
    link_p.insert(link_p.end(), sym_sub.begin(), sym_sub.end());
    bytes s_link = make_custom("linking", link_p);

    // reloc.CODE (target=3, offset=8, sym=1, addend=0), reloc.DATA (target=4, offset=10, sym=1, addend=0)
    bytes s_rcode = make_custom("reloc.CODE", {3, 1, static_cast<std::uint8_t>(ow::reloc_type::memory_addr_sleb), 8, 1, 0});
    bytes s_rdata = make_custom("reloc.DATA", {4, 1, static_cast<std::uint8_t>(ow::reloc_type::memory_addr_i32), 10, 1, 0});

    bytes raw = {0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00};
    for (const auto* s : {&s_type, &s_imp, &s_fn, &s_code, &s_data, &s_link, &s_rcode, &s_rdata})
      raw.insert(raw.end(), s->begin(), s->end());

    auto parsed = ow::read_object(raw, "padded_leb.o");
    check(parsed.has_value(), "padded-LEB128 object read_object succeeds");
    if (parsed) {
      check(parsed->wasm->relocs[0].entries[0].offset == 4u, "padded-LEB reloc.CODE rebased from 8 to canonical 4");
      check(parsed->wasm->relocs[1].entries[0].offset == 6u, "padded-LEB reloc.DATA rebased from 10 to canonical 6");
      lw::options opts;
      opts.exports = {"ptr_d"};
      auto linked = link_and_decode(std::array{*parsed}, opts);
      check(linked.has_value(), "padded-LEB object links cleanly");
      if (linked) {
        const auto addr = static_cast<std::uint32_t>(*exported_global_value(*linked, "ptr_d"));
        std::size_t p = 1;
        check(static_cast<std::uint32_t>(*ow::decode_sleb32(linked->code[0].expr, p)) == addr,
              "padded-LEB reloc.CODE patched exact canonical instruction byte");
        check(read_le32(linked->data[0].bytes, 0) == addr,
              "padded-LEB reloc.DATA patched exact canonical data byte");
      }
    }
  }
}

// ============================================================================
// Group 9 & 10: Entry/Export modes, GC sections, and byte-for-byte determinism
// ============================================================================
void test_modes_gc_and_determinism() {
  using namespace ow::symbol_flags;
  auto reactor = make_simple_fn_obj("reactor.o", "_initialize", 0, binding_global | exported | no_strip);
  auto dead_caller = make_caller_fn_obj("dead.o", "dead_fn", "nonexistent_fn", 1);

  // Reactor mode (--no-entry) + GC drops dead_fn and its unresolved call to nonexistent_fn!
  lw::options opts;
  opts.no_entry = true;
  auto r_gc = link_and_decode(std::array{reactor, dead_caller}, opts);
  check(r_gc.has_value() && find_export(*r_gc, "_initialize") != nullptr && r_gc->code.size() == 1,
        "reactor --no-entry + gc_sections keeps exported _initialize and strips dead_fn");

  // With gc_sections=false, dead_fn stays live and missing nonexistent_fn fails!
  opts.gc_sections = false;
  check(!lw::link(std::array{reactor, dead_caller}, opts).has_value(),
        "gc_sections=false retains dead_fn and reports its undefined reference");

  // Missing default _start entry fails.
  check(!lw::link(std::array{reactor}).has_value(), "missing default _start entry rejected");

  // Determinism check: repeated link produces byte-for-byte identical output.
  opts.gc_sections = true;
  auto bin1 = lw::link(std::array{reactor, dead_caller}, opts);
  auto bin2 = lw::link(std::array{reactor, dead_caller}, opts);
  check(bin1.has_value() && bin2.has_value() && *bin1 == *bin2, "linker output is byte-for-byte deterministic");
}

// ============================================================================
// Group 11: Hardening regression suite (P0/P1/P2 findings)
// ============================================================================
void test_hardening_regressions() {
  using namespace ow::symbol_flags;

  // 1. [P0-1 / BUG-1 & BUG-6 & P1-3] Custom-section relocs targeting dead local, dead global,
  //    dead strong-undefined data, COMDAT-discarded data (ignoring offset+addend), dead local
  //    table/event (zero 0xFFFFFFFF leak), and unreferenced live-entity global alias (non-zero offset).
  {
    // Obj 1 wins COMDAT "G_DEAD" with a dead data segment.
    ow::module m1;
    m1.types.push_back({{}, {}});
    m1.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m1.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4, 5, 6, 7, 8}});
    m1.linking.emplace();
    m1.linking->segments = {{".data.cd", 2, 0}};
    m1.linking->symbols = {{ow::symbol_kind::data, binding_global, "comdat_dead_data", 0, 0, 4, 4, 0}};
    m1.linking->comdats = {{"G_DEAD", 0, {{ow::comdat_kind::data, 0}}}};
    auto o1 = make_obj("tomb1.o", false, std::move(m1));

    // Obj 2 has:
    // - live `_start` (func 0) with unreferenced global alias `start_alias` on the same body
    // - dead local data seg 0 (offset 4), dead global data seg 1 (offset 4), COMDAT-discarded data seg 2 (offset 4)
    // - dead strong-undefined data `missing_strong_data`
    // - dead local table 0, dead local tag 0
    // - surviving custom section ".my_meta" (30 bytes) with 7 relocations
    ow::module m2;
    m2.types.push_back({{}, {}});
    m2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m2.functions = {0};
    m2.code.push_back({{}, {0x0B}});
    m2.tables.push_back({ow::val_type::funcref(), ow::limits::make_32(1, 1), std::nullopt});
    m2.tags.push_back({0, 0});
    m2.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 1)});
    m2.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 2)});
    m2.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 3)});
    m2.custom_sections.push_back({".my_meta", bytes(30, 0xCC), ow::section_slot::after_data, 0});
    m2.linking.emplace();
    m2.linking->segments = {{".data.dead_loc", 2, 0}, {".data.dead_glob", 2, 0}, {".data.cd2", 2, 0}};
    const auto sl = ow::compute_section_layout(m2);
    const std::uint32_t cidx = sl.custom_indices[0];
    m2.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},                     // 0
        {ow::symbol_kind::function, binding_global, "start_alias", 0, 0, 0, 0, 0},                // 1 (unreferenced alias!)
        {ow::symbol_kind::data, binding_local, "dead_loc_data", 0, 0, 4, 4, 0},                   // 2
        {ow::symbol_kind::data, binding_global, "dead_glob_data", 0, 1, 4, 4, 0},                 // 3
        {ow::symbol_kind::data, binding_global, "comdat_dead_data", 0, 2, 4, 4, 0},               // 4
        {ow::symbol_kind::data, binding_global | undefined, "missing_strong_data", 0, 0, 0, 0, 0},// 5 (BUG-1!)
        {ow::symbol_kind::table, binding_local, "dead_loc_tab", 0, 0, 0, 0, 0},                   // 6 (BUG-6!)
        {ow::symbol_kind::event, binding_local, "dead_loc_tag", 0, 0, 0, 0, 0},                   // 7 (BUG-6!)
    };
    m2.linking->comdats = {{"G_DEAD", 0, {{ow::comdat_kind::data, 2}}}};
    m2.relocs.push_back({".my_meta", cidx,
                         {{ow::reloc_type::memory_addr_i32, 0, 2, 12},    // dead local data -> 0 (ignores off=4 & A=12)
                          {ow::reloc_type::memory_addr_i32, 4, 3, 12},    // dead global data -> 0
                          {ow::reloc_type::memory_addr_i32, 8, 4, 12},    // COMDAT-discarded data -> 0
                          {ow::reloc_type::memory_addr_i32, 12, 5, 12},   // dead strong-undef data -> 0 (no SIGSEGV!)
                          {ow::reloc_type::table_number_leb, 16, 6, 0},   // dead local table -> 0 (no 0xFFFFFFFF!)
                          {ow::reloc_type::event_index_leb, 21, 7, 0},    // dead local tag -> 0 (no 0xFFFFFFFF!)
                          {ow::reloc_type::function_offset_i32, 26, 1, 0}},  // live alias -> real body_offset!
                         ow::section_slot::after_relocs});
    auto o2 = make_obj("tomb2.o", false, std::move(m2));

    auto r = link_and_decode(std::array{o1, o2});
    check(r.has_value(), "custom-section relocs to dead/undef/COMDAT/alias symbols link without crash");
    if (r && !r->custom_sections.empty()) {
      const auto& cb = r->custom_sections[0].payload;
      check(read_le32(cb, 0) == 0u, "dead local data custom reloc tombstones to exact 0");
      check(read_le32(cb, 4) == 0u, "dead global data custom reloc tombstones to exact 0");
      check(read_le32(cb, 8) == 0u, "COMDAT-discarded data custom reloc tombstones to exact 0");
      check(read_le32(cb, 12) == 0u, "dead strong-undef data custom reloc tombstones to exact 0");
      std::size_t pt = 16, pe = 21;
      check(*ow::decode_uleb32(cb, pt) == 0u, "dead local table_number_leb tombstones to 0 (no 0xFFFFFFFF leak)");
      check(*ow::decode_uleb32(cb, pe) == 0u, "dead local event_index_leb tombstones to 0 (no 0xFFFFFFFF leak)");
      const auto out_cl = ow::compute_code_layout(*r);
      check(read_le32(cb, 26) == out_cl[0].body_offset && out_cl[0].body_offset > 0u,
            "unreferenced global alias on live function resolves to exact non-zero code body offset");
    }

    // Also verify invalid local symbol bounds are rejected up front even if dead.
    ow::module m_bad_loc;
    m_bad_loc.types.push_back({{}, {}});
    m_bad_loc.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m_bad_loc.functions = {0};
    m_bad_loc.code.push_back({{}, {0x0B}});
    m_bad_loc.linking.emplace();
    m_bad_loc.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_local, "oob_local_fn", 99, 0, 0, 0, 0},
    };
    check(!lw::link(std::array{make_obj("bad_loc.o", false, std::move(m_bad_loc))}).has_value(),
          "out-of-range dead local function symbol rejected upfront");
  }

  // 2. [P0-2] Oversized segment & COMMON alignment_log2 rejected cleanly (no shift UB).
  {
    auto make_bad_seg_align = [](bool is_64, std::uint32_t align_l2) {
      ow::module m;
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                           is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m.data.push_back({ow::data_mode::active_mem0, 0, is_64 ? i64_const_expr(0) : i32_const_expr(0), {1, 2, 3, 4}});
      m.linking.emplace();
      m.linking->segments = {{".data.bad", align_l2, ow::segment_flags::retain}};
      return make_obj("bad_align.o", is_64, std::move(m));
    };
    lw::options opts;
    opts.no_entry = true;
    check(!lw::link(std::array{make_bad_seg_align(false, 32)}, opts).has_value(),
          "segment alignment_log2=32 rejected on wasm32");
    check(!lw::link(std::array{make_bad_seg_align(true, 64)}, opts).has_value(),
          "segment alignment_log2=64 rejected on wasm64");

    auto make_bad_comm_align = [](bool is_64, std::uint8_t align_l2) {
      ow::module m;
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                           is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m.linking.emplace();
      m.linking->symbols = {{ow::symbol_kind::data, binding_common, "bad_comm", 0, 0, 0, 4, align_l2}};
      return make_obj("bad_comm.o", is_64, std::move(m));
    };
    opts.exports = {"bad_comm"};
    check(!lw::link(std::array{make_bad_comm_align(false, 32)}, opts).has_value(),
          "COMMON alignment_log2=32 rejected on wasm32");
    check(!lw::link(std::array{make_bad_comm_align(true, 64)}, opts).has_value(),
          "COMMON alignment_log2=64 rejected on wasm64");
  }

  // 3. [P0-3] Defined global/table init_expr (global.get / ref.func) redirected across COMDAT discard & weak override.
  {
    // Case A: Weak-to-strong override in same object's init_expr!
    // Obj 1 defines weak global `wg = 10`, weak func `wf() -> 10`, and strong global `use_wg = global.get(wg)`
    // + strong global `use_wf = ref.func(wf)`.
    // Obj 2 defines strong `wg = 99` and strong `wf() -> 99`.
    ow::module m1;
    m1.types.push_back({{}, {ow::val_type::i32()}});
    m1.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m1.functions = {0};
    m1.code.push_back({{}, {0x41, 10, 0x0B}});  // weak wf
    m1.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(10)});  // glob 0: weak wg
    m1.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});  // glob 1: global.get 0 (wg)
    m1.globals.push_back({{ow::val_type::funcref(), false}, {0xD2, 0x00, 0x0B}});  // glob 2: ref.func 0 (wf)
    m1.linking.emplace();
    m1.linking->symbols = {
        {ow::symbol_kind::function, binding_weak, "wf", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_weak, "wg", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "use_wg", 1, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "use_wf", 2, 0, 0, 0, 0},
    };
    auto o1 = make_obj("init_weak.o", false, std::move(m1));

    ow::module m2;
    m2.types.push_back({{}, {ow::val_type::i32()}});
    m2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    m2.functions = {0};
    m2.code.push_back({{}, {0x41, 0x63, 0x01, 0x0B}});  // strong wf (99 in sleb32 = 0xE3, 0x00; use append_sleb32)
    m2.code[0].expr = i32_const_expr(99);
    m2.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(99)});
    m2.linking.emplace();
    m2.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "wf", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "wg", 0, 0, 0, 0, 0},
    };
    auto o2 = make_obj("init_strong.o", false, std::move(m2));

    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"use_wg", "use_wf", "wg", "wf"};
    auto r = link_and_decode(std::array{o1, o2}, opts);
    check(r.has_value(), "init_expr global.get/ref.func redirected across weak-to-strong override");
    if (r) {
      // Weak wg and weak wf from o1 must be dead (only 1 function emitted, and 3 globals: strong wg + use_wg + use_wf).
      check(r->code.size() == 1, "overridden weak function not kept alive by init_expr ref.func");
      check(r->globals.size() == 3, "overridden weak global not kept alive by init_expr global.get");
      const auto wg_idx = find_export(*r, "wg")->index;
      const auto use_wg_idx = find_export(*r, "use_wg")->index;
      const auto wf_idx = find_export(*r, "wf")->index;
      const auto use_wf_idx = find_export(*r, "use_wf")->index;
      check(wg_idx < use_wg_idx, "strong wg emitted before dependent use_wg (topological sort)");
      std::size_t p1 = 1, p2 = 1;
      check(r->globals[use_wg_idx].init_expr[0] == 0x23 && *ow::decode_uleb32(r->globals[use_wg_idx].init_expr, p1) == wg_idx,
            "use_wg global.get points to winning strong wg");
      check(r->globals[use_wf_idx].init_expr[0] == 0xD2 && *ow::decode_uleb32(r->globals[use_wf_idx].init_expr, p2) == wf_idx,
            "use_wf ref.func points to winning strong wf");
    }

    // Case B: COMDAT discard redirect in init_expr!
    // o_c1 wins COMDAT "CG" with strong `cg = 77`, `cf() -> 77`.
    // o_c2 has COMDAT "CG" (discarded!) with `cg = 88`, `cf() -> 88`, and non-COMDAT `ref_cg = global.get(cg)`,
    // `ref_cf = ref.func(cf)`.
    auto make_cd_init = [](std::string name, std::int32_t val, bool add_users) {
      ow::module m;
      m.types.push_back({{}, {ow::val_type::i32()}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.functions = {0};
      m.code.push_back({{}, i32_const_expr(val)});
      m.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(val)});
      m.linking.emplace();
      m.linking->symbols = {
          {ow::symbol_kind::function, binding_global, "cf", 0, 0, 0, 0, 0},
          {ow::symbol_kind::global, binding_global, "cg", 0, 0, 0, 0, 0},
      };
      m.linking->comdats = {{"CG", 0, {{ow::comdat_kind::function, 0}, {ow::comdat_kind::global, 0}}}};
      if (add_users) {
        m.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});
        m.globals.push_back({{ow::val_type::funcref(), false}, {0xD2, 0x00, 0x0B}});
        m.linking->symbols.push_back({ow::symbol_kind::global, binding_global, "ref_cg", 1, 0, 0, 0, 0});
        m.linking->symbols.push_back({ow::symbol_kind::global, binding_global, "ref_cf", 2, 0, 0, 0, 0});
      }
      return make_obj(std::move(name), false, std::move(m));
    };
    auto oc1 = make_cd_init("cd_win.o", 77, false);
    auto oc2 = make_cd_init("cd_lose.o", 88, true);
    opts.exports = {"ref_cg", "ref_cf", "cg", "cf"};
    auto rc = link_and_decode(std::array{oc1, oc2}, opts);
    check(rc.has_value(), "init_expr global.get/ref.func redirected across COMDAT discard");
    if (rc) {
      check(exported_global_value(*rc, "cg") == 77, "winning COMDAT global value preserved");
      const auto cg_idx = find_export(*rc, "cg")->index;
      const auto ref_cg_idx = find_export(*rc, "ref_cg")->index;
      std::size_t p = 1;
      check(*ow::decode_uleb32(rc->globals[ref_cg_idx].init_expr, p) == cg_idx,
            "ref_cg init_expr redirected to winning COMDAT cg");
    }
  }

  // 4. [BUG-4] Reverse-order [B, A] cross-object global init_expr topological sort, cycle error, mutable global error.
  {
    ow::module ma;
    ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    ma.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(30)});
    ma.linking.emplace();
    ma.linking->symbols = {{ow::symbol_kind::global, binding_global, "ga", 0, 0, 0, 0, 0}};
    auto oa = make_obj("ga.o", false, std::move(ma));

    ow::module mb;
    mb.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mb.imports.push_back({"env", "ga", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
    mb.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});  // gb = global.get(ga)
    mb.linking.emplace();
    mb.linking->symbols = {
        {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "gb", 1, 0, 0, 0, 0},
    };
    auto ob = make_obj("gb.o", false, std::move(mb));

    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"gb", "ga"};
    // Reverse order [ob, oa]: gb is in object 0, ga is in object 1!
    auto r = link_and_decode(std::array{ob, oa}, opts);
    check(r.has_value(), "reverse-order [B, A] cross-object global init_expr links cleanly");
    if (r) {
      const auto ga_idx = find_export(*r, "ga")->index;
      const auto gb_idx = find_export(*r, "gb")->index;
      check(ga_idx == 0u && gb_idx == 1u, "topological sort emits dependency ga (0) before dependent gb (1)");
      std::size_t p = 1;
      check(*ow::decode_uleb32(r->globals[gb_idx].init_expr, p) == ga_idx,
            "gb init_expr references preceding ga index 0");
    }

    // Cyclic global initializer: g1 = global.get(g2), g2 = global.get(g1) -> clean error.
    ow::module mc1;
    mc1.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mc1.imports.push_back({"env", "g2", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
    mc1.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});
    mc1.linking.emplace();
    mc1.linking->symbols = {
        {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "g1", 1, 0, 0, 0, 0},
    };
    ow::module mc2;
    mc2.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mc2.imports.push_back({"env", "g1", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
    mc2.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});
    mc2.linking.emplace();
    mc2.linking->symbols = {
        {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "g2", 1, 0, 0, 0, 0},
    };
    opts.exports = {"g1"};
    auto r_cyc = lw::link(std::array{make_obj("c1.o", false, std::move(mc1)), make_obj("c2.o", false, std::move(mc2))},
                          opts);
    check(!r_cyc.has_value() && r_cyc.error().find("cyclic") != std::string::npos,
          "cyclic global initializer dependency rejected cleanly");

    // Mutable global in init_expr -> clean error.
    ow::module mm;
    mm.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mm.globals.push_back({{ow::val_type::i32(), true}, i32_const_expr(5)});
    mm.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});
    mm.linking.emplace();
    mm.linking->symbols = {
        {ow::symbol_kind::global, binding_global, "gmut", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "gbad", 1, 0, 0, 0, 0},
    };
    opts.exports = {"gbad"};
    auto r_mut = lw::link(std::array{make_obj("gmut.o", false, std::move(mm))}, opts);
    check(!r_mut.has_value() && r_mut.error().find("mutable") != std::string::npos,
          "mutable global in init_expr rejected cleanly");
  }

  // 5. [BUG-3] Passive data segments (2 active + 1 passive in 1 obj, AND 2 objs each with passive segment)
  //    remap memory.init / data.drop indices accurately and keep passive segments live under GC.
  {
    auto make_passive_obj = [](std::string name, std::string fn_name, bool two_active, std::uint8_t payload_byte) {
      ow::module m;
      m.types.push_back({{}, {ow::val_type::i32()}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      const std::uint32_t pas_idx = two_active ? 2u : 1u;
      m.functions = {0};
      // memory.init pas_idx 0 (dst=16, src=0, len=4); data.drop pas_idx; return i32.load(16)
      bytes body = {0x41, 16, 0x41, 0, 0x41, 4, 0xFC, 8};
      ow::append_uleb32(body, pas_idx);
      body.push_back(0);  // mem 0
      body.push_back(0xFC);
      body.push_back(9);
      ow::append_uleb32(body, pas_idx);
      body.insert(body.end(), {0x41, 16, 0x28, 0x02, 0x00, 0x0B});
      m.code.push_back({{}, std::move(body)});
      m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
      if (two_active) m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {5, 6, 7, 8}});
      m.data.push_back({ow::data_mode::passive, 0, {}, {payload_byte, 0, 0, 0}});
      m.data_count = static_cast<std::uint32_t>(m.data.size());
      m.linking.emplace();
      if (two_active) {
        m.linking->segments = {
            {".rodata.r", 2, ow::segment_flags::retain},
            {".data.d", 2, ow::segment_flags::retain},
            {".data.pas", 2, 0},  // NOT marked RETAIN: GC must discover liveness via memory.init!
        };
      } else {
        m.linking->segments = {{".data.a", 2, ow::segment_flags::retain}, {".data.pas", 2, 0}};
      }
      m.linking->symbols = {{ow::symbol_kind::function, binding_global | exported, std::move(fn_name), 0, 0, 0, 0, 0}};
      m.target_features = std::vector<ow::target_feature>{{ow::feature_prefix::used, "bulk-memory"}};
      return make_obj(std::move(name), false, std::move(m));
    };

    lw::options opts;
    opts.no_entry = true;
    // Case A: 2 active + 1 passive in 1 obj -> active coalesces to seg 0, passive moves from 2 -> 1!
    auto p_single = make_passive_obj("pas_single.o", "run_single", true, 42);
    auto r1 = link_and_decode(std::array{p_single}, opts);
    check(r1.has_value() && r1->data.size() == 2 && r1->data_count == 2u &&
              r1->data[1].mode == ow::data_mode::passive && r1->data[1].bytes[0] == 42,
          "2 active + 1 passive coalesces active to 0 and keeps passive at 1");
    if (r1) {
      const auto& expr = r1->code[0].expr;
      // memory.init is at offset 6: 0xFC, 8, <data_idx=1>, <mem=0>, data.drop: 0xFC, 9, <data_idx=1>
      check(expr[6] == 0xFC && expr[7] == 8 && expr[8] == 1 && expr[9] == 0 && expr[10] == 0xFC && expr[11] == 9 &&
                expr[12] == 1,
            "memory.init and data.drop remapped from segment 2 to segment 1");
    }

    // Case B: 2 objects each having 1 active + 1 passive -> passive A = 1, passive B = 2!
    auto p_a = make_passive_obj("pas_a.o", "run_a", false, 11);
    auto p_b = make_passive_obj("pas_b.o", "run_b", false, 22);
    auto r2 = link_and_decode(std::array{p_a, p_b}, opts);
    check(r2.has_value() && r2->data.size() == 3 && r2->data_count == 3u &&
              r2->data[1].mode == ow::data_mode::passive && r2->data[1].bytes[0] == 11 &&
              r2->data[2].mode == ow::data_mode::passive && r2->data[2].bytes[0] == 22,
          "2 objects with passive segments emit distinct passive indices 1 and 2");
    if (r2) {
      check(r2->code[0].expr[8] == 1 && r2->code[0].expr[12] == 1, "obj A memory.init/data.drop targets seg 1");
      check(r2->code[1].expr[8] == 2 && r2->code[1].expr[12] == 2, "obj B memory.init/data.drop remapped to seg 2");
    }
  }

  // 6. [P1-4 / BUG-5] Discarded COMDAT strong symbol omitted by winning COMDAT -> undefined symbol error.
  {
    ow::module ma;
    ma.types.push_back({{}, {}});
    ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    ma.functions = {0, 0};
    ma.code.push_back({{}, {0x0B}});
    ma.code.push_back({{}, {0x0B}});
    ma.linking.emplace();
    ma.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "foo", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
    };
    ma.linking->comdats = {{"G_MISMATCH", 0, {{ow::comdat_kind::function, 0}}}};

    ow::module mb;
    mb.types.push_back({{}, {}});
    mb.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mb.functions = {0, 0, 0};
    mb.code.push_back({{}, {0x0B}});  // 0: foo (in COMDAT)
    mb.code.push_back({{}, {0x0B}});  // 1: bar_only_in_b (strong, in COMDAT!)
    bytes caller = {0x10};
    ow::append_uleb32_padded5(caller, 1);
    caller.push_back(0x0B);
    mb.code.push_back({{}, std::move(caller)});  // 2: caller (non-COMDAT, exported)
    mb.linking.emplace();
    mb.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "foo", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "bar_only_in_b", 1, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global | exported, "caller", 2, 0, 0, 0, 0},
    };
    mb.linking->comdats = {{"G_MISMATCH", 0, {{ow::comdat_kind::function, 0}, {ow::comdat_kind::function, 1}}}};
    const auto sl = ow::compute_section_layout(mb);
    const auto cl = ow::compute_code_layout(mb);
    mb.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::function_index_leb, cl[2].expr_offset + 1, 1, 0}},
                         ow::section_slot::after_linking});

    auto res = lw::link(std::array{make_obj("cm_a.o", false, std::move(ma)), make_obj("cm_b.o", false, std::move(mb))});
    check(!res.has_value() && res.error().find("bar_only_in_b") != std::string::npos,
          "discarded COMDAT strong symbol omitted by winning COMDAT reports undefined symbol");
  }

  // 7. [P1-2 / BUG-2] Huge --stack-size and --global-base near UINT64_MAX & wasm64 2^48 heap_end wrap.
  {
    auto o32 = make_simple_fn_obj("ov32.o", "_start", 0, binding_global, false);
    auto o64 = make_simple_fn_obj("ov64.o", "_start", 0, binding_global, true);
    // Add 4 bytes of retained data to o64_data so global_base = 2^64 - 65536 pushes into page 2^48!
    ow::module m64d = *o64.wasm;
    m64d.data.push_back({ow::data_mode::active_mem0, 0, i64_const_expr(0), {1, 2, 3, 4}});
    m64d.linking->segments = {{".data.d", 2, ow::segment_flags::retain}};
    auto o64_data = make_obj("ov64d.o", true, std::move(m64d));

    {
      lw::options opts;
      opts.stack_size = 18446744073709551500ULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects stack_size near UINT64_MAX");
      check(!lw::link(std::array{o64}, opts).has_value(), "wasm64 rejects stack_size near UINT64_MAX");
    }
    {
      lw::options opts;
      opts.stack_first = false;
      opts.stack_size = 0;
      opts.global_base = 18446744073709551500ULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects global_base near UINT64_MAX");
      check(!lw::link(std::array{o64}, opts).has_value(), "wasm64 rejects global_base near UINT64_MAX");
    }
    {
      lw::options opts;
      opts.stack_first = false;
      opts.stack_size = 0;
      opts.global_base = 18446744073709486080ULL;  // 2^64 - 65536
      check(!lw::link(std::array{o64_data}, opts).has_value(),
            "wasm64 rejects global_base=2^64-65536 + data (2^48 pages heap_end wrap)");
    }
  }

  // 8. [P1-1] Unsupported input module features rejected; table-0 Element placeholders still accepted.
  {
    // m.start_func rejected
    auto os = make_simple_fn_obj("start_sec.o", "_start", 0);
    os.wasm->start_func = 0;
    check(!lw::link(std::array{os}).has_value(), "input object with Start section rejected");

    // Multiple memories rejected
    auto om = make_simple_fn_obj("multi_mem.o", "_start", 0);
    om.wasm->memories.push_back(ow::limits::make_32(1));
    check(!lw::link(std::array{om}).has_value(), "input object with multiple memories rejected");

    // active_mem with memory_index != 0 rejected
    auto oa = make_simple_fn_obj("mem1_seg.o", "_start", 0);
    oa.wasm->data.push_back({ow::data_mode::active_mem, 1, i32_const_expr(0), {1, 2}});
    oa.wasm->linking->segments = {{".data.m1", 0, 0}};
    check(!lw::link(std::array{oa}).has_value(), "active data segment targeting memory_index != 0 rejected");

    // Declarative element (flags=3) and non-table-0 active element (flags=2, table_index=1) rejected
    auto oe_decl = make_simple_fn_obj("elem_decl.o", "_start", 0);
    oe_decl.wasm->elements.push_back({3, 0, {}, 0, ow::val_type::funcref(), {0}, {}});
    check(!lw::link(std::array{oe_decl}).has_value(), "declarative Element segment rejected");

    auto oe_tab1 = make_simple_fn_obj("elem_tab1.o", "_start", 0);
    oe_tab1.wasm->elements.push_back({2, 1, i32_const_expr(0), 0, ow::val_type::funcref(), {0}, {}});
    check(!lw::link(std::array{oe_tab1}).has_value(), "active Element segment targeting table 1 rejected");

    // Active table-0 placeholders (flags=0 and flags=2, table_index=0) accepted (wasi-libc compatibility!)
    auto oe_ok0 = make_simple_fn_obj("elem_ok0.o", "_start", 0);
    oe_ok0.wasm->elements.push_back({0, 0, i32_const_expr(1), 0, ow::val_type::funcref(), {0}, {}});
    check(lw::link(std::array{oe_ok0}).has_value(), "active table-0 Element placeholder (flags=0) accepted");

    auto oe_ok2 = make_simple_fn_obj("elem_ok2.o", "_start", 0);
    oe_ok2.wasm->elements.push_back({2, 0, i32_const_expr(1), 0, ow::val_type::funcref(), {0}, {}});
    check(lw::link(std::array{oe_ok2}).has_value(), "active table-0 Element placeholder (flags=2, table 0) accepted");
  }

  // 9. [BUG-7a/b/c] WASM_INIT_FUNCS bad signature without __wasm_call_ctors, comdat_kind::section -> Type 0,
  //    WASM_SYM_EXPORTED on undefined weak symbol.
  {
    // BUG-7a: (i32) -> () init_func rejected even when __wasm_call_ctors is NOT live & with --no-gc.
    ow::module mi;
    mi.types.push_back({{ow::val_type::i32()}, {}});
    mi.types.push_back({{}, {}});
    mi.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mi.functions = {0, 1};
    mi.code.push_back({{}, {0x0B}});
    mi.code.push_back({{}, {0x0B}});
    mi.linking.emplace();
    mi.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "bad_ctor", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
    };
    mi.linking->init_funcs = {{65535, 0}};
    auto oi = make_obj("bad_init.o", false, std::move(mi));
    check(!lw::link(std::array{oi}).has_value(), "WASM_INIT_FUNCS (i32)->() rejected when __wasm_call_ctors not live");
    lw::options nogc;
    nogc.gc_sections = false;
    check(!lw::link(std::array{oi}, nogc).has_value(), "WASM_INIT_FUNCS (i32)->() rejected under --no-gc");

    // BUG-7b: comdat_kind::section pointing to Type section 0 rejected on FIRST object (read_module & link).
    ow::module mc;
    mc.types.push_back({{}, {}});
    mc.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mc.functions = {0};
    mc.code.push_back({{}, {0x0B}});
    mc.linking.emplace();
    mc.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
    mc.linking->comdats = {{"bad_sec_cd", 0, {{ow::comdat_kind::section, 0}}}};
    auto oc = make_obj("bad_cd_sec.o", false, mc);
    check(!lw::link(std::array{oc}).has_value(),
          "comdat_kind::section targeting Type section 0 rejected on first object in link()");
    auto enc = ow::write_module(mc);
    if (enc) {
      check(!ow::read_module(*enc, "bad_cd_sec.o").has_value(),
            "comdat_kind::section targeting Type section 0 rejected in read_module()");
    }

    // BUG-7c: WASM_SYM_EXPORTED on undefined weak function ignored cleanly (no spurious export failure).
    ow::module mw;
    mw.types.push_back({{}, {}});
    mw.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mw.imports.push_back({"env", "wfn", ow::external_kind::func, 0, {}, {}, {}, {}});
    mw.functions = {0};
    bytes b = {0x41};
    ow::append_sleb32_padded5(b, 0);
    b.insert(b.end(), {0x1A, 0x0B});
    mw.code.push_back({{}, std::move(b)});
    mw.linking.emplace();
    mw.linking->symbols = {
        {ow::symbol_kind::function, binding_weak | undefined | exported, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 1, 0, 0, 0, 0},
    };
    const auto sl = ow::compute_section_layout(mw);
    const auto cl = ow::compute_code_layout(mw);
    mw.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::table_index_sleb, cl[0].expr_offset + 1, 0, 0}},
                         ow::section_slot::after_linking});
    auto r_wexp = link_and_decode(std::array{make_obj("wexp.o", false, std::move(mw))});
    check(r_wexp.has_value() && find_export(*r_wexp, "wfn") == nullptr,
          "WASM_SYM_EXPORTED on undefined weak symbol ignored cleanly");
  }

  // 10. [Rev2 P2-3 & P2-4] TLS reloc targeting non-TLS data rejected; __start_/__stop_ on .bss and .tbss.
  {
    ow::module mt;
    mt.types.push_back({{}, {ow::val_type::i32()}});
    mt.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mt.functions = {0};
    bytes b = {0x41};
    ow::append_sleb32_padded5(b, 0);
    b.push_back(0x0B);
    mt.code.push_back({{}, std::move(b)});
    mt.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
    mt.linking.emplace();
    mt.linking->segments = {{".data.plain", 2, 0}};
    mt.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global, "plain_d", 0, 0, 0, 4, 0},
    };
    const auto sl = ow::compute_section_layout(mt);
    const auto cl = ow::compute_code_layout(mt);
    mt.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::memory_addr_tls_sleb, cl[0].expr_offset + 1, 1, 0}},
                         ow::section_slot::after_linking});
    check(!lw::link(std::array{make_obj("bad_tls.o", false, std::move(mt))}).has_value(),
          "R_WASM_MEMORY_ADDR_TLS_SLEB targeting non-TLS data rejected");

    // __start_.bss.mysec / __stop_.bss.mysec and __start_.tbss.mysec / __stop_.tbss.mysec
    ow::module mbss;
    mbss.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mbss.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 0)});
    mbss.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(16, 0)});
    mbss.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(8, 0)});
    mbss.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), bytes(12, 0)});
    mbss.linking.emplace();
    mbss.linking->segments = {
        {".bss.mysec", 2, 0},
        {".bss.other", 2, ow::segment_flags::retain},
        {".bss.mysec", 2, 0},
        {".tbss.mytls", 2, ow::segment_flags::tls},
    };
    lw::options opts;
    opts.no_entry = true;
    opts.exports = {"__start_.bss.mysec", "__stop_.bss.mysec", "__start_.tbss.mytls", "__stop_.tbss.mytls",
                    "__tls_size"};
    auto rb = link_and_decode(std::array{make_obj("bss_bounds.o", false, std::move(mbss))}, opts);
    check(rb.has_value(), "__start_/__stop_ on .bss and .tbss links cleanly");
    if (rb) {
      const auto bs = *exported_global_value(*rb, "__start_.bss.mysec");
      const auto be = *exported_global_value(*rb, "__stop_.bss.mysec");
      const auto ts = *exported_global_value(*rb, "__start_.tbss.mytls");
      const auto te = *exported_global_value(*rb, "__stop_.tbss.mytls");
      const auto tsz = *exported_global_value(*rb, "__tls_size");
      check(be - bs == 16, "__start_.bss.mysec/__stop_.bss.mysec groups two 8-byte .bss.mysec segments contiguously");
      check(te - ts == 12 && tsz == 12, "__start_.tbss.mytls/__stop_.tbss.mytls brackets 12-byte .tbss inside TLS");
      check(rb->data.empty(), "grouped .bss/.tbss segments remain zero-omitted from Data section");
    }
  }

  // 11. [Iter3 BUG-I2-1] Table init_expr global.get can only reference an imported global (Section 4 precedes Section 6).
  {
    ow::module ma;
    ma.types.push_back({{}, {ow::val_type::i32()}});
    ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    ma.functions = {0};
    ma.code.push_back({{}, i32_const_expr(42)});
    ma.globals.push_back({{ow::val_type::funcref(), false}, {0xD2, 0x00, 0x0B}});  // ref.func 0
    ma.linking.emplace();
    ma.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "f_target", 0, 0, 0, 0, 0},
        {ow::symbol_kind::global, binding_global, "g_ref", 0, 0, 0, 0, 0},
    };

    ow::module mb;
    mb.types.push_back({{}, {}});
    mb.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mb.imports.push_back({"env", "g_ref", ow::external_kind::global, 0, {}, {}, {ow::val_type::funcref(), false}, {}});
    mb.functions = {0};
    mb.code.push_back({{}, {0x0B}});
    mb.tables.push_back({ow::val_type::funcref(), ow::limits::make_32(2), bytes{0x23, 0x00, 0x0B}});
    mb.linking.emplace();
    mb.linking->symbols = {
        {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::table, binding_global | no_strip, "my_tab", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},
    };

    auto oa = make_obj("tab_init_a.o", false, std::move(ma));
    auto ob = make_obj("tab_init_b.o", false, std::move(mb));

    auto r_def = lw::link(std::array{oa, ob});
    check(!r_def.has_value() &&
              r_def.error().find("table init_expr global.get can only reference an imported global") != std::string::npos,
          "table init_expr global.get targeting cross-object defined global rejected cleanly");

    lw::options host_opts;
    host_opts.allow_undefined = true;
    auto r_imp = link_and_decode(std::array{ob}, host_opts);
    check(r_imp.has_value(), "table init_expr global.get targeting host-imported immutable global succeeds");
    if (r_imp) {
      check(count_imported_kind(*r_imp, ow::external_kind::global) == 1,
            "host-imported global emitted in Import section");
      check(r_imp->tables.size() == 1 && r_imp->tables[0].init_expr == bytes{0x23, 0x00, 0x0B},
            "table init_expr keeps global.get 0 referencing imported global");
    }
  }

  // 12. [Iter3 BUG-I2-2 & POLISH-I2-1] Active-only object with DataCount + memory.init/data.drop rejected with single prefix.
  {
    auto make_active_dc_obj = [&](std::string name, bytes body) {
      ow::module m;
      m.types.push_back({{}, {}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.functions = {0};
      m.code.push_back({{}, std::move(body)});
      m.data_count = 2;
      m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
      m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(4), {5, 6, 7, 8}});
      m.linking.emplace();
      m.linking->segments = {
          {".rodata.r", 2, ow::segment_flags::retain},
          {".data.d", 2, ow::segment_flags::retain},
      };
      m.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
      return make_obj(std::move(name), false, std::move(m));
    };

    auto o_mi = make_active_dc_obj("active_dc.o", {0x41, 0x00, 0x41, 0x00, 0x41, 0x00, 0xFC, 0x08, 0x01, 0x00, 0x0B});
    auto r_mi = lw::link(std::array{o_mi});
    check(!r_mi.has_value(), "active-only object with DataCount + memory.init 1 0 rejected cleanly");
    if (!r_mi) {
      check(r_mi.error().starts_with("active_dc.o: ") &&
                r_mi.error().find("active_dc.o: active_dc.o:") == std::string::npos,
            "passive-data diagnostic has single filename prefix (no double obj_err)");
    }

    auto o_dd = make_active_dc_obj("active_dd.o", {0xFC, 0x09, 0x01, 0x0B});
    auto r_dd = lw::link(std::array{o_dd});
    check(!r_dd.has_value(), "active-only object with DataCount + data.drop 1 rejected cleanly");
    if (!r_dd) {
      check(r_dd.error().starts_with("active_dd.o: ") &&
                r_dd.error().find("active_dd.o: active_dd.o:") == std::string::npos,
            "data.drop diagnostic has single filename prefix");
    }
  }

  // 13. [Iter3 BUG-I2-3] wasm32 0xFFFFFFFF / 0x100000000 / 65536-page wrap prevention.
  {
    auto o32 = make_simple_fn_obj("wrap32.o", "f", 1, binding_global, false);
    {
      lw::options opts;
      opts.no_entry = true;
      opts.stack_size = 0xFFFFFFFFULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects --stack-size=0xFFFFFFFF");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.stack_size = 0x100000000ULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects --stack-size=0x100000000");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.stack_first = false;
      opts.stack_size = 0;
      opts.global_base = 0xFFFFFFFFULL;
      opts.exports = {"__heap_base"};
      check(!lw::link(std::array{o32}, opts).has_value(),
            "wasm32 rejects --no-stack-first --stack-size=0 --global-base=0xFFFFFFFF");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.stack_size = 0xFFFF0010ULL;  // requires 65536 pages -> heap_end would wrap i32 to 0
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects 65536-page stack layout");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.initial_memory = 0x100000000ULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects initial_memory=65536 pages");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.max_memory = 0x100000000ULL;
      check(!lw::link(std::array{o32}, opts).has_value(), "wasm32 rejects max_memory=65536 pages");
    }
    {
      lw::options opts;
      opts.no_entry = true;
      opts.stack_first = false;
      opts.stack_size = 0;
      opts.global_base = 0x10000ULL;
      opts.initial_memory = 0xFFFF0000ULL;
      opts.max_memory = 0xFFFF0000ULL;
      opts.exports = {"__heap_end"};
      auto r_ok = link_and_decode(std::array{o32}, opts);
      check(r_ok.has_value(), "wasm32 accepts 65535-page boundary without wraparound");
      if (r_ok) {
        check(r_ok->memories.size() == 1 && r_ok->memories[0].min == 65535 && r_ok->memories[0].max == 65535,
              "wasm32 65535-page boundary encodes min=max=65535");
        check(exported_global_value(*r_ok, "__heap_end") == static_cast<std::int32_t>(0xFFFF0000U),
              "wasm32 __heap_end at 65535 pages equals 0xFFFF0000 (non-zero)");
      }
    }
  }

  // 14. [Iter3 Rev2-P2-1] Unassigned SIMD 0xFD 276 and GC 0xFB 31 rejected cleanly by passive-data scanner.
  {
    auto make_op_obj = [&](std::string name, bytes body) {
      ow::module m;
      m.types.push_back({{}, {}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.functions = {0};
      m.code.push_back({{}, std::move(body)});
      m.data_count = 0;
      m.linking.emplace();
      m.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
      return make_obj(std::move(name), false, std::move(m));
    };

    auto o_fd = make_op_obj("bad_fd276.o", {0xFD, 0x94, 0x02, 0x0B});  // 0xFD 276 (ULEB128: 0x94 0x02)
    check(!lw::link(std::array{o_fd}).has_value(), "unassigned SIMD 0xFD 276 rejected cleanly");

    auto o_fb = make_op_obj("bad_fb31.o", {0xFB, 0x1F, 0x0B});  // 0xFB 31
    check(!lw::link(std::array{o_fb}).has_value(), "unassigned GC 0xFB 31 rejected cleanly");
  }

  // 15. [Iter4 BUG-I3-1] Wide-arithmetic 0xFC 19..22 in DataCount objects (active-only & passive) + 0xFC 18/23 reject.
  {
    // Active-only DataCount object containing all 4 wide-arithmetic opcodes (0xFC 19..22).
    ow::module ma;
    ma.types.push_back({{}, {}});
    ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    ma.functions = {0};
    const bytes wide_body = {
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 19, 0x1A, 0x1A,  // i64.add128; drop; drop
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 20, 0x1A, 0x1A,  // i64.sub128; drop; drop
        0x42, 5, 0x42, 6, 0xFC, 21, 0x1A, 0x1A,                    // i64.mul_wide_s; drop; drop
        0x42, 7, 0x42, 8, 0xFC, 22, 0x1A, 0x1A,                    // i64.mul_wide_u; drop; drop
        0x0B,
    };
    ma.code.push_back({{}, wide_body});
    ma.data_count = 1;
    ma.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
    ma.linking.emplace();
    ma.linking->segments = {{".data.wa", 2, ow::segment_flags::retain}};
    ma.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
    auto r_wa = link_and_decode(std::array{make_obj("wide_active.o", false, std::move(ma))});
    check(r_wa.has_value(), "active-only DataCount object with wide-arithmetic 0xFC 19..22 links cleanly");
    if (r_wa) {
      check(r_wa->code.size() == 1 && r_wa->code[0].expr == wide_body,
            "active-only wide-arithmetic 0xFC 19..22 function body preserved verbatim");
    }

    // Passive-data DataCount object (2 active coalesced to 1 + 1 passive shifted 2 -> 1) mixed with 0xFC 19..22.
    ow::module mp;
    mp.types.push_back({{}, {}});
    mp.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    mp.functions = {0};
    const bytes wide_pas_body = {
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 19, 0x1A, 0x1A,
        0x41, 0, 0x41, 0, 0x41, 4, 0xFC, 8, 2, 0,  // memory.init 2 0 -> must remap to 1 0
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 20, 0x1A, 0x1A,
        0x42, 5, 0x42, 6, 0xFC, 21, 0x1A, 0x1A,
        0xFC, 9, 2,  // data.drop 2 -> must remap to 1
        0x42, 7, 0x42, 8, 0xFC, 22, 0x1A, 0x1A,
        0x0B,
    };
    const bytes expected_pas_body = {
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 19, 0x1A, 0x1A,
        0x41, 0, 0x41, 0, 0x41, 4, 0xFC, 8, 1, 0,  // remapped 2 -> 1
        0x42, 1, 0x42, 2, 0x42, 3, 0x42, 4, 0xFC, 20, 0x1A, 0x1A,
        0x42, 5, 0x42, 6, 0xFC, 21, 0x1A, 0x1A,
        0xFC, 9, 1,  // remapped 2 -> 1
        0x42, 7, 0x42, 8, 0xFC, 22, 0x1A, 0x1A,
        0x0B,
    };
    mp.code.push_back({{}, wide_pas_body});
    mp.data_count = 3;
    mp.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
    mp.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(4), {5, 6, 7, 8}});
    mp.data.push_back({ow::data_mode::passive, 0, {}, {9, 10, 11, 12}});
    mp.linking.emplace();
    mp.linking->segments = {
        {".rodata.r", 2, ow::segment_flags::retain},
        {".data.d", 2, ow::segment_flags::retain},
        {".data.p", 2, 0},
    };
    mp.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
    auto r_wp = link_and_decode(std::array{make_obj("wide_pas.o", false, std::move(mp))});
    check(r_wp.has_value(), "passive-data DataCount object with wide-arithmetic 0xFC 19..22 links cleanly");
    if (r_wp) {
      check(r_wp->code.size() == 1 && r_wp->code[0].expr == expected_pas_body,
            "passive-data scanner preserves 0xFC 19..22 and remaps memory.init/data.drop 2 -> 1");
    }

    auto make_fc_obj = [&](std::string name, std::uint32_t sub) {
      ow::module m;
      m.types.push_back({{}, {}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.functions = {0};
      bytes body = {0xFC};
      ow::append_uleb32(body, sub);
      body.push_back(0x0B);
      m.code.push_back({{}, std::move(body)});
      m.data_count = 0;
      m.linking.emplace();
      m.linking->symbols = {{ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0}};
      return make_obj(std::move(name), false, std::move(m));
    };
    check(!lw::link(std::array{make_fc_obj("bad_fc18.o", 18)}).has_value(),
          "unassigned 0xFC 18 still rejected cleanly");
    check(!lw::link(std::array{make_fc_obj("bad_fc23.o", 23)}).has_value(),
          "unassigned 0xFC 23 still rejected cleanly");
  }

  // 16. [Iter4 BUG-I3-2] Static GOT global synthesis for R_WASM_GLOBAL_INDEX_LEB & R_WASM_GLOBAL_INDEX_I32 (wasm32 & wasm64).
  for (bool is_64 : {false, true}) {
    const std::string tag = is_64 ? "wasm64" : "wasm32";
    const ow::val_type addr_vt = is_64 ? ow::val_type::i64() : ow::val_type::i32();
    const auto zero_addr = is_64 ? i64_const_expr(0) : i32_const_expr(0);

    // Object A: defines global data g_ext, global function ext_fn, absolute data abs_d, and dead symbols dead_d/dead_f.
    ow::module ma;
    ma.types.push_back({{}, {ow::val_type::i32()}});
    ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                          is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
    ma.functions = {0, 0};  // 0: ext_fn, 1: dead_f
    ma.code.push_back({{}, i32_const_expr(77)});
    ma.code.push_back({{}, i32_const_expr(99)});
    ma.data.push_back({ow::data_mode::active_mem0, 0, zero_addr, {0x11, 0x22, 0x33, 0x44}});  // seg 0: g_ext
    ma.data.push_back({ow::data_mode::active_mem0, 0, zero_addr, {0xAA, 0xBB, 0xCC, 0xDD}});  // seg 1: dead_d
    ma.linking.emplace();
    ma.linking->segments = {{".data.ext", 2, 0}, {".data.dead", 2, 0}};
    ma.linking->symbols = {
        {ow::symbol_kind::data, binding_global, "g_ext", 0, 0, 0, 4, 0},
        {ow::symbol_kind::function, binding_global, "ext_fn", 0, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global, "dead_d", 0, 1, 0, 4, 0},
        {ow::symbol_kind::function, binding_global, "dead_f", 1, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global | absolute, "abs_d", 0, 0, 0x1234, 0, 0},
    };
    auto oa = make_obj("got_a_" + tag + ".o", is_64, std::move(ma));

    // Object B: _start references all GOT targets via R_WASM_GLOBAL_INDEX_LEB, live data segment references
    // g_ext and ext_fn via R_WASM_GLOBAL_INDEX_I32 (verifying deduplication), and .debug_got custom section
    // references dead_d, dead_f (must tombstone to 0 with no bogus GOT global) and live g_ext (reuses GOT global).
    ow::module mb;
    mb.types.push_back({{}, {}});                     // 0: ()->()
    mb.types.push_back({{}, {ow::val_type::i32()}});  // 1: ()->i32
    mb.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                          is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
    mb.imports.push_back({"env", "ext_fn", ow::external_kind::func, 1, {}, {}, {}, {}});   // func 0
    mb.imports.push_back({"env", "weak_f", ow::external_kind::func, 1, {}, {}, {}, {}});   // func 1
    mb.imports.push_back({"env", "dead_f", ow::external_kind::func, 1, {}, {}, {}, {}});   // func 2
    mb.functions = {0, 1, 1};                                                               // def 0 (_start)=func 3, def 1 (loc_fn)=func 4, def 2 (direct_only_fn)=func 5

    bytes start_body;
    auto emit_got_get = [&](std::uint32_t& out_off) {
      start_body.push_back(0x23);  // global.get
      out_off = static_cast<std::uint32_t>(start_body.size());
      ow::append_uleb32_padded5(start_body, 0);
      start_body.push_back(0x1A);  // drop
    };
    std::uint32_t off_g_ext_1 = 0, off_g_ext_2 = 0, off_ext_fn = 0, off_loc_d = 0, off_loc_f = 0;
    std::uint32_t off_weak_d = 0, off_weak_f = 0, off_heap_base = 0, off_abs_d = 0;
    emit_got_get(off_g_ext_1);
    emit_got_get(off_g_ext_2);  // duplicate ref to g_ext -> must deduplicate to same GOT global
    emit_got_get(off_ext_fn);
    emit_got_get(off_loc_d);
    emit_got_get(off_loc_f);
    emit_got_get(off_weak_d);
    emit_got_get(off_weak_f);
    emit_got_get(off_heap_base);
    emit_got_get(off_abs_d);
    start_body.push_back(0x10);  // call direct_only_fn (live via direct call only, no table slot)
    const std::uint32_t off_direct_call = static_cast<std::uint32_t>(start_body.size());
    ow::append_uleb32_padded5(start_body, 0);
    start_body.push_back(0x1A);  // drop
    start_body.push_back(0x0B);

    mb.code.push_back({{}, std::move(start_body)});
    mb.code.push_back({{}, i32_const_expr(55)});  // loc_fn
    mb.code.push_back({{}, i32_const_expr(33)});  // direct_only_fn

    mb.data.push_back({ow::data_mode::active_mem0, 0, zero_addr, {0x55, 0x66, 0x77, 0x88}});              // seg 0: loc_data
    mb.data.push_back({ow::data_mode::active_mem0, 0, zero_addr, {0, 0, 0, 0, 0, 0, 0, 0}});              // seg 1: gotrefs (retained)
    mb.custom_sections.push_back({".debug_got", bytes(20, 0xFF), ow::section_slot::after_data, 0});

    mb.linking.emplace();
    mb.linking->segments = {
        {".data.loc", 2, 0},
        {".data.gotrefs", 2, ow::segment_flags::retain},
    };
    // Symbols:
    //  0: _start (global func, idx=3)
    //  1: g_ext (undef global data)
    //  2: ext_fn (undef global func, idx=0)
    //  3: loc_data (exported local data, seg=0 -> must deduplicate with GOT global in Phase 16)
    //  4: loc_fn (local func, idx=4)
    //  5: weak_d (weak undef data)
    //  6: weak_f (weak undef func, idx=1)
    //  7: __heap_base (undef synth data)
    //  8: abs_d (undef global data -> resolves to A's absolute 0x1234)
    //  9: dead_d (undef global data -> dead, only in .debug_got)
    // 10: dead_f (undef global func, idx=2 -> dead, only in .debug_got)
    // 11: gotrefs_sym (global data, seg=1)
    // 12: direct_only_fn (local func, idx=5 -> live via direct call only; .debug_got must tombstone to 0)
    mb.linking->symbols = {
        {ow::symbol_kind::function, binding_global, "_start", 3, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global | undefined, "g_ext", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global | undefined, "", 0, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_local | exported, "loc_data", 0, 0, 0, 4, 0},
        {ow::symbol_kind::function, binding_local, "loc_fn", 4, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_weak | undefined, "weak_d", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_weak | undefined, "", 1, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global | undefined, "__heap_base", 0, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global | undefined, "abs_d", 0, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global | undefined, "dead_d", 0, 0, 0, 0, 0},
        {ow::symbol_kind::function, binding_global | undefined, "", 2, 0, 0, 0, 0},
        {ow::symbol_kind::data, binding_global, "gotrefs_sym", 0, 1, 0, 8, 0},
        {ow::symbol_kind::function, binding_local, "direct_only_fn", 5, 0, 0, 0, 0},
    };
    const auto slb = ow::compute_section_layout(mb);
    const auto clb = ow::compute_code_layout(mb);
    const auto dlb = ow::compute_data_layout(mb);
    mb.relocs.push_back({"CODE", *slb.code,
                         {{ow::reloc_type::global_index_leb, clb[0].expr_offset + off_g_ext_1, 1, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_g_ext_2, 1, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_ext_fn, 2, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_loc_d, 3, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_loc_f, 4, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_weak_d, 5, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_weak_f, 6, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_heap_base, 7, 0},
                          {ow::reloc_type::global_index_leb, clb[0].expr_offset + off_abs_d, 8, 0},
                          {ow::reloc_type::function_index_leb, clb[0].expr_offset + off_direct_call, 12, 0}},
                         ow::section_slot::after_linking});
    mb.relocs.push_back({"DATA", *slb.data,
                         {{ow::reloc_type::global_index_i32, dlb[1].bytes_offset + 0, 1, 0},
                          {ow::reloc_type::global_index_i32, dlb[1].bytes_offset + 4, 2, 0}},
                         ow::section_slot::after_linking});
    mb.relocs.push_back({".debug_got", slb.custom_indices[0],
                         {{ow::reloc_type::global_index_i32, 0, 9, 0},     // dead_d -> 0 tombstone
                          {ow::reloc_type::global_index_i32, 4, 10, 0},    // dead_f -> 0 tombstone
                          {ow::reloc_type::global_index_i32, 8, 1, 0},     // live g_ext -> existing GOT idx
                          {ow::reloc_type::global_index_i32, 12, 11, 0},   // live gotrefs_sym -> synthesized GOT idx
                          {ow::reloc_type::global_index_i32, 16, 12, 0}},  // live direct-only fn -> 0 tombstone
                         ow::section_slot::after_linking});
    auto ob = make_obj("got_b_" + tag + ".o", is_64, std::move(mb));

    lw::options opts;
    opts.exports = {"g_ext", "__heap_base", "gotrefs_sym"};
    opts.strip_debug = false;
    auto r = link_and_decode(std::array{oa, ob}, opts);
    check(r.has_value(), "static GOT synthesis (" + tag + ") links cleanly");
    if (r) {
      check(count_imported_kind(*r, ow::external_kind::global) == 0,
            "static GOT (" + tag + ") emits zero imported globals");
      // 8 unique Code/Data GOT globals (g_ext, ext_fn, loc_data [also exported locally], loc_fn, weak_d, weak_f,
      // __heap_base, abs_d) + 1 synthesized global for live gotrefs_sym (reused by both .debug_got and export).
      // Neither dead symbols nor direct_only_fn in .debug_got may synthesize extra GOT globals.
      check(r->globals.size() == 9, "static GOT (" + tag + ") deduplicates globals with zero dead-symbol leaks");
      bool all_got_immut_addr = true;
      for (const auto& g : r->globals) {
        if (g.type.type != addr_vt || g.type.is_mutable) all_got_immut_addr = false;
      }
      check(all_got_immut_addr, "static GOT (" + tag + ") globals are immutable i32/i64 matching arch width");

      // Locate _start body and decode all patched global.get indices.
      const auto* start_exp = find_export(*r, "_start");
      check(start_exp != nullptr && start_exp->kind == ow::external_kind::func,
            "static GOT (" + tag + ") exports _start");
      if (start_exp && start_exp->index < r->code.size()) {
        const auto& expr = r->code[start_exp->index].expr;
        auto read_got = [&](std::uint32_t off) -> std::uint32_t {
          std::size_t p = off;
          auto v = ow::decode_uleb32(expr, p);
          return v ? *v : 0xFFFFFFFFu;
        };
        const std::uint32_t gi_g_ext_1 = read_got(off_g_ext_1);
        const std::uint32_t gi_g_ext_2 = read_got(off_g_ext_2);
        const std::uint32_t gi_ext_fn = read_got(off_ext_fn);
        const std::uint32_t gi_loc_d = read_got(off_loc_d);
        const std::uint32_t gi_loc_f = read_got(off_loc_f);
        const std::uint32_t gi_weak_d = read_got(off_weak_d);
        const std::uint32_t gi_weak_f = read_got(off_weak_f);
        const std::uint32_t gi_heap_base = read_got(off_heap_base);
        const std::uint32_t gi_abs_d = read_got(off_abs_d);

        check(gi_g_ext_1 == gi_g_ext_2 && gi_g_ext_1 < r->globals.size(),
              "static GOT (" + tag + ") deduplicates repeated R_WASM_GLOBAL_INDEX_LEB to g_ext");
        const auto exp_g_ext_addr = exported_global_value(*r, "g_ext");
        const auto exp_heap_base = exported_global_value(*r, "__heap_base");
        const auto exp_gotrefs_addr = exported_global_value(*r, "gotrefs_sym");
        const auto* gotrefs_exp = find_export(*r, "gotrefs_sym");
        const auto* loc_data_exp = find_export(*r, "loc_data");
        check(exp_g_ext_addr.has_value() && decode_const_global(r->globals[gi_g_ext_1]) == *exp_g_ext_addr,
              "static GOT (" + tag + ") g_ext global initialized to exact data vaddr");
        check(exp_g_ext_addr.has_value() && gi_loc_d < r->globals.size() &&
                  decode_const_global(r->globals[gi_loc_d]) == *exp_g_ext_addr + 4,
              "static GOT (" + tag + ") local data global initialized to exact local data vaddr");
        check(loc_data_exp != nullptr && loc_data_exp->kind == ow::external_kind::global &&
                  loc_data_exp->index == gi_loc_d,
              "static GOT (" + tag + ") exported local SYMTAB_DATA reuses exact GOT global without duplication");
        check(gi_abs_d < r->globals.size() && decode_const_global(r->globals[gi_abs_d]) == 0x1234,
              "static GOT (" + tag + ") absolute data global initialized to 0x1234");
        check(gi_heap_base < r->globals.size() && exp_heap_base.has_value() &&
                  decode_const_global(r->globals[gi_heap_base]) == *exp_heap_base,
              "static GOT (" + tag + ") synthetic __heap_base global matches exported __heap_base");
        check(gi_weak_d < r->globals.size() && decode_const_global(r->globals[gi_weak_d]) == 0,
              "static GOT (" + tag + ") weak-undef data global initialized to 0");
        check(gi_weak_f < r->globals.size() && decode_const_global(r->globals[gi_weak_f]) == 0,
              "static GOT (" + tag + ") weak-undef function global initialized to 0");

        // Verify indirect table emission & function GOT slots.
        check(r->tables.size() == 1 && r->elements.size() == 1 && r->elements[0].func_indices.size() == 2,
              "static GOT (" + tag + ") emits __indirect_function_table with 2 live GOT functions");
        check(gi_ext_fn < r->globals.size() && decode_const_global(r->globals[gi_ext_fn]) == 1,
              "static GOT (" + tag + ") ext_fn global initialized to table slot 1");
        check(gi_loc_f < r->globals.size() && decode_const_global(r->globals[gi_loc_f]) == 2,
              "static GOT (" + tag + ") local function global initialized to table slot 2");

        // Verify R_WASM_GLOBAL_INDEX_I32 in live .data.gotrefs shares the exact GOT global indices.
        if (exp_gotrefs_addr && !r->data.empty()) {
          std::size_t pos = 1;
          const std::int64_t seg_base = is_64 ? *ow::decode_sleb64(r->data[0].offset_expr, pos)
                                              : *ow::decode_sleb32(r->data[0].offset_expr, pos);
          const auto rel = static_cast<std::size_t>(*exp_gotrefs_addr - seg_base);
          check(rel + 8 <= r->data[0].bytes.size() &&
                    read_le32(r->data[0].bytes, rel) == gi_g_ext_1 &&
                    read_le32(r->data[0].bytes, rel + 4) == gi_ext_fn,
                "static GOT (" + tag + ") R_WASM_GLOBAL_INDEX_I32 in Data deduplicates with CODE LEB GOT indices");
        }

        // Verify .debug_got custom section patched dead symbols & direct-only fn to tombstone 0 and live symbols to GOT idx.
        const ow::custom_section* dbg_got = nullptr;
        for (const auto& cs : r->custom_sections) {
          if (cs.name == ".debug_got") dbg_got = &cs;
        }
        check(dbg_got != nullptr && dbg_got->payload.size() == 20 && gotrefs_exp != nullptr &&
                  read_le32(dbg_got->payload, 0) == 0 &&
                  read_le32(dbg_got->payload, 4) == 0 &&
                  read_le32(dbg_got->payload, 8) == gi_g_ext_1 &&
                  read_le32(dbg_got->payload, 12) == gotrefs_exp->index &&
                  read_le32(dbg_got->payload, 16) == 0,
              "static GOT (" + tag + ") custom section tombstones dead/direct-only targets and patches live GOT idx");
      }
    }
  }

  // Invalid symbol kinds (table, event, section) must still be rejected for R_WASM_GLOBAL_INDEX_LEB.
  {
    auto make_bad_got_kind = [&](std::string name, ow::symbol_kind kind) {
      ow::module m;
      m.types.push_back({{}, {}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
      m.functions = {0};
      bytes body = {0x23};
      ow::append_uleb32_padded5(body, 0);
      body.insert(body.end(), {0x1A, 0x0B});
      m.code.push_back({{}, std::move(body)});
      m.tables.push_back({ow::val_type::funcref(), ow::limits::make_32(1), std::nullopt});
      m.tags.push_back({0, 0});
      m.custom_sections.push_back({".note.x", {1, 2}, ow::section_slot::after_data, 0});
      m.linking.emplace();
      const auto sl = ow::compute_section_layout(m);
      const auto cl = ow::compute_code_layout(m);
      ow::symbol_info bad_sym{};
      bad_sym.kind = kind;
      if (kind == ow::symbol_kind::section) {
        bad_sym.flags = binding_local;
        bad_sym.index = sl.custom_indices[0];
      } else {
        bad_sym.flags = binding_global;
        bad_sym.name = "bad_target";
        bad_sym.index = 0;
      }
      m.linking->symbols = {
          {ow::symbol_kind::function, binding_global, "_start", 0, 0, 0, 0, 0},
          std::move(bad_sym),
      };
      m.relocs.push_back({"CODE", *sl.code,
                          {{ow::reloc_type::global_index_leb, cl[0].expr_offset + 1, 1, 0}},
                          ow::section_slot::after_linking});
      return make_obj(std::move(name), false, std::move(m));
    };

    check(!lw::link(std::array{make_bad_got_kind("bad_got_tab.o", ow::symbol_kind::table)}).has_value(),
          "R_WASM_GLOBAL_INDEX_LEB targeting table symbol rejected");
    check(!lw::link(std::array{make_bad_got_kind("bad_got_evt.o", ow::symbol_kind::event)}).has_value(),
          "R_WASM_GLOBAL_INDEX_LEB targeting event symbol rejected");
    check(!lw::link(std::array{make_bad_got_kind("bad_got_sec.o", ow::symbol_kind::section)}).has_value(),
          "R_WASM_GLOBAL_INDEX_LEB targeting section symbol rejected");
  }

  // 17. [Iter5 BUG-I4-1] Undefined linker-synthesized constant global mutability merge & deterministic immutability.
  {
    auto make_undef_glob_obj = [&](std::string obj_name, bool is_64, std::string_view gname, ow::val_type gvt,
                                   bool is_mut, std::string_view fn_name, std::string_view call_target,
                                   bool add_const_init_glob) {
      ow::module m;
      m.types.push_back({{}, {}});  // 0: ()->()
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                           is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m.imports.push_back({"env", std::string(gname), ow::external_kind::global, 0, {}, {}, {gvt, is_mut}, {}});
      const bool has_call = !call_target.empty();
      if (has_call) {
        m.imports.push_back({"env", std::string(call_target), ow::external_kind::func, 0, {}, {}, {}, {}});
      }
      const std::uint32_t fn_idx = has_call ? 1u : 0u;
      m.functions = {0};
      bytes body = {0x23};  // global.get 0
      const std::uint32_t off_g = static_cast<std::uint32_t>(body.size());
      ow::append_uleb32_padded5(body, 0);
      body.push_back(0x1A);  // drop
      std::uint32_t off_call = 0;
      if (has_call) {
        body.push_back(0x10);  // call 0
        off_call = static_cast<std::uint32_t>(body.size());
        ow::append_uleb32_padded5(body, 0);
      }
      body.push_back(0x0B);
      m.code.push_back({{}, std::move(body)});
      if (add_const_init_glob) {
        bytes init = {0x23, 0x00, 0x0B};  // global.get 0; end
        m.globals.push_back({{gvt, false}, std::move(init)});
      }
      m.linking.emplace();
      m.linking->symbols.push_back({ow::symbol_kind::function, binding_global, std::string(fn_name), fn_idx, 0, 0, 0, 0});
      m.linking->symbols.push_back({ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0});
      if (has_call) {
        m.linking->symbols.push_back({ow::symbol_kind::function, binding_global | undefined, "", 0, 0, 0, 0, 0});
      }
      if (add_const_init_glob) {
        m.linking->symbols.push_back({ow::symbol_kind::global, binding_global, "g_from_synth", 1, 0, 0, 0, 0});
      }
      const auto sl = ow::compute_section_layout(m);
      const auto cl = ow::compute_code_layout(m);
      std::vector<ow::relocation> code_relocs = {
          {ow::reloc_type::global_index_leb, cl[0].expr_offset + off_g, 1, 0},
      };
      if (has_call) {
        code_relocs.push_back({ow::reloc_type::function_index_leb, cl[0].expr_offset + off_call, 2, 0});
      }
      m.relocs.push_back({"CODE", *sl.code, std::move(code_relocs), ow::section_slot::after_linking});
      return make_obj(std::move(obj_name), is_64, std::move(m));
    };

    auto make_def_glob_obj = [&](std::string obj_name, bool is_64, std::string_view gname, ow::val_type gvt,
                                 bool is_mut) {
      ow::module m;
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                           is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m.globals.push_back({{gvt, is_mut}, is_64 ? i64_const_expr(123) : i32_const_expr(123)});
      m.linking.emplace();
      m.linking->symbols = {
          {ow::symbol_kind::global, binding_global, std::string(gname), 0, 0, 0, 0, 0},
      };
      return make_obj(std::move(obj_name), is_64, std::move(m));
    };

    const std::array<std::string_view, 5> const_synths = {
        "__memory_base", "__table_base", "__tls_base", "__tls_size", "__tls_align",
    };

    for (bool is_64 : {false, true}) {
      const std::string arch_tag = is_64 ? "wasm64" : "wasm32";
      const ow::val_type addr_vt = is_64 ? ow::val_type::i64() : ow::val_type::i32();

      for (std::string_view sname : const_synths) {
        auto obj_a_mut = make_undef_glob_obj("a_mut.o", is_64, sname, addr_vt, true, "_start", "helper", false);
        auto obj_b_immut = make_undef_glob_obj("b_immut.o", is_64, sname, addr_vt, false, "helper", "", true);
        auto obj_a_immut = make_undef_glob_obj("a_immut.o", is_64, sname, addr_vt, false, "_start", "helper", false);
        auto obj_b_mut = make_undef_glob_obj("b_mut.o", is_64, sname, addr_vt, true, "helper", "", true);

        lw::options opts;
        opts.exports = {std::string(sname), "g_from_synth"};

        // Order 1: mut-ref object first, immut-ref object (with init_expr global.get) second.
        auto bin_mi = lw::link(std::array{obj_a_mut, obj_b_immut}, opts);
        check(bin_mi.has_value(),
              std::string("BUG-I4-1 (") + arch_tag + " " + std::string(sname) + ") [mut, immut] links cleanly");
        // Order 2: immut-ref object first, mut-ref object second.
        auto bin_im = lw::link(std::array{obj_b_immut, obj_a_mut}, opts);
        check(bin_im.has_value(),
              std::string("BUG-I4-1 (") + arch_tag + " " + std::string(sname) + ") [immut, mut] links cleanly");
        // Identical structure with flipped mutability declarations must yield byte-identical output.
        auto bin_flipped = lw::link(std::array{obj_a_immut, obj_b_mut}, opts);
        check(bin_flipped.has_value() && bin_mi.has_value() && *bin_mi == *bin_flipped,
              std::string("BUG-I4-1 (") + arch_tag + " " + std::string(sname) +
                  ") mut/immut swap produces byte-identical output");

        for (const auto& [label, bin_ptr] :
             std::array<std::pair<const char*, decltype(bin_mi)*>, 2>{{{"[mut,immut]", &bin_mi}, {"[immut,mut]", &bin_im}}}) {
          if (!*bin_ptr) continue;
          auto dec = ow::read_module(**bin_ptr, "linked.wasm");
          check(dec.has_value(), std::string("BUG-I4-1 decode ") + arch_tag + " " + std::string(sname) + " " + label);
          if (!dec) continue;
          const auto* exp = find_export(*dec, sname);
          check(exp != nullptr && exp->kind == ow::external_kind::global && exp->index < dec->globals.size(),
                std::string("BUG-I4-1 export ") + arch_tag + " " + std::string(sname) + " " + label);
          if (exp && exp->index < dec->globals.size()) {
            const auto& g = dec->globals[exp->index];
            check(g.type.type == addr_vt && !g.type.is_mutable,
                  std::string("BUG-I4-1 ") + arch_tag + " " + std::string(sname) + " " + label +
                      " synthesized deterministically as immutable " + arch_tag);
          }
          const auto* derived_exp = find_export(*dec, "g_from_synth");
          check(derived_exp != nullptr && derived_exp->kind == ow::external_kind::global &&
                    derived_exp->index < dec->globals.size() && !dec->globals[derived_exp->index].type.is_mutable,
                std::string("BUG-I4-1 ") + arch_tag + " " + std::string(sname) + " " + label +
                    " constant init_expr global.get succeeds");
        }
      }
    }

    // Negative cases: must continue rejecting mutability / value-type / defined mismatches.
    // 1) __stack_pointer mut + immut (both orders) must reject.
    {
      auto sp_mut = make_undef_glob_obj("sp_m.o", false, "__stack_pointer", ow::val_type::i32(), true, "_start", "h", false);
      auto sp_immut = make_undef_glob_obj("sp_i.o", false, "__stack_pointer", ow::val_type::i32(), false, "h", "", false);
      check(!lw::link(std::array{sp_mut, sp_immut}).has_value(),
            "BUG-I4-1 neg: __stack_pointer [mut, immut] still rejected");
      check(!lw::link(std::array{sp_immut, sp_mut}).has_value(),
            "BUG-I4-1 neg: __stack_pointer [immut, mut] still rejected");
    }

    // 2) Regular user global mut + immut (even with --allow-undefined) must reject.
    {
      auto u_mut = make_undef_glob_obj("u_m.o", false, "user_glob", ow::val_type::i32(), true, "_start", "h", false);
      auto u_immut = make_undef_glob_obj("u_i.o", false, "user_glob", ow::val_type::i32(), false, "h", "", false);
      lw::options opts;
      opts.allow_undefined = true;
      check(!lw::link(std::array{u_mut, u_immut}, opts).has_value(),
            "BUG-I4-1 neg: regular user global [mut, immut] still rejected");
      check(!lw::link(std::array{u_immut, u_mut}, opts).has_value(),
            "BUG-I4-1 neg: regular user global [immut, mut] still rejected");
    }

    // 3) Value-type mismatch (i32 vs i64) on __memory_base must reject.
    {
      auto mb_32 = make_undef_glob_obj("mb_32.o", false, "__memory_base", ow::val_type::i32(), false, "_start", "h", false);
      auto mb_64 = make_undef_glob_obj("mb_64.o", false, "__memory_base", ow::val_type::i64(), false, "h", "", false);
      check(!lw::link(std::array{mb_32, mb_64}).has_value(),
            "BUG-I4-1 neg: __memory_base value-type mismatch (i32 vs i64) still rejected");
    }

    // 4) Defined-vs-undefined mutability mismatch on __memory_base (all 2-obj and 3-obj orders) must reject.
    {
      auto mb_def_mut = make_def_glob_obj("mb_def_m.o", false, "__memory_base", ow::val_type::i32(), true);
      auto mb_def_immut = make_def_glob_obj("mb_def_i.o", false, "__memory_base", ow::val_type::i32(), false);
      auto mb_ref_mut = make_undef_glob_obj("mb_ref_m.o", false, "__memory_base", ow::val_type::i32(), true, "_start", "", false);
      auto mb_ref_immut = make_undef_glob_obj("mb_ref_i.o", false, "__memory_base", ow::val_type::i32(), false, "h", "", false);
      auto mb_ref_immut_start =
          make_undef_glob_obj("mb_ref_is.o", false, "__memory_base", ow::val_type::i32(), false, "_start", "", false);

      check(!lw::link(std::array{mb_def_mut, mb_ref_immut_start}).has_value(),
            "BUG-I4-1 neg: __memory_base [def mut, undef immut] rejected");
      check(!lw::link(std::array{mb_ref_immut_start, mb_def_mut}).has_value(),
            "BUG-I4-1 neg: __memory_base [undef immut, def mut] rejected");
      check(!lw::link(std::array{mb_def_immut, mb_ref_mut}).has_value(),
            "BUG-I4-1 neg: __memory_base [def immut, undef mut] rejected");
      check(!lw::link(std::array{mb_ref_mut, mb_def_immut}).has_value(),
            "BUG-I4-1 neg: __memory_base [undef mut, def immut] rejected");
      check(!lw::link(std::array{mb_ref_immut, mb_ref_mut, mb_def_immut}).has_value(),
            "BUG-I4-1 neg: __memory_base [undef immut, undef mut, def immut] rejected order-independently");
      check(!lw::link(std::array{mb_ref_mut, mb_ref_immut, mb_def_immut}).has_value(),
            "BUG-I4-1 neg: __memory_base [undef mut, undef immut, def immut] rejected order-independently");
    }
  }

  // 18. [BUG-T5-I3-A1] Weak exported function with custom Export section name overridden by strong
  //     non-exported definition must NOT export either the custom name or symbol name (both link orders,
  //     wasm32 & wasm64), while an un-overridden weak export survives.
  {
    auto make_fn_obj = [&](std::string obj_name, bool is_64, std::uint32_t bind_flags, std::string_view export_nm,
                           std::int32_t ret_val, bool add_caller) {
      ow::module m;
      m.types.push_back({{}, {ow::val_type::i32()}});
      m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                           is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
      m.functions.push_back(0);
      m.code.push_back({{}, i32_const_expr(ret_val)});
      m.linking.emplace();
      m.linking->symbols.push_back({ow::symbol_kind::function, bind_flags, "wk_fn", 0, 0, 0, 0, 0});
      if (!export_nm.empty()) {
        m.exports.push_back({std::string(export_nm), ow::external_kind::func, 0});
      }
      if (add_caller) {
        m.functions.push_back(0);
        bytes b = {0x10};
        ow::append_uleb32_padded5(b, 0);
        b.push_back(0x0B);
        m.code.push_back({{}, std::move(b)});
        m.linking->symbols.push_back(
            {ow::symbol_kind::function, binding_global | exported | no_strip, "call_wk", 1, 0, 0, 0, 0});
        m.exports.push_back({"call_wk", ow::external_kind::func, 1});
        const auto sl = ow::compute_section_layout(m);
        const auto cl = ow::compute_code_layout(m);
        m.relocs.push_back({"CODE", *sl.code, {{ow::reloc_type::function_index_leb, cl[1].expr_offset + 1, 0, 0}},
                            ow::section_slot::after_linking});
      }
      return make_obj(std::move(obj_name), is_64, std::move(m));
    };

    for (bool is_64 : {false, true}) {
      const std::string tag = is_64 ? "wasm64" : "wasm32";
      auto wk_exp = make_fn_obj("wk_exp.o", is_64, binding_weak | exported | no_strip, "wk_exp", 1, false);
      auto wk_noexp = make_fn_obj("wk_noexp.o", is_64, binding_weak, "", 2, false);
      auto st_noexp = make_fn_obj("st_noexp.o", is_64, binding_global, "", 100, true);

      lw::options opts;
      opts.no_entry = true;

      // Weak exported overridden by strong non-exported (both link orders): neither "wk_exp" nor "wk_fn" exported.
      for (const auto& [label, pair] : std::array<std::pair<const char*, std::array<ycxx::obj::object, 2>>, 2>{
               {{"[wk_exp,st_noexp]", {wk_exp, st_noexp}}, {"[st_noexp,wk_exp]", {st_noexp, wk_exp}}}}) {
        auto bin = lw::link(pair, opts);
        check(bin.has_value(), std::string("BUG-T5-I3-A1 ") + tag + " " + label + " links cleanly");
        if (bin) {
          auto dec = ow::read_module(*bin, "out.wasm");
          check(dec.has_value(), std::string("BUG-T5-I3-A1 decode ") + tag + " " + label);
          if (dec) {
            check(find_export(*dec, "call_wk") != nullptr, std::string("BUG-T5-I3-A1 call_wk present ") + tag + " " + label);
            check(find_export(*dec, "wk_exp") == nullptr, std::string("BUG-T5-I3-A1 wk_exp NOT exported ") + tag + " " + label);
            check(find_export(*dec, "wk_fn") == nullptr, std::string("BUG-T5-I3-A1 wk_fn NOT exported ") + tag + " " + label);
          }
        }
      }

      // First weak wins: [wk_exp, wk_noexp] exports "wk_exp"; [wk_noexp, wk_exp] exports neither.
      {
        auto b1 = lw::link(std::array{wk_exp, wk_noexp}, opts);
        check(b1.has_value(), std::string("BUG-T5-I3-A1 ") + tag + " [wk_exp,wk_noexp] links");
        if (b1) {
          auto d1 = ow::read_module(*b1, "out1.wasm");
          check(d1 && find_export(*d1, "wk_exp") != nullptr && find_export(*d1, "wk_fn") == nullptr,
                std::string("BUG-T5-I3-A1 ") + tag + " [wk_exp,wk_noexp] exports wk_exp only");
        }
        auto b2 = lw::link(std::array{wk_noexp, wk_exp}, opts);
        check(b2.has_value(), std::string("BUG-T5-I3-A1 ") + tag + " [wk_noexp,wk_exp] links");
        if (b2) {
          auto d2 = ow::read_module(*b2, "out2.wasm");
          check(d2 && find_export(*d2, "wk_exp") == nullptr && find_export(*d2, "wk_fn") == nullptr,
                std::string("BUG-T5-I3-A1 ") + tag + " [wk_noexp,wk_exp] exports neither");
        }
      }
    }
  }
}

// ============================================================================
// CLI driver helpers (--link and --emit-ycxx-obj) for unit.wasm_link_oracle
// ============================================================================
bool write_file_bytes(const std::filesystem::path& path, std::span<const std::uint8_t> data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(f);
}

std::expected<std::string, std::string> read_file_str(const std::filesystem::path& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::unexpected(std::format("cannot open '{}'", path.native()));
  return std::string{std::istreambuf_iterator<char>(f), {}};
}

// Emit ycxx-authored wasm32 & wasm64 relocatable .o files for bidirectional Clang <-> ycxx oracle tests.
// Both objects define:
//   - shared_val32 / shared_val64 (initial value = 7)
//   - ycxx_cb32(x) / ycxx_cb64(x) = x + 100
//   - ycxx_get_cb32() / ycxx_get_cb64() -> table index of ycxx_cb*
//   - ycxx_fn32(x, fp) / ycxx_fn64(x, fp):
//       t = fp(clang_helper*(x + shared_val*));
//       shared_val* = t;
//       return t;
int emit_ycxx_bidirectional_objs(const std::filesystem::path& dir) {
  using namespace ow::symbol_flags;
  auto build_bi = [](bool is_64) -> std::expected<bytes, std::string> {
    const ow::val_type vt = is_64 ? ow::val_type::i64() : ow::val_type::i32();
    ow::module m;
    m.types.push_back({{vt}, {vt}});       // type 0: (T)->(T)
    m.types.push_back({{}, {vt}});         // type 1: ()->(T)
    m.types.push_back({{vt, vt}, {vt}});   // type 2: (T, T)->(T)

    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {},
                         is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), {}, {}});
    m.imports.push_back({"env", "__indirect_function_table", ow::external_kind::table, 0,
                         {ow::val_type::funcref(), is_64 ? ow::limits::make_64(0) : ow::limits::make_32(0), std::nullopt},
                         {}, {}, {}});
    m.imports.push_back({"env", is_64 ? "clang_helper64" : "clang_helper32", ow::external_kind::func, 0, {}, {}, {}, {}});

    // func 0 = import clang_helper*; defined: 1=ycxx_cb*, 2=ycxx_get_cb*, 3=ycxx_fn*
    m.functions = {0, 1, 2};

    // def 0 (ycxx_cb): local.get 0; const 100; add; end
    bytes b0 = {0x20, 0x00, is_64 ? std::uint8_t{0x42} : std::uint8_t{0x41}};
    if (is_64) ow::append_sleb64(b0, 100);
    else ow::append_sleb32(b0, 100);
    b0.push_back(is_64 ? 0x7C : 0x6A);
    b0.push_back(0x0B);

    // def 1 (ycxx_get_cb): const <table_idx ycxx_cb>; end
    bytes b1 = {is_64 ? std::uint8_t{0x42} : std::uint8_t{0x41}};
    const auto cb_tbl_off = static_cast<std::uint32_t>(b1.size());
    if (is_64) ow::append_sleb64_padded10(b1, 0);
    else ow::append_sleb32_padded5(b1, 0);
    b1.push_back(0x0B);

    // def 2 (ycxx_fn): local 2 of type vt
    bytes b2;
    b2.push_back(is_64 ? 0x42 : 0x41);  // const &shared_val
    const auto sv_off1 = static_cast<std::uint32_t>(b2.size());
    if (is_64) ow::append_sleb64_padded10(b2, 0);
    else ow::append_sleb32_padded5(b2, 0);
    b2.insert(b2.end(), {is_64 ? std::uint8_t{0x29} : std::uint8_t{0x28}, is_64 ? std::uint8_t{0x03} : std::uint8_t{0x02},
                         0x00});  // load
    b2.insert(b2.end(), {0x20, 0x00, is_64 ? std::uint8_t{0x7C} : std::uint8_t{0x6A}});  // local.get 0; add
    b2.push_back(0x10);  // call clang_helper*
    const auto call_off = static_cast<std::uint32_t>(b2.size());
    ow::append_uleb32_padded5(b2, 0);
    b2.insert(b2.end(), {0x20, 0x01, 0x11});  // local.get 1 (fp); call_indirect
    const auto ci_type_off = static_cast<std::uint32_t>(b2.size());
    ow::append_uleb32_padded5(b2, 0);
    const auto ci_tab_off = static_cast<std::uint32_t>(b2.size());
    ow::append_uleb32_padded5(b2, 0);
    b2.insert(b2.end(), {0x21, 0x02});  // local.set 2
    b2.push_back(is_64 ? 0x42 : 0x41);  // const &shared_val
    const auto sv_off2 = static_cast<std::uint32_t>(b2.size());
    if (is_64) ow::append_sleb64_padded10(b2, 0);
    else ow::append_sleb32_padded5(b2, 0);
    b2.insert(b2.end(), {0x20, 0x02, is_64 ? std::uint8_t{0x37} : std::uint8_t{0x36},
                         is_64 ? std::uint8_t{0x03} : std::uint8_t{0x02}, 0x00});  // local.get 2; store
    b2.insert(b2.end(), {0x20, 0x02, 0x0B});  // local.get 2; end

    m.code.push_back({{}, std::move(b0)});
    m.code.push_back({{}, std::move(b1)});
    m.code.push_back({{{1, vt}}, std::move(b2)});

    bytes init_data = is_64 ? bytes{7, 0, 0, 0, 0, 0, 0, 0} : bytes{7, 0, 0, 0};
    m.data.push_back({ow::data_mode::active_mem0, 0, is_64 ? i64_const_expr(0) : i32_const_expr(0), init_data});

    m.linking.emplace();
    m.linking->segments = {{is_64 ? ".data.shared_val64" : ".data.shared_val32", is_64 ? 3u : 2u, 0}};
    m.linking->symbols = {
        {ow::symbol_kind::function, binding_global | undefined, "", 0, 0, 0, 0, 0},                    // 0: clang_helper*
        {ow::symbol_kind::function, binding_global, is_64 ? "ycxx_cb64" : "ycxx_cb32", 1, 0, 0, 0, 0},  // 1
        {ow::symbol_kind::function, binding_global, is_64 ? "ycxx_get_cb64" : "ycxx_get_cb32", 2, 0, 0, 0, 0},  // 2
        {ow::symbol_kind::function, binding_global, is_64 ? "ycxx_fn64" : "ycxx_fn32", 3, 0, 0, 0, 0},  // 3
        {ow::symbol_kind::data, binding_global, is_64 ? "shared_val64" : "shared_val32", 0, 0, 0,
         is_64 ? 8u : 4u, 0},                                                                          // 4
        {ow::symbol_kind::table, binding_global | undefined, "", 0, 0, 0, 0, 0},                       // 5: table
    };
    m.linking->target_arch = is_64 ? "wasm64" : "wasm32";
    m.target_features = std::vector<ow::target_feature>{
        {ow::feature_prefix::used, "mutable-globals"},
        {ow::feature_prefix::used, "sign-ext"},
    };
    if (is_64) m.target_features->push_back({ow::feature_prefix::used, "memory64"});

    const auto sl = ow::compute_section_layout(m);
    const auto cl = ow::compute_code_layout(m);
    const auto r_mem = is_64 ? ow::reloc_type::memory_addr_sleb64 : ow::reloc_type::memory_addr_sleb;
    const auto r_tbl = is_64 ? ow::reloc_type::table_index_sleb64 : ow::reloc_type::table_index_sleb;
    m.relocs.push_back({"CODE", *sl.code,
                        {{r_tbl, cl[1].expr_offset + cb_tbl_off, 1, 0},
                         {r_mem, cl[2].expr_offset + sv_off1, 4, 0},
                         {ow::reloc_type::function_index_leb, cl[2].expr_offset + call_off, 0, 0},
                         {ow::reloc_type::type_index_leb, cl[2].expr_offset + ci_type_off, 0, 0},
                         {ow::reloc_type::table_number_leb, cl[2].expr_offset + ci_tab_off, 5, 0},
                         {r_mem, cl[2].expr_offset + sv_off2, 4, 0}},
                        ow::section_slot::after_linking});

    auto obj = make_obj(is_64 ? "ycxx_bi64.o" : "ycxx_bi32.o", is_64, std::move(m));
    return ow::write_object(obj);
  };

  auto b32 = build_bi(false);
  auto b64 = build_bi(true);
  if (!b32) { std::cerr << "emit wasm32 error: " << b32.error() << "\n"; return 1; }
  if (!b64) { std::cerr << "emit wasm64 error: " << b64.error() << "\n"; return 1; }
  if (!write_file_bytes(dir / "ycxx_bi32.o", *b32) || !write_file_bytes(dir / "ycxx_bi64.o", *b64)) {
    std::cerr << "failed writing bidirectional ycxx objects\n";
    return 1;
  }
  return 0;
}

int run_cli_link(int argc, char** argv) {
  lw::options opts;
  std::filesystem::path out_path;
  std::vector<std::string> input_paths;
  std::vector<std::string> extra_undef;

  for (int i = 2; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "-o" && i + 1 < argc) {
      out_path = argv[++i];
    } else if (arg == "--no-entry") {
      opts.no_entry = true;
    } else if (arg.starts_with("--entry=")) {
      opts.entry = std::string(arg.substr(8));
    } else if (arg.starts_with("--export=")) {
      opts.exports.emplace_back(arg.substr(9));
    } else if (arg == "--allow-undefined") {
      opts.allow_undefined = true;
    } else if (arg.starts_with("--allow-undefined-symbol=")) {
      opts.allow_undefined_symbols.emplace_back(arg.substr(25));
    } else if (arg == "--no-stack-first") {
      opts.stack_first = false;
    } else if (arg.starts_with("--stack-size=")) {
      opts.stack_size = std::stoull(std::string(arg.substr(13)));
    } else if (arg.starts_with("--global-base=")) {
      opts.global_base = std::stoull(std::string(arg.substr(14)));
    } else if (arg == "--no-gc") {
      opts.gc_sections = false;
    } else if (arg == "--export-table") {
      opts.export_table = true;
    } else if (arg == "-u" && i + 1 < argc) {
      extra_undef.emplace_back(argv[++i]);
    } else if (arg.starts_with("--undefined=")) {
      extra_undef.emplace_back(arg.substr(12));
    } else {
      input_paths.emplace_back(arg);
    }
  }
  if (out_path.empty() || input_paths.empty()) {
    std::cerr << "usage: unit_wasm_link --link [opts] -o <out.wasm> <in1.o|in1.a> ...\n";
    return 1;
  }

  std::vector<ycxx::obj::object> owned_objs;
  std::vector<lw::archive_input> owned_ars;
  struct op_slot { bool is_ar; std::size_t idx; };
  std::vector<op_slot> slots;
  owned_objs.reserve(input_paths.size());
  owned_ars.reserve(input_paths.size());

  for (const std::string& p : input_paths) {
    auto data = read_file_str(p);
    if (!data) { std::cerr << data.error() << "\n"; return 1; }
    if (data->starts_with("!<arch>\n")) {
      slots.push_back({true, owned_ars.size()});
      owned_ars.emplace_back(p, std::move(*data));
    } else {
      auto parsed = ow::read_object(std::as_bytes(std::span<const char>(data->data(), data->size())), p);
      if (!parsed) { std::cerr << parsed.error() << "\n"; return 1; }
      slots.push_back({false, owned_objs.size()});
      owned_objs.push_back(std::move(*parsed));
    }
  }

  std::vector<lw::static_operand> operands;
  operands.reserve(slots.size());
  for (const auto& s : slots) {
    if (s.is_ar) operands.emplace_back(std::cref(owned_ars[s.idx]));
    else operands.emplace_back(std::cref(owned_objs[s.idx]));
  }

  std::vector<std::string> undef_seeds = extra_undef;
  if (!opts.no_entry && !opts.entry.empty()) undef_seeds.push_back(opts.entry);
  for (const auto& e : opts.exports) undef_seeds.push_back(e);

  auto selected = lw::select_archive_members(operands, undef_seeds);
  if (!selected) { std::cerr << "select_archive_members failed: " << selected.error() << "\n"; return 1; }
  opts.direct_object_count = owned_objs.size();

  auto linked = lw::link(*selected, opts);
  if (!linked) { std::cerr << "link failed: " << linked.error() << "\n"; return 1; }

  if (!write_file_bytes(out_path, *linked)) {
    std::cerr << "cannot write output file '" << out_path.native() << "'\n";
    return 1;
  }
  return 0;
}

int run_cli_make_archive(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "usage: unit_wasm_link --make-archive <out.a> <m1.o> ...\n";
    return 1;
  }
  const std::filesystem::path out_path = argv[2];
  std::vector<std::string> names;
  std::vector<std::string> contents;
  for (int i = 3; i < argc; ++i) {
    auto data = read_file_str(argv[i]);
    if (!data) { std::cerr << data.error() << "\n"; return 1; }
    names.push_back(std::filesystem::path(argv[i]).filename().native());
    contents.push_back(std::move(*data));
  }
  std::vector<ycxx::obj::archive::member_input> mems;
  mems.reserve(names.size());
  for (std::size_t i = 0; i < names.size(); ++i) mems.push_back({names[i], contents[i]});
  auto ar = ycxx::obj::archive::write(mems);
  if (!ar) { std::cerr << "archive::write failed: " << ar.error() << "\n"; return 1; }
  std::ofstream f(out_path, std::ios::binary | std::ios::trunc);
  if (!f) { std::cerr << "cannot write '" << out_path.native() << "'\n"; return 1; }
  f.write(ar->data(), static_cast<std::streamsize>(ar->size()));
  return f ? 0 : 1;
}

int emit_hardening_oracle_objs(const std::filesystem::path& dir) {
  using namespace ow::symbol_flags;
  auto write_obj = [&](const std::string& fname, const ycxx::obj::object& o) -> bool {
    auto b = ow::write_object(o);
    if (!b) {
      std::cerr << "emit " << fname << " error: " << b.error() << "\n";
      return false;
    }
    return write_file_bytes(dir / fname, *b);
  };

  auto make_passive_obj = [](std::string name, std::string fn_name, bool two_active, std::uint8_t val,
                             std::uint32_t dst_addr) {
    ow::module m;
    m.types.push_back({{}, {ow::val_type::i32()}});
    m.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
    const std::uint32_t pas_idx = two_active ? 2u : 1u;
    m.functions = {0};
    bytes body = {0x41};
    ow::append_sleb32(body, static_cast<std::int32_t>(dst_addr));
    body.insert(body.end(), {0x41, 0, 0x41, 4, 0xFC, 8});
    ow::append_uleb32(body, pas_idx);
    body.push_back(0);
    body.push_back(0xFC);
    body.push_back(9);
    ow::append_uleb32(body, pas_idx);
    body.push_back(0x41);
    ow::append_sleb32(body, static_cast<std::int32_t>(dst_addr));
    body.insert(body.end(), {0x28, 0x02, 0x00, 0x0B});
    m.code.push_back({{}, std::move(body)});
    m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {1, 2, 3, 4}});
    if (two_active) m.data.push_back({ow::data_mode::active_mem0, 0, i32_const_expr(0), {5, 6, 7, 8}});
    m.data.push_back({ow::data_mode::passive, 0, {}, {val, 0, 0, 0}});
    m.data_count = static_cast<std::uint32_t>(m.data.size());
    m.linking.emplace();
    if (two_active) {
      m.linking->segments = {
          {".rodata.r", 2, ow::segment_flags::retain},
          {".data.d", 2, ow::segment_flags::retain},
          {".data.pas", 2, 0},
      };
    } else {
      m.linking->segments = {{".data.a", 2, ow::segment_flags::retain}, {".data.pas", 2, 0}};
    }
    m.linking->symbols = {{ow::symbol_kind::function, binding_global | exported, std::move(fn_name), 0, 0, 0, 0, 0}};
    m.target_features = std::vector<ow::target_feature>{{ow::feature_prefix::used, "bulk-memory"}};
    return make_obj(std::move(name), false, std::move(m));
  };

  if (!write_obj("pas_single.o", make_passive_obj("pas_single.o", "run_single", true, 42, 16))) return 1;
  if (!write_obj("pas_a.o", make_passive_obj("pas_a.o", "run_a", false, 11, 16))) return 1;
  if (!write_obj("pas_b.o", make_passive_obj("pas_b.o", "run_b", false, 22, 24))) return 1;

  // Cross-object defined global init_expr: A defines ga = 30, B defines gb = global.get(ga) and run_b() -> gb + 5.
  ow::module ma;
  ma.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
  ma.globals.push_back({{ow::val_type::i32(), false}, i32_const_expr(30)});
  ma.linking.emplace();
  ma.linking->symbols = {{ow::symbol_kind::global, binding_global, "ga", 0, 0, 0, 0, 0}};
  if (!write_obj("glob_a.o", make_obj("glob_a.o", false, std::move(ma)))) return 1;

  ow::module mb;
  mb.types.push_back({{}, {ow::val_type::i32()}});
  mb.imports.push_back({"env", "__linear_memory", ow::external_kind::memory, 0, {}, ow::limits::make_32(0), {}, {}});
  mb.imports.push_back({"env", "ga", ow::external_kind::global, 0, {}, {}, {ow::val_type::i32(), false}, {}});
  mb.globals.push_back({{ow::val_type::i32(), false}, {0x23, 0x00, 0x0B}});  // global 1: gb = global.get(ga)
  mb.functions = {0};
  bytes fn_b = {0x23};  // global.get gb
  ow::append_uleb32_padded5(fn_b, 1);
  fn_b.insert(fn_b.end(), {0x41, 5, 0x6A, 0x0B});
  mb.code.push_back({{}, std::move(fn_b)});
  mb.linking.emplace();
  mb.linking->symbols = {
      {ow::symbol_kind::global, binding_global | undefined, "", 0, 0, 0, 0, 0},
      {ow::symbol_kind::global, binding_global, "gb", 1, 0, 0, 0, 0},
      {ow::symbol_kind::function, binding_global | exported, "run_b", 0, 0, 0, 0, 0},
  };
  const auto slb = ow::compute_section_layout(mb);
  const auto clb = ow::compute_code_layout(mb);
  mb.relocs.push_back({"CODE", *slb.code, {{ow::reloc_type::global_index_leb, clb[0].expr_offset + 1, 1, 0}},
                       ow::section_slot::after_linking});
  if (!write_obj("glob_b.o", make_obj("glob_b.o", false, std::move(mb)))) return 1;

  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 2) {
    const std::string_view mode(argv[1]);
    if (mode == "--link") return run_cli_link(argc, argv);
    if (mode == "--emit-ycxx-obj" && argc >= 3) return emit_ycxx_bidirectional_objs(argv[2]);
    if (mode == "--emit-hardening-objs" && argc >= 3) return emit_hardening_oracle_objs(argv[2]);
    if (mode == "--make-archive") return run_cli_make_archive(argc, argv);
  }

  test_comdat();
  test_symbol_resolution();
  test_memory_layout();
  test_init_funcs();
  test_tables_32_and_64();
  test_archive_extraction();
  test_target_features_and_arch();
  test_all_27_relocations_and_padded_leb();
  test_modes_gc_and_determinism();
  test_hardening_regressions();

  return ycxx::unit::result("unit.wasm_link");
}
