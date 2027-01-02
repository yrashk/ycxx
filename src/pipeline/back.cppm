// The back half of a translation unit's pipeline (#43, #63) as engine queries: every function
// definition through `function_ir` (ycxx.irgen), `lower` (ycxx.ir.lower), its optimization unit,
// `optimized` at level 0 and `codegen`, then `tu(TU)`, whose value is the object
// (`ycxx.obj`) with every variable definition and string literal in it. An edit to one function's
// body re-executes that function's cells, `tu` and the link; every other function's cells stay
// green, because each reads its definition through a projection that backdates (§A1.8).
//
// The cells (query-engine design §A8, optimization design §10):
//
//   tu_unit(TU)              the unit's definitions: the front end's (TuFront) or one given
//   function_source(TU, F)   F's definition, projected out of the unit
//   function_gen(TU, F)      function_ir: L1 body and debug information; `function_ir(TU, F)` and
//                            `function_debug(TU, F)` project the two apart
//   lower(TU, F)             L1 → L2, through `layout`
//   unit(TU, F)              the optimization unit: F's L2 with an empty inline candidate set, and
//                            which of its references this TU defines; its value is the unit's
//                            fingerprint, the unit itself is in a content-addressed store
//   optimized(unit, target, level)  level 0: selection, slot allocation and emission
//   codegen(TU, F, mode)     best_available(unit, B, S) over the opt_cache_snapshot input S
//   tu(TU)                   the object, in definition order (§A5.3), and the first-demand table
//   layout                   `layout_type(T)`, `layout_step(T, s)`, `layout_constant(c)` (cheap)
//
// Per-unit cells give the per-function ones what they read of the whole unit, so that an edit
// re-runs them cheaply or not at all (#938): `UnitIndexQ` (where each definition and entity is),
// `UnitFunctionFactsQ` (the constexpr and variadic functions irgen asks about), `UnitShapeIndex`
// (`layout`'s lookup of classes and enumerations) and `SymbolAccessQ(TU, E)` (how the unit's
// code addresses one entity, read by `unit`).
//
// What a query reads besides its key and fetches: the process's interners, sema's constants and
// the default target for pre-built units, bound by whoever owns them (`Universe`); handles in values are
// numbers in those interners, so a cell's value is meaningful only with them (#17 persists them).
//
// The Linux ABI subset admits scalar integer and pointer types in function signatures.
export module ycxx.pipeline:back;

import std;
import ycxx.ast;
import ycxx.cm;
import ycxx.engine;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.ir.legalize;
import ycxx.ir.lower;
import ycxx.irgen;
import ycxx.items;
import ycxx.json;
import ycxx.obj;
import ycxx.obj.wasm;
import ycxx.pp;
import ycxx.sema;
import ycxx.target.aarch64;
import ycxx.target.wasm;
import ycxx.target.x86_64;
import :diagnostic;
import :lines;
import :mangle;
import :tuning;

export namespace ycxx::pipeline {

namespace ast = ycxx::ast;
namespace ir = ycxx::ir;

using ast::ConstId;
using ast::EntityId;
using ast::QualType;

// What the back end asks of constants beyond integers and null pointers (ast.md §5.5): string
// literal objects and address constants. The front end answers from its value interner; tests
// answer from tables.
class Constants {
 public:
  virtual ~Constants() = default;
  // The element type and code units of a string literal object, including the terminating null.
  struct StringObject {
    ast::Builtin element;
    std::vector<std::uint32_t> units;
  };
  virtual std::optional<StringObject> string_object(ConstId c) const = 0;
  // An address constant: its base (`VString` or `VEntity`) and byte offset.
  struct Address {
    ConstId object = ConstId::none;
    std::int64_t offset = 0;
  };
  virtual std::optional<Address> address(ConstId c) const = 0;
  // The address of a string literal object, as `function_ir` asks for it (`Facts::string_address`).
  virtual ConstId address_of(ConstId object) = 0;
};

// An entity the translation unit declares (or defines): what its symbol is made of.
// These symbols use special Itanium encodings (Itanium C++ ABI §5.1.4.1-§5.1.4.3).
enum class Special : std::uint8_t {
  none, constructor, destructor, virtual_table, deleting_destructor, type_info, base_object_destructor, base_object_constructor,
  template_parameter_object,
  vtt,  // a class's VTT (Itanium C++ ABI §2.6.2)
  // `scope` is its target: `Th <offset> _`, or `Tv <offset> _ <vcall offset> _`, before the
  // target's encoding (§5.1.4.2)
  this_adjusting_entry,
  // WebAssembly `void(void*)` `__cxa_atexit` trampoline for a destructor (`scope` is the destructor).
  wasm_atexit_wrapper
};
struct Entity {
  EntityId id = EntityId::none;
  std::string name;  // its identifier
  QualType type{};
  bool is_function = false;
  ast::LangLinkage lang = ast::LangLinkage::cxx;
  ast::Linkage linkage = ast::Linkage::external;
  bool is_constexpr = false;
  std::optional<ast::Loc> at;  // its first declarator, for diagnostics
  EntityId scope = EntityId::none;  // the enclosing namespace or class
  Special special = Special::none;
  // An inheriting constructor ([class.inhctor.init]): the base whose constructor it inherits,
  // which its <ctor-dtor-name> encodes (`CI1 <base type>`, Itanium C++ ABI §5.1.4.3).
  EntityId inherited_base = EntityId::none;
  std::int64_t this_adjustment = 0;  // a this-adjusting entry's (negative: toward the derived object)
  std::uint32_t vcall_offset = 0;    // a virtual this-adjusting entry's, in bytes before the address point
  // A function template specialization: its template's function type and its template arguments,
  // which its name encodes (Itanium §5.1.5.7–8).
  std::optional<QualType> template_type{};
  std::vector<ast::TemplateArg> template_args{};
  std::vector<ast::TemplateParamSema> template_params{};  // its template's head
  // BOOTSTRAP: std::vector<bool>: GCC 16 writes a module unit exporting one that importers cannot read
  // (#1705). Intended: `std::vector<bool> template_same_heads{};`
  std::vector<std::uint8_t> template_same_heads{};  // by argument: see `TemplateSpec`
  ast::WrittenConstraint template_head_constraint{}, template_trailing_constraint{};
  // A non-template member function's trailing requires-clause, which its name encodes (#1417).
  ast::WrittenConstraint trailing_constraint{};
  // A member function with an explicit object parameter ([dcl.fct]/6), whose name says so (`H`).
  bool explicit_object = false;
  // A GNU asm label: the symbol exactly as written (docs/EXTENSIONS.md); empty if none.
  std::string asm_label{};
  std::optional<ast::Loc> asm_label_at{};
  // A static local ([stmt.dcl]/3), or with `guard` its guard variable: the function it is local
  // to, whose <encoding> its <local-name> begins with, and its number among that function's
  // statics of its name (Itanium C++ ABI §5.1.6, §3.3.3).
  EntityId local_function = EntityId::none;
  std::uint32_t discriminator = 0;
  bool guard = false;
  // The guard variable of a variable with vague linkage that is initialized or destroyed by code
  // ([basic.start.dynamic]): `_ZGV` and the variable's <encoding> (Itanium C++ ABI §2.8, §5.1.4.6).
  EntityId guarded_variable = EntityId::none;
  // The mangled parameter types tie this ordinary C++ function to the unit (#582).
  bool local_parameter_binding = false;
  bool hidden = false;  // GNU hidden visibility: ELF STV_HIDDEN, Mach-O private extern (#602, #124)
  bool nonthrowing = false;  // including implicit exception specifications on destructors
  bool weak_reference = false;  // explicit GNU weak binding for an undefined ELF object
  bool unsupported_class_parameter_signature = false;
  bool inline_function = false;
  bool namespace_static = false;
  ast::SeqId<ast::TemplateParamSema> generic_invoker_head{};
  bool non_static_member = false;  // set on Wasm for address-only member function signatures
  bool used = false;               // __attribute__((used)) -> WASM_SYM_NO_STRIP
  std::string export_name{};       // __attribute__((export_name("...")))
  std::string import_module{};     // __attribute__((import_module("...")))
  std::string import_name{};       // __attribute__((import_name("...")))

  bool has_local_binding() const {
    return linkage == ast::Linkage::internal || local_parameter_binding ||
           (linkage == ast::Linkage::none && local_function != EntityId::none);
  }
};
void hash_into(Hasher& h, const Entity& e) noexcept {
  hash_append(h, e.id);
  hash_append(h, e.name);
  hash_append(h, e.type);
  hash_append(h, e.is_function);
  hash_append(h, e.lang);
  hash_append(h, e.linkage);
  hash_append(h, e.is_constexpr);
  hash_append(h, e.at);
  hash_append(h, e.scope);
  hash_append(h, e.special);
  hash_append(h, e.this_adjustment);
  hash_append(h, e.vcall_offset);
  hash_append(h, e.template_type);
  hash_append(h, e.template_args);
  hash_append(h, e.template_params);
  hash_append(h, e.template_same_heads);
  hash_append(h, e.template_head_constraint);
  hash_append(h, e.template_trailing_constraint);
  hash_append(h, e.trailing_constraint);
  hash_append(h, e.explicit_object);
  hash_append(h, e.asm_label);
  hash_append(h, e.asm_label_at);
  hash_append(h, e.local_function);
  hash_append(h, e.discriminator);
  hash_append(h, e.guard);
  hash_append(h, e.guarded_variable);
  hash_append(h, e.local_parameter_binding);
  hash_append(h, e.hidden);
  hash_append(h, e.nonthrowing);
  hash_append(h, e.weak_reference);
  hash_append(h, e.unsupported_class_parameter_signature);
  hash_append(h, e.inline_function);
  hash_append(h, e.namespace_static);
  hash_append(h, e.generic_invoker_head);
  if (e.non_static_member) h.uint(std::uint8_t{1});
  if (e.used) h.uint(std::uint8_t{2});
  if (!e.export_name.empty()) { h.uint(std::uint8_t{3}); hash_append(h, e.export_name); }
  if (!e.import_module.empty()) { h.uint(std::uint8_t{4}); hash_append(h, e.import_module); }
  if (!e.import_name.empty()) { h.uint(std::uint8_t{5}); hash_append(h, e.import_name); }
}
void serialize_into(engine::Sink& out, const Entity& e) {
  engine::serialize(out, e.id);
  engine::serialize(out, e.name);
  engine::serialize(out, e.type);
  engine::serialize(out, e.is_function);
  engine::serialize(out, e.lang);
  engine::serialize(out, e.linkage);
  engine::serialize(out, e.is_constexpr);
  engine::serialize(out, e.at);
  engine::serialize(out, e.scope);
  engine::serialize(out, e.special);
  engine::serialize(out, e.this_adjustment);
  engine::serialize(out, e.vcall_offset);
  engine::serialize(out, e.template_type);
  engine::serialize(out, e.template_args);
  engine::serialize(out, e.template_params);
  engine::serialize(out, e.template_same_heads);
  engine::serialize(out, e.template_head_constraint);
  engine::serialize(out, e.template_trailing_constraint);
  engine::serialize(out, e.trailing_constraint);
  engine::serialize(out, e.explicit_object);
  engine::serialize(out, e.asm_label);
  engine::serialize(out, e.asm_label_at);
  engine::serialize(out, e.local_function);
  engine::serialize(out, e.discriminator);
  engine::serialize(out, e.guard);
  engine::serialize(out, e.guarded_variable);
  engine::serialize(out, e.local_parameter_binding);
  engine::serialize(out, e.hidden);
  engine::serialize(out, e.nonthrowing);
  engine::serialize(out, e.weak_reference);
  engine::serialize(out, e.unsupported_class_parameter_signature);
  engine::serialize(out, e.inline_function);
  engine::serialize(out, e.namespace_static);
  engine::serialize(out, e.generic_invoker_head);
  engine::serialize(out, e.non_static_member);
  engine::serialize(out, e.used);
  engine::serialize(out, e.export_name);
  engine::serialize(out, e.import_module);
  engine::serialize(out, e.import_name);
}
Entity deserialize_from(engine::Source& in, std::type_identity<Entity>) {
  Entity e;
  e.id = engine::deserialize<decltype(e.id)>(in);
  e.name = engine::deserialize<decltype(e.name)>(in);
  e.type = engine::deserialize<decltype(e.type)>(in);
  e.is_function = engine::deserialize<decltype(e.is_function)>(in);
  e.lang = engine::deserialize<decltype(e.lang)>(in);
  e.linkage = engine::deserialize<decltype(e.linkage)>(in);
  e.is_constexpr = engine::deserialize<decltype(e.is_constexpr)>(in);
  e.at = engine::deserialize<decltype(e.at)>(in);
  e.scope = engine::deserialize<decltype(e.scope)>(in);
  e.special = engine::deserialize<decltype(e.special)>(in);
  e.this_adjustment = engine::deserialize<decltype(e.this_adjustment)>(in);
  e.vcall_offset = engine::deserialize<decltype(e.vcall_offset)>(in);
  e.template_type = engine::deserialize<decltype(e.template_type)>(in);
  e.template_args = engine::deserialize<decltype(e.template_args)>(in);
  e.template_params = engine::deserialize<decltype(e.template_params)>(in);
  e.template_same_heads = engine::deserialize<decltype(e.template_same_heads)>(in);
  e.template_head_constraint = engine::deserialize<decltype(e.template_head_constraint)>(in);
  e.template_trailing_constraint = engine::deserialize<decltype(e.template_trailing_constraint)>(in);
  e.trailing_constraint = engine::deserialize<decltype(e.trailing_constraint)>(in);
  e.explicit_object = engine::deserialize<decltype(e.explicit_object)>(in);
  e.asm_label = engine::deserialize<decltype(e.asm_label)>(in);
  e.asm_label_at = engine::deserialize<decltype(e.asm_label_at)>(in);
  e.local_function = engine::deserialize<decltype(e.local_function)>(in);
  e.discriminator = engine::deserialize<decltype(e.discriminator)>(in);
  e.guard = engine::deserialize<decltype(e.guard)>(in);
  e.guarded_variable = engine::deserialize<decltype(e.guarded_variable)>(in);
  e.local_parameter_binding = engine::deserialize<decltype(e.local_parameter_binding)>(in);
  e.hidden = engine::deserialize<decltype(e.hidden)>(in);
  e.nonthrowing = engine::deserialize<decltype(e.nonthrowing)>(in);
  e.weak_reference = engine::deserialize<decltype(e.weak_reference)>(in);
  e.unsupported_class_parameter_signature = engine::deserialize<decltype(e.unsupported_class_parameter_signature)>(in);
  e.inline_function = engine::deserialize<decltype(e.inline_function)>(in);
  e.namespace_static = engine::deserialize<decltype(e.namespace_static)>(in);
  e.generic_invoker_head = engine::deserialize<decltype(e.generic_invoker_head)>(in);
  e.non_static_member = engine::deserialize<decltype(e.non_static_member)>(in);
  e.used = engine::deserialize<decltype(e.used)>(in);
  e.export_name = engine::deserialize<decltype(e.export_name)>(in);
  e.import_module = engine::deserialize<decltype(e.import_module)>(in);
  e.import_name = engine::deserialize<decltype(e.import_name)>(in);
  return e;
}

// Certified on the typed definition, before IR drops lifetime information.
enum class UnwindEligibility : std::uint8_t { none, cleanup_free, cleanup_free_with_throw, hosted_catch, hosted_cleanup };

struct HostedCatch {
  EntityId callee;  // checked against the complete unit
  std::optional<std::uint32_t> int_binding{};  // empty for a catch-all
};

// A function definition: what `function_ir(F)` reads (irgen::FunctionInput, without a thunk's
// locals).
struct FunctionDef {
  EntityId entity = EntityId::none;
  ast::DeclSema decl{};
  ast::BodySema body{};
  ast::ItemId item{};
  std::uint32_t body_offset = 0;  // the declaration part's length in tokens
  std::optional<QualType> this_type{};  // a non-static member function's
  // Its static locals' guard variables and the runtime functions their initialization calls
  // ([stmt.dcl]/3; irgen::FunctionInput).
  std::vector<irgen::FunctionInput::StaticGuard> guards{};
  EntityId guard_acquire = EntityId::none, guard_release = EntityId::none, atexit = EntityId::none, dso = EntityId::none;
  EntityId guard_abort = EntityId::none;  // with `unwind_cleanups` (#1932)
  bool unwind_throws = false;              // with `unwind_cleanups`: it has a throw-expression (#2162)
  // A definition with vague linkage (Itanium C++ ABI §5.2), which every unit using it may emit: a
  // weak definition, coalesced by the linker (ELF #422, Mach-O #124). `front`'s `vague_linkage`
  // decides it for the whole unit.
  bool coalesced = false;
  // Defined in every unit that uses it whether or not a declaration says `inline`: an
  // instantiation ([temp.inst], [temp.explicit]), a closure type's member
  // ([expr.prim.lambda.closure]) or an implicitly defined special member ([special]).
  bool vague = false;
  bool explicit_weak = false;  // an ordinary non-inline definition (#937)
  UnwindEligibility unwind = UnwindEligibility::none;
  std::optional<HostedCatch> hosted_catch{};
  ast::NodeId cleanup_call = ast::NodeId::none;
  EntityId destructor_table = EntityId::none;  // the primary table installed by D1 and D2
  // The primary table a dynamic class's constructor installs after its base subobject (#309).
  EntityId constructor_table = EntityId::none;
  // The secondary vptrs installed with `constructor_table` or `destructor_table` (#1154).
  std::vector<irgen::FunctionInput::SecondaryVptr> secondary_vptrs{};
  std::uint64_t address_point = 0;  // `irgen::FunctionInput::address_point`
  // A base-object variant of a class with virtual bases (#1780): `irgen::FunctionInput::vtt_parameter`.
  bool vtt_parameter = false;
  std::vector<EntityId> skipped_bases{};
  std::vector<irgen::FunctionInput::VttVptr> vtt_vptrs{};    // `irgen::FunctionInput::vtt_vptrs`
  std::vector<irgen::FunctionInput::BaseEntry> base_entries{};  // `irgen::FunctionInput::base_entries`
  EntityId vtt_table = EntityId::none;                        // `irgen::FunctionInput::vtt_table`
  // A this-adjusting entry of a secondary table: calls this target with `this` moved (#1154).
  EntityId adjusted_target = EntityId::none;
  std::int64_t this_adjustment = 0;
  std::uint32_t vcall_offset = 0;  // `irgen::FunctionInput::vcall_offset`
  bool emit_if_referenced = false;  // an eligible immediate definition (#1097)
  // A named namespace-scope immediate function template instance without local statics or closures.
  bool plain_immediate_template = false;
  bool private_constexpr = false;  // a candidate for demand-driven inline emission (#1174)
  bool unsupported_class_parameter_abi = false;
  // A potentially throwing x86-64 Linux definition outside the certified shapes above: its calls
  // can unwind to landing pads that destroy pending objects (irgen::FunctionInput, #1929).
  bool unwind_cleanups = false;
  // With `unwind_cleanups`: its body has a try block or a `throw;`, and the unit declares the
  // handler runtime for them (irgen::FunctionInput::catches, #2184).
  bool catches = false;
  // With `catches`: the types its handlers name whose `type_info` the unit certified,
  // unqualified and sorted, and `std::terminate` (irgen::FunctionInput, #2454).
  std::vector<QualType> handler_types{};
  EntityId terminate = EntityId::none;
  EntityId openmp_runtime = EntityId::none;
  EntityId openmp_parallel_runtime = EntityId::none;
};

// A variable definition at namespace scope with its constant initializer, or `ConstId::none` for
// zero-initialization ([basic.start.static]).
struct Variable {
  EntityId entity = EntityId::none;
  QualType type{};
  ConstId init = ConstId::none;
  std::optional<ast::Loc> at;  // its declarator, for diagnostics
  bool dynamic = false;  // also initialized by code ([basic.start.dynamic]): writable, if const
  bool coalesced = false;  // an external definition with vague linkage, weak (#432, #903, #1928)
  bool inline_definition = false;
  // Initialized under a guard variable, or one: a static local ([stmt.dcl]/3), or a variable with
  // vague linkage initialized or destroyed by code ([basic.start.dynamic]). Each unit's definition
  // may then be weak although written at run time, since only the first initialization runs.
  bool guarded = false;
  bool explicit_weak = false;
  std::uint32_t align = 0;
};
void hash_into(Hasher& h, const Variable& v) noexcept {
  hash_append(h, v.entity);
  hash_append(h, v.type);
  hash_append(h, v.init);
  hash_append(h, v.at);
  hash_append(h, v.dynamic);
  hash_append(h, v.coalesced);
  hash_append(h, v.inline_definition);
  hash_append(h, v.guarded);
  if (v.explicit_weak) h.uint(std::uint8_t{1});
  if (v.align != 0) { h.uint(std::uint8_t{2}); hash_append(h, v.align); }
}
void serialize_into(engine::Sink& out, const Variable& v) {
  engine::serialize(out, v.entity);
  engine::serialize(out, v.type);
  engine::serialize(out, v.init);
  engine::serialize(out, v.at);
  engine::serialize(out, v.dynamic);
  engine::serialize(out, v.coalesced);
  engine::serialize(out, v.inline_definition);
  engine::serialize(out, v.guarded);
  engine::serialize(out, v.explicit_weak);
  engine::serialize(out, v.align);
}
Variable deserialize_from(engine::Source& in, std::type_identity<Variable>) {
  Variable v;
  v.entity = engine::deserialize<decltype(v.entity)>(in);
  v.type = engine::deserialize<decltype(v.type)>(in);
  v.init = engine::deserialize<decltype(v.init)>(in);
  v.at = engine::deserialize<decltype(v.at)>(in);
  v.dynamic = engine::deserialize<decltype(v.dynamic)>(in);
  v.coalesced = engine::deserialize<decltype(v.coalesced)>(in);
  v.inline_definition = engine::deserialize<decltype(v.inline_definition)>(in);
  v.guarded = engine::deserialize<decltype(v.guarded)>(in);
  v.explicit_weak = engine::deserialize<decltype(v.explicit_weak)>(in);
  v.align = engine::deserialize<decltype(v.align)>(in);
  return v;
}

// The classes and enumerations a unit defines, as `layout` reads them: a class's non-static data
// members' types in declaration order, an enumeration's underlying type. Each unit's own, from
// its front end (#115): entities are program-wide, but one session may see different definitions
// of one (several programs, or an edit), and the records follow the unit's source.
struct ClassShape {
  EntityId entity = EntityId::none;
  std::vector<QualType> fields;
  std::vector<EntityId> bases;  // its direct base classes, in declaration order
  bool union_ = false;  // every member at offset 0 ([class.union]/2)
  bool pod = true;      // POD for layout (`ast::record_layout`)
  std::uint8_t explicit_alignment = 0;
  // Trivially copyable for calls ([class.temporary]/3): no non-trivial copy constructor or
  // destructor, and the copy not deleted, so the calling convention may pass it in registers.
  bool trivial_calls = true;
  bool gcc_stack_calls = false;  // GCC's System V MEMORY class for an implicit deletion
  std::vector<std::uint8_t> bit_widths{};  // parallel to fields, empty for ordinary records
  std::vector<std::pair<std::uint8_t, std::uint8_t>> wide_bit_fields{};  // extent and alignment
  std::vector<sema::UnnamedBitFieldRec> unnamed_bit_fields{};  // [class.bit]/2, layout only
  std::vector<std::uint32_t> overlapping_fields{};  // [[no_unique_address]] ([intro.object])
  bool layout_uncertain = false;  // source packing or alignment that native layout does not apply
  bool copy_abi_unknown = false;   // no ABI classification for this defaulted copy
  // `trivial_calls` false that the destructor and copy and move constructors, taken one by one,
  // do not confirm: an unknown one, or one explicitly defaulted and trivial that the call rule
  // still counts as user-declared (#641).
  bool calls_abi_uncertain = false;
  bool layout_requires_virtual_support = false;
  bool has_mutable_field = false;
  std::uint8_t clang_weak_alignment = 0;
  sema::PeerVirtualLayout peer_virtual_layout = sema::PeerVirtualLayout::none;
  EntityId peer_automatic_primary_base = EntityId::none;
  bool dynamic_root = false;  // a dynamic class whose own vptr is at offset zero (#309)
  std::uint32_t dynamic_primary = 0;  // a dynamic class's primary base, allocated first (#1154)
  std::optional<sema::VirtualBaseLayout> vbase_layout{};  // a class with virtual bases (#310)
  std::vector<ast::NameId> field_names{};
  bool plain_ownership_record = false;
  EntityId ownership_destructor = EntityId::none;
  EntityId nonthrowing_destructor = EntityId::none;
  EntityId destructor = EntityId::none;  // none when trivial ([class.dtor]/8)
  std::vector<std::uint8_t> field_alignments{};  // parallel to fields when a member strengthens alignment
};
struct EnumShape {
  EntityId entity = EntityId::none;
  QualType underlying{};
  bool layout_uncertain = false;
};
struct Shapes {
  std::vector<ClassShape> classes;  // in order of definition
  std::vector<EnumShape> enums;
};

// The table this unit owns, as established by its complete declaration set. This does
// not depend on the functions' bodies or whether this unit ever uses the table.
struct OwnedVirtualTable {
  EntityId entity;
  std::vector<EntityId> slots;  // in slot order, starting with the key function in the admitted profiles
  EntityId primary_base = EntityId::none;
  bool peer_base_rtti = false;  // a peer's key owns the primary base descriptor
};

// A construction table group of a class with virtual bases (Itanium C++ ABI §2.6.3): the table
// group of base `base` at `offset` in the class, with the class's virtual base offsets, each
// table's offset-to-top relative to the base subobject, and the base's RTTI.
struct ConstructionTable {
  std::int64_t offset_to_top = 0;
  std::vector<std::int64_t> offsets{};  // vbase and vcall offsets, nearest the address point first
  std::uint32_t slots = 0;  // its entries, after the class's own tables' in `DynamicTable::slots`
};
struct ConstructionGroup {
  EntityId base = EntityId::none;
  std::uint64_t offset = 0;
  std::vector<ConstructionTable> tables{};
};
// A VTT entry (§2.6.2): an address point, in bytes, in the class's own table group or in
// construction group `*group`.
struct VttEntry {
  std::optional<std::uint32_t> group{};
  std::uint64_t address_point = 0;
};

// A dynamic class's primary table and RTTI this unit defines (Itanium C++ ABI §2.5.2, §2.9.5,
// §5.2.3): strong in the unit defining the key function, else weak in every unit that defines the
// class. `slots` holds the function entries (D1 and D0 for a virtual destructor, the pure virtual
// handler for a pure one).
struct DynamicTable {
  EntityId entity;  // the virtual table
  EntityId cls;
  std::vector<EntityId> slots;  // the primary table's, then each secondary table's (#1154)
  EntityId base = EntityId::none;  // the single public base at offset zero, whose RTTI the descriptor names
  bool weak = false;
  bool rtti_only = false;  // a keyless base's descriptor for a derived one, its table not used here
  // The secondary tables after the primary one: each one's offset-to-top and number of slots.
  std::vector<std::pair<std::int64_t, std::uint32_t>> secondaries{};
  // A `__vmi_class_type_info` descriptor (§2.9.5): its flags and its direct bases' (base, offset_flags).
  bool vmi = false;
  std::uint32_t vmi_flags = 0;
  std::vector<std::pair<EntityId, std::int64_t>> vmi_bases{};
  std::vector<std::int64_t> offsets{};  // primary table, entry i is i + 3 words before its address point
  std::vector<std::vector<std::int64_t>> secondary_offsets{};
  std::vector<ConstructionGroup> construction_groups{};
  std::vector<VttEntry> vtt{};  // empty: no VTT
};

struct AsmHiddenSymbol {
  std::string name;
  ast::Loc at;
};

// An initialization function ([basic.start.dynamic] or __attribute__((constructor))) with its
// startup slot and optional priority (default 65535).
struct InitFunction {
  EntityId function = EntityId::none;
  EntityId slot = EntityId::none;
  std::uint32_t priority = 65535;
};
void hash_into(Hasher& h, const InitFunction& f) noexcept {
  hash_append(h, f.function);
  hash_append(h, f.slot);
  if (f.priority != 65535) hash_append(h, f.priority);
}
void serialize_into(engine::Sink& out, const InitFunction& f) {
  engine::serialize(out, f.function);
  engine::serialize(out, f.slot);
  engine::serialize(out, f.priority);
}
InitFunction deserialize_from(engine::Source& in, std::type_identity<InitFunction>) {
  InitFunction f;
  f.function = engine::deserialize<decltype(f.function)>(in);
  f.slot = engine::deserialize<decltype(f.slot)>(in);
  f.priority = engine::deserialize<decltype(f.priority)>(in);
  return f;
}

// A translation unit's definitions and declarations, in the order of their items.
struct TranslationUnit {
  std::string name;  // the object's name, for diagnostics
  std::vector<Entity> entities;
  std::vector<FunctionDef> functions;  // the definitions
  std::vector<Variable> variables;     // the definitions
  EntityId main = EntityId::none;      // the program's `main`, if this unit defines it
  // Its initialization functions ([basic.start.dynamic] and __attribute__((constructor))), in order.
  std::vector<InitFunction> init_functions;
  std::optional<ast::Loc> duplicate_c_definition;  // GCC mode defers the error to native emission
  std::optional<ast::Loc> module_dynamic_initialization;
  bool front_failed = false;           // the front end reported errors: nothing to compile
  bool virtual_emission_blocked = false;
  std::optional<ast::Loc> virtual_declaration;
  // The first constructor, destructor or virtual function of a class with virtual bases (#310).
  std::optional<ast::Loc> virtual_base_emission;
  std::optional<ast::Loc> unsupported_typed_dynamic_cast;
  std::optional<ir::ThrowRuntime> throw_runtime;
  std::optional<ir::CatchAllRuntime> catch_runtime;
  EntityId cleanup_resume = EntityId::none;
  std::optional<OwnedVirtualTable> owned_virtual_table;
  std::vector<DynamicTable> dynamic_tables;  // in class definition order: a base before its derived classes
  std::set<EntityId> keyless_type_info;  // owned root descriptors for typed casts and exception objects
  // The written complete-object definitions whose ELF base-object entries share their code.
  std::set<EntityId> base_object_variants;
  std::vector<AsmHiddenSymbol> asm_hidden_symbols;
  bool has_raw_linkage_names = false;  // written asm labels or attributes with raw names
  // The declared heads of class templates whose own arguments may appear in symbols.
  std::map<EntityId, ast::SeqId<ast::TemplateParamSema>> class_template_parameters{};
  std::map<EntityId, std::pair<ast::Loc, ast::SeqId<ast::TemplateArg>>> class_template_spellings{};
  std::vector<EntityId> written_constraint_lambdas;
};

// What failed during native emission, at a location in an item when there is one.
struct BackError {
  std::optional<ast::Loc> at;
  std::string message;
  std::optional<SourcePosition> source{};
  std::optional<DiagnosticSource> range{};
  std::string help{};

  Message diagnostic() const {
    std::optional<std::uint32_t> offset;
    if (source) offset = source->offset;
    return {.offset = offset, .text = message, .where = source ? source->where : std::string{},
            .source = range, .help = help};
  }
  std::string detail() const {
    std::string out;
    diagnostic().append_trace_error(out, nullptr);
    return out;
  }
};

// An L2 body as a value. Its origin map is a class, so the body is fingerprinted and serialized
// field by field here, the map node by node.
struct L2Body {
  l2::Function f;
};
void hash_into(Hasher& h, const L2Body& b) {
  const l2::Function& f = b.f;
  hash_append(h, f.blocks);
  hash_append(h, f.nodes);
  hash_append(h, f.values);
  hash_append(h, f.operands);
  hash_append(h, f.imms);
  hash_append(h, f.succs);
  hash_append(h, f.results);
  h.uint(f.indirect_result);  // where the class result's address arrives (x8, or RDI and back in RAX)
  hash_append(h, f.handler_chains);
  hash_append(h, f.type_table);
  if (f.pointer_bytes != 8) h.uint(f.pointer_bytes);
  if (!f.function_symbols.empty()) {
    h.uint(f.function_symbols.size());
    for (EntityId e : f.function_symbols) h.uint(ir::raw(e));
  }
  h.uint(f.origins.size());
  for (std::uint32_t n = 0; n < f.origins.size(); ++n) hash_append(h, f.origins.of(ir::NodeId(n)));
}
void serialize_into(engine::Sink& out, const L2Body& b) {
  const l2::Function& f = b.f;
  engine::serialize(out, f.blocks);
  engine::serialize(out, f.nodes);
  engine::serialize(out, f.values);
  engine::serialize(out, f.operands);
  engine::serialize(out, f.imms);
  engine::serialize(out, f.succs);
  engine::serialize(out, f.results);
  engine::serialize(out, f.indirect_result);
  engine::serialize(out, f.handler_chains);
  engine::serialize(out, f.type_table);
  engine::serialize(out, f.pointer_bytes);
  engine::serialize(out, f.function_symbols);
  std::vector<std::vector<ir::Origin>> origins;
  for (std::uint32_t n = 0; n < f.origins.size(); ++n) origins.emplace_back(std::from_range, f.origins.of(ir::NodeId(n)));
  engine::serialize(out, origins);
}
L2Body deserialize_from(engine::Source& in, std::type_identity<L2Body>) {
  L2Body b;
  l2::Function& f = b.f;
  f.blocks = engine::deserialize<decltype(f.blocks)>(in);
  f.nodes = engine::deserialize<decltype(f.nodes)>(in);
  f.values = engine::deserialize<decltype(f.values)>(in);
  f.operands = engine::deserialize<decltype(f.operands)>(in);
  f.imms = engine::deserialize<decltype(f.imms)>(in);
  f.succs = engine::deserialize<decltype(f.succs)>(in);
  f.results = engine::deserialize<decltype(f.results)>(in);
  f.indirect_result = engine::deserialize<decltype(f.indirect_result)>(in);
  f.handler_chains = engine::deserialize<decltype(f.handler_chains)>(in);
  f.type_table = engine::deserialize<decltype(f.type_table)>(in);
  f.pointer_bytes = engine::deserialize<decltype(f.pointer_bytes)>(in);
  if (f.pointer_bytes != 4 && f.pointer_bytes != 8) in.fail();
  f.function_symbols = engine::deserialize<decltype(f.function_symbols)>(in);
  f.origins = ir::OriginMap(engine::deserialize<std::vector<std::vector<ir::Origin>>>(in));
  return b;
}

// L2 bodies of optimization units, by fingerprint: the interned large values of optimization.md
// §2.4, so that `optimized` is keyed by what it compiles, not by where it came from.
struct OptUnit {
  L2Body body;
  std::vector<ir::EntityId> local;  // directly addressable references, sorted by handle
  std::vector<ir::EntityId> got_symbols;  // addresses using the ELF GOT, sorted by handle
  // The inline candidates and callee summaries of §2.4 come with level 1.
};
class UnitStore {
 public:
  Fp128 add(OptUnit u) {
    Fp128 fp = fingerprint(u);
    std::scoped_lock lock(m_);
    units_.try_emplace(fp, std::move(u));
    return fp;
  }
  const OptUnit& at(Fp128 fp) const {
    std::scoped_lock lock(m_);
    return units_.at(fp);
  }
  const OptUnit* find(Fp128 fp) const {
    std::scoped_lock lock(m_);
    const auto it = units_.find(fp);
    return it == units_.end() ? nullptr : &it->second;
  }

 private:
  mutable std::mutex m_;
  std::map<Fp128, OptUnit> units_;  // node-based: references stay valid as units are added
};

// The object format and machine code of a target: Mach-O for arm64 Darwin, ELF for Linux, Wasm for WebAssembly.
constexpr obj::target object_target(const ast::Target& target) {
  if (target.triple == ast::x86_64_linux.triple) return obj::target::x86_64_linux;
  if (target.triple == ast::aarch64_linux.triple) return obj::target::aarch64_linux;
  if (target.architecture == ast::Architecture::wasm32) return obj::target::wasm32;
  if (target.architecture == ast::Architecture::wasm64) return obj::target::wasm64;
  return obj::target::aarch64_macos;
}
// The source target of an object target, whose semantic world holds its records.
constexpr const ast::Target& source_target(obj::target t) {
  switch (t) {
    case obj::target::x86_64_linux: return ast::x86_64_linux;
    case obj::target::aarch64_linux: return ast::aarch64_linux;
    case obj::target::wasm32: return ast::wasm32_unknown;
    case obj::target::wasm64: return ast::wasm64_unknown;
    case obj::target::aarch64_macos: break;
  }
  return ast::aarch64_darwin;
}

// Which semantic world holds a translation unit's records (one per canonical `ast::Target`).
enum class WorldId : std::uint8_t {
  aarch64_darwin,
  x86_64_linux,
  aarch64_linux,
  wasm32_unknown,
  wasm32_wasip1,
  wasm64_unknown,
  wasm64_wasip1,
};
constexpr WorldId world_id(const ast::Target& target) {
  if (target.triple == ast::x86_64_linux.triple) return WorldId::x86_64_linux;
  if (target.triple == ast::aarch64_linux.triple) return WorldId::aarch64_linux;
  if (target.triple == ast::wasm32_unknown.triple) return WorldId::wasm32_unknown;
  if (target.triple == ast::wasm32_wasip1.triple) return WorldId::wasm32_wasip1;
  if (target.triple == ast::wasm64_unknown.triple) return WorldId::wasm64_unknown;
  if (target.triple == ast::wasm64_wasip1.triple) return WorldId::wasm64_wasip1;
  return WorldId::aarch64_darwin;
}

// The interners, constants, default target for given units, and sema worlds for source units.
// The owner (`Session` or `compile`) keeps them alive as long as its engine. Each worker's `Bind`
// makes them available to the queries it runs.
class ModuleUnitRegistry;
struct Universe {
  ast::Interners* in = nullptr;
  Constants* consts = nullptr;
  const ast::Target* target = &ast::aarch64_darwin;
  sema::World* world = nullptr;
  UnitStore* units = nullptr;
  sema::World* linux_world = nullptr;
  sema::World* aarch64_linux_world = nullptr;
  sema::World* wasm32_unknown_world = nullptr;
  sema::World* wasm32_wasip1_world = nullptr;
  sema::World* wasm64_unknown_world = nullptr;
  sema::World* wasm64_wasip1_world = nullptr;
  TuningStore* tuning = nullptr;
  ModuleUnitRegistry* module_units = nullptr;

  sema::World* world_for(WorldId id) const {
    switch (id) {
      case WorldId::aarch64_darwin: return world;
      case WorldId::x86_64_linux: return linux_world;
      case WorldId::aarch64_linux: return aarch64_linux_world;
      case WorldId::wasm32_unknown: return wasm32_unknown_world;
      case WorldId::wasm32_wasip1: return wasm32_wasip1_world;
      case WorldId::wasm64_unknown: return wasm64_unknown_world;
      case WorldId::wasm64_wasip1: return wasm64_wasip1_world;
    }
    std::unreachable();
  }
  sema::World* world_for(const ast::Target& t) const { return world_for(world_id(t)); }
};
Universe& universe();
// Binds `u` and its interners on this thread until it is bound again: a pool worker's (#137).
void bind_thread(Universe* u);
// Binds a universe on this thread for the queries it runs, and its interners for the
// fingerprints of the handles they store (#68).
class Bind {
 public:
  explicit Bind(Universe& u);
  ~Bind();
  Bind(const Bind&) = delete;

 private:
  Universe* old_;
  std::optional<ast::BindInterners> interners_;
};

// ---------------------------------------------------------------------------------------------
// Inputs.

// A translation unit, numbered by the driver in command-line order.
struct TuId {
  std::uint32_t n = 0;
  bool operator==(const TuId&) const = default;
};

using ModuleSources = ast::SeqId<ast::u32>;

struct ModuleArtifactInput {
  std::string module;
  std::string path;  // absolute path in the session's file table
  bool operator==(const ModuleArtifactInput&) const = default;
};

struct ModuleInputs {
  ModuleSources sources;
  ast::SeqId<ast::NameId> artifacts{};  // ordered pairs of module name and absolute path
  bool operator==(const ModuleInputs&) const = default;
};

void trace_describe(std::string& out, const ModuleInputs& inputs) {
  std::format_to(std::back_inserter(out), "{}", inputs.sources.index);
  if (inputs.artifacts.index) std::format_to(std::back_inserter(out), ", artifact set {}", inputs.artifacts.index);
}

// Where a unit comes from: a source file (the driver's `pp::FileText` number), or definitions
// given as they are (tests, and units built without a front end).
struct TuSource {
  std::string name;                   // the object's name
  std::optional<std::uint32_t> file;  // a `pp::FileId`
  TranslationUnit given;              // when there is no file
  std::optional<ModuleInputs> module_inputs = std::nullopt;
};
struct [[=engine::input{engine::Durability::low}]] TuSourceIn {
  using Key = TuId;
  using Value = TuSource;
};

pp::FileId tu_file(engine::Ctx& cx, TuId tu) {
  const auto& source = cx.fetch<TuSourceIn>(tu);
  contract_assert(source.file.has_value());
  return pp::FileId{*source.file};
}

std::optional<pp::FileId> peek_tu_file(const engine::Db& db, TuId tu) {
  const TuSource* src = db.peek<TuSourceIn>(tu);
  if (!src || !src->file) return std::nullopt;
  return pp::FileId{*src->file};
}

// The cost model of a target (optimization design §8): a stub until #9 measures one; level 0
// reads none of it, but `optimized` depends on it as later levels will.
struct CostModel {
  std::string name = "generic";
  std::uint32_t schema = 1;
};
struct [[=engine::input{engine::Durability::high}]] CostModelIn {
  using Key = obj::target;
  using Value = CostModel;
};

// The optimization-cache snapshot S (§A8.3): which units the cache holds at which level. Set by
// the daemon at quiescence; empty until the anytime layer exists.
struct SnapshotEntry {
  Fp128 unit;
  std::uint8_t level = 0;
};
struct [[=engine::input{engine::Durability::high}]] OptCacheSnapshot {
  using Key = obj::target;
  using Value = std::vector<SnapshotEntry>;
};

// The requested level B (`-O0`: 0, the only one so far).
struct [[=engine::input{engine::Durability::high}]] OptLevel {
  using Key = obj::target;
  using Value = std::uint8_t;
};

// ---------------------------------------------------------------------------------------------
// `layout` (AST design Part D) for `lower`: sizes, alignments, subobjects and constant values on
// the target. A string literal object's address is an entity of its own, named by the object's
// fingerprint.

// A class's layout: its size and alignment, and its non-static data members' offsets and types.
struct ClassLayout {
  std::uint64_t size = 0;
  std::uint32_t align = 1;
  std::vector<ir::SubObject> fields;
  std::vector<ir::SubObject> bases;  // the direct bases' subobjects, in declaration order
  // Its virtual bases' in a complete object, in inheritance graph order: an indirect one is a
  // base step of a complete-object constructor or destructor too ([class.base.init]/13).
  std::vector<ir::SubObject> virtual_bases;
  ast::Placed placed;                // what it says of the class as a component
};

struct ConstLayout {
  std::int64_t bits = 0;
  std::int64_t high = 0;           // a 128-bit integer's high half
  std::optional<EntityId> base;    // an address constant
  std::optional<ConstId> object;  // a string literal or compiler-created constant object
  bool is_function = false;        // true when `base` names a function entity
};
struct [[=engine::cheap]] LayoutConstant {
  struct Key {
    ConstId value;
    obj::target target;
    bool operator==(const Key&) const = default;
  };
  using Value = ConstLayout;
  static Value run(engine::SyncCtx& cx, Key key);
};

// A constant object a function or variable uses, and its entity.
struct ConstantObjectUse {
  ConstId object = ConstId::none;
  EntityId entity = EntityId::none;
};

// A compiler runtime function (compiler-rt, libgcc) a function's code calls, and its entity.
struct RuntimeUse {
  ir::Runtime function{};
  EntityId entity = EntityId::none;
};

// The unit's shapes by entity handle (#938): each function's `layout` looks its classes up here,
// where it built a map of every class of the unit, which made lowering a unit quadratic.
struct ShapeIndex {
  std::vector<std::pair<EntityId, std::uint32_t>> classes;  // into `Shapes::classes`
  std::vector<std::pair<EntityId, std::uint32_t>> enums;    // into `Shapes::enums`
};
engine::SourceSpan tu_span(const engine::Db& db, TuId tu);  // defined with the function cells' spans
struct UnitShapeIndex {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = ShapeIndex;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};
// An entity's first class or enumeration record in the unit's shapes, or null.
inline const ClassShape* class_shape(const Shapes& shapes, const ShapeIndex& index, EntityId e) {
  auto it = std::ranges::lower_bound(index.classes, e, {}, &std::pair<EntityId, std::uint32_t>::first);
  return it != index.classes.end() && it->first == e ? &shapes.classes[it->second] : nullptr;
}
inline const EnumShape* enum_shape(const Shapes& shapes, const ShapeIndex& index, EntityId e) {
  auto it = std::ranges::lower_bound(index.enums, e, {}, &std::pair<EntityId, std::uint32_t>::first);
  return it != index.enums.end() && it->first == e ? &shapes.enums[it->second] : nullptr;
}

// `layout` as `lower` reads it (ir::layout_source): types from the interners and the unit's
// shapes (its classes' members and enumerations' underlying types, #115), constants through the
// cell above. Records constant objects whose addresses it gave, in order of first use.
class QueryLayout {
 public:
  QueryLayout(engine::SyncCtx& cx, const Shapes& shapes, const ShapeIndex& index, const ast::Target& target,
              ast::Compatibility compatibility = ast::Compatibility::spec)
      : cx_(&cx), target_(&target), compatibility_(compatibility), shapes_(&shapes), index_(&index) {}
  const ast::Target& target() const { return *target_; }
  bool overflowed() const { return overflowed_; }
  void clear_overflow() const { overflowed_ = false; }
  ir::TypeLayout type(QualType q) const;
  std::optional<ir::TypeLayout> peer_root_allocation(QualType q) const;
  ir::SubObject step(QualType q, ir::PathStep s) const;
  // A class's direct base subobjects in declaration order; none for another type.
  std::vector<ir::SubObject> direct_bases(QualType q) const {
    auto r = class_layout(universe().in->types.canon(q));
    return r ? std::move(r->bases) : std::vector<ir::SubObject>{};
  }
  // A class's direct non-virtual base subobjects; none for another type.
  std::vector<ir::SubObject> nonvirtual_direct_bases(QualType q) const {
    const ast::Interners& in = *universe().in;
    const QualType c = in.types.canon(q);
    auto r = class_layout(c);
    if (!r) return {};
    const ClassShape* s = shape_of(in.types.get<ast::TClass>(c).entity);
    if (!s || !s->vbase_layout) return std::move(r->bases);
    std::vector<ir::SubObject> out;
    out.reserve(s->vbase_layout->nonvirtual.size());
    for (const std::uint32_t i : s->vbase_layout->nonvirtual)
      if (i < r->bases.size()) out.push_back(r->bases[i]);
    return out;
  }
  std::vector<ir::SubObject> virtual_bases(QualType q) const {
    auto r = class_layout(universe().in->types.canon(q));
    return r ? std::move(r->virtual_bases) : std::vector<ir::SubObject>{};
  }
  std::vector<ir::SubObject> fields(QualType q) const {
    auto r = class_layout(universe().in->types.canon(q));
    return r ? std::move(r->fields) : std::vector<ir::SubObject>{};
  }
  bool is_union(QualType q) const {
    const ast::Interners& in = *universe().in;
    const QualType c = in.types.canon(q);
    if (!in.types.is<ast::TClass>(c)) return false;
    const ClassShape* s = shape_of(in.types.get<ast::TClass>(c).entity);
    return s && s->union_;
  }
  bool is_class(EntityId e) const { return shape_of(e) != nullptr; }
  bool contains_mutable_field(QualType type) const;
  ir::ConstValue constant(ConstId c) const {
    ConstLayout v = cx_->fetch<LayoutConstant>({c, object_target(*target_)});
    if (!v.base) return {v.bits, v.high};
    if (v.object && !std::ranges::contains(objects_, *v.object, &ConstantObjectUse::object))
      objects_.push_back({*v.object, *v.base});
    return {*v.base, v.bits, v.is_function};
  }
  // An asm template is literal data, without a native string object's address.
  std::optional<ast::BreakpointInstruction> breakpoint_statement_asm(ConstId c) const {
    const ast::Interners& in = *universe().in;
    if (!in.values.is<ast::VString>(c)) return std::nullopt;
    const auto text = in.values.get<ast::VString>(c);
    const auto type = in.types.canon(text.type);
    if (!in.types.is<ast::TArray>(type) ||
        ast::builtin_of(in, in.types.get<ast::TArray>(type).elem) != ast::Builtin::char_) return std::nullopt;
    return target_->breakpoint_statement_asm(in.seqs.elements(text.units));
  }
  std::span<const ConstantObjectUse> objects() const { return objects_; }

 private:
  std::optional<ClassLayout> class_layout(QualType c) const;
  struct SysvEightbytes {
    std::uint8_t present = 0;  // the eightbytes of class INTEGER or SSE
    std::uint8_t sse = 0;      // those of class SSE
    bool memory = false;       // class MEMORY: a stack argument and a hidden-pointer result
    bool x87 = false;          // X87 then X87UP: a stack argument and a result in ST0
  };
  SysvEightbytes sysv_eightbytes(const ClassShape& shape, const ClassLayout& layout) const;
  ast::Placed placed(QualType t) const;

  const ClassShape* shape_of(EntityId e) const { return class_shape(*shapes_, *index_, e); }
  const EnumShape* enum_of(EntityId e) const { return enum_shape(*shapes_, *index_, e); }

  engine::SyncCtx* cx_;
  const ast::Target* target_;
  ast::Compatibility compatibility_ = ast::Compatibility::spec;
  const Shapes* shapes_;
  const ShapeIndex* index_;
  mutable std::vector<ConstantObjectUse> objects_;
  mutable bool overflowed_ = false;
  mutable std::set<std::uint32_t> overflowed_classes_;
  // Each class's layout and type layout, once: a member's are needed by every class holding it.
  mutable std::map<std::uint32_t, std::optional<ClassLayout>> class_layouts_;
  mutable std::map<std::uint32_t, ir::TypeLayout> records_;
};

// ---------------------------------------------------------------------------------------------
// The cells of one function.

struct FnKey {
  TuId tu;
  EntityId fn = EntityId::none;
  // A coroutine's L2 functions (#318): 0 is the function itself (its ramp), 1 its resume function
  // and 2 its destroy function, which `Lower` splits from its one L1 body.
  std::uint8_t piece = 0;
  bool operator==(const FnKey&) const = default;

  // A function's own key hashes as before the pieces were added.
  friend void hash_into(Hasher& h, const FnKey& k) noexcept {
    hash_append(h, k.tu);
    hash_append(h, k.fn);
    if (k.piece != 0) h.uint(k.piece);
  }
};

// Names in engine traces (#245): a unit by its source file, a function by its qualified name
// (from the bound universe's sema records, else its handle).
void trace_describe(std::string& out, TuId tu);
void trace_describe(std::string& out, const FnKey& k);
// Where in the source (#638): a unit's cells are its file; a function's are its definition (an
// instantiation's, its pattern's), read from values the engine already holds.
engine::SourceSpan function_span(const engine::Db& db, const FnKey& k);
engine::SourceSpan tu_span(const engine::Db& db, TuId tu);

// The unit's definitions.
struct TuUnit {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = TranslationUnit;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};
// The unit's classes and enumerations alone: an edit elsewhere in the unit stops here.
struct UnitShapes {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = Shapes;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};

// Effective exception specifications needed by native class initializer cleanup.
struct UnitNonthrowingFunctions {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = std::vector<EntityId>;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};

// A function declared with an ellipsis ([dcl.fct]) and how many parameters precede it.
struct VariadicFunction {
  EntityId entity = EntityId::none;
  std::uint32_t parameters = 0;
};

// Where each function definition and entity is in the unit's `TranslationUnit`, by handle: a
// function's projection finds its own records in O(log n) instead of scanning the unit (#938).
struct UnitIndex {
  std::vector<std::pair<EntityId, std::uint32_t>> functions;  // into `TranslationUnit::functions`
  std::vector<std::pair<EntityId, std::uint32_t>> entities;   // into `TranslationUnit::entities`
};
struct UnitIndexQ {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = UnitIndex;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};

// The facts `function_ir` asks of the rest of the unit, computed once per unit (#938).
struct UnitFunctionFacts {
  std::vector<EntityId> constexpr_functions;        // the unit's, sorted by handle
  std::vector<VariadicFunction> variadic_functions;  // the unit's, sorted by handle
  std::vector<EntityId> returns_this_functions;      // Wasm C1/C2/D1/D2 ctors/dtors, sorted by handle
};
struct UnitFunctionFactsQ {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = UnitFunctionFacts;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
};

// F's definition, and what lowering on x86-64 asks of its own entity record.
struct FunctionSource {
  FunctionDef def;
  bool is_main = false;
  bool declared = false;        // the unit has an entity record for F
  bool specialization = false;  // F is a function template specialization
  EntityId scope = EntityId::none;
  EntityId cleanup_resume = EntityId::none;  // the unit's, for a hosted or local cleanup only
  bool returns_this = false;                 // Wasm C1/C2/D1/D2 or thunk to D1
};
struct FunctionSourceQ {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = FunctionSource;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
};

// `function_ir` itself, both halves; read through the two projections below.
struct Generated {
  std::optional<irgen::FunctionIr> ir;
  std::optional<BackError> error;
  bool plain_immediate_template = false;  // FunctionDef::plain_immediate_template
};
struct FunctionGen {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = Generated;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
  static std::string errors(const Value& v) { return v.error ? v.error->detail() : std::string(); }  // for traces
};

// `function_ir(F)`: the L1 body, which holds no position (optimization design §2.4).
struct FunctionIrValue {
  std::optional<ir::Function> body;
  std::optional<BackError> error;
  bool unwinds = false;     // irgen::FunctionIr::unwinds
  bool terminates = false;  // irgen::FunctionIr::terminates
  bool throws = false;      // irgen::FunctionIr::throws
  bool plain_immediate_template = false;  // FunctionDef::plain_immediate_template
};
struct FunctionIr {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = FunctionIrValue;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
  static std::string show(const Value& v);  // the L1 text, for traces (#245)
  static annotations::AnnotatedText show_annotated(const engine::Db& db, const Key& k, const Value& v);  // #3712
  static std::string errors(const Value& v) { return v.error ? v.error->detail() : std::string(); }
};

// `function_debug(F)`: node id → `Loc`, and the variables.
struct FunctionDebug {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = ir::FunctionDebug;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
};

struct Lowered {
  std::optional<L2Body> body;
  std::vector<ConstantObjectUse> objects;  // in order of first use
  std::optional<BackError> error;
  bool unreachable_immediate = false;
  std::vector<RuntimeUse> runtime{};  // in order of first use
  // A coroutine's resume and destroy functions (#318): their entities, which have local symbols,
  // and, in its own key's value, their bodies, which `FnKey::piece` 1 and 2 return. `objects` and
  // `runtime` cover all three.
  std::vector<EntityId> pieces{};
  std::vector<L2Body> piece_bodies{};
};
struct Lower {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = Lowered;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
  static std::string show(const Value& v);  // the L2 text, for traces (#245)
  static annotations::AnnotatedText show_annotated(const engine::Db& db, const Key& k, const Value& v);  // #3712
  static std::string errors(const Value& v) { return v.error ? v.error->detail() : std::string(); }
};

// `unit(F, ctx, inline_opts)`: the fingerprint of F's optimization unit, which is in the
// universe's `UnitStore`.
struct UnitRef {
  std::optional<Fp128> unit;
  std::optional<BackError> error;  // F did not lower
  bool stable_shape = false;  // the unit has no process-local symbol operands
};
struct UnitQ {
  using Key = FnKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k); }
  using Value = UnitRef;
  static engine::query_task<Value> run(engine::Ctx& cx, FnKey k);
  static std::string errors(const Value& v) { return v.error ? v.error->detail() : std::string(); }  // for traces
};

struct OptKey {
  Fp128 unit;
  obj::target target = obj::target::aarch64_macos;
  std::uint8_t level = 0;
  OptimizationMode mode = OptimizationMode::none;
  x86_64::CodegenOptions x86{};
  bool operator==(const OptKey&) const = default;
};
enum class RewriteOutcome : std::uint8_t { none, applied, no_candidates, rejected, unsupported_target };
enum class FusionOutcome : std::uint8_t { none, no_candidates, invalid_model, budget_exhausted, rejected };
struct Machine {
  std::optional<aarch64::MachineCode> code;
  std::string error;
  std::optional<x86_64::MachineCode> linux_code{};
  RewriteOutcome rewrites = RewriteOutcome::none;
  std::uint32_t candidates = 0;
  std::uint32_t fused_pairs = 0;
  std::uint32_t saved_bytes = 0;
  FusionOutcome fusion = FusionOutcome::none;
  std::optional<wasm::MachineCode> wasm_code{};
  bool ok() const { return code.has_value() || linux_code.has_value() || wasm_code.has_value(); }
};
void hash_into(Hasher& h, const Machine& m) noexcept {
  hash_append(h, m.code);
  hash_append(h, m.error);
  hash_append(h, m.linux_code);
  hash_append(h, m.rewrites);
  hash_append(h, m.candidates);
  hash_append(h, m.fused_pairs);
  hash_append(h, m.saved_bytes);
  hash_append(h, m.fusion);
  if (m.wasm_code) hash_append(h, m.wasm_code);
}
void serialize_into(engine::Sink& out, const Machine& m) {
  engine::serialize(out, m.code);
  engine::serialize(out, m.error);
  engine::serialize(out, m.linux_code);
  engine::serialize(out, m.rewrites);
  engine::serialize(out, m.candidates);
  engine::serialize(out, m.fused_pairs);
  engine::serialize(out, m.saved_bytes);
  engine::serialize(out, m.fusion);
  engine::serialize(out, m.wasm_code);
}
Machine deserialize_from(engine::Source& in, std::type_identity<Machine>) {
  Machine m;
  m.code = engine::deserialize<decltype(m.code)>(in);
  m.error = engine::deserialize<decltype(m.error)>(in);
  m.linux_code = engine::deserialize<decltype(m.linux_code)>(in);
  m.rewrites = engine::deserialize<decltype(m.rewrites)>(in);
  m.candidates = engine::deserialize<decltype(m.candidates)>(in);
  m.fused_pairs = engine::deserialize<decltype(m.fused_pairs)>(in);
  m.saved_bytes = engine::deserialize<decltype(m.saved_bytes)>(in);
  m.fusion = engine::deserialize<decltype(m.fusion)>(in);
  m.wasm_code = engine::deserialize<decltype(m.wasm_code)>(in);
  return m;
}
// `optimized(unit, target, options, optimizer_version, level)` (§A8.1). The version is the
// binary's, and a daemon serves one binary.
struct Optimized {
  using Key = OptKey;
  using Value = Machine;
  static engine::query_task<Value> run(engine::Ctx& cx, OptKey k);
  static std::string describe(const Key& k);
  static std::string show(const Value& v);  // the instruction words, for traces (#245)
  static annotations::AnnotatedText show_annotated(const engine::Db& db, const Key& k, const Value& v);  // #3712
  static std::string errors(const Value& v) { return v.ok() ? std::string() : v.error; }
};

enum class TuningOutcome : std::uint8_t { none, no_match, applied, rejected, ambiguous };

struct TuningDecision {
  struct Key {
    Fp128 unit;
    TuningId profile{};
    std::uint8_t level = 0;
    bool stable_graph = false;
    TuningPoint point = TuningPoint::divrem;
    obj::target target = obj::target::x86_64_linux;
    x86_64::CodegenOptions x86{};
    bool operator==(const Key&) const = default;
  };
  struct Value {
    std::size_t contract = 0;
    TuningOutcome outcome = TuningOutcome::no_match;
    std::string reason;
    std::vector<std::string> matches, shadowed, budget_exhausted;
    std::uint32_t fused_pairs = 0;
    std::uint32_t shortened_constants = 0;
    std::uint32_t saved_bytes = 0;
    std::uint32_t rewritten_nodes = 0;
    std::optional<Fp128> rewritten_unit = std::nullopt;
    obj::target target = obj::target::x86_64_linux;
  };
  static engine::query_task<Value> run(engine::Ctx& cx, Key k);
  static std::string show(const Value& value);
};

// `codegen(F)`: `best_available(unit, B, S)` (§A8.3; optimization design §7: S is consulted only
// for B ≥ 1, so -O0 is level 0 exactly).
struct Codegen {
  struct Key {
    FnKey function;
    OptimizationMode mode = OptimizationMode::none;
    TuningId tuning{};
    bool operator==(const Key&) const = default;

    friend void hash_into(Hasher& h, const Key& k) noexcept {
      hash_append(h, k.function);
      if (k.mode != OptimizationMode::none) h.uint(std::to_underlying(k.mode));
      if (k.tuning.n) h.uint(k.tuning.n);
    }
    friend void trace_describe(std::string& out, const Key& k) { trace_describe(out, k.function); }
  };
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return function_span(db, k.function); }
  struct Value {
    Machine machine;
    std::optional<Fp128> tuning_fingerprint = std::nullopt;
    TuningOutcome tuning = TuningOutcome::none;
    std::vector<std::string> tuning_rules{};
  };
  static engine::query_task<Value> run(engine::Ctx& cx, Key k);
  static std::string show(const Value& v);
  static annotations::AnnotatedText show_annotated(const engine::Db& db, const Key& k, const Value& v);  // #3712
  static std::string errors(const Value& v) { return Optimized::errors(v.machine); }
};

// ---------------------------------------------------------------------------------------------
// `tu(TU)`.

// The first request of each demanded cell, for "required from here" chains (§A5.2, §B6.2).
// Nothing in the back half is demanded yet; the table fills with contextual queries (#16).
struct FirstDemand {
  Fp128 cell;
  engine::Loc at;
};
struct TuValue {
  std::optional<obj::object> object;  // none when there are errors
  std::vector<BackError> errors;
  std::vector<FirstDemand> first_demands;
  std::vector<aarch64::Symbol> symbols;
  std::set<EntityId> omitted_immediate_functions;
};
struct Tu {
  struct Key {
    TuId tu;
    bool check_policies = false;
    OptimizationMode optimization = OptimizationMode::none;
    TuningId tuning{};
    bool operator==(const Key&) const = default;

    friend void hash_into(Hasher& h, const Key& k) noexcept {
      hash_append(h, k.tu);
      if (k.check_policies || k.optimization != OptimizationMode::none)
        h.uint(std::uint8_t(k.check_policies));
      if (k.optimization != OptimizationMode::none) h.uint(std::to_underlying(k.optimization));
      if (k.tuning.n) h.uint(k.tuning.n);
    }
    friend void trace_describe(std::string& out, const Key& k) { trace_describe(out, k.tu); }
  };
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k.tu); }
  using Value = TuValue;
  static engine::query_task<Value> run(engine::Ctx& cx, Key k);
  static std::string errors(const Value& v) {  // for traces (#245)
    std::string out;
    for (const BackError& e : v.errors) out += e.detail();
    return out;
  }
};

// The objects of one translation unit, or what the α subset cannot compile yet: `tu(TU)` in an
// engine of its own, over the given interners.
std::expected<obj::object, std::vector<BackError>> compile(const TranslationUnit& tu, ast::Interners& in,
                                                           Constants& consts,
                                                           const ast::Target& target = ast::aarch64_darwin);

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {

Universe*& bound() {
  static thread_local Universe* u = nullptr;
  return u;
}
Universe& universe() {
  contract_assert(bound() != nullptr);  // queries run inside a `Bind`
  return *bound();
}
void bind_thread(Universe* u) {
  bound() = u;
  ast::BindInterners::on_this_thread(u ? u->in : nullptr);
}
Bind::Bind(Universe& u) : old_(std::exchange(bound(), &u)) {
  if (u.in) interners_.emplace(*u.in);
}
Bind::~Bind() { bound() = old_; }

// ------------------------------------------------------------------------------------- layout

namespace {

const pp::Config* unit_config(engine::SyncCtx& cx, TuId tu) {
  const TuSource& src = cx.fetch<TuSourceIn>(tu);
  return src.file ? &cx.fetch<pp::SourceOf>(pp::FileId{*src.file}).config : nullptr;
}

// A source unit uses the target in its configuration; a given unit uses its owner's target.
const ast::Target& unit_target(engine::SyncCtx& cx, TuId tu) {
  const auto* config = unit_config(cx, tu);
  return config ? *config->target : *universe().target;
}

// Source positions are dependencies only of queries that report an error.
engine::query_task<std::optional<SourceLocations>> error_locations(engine::Ctx& cx, TuId tu) {
  const TuSource& src = cx.fetch<TuSourceIn>(tu);
  if (!src.file) co_return std::nullopt;
  const pp::FileId file{*src.file};
  const pp::Source& source = cx.fetch<pp::SourceOf>(file);
  const pp::Region& region = co_await cx.fetch<pp::Pp>(file);
  const items::Items& items = co_await cx.fetch<items::RegionItems>(file);
  co_return SourceLocations(cx, source, file, region, items);
}

engine::query_task<BackError> located_error(engine::Ctx& cx, TuId tu, std::optional<ast::Loc> at,
                                          std::string message, std::uint32_t tokens = 0, std::string help = {}) {
  BackError error{at, std::move(message), {}, {}, std::move(help)};
  if (at) {
    if (auto locations = co_await error_locations(cx, tu)) {
      auto& in = *universe().in;
      error.source = locations->at(in, *at);
      if (tokens) error.range = locations->tokens(in, {{static_cast<std::uint32_t>(at->item), at->offset}, tokens});
    }
  }
  co_return error;
}

engine::query_task<BackError> located_signature_error(engine::Ctx& cx, TuId tu, ast::Loc body,
                                                    std::string message, std::string help) {
  BackError error{body, std::move(message), {}, {}, std::move(help)};
  if (auto locations = co_await error_locations(cx, tu)) {
    auto& in = *universe().in;
    if (auto signature = locations->signature(in, body)) {
      error.at = ast::Loc{body.item, signature->first.offset};
      error.range = locations->tokens(in, *signature);
    }
    error.source = locations->at(in, *error.at);
  }
  co_return error;
}

// A failed object build may have more than one error. Use one table per file for those that
// arose here, and keep the positions already resolved by the cells that reported the others.
engine::query_task<TuValue> locate_errors(engine::Ctx& cx, TuId tu, TuValue out) {
  const auto needs_position = [](const BackError& e) { return e.at && !e.source; };
  if (std::ranges::any_of(out.errors, needs_position))
    if (auto locations = co_await error_locations(cx, tu))
      for (BackError& e : out.errors)
        if (needs_position(e)) e.source = locations->at(*universe().in, *e.at);
  co_return out;
}

}  // namespace

ir::TypeLayout QueryLayout::type(QualType q) const {
  using enum ir::TypeKind;
  ast::Interners& in = *universe().in;
  const ast::Target& target = *target_;
  QualType c = in.types.canon(q);
  if (auto b = ast::builtin_of(in, c)) {
    if (*b == ast::Builtin::void_) return {void_, 0, 1, false, {}};
    ast::BuiltinLayout l = target[*b];
    if (*b == ast::Builtin::bool_) return {boolean, l.size, l.align, false, {}};
    // std::nullptr_t's object holds a null pointer ([basic.fundamental]/16).
    if (*b == ast::Builtin::nullptr_t) return {pointer, l.size, l.align, false, ast::builtin(in, ast::Builtin::void_)};
    if (ast::is_integral(*b)) return {integer, l.size, l.align, ast::is_signed(target, *b), {}};
    if (ast::is_floating(*b) && ast::native_values(l.format)) {
      ir::TypeLayout layout{floating, l.size, l.align, false, {}};
      layout.format = l.format;
      return layout;
    }
    return {other, l.size, l.align, false, {}};
  }
  if (in.types.is<ast::TPointer>(c))
    return {pointer, target.pointer_size, target.pointer_align, false, in.canonical(ast::pointee_of(in, c))};
  if (in.types.is<ast::TMemberPtr>(c)) {
    const bool is_fn = ast::is_function(in, in.types.get<ast::TMemberPtr>(c).member);
    ast::BuiltinLayout l = ast::member_pointer_layout(target, is_fn);
    return {.kind = member_pointer, .size = l.size, .align = l.align,
            .contains_member_pointer = !(target.is_wasm() && is_fn)};
  }
  if (in.types.is<ast::TBitInt>(c)) {
    auto bi = in.types.get<ast::TBitInt>(c);
    ast::BuiltinLayout l = ast::bitint_layout(target, bi.width);
    return {integer, l.size, l.align, bi.is_signed != 0, {}};
  }
  if (in.types.is<ast::TComplex>(c)) {
    ir::TypeLayout e = type(in.types.get<ast::TComplex>(c).elem);
    return {.kind = complex, .size = e.size * 2, .align = e.align};
  }
  if (in.types.is<ast::TArray>(c)) {
    auto a = in.types.get<ast::TArray>(c);
    ir::TypeLayout e = type(a.elem);
    std::uint64_t n = a.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(a.bound).bits.lo;
    std::uint64_t total = 0;
    if (!ast::checked_mul_u64(e.size, n, total) || total > ast::max_array_bytes(target, compatibility_)) {
      overflowed_ = true;
      return {.kind = array, .size = 0, .align = e.align, .unusable_class_alignment = true};
    }
    return {.kind = array, .size = total, .align = e.align, .contains_member_pointer = e.contains_member_pointer,
            .layout_uncertain = e.layout_uncertain, .contains_explicit_alignment = e.contains_explicit_alignment,
            .unusable_class_alignment = e.unusable_class_alignment};
  }
  if (in.types.is<ast::TFunction>(c)) return {function, 0, 1, false, {}};
  // A reference member is held as the address of its object ([dcl.ref]).
  if (in.types.is<ast::TLRef>(c) || in.types.is<ast::TRRef>(c))
    return {pointer, target.pointer_size, target.pointer_align, false,
            in.canonical(in.types.is<ast::TLRef>(c) ? in.types.get<ast::TLRef>(c).referee : in.types.get<ast::TRRef>(c).referee)};
  if (in.types.is<ast::TClass>(c)) {
    const auto key = std::to_underlying(in.types.get<ast::TClass>(c).entity);
    // A peer object's field offsets are available through step(), with no native complete-object type.
    if (const ClassShape* shape = shape_of(EntityId(key))) {
      if (shape->clang_weak_alignment)
        return {.kind = record, .size = shape->clang_weak_alignment, .align = shape->clang_weak_alignment,
                .unusable_class_alignment = true};
      if (shape->layout_requires_virtual_support) return {};
    }
    if (auto done = records_.find(key); done != records_.end()) return done->second;
  }
  if (auto r = class_layout(c)) {
    const ClassShape* it = shape_of(in.types.get<ast::TClass>(c).entity);
    ir::TypeLayout l{record, r->size, r->align, false, {}, it->trivial_calls};
    l.empty = r->placed.empty;  // no data members, in it or its bases
    l.data = r->placed.nvsize;
    l.copy_abi_unknown = it->copy_abi_unknown;
    l.calls_abi_uncertain = it->calls_abi_uncertain;
    l.layout_uncertain = it->layout_uncertain;
    l.contains_explicit_alignment = it->explicit_alignment != 0 || !it->field_alignments.empty();
    if (target.triple == ast::x86_64_linux.triple || target.triple == ast::aarch64_linux.triple) {
      // A call-trivial class whose bases and members, through arrays, are all such classes holds
      // no data. Two subobjects of one empty base make it two bytes; an empty member makes it no
      // empty class ([class.prop]). A nonzero unnamed bit-field is data to GCC
      // (unnamed-bit-field-sysv-class).
      const auto holds_no_data = [&](QualType t) {
        while (in.types.is<ast::TArray>(in.types.canon(t))) t = in.types.get<ast::TArray>(in.types.canon(t)).elem;
        return in.types.is<ast::TClass>(in.types.canon(t)) && type(t).no_data_record;
      };
      l.no_data_record = l.align == 1 && l.trivial_calls && !l.copy_abi_unknown && !l.calls_abi_uncertain &&
                         !l.layout_uncertain && !l.contains_explicit_alignment && r->virtual_bases.empty() &&
                         std::ranges::all_of(it->unnamed_bit_fields, [](const sema::UnnamedBitFieldRec& u) {
                           return u.bit_width == 0 && u.wide_bit_width == 0;
                         }) &&
                         std::ranges::all_of(r->bases, [&](const ir::SubObject& b) { return holds_no_data(b.type); }) &&
                         std::ranges::all_of(r->fields, [&](const ir::SubObject& f) { return holds_no_data(f.type); });
    }
    if (target.triple == ast::x86_64_linux.triple) {
      // A class that holds no data is NO_CLASS and takes no register or stack slot. GCC 16 and
      // Clang 23 agree up to two eightbytes (#641). Past them, the psABI's post-merger rule
      // (§3.2.3) makes an aggregate whose first eightbyte is not SSE MEMORY, as Clang does; GCC
      // keeps it NO_CLASS at any size, and -fcompat=gcc follows it (empty-class-argument-transport).
      l.sysv_empty_record = l.no_data_record && (l.size <= 16 || compatibility_ == ast::Compatibility::gcc);
      l.sysv_stack_record = it->gcc_stack_calls && !l.layout_uncertain && !l.empty && l.align <= 16 &&
                            !l.sysv_empty_record;
    }
    // A homogeneous floating-point aggregate (AAPCS64 §5.9.5): every member, through arrays and
    // member classes, of one floating type, 1 to 4 of them; a union's members overlap, so it has
    // as many as its largest.
    bool union_ = it->union_;
    std::uint32_t count = 0;
    std::uint8_t bytes = 0;
    // Its non-empty bases' members count as its own (AAPCS64 §5.9.5, as Clang has it).
    std::vector<ir::SubObject> parts;
    for (const ir::SubObject& b : r->bases) {
      const auto base = type(b.type);
      l.layout_uncertain |= base.layout_uncertain;
      l.unusable_class_alignment |= base.unusable_class_alignment;
      l.contains_explicit_alignment |= base.contains_explicit_alignment;
      if (!base.empty) parts.push_back(b);
    }
    parts.insert(parts.end(), r->fields.begin(), r->fields.end());
    bool hfa = !parts.empty();
    for (const ir::SubObject& f : parts) {
      QualType ft = f.type;
      std::uint64_t n = 1;
      while (in.types.is<ast::TArray>(in.types.canon(ft))) {
        auto a = in.types.get<ast::TArray>(in.types.canon(ft));
        n *= a.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(a.bound).bits.lo;
        ft = a.elem;
      }
      ir::TypeLayout m = type(ft);
      l.contains_member_pointer |= m.contains_member_pointer;
      l.layout_uncertain |= m.layout_uncertain;
      l.unusable_class_alignment |= m.unusable_class_alignment;
      l.contains_explicit_alignment |= m.contains_explicit_alignment;
      std::uint8_t mb = m.kind == floating ? std::uint8_t(m.size) : m.hfa_bytes;
      std::uint64_t mn = (m.kind == floating ? 1 : m.hfa) * n;
      if (!mb || mn == 0 || (bytes && mb != bytes)) hfa = false;
      bytes = mb;
      count = union_ ? std::max<std::uint32_t>(count, std::uint32_t(std::min<std::uint64_t>(mn, 5)))
                     : std::uint32_t(std::min<std::uint64_t>(count + mn, 5));
    }
    if (hfa && count <= 4 && count * bytes == r->size) {
      l.hfa = std::uint8_t(count);
      l.hfa_bytes = bytes;
    }
    // System V AMD64, once the members' layout uncertainty is known. MEMORY (psABI §3.2.3): a
    // class trivial for calls of more than two eightbytes passes by value on the stack and
    // returns through the hidden pointer (#641). Otherwise its INTEGER and SSE eightbytes, or
    // MEMORY or X87 by its long double members (#1910).
    if (target.triple == ast::x86_64_linux.triple && !l.sysv_stack_record && !l.unusable_class_alignment) {
      l.sysv_stack_record = l.trivial_calls && !l.copy_abi_unknown && !l.calls_abi_uncertain && !l.layout_uncertain &&
                            !l.empty && l.size > 16 && l.align <= 16;
      if (!l.sysv_stack_record && !l.layout_uncertain) {
        const SysvEightbytes classes = sysv_eightbytes(*it, *r);
        l.sysv_eightbytes = classes.present;
        l.sysv_sse_eightbytes = classes.sse;
        // A record of up to two eightbytes can be MEMORY too, through its x87 members.
        const bool settled = l.trivial_calls && !l.copy_abi_unknown && !l.calls_abi_uncertain;
        l.sysv_stack_record = settled && classes.memory;
        l.sysv_x87_record = settled && classes.x87;
      }
    }
    if (target.is_wasm()) {
      const bool wasm_ok = l.trivial_calls && !l.copy_abi_unknown && !l.calls_abi_uncertain && !l.layout_uncertain &&
                           !l.unusable_class_alignment && !it->layout_requires_virtual_support && !it->dynamic_root &&
                           !it->vbase_layout;
      if (wasm_ok) {
        bool all_empty = true;
        std::size_t non_empty_count = 0;
        std::uint64_t sole_offset = 0;
        std::optional<QualType> sole_type;
        for (const ir::SubObject& b : r->bases) {
          const ir::TypeLayout bl = type(b.type);
          if (!bl.wasm_empty) {
            all_empty = false;
            sole_offset = b.offset;
            sole_type = b.type;
            ++non_empty_count;
          }
        }
        for (std::uint32_t fi = 0; fi < r->fields.size(); ++fi) {
          const ir::SubObject& f = r->fields[fi];
          const bool nua = std::ranges::binary_search(it->overlapping_fields, fi);
          if (nua && type(f.type).wasm_empty) continue;
          all_empty = false;
          sole_offset = f.offset;
          sole_type = f.type;
          ++non_empty_count;
        }
        l.wasm_empty = all_empty;
        if (!all_empty && non_empty_count == 1 && sole_offset == 0 && sole_type) {
          QualType leaf = in.types.canon(*sole_type);
          bool array_ok = true;
          while (in.types.is<ast::TArray>(leaf)) {
            const auto arr = in.types.get<ast::TArray>(leaf);
            const std::uint64_t bound = arr.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(arr.bound).bits.lo;
            if (bound != 1) {
              array_ok = false;
              break;
            }
            leaf = in.types.canon(arr.elem);
          }
          if (array_ok) {
            const ir::TypeLayout m = type(leaf);
            if (r->size == m.size && r->align <= m.align) {
              switch (m.kind) {
                case boolean: l.wasm_singleton = l2::Type::i8; break;
                case pointer: l.wasm_singleton = l2::Type::ptr; break;
                case integer:
                  if (auto i = l2::int_of_bits(m.size * 8); i && *i != l2::Type::i1) l.wasm_singleton = *i;
                  break;
                case floating:
                  if (m.format == ast::FloatFormat::binary32) l.wasm_singleton = l2::Type::f32;
                  else if (m.format == ast::FloatFormat::binary64) l.wasm_singleton = l2::Type::f64;
                  else if (m.format == ast::FloatFormat::binary128) l.wasm_singleton = l2::Type::f128;
                  break;
                case member_pointer:
                  if (m.size == target.pointer_size) l.wasm_singleton = l2::ptr_int(target.pointer_size);
                  break;
                case record:
                  if (!m.wasm_empty) l.wasm_singleton = m.wasm_singleton;
                  break;
                default: break;
              }
            }
          }
        }
      }
    }
    if (l.unusable_class_alignment) {
      l.size = 0;
      l.align = 1;
    }
    records_[std::to_underlying(in.types.get<ast::TClass>(c).entity)] = l;
    return l;
  }
  // An enumeration is laid out as its underlying type ([dcl.enum]/8).
  if (in.types.is<ast::TEnum>(c))
    if (const EnumShape* it = enum_of(in.types.get<ast::TEnum>(c).entity)) return type(it->underlying);
  return {};
}

// Only the certified automatic-object operation can request this virtual object's storage.
// Passing or returning the class by value still asks type(), which guards virtual layouts.
std::optional<ir::TypeLayout> QueryLayout::peer_root_allocation(QualType q) const {
  auto& in = *universe().in;
  const auto c = in.types.canon(q);
  if (!in.types.is<ast::TClass>(c)) return std::nullopt;
  const ClassShape* shape = shape_of(in.types.get<ast::TClass>(c).entity);
  if (!shape || shape->layout_uncertain || shape->fields.size() != 1 ||
      (shape->peer_virtual_layout != sema::PeerVirtualLayout::root &&
       shape->peer_automatic_primary_base == EntityId::none)) return std::nullopt;
  if (const auto layout = class_layout(c))
    return ir::TypeLayout{.kind = ir::TypeKind::record, .size = layout->size, .align = layout->align};
  return std::nullopt;
}

// A const object still permits writes to its mutable subobjects ([dcl.type.cv]).
bool QueryLayout::contains_mutable_field(QualType type) const {
  ast::Interners& in = *universe().in;
  std::set<EntityId> visited;
  auto contains = [&](this auto&& visit, QualType t) -> bool {
    auto kind = in.types.canon(t);
    while (in.types.is<ast::TArray>(kind)) kind = in.types.canon(in.types.get<ast::TArray>(kind).elem);
    if (!in.types.is<ast::TClass>(kind)) return false;
    EntityId entity = in.types.get<ast::TClass>(kind).entity;
    if (!visited.insert(entity).second) return false;
    const ClassShape* found = shape_of(entity);
    if (!found) return false;
    const ClassShape& shape = *found;
    return shape.has_mutable_field || std::ranges::any_of(shape.fields, [&](QualType field) { return visit(field); }) ||
           std::ranges::any_of(shape.bases, [&](EntityId base) { return visit(in.intern_type(ast::TClass{base})); });
  };
  return contains(type);
}

// System V AMD64 psABI §3.2.3, for a record of at most two eightbytes. Each scalar it holds,
// through bases, member classes, arrays and union members, merges its class into the eightbytes
// its bytes occupy: INTEGER for an integral or enum value, any pointer, reference or pointer to
// member, and any bit-field, over the bytes its bits occupy; SSE for a float or double; X87 for an
// x87 long double's significand and X87UP for its sign and exponent eightbyte. Padding leaves
// NO_CLASS, and so does an alignment specifier's padding (#1933). Two classes merge as the psABI's rule
// (c)-(f) has it: MEMORY wins, then INTEGER, X87 or X87UP with any other class is MEMORY, and two
// SSE stay SSE. Enums use their known underlying integer type ([dcl.enum]/8). After the merge, an
// X87UP not preceded by X87 makes the record MEMORY, and X87 then X87UP is a long double's own
// pair (#1910). Bit-fields wider than their type and other floating types leave the record
// unclassified.
QueryLayout::SysvEightbytes QueryLayout::sysv_eightbytes(const ClassShape& shape, const ClassLayout& l) const {
  if (!shape.trivial_calls || shape.layout_uncertain || l.size == 0 || l.size > 16) return {};
  const ast::Interners& in = *universe().in;
  enum class Class : std::uint8_t { none, integer, sse, x87, x87up, memory };
  Class classes[2] = {Class::none, Class::none};
  auto merge = [&](std::uint64_t e, Class c) {
    const Class a = classes[e];
    const bool x87 = a == Class::x87 || a == Class::x87up || c == Class::x87 || c == Class::x87up;
    classes[e] = a == c || c == Class::none                       ? a
                 : a == Class::none                               ? c
                 : a == Class::memory || c == Class::memory       ? Class::memory
                 : a == Class::integer || c == Class::integer     ? Class::integer
                 : x87                                            ? Class::memory
                                                                  : Class::sse;
  };
  // Each scalar is naturally aligned within the record and ends inside it.
  auto scalar = [&](std::uint64_t offset, std::uint64_t size, std::uint64_t align, Class c) {
    if (!size || size > 16 || !align || offset % align || offset + size > l.size) return false;
    for (std::uint64_t e = offset / 8; e <= (offset + size - 1) / 8; ++e) merge(e, c);
    return true;
  };
  auto record = [&](this auto&& record, const ClassShape& s, const ClassLayout& r, std::uint64_t at) -> bool {
    // GCC classifies an unnamed bit-field's eightbyte INTEGER and Clang leaves it to the others.
    if (!s.wide_bit_fields.empty() || !s.unnamed_bit_fields.empty() || s.layout_uncertain) return false;
    auto object = [&](this auto&& object, QualType t, std::uint64_t offset) -> bool {
      const QualType c = in.types.canon(t);
      if (in.types.is<ast::TArray>(c)) {
        const auto a = in.types.get<ast::TArray>(c);
        const std::uint64_t n = a.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(a.bound).bits.lo;
        const std::uint64_t size = type(a.elem).size;
        if (n && !size) return false;
        for (std::uint64_t i = 0; i < n; ++i)
          if (offset + i * size >= l.size || !object(a.elem, offset + i * size)) return false;
        return true;
      }
      if (in.types.is<ast::TClass>(c)) {
        const ir::TypeLayout m = type(c);
        const ClassShape* nested = shape_of(in.types.get<ast::TClass>(c).entity);
        const auto nested_layout = class_layout(c);
        if (!nested || !nested_layout || m.layout_uncertain || m.unusable_class_alignment || m.copy_abi_unknown ||
            offset % m.align || offset + m.size > l.size)
          return false;
        return record(*nested, *nested_layout, offset);
      }
      auto builtin = ast::builtin_of(in, c);
      if (in.types.is<ast::TEnum>(c)) {
        const EnumShape* enumeration = enum_of(in.types.get<ast::TEnum>(c).entity);
        if (!enumeration || enumeration->layout_uncertain) return false;
        builtin = ast::builtin_of(in, enumeration->underlying);
      }
      if (builtin && ast::is_integral(*builtin)) {
        const ast::BuiltinLayout b = (*target_)[*builtin];
        return scalar(offset, b.size, b.align, Class::integer);
      }
      if (builtin == ast::Builtin::float_ || builtin == ast::Builtin::double_) {
        const ast::BuiltinLayout b = (*target_)[*builtin];
        return scalar(offset, b.size, b.align, Class::sse);
      }
      if (builtin == ast::Builtin::long_double) {
        const ast::BuiltinLayout b = (*target_)[*builtin];
        if (b.format != ast::FloatFormat::x87_extended || b.size != 16) return false;
        return scalar(offset, 8, b.align, Class::x87) && scalar(offset + 8, 8, 8, Class::x87up);
      }
      if (in.types.is<ast::TPointer>(c) || in.types.is<ast::TLRef>(c) || in.types.is<ast::TRRef>(c))
        return scalar(offset, target_->pointer_size, target_->pointer_align, Class::integer);
      if (in.types.is<ast::TMemberPtr>(c)) {
        const ast::BuiltinLayout b =
            ast::member_pointer_layout(*target_, ast::is_function(in, in.types.get<ast::TMemberPtr>(c).member));
        return scalar(offset, b.size, b.align, Class::integer);
      }
      return false;
    };
    for (const ir::SubObject& b : r.bases)
      if (!object(b.type, at + b.offset)) return false;
    for (const ir::SubObject& f : r.fields) {
      if (f.bit_field) {  // INTEGER, whatever its declared type (psABI §3.2.3 classifies fields)
        const std::uint64_t first = at + f.offset, last = first + f.bit_field.bytes() - 1;
        if (last >= l.size) return false;
        for (std::uint64_t e = first / 8; e <= last / 8; ++e) merge(e, Class::integer);
      } else if (!object(f.type, at + f.offset)) {
        return false;
      }
    }
    return true;
  };
  if (!record(shape, l, 0)) return {};
  SysvEightbytes out;
  // The post-merger cleanup: MEMORY anywhere, or an X87UP not preceded by X87.
  if (classes[0] == Class::memory || classes[1] == Class::memory ||
      (classes[1] == Class::x87up && classes[0] != Class::x87)) {
    out.memory = true;
    return out;
  }
  if (classes[0] == Class::x87) {
    out.x87 = classes[1] == Class::x87up;  // otherwise unclassified: no record leaves X87 alone
    return out;
  }
  for (std::uint8_t e = 0; e < 2; ++e) {
    if (classes[e] != Class::none) out.present |= std::uint8_t(1u << e);
    if (classes[e] == Class::sse) out.sse |= std::uint8_t(1u << e);
  }
  // An SSE eightbyte passes as a float or a double: its bytes in the record are 4 or 8.
  for (std::uint8_t e = 0; e < 2; ++e)
    if ((out.sse >> e) & 1) {
      const std::uint64_t width = std::min<std::uint64_t>(8, l.size - 8 * e);
      if (width != 4 && width != 8) return {};
    }
  return out;
}

// A class's layout (`ast::record_layout`, the rule sema's `sizeof` reads too). Its members are the
// unit's shape of it, when units come from source; none otherwise.
std::optional<ClassLayout> QueryLayout::class_layout(QualType c) const {
  ast::Interners& in = *universe().in;
  if (!in.types.is<ast::TClass>(c)) return std::nullopt;
  auto key = std::to_underlying(in.types.get<ast::TClass>(c).entity);
  if (auto done = class_layouts_.find(key); done != class_layouts_.end()) {
    if (overflowed_classes_.contains(key)) overflowed_ = true;
    return done->second;
  }
  const ClassShape* it = shape_of(EntityId(key));
  if (it && it->clang_weak_alignment) return std::nullopt;
  if (!it || (it->layout_requires_virtual_support &&
                               it->peer_virtual_layout == sema::PeerVirtualLayout::none &&
                               it->peer_automatic_primary_base == EntityId::none))
    return std::nullopt;
  std::vector<ast::Placed> bases, places;
  for (EntityId b : it->bases) {
    if (b == it->peer_automatic_primary_base)
      bases.push_back(ast::scalar_placed(target_->pointer_size, target_->pointer_align));
    else
      bases.push_back(placed(in.intern_type(ast::TClass{b})));
  }
  auto unnamed = it->unnamed_bit_fields.begin();
  auto unnamed_before = [&](std::size_t before) {
    for (; unnamed != it->unnamed_bit_fields.end() && unnamed->before == before; ++unnamed)
      places.push_back(ast::unnamed_bit_field_placed(placed(in.canonical(unnamed->type)), *target_, compatibility_,
                                                     unnamed->bit_width, unnamed->wide_bit_width));
  };
  for (std::size_t i = 0; i < it->fields.size(); ++i) {
    unnamed_before(i);
    ast::Placed f = placed(in.canonical(it->fields[i]));
    f.potentially_overlapping = std::ranges::binary_search(it->overlapping_fields, std::uint32_t(i));
    if (!it->bit_widths.empty()) f.bit_width = it->bit_widths[i];
    if (!it->wide_bit_fields.empty()) {
      f.wide_bit_width = it->wide_bit_fields[i].first;
      f.wide_bit_alignment = it->wide_bit_fields[i].second;
    }
    if (!it->field_alignments.empty()) f.align = std::max(f.align, std::uint64_t(it->field_alignments[i]));
    places.push_back(std::move(f));
  }
  unnamed_before(it->fields.size());
  const ast::Target* root = it->peer_virtual_layout == sema::PeerVirtualLayout::root || it->dynamic_root ? target_ : nullptr;
  ast::RecordLayout r;
  if (const auto& v = it->vbase_layout) {
    std::vector<ast::Placed> virtuals;
    for (EntityId b : v->virtual_bases) virtuals.push_back(placed(in.intern_type(ast::TClass{b})));
    std::vector<std::int32_t> direct;
    for (std::uint32_t i = 0; i < it->bases.size(); ++i)
      direct.push_back(std::ranges::contains(v->nonvirtual, i)
                           ? -1 : std::int32_t(std::ranges::find(v->virtual_bases, it->bases[i]) - v->virtual_bases.begin()));
    r = ast::virtual_base_record_layout(bases, v->nonvirtual, virtuals, direct, places, key, v->vptr ? target_ : nullptr,
                                        it->explicit_alignment, ast::max_record_bytes(*target_, compatibility_),
                                        v->primary_virtual_index(), v->embedded_virtual_bases);
  } else if (it->dynamic_primary != 0) {
    // Itanium §2.4: the primary base first, at offset zero, then the others in declaration order.
    std::vector<std::uint32_t> order;
    order.reserve(it->bases.size());
    order.push_back(it->dynamic_primary);
    for (std::uint32_t i = 0; i < it->bases.size(); ++i)
      if (i != it->dynamic_primary) order.push_back(i);
    const std::vector<std::int32_t> direct(it->bases.size(), -1);
    r = ast::virtual_base_record_layout(bases, order, {}, direct, places, key, nullptr, it->explicit_alignment,
                                        ast::max_record_bytes(*target_, compatibility_));
  } else {
    r = ast::record_layout(bases, places, it->union_, it->pod, key, root,
                           it->explicit_alignment, ast::max_record_bytes(*target_, compatibility_));
  }
  if (r.overflow) {
    overflowed_ = true;
    overflowed_classes_.insert(key);
    class_layouts_[key] = std::nullopt;
    return std::nullopt;
  }
  ClassLayout out{r.size, std::uint32_t(r.align), {}, {}, {}, r.placed};
  for (std::size_t i = 0; i < r.offsets.size(); ++i)
    out.fields.push_back({r.offsets[i], in.canonical(it->fields[i]), r.bit_fields[i]});
  for (std::size_t i = 0; i < r.base_offsets.size(); ++i) out.bases.push_back({r.base_offsets[i], in.intern_type(ast::TClass{it->bases[i]})});
  if (const auto& v = it->vbase_layout)
    for (std::size_t i = 0; i < r.virtual_base_offsets.size() && i < v->virtual_bases.size(); ++i)
      out.virtual_bases.push_back({r.virtual_base_offsets[i], in.intern_type(ast::TClass{v->virtual_bases[i]})});
  class_layouts_[key] = out;
  return out;
}

// What a type's layout says of it as a component of a class.
ast::Placed QueryLayout::placed(QualType t) const {
  ast::Interners& in = *universe().in;
  QualType c = in.types.canon(t);
  if (in.types.is<ast::TArray>(c)) {
    auto a = in.types.get<ast::TArray>(c);
    std::uint64_t n = a.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(a.bound).bits.lo;
    ast::Placed p = ast::array_placed(placed(a.elem), n, ast::max_array_bytes(*target_, compatibility_));
    if (p.overflow) overflowed_ = true;
    return p;
  }
  if (auto r = class_layout(c)) return r->placed;
  if (in.types.is<ast::TClass>(c) && overflowed_) {
    ast::Placed p;
    p.overflow = true;
    return p;
  }
  ir::TypeLayout m = type(c);
  return ast::scalar_placed(m.size, m.align);
}

ir::SubObject QueryLayout::step(QualType q, ir::PathStep s) const {
  ast::Interners& in = *universe().in;
  QualType c = in.types.canon(q);
  if (s.step == ir::Step::elem && in.types.is<ast::TArray>(c)) {
    QualType e = in.canonical(in.types.get<ast::TArray>(c).elem);
    return {s.index * type(e).size, e};
  }
  if (s.step == ir::Step::field)
    if (auto r = class_layout(c); r && s.index < r->fields.size()) return r->fields[s.index];
  // A direct base's subobject, by the base class's entity (direct bases are distinct), or else an
  // indirect virtual base's. `vbase` names the virtual base alone, at its offset in the complete
  // object, when the class is also a direct nonvirtual base (#2511).
  const auto entity = [&](const ir::SubObject& b) {
    return std::to_underlying(in.types.get<ast::TClass>(in.types.canon(b.type)).entity);
  };
  if (s.step == ir::Step::base || s.step == ir::Step::vbase)
    if (auto r = class_layout(c)) {
      if (s.step == ir::Step::base)
        for (const ir::SubObject& b : r->bases)
          if (entity(b) == s.index) return b;
      for (const ir::SubObject& b : r->virtual_bases)
        if (entity(b) == s.index) return b;
    }
  return {};
}

ConstLayout LayoutConstant::run(engine::SyncCtx&, Key key) {
  ast::Interners& in = *universe().in;
  const ConstId c = key.value;
  if (auto a = universe().consts->address(c)) {
    if (in.values.is<ast::VEntity>(a->object)) {
      const EntityId entity = in.values.get<ast::VEntity>(a->object).entity;
      // Descriptor records are created in the target's semantic world. The same interned
      // address can be used on both targets before both worlds contain the corresponding record.
      auto check_world = [&](const ast::Target& t) -> std::optional<ConstLayout> {
        if (const auto* world = universe().world_for(t)) {
          if (const auto* record = world->entities.find(entity)) {
            const bool is_fn = record->kind == sema::EntityKind::function;
            if (record->constant_object != ConstId::none)
              return ConstLayout{a->offset, 0, entity, record->constant_object, is_fn};
            if (is_fn) return ConstLayout{a->offset, 0, entity, {}, true};
          }
        }
        return std::nullopt;
      };
      if (auto hit = check_world(source_target(key.target))) return *hit;
      if (key.target == obj::target::wasm32) {
        if (auto hit = check_world(ast::wasm32_wasip1)) return *hit;
      } else if (key.target == obj::target::wasm64) {
        if (auto hit = check_world(ast::wasm64_wasip1)) return *hit;
      }
      return {a->offset, 0, entity, {}, false};
    }
    EntityId e = in.entities.add<EntityId>(ast::mix(ast::seed("ycxx.pipeline.string"), in.values.fp(a->object)));
    return {a->offset, 0, e, a->object, false};
  }
  if (in.values.is<ast::VInt>(c)) {
    const ast::Bits128 v = in.values.get<ast::VInt>(c).bits;
    return {std::int64_t(v.lo), std::int64_t(v.hi), {}, {}, false};
  }
  if (in.values.is<ast::VFloat>(c)) {  // an x87 value's sign and exponent are its high bits
    const ast::Bits128 v = in.values.get<ast::VFloat>(c).bits;
    return {std::int64_t(v.lo), std::int64_t(v.hi), {}, {}, false};
  }
  return {};  // a null pointer, or not a constant `lower` reads: `lower` reports what it cannot use
}

static_assert(ir::layout_source<QueryLayout>);

// ------------------------------------------------------------------------------------- functions

// Every function's source re-runs after any edit to the unit and scans it: quadratic in the
// unit's functions per edit, cheap at α sizes (#121 indexes it).
namespace {
// Whether an IR node reaches a landing pad irgen made: an invoke, a resume, or a throw or rethrow
// with an unwind successor (one into a try block's handler need not involve the others, #2442).
bool unwinds_to_pad(const ir::Node& node) {
  return node.op == ir::Op::invoke || node.op == ir::Op::invoke_ind || node.op == ir::Op::resume ||
         ((node.op == ir::Op::throw_ || node.op == ir::Op::rethrow) && node.nsucc != 0);
}

// An entity's qualified name from the bound universe's sema records, else its handle.
std::string entity_name(EntityId e) {
  std::string out;
  const sema::World* w = nullptr;
  for (const sema::World* candidate : {universe().world, universe().linux_world, universe().aarch64_linux_world,
                                       universe().wasm32_unknown_world, universe().wasm32_wasip1_world,
                                       universe().wasm64_unknown_world, universe().wasm64_wasip1_world}) {
    if (candidate && candidate->entities.find(e)) {
      w = candidate;
      break;
    }
  }
  const auto name = [&](this const auto& self, EntityId x, int depth) -> void {
    const sema::EntityRec* r = w ? w->entities.find(x) : nullptr;
    if (!r) {
      std::format_to(std::back_inserter(out), "entity {}", std::to_underlying(x));
      return;
    }
    if (r->scope != EntityId::none && depth < 8) {
      self(r->scope, depth + 1);
      out += "::";
    }
    out += w->ins.names.spelling(r->name);
    // A specialization: its template arguments, so `Describe<int>` and `Describe<int*>` differ.
    if (r->templ != EntityId::none) {
      const auto arg = [&](this const auto& one, const ast::TemplateArg& a) -> std::string {
        switch (a.kind) {
          case ast::TemplateArgKind::type: return w->types.spell(a.type);
          case ast::TemplateArgKind::value: {
            const sema::ValueRec v = w->values.rec(a.value);
            if (v.kind == sema::ValueKind::integer) return std::to_string(static_cast<std::int64_t>(v.bits));
            if (v.kind == sema::ValueKind::null_pointer) return "nullptr";
            return "…";
          }
          case ast::TemplateArgKind::pack: {
            std::string p;
            for (const ast::TemplateArg& x : w->ins.seqs.elements(a.elems)) p += (p.empty() ? "" : ", ") + one(x);
            return p;
          }
          case ast::TemplateArgKind::template_:
            return a.templ != EntityId::none ? std::string(w->ins.names.spelling(w->entities.rec(a.templ).name)) : w->types.spell(a.type);
        }
        return "?";
      };
      out += '<';
      bool first = true;
      for (const ast::TemplateArg& a : r->args) {
        const std::string text = arg(a);
        if (text.empty()) continue;  // an empty pack
        out += (first ? "" : ", ") + text;
        first = false;
      }
      out += '>';
    }
  };
  name(e, 0);
  return out;
}
}  // namespace

void trace_describe(std::string& out, const FnKey& k) { out += entity_name(k.fn); }

engine::SourceSpan tu_span(const engine::Db& db, TuId tu) {
  const TuSource* src = db.peek<TuSourceIn>(tu);
  return src && src->file ? pp::file_span(db, pp::FileId{*src->file}) : engine::SourceSpan{};
}

engine::SourceSpan function_span(const engine::Db& db, const FnKey& k) {
  const TuSource* src = db.peek<TuSourceIn>(k.tu);
  const TranslationUnit* tu = db.peek<TuUnit>(k.tu);
  if (!src || !src->file || !tu) return {};
  for (const FunctionDef& f : tu->functions)
    if (f.entity == k.fn) return item_span(db, *universe().in, pp::FileId{*src->file}, f.item);
  return {};
}


engine::query_task<UnitNonthrowingFunctions::Value> UnitNonthrowingFunctions::run(engine::Ctx& cx, TuId id) {
  const TranslationUnit& tu = co_await cx.fetch<TuUnit>(id);
  std::vector<EntityId> functions;
  for (const Entity& entity : tu.entities)
    if (entity.nonthrowing) functions.push_back(entity.id);
  std::ranges::sort(functions);
  co_return functions;
}

namespace {
template <class Pair>
std::optional<std::uint32_t> indexed(const std::vector<Pair>& by_handle, EntityId e) {
  auto it = std::ranges::lower_bound(by_handle, e, {}, &Pair::first);
  if (it == by_handle.end() || it->first != e) return std::nullopt;
  return it->second;
}
}  // namespace

engine::query_task<UnitIndex> UnitIndexQ::run(engine::Ctx& cx, TuId tu) {
  const TranslationUnit& u = co_await cx.fetch<TuUnit>(tu);
  UnitIndex out;
  for (std::uint32_t i = 0; i < u.functions.size(); ++i) out.functions.emplace_back(u.functions[i].entity, i);
  for (std::uint32_t i = 0; i < u.entities.size(); ++i) out.entities.emplace_back(u.entities[i].id, i);
  // Stable: equal handles keep the unit's order, so a lookup finds what a scan of it would.
  for (auto* v : {&out.functions, &out.entities}) std::ranges::stable_sort(*v, {}, &std::pair<EntityId, std::uint32_t>::first);
  co_return out;
}

engine::query_task<ShapeIndex> UnitShapeIndex::run(engine::Ctx& cx, TuId tu) {
  const Shapes& shapes = co_await cx.fetch<UnitShapes>(tu);
  ShapeIndex out;
  for (std::uint32_t i = 0; i < shapes.classes.size(); ++i) out.classes.emplace_back(shapes.classes[i].entity, i);
  for (std::uint32_t i = 0; i < shapes.enums.size(); ++i) out.enums.emplace_back(shapes.enums[i].entity, i);
  // Stable: a lookup finds the first record of an entity, as the maps it replaces kept it.
  for (auto* v : {&out.classes, &out.enums}) std::ranges::stable_sort(*v, {}, &std::pair<EntityId, std::uint32_t>::first);
  co_return out;
}

namespace {
bool special_returns_this(const TranslationUnit& u, const Entity& e) {
  switch (e.special) {
    case Special::constructor:
    case Special::base_object_constructor:
    case Special::destructor:
    case Special::base_object_destructor: return true;
    case Special::this_adjusting_entry: {
      const auto target = std::ranges::find(u.entities, e.scope, &Entity::id);
      return target != u.entities.end() && target->special == Special::destructor;
    }
    default: return false;
  }
}
}  // namespace

engine::query_task<UnitFunctionFacts> UnitFunctionFactsQ::run(engine::Ctx& cx, TuId tu) {
  const TranslationUnit& u = co_await cx.fetch<TuUnit>(tu);
  UnitFunctionFacts out;
  const ast::Target& target = unit_target(cx, tu);
  const bool cdtor_this = target.returns_this_from_cdtor();
  irgen::TypeFacts types(*universe().in, target);
  for (const Entity& e : u.entities) {
    if (!e.is_function) continue;
    if (e.is_constexpr) out.constexpr_functions.push_back(e.id);
    if (auto n = types.parameters_before_ellipsis(e.type)) out.variadic_functions.push_back({e.id, *n});
    if (cdtor_this && special_returns_this(u, e)) out.returns_this_functions.push_back(e.id);
  }
  std::ranges::sort(out.constexpr_functions);
  std::ranges::sort(out.variadic_functions, {}, &VariadicFunction::entity);
  std::ranges::sort(out.returns_this_functions);
  co_return out;
}

engine::query_task<FunctionSource> FunctionSourceQ::run(engine::Ctx& cx, FnKey k) {
  auto [tu, index] = co_await cx.par_fetch(engine::q<TuUnit>{k.tu}, engine::q<UnitIndexQ>{k.tu});
  FunctionSource out;
  // The last definition, as a scan of the definitions in order would keep.
  for (auto it = std::ranges::lower_bound(index.functions, k.fn, {}, &std::pair<EntityId, std::uint32_t>::first);
       it != index.functions.end() && it->first == k.fn; ++it)
    out.def = tu.functions[it->second];
  out.is_main = k.fn == tu.main;
  if (auto e = indexed(index.entities, k.fn)) {
    const Entity& entity = tu.entities[*e];
    out.declared = true;
    out.specialization = entity.template_type.has_value();
    out.scope = entity.scope;
    if (special_returns_this(tu, entity) && unit_target(cx, k.tu).returns_this_from_cdtor())
      out.returns_this = true;
  }
  if (out.def.unwind == UnwindEligibility::hosted_cleanup || out.def.unwind_cleanups)
    out.cleanup_resume = tu.cleanup_resume;
  co_return out;
}

// `Facts` for `function_ir`: types and integer constants from the interners, string literals from
// `Constants`, declarations from the function's source.
class UnitFacts : public irgen::TypeFacts {
 public:
  UnitFacts(const FunctionSource& src, const UnitFunctionFacts& unit, const Shapes& shapes, const ShapeIndex& index,
            const ast::Target& target)
      : TypeFacts(*universe().in, target), src_(&src), unit_(&unit) {
    // Looked up through the unit's index, not by a scan of its classes per question (#938).
    enum_underlying = [&shapes, &index](EntityId e) {
      if (const EnumShape* s = enum_shape(shapes, index, e)) return s->underlying;
      return ast::builtin(*universe().in, ast::Builtin::int_);
    };
    bases_of = [&shapes, &index](EntityId c) {
      if (const ClassShape* s = class_shape(shapes, index, c)) return s->bases;
      return std::vector<EntityId>{};
    };
    virtual_base_index = [&shapes, &index](EntityId c, EntityId base) -> std::optional<std::uint32_t> {
      const ClassShape* s = class_shape(shapes, index, c);
      if (!s || !s->vbase_layout) return std::nullopt;
      const auto direct = std::ranges::find(s->bases, base);
      if (direct == s->bases.end() || std::ranges::contains(s->vbase_layout->nonvirtual, std::uint32_t(direct - s->bases.begin())))
        return std::nullopt;
      return s->vbase_layout->vbase_index(base);
    };
    virtual_bases_of = [&shapes, &index](EntityId c) {
      const ClassShape* s = class_shape(shapes, index, c);
      if (s && s->vbase_layout) return s->vbase_layout->virtual_bases;
      return std::vector<EntityId>{};
    };
    bit_field_width = [&shapes, &index](EntityId c, std::uint32_t field) -> std::uint8_t {
      const ClassShape* s = class_shape(shapes, index, c);
      return s && field < s->bit_widths.size() ? s->bit_widths[field] : 0;
    };
    field_type = [&shapes, &index](EntityId c, std::uint32_t field) -> std::optional<QualType> {
      const ClassShape* s = class_shape(shapes, index, c);
      if (s && field < s->fields.size()) return s->fields[field];
      return std::nullopt;
    };
    potentially_overlapping_field = [&shapes, &index](EntityId c, std::uint32_t field) {
      const ClassShape* s = class_shape(shapes, index, c);
      return s && std::ranges::binary_search(s->overlapping_fields, field);
    };
    is_union = [&shapes, &index](EntityId c) {
      const ClassShape* s = class_shape(shapes, index, c);
      return s && s->union_;
    };
    destructor_of = [&shapes, &index](EntityId c) {
      const ClassShape* s = class_shape(shapes, index, c);
      return s ? s->destructor : EntityId::none;
    };
  }
  ConstId string_address(ConstId c) { return universe().consts->address_of(c); }
  bool is_constexpr(EntityId e) { return std::ranges::binary_search(unit_->constexpr_functions, e); }
  bool is_main(EntityId e) { return e != EntityId::none && e == src_->def.entity && src_->is_main; }
  bool returns_this(EntityId e) const { return std::ranges::binary_search(unit_->returns_this_functions, e); }
  std::optional<std::uint32_t> ellipsis_after(EntityId e) {
    auto it = std::ranges::lower_bound(unit_->variadic_functions, e, {}, &VariadicFunction::entity);
    if (it == unit_->variadic_functions.end() || it->entity != e) return std::nullopt;
    return it->parameters;
  }

 private:
  const FunctionSource* src_;
  const UnitFunctionFacts* unit_;
};
static_assert(irgen::Facts<UnitFacts>);

engine::query_task<Generated> FunctionGen::run(engine::Ctx& cx, FnKey k) {
  auto [src, unit, shapes, shape_index] =
      co_await cx.par_fetch(engine::q<FunctionSourceQ>{k}, engine::q<UnitFunctionFactsQ>{k.tu}, engine::q<UnitShapes>{k.tu},
                            engine::q<UnitShapeIndex>{k.tu});
  const auto* config = unit_config(cx, k.tu);
  UnitFacts facts(src, unit, shapes, shape_index, config ? *config->target : *universe().target);
  const FunctionDef& d = src.def;
  irgen::FunctionInput input{d.entity, d.decl, d.body, d.item, d.body_offset};
  input.exceptions_enabled = !config || config->exceptions_enabled;
  input.threadsafe_statics = !config || config->threadsafe_statics;
  if (config) input.compatibility = config->compatibility;
  input.this_type = d.this_type;
  input.returns_this = src.returns_this;
  input.openmp_runtime = d.openmp_runtime;
  input.openmp_parallel_runtime = d.openmp_parallel_runtime;
  input.destructor_table = d.destructor_table;
  input.constructor_table = d.constructor_table;
  input.secondary_vptrs = d.secondary_vptrs;
  input.address_point = d.address_point;
  input.vtt_parameter = d.vtt_parameter;
  input.skipped_bases = d.skipped_bases;
  input.vtt_vptrs = d.vtt_vptrs;
  input.base_entries = d.base_entries;
  input.vtt_table = d.vtt_table;
  input.adjusted_target = d.adjusted_target;
  input.this_adjustment = d.this_adjustment;
  input.vcall_offset = d.vcall_offset;
  const auto& seqs = universe().in->seqs;
  const auto locals = d.body.locals;
  bool needs_nonthrowing = facts.classify(facts.return_type(d.decl.type)) == irgen::TypeClass::record;
  for (std::uint32_t index = 0, count = seqs.size(locals); !needs_nonthrowing && index < count; ++index) {
    QualType type = seqs.at(locals, index).type;
    while (facts.classify(type) == irgen::TypeClass::array) type = facts.element(type);
    needs_nonthrowing = facts.classify(type) == irgen::TypeClass::record;
  }
  input.unwind_cleanups = input.exceptions_enabled && d.unwind_cleanups && src.cleanup_resume != EntityId::none;
  input.catches = input.unwind_cleanups && d.catches;
  input.handler_types = d.handler_types;
  input.terminate = d.terminate;
  // With exceptions, irgen also tells an x86-64 Linux frame whether its body may raise one
  // (FunctionIr::throws, #1931).
  const ast::Target& target = config ? *config->target : *universe().target;
  if (needs_nonthrowing || input.unwind_cleanups ||
      (input.exceptions_enabled && target.triple == ast::x86_64_linux.triple))
    input.nonthrowing_functions = co_await cx.fetch<UnitNonthrowingFunctions>(k.tu);
  input.guards = d.guards;
  input.guard_acquire = d.guard_acquire;
  input.guard_release = d.guard_release;
  input.guard_abort = d.guard_abort;
  input.atexit = d.atexit;
  input.dso = d.dso;
  if (d.unwind == UnwindEligibility::hosted_catch) {
    input.hosted_catch = true;
    input.catch_int_binding = d.hosted_catch->int_binding;
  }
  // The Linux targets refuse a call whose exception would need a cleanup the landing pads cannot
  // express (#1929, #1991).
  const bool target_is_linux = facts.target().triple == ast::x86_64_linux.triple ||
                               facts.target().triple == ast::aarch64_linux.triple;
  if (input.exceptions_enabled) {
    if (target_is_linux) input.unwind_cleanup_checks = irgen::UnwindCleanupChecks::all_calls;
    else if (facts.target().triple == ast::aarch64_darwin.triple)
      input.unwind_cleanup_checks = irgen::UnwindCleanupChecks::aggregate_defaults;
  }
  if (d.unwind == UnwindEligibility::hosted_cleanup) input.cleanup_call = d.cleanup_call;
  auto f = irgen::function_ir(*universe().in, input, facts);
  if (!f) {
    auto error = co_await located_error(cx, k.tu, ast::Loc{d.item, f.error().at.value_or(d.body_offset)},
                                        std::move(f.error().message));
    co_return Generated{std::nullopt, std::move(error)};
  }
  co_return Generated{std::move(*f), std::nullopt, d.plain_immediate_template};
}

namespace {
// A body's text without its `func @N` line's handle, which means nothing to a reader.
std::string unnamed(std::string text) {
  if (const std::size_t brace = text.find(" {"); text.starts_with("func @") && brace != std::string::npos) text.replace(0, brace, "func");
  return text;
}
}  // namespace

std::string FunctionIr::show(const FunctionIrValue& v) {
  if (v.error) return v.error->detail();
  return v.body ? unnamed(ir::print(EntityId::none, *v.body)) : std::string();
}

std::string Lower::show(const Lowered& v) {
  if (v.error) return v.error->detail();
  return v.body ? unnamed(l2::print(EntityId::none, v.body->f)) : std::string();
}

std::string Optimized::describe(const Key& k) {
  std::string out = "{";
  engine::describe_into(out, k.unit);
  out += ", ";
  engine::describe_into(out, k.target);
  out += ", ";
  engine::describe_into(out, k.level);
  if (k.mode != OptimizationMode::none) {
    out += ", ";
    engine::describe_into(out, k.mode);
  }
  return out + '}';
}

std::string Optimized::show(const Machine& m) {
  std::string decision;
  switch (m.rewrites) {
    case RewriteOutcome::none: break;
    case RewriteOutcome::applied:
      decision = std::format("{0}=heuristic candidates={1} applied={1} validation=passed\n",
                             m.fused_pairs ? "prepass" : "path", m.candidates);
      break;
    case RewriteOutcome::no_candidates:
      if (!m.fused_pairs && m.fusion == FusionOutcome::none) decision = "path=baseline fallback=no_candidates\n";
      break;
    case RewriteOutcome::rejected:
      decision = std::format("path=baseline candidates={} applied=0 fallback=validation_or_emission_failed\n",
                             m.candidates);
      break;
    case RewriteOutcome::unsupported_target: decision = "path=baseline fallback=unsupported_target\n"; break;
  }
  if (m.fused_pairs != 0)
    decision = std::format("path=solver fused_pairs={} saved_bytes={} validation=passed\n", m.fused_pairs, m.saved_bytes) + decision;
  std::string_view fusion_fallback;
  switch (m.fusion) {
    case FusionOutcome::none: break;
    case FusionOutcome::no_candidates: fusion_fallback = "no_candidates"; break;
    case FusionOutcome::invalid_model: fusion_fallback = "invalid_model"; break;
    case FusionOutcome::budget_exhausted: fusion_fallback = "budget_exhausted"; break;
    case FusionOutcome::rejected: fusion_fallback = "emitted_size_or_codegen_validation_failed"; break;
  }
  if (!fusion_fallback.empty()) {
    if (decision.empty()) decision = "path=baseline ";
    decision += std::format("fusion_fallback={}\n", fusion_fallback);
  }
  if (m.linux_code)
    return decision + std::format("{} bytes, {} relocations\n", m.linux_code->bytes.size(), m.linux_code->relocs.size());
  if (m.wasm_code)
    return decision + std::format("{} bytes, {} relocations\n", m.wasm_code->expr.size(), m.wasm_code->relocs.size()) +
           wasm::disassemble(*m.wasm_code, [](EntityId e) { return entity_name(e); });
  if (m.code)
    return decision + std::format("{} bytes, {} relocations\n", m.code->bytes.size(), m.code->relocs.size()) +
           aarch64::disassemble(*m.code, [](EntityId e) { return entity_name(e); });
  return m.error.empty() ? decision : decision + "error: " + m.error;
}

namespace {

std::string_view tuning_outcome(TuningOutcome outcome) {
  switch (outcome) {
    case TuningOutcome::none: return "none";
    case TuningOutcome::no_match: return "no_match";
    case TuningOutcome::applied: return "applied";
    case TuningOutcome::rejected: return "rejected";
    case TuningOutcome::ambiguous: return "ambiguous";
  }
  std::unreachable();
}

}  // namespace

std::string TuningDecision::show(const Value& v) {
  const auto outcome = tuning_outcome(v.outcome);
  const auto& contract = tuning_contracts[v.contract];
  auto result = json::dump(json::Object{
      {"decision", std::string(contract.decision)}, {"strategy", std::string(contract.strategy_name)},
      {"phase", std::string(contract.phase)}, {"input", std::string(contract.input)},
      {"target", std::string(source_target(v.target).triple)},
      {"outcome", std::string(outcome)}, {"reason", v.reason}, {"rules", json::to_json(v.matches)},
      {"shadowed", json::to_json(v.shadowed)}, {"budgetExhausted", json::to_json(v.budget_exhausted)},
      {"fusedPairs", v.fused_pairs}, {"shortenedConstants", v.shortened_constants},
      {"rewrittenNodes", v.rewritten_nodes}, {"savedBytes", v.saved_bytes},
  });
  std::string out = std::format("{} ({})\nDecision {}\nPhase {}\nStrategy {}\n", outcome, v.reason,
                                contract.decision, contract.phase, contract.strategy_name);
  for (const auto& id : v.matches) out += std::format("Rule {}\n", id);
  for (const auto& id : v.shadowed) out += std::format("Shadowed rule {}\n", id);
  for (const auto& id : v.budget_exhausted) out += std::format("Match budget exhausted for rule {}\n", id);
  if (v.fused_pairs)
    out += std::format("{} fused pair(s), {} bytes saved\n", v.fused_pairs, v.saved_bytes);
  if (v.shortened_constants)
    out += std::format("{} shortened constant(s), {} bytes saved\n", v.shortened_constants, v.saved_bytes);
  if (v.rewritten_nodes)
    out += std::format("{} rewritten L2 instruction(s), {} bytes saved\n", v.rewritten_nodes, v.saved_bytes);
  return out + "tuning_result=" + result + '\n';
}

std::string Codegen::show(const Value& v) {
  std::string out = Optimized::show(v.machine);
  if (!v.machine.ok()) return out;
  if (v.tuning_fingerprint) {
    const auto fp = *v.tuning_fingerprint;
    out += std::format("tuning_fingerprint={:016x}{:016x}\n", fp.hi, fp.lo);
    if (const auto* unit = universe().units->find(fp)) {
      const auto graph = capture_tuning_graph(unit->body.f, *universe().in);
      if (!graph.empty()) out += "tuning_graph=" + graph + '\n';
    }
  }
  if (v.tuning != TuningOutcome::none) out += std::format("tuning={}\n", tuning_outcome(v.tuning));
  for (const auto& id : v.tuning_rules) out += "tuning_rule=" + id + '\n';
  if (v.machine.linux_code) {
    out += "code_hex=";
    for (const auto byte : v.machine.linux_code->bytes)
      std::format_to(std::back_inserter(out), "{:02x}", byte);
    out += '\n';
  }
  return out;
}

namespace {

const ir::FunctionDebug* peek_function_debug(const engine::Db& db, FnKey k) {
  if (const ir::FunctionDebug* dbg = db.peek<FunctionDebug>(k)) return dbg;
  if (const Generated* gen = db.peek<FunctionGen>(k); gen && gen->ir) return &gen->ir->debug;
  return nullptr;
}

void shift_unnamed(std::string& text, std::span<annotations::RecordedSpan> spans) {
  const std::size_t brace = text.find(" {");
  if (!text.starts_with("func @") || brace == std::string::npos) return;
  const std::uint32_t delta = static_cast<std::uint32_t>(brace - 4);
  text.replace(0, brace, "func");
  for (annotations::RecordedSpan& s : spans) {
    if (s.span.begin >= brace) s.span.begin -= delta;
    if (s.span.end >= brace) s.span.end -= delta;
  }
}

void add_l1_source_span(annotations::AnnotatedText& out, const engine::Db& db, std::optional<pp::FileId> file,
                        TuId tu, EntityId fn, std::uint32_t l1_node, annotations::TextSpan span) {
  if (!file) return;
  const ir::FunctionDebug* dbg = peek_function_debug(db, FnKey{tu, fn});
  if (!dbg || l1_node >= dbg->loc.size()) return;
  const engine::SourceSpan src = loc_span(db, *universe().in, *file, dbg->loc[l1_node]);
  if (src.file.empty() || src.line == 0) return;
  const std::uint32_t fi = out.intern_file(src.file);
  const annotations::SourceSpanAnnotation ann{fi, src.line, src.column, src.end_line, src.end_column};
  for (const auto& existing : out.annotations) {
    if (existing.span == span && std::holds_alternative<annotations::SourceSpanAnnotation>(existing.payload) &&
        std::get<annotations::SourceSpanAnnotation>(existing.payload) == ann)
      return;
  }
  out.add(span, ann);
}

annotations::AnnotatedText annotate_machine(const Machine& m, const engine::Db* db, const FnKey* fn_key,
                                            const Codegen::Value* cg) {
  annotations::AnnotatedText out;
  std::string decision;
  switch (m.rewrites) {
    case RewriteOutcome::none: break;
    case RewriteOutcome::applied:
      decision = std::format("{0}=heuristic candidates={1} applied={1} validation=passed\n",
                             m.fused_pairs ? "prepass" : "path", m.candidates);
      break;
    case RewriteOutcome::no_candidates:
      if (!m.fused_pairs && m.fusion == FusionOutcome::none) decision = "path=baseline fallback=no_candidates\n";
      break;
    case RewriteOutcome::rejected:
      decision = std::format("path=baseline candidates={} applied=0 fallback=validation_or_emission_failed\n",
                             m.candidates);
      break;
    case RewriteOutcome::unsupported_target: decision = "path=baseline fallback=unsupported_target\n"; break;
  }
  if (m.fused_pairs != 0)
    decision = std::format("path=solver fused_pairs={} saved_bytes={} validation=passed\n", m.fused_pairs, m.saved_bytes) + decision;
  std::string_view fusion_fallback;
  switch (m.fusion) {
    case FusionOutcome::none: break;
    case FusionOutcome::no_candidates: fusion_fallback = "no_candidates"; break;
    case FusionOutcome::invalid_model: fusion_fallback = "invalid_model"; break;
    case FusionOutcome::budget_exhausted: fusion_fallback = "budget_exhausted"; break;
    case FusionOutcome::rejected: fusion_fallback = "emitted_size_or_codegen_validation_failed"; break;
  }
  if (!fusion_fallback.empty()) {
    if (decision.empty()) decision = "path=baseline ";
    decision += std::format("fusion_fallback={}\n", fusion_fallback);
  }

  const auto tu_file = db && fn_key ? peek_tu_file(*db, fn_key->tu) : std::nullopt;
  const Lowered* lowered = db && fn_key ? db->peek<Lower>(*fn_key) : nullptr;
  const l2::Function* l2_fn = lowered && lowered->body ? &lowered->body->f : nullptr;

  auto attach_l2_and_source = [&](annotations::TextSpan span, std::uint32_t l2_node) {
    if (l2_node == annotations::no_node) return;
    out.add(span, annotations::OriginAnnotation{annotations::CodeStage::l2, 0, l2_node});
    if (!l2_fn || !db || !fn_key || l2_node >= l2_fn->origins.size()) return;
    for (const ir::Origin& orig : l2_fn->origins.of(ir::NodeId(l2_node))) {
      const std::uint32_t sym = orig.function == fn_key->fn ? 0 : out.intern_string(entity_name(orig.function));
      out.add(span, annotations::OriginAnnotation{annotations::CodeStage::l1, sym, ir::raw(orig.node)});
      add_l1_source_span(out, *db, tu_file, fn_key->tu, orig.function, ir::raw(orig.node), span);
    }
  };

  auto attach_tuning_summary = [&](std::uint32_t line_end) {
    const annotations::TextSpan hdr{0, line_end, 1, 1, 1, line_end + 1};
    if (m.fused_pairs != 0) {
      out.add(hdr, annotations::TuningAnnotation{
                       out.intern_string("divrem"),
                       cg && !cg->tuning_rules.empty() ? out.intern_string(cg->tuning_rules.front()) : 0,
                       out.intern_string("applied"),
                       static_cast<std::int32_t>(m.saved_bytes),
                       0,
                   });
    } else if (cg && cg->tuning != TuningOutcome::none) {
      out.add(hdr, annotations::TuningAnnotation{
                       out.intern_string("tuning"),
                       !cg->tuning_rules.empty() ? out.intern_string(cg->tuning_rules.front()) : 0,
                       out.intern_string(tuning_outcome(cg->tuning)),
                       static_cast<std::int32_t>(m.saved_bytes),
                       0,
                   });
    }
    if (!fusion_fallback.empty()) {
      out.add(hdr, annotations::NoteAnnotation{annotations::NoteSeverity::info, out.intern_string("tuning"),
                                               out.intern_string(fusion_fallback)});
    }
  };

  if (m.linux_code) {
    out.text = decision + std::format("{} bytes, {} relocations\n", m.linux_code->bytes.size(), m.linux_code->relocs.size());
    const std::uint32_t nl = static_cast<std::uint32_t>(out.text.find('\n'));
    const std::uint32_t end = nl == std::uint32_t(std::string::npos) ? static_cast<std::uint32_t>(out.text.size()) : nl;
    const annotations::TextSpan hdr{0, end, 1, 1, 1, end + 1};
    out.add(hdr, annotations::MetricAnnotation{out.intern_string("size"),
                                               static_cast<std::int64_t>(m.linux_code->bytes.size()),
                                               annotations::MetricUnit::bytes});
    attach_tuning_summary(end);
    annotations::recompute_line_columns(out.text, out.annotations);
    out.sort();
    return out;
  }

  if (m.wasm_code) {
    const std::string prefix = decision + std::format("{} bytes, {} relocations\n", m.wasm_code->expr.size(), m.wasm_code->relocs.size());
    std::vector<annotations::RecordedSpan> spans;
    const std::string body = wasm::disassemble(*m.wasm_code, [](EntityId e) { return entity_name(e); }, &spans);
    const std::uint32_t shift = static_cast<std::uint32_t>(prefix.size());
    out.text = prefix + body;
    const std::uint32_t nl = static_cast<std::uint32_t>(out.text.find('\n'));
    attach_tuning_summary(nl == std::uint32_t(std::string::npos) ? static_cast<std::uint32_t>(out.text.size()) : nl);
    const std::uint32_t s_size = out.intern_string("size");
    for (const auto& rec : spans) {
      annotations::TextSpan sp = rec.span;
      sp.begin += shift;
      sp.end += shift;
      out.add(sp, annotations::NodeRefAnnotation{annotations::CodeStage::asm_, rec.kind, rec.id, rec.pc_begin, rec.pc_end});
      if (rec.kind == annotations::NodeKind::func) {
        out.add(sp, annotations::MetricAnnotation{s_size, static_cast<std::int64_t>(m.wasm_code->expr.size()),
                                                  annotations::MetricUnit::bytes});
      } else if (rec.kind == annotations::NodeKind::directive && rec.id < m.wasm_code->relocs.size()) {
        const auto& r = m.wasm_code->relocs[rec.id];
        const std::string sym = r.target != EntityId::none ? entity_name(r.target) : std::string();
        out.add(sp, annotations::CodegenAnnotation{annotations::CodegenFact::reloc, out.intern_string(sym), r.offset});
        attach_l2_and_source(sp, annotations::origin_at(m.wasm_code->origins, r.offset));
      }
    }
    annotations::recompute_line_columns(out.text, out.annotations);
    out.sort();
    return out;
  }

  if (m.code) {
    const std::string prefix = decision + std::format("{} bytes, {} relocations\n", m.code->bytes.size(), m.code->relocs.size());
    std::vector<annotations::RecordedSpan> spans;
    const std::string body = aarch64::disassemble(*m.code, [](EntityId e) { return entity_name(e); }, &spans);
    const std::uint32_t shift = static_cast<std::uint32_t>(prefix.size());
    out.text = prefix + body;
    const std::uint32_t nl = static_cast<std::uint32_t>(out.text.find('\n'));
    attach_tuning_summary(nl == std::uint32_t(std::string::npos) ? static_cast<std::uint32_t>(out.text.size()) : nl);
    const std::uint32_t s_size = out.intern_string("size");
    for (const auto& rec : spans) {
      annotations::TextSpan sp = rec.span;
      sp.begin += shift;
      sp.end += shift;
      out.add(sp, annotations::NodeRefAnnotation{annotations::CodeStage::asm_, rec.kind, rec.id, rec.pc_begin, rec.pc_end});
      out.add(sp, annotations::MetricAnnotation{s_size, static_cast<std::int64_t>(rec.pc_end - rec.pc_begin),
                                                annotations::MetricUnit::bytes});
      const std::uint32_t l2_node = annotations::origin_at(m.code->origins, rec.pc_begin);
      attach_l2_and_source(sp, l2_node);
      for (const obj::reloc& r : m.code->relocs) {
        if (r.offset != rec.pc_begin) continue;
        const std::string sym = r.symbol < m.code->targets.size() ? entity_name(m.code->targets[r.symbol]) : "?";
        out.add(sp, annotations::CodegenAnnotation{annotations::CodegenFact::reloc, out.intern_string(sym), r.offset});
      }
      for (const aarch64::CallSite& c : m.code->calls) {
        if (c.call != rec.pc_begin) continue;
        const std::string det = c.landing ? std::format("lp=0x{:x}{}", *c.landing, c.handler ? " handler" : " cleanup")
                                          : std::string("call");
        out.add(sp, annotations::CodegenAnnotation{annotations::CodegenFact::call_site, out.intern_string(det),
                                                   c.landing.value_or(0)});
      }
      for (const aarch64::FrameRow& fr : m.code->frame_rows) {
        if (fr.offset != rec.pc_begin) continue;
        const auto fact = fr.state == aarch64::FrameState::entry ? annotations::CodegenFact::epilogue
                                                                 : annotations::CodegenFact::prologue;
        const std::string_view st = fr.state == aarch64::FrameState::entry ? "entry"
                                  : fr.state == aarch64::FrameState::saved_pair ? "saved_pair"
                                  : "frame_pointer";
        out.add(sp, annotations::CodegenAnnotation{fact, out.intern_string(st), fr.offset});
      }
    }
    annotations::recompute_line_columns(out.text, out.annotations);
    out.sort();
    return out;
  }

  out.text = m.error.empty() ? decision : decision + "error: " + m.error;
  if (!m.error.empty()) {
    const std::uint32_t b = static_cast<std::uint32_t>(decision.size());
    const std::uint32_t e = static_cast<std::uint32_t>(out.text.size());
    out.add({b, e, 1, 1, 1, 1},
            annotations::NoteAnnotation{annotations::NoteSeverity::error, out.intern_string("codegen"),
                                        out.intern_string(m.error)});
    annotations::recompute_line_columns(out.text, out.annotations);
  }
  return out;
}

}  // namespace

annotations::AnnotatedText FunctionIr::show_annotated(const engine::Db& db, const FnKey& k, const FunctionIrValue& v) {
  if (v.error) return {v.error->detail()};
  if (!v.body) return {};
  annotations::AnnotatedText out;
  std::vector<annotations::RecordedSpan> spans;
  out.text = ir::print(EntityId::none, *v.body, &spans);
  shift_unnamed(out.text, spans);
  const auto tu_file = peek_tu_file(db, k.tu);
  for (const auto& rec : spans) {
    out.add(rec.span, annotations::NodeRefAnnotation{annotations::CodeStage::l1, rec.kind, rec.id, 0, 0});
    if (rec.kind == annotations::NodeKind::node) {
      add_l1_source_span(out, db, tu_file, k.tu, k.fn, rec.id, rec.span);
    }
  }
  out.sort();
  return out;
}

annotations::AnnotatedText Lower::show_annotated(const engine::Db& db, const FnKey& k, const Lowered& v) {
  if (v.error) return {v.error->detail()};
  if (!v.body) return {};
  annotations::AnnotatedText out;
  std::vector<annotations::RecordedSpan> spans;
  out.text = l2::print(EntityId::none, v.body->f, &spans);
  shift_unnamed(out.text, spans);
  const auto tu_file = peek_tu_file(db, k.tu);
  for (const auto& rec : spans) {
    out.add(rec.span, annotations::NodeRefAnnotation{annotations::CodeStage::l2, rec.kind, rec.id, 0, 0});
    if (rec.kind == annotations::NodeKind::node && rec.id < v.body->f.origins.size()) {
      for (const ir::Origin& orig : v.body->f.origins.of(ir::NodeId(rec.id))) {
        const std::uint32_t sym = orig.function == k.fn ? 0 : out.intern_string(entity_name(orig.function));
        out.add(rec.span, annotations::OriginAnnotation{annotations::CodeStage::l1, sym, ir::raw(orig.node)});
        add_l1_source_span(out, db, tu_file, k.tu, orig.function, ir::raw(orig.node), rec.span);
      }
    }
  }
  out.sort();
  return out;
}

annotations::AnnotatedText Optimized::show_annotated(const engine::Db& db, const OptKey&, const Machine& m) {
  return annotate_machine(m, &db, nullptr, nullptr);
}

annotations::AnnotatedText Codegen::show_annotated(const engine::Db& db, const Key& k, const Value& v) {
  annotations::AnnotatedText out = annotate_machine(v.machine, &db, &k.function, &v);
  if (!v.machine.ok()) return out;
  if (v.tuning_fingerprint) {
    const auto fp = *v.tuning_fingerprint;
    out.text += std::format("tuning_fingerprint={:016x}{:016x}\n", fp.hi, fp.lo);
    if (const auto* unit = universe().units->find(fp)) {
      const auto graph = capture_tuning_graph(unit->body.f, *universe().in);
      if (!graph.empty()) out.text += "tuning_graph=" + graph + '\n';
    }
  }
  if (v.tuning != TuningOutcome::none) out.text += std::format("tuning={}\n", tuning_outcome(v.tuning));
  for (const auto& id : v.tuning_rules) out.text += "tuning_rule=" + id + '\n';
  if (v.machine.linux_code) {
    out.text += "code_hex=";
    for (const auto byte : v.machine.linux_code->bytes)
      std::format_to(std::back_inserter(out.text), "{:02x}", byte);
    out.text += '\n';
  }
  return out;
}

engine::query_task<FunctionIrValue> FunctionIr::run(engine::Ctx& cx, FnKey k) {
  const Generated& g = co_await cx.fetch<FunctionGen>(k);
  if (!g.ir) co_return FunctionIrValue{std::nullopt, g.error};
  co_return FunctionIrValue{g.ir->body, std::nullopt, g.ir->unwinds, g.ir->terminates, g.ir->throws,
                            g.plain_immediate_template};
}

engine::query_task<ir::FunctionDebug> FunctionDebug::run(engine::Ctx& cx, FnKey k) {
  const Generated& g = co_await cx.fetch<FunctionGen>(k);
  co_return g.ir ? g.ir->debug : ir::FunctionDebug{};
}

namespace {

bool linux_ellipsis_scalar(ir::TypeLayout l) {
  return l.kind == ir::TypeKind::pointer || (l.kind == ir::TypeKind::integer && (l.size == 4 || l.size == 8));
}

bool linux_integer_scalar(ir::TypeLayout l) {
  return l.kind == ir::TypeKind::boolean || linux_ellipsis_scalar(l) ||
         (l.kind == ir::TypeKind::integer && (l.size == 1 || l.size == 2 || l.size == 16));
}

enum class LinuxSignatureUse { definition, direct_call, indirect_call };
constexpr std::string_view linux_variadic_int128 = "128-bit integers in variadic functions are unsupported";

std::string linux_signature_help(std::string_view error) {
  if (error == linux_variadic_int128)
    return "use a non-variadic signature for the 128-bit value, or use a supported type if it preserves the value";
  return {};
}

// Check the original signature of each function and call before lowering erases the types.
std::string_view linux_signature_error(const ast::Interners& in, const QueryLayout& layout, QualType type,
                                       LinuxSignatureUse use, bool ordinary) {
  using enum LinuxSignatureUse;
  QualType canonical = in.types.canon(type);
  if (!in.types.is<ast::TFunction>(canonical)) return "the function type is unavailable";
  auto f = in.types.get<ast::TFunction>(canonical);
  if (f.variadic && use == definition && !ordinary) return "only ordinary free variadic definitions are supported";
  const bool fixed_direct = !f.variadic && use != indirect_call;
  // Member functions, closure call operators, template specializations and calls through
  // pointers place INTEGER records as ordinary functions do; `this` is the first INTEGER
  // argument (#640).
  const bool allow_aggregates = !f.variadic;
  auto error_for = [&](QualType value, bool result) -> std::string_view {
    auto builtin = ast::builtin_of(in, value);
    // An x87 long double passes in memory and returns in ST0 (AMD64 psABI §3.2.3, X87 class).
    if (builtin && ast::is_value_floating(*builtin)) return {};
    auto l = layout.type(value);
    if (l.unusable_class_alignment) return "a class whose requested alignment has no usable object layout";
    if (l.copy_abi_unknown)
      return result ? "defaulted copy ABI classification is unavailable for the result"
                    : "defaulted copy ABI classification is unavailable for a parameter";
    if (f.variadic && l.kind == ir::TypeKind::integer && l.size == 16)  // #1172
      return linux_variadic_int128;
    if ((result && l.kind == ir::TypeKind::void_) || linux_integer_scalar(l) ||
        (allow_aggregates && (l.sysv_eightbytes || l.sysv_stack_record || l.sysv_x87_record))) return {};
    // A NO_CLASS record takes no register or stack slot in any call, through a pointer or an
    // ellipsis too. GCC and Clang agree on a variadic one only up to 16 bytes: Clang passes a
    // larger one in memory, and GCC's callers omit it while its variadic callees skip it (#641).
    if (l.sysv_empty_record && (!f.variadic || l.size <= 16)) return {};
    // A class not trivial for calls, empty or not, passes by address and returns through the
    // hidden result pointer; so does any result of more than two eightbytes (MEMORY) (#641).
    if (allow_aggregates && l.kind == ir::TypeKind::record && !l.layout_uncertain &&
        ((!l.trivial_calls && !l.calls_abi_uncertain) ||
         (l.trivial_calls && result && l.size > 16 && !l.empty && !l.sysv_empty_record)))
      return {};
    if (allow_aggregates && l.kind == ir::TypeKind::record)
      return result ? "unsupported aggregate result layout" : "unsupported aggregate parameter layout";
    if (fixed_direct)
      return result ? "unsupported fixed-prototype result type" : "unsupported fixed-prototype parameter type";
    if (use == direct_call)
      return result ? "unsupported direct variadic result type" : "unsupported direct variadic parameter type";
    return result ? "only void, bool, integer, pointer and reference results are supported"
                  : "only bool, integer, pointer and reference parameters are supported";
  };
  if (auto error = error_for(f.ret, true); !error.empty()) return error;
  for (QualType p : in.seqs.elements(f.params))
    if (auto error = error_for(p, false); !error.empty()) return error;
  return {};
}

std::string_view linux_ellipsis_error(const ast::Interners& in, const QueryLayout& layout,
                                      const ir::Function& body, ir::NodeId call) {
  const bool indirect = body.node(call).op == ir::Op::call_ind || body.node(call).op == ir::Op::invoke_ind;
  auto imms = body.imms_of(call);
  auto ellipsis = imms[indirect ? 0 : 1], byval = imms[indirect ? 1 : 2];
  // The tail values have already undergone the default argument promotions ([expr.call]).
  // The by-value bits distinguish class objects from genuine pointer arguments.
  auto args = body.operands_of(call).subspan(indirect ? 2 : 1);
  for (std::size_t i = args.size() - ellipsis; i < args.size(); ++i) {
    QualType type = body.value(args[i]).type.type;
    auto builtin = ast::builtin_of(in, type);
    if (builtin == ast::Builtin::long_double) return "x87 long double ellipsis arguments are unsupported";
    auto l = layout.type(type);
    if (!((byval >> i) & 1) && (linux_ellipsis_scalar(l) || builtin == ast::Builtin::double_))
      continue;
    // A call-trivial empty class of up to 16 bytes takes no slot, as a named one (#641).
    if (((byval >> i) & 1) && l.kind == ir::TypeKind::pointer) {
      auto object = layout.type(ast::pointee_of(in, type));
      if (object.sysv_empty_record && object.size <= 16) continue;
    }
    return "only double, 32- and 64-bit integer, and pointer ellipsis arguments are supported";
  }
  return {};
}

std::uint32_t written_call_tokens(const ast::Interners& in, const FunctionDef& def, ast::Loc at, EntityId callee) {
  if (at.item != def.item || def.body.tree == ast::NodeId::none) return 0;
  std::uint32_t tokens = 0;
  ast::Red(in.ast, def.body.tree, def.body_offset).find(at.offset, [&](const ast::Red& node) {
    for (const ast::Red* cursor = &node; cursor && cursor->offset() == at.offset; cursor = cursor->parent()) {
      if (!(cursor->is<ast::Call>() && cursor->get<ast::Call>().function == callee) &&
          !(cursor->is<ast::UnsequencedCall>() && cursor->get<ast::UnsequencedCall>().function == callee))
        continue;
      // Nested calls can start at the same token. Use a span only when the callee
      // distinguishes the written call that produced the failure.
      if (tokens) { tokens = 0; return; }
      tokens = cursor->width();
    }
  });
  return tokens;
}

}  // namespace

engine::query_task<Lowered> Lower::run(engine::Ctx& cx, FnKey k) {
  if (k.piece != 0) {  // a coroutine's resume or destroy function, split with its ramp
    const Lowered& whole = co_await cx.fetch<Lower>(FnKey{k.tu, k.fn});
    if (!whole.body || k.piece > whole.piece_bodies.size()) co_return Lowered{std::nullopt, {}, whole.error};
    co_return Lowered{whole.piece_bodies[k.piece - 1], whole.objects, std::nullopt, false, whole.runtime, whole.pieces};
  }
  const FunctionIrValue& f = co_await cx.fetch<FunctionIr>(k);
  const auto* source_config = unit_config(cx, k.tu);
  const ast::Target& target = source_config ? *source_config->target : *universe().target;
  const bool target_is_linux = object_target(target) == obj::target::x86_64_linux;
  if (!f.body && !target_is_linux) co_return Lowered{std::nullopt, {}, f.error};
  auto [shapes, shape_index] = co_await cx.par_fetch(engine::q<UnitShapes>{k.tu}, engine::q<UnitShapeIndex>{k.tu});
  QueryLayout layout(cx, shapes, shape_index, target,
                     source_config ? source_config->compatibility : ast::Compatibility::spec);
  ir::LowerConfig config;
  config.pointer_bytes = target.pointer_size;
  config.wasm_abi = target.is_wasm();
  config.atomic8 = target.gnu_atomic_width(1);
  config.atomic16 = target.gnu_atomic_width(2);
  config.atomic32 = target.gnu_atomic_width(4);
  config.atomic64 = target.gnu_atomic_width(8);
  const bool aapcs64_linux = object_target(target) == obj::target::aarch64_linux;
  config.passes_empty_argument =
      aapcs64_linux || (!target_is_linux && !config.wasm_abi && source_config && source_config->compatibility == ast::Compatibility::gcc);
  config.passes_empty_records = aapcs64_linux;
  config.aapcs64_even_registers = aapcs64_linux;
  config.eight_byte_stack_slots = aapcs64_linux;
  config.darwin_gcc_record_tail = object_target(target) == obj::target::aarch64_macos &&
                                  source_config && source_config->compatibility == ast::Compatibility::gcc;
  config.aapcs64_va_list = aapcs64_linux;
  config.binary128 = aapcs64_linux || config.wasm_abi;
  // A retained immediate caller can reference this definition, which never runs natively
  // ([expr.const.imm]). Keep its ABI and symbol while constant evaluation continues to execute
  // the original L1: its body can call immediate functions that have no native definition.
  // FunctionIr carries the flag so that Lower reads no FunctionSourceQ off Linux.
  if (f.body && !f.body->nodes.empty() && f.plain_immediate_template) config.unreachable_body = ir::NodeId(0);
  // A cleanup can contain a synthetic terminate handler without a written try block.
  const bool uses_native_handlers = f.body && std::ranges::any_of(f.body->nodes, [](const ir::Node& node) {
    return node.op == ir::Op::catch__begin;
  });
  if (target_is_linux) {
    const ast::Interners& in = *universe().in;
    const FunctionSource& src = co_await cx.fetch<FunctionSourceQ>(k);
    const FunctionDef& def = src.def;
    // The callees' records below still read the whole unit (#943).
    const TranslationUnit& tu = co_await cx.fetch<TuUnit>(k.tu);
    auto ordinary_free_function = [&](const Entity& e) {
      return !e.template_type && !layout.is_class(e.scope);
    };
    bool ordinary = !def.this_type && src.declared && !src.specialization && !layout.is_class(src.scope);
    QualType type = def.body.deduced ? def.body.deduced_type : def.decl.type;
    if (auto error = linux_signature_error(in, layout, type, LinuxSignatureUse::definition, ordinary); !error.empty()) {
      auto message = layout.overflowed() ? std::string("object size exceeds target limit")
                                         : std::format("x86-64 System V ABI: {}", error);
      auto located = co_await located_signature_error(cx, k.tu, ast::Loc{def.item, def.body_offset}, std::move(message),
                                                     layout.overflowed() ? std::string{} : linux_signature_help(error));
      co_return Lowered{std::nullopt, {}, std::move(located)};
    }
    if (!f.body) co_return Lowered{std::nullopt, {}, f.error};
    const ir::Function& body = *f.body;
    const std::size_t node_count = config.unreachable_body ? 0 : body.nodes.size();
    for (std::size_t i = 0; i < node_count; ++i) {
      const auto n = ir::NodeId(static_cast<std::uint32_t>(i));
      const ir::Op op = body.node(n).op;
      const bool direct = op == ir::Op::call || op == ir::Op::invoke;
      std::optional<QualType> callee;
      EntityId callee_id = EntityId::none;
      bool ordinary_callee = false;
      if (direct) {
        callee_id = EntityId(static_cast<std::uint32_t>(body.imms_of(n)[0]));
        auto e = std::ranges::find(tu.entities, callee_id, &Entity::id);
        if (e != tu.entities.end()) {
          callee = e->type;
          ordinary_callee = ordinary_free_function(*e);
        }
      } else if (op == ir::Op::call_ind || op == ir::Op::invoke_ind) {
        QualType ptr = body.value(body.operands_of(n)[1]).type.type;
        callee = ast::pointee_of(in, ptr);
      } else continue;
      const auto use = direct ? LinuxSignatureUse::direct_call : LinuxSignatureUse::indirect_call;
      std::string_view error = callee ? linux_signature_error(in, layout, *callee, use, ordinary_callee)
                                      : "the function type is unavailable";
      if (direct && callee && !error.empty()) {
        // The declaration can still have a placeholder return type. Read the signature already
        // deduced in this unit without depending on the callee's lowering ([dcl.spec.auto]).
        const auto definition = std::ranges::find(tu.functions, callee_id, &FunctionDef::entity);
        if (definition != tu.functions.end() && definition->body.deduced)
          error = linux_signature_error(in, layout, definition->body.deduced_type, use, ordinary_callee);
      }
      // A hosted handler's invoke has no ellipsis arguments.
      if (error.empty() && (op != ir::Op::invoke || def.unwind_cleanups)) error = linux_ellipsis_error(in, layout, body, n);
      if (error.empty()) continue;
      const ir::FunctionDebug& debug = co_await cx.fetch<FunctionDebug>(k);
      auto at = i < debug.loc.size() ? debug.loc[i] : ast::Loc{def.item, def.body_offset};
      auto message = layout.overflowed() ? std::string("object size exceeds target limit")
                                         : std::format("x86-64 System V ABI: call: {}", error);
      auto located = co_await located_error(cx, k.tu, at, std::move(message), written_call_tokens(in, def, at, callee_id),
                                           layout.overflowed() ? std::string{} : linux_signature_help(error));
      co_return Lowered{std::nullopt, {}, std::move(located)};
    }
    config.sysv_amd64 = true;
    if (def.unwind == UnwindEligibility::cleanup_free_with_throw && tu.throw_runtime)
      config.throw_runtime = &*tu.throw_runtime;
    if (def.unwind == UnwindEligibility::hosted_catch || def.catches || uses_native_handlers)
      config.catch_all = tu.catch_runtime;
    if (def.unwind == UnwindEligibility::hosted_cleanup) config.cleanup_resume = tu.cleanup_resume;
    // irgen emits these only for local cleanups and handlers when the function's input allowed
    // them; a throw or rethrow straight into a handler has no invoke or resume (#2442).
    if (def.unwind_cleanups && std::ranges::any_of(body.nodes, unwinds_to_pad)) {
      config.unwind_cleanups = true;
      config.cleanup_resume = tu.cleanup_resume;
    }
    // A throw needs the frame's unwind information, which x86-64 Linux writes as AArch64 Linux
    // does (#1931): a throw with nothing to destroy unwinds through the frame as well (#2162).
    if (def.unwind_throws && tu.throw_runtime) config.throw_runtime = &*tu.throw_runtime;
    // Extend outgoing narrow results for interoperability. Lowering truncates incoming results
    // to the declared width, as the System V AMD64 psABI §3.2.3 leaves excess bits unspecified.
    config.min_result_bits = 32;
  } else if (aapcs64_linux && !config.unreachable_body) {
    // The same certified throws, handlers and cleanups as x86-64 Linux, with AAPCS64's calls (#1991).
    const FunctionSource& src = co_await cx.fetch<FunctionSourceQ>(k);
    const FunctionDef& def = src.def;
    const TranslationUnit& tu = co_await cx.fetch<TuUnit>(k.tu);
    if (def.unwind == UnwindEligibility::cleanup_free_with_throw && tu.throw_runtime)
      config.throw_runtime = &*tu.throw_runtime;
    if (def.unwind == UnwindEligibility::hosted_catch || def.catches || uses_native_handlers)
      config.catch_all = tu.catch_runtime;
    if (def.unwind == UnwindEligibility::hosted_cleanup) config.cleanup_resume = src.cleanup_resume;
    if (def.unwind_cleanups && std::ranges::any_of(f.body->nodes, unwinds_to_pad)) {
      config.unwind_cleanups = true;
      config.cleanup_resume = tu.cleanup_resume;
    }
    // Every AArch64 Linux frame has its unwind information (aarch64::FrameUnwind), so a throw
    // with nothing to destroy unwinds through it as well (#2162).
    if (def.unwind_throws && tu.throw_runtime) config.throw_runtime = &*tu.throw_runtime;
  } else if (config.wasm_abi) {
    // Gated strictly to WebAssembly so non-Wasm query traces (`stream.golden`) stay untouched.
    const FunctionSource& src = co_await cx.fetch<FunctionSourceQ>(k);
    config.returns_this = src.returns_this;
    if (config.returns_this) config.wasm_direct_result = l2::Type::ptr;
    const ast::Interners& in = *universe().in;
    const QualType fty = src.def.body.deduced ? src.def.body.deduced_type : src.def.decl.type;
    const QualType cf = in.types.canon(fty);
    if (in.types.is<ast::TFunction>(cf)) {
      const auto& tf = in.types.get<ast::TFunction>(cf);
      config.variadic = tf.variadic;
      const ir::TypeLayout rl = layout.type(tf.ret);
      if ((rl.kind == ir::TypeKind::integer && rl.size == 16) ||
          (rl.kind == ir::TypeKind::floating && rl.format == ast::FloatFormat::binary128))
        config.wasm_indirect_scalar_return = true;
      if (!config.returns_this) {
        const auto promote = [&](l2::Type t) -> std::optional<l2::Type> {
          if (t == l2::Type::state || t == l2::Type::i128 || t == l2::Type::f128) return std::nullopt;
          if (l2::is_int(t) && l2::bits(t, target.pointer_size) < config.min_result_bits)
            return l2::int_of_bits(config.min_result_bits);
          return t;
        };
        switch (rl.kind) {
          case ir::TypeKind::void_: break;
          case ir::TypeKind::boolean: config.wasm_direct_result = promote(l2::Type::i1); break;
          case ir::TypeKind::pointer: config.wasm_direct_result = l2::Type::ptr; break;
          case ir::TypeKind::integer:
            if (auto i = l2::int_of_bits(rl.size * 8)) config.wasm_direct_result = promote(*i);
            break;
          case ir::TypeKind::floating:
            if (rl.format == ast::FloatFormat::binary32) config.wasm_direct_result = l2::Type::f32;
            else if (rl.format == ast::FloatFormat::binary64) config.wasm_direct_result = l2::Type::f64;
            break;
          case ir::TypeKind::record:
            if (!rl.wasm_empty) config.wasm_direct_result = promote(rl.wasm_singleton);
            break;
          case ir::TypeKind::member_pointer:
            if (rl.size == target.pointer_size) config.wasm_direct_result = l2::ptr_int(target.pointer_size);
            break;
          default: break;
        }
      }
    }
  } else if (object_target(target) == obj::target::aarch64_macos && !config.unreachable_body &&
             std::ranges::any_of(f.body->nodes, [](const ir::Node& n) {
               return unwinds_to_pad(n) || n.op == ir::Op::throw_ || n.op == ir::Op::rethrow;
             })) {
    // arm64 Darwin: the same certified throws, handlers and cleanups as Linux (#1930).
    const FunctionSource& src = co_await cx.fetch<FunctionSourceQ>(k);
    const FunctionDef& def = src.def;
    const TranslationUnit& tu = co_await cx.fetch<TuUnit>(k.tu);
    if (def.unwind == UnwindEligibility::hosted_cleanup) config.cleanup_resume = src.cleanup_resume;
    if (def.unwind == UnwindEligibility::cleanup_free_with_throw && tu.throw_runtime)
      config.throw_runtime = &*tu.throw_runtime;
    if (def.unwind == UnwindEligibility::hosted_catch || def.catches || uses_native_handlers)
      config.catch_all = tu.catch_runtime;
    if (def.unwind_cleanups && std::ranges::any_of(f.body->nodes, unwinds_to_pad)) {
      config.unwind_cleanups = true;
      config.cleanup_resume = tu.cleanup_resume;
    }
    if (def.unwind_throws && tu.throw_runtime) config.throw_runtime = &*tu.throw_runtime;
  }
  // A coroutine splits into its ramp, which is its own symbol, and its resume and destroy
  // functions, whose entities are made here from its own (docs/design/coroutines.md).
  std::vector<EntityId> pieces;
  std::vector<l2::Function> piece_l2;
  auto l2 = [&]() -> std::expected<l2::Function, ir::LowerError> {
    if (!ir::is_coroutine(*f.body)) return ir::lower(*f.body, k.fn, layout, config);
    ast::Interners& in = *universe().in;
    for (std::string_view piece : {"resume", "destroy"})
      pieces.push_back(in.entities.add<EntityId>(
          ast::mix(ast::mix(ast::seed("ycxx.pipeline.coroutine"), ast::seed(piece)), in.entities.fp(k.fn))));
    auto split = ir::lower_coroutine(*f.body, k.fn, {pieces[0], pieces[1]}, layout, config);
    if (!split) return std::unexpected(split.error());
    piece_l2.push_back(std::move(split->resume));
    piece_l2.push_back(std::move(split->destroy));
    return std::move(split->ramp);
  }();
  if (layout.overflowed()) {
    const FunctionSource& src = co_await cx.fetch<FunctionSourceQ>(k);
    auto error = co_await located_error(cx, k.tu, ast::Loc{src.def.item, src.def.body_offset},
                                        "object size exceeds target limit");
    co_return Lowered{std::nullopt, {}, std::move(error)};
  }
  if (!l2) {
    // Only an error needs positions.
    const ir::FunctionDebug& debug = co_await cx.fetch<FunctionDebug>(k);
    std::optional<ast::Loc> at;
    if (ir::raw(l2.error().node) < debug.loc.size()) at = debug.loc[ir::raw(l2.error().node)];
    auto error = co_await located_error(cx, k.tu, at, "lower: " + l2.error().message);
    co_return Lowered{std::nullopt, {}, std::move(error)};
  }
  // Both targets' general registers hold 64 bits: an `i128` becomes two of them (#1172).
  // WebAssembly additionally splits `f128` into two `i64` words and uses prepended sret for
  // 128-bit runtime helper returns.
  ir::Int128Support int128_support{};
  if (config.wasm_abi) {
    int128_support.split_f128 = true;
    int128_support.indirect_128_returns = true;
  }
  std::vector<RuntimeUse> runtime;
  auto legalize = [&](l2::Function body) {
    return ir::legalize(std::move(body), int128_support, [&](ir::Runtime r) {
      auto used = std::ranges::find(runtime, r, &RuntimeUse::function);
      if (used != runtime.end()) return used->entity;
      const EntityId e = universe().in->entities.add<EntityId>(
          ast::mix(ast::seed("ycxx.pipeline.runtime"), ast::seed(ir::name_of(r))));
      runtime.push_back({r, e});
      return e;
    });
  };
  auto legal = legalize(std::move(*l2));
  std::vector<L2Body> piece_bodies;
  for (l2::Function& piece : piece_l2) {
    if (!legal) break;
    auto legal_piece = legalize(std::move(piece));
    if (!legal_piece) legal = std::unexpected(legal_piece.error());
    else piece_bodies.push_back(L2Body{std::move(*legal_piece)});
  }
  if (!legal) {
    // The L2 node came from an L1 node, whose position it takes.
    const ir::FunctionDebug& debug = co_await cx.fetch<FunctionDebug>(k);
    std::optional<ast::Loc> at;
    if (legal.error().at && ir::raw(*legal.error().at) < debug.loc.size()) at = debug.loc[ir::raw(*legal.error().at)];
    auto error = co_await located_error(cx, k.tu, at, "legalize: " + legal.error().message);
    co_return Lowered{std::nullopt, {}, std::move(error)};
  }
  co_return Lowered{L2Body{std::move(*legal)}, {layout.objects().begin(), layout.objects().end()}, std::nullopt,
                    config.unreachable_body.has_value(), std::move(runtime), std::move(pieces),
                    std::move(piece_bodies)};
}

// The entities a function's code refers to (address and direct call operands).
struct SymbolReference {
  ir::EntityId entity;
  l2::Op op;
};

std::vector<SymbolReference> references(const l2::Function& body) {
  std::vector<SymbolReference> out;
  for (std::uint32_t n = 0; n < body.nodes.size(); ++n) {
    l2::Op op = body.nodes[n].op;
    if (op == l2::Op::symbol || op == l2::Op::call || op == l2::Op::invoke || op == l2::Op::invoke_cleanup)
      out.push_back({ir::EntityId(std::uint32_t(body.imms_of(ir::NodeId(n))[0])), op});
  }
  // The LSDA's type table names its handlers' `type_info` objects, through cells (#2454).
  for (ir::EntityId type_info : body.type_table)
    if (type_info != ir::EntityId::none) out.push_back({type_info, l2::Op::unwind_br});
  return out;
}

struct SymbolAddresses {
  std::vector<EntityId> direct, got;
};

// ELF default-visible symbols can be preempted, so their addresses use the GOT, on x86-64 and
// AArch64 alike (#2022); a linker gives a definition in the same executable, or a hidden one in
// the same shared object, a direct address. Local definitions can use the symbol itself in a
// direct displacement.
struct TuSymbolAddresses {
  using Key = TuId;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k); }
  using Value = SymbolAddresses;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu) {
    auto [u, index] = co_await cx.par_fetch(engine::q<TuUnit>{tu}, engine::q<UnitIndexQ>{tu});
    const bool target_is_linux = obj::is_elf(object_target(unit_target(cx, tu)));
    Value out;
    auto add = [&](EntityId id) {
      if (target_is_linux) {
        auto e = indexed(index.entities, id);
        if (!e || !u.entities[*e].has_local_binding()) return;
      }
      out.direct.push_back(id);
    };
    for (const FunctionDef& f : u.functions) add(f.entity);
    for (const Variable& v : u.variables) add(v.entity);
    // A table or descriptor local to the unit (#1155) is defined here and has no GOT entry.
    for (const DynamicTable& t : u.dynamic_tables) {
      const auto e = indexed(index.entities, t.entity);
      if (e && u.entities[*e].has_local_binding()) out.direct.push_back(t.entity);
    }
    // So is a compound type's local descriptor (`CompoundTypeInfo`).
    for (const Entity& e : u.entities)
      if (e.special == Special::type_info && e.scope == EntityId::none && e.has_local_binding())
        out.direct.push_back(e.id);
    if (target_is_linux) {
      for (const Entity& e : u.entities)
        if (!e.has_local_binding() && (e.linkage == ast::Linkage::external || e.linkage == ast::Linkage::module))
          out.got.push_back(e.id);
      std::ranges::sort(out.got);
    }
    std::ranges::sort(out.direct);
    co_return out;
  }
};

// How a function's code addresses one entity it refers to: a cell per entity of the unit, so an
// edit that changes the unit's symbol list (a new definition, a variable's initializer, which is
// part of its identity) re-checks these answers instead of every function's unit (#938).
enum class SymbolAccess : std::uint8_t { other, direct, got };
struct SymbolKey {
  TuId tu;
  EntityId entity = EntityId::none;
  bool operator==(const SymbolKey&) const = default;
};
void trace_describe(std::string& out, const SymbolKey& k) {  // for traces (#245)
  trace_describe(out, k.tu);
  out += ", ";
  trace_describe(out, FnKey{k.tu, k.entity});
}
struct SymbolAccessQ {
  using Key = SymbolKey;
  static engine::SourceSpan trace_span(const engine::Db& db, const Key& k) { return tu_span(db, k.tu); }
  using Value = SymbolAccess;
  static engine::query_task<Value> run(engine::Ctx& cx, SymbolKey k) {
    const SymbolAddresses& symbols = co_await cx.fetch<TuSymbolAddresses>(k.tu);
    if (std::ranges::binary_search(symbols.direct, k.entity)) co_return SymbolAccess::direct;
    if (std::ranges::binary_search(symbols.got, k.entity)) co_return SymbolAccess::got;
    co_return SymbolAccess::other;
  }
};

engine::query_task<UnitRef> UnitQ::run(engine::Ctx& cx, FnKey k) {
  const Lowered& lowered = co_await cx.fetch<Lower>(k);
  if (!lowered.body) co_return UnitRef{std::nullopt, lowered.error};
  // Which references can be addressed directly, including the function's constant objects. The
  // others are asked one entity at a time, in the order the body first refers to them.
  OptUnit u{*lowered.body, {}, {}};
  const std::vector<SymbolReference> refs = references(u.body.f);
  std::vector<SymbolKey> asked;
  for (const SymbolReference& r : refs)
    if (!std::ranges::contains(lowered.objects, r.entity, &ConstantObjectUse::entity) &&
        !std::ranges::contains(lowered.pieces, r.entity) && !std::ranges::contains(asked, r.entity, &SymbolKey::entity))
      asked.push_back({k.tu, r.entity});
  const auto access = co_await cx.par_map<SymbolAccessQ>(asked);
  for (auto [e, op] : refs) {
    auto at = std::ranges::find(asked, e, &SymbolKey::entity);
    const SymbolAccess a = at == asked.end() ? SymbolAccess::direct : access[at - asked.begin()].get();
    if (a == SymbolAccess::direct)
      u.local.push_back(e);
    else if (op == l2::Op::symbol && a == SymbolAccess::got)
      u.got_symbols.push_back(e);
  }
  for (auto* ids : {&u.local, &u.got_symbols}) {
    std::ranges::sort(*ids);
    ids->erase(std::ranges::unique(*ids).begin(), ids->end());
  }
  co_return UnitRef{universe().units->add(std::move(u)), std::nullopt, refs.empty()};
}

struct DivisionRewrite {
  std::uint32_t node;
  std::uint32_t immediate;
  l2::Op op;
  std::uint64_t operand;
  bool operator==(const DivisionRewrite&) const = default;
};

namespace {

bool unsigned_division(const l2::Node& node) {
  return node.flags == 0 && (node.op == l2::Op::udiv || node.op == l2::Op::urem);
}

std::vector<DivisionRewrite> power_of_two_divisions(const l2::Function& body) {
  std::vector<DivisionRewrite> rewrites;
  if (std::ranges::none_of(body.nodes, unsigned_division)) return rewrites;

  // Successor arguments live in operands too. Changing the constant is safe only when this
  // division or remainder is its sole use.
  std::vector<std::uint8_t> uses(body.values.size());
  for (const auto operand : body.operands) {
    auto& count = uses[ir::raw(operand)];
    if (count < 2) ++count;
  }
  for (std::uint32_t i = 0; i < body.nodes.size(); ++i) {
    const auto& node = body.nodes[i];
    if (!unsigned_division(node)) continue;
    const auto divisor = body.operands_of(ir::NodeId(i))[1];
    const auto& value = body.value(divisor);
    if (value.param || uses[ir::raw(divisor)] != 1 ||
        (value.type != l2::Type::i32 && value.type != l2::Type::i64))
      continue;
    const auto& constant = body.nodes[value.def];
    if (constant.op != l2::Op::const_) continue;
    auto bits = body.imms[constant.imm0];
    if (value.type == l2::Type::i32) bits = std::uint32_t(bits);
    if (!std::has_single_bit(bits)) continue;

    // In both widths, division by 2^k drops the low k bits. The remainder retains exactly
    // those bits. The nonzero divisor and in-range shift preserve defined behavior.
    if (node.op == l2::Op::udiv)
      rewrites.push_back({i, constant.imm0, l2::Op::lshr, std::uint64_t(std::countr_zero(bits))});
    else
      rewrites.push_back({i, constant.imm0, l2::Op::and_, bits - 1});
  }
  return rewrites;
}

std::optional<l2::Function> rewrite_divisions(const l2::Function& body,
                                              std::span<const DivisionRewrite> rewrites) {
  if (rewrites.empty()) return {};
  auto transformed = body;
  for (const auto& rewrite : rewrites) {
    transformed.nodes[rewrite.node].op = rewrite.op;
    transformed.imms[rewrite.immediate] = rewrite.operand;
  }
  return transformed;
}

}  // namespace

struct DivisionModel {
  using Key = Fp128;
  using Value = std::vector<DivisionRewrite>;
  static engine::query_task<Value> run(engine::Ctx& cx, Key unit) {
    auto rewrites = power_of_two_divisions(universe().units->at(unit).body.f);
    co_await cx.stop_point();
    co_return rewrites;
  }
  static std::string show(const Value& v) {
    return std::format("model=unsigned_power_of_two_division candidates={}", v.size());
  }
};

using DivisionGroups = std::vector<std::vector<x86_64::DivisionSite>>;

void division_prefix_choices(std::span<const x86_64::DivisionSite> group,
                             std::vector<cm::PrefixChoice>& choices) {
  choices.clear();
  std::array<std::uint32_t, 2> counts{};
  for (const auto& site : group) {
    ++counts[site.quotient];
    choices.push_back({std::min(counts[0], counts[1]), site.saved_bytes});
  }
}

struct FusionModel {
  DivisionGroups groups;
  std::string error;
};
struct DivisionFusionModel {
  using Key = Fp128;
  using Value = FusionModel;
  static engine::query_task<Value> run(engine::Ctx& cx, Key unit) {
    co_await cx.stop_point();
    auto groups = x86_64::group_divisions(universe().units->at(unit).body.f, cx.stop_token());
    co_await cx.stop_point();
    if (!groups) co_return Value{{}, groups.error()};
    co_return Value{std::move(*groups), {}};
  }
  static std::string show(const Value& v) {
    if (!v.error.empty()) return "model=unsigned_divrem_fusion fallback=" + v.error;
    auto out = std::format("model=unsigned_divrem_fusion equivalence_groups={}", v.groups.size());
    if (v.groups.size() == 1 && v.groups.front().size() <= 8) {
      std::vector<cm::PrefixChoice> choices;
      division_prefix_choices(v.groups.front(), choices);
      out += "\nprefix_capacity:byte_benefit";
      for (const auto choice : choices) out += std::format(" {}:{}", choice.capacity, choice.benefit);
    }
    return out;
  }
};

struct FusionResult {
  std::vector<x86_64::DivisionPair> pairs;
  std::uint32_t saved_bytes = 0;
  std::size_t visits = 0;
  std::optional<cm::PrefixFailure> failure;
};
struct DivisionFusionSolve {
  static constexpr std::size_t visit_budget = 4'096;
  using Key = Fp128;
  using Value = FusionResult;
  static std::string describe(const Key& unit) {
    std::string key;
    engine::describe_into(key, unit);
    return key + std::format(", model=unsigned_divrem_fusion backend=exact_prefix budget={}", visit_budget);
  }
  static engine::query_task<Value> run(engine::Ctx& cx, Key unit) {
    // Optimized builds the model first. Fetch the completed value to record the dependency,
    // then do the solve synchronously on this worker.
    const auto& model = co_await cx.fetch<DivisionFusionModel>(unit);
    co_await cx.stop_point();
    Value result;
    std::vector<cm::PrefixChoice> choices;
    for (const auto& group : model.groups) {
      co_await cx.stop_point();
      if (group.size() > visit_budget - result.visits)
        co_return Value{{}, 0, result.visits, cm::PrefixFailure::budget_exhausted};

      division_prefix_choices(group, choices);
      const auto selected = cm::solve_prefix_choices(choices, visit_budget - result.visits, cx.stop_token());
      co_await cx.stop_point();
      if (!selected) co_return Value{{}, 0, result.visits, selected.error()};
      result.visits += group.size();

      // An accepted later site must have a free earlier site of the opposite operation.
      // Prefix feasibility ensures this in both directions, so reconstruct in source order.
      std::array<std::vector<ir::NodeId>, 2> free;
      auto next = selected->begin();
      for (std::size_t i = 0; i < group.size(); ++i) {
        const auto& site = group[i];
        if (next == selected->end() || *next != i) {
          free[site.quotient].push_back(site.node);
          continue;
        }
        auto& opposite = free[!site.quotient];
        if (opposite.empty()) co_return Value{{}, 0, result.visits, cm::PrefixFailure::unsupported};
        result.pairs.push_back({opposite.back(), site.node});
        opposite.pop_back();
        result.saved_bytes += site.saved_bytes;
        ++next;
      }
    }
    co_await cx.stop_point();
    co_return result;
  }
  static std::string show(const Value& v) {
    if (v.failure)
      return std::format("model=unsigned_divrem_fusion backend=exact_prefix budget={} visits={} fallback={}",
                         visit_budget, v.visits,
                         *v.failure == cm::PrefixFailure::budget_exhausted ? "budget_exhausted" : "invalid_model");
    return std::format("model=unsigned_divrem_fusion backend=exact_prefix budget={} visits={} outcome=optimal pairs={} predicted_saved_bytes={}",
                       visit_budget, v.visits, v.pairs.size(), v.saved_bytes);
  }
};

struct DivisionFusionValidate {
  struct Key {
    Fp128 unit;
    x86_64::CodegenOptions x86;
    bool operator==(const Key&) const = default;
  };
  using Value = Machine;
  static engine::query_task<Value> run(engine::Ctx& cx, Key key) {
    const auto& u = universe().units->at(key.unit);
    const auto& fusion = co_await cx.fetch<DivisionFusionSolve>(key.unit);
    const auto& rewrites = co_await cx.fetch<DivisionModel>(key.unit);
    co_await cx.stop_point();

    auto rewritten = rewrite_divisions(u.body.f, rewrites);
    const auto& body = rewritten ? *rewritten : u.body.f;
    auto heuristic = x86_64::compile_function(body, u.local, u.got_symbols, {}, key.x86);
    co_await cx.stop_point();
    const auto candidates = std::uint32_t(rewrites.size());
    if (!heuristic) {
      if (rewritten) heuristic = x86_64::compile_function(u.body.f, u.local, u.got_symbols, {}, key.x86);
      co_await cx.stop_point();
      if (!heuristic)
        co_return Machine{std::nullopt, heuristic.error(), {}, RewriteOutcome::rejected,
                          candidates, 0, 0, FusionOutcome::rejected};
      co_return Machine{std::nullopt, {}, std::move(*heuristic), RewriteOutcome::rejected,
                        candidates, 0, 0, FusionOutcome::rejected};
    }
    const auto outcome = rewritten ? RewriteOutcome::applied : RewriteOutcome::no_candidates;
    auto paired = x86_64::compile_function(body, u.local, u.got_symbols, fusion.pairs, key.x86);
    co_await cx.stop_point();
    if (paired && paired->bytes.size() + fusion.saved_bytes == heuristic->bytes.size())
      co_return Machine{std::nullopt, {}, std::move(*paired), outcome, candidates,
                        std::uint32_t(fusion.pairs.size()), fusion.saved_bytes};
    co_return Machine{std::nullopt, {}, std::move(*heuristic), outcome, candidates, 0, 0, FusionOutcome::rejected};
  }
  static std::string show(const Value& v) { return Optimized::show(v); }
  static std::string errors(const Value& v) { return Optimized::errors(v); }
};

engine::query_task<Machine> Optimized::run(engine::Ctx& cx, OptKey k) {
  (void)cx.fetch<CostModelIn>(k.target);  // part of `target` (§O8); level 0 reads no cost
  const OptUnit& u = universe().units->at(k.unit);
  // Level 0: `lower` already ran (it made the unit); selection and stack slots (§O7).
  if (k.target == obj::target::x86_64_linux) {
    RewriteOutcome outcome = RewriteOutcome::none;
    std::uint32_t candidates = 0;
    const FusionResult* fusion = nullptr;
    FusionOutcome fusion_outcome = FusionOutcome::none;
    if (k.mode == OptimizationMode::solver) {
      const auto& model = co_await cx.fetch<DivisionFusionModel>(k.unit);
      if (!model.error.empty()) fusion_outcome = FusionOutcome::invalid_model;
      else if (model.groups.empty()) fusion_outcome = FusionOutcome::no_candidates;
      else {
        fusion = &co_await cx.fetch<DivisionFusionSolve>(k.unit);
        if (fusion->failure)
          fusion_outcome = *fusion->failure == cm::PrefixFailure::budget_exhausted
            ? FusionOutcome::budget_exhausted : FusionOutcome::invalid_model;
      }
    }
    if (k.mode != OptimizationMode::none) {
      const auto& rewrites = co_await cx.fetch<DivisionModel>(k.unit);
      candidates = std::uint32_t(rewrites.size());
      outcome = RewriteOutcome::no_candidates;
      if (fusion && !fusion->pairs.empty()) co_return co_await cx.fetch<DivisionFusionValidate>({k.unit, k.x86});
      if (auto rewritten = rewrite_divisions(u.body.f, rewrites)) {
        auto optimized = x86_64::compile_function(*rewritten, u.local, u.got_symbols, {}, k.x86);
        co_await cx.stop_point();
        if (optimized)
          co_return Machine{std::nullopt, {}, std::move(*optimized), RewriteOutcome::applied,
                            candidates, 0, 0, fusion_outcome};
        outcome = RewriteOutcome::rejected;
      }
    }
    auto m = x86_64::compile_function(u.body.f, u.local, u.got_symbols, {}, k.x86);
    if (!m) co_return Machine{std::nullopt, m.error(), {}, outcome, candidates, 0, 0, fusion_outcome};
    co_return Machine{std::nullopt, {}, std::move(*m), outcome, candidates, 0, 0, fusion_outcome};
  }
  if (obj::is_wasm(k.target)) {
    const auto outcome = k.mode == OptimizationMode::none ? RewriteOutcome::none : RewriteOutcome::unsupported_target;
    auto m = wasm::compile_function(u.body.f);
    if (!m) co_return Machine{std::nullopt, m.error(), {}, outcome};
    Machine out{std::nullopt, {}, {}, outcome};
    out.wasm_code = std::move(*m);
    co_return out;
  }
  const auto outcome = k.mode == OptimizationMode::none ? RewriteOutcome::none : RewriteOutcome::unsupported_target;
  const auto& convention = k.target == obj::target::aarch64_linux ? aarch64::aapcs64_linux : aarch64::apple_arm64;
  auto m = aarch64::compile_function(u.body.f, u.local, convention);
  if (!m) co_return Machine{std::nullopt, m.error(), {}, outcome};
  co_return Machine{std::move(*m), {}, {}, outcome};
}

engine::query_task<TuningDecision::Value> TuningDecision::run(engine::Ctx& cx, Key key) {
  co_await cx.stop_point();
  const auto& function = universe().units->at(key.unit).body.f;
  const auto& rules = universe().tuning->at(key.profile);
  Value out;
  out.target = key.target;
  out.contract = std::ranges::find(tuning_contracts, key.point, &TuningContract::point) - tuning_contracts.begin();
  std::vector<std::string> exact, patterns;
  auto exact_contract = out.contract, pattern_contract = out.contract;
  std::optional<std::string> graph;
  Fp128 graph_fingerprint{};
  std::uint32_t budget = 65'536;
  for (const auto& rule : rules) {
    if (tuning_contracts[rule.contract].point != key.point) continue;
    if (rule.exact()) {
      if (!key.stable_graph) continue;
      if (!graph) {
        graph = capture_tuning_graph(function, *universe().in);
        graph_fingerprint = fingerprint128(std::string_view(*graph));
      }
      if (rule.fingerprint == graph_fingerprint && rule.graph == *graph) {
        exact.push_back(rule.id);
        exact_contract = rule.contract;
      }
    } else {
      switch (match_tuning_pattern(function, rule.pattern, budget)) {
        case PatternMatch::miss: break;
        case PatternMatch::matched:
          patterns.push_back(rule.id);
          pattern_contract = rule.contract;
          break;
        case PatternMatch::budget_exhausted: out.budget_exhausted.push_back(rule.id); break;
      }
    }
  }
  co_await cx.stop_point();
  if (!exact.empty()) {
    out.matches = std::move(exact);
    out.shadowed = std::move(patterns);
    out.contract = exact_contract;
  } else {
    out.matches = std::move(patterns);
    out.contract = pattern_contract;
    // An unfinished peer may also match. Keep the baseline when the decision is incomplete.
    if (!out.budget_exhausted.empty()) {
      out.reason = "pattern_budget_exhausted";
      co_return out;
    }
  }
  if (out.matches.empty()) {
    out.reason = "no_rule_matched";
    co_return out;
  }
  if (out.matches.size() > 1) {
    out.outcome = TuningOutcome::ambiguous;
    out.reason = "multiple_rules_matched";
    co_return out;
  }

  const auto& contract = tuning_contracts[out.contract];
  switch (contract.strategy) {
    case TuningStrategy::unsigned_power_of_two: {
      const auto& rewrites = co_await cx.fetch<DivisionModel>(key.unit);
      auto rewritten = rewrite_divisions(function, rewrites);
      out.outcome = TuningOutcome::rejected;
      if (!rewritten) {
        out.reason = "no_eligible_operations";
        co_return out;
      }
      if (!l2::verify(*rewritten)) {
        out.reason = "ir_validation_failed";
        co_return out;
      }
      auto candidate = universe().units->at(key.unit);
      candidate.body.f = std::move(*rewritten);
      const auto candidate_id = universe().units->add(std::move(candidate));
      const auto& baseline = co_await cx.fetch<Optimized>({key.unit, key.target, key.level, contract.baseline});
      const auto& machine = co_await cx.fetch<Optimized>({candidate_id, key.target, key.level, contract.baseline});
      if (!machine.ok() || !baseline.ok()) {
        out.reason = "emission_validation_failed";
        co_return out;
      }
      const auto bytes = [](const Machine& value) {
        return value.linux_code ? value.linux_code->bytes.size() : value.code->bytes.size();
      };
      if (bytes(machine) > bytes(baseline)) {
        out.reason = "code_size_regression";
        co_return out;
      }
      out.outcome = TuningOutcome::applied;
      out.reason = "validated";
      out.rewritten_unit = candidate_id;
      out.rewritten_nodes = std::uint32_t(rewrites.size());
      out.saved_bytes = std::uint32_t(bytes(baseline) - bytes(machine));
      co_return out;
    }
    case TuningStrategy::zero_extended_immediate: {
      const auto& machine = co_await cx.fetch<Optimized>(
        {key.unit, key.target, key.level, contract.baseline, {true}});
      if (machine.linux_code && machine.linux_code->shortened_constants) {
        out.outcome = TuningOutcome::applied;
        out.reason = "validated";
        out.shortened_constants = machine.linux_code->shortened_constants;
        out.saved_bytes = 5 * out.shortened_constants;
      } else {
        out.outcome = TuningOutcome::rejected;
        out.reason = machine.ok() ? "no_eligible_constants" : "emission_validation_failed";
      }
      co_return out;
    }
    case TuningStrategy::unsigned_divrem_fusion: {
      const auto& machine = co_await cx.fetch<Optimized>(
        {key.unit, key.target, key.level, OptimizationMode::solver, key.x86});
      if (machine.fused_pairs) {
        out.outcome = TuningOutcome::applied;
        out.reason = "validated";
        out.fused_pairs = machine.fused_pairs;
        out.saved_bytes = machine.saved_bytes;
      } else {
        out.outcome = TuningOutcome::rejected;
        switch (machine.fusion) {
          case FusionOutcome::none: out.reason = "no_fusion"; break;
          case FusionOutcome::no_candidates: out.reason = "no_compatible_pairs"; break;
          case FusionOutcome::invalid_model: out.reason = "invalid_fusion_model"; break;
          case FusionOutcome::budget_exhausted: out.reason = "solver_budget_exhausted"; break;
          case FusionOutcome::rejected: out.reason = "emission_validation_failed"; break;
        }
      }
      co_return out;
    }
  }
  std::unreachable();
}

engine::query_task<Codegen::Value> Codegen::run(engine::Ctx& cx, Key key) {
  const FnKey k = key.function;
  const obj::target target = object_target(unit_target(cx, k.tu));
  const UnitRef& unit = co_await cx.fetch<UnitQ>(k);
  if (!unit.unit) co_return Value{Machine{std::nullopt, unit.error ? unit.error->message : "no unit"}};
  // best_available(unit, B, S): the highest level S holds, never one below B.
  std::uint8_t level = cx.fetch<OptLevel>(target);
  if (level >= 1) {
    for (const SnapshotEntry& e : cx.fetch<OptCacheSnapshot>(target))
      if (e.unit == *unit.unit) level = std::max(level, e.level);
  }
  const auto shape = unit.stable_shape ? unit.unit : std::nullopt;
  if (key.tuning.n) {
    const auto& rules = universe().tuning->at(key.tuning);
    const auto has_point = [&](TuningPoint point) {
      return std::ranges::any_of(rules, [&](const auto& rule) { return tuning_contracts[rule.contract].point == point; });
    };
    const TuningDecision::Value* decision = nullptr;
    x86_64::CodegenOptions x86;
    auto mode = key.mode;
    auto input = *unit.unit;
    if (has_point(TuningPoint::l2_division)) {
      decision = &co_await cx.fetch<TuningDecision>(
          {input, key.tuning, level, unit.stable_shape, TuningPoint::l2_division, target});
      input = decision->rewritten_unit.value_or(input);
    }
    if (has_point(TuningPoint::constant_materialization)) {
      decision = &co_await cx.fetch<TuningDecision>(
          {input, key.tuning, level, unit.stable_shape, TuningPoint::constant_materialization, target});
      x86.compact_integer_constants = decision->outcome == TuningOutcome::applied;
    }
    if (has_point(TuningPoint::divrem)) {
      decision = &co_await cx.fetch<TuningDecision>(
          {input, key.tuning, level, unit.stable_shape, TuningPoint::divrem, target, x86});
      if (decision->outcome == TuningOutcome::applied) mode = OptimizationMode::solver;
    }
    const auto& machine = co_await cx.fetch<Optimized>({input, target, level, mode, x86});
    if (decision) co_return Value{machine, shape, decision->outcome, decision->matches};
    co_return Value{machine, shape};
  }
  const auto& machine = co_await cx.fetch<Optimized>({*unit.unit, target, level, key.mode});
  co_return Value{machine, shape};
}

// ------------------------------------------------------------------------------------- tu(TU)

// A variable's initial bytes, little-endian, with the pointers in them.
struct Bytes {
  std::vector<std::uint8_t> bytes;
  std::vector<aarch64::DataReloc> relocs;
};

// Writes the value `init` of an object of `type` at `offset` in `out`.
std::expected<void, std::string> place_value(const ast::Interners& in, const QueryLayout& layout, QualType type,
                                             ConstId init, std::uint64_t offset, Bytes& out) {
  ir::TypeLayout l = layout.type(type);
  if (l.kind == ir::TypeKind::pointer) {
    ir::ConstValue v = layout.constant(init);
    const bool fn_ptr = ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type));
    if (v.base) out.relocs.push_back({std::uint32_t(offset), *v.base, v.bits, fn_ptr || v.is_function});
    else if (v.bits != 0) return std::unexpected("a pointer initialized with an integer other than zero");
    return {};
  }
  if (l.kind == ir::TypeKind::member_pointer && layout.target().is_wasm() &&
      l.size == std::uint64_t(2) * layout.target().pointer_size) {
    if (in.values.is<ast::VNullptr>(init)) return {};
    if (!in.values.is<ast::VMemberPtr>(init)) return std::unexpected("a member pointer initializer is not a member pointer");
    const auto& mp = in.values.get<ast::VMemberPtr>(init);
    const std::uint8_t ps = layout.target().pointer_size;
    if (mp.function != EntityId::none) {
      std::uint64_t adj_word = 0;
      if (mp.virtual_slot != ast::VMemberPtr::null_field) {
        const std::uint64_t byte_off = std::uint64_t(mp.virtual_slot) * ps;
        for (std::uint8_t i = 0; i < ps; ++i) out.bytes[offset + i] = std::uint8_t(byte_off >> (8 * i));
        adj_word = std::uint64_t((mp.adjustment << 1) | 1);
      } else {
        out.relocs.push_back({offset, mp.function, 0, true});
        adj_word = std::uint64_t(mp.adjustment << 1);
      }
      for (std::uint8_t i = 0; i < ps; ++i) out.bytes[offset + ps + i] = std::uint8_t(adj_word >> (8 * i));
    }
    return {};
  }
  if (l.kind == ir::TypeKind::member_pointer && layout.target().is_wasm() &&
      l.size == layout.target().pointer_size) {
    const std::uint8_t ps = layout.target().pointer_size;
    std::uint64_t word = ~std::uint64_t{0};  // Itanium ABI null PMD: -1
    if (!in.values.is<ast::VNullptr>(init)) {
      if (!in.values.is<ast::VMemberPtr>(init)) return std::unexpected("a member pointer initializer is not a member pointer");
      const auto& mp = in.values.get<ast::VMemberPtr>(init);
      if (mp.field != ast::VMemberPtr::null_field) {
        const auto t_mp = in.types.get<ast::TMemberPtr>(in.types.canon(type));
        const std::int64_t off = std::int64_t(layout.step(t_mp.cls, {ir::Step::field, mp.field}).offset) + mp.adjustment;
        word = std::uint64_t(off);
      }
    }
    for (std::uint8_t i = 0; i < ps; ++i) out.bytes[offset + i] = std::uint8_t(word >> (8 * i));
    return {};
  }
  if (l.kind == ir::TypeKind::floating) {  // its encoding; an x87 value's sign and exponent follow its significand
    if (!in.values.is<ast::VFloat>(init)) return std::unexpected("a floating variable's initializer is not floating");
    const ast::Bits128 v = in.values.get<ast::VFloat>(init).bits;
    for (std::uint64_t i = 0; i < l.size; ++i) out.bytes[offset + i] = std::uint8_t((i < 8 ? v.lo : v.hi) >> (8 * (i % 8)));
    return {};
  }
  if (l.kind == ir::TypeKind::integer || l.kind == ir::TypeKind::boolean) {
    if (!in.values.is<ast::VInt>(init)) return std::unexpected("an integer variable's initializer is not an integer");
    // Little-endian, the high half of a 128-bit integer after the low one.
    ast::Bits128 v = in.values.get<ast::VInt>(init).bits;
    for (std::uint64_t i = 0; i < l.size; ++i) out.bytes[offset + i] = std::uint8_t((i < 8 ? v.lo : v.hi) >> (8 * (i % 8)));
    return {};
  }
  if ((l.kind == ir::TypeKind::array || l.kind == ir::TypeKind::record) && in.values.is<ast::VAggregate>(init)) {
    // [dcl.init.aggr]: each element at its offset. A class's elements are its direct bases in
    // declaration order, then its members (/2).
    const auto aggregate = in.values.get<ast::VAggregate>(init);
    const auto all = in.seqs.elements(aggregate.elems);
    std::span<const ConstId> elems = all;
    // N3096 §6.7.10. Write only the selected member into the
    // complete image, using its own width even when offset is zero.
    if (aggregate.union_member) {
      if (l.kind != ir::TypeKind::record || !layout.is_union(type) || elems.size() != 1 ||
          ast::without_cv(in.canonical(type)) != aggregate.type)
        return std::unexpected("an invalid union constant");
      const auto fields = layout.fields(type);
      if (aggregate.union_member >= fields.size()) return std::unexpected("a missing union member");
      const auto& field = fields[aggregate.union_member];
      if (!in.values.is<ast::VInt>(elems.front()) ||
          ast::without_cv(in.canonical(field.type)) != in.values.get<ast::VInt>(elems.front()).type)
        return std::unexpected("a union constant with a different member type");
    }
    std::vector<ir::SubObject> bases;
    if (l.kind == ir::TypeKind::record) bases = layout.direct_bases(type);
    if (elems.size() < bases.size()) return std::unexpected("a class value without its base subobjects");
    for (std::uint32_t i = 0; i < bases.size(); ++i)
      if (auto r = place_value(in, layout, bases[i].type, elems[i], offset + bases[i].offset, out); !r) return r;
    elems = elems.subspan(bases.size());
    ir::Step step = l.kind == ir::TypeKind::array ? ir::Step::elem : ir::Step::field;
    for (std::uint32_t i = 0; i < elems.size(); ++i) {
      ir::SubObject s = layout.step(type, {step, aggregate.union_member + i});
      if (s.bit_field) {
        if (!in.values.is<ast::VInt>(elems[i])) return std::unexpected("a bit-field initializer is not an integer");
        const auto bits = s.bit_field;
        auto value = in.values.get<ast::VInt>(elems[i]).bits.lo << bits.shift;
        for (std::uint32_t byte = 0; byte < bits.bytes(); ++byte) {
          auto mask = std::uint8_t(bits.mask() >> (8 * byte));
          auto& dst = out.bytes[offset + s.offset + byte];
          dst = std::uint8_t((dst & ~mask) | ((value >> (8 * byte)) & mask));
        }
        continue;
      }
      if (auto r = place_value(in, layout, s.type, elems[i], offset + s.offset, out); !r) return r;
    }
    return {};
  }
  return std::unexpected("a variable of this type");
}

// Fills -1 (0xFF bytes) into every pointer-to-data-member leaf of a zero-initialized Wasm object.
// Virtual bases belong to the enclosing complete object ([intro.object]/3, [class.base.init]/7)
// and are visited once from it rather than from non-complete base subobjects.
void zero_init_wasm_pmd_bytes(const ast::Interners& in, const QueryLayout& layout, QualType type,
                              std::uint64_t offset, std::vector<std::uint8_t>& bytes, bool complete = true) {
  const QualType c = in.types.canon(type);
  if (in.types.is<ast::TMemberPtr>(c)) {
    if (!ast::is_function(in, in.types.get<ast::TMemberPtr>(c).member)) {
      const std::uint8_t ps = layout.target().pointer_size;
      for (std::uint8_t i = 0; i < ps; ++i) bytes[offset + i] = 0xffu;
    }
    return;
  }
  if (in.types.is<ast::TArray>(c)) {
    const auto a = in.types.get<ast::TArray>(c);
    const std::uint64_t n = a.bound == ConstId::none ? 0 : in.values.get<ast::VInt>(a.bound).bits.lo;
    const QualType elem = in.canonical(a.elem);
    const ir::TypeLayout el = layout.type(elem);
    if (n == 0 || !el.contains_member_pointer) return;
    for (std::uint64_t i = 0; i < n; ++i)
      zero_init_wasm_pmd_bytes(in, layout, elem, offset + i * el.size, bytes, true);
    return;
  }
  if (in.types.is<ast::TClass>(c)) {
    if (!layout.type(c).contains_member_pointer) return;
    if (layout.is_union(c)) {
      const auto fs = layout.fields(c);
      if (!fs.empty() && !ast::is_reference(in, fs[0].type))
        zero_init_wasm_pmd_bytes(in, layout, fs[0].type, offset + fs[0].offset, bytes, true);
      return;
    }
    for (const ir::SubObject& b : layout.nonvirtual_direct_bases(c))
      zero_init_wasm_pmd_bytes(in, layout, b.type, offset + b.offset, bytes, false);
    if (complete)
      for (const ir::SubObject& b : layout.virtual_bases(c))
        zero_init_wasm_pmd_bytes(in, layout, b.type, offset + b.offset, bytes, false);
    for (const ir::SubObject& f : layout.fields(c))
      if (!ast::is_reference(in, f.type))
        zero_init_wasm_pmd_bytes(in, layout, f.type, offset + f.offset, bytes, true);
  }
}

std::expected<Bytes, std::string> initial_bytes(const ast::Interners& in, const QueryLayout& layout, QualType type,
                                                ConstId init, bool allow_zero_fill = false) {
  layout.clear_overflow();
  ir::TypeLayout l = layout.type(type);
  if (layout.overflowed()) return std::unexpected("an object whose size exceeds the target limit");
  if (l.unusable_class_alignment) return std::unexpected("an object whose class alignment has no usable layout");
  if (l.contains_member_pointer && !layout.target().is_wasm())
    return std::unexpected("static storage containing pointers to members");
  constexpr std::uint64_t max_static_object_bytes = std::uint64_t{1} << 28;
  if (l.size > max_static_object_bytes) return std::unexpected("a static object larger than 256 MiB");
  Bytes out;
  // A writable object with no initializer can use the checked layout
  // directly. A null pointer to member may require nonzero bytes.
  if (allow_zero_fill && init == ConstId::none && !l.contains_member_pointer) return out;
  out.bytes.assign(l.size, 0);
  if (init == ConstId::none) {
    if (layout.target().is_wasm() && l.contains_member_pointer)
      zero_init_wasm_pmd_bytes(in, layout, type, 0, out.bytes);
    return out;
  }
  if (auto r = place_value(in, layout, type, init, 0, out); !r) return std::unexpected(r.error());
  return out;
}

namespace {

struct LinuxFunction {
  EntityId entity;
  const x86_64::MachineCode* code;
  bool weak;
  // How its frame meets an exception no landing pad takes, as on AArch64 Linux: `through` and
  // `terminates` frames get an FDE, `terminates` with an LSDA without call sites (#1931).
  aarch64::FrameUnwind unwind;
  std::string_view base_object_name;
  bool catch_int;
};

struct VirtualTable {
  EntityId entity;
  std::string type_encoding;
  std::span<const EntityId> slots;
  std::optional<std::string> base_encoding;
  bool peer_base_rtti = false;
  bool emit_type_info;
};

struct KeylessTypeInfo {
  EntityId entity;
  std::string type_encoding;
};

// The descriptor of an enumeration, array, function, pointer or pointer to data member type
// (Itanium C++ ABI §2.9.5), which each unit naming it defines with vague linkage, or locally when
// the type names a class or enumeration local to the unit. `__pbase_type_info`'s `__flags` and
// `__pointee` follow the name of a pointer's and a member pointer's, and `__context` a member
// pointer's. The descriptors it names are by type encoding.
struct CompoundTypeInfo {
  EntityId entity;
  std::string encoding;
  std::string_view runtime_class{};  // the table of its `__cxxabiv1` class
  bool pbase = false;
  std::uint32_t flags = 0;
  std::string pointee{};
  std::string context{};
  bool local = false;
};

obj::reloc_kind linux_relocation(x86_64::RelocKind kind) {
  switch (kind) {
    case x86_64::RelocKind::pc32: return obj::reloc_kind::x86_64_pc32;
    case x86_64::RelocKind::plt32: return obj::reloc_kind::x86_64_plt32;
    case x86_64::RelocKind::rex_gotpcrelx: return obj::reloc_kind::x86_64_rex_gotpcrelx;
  }
  std::unreachable();
}

constexpr std::uint64_t rtti_pointer_size(obj::target arch) { return arch == obj::target::wasm32 ? 4 : 8; }
constexpr std::uint8_t rtti_align_log2(obj::target arch) { return arch == obj::target::wasm32 ? 2 : 3; }
constexpr std::string_view class_type_info = "_ZTVN10__cxxabiv117__class_type_infoE";
constexpr std::string_view si_class_type_info = "_ZTVN10__cxxabiv120__si_class_type_infoE";
constexpr std::string_view vmi_class_type_info = "_ZTVN10__cxxabiv121__vmi_class_type_infoE";

// A table slot containing a null word, such as a suppressed destructor or an inherited slot
// whose virtual primary has a separate address point.
constexpr std::uint32_t null_slot = ~std::uint32_t{0};

void emit_rtti_word(obj::section& section, obj::target arch, std::uint64_t value) {
  if (arch == obj::target::wasm32) section.emit32(std::uint32_t(value));
  else section.emit64(value);
}

void emit_rtti_pointer(obj::object& o, std::uint32_t index, std::uint32_t symbol, std::int64_t addend = 0,
                       bool function_slot = false) {
  auto& section = o.sections[index];
  if (o.arch == obj::target::wasm32) {
    section.emit32(0);
    section.relocate(function_slot ? obj::reloc_kind::wasm_table_index_i32 : obj::reloc_kind::wasm_memory_addr_i32,
                     symbol, addend);
  } else if (o.arch == obj::target::wasm64) {
    section.emit64(0);
    section.relocate(function_slot ? obj::reloc_kind::wasm_table_index_i64 : obj::reloc_kind::wasm_memory_addr_i64,
                     symbol, addend);
  } else {
    section.emit64(0);
    section.relocate(obj::reloc_kind::abs64, symbol, addend);
  }
}

// The name keeps its own vague linkage even when the table and descriptor have a unique
// owner (Itanium C++ ABI §5.2.4).
std::uint32_t emit_type_info_name(obj::object& o, std::uint32_t names, const std::string& encoding, obj::binding bind) {
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::string name = (macho ? "__ZTS" : "_ZTS") + encoding;
  const bool local = bind == obj::binding::local;
  const auto symbol = o.add_symbol({.name = name, .bind = bind, .section = names, .offset = o.sections[names].size(),
                                    .weak = !local, .object_size = encoding.size() + 1});
  if (!macho && !local) o.comdat_groups.push_back({name, {names}});
  o.sections[names].emit(encoding);
  o.sections[names].bytes.push_back(0);
  return symbol;
}

void emit_keyless_type_info(obj::object& o, std::uint32_t pointers, std::uint32_t names,
                           std::uint32_t symbol, const std::string& encoding) {
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::uint64_t ptr_size = rtti_pointer_size(o.arch);
  const auto bind = macho ? obj::binding::hidden : obj::binding::global;
  auto& descriptor = o.symbols[symbol];
  descriptor.bind = bind;
  descriptor.section = pointers;
  descriptor.offset = o.sections[pointers].size();
  descriptor.weak = true;
  descriptor.object_size = 2 * ptr_size;
  if (!macho) o.comdat_groups.push_back({descriptor.name, {pointers}});
  const auto name = emit_type_info_name(o, names, encoding, bind);
  const auto runtime_table = macho ? o.reference("_" + std::string(class_type_info)) : o.reference(class_type_info);
  emit_rtti_pointer(o, pointers, runtime_table, std::int64_t(2 * ptr_size));
  emit_rtti_pointer(o, pointers, name, macho ? std::numeric_limits<std::int64_t>::min() : 0);
}

// Itanium C++ ABI §2.5.2 and §2.9.5: a primary table has zero offset-to-top, its RTTI pointer
// and the function slots. A single-inheritance descriptor adds the base RTTI pointer to the
// runtime address point and type name fields. `table_symbol` (already named by the code that
// uses it) and `slots` index `o.symbols`. On ELF and Wasm the vague-linkage objects are COMDAT
// groups. On Mach-O the names carry the C prefix `_`, the data joins the object's `__DATA,__const`
// and `__TEXT,__const`, and the vague-linkage objects are weak definitions. There the base class's
// descriptor and name, which every user emits, follow Apple's arm64 convention for non-unique
// RTTI: private external, with bit 63 set in the descriptor's name pointer so that `type_info`
// compares those names by content across images.
void emit_virtual_table(obj::object& o, const VirtualTable& table, std::uint32_t table_symbol,
                        std::span<const std::uint32_t> slots, std::optional<std::uint32_t> emitted_base = std::nullopt) {
  using S = obj::standard_section;
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::uint64_t ptr_size = rtti_pointer_size(o.arch);
  const std::uint64_t addr_point = 2 * ptr_size;
  const std::string prefix = macho ? "_" : "";
  // ELF and Wasm give each object its own section; Mach-O keeps one section of each kind, which the
  // linker splits at symbols (MH_SUBSECTIONS_VIA_SYMBOLS, set for the weak definitions).
  auto section = [&](S kind) {
    const obj::section standard = obj::section::standard(kind);
    if (macho)
      for (std::uint32_t i = 0; i < o.sections.size(); ++i)
        if (o.sections[i].segment == standard.segment && o.sections[i].name == standard.name) return i;
    return o.add_section(standard);
  };
  const std::uint64_t table_size = addr_point + ptr_size * slots.size();
  const auto pointers = section(S::data_const);
  o.sections[pointers].align(rtti_align_log2(o.arch));
  const std::uint64_t table_offset = o.sections[pointers].size();
  // Code relocations already name this symbol by index. Define the existing entry.
  o.symbols[table_symbol].section = pointers;
  o.symbols[table_symbol].offset = table_offset;
  o.symbols[table_symbol].object_size = table_size;
  std::optional<std::uint32_t> typeinfo;
  if (table.emit_type_info) {
    typeinfo = o.add_symbol({.name = prefix + "_ZTI" + table.type_encoding, .section = pointers,
                             .offset = table_offset + table_size,
                             .object_size = table.base_encoding ? 3 * ptr_size : 2 * ptr_size});
  }
  emit_rtti_word(o.sections[pointers], o.arch, 0);  // offset-to-top
  if (typeinfo) emit_rtti_pointer(o, pointers, *typeinfo);
  else emit_rtti_word(o.sections[pointers], o.arch, 0);
  for (std::uint32_t slot : slots) emit_rtti_pointer(o, pointers, slot, 0, true);
  if (!typeinfo) return;
  const auto name_object = emit_type_info_name(o, section(S::rodata), table.type_encoding, obj::binding::global);
  const auto runtime_type = table.base_encoding ? si_class_type_info : class_type_info;
  emit_rtti_pointer(o, pointers, o.reference(prefix + std::string(runtime_type)), std::int64_t(addr_point));
  emit_rtti_pointer(o, pointers, name_object);
  if (const auto& base = table.base_encoding) {
    if (table.peer_base_rtti) {
      emit_rtti_pointer(o, pointers, o.reference(prefix + "_ZTI" + *base));
      return;
    }
    if (emitted_base) {
      emit_rtti_pointer(o, pointers, *emitted_base);
      return;
    }
    const auto base_pointers = !macho ? o.add_section(S::data_const) : pointers;
    const auto base_typeinfo = o.add_symbol({.name = prefix + "_ZTI" + *base, .section = std::nullopt});
    emit_rtti_pointer(o, pointers, base_typeinfo);
    emit_keyless_type_info(o, base_pointers, section(S::rodata), base_typeinfo, *base);
  }
}

// A dynamic class's table and RTTI as the object emits them (`DynamicTable`).
struct DynamicTableOut {
  EntityId entity;
  std::string type_encoding;
  std::vector<EntityId> slots;
  std::optional<std::string> base_encoding;
  bool weak = false;
  bool emit_type_info = true;
  bool rtti_only = false;
  std::vector<std::pair<std::int64_t, std::uint32_t>> secondaries{};  // `DynamicTable::secondaries`
  bool vmi = false;
  std::uint32_t vmi_flags = 0;
  std::vector<std::pair<std::string, std::int64_t>> vmi_bases{};  // by type encoding
  std::vector<std::int64_t> offsets{};  // `DynamicTable::offsets`
  std::vector<std::vector<std::int64_t>> secondary_offsets{};
  std::vector<ConstructionGroup> construction_groups{};  // `DynamicTable::construction_groups`
  std::vector<std::string> construction_bases{};  // their bases' type encodings
  std::vector<VttEntry> vtt{};  // `DynamicTable::vtt`
  // The class is local to the unit ([basic.link]/4), as a specialization for a closure type
  // is: its table, descriptor and name bind locally, one per unit and in no COMDAT group (#1155).
  bool local = false;
};

// Itanium C++ ABI §2.5.2, §2.9.5 and §5.2.3–4 for the general dynamic classes (#309): the table
// (offset-to-top zero, RTTI, slots), then a `__class_type_info` descriptor for a root or a
// `__si_class_type_info` one naming the primary base's. A weak table and its descriptor have
// COMDAT groups of their own on ELF and Wasm, keyed by their names; on Mach-O they are weak
// definitions, and a weak descriptor and its name follow Apple's arm64 non-unique RTTI convention
// (hidden, bit 63 set in the name pointer) as `emit_keyless_type_info` does. `descriptors` maps
// each type encoding to its descriptor's symbol, for derived classes emitted later in the same object.
void emit_dynamic_descriptor(obj::object& o, const DynamicTableOut& table, std::uint32_t typeinfo_symbol,
                             std::uint32_t shared_pointers, std::map<std::string, std::uint32_t>& descriptors);
void emit_dynamic_table(obj::object& o, const DynamicTableOut& table, std::uint32_t table_symbol,
                        std::span<const std::uint32_t> slots, std::map<std::string, std::uint32_t>& descriptors) {
  using S = obj::standard_section;
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::uint64_t ptr_size = rtti_pointer_size(o.arch);
  const std::uint64_t addr_point = 2 * ptr_size;
  const std::uint8_t ptr_align = rtti_align_log2(o.arch);
  const std::string prefix = macho ? "_" : "";
  auto section = [&](S kind) {
    const obj::section standard = obj::section::standard(kind);
    if (macho)
      for (std::uint32_t i = 0; i < o.sections.size(); ++i)
        if (o.sections[i].segment == standard.segment && o.sections[i].name == standard.name) return i;
    return o.add_section(standard);
  };
  // A symbol by name: the one code already refers to, or a new undefined one.
  auto named = [&](const std::string& name) {
    for (std::uint32_t i = 0; i < o.symbols.size(); ++i)
      if (o.symbols[i].name_view() == name) return i;
    return o.add_symbol({name, obj::binding::global, std::nullopt, 0, false});
  };
  // An RTTI-only entry's symbol is the descriptor itself.
  if (table.rtti_only) {
    if (!table.emit_type_info) return;
    if (!o.symbols[table_symbol].defined())
      emit_dynamic_descriptor(o, table, table_symbol, !macho ? 0 : section(S::data_const), descriptors);
    descriptors.emplace(table.type_encoding, table_symbol);
    return;
  }
  std::size_t offset_count = table.offsets.size();
  for (const auto& offsets : table.secondary_offsets) offset_count += offsets.size();
  std::size_t construction_slots = 0;
  for (const ConstructionGroup& group : table.construction_groups)
    for (const ConstructionTable& t : group.tables) construction_slots += t.slots;
  const std::uint64_t table_size = addr_point * (1 + table.secondaries.size()) +
                                  ptr_size * (slots.size() - construction_slots + offset_count);
  const auto pointers = section(S::data_const);
  o.sections[pointers].align(ptr_align);
  auto& symbol = o.symbols[table_symbol];
  symbol.section = pointers;
  symbol.offset = o.sections[pointers].size();
  symbol.object_size = table_size;
  symbol.weak = table.weak;
  if (table.local) symbol.bind = obj::binding::local;
  if (!macho && table.weak) o.comdat_groups.push_back({std::string(symbol.name_view()), {pointers}});
  std::optional<std::uint32_t> typeinfo;
  if (table.emit_type_info) typeinfo = named(prefix + "_ZTI" + table.type_encoding);
  // The primary table, then the secondary ones (§2.5.2), each with its offset-to-top and RTTI.
  std::size_t secondary_slots = 0;
  for (const auto& [offset, count] : table.secondaries) secondary_slots += count;
  std::size_t next = 0;
  const auto emit_slot = [&](std::uint32_t section_index) {
    const auto slot = slots[next++];
    if (slot == null_slot) emit_rtti_word(o.sections[section_index], o.arch, 0);
    else emit_rtti_pointer(o, section_index, slot, 0, true);
  };
  const auto emit_table = [&](std::int64_t offset_to_top, std::size_t count) {
    emit_rtti_word(o.sections[pointers], o.arch, std::uint64_t(offset_to_top));
    if (typeinfo) emit_rtti_pointer(o, pointers, *typeinfo);
    else emit_rtti_word(o.sections[pointers], o.arch, 0);
    for (std::size_t i = 0; i < count; ++i) emit_slot(pointers);
  };
  // Write the negative-offset components from farthest to nearest the address point (§2.5.2).
  const auto emit_offsets = [&](std::uint32_t section, std::span<const std::int64_t> offsets) {
    for (auto offset = offsets.rbegin(); offset != offsets.rend(); ++offset)
      emit_rtti_word(o.sections[section], o.arch, std::uint64_t(*offset));
  };
  emit_offsets(pointers, table.offsets);
  emit_table(0, slots.size() - secondary_slots - construction_slots);
  for (std::size_t i = 0; i < table.secondaries.size(); ++i) {
    if (i < table.secondary_offsets.size()) emit_offsets(pointers, table.secondary_offsets[i]);
    emit_table(table.secondaries[i].first, table.secondaries[i].second);
  }
  // A class with virtual bases: its construction groups and VTT (§2.6), weak as the table is,
  // each ELF/Wasm one in a COMDAT group of its own.
  std::vector<std::uint32_t> construction_symbols;
  for (std::size_t g = 0; g < table.construction_groups.size(); ++g) {
    const ConstructionGroup& group = table.construction_groups[g];
    const auto section_index = !macho && table.weak ? o.add_section(S::data_const) : pointers;
    o.sections[section_index].align(ptr_align);
    const std::string name = std::format("{}_ZTC{}{}_{}", prefix, table.type_encoding, group.offset, table.construction_bases[g]);
    const auto group_symbol = named(name);
    std::uint64_t size = 0;
    for (const ConstructionTable& t : group.tables)
      size += addr_point + ptr_size * (t.offsets.size() + t.slots);
    auto& defined = o.symbols[group_symbol];
    defined.section = section_index;
    defined.offset = o.sections[section_index].size();
    defined.object_size = size;
    defined.weak = table.weak;
    if (!macho && table.weak) o.comdat_groups.push_back({name, {section_index}});
    std::optional<std::uint32_t> base_typeinfo;
    if (table.emit_type_info) base_typeinfo = named(prefix + "_ZTI" + table.construction_bases[g]);
    for (const ConstructionTable& t : group.tables) {
      emit_offsets(section_index, t.offsets);
      emit_rtti_word(o.sections[section_index], o.arch, std::uint64_t(t.offset_to_top));
      if (base_typeinfo) emit_rtti_pointer(o, section_index, *base_typeinfo);
      else emit_rtti_word(o.sections[section_index], o.arch, 0);
      for (std::uint32_t i = 0; i < t.slots; ++i) emit_slot(section_index);
    }
    construction_symbols.push_back(group_symbol);
  }
  if (!table.vtt.empty()) {
    const auto section_index = !macho && table.weak ? o.add_section(S::data_const) : pointers;
    o.sections[section_index].align(ptr_align);
    const std::string name = prefix + "_ZTT" + table.type_encoding;
    const auto vtt_symbol = named(name);
    auto& defined = o.symbols[vtt_symbol];
    defined.section = section_index;
    defined.offset = o.sections[section_index].size();
    defined.object_size = ptr_size * table.vtt.size();
    defined.weak = table.weak;
    if (!macho && table.weak) o.comdat_groups.push_back({name, {section_index}});
    for (const VttEntry& entry : table.vtt)
      emit_rtti_pointer(o, section_index, entry.group ? construction_symbols[*entry.group] : table_symbol,
                        std::int64_t(entry.address_point));
  }
  if (!typeinfo) return;
  // A descriptor this object already defines (a peer profile's keyless base) is reused.
  if (!o.symbols[*typeinfo].defined()) emit_dynamic_descriptor(o, table, *typeinfo, pointers, descriptors);
  descriptors.emplace(table.type_encoding, *typeinfo);
}

void emit_dynamic_descriptor(obj::object& o, const DynamicTableOut& table, std::uint32_t typeinfo_symbol,
                             std::uint32_t shared_pointers, std::map<std::string, std::uint32_t>& descriptors) {
  using S = obj::standard_section;
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::uint64_t ptr_size = rtti_pointer_size(o.arch);
  const std::uint64_t addr_point = 2 * ptr_size;
  const std::string prefix = macho ? "_" : "";
  const std::optional<std::uint32_t> typeinfo = typeinfo_symbol;
  auto section = [&](S kind) {
    const obj::section standard = obj::section::standard(kind);
    if (macho)
      for (std::uint32_t i = 0; i < o.sections.size(); ++i)
        if (o.sections[i].segment == standard.segment && o.sections[i].name == standard.name) return i;
    return o.add_section(standard);
  };
  auto named = [&](const std::string& name) {
    for (std::uint32_t i = 0; i < o.symbols.size(); ++i)
      if (o.symbols[i].name_view() == name) return i;
    return o.add_symbol({name, obj::binding::global, std::nullopt, 0, false});
  };
  // A weak descriptor has its own ELF/Wasm COMDAT group; a strong one follows its table.
  const auto descriptor_section = !macho && table.weak ? o.add_section(S::data_const) : shared_pointers;
  o.sections[descriptor_section].align(rtti_align_log2(o.arch));
  const auto bind = table.local ? obj::binding::local : macho && table.weak ? obj::binding::hidden : obj::binding::global;
  auto& descriptor = o.symbols[*typeinfo];
  descriptor.bind = bind;
  descriptor.section = descriptor_section;
  descriptor.offset = o.sections[descriptor_section].size();
  descriptor.weak = table.weak;
  descriptor.object_size = table.vmi ? (2 * ptr_size + 8) + 2 * ptr_size * table.vmi_bases.size()
                         : table.base_encoding ? 3 * ptr_size : 2 * ptr_size;
  if (!macho && table.weak) o.comdat_groups.push_back({prefix + "_ZTI" + table.type_encoding, {descriptor_section}});
  const auto name_object = emit_type_info_name(o, section(S::rodata), table.type_encoding, bind);
  const auto runtime_type = table.vmi ? vmi_class_type_info : table.base_encoding ? si_class_type_info : class_type_info;
  emit_rtti_pointer(o, descriptor_section, o.reference(prefix + std::string(runtime_type)), std::int64_t(addr_point));
  emit_rtti_pointer(o, descriptor_section, name_object, macho && table.weak ? std::numeric_limits<std::int64_t>::min() : 0);
  const auto base_descriptor = [&](const std::string& base) {
    const auto found = descriptors.find(base);
    emit_rtti_pointer(o, descriptor_section, found != descriptors.end() ? found->second : named(prefix + "_ZTI" + base));
  };
  if (table.vmi) {
    // Itanium §2.9.5: `__flags` and `__base_count`, then each base's descriptor and offset_flags.
    o.sections[descriptor_section].emit32(table.vmi_flags);
    o.sections[descriptor_section].emit32(std::uint32_t(table.vmi_bases.size()));
    for (const auto& [base, offset_flags] : table.vmi_bases) {
      base_descriptor(base);
      emit_rtti_word(o.sections[descriptor_section], o.arch, std::uint64_t(offset_flags));
    }
  } else if (const auto& base = table.base_encoding) {
    base_descriptor(*base);
  }
}

// `CompoundTypeInfo` in an ELF or Mach-O object, at `symbol`, as `emit_dynamic_descriptor` emits a
// keyless class's: an ELF COMDAT group of its own keyed by its name, or on Mach-O a hidden weak
// definition whose name pointer has bit 63 set (Apple's arm64 non-unique RTTI). The descriptors it
// names are found by name, so this runs after the dynamic tables have defined theirs.
void emit_compound_type_info(obj::object& o, const CompoundTypeInfo& info, std::uint32_t symbol) {
  using S = obj::standard_section;
  const bool macho = o.arch == obj::target::aarch64_macos;
  const std::uint64_t ptr_size = rtti_pointer_size(o.arch);
  const std::string prefix = macho ? "_" : "";
  auto section = [&](S kind) {
    const obj::section standard = obj::section::standard(kind);
    if (macho)
      for (std::uint32_t i = 0; i < o.sections.size(); ++i)
        if (o.sections[i].segment == standard.segment && o.sections[i].name == standard.name) return i;
    return o.add_section(standard);
  };
  auto named = [&](const std::string& name) {
    for (std::uint32_t i = 0; i < o.symbols.size(); ++i)
      if (o.symbols[i].name_view() == name) return i;
    return o.add_symbol({name, obj::binding::global, std::nullopt, 0, false});
  };
  const bool weak = !info.local;
  const auto pointers = !macho && weak ? o.add_section(S::data_const) : section(S::data_const);
  o.sections[pointers].align(rtti_align_log2(o.arch));
  const auto bind = info.local ? obj::binding::local : macho ? obj::binding::hidden : obj::binding::global;
  auto& descriptor = o.symbols[symbol];
  descriptor.bind = bind;
  descriptor.section = pointers;
  descriptor.offset = o.sections[pointers].size();
  descriptor.weak = weak;
  descriptor.object_size = 2 * ptr_size + (info.pbase ? std::max<std::uint64_t>(4, ptr_size) + ptr_size : 0) +
                           (info.context.empty() ? 0 : ptr_size);
  if (!macho && weak) o.comdat_groups.push_back({std::string(descriptor.name_view()), {pointers}});
  const auto name = emit_type_info_name(o, section(S::rodata), info.encoding, bind);
  emit_rtti_pointer(o, pointers, o.reference(prefix + std::string(info.runtime_class)), std::int64_t(2 * ptr_size));
  emit_rtti_pointer(o, pointers, name, macho && weak ? std::numeric_limits<std::int64_t>::min() : 0);
  if (!info.pbase) return;
  o.sections[pointers].emit32(info.flags);
  if (ptr_size == 8) o.sections[pointers].emit32(0);
  emit_rtti_pointer(o, pointers, named(prefix + "_ZTI" + info.pointee));
  if (!info.context.empty()) emit_rtti_pointer(o, pointers, named(prefix + "_ZTI" + info.context));
}

std::expected<obj::object, aarch64::CodegenError> assemble_linux(
    const std::string& name, std::span<const LinuxFunction> functions,
    std::span<const aarch64::DataDef> data, std::span<const aarch64::Symbol> symbols,
    const std::optional<VirtualTable>& table, std::span<const KeylessTypeInfo> keyless_type_info,
    std::span<const EntityId> asm_hidden, std::span<const DynamicTableOut> dynamic_tables,
    std::span<const CompoundTypeInfo> compound_type_info, const std::set<EntityId>& template_parameter_objects) {
  obj::object o;
  o.name = name;
  o.arch = obj::target::x86_64_linux;
  std::map<EntityId, std::uint32_t> symbol_of;
  // Each definition has its own symbol, even beside another of the same spelling (a weak inline
  // body and a strong asm-labelled one, #694). An entity this object does not define shares a
  // symbol by name, as the linker resolves it: a builtin's implicit C declaration and a written one of
  // another type are two entities with one C symbol (#1095). It names this object's strong
  // definition of the name if there is one, else its weak one, else one undefined symbol.
  std::map<EntityId, bool> definitions;  // entity → weak
  std::vector<EntityId> defined;
  for (const auto& f : functions) defined.push_back(f.entity);
  for (const auto& d : data) defined.push_back(d.entity);
  if (auto error = aarch64::repeated_definition(std::move(defined))) return std::unexpected(std::move(*error));
  for (const auto& f : functions) definitions.emplace(f.entity, f.weak);
  for (const auto& d : data) definitions.emplace(d.entity, d.weak);
  for (const auto& t : keyless_type_info) definitions.emplace(t.entity, false);
  if (table) definitions.emplace(table->entity, false);
  for (const auto& t : dynamic_tables) definitions.emplace(t.entity, t.weak);
  for (const auto& t : compound_type_info) definitions.emplace(t.entity, !t.local);
  std::map<std::string_view, std::pair<EntityId, bool>> defined_name;  // name → definition, weak
  for (const auto& s : symbols) {
    const auto d = definitions.find(s.entity);
    if (s.bind == obj::binding::local || d == definitions.end()) continue;
    auto [at, added] = defined_name.try_emplace(s.name, s.entity, d->second);
    if (!added && at->second.second && !d->second) at->second = {s.entity, false};
  }
  std::map<std::string_view, std::uint32_t> undefined_name;
  std::vector<const aarch64::Symbol*> defined_by_another;  // whose name another entity defines here
  auto share = [&](const aarch64::Symbol& s, std::uint32_t index) {
    auto& bind = o.symbols[index].bind;
    if (s.bind == obj::binding::hidden) bind = obj::binding::hidden;  // the stricter visibility
    symbol_of.emplace(s.entity, index);
  };
  for (const auto& s : symbols) {
    const bool undefined_nonlocal = s.bind != obj::binding::local && !definitions.contains(s.entity);
    if (undefined_nonlocal) {
      if (defined_name.contains(s.name)) {
        defined_by_another.push_back(&s);
        continue;
      }
      if (auto shared = undefined_name.find(s.name); shared != undefined_name.end()) {
        // Both declarations refer to this one undefined ELF symbol.
        o.symbols[shared->second].weak |= s.weak_reference;
        share(s, shared->second);
        continue;
      }
      undefined_name.emplace(s.name, static_cast<std::uint32_t>(o.symbols.size()));
    }
    symbol_of.emplace(s.entity, o.add_symbol({s.name, s.bind, {}, 0, undefined_nonlocal && s.weak_reference}));
  }
  for (const aarch64::Symbol* s : defined_by_another) share(*s, symbol_of.at(defined_name.at(s->name).first));
  auto missing = [](EntityId e) {
    return std::unexpected(aarch64::CodegenError{e, std::format("@{} has no symbol name", ir::raw(e))});
  };
  std::optional<std::uint32_t> data_const;
  if (!functions.empty()) {
    const std::uint32_t text = o.add_section(obj::standard_section::text);
    std::optional<std::uint32_t> frames, exception_tables, personality_cell, int_type_cell;
    std::map<EntityId, std::uint32_t> type_cells;  // each handler class's `type_info` cell (#2454)
    const bool has_handlers = std::ranges::any_of(functions, [](const LinuxFunction& f) {
      return f.code->unwind_sites.has_value() || f.unwind == aarch64::FrameUnwind::terminates;
    });
    if (has_handlers || std::ranges::any_of(functions, [](const LinuxFunction& f) {
          return f.unwind != aarch64::FrameUnwind::undescribed;
        }))
      frames = o.add_section(obj::standard_section::eh_frame);
    if (has_handlers) {
      exception_tables = o.add_section(obj::standard_section::gcc_except_table);
      data_const = o.add_section(obj::standard_section::data_const);
      personality_cell = o.define({}, obj::binding::local, *data_const);
      auto& pointers = o.sections[*data_const];
      pointers.emit64(0);
      pointers.relocate(obj::reloc_kind::abs64, o.reference("__gxx_personality_v0"));
      if (std::ranges::any_of(functions, &LinuxFunction::catch_int)) {
        int_type_cell = o.define({}, obj::binding::local, *data_const);
        pointers.emit64(0);
        pointers.relocate(obj::reloc_kind::abs64, o.reference("_ZTIi"));
      }
    }

    x86_64::EhFrameCies cies;
    obj::section& sec = o.sections[text];
    for (const LinuxFunction& f : functions) {
      auto sym = symbol_of.find(f.entity);
      if (sym == symbol_of.end()) return missing(f.entity);
      sec.align(4);
      const std::size_t base = sec.bytes.size();
      auto& symbol = o.symbols[sym->second];
      symbol.section = text;
      symbol.offset = base;
      symbol.weak = f.weak && symbol.bind != obj::binding::local;
      symbol.function_size = f.code->bytes.size();
      if (!f.base_object_name.empty()) {
        obj::symbol base_object = symbol;
        base_object.name = std::string(f.base_object_name);
        o.add_symbol(std::move(base_object));
      }
      sec.emit(f.code->bytes);
      for (const auto& r : f.code->relocs) {
        auto target = symbol_of.find(r.target);
        if (target == symbol_of.end()) return missing(r.target);
        if (base + r.offset > std::numeric_limits<std::uint32_t>::max())
          return std::unexpected(aarch64::CodegenError{f.entity, "a text relocation exceeds the object offset limit"});
        sec.relocate(linux_relocation(r.kind), target->second, r.addend, static_cast<std::uint32_t>(base + r.offset));
      }
      if (f.unwind != aarch64::FrameUnwind::undescribed || f.code->unwind_sites) {
        std::optional<std::uint32_t> lsda_anchor;
        const bool terminating = f.unwind == aarch64::FrameUnwind::terminates;
        if (f.code->unwind_sites || terminating) {
          // A weak definition's copy keeps its own frame and table: both relocate against local
          // anchors in this object's single text section, whichever copy the linker binds.
          auto lsda = f.code->unwind_sites ? x86_64::exception_lsda(*f.code, f.catch_int, terminating)
                                           : std::expected<std::vector<std::uint8_t>, std::string>(x86_64::terminating_lsda());
          if (!lsda) return std::unexpected(aarch64::CodegenError{f.entity, lsda.error()});
          auto& tables = o.sections[*exception_tables];
          if (lsda->size() + tables.size() > std::numeric_limits<std::uint32_t>::max())
            return std::unexpected(aarch64::CodegenError{f.entity, "the exception tables exceed the object offset limit"});
          lsda_anchor = o.define({}, obj::binding::local, *exception_tables);
          tables.emit(*lsda);
          if (f.catch_int) tables.relocate(obj::reloc_kind::x86_64_pc32, *int_type_cell);
          // Filter k's type entry, 4k bytes before the table's end: S - P to the class's cell
          // (#2454). catch (...)'s entry stays zero.
          if (!f.code->handler_chains.empty())
            for (std::size_t k = 1; k <= f.code->type_table.size(); ++k) {
              const EntityId type_info = f.code->type_table[k - 1];
              if (type_info == EntityId::none) continue;
              auto target = symbol_of.find(type_info);
              if (target == symbol_of.end()) return missing(type_info);
              auto cell = type_cells.find(type_info);
              if (cell == type_cells.end()) {
                auto& pointers = o.sections[*data_const];
                pointers.align(3);
                cell = type_cells.emplace(type_info, o.define({}, obj::binding::local, *data_const)).first;
                pointers.emit64(0);
                pointers.relocate(obj::reloc_kind::abs64, target->second);
              }
              tables.relocate(obj::reloc_kind::x86_64_pc32, cell->second, 0,
                              static_cast<std::uint32_t>(tables.size() - 4 * k));
            }
        }
        obj::section& frame = o.sections[*frames];
        auto fields = x86_64::append_eh_frame(frame.bytes, cies, *f.code, terminating);
        if (!fields) return std::unexpected(aarch64::CodegenError{f.entity, fields.error()});
        // The host linker may preempt the callable symbol, but this FDE describes these bytes.
        const auto anchor = o.define({}, obj::binding::local, text, base);
        if (fields->personality)
          frame.relocate(obj::reloc_kind::x86_64_pc32, *personality_cell, 0, *fields->personality);
        frame.relocate(obj::reloc_kind::x86_64_pc32, anchor, 0, fields->initial_location);
        if (fields->lsda)
          frame.relocate(obj::reloc_kind::x86_64_pc32, *lsda_anchor, 0, *fields->lsda);
      }
    }
  }
  using K = aarch64::DataKind;
  using S = obj::standard_section;
  for (auto [kind, section] : {std::pair{K::cstring, S::cstring}, {K::rodata, S::rodata}, {K::data_const, S::data_const},
                               {K::data, S::data}, {K::bss, S::bss}, {K::init_func, S::init_array}}) {
    std::optional<std::uint32_t> ordinary = kind == K::data_const ? data_const : std::nullopt;
    for (const auto& d : data) {
      if (d.kind != kind) continue;
      auto sym = symbol_of.find(d.entity);
      if (sym == symbol_of.end()) return missing(d.entity);
      // A template parameter object, and a definition with vague linkage, is the only member of
      // a COMDAT group keyed by its name, as GCC and Clang emit them (Itanium C++ ABI §5.2).
      const bool weak = o.symbols[sym->second].bind != obj::binding::local && d.weak;
      const bool grouped = weak || template_parameter_objects.contains(d.entity);
      if (!grouped && !ordinary) ordinary = o.add_section(section);
      const std::uint32_t index = grouped ? o.add_section(section) : *ordinary;
      obj::section& sec = o.sections[index];
      sec.align(std::countr_zero(std::bit_ceil(d.align)));
      const std::uint64_t base = sec.size();
      auto& symbol = o.symbols[sym->second];
      symbol.section = index;
      symbol.offset = base;
      symbol.weak = weak;
      symbol.object_size = kind == K::bss ? d.size : d.bytes.size();
      if (grouped) {
        o.comdat_groups.push_back({std::string(symbol.name_view()), {index}});
      }
      if (kind == K::bss) sec.reserve_zerofill(d.size);
      else sec.emit(d.bytes);
      for (const auto& r : d.relocs) {
        auto target = symbol_of.find(r.target);
        if (target == symbol_of.end()) return missing(r.target);
        if (base + r.offset > std::numeric_limits<std::uint32_t>::max())
          return std::unexpected(aarch64::CodegenError{d.entity, "a data relocation exceeds the object offset limit"});
        sec.relocate(obj::reloc_kind::abs64, target->second, r.addend, static_cast<std::uint32_t>(base + r.offset));
      }
    }
  }
  // If a cast and a separately owned table use the same base, both reference the cast's symbol.
  std::optional<std::uint32_t> emitted_base;
  for (const auto& typeinfo : keyless_type_info) {
    const auto symbol = symbol_of.find(typeinfo.entity);
    if (symbol == symbol_of.end()) return missing(typeinfo.entity);
    const auto pointers = o.add_section(S::data_const);
    const auto names = o.add_section(S::rodata);
    emit_keyless_type_info(o, pointers, names, symbol->second, typeinfo.type_encoding);
    if (table && table->base_encoding == typeinfo.type_encoding) emitted_base = symbol->second;
  }
  if (table) {
    const auto symbol = symbol_of.find(table->entity);
    if (symbol == symbol_of.end()) return missing(table->entity);
    std::vector<std::uint32_t> slots;
    for (EntityId slot : table->slots) {
      const auto target = symbol_of.find(slot);
      if (target == symbol_of.end()) return missing(slot);
      slots.push_back(target->second);
    }
    emit_virtual_table(o, *table, symbol->second, slots, emitted_base);
  }
  std::map<std::string, std::uint32_t> descriptors;
  for (const auto& dynamic : dynamic_tables) {
    const auto symbol = symbol_of.find(dynamic.entity);
    if (symbol == symbol_of.end()) return missing(dynamic.entity);
    std::vector<std::uint32_t> slots;
    for (EntityId slot : dynamic.slots) {
      if (slot == EntityId::none) {
        slots.push_back(null_slot);
        continue;
      }
      const auto target = symbol_of.find(slot);
      if (target == symbol_of.end()) return missing(slot);
      slots.push_back(target->second);
    }
    emit_dynamic_table(o, dynamic, symbol->second, slots, descriptors);
  }
  for (const auto& info : compound_type_info) {
    const auto symbol = symbol_of.find(info.entity);
    if (symbol == symbol_of.end()) return missing(info.entity);
    emit_compound_type_info(o, info, symbol->second);
  }
  // The directive changes only visibility. Keep the symbol indices that relocations use and
  // the binding, type, size and section determined by ordinary emission.
  for (EntityId e : asm_hidden) o.symbols[symbol_of.at(e)].bind = obj::binding::hidden;
  return o;
}

std::optional<obj::wasm::func_type> wasm_function_signature(
    const ast::Interners& in, QueryLayout& layout, const UnitShapes::Value& shapes,
    const UnitShapeIndex::Value& shape_index, const ast::Target& target, const TranslationUnit& tu,
    const Entity& e, obj::target arch) {
  using vt = obj::wasm::val_type;
  const vt ptr_vt = arch == obj::target::wasm64 ? vt::i64() : vt::i32();
  const auto val_of_l2 = [&](l2::Type t) -> std::optional<vt> {
    switch (t) {
      case l2::Type::i1:
      case l2::Type::i8:
      case l2::Type::i16:
      case l2::Type::i32: return vt::i32();
      case l2::Type::i64: return vt::i64();
      case l2::Type::f32: return vt::f32();
      case l2::Type::f64: return vt::f64();
      case l2::Type::ptr: return ptr_vt;
      default: return std::nullopt;
    }
  };
  const QualType cf = in.types.canon(e.type);
  if (!in.types.is<ast::TFunction>(cf)) return std::nullopt;
  const auto& tf = in.types.get<ast::TFunction>(cf);
  obj::wasm::func_type sig;
  bool has_sret = false;
  const bool returns_this = target.returns_this_from_cdtor() && special_returns_this(tu, e);
  if (returns_this) {
    sig.results.push_back(ptr_vt);
  } else {
    const ir::TypeLayout rl = layout.type(tf.ret);
    if (layout.overflowed() || rl.kind == ir::TypeKind::other) return std::nullopt;
    switch (rl.kind) {
      case ir::TypeKind::void_: break;
      case ir::TypeKind::boolean: sig.results.push_back(vt::i32()); break;
      case ir::TypeKind::pointer: sig.results.push_back(ptr_vt); break;
      case ir::TypeKind::integer:
        if (rl.size == 16) has_sret = true;
        else if (rl.size <= 4) sig.results.push_back(vt::i32());
        else if (rl.size == 8) sig.results.push_back(vt::i64());
        else return std::nullopt;
        break;
      case ir::TypeKind::floating:
        if (rl.format == ast::FloatFormat::binary32) sig.results.push_back(vt::f32());
        else if (rl.format == ast::FloatFormat::binary64) sig.results.push_back(vt::f64());
        else if (rl.format == ast::FloatFormat::binary128) has_sret = true;
        else return std::nullopt;
        break;
      case ir::TypeKind::member_pointer:
        if (rl.size == target.pointer_size) sig.results.push_back(ptr_vt);
        else has_sret = true;
        break;
      case ir::TypeKind::complex:
        has_sret = true;
        break;
      case ir::TypeKind::record:
        if (rl.layout_uncertain) return std::nullopt;
        if (rl.wasm_empty && rl.trivial_calls) {
          // Empty trivially-copyable record returns 0 values.
        } else if (!rl.wasm_empty && rl.trivial_calls && rl.wasm_singleton != l2::Type::state &&
                   rl.wasm_singleton != l2::Type::i128 && rl.wasm_singleton != l2::Type::f128) {
          auto v = val_of_l2(rl.wasm_singleton);
          if (!v) return std::nullopt;
          sig.results.push_back(*v);
        } else {
          has_sret = true;
        }
        break;
      default: return std::nullopt;
    }
  }
  if (has_sret) sig.params.push_back(ptr_vt);
  const bool has_this_param =
      e.non_static_member || e.special == Special::constructor || e.special == Special::base_object_constructor ||
      e.special == Special::destructor || e.special == Special::base_object_destructor ||
      e.special == Special::deleting_destructor || e.special == Special::this_adjusting_entry;
  if (has_this_param) sig.params.push_back(ptr_vt);
  if ((e.special == Special::base_object_constructor || e.special == Special::base_object_destructor) &&
      e.scope != EntityId::none) {
    const auto found = std::ranges::lower_bound(shape_index.classes, e.scope, {}, &std::pair<EntityId, std::uint32_t>::first);
    if (found != shape_index.classes.end() && found->first == e.scope && shapes.classes[found->second].vbase_layout)
      sig.params.push_back(ptr_vt);
  }
  for (QualType pty : in.seqs.elements(tf.params)) {
    const ir::TypeLayout pl = layout.type(pty);
    if (layout.overflowed() || pl.kind == ir::TypeKind::other) return std::nullopt;
    switch (pl.kind) {
      case ir::TypeKind::boolean: sig.params.push_back(vt::i32()); break;
      case ir::TypeKind::pointer: sig.params.push_back(ptr_vt); break;
      case ir::TypeKind::integer:
        if (pl.size == 16) {
          sig.params.push_back(vt::i64());
          sig.params.push_back(vt::i64());
        } else if (pl.size <= 4) {
          sig.params.push_back(vt::i32());
        } else if (pl.size == 8) {
          sig.params.push_back(vt::i64());
        } else {
          return std::nullopt;
        }
        break;
      case ir::TypeKind::floating:
        if (pl.format == ast::FloatFormat::binary32) sig.params.push_back(vt::f32());
        else if (pl.format == ast::FloatFormat::binary64) sig.params.push_back(vt::f64());
        else if (pl.format == ast::FloatFormat::binary128) {
          sig.params.push_back(vt::i64());
          sig.params.push_back(vt::i64());
        } else {
          return std::nullopt;
        }
        break;
      case ir::TypeKind::member_pointer: sig.params.push_back(ptr_vt); break;
      case ir::TypeKind::complex: sig.params.push_back(ptr_vt); break;
      case ir::TypeKind::record:
        if (pl.layout_uncertain) return std::nullopt;
        if (pl.wasm_empty && pl.trivial_calls) {
          // Ignored empty aggregate parameter.
        } else if (!pl.wasm_empty && pl.trivial_calls && pl.wasm_singleton != l2::Type::state) {
          if (pl.wasm_singleton == l2::Type::i128 || pl.wasm_singleton == l2::Type::f128) {
            sig.params.push_back(vt::i64());
            sig.params.push_back(vt::i64());
          } else {
            auto v = val_of_l2(pl.wasm_singleton);
            if (!v) return std::nullopt;
            sig.params.push_back(*v);
          }
        } else {
          sig.params.push_back(ptr_vt);
        }
        break;
      default: return std::nullopt;
    }
  }
  if (tf.variadic) sig.params.push_back(ptr_vt);
  return sig;
}

std::expected<obj::object, aarch64::CodegenError> assemble_wasm(
    const std::string& name, obj::target arch, const ast::Target& target, const ast::Interners& in,
    QueryLayout& layout, const UnitShapes::Value& shapes, const UnitShapeIndex::Value& shape_index,
    const TranslationUnit& tu, const std::map<std::uint32_t, const Entity*>& by_id,
    std::span<const wasm::CompiledFunction> wasm_fns, std::span<const aarch64::DataDef> data,
    const std::map<EntityId, std::uint32_t>& init_priorities, std::span<const aarch64::Symbol> symbols,
    const std::optional<VirtualTable>& virtual_table, std::span<const KeylessTypeInfo> keyless_type_info,
    std::span<const EntityId> asm_hidden, std::span<const DynamicTableOut> dynamic_tables,
    std::span<const CompoundTypeInfo> compound_type_info, const std::set<EntityId>& template_parameter_objects) {
  std::set<EntityId> defined_fn_entities;
  std::set<EntityId> called_fn_entities;
  for (const wasm::CompiledFunction& cf : wasm_fns) {
    defined_fn_entities.insert(cf.entity);
    for (const wasm::CalleeSig& cs : cf.code.callee_sigs) called_fn_entities.insert(cs.target);
  }

  std::vector<wasm::Symbol> wasm_symbols;
  wasm_symbols.reserve(symbols.size() + 8);
  std::map<std::string, EntityId> data_entity_by_name;
  std::map<EntityId, std::string> symbol_name_by_entity;
  for (const aarch64::Symbol& s : symbols) {
    wasm::Symbol ws{s.entity, s.name, s.bind, s.weak_reference};
    if (std::ranges::contains(asm_hidden, s.entity)) ws.bind = obj::binding::hidden;
    if (const auto found = by_id.find(ir::raw(s.entity)); found != by_id.end()) {
      const Entity& e = *found->second;
      ws.no_strip = e.used;
      if (e.is_function) {
        ws.export_name = e.export_name;
        ws.import_module = e.import_module;
        ws.import_name = e.import_name;
        if (!defined_fn_entities.contains(s.entity) && !called_fn_entities.contains(s.entity))
          ws.signature = wasm_function_signature(in, layout, shapes, shape_index, target, tu, e, arch);
      }
    }
    symbol_name_by_entity.try_emplace(ws.entity, ws.name);
    if (ws.bind != obj::binding::local) data_entity_by_name.try_emplace(ws.name, ws.entity);
    wasm_symbols.push_back(std::move(ws));
  }

  std::vector<wasm::DataDef> wasm_data;
  wasm_data.reserve(data.size() + 8);
  std::set<EntityId> defined_data_entities;
  for (const aarch64::DataDef& d : data) {
    wasm::DataDef wd;
    wd.entity = d.entity;
    wd.align = d.align;
    wd.weak = d.weak;
    switch (d.kind) {
      case aarch64::DataKind::cstring: {
        const bool embedded_nul =
            d.bytes.size() > 1 &&
            std::ranges::contains(std::span<const std::uint8_t>(d.bytes).first(d.bytes.size() - 1), std::uint8_t{0});
        wd.kind = embedded_nul ? wasm::DataKind::rodata : wasm::DataKind::cstring;
        wd.bytes = d.bytes;
        break;
      }
      case aarch64::DataKind::rodata:
        wd.kind = wasm::DataKind::rodata;
        wd.bytes = d.bytes;
        break;
      case aarch64::DataKind::data_const:
        wd.kind = wasm::DataKind::data_const;
        wd.bytes = d.bytes;
        break;
      case aarch64::DataKind::data:
        wd.kind = wasm::DataKind::data;
        wd.bytes = d.bytes;
        break;
      case aarch64::DataKind::bss:
        wd.kind = wasm::DataKind::bss;
        wd.size = d.size;
        break;
      case aarch64::DataKind::init_func:
        wd.kind = wasm::DataKind::init_func;
        if (const auto pit = init_priorities.find(d.entity); pit != init_priorities.end())
          wd.init_priority = pit->second;
        break;
    }
    if (wd.kind != wasm::DataKind::bss) {
      wd.relocs.reserve(d.relocs.size());
      for (const aarch64::DataReloc& r : d.relocs)
        wd.relocs.push_back({r.offset, r.target, r.addend, r.function_target});
    }
    if (wd.kind != wasm::DataKind::init_func) {
      defined_data_entities.insert(wd.entity);
      if (template_parameter_objects.contains(wd.entity)) {
        if (const auto sit = symbol_name_by_entity.find(wd.entity); sit != symbol_name_by_entity.end())
          wd.comdat_group = sit->second;
      }
    }
    wasm_data.push_back(std::move(wd));
  }

  // Convert RTTI & vtables into Wasm DataDefs BEFORE wasm::assemble.
  const std::uint64_t ptr_size = rtti_pointer_size(arch);
  const std::uint64_t addr_point = 2 * ptr_size;
  const std::uint32_t ptr_align = static_cast<std::uint32_t>(ptr_size);
  auto get_or_add_rtti_entity = [&](const std::string& sym_name) -> EntityId {
    if (const auto it = data_entity_by_name.find(sym_name); it != data_entity_by_name.end()) return it->second;
    const EntityId e =
        universe().in->entities.add<EntityId>(ast::mix(ast::seed("ycxx.pipeline.wasm_rtti"), ast::seed(sym_name)));
    wasm_symbols.push_back({e, sym_name, obj::binding::global});
    data_entity_by_name.emplace(sym_name, e);
    symbol_name_by_entity.emplace(e, sym_name);
    return e;
  };
  auto emit_u32 = [](std::vector<std::uint8_t>& out, std::uint32_t val) {
    for (int k = 0; k < 4; ++k) out.push_back(static_cast<std::uint8_t>((val >> (8 * k)) & 0xffu));
  };
  auto emit_word = [&](std::vector<std::uint8_t>& out, std::uint64_t val) {
    for (std::uint64_t k = 0; k < ptr_size; ++k) out.push_back(static_cast<std::uint8_t>((val >> (8 * k)) & 0xffu));
  };
  auto emit_ptr = [&](std::vector<std::uint8_t>& out, std::vector<wasm::DataReloc>& rels, EntityId tgt,
                      std::int64_t addend = 0, bool fn_target = false) {
    rels.push_back({out.size(), tgt, addend, fn_target});
    emit_word(out, 0);
  };
  auto emit_table_slot = [&](std::vector<std::uint8_t>& out, std::vector<wasm::DataReloc>& rels, EntityId target) {
    if (target == EntityId::none) emit_word(out, 0);
    else emit_ptr(out, rels, target, 0, true);
  };
  auto emit_table_offsets = [&](std::vector<std::uint8_t>& out, std::span<const std::int64_t> offsets) {
    for (std::int64_t offset : offsets | std::views::reverse) emit_word(out, std::uint64_t(offset));
  };
  auto emit_zts = [&](const std::string& encoding) -> EntityId {
    const std::string zts_name = "_ZTS" + encoding;
    const EntityId e = get_or_add_rtti_entity(zts_name);
    if (defined_data_entities.insert(e).second) {
      std::vector<std::uint8_t> bytes(encoding.begin(), encoding.end());
      bytes.push_back(0);
      wasm_data.push_back({e, wasm::DataKind::rodata, std::move(bytes), 0, 1, {}, true, zts_name});
    }
    return e;
  };
  auto emit_keyless = [&](EntityId entity, const std::string& encoding) {
    if (!defined_data_entities.insert(entity).second) return;
    const EntityId zts = emit_zts(encoding);
    const EntityId rt = get_or_add_rtti_entity(std::string(class_type_info));
    std::vector<std::uint8_t> bytes;
    std::vector<wasm::DataReloc> rels;
    emit_ptr(bytes, rels, rt, std::int64_t(addr_point));
    emit_ptr(bytes, rels, zts);
    wasm_data.push_back({entity, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                         true, "_ZTI" + encoding});
  };

  std::optional<EntityId> emitted_base;
  for (const KeylessTypeInfo& ti : keyless_type_info) {
    emit_keyless(ti.entity, ti.type_encoding);
    if (virtual_table && virtual_table->base_encoding == ti.type_encoding) emitted_base = ti.entity;
  }

  if (virtual_table) {
    std::optional<EntityId> ti_ent;
    if (virtual_table->emit_type_info) ti_ent = get_or_add_rtti_entity("_ZTI" + virtual_table->type_encoding);
    if (defined_data_entities.insert(virtual_table->entity).second) {
      std::vector<std::uint8_t> bytes;
      std::vector<wasm::DataReloc> rels;
      emit_word(bytes, 0);
      if (ti_ent) emit_ptr(bytes, rels, *ti_ent);
      else emit_word(bytes, 0);
      for (EntityId slot : virtual_table->slots) emit_ptr(bytes, rels, slot, 0, true);
      wasm_data.push_back(
          {virtual_table->entity, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels), false});
    }
    if (ti_ent && defined_data_entities.insert(*ti_ent).second) {
      const EntityId zts = emit_zts(virtual_table->type_encoding);
      const EntityId rt = get_or_add_rtti_entity(
          std::string(virtual_table->base_encoding ? si_class_type_info : class_type_info));
      std::vector<std::uint8_t> bytes;
      std::vector<wasm::DataReloc> rels;
      emit_ptr(bytes, rels, rt, std::int64_t(addr_point));
      emit_ptr(bytes, rels, zts);
      if (const auto& base = virtual_table->base_encoding) {
        if (virtual_table->peer_base_rtti) {
          emit_ptr(bytes, rels, get_or_add_rtti_entity("_ZTI" + *base));
        } else if (emitted_base) {
          emit_ptr(bytes, rels, *emitted_base);
        } else {
          const EntityId base_ti = get_or_add_rtti_entity("_ZTI" + *base);
          emit_ptr(bytes, rels, base_ti);
          emit_keyless(base_ti, *base);
        }
      }
      wasm_data.push_back({*ti_ent, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels), false});
    }
  }

  std::map<std::string, EntityId> descriptors;
  auto emit_dyn_descriptor = [&](const DynamicTableOut& dt, EntityId ti_ent) {
    if (!defined_data_entities.insert(ti_ent).second) return;
    const EntityId zts = emit_zts(dt.type_encoding);
    const EntityId rt = get_or_add_rtti_entity(
        std::string(dt.vmi ? vmi_class_type_info : dt.base_encoding ? si_class_type_info : class_type_info));
    std::vector<std::uint8_t> bytes;
    std::vector<wasm::DataReloc> rels;
    emit_ptr(bytes, rels, rt, std::int64_t(addr_point));
    emit_ptr(bytes, rels, zts);
    auto base_desc = [&](const std::string& base) -> EntityId {
      if (const auto it = descriptors.find(base); it != descriptors.end()) return it->second;
      return get_or_add_rtti_entity("_ZTI" + base);
    };
    if (dt.vmi) {
      emit_u32(bytes, dt.vmi_flags);
      emit_u32(bytes, static_cast<std::uint32_t>(dt.vmi_bases.size()));
      for (const auto& [base, offset_flags] : dt.vmi_bases) {
        emit_ptr(bytes, rels, base_desc(base));
        emit_word(bytes, std::uint64_t(offset_flags));
      }
    } else if (const auto& base = dt.base_encoding) {
      emit_ptr(bytes, rels, base_desc(*base));
    }
    wasm_data.push_back({ti_ent, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                         dt.weak, dt.weak ? "_ZTI" + dt.type_encoding : std::string{}});
  };

  for (const DynamicTableOut& dt : dynamic_tables) {
    if (dt.rtti_only) {
      if (dt.emit_type_info) {
        emit_dyn_descriptor(dt, dt.entity);
        descriptors.emplace(dt.type_encoding, dt.entity);
      }
      continue;
    }
    std::optional<EntityId> ti_ent;
    if (dt.emit_type_info) ti_ent = get_or_add_rtti_entity("_ZTI" + dt.type_encoding);
    std::size_t construction_slots = 0;
    for (const ConstructionGroup& group : dt.construction_groups)
      for (const ConstructionTable& t : group.tables) construction_slots += t.slots;
    std::size_t secondary_slots = 0;
    for (const auto& [offset, count] : dt.secondaries) secondary_slots += count;
    std::size_t next = 0;
    if (defined_data_entities.insert(dt.entity).second) {
      std::vector<std::uint8_t> bytes;
      std::vector<wasm::DataReloc> rels;
      auto emit_subtable = [&](std::int64_t offset_to_top, std::size_t count) {
        emit_word(bytes, std::uint64_t(offset_to_top));
        if (ti_ent) emit_ptr(bytes, rels, *ti_ent);
        else emit_word(bytes, 0);
        for (std::size_t i = 0; i < count; ++i) emit_table_slot(bytes, rels, dt.slots[next++]);
      };
      emit_table_offsets(bytes, dt.offsets);
      emit_subtable(0, dt.slots.size() - secondary_slots - construction_slots);
      for (std::size_t i = 0; i < dt.secondaries.size(); ++i) {
        if (i < dt.secondary_offsets.size()) emit_table_offsets(bytes, dt.secondary_offsets[i]);
        emit_subtable(dt.secondaries[i].first, dt.secondaries[i].second);
      }
      wasm_data.push_back({dt.entity, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                           dt.weak, dt.weak ? "_ZTV" + dt.type_encoding : std::string{}});
    } else {
      next = dt.slots.size() - construction_slots;
    }
    std::vector<EntityId> construction_entities;
    for (std::size_t g = 0; g < dt.construction_groups.size(); ++g) {
      const ConstructionGroup& group = dt.construction_groups[g];
      const std::string cname = std::format("_ZTC{}{}_{}", dt.type_encoding, group.offset, dt.construction_bases[g]);
      const EntityId cent = get_or_add_rtti_entity(cname);
      const EntityId base_ti =
          dt.emit_type_info ? get_or_add_rtti_entity("_ZTI" + dt.construction_bases[g]) : EntityId::none;
      std::vector<std::uint8_t> bytes;
      std::vector<wasm::DataReloc> rels;
      for (const ConstructionTable& t : group.tables) {
        emit_table_offsets(bytes, t.offsets);
        emit_word(bytes, std::uint64_t(t.offset_to_top));
        if (base_ti != EntityId::none) emit_ptr(bytes, rels, base_ti);
        else emit_word(bytes, 0);
        for (std::uint32_t i = 0; i < t.slots; ++i) emit_table_slot(bytes, rels, dt.slots[next++]);
      }
      if (defined_data_entities.insert(cent).second) {
        wasm_data.push_back({cent, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                             dt.weak, dt.weak ? cname : std::string{}});
      }
      construction_entities.push_back(cent);
    }
    if (!dt.vtt.empty()) {
      const std::string vname = "_ZTT" + dt.type_encoding;
      const EntityId vent = get_or_add_rtti_entity(vname);
      if (defined_data_entities.insert(vent).second) {
        std::vector<std::uint8_t> bytes;
        std::vector<wasm::DataReloc> rels;
        for (const VttEntry& entry : dt.vtt)
          emit_ptr(bytes, rels, entry.group ? construction_entities[*entry.group] : dt.entity,
                   std::int64_t(entry.address_point));
        wasm_data.push_back({vent, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                             dt.weak, dt.weak ? vname : std::string{}});
      }
    }
    if (ti_ent) {
      emit_dyn_descriptor(dt, *ti_ent);
      descriptors.emplace(dt.type_encoding, *ti_ent);
    }
  }
  // The compound types' descriptors (`CompoundTypeInfo`), each one in a COMDAT group of its own
  // unless it is local. A local one is named by its entity, not by its name.
  for (const CompoundTypeInfo& info : compound_type_info) descriptors.emplace(info.encoding, info.entity);
  for (const CompoundTypeInfo& info : compound_type_info) {
    if (!defined_data_entities.insert(info.entity).second) continue;
    const auto descriptor = [&](const std::string& encoding) {
      const auto found = descriptors.find(encoding);
      return found != descriptors.end() ? found->second : get_or_add_rtti_entity("_ZTI" + encoding);
    };
    std::vector<std::uint8_t> bytes;
    std::vector<wasm::DataReloc> rels;
    emit_ptr(bytes, rels, get_or_add_rtti_entity(std::string(info.runtime_class)), std::int64_t(addr_point));
    emit_ptr(bytes, rels, emit_zts(info.encoding));
    if (info.pbase) {
      emit_u32(bytes, info.flags);
      if (ptr_size == 8) emit_u32(bytes, 0);
      emit_ptr(bytes, rels, descriptor(info.pointee));
      if (!info.context.empty()) emit_ptr(bytes, rels, descriptor(info.context));
    }
    wasm_data.push_back({info.entity, wasm::DataKind::data_const, std::move(bytes), 0, ptr_align, std::move(rels),
                         !info.local, info.local ? std::string{} : "_ZTI" + info.encoding});
  }

  return wasm::assemble(name, wasm_fns, wasm_data, wasm_symbols, arch).transform_error([](wasm::CodegenError e) {
    return aarch64::CodegenError{e.entity, std::move(e.message)};
  });
}

}  // namespace

// Functions, variables, string literals and symbols in definition order (§A5.3): functions and
// variables as the unit lists them, string literal objects by first use in that order, and
// undefined symbols by first reference.
engine::query_task<TuValue> Tu::run(engine::Ctx& cx, Key k) {
  const TuId id = k.tu;
  const TranslationUnit& tu = co_await cx.fetch<TuUnit>(id);
  ast::Interners& in = *universe().in;
  const auto* config = unit_config(cx, id);
  const ast::Target& target = config ? *config->target : *universe().target;
  const bool emit_table_type_info = !config || config->rtti_enabled;
  const auto compatibility = config ? config->compatibility : ast::Compatibility::spec;
  const obj::target arch = object_target(target);
  // x86-64 System V code and objects, and the ELF conventions both Linux targets share.
  const bool target_is_linux = arch == obj::target::x86_64_linux;
  const bool macho = arch == obj::target::aarch64_macos;
  TuValue out;
  std::vector<BackError>& errors = out.errors;
  if (tu.front_failed) {
    // Its diagnostics are the front end's (`TuFront`); this only keeps an object out of a link.
    errors.push_back({std::nullopt, "the translation unit has errors"});
    co_return out;
  }
  if (tu.duplicate_c_definition) {
    errors.push_back({tu.duplicate_c_definition, "repeated definition of a C-linkage function"});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  if (tu.module_dynamic_initialization) {
    errors.push_back({tu.module_dynamic_initialization, "native dynamic initialization in a module unit is not supported yet"});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  if (tu.unsupported_typed_dynamic_cast) {
    errors.push_back({tu.unsupported_typed_dynamic_cast,
                      "typed dynamic_cast requires a supported default-visible root and its direct public peer-owned derived class on Linux x86-64"});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  if (tu.virtual_emission_blocked) {
    errors.push_back({tu.virtual_declaration, "native output for a translation unit with virtual member functions is not supported yet"});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  if (tu.virtual_base_emission) {
    errors.push_back({tu.virtual_base_emission,
                      "native output for the constructors, destructors and virtual functions of a class with virtual bases is not supported yet"});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  for (const FunctionDef& f : tu.functions)
    if (f.unsupported_class_parameter_abi)
      errors.push_back({ast::Loc{f.item, f.body_offset},
                        "native functions with class-valued template arguments require supported default visibility and no closures or static locals"});
  if (!errors.empty()) co_return co_await locate_errors(cx, id, std::move(out));
  // A private lambda's Clang number is allocated in native reference order. The
  // bodies of unreferenced closure members must not participate in that walk.
  std::map<std::uint32_t, const Entity*> by_id;
  for (const Entity& e : tu.entities) by_id.emplace(ir::raw(e.id), &e);
  const sema::World* closure_world = universe().world_for(target);
  const auto named_module = [&](EntityId id) -> std::string_view {
    const auto* record = closure_world ? closure_world->entities.find(id) : nullptr;
    return record && record->named_module && record->linkage != ast::Linkage::internal
        ? in.names.spelling(*record->named_module) : std::string_view{};
  };
  // The peers agree on L for ordinary static C++ names outside unnamed namespaces.
  const auto ordinary_static_name = [&](const Entity& entity) {
    if (!entity.namespace_static || entity.template_type || entity.lang != ast::LangLinkage::cxx) return false;
    for (EntityId scope = entity.scope; scope != EntityId::none;) {
      const auto* owner = closure_world ? closure_world->entities.find(scope) : nullptr;
      if (!owner || in.names.spelling(owner->name) == "(anonymous)") return false;
      scope = owner->scope;
    }
    return true;
  };
  std::map<EntityId, std::uint32_t> written_closure_numbers;
  if (closure_world) {
    std::map<Fp128, std::uint32_t> signature_counts;
    for (const EntityId closure : tu.written_constraint_lambdas) {
      if (written_closure_numbers.contains(closure)) continue;
      const auto& record = closure_world->entities.rec(closure);
      written_closure_numbers.emplace(closure, signature_counts[record.lambda_signature]++);
    }
  }
  auto private_closure_owner = [&](EntityId closure) -> std::optional<EntityId> {
    if (closure == EntityId::none || !closure_world) return std::nullopt;
    const auto* record = closure_world->entities.find(closure);
    if (!record || record->kind != sema::EntityKind::class_ || record->unnamed_type_ordinal ||
        !closure_world->ins.names.spelling(record->name).empty()) return std::nullopt;
    auto found = by_id.find(ir::raw(record->scope));
    if (found == by_id.end()) return std::nullopt;
    const Entity& owner = *found->second;
    if (!owner.is_function || owner.inline_function || owner.template_type) return std::nullopt;
    if (owner.scope != EntityId::none) {
      const auto* scope = closure_world->entities.find(owner.scope);
      if (scope && scope->kind == sema::EntityKind::class_ &&
          (scope->templ != EntityId::none || closure_world->ins.names.spelling(scope->name).empty())) return std::nullopt;
    }
    return owner.id;
  };
  std::map<EntityId, std::uint32_t> private_closure_numbers, next_private_closure_number;
  std::uint32_t next_constraint_closure_number = 0;
  // The `$_N` of closures in a class or namespace that no function or variable owns (#1549).
  std::map<EntityId, std::uint32_t> scope_closure_numbers;
  auto note_closure = [&](EntityId closure) {
    if (private_closure_numbers.contains(closure)) return;
    if (written_closure_numbers.contains(closure)) {
      private_closure_numbers.emplace(closure, next_constraint_closure_number++);
    } else if (auto owner = private_closure_owner(closure)) {
      private_closure_numbers.emplace(closure, next_private_closure_number[*owner]++);
      if (by_id.at(ir::raw(*owner))->linkage != ast::Linkage::internal) ++next_constraint_closure_number;
    }
  };
  auto note_type = [&](this auto&& visit, ast::QualType type) -> void {
    const auto t = closure_world->types.rec(type);
    switch (t.kind) {
    case sema::TypeKind::class_: note_closure(t.entity); break;
    case sema::TypeKind::pointer:
    case sema::TypeKind::reference:
    case sema::TypeKind::array: visit(t.inner); break;
    case sema::TypeKind::member_pointer:
      visit(t.member_owner);
      visit(t.inner);
      break;
    case sema::TypeKind::function:
      visit(t.inner);
      for (ast::QualType p : t.params) visit(p);
      break;
    default: break;
    }
  };
  auto note_argument = [&](this auto&& visit, const ast::TemplateArg& arg) -> void {
    if (arg.kind == ast::TemplateArgKind::pack)
      for (const auto& element : in.seqs.elements(arg.elems)) visit(element);
    else if (arg.kind == ast::TemplateArgKind::type || arg.kind == ast::TemplateArgKind::value)
      note_type(arg.type);
  };
  auto note_constraint = [&](const ast::WrittenConstraint& constraint) {
    if (constraint.expression == ast::ConstId::none || written_closure_numbers.empty()) return;
    std::vector<EntityId> written;
    collect_constraint_lambdas(in, constraint.expression, written);
    for (const EntityId closure : written) note_closure(closure);
  };

  // The declarations that own closure types, by entity (docs/design/closures.md).
  auto spec_of = [](const Entity& e) {
    return TemplateSpec{e.template_type.value_or(e.type), e.template_args, e.template_params, e.template_same_heads,
                        e.template_head_constraint, e.template_trailing_constraint, e.generic_invoker_head,
                        e.explicit_object};
  };
  const FunctionNames function_names = [&](EntityId id) -> std::optional<FunctionName> {
    auto found = by_id.find(ir::raw(id));
    if (found == by_id.end()) {
      // An immediate function can occur in a mangled expression without emitted code.
      const sema::World* w = universe().world_for(target);
      if (!w) return std::nullopt;
      const sema::EntityRec& r = w->entities.rec(id);
      if (r.kind != sema::EntityKind::function || r.templ != EntityId::none ||
          (r.linkage != ast::Linkage::external && r.linkage != ast::Linkage::module))
        return std::nullopt;
      return FunctionName{{std::string(w->ins.names.spelling(r.name)), r.type, r.scope, false, std::nullopt,
                           false, false, {}, false, std::string(named_module(id))}, r.lang};
    }
    const Entity& fn = *found->second;
    if (!fn.is_function || (fn.linkage != ast::Linkage::external && fn.linkage != ast::Linkage::module) ||
        fn.local_parameter_binding)
      return std::nullopt;
    return FunctionName{
        {fn.name, fn.type, fn.scope, false, fn.template_type ? std::optional(spec_of(fn)) : std::nullopt,
         false, false, fn.trailing_constraint, fn.explicit_object, std::string(named_module(id))},
        fn.lang};
  };
  const ObjectNames object_names = [&](EntityId id) -> std::optional<ObjectName> {
    const sema::World* w = universe().world_for(target);
    if (!w) return std::nullopt;
    const auto& r = w->entities.rec(id);
    if (r.kind != sema::EntityKind::variable || r.templ != EntityId::none || r.linkage == ast::Linkage::none)
      return std::nullopt;
    auto is_namespace = [&](EntityId scope) {
      return scope == EntityId::none || w->entities.rec(scope).kind == sema::EntityKind::namespace_;
    };
    const bool namespace_object = is_namespace(r.scope);
    if (!namespace_object) {
      const auto& owner = w->entities.rec(r.scope);
      // A static member of a class or a class template specialization (#1775: `cw<3>::value` in
      // `cw<3>::add`'s signature is `L_ZNS0_5valueEE`).
      if (owner.kind != sema::EntityKind::class_ || !is_namespace(owner.scope)) return std::nullopt;
    }
    if (auto found = by_id.find(ir::raw(id)); found != by_id.end()) {
      const Entity& object = *found->second;
      if (object.local_function != EntityId::none || !object.asm_label.empty()) return std::nullopt;
      return ObjectName{object.name, object.type, r.scope, namespace_object && object.linkage == ast::Linkage::internal,
                        std::string(named_module(id))};
    }
    // A constant may occur only in a written type and have no emitted object.
    return ObjectName{std::string(w->ins.names.spelling(r.name)), r.type, r.scope,
                      namespace_object && r.linkage == ast::Linkage::internal, std::string(named_module(id))};
  };
  ClassNames names = [&](EntityId c) {
    const sema::World* w = universe().world_for(target);
    if (!w) return ClassName{};
    const sema::EntityRec& r = w->entities.rec(c);
    ClassName n{std::string(w->ins.names.spelling(r.name)), r.scope, r.templ, r.args,
                r.kind == sema::EntityKind::class_ || r.kind == sema::EntityKind::class_template};
    n.named_module = named_module(c);
    n.unnamed_type_ordinal = r.unnamed_type_ordinal;
    if (n.is_class && r.templ != EntityId::none) {
      auto params = tu.class_template_parameters.find(r.templ);
      if (params != tu.class_template_parameters.end()) n.template_params = params->second;
      auto spelling = tu.class_template_spellings.find(c);
      if (spelling != tu.class_template_spellings.end()) n.args = in.seqs.elements(spelling->second.second);
    }
    const auto written = written_closure_numbers.find(c);
    if (r.kind == sema::EntityKind::class_ && r.local_class) {
      // A local class ([class.local]): a <local-name> in its function's encoding (§5.1.6).
      n.local_class = true;
      n.closure_number = r.ordinal;
      if (n.name.empty()) n.unnamed_type_ordinal = r.ordinal;
      if (auto f = by_id.find(ir::raw(r.scope)); f != by_id.end() && f->second->is_function) {
        const Entity& fe = *f->second;
        std::string fname = fe.special == Special::constructor ? "C1" : fe.special == Special::destructor ? "D1" : fe.name;
        n.local = std::make_shared<const LocalFunction>(LocalFunction{
            fname, fe.type, fe.scope, fe.special != Special::none, fe.template_type ? std::optional(spec_of(fe)) : std::nullopt,
            ordinary_static_name(fe), false, {}, fe.explicit_object, std::string(named_module(fe.id))});
      }
    } else if (r.kind == sema::EntityKind::class_ && n.name.empty() && !n.unnamed_type_ordinal &&
               (r.scope != EntityId::none || written != written_closure_numbers.end() || r.lambda_signature != Fp128{})) {
      // A closure in a class or namespace, with no variable to own it: TU-local, of a lambda in an
      // unevaluated operand of a declaration (#1549) or in a constraint.
      const bool in_scope = written == written_closure_numbers.end() &&
                            (r.scope == EntityId::none || w->entities.rec(r.scope).kind == sema::EntityKind::class_ ||
                             w->entities.rec(r.scope).kind == sema::EntityKind::namespace_);
      auto f = in_scope ? by_id.end() : by_id.find(ir::raw(r.scope));
      n.closure = true;
      n.closure_type = r.type;
      n.closure_number = written == written_closure_numbers.end() ? r.ordinal : written->second;
      n.closure_head = r.closure_head;
      n.closure_constraint = r.lambda_head_constraint;
      n.closure_constraint_depth = r.lambda_constraint_depth;
      n.static_closure = r.static_closure;
      if (compatibility == ast::Compatibility::clang) {
        note_closure(c);
        if (auto private_number = private_closure_numbers.find(c); private_number != private_closure_numbers.end())
          n.private_closure_number = private_number->second;
      }
      if (f != by_id.end()) {
        const Entity& fe = *f->second;
        if (fe.is_function) {
          std::string fname = fe.special == Special::constructor ? "C1" : fe.special == Special::destructor ? "D1" : fe.name;
          const bool namespace_function = fe.scope == EntityId::none || w->entities.rec(fe.scope).kind == sema::EntityKind::namespace_;
          const bool internal_name = ordinary_static_name(fe) ||
              (namespace_function &&
               ((compatibility == ast::Compatibility::gcc && !fe.template_type && fe.linkage == ast::Linkage::internal) ||
                (compatibility == ast::Compatibility::clang && fe.namespace_static)));
          const bool c_name = compatibility != ast::Compatibility::spec &&
                              (fe.lang == ast::LangLinkage::c || fe.id == tu.main);
          n.local = std::make_shared<const LocalFunction>(LocalFunction{
              fname, fe.type, fe.scope, fe.special != Special::none,
              fe.template_type ? std::optional(spec_of(fe)) : std::nullopt, internal_name, c_name,
              fe.trailing_constraint, fe.explicit_object, std::string(named_module(fe.id))});
        } else {
          n.closure_variable = fe.id;
        }
      } else if (r.scope != EntityId::none && w->entities.rec(r.scope).kind == sema::EntityKind::variable) {
        n.closure_variable = r.scope;  // no symbol of the unit: an identity reserved for its closures (#338)
      } else if (in_scope) {
        // Named `$_N` in its scope, as Clang names its TU-local closures; N is unique in the unit.
        // A constraint's closure keeps its structural name in the signature it is written in.
        n.closure_in_scope = true;
        if (!n.private_closure_number) {
          auto number = scope_closure_numbers.find(c);
          if (number == scope_closure_numbers.end())
            number = scope_closure_numbers.emplace(c, std::uint32_t(scope_closure_numbers.size())).first;
          n.private_closure_number = number->second;
        }
      }
    }
    return n;
  };
  const auto encode_symbol = [&](const Entity& entity, std::string_view name) {
    const TemplateSpec spec = spec_of(entity);
    return symbol_name(in, name, entity.type, entity.is_function, entity.lang, names, entity.scope,
                       entity.special != Special::none, entity.template_type ? &spec : nullptr, macho,
                       function_names, object_names, compatibility, target, entity.trailing_constraint,
                       entity.explicit_object, entity.inherited_base, named_module(entity.id),
                       ordinary_static_name(entity));
  };

  // Checked policy records can require a definition, and raw linker names can refer to
  // another entity without an ordinary typed use of it.
  // Clang numbers private closures in native reference order, so keep the eager walk
  // for its units with structured directives.
  const bool prune_with_hidden = compatibility != ast::Compatibility::clang &&
                                 target.supports(ast::NativeOperation::namespace_hidden_asm) &&
                                 !tu.asm_hidden_symbols.empty();
  const bool defer_private_constexpr = !k.check_policies && !tu.has_raw_linkage_names &&
                                       (tu.asm_hidden_symbols.empty() || prune_with_hidden);
  std::set<std::uint32_t> deferred;
  if (defer_private_constexpr) {
    std::set<EntityId> candidates;
    for (const FunctionDef& f : tu.functions)
      if (f.private_constexpr && f.coalesced && f.body.tree != ast::NodeId::none)
        candidates.insert(f.entity);
    if (!candidates.empty()) {
      const UnitIndex& index = co_await cx.fetch<UnitIndexQ>(id);
      std::erase_if(candidates, [&](EntityId entity) {
        const auto i = indexed(index.entities, entity);
        if (!i) return true;
        const Entity& symbol = tu.entities[*i];
        if (symbol.linkage != ast::Linkage::external || symbol.has_local_binding() || symbol.template_type.has_value())
          return true;
        if (!prune_with_hidden) return false;
        // Keep a candidate when its ordinary emitted name cannot be established or when
        // the directive may name it. The final emitter still validates every directive.
        if (!symbol.is_function || symbol.special != Special::none || !symbol.asm_label.empty() ||
            symbol.unsupported_class_parameter_signature) return true;
        const auto name = encode_symbol(symbol, symbol.name);
        return !name || std::ranges::contains(tu.asm_hidden_symbols, *name, &AsmHiddenSymbol::name);
      });
      // Find resolved direct calls in checked constant-evaluated arms before requesting any L1
      // bodies. Other private helpers stay emission roots, including raw-name providers in
      // another translation unit.
      auto collect = [&](this auto&& visit, const ast::Red& node, bool consteval_arm) -> void {
        if (candidates.empty() || node.is<ast::ConstantProbe>()) return;
        if (node.is<ast::IfConsteval>()) {
          const auto branch = node.get<ast::IfConsteval>();
          const ast::Child arm = branch.negated ? branch.else_ : branch.then_;
          if (arm.id != ast::NodeId::none) visit(ast::Red(in.ast, arm.id), true);
          return;
        }
        if (consteval_arm && node.is<ast::Call>()) {
          const EntityId function = node.get<ast::Call>().function;
          if (candidates.erase(function)) deferred.insert(ir::raw(function));
        }
        node.for_each_child([&](const ast::Red& child) { visit(child, consteval_arm); });
      };
      for (const FunctionDef& f : tu.functions) {
        if (candidates.empty()) break;
        if (f.body.tree != ast::NodeId::none) collect(ast::Red(in.ast, f.body.tree), false);
      }
    }
  }
  const bool defer_closures = compatibility != ast::Compatibility::spec && !tu.has_raw_linkage_names &&
                              tu.asm_hidden_symbols.empty();
  std::vector<FnKey> fns;
  for (const FunctionDef& f : tu.functions) {
    auto found = by_id.find(ir::raw(f.entity));
    const bool is_init_fn = std::ranges::any_of(tu.init_functions,
                                                [&](const InitFunction& init) { return init.function == f.entity; });
    const bool pinned = is_init_fn ||
                        (found != by_id.end() && (found->second->used || !found->second->export_name.empty()));
    if (!pinned &&
        (f.emit_if_referenced || (defer_closures && found != by_id.end() && private_closure_owner(found->second->scope))))
      deferred.insert(ir::raw(f.entity));
    else if (pinned || !deferred.contains(ir::raw(f.entity))) fns.push_back({id, f.entity});
  }

  // Follow native references in the lowered bodies, where only the runtime edge of an
  // if consteval remains. Each demanded definition can introduce more demands.
  std::set<std::uint32_t> used;
  std::set<std::uint32_t> numbered_references;
  std::set<EntityId> unreachable_immediate;
  std::vector<FnKey> pending;
  auto use_entity = [&](std::uint32_t entity, bool referenced = true) {
    if (used.insert(entity).second && deferred.contains(entity)) pending.push_back({id, EntityId(entity)});
    if (referenced && compatibility == ast::Compatibility::clang && closure_world && numbered_references.insert(entity).second) {
      auto found = by_id.find(entity);
      if (found != by_id.end()) {
        note_closure(found->second->scope);
        for (const auto& arg : found->second->template_args) note_argument(arg);
        note_constraint(found->second->template_head_constraint);
        note_type(found->second->type);
        note_constraint(found->second->template_trailing_constraint);
      }
    }
  };
  auto collect_lowered = [&](std::span<const FnKey> keys, const auto& bodies) {
    for (std::size_t i = 0; i < keys.size(); ++i) {
      const Lowered& l = bodies[i];
      if (l.error) errors.push_back(*l.error);
      if (!l.body) continue;
      if (l.unreachable_immediate) unreachable_immediate.insert(keys[i].fn);
      use_entity(ir::raw(keys[i].fn), false);
      for (const auto& ref : references(l.body->f)) use_entity(ir::raw(ref.entity));
      for (const L2Body& piece : l.piece_bodies)
        for (const auto& ref : references(piece.f)) use_entity(ir::raw(ref.entity));
    }
  };
  {
    const auto ls = co_await cx.par_map<Lower>(fns);
    collect_lowered(fns, ls);
  }

  // Variables: their initial bytes, by what they hold ([basic.start.static]).
  std::vector<aarch64::DataDef> data;
  auto [shapes, shape_index] = co_await cx.par_fetch(engine::q<UnitShapes>{id}, engine::q<UnitShapeIndex>{id});
  // One layout for every variable, which keeps its class layouts between them (#938).
  QueryLayout layout(cx, shapes, shape_index, target, compatibility);
  // A coalesced variable whose name holds a class value that would make it hidden (a parameter
  // object, or a specialization's static member) is left out. Every unit that refers to it
  // emits it, so only a reference from this unit is refused, after the walk below.
  std::set<std::uint32_t> withheld;
  const sema::Types types(in, target);
  for (const Variable& v : tu.variables) {
    if (const auto found = by_id.find(ir::raw(v.entity));
        v.coalesced && found != by_id.end() && found->second->unsupported_class_parameter_signature) {
      withheld.insert(ir::raw(v.entity));
      continue;
    }
    // N3096 §6.2.5 and [basic.type.qualifier]. Follow array elements,
    // never pointees. Use the same placement rule as for a scalar element.
    const auto type = types.canonical(v.type);
    const bool is_const = sema::Types::is_const(types.innermost_array_element(type));
    // One initialized or destroyed by code is weak only under a guard.
    const bool weak = v.explicit_weak || (v.coalesced && (!v.dynamic || v.guarded));
    // Weak Mach-O definitions coalesce in content sections (#124).
    const bool allow_bss = !macho || !weak;
    auto b = initial_bytes(in, layout, v.type, v.init, allow_bss && !is_const);
    if (!b) {
      errors.push_back({v.at, std::format("{} is not supported yet", b.error())});
      continue;
    }
    if (!b->relocs.empty()) {
      const auto* world = universe().world_for(target);
      const auto* variable = world ? world->entities.find(v.entity) : nullptr;
      const auto* owner = variable && variable->scope != EntityId::none ? world->entities.find(variable->scope) : nullptr;
      const bool shared_storage = variable && variable->linkage != ast::Linkage::internal &&
          (v.inline_definition || variable->templ != EntityId::none || (owner && owner->kind == sema::EntityKind::class_ &&
                                                               owner->templ != EntityId::none));
      if (shared_storage && std::ranges::any_of(b->relocs, [&](const aarch64::DataReloc& relocation) {
            const auto* entity = world->entities.find(relocation.target);
            return entity && entity->kind == sema::EntityKind::template_parameter_object;
          })) {
        errors.push_back({v.at, "shared native storage initialized with a template parameter object address is not supported yet"});
        continue;
      }
    }
    bool zero = b->relocs.empty() && std::ranges::all_of(b->bytes, [](std::uint8_t x) { return x == 0; });
    for (aarch64::DataReloc& r : b->relocs)
      if (!r.function_target)
        if (const auto target_ent = by_id.find(ir::raw(r.target)); target_ent != by_id.end() && target_ent->second->is_function)
          r.function_target = true;
    // System V AMD64 psABI §3.1.2. The minimum is for the variable,
    // not the array type or array members of a containing object.
    const auto storage = layout.type(v.type);
    auto var_align = std::max<std::uint32_t>(storage.align, v.align);
    if (arch == obj::target::x86_64_linux && storage.size >= 16 && types.is_array(type))
      var_align = std::max<std::uint32_t>(var_align, 16);
    aarch64::DataDef d{v.entity, aarch64::DataKind::data, std::move(b->bytes), 0, var_align, std::move(b->relocs)};
    d.weak = weak;
    if (is_const && !v.dynamic && !layout.contains_mutable_field(v.type))
      d.kind = d.relocs.empty() ? aarch64::DataKind::rodata : aarch64::DataKind::data_const;
    else if (zero && allow_bss) {
      d.kind = aarch64::DataKind::bss;
      d.size = storage.size;
      // Release any materialized all-zero initializer before retaining d.
      std::vector<std::uint8_t>{}.swap(d.bytes);
    }
    data.push_back(std::move(d));
  }

  std::vector<aarch64::Symbol> symbols;
  std::map<EntityId, std::uint32_t> init_priorities;
  // The pointers to the initialization functions that startup calls before `main`, in order.
  for (std::size_t i = 0; i < tu.init_functions.size(); ++i) {
    const auto& [fn, slot, priority] = tu.init_functions[i];
    data.push_back({slot, aarch64::DataKind::init_func, std::vector<std::uint8_t>(target.pointer_size, 0), 0,
                    target.pointer_align, {{0, fn, 0, true}}});
    init_priorities[slot] = priority;
    symbols.push_back({slot, std::format("l_.init_func.{}", i), obj::binding::local});
  }

  // Tables and data can also reference definitions. Process these roots before lowering any
  // deferred definitions, since each newly lowered body can reference another one.
  if (const auto& table = tu.owned_virtual_table) {
    use_entity(ir::raw(table->entity));
    for (EntityId slot : table->slots) use_entity(ir::raw(slot));
  }
  for (const DynamicTable& table : tu.dynamic_tables) {
    use_entity(ir::raw(table.entity));
    for (EntityId slot : table.slots)
      if (slot != EntityId::none) use_entity(ir::raw(slot));
  }
  // A compound type's descriptor is emitted wherever `typeid` names it, and so are those it names.
  for (const Entity& e : tu.entities)
    if (e.special == Special::type_info && e.scope == EntityId::none) use_entity(ir::raw(e.id));
  for (const aarch64::DataDef& d : data) {
    use_entity(ir::raw(d.entity));
    for (const aarch64::DataReloc& r : d.relocs) use_entity(ir::raw(r.target));
  }
  while (!pending.empty()) {
    auto batch = std::exchange(pending, {});
    const auto ls = co_await cx.par_map<Lower>(batch);
    collect_lowered(batch, ls);
  }

  // Restore definition order for code and constant objects after the reference walk.
  std::vector<const FunctionDef*> definitions;
  fns.clear();
  for (const FunctionDef& f : tu.functions) {
    if (deferred.contains(ir::raw(f.entity)) && !used.contains(ir::raw(f.entity))) {
      if (f.emit_if_referenced) out.omitted_immediate_functions.insert(f.entity);
      continue;
    }
    fns.push_back({id, f.entity});
    definitions.push_back(&f);
  }
  std::vector<ConstantObjectUse> objects;
  std::vector<RuntimeUse> runtime;
  auto use = [&](std::span<const ConstantObjectUse> uses) {
    for (const ConstantObjectUse& u : uses)
      if (!std::ranges::contains(objects, u.object, &ConstantObjectUse::object)) objects.push_back(u);
  };
  // A coroutine's resume and destroy functions follow it, with local symbols named after its own
  // (#318).
  std::vector<EntityId> code_entities;  // by `fns`: the entity whose symbol names the code
  std::set<EntityId> coroutines;
  {
    const auto ls = co_await cx.par_map<Lower>(fns);  // all hits
    std::vector<FnKey> with_pieces;
    std::vector<const FunctionDef*> piece_definitions;
    for (std::size_t i = 0; i < fns.size(); ++i) {
      const Lowered& l = ls[i];
      with_pieces.push_back(fns[i]);
      piece_definitions.push_back(definitions[i]);
      code_entities.push_back(fns[i].fn);
      if (!l.body) continue;
      use(l.objects);
      for (const RuntimeUse& r : l.runtime)
        if (!std::ranges::contains(runtime, r.entity, &RuntimeUse::entity)) runtime.push_back(r);
      if (!l.pieces.empty()) coroutines.insert(fns[i].fn);
      for (std::size_t p = 0; p < l.pieces.size(); ++p) {
        with_pieces.push_back({id, fns[i].fn, std::uint8_t(p + 1)});
        piece_definitions.push_back(definitions[i]);
        code_entities.push_back(l.pieces[p]);
      }
    }
    fns = std::move(with_pieces);
    definitions = std::move(piece_definitions);
  }
  for (const RuntimeUse& r : runtime)
    symbols.push_back({r.entity, std::format("{}{}", macho ? "_" : "", ir::name_of(r.function)), obj::binding::global});
  use(layout.objects());

  // Emit the constant objects referenced by functions and variables. A descriptor's
  // initializer can add the string objects to which its pointer fields refer.
  std::uint32_t n = 0, descriptors = 0;
  for (std::size_t i = 0; i < objects.size(); ++i) {
    const auto [object, entity] = objects[i];
    if (in.values.is<ast::VAggregate>(object)) {
      const auto type = in.values.get<ast::VAggregate>(object).type;
      auto bytes = initial_bytes(in, layout, type, object);
      if (!bytes) {
        errors.push_back({std::nullopt, std::format("source location descriptor: {}", bytes.error())});
        continue;
      }
      data.push_back({entity, aarch64::DataKind::data_const, std::move(bytes->bytes), 0,
                      layout.type(type).align, std::move(bytes->relocs)});
      symbols.push_back({entity, std::format(".L.source_location.{}", descriptors++), obj::binding::local});
      use(layout.objects());
      continue;
    }
    auto str = universe().consts->string_object(object);
    if (!str) {
      errors.push_back({std::nullopt, "an address constant whose object is not a string literal"});
      continue;
    }
    const ast::BuiltinLayout layout = target[str->element];
    std::vector<std::uint8_t> bytes;
    bytes.reserve(str->units.size() * layout.size);
    for (std::uint32_t unit : str->units) {
      // Both targets store the least-significant byte first.
      for (std::uint8_t i = 0; i < layout.size; ++i, unit >>= 8)
        bytes.push_back(std::uint8_t(unit));
    }
    // The cstring section is reserved for strings with one-byte code units.
    auto kind = layout.size == 1 ? aarch64::DataKind::cstring : aarch64::DataKind::rodata;
    data.push_back({entity, kind, std::move(bytes), 0, layout.align, {}});
    symbols.push_back({entity, std::format("{}.str.{}", macho ? "l_" : ".L", n++), obj::binding::local});
  }

  // A compound type's descriptor (`sema::compound_type_info_entity`): its layout from its type.
  const auto compound_type_info_of = [&](const Entity& e) -> std::expected<CompoundTypeInfo, std::string> {
    const ast::QualType type = e.template_args.front().type;
    auto encoding = mangled_type(in, type, names, compatibility, target);
    if (!encoding) return std::unexpected(encoding.error());
    CompoundTypeInfo info{.entity = e.id, .encoding = std::move(*encoding), .local = e.has_local_binding()};
    const ast::QualType c = in.types.canon(type);
    // A `__pbase_type_info`'s `__flags` (§2.9.5): the pointee's qualifiers, and `__noexcept_mask`
    // for a noexcept function, whose descriptor without it is the pointee.
    const auto pointee = [&](ast::QualType t) -> std::expected<void, std::string> {
      t = in.canonical(t);
      auto pointee_encoding = mangled_type(in, ast::without_cv(t), names, compatibility, target);
      if (!pointee_encoding) return std::unexpected(pointee_encoding.error());
      info.pbase = true;
      info.flags = std::uint32_t(std::to_underlying(ast::cv_of(t)));
      if (pointee_encoding->starts_with("Do")) {
        info.flags |= 0x40;
        pointee_encoding->erase(0, 2);
      }
      info.pointee = std::move(*pointee_encoding);
      return {};
    };
    if (in.types.is<ast::TEnum>(c)) {
      info.runtime_class = "_ZTVN10__cxxabiv116__enum_type_infoE";
    } else if (in.types.is<ast::TArray>(c)) {
      info.runtime_class = "_ZTVN10__cxxabiv117__array_type_infoE";
    } else if (in.types.is<ast::TFunction>(c)) {
      info.runtime_class = "_ZTVN10__cxxabiv120__function_type_infoE";
    } else if (in.types.is<ast::TPointer>(c)) {
      info.runtime_class = "_ZTVN10__cxxabiv119__pointer_type_infoE";
      if (auto done = pointee(in.types.get<ast::TPointer>(c).pointee); !done) return std::unexpected(done.error());
    } else if (in.types.is<ast::TMemberPtr>(c)) {
      info.runtime_class = "_ZTVN10__cxxabiv129__pointer_to_member_type_infoE";
      const auto member = in.types.get<ast::TMemberPtr>(c);
      if (auto done = pointee(member.member); !done) return std::unexpected(done.error());
      auto context = mangled_type(in, in.canonical(member.cls), names, compatibility, target);
      if (!context) return std::unexpected(context.error());
      info.context = std::move(*context);
    } else {
      return std::unexpected("a type without a descriptor");
    }
    return info;
  };
  std::optional<VirtualTable> virtual_table;
  std::vector<KeylessTypeInfo> keyless_type_info;
  std::vector<DynamicTableOut> dynamic_tables;
  std::vector<CompoundTypeInfo> compound_type_info;
  std::vector<const Entity*> locals;  // named after their functions, below
  std::map<std::uint32_t, std::string> mangled;  // by function entity
  std::map<EntityId, std::string> base_object_names;
  std::map<std::string_view, bool> asm_names;
  for (const AsmHiddenSymbol& directive : tu.asm_hidden_symbols) asm_names.try_emplace(directive.name, false);
  std::vector<EntityId> asm_hidden;
  std::set<EntityId> template_parameter_objects;
  std::vector<const Entity*> adjusting_entries;  // named after their targets, below
  std::vector<const Entity*> atexit_wrappers;    // named after their destructors, below
  for (const Entity& e : tu.entities) {
    if (!used.contains(ir::raw(e.id))) continue;
    if (e.special == Special::this_adjusting_entry) {
      adjusting_entries.push_back(&e);
      continue;
    }
    if (e.special == Special::wasm_atexit_wrapper) {
      atexit_wrappers.push_back(&e);
      continue;
    }
    if (e.unsupported_class_parameter_signature) {
      errors.push_back({e.at, "native symbols with class-valued template arguments require default-visible signature and argument types"});
      continue;
    }
    if (e.local_function != EntityId::none || e.guarded_variable != EntityId::none) {
      locals.push_back(&e);
      continue;
    }
    if (e.special == Special::type_info && e.scope == EntityId::none) {
      auto info = compound_type_info_of(e);
      if (!info) {
        errors.push_back({e.at, std::format("the RTTI object's type name: {} is not supported yet", info.error())});
        continue;
      }
      symbols.push_back({e.id, std::format("{}_ZTI{}", macho ? "_" : "", info->encoding),
                         info->local ? obj::binding::local : obj::binding::global});
      compound_type_info.push_back(std::move(*info));
      continue;
    }
    if (e.special == Special::virtual_table || e.special == Special::type_info) {
      auto encoding = mangled_type(in, in.intern_type(ast::TClass{e.scope}), names, compatibility, target);
      const bool table = e.special == Special::virtual_table;
      if (!encoding) {
        errors.push_back({e.at, std::format("the {} type name: {} is not supported yet",
                                            table ? "virtual table's" : "RTTI object's", encoding.error())});
        continue;
      }
      symbols.push_back({e.id, std::format("{}{}{}", macho ? "_" : "", table ? "_ZTV" : "_ZTI", *encoding),
                         e.has_local_binding() ? obj::binding::local : obj::binding::global});
      if (const auto& owned = tu.owned_virtual_table; table && owned && owned->entity == e.id) {
        std::optional<std::string> base;
        if (emit_table_type_info && owned->primary_base != EntityId::none) {
          auto base_encoding = mangled_type(in, in.intern_type(ast::TClass{owned->primary_base}), names, compatibility, target);
          if (!base_encoding) {
            errors.push_back({e.at, std::format("the virtual table's base type name: {} is not supported yet",
                                                base_encoding.error())});
            continue;
          }
          base = std::move(*base_encoding);
        }
        virtual_table = VirtualTable{e.id, std::move(*encoding), owned->slots, std::move(base),
                                     owned->peer_base_rtti, emit_table_type_info};
      }
      if (const auto dynamic = std::ranges::find(tu.dynamic_tables, e.id, &DynamicTable::entity);
          dynamic != tu.dynamic_tables.end() && table != dynamic->rtti_only) {
        std::optional<std::string> base;
        std::vector<std::pair<std::string, std::int64_t>> vmi_bases;
        bool named_bases = true;
        const auto base_name = [&](EntityId cls) -> std::optional<std::string> {
          auto base_encoding = mangled_type(in, in.intern_type(ast::TClass{cls}), names, compatibility, target);
          if (base_encoding) return std::move(*base_encoding);
          errors.push_back({e.at, std::format("the virtual table's base type name: {} is not supported yet",
                                              base_encoding.error())});
          named_bases = false;
          return std::nullopt;
        };
        if (dynamic->base != EntityId::none) base = base_name(dynamic->base);
        for (const auto& [cls, offset_flags] : dynamic->vmi_bases)
          if (auto name = base_name(cls)) vmi_bases.emplace_back(std::move(*name), offset_flags);
        if (!named_bases) continue;
        const bool local = e.has_local_binding();
        dynamic_tables.push_back({e.id, *encoding, dynamic->slots, std::move(base), dynamic->weak && !local,
                                  emit_table_type_info, dynamic->rtti_only, dynamic->secondaries, dynamic->vmi,
                                  dynamic->vmi_flags, std::move(vmi_bases), dynamic->offsets,
                                  dynamic->secondary_offsets, dynamic->construction_groups});
        dynamic_tables.back().local = local;
        for (const ConstructionGroup& group : dynamic->construction_groups)
          if (auto name = base_name(group.base)) dynamic_tables.back().construction_bases.push_back(std::move(*name));
        if (dynamic_tables.back().construction_bases.size() != dynamic->construction_groups.size()) continue;
        dynamic_tables.back().vtt = dynamic->vtt;
      }
      if (!table && tu.keyless_type_info.contains(e.id)) keyless_type_info.push_back({e.id, std::move(*encoding)});
      continue;
    }
    if (e.special == Special::vtt) {
      auto encoding = mangled_type(in, in.intern_type(ast::TClass{e.scope}), names, compatibility, target);
      if (!encoding) {
        errors.push_back({e.at, std::format("the VTT's type name: {} is not supported yet", encoding.error())});
        continue;
      }
      symbols.push_back({e.id, std::format("{}_ZTT{}", macho ? "_" : "", *encoding), obj::binding::global});
      continue;
    }
    if (e.special == Special::template_parameter_object) {
      auto name = mangled_template_parameter_object(in, e.template_args.front(), names, compatibility, target);
      if (!name) errors.push_back({e.at, std::format("the template parameter object name: {}", name.error())});
      else {
        symbols.push_back({e.id, macho ? "_" + *name : std::move(*name), obj::binding::global});
        template_parameter_objects.insert(e.id);
      }
      continue;
    }
    // Calls still name the complete-object entry. An eligible definition also emits C2 or D2
    // for a caller constructing or destroying a base subobject (Itanium ABI §5.1.4.3, §5.2.5).
    // An inheriting constructor's is `CI1 <base type>` (Itanium C++ ABI §5.1.4.3).
    const bool inheriting = e.inherited_base != EntityId::none;
    const std::string_view entry = e.special == Special::constructor ? (inheriting ? "CI1" : "C1") :
                                   e.special == Special::destructor ? "D1" :
                                   e.special == Special::base_object_destructor ? "D2" :
                                   e.special == Special::base_object_constructor ? (inheriting ? "CI2" : "C2") :
                                   e.special == Special::deleting_destructor ? "D0" : std::string_view(e.name);
    auto name = encode_symbol(e, entry);
    if (!name) {
      errors.push_back({e.at, std::format("the name of '{}': {} is not supported yet", e.name, name.error())});
      continue;
    }
    if (e.local_parameter_binding && !std::ranges::contains(tu.functions, e.id, &FunctionDef::entity)) {
      errors.push_back({e.at, std::format("function '{}' names a translation-unit-local type in a parameter "
                                         "and must be defined in this translation unit", e.name)});
      continue;
    }
    mangled.emplace(ir::raw(e.id), *name);  // before an asm label: what its statics' names begin with
    if (!e.asm_label.empty()) name = e.asm_label;
    obj::binding binding = obj::binding::global;
    if (e.has_local_binding()) binding = obj::binding::local;
    else if (e.hidden) binding = obj::binding::hidden;
    if (target.supports(ast::NativeOperation::namespace_hidden_asm) &&
        e.special == Special::none && binding != obj::binding::local) {
      if (auto directive = asm_names.find(*name); directive != asm_names.end()) {
        directive->second = true;
        asm_hidden.push_back(e.id);
      }
    }
    if (tu.base_object_variants.contains(e.id)) {
      auto base_name = encode_symbol(e, e.special == Special::constructor ? (inheriting ? "CI2" : "C2") : "D2");
      if (!base_name) {
        errors.push_back({e.at, std::format("the base-object name of '{}': {} is not supported yet", e.name, base_name.error())});
        continue;
      }
      base_object_names.emplace(e.id, std::move(*base_name));
    }
    symbols.push_back({e.id, std::move(*name), binding, e.weak_reference});
  }
  // Itanium C++ ABI §5.1.4.2: `_ZThn<offset>_`, or `_ZTv<offset>_n<vcall offset>_` for a
  // virtual one (#1780), and the target's encoding, of its C++ name.
  for (const Entity* e : adjusting_entries) {
    const auto target = mangled.find(ir::raw(e->scope));
    const auto at = target == mangled.end() ? std::string::npos : target->second.find("_Z");
    if (at == std::string::npos || e->this_adjustment > 0 || (e->this_adjustment == 0 && e->vcall_offset == 0)) {
      errors.push_back({e->at, std::format("the this-adjusting entry of '{}' is not supported yet", e->name)});
      continue;
    }
    const auto target_entity = std::ranges::find(tu.entities, e->scope, &Entity::id);
    const bool hidden = target_entity != tu.entities.end() && target_entity->hidden;
    const std::string offset = e->this_adjustment == 0 ? "0" : std::format("n{}", -e->this_adjustment);
    const std::string call_offset = e->vcall_offset == 0 ? std::format("h{}_", offset)
                                                          : std::format("v{}_n{}_", offset, e->vcall_offset);
    symbols.push_back({e->id, std::format("{}_ZT{}{}", target->second.substr(0, at), call_offset, target->second.substr(at + 2)),
                       hidden ? obj::binding::hidden : obj::binding::global});
  }
  for (const Entity* e : atexit_wrappers) {
    const auto target = mangled.find(ir::raw(e->scope));
    if (target == mangled.end()) {
      errors.push_back({e->at, "the WebAssembly atexit destructor wrapper has no target destructor symbol"});
      continue;
    }
    symbols.push_back({e->id, std::format("__cxx_atexit_dtor.{}", target->second), obj::binding::local});
  }
  for (const AsmHiddenSymbol& directive : tu.asm_hidden_symbols)
    if (!asm_names.at(directive.name))
      errors.push_back({directive.at, std::format("the .hidden directive requires an emitted or referenced "
                                                  "ordinary ELF symbol named '{}'", directive.name)});
  // A static local and its guard: `_ZZ <encoding> E <name> [_<n>]` and `_ZGV` before it, the
  // function's own <encoding> taken from its symbol (Itanium C++ ABI §5.1.6, §5.1.4.6).
  const std::string_view object_prefix = macho ? "_" : "";
  const auto encoding_of = [&](std::string_view symbol) {
    symbol.remove_prefix(object_prefix.size());
    return symbol.starts_with("_Z") ? std::string(symbol.substr(2)) : std::format("{}{}", symbol.size(), symbol);
  };
  // An explicit assembler label can spell a generated C static local,
  // including the private storage for a block compound literal.
  std::set<std::string_view> raw_labels;
  if (!locals.empty() && tu.has_raw_linkage_names)
    for (const auto& entity : tu.entities)
      if (!entity.asm_label.empty()) raw_labels.emplace(entity.asm_label);
  for (const Entity* e : locals) {
    // A variable's guard: `_ZGV <encoding>`, with the variable's binding (Itanium C++ ABI §5.1.4.6).
    if (e->guarded_variable != EntityId::none) {
      const auto v = mangled.find(ir::raw(e->guarded_variable));
      const auto variable = std::ranges::find(tu.entities, e->guarded_variable, &Entity::id);
      if (v == mangled.end() || variable == tu.entities.end()) {
        errors.push_back({e->at, std::format("the guard of '{}': the variable has no symbol", e->name)});
        continue;
      }
      symbols.push_back({e->id, std::format("{}_ZGV{}", object_prefix, encoding_of(v->second)),
                         variable->hidden ? obj::binding::hidden : obj::binding::global});
      continue;
    }
    auto f = mangled.find(ir::raw(e->local_function));
    if (f == mangled.end()) {
      errors.push_back({e->at, std::format("the name of the static local '{}': its function has no symbol", e->name)});
      continue;
    }
    if (e->lang == ast::LangLinkage::c) {
      // A nested C declaration can hide a static of the same name (N3096 §6.2.1).
      auto name = std::format("{}.{}", f->second, e->name);
      if (e->discriminator) name += std::format(".{}", e->discriminator);
      while (raw_labels.contains(name)) name += '.';
      symbols.push_back({e->id, std::move(name), obj::binding::local});
      continue;
    }
    const std::string encoding = encoding_of(f->second);
    std::uint32_t k = e->discriminator;
    std::string disc = k == 0 ? "" : k <= 10 ? std::format("_{}", k - 1) : std::format("__{}_", k - 1);
    // An inline function's are shared with every unit that defines it (`front`'s `vague_linkage`).
    const auto binding = e->has_local_binding() ? obj::binding::local : e->hidden ? obj::binding::hidden : obj::binding::global;
    symbols.push_back({e->id, std::format("{}{}{}E{}{}{}", object_prefix, e->guard ? "_ZGVZ" : "_ZZ",
                                         encoding, e->name.size(), e->name, disc),
                       binding});
  }
  for (std::size_t i = 0; i < fns.size(); ++i) {
    if (fns[i].piece == 0) continue;
    const auto named = std::ranges::find(symbols, fns[i].fn, &aarch64::Symbol::entity);
    if (named == symbols.end()) continue;  // its function's name was refused above
    symbols.push_back({code_entities[i], named->name + (fns[i].piece == 1 ? ".resume" : ".destroy"),
                       obj::binding::local});
  }
  if (tu.owned_virtual_table && !virtual_table && errors.empty())
    errors.push_back({std::nullopt, "the owned virtual table has no symbol name"});
  if (!errors.empty()) co_return co_await locate_errors(cx, id, std::move(out));

  // Code: codegen(F) for every function, in definition order.
  auto ms = co_await cx.par_map<Codegen>(fns | std::views::transform([&](FnKey fn) {
    return Codegen::Key{fn, k.optimization, k.tuning};
  }));
  for (std::size_t i = 0; i < fns.size(); ++i) {
    if (ms[i].get().machine.ok()) continue;
    const auto& def = *definitions[i];
    errors.push_back({ast::Loc{def.item, def.body_offset}, "codegen: " + ms[i].get().machine.error});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  // How a Linux frame meets an exception no landing pad takes (#1991, #1931,
  // aarch64::FrameUnwind): it lets it through when the definition was certified or irgen gave it
  // pads for every pending object; a noexcept function terminates it ([except.spec]); any other
  // frame is left undescribed, so the exception terminates there too. Without exceptions, every
  // AArch64 Linux frame lets it through, and an x86-64 Linux frame is described only if certified.
  const bool exceptions = !config || config->exceptions_enabled;
  std::vector<aarch64::FrameUnwind> unwinds(fns.size(), aarch64::FrameUnwind::through);
  if (arch == obj::target::x86_64_linux && !exceptions)
    for (std::size_t i = 0; i < fns.size(); ++i)
      if (definitions[i]->unwind == UnwindEligibility::none) unwinds[i] = aarch64::FrameUnwind::undescribed;
  if ((arch == obj::target::aarch64_linux || arch == obj::target::x86_64_linux) && exceptions) {
    const auto irs = co_await cx.par_map<FunctionIr>(fns | std::views::transform([&](FnKey fn) {
      return FnKey{fn.tu, fn.fn};
    }));
    for (std::size_t i = 0; i < fns.size(); ++i) {
      // The entity's record has a destructor's implicit exception specification too.
      const auto entity = by_id.find(ir::raw(definitions[i]->entity));
      const bool nonthrowing = irs[i].get().terminates || (entity != by_id.end() && entity->second->nonthrowing);
      unwinds[i] = definitions[i]->unwind != UnwindEligibility::none || irs[i].get().unwinds
                       ? aarch64::FrameUnwind::through
                       : nonthrowing ? aarch64::FrameUnwind::terminates : aarch64::FrameUnwind::undescribed;
      // A noexcept function with try blocks has pads for their calls only; an exception from
      // any other terminates (#2184).
      if (irs[i].get().unwinds && irs[i].get().terminates) unwinds[i] = aarch64::FrameUnwind::terminates;
      // No exception arises in an x86-64 frame whose body neither calls a function that may throw
      // nor throws, so it needs no terminating LSDA, nor the personality routine one names.
      if (arch == obj::target::x86_64_linux && unwinds[i] == aarch64::FrameUnwind::terminates &&
          !irs[i].get().throws)
        unwinds[i] = aarch64::FrameUnwind::through;
      // An exception does not leave a coroutine's frames yet (#318, slice 6): it terminates.
      if (coroutines.contains(fns[i].fn) && irs[i].get().throws) unwinds[i] = aarch64::FrameUnwind::terminates;
    }
  }
  // An arm64 Darwin frame irgen gave pads for every pending object lets an exception through
  // where no pad takes it, as a certified cleanup-free one does: it gets an FDE when it makes
  // calls (#1930). Any other frame has none, so an exception terminates there, a noexcept
  // function's included ([except.spec]/5). A noexcept function with try blocks has pads for their
  // calls only, and its LSDA no rows for the others, so an exception from them terminates.
  std::vector<bool> darwin_through(fns.size(), false);
  if (arch == obj::target::aarch64_macos && exceptions) {
    // A coroutine's resume and destroy functions share its FunctionIr.
    const auto irs = co_await cx.par_map<FunctionIr>(fns | std::views::transform([&](FnKey fn) {
      return FnKey{fn.tu, fn.fn};
    }));
    for (std::size_t i = 0; i < fns.size(); ++i) {
      darwin_through[i] = irs[i].get().unwinds && !irs[i].get().terminates;
      if (irs[i].get().unwinds && irs[i].get().terminates) unwinds[i] = aarch64::FrameUnwind::terminates;
    }
  }
  const auto weak_definition = [&](const FunctionDef& def, FnKey key) {
    if (key.piece != 0) return false;  // a coroutine's local resume or destroy function
    if (def.coalesced || def.explicit_weak) return true;
    if (!unreachable_immediate.contains(def.entity) || def.decl.contracts != ast::NodeId::none ||
        in.seqs.size(def.decl.annotations) != 0)
      return false;
    // Different units can retain the same implicit immediate specialization. Coalesce only its
    // synthesized unreachable definition, keeping source linkage, visibility, and named labels.
    const auto found = by_id.find(ir::raw(def.entity));
    return found != by_id.end() && found->second->linkage == ast::Linkage::external &&
           !found->second->has_local_binding() && found->second->asm_label.empty();
  };
  auto o = [&] {
    if (target_is_linux) {
      std::vector<LinuxFunction> code;
      for (std::size_t i = 0; i < fns.size(); ++i) {
        const auto& def = *definitions[i];
        const bool own = fns[i].piece == 0;
        const auto base_name = base_object_names.find(def.entity);
        const std::string_view name = !own || base_name == base_object_names.end() ? std::string_view{} : base_name->second;
        const bool catch_int = own && def.unwind == UnwindEligibility::hosted_catch && def.hosted_catch->int_binding.has_value();
        code.push_back({code_entities[i], &*ms[i].get().machine.linux_code, weak_definition(def, fns[i]),
                        unwinds[i], name, catch_int});
      }
      return assemble_linux(tu.name, code, data, symbols, virtual_table, keyless_type_info, asm_hidden, dynamic_tables,
                            compound_type_info,
                            template_parameter_objects);
    }
    if (obj::is_wasm(arch)) {
      std::vector<wasm::CompiledFunction> code;
      code.reserve(fns.size());
      for (std::size_t i = 0; i < fns.size(); ++i) {
        const auto& def = *definitions[i];
        const bool own = fns[i].piece == 0;
        wasm::CompiledFunction cf;
        cf.entity = code_entities[i];
        cf.code = *ms[i].get().machine.wasm_code;
        cf.weak = weak_definition(def, fns[i]);
        if (own) {
          if (const auto base_name = base_object_names.find(def.entity); base_name != base_object_names.end())
            cf.aliases.push_back(base_name->second);
          if (def.entity == tu.main && cf.code.signature.params.empty()) {
            const auto fe = by_id.find(ir::raw(def.entity));
            if (fe == by_id.end() || fe->second->asm_label.empty()) {
              cf.aliases.push_back("__main_void");
              cf.main_argc_argv_wrapper = true;
            }
          }
        }
        code.push_back(std::move(cf));
      }
      return assemble_wasm(tu.name, arch, target, in, layout, shapes, shape_index, tu, by_id, code, data,
                           init_priorities, symbols, virtual_table, keyless_type_info, asm_hidden, dynamic_tables,
                           compound_type_info, template_parameter_objects);
    }
    std::vector<aarch64::CompiledFunction> code;
    for (std::size_t i = 0; i < fns.size(); ++i) {
      const auto& def = *definitions[i];
      const bool own = fns[i].piece == 0;
      code.push_back({.entity = code_entities[i], .code = *ms[i].get().machine.code,
                      .cleanup_free_unwind = (own && (def.unwind == UnwindEligibility::cleanup_free ||
                                                      def.unwind == UnwindEligibility::cleanup_free_with_throw)) ||
                                             (darwin_through[i] && !ms[i].get().machine.code->calls.empty()),
                      .weak = weak_definition(def, fns[i]), .unwind = unwinds[i],
                      .catch_int = own && def.unwind == UnwindEligibility::hosted_catch &&
                                   def.hosted_catch->int_binding.has_value()});
    }
    auto o = aarch64::assemble(tu.name, code, data, symbols, arch);
    if (!o) return o;
    // A namespace-scope `.hidden` directive changes only visibility, as assemble_linux's on x86-64.
    for (EntityId e : asm_hidden) {
      const auto named = std::ranges::find(symbols, e, &aarch64::Symbol::entity);
      if (named == symbols.end()) continue;
      for (obj::symbol& s : o->symbols)
        if (s.name_view() == named->name) s.bind = obj::binding::hidden;
    }
    // The base-object entries share their complete-object definitions' code (Itanium C++ ABI
    // §5.1.4.3): a second name at the same place.
    for (const auto& [entity, base_name] : base_object_names) {
      const auto named = std::ranges::find(symbols, entity, &aarch64::Symbol::entity);
      const auto complete = named == symbols.end() ? o->symbols.end() :
          std::ranges::find_if(o->symbols, [&](const obj::symbol& s) { return s.defined() && s.name_view() == named->name; });
      if (complete == o->symbols.end()) continue;
      obj::symbol alias = *complete;
      alias.name = base_name;
      o->add_symbol(std::move(alias));
    }
    if (!virtual_table && dynamic_tables.empty() && compound_type_info.empty()) return o;
    // The table and its slots by name: the code may or may not have referred to them.
    auto symbol = [&](EntityId e) -> std::expected<std::uint32_t, aarch64::CodegenError> {
      const auto named = std::ranges::find(symbols, e, &aarch64::Symbol::entity);
      if (named == symbols.end())
        return std::unexpected(aarch64::CodegenError{e, std::format("@{} has no symbol name", ir::raw(e))});
      for (std::uint32_t i = 0; i < o->symbols.size(); ++i)
        if (o->symbols[i].name_view() == named->name) return i;
      return o->reference(named->name);
    };
    if (virtual_table) {
      const auto table = symbol(virtual_table->entity);
      if (!table) return std::expected<obj::object, aarch64::CodegenError>(std::unexpected(table.error()));
      std::vector<std::uint32_t> slots;
      for (EntityId slot : virtual_table->slots) {
        const auto s = symbol(slot);
        if (!s) return std::expected<obj::object, aarch64::CodegenError>(std::unexpected(s.error()));
        slots.push_back(*s);
      }
      emit_virtual_table(*o, *virtual_table, *table, slots);
    }
    std::map<std::string, std::uint32_t> descriptors;
    for (const auto& dynamic : dynamic_tables) {
      const auto table = symbol(dynamic.entity);
      if (!table) return std::expected<obj::object, aarch64::CodegenError>(std::unexpected(table.error()));
      std::vector<std::uint32_t> slots;
      for (EntityId slot : dynamic.slots) {
        if (slot == EntityId::none) {
          slots.push_back(null_slot);
          continue;
        }
        const auto s = symbol(slot);
        if (!s) return std::expected<obj::object, aarch64::CodegenError>(std::unexpected(s.error()));
        slots.push_back(*s);
      }
      emit_dynamic_table(*o, dynamic, *table, slots, descriptors);
    }
    for (const auto& info : compound_type_info) {
      const auto descriptor = symbol(info.entity);
      if (!descriptor) return std::expected<obj::object, aarch64::CodegenError>(std::unexpected(descriptor.error()));
      emit_compound_type_info(*o, info, *descriptor);
    }
    return o;
  }();
  if (!o) {
    std::optional<ast::Loc> at;
    for (const FunctionDef& fn : tu.functions)
      if (fn.entity == o.error().entity) at = ast::Loc{fn.item, fn.body_offset};
    errors.push_back({at, "codegen: " + o.error().message});
    co_return co_await locate_errors(cx, id, std::move(out));
  }
  out.object = std::move(*o);
  out.symbols = std::move(symbols);
  co_return out;
}

std::expected<obj::object, std::vector<BackError>> compile(const TranslationUnit& tu, ast::Interners& in,
                                                           Constants& consts, const ast::Target& target) {
  UnitStore units;
  Universe u{&in, &consts, &target, nullptr, &units};
  Bind bind(u);
  engine::Db db;
  const obj::target arch = object_target(target);
  db.set<CostModelIn>(arch, {});
  db.set<OptCacheSnapshot>(arch, {});
  db.set<OptLevel>(arch, 0);
  db.set<TuSourceIn>(TuId{0}, {tu.name, std::nullopt, tu});
  const TuValue& v = db.get<Tu>(Tu::Key{TuId{0}});
  if (!v.object) return std::unexpected(v.errors);
  return *v.object;
}

}  // namespace ycxx::pipeline
