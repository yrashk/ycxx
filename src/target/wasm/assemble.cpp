module ycxx.target.wasm;

import std;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.obj;
import ycxx.obj.wasm;

namespace ycxx::wasm {

namespace {

constexpr std::uint64_t align_up(std::uint64_t value, std::uint64_t align) noexcept {
  return (value + align - 1) & ~(align - 1);
}

void patch_uleb32_padded5(std::vector<std::uint8_t>& buf, std::uint32_t offset, std::uint32_t value) {
  std::vector<std::uint8_t> tmp;
  tmp.reserve(5);
  obj::wasm::append_uleb32_padded5(tmp, value);
  for (std::size_t i = 0; i < 5; ++i) buf[offset + i] = tmp[i];
}

std::uint32_t entity_key(ir::EntityId id) noexcept { return static_cast<std::uint32_t>(id); }

std::uint32_t binding_flags(obj::binding bind, bool weak) noexcept {
  if (bind == obj::binding::local) return obj::wasm::symbol_flags::binding_local;
  std::uint32_t flags = weak ? obj::wasm::symbol_flags::binding_weak : obj::wasm::symbol_flags::binding_global;
  if (bind == obj::binding::hidden) flags |= obj::wasm::symbol_flags::visibility_hidden;
  return flags;
}

obj::binding export_binding(obj::binding bind) noexcept {
  return (bind == obj::binding::local) ? obj::binding::hidden : bind;
}

std::string make_segment_name(DataKind kind, std::string_view sym_name) {
  std::string prefix;
  switch (kind) {
    case DataKind::cstring:
    case DataKind::rodata:
    case DataKind::data_const: prefix = ".rodata"; break;
    case DataKind::data: prefix = ".data"; break;
    case DataKind::bss: prefix = ".bss"; break;
    case DataKind::init_func: prefix = ".init_array"; break;
  }
  if (!sym_name.empty()) {
    prefix += '.';
    prefix += sym_name;
  }
  return prefix;
}

struct PendingCodeReloc {
  std::uint32_t body_index = 0;
  std::uint32_t expr_offset = 0;
  obj::wasm::reloc_type type = obj::wasm::reloc_type::function_index_leb;
  std::uint32_t index = 0;
  std::int64_t addend = 0;
};

struct PendingDataReloc {
  std::uint32_t segment_index = 0;
  std::uint32_t byte_offset = 0;
  obj::wasm::reloc_type type = obj::wasm::reloc_type::memory_addr_i32;
  std::uint32_t sym_index = 0;
  std::int64_t addend = 0;
};

struct WrapperSpec {
  std::size_t orig_fn_index = 0;
  std::string name;
  obj::binding bind = obj::binding::global;
  bool weak = false;
  bool exported = false;
  bool no_strip = false;
  std::string comdat_group;
  std::uint32_t body_index = 0;
  std::uint32_t wasm_func_index = 0;
  std::uint32_t call_imm_offset = 0;
  std::optional<obj::wasm::func_type> signature_override{};
};

struct DataExportAlias {
  std::uint32_t seg_index = 0;
  std::size_t data_index = 0;
  std::string name;
  obj::binding bind = obj::binding::global;
  bool weak = false;
  bool no_strip = false;
};

}  // namespace

std::expected<obj::object, CodegenError> assemble(std::string name,
                                                  std::span<const CompiledFunction> functions,
                                                  std::span<const DataDef> data,
                                                  std::span<const Symbol> symbols,
                                                  obj::target arch) {
  if (!obj::is_wasm(arch)) {
    return std::unexpected(CodegenError{ir::EntityId::none, "wasm::assemble requires wasm32 or wasm64 target"});
  }
  const bool is_64 = (arch == obj::target::wasm64);
  const std::uint8_t ptr_bytes = is_64 ? 8u : 4u;
  const std::uint32_t max_align_log2 = is_64 ? 63u : 31u;

  // 1. Index symbols by EntityId.
  std::unordered_map<std::uint32_t, const Symbol*> sym_by_entity;
  sym_by_entity.reserve(symbols.size());
  for (const auto& s : symbols) {
    if (s.entity == ir::EntityId::none) continue;
    sym_by_entity[entity_key(s.entity)] = &s;
  }

  auto lookup_sym = [&](ir::EntityId id) -> const Symbol* {
    const auto it = sym_by_entity.find(entity_key(id));
    return it == sym_by_entity.end() ? nullptr : it->second;
  };

  // 2. Validate definitions, check for duplicate entity definitions, index defined funcs & data,
  //    and pre-register function wrappers (export_name / aliases) and data export_name aliases.
  std::unordered_map<std::uint32_t, std::size_t> def_func_by_entity;
  std::unordered_map<std::uint32_t, std::size_t> def_data_by_entity;
  std::unordered_map<std::string, std::size_t> def_func_by_name;
  std::unordered_map<std::string, std::size_t> def_data_by_name;

  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    if (fn.entity == ir::EntityId::none) {
      return std::unexpected(CodegenError{ir::EntityId::none, "defined function has EntityId::none"});
    }
    if (fn.code.pointer_bytes != ptr_bytes) {
      return std::unexpected(CodegenError{
          fn.entity,
          std::format("function pointer_bytes ({}) does not match target arch ({})", fn.code.pointer_bytes,
                      is_64 ? "wasm64" : "wasm32")});
    }
    if (fn.code.expr.empty() || fn.code.expr.back() != 0x0B) {
      return std::unexpected(CodegenError{fn.entity, "function expr must be non-empty and end with 0x0B"});
    }
    const Symbol* sym = lookup_sym(fn.entity);
    if (!sym) {
      return std::unexpected(CodegenError{fn.entity, "missing Symbol entry for defined function"});
    }
    if (sym->signature && *sym->signature != fn.code.signature) {
      return std::unexpected(
          CodegenError{fn.entity, std::format("Symbol::signature disagrees with defined function '{}'", sym->name)});
    }
    if (sym->bind != obj::binding::local && sym->name.empty()) {
      return std::unexpected(CodegenError{fn.entity, "non-local defined function must have a non-empty name"});
    }
    if (!def_func_by_entity.emplace(entity_key(fn.entity), fi).second) {
      return std::unexpected(CodegenError{fn.entity, "duplicate function definition"});
    }
    const bool main_export = fn.main_argc_argv_wrapper && sym->export_name == "main";
    const bool promoted_export = !sym->export_name.empty() && !main_export;
    if (sym->bind != obj::binding::local || promoted_export) {
      auto [it, inserted] = def_func_by_name.emplace(sym->name, fi);
      if (!inserted) {
        return std::unexpected(
            CodegenError{fn.entity, std::format("duplicate defined function symbol '{}'", sym->name)});
      }
    }
  }

  std::vector<std::size_t> data_seg_defs;  // indices into `data` for non-init_func definitions
  std::vector<std::size_t> init_func_defs; // indices into `data` for DataKind::init_func
  std::unordered_map<std::uint32_t, std::uint32_t> seg_idx_by_entity;

  for (std::size_t di = 0; di < data.size(); ++di) {
    const auto& d = data[di];
    if (d.kind == DataKind::init_func) {
      if (d.relocs.size() != 1 || d.relocs[0].target == ir::EntityId::none || !d.relocs[0].function_target ||
          d.relocs[0].addend != 0) {
        return std::unexpected(CodegenError{
            d.entity, "init_func entry must carry exactly one function_target relocation with zero addend"});
      }
      init_func_defs.push_back(di);
      continue;
    }
    if (d.entity == ir::EntityId::none) {
      return std::unexpected(CodegenError{ir::EntityId::none, "defined data item has EntityId::none"});
    }
    if (def_func_by_entity.contains(entity_key(d.entity))) {
      return std::unexpected(CodegenError{d.entity, "entity defined as both function and data"});
    }
    if (d.align != 0 && !std::has_single_bit(d.align)) {
      return std::unexpected(CodegenError{d.entity, "data alignment must be zero or a power of two"});
    }
    if (d.kind == DataKind::bss) {
      if (!d.relocs.empty()) {
        return std::unexpected(CodegenError{d.entity, "DataKind::bss cannot carry relocations"});
      }
      if (!d.bytes.empty()) {
        return std::unexpected(CodegenError{d.entity, "DataKind::bss must not specify non-empty bytes"});
      }
    }
    if (d.size > std::numeric_limits<std::uint32_t>::max()) {
      return std::unexpected(CodegenError{d.entity, "data segment size exceeds uint32_t limit"});
    }
    if (d.bytes.size() > std::numeric_limits<std::uint32_t>::max()) {
      return std::unexpected(CodegenError{d.entity, "data segment bytes size exceeds uint32_t limit"});
    }
    const Symbol* sym = lookup_sym(d.entity);
    if (!sym) {
      return std::unexpected(CodegenError{d.entity, "missing Symbol entry for defined data"});
    }
    if (sym->bind != obj::binding::local && sym->name.empty()) {
      return std::unexpected(CodegenError{d.entity, "non-local defined data must have a non-empty name"});
    }
    if (!def_data_by_entity.emplace(entity_key(d.entity), di).second) {
      return std::unexpected(CodegenError{d.entity, "duplicate data definition"});
    }
    const bool promoted_export = !sym->export_name.empty() && sym->export_name == sym->name;
    if (sym->bind != obj::binding::local || promoted_export) {
      if (def_func_by_name.contains(sym->name)) {
        return std::unexpected(
            CodegenError{d.entity, std::format("symbol '{}' defined as both function and data", sym->name)});
      }
      if (!def_data_by_name.emplace(sym->name, di).second) {
        return std::unexpected(
            CodegenError{d.entity, std::format("duplicate defined data symbol '{}'", sym->name)});
      }
    }
    seg_idx_by_entity[entity_key(d.entity)] = static_cast<std::uint32_t>(data_seg_defs.size());
    data_seg_defs.push_back(di);
  }

  // Pre-register function wrappers (aliases and 2-arg main wrapper) before scanning references,
  // and reject duplicate Wasm export names within the same translation unit.
  std::vector<WrapperSpec> wrappers;
  std::unordered_map<std::string, std::size_t> wrapper_by_name;
  std::unordered_map<std::string, std::size_t> local_wrapper_by_name;
  std::unordered_set<std::string> seen_export_names;

  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    const Symbol& sym = *lookup_sym(fn.entity);
    const std::string fn_comdat =
        !fn.comdat_group.empty() ? fn.comdat_group
                                 : ((fn.weak && sym.bind != obj::binding::local) ? sym.name : std::string{});

    auto register_wrapper = [&](std::string wname, bool exported, bool no_strip,
                                std::optional<obj::wasm::func_type> sig_override = std::nullopt)
        -> std::expected<void, CodegenError> {
      const obj::binding wbind = exported ? export_binding(sym.bind) : sym.bind;
      const std::size_t wi = wrappers.size();
      if (wbind == obj::binding::local) {
        if (!local_wrapper_by_name.emplace(wname, wi).second) {
          return std::unexpected(
              CodegenError{fn.entity, std::format("duplicate local alias symbol '{}'", wname)});
        }
      } else {
        if (def_func_by_name.contains(wname) || def_data_by_name.contains(wname) ||
            !wrapper_by_name.emplace(wname, wi).second) {
          return std::unexpected(
              CodegenError{fn.entity, std::format("wrapper/alias symbol '{}' collides with existing definition", wname)});
        }
      }
      WrapperSpec ws;
      ws.orig_fn_index = fi;
      ws.name = std::move(wname);
      ws.bind = wbind;
      ws.weak = fn.weak;
      ws.exported = exported;
      ws.no_strip = no_strip || sym.no_strip;
      ws.comdat_group = fn_comdat;
      ws.signature_override = std::move(sig_override);
      wrappers.push_back(std::move(ws));
      return {};
    };

    const bool main_export = fn.main_argc_argv_wrapper && sym.export_name == "main";
    if (!sym.export_name.empty()) {
      if (!seen_export_names.insert(sym.export_name).second) {
        return std::unexpected(
            CodegenError{fn.entity, std::format("duplicate export_name '{}'", sym.export_name)});
      }
    }
    for (const auto& alias : fn.aliases) {
      if (alias.empty() || alias == sym.name) continue;
      if (auto ok = register_wrapper(alias, false, false); !ok) return std::unexpected(ok.error());
    }
    if (fn.main_argc_argv_wrapper && sym.name != "main" &&
        !wrapper_by_name.contains("main") && !def_func_by_name.contains("main") &&
        !def_data_by_name.contains("main")) {
      const obj::wasm::val_type ptr_ty = is_64 ? obj::wasm::val_type::i64() : obj::wasm::val_type::i32();
      obj::wasm::func_type main_sig{{obj::wasm::val_type::i32(), ptr_ty}, {obj::wasm::val_type::i32()}};
      if (auto ok = register_wrapper("main", main_export, main_export, std::move(main_sig)); !ok)
        return std::unexpected(ok.error());
    }
  }

  // Pre-register data export_name != name aliases before scanning references.
  std::vector<DataExportAlias> data_export_aliases;
  std::unordered_map<std::string, std::size_t> data_export_by_name;
  for (std::uint32_t si = 0; si < data_seg_defs.size(); ++si) {
    const std::size_t di = data_seg_defs[si];
    const auto& d = data[di];
    const Symbol& sym = *lookup_sym(d.entity);
    if (!sym.export_name.empty() && sym.export_name != sym.name) {
      if (def_func_by_name.contains(sym.export_name) || def_data_by_name.contains(sym.export_name) ||
          wrapper_by_name.contains(sym.export_name) ||
          !data_export_by_name.emplace(sym.export_name, data_export_aliases.size()).second) {
        return std::unexpected(CodegenError{
            d.entity, std::format("data export_name '{}' collides with existing definition", sym.export_name)});
      }
      data_export_aliases.push_back({si, di, sym.export_name, export_binding(sym.bind), d.weak, true});
    }
  }

  // 3. Collect observed direct callee signatures, synthetic import needs, and referenced entities.
  bool needs_stack_pointer = false;
  bool needs_indirect_table = false;

  std::unordered_map<std::uint32_t, obj::wasm::func_type> observed_callee_sig;
  for (const auto& fn : functions) {
    if (fn.code.uses_stack_pointer) needs_stack_pointer = true;
    if (fn.code.uses_indirect_table) needs_indirect_table = true;
    for (const auto& cs : fn.code.callee_sigs) {
      auto [it, inserted] = observed_callee_sig.emplace(entity_key(cs.target), cs.signature);
      if (!inserted && it->second != cs.signature) {
        return std::unexpected(
            CodegenError{cs.target, "conflicting direct call signatures across functions in translation unit"});
      }
    }
  }

  struct UndefFunc {
    std::string name;
    std::string import_module;
    std::string import_name;
    bool weak = false;
    bool hidden = false;
    bool no_strip = false;
    obj::wasm::func_type sig{};
    bool sig_known = false;
  };
  struct UndefData {
    std::string name;
    bool weak = false;
    bool hidden = false;
    bool no_strip = false;
  };

  std::vector<UndefFunc> undef_funcs;
  std::unordered_map<std::string, std::uint32_t> undef_func_by_name;
  std::unordered_map<std::uint32_t, std::uint32_t> entity_to_undef_func;
  std::unordered_map<std::uint32_t, std::size_t> entity_to_def_func;
  std::unordered_map<std::uint32_t, std::size_t> entity_to_wrapper;

  std::vector<UndefData> undef_data;
  std::unordered_map<std::string, std::uint32_t> undef_data_by_name;
  std::unordered_map<std::uint32_t, std::uint32_t> entity_to_undef_data;
  std::unordered_map<std::uint32_t, std::size_t> entity_to_def_data;
  std::unordered_map<std::uint32_t, std::size_t> entity_to_data_export;

  // Map every defined entity to itself first.
  for (const auto& [k, fi] : def_func_by_entity) entity_to_def_func[k] = fi;
  for (const auto& [k, di] : def_data_by_entity) entity_to_def_data[k] = di;

  auto validate_def_func_sig = [&](ir::EntityId target, std::size_t orig_fi, const Symbol* sym,
                                   bool require_void_sig) -> std::expected<void, CodegenError> {
    const auto k = entity_key(target);
    const auto& def_sig = functions[orig_fi].code.signature;
    if (require_void_sig && (!def_sig.params.empty() || !def_sig.results.empty())) {
      return std::unexpected(CodegenError{target, "init_func target must have Wasm signature () -> ()"});
    }
    if (sym && sym->signature && *sym->signature != def_sig) {
      return std::unexpected(
          CodegenError{target, std::format("Symbol::signature disagrees with defined function '{}'", sym->name)});
    }
    if (const auto obs = observed_callee_sig.find(k); obs != observed_callee_sig.end() && obs->second != def_sig) {
      return std::unexpected(
          CodegenError{target, "call site signature disagrees with defined function in translation unit"});
    }
    return {};
  };

  auto register_func_ref = [&](ir::EntityId target, bool require_void_sig) -> std::expected<void, CodegenError> {
    if (target == ir::EntityId::none) {
      return std::unexpected(CodegenError{target, "function relocation targets EntityId::none"});
    }
    const auto k = entity_key(target);
    if (const auto it = entity_to_def_func.find(k); it != entity_to_def_func.end()) {
      return validate_def_func_sig(target, it->second, lookup_sym(target), require_void_sig);
    }
    if (const auto it = entity_to_wrapper.find(k); it != entity_to_wrapper.end()) {
      return validate_def_func_sig(target, wrappers[it->second].orig_fn_index, lookup_sym(target), require_void_sig);
    }
    if (entity_to_def_data.contains(k) || entity_to_data_export.contains(k)) {
      return std::unexpected(CodegenError{target, "function relocation targets a defined data entity"});
    }

    const Symbol* sym = lookup_sym(target);
    if (!sym) {
      return std::unexpected(CodegenError{target, "missing Symbol entry for referenced function"});
    }
    if (sym->bind == obj::binding::local) {
      if (!sym->name.empty()) {
        if (const auto it = local_wrapper_by_name.find(sym->name); it != local_wrapper_by_name.end()) {
          entity_to_wrapper[k] = it->second;
          return validate_def_func_sig(target, wrappers[it->second].orig_fn_index, sym, require_void_sig);
        }
      }
      return std::unexpected(CodegenError{target, "undefined local function symbol is not allowed"});
    }
    if (sym->name.empty()) {
      return std::unexpected(CodegenError{target, "undefined function symbol must have a non-empty name"});
    }

    // Resolve undefined non-local entity to a same-named non-local definition or wrapper in this TU if present.
    if (const auto it = def_func_by_name.find(sym->name); it != def_func_by_name.end()) {
      entity_to_def_func[k] = it->second;
      return validate_def_func_sig(target, it->second, sym, require_void_sig);
    }
    if (const auto it = wrapper_by_name.find(sym->name); it != wrapper_by_name.end()) {
      entity_to_wrapper[k] = it->second;
      return validate_def_func_sig(target, wrappers[it->second].orig_fn_index, sym, require_void_sig);
    }
    if (def_data_by_name.contains(sym->name) || data_export_by_name.contains(sym->name)) {
      return std::unexpected(
          CodegenError{target, std::format("function reference '{}' matches a data definition", sym->name)});
    }
    if (undef_data_by_name.contains(sym->name)) {
      return std::unexpected(
          CodegenError{target, std::format("symbol '{}' referenced as both function and data", sym->name)});
    }

    // Determine desired Wasm signature for this undefined function.
    std::optional<obj::wasm::func_type> desired_sig = sym->signature;
    if (const auto obs = observed_callee_sig.find(k); obs != observed_callee_sig.end()) {
      if (desired_sig && *desired_sig != obs->second) {
        return std::unexpected(
            CodegenError{target, std::format("Symbol::signature disagrees with call site for '{}'", sym->name)});
      }
      desired_sig = obs->second;
    }
    if (require_void_sig) {
      const obj::wasm::func_type void_sig{};
      if (desired_sig && *desired_sig != void_sig) {
        return std::unexpected(CodegenError{target, "init_func target must have Wasm signature () -> ()"});
      }
      desired_sig = void_sig;
    }

    auto [it, inserted] = undef_func_by_name.emplace(sym->name, static_cast<std::uint32_t>(undef_funcs.size()));
    if (inserted) {
      UndefFunc uf;
      uf.name = sym->name;
      uf.import_module = sym->import_module;
      uf.import_name = sym->import_name;
      uf.weak = sym->weak_reference;
      uf.hidden = (sym->bind == obj::binding::hidden);
      uf.no_strip = sym->no_strip;
      if (desired_sig) {
        uf.sig = *desired_sig;
        uf.sig_known = true;
      }
      undef_funcs.push_back(std::move(uf));
    } else {
      auto& uf = undef_funcs[it->second];
      uf.weak = uf.weak && sym->weak_reference;
      uf.hidden = uf.hidden || (sym->bind == obj::binding::hidden);
      uf.no_strip = uf.no_strip || sym->no_strip;
      if (!sym->import_module.empty()) {
        if (!uf.import_module.empty() && uf.import_module != sym->import_module) {
          return std::unexpected(
              CodegenError{target, std::format("conflicting import_module for undefined function '{}'", sym->name)});
        }
        uf.import_module = sym->import_module;
      }
      if (!sym->import_name.empty()) {
        if (!uf.import_name.empty() && uf.import_name != sym->import_name) {
          return std::unexpected(
              CodegenError{target, std::format("conflicting import_name for undefined function '{}'", sym->name)});
        }
        uf.import_name = sym->import_name;
      }
      if (desired_sig) {
        if (uf.sig_known && uf.sig != *desired_sig) {
          return std::unexpected(
              CodegenError{target, std::format("conflicting signatures for undefined function '{}'", sym->name)});
        }
        uf.sig = *desired_sig;
        uf.sig_known = true;
      }
    }
    entity_to_undef_func[k] = it->second;
    return {};
  };

  auto register_data_ref = [&](ir::EntityId target) -> std::expected<void, CodegenError> {
    if (target == ir::EntityId::none) {
      return std::unexpected(CodegenError{target, "data relocation targets EntityId::none"});
    }
    const auto k = entity_key(target);
    if (entity_to_def_data.contains(k) || entity_to_data_export.contains(k)) return {};
    if (entity_to_def_func.contains(k) || entity_to_wrapper.contains(k)) {
      return std::unexpected(CodegenError{target, "data relocation targets a defined function entity"});
    }

    const Symbol* sym = lookup_sym(target);
    if (!sym) {
      return std::unexpected(CodegenError{target, "missing Symbol entry for referenced data"});
    }
    if (sym->bind == obj::binding::local) {
      return std::unexpected(CodegenError{target, "undefined local data symbol is not allowed"});
    }
    if (sym->name.empty()) {
      return std::unexpected(CodegenError{target, "undefined data symbol must have a non-empty name"});
    }

    if (const auto it = def_data_by_name.find(sym->name); it != def_data_by_name.end()) {
      entity_to_def_data[k] = it->second;
      return {};
    }
    if (const auto it = data_export_by_name.find(sym->name); it != data_export_by_name.end()) {
      entity_to_data_export[k] = it->second;
      return {};
    }
    if (def_func_by_name.contains(sym->name) || wrapper_by_name.contains(sym->name) ||
        undef_func_by_name.contains(sym->name)) {
      return std::unexpected(
          CodegenError{target, std::format("symbol '{}' referenced as both function and data", sym->name)});
    }

    auto [it, inserted] = undef_data_by_name.emplace(sym->name, static_cast<std::uint32_t>(undef_data.size()));
    if (inserted) {
      undef_data.push_back({sym->name, sym->weak_reference, sym->bind == obj::binding::hidden, sym->no_strip});
    } else {
      auto& ud = undef_data[it->second];
      ud.weak = ud.weak && sym->weak_reference;
      ud.hidden = ud.hidden || (sym->bind == obj::binding::hidden);
      ud.no_strip = ud.no_strip || sym->no_strip;
    }
    entity_to_undef_data[k] = it->second;
    return {};
  };

  // Scan all code relocations.
  for (const auto& fn : functions) {
    for (const auto& r : fn.code.relocs) {
      switch (r.kind) {
        case RelocKind::function_index_leb:
          if (auto ok = register_func_ref(r.target, false); !ok) return std::unexpected(ok.error());
          break;
        case RelocKind::table_index_sleb:
        case RelocKind::table_index_sleb64:
          if ((r.kind == RelocKind::table_index_sleb64) != is_64) {
            return std::unexpected(CodegenError{fn.entity, "table_index relocation width mismatches target arch"});
          }
          if (r.addend != 0) {
            return std::unexpected(CodegenError{fn.entity, "table_index relocation does not support non-zero addend"});
          }
          needs_indirect_table = true;
          if (auto ok = register_func_ref(r.target, false); !ok) return std::unexpected(ok.error());
          break;
        case RelocKind::memory_addr_sleb:
        case RelocKind::memory_addr_sleb64:
          if ((r.kind == RelocKind::memory_addr_sleb64) != is_64) {
            return std::unexpected(CodegenError{fn.entity, "memory_addr relocation width mismatches target arch"});
          }
          if (auto ok = register_data_ref(r.target); !ok) return std::unexpected(ok.error());
          break;
        case RelocKind::type_index_leb:
          if (r.type_index >= fn.code.call_types.size()) {
            return std::unexpected(CodegenError{fn.entity, "type_index_leb out of bounds for call_types"});
          }
          needs_indirect_table = true;
          break;
        case RelocKind::table_number_leb: needs_indirect_table = true; break;
        case RelocKind::global_index_leb: needs_stack_pointer = true; break;
      }
    }
  }

  // Scan all static data relocations and init_func entries.
  for (const std::size_t di : data_seg_defs) {
    const auto& d = data[di];
    for (const auto& r : d.relocs) {
      if (r.function_target) {
        if (r.addend != 0) {
          return std::unexpected(
              CodegenError{d.entity, "function_target data relocation does not support non-zero addend"});
        }
        needs_indirect_table = true;
        if (auto ok = register_func_ref(r.target, false); !ok) return std::unexpected(ok.error());
      } else {
        if (auto ok = register_data_ref(r.target); !ok) return std::unexpected(ok.error());
      }
    }
  }
  for (const std::size_t di : init_func_defs) {
    const auto& d = data[di];
    if (auto ok = register_func_ref(d.relocs[0].target, true); !ok) return std::unexpected(ok.error());
  }

  // 4. Construct obj::wasm::module: types, imports, defined functions, wrappers, data segments.
  obj::wasm::module m;
  m.linking.emplace();
  m.linking->version = obj::wasm::linking_version;
  m.linking->target_arch = is_64 ? "wasm64" : "wasm32";

  auto intern_type = [&](const obj::wasm::func_type& sig) -> std::uint32_t {
    for (std::uint32_t i = 0; i < m.types.size(); ++i) {
      if (m.types[i] == sig) return i;
    }
    const auto idx = static_cast<std::uint32_t>(m.types.size());
    m.types.push_back(sig);
    return idx;
  };

  // Imports: env.__linear_memory (always), optional env.__stack_pointer, optional env.__indirect_function_table,
  // followed by all undefined external functions.
  {
    obj::wasm::import_entry mem_imp;
    mem_imp.module_name = "env";
    mem_imp.field_name = "__linear_memory";
    mem_imp.kind = obj::wasm::external_kind::memory;
    mem_imp.memory = is_64 ? obj::wasm::limits::make_64(0) : obj::wasm::limits::make_32(0);
    m.imports.push_back(std::move(mem_imp));
  }

  std::optional<std::uint32_t> sp_global_idx;
  if (needs_stack_pointer) {
    sp_global_idx = 0u;
    obj::wasm::import_entry sp_imp;
    sp_imp.module_name = "env";
    sp_imp.field_name = "__stack_pointer";
    sp_imp.kind = obj::wasm::external_kind::global;
    sp_imp.global = {is_64 ? obj::wasm::val_type::i64() : obj::wasm::val_type::i32(), true};
    m.imports.push_back(std::move(sp_imp));
  }

  std::optional<std::uint32_t> indirect_table_idx;
  if (needs_indirect_table) {
    indirect_table_idx = 0u;
    obj::wasm::import_entry tbl_imp;
    tbl_imp.module_name = "env";
    tbl_imp.field_name = "__indirect_function_table";
    tbl_imp.kind = obj::wasm::external_kind::table;
    tbl_imp.table = {obj::wasm::val_type::funcref(),
                     is_64 ? obj::wasm::limits::make_64(0) : obj::wasm::limits::make_32(0), std::nullopt};
    m.imports.push_back(std::move(tbl_imp));
  }

  const auto num_imported_funcs = static_cast<std::uint32_t>(undef_funcs.size());
  for (std::uint32_t ui = 0; ui < num_imported_funcs; ++ui) {
    const auto& uf = undef_funcs[ui];
    const auto tidx = intern_type(uf.sig);
    obj::wasm::import_entry fimp;
    fimp.module_name = uf.import_module.empty() ? "env" : uf.import_module;
    fimp.field_name = uf.import_name.empty() ? uf.name : uf.import_name;
    fimp.kind = obj::wasm::external_kind::func;
    fimp.type_index = tidx;
    m.imports.push_back(std::move(fimp));
  }

  // Defined functions first (so body indices 0..functions.size()-1 stay 1:1), then forwarding
  // wrappers (for export_name != name and aliases, pre-registered in Step 2).
  std::vector<std::uint32_t> def_func_wasm_idx(functions.size(), 0);
  std::vector<std::uint32_t> def_func_body_idx(functions.size(), 0);
  std::vector<std::uint32_t> def_func_type_idx(functions.size(), 0);
  std::vector<std::vector<std::uint32_t>> fn_call_type_map(functions.size());

  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    const auto tidx = intern_type(fn.code.signature);
    def_func_type_idx[fi] = tidx;
    def_func_body_idx[fi] = static_cast<std::uint32_t>(m.code.size());
    def_func_wasm_idx[fi] = num_imported_funcs + static_cast<std::uint32_t>(m.functions.size());
    m.functions.push_back(tidx);
    m.code.push_back({fn.code.locals, fn.code.expr});

    fn_call_type_map[fi].reserve(fn.code.call_types.size());
    for (const auto& ct : fn.code.call_types) fn_call_type_map[fi].push_back(intern_type(ct));
  }

  for (auto& ws : wrappers) {
    const auto& fn = functions[ws.orig_fn_index];
    ws.body_index = static_cast<std::uint32_t>(m.code.size());
    ws.wasm_func_index = num_imported_funcs + static_cast<std::uint32_t>(m.functions.size());

    obj::wasm::code_body body;
    for (std::uint32_t p = 0; p < fn.code.signature.params.size(); ++p) {
      body.expr.push_back(0x20);  // local.get
      obj::wasm::append_uleb32(body.expr, p);
    }
    body.expr.push_back(0x10);  // call
    ws.call_imm_offset = static_cast<std::uint32_t>(body.expr.size());
    obj::wasm::append_uleb32_padded5(body.expr, def_func_wasm_idx[ws.orig_fn_index]);
    body.expr.push_back(0x0B);  // end

    const std::uint32_t wrap_type =
        ws.signature_override ? intern_type(*ws.signature_override) : def_func_type_idx[ws.orig_fn_index];
    m.functions.push_back(wrap_type);
    m.code.push_back(std::move(body));
  }

  // Data segments (active, zero-filled for DataKind::bss — never 2-field COMMON).
  const std::uint64_t max_virtual_data = is_64 ? 0x7FFF'FFFF'FFFF'FFFFULL : 0x7FFF'FFFFULL;
  std::uint64_t virtual_data_offset = 0;
  for (const std::size_t di : data_seg_defs) {
    const auto& d = data[di];
    const Symbol& sym = *lookup_sym(d.entity);
    const std::uint32_t seg_align = std::max<std::uint32_t>(1u, d.align);
    const std::uint32_t align_log2 = static_cast<std::uint32_t>(std::countr_zero(std::bit_ceil(seg_align)));
    if (align_log2 > max_align_log2) {
      return std::unexpected(CodegenError{d.entity, "data segment alignment exceeds target address width"});
    }

    const std::uint64_t aligned_off = align_up(virtual_data_offset, std::uint64_t{1} << align_log2);
    if (aligned_off < virtual_data_offset || aligned_off > max_virtual_data) {
      return std::unexpected(CodegenError{d.entity, "virtual data offset exceeds target range"});
    }
    virtual_data_offset = aligned_off;

    obj::wasm::data_segment seg;
    seg.mode = obj::wasm::data_mode::active_mem0;
    seg.memory_index = 0;
    if (is_64) {
      seg.offset_expr.push_back(0x42);  // i64.const
      obj::wasm::append_sleb64(seg.offset_expr, static_cast<std::int64_t>(virtual_data_offset));
    } else {
      seg.offset_expr.push_back(0x41);  // i32.const
      obj::wasm::append_sleb32(seg.offset_expr, static_cast<std::int32_t>(virtual_data_offset));
    }
    seg.offset_expr.push_back(0x0B);  // end

    if (d.kind == DataKind::bss) {
      seg.bytes.assign(static_cast<std::size_t>(d.size), std::uint8_t{0});
    } else {
      seg.bytes = d.bytes;
      if (d.size > seg.bytes.size()) seg.bytes.resize(static_cast<std::size_t>(d.size), std::uint8_t{0});
    }
    if (seg.bytes.size() > std::numeric_limits<std::uint32_t>::max()) {
      return std::unexpected(CodegenError{d.entity, "data segment size exceeds uint32_t limit"});
    }

    // Validate data relocation offsets & bounds, and zero-fill fixed-width slots.
    const std::uint32_t slot_width = is_64 ? 8u : 4u;
    for (const auto& r : d.relocs) {
      if (r.offset > seg.bytes.size() || seg.bytes.size() - r.offset < slot_width) {
        return std::unexpected(CodegenError{d.entity, "data relocation offset exceeds segment byte size"});
      }
      if (!is_64 && !r.function_target &&
          (r.addend < std::numeric_limits<std::int32_t>::min() ||
           r.addend > std::numeric_limits<std::int32_t>::max())) {
        return std::unexpected(CodegenError{d.entity, "wasm32 data relocation addend overflows int32_t"});
      }
      for (std::uint32_t b = 0; b < slot_width; ++b) seg.bytes[static_cast<std::size_t>(r.offset) + b] = 0;
    }

    obj::wasm::segment_info sinfo;
    sinfo.name = make_segment_name(d.kind, sym.name);
    sinfo.alignment_log2 = align_log2;
    const bool is_valid_cstring =
        (d.kind == DataKind::cstring) && !seg.bytes.empty() && seg.bytes.back() == 0 && d.relocs.empty();
    sinfo.flags = is_valid_cstring ? obj::wasm::segment_flags::strings : 0u;

    const std::uint64_t seg_sz = seg.bytes.size();
    if (seg_sz > max_virtual_data - virtual_data_offset) {
      return std::unexpected(CodegenError{d.entity, "virtual data offset exceeds target range"});
    }
    virtual_data_offset += seg_sz;
    m.data.push_back(std::move(seg));
    m.linking->segments.push_back(std::move(sinfo));
  }

  // 5. Build WASM_SYMBOL_TABLE.
  auto& symtab = m.linking->symbols;
  std::vector<std::uint32_t> def_func_sym_idx(functions.size(), 0);
  std::vector<std::uint32_t> wrapper_sym_idx(wrappers.size(), 0);
  std::vector<std::uint32_t> undef_func_sym_idx(undef_funcs.size(), 0);
  std::vector<std::uint32_t> def_data_sym_idx(data_seg_defs.size(), 0);
  std::vector<std::uint32_t> data_export_sym_idx(data_export_aliases.size(), 0);
  std::vector<std::uint32_t> undef_data_sym_idx(undef_data.size(), 0);
  std::optional<std::uint32_t> sp_sym_idx;
  std::optional<std::uint32_t> table_sym_idx;

  // 5a. Defined functions.
  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    const Symbol& sym = *lookup_sym(fn.entity);
    const bool main_export = fn.main_argc_argv_wrapper && sym.export_name == "main";
    const bool is_exported = !sym.export_name.empty() && !main_export;
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::function;
    ws.flags = binding_flags(is_exported ? export_binding(sym.bind) : sym.bind, fn.weak);
    if (is_exported) {
      ws.flags |= obj::wasm::symbol_flags::exported | obj::wasm::symbol_flags::no_strip;
      m.exports.push_back({sym.export_name, obj::wasm::external_kind::func, def_func_wasm_idx[fi]});
    }
    if (sym.no_strip) ws.flags |= obj::wasm::symbol_flags::no_strip;
    ws.name = sym.name;
    ws.index = def_func_wasm_idx[fi];
    def_func_sym_idx[fi] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }

  // 5b. Alias & main forwarding wrappers.
  for (std::size_t wi = 0; wi < wrappers.size(); ++wi) {
    const auto& w = wrappers[wi];
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::function;
    ws.flags = binding_flags(w.bind, w.weak);
    if (w.exported) {
      ws.flags |= obj::wasm::symbol_flags::exported;
      m.exports.push_back({w.name, obj::wasm::external_kind::func, w.wasm_func_index});
    }
    if (w.no_strip) ws.flags |= obj::wasm::symbol_flags::no_strip;
    ws.name = w.name;
    ws.index = w.wasm_func_index;
    wrapper_sym_idx[wi] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }

  // 5c. Imported (undefined) functions.
  for (std::uint32_t ui = 0; ui < undef_funcs.size(); ++ui) {
    const auto& uf = undef_funcs[ui];
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::function;
    ws.flags = (uf.weak ? obj::wasm::symbol_flags::binding_weak : obj::wasm::symbol_flags::binding_global) |
               obj::wasm::symbol_flags::undefined;
    if (uf.hidden) ws.flags |= obj::wasm::symbol_flags::visibility_hidden;
    if (uf.no_strip) ws.flags |= obj::wasm::symbol_flags::no_strip;
    if (!uf.import_name.empty()) {
      ws.flags |= obj::wasm::symbol_flags::explicit_name;
      ws.name = uf.name;
    }
    ws.index = ui;
    undef_func_sym_idx[ui] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }

  // 5d. Synthetic env.__stack_pointer and env.__indirect_function_table symbols.
  if (sp_global_idx) {
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::global;
    ws.flags = obj::wasm::symbol_flags::binding_global | obj::wasm::symbol_flags::undefined;
    ws.index = *sp_global_idx;
    sp_sym_idx = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }
  if (indirect_table_idx) {
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::table;
    // WebAssembly Tool Conventions linking v2: R_WASM_TABLE_INDEX_* relocations reference
    // function symbols rather than the table symbol directly, so mark the synthetic indirect
    // table symbol NO_STRIP to keep it alive under --gc-sections even without call_indirect.
    ws.flags = obj::wasm::symbol_flags::binding_global | obj::wasm::symbol_flags::undefined |
               obj::wasm::symbol_flags::no_strip;
    ws.index = *indirect_table_idx;
    table_sym_idx = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }

  // 5e. Defined data symbols & data export_name aliases.
  for (std::uint32_t si = 0; si < data_seg_defs.size(); ++si) {
    const auto& d = data[data_seg_defs[si]];
    const Symbol& sym = *lookup_sym(d.entity);
    const bool is_self_export = !sym.export_name.empty() && sym.export_name == sym.name;
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::data;
    ws.flags = binding_flags(is_self_export ? export_binding(sym.bind) : sym.bind, d.weak);
    if (is_self_export) ws.flags |= obj::wasm::symbol_flags::exported | obj::wasm::symbol_flags::no_strip;
    if (sym.no_strip) ws.flags |= obj::wasm::symbol_flags::no_strip;
    ws.name = sym.name;
    ws.segment = si;
    ws.offset = 0;
    ws.size = static_cast<std::uint32_t>(m.data[si].bytes.size());
    def_data_sym_idx[si] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }
  for (std::size_t ai = 0; ai < data_export_aliases.size(); ++ai) {
    const auto& da = data_export_aliases[ai];
    obj::wasm::symbol_info alias_ws;
    alias_ws.kind = obj::wasm::symbol_kind::data;
    alias_ws.flags = binding_flags(da.bind, da.weak) | obj::wasm::symbol_flags::exported |
                     obj::wasm::symbol_flags::no_strip;
    alias_ws.name = da.name;
    alias_ws.segment = da.seg_index;
    alias_ws.offset = 0;
    alias_ws.size = static_cast<std::uint32_t>(m.data[da.seg_index].bytes.size());
    data_export_sym_idx[ai] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(alias_ws));
  }

  // 5f. Undefined data symbols.
  for (std::uint32_t ui = 0; ui < undef_data.size(); ++ui) {
    const auto& ud = undef_data[ui];
    obj::wasm::symbol_info ws;
    ws.kind = obj::wasm::symbol_kind::data;
    ws.flags = (ud.weak ? obj::wasm::symbol_flags::binding_weak : obj::wasm::symbol_flags::binding_global) |
               obj::wasm::symbol_flags::undefined;
    if (ud.hidden) ws.flags |= obj::wasm::symbol_flags::visibility_hidden;
    if (ud.no_strip) ws.flags |= obj::wasm::symbol_flags::no_strip;
    ws.name = ud.name;
    undef_data_sym_idx[ui] = static_cast<std::uint32_t>(symtab.size());
    symtab.push_back(std::move(ws));
  }

  auto resolve_func_sym_and_wasm_idx = [&](ir::EntityId target) -> std::pair<std::uint32_t, std::uint32_t> {
    const auto k = entity_key(target);
    if (const auto it = entity_to_def_func.find(k); it != entity_to_def_func.end()) {
      return {def_func_sym_idx[it->second], def_func_wasm_idx[it->second]};
    }
    if (const auto it = entity_to_wrapper.find(k); it != entity_to_wrapper.end()) {
      return {wrapper_sym_idx[it->second], wrappers[it->second].wasm_func_index};
    }
    const auto ui = entity_to_undef_func.at(k);
    return {undef_func_sym_idx[ui], ui};
  };

  auto resolve_data_sym_idx = [&](ir::EntityId target) -> std::uint32_t {
    const auto k = entity_key(target);
    if (const auto it = entity_to_def_data.find(k); it != entity_to_def_data.end()) {
      return def_data_sym_idx[seg_idx_by_entity.at(entity_key(data[it->second].entity))];
    }
    if (const auto it = entity_to_data_export.find(k); it != entity_to_data_export.end()) {
      return data_export_sym_idx[it->second];
    }
    return undef_data_sym_idx[entity_to_undef_data.at(k)];
  };

  // 6. Populate WASM_INIT_FUNCS.
  for (const std::size_t di : init_func_defs) {
    const auto& d = data[di];
    const auto [fn_sym_idx, _] = resolve_func_sym_and_wasm_idx(d.relocs[0].target);
    m.linking->init_funcs.push_back({d.init_priority, fn_sym_idx});
  }

  // 7. Populate WASM_COMDAT_INFO (comdat_kind::function uses full Wasm func index; data uses 0-based seg index).
  std::unordered_map<std::string, std::size_t> comdat_idx_by_name;
  auto add_comdat_member = [&](const std::string& group, obj::wasm::comdat_kind kind, std::uint32_t idx) {
    if (group.empty()) return;
    auto [it, inserted] = comdat_idx_by_name.emplace(group, m.linking->comdats.size());
    if (inserted) {
      obj::wasm::comdat_info ci;
      ci.name = group;
      ci.flags = 0;
      m.linking->comdats.push_back(std::move(ci));
    }
    m.linking->comdats[it->second].symbols.push_back({kind, idx});
  };

  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    const Symbol& sym = *lookup_sym(fn.entity);
    const std::string group =
        !fn.comdat_group.empty() ? fn.comdat_group
                                 : ((fn.weak && sym.bind != obj::binding::local) ? sym.name : std::string{});
    add_comdat_member(group, obj::wasm::comdat_kind::function, def_func_wasm_idx[fi]);
  }
  for (const auto& w : wrappers) {
    add_comdat_member(w.comdat_group, obj::wasm::comdat_kind::function, w.wasm_func_index);
  }
  for (std::uint32_t si = 0; si < data_seg_defs.size(); ++si) {
    const auto& d = data[data_seg_defs[si]];
    const Symbol& sym = *lookup_sym(d.entity);
    const std::string group =
        !d.comdat_group.empty() ? d.comdat_group
                                : ((d.weak && sym.bind != obj::binding::local) ? sym.name : std::string{});
    add_comdat_member(group, obj::wasm::comdat_kind::data, si);
  }

  // 8. Patch 5B padded ULEB placeholders inside m.code[bi].expr with object-local Wasm indices
  //    so `wasm-validate` succeeds directly on the relocatable .o, and record pending relocations.
  std::vector<PendingCodeReloc> pending_code_relocs;
  for (std::size_t fi = 0; fi < functions.size(); ++fi) {
    const auto& fn = functions[fi];
    const auto bi = def_func_body_idx[fi];
    auto& expr = m.code[bi].expr;
    auto reloc_in_bounds = [&](std::uint32_t off, std::uint32_t width) noexcept -> bool {
      return !expr.empty() && std::uint64_t{off} + width <= expr.size() - 1u;
    };

    for (const auto& r : fn.code.relocs) {
      obj::wasm::reloc_type rtype = obj::wasm::reloc_type::function_index_leb;
      std::uint32_t ridx = 0;
      std::int64_t raddend = 0;

      switch (r.kind) {
        case RelocKind::function_index_leb: {
          const auto [sym_idx, wasm_idx] = resolve_func_sym_and_wasm_idx(r.target);
          rtype = obj::wasm::reloc_type::function_index_leb;
          ridx = sym_idx;
          if (!reloc_in_bounds(r.offset, 5u)) {
            return std::unexpected(CodegenError{fn.entity, "function_index_leb relocation out of bounds"});
          }
          patch_uleb32_padded5(expr, r.offset, wasm_idx);
          break;
        }
        case RelocKind::table_index_sleb:
        case RelocKind::table_index_sleb64: {
          const auto [sym_idx, _] = resolve_func_sym_and_wasm_idx(r.target);
          rtype = (r.kind == RelocKind::table_index_sleb64) ? obj::wasm::reloc_type::table_index_sleb64
                                                            : obj::wasm::reloc_type::table_index_sleb;
          ridx = sym_idx;
          const std::uint32_t w = obj::wasm::reloc_patch_width(rtype);
          if (!reloc_in_bounds(r.offset, w)) {
            return std::unexpected(CodegenError{fn.entity, "table_index_sleb relocation out of bounds"});
          }
          break;
        }
        case RelocKind::memory_addr_sleb:
        case RelocKind::memory_addr_sleb64: {
          const auto sym_idx = resolve_data_sym_idx(r.target);
          rtype = (r.kind == RelocKind::memory_addr_sleb64) ? obj::wasm::reloc_type::memory_addr_sleb64
                                                            : obj::wasm::reloc_type::memory_addr_sleb;
          ridx = sym_idx;
          raddend = r.addend;
          const std::uint32_t w = obj::wasm::reloc_patch_width(rtype);
          if (!reloc_in_bounds(r.offset, w)) {
            return std::unexpected(CodegenError{fn.entity, "memory_addr_sleb relocation out of bounds"});
          }
          if (!is_64 && (raddend < std::numeric_limits<std::int32_t>::min() ||
                         raddend > std::numeric_limits<std::int32_t>::max())) {
            return std::unexpected(CodegenError{fn.entity, "wasm32 memory_addr_sleb addend overflows int32_t"});
          }
          break;
        }
        case RelocKind::type_index_leb: {
          const std::uint32_t mod_tidx = fn_call_type_map[fi][r.type_index];
          rtype = obj::wasm::reloc_type::type_index_leb;
          ridx = mod_tidx;  // Tool Conventions: type_index_leb indexes m.types directly!
          if (!reloc_in_bounds(r.offset, 5u)) {
            return std::unexpected(CodegenError{fn.entity, "type_index_leb relocation out of bounds"});
          }
          patch_uleb32_padded5(expr, r.offset, mod_tidx);
          break;
        }
        case RelocKind::table_number_leb: {
          rtype = obj::wasm::reloc_type::table_number_leb;
          ridx = *table_sym_idx;
          if (!reloc_in_bounds(r.offset, 5u)) {
            return std::unexpected(CodegenError{fn.entity, "table_number_leb relocation out of bounds"});
          }
          patch_uleb32_padded5(expr, r.offset, *indirect_table_idx);
          break;
        }
        case RelocKind::global_index_leb: {
          rtype = obj::wasm::reloc_type::global_index_leb;
          ridx = *sp_sym_idx;
          if (!reloc_in_bounds(r.offset, 5u)) {
            return std::unexpected(CodegenError{fn.entity, "global_index_leb relocation out of bounds"});
          }
          patch_uleb32_padded5(expr, r.offset, *sp_global_idx);
          break;
        }
      }
      pending_code_relocs.push_back({bi, r.offset, rtype, ridx, raddend});
    }
  }

  for (const auto& w : wrappers) {
    pending_code_relocs.push_back({w.body_index, w.call_imm_offset, obj::wasm::reloc_type::function_index_leb,
                                   def_func_sym_idx[w.orig_fn_index], 0});
  }

  std::vector<PendingDataReloc> pending_data_relocs;
  for (std::uint32_t si = 0; si < data_seg_defs.size(); ++si) {
    const auto& d = data[data_seg_defs[si]];
    for (const auto& r : d.relocs) {
      if (r.function_target) {
        const auto [sym_idx, _] = resolve_func_sym_and_wasm_idx(r.target);
        const auto rtype =
            is_64 ? obj::wasm::reloc_type::table_index_i64 : obj::wasm::reloc_type::table_index_i32;
        pending_data_relocs.push_back({si, static_cast<std::uint32_t>(r.offset), rtype, sym_idx, 0});
      } else {
        const auto sym_idx = resolve_data_sym_idx(r.target);
        const auto rtype =
            is_64 ? obj::wasm::reloc_type::memory_addr_i64 : obj::wasm::reloc_type::memory_addr_i32;
        pending_data_relocs.push_back({si, static_cast<std::uint32_t>(r.offset), rtype, sym_idx, r.addend});
      }
    }
  }

  // 9. Populate target_features (+memory64 on wasm64 ONLY, NEVER on wasm32!).
  {
    std::vector<obj::wasm::target_feature> feats;
    auto add_feat = [&](std::string_view fname) {
      feats.push_back({obj::wasm::feature_prefix::used, std::string(fname)});
    };
    add_feat("bulk-memory");
    add_feat("bulk-memory-opt");
    if (is_64) add_feat("memory64");
    add_feat("multivalue");
    add_feat("mutable-globals");
    add_feat("nontrapping-fptoint");
    add_feat("reference-types");
    add_feat("sign-ext");
    m.target_features = std::move(feats);
    m.target_features_slot = obj::wasm::section_slot::after_late_relocs;
  }

  // 10. Compute exact section/code/data payload offsets and emit non-empty reloc.CODE / reloc.DATA.
  const auto sl = obj::wasm::compute_section_layout(m);
  const auto cl = obj::wasm::compute_code_layout(m);
  const auto dl = obj::wasm::compute_data_layout(m);

  if (!pending_code_relocs.empty()) {
    obj::wasm::reloc_section rsec;
    rsec.name = "CODE";
    rsec.target_section_index = *sl.code;
    rsec.slot = obj::wasm::section_slot::after_linking;
    rsec.order = 0;
    rsec.entries.reserve(pending_code_relocs.size());
    for (const auto& pr : pending_code_relocs) {
      rsec.entries.push_back({pr.type, cl[pr.body_index].expr_offset + pr.expr_offset, pr.index, pr.addend});
    }
    std::ranges::stable_sort(rsec.entries, {}, &obj::wasm::relocation::offset);
    m.relocs.push_back(std::move(rsec));
  }

  if (!pending_data_relocs.empty()) {
    obj::wasm::reloc_section rsec;
    rsec.name = "DATA";
    rsec.target_section_index = *sl.data;
    rsec.slot = obj::wasm::section_slot::after_linking;
    rsec.order = 0;
    rsec.entries.reserve(pending_data_relocs.size());
    for (const auto& pr : pending_data_relocs) {
      rsec.entries.push_back({pr.type, dl[pr.segment_index].bytes_offset + pr.byte_offset, pr.sym_index, pr.addend});
    }
    std::ranges::stable_sort(rsec.entries, {}, &obj::wasm::relocation::offset);
    m.relocs.push_back(std::move(rsec));
  }

  // 11. Build obj::object with o.symbols mirrored identically to obj::wasm::read_object.
  obj::object o;
  o.name = std::move(name);
  o.arch = arch;
  o.symbols.reserve(m.linking->symbols.size());
  for (const auto& ws : m.linking->symbols) {
    if (ws.kind == obj::wasm::symbol_kind::section) continue;
    obj::symbol s;
    s.name = std::string(obj::wasm::symbol_display_name(m, ws));
    if (ws.is_local()) {
      s.bind = obj::binding::local;
    } else if (ws.is_hidden()) {
      s.bind = obj::binding::hidden;
    } else {
      s.bind = obj::binding::global;
    }
    s.weak = ws.is_weak();
    if (!ws.is_undefined()) {
      if (ws.kind == obj::wasm::symbol_kind::data) {
        s.section = ws.is_common() ? 0u : ws.segment;
        s.offset = ws.is_common() ? 0u : ws.offset;
        s.object_size = ws.size;
      } else {
        s.section = 0u;
        s.offset = ws.index;
        if (ws.kind == obj::wasm::symbol_kind::function) s.function_size = 0u;
      }
    }
    o.symbols.push_back(std::move(s));
  }
  o.wasm = std::move(m);
  return o;
}

std::expected<obj::object, CodegenError> codegen(const Unit& unit, obj::target arch) {
  if (!obj::is_wasm(arch)) {
    return std::unexpected(CodegenError{ir::EntityId::none, "wasm::codegen requires wasm32 or wasm64 target"});
  }
  std::vector<CompiledFunction> compiled;
  compiled.reserve(unit.functions.size());
  for (const auto& fd : unit.functions) {
    auto mc = compile_function(fd.body);
    if (!mc) return std::unexpected(CodegenError{fd.entity, std::move(mc.error())});
    compiled.push_back({fd.entity, std::move(*mc), fd.weak, fd.comdat_group, fd.aliases, fd.main_argc_argv_wrapper});
  }
  return assemble(unit.name, compiled, unit.data, unit.symbols, arch);
}

}  // namespace ycxx::wasm
