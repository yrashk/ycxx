// WebAssembly 3.0 relocatable object model: core binary sections (including memory64 and table64),
// Tool Conventions linking v2 metadata, relocations (reloc.*), and target_features.
//
// Every type here is a reflection-friendly plain aggregate (or scoped enum) so `obj::object`
// satisfies `ycxx::fingerprintable` and `ycxx::engine::serializable` automatically.
export module ycxx.obj:wasm;

import std;

export namespace ycxx::obj::wasm {

inline constexpr std::uint32_t binary_version = 1;
inline constexpr std::uint32_t linking_version = 2;

// Standard WebAssembly section IDs (WebAssembly 3.0 Core Specification, binary module format).
enum class section_id : std::uint8_t {
  custom = 0,
  type = 1,
  import = 2,
  function = 3,
  table = 4,
  memory = 5,
  global = 6,
  export_sec = 7,
  start = 8,
  element = 9,
  code = 10,
  data = 11,
  data_count = 12,
  tag = 13,
};

// Placement slot for custom and relocation sections so section indices round-trip accurately.
enum class section_slot : std::uint8_t {
  before_type = 0,
  after_type = 1,
  after_import = 2,
  after_function = 3,
  after_table = 4,
  after_memory = 5,
  after_tag = 6,
  after_global = 7,
  after_export = 8,
  after_start = 9,
  after_element = 10,
  after_data_count = 11,
  after_code = 12,
  after_data = 13,         // between Data and "linking"
  after_linking = 14,      // between "linking" and primary "reloc.*" sections
  after_relocs = 15,       // after primary "reloc.*" sections, before late relocs
  after_late_relocs = 16,  // after late "reloc.*" sections, before "target_features" (e.g. "producers")
  after_features = 17,     // after "target_features"
};

// WebAssembly 3.0 value and reference type encodings.
enum class val_kind : std::uint8_t {
  i32 = 0x7F,
  i64 = 0x7E,
  f32 = 0x7D,
  f64 = 0x7C,
  v128 = 0x7B,
  // Shorthand nullable abstract reference types (single-byte encoding).
  noexn = 0x74,
  nofunc = 0x73,
  noextern = 0x72,
  none = 0x71,
  funcref = 0x70,
  externref = 0x6F,
  anyref = 0x6E,
  eqref = 0x6D,
  i31ref = 0x6C,
  structref = 0x6B,
  arrayref = 0x6A,
  exnref = 0x69,
  // Typed reference types: prefix byte followed by s33 heap type.
  ref_null = 0x63,
  ref = 0x64,
};

struct val_type {
  val_kind kind = val_kind::i32;
  // Used only when kind is ref_null or ref: negative for abstract heap types (-0x17..-0x0C),
  // non-negative for concrete type indices.
  std::int64_t heap_type = 0;

  static constexpr val_type i32() noexcept { return {val_kind::i32, 0}; }
  static constexpr val_type i64() noexcept { return {val_kind::i64, 0}; }
  static constexpr val_type f32() noexcept { return {val_kind::f32, 0}; }
  static constexpr val_type f64() noexcept { return {val_kind::f64, 0}; }
  static constexpr val_type v128() noexcept { return {val_kind::v128, 0}; }
  static constexpr val_type funcref() noexcept { return {val_kind::funcref, 0}; }
  static constexpr val_type externref() noexcept { return {val_kind::externref, 0}; }
  static constexpr val_type ref_null(std::int64_t ht) noexcept { return {val_kind::ref_null, ht}; }
  static constexpr val_type ref(std::int64_t ht) noexcept { return {val_kind::ref, ht}; }

  constexpr bool is_ref() const noexcept {
    const auto b = static_cast<std::uint8_t>(kind);
    return (b >= 0x69 && b <= 0x74) || kind == val_kind::ref_null || kind == val_kind::ref;
  }
  constexpr bool operator==(const val_type&) const = default;
};

namespace limits_flags {
inline constexpr std::uint8_t has_max = 0x01;
inline constexpr std::uint8_t shared = 0x02;
inline constexpr std::uint8_t is_64 = 0x04;  // memory64 / table64
inline constexpr std::uint8_t valid_mask = 0x07;
}  // namespace limits_flags

struct limits {
  std::uint8_t flags = 0;
  std::uint64_t min = 0;
  std::optional<std::uint64_t> max = std::nullopt;

  static constexpr limits make_32(std::uint32_t min_val, std::optional<std::uint32_t> max_val = std::nullopt,
                                  bool is_shared = false) noexcept {
    std::uint8_t f = 0;
    if (max_val) f |= limits_flags::has_max;
    if (is_shared) f |= limits_flags::shared;
    return {f, min_val, max_val ? std::optional<std::uint64_t>{*max_val} : std::nullopt};
  }
  static constexpr limits make_64(std::uint64_t min_val, std::optional<std::uint64_t> max_val = std::nullopt,
                                  bool is_shared = false) noexcept {
    std::uint8_t f = limits_flags::is_64;
    if (max_val) f |= limits_flags::has_max;
    if (is_shared) f |= limits_flags::shared;
    return {f, min_val, max_val};
  }

  constexpr bool has_max() const noexcept { return (flags & limits_flags::has_max) != 0; }
  constexpr bool is_shared() const noexcept { return (flags & limits_flags::shared) != 0; }
  constexpr bool is_64() const noexcept { return (flags & limits_flags::is_64) != 0; }
  constexpr bool operator==(const limits&) const = default;
};

struct func_type {
  std::vector<val_type> params;
  std::vector<val_type> results;
  bool operator==(const func_type&) const = default;
};

struct table_type {
  val_type elem_type = val_type::funcref();
  limits lim{};
  // When present, encoded with Wasm 3.0 extended table syntax (0x40 0x00 elem_type lim init_expr).
  std::optional<std::vector<std::uint8_t>> init_expr = std::nullopt;
  bool operator==(const table_type&) const = default;
};

struct global_type {
  val_type type = val_type::i32();
  bool is_mutable = false;
  constexpr bool operator==(const global_type&) const = default;
};

struct tag_type {
  std::uint8_t attribute = 0;  // 0x00 = exception
  std::uint32_t type_index = 0;
  constexpr bool operator==(const tag_type&) const = default;
};

enum class external_kind : std::uint8_t {
  func = 0,
  table = 1,
  memory = 2,
  global = 3,
  tag = 4,
};

struct import_entry {
  std::string module_name;
  std::string field_name;
  external_kind kind = external_kind::func;
  std::uint32_t type_index = 0;  // func
  table_type table{};            // table (init_expr unused for imports)
  limits memory{};               // memory
  global_type global{};          // global
  tag_type tag{};                // tag
  bool operator==(const import_entry&) const = default;
};

struct global_entry {
  global_type type{};
  std::vector<std::uint8_t> init_expr;
  bool operator==(const global_entry&) const = default;
};

struct export_entry {
  std::string name;
  external_kind kind = external_kind::func;
  std::uint32_t index = 0;
  bool operator==(const export_entry&) const = default;
};

// Element segment supporting all 8 WebAssembly 2.0/3.0 flag forms (0..7).
struct element_segment {
  std::uint32_t flags = 0;
  std::uint32_t table_index = 0;                        // flags 2, 6
  std::vector<std::uint8_t> offset_expr;                // active: flags 0, 2, 4, 6
  std::uint8_t elem_kind = 0;                           // flags 1, 2, 3 (must be 0x00)
  val_type ref_type = val_type::funcref();              // flags 5, 6, 7
  std::vector<std::uint32_t> func_indices;              // flags 0..3
  std::vector<std::vector<std::uint8_t>> init_exprs;    // flags 4..7
  bool operator==(const element_segment&) const = default;
};

struct local_decl {
  std::uint32_t count = 0;
  val_type type = val_type::i32();
  constexpr bool operator==(const local_decl&) const = default;
};

struct code_body {
  std::vector<local_decl> locals;
  std::vector<std::uint8_t> expr;  // raw instruction bytes terminated by 0x0B (end)
  bool operator==(const code_body&) const = default;
};

enum class data_mode : std::uint32_t {
  active_mem0 = 0,
  passive = 1,
  active_mem = 2,
};

struct data_segment {
  data_mode mode = data_mode::active_mem0;
  std::uint32_t memory_index = 0;         // used when mode == active_mem
  std::vector<std::uint8_t> offset_expr;  // used when mode != passive
  std::vector<std::uint8_t> bytes;
  bool operator==(const data_segment&) const = default;
};

// Linking v2 subsections (WebAssembly Tool Conventions).
enum class linking_subsection_id : std::uint8_t {
  segment_info = 5,
  init_funcs = 6,
  comdat_info = 7,
  symbol_table = 8,
  target_arch = 9,
};

namespace segment_flags {
inline constexpr std::uint32_t strings = 0x01;
inline constexpr std::uint32_t tls = 0x02;
inline constexpr std::uint32_t retain = 0x04;
}  // namespace segment_flags

struct segment_info {
  std::string name;
  std::uint32_t alignment_log2 = 0;
  std::uint32_t flags = 0;
  bool operator==(const segment_info&) const = default;
};

struct init_func {
  std::uint32_t priority = 65535;
  std::uint32_t symbol_index = 0;
  constexpr bool operator==(const init_func&) const = default;
};

enum class comdat_kind : std::uint8_t {
  data = 0,
  function = 1,
  global = 2,
  event = 3,
  table = 4,
  section = 5,
};

struct comdat_symbol {
  comdat_kind kind = comdat_kind::function;
  std::uint32_t index = 0;
  constexpr bool operator==(const comdat_symbol&) const = default;
};

struct comdat_info {
  std::string name;
  std::uint32_t flags = 0;
  std::vector<comdat_symbol> symbols;
  bool operator==(const comdat_info&) const = default;
};

enum class symbol_kind : std::uint8_t {
  function = 0,
  data = 1,
  global = 2,
  section = 3,
  event = 4,
  table = 5,
};

namespace symbol_flags {
inline constexpr std::uint32_t binding_mask = 0x0003;
inline constexpr std::uint32_t binding_global = 0x0000;
inline constexpr std::uint32_t binding_weak = 0x0001;
inline constexpr std::uint32_t binding_local = 0x0002;
inline constexpr std::uint32_t binding_common = 0x0003;
inline constexpr std::uint32_t visibility_hidden = 0x0004;
inline constexpr std::uint32_t undefined = 0x0010;
inline constexpr std::uint32_t exported = 0x0020;
inline constexpr std::uint32_t explicit_name = 0x0040;
inline constexpr std::uint32_t no_strip = 0x0080;
inline constexpr std::uint32_t tls = 0x0100;
inline constexpr std::uint32_t absolute = 0x0200;
}  // namespace symbol_flags

struct symbol_info {
  symbol_kind kind = symbol_kind::function;
  std::uint32_t flags = 0;
  std::string name;
  // Wasm index for function/global/event/table, or section_index for section.
  std::uint32_t index = 0;
  // Data symbol fields (defined non-common, including absolute).
  std::uint32_t segment = 0;
  std::uint32_t offset = 0;
  std::uint32_t size = 0;
  // Data symbol alignment (log2) when binding == binding_common.
  std::uint8_t common_alignment_log2 = 0;

  constexpr std::uint32_t binding() const noexcept { return flags & symbol_flags::binding_mask; }
  constexpr bool is_undefined() const noexcept { return (flags & symbol_flags::undefined) != 0; }
  constexpr bool is_local() const noexcept { return binding() == symbol_flags::binding_local; }
  constexpr bool is_weak() const noexcept { return binding() == symbol_flags::binding_weak; }
  constexpr bool is_common() const noexcept { return binding() == symbol_flags::binding_common; }
  constexpr bool is_hidden() const noexcept { return (flags & symbol_flags::visibility_hidden) != 0; }
  constexpr bool is_exported() const noexcept { return (flags & symbol_flags::exported) != 0; }
  constexpr bool has_explicit_name() const noexcept { return (flags & symbol_flags::explicit_name) != 0; }
  constexpr bool is_no_strip() const noexcept { return (flags & symbol_flags::no_strip) != 0; }
  constexpr bool is_tls() const noexcept { return (flags & symbol_flags::tls) != 0; }
  constexpr bool is_absolute() const noexcept { return (flags & symbol_flags::absolute) != 0; }

  bool operator==(const symbol_info&) const = default;
};

struct raw_subsection {
  std::uint8_t type = 0;
  std::vector<std::uint8_t> payload;
  bool operator==(const raw_subsection&) const = default;
};

struct linking_info {
  std::uint32_t version = linking_version;
  std::vector<segment_info> segments;
  std::vector<symbol_info> symbols;
  std::vector<init_func> init_funcs;
  std::vector<comdat_info> comdats;
  std::optional<std::string> target_arch = std::nullopt;
  std::vector<raw_subsection> extra_subsections;
  bool operator==(const linking_info&) const = default;
};

// All 27 WebAssembly Tool Conventions relocation types (0..26).
enum class reloc_type : std::uint8_t {
  function_index_leb = 0,
  table_index_sleb = 1,
  table_index_i32 = 2,
  memory_addr_leb = 3,
  memory_addr_sleb = 4,
  memory_addr_i32 = 5,
  type_index_leb = 6,
  global_index_leb = 7,
  function_offset_i32 = 8,
  section_offset_i32 = 9,
  event_index_leb = 10,
  memory_addr_rel_sleb = 11,
  table_index_rel_sleb = 12,
  global_index_i32 = 13,
  memory_addr_leb64 = 14,
  memory_addr_sleb64 = 15,
  memory_addr_i64 = 16,
  memory_addr_rel_sleb64 = 17,
  table_index_sleb64 = 18,
  table_index_i64 = 19,
  table_number_leb = 20,
  memory_addr_tls_sleb = 21,
  function_offset_i64 = 22,
  memory_addr_locrel_i32 = 23,
  table_index_rel_sleb64 = 24,
  memory_addr_tls_sleb64 = 25,
  function_index_i32 = 26,
};

inline constexpr std::uint8_t max_reloc_type = static_cast<std::uint8_t>(reloc_type::function_index_i32);

constexpr bool has_addend(reloc_type type) noexcept {
  switch (type) {
    case reloc_type::memory_addr_leb:
    case reloc_type::memory_addr_sleb:
    case reloc_type::memory_addr_i32:
    case reloc_type::function_offset_i32:
    case reloc_type::section_offset_i32:
    case reloc_type::memory_addr_rel_sleb:
    case reloc_type::memory_addr_leb64:
    case reloc_type::memory_addr_sleb64:
    case reloc_type::memory_addr_i64:
    case reloc_type::memory_addr_rel_sleb64:
    case reloc_type::memory_addr_tls_sleb:
    case reloc_type::function_offset_i64:
    case reloc_type::memory_addr_locrel_i32:
    case reloc_type::memory_addr_tls_sleb64: return true;
    default: return false;
  }
}

constexpr bool is_reloc_64(reloc_type type) noexcept {
  switch (type) {
    case reloc_type::memory_addr_leb64:
    case reloc_type::memory_addr_sleb64:
    case reloc_type::memory_addr_i64:
    case reloc_type::memory_addr_rel_sleb64:
    case reloc_type::table_index_sleb64:
    case reloc_type::table_index_i64:
    case reloc_type::function_offset_i64:
    case reloc_type::table_index_rel_sleb64:
    case reloc_type::memory_addr_tls_sleb64: return true;
    default: return false;
  }
}

constexpr std::uint32_t reloc_patch_width(reloc_type type) noexcept {
  switch (type) {
    case reloc_type::table_index_i32:
    case reloc_type::memory_addr_i32:
    case reloc_type::function_offset_i32:
    case reloc_type::section_offset_i32:
    case reloc_type::global_index_i32:
    case reloc_type::memory_addr_locrel_i32:
    case reloc_type::function_index_i32: return 4;
    case reloc_type::memory_addr_i64:
    case reloc_type::table_index_i64:
    case reloc_type::function_offset_i64: return 8;
    case reloc_type::memory_addr_leb64:
    case reloc_type::memory_addr_sleb64:
    case reloc_type::memory_addr_rel_sleb64:
    case reloc_type::table_index_sleb64:
    case reloc_type::table_index_rel_sleb64:
    case reloc_type::memory_addr_tls_sleb64: return 10;
    default: return 5;
  }
}

struct relocation {
  reloc_type type = reloc_type::function_index_leb;
  std::uint32_t offset = 0;
  std::uint32_t index = 0;  // symbol index (or type index for type_index_leb)
  std::int64_t addend = 0;
  constexpr bool operator==(const relocation&) const = default;
};

struct reloc_section {
  std::string name;  // suffix after "reloc." (e.g. "CODE", "DATA", ".debug_info")
  std::uint32_t target_section_index = 0;
  std::vector<relocation> entries;
  section_slot slot = section_slot::after_linking;
  std::uint32_t order = 0;  // 0 = canonical slot order; >0 = explicit relative order
  bool operator==(const reloc_section&) const = default;
};

enum class feature_prefix : std::uint8_t {
  used = 0x2B,        // '+'
  disallowed = 0x2D,  // '-'
};

struct target_feature {
  feature_prefix prefix = feature_prefix::used;
  std::string name;
  bool operator==(const target_feature&) const = default;
};

struct custom_section {
  std::string name;
  std::vector<std::uint8_t> payload;
  section_slot slot = section_slot::after_relocs;
  std::uint32_t order = 0;  // 0 = canonical slot order; >0 = explicit relative order
  bool operator==(const custom_section&) const = default;
};

// Complete in-memory WebAssembly 3.0 module / relocatable object representation.
struct module {
  std::vector<func_type> types;
  std::vector<import_entry> imports;
  std::vector<std::uint32_t> functions;  // type indices, 1:1 with `code`
  std::vector<table_type> tables;
  std::vector<limits> memories;
  std::vector<tag_type> tags;
  std::vector<global_entry> globals;
  std::vector<export_entry> exports;
  std::optional<std::uint32_t> start_func = std::nullopt;
  std::vector<element_segment> elements;
  std::optional<std::uint32_t> data_count = std::nullopt;
  std::vector<code_body> code;
  std::vector<data_segment> data;
  std::optional<linking_info> linking = std::nullopt;
  std::vector<reloc_section> relocs;
  std::optional<std::vector<target_feature>> target_features = std::nullopt;
  std::vector<custom_section> custom_sections;
  // Bitmask (1u << section_id) for standard vector sections explicitly present with 0 entries.
  std::uint16_t explicit_empty_standard_mask = 0;
  section_slot target_features_slot = section_slot::after_late_relocs;
  std::uint32_t target_features_order = 0;

  bool has_wasm64_features() const noexcept {
    for (const auto& imp : imports) {
      if (imp.kind == external_kind::memory && imp.memory.is_64()) return true;
      if (imp.kind == external_kind::table && imp.table.lim.is_64()) return true;
    }
    for (const auto& mem : memories)
      if (mem.is_64()) return true;
    for (const auto& tab : tables)
      if (tab.lim.is_64()) return true;
    if (target_features) {
      for (const auto& feat : *target_features)
        if (feat.prefix == feature_prefix::used && feat.name == "memory64") return true;
    }
    for (const auto& sec : relocs) {
      for (const auto& r : sec.entries)
        if (is_reloc_64(r.type)) return true;
    }
    return false;
  }

  bool is_wasm64() const noexcept {
    return (linking && linking->target_arch && *linking->target_arch == "wasm64") || has_wasm64_features();
  }

  bool operator==(const module&) const = default;
};

}  // namespace ycxx::obj::wasm
