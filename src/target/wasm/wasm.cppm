// WebAssembly (wasm32 and wasm64) structured-CFG code generation and relocatable .o assembly.
// Implementation units live in cfg.cpp, emit.cpp, and assemble.cpp to avoid BMI rebuild cascades.
export module ycxx.target.wasm;

import std;
import ycxx.annotations;
import ycxx.engine;
import ycxx.hash;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.obj;
import ycxx.obj.wasm;

export namespace ycxx::wasm {

enum class RelocKind : std::uint8_t {
  function_index_leb,  // direct `call` (5B ULEB) -> target function entity
  table_index_sleb,    // wasm32 function address (5B SLEB) -> target function entity
  table_index_sleb64,  // wasm64 function address (10B SLEB) -> target function entity
  memory_addr_sleb,    // wasm32 data address (5B SLEB) -> target data entity + addend
  memory_addr_sleb64,  // wasm64 data address (10B SLEB) -> target data entity + addend
  type_index_leb,      // `call_indirect` type index (5B ULEB) -> index into MachineCode::call_types
  table_number_leb,    // `call_indirect` table index (5B ULEB) -> env.__indirect_function_table
  global_index_leb,    // `global.get`/`global.set` (5B ULEB) -> env.__stack_pointer
};

// Expr-relative relocation record.
// For synthetic imports (`global_index_leb` -> env.__stack_pointer, `table_number_leb` ->
// env.__indirect_function_table) and `type_index_leb`, `target` is `ir::EntityId::none`.
struct CodeReloc {
  std::uint32_t offset = 0;
  RelocKind kind = RelocKind::function_index_leb;
  ir::EntityId target = ir::EntityId::none;
  std::int64_t addend = 0;
  std::uint32_t type_index = 0;  // index into MachineCode::call_types for type_index_leb
  bool operator==(const CodeReloc&) const = default;
};

// Direct callee Wasm signature observed at `Op::call` sites, used by `assemble` to declare
// imported function types accurately when a callee is undefined in this translation unit.
struct CalleeSig {
  ir::EntityId target = ir::EntityId::none;
  obj::wasm::func_type signature{};
  bool operator==(const CalleeSig&) const = default;
};

struct MachineCode {
  std::uint8_t pointer_bytes = 4;               // 4 (wasm32) or 8 (wasm64)
  obj::wasm::func_type signature{};             // this function's Wasm signature
  std::vector<obj::wasm::local_decl> locals;    // RLE non-parameter locals
  std::vector<std::uint8_t> expr;               // instruction bytes terminated by 0x0B (end)
  std::vector<CodeReloc> relocs;                // expr-relative relocations
  std::vector<obj::wasm::func_type> call_types; // deduplicated call_indirect signatures
  std::vector<CalleeSig> callee_sigs;           // deduplicated direct callee signatures
  bool uses_stack_pointer = false;              // touches env.__stack_pointer
  bool uses_indirect_table = false;             // uses call_indirect or function address
  bool uses_memory = false;                     // touches linear memory
  bool uses_bulk_memory = false;                // emits memory.copy / memory.fill
  std::vector<annotations::CodeOrigin> origins{};
  bool operator==(const MachineCode&) const = default;
};

static_assert(std::movable<MachineCode>);
static_assert(std::equality_comparable<MachineCode>);
static_assert(ycxx::fingerprintable<MachineCode>);
static_assert(ycxx::engine::serializable<MachineCode>);

enum class DataKind : std::uint8_t { cstring, rodata, data_const, data, bss, init_func };

struct DataReloc {
  std::uint64_t offset = 0;
  ir::EntityId target = ir::EntityId::none;
  std::int64_t addend = 0;
  bool function_target = false;  // true -> R_WASM_TABLE_INDEX_I32/I64; false -> R_WASM_MEMORY_ADDR_I32/I64
  bool operator==(const DataReloc&) const = default;
};

struct DataDef {
  ir::EntityId entity = ir::EntityId::none;
  DataKind kind = DataKind::data;
  std::vector<std::uint8_t> bytes;
  std::uint64_t size = 0;               // used for DataKind::bss
  std::uint32_t align = 1;
  std::vector<DataReloc> relocs;
  bool weak = false;
  std::string comdat_group{};           // optional explicit COMDAT group (defaults to symbol name when weak)
  std::uint32_t init_priority = 65535;  // used for DataKind::init_func
  bool operator==(const DataDef&) const = default;
};

struct Symbol {
  ir::EntityId entity = ir::EntityId::none;
  std::string name;
  obj::binding bind = obj::binding::global;
  bool weak_reference = false;
  std::optional<obj::wasm::func_type> signature = std::nullopt;  // optional signature for address-only extern funcs
  std::string export_name{};     // __attribute__((export_name("...")))
  std::string import_module{};   // __attribute__((import_module("...")))
  std::string import_name{};     // __attribute__((import_name("...")))
  bool no_strip = false;         // WASM_SYM_NO_STRIP
  bool operator==(const Symbol&) const = default;
};

struct CompiledFunction {
  ir::EntityId entity = ir::EntityId::none;
  MachineCode code;
  bool weak = false;
  std::string comdat_group{};           // optional explicit COMDAT group (defaults to symbol name when weak)
  std::vector<std::string> aliases{};   // e.g. C2/D2 base-object aliases or __main_void
  bool main_argc_argv_wrapper = false;  // emit 2-arg `main(i32, P) -> i32` forwarding thunk to 0-arg `__original_main`
};

struct FunctionDef {
  ir::EntityId entity = ir::EntityId::none;
  l2::Function body;
  bool weak = false;
  std::string comdat_group{};
  std::vector<std::string> aliases{};
  bool main_argc_argv_wrapper = false;
};

struct Unit {
  std::string name;
  std::vector<FunctionDef> functions;
  std::vector<DataDef> data;
  std::vector<Symbol> symbols;
};

struct CodegenError {
  ir::EntityId entity = ir::EntityId::none;
  std::string message;
};

// Compile one verified, legalized L2 function (pointer_bytes == 4 or 8) to Wasm MachineCode.
std::expected<MachineCode, std::string> compile_function(const l2::Function& body);

// Assemble compiled functions, static data, init_funcs, and symbols into a relocatable obj::object
// with obj::wasm::module populated (arch must be obj::target::wasm32 or obj::target::wasm64).
std::expected<obj::object, CodegenError> assemble(std::string name,
                                                  std::span<const CompiledFunction> functions,
                                                  std::span<const DataDef> data,
                                                  std::span<const Symbol> symbols,
                                                  obj::target arch = obj::target::wasm32);

// Convenience whole-unit driver (compile_function + assemble).
std::expected<obj::object, CodegenError> codegen(const Unit& unit, obj::target arch = obj::target::wasm32);

// Human-readable instruction/local summary for engine traces (`Optimized::show`).
std::string disassemble(const MachineCode& m, const std::function<std::string(ir::EntityId)>& name,
                        std::vector<annotations::RecordedSpan>* spans = nullptr);

}  // namespace ycxx::wasm

// Internal analysis interface shared between cfg.cpp and emit.cpp (not exported).
namespace ycxx::wasm::detail {

inline constexpr std::uint32_t invalid_index = ~std::uint32_t{0};

struct CfgAnalysis {
  std::uint32_t num_blocks = 0;
  std::vector<std::uint32_t> rpo;          // reachable block indices in reverse post-order (rpo[0] == 0)
  std::vector<std::uint32_t> rpo_index;    // block -> position in rpo (invalid_index if unreachable)
  std::vector<std::uint32_t> idom;         // block -> immediate dominator (idom[0] == 0)
  std::vector<std::vector<std::uint32_t>> dom_children;
  std::vector<bool> is_loop_header;
  std::vector<bool> is_merge;
  // For each loop header H, sorted list of blocks belonging to natural loop Loop(H).
  std::vector<std::vector<std::uint32_t>> loop_body;
  // For each reachable block b, merge children sorted ascending by rpo_index:
  // - inside_merges[b]: merge children inside Loop(b) (empty if !is_loop_header[b])
  // - outside_merges[b]: merge children outside Loop(b) (or all merge children if !is_loop_header[b])
  std::vector<std::vector<std::uint32_t>> inside_merges;
  std::vector<std::vector<std::uint32_t>> outside_merges;
  bool reducible = true;

  bool dominates(std::uint32_t a, std::uint32_t b) const noexcept;
  bool in_loop(std::uint32_t header, std::uint32_t block) const noexcept;
};

CfgAnalysis analyze_cfg(const l2::Function& f);

}  // namespace ycxx::wasm::detail
