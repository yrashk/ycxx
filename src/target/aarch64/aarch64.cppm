// ycxx's AArch64 back end (optimization design §5, §10; #28): the target description as data
// (isa.cppm's forms and encodings, aarch64.patterns, abi.cppm's register classes and calling
// convention), maximal-munch selection to L3, stack-slot allocation, and emission into the
// in-memory object file (`ycxx.obj`) that the Mach-O writer and ycxx's linker read.
//
// `compile_function` is level 0 of `optimized(unit, …)`, one function's machine code; `assemble`
// puts functions and data into an object in the order its caller gives (the pipeline's `tu` query:
// definition order, query-engine design §A5.3). `codegen(unit)` does both, in entity-id order.
export module ycxx.target.aarch64;

export import :isa;
export import :abi;
export import :mir;
export import :patterns;
export import :select;
export import :emit;

import std;
import ycxx.annotations;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.obj;
import ycxx.obj.macho;

namespace ycxx::aarch64 {

// cstring: NUL-terminated string literals; rodata: read-only without pointers; data_const: read-only
// after load (holds pointers the loader adjusts); data: writable; bss: writable, zero.
// `init_func` is a pointer in the list of functions run before `main` ([basic.start.dynamic]).
export enum class DataKind : std::uint8_t { cstring, rodata, data_const, data, bss, init_func };

// A pointer inside a variable's initial bytes: the address of `target` plus `addend`, at `offset`.
export struct DataReloc {
  std::uint64_t offset = 0;
  ir::EntityId target{};
  std::int64_t addend = 0;
  bool function_target = false;  // true for function pointers / init_func slots (Wasm TABLE_INDEX)
};

// A namespace-scope variable or a string literal with its constant initializer, as constant
// evaluation produced it. A `bss` variable has only a size.
export struct DataDef {
  ir::EntityId entity{};
  DataKind kind = DataKind::data;
  std::vector<std::uint8_t> bytes;
  std::uint64_t size = 0;  // bss
  std::uint32_t align = 1;
  std::vector<DataReloc> relocs;
  bool weak = false;
};

export struct FunctionDef {
  ir::EntityId entity{};
  l2::Function body;
};

// The linkage name and binding of every entity the unit defines or refers to.
export struct Symbol {
  ir::EntityId entity{};
  std::string name;  // as the object file spells it ("_main")
  obj::binding bind = obj::binding::global;
  bool weak_reference = false;  // used by the ELF assembler for an undefined symbol
};

export struct Unit {
  std::string name;  // the object's name, for diagnostics
  std::vector<FunctionDef> functions;
  std::vector<DataDef> data;
  std::vector<Symbol> symbols;
};

export struct CodegenError {
  ir::EntityId entity{};
  std::string message;
};

// One function's machine code, apart from any object (the value of `optimized(unit, …, level 0)`):
// its bytes, which start 4-byte aligned, and their relocations, each naming its target by an index
// into `targets`, in order of first use, and the emitted changes in the frame rules.
export struct MachineCode {
  std::vector<std::uint8_t> bytes;
  std::vector<obj::reloc> relocs;
  std::vector<ir::EntityId> targets;
  std::vector<FrameRow> frame_rows;
  std::optional<CleanupSite> cleanup;
  std::vector<CallSite> calls;  // every BL and BLR, with its landing pad
  // The L2 function's handler chains and type table (`l2::Function`, #2454).
  std::vector<std::vector<std::int32_t>> handler_chains{};
  std::vector<ir::EntityId> type_table{};
  std::vector<annotations::CodeOrigin> origins{};
};

// Assembly text of a function's code, for reading (the engine trace, #245): one line per word,
// `offset:  word  mnemonic operands`, decoded with the form table the encoder uses, so it shows
// exactly the forms code generation emits. A relocated operand is the target's `name`; a branch
// shows its destination's offset. A word no form matches is `.word`.
export std::string disassemble(const MachineCode& m, const std::function<std::string(ir::EntityId)>& name,
                               std::vector<annotations::RecordedSpan>* spans = nullptr);

// Selection, slot allocation and emission of one function. `defined` lists the entities whose
// addresses are formed directly, sorted by handle (`select`).
export std::expected<MachineCode, std::string> compile_function(const l2::Function& body, std::span<const ir::EntityId> defined,
                                                                const CallingConvention& cc = apple_arm64);

// The object of compiled functions and data, in the order given: defined symbols first, functions
// then data, then undefined ones in order of first use (query-engine design §A5.3).
//
// A Mach-O object describes the frames of the functions marked `cleanup_free_unwind` and of those
// with landing pads, cleanups' and handlers', one LSDA call-site row each; of the `FrameUnwind`
// values it reads only `terminates`, which leaves the other calls without rows (#1930). An AArch64
// Linux object
// (`arch`) lists its initializers in `.init_array` and describes frames in `.eh_frame` by each
// function's `FrameUnwind` (#1991), with its landing pads in an LSDA in `.gcc_except_table`.
//
// How an exception, or a forced unwind (`pthread_exit`), meets an ELF frame where no landing pad
// takes it:
//   - `through`: it leaves the frame, which has nothing to destroy there or was compiled without
//     exceptions;
//   - `terminates`: the function is noexcept, so the personality calls std::terminate, as for
//     GCC's code ([except.spec]/5): an LSDA has rows for the landing pads only;
//   - `undescribed`: the frame may hold objects the landing pads do not destroy (a constructor's
//     subobjects, a partly built aggregate). A function that makes calls gets no FDE, as on
//     x86-64 Linux: the unwinder finds no frame there, so an exception terminates in __cxa_throw
//     and a forced unwind ends the thread at this frame. One without calls gets a plain FDE.
export enum class FrameUnwind : std::uint8_t { through, terminates, undescribed };

export struct CompiledFunction {
  ir::EntityId entity{};
  MachineCode code;
  bool cleanup_free_unwind = false;
  bool weak = false;
  FrameUnwind unwind = FrameUnwind::through;  // ELF
  bool catch_int = false;  // ELF: its handler catches `int`; otherwise it is a catch (...)
};
export std::expected<obj::object, CodegenError> assemble(std::string name, std::span<const CompiledFunction> functions,
                                                         std::span<const DataDef> data, std::span<const Symbol> symbols,
                                                         obj::target arch = obj::target::aarch64_macos);

// An entity among an object's definitions that is there twice. Its references could name only one of
// them, so both object formats refuse it. Different entities may share a spelling: an asm label's
// (#694) or a local symbol's.
export std::optional<CodegenError> repeated_definition(std::vector<ir::EntityId> defined);

// The whole unit, functions and variables in entity-id order.
export std::expected<obj::object, CodegenError> codegen(const Unit& unit, const CallingConvention& cc = apple_arm64,
                                                        obj::target arch = obj::target::aarch64_macos);

}  // namespace ycxx::aarch64

namespace ycxx::aarch64 {

std::expected<MachineCode, std::string> compile_function(const l2::Function& body, std::span<const ir::EntityId> defined,
                                                         const CallingConvention& cc) {
  if (std::ranges::contains(body.values, l2::Type::i128, &l2::Value::type))
    return std::unexpected("an i128 value was not legalized");
  auto m = select(body, defined, cc);
  if (!m) return std::unexpected(m.error());
  allocate_slots(*m, cc);
  MachineCode out;
  obj::section text = obj::section::standard(obj::standard_section::text);
  auto target = [&](ir::EntityId e) -> std::uint32_t {
    for (std::uint32_t i = 0; i < out.targets.size(); ++i)
      if (out.targets[i] == e) return i;
    out.targets.push_back(e);
    return static_cast<std::uint32_t>(out.targets.size() - 1);
  };
  auto e = emit(*m, text, target, cc);
  if (!e) return std::unexpected(e.error());
  out.bytes = std::move(text.bytes);
  out.relocs = std::move(text.relocs);
  out.frame_rows = std::move(e->frame_rows);
  out.cleanup = e->cleanup;
  out.calls = std::move(e->calls);
  out.handler_chains = body.handler_chains;
  out.type_table = body.type_table;
  out.origins = std::move(e->origins);
  return out;
}

namespace {

struct EhFrameCies {
  std::optional<std::uint32_t> ordinary, cleanup;
};

struct EhFrameFields {
  std::uint32_t pc;
  std::optional<std::uint32_t> lsda;
};

// DWARF §6.4 and the AArch64 DWARF register mapping.
constexpr std::uint8_t dwarf_fp = 29, dwarf_lr = 30, dwarf_sp = 31;
constexpr std::uint8_t def_cfa = 0x0c, same_value = 0x08, offset = 0x80, restore = 0xc0;
constexpr std::uint8_t pcrel_absptr = 0x10;

std::expected<std::uint32_t, std::string> append_cie(obj::section& section, bool cleanup,
                                                      std::optional<std::uint32_t> personality) {
  obj::macho::byte_writer record;
  record.u32(0);  // length
  record.u32(0);  // CIE ID
  record.u8(1);   // version
  record.raw(cleanup ? "zPLR" : "zR");
  record.u8(0);
  record.u8(1);     // code alignment
  record.u8(0x78);  // data alignment -8
  record.u8(dwarf_lr);
  record.u8(cleanup ? 7 : 1);  // augmentation length
  std::optional<std::size_t> field;
  if (cleanup) {
    if (!personality) return std::unexpected("a hosted cleanup needs a personality symbol");
    record.u8(0x9b);  // indirect PC-relative sdata4
    field = section.bytes.size() + record.size();
    record.u32(0);
    record.u8(pcrel_absptr);  // LSDA encoding
  }
  record.u8(pcrel_absptr);  // FDE initial-location encoding
  constexpr std::uint8_t entry[]{def_cfa, dwarf_sp, 0, same_value, dwarf_fp, same_value, dwarf_lr};
  record.raw(entry);
  record.align(8);
  const auto start = section.bytes.size();
  if (!std::in_range<std::int32_t>(start + record.size()))
    return std::unexpected("the unwind section exceeds the Mach-O relocation offset limit");
  obj::macho::store32(record.bytes, 0, static_cast<std::uint32_t>(record.size() - 4));
  section.emit(record.bytes);
  if (field) section.relocate(obj::reloc_kind::got_rel32, *personality, 0, static_cast<std::uint32_t>(*field));
  return static_cast<std::uint32_t>(start);
}

// The frame record's rules from each row on (DWARF §6.4.2): the CFA is sp + 0 at entry and after
// the epilogue, sp + 16 once the record is pushed and x29 + 16 once x29 points at it; the
// caller's x29 and the return address are at CFA - 16 and CFA - 8 in between (AAPCS64 §6.4.6).
std::expected<void, std::string> append_rows(obj::macho::byte_writer& fde, const MachineCode& code) {
  std::uint32_t previous = 0;
  for (const auto& row : code.frame_rows) {
    if (row.offset <= previous || row.offset >= code.bytes.size() || row.offset % 4 != 0)
      return std::unexpected("an unwind row is outside the function's instruction range");
    const auto advance = row.offset - previous;
    if (advance <= 0x3f) {
      fde.u8(0x40 | static_cast<std::uint8_t>(advance));  // DW_CFA_advance_loc
    } else if (advance <= 0xff) {
      fde.u8(0x02);
      fde.u8(static_cast<std::uint8_t>(advance));
    } else if (advance <= 0xffff) {
      fde.u8(0x03);
      fde.u16(static_cast<std::uint16_t>(advance));
    } else {
      fde.u8(0x04);
      fde.u32(advance);
    }
    fde.u8(def_cfa);
    fde.u8(row.state == FrameState::frame_pointer ? dwarf_fp : dwarf_sp);
    if (row.state == FrameState::entry) {
      fde.u8(0);
      fde.u8(restore | dwarf_fp);
      fde.u8(restore | dwarf_lr);
    } else {
      fde.u8(16);
      fde.u8(offset | dwarf_fp);
      fde.u8(2);  // FP is at CFA - 16
      fde.u8(offset | dwarf_lr);
      fde.u8(1);  // LR is at CFA - 8
    }
    previous = row.offset;
  }
  return {};
}

bool frame_record(const MachineCode& code) {
  return code.bytes.size() % 4 == 0 && code.frame_rows.size() >= 2 && code.frame_rows[0].offset == 4 &&
         code.frame_rows[0].state == FrameState::saved_pair && code.frame_rows[1].offset == 8 &&
         code.frame_rows[1].state == FrameState::frame_pointer;
}

// Whether a Mach-O function has landing pads: the single hosted cleanup's, or local cleanups'
// (#1930). Its FDE then points at an LSDA.
bool macho_landing_pads(const MachineCode& code) {
  return code.cleanup || std::ranges::any_of(code.calls, [](const CallSite& c) { return c.landing.has_value(); });
}

std::expected<EhFrameFields, std::string> append_eh_frame(obj::section& section, EhFrameCies& cies,
                                                          const MachineCode& code,
                                                          std::optional<std::uint32_t> personality) {
  if (!frame_record(code)) return std::unexpected("hosted unwind requires an Apple frame record");

  const bool cleanup = macho_landing_pads(code);
  auto& cie = cleanup ? cies.cleanup : cies.ordinary;
  if (!cie) {
    auto appended = append_cie(section, cleanup, personality);
    if (!appended) return std::unexpected(appended.error());
    cie = *appended;
  }
  obj::macho::byte_writer fde;
  const auto start = section.bytes.size();
  constexpr std::size_t fde_header = 4 + 4 + 8 + 8 + 1;  // through the augmentation length
  if (!std::in_range<std::int32_t>(start + fde_header + (cleanup ? 8 : 0)))
    return std::unexpected("the unwind section exceeds the Mach-O relocation offset limit");
  EhFrameFields fields{static_cast<std::uint32_t>(start + 8), std::nullopt};
  fde.u32(0);  // record length, filled after emission
  fde.u32(static_cast<std::uint32_t>(start + 4 - *cie));
  fde.u64(0);  // PC-relative initial location, relocated by the caller
  fde.u64(code.bytes.size());
  fde.u8(cleanup ? 8 : 0);
  if (cleanup) {
    fields.lsda = static_cast<std::uint32_t>(start + fde.size());
    fde.u64(0);  // PC-relative LSDA pointer, relocated by the caller
  }
  if (auto rows = append_rows(fde, code); !rows) return std::unexpected(rows.error());
  fde.align(8);  // zero padding is DW_CFA_nop
  if (!std::in_range<std::int32_t>(start + fde.size()))
    return std::unexpected("the unwind section exceeds the Mach-O relocation offset limit");
  obj::macho::store32(fde.bytes, 0, static_cast<std::uint32_t>(fde.size() - 4));
  section.emit(fde.bytes);
  return fields;
}

// DWARF pointer encodings (LSB §10.5.1.1).
constexpr std::uint8_t pcrel_sdata4 = 0x1b, indirect_pcrel_sdata4 = 0x9b;

// A Mach-O function's LSDA and where its type entries are, by offset in it: each names a class's
// `type_info`, or `_ZTIi` (none) for a hosted catch (int).
struct MachoLsda {
  std::vector<std::uint8_t> bytes;
  std::vector<std::pair<std::uint32_t, std::optional<ir::EntityId>>> types;
};

// A Mach-O function's LSDA (Itanium C++ ABI §2.5, the `__gcc_except_tab` format the personality
// reads): LPStart omitted (the function's start) and ULEB128 call-site rows in order. Each call
// with a landing pad, a BL or a BLR, has a row of its own (#1930): action zero for a cleanup, else
// its handler chain's first action record, as in `chained_lsda`, or the hosted handler's one.
// Unless the frame terminates an exception, the gaps between them have rows with no landing pad,
// so an exception from any other call leaves the frame; in a terminating frame they have none, so
// the personality calls std::terminate ([except.spec]/5). A type table follows the action records:
// filter k's entry is the 4-byte word 4k bytes before the end, the GOT-relative address of its
// `type_info` (DW_EH_PE_indirect | pcrel | sdata4, ARM64_RELOC_POINTER_TO_GOT), or zero for
// catch (...). One cleanup encodes as the single hosted cleanup's table did (#663).
std::expected<MachoLsda, std::string> macho_lsda(const CompiledFunction& f) {
  const MachineCode& code = f.code;
  const auto size = code.bytes.size();
  std::vector<std::uint8_t> actions;
  std::vector<std::size_t> chain_at;  // each chain's first record, in `actions`
  for (const auto& chain : code.handler_chains) {
    if (chain.empty()) return std::unexpected("an empty handler chain");
    chain_at.push_back(actions.size());
    for (std::size_t i = 0; i < chain.size(); ++i) {
      if (chain[i] < 0 || std::size_t(chain[i]) > code.type_table.size())
        return std::unexpected("a handler filter names no type table entry");
      for (std::int64_t value = chain[i];;) {  // SLEB128
        const auto part = static_cast<std::uint8_t>(value & 0x7f);
        value >>= 7;
        const bool done = (value == 0 && !(part & 0x40)) || (value == -1 && (part & 0x40));
        actions.push_back(part | (done ? 0 : 0x80));
        if (done) break;
      }
      actions.push_back(i + 1 < chain.size() ? 1 : 0);  // the next record starts after this byte
    }
  }
  struct Pad {
    std::uint32_t call, landing, action;
  };
  std::vector<Pad> pads;
  if (code.cleanup) {
    const auto [call, landing] = *code.cleanup;
    if (size < 4 || call > size - 4 || call % 4 || (obj::macho::load32(code.bytes, call) & 0xfc000000) != 0x94000000 ||
        !std::ranges::any_of(code.relocs, [&](const obj::reloc& r) {
          return r.kind == obj::reloc_kind::branch26 && r.offset == call;
        }))
      return std::unexpected("a hosted cleanup needs a relocated direct call and a distinct landing pad");
    pads.push_back({call, landing, 0});
  }
  std::size_t hosted_handlers = 0;
  for (const CallSite& c : code.calls) {
    if (!c.landing || (code.cleanup && c.call == code.cleanup->call)) continue;
    const auto word = c.call + 4 <= size ? obj::macho::load32(code.bytes, c.call) : 0;
    if (c.call % 4 || c.call + 4 > size || ((word & 0xfc000000) != 0x94000000 && (word & 0xfffffc1f) != 0xd63f0000))
      return std::unexpected("a call site is not a BL or BLR in the function");
    if (c.chain > chain_at.size() || (c.handler && !c.chain && !chain_at.empty()))
      return std::unexpected("a call site names no handler chain");
    hosted_handlers += c.handler && !c.chain;
    pads.push_back({c.call, *c.landing, c.chain ? static_cast<std::uint32_t>(chain_at[c.chain - 1] + 1) : c.handler ? 1u : 0u});
  }
  // A hosted int handler protects one call; the catch (...) clauses of try blocks share the one
  // action and its null type entry (#2184).
  if (f.catch_int && hosted_handlers != 1) return std::unexpected("a hosted int handler protects one call");
  if (hosted_handlers) actions = {1, 0};  // filter 1, no next
  std::ranges::sort(pads, {}, &Pad::call);
  for (std::size_t i = 0; i < pads.size(); ++i) {
    const auto [call, landing, action] = pads[i];
    if (landing % 4 || landing == 0 || landing >= size || landing == call)
      return std::unexpected("a landing pad is outside the function or on its own call");
    if (i && pads[i - 1].call == call) return std::unexpected("a call has two landing pads");
  }

  obj::macho::byte_writer sites;
  auto row = [&](std::size_t begin, std::size_t end, std::uint32_t pad, std::uint32_t action) {
    if (begin == end) return;
    sites.uleb(begin);
    sites.uleb(end - begin);
    sites.uleb(pad);
    sites.uleb(action);  // action zero with a landing pad is a cleanup
  };
  const bool through = f.unwind != FrameUnwind::terminates;
  std::size_t covered = 0;
  for (const auto [call, landing, action] : pads) {
    if (through) row(covered, call, 0, 0);
    row(call, call + 4, landing, action);
    covered = call + 4;
  }
  if (through) row(covered, size, 0, 0);

  MachoLsda out;
  obj::macho::byte_writer table;
  table.u8(0xff);  // omit LPStart, use the FDE's initial PC
  if (actions.empty()) {
    table.u8(0xff);  // omit the type table
    table.u8(0x01);  // call-site fields use ULEB128
    table.uleb(sites.size());
    table.raw(sites.bytes);
    out.bytes = std::move(table.bytes);
    return out;
  }
  const std::size_t entries = hosted_handlers ? 1 : code.type_table.size();
  obj::macho::byte_writer tables;
  tables.u8(0x01);
  tables.uleb(sites.size());
  tables.raw(sites.bytes);
  tables.raw(actions);
  for (std::size_t k = 0; k < entries; ++k) tables.u32(0);  // relocated by `assemble`
  const bool cells = hosted_handlers ? f.catch_int
                                     : std::ranges::any_of(code.type_table, [](ir::EntityId e) { return e != ir::EntityId::none; });
  table.u8(cells ? indirect_pcrel_sdata4 : pcrel_sdata4);
  table.uleb(tables.size());  // from after this field to the end of the type table
  table.raw(tables.bytes);
  out.bytes = std::move(table.bytes);
  const auto end = static_cast<std::uint32_t>(out.bytes.size());
  for (std::size_t k = 1; k <= entries; ++k) {
    const auto at = end - static_cast<std::uint32_t>(4 * k);
    if (hosted_handlers) {
      if (f.catch_int) out.types.emplace_back(at, std::nullopt);
    } else if (code.type_table[k - 1] != ir::EntityId::none) {
      out.types.emplace_back(at, code.type_table[k - 1]);
    }
  }
  return out;
}

// AArch64 ELF unwind tables (#1991), in the LSB's `.eh_frame` format with DWARF §6.4 CFI and the
// AArch64 DWARF register numbers. Every pointer is a signed 32-bit PC-relative word
// (DW_EH_PE_pcrel | sdata4, R_AARCH64_PREL32): the FDE's initial location, its LSDA and the CIE's
// personality, which is indirect (DW_EH_PE_indirect) through an 8-byte cell in this object's
// `.data.rel.ro` holding `__gxx_personality_v0`'s address (R_AARCH64_ABS64), as on x86-64 Linux.
// A catch (int) type entry reaches `_ZTIi` through a cell of its own the same way.
struct ElfCies {
  std::optional<std::uint32_t> ordinary, handler;
};

struct ElfFrameFields {
  std::uint32_t pc;
  std::optional<std::uint32_t> personality;  // when this FDE's CIE was appended with it
  std::optional<std::uint32_t> lsda;
};

std::expected<ElfFrameFields, std::string> append_elf_eh_frame(obj::section& section, ElfCies& cies,
                                                              const MachineCode& code, bool lsda) {
  if (!frame_record(code)) return std::unexpected("unwind information requires a frame record");
  ElfFrameFields fields{};
  auto& cie = lsda ? cies.handler : cies.ordinary;
  if (!cie) {
    obj::macho::byte_writer record;
    const auto start = section.bytes.size();
    record.u32(0);  // length
    record.u32(0);  // CIE ID
    record.u8(1);   // version
    record.raw(lsda ? "zPLR" : "zR");
    record.u8(0);
    record.u8(1);     // code alignment
    record.u8(0x78);  // data alignment -8
    record.u8(dwarf_lr);
    record.u8(lsda ? 7 : 1);  // augmentation length
    if (lsda) {
      record.u8(indirect_pcrel_sdata4);
      fields.personality = static_cast<std::uint32_t>(start + record.size());
      record.u32(0);
      record.u8(pcrel_sdata4);  // LSDA encoding
    }
    record.u8(pcrel_sdata4);  // FDE initial-location encoding
    constexpr std::uint8_t entry[]{def_cfa, dwarf_sp, 0, same_value, dwarf_fp, same_value, dwarf_lr};
    record.raw(entry);
    record.align(8);
    obj::macho::store32(record.bytes, 0, static_cast<std::uint32_t>(record.size() - 4));
    cie = static_cast<std::uint32_t>(start);
    section.emit(record.bytes);
  }
  obj::macho::byte_writer fde;
  const auto start = section.bytes.size();
  fde.u32(0);  // length, filled below
  fde.u32(static_cast<std::uint32_t>(start + 4 - *cie));
  fields.pc = static_cast<std::uint32_t>(start + fde.size());
  fde.u32(0);  // initial location, relocated by the caller
  fde.u32(static_cast<std::uint32_t>(code.bytes.size()));
  fde.u8(lsda ? 4 : 0);
  if (lsda) {
    fields.lsda = static_cast<std::uint32_t>(start + fde.size());
    fde.u32(0);  // LSDA, relocated by the caller
  }
  if (auto rows = append_rows(fde, code); !rows) return std::unexpected(rows.error());
  fde.align(8);  // zero padding is DW_CFA_nop
  if (!std::in_range<std::int32_t>(start + fde.size()))
    return std::unexpected("the unwind section exceeds the object offset limit");
  obj::macho::store32(fde.bytes, 0, static_cast<std::uint32_t>(fde.size() - 4));
  section.emit(fde.bytes);
  return fields;
}

bool has_landing_pads(const MachineCode& code) {
  return std::ranges::any_of(code.calls, [](const CallSite& c) { return c.landing.has_value(); });
}

// Whether an ELF function's frame is described: not an undescribed one that makes calls and has
// no landing pad.
bool described(const CompiledFunction& f) {
  return f.unwind != FrameUnwind::undescribed || f.code.calls.empty() || has_landing_pads(f.code);
}

// Whether a described function needs an LSDA: it has a landing pad, or an exception reaching it
// must terminate and one can, from a call.
bool needs_lsda(const CompiledFunction& f) {
  return described(f) && (has_landing_pads(f.code) || (f.unwind == FrameUnwind::terminates && !f.code.calls.empty()));
}

// The LSDA (Itanium C++ ABI §2.5, the GCC `.gcc_except_table` format libycxx's personality reads):
// LPStart omitted (the function's start), one ULEB128 call-site row per call with a landing pad,
// and per call without one where the frame lets an exception through, and, for a hosted handler,
// one action (type filter 1, no next) and its one type entry, the PC-relative word in the last
// four bytes: `_ZTIi`'s cell, or zero for catch (...). The personality terminates an exception
// from a call without a row.
// With try blocks' handler chains (#2454), each chain is a run of action records, and the type
// table ends the LSDA, its entries last to first: filter k's is the PC-relative word 4k bytes
// before the end, `type_table[k - 1]`'s cell, or zero for catch (...).
std::expected<std::vector<std::uint8_t>, std::string> chained_lsda(const CompiledFunction& f) {
  const MachineCode& code = f.code;
  std::vector<std::uint8_t> actions;
  std::vector<std::size_t> chain_at;  // each chain's first record, in `actions`
  for (const auto& chain : code.handler_chains) {
    if (chain.empty()) return std::unexpected("an empty handler chain");
    chain_at.push_back(actions.size());
    for (std::size_t i = 0; i < chain.size(); ++i) {
      if (chain[i] < 0 || std::size_t(chain[i]) > code.type_table.size())
        return std::unexpected("a handler filter names no type table entry");
      for (std::int64_t value = chain[i];;) {  // SLEB128
        const auto part = static_cast<std::uint8_t>(value & 0x7f);
        value >>= 7;
        const bool done = (value == 0 && !(part & 0x40)) || (value == -1 && (part & 0x40));
        actions.push_back(part | (done ? 0 : 0x80));
        if (done) break;
      }
      actions.push_back(i + 1 < chain.size() ? 1 : 0);  // the next record starts after this byte
    }
  }
  const auto size = code.bytes.size();
  obj::macho::byte_writer sites;
  std::uint32_t previous = 0;
  for (const CallSite& c : code.calls) {
    if (!c.landing && f.unwind != FrameUnwind::through) continue;
    const auto word = c.call + 4 <= size ? obj::macho::load32(code.bytes, c.call) : 0;
    if (c.call % 4 || c.call + 4 > size || c.call < previous ||
        ((word & 0xfc000000) != 0x94000000 && (word & 0xfffffc1f) != 0xd63f0000))
      return std::unexpected("a call site is not a BL or BLR in the function");
    previous = c.call + 4;
    if (c.landing && (*c.landing % 4 || *c.landing >= size || *c.landing == c.call))
      return std::unexpected("a landing pad is outside the function");
    if (c.chain > chain_at.size() || (c.chain && !c.landing)) return std::unexpected("a call site names no handler chain");
    sites.uleb(c.call);
    sites.uleb(4);
    sites.uleb(c.landing.value_or(0));
    sites.uleb(c.chain ? chain_at[c.chain - 1] + 1 : 0);
  }
  obj::macho::byte_writer tables;
  tables.u8(0x01);
  tables.uleb(sites.size());
  tables.raw(sites.bytes);
  tables.raw(actions);
  for (std::size_t k = 0; k < code.type_table.size(); ++k) tables.u32(0);  // relocated by `assemble`
  const bool cells = std::ranges::any_of(code.type_table, [](ir::EntityId e) { return e != ir::EntityId::none; });
  obj::macho::byte_writer lsda;
  lsda.u8(0xff);  // LPStart omitted
  lsda.u8(cells ? indirect_pcrel_sdata4 : pcrel_sdata4);
  lsda.uleb(tables.size());  // from after this field to the end of the type table
  lsda.raw(tables.bytes);
  return std::move(lsda.bytes);
}

std::expected<std::vector<std::uint8_t>, std::string> elf_lsda(const CompiledFunction& f) {
  const MachineCode& code = f.code;
  if (!code.handler_chains.empty()) return chained_lsda(f);
  const auto size = code.bytes.size();
  obj::macho::byte_writer sites;
  std::size_t handlers = 0;
  std::uint32_t previous = 0;
  for (const CallSite& c : code.calls) {
    if (!c.landing && f.unwind != FrameUnwind::through) continue;
    const auto word = c.call + 4 <= size ? obj::macho::load32(code.bytes, c.call) : 0;
    if (c.call % 4 || c.call + 4 > size || c.call < previous ||
        ((word & 0xfc000000) != 0x94000000 && (word & 0xfffffc1f) != 0xd63f0000))
      return std::unexpected("a call site is not a BL or BLR in the function");
    previous = c.call + 4;
    if (c.landing && (*c.landing % 4 || *c.landing >= size || *c.landing == c.call))
      return std::unexpected("a landing pad is outside the function");
    handlers += c.handler;
    sites.uleb(c.call);
    sites.uleb(4);
    sites.uleb(c.landing.value_or(0));
    sites.uleb(c.handler ? 1 : 0);
  }
  // A hosted int handler protects one call. The catch (...) clauses of try blocks (#2184) share
  // the one action and its null type entry, from any number of calls.
  if (f.catch_int && handlers > 1) return std::unexpected("a hosted handler protects one call");
  if (f.catch_int && handlers == 0) return std::unexpected("an int handler needs its protected call");
  obj::macho::byte_writer lsda;
  lsda.u8(0xff);  // LPStart omitted
  if (handlers == 0) {
    lsda.u8(0xff);  // no type table
    lsda.u8(0x01);  // ULEB128 call sites
    lsda.uleb(sites.size());
    lsda.raw(sites.bytes);
    return std::move(lsda.bytes);
  }
  obj::macho::byte_writer tables;
  tables.u8(0x01);
  tables.uleb(sites.size());
  tables.raw(sites.bytes);
  tables.u8(1);  // SLEB128 filter 1
  tables.u8(0);  // no next action
  tables.u32(0);  // the type entry
  lsda.u8(f.catch_int ? indirect_pcrel_sdata4 : pcrel_sdata4);
  lsda.uleb(tables.size());  // from after this field to the end of the type table
  lsda.raw(tables.bytes);
  return std::move(lsda.bytes);
}

}  // namespace

std::optional<CodegenError> repeated_definition(std::vector<ir::EntityId> defined) {
  std::ranges::sort(defined, {}, [](ir::EntityId e) { return ir::raw(e); });
  const auto twice = std::ranges::adjacent_find(defined);
  if (twice == defined.end()) return std::nullopt;
  return CodegenError{*twice, std::format("@{} is defined twice in one object", ir::raw(*twice))};
}

std::expected<obj::object, CodegenError> assemble(std::string name, std::span<const CompiledFunction> functions,
                                                  std::span<const DataDef> data, std::span<const Symbol> symbols,
                                                  obj::target arch) {
  const bool elf = obj::is_elf(arch);
  std::vector<ir::EntityId> definitions;
  for (const CompiledFunction& f : functions) definitions.push_back(f.entity);
  for (const DataDef& d : data) definitions.push_back(d.entity);
  if (auto error = repeated_definition(std::move(definitions))) return std::unexpected(std::move(*error));
  std::map<std::uint32_t, const Symbol*> names;
  for (const Symbol& s : symbols) names[ir::raw(s.entity)] = &s;
  auto name_of = [&](ir::EntityId e) -> std::expected<const Symbol*, CodegenError> {
    auto it = names.find(ir::raw(e));
    if (it == names.end()) return std::unexpected(CodegenError{e, std::format("@{} has no symbol name", ir::raw(e))});
    return it->second;
  };

  obj::object o;
  o.name = std::move(name);
  o.arch = arch;
  std::map<std::uint32_t, std::uint32_t> symbol_of;  // entity → symbol index

  // Sections in a fixed order, only those with content.
  std::optional<std::uint32_t> text;
  std::map<DataKind, std::uint32_t> sections;
  if (!functions.empty()) text = o.add_section(obj::standard_section::text);
  for (DataKind k : {DataKind::cstring, DataKind::rodata, DataKind::data_const, DataKind::data, DataKind::bss,
                     DataKind::init_func}) {
    if (!std::ranges::any_of(data, [&](const DataDef& d) { return d.kind == k; })) continue;
    obj::standard_section s = k == DataKind::cstring  ? obj::standard_section::cstring
                              : k == DataKind::rodata ? obj::standard_section::rodata
                              : k == DataKind::data_const ? obj::standard_section::data_const
                              : k == DataKind::data   ? obj::standard_section::data
                              : k == DataKind::bss    ? obj::standard_section::bss
                              : elf                   ? obj::standard_section::init_array
                                                      : obj::standard_section::mod_init_func;
    sections[k] = o.add_section(s);
  }
  const bool has_cleanup = std::ranges::any_of(functions, [](const CompiledFunction& f) {
    return macho_landing_pads(f.code);
  });
  std::optional<std::uint32_t> frames, tables;
  if (!elf && (has_cleanup || std::ranges::any_of(functions, &CompiledFunction::cleanup_free_unwind))) {
    frames = o.add_section(obj::standard_section::eh_frame);
    o.sections[*frames].flags = obj::section_flags::coalesced | obj::section_flags::no_toc |
                                obj::section_flags::strip_static_syms | obj::section_flags::live_support;
  }
  if (has_cleanup && !elf)
    tables = o.add_section(obj::section{"__TEXT", "__gcc_except_tab", obj::section_flags::regular, 2, {}, 0, {}});
  // ELF: every function's frame, and the personality and `int` type cells the LSDAs use.
  std::optional<std::uint32_t> personality_cell, int_type_cell;
  const bool lsdas = elf && std::ranges::any_of(functions, needs_lsda);
  if (elf && std::ranges::any_of(functions, described)) frames = o.add_section(obj::standard_section::eh_frame);
  if (lsdas) {
    tables = o.add_section(obj::standard_section::gcc_except_table);
    if (!sections.contains(DataKind::data_const)) sections[DataKind::data_const] = o.add_section(obj::standard_section::data_const);
  }

  // Defined symbols first, functions then variables, at offsets filled in as they are emitted.
  for (const CompiledFunction& f : functions) {
    auto s = name_of(f.entity);
    if (!s) return std::unexpected(s.error());
    const bool weak = f.weak && (*s)->bind != obj::binding::local;
    symbol_of[ir::raw(f.entity)] = o.add_symbol({(*s)->name, (*s)->bind, *text, 0, weak});
  }
  // On ELF, a weak definition is the only member of a COMDAT group keyed by its name, as GCC and
  // Clang emit one with vague linkage (Itanium C++ ABI §5.2).
  std::map<std::uint32_t, std::uint32_t> grouped;  // entity → its own section
  for (const DataDef& d : data) {
    auto s = name_of(d.entity);
    if (!s) return std::unexpected(s.error());
    const bool weak = d.weak && (*s)->bind != obj::binding::local;
    std::uint32_t section = sections[d.kind];
    if (elf && weak) {
      const obj::section& kind = o.sections[section];
      section = o.add_section(obj::section{kind.segment, kind.name, kind.flags, 0, {}, 0, {}});
      grouped.emplace(ir::raw(d.entity), section);
      o.comdat_groups.push_back({(*s)->name, {section}});
    }
    symbol_of[ir::raw(d.entity)] = o.add_symbol({(*s)->name, (*s)->bind, section, 0, weak});
  }
  const auto frame_base = frames && !elf ? o.define("ltmp_eh_frame", obj::binding::local, *frames) : 0;
  std::optional<std::uint32_t> personality;
  if (has_cleanup && !elf) personality = o.reference("___gxx_personality_v0");
  EhFrameCies cies;
  std::optional<CodegenError> missing;
  auto symbol = [&](ir::EntityId e) -> std::uint32_t {
    if (auto it = symbol_of.find(ir::raw(e)); it != symbol_of.end()) return it->second;
    auto s = name_of(e);
    if (!s) {
      if (!missing) missing = s.error();
      return 0;
    }
    // Another entity may define the name: a builtin's implicit C declaration and a written
    // definition of another type are two entities with one symbol (#1095). Name the strong
    // definition where a weak one shares its spelling (#694), as the linker resolves it.
    auto defines = [&](const obj::symbol& d) {
      return d.defined() && d.bind != obj::binding::local && d.name_view() == (*s)->name;
    };
    auto defined = o.symbols.end();
    if ((*s)->bind != obj::binding::local) {
      defined = std::ranges::find_if(o.symbols, [&](const obj::symbol& d) { return defines(d) && !d.weak; });
      if (defined == o.symbols.end()) defined = std::ranges::find_if(o.symbols, defines);
    }
    const std::uint32_t i = defined != o.symbols.end() ? static_cast<std::uint32_t>(defined - o.symbols.begin())
                                                        : o.reference((*s)->name);
    symbol_of[ir::raw(e)] = i;
    return i;
  };

  for (const DataDef& d : data) {
    const auto own = grouped.find(ir::raw(d.entity));
    obj::section& sec = o.sections[own != grouped.end() ? own->second : sections[d.kind]];
    std::uint8_t log2 = 0;
    while ((1u << log2) < d.align) ++log2;
    sec.align(log2);
    o.symbols[symbol_of[ir::raw(d.entity)]].offset = sec.size();
    // ELF and Wasm symbols record their object size (copy relocations / Wasm data segment bounds).
    if (elf || obj::is_wasm(arch))
      o.symbols[symbol_of[ir::raw(d.entity)]].object_size = d.kind == DataKind::bss ? d.size : d.bytes.size();
    if (d.kind == DataKind::bss) {
      sec.reserve_zerofill(d.size);
      continue;
    }
    std::uint64_t at = sec.bytes.size();
    sec.emit(d.bytes);
    for (const DataReloc& r : d.relocs) {
      const obj::reloc_kind kind =
          arch == obj::target::wasm32
              ? (r.function_target ? obj::reloc_kind::wasm_table_index_i32 : obj::reloc_kind::wasm_memory_addr_i32)
          : arch == obj::target::wasm64
              ? (r.function_target ? obj::reloc_kind::wasm_table_index_i64 : obj::reloc_kind::wasm_memory_addr_i64)
              : obj::reloc_kind::abs64;
      sec.relocate(kind, symbol(r.target), r.addend, std::uint32_t(at + r.offset));
    }
  }

  if (lsdas) {
    auto cell = [&](std::string_view target) {
      obj::section& pointers = o.sections[sections[DataKind::data_const]];
      pointers.align(3);
      const auto anchor = o.define({}, obj::binding::local, sections[DataKind::data_const]);
      pointers.emit64(0);
      pointers.relocate(obj::reloc_kind::abs64, o.reference(target));
      return anchor;
    };
    personality_cell = cell("__gxx_personality_v0");
    if (std::ranges::any_of(functions, &CompiledFunction::catch_int)) int_type_cell = cell("_ZTIi");
  }
  // A handler class's `type_info` cell, by symbol: a local cell in `.data.rel.ro`, so that the
  // read-only type table needs no dynamic relocation (#2454).
  std::map<ir::EntityId, std::uint32_t> type_cells;
  auto entity_cell = [&](ir::EntityId type_info) {
    obj::section& pointers = o.sections[sections[DataKind::data_const]];
    pointers.align(3);
    const auto anchor = o.define({}, obj::binding::local, sections[DataKind::data_const]);
    pointers.emit64(0);
    pointers.relocate(obj::reloc_kind::abs64, symbol(type_info));
    return anchor;
  };
  ElfCies elf_cies;

  for (const CompiledFunction& f : functions) {
    obj::section& sec = o.sections[*text];
    sec.align(2);
    const auto base = static_cast<std::uint32_t>(sec.bytes.size());
    const auto fn_symbol = symbol_of[ir::raw(f.entity)];
    o.symbols[fn_symbol].offset = base;
    if (elf) o.symbols[fn_symbol].function_size = f.code.bytes.size();
    sec.emit(f.code.bytes);
    for (obj::reloc r : f.code.relocs) {
      r.offset += base;
      r.symbol = symbol(f.code.targets[r.symbol]);
      sec.relocs.push_back(r);
    }
    if (elf && described(f)) {
      const bool lsda = needs_lsda(f);
      auto& unwind = o.sections[*frames];
      auto fields = append_elf_eh_frame(unwind, elf_cies, f.code, lsda);
      if (!fields) return std::unexpected(CodegenError{f.entity, fields.error()});
      // In offset order, as linkers read them with the records: the CIE's personality, then the
      // FDE's fields. The FDE describes these bytes, whichever definition a weak name binds to.
      if (fields->personality) unwind.relocate(obj::reloc_kind::prel32, *personality_cell, 0, *fields->personality);
      unwind.relocate(obj::reloc_kind::prel32, o.define({}, obj::binding::local, *text, base), 0, fields->pc);
      if (lsda) {
        auto table = elf_lsda(f);
        if (!table) return std::unexpected(CodegenError{f.entity, table.error()});
        auto& section = o.sections[*tables];
        if (!std::in_range<std::int32_t>(section.size() + table->size()))
          return std::unexpected(CodegenError{f.entity, "the exception tables exceed the object offset limit"});
        const auto anchor = o.define({}, obj::binding::local, *tables);
        section.emit(*table);
        if (f.catch_int) section.relocate(obj::reloc_kind::prel32, *int_type_cell);
        // Filter k's type entry, 4k bytes before the table's end: S - P to the class's cell (#2454).
        if (!f.code.handler_chains.empty())
          for (std::size_t k = 1; k <= f.code.type_table.size(); ++k) {
            const ir::EntityId type_info = f.code.type_table[k - 1];
            if (type_info == ir::EntityId::none) continue;
            auto found = type_cells.find(type_info);
            if (found == type_cells.end()) found = type_cells.emplace(type_info, entity_cell(type_info)).first;
            section.relocate(obj::reloc_kind::prel32, found->second, 0, static_cast<std::uint32_t>(section.size() - 4 * k));
          }
        unwind.relocate(obj::reloc_kind::prel32, anchor, 0, *fields->lsda);
      }
    } else if (!elf && frames && (f.cleanup_free_unwind || macho_landing_pads(f.code))) {
      auto& unwind = o.sections[*frames];
      auto fields = append_eh_frame(unwind, cies, f.code, personality);
      if (!fields) return std::unexpected(CodegenError{f.entity, fields.error()});
      // A weak definition's name may resolve to another object's code, but this FDE describes
      // these bytes: name them with a local label (as the ELF path does).
      const auto code = o.symbols[fn_symbol].weak ? o.define(std::format("ltmp_code_{}", base), obj::binding::local, *text, base)
                                                  : fn_symbol;
      unwind.relocate(obj::reloc_kind::abs64, code, -static_cast<std::int64_t>(fields->pc), fields->pc, frame_base);
      if (fields->lsda && tables) {
        auto table = macho_lsda(f);
        if (!table) return std::unexpected(CodegenError{f.entity, table.error()});
        auto& section = o.sections[*tables];
        section.align(2);
        const auto offset = section.size();
        if (!std::in_range<std::int32_t>(offset + table->bytes.size()))
          return std::unexpected(CodegenError{f.entity, "the exception tables exceed the Mach-O object offset limit"});
        const auto anchor = o.define(std::format("ltmp_lsda_{}", offset), obj::binding::local, *tables);
        section.emit(table->bytes);
        // Each type entry reaches its `type_info` through the GOT, as the CIE's personality does.
        for (const auto& [at, type_info] : table->types) {
          const auto target = type_info ? symbol(*type_info) : o.reference("__ZTIi");
          o.sections[*tables].relocate(obj::reloc_kind::got_rel32, target, 0, static_cast<std::uint32_t>(offset + at));
        }
        unwind.relocate(obj::reloc_kind::abs64, anchor, -static_cast<std::int64_t>(*fields->lsda), *fields->lsda, frame_base);
      }
    }
  }
  if (missing) return std::unexpected(*missing);
  return o;
}

std::expected<obj::object, CodegenError> codegen(const Unit& unit, const CallingConvention& cc, obj::target arch) {
  auto by_entity = [](const auto& x) { return ir::raw(x.entity); };
  std::vector<const FunctionDef*> functions;
  for (const auto& f : unit.functions) functions.push_back(&f);
  std::ranges::sort(functions, {}, [&](const FunctionDef* f) { return by_entity(*f); });
  std::vector<DataDef> data(unit.data.begin(), unit.data.end());
  std::ranges::sort(data, {}, by_entity);

  std::vector<ir::EntityId> defined;
  for (auto* f : functions) defined.push_back(f->entity);
  for (const DataDef& d : data) defined.push_back(d.entity);
  std::ranges::sort(defined, {}, [](ir::EntityId e) { return ir::raw(e); });

  std::vector<CompiledFunction> compiled;
  for (auto* f : functions) {
    auto m = compile_function(f->body, defined, cc);
    if (!m) return std::unexpected(CodegenError{f->entity, m.error()});
    compiled.push_back({f->entity, std::move(*m)});
  }
  return assemble(unit.name, compiled, data, unit.symbols, arch);
}

}  // namespace ycxx::aarch64

namespace ycxx::aarch64 {
namespace {

// The bits of a word a form leaves to its operands and its width.
constexpr std::uint32_t variable_bits(const FormSpec& s) {
  std::uint32_t v = 0;
  for (const Opnd& o : s.ops.view()) {
    if (o.field == Field::tbit) v |= 1u << 31 | 0x1fu << 19;
    else if (o.field == Field::lo0) v |= 1u << 22 | 1u << 15;
    else if (auto [lsb, width] = place(o.field); width) v |= ((width == 32 ? 0u : (1u << width)) - 1) << lsb;
  }
  switch (s.size) {
    case Size::fixed: break;
    case Size::sf: v |= 1u << 31; break;
    case Size::sfn: v |= 1u << 31 | 1u << 22; break;
    case Size::mem: v |= 3u << 30; break;
    case Size::ftype: v |= 1u << 22; break;
    case Size::sfft: v |= 1u << 31 | 1u << 22; break;
  }
  return v;
}

constexpr Reloc reloc_of(obj::reloc_kind k) {
  switch (k) {
    case obj::reloc_kind::branch26: return Reloc::branch26;
    case obj::reloc_kind::page21: return Reloc::page21;
    case obj::reloc_kind::pageoff12: return Reloc::pageoff12;
    case obj::reloc_kind::got_page21: return Reloc::got_page21;
    case obj::reloc_kind::got_pageoff12: return Reloc::got_pageoff12;
    default: return Reloc::none;
  }
}

// `ADDri12` -> `add`, `Bcc` -> `b`, `TST1` -> `tst`: the instruction's own name, lower case.
std::string mnemonic(std::string_view form) {
  std::string out;
  for (const char c : form) {
    if (c < 'A' || c > 'Z') break;
    out += static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

std::int64_t sign_extend(std::uint32_t v, std::uint32_t width) {
  const std::uint32_t m = 1u << (width - 1);
  return static_cast<std::int64_t>((v ^ m)) - m;
}

}  // namespace

std::string disassemble(const MachineCode& m, const std::function<std::string(ir::EntityId)>& name,
                        std::vector<annotations::RecordedSpan>* spans) {
  std::string out;
  annotations::SpanTracker tracker;
  std::uint32_t inst_idx = 0;
  for (std::size_t at = 0; at + 4 <= m.bytes.size(); at += 4, ++inst_idx) {
    const std::uint32_t w = m.bytes[at] | m.bytes[at + 1] << 8 | m.bytes[at + 2] << 16 | std::uint32_t(m.bytes[at + 3]) << 24;
    const obj::reloc* rel = nullptr;
    for (const obj::reloc& r : m.relocs) {
      if (r.offset == at) rel = &r;
    }
    const Reloc want = rel ? reloc_of(rel->kind) : Reloc::none;
    // The most specific real form whose fixed bits match and whose relocation is the one here.
    std::optional<std::size_t> best;
    int best_fixed = -1;
    for (std::size_t f = 0; f < form_count; ++f) {
      const FormSpec& s = form_table[f].spec;
      if (s.pseudo || s.reloc != want) continue;
      const std::uint32_t fixed = ~variable_bits(s);
      if ((w & fixed) != (s.bits & fixed)) continue;
      const int n = std::popcount(fixed);
      if (n > best_fixed) best = f, best_fixed = n;
    }
    annotations::TextSpan ispan;
    if (spans) ispan = tracker.mark_begin(out);
    std::format_to(std::back_inserter(out), "{:4x}:  {:08x}  ", at, w);
    if (!best) {
      std::format_to(std::back_inserter(out), ".word 0x{:08x}", w);
      if (spans) {
        tracker.mark_end(ispan, out, out.size());
        spans->push_back({ispan, annotations::NodeKind::inst, inst_idx, static_cast<std::uint32_t>(at),
                          static_cast<std::uint32_t>(at + 4)});
      }
      out += '\n';
      continue;
    }
    const FormInfo& fi = form_table[*best];
    const FormSpec& s = fi.spec;
    const std::string_view form = fi.name;
    const bool wide = s.size == Size::sf || s.size == Size::sfn ? (w >> 31) != 0 : true;
    const bool q = s.size == Size::mem && (w >> 26 & 1) && (w >> 23 & 1) && (w >> 30) == 0;
    const std::uint32_t access = s.size == Size::mem ? (q ? 4 : w >> 30) : 3;
    const bool atomic = form == "LDAR" || form == "STLR" || form == "LDADD" || form == "LDCLR" || form == "LDEOR" ||
                        form == "LDSET" || form == "SWP" || form == "CAS";
    const bool memory = atomic || form.starts_with("LDR") || form.starts_with("STR") || form.starts_with("LDP") ||
                        form.starts_with("STP");
    // Register 31 is sp as an ADD/SUB (immediate)'s destination or source and as a base, else zr.
    const bool sp_dest = form.starts_with("ADDri") || form.starts_with("SUBri") || form == "ADDlo";
    const bool sp_base = memory || sp_dest || form == "SUBSri";
    const auto field = [&](Field f) {
      auto [lsb, width] = place(f);
      return (w >> lsb) & ((1u << width) - 1);
    };
    // A SIMD&FP register's view: by the precision bit, the access size, or the form's name.
    const auto fp_view = [&](const Opnd& o) {
      if (s.size == Size::mem) return "bhsdq"[access];
      if (s.size == Size::ftype || s.size == Size::sfft) return (w >> 22) & 1 ? 'd' : 's';
      if (form == "FCVTsd") return o.role == Role::def ? 'd' : 's';
      if (form == "FCVTds") return o.role == Role::def ? 's' : 'd';
      return form.back();  // a conversion's floating operand: FCVTZSd, SCVTFs
    };
    const auto reg = [&](const Opnd& o) {
      const Field f = o.field;
      const std::uint32_t n = field(f);
      if (o.fp) return std::format("{}{}", fp_view(o), n);
      const bool x = memory ? (f == Field::rn ? true : access == 3 || form.ends_with("pre") || form.ends_with("post") || form == "LDRgot") : wide;
      if (n == 31) return std::string((f == Field::rn && sp_base) || (f == Field::rd && sp_dest) ? (x ? "sp" : "wsp") : (x ? "xzr" : "wzr"));
      return reg_name(R(n), x);
    };
    std::string mn = mnemonic(form);
    // An atomic's ordering suffix (`ldaddal`, `casa`) precedes its size suffix.
    for (const Opnd& o : s.ops.view()) {
      if (o.field != Field::ar && o.field != Field::lo0) continue;
      const std::uint32_t order = o.field == Field::ar ? field(o.field) : (w >> 21 & 2) | (w >> 15 & 1);
      mn += std::array{"", "l", "a", "al"}[order];
    }
    // A byte or halfword access says so (`ldrb`, `strh`); the register is then a w register.
    if (s.size == Size::mem && access < 2 && !s.ops.at[0].fp) mn += access == 0 ? "b" : "h";
    std::vector<std::string> ops;
    std::string mem_base, mem_off;
    for (const Opnd& o : s.ops.view()) {
      switch (o.role) {
        case Role::def:
        case Role::use:
          if (memory && o.field == Field::rn) mem_base = reg(o);
          else ops.push_back(reg(o));
          break;
        case Role::imm:
          switch (o.field) {
            case Field::uoff12: mem_off = std::format("#{}", field(o.field) << access); break;
            case Field::imm7x8: mem_off = std::format("#{}", sign_extend(field(o.field), 7) * 8); break;
            case Field::hw:
              if (field(o.field)) ops.back() += std::format(", lsl #{}", field(o.field) * 16);
              break;
            case Field::ar:
            case Field::lo0: break;  // the mnemonic's suffix
            case Field::crm: {
              const std::uint32_t option = field(o.field);
              ops.push_back(option == 11 ? "ish" : option == 9 ? "ishld" : std::format("#{}", option));
              break;
            }
            case Field::tbit:
              // b5 clear tests a w register.
              if ((w >> 31) == 0 && !ops.empty() && ops.back().starts_with('x')) ops.back()[0] = 'w';
              ops.push_back(std::format("#{}", (w >> 31) << 5 | ((w >> 19) & 31)));
              break;
            default: ops.push_back(std::format("#{}", field(o.field)));
          }
          break;
        case Role::sym: {
          std::string target = rel && rel->symbol < m.targets.size() ? name(m.targets[rel->symbol]) : "?";
          if (rel && rel->addend) target += std::format("+{}", rel->addend);
          if (s.reloc == Reloc::pageoff12 || s.reloc == Reloc::got_pageoff12) target = std::format(":lo12:{}{}", target, s.reloc == Reloc::got_pageoff12 ? "@got" : "");
          else if (s.reloc == Reloc::page21 || s.reloc == Reloc::got_page21) target += s.reloc == Reloc::got_page21 ? "@gotpage" : "@page";
          if (memory) mem_off = target;
          else ops.push_back(target);
          break;
        }
        case Role::label: {
          auto [lsb, width] = place(o.field);
          const std::int64_t off = sign_extend(field(o.field), width) * 4;
          ops.push_back(std::format("0x{:x}", static_cast<std::int64_t>(at) + off));
          break;
        }
        case Role::cond:
        {
          const std::uint32_t c = field(o.field);
          const std::string name = c < std::size(cond_names) ? std::string(cond_names[c]) : "nv";
          if (o.field == Field::bcond) mn += "." + name;
          else ops.push_back(name);
        }
          break;
        case Role::frame: break;
      }
    }
    if (form.ends_with("12") && form.starts_with("ADDri") ) ops.back() += ", lsl #12";
    else if (form.ends_with("12") && form.starts_with("SUBri")) ops.back() += ", lsl #12";
    if (form == "TST1") {  // ANDS wzr, Wn, #1: a 32-bit test of bit 0
      ops = {"w" + ops.front().substr(1), "#1"};
    }
    if (memory) {
      const std::string addr = mem_off.empty() ? std::format("[{}]", mem_base) : std::format("[{}, {}]", mem_base, mem_off);
      if (form.ends_with("pre")) ops.push_back(addr + "!");
      else if (form.ends_with("post")) ops.push_back(std::format("[{}], {}", mem_base, mem_off));
      else ops.push_back(addr);
    }
    out += mn;
    for (std::size_t i = 0; i < ops.size(); ++i) out += (i ? ", " : " ") + ops[i];
    if (spans) {
      tracker.mark_end(ispan, out, out.size());
      spans->push_back({ispan, annotations::NodeKind::inst, inst_idx, static_cast<std::uint32_t>(at),
                        static_cast<std::uint32_t>(at + 4)});
    }
    out += '\n';
  }
  return out;
}

}  // namespace ycxx::aarch64
