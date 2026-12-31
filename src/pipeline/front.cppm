// The front half of a translation unit's pipeline (#43, #63), as the engine query `TuFront`: the
// file's text as the engine's input, `pp` and the item splitter as engine queries, then the parser
// and sema (`item_sema`, `analyze_body`) through `parse::Program`, which plays the engine for them
// inside this one cell until contextual queries exist (#16). Its value is the diagnostics, located
// by byte offset, and the `TranslationUnit` the back half compiles; `tu_unit(TU)` projects the
// latter for the back half, so a front end that re-runs with the same definitions changes nothing
// behind it.
export module ycxx.pipeline:front;

import std;
import ycxx.ast;
import ycxx.diagnostics;
import ycxx.engine;
import ycxx.hash;
import ycxx.ir.lower;
import ycxx.obj;
import ycxx.pp;
import ycxx.items;
import ycxx.lex;
import ycxx.sema;
import ycxx.parse;
import :back;
import :diagnostic;
import :lines;
import :policy_registry;

export namespace ycxx::pipeline {

// A function body of the unit, for an editor's position requests (#170): its item, the
// declaration part's length (the body tree's item-relative offset) and its tree.
struct BodyAt {
  ast::ItemId item{};
  std::uint32_t offset = 0;
  ast::NodeId tree = ast::NodeId::none;
};

// The region as sema reads it (#947): its tokens without byte offsets, expansion sites,
// `space_before` flags or error details. Each token keeps its file for grouping a header's items.
// Source-location builtins also observe their presumed positions (#327).
struct PpTokens {
  using Key = pp::FileId;
  using Value = pp::Region;
  static engine::query_task<Value> run(engine::Ctx& cx, Key file);
  static engine::SourceSpan trace_span(const engine::Db& db, Key file) { return pp::file_span(db, file); }
};

// Whether the lexer or preprocessor reported an error in a unit's file: a cell of its own, so a
// diagnostic that only moved (its byte offset is part of it) leaves the analysis green.
struct LexErrors {
  using Key = pp::FileId;
  using Value = bool;
  static engine::query_task<Value> run(engine::Ctx& cx, Key file);
  static engine::SourceSpan trace_span(const engine::Db& db, Key file) { return pp::file_span(db, file); }
};

// Spelled while the Program's interners are available. Item-relative ranges stay reusable.
struct UnplacedNote {
  std::string text;
  std::optional<engine::DiagnosticRange> range;
  bool operator==(const UnplacedNote&) const = default;
};

struct SemaDiagnosticDetails {
  std::optional<engine::DiagnosticRange> range;
  std::vector<UnplacedNote> notes;
  std::optional<engine::DiagnosticInsertion> insertion;
  std::string code;
  std::string clause;
  std::string help{};
  bool operator==(const SemaDiagnosticDetails&) const = default;
};

// A sema diagnostic before `TuFront` places it in the source snapshot.
struct SemaMessage {
  bool error = true;
  std::string text;
  std::uint32_t token = 0;
  lex::Warning warning = lex::Warning::uncontrolled;
  SemaDiagnosticDetails details{};
};

struct ModuleArtifactDependency {
  std::string module;
  Fp128 declaration_fingerprint;
};

// The outer array suffix is lost in parameter adjustment (N3096
// §6.7.6.3/6). Keep its TU token indices outside the canonical signature.
struct PrototypeArraySite {
  ast::NameId function;
  std::uint32_t open, close;
  std::uint32_t bound_token;  // after qualifiers, at ] for an omitted bound
  std::optional<std::uint32_t> earlier_parameter;
};

struct EnumPrototypeTypeSite {
  ast::NameId function;
  std::uint32_t token;
  ast::QualType adjusted, visible;
};

// GNU prototype attribute names and written arguments in the TU's preprocessed region.
struct PrototypeAttributeSite {
  struct Format {
    std::uint32_t selector, string_index_token, first_to_check_token;
    std::uint32_t string_index, first_to_check;
  };
  ast::NameId function;
  std::uint32_t token;
  std::optional<Format> format{};
};

// The parser resolves both sites in the TU's preprocessed token stream.
// TuFront places them using the current snapshot, including macro sites.
struct SourceDeclarationReference {
  std::uint32_t use, declaration;
};

// C fixed enumerators have nominal enum type, but store values in
// the underlying integer representation. Keep the original initializer
// (none for an implicit successor) separate from both. All sites are TU tokens.
struct FixedEnumeratorSite {
  std::uint32_t tag, definition, token;
  ast::QualType type;
  ast::ConstId value, initializer;
};

// The analysis of a unit (#947, slice 0): what `TuFront` was, less placing messages in files.
struct SemaResult {
  std::vector<SemaMessage> messages;  // in order of position in the unit
  bool lex_errors = false;            // the preprocessor or lexer reported an error
  TranslationUnit unit;               // meaningful when there are no errors
  Shapes shapes;                      // its classes and enumerations, for `layout` (#115)
  std::vector<std::pair<EntityId, ast::Loc>> declared;
  std::vector<BodyAt> bodies;
  std::vector<PrototypeArraySite> prototype_arrays;
  std::vector<PrototypeAttributeSite> prototype_attributes;
  std::vector<SourceDeclarationReference> function_member_typedefs;
  std::vector<SourceDeclarationReference> record_parameter_typedefs;
  std::vector<SourceDeclarationReference> callback_parameter_typedefs;
  std::vector<SourceDeclarationReference> callback_parameters;
  std::vector<SourceDeclarationReference> parameter_struct_tags;
  std::vector<SourceDeclarationReference> result_struct_tags;
  std::vector<SourceDeclarationReference> local_record_typedefs;
  std::vector<SourceDeclarationReference> record_result_typedefs;
  std::vector<SourceDeclarationReference> enum_result_typedefs;
  std::vector<SourceDeclarationReference> enum_parameter_typedefs;
  std::vector<EnumPrototypeTypeSite> enum_prototype_types;
  std::vector<FixedEnumeratorSite> fixed_enumerators;
  std::vector<std::uint32_t> enum_definition_tokens;  // C source sites parallel to shapes.enums
  // Checked C declarations without a native entity, indexed by TU token.
  std::vector<std::pair<std::uint32_t, ast::NodeId>> static_assertions;
  // Use and declaration tokens survive interning of equal int values.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> assertion_enumerators;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> member_bound_enumerators;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> body_enumerators;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> member_record_types;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> enum_tag_uses;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> offset_designators;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> local_struct_tags;
  // Policy origins are item-relative tokens. CheckPolicies places them using current source.
  std::vector<PolicySite> policy_aliases;
  std::vector<PolicyAnnotationSite> policy_annotations;
  std::optional<std::vector<parse::Program::ModuleExport>> primary_module_exports;
  std::optional<std::vector<parse::Program::ModuleExport>> primary_module_bindings;
  bool primary_module_exports_cover_bindings = false;
  std::vector<std::string> module_dependencies;
  std::vector<ModuleArtifactDependency> primary_module_artifact_imports;
  std::vector<obj::module_declaration> module_requirements;
  bool has_errors() const {
    return lex_errors || std::ranges::any_of(messages, [](const SemaMessage& m) { return m.error; });
  }
};

struct FrontResult {
  std::vector<Message> messages;  // in order of position in the unit
  Shapes shapes;                  // its classes and enumerations, for `layout` (#115)
  // For an editor (#170), with errors or not: each entity's first declaration in the unit (its
  // declarator, else its item's start), in item order, and the analysed function bodies.
  std::vector<std::pair<EntityId, ast::Loc>> declared;
  std::vector<BodyAt> bodies;
  std::vector<SourceDeclarationReference> declaration_references;
  std::string source_declaration_trace;
  bool has_errors() const {
    return std::ranges::any_of(messages, [](const Message& m) { return m.error; });
  }
};

// Where in the source (#638): a unit's cells are its file (defined with the back end's cells).
engine::SourceSpan tu_span(const engine::Db& db, TuId tu);

// One translation unit from its source file (`TuSource::file`), analysed, from `PpTokens` and the
// items. Only units with a source-location builtin depend on presumed positions.
struct TuSema {
  using Key = TuId;
  using Value = SemaResult;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
  static engine::SourceSpan trace_span(const engine::Db& db, TuId tu) { return tu_span(db, tu); }
};

// An importer needs the provider's interface. Body edits with the same interface
// can leave this projection green while the provider's own object is rebuilt.
struct PrimaryModuleExports {
  using Key = TuId;
  using Value = std::optional<std::vector<parse::Program::ModuleExport>>;
  static engine::query_task<Value> run(engine::Ctx& cx, Key tu) {
    const auto& sema = co_await cx.fetch<TuSema>(tu);
    if (sema.has_errors()) co_return std::nullopt;
    co_return sema.primary_module_exports;
  }
};

// A same-module implementation sees the primary's supported module-linkage
// functions in addition to the declarations visible to outside importers.
struct PrimaryModuleBindings {
  using Key = TuId;
  using Value = PrimaryModuleExports::Value;
  static engine::query_task<Value> run(engine::Ctx& cx, Key tu) {
    const auto& sema = co_await cx.fetch<TuSema>(tu);
    if (sema.has_errors()) co_return std::nullopt;
    co_return sema.primary_module_bindings;
  }
};

// Groups' analyses kept between a unit's revisions (#947), the stand-in for #16's selection cells
// that `pp::Session::cache` is for regions: one cache per universe, which its owner forgets when
// the universe ends. How many groups a universe's units have analysed and reused, for tests.
void forget_group_cache(const Universe* u);
std::pair<std::uint64_t, std::uint64_t> group_cache_counts(const Universe* u);

// The unit's diagnostics placed in its files, with what an editor reads of its analysis.

struct TuFront {
  using Key = TuId;
  using Value = FrontResult;
  static engine::query_task<Value> run(engine::Ctx& cx, TuId tu);
  static engine::SourceSpan trace_span(const engine::Db& db, TuId tu) { return tu_span(db, tu); }
  static const std::string& show(const Value& v) { return v.source_declaration_trace; }
  // For traces (#245): its errors, with the same source excerpts as the compiler.
  static std::string errors(const Value& v, const engine::Tracer& tracer) { return errors(v, &tracer); }
  static std::string errors(const Value& v, const engine::Tracer* tracer = nullptr) {
    std::string out;
    for (const Message& m : v.messages) m.append_trace_error(out, tracer);
    return out;
  }
  static std::string warnings(const Value& v, const engine::Tracer& tracer) {
    std::string out;
    for (const Message& m : v.messages) m.append_trace_warning(out, tracer);
    return out;
  }
};

// Go-to-definition (#170, ast.md §8.5): the entity named at a byte offset of a file of a unit (the
// main file or a header it includes), and the place it is first declared in the unit, as a file
// (absolute) and a byte offset. Names in function bodies so far: a name that resolved to an entity
// (`DeclRef`), a member (`Member`) or a called function (`Call`). C prototype references
// resolve to an earlier parameter used as a bound or a named record typedef.
struct DefinitionKey {
  TuId tu;
  pp::PathId file;
  std::uint32_t offset = 0;
  bool operator==(const DefinitionKey&) const = default;
};
struct FileOffset {
  std::string path;
  std::uint32_t offset = 0;
};
struct DefinitionAt {
  using Key = DefinitionKey;
  using Value = std::optional<FileOffset>;
  static engine::query_task<Value> run(engine::Ctx& cx, DefinitionKey k);
};

// String literal objects and address constants, from the values interner (`VString`, `VLvalue`).
class ValueConstants final : public Constants {
 public:
  explicit ValueConstants(sema::World& w) : w_(&w) {}
  std::optional<StringObject> string_object(ConstId c) const override {
    sema::ValueRec r = w_->values.rec(c);
    if (r.kind != sema::ValueKind::string) return std::nullopt;
    auto element = w_->types.builtin_of(w_->types.rec(r.type).inner);
    if (!element) return std::nullopt;
    return StringObject{*element, std::move(r.units)};
  }
  std::optional<Address> address(ConstId c) const override {
    sema::ValueRec r = w_->values.rec(c);
    if (r.kind != sema::ValueKind::address) return std::nullopt;
    return Address{r.base, r.offset};
  }
  ConstId address_of(ConstId object) override { return w_->values.address({}, object, 0); }

 private:
  sema::World* w_;
};

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {

// A variable with static storage duration initialized or destroyed by code ([basic.start.dynamic],
// [basic.start.term]): its initializer's tree in its declaration's item, if it is not constant.
struct Dynamic {
  EntityId variable;
  QualType type;
  ast::Child init;  // initializer root and its token offset in the item
  EntityId destructor;
  ast::ItemId item;
};

// A function's GNU visibility from its declarations (x86-64): the first written one, and whether
// a namespace's attribute made it hidden or default.
struct FunctionVisibility {
  ast::GnuVisibility written = ast::GnuVisibility::none;
  bool namespace_hidden = false;
  bool namespace_default = false;
};
// The attributes of the unit's symbols, from every declaration in it.
void apply_symbol_attributes(TranslationUnit& tu, const std::set<EntityId>& hidden_declarations,
                             const std::set<EntityId>& inline_declarations, const std::set<EntityId>& weak_declarations,
                             const std::map<EntityId, FunctionVisibility>& function_visibility,
                             ast::ObjectFormat format) {
  const bool elf = format == ast::ObjectFormat::elf;
  const bool wasm = format == ast::ObjectFormat::wasm;
  if (!inline_declarations.empty())
    for (Variable& v : tu.variables) v.inline_definition = inline_declarations.contains(v.entity);
  if (wasm && !weak_declarations.empty())
    for (Variable& v : tu.variables)
      v.explicit_weak = weak_declarations.contains(v.entity) && !inline_declarations.contains(v.entity);
  if (!inline_declarations.empty())
    for (Entity& e : tu.entities) e.inline_function = e.is_function && inline_declarations.contains(e.id);
  if (hidden_declarations.empty() && function_visibility.empty() && weak_declarations.empty()) return;
  using Visibility = ast::GnuVisibility;
  for (Entity& e : tu.entities) {
    const bool inline_entity = inline_declarations.contains(e.id);
    e.weak_reference = !inline_entity && weak_declarations.contains(e.id) && ((elf && !e.is_function) || wasm);
    e.hidden = hidden_declarations.contains(e.id);
    if (!e.is_function || inline_entity) continue;
    const auto found = function_visibility.find(e.id);
    if (found == function_visibility.end()) continue;
    const auto& visibility = found->second;
    // With no namespace setting or conflicting settings, use the direct-attribute behavior.
    if (visibility.namespace_hidden != visibility.namespace_default)
      e.hidden = visibility.written == Visibility::none
                     ? visibility.namespace_hidden : visibility.written == Visibility::hidden;
  }
}

// Which of the unit's definitions have vague linkage (Itanium C++ ABI §5.2): those that every unit
// using them may define ([basic.def.odr]/15), which the linker reduces to one. They are an inline
// function or a constexpr one ([dcl.inline], [dcl.constexpr]), an instantiation ([temp.inst]), a
// closure type's member and an implicitly defined special member (`FunctionDef::vague`), each
// one's static locals and their guards ([dcl.inline]/6), and the inline variables and
// instantiated variables `unit_of` marked. They are weak, and ELF data goes in a COMDAT group of its
// own (#422, #1928, #2051); a symbol bound in the unit, an asm label or an explicitly weak one
// keeps its binding. Runs once the unit's declarations and their attributes are all known.
void vague_linkage(TranslationUnit& tu, const std::set<EntityId>& inline_declarations) {
  std::map<EntityId, Entity*> entity_of;
  for (Entity& e : tu.entities) entity_of.emplace(e.id, &e);
  const auto external = [&](EntityId id) -> Entity* {
    const auto found = entity_of.find(id);
    if (found == entity_of.end()) return nullptr;
    Entity& e = *found->second;
    return e.linkage == ast::Linkage::external && !e.has_local_binding() && e.asm_label.empty() ? &e : nullptr;
  };
  using namespace sema::decl_flag;
  std::map<EntityId, const Entity*> functions;  // the vague ones
  for (FunctionDef& f : tu.functions) {
    const Entity* e = external(f.entity);
    if (!e || f.explicit_weak || f.entity == tu.main) continue;
    f.coalesced |= f.vague || inline_declarations.contains(f.entity) || (f.decl.flags & (inline_ | constexpr_ | consteval_ | implicit));
    if (f.coalesced) functions.emplace(f.entity, e);
  }
  // An inline function's statics are one object in every unit (Itanium C++ ABI §5.1.6).
  std::set<EntityId> statics;
  for (Entity& e : tu.entities) {
    if (e.local_function == EntityId::none || e.lang != ast::LangLinkage::cxx) continue;
    const auto function = functions.find(e.local_function);
    if (function == functions.end()) continue;
    e.linkage = ast::Linkage::external;
    e.hidden = function->second->hidden;
    statics.insert(e.id);
  }
  for (Variable& v : tu.variables)
    if (statics.contains(v.entity)) v.coalesced = true;
}

// A class's type information object's shape (Itanium C++ ABI §2.9.5): `__class_type_info` without
// bases, `__si_class_type_info` naming `si_base`, a single public nonvirtual base at offset zero,
// else `__vmi_class_type_info` with its direct bases' (base, offset_flags) and its flags.
struct RttiShape {
  EntityId cls = EntityId::none;
  EntityId si_base = EntityId::none;
  bool vmi = false;
  std::uint32_t vmi_flags = 0;
  std::vector<std::pair<EntityId, std::int64_t>> vmi_bases{};
};

// A table's subobject offset and the adjustments for its virtual entries.
struct VirtualTableEntries {
  std::int64_t offset = 0;
  std::vector<sema::VirtualSlot> slots{};
  std::vector<std::int64_t> adjustments{};
  // Parallel to `slots`: a virtual thunk's vcall offset position, in bytes before the address
  // point; zero for a nonvirtual adjustment (#1780). Empty for a class without virtual bases.
  std::vector<std::uint32_t> vcalls{};
  std::int64_t adjustment(std::size_t k) const { return k < adjustments.size() ? adjustments[k] : 0; }
  std::uint32_t vcall(std::size_t k) const { return k < vcalls.size() ? vcalls[k] : 0; }
};

struct DynamicClassEmission {
  EntityId cls;
  EntityId primary_base;
  EntityId key;
  bool defined;
  bool key_defined;
  std::optional<ast::Loc> key_location;
  VirtualTableEntries primary;
  std::vector<VirtualTableEntries> secondaries{};
  RttiShape rtti{};
  // Negative-offset components in address-point order, with entry i at i + 3 words back.
  std::vector<std::int64_t> offsets{};
  std::vector<std::vector<std::int64_t>> secondary_offsets{};  // parallel to `secondaries`
  std::vector<ConstructionGroup> construction_groups{};
  // Each construction table's entries, in order of the groups and their tables.
  std::vector<VirtualTableEntries> construction_entries{};
  std::vector<VttEntry> vtt{};
};

struct PeerVirtualClass {
  EntityId cls = EntityId::none;
  std::optional<ast::ItemId> definition;
  std::optional<ast::Loc> declaration;
  EntityId automatic_base = EntityId::none;
  std::optional<EntityId> automatic_key;
  std::optional<parse::Program::DerivedVirtualDestructor> destructor;
  bool unsupported = false;
  bool producer_or_pure = false;
  bool consumer = false;
  EntityId defined_nonkey = EntityId::none;
  std::optional<OwnedVirtualTable> root_table;
  std::optional<ast::Loc> table_location;
  std::vector<EntityId> slots;
};

struct TypedVirtualCast {
  ast::Loc at;
  EntityId source;
  EntityId target;
  parse::Program::TypedCastRtti rtti;
};

// What a group's `unit_of` leaves to its unit (#947): the decisions that need every group's
// declarations, made by `finish_unit` when the groups' parts are put together.
struct UnitPart {
  TranslationUnit tu;
  std::vector<Dynamic> dynamic;  // in definition order
  std::vector<DynamicClassEmission> dynamic_classes;
  std::vector<RttiShape> plain_rtti;  // the nonpolymorphic bases' that dynamic classes' descriptors name
  std::set<EntityId> peer_primary_bases;
  std::set<EntityId> implicit_dynamic_constructors;
  std::vector<PeerVirtualClass> peer_classes;
  std::vector<TypedVirtualCast> typed_casts;
  std::vector<std::pair<EntityId, std::optional<ast::Loc>>> peer_table_uses;
  std::set<EntityId> peer_attributes;
  std::set<EntityId> inline_declarations, noexcept_declarations, hidden_declarations;
  std::set<EntityId> defined;  // functions a declaration here defines
  std::set<EntityId> weak_declarations;  // explicitly weak
  std::map<EntityId, FunctionVisibility> function_visibility;
  // Definitions that coalesce when any declaration in the unit says `inline`: functions (unless
  // `main`) and variables.
  std::set<EntityId> coalesce_if_inline, weak_if_inline;
  std::set<EntityId> attributed_members;  // a written attribute can require native emission
  std::set<EntityId> classes_with_unapplied_rtti_abi;
  // Classes thrown in place, or named by `typeid`, whose `type_info` the unit can name: a dynamic
  // class's, with its table, or a nonpolymorphic one's, from `plain_rtti` (Itanium C++ ABI §2.9.5).
  std::set<EntityId> described_exception_classes;
  // A candidate C2/D2 alias and the layouts its eligibility depends on.
  std::vector<std::pair<EntityId, std::vector<EntityId>>> base_object_variant_layouts;
  std::map<EntityId, std::uint32_t> constructor_priorities;
  std::map<EntityId, std::uint32_t> var_init_priorities;
};

// The C++ runtime symbols the unit references, declared on first use.
template <class Declare>
struct Runtime {
  sema::World& world;
  TranslationUnit& tu;
  Declare& declare;
  EntityId atexit_ = EntityId::none, dso_ = EntityId::none, acquire_ = EntityId::none, release_ = EntityId::none,
           abort_ = EntityId::none;
  EntityId declared(std::string_view n, QualType t, bool fn) {
    EntityId e = world.entities.entity({fn ? sema::EntityKind::function : sema::EntityKind::variable, world.ins.names.intern(n), t,
                                        ast::LangLinkage::c, ast::Linkage::external, {}, EntityId::none});
    ast::DeclSema d{};
    d.entity = e;
    d.type = t;
    declare(d, std::nullopt);
    return e;
  }
  QualType vp() { return world.types.pointer(world.types.builtin(sema::Builtin::void_)); }
  QualType int_() { return world.types.builtin(sema::Builtin::int_); }
  // Static guard variable word type: 32-bit on ILP32 (wasm32), 64-bit on LP64.
  QualType guard_word() {
    return world.types.builtin(world.target.pointer_size == 4 ? sema::Builtin::int_ : sema::Builtin::long_long);
  }
  // `int __cxa_atexit(void (*)(void*), void*, void*)` and `__dso_handle`.
  EntityId atexit() {
    if (atexit_ == EntityId::none) {
      QualType v = vp();
      QualType dtor = world.types.pointer(world.types.function(world.types.builtin(sema::Builtin::void_), std::span(&v, 1), false, ast::LangLinkage::c));
      QualType ps[] = {dtor, v, v};
      atexit_ = declared("__cxa_atexit", world.types.function(int_(), ps, false, ast::LangLinkage::c), true);
    }
    return atexit_;
  }
  // On WebAssembly, D1 destructors return `this` (`(P) -> P`), while `__cxa_atexit` invokes its
  // callback with signature `(P) -> ()`. Synthesize a deduplicated internal `void(void*)` wrapper.
  EntityId atexit_wrapper(EntityId dtor, QualType object_type, ast::ItemId item) {
    if (!world.target.is_wasm() || dtor == EntityId::none) return dtor;
    ast::Interners& ins = world.ins;
    const QualType void_t = world.types.builtin(sema::Builtin::void_);
    const QualType vptr = vp();
    const QualType fn_type = world.types.function(void_t, std::span(&vptr, 1), false, ast::LangLinkage::c);
    sema::EntityRec wr{sema::EntityKind::function, ins.names.intern("__cxx_atexit_dtor"), fn_type,
                       ast::LangLinkage::c, ast::Linkage::internal, {}, dtor};
    wr.head = ast::seed("ycxx.pipeline.wasm-atexit-wrapper");
    const EntityId wrapper = world.entities.entity(std::move(wr));
    if (std::ranges::contains(tu.functions, wrapper, &FunctionDef::entity)) return wrapper;
    QualType elem = object_type;
    while (world.types.is_array(elem)) elem = world.types.rec(elem).inner;
    const QualType obj_ptr = world.types.pointer(sema::Types::unqualified(elem));
    ast::DeclSema d{};
    d.kind = ast::DeclKind::function;
    d.type = fn_type;
    d.linkage = ast::Linkage::internal;
    d.storage = ast::Storage::static_;
    d.access = ast::Access::public_;
    d.flags = sema::decl_flag::definition;
    d.attributes = ins.intern_seq(std::span<const ast::NodeId>{});
    d.constraint = ast::NodeId::none;
    d.constraints = ast::ConstId::none;
    d.contracts = ast::NodeId::none;
    const ast::ParamSema param{EntityId::none, vptr, ins.names.intern("p"), ast::NodeId::none, 0};
    d.params = ins.intern_seq(std::span(&param, 1));
    d.template_params = ins.intern_seq(std::span<const ast::TemplateParamSema>{});
    d.entity = wrapper;
    declare(d, std::nullopt);
    tu.entities.back().special = Special::wasm_atexit_wrapper;
    tu.entities.back().scope = dtor;
    ast::Builder b(ins);
    const auto prvalue = [](QualType t) { return ast::ExprInfo{t, ast::ValueCategory::prvalue, 0}; };
    const ast::Child param_lval{b.add(ast::LocalRef{{vptr, ast::ValueCategory::lvalue, 0}, 0}, 0), 0};
    const ast::Child param_val{b.add(ast::ImplicitConversion{prvalue(vptr), ast::ConversionKind::lvalue_to_rvalue,
                                                             EntityId::none, param_lval}, 0), 0};
    const ast::Child receiver{b.add(ast::ImplicitConversion{prvalue(obj_ptr), ast::ConversionKind::pointer,
                                                            EntityId::none, param_val}, 0), 0};
    const ast::Child call_dtor{b.add(ast::MemberCall{prvalue(void_t), dtor, receiver, b.list({})}, 0), 0};
    const ast::Child stmt{b.add(ast::ExprStmt{call_dtor}, 0), 0};
    const ast::Child root = b.commit(ast::Child{b.add(ast::Compound{b.list({stmt})}, 0), 0});
    ast::LocalRec local{};
    local.name = param.name;
    local.type = vptr;
    local.entity = EntityId::none;
    local.decl = ast::NodeId::none;
    local.flags = sema::local_flag::parameter;
    ast::BodySema body{root.id, ins.intern_seq(std::span<const ast::LocalRec>(&local, 1)),
                       ins.intern_seq(std::span<const ast::ExpansionRec>{}),
                       ins.intern_seq(std::span<const std::uint32_t>{})};
    body.closures = ins.intern_seq(std::span<const ast::ClosureDef>{});
    tu.functions.push_back({wrapper, d, body, item, 0, std::nullopt});
    return wrapper;
  }
  EntityId dso() {
    if (dso_ == EntityId::none) dso_ = declared("__dso_handle", world.types.builtin(sema::Builtin::char_), false);
    return dso_;
  }
  // `int __cxa_guard_acquire(guard_t*)`, `void __cxa_guard_release(guard_t*)`.
  EntityId acquire() {
    if (acquire_ == EntityId::none) {
      QualType g = world.types.pointer(guard_word());
      acquire_ = declared("__cxa_guard_acquire", world.types.function(int_(), std::span(&g, 1), false, ast::LangLinkage::c), true);
    }
    return acquire_;
  }
  EntityId release() {
    if (release_ == EntityId::none) {
      QualType g = world.types.pointer(guard_word());
      release_ = declared("__cxa_guard_release",
                          world.types.function(world.types.builtin(sema::Builtin::void_), std::span(&g, 1), false, ast::LangLinkage::c), true);
    }
    return release_;
  }
  // `void __cxa_guard_abort(guard_t*)`: an initializer that throws leaves the guard unset
  // (Itanium C++ ABI §3.3.3).
  EntityId abort() {
    if (abort_ == EntityId::none) {
      QualType g = world.types.pointer(guard_word());
      abort_ = declared("__cxa_guard_abort",
                        world.types.function(world.types.builtin(sema::Builtin::void_), std::span(&g, 1), false, ast::LangLinkage::c), true);
    }
    return abort_;
  }
  // The runtime supplies these fundamental and pointer descriptors (Itanium C++ ABI §2.9.2).
  // Register the same types for throws and value handlers, including units that only catch.
  std::map<QualType, EntityId> nonclass_exception_types() {
    auto& types = world.types;
    const auto character = types.builtin(sema::Builtin::char_);
    const auto integer = int_();
    const auto void_type = types.builtin(sema::Builtin::void_);
    const std::pair<QualType, std::string_view> descriptors[] = {
        {integer, "_ZTIi"},
        {types.pointer(character), "_ZTIPc"},
        {types.pointer(types.add_cv(character, sema::Cv::const_)), "_ZTIPKc"},
        {types.pointer(integer), "_ZTIPi"},
        {types.pointer(types.add_cv(integer, sema::Cv::const_)), "_ZTIPKi"},
        {types.pointer(void_type), "_ZTIPv"},
        {types.pointer(types.add_cv(void_type, sema::Cv::const_)), "_ZTIPKv"},
    };
    std::map<QualType, EntityId> result;
    for (const auto& [type, symbol] : descriptors)
      result.emplace(type, declared(symbol, character, false));
    return result;
  }
  ir::ThrowRuntime throw_runtime() {
    // Itanium EH ABI §2.4. The type information object is opaque to this pipeline.
    const QualType size = world.types.builtin(world.target.size_type);
    const QualType v = world.types.builtin(sema::Builtin::void_);
    const QualType p = vp();
    const auto lang = ast::LangLinkage::c;
    const QualType destroy = world.types.pointer(world.types.function(v, std::span(&p, 1), false, lang));
    const QualType params[] = {p, p, destroy};
    return {declared("__cxa_allocate_exception", world.types.function(p, std::span(&size, 1), false, lang), true),
            declared("__cxa_throw", world.types.function(v, params, false, lang), true),
            declared("__cxa_free_exception", world.types.function(v, std::span(&p, 1), false, lang), true),
            nonclass_exception_types()};
  }
  // `destructor` is the complete-object destructor of a class built in place, or none when it is
  // trivial or the object is staged. A `keyless` descriptor is the unit's own root one; any other
  // comes from the class's table or `plain_rtti`.
  void class_throw(TranslationUnit& tu, EntityId cls, EntityId destructor, bool keyless, ast::Loc at) {
    auto& types = tu.throw_runtime->type_info;
    const QualType type = world.types.class_type(cls);
    if (destructor != EntityId::none) tu.throw_runtime->class_destructor.emplace(type, destructor);
    if (types.contains(type)) return;
    ast::DeclSema d{};
    d.kind = ast::DeclKind::variable;
    d.entity = sema::type_info_entity(world, cls);
    d.type = world.entities.rec(d.entity).type;
    declare(d, at);
    types.emplace(type, d.entity);
    if (keyless) tu.keyless_type_info.insert(d.entity);
  }
  // The `type_info` a handler of class `cls` matches against, the class's table's or `plain_rtti`'s
  // (Itanium C++ ABI §2.9.5).
  void class_handler(TranslationUnit& tu, EntityId cls, ast::Loc at) {
    auto& types = tu.catch_runtime->type_info;
    const QualType type = world.types.class_type(cls);
    if (types.contains(type)) return;
    ast::DeclSema d{};
    d.kind = ast::DeclKind::variable;
    d.entity = sema::type_info_entity(world, cls);
    d.type = world.entities.rec(d.entity).type;
    declare(d, at);
    types.emplace(type, d.entity);
  }
  // `void std::terminate() noexcept` ([except.terminate]), by its mangled name.
  EntityId terminate() {
    const QualType v = world.types.builtin(sema::Builtin::void_);
    return declared("_ZSt9terminatev", world.types.function(v, {}, false, ast::LangLinkage::c), true);
  }
  // `void __cxa_rethrow()` (Itanium C++ ABI §2.5.4).
  EntityId rethrow() {
    const QualType v = world.types.builtin(sema::Builtin::void_);
    return declared("__cxa_rethrow", world.types.function(v, {}, false, ast::LangLinkage::c), true);
  }
  ir::CatchAllRuntime catch_runtime() {
    // Itanium EH ABI §2.5. The unwind header crosses the runtime boundary as a pointer.
    const auto lang = ast::LangLinkage::c;
    const QualType p = vp(), v = world.types.builtin(sema::Builtin::void_);
    return {.begin = declared("__cxa_begin_catch", world.types.function(p, std::span(&p, 1), false, lang), true),
            .end = declared("__cxa_end_catch", world.types.function(v, {}, false, lang), true),
            .resume = resume(),
            .type_info = nonclass_exception_types()};
  }
  EntityId caught_object() {
    const QualType p = vp();
    return declared("__cxa_get_exception_ptr", world.types.function(p, std::span(&p, 1), false, ast::LangLinkage::c), true);
  }
  EntityId resume() {
    const QualType p = vp(), v = world.types.builtin(sema::Builtin::void_);
    return declared("_Unwind_Resume", world.types.function(v, std::span(&p, 1), false, ast::LangLinkage::c), true);
  }
};

// Publish a checked static local's storage. The C++ caller separately adds any guard machinery.
inline bool publish_static_local_storage(sema::World& world, TranslationUnit& tu, EntityId function,
                                         const ast::LocalRec& slot, const ast::StaticVar& declaration,
                                         std::optional<ast::Loc> at = std::nullopt) {
  const auto& record = world.entities.rec(slot.entity);
  // Even in an extern "C" function a C++ static local has a C++ record.
  const bool cxx = record.lang == ast::LangLinkage::cxx;
  const bool dynamic = cxx && (declaration.destructor != EntityId::none ||
      (declaration.value == ast::ConstId::none && declaration.init.id != ast::NodeId::none));
  tu.entities.push_back({.id = slot.entity, .name = std::string(world.ins.names.spelling(record.name)),
      .type = slot.type, .lang = record.lang, .linkage = cxx ? ast::Linkage::internal : record.linkage,
      .at = at, .local_function = function, .discriminator = record.ordinal});
  tu.variables.push_back({.entity = slot.entity, .type = slot.type, .init = declaration.value, .at = at,
                          .dynamic = dynamic, .guarded = cxx});
  return dynamic;
}

// A function's static locals ([stmt.dcl]/3): each a variable of the unit, initialized with its
// constant if it has one, else zero; one initialized by code, or with a destructor, also gets a
// guard variable, and the function the runtime entry points its initialization calls.
template <class R>
void static_locals(sema::World& world, TranslationUnit& tu, std::size_t fn_index,
                   std::span<const ast::LocalRec> locals, R& runtime, bool threadsafe_statics) {
  ast::Interners& ins = world.ins;
  for (const ast::LocalRec& l : locals) {
    if (l.entity == EntityId::none || l.decl == ast::NodeId::none || !ins.ast.is<ast::StaticVar>(l.decl)) continue;
    auto s = ins.ast.get<ast::StaticVar>(l.decl);
    const sema::EntityRec& r = world.entities.rec(l.entity);
    const EntityId fn_entity = tu.functions[fn_index].entity;
    const ast::ItemId fn_item = tu.functions[fn_index].item;
    if (!publish_static_local_storage(world, tu, fn_entity, l, s)) continue;
    QualType gt = runtime.guard_word();
    sema::EntityRec gr{sema::EntityKind::variable, r.name, gt, ast::LangLinkage::cxx, ast::Linkage::none, {}, l.entity};
    gr.head = ast::seed("ycxx.pipeline.static-guard");
    EntityId g = world.entities.entity(std::move(gr));
    tu.entities.push_back({.id = g, .name = std::string(ins.names.spelling(r.name)), .type = gt,
                           .linkage = ast::Linkage::internal, .at = std::nullopt,
                           .local_function = fn_entity, .discriminator = r.ordinal, .guard = true});
    tu.variables.push_back({g, gt, ast::ConstId::none, std::nullopt, true});
    tu.variables.back().guarded = true;
    EntityId dtor_cb = EntityId::none;
    if (s.destructor != EntityId::none) {
      // On Wasm, atexit_wrapper appends a trampoline to tu.functions, which can reallocate it;
      // re-index tu.functions[fn_index] after the call.
      dtor_cb = runtime.atexit_wrapper(s.destructor, l.type, fn_item);
      tu.functions[fn_index].atexit = runtime.atexit();
      tu.functions[fn_index].dso = runtime.dso();
    }
    tu.functions[fn_index].guards.push_back({l.entity, g, dtor_cb});
    if (world.target.threads && threadsafe_statics) {
      tu.functions[fn_index].guard_acquire = runtime.acquire();
      tu.functions[fn_index].guard_release = runtime.release();
    }
  }
}

// The unit's initialization functions, which startup runs before `main`: each
// dynamic initialization in definition order ([basic.start.dynamic]/1), each destructor registered
// with `__cxa_atexit` (Itanium C++ ABI §3.3.5). Named like Clang's, with internal linkage.
void init_function_def(sema::World& world, TranslationUnit& tu, EntityId fn, QualType fn_type, ast::NodeId root,
                       ast::ItemId item);

struct SourceModuleInitializer {
  std::string module;
  ast::ItemId item;
};

ast::DeclSema module_initializer(sema::World& world, QualType type, std::string_view name, std::string_view partition) {
  ast::DeclSema declaration{};
  declaration.kind = ast::DeclKind::function;
  declaration.type = type;
  declaration.entity = world.entities.entity({sema::EntityKind::function,
      world.ins.names.intern(module_initializer_name(name, partition)), type, ast::LangLinkage::c});
  return declaration;
}

template <class Declare>
ast::Child module_initializer_calls(sema::World& world, QualType type,
                                    std::span<const SourceModuleInitializer> imports, Declare& declare) {
  const auto void_type = world.types.builtin(sema::Builtin::void_);
  ast::Builder builder(world.ins);
  std::vector<ast::Child> statements;
  for (const auto& entry : imports) {
    const auto callee = module_initializer(world, type, entry.module, {});
    declare(callee, ast::Loc{entry.item, 0});
    const ast::Child callee_ref{builder.add(ast::DeclRef{{type, ast::ValueCategory::lvalue, 0}, callee.entity}, 0), 0};
    const ast::Child call{builder.add(ast::Call{{void_type, ast::ValueCategory::prvalue, 0}, callee.entity, callee_ref,
                                              builder.list({})}, 0), 0};
    statements.push_back({builder.add(ast::ExprStmt{call}, 0), 0});
  }
  return builder.commit(ast::Child{builder.add(ast::Compound{builder.list(statements)}, 0), 0});
}

// Both peer ABIs call this entry from importers. With no local dynamic
// initialization, an interface only calls its direct dependencies' entries.
template <class Declare>
void module_import_initializer(sema::World& world, TranslationUnit& tu, const parse::Program::Index& index,
                               std::span<const SourceModuleInitializer> imports, Declare& declare) {
  const auto type = world.types.function(world.types.builtin(sema::Builtin::void_), {}, false, ast::LangLinkage::c);
  const auto declaration = module_initializer(world, type, index.module_name, index.module_partition);
  const ast::ItemId item = index.ids[index.module_declaration];
  declare(declaration, ast::Loc{item, 0});
  const auto root = module_initializer_calls(world, type, imports, declare);
  init_function_def(world, tu, declaration.entity, type, root.id, item);
}

template <class Declare>
void imported_module_initializers(sema::World& world, TranslationUnit& tu,
                                  std::span<const SourceModuleInitializer> imports, Declare& declare) {
  if (imports.empty()) return;
  const auto void_type = world.types.builtin(sema::Builtin::void_);
  const auto type = world.types.function(void_type, {}, false, ast::LangLinkage::c);
  const auto root = module_initializer_calls(world, type, imports, declare);
  ast::DeclSema wrapper{};
  wrapper.kind = ast::DeclKind::function;
  wrapper.type = type;
  wrapper.entity = world.entities.entity({sema::EntityKind::function, world.ins.names.intern("__ycxx_init_imports"),
      type, ast::LangLinkage::c, ast::Linkage::internal});
  declare(wrapper, ast::Loc{imports.front().item, 0});
  init_function_def(world, tu, wrapper.entity, type, root.id, imports.front().item);
  const auto slot = world.entities.entity({sema::EntityKind::variable, world.ins.names.intern("__ycxx_init_imports.ptr"),
      world.types.pointer(void_type), ast::LangLinkage::c, ast::Linkage::internal});
  tu.init_functions.push_back({wrapper.entity, slot, 65535u});
}

template <class Declare, class R>
void init_function(sema::World& world, TranslationUnit& tu, std::span<const Dynamic> dynamic,
                   const std::map<EntityId, std::uint32_t>& var_init_priorities,
                   Declare& declare, R& runtime, std::string_view source) {
  if (dynamic.empty()) return;
  ast::Interners& ins = world.ins;
  sema::Types& types = world.types;
  QualType void_ = types.builtin(sema::Builtin::void_);
  QualType vp = types.pointer(void_);
  auto entity = [&](sema::EntityKind kind, std::string_view n, QualType t, ast::LangLinkage lang, ast::Linkage linkage) {
    return world.entities.entity({kind, ins.names.intern(n), t, lang, linkage, {}, EntityId::none});
  };
  auto symbol = [&](EntityId e, QualType t) {
    ast::DeclSema d{};
    d.entity = e;
    d.type = t;
    declare(d, std::nullopt);
  };
  EntityId atexit = runtime.atexit();
  EntityId dso = runtime.dso();
  QualType fn_type = types.function(void_, {}, false, ast::LangLinkage::cxx);
  const std::string base = "__GLOBAL__sub_I_" + std::filesystem::path(source).filename().native();
  // A variable with vague linkage is initialized by every unit that defines it, in its place
  // among the unit's ([basic.start.dynamic]/1), but only once: under a guard variable shared by
  // name with the other units, weak as the variable is (Itanium C++ ABI §2.8, §5.2).
  std::set<EntityId> shared;
  for (const Variable& v : tu.variables)
    if (v.coalesced && v.dynamic) shared.insert(v.entity);
  const QualType guard_type = runtime.guard_word();
  auto guard_of = [&](EntityId variable) {
    if (!shared.contains(variable)) return EntityId::none;
    const sema::EntityRec& r = world.entities.rec(variable);
    sema::EntityRec gr{sema::EntityKind::variable, r.name, guard_type, ast::LangLinkage::cxx, ast::Linkage::external, {}, variable};
    gr.head = ast::seed("ycxx.pipeline.variable-guard");
    const EntityId g = world.entities.entity(std::move(gr));
    tu.entities.push_back({g, std::string(ins.names.spelling(r.name)), guard_type, false, ast::LangLinkage::cxx,
                           ast::Linkage::external, false, std::nullopt, EntityId::none, Special::none});
    tu.entities.back().guarded_variable = variable;
    tu.variables.push_back({g, guard_type, ast::ConstId::none, std::nullopt, true});
    tu.variables.back().coalesced = true;
    tu.variables.back().guarded = true;
    std::ranges::find(tu.variables, variable, &Variable::entity)->guarded = true;
    return g;
  };
  auto prio_of = [&](EntityId variable) -> std::uint32_t {
    const auto it = var_init_priorities.find(variable);
    return it == var_init_priorities.end() ? 65535u : it->second;
  };
  // One function per declaration (split when declarators have distinct init_priority), so that what
  // fails points at it; startup runs them in priority then definition order.
  for (std::size_t first = 0, n = 0; first < dynamic.size(); ++n) {
    const std::uint32_t prio = prio_of(dynamic[first].variable);
    std::size_t last = first;
    while (last < dynamic.size() && dynamic[last].item == dynamic[first].item &&
           prio_of(dynamic[last].variable) == prio)
      ++last;
    std::string fn_name = n == 0 ? base : std::format("{}.{}", base, n);
    EntityId fn = entity(sema::EntityKind::function, fn_name, fn_type, ast::LangLinkage::cxx, ast::Linkage::internal);
    symbol(fn, fn_type);
    tu.entities.back().asm_label = fn_name;
    ast::Builder b(ins);
    std::vector<ast::Child> stmts;
    for (const Dynamic& x : dynamic.subspan(first, last - first)) {
      ast::Child init{x.init.id == ast::NodeId::none ? ast::NodeId::none : b.adopt(x.init.id), 0};
      const EntityId dtor = x.destructor != EntityId::none ? runtime.atexit_wrapper(x.destructor, x.type, x.item)
                                                           : EntityId::none;
      stmts.push_back({b.add(ast::StaticInit{x.variable, x.type, init, dtor, atexit, dso, guard_of(x.variable)}, 0), 0});
    }
    ast::Child root = b.commit(ast::Child{b.add(ast::Compound{b.list(stmts)}, 0), 0});
    init_function_def(world, tu, fn, fn_type, root.id, dynamic[first].item);
    tu.init_functions.push_back(
        {fn, entity(sema::EntityKind::variable, fn_name + ".ptr", vp, ast::LangLinkage::cxx, ast::Linkage::internal),
         prio});
    first = last;
  }
}

void init_function_def(sema::World& world, TranslationUnit& tu, EntityId fn, QualType fn_type, ast::NodeId root,
                       ast::ItemId item) {
  ast::Interners& ins = world.ins;
  ast::DeclSema d{};
  d.kind = ast::DeclKind::function;
  d.type = fn_type;
  d.linkage = world.entities.rec(fn).linkage;
  if (d.linkage == ast::Linkage::internal) d.storage = ast::Storage::static_;
  d.access = ast::Access::public_;
  d.flags = sema::decl_flag::definition;
  d.attributes = ins.intern_seq(std::span<const ast::NodeId>{});
  d.constraint = ast::NodeId::none;
  d.constraints = ast::ConstId::none;
  d.contracts = ast::NodeId::none;
  d.params = ins.intern_seq(std::span<const ast::ParamSema>{});
  d.template_params = ins.intern_seq(std::span<const ast::TemplateParamSema>{});
  d.entity = fn;
  ast::BodySema body{root, ins.intern_seq(std::span<const ast::LocalRec>{}), ins.intern_seq(std::span<const ast::ExpansionRec>{}),
                     ins.intern_seq(std::span<const std::uint32_t>{})};
  body.closures = ins.intern_seq(std::span<const ast::ClosureDef>{});
  tu.functions.push_back({fn, d, body, item, 0, std::nullopt});
}

std::optional<ast::Loc> virtual_declaration(parse::Program& program, const sema::ClassRec& record) {
  const auto member = std::ranges::find_if(record.members, &sema::MemberDeclRec::is_virtual);
  if (member != record.members.end())
    if (auto d = program.member_decl(member->entity)) return ast::Loc{d->item, 0};
  return std::nullopt;
}

void block_virtual_emission(TranslationUnit& unit, parse::Program& program, const sema::ClassRec& record) {
  unit.virtual_emission_blocked = true;
  if (const auto at = virtual_declaration(program, record)) unit.virtual_declaration = at;
}

// Ownership arbitration needs the table and the source location of its claim, independently
// of the Program that established the claim.
bool claim_virtual_table(TranslationUnit& unit, OwnedVirtualTable table, std::optional<ast::Loc> at) {
  if (unit.owned_virtual_table) {
    unit.virtual_emission_blocked = true;
    if (at) unit.virtual_declaration = at;
    return false;
  }
  unit.owned_virtual_table = std::move(table);
  return true;
}

bool root_destructor_body_supported(parse::Program& program, EntityId cls, const ast::BodySema& body) {
  auto& world = program.world();
  const auto& tree = world.ins.ast;
  if (body.tree == ast::NodeId::none || !tree.is<ast::Destructor>(body.tree) ||
      world.ins.seqs.size(body.locals) != 0 || world.ins.seqs.size(body.closures) != 0) return false;
  const auto destructor = tree.get<ast::Destructor>(body.tree);
  if (!tree.children(destructor.members).empty() || !tree.is<ast::Compound>(destructor.body.id)) return false;
  const auto statements = tree.children(tree.get<ast::Compound>(destructor.body.id).stmts);
  if (statements.size() != 1 || !tree.is<ast::ExprStmt>(statements.front().id)) return false;
  const auto expr = tree.get<ast::ExprStmt>(statements.front().id).expr.id;
  if (!tree.is<ast::Call>(expr)) return false;
  const auto call = tree.get<ast::Call>(expr);
  if (call.function == EntityId::none || !tree.is<ast::DeclRef>(call.callee.id)) return false;
  const auto callee = tree.get<ast::DeclRef>(call.callee.id);
  if (callee.entity != call.function) return false;
  program.ensure_declared(call.function, program.end());
  if (!program.peer_root_destructor_observer(call.function, cls)) return false;
  const auto arguments = tree.children(call.args);
  return arguments.size() == 1 && tree.is<ast::This>(arguments.front().id);
}

EntityId destructor_variant(sema::World& world, EntityId complete, sema::EntityKind kind) {
  const auto& d = world.entities.rec(complete);
  return world.entities.entity({.kind = kind, .name = d.name, .type = d.type, .scope = d.scope});
}

// A class's VTT (Itanium C++ ABI §2.6.2).
EntityId vtt_entity(sema::World& world, EntityId cls) {
  return world.entities.entity({.kind = sema::EntityKind::vtt, .name = world.ins.names.intern("vtt"),
                                .type = world.types.builtin(ast::Builtin::unsigned_char), .scope = cls});
}

// The tables of a class with virtual bases (#1780), as Itanium C++ ABI §2.5.2 and §2.6 lay them
// out: its table group (`groups[0]`), the construction groups its VTT names, the VTT, and what its
// constructors and destructors install and pass. The entries and vcall offsets are the sema
// table group's (`sema::DynamicClass::group`) of the group's class, at the complete class's
// offsets (§2.6.4); a class with nothing polymorphic has no entries.
struct VirtualBaseModel {
  // A table entry: the final overrider, reached through a thunk that moves `this` by
  // `adjustment` bytes and then, with `vcall`, by the vcall offset that many bytes before the
  // address point (§3.2.3).
  struct Entry {
    sema::VirtualSlot slot{};
    std::int64_t adjustment = 0;
    std::uint32_t vcall = 0;
  };
  struct Table {
    std::uint64_t position = 0;  // of its subobject in the class
    std::int64_t offset_to_top = 0;
    std::vector<std::int64_t> offsets{};  // vbase and vcall offsets, nearest the address point first
    std::vector<Entry> entries{};
    std::uint64_t address_point = 0;  // in bytes from the start of its group
    bool in_vtt = false;  // a secondary vptr a base-object variant installs from its VTT
  };
  struct Group {
    EntityId base = EntityId::none;
    std::uint64_t offset = 0;
    std::vector<Table> tables{};
    std::uint64_t size = 0;
  };
  std::vector<Group> groups;
  std::vector<VttEntry> vtt;
  // The VTT index of each direct nonvirtual base's sub-VTT (§2.6.2 part 2), and of each
  // virtual base's (part 4), for the bases with virtual bases of their own.
  std::map<EntityId, std::uint32_t> nonvirtual_sub_vtts, virtual_sub_vtts;
  // The secondary virtual pointers (part 3), which a base-object variant installs from its VTT,
  // and those it installs from the class's own table: the nonvirtual bases without virtual bases
  // outside every virtual base, whose tables do not depend on the complete class (§2.6.2).
  std::vector<irgen::FunctionInput::VttVptr> vtt_vptrs;
  std::vector<irgen::FunctionInput::SecondaryVptr> static_vptrs;
};

// How the construction tables (§2.6.3) are shaped, where the compilers differ (#2489,
// docs/compatibility.toml `virtual-base-construction-tables`). Each compiler's VTT points into
// its own `_ZTC` groups, so either shape links with the other's objects.
struct ConstructionShape {
  // Clang: the primary table of a group for a virtual base of the complete class (VTT part 4)
  // has that base's vcall offsets. GCC leaves them out.
  bool virtual_root_vcalls = true;
  // GCC: a construction table's destructor entries, direct or thunks, are null words.
  bool null_destructors = false;
  // GCC retains inherited slots in a construction table whose primary virtual base is elsewhere.
  bool retain_displaced_primary_entries = false;
};

constexpr ConstructionShape construction_shape(ast::Compatibility mode) {
  return mode == ast::Compatibility::gcc ? ConstructionShape{false, true, true} : ConstructionShape{};
}

std::optional<VirtualBaseModel> virtual_base_model(parse::Program& program, const sema::Classes& classes, EntityId c,
                                                   std::uint64_t word, ConstructionShape shape) {
  const auto& top = *classes.rec(c).vbase_layout;
  const auto vpositions = program.virtual_base_offsets(c);
  if (!vpositions || vpositions->size() != top.virtual_bases.size()) return std::nullopt;
  std::map<EntityId, std::vector<std::uint64_t>> base_offsets;
  bool laid_out = true;
  const auto offsets_of = [&](EntityId k) -> const std::vector<std::uint64_t>& {
    auto at = base_offsets.find(k);
    if (at == base_offsets.end()) {
      auto offsets = program.base_offsets(k);
      if (!offsets || offsets->size() != classes.rec(k).bases.size()) {
        laid_out = false;
        offsets = std::vector<std::uint64_t>(classes.rec(k).bases.size(), 0);
      }
      at = base_offsets.emplace(k, std::move(*offsets)).first;
    }
    return at->second;
  };
  const auto vpos = [&](EntityId v) {
    return (*vpositions)[std::size_t(std::ranges::find(top.virtual_bases, v) - top.virtual_bases.begin())];
  };
  const auto dynamic = [&](EntityId k) { return classes.rec(k).polymorphic || classes.rec(k).vbase_layout.has_value(); };
  const auto has_vbases = [&](EntityId k) { return classes.rec(k).vbase_layout.has_value(); };
  // The index in `bases` of a class's primary base, which shares its vptr (§2.4 II.3).
  const auto primary = [&](EntityId k) -> std::optional<std::uint32_t> {
    const auto& record = classes.rec(k);
    if (record.dynamic) return record.dynamic->primary_base ? std::optional(record.dynamic->primary) : std::nullopt;
    if (!record.vbase_layout || record.vbase_layout->vptr || record.vbase_layout->nonvirtual.empty()) return std::nullopt;
    return record.vbase_layout->nonvirtual.front();
  };
  // A subobject's offset within its root: its class's or its virtual base's.
  const auto nonvirtual_offset = [&](EntityId root, std::span<const std::uint32_t> path) {
    std::uint64_t at = 0;
    for (std::uint32_t step : path) {
      at += offsets_of(root)[step];
      root = classes.rec(root).bases[step].cls;
    }
    return at;
  };
  VirtualBaseModel out;
  // The table group of `base` at `offset` (§2.5.2): a table for it, then its nonvirtual bases' in
  // declaration order (a primary base shares the table), then its virtual bases'. A construction
  // group keeps the tables whose subobjects have virtual bases or are in a virtual base (§2.6.2).
  const auto group = [&](EntityId base, std::uint64_t offset, bool construction, bool virtual_root) {
    VirtualBaseModel::Group g{base, offset};
    const auto& record = classes.rec(base);
    const sema::DynamicClass* d = record.dynamic ? &*record.dynamic : nullptr;
    const auto at = [&](const sema::Subobject& s) {
      return (s.root == EntityId::none ? offset : vpos(s.root)) + nonvirtual_offset(s.root == EntityId::none ? base : s.root, s.path);
    };
    std::size_t next = 0;  // in `d->group`
    const auto table = [&](const sema::Subobject& s, EntityId k) {
      const bool root = s.root == EntityId::none && s.path.empty();
      const sema::GroupTable* symbolic = root && d && d->primary_group ? &*d->primary_group : nullptr;
      if (!root && d) {
        if (next >= d->group.size() || d->group[next].subobject != s) {
          laid_out = false;
          return;
        }
        symbolic = &d->group[next++];
      }
      const bool in_vtt = !root && (has_vbases(k) || s.root != EntityId::none);
      if (construction && !root && !in_vtt) return;
      const std::uint64_t pos = at(s);
      // A virtual base's primary table is already present when it shares its owner's vptr.
      if (s.root != EntityId::none && s.path.empty() &&
          std::ranges::find(g.tables, pos, &VirtualBaseModel::Table::position) != g.tables.end()) return;
      VirtualBaseModel::Table t{pos, std::int64_t(offset) - std::int64_t(pos)};
      t.in_vtt = in_vtt;
      const auto add_vcall_offsets = [&](std::span<const sema::Subobject> overriders) {
        for (const sema::Subobject& overrider : overriders)
          t.offsets.push_back(std::int64_t(at(overrider)) - std::int64_t(pos));
      };
      const auto& klass = classes.rec(k);
      const auto& layout = klass.vbase_layout;
      const EntityId virtual_primary = layout ? layout->primary_vcall_base : EntityId::none;
      const bool displaced_primary = virtual_primary != EntityId::none && vpos(virtual_primary) != pos;
      if (symbolic) add_vcall_offsets(symbolic->primary_vcall_overriders);
      if (layout)
        for (EntityId v : layout->vbase_offsets) t.offsets.push_back(std::int64_t(vpos(v)) - std::int64_t(pos));
      // A virtual base's table has its vcall offsets; so has, in Clang's shape, the primary table
      // of a construction group for a virtual base.
      const std::vector<sema::Subobject>* vcalls = symbolic && s.path.empty() ? &symbolic->vcall_overriders : nullptr;
      if (root && virtual_root && d && shape.virtual_root_vcalls) vcalls = &d->vcall_overriders;
      if (vcalls) add_vcall_offsets(*vcalls);
      if (symbolic) {
        const auto primary_slots = virtual_primary == EntityId::none ? std::span<const sema::VirtualSlot>{}
            : std::span<const sema::VirtualSlot>(classes.rec(virtual_primary).dynamic->slots);
        for (std::size_t i = 0; i < symbolic->slots.size(); ++i) {
          VirtualBaseModel::Entry e{symbolic->slots[i]};
          if (displaced_primary) {
            if (i < primary_slots.size() && klass.dynamic->slots[i].function == primary_slots[i].function) {
              // Calls to this inherited function use the displaced virtual base's own vptr.
              e.slot = construction && shape.retain_displaced_primary_entries
                  ? primary_slots[i] : sema::VirtualSlot{EntityId::none, e.slot.kind};
            } else {
              e.adjustment = std::int64_t(at(symbolic->overriders[i])) - std::int64_t(pos);
            }
          } else if (const auto vcall = symbolic->vcalls[i]) {
            if (!symbolic->primary_vcall_overriders.empty()) {
              e.vcall = std::uint32_t(word * (3 + *vcall));
            } else {
              const auto& vlayout = classes.rec(s.root).vbase_layout;
              const std::size_t vbases = vlayout ? vlayout->vbase_offsets.size() : 0;
              e.adjustment = -std::int64_t(nonvirtual_offset(s.root, s.path));
              e.vcall = std::uint32_t(word * (3 + vbases + *vcall));
            }
          } else {
            e.adjustment = std::int64_t(at(symbolic->overriders[i])) - std::int64_t(pos);
          }
          t.entries.push_back(e);
        }
      } else if (root && d) {
        for (const sema::VirtualSlot& slot : d->slots) t.entries.push_back({slot});
      }
      // A null word is a slot naming no function.
      if (construction && shape.null_destructors)
        for (VirtualBaseModel::Entry& e : t.entries)
          if (e.slot.kind != sema::VirtualSlotKind::function) e = {{EntityId::none, e.slot.kind}};
      g.size += word * t.offsets.size();
      t.address_point = g.size + 2 * word;
      g.size += 2 * word + word * t.entries.size();
      g.tables.push_back(std::move(t));
    };
    const auto nonvirtual_tables = [&](this auto&& self, const sema::Subobject& s, EntityId k) -> void {
      const auto& r = classes.rec(k);
      const auto shared = primary(k);
      for (std::uint32_t i = 0; i < r.bases.size(); ++i) {
        const auto& b = r.bases[i];
        if (b.virtual_ || !dynamic(b.cls)) continue;
        sema::Subobject next_sub = s;
        next_sub.path.push_back(i);
        if (shared != i) table(next_sub, b.cls);
        self(next_sub, b.cls);
      }
    };
    table({}, base);
    nonvirtual_tables({}, base);
    for (EntityId v : record.vbase_layout->virtual_bases)
      if (dynamic(v)) {
        table({v, {}}, v);
        nonvirtual_tables({v, {}}, v);
      }
    if (d && next != d->group.size()) laid_out = false;
    out.groups.push_back(std::move(g));
    return std::uint32_t(out.groups.size() - 1);
  };
  const auto address_point = [&](std::uint32_t g, std::uint64_t pos) {
    const auto& tables = out.groups[g].tables;
    const auto at = std::ranges::find(tables, pos, &VirtualBaseModel::Table::position);
    if (at == tables.end()) laid_out = false;
    return VttEntry{g == 0 ? std::nullopt : std::optional(g - 1), at == tables.end() ? 0 : at->address_point};
  };
  group(c, 0, false, false);
  for (const auto& t : out.groups.front().tables | std::views::drop(1))
    if (!t.in_vtt) out.static_vptrs.push_back({t.position, t.address_point});
  // §2.6.2: the VTT of `k` at `pos`, whose tables are in group `g`.
  const auto vtt = [&](this auto&& self, EntityId k, std::uint64_t pos, std::uint32_t g, bool at_top) -> void {
    out.vtt.push_back(address_point(g, pos));
    const auto& record = classes.rec(k);
    // Part 2: the sub-VTTs of the nonvirtual bases with virtual bases.
    for (std::uint32_t i = 0; i < record.bases.size(); ++i) {
      const auto& base = record.bases[i];
      if (base.virtual_ || !has_vbases(base.cls)) continue;
      const std::uint64_t at = pos + offsets_of(k)[i];
      if (at_top) out.nonvirtual_sub_vtts.emplace(base.cls, std::uint32_t(out.vtt.size()));
      self(base.cls, at, group(base.cls, at, true, false), false);
    }
    // Part 3: the secondary virtual pointers, in preorder, each virtual base once: of each dynamic
    // subobject that is not a nonvirtual primary base, and that has virtual bases or is in one.
    std::set<EntityId> visited;
    const auto walk = [&](this auto&& walk, EntityId x, std::uint64_t xpos, std::optional<EntityId> anchor,
                          std::uint64_t anchor_pos) -> void {
      const auto& r = classes.rec(x);
      const auto shared = primary(x);
      for (std::uint32_t i = 0; i < r.bases.size(); ++i) {
        const auto& base = r.bases[i];
        std::uint64_t at = 0;
        auto base_anchor = anchor;
        auto base_anchor_pos = anchor_pos;
        if (base.virtual_) {
          if (!visited.insert(base.cls).second) continue;
          at = base_anchor_pos = vpos(base.cls);
          base_anchor = base.cls;
        } else {
          at = xpos + offsets_of(x)[i];
        }
        if (dynamic(base.cls) && (base.virtual_ || shared != i) && (has_vbases(base.cls) || base_anchor)) {
          if (at_top) {
            const auto& layout = *record.vbase_layout;
            const auto vbase = base_anchor ? layout.vbase_index(*base_anchor) : std::nullopt;
            if (base_anchor && !vbase) laid_out = false;
            out.vtt_vptrs.push_back({vbase, at - base_anchor_pos, std::uint32_t(out.vtt.size())});
          }
          out.vtt.push_back(address_point(g, at));
        }
        walk(base.cls, at, base_anchor, base_anchor_pos);
      }
    };
    walk(k, pos, std::nullopt, pos);
    // Part 4, at the top: the virtual bases' VTTs.
    if (at_top)
      for (EntityId v : record.vbase_layout->virtual_bases)
        if (has_vbases(v)) {
          out.virtual_sub_vtts.emplace(v, std::uint32_t(out.vtt.size()));
          self(v, vpos(v), group(v, vpos(v), true, true), false);
        }
  };
  vtt(c, 0, 0, true);
  if (!laid_out) return std::nullopt;
  return out;
}

bool lower_derived_destructor_body(sema::World& world, FunctionDef& complete,
                                  const parse::Program::DerivedVirtualDestructor& layout, EntityId base_entry) {
  const auto& tree = world.ins.ast;
  const auto& body = complete.body;
  if (!complete.this_type || body.tree == ast::NodeId::none || !tree.is<ast::Destructor>(body.tree) ||
      world.ins.seqs.size(body.locals) != 0 || world.ins.seqs.size(body.closures) != 0) return false;
  const auto destructor = tree.get<ast::Destructor>(body.tree);
  if (!tree.is<ast::Compound>(destructor.body.id) ||
      !tree.children(tree.get<ast::Compound>(destructor.body.id).stmts).empty()) return false;
  const auto members = tree.children(destructor.members);
  if (members.size() != 1 || !tree.is<ast::DestroyMember>(members.front().id)) return false;
  const auto base = tree.get<ast::DestroyMember>(members.front().id);
  const auto base_type = world.types.class_type(layout.base);
  if (base.field != ~std::uint32_t{0} || base.destructor != layout.base_destructor ||
      world.types.canonical(base.type) != world.types.canonical(base_type)) return false;

  // The only epilogue operation is a direct D2 call on the certified offset-zero primary base.
  ast::Builder b(world.ins);
  const auto prvalue = [](QualType type) { return ast::ExprInfo{type, ast::ValueCategory::prvalue, 0}; };
  const ast::Child receiver{b.add(ast::This{prvalue(*complete.this_type)}, 0), 0};
  const ast::Child address{b.add(ast::ImplicitConversion{prvalue(world.types.pointer(base_type)),
      ast::ConversionKind::pointer, EntityId::none, receiver}, 0), 0};
  const auto void_type = world.types.builtin(sema::Builtin::void_);
  const ast::Child destroy{b.add(ast::MemberCall{prvalue(void_type), base_entry, address, b.list({})}, 0), 0};
  const ast::Child epilogue{b.add(ast::ExprStmt{destroy}, 0), 0};
  const ast::Child compound{b.add(ast::Compound{b.list({epilogue})}, 0), 0};
  complete.body.tree = b.commit(ast::Child{b.add(ast::Destructor{compound, b.list({})}, 0), 0}).id;
  return true;
}

// The deallocation function a virtual destructor's deleting entry calls ([class.dtor]/16): the
// class's own usual one that sema recorded on the destructor's body, else the global sized one,
// `global`. Whether it takes the size after the storage.
struct DeletingRelease {
  ast::DeclSema function;
  bool sized = true;
  bool global = true;
};
DeletingRelease deleting_release(const sema::World& world, const ast::BodySema& body, const ast::DeclSema& global) {
  const auto& tree = world.ins.ast;
  ast::NodeId root = body.tree;
  // A function-try-block's protected region holds the destructor body ([except.pre]).
  if (root != ast::NodeId::none && tree.is<ast::Compound>(root)) {
    const auto statements = tree.children(tree.get<ast::Compound>(root).stmts);
    if (statements.size() == 1 && tree.is<ast::TryBlock>(statements.front().id))
      root = tree.get<ast::TryBlock>(statements.front().id).body.id;
  }
  if (root == ast::NodeId::none || !tree.is<ast::Destructor>(root)) return {global};
  const auto destructor = tree.get<ast::Destructor>(root);
  if (destructor.deallocation == EntityId::none) return {global};
  ast::DeclSema own{};
  own.kind = ast::DeclKind::function;
  own.entity = destructor.deallocation;
  own.type = world.entities.rec(destructor.deallocation).type;
  return {own, destructor.deallocation_sized, false};
}

ast::BodySema deleting_destructor_body(sema::World& world, const FunctionDef& complete,
                                      const DeletingRelease& deallocation, std::uint64_t object_size) {
  const ast::DeclSema& deallocator = deallocation.function;
  ast::Builder b(world.ins);
  const auto prvalue = [](QualType type) { return ast::ExprInfo{type, ast::ValueCategory::prvalue, 0}; };
  const auto void_type = world.types.builtin(sema::Builtin::void_);
  const auto size_type = world.types.builtin(world.target.size_type);
  const ast::Child receiver{b.add(ast::This{prvalue(*complete.this_type)}, 0), 0};
  const ast::Child destroy{b.add(ast::MemberCall{prvalue(void_type), complete.entity, receiver, b.list({})}, 0), 0};
  const ast::Child address{b.add(ast::ImplicitConversion{prvalue(world.types.pointer(void_type)),
      ast::ConversionKind::pointer, EntityId::none, receiver}, 0), 0};
  const ast::Child size{b.add(ast::Literal{prvalue(size_type), world.values.integer(size_type, object_size)}, 0), 0};
  const ast::Child callee{b.add(ast::DeclRef{{deallocator.type, ast::ValueCategory::lvalue, 0}, deallocator.entity}, 0), 0};
  const ast::Child release{b.add(ast::Call{prvalue(void_type), deallocator.entity, callee,
                                           deallocation.sized ? b.list({address, size}) : b.list({address})}, 0), 0};
  const ast::Child statements[] = {{b.add(ast::ExprStmt{destroy}, 0), 0}, {b.add(ast::ExprStmt{release}, 0), 0}};
  ast::BodySema body = complete.body;  // the certified definition has no parameters, locals or closures
  body.tree = b.commit(ast::Child{b.add(ast::Compound{b.list(statements)}, 0), 0}).id;
  return body;
}

bool unwind_scalar(const sema::Types& types, QualType type, bool allow_void = false) {
  const auto t = types.rec(type);
  if (t.kind == sema::TypeKind::pointer || t.kind == sema::TypeKind::enum_) return true;
  if (t.kind != sema::TypeKind::builtin) return false;
  using B = ast::Builtin;
  return ast::is_integral(t.builtin) || t.builtin == B::float_ || t.builtin == B::double_ ||
         t.builtin == B::nullptr_t || (allow_void && t.builtin == B::void_);
}

bool unwind_scalar_parameters(const sema::Types& types, const sema::TypeRec& f) {
  return f.kind == sema::TypeKind::function && !f.variadic && f.fn_cv == sema::Cv::none &&
         f.fn_ref == ast::RefQual::none &&
         std::ranges::all_of(f.params, [&](QualType t) { return unwind_scalar(types, t); });
}

bool unwind_scalar_prototype(const sema::Types& types, QualType type) {
  const auto f = types.rec(type);
  return unwind_scalar_parameters(types, f) && unwind_scalar(types, f.inner, true);
}

bool unwind_indirect_callee(const sema::Types& types, const ast::Ast& tree, ast::NodeId callee) {
  return ast::dispatch<ast::Nodes>(ast::kind_of(callee), [&]<class T>(std::type_identity<T>) {
    if constexpr (requires(T n) { n.info; }) {
      const auto info = tree.get<T>(callee).info;
      const auto type = types.rec(info.type);
      return info.category == ast::ValueCategory::prvalue && type.kind == sema::TypeKind::pointer &&
             unwind_scalar_prototype(types, type.inner);
    } else {
      return false;
    }
  });
}

// Every subobject of this aggregate can start and end its lifetime without a cleanup.
bool unwind_scalar_aggregate(parse::Program& program, QualType type) {
  const auto& types = program.world().types;
  if (!types.is_class(type)) return false;
  const auto* record = program.classes().find(types.class_of(type));
  return record && record->defined && !record->user_ctors && !record->closure && !record->union_ &&
         !record->polymorphic && record->bases.empty() && record->destructor_usable &&
         record->destructor == EntityId::none &&
         std::ranges::all_of(record->fields, [&](const sema::FieldRec& field) {
           return unwind_scalar(types, field.type);
         });
}

// The result has no exceptional cleanup even if its initialization has started. Native lowering
// still checks the target's result classification and transports the result as usual.
bool unwind_aggregate_result(parse::Program& program, QualType type) {
  if (!unwind_scalar_aggregate(program, type)) return false;
  const auto cls = program.world().types.class_of(type);
  const auto& record = program.classes().rec(cls);
  return !record.fields.empty() && !record.unapplied_layout && record.unnamed_bit_fields.empty() &&
         program.classes().trivial_for_calls(cls, ast::CallTriviality::itanium) &&
         std::ranges::none_of(record.fields, [](const sema::FieldRec& field) {
           return field.bit_width || field.no_unique_address;
         });
}

// Prove a subset of the typed tree. Static initialization, calls with separately analysed
// default arguments, and any unfamiliar operation need their own proof. NewObject stays out:
// releasing its storage when the initializer throws ([expr.new]/28, #1135) needs a landing pad,
// which only a frame with `unwind_cleanups` has.
using UnwindNodes = ast::closed_list<
    ast::Compound, ast::Return, ast::ExprStmt, ast::If, ast::While, ast::Do, ast::For, ast::Break,
    ast::Continue, ast::DeclStmt, ast::LocalVar, ast::CondDecl, ast::Switch, ast::Case, ast::Default,
    ast::Label, ast::Goto, ast::Literal, ast::DeclRef, ast::LocalRef, ast::Paren, ast::Unary,
    ast::Binary, ast::OrderedBinary, ast::Assign, ast::Conditional, ast::Subscript, ast::Call, ast::Member,
    ast::NewArray, ast::DeleteArray, ast::ImplicitConversion, ast::InitList, ast::DefaultMemberInit,
    ast::Materialize, ast::This, ast::ValueInit, ast::DefaultInit, ast::Throw, ast::DynamicCastVoid,
    ast::DynamicCastPointer, ast::BitCast>;
using UnwindAggregateNodes =
    ast::closed_list<ast::InitList, ast::LocalRef, ast::Materialize, ast::Paren, ast::BitCast>;

enum class UnwindContext { function, cleanup_initializer, default_member };

bool unwind_body_node(parse::Program& program, ast::NodeId node, bool& has_throw,
                      UnwindContext context = UnwindContext::function) {
  if (node == ast::NodeId::none) return true;
  const bool initializer = context == UnwindContext::cleanup_initializer;
  auto& world = program.world();
  const auto& tree = world.ins.ast;
  return ast::dispatch<ast::Nodes>(ast::kind_of(node), [&]<class T>(std::type_identity<T>) {
    if constexpr (!UnwindNodes::contains<T>) {
      return false;
    } else {
      if constexpr (std::is_same_v<T, ast::Call> || std::is_same_v<T, ast::NewArray> ||
                    std::is_same_v<T, ast::DeleteArray> || std::is_same_v<T, ast::Throw>)
        if (initializer) return false;
      const T n = tree.get<T>(node);
      if constexpr (std::is_same_v<T, ast::DeclRef>) {
        if (n.reference || (!unwind_scalar(world.types, n.info.type) &&
                            !unwind_scalar_prototype(world.types, n.info.type))) return false;
      } else if constexpr (requires { n.info; }) {
        if (!unwind_scalar(world.types, n.info.type, true)) {
          if constexpr (!UnwindAggregateNodes::contains<T>) return false;
          else if (initializer || !unwind_scalar_aggregate(program, n.info.type)) return false;
        }
      }
      if constexpr (std::is_same_v<T, ast::Return>) {
        // A named aggregate result can copy its source without calling a constructor.
        if (n.value.id != ast::NodeId::none && tree.is<ast::ImplicitConversion>(n.value.id)) {
          const auto copy = tree.get<ast::ImplicitConversion>(n.value.id);
          if (world.types.is_class(copy.info.type)) {
            if (initializer || copy.function != EntityId::none || copy.conversion != ast::ConversionKind::lvalue_to_rvalue ||
                !unwind_aggregate_result(program, copy.info.type)) return false;
            ast::NodeId source = copy.operand.id;
            if (source != ast::NodeId::none && tree.is<ast::ImplicitConversion>(source)) {
              const auto cast = tree.get<ast::ImplicitConversion>(source);
              // [stmt.return]: implicit move's qualification changes category but still names
              // the same object. Its operand must pass the ordinary lifetime proof.
              if (cast.function == EntityId::none && cast.conversion == ast::ConversionKind::qualification &&
                  cast.info.category == ast::ValueCategory::xvalue &&
                  sema::Types::unqualified(world.types.canonical(cast.info.type)) ==
                      sema::Types::unqualified(world.types.canonical(copy.info.type)))
                source = cast.operand.id;
            }
            return unwind_body_node(program, source, has_throw, context);
          }
        }
      } else if constexpr (std::is_same_v<T, ast::LocalVar>) {
        if (n.destructor != EntityId::none) return false;
      } else if constexpr (std::is_same_v<T, ast::Member>) {
        // A selected default can read another field directly from its construction object.
        if (initializer || n.reference || (n.arrow && !tree.is<ast::This>(n.object.id))) return false;
      } else if constexpr (std::is_same_v<T, ast::DefaultMemberInit>) {
        if (initializer) return false;
      } else if constexpr (std::is_same_v<T, ast::This>) {
        if (context != UnwindContext::default_member) return false;
      } else if constexpr (std::is_same_v<T, ast::Materialize>) {
        if (!world.types.is_class(n.info.type) || n.destructor != EntityId::none || n.extended) return false;
      } else if constexpr (std::is_same_v<T, ast::BitCast>) {
        if (!n.supported) return false;
      } else if constexpr (std::is_same_v<T, ast::Call>) {
        if (n.callee.id == ast::NodeId::none) return false;
        if (n.function == EntityId::none) {
          // The pointer type supplies the prototype. Its expression and the arguments still
          // need the same recursive lifetime proof below.
          if (!unwind_indirect_callee(world.types, tree, n.callee.id)) return false;
        } else {
          if (!tree.is<ast::DeclRef>(n.callee.id)) return false;
          const auto callee = tree.get<ast::DeclRef>(n.callee.id);
          const auto& f = world.entities.rec(n.function);
          if (callee.entity != n.function || f.kind != sema::EntityKind::function || f.templ != EntityId::none ||
              !program.is_namespace(f.scope) || !unwind_scalar_prototype(world.types, callee.info.type)) return false;
        }
      } else if constexpr (std::is_same_v<T, ast::NewArray>) {
        // The allocation may throw before any element lifetime starts.
        if (n.element_init.id == ast::NodeId::none || !tree.is<ast::DefaultInit>(n.element_init.id)) return false;
        const auto allocate = world.allocation_function(sema::AllocationFunction::allocate, /*array=*/true);
        if (n.allocation.id == ast::NodeId::none || !tree.is<ast::Call>(n.allocation.id) ||
            tree.get<ast::Call>(n.allocation.id).function != allocate.entity)
          return false;
      } else if constexpr (std::is_same_v<T, ast::DeleteArray>) {
        // The typed scalar array has no element cleanup. The operand still has to pass the
        // recursive proof, and the only call made by deletion is the usual noexcept deallocator.
        const auto release = world.allocation_function(sema::AllocationFunction::deallocate, /*array=*/true);
        if (n.operand.id == ast::NodeId::none || n.function != release.entity) return false;
      } else if constexpr (std::is_same_v<T, ast::ImplicitConversion>) {
        if (n.function != EntityId::none || n.conversion == ast::ConversionKind::user_defined) return false;
      } else if constexpr (std::is_same_v<T, ast::Throw>) {
        if (n.operand.id == ast::NodeId::none) return false;
        has_throw = true;  // the runtime-reachable operation checks the exact exception type
      }
      const auto children = std::is_same_v<T, ast::DefaultMemberInit> ? UnwindContext::default_member : context;
      bool safe = true;
      ast::for_each_ref(n, [&]<class H>(const H& h) {
        if constexpr (std::is_same_v<H, ast::NodeId>) safe = safe && unwind_body_node(program, h, has_throw, children);
        else if constexpr (std::is_same_v<H, ast::ChildList>)
          for (ast::Child c : tree.children(h)) safe = safe && unwind_body_node(program, c.id, has_throw, children);
      });
      return safe;
    }
  });
}

UnwindEligibility cleanup_free_definition(parse::Program& program, const ast::DeclSema& d, const ast::BodySema& body) {
  using enum UnwindEligibility;
  auto& world = program.world();
  const auto prototype = world.types.rec(d.type);
  if (!unwind_scalar_parameters(world.types, prototype) || prototype.fn_noexcept ||
      (!unwind_scalar(world.types, prototype.inner, true) && !unwind_aggregate_result(program, prototype.inner)) ||
      d.contracts != ast::NodeId::none || body.tree == ast::NodeId::none || world.ins.seqs.size(body.closures) != 0)
    return none;
  const auto& entity = world.entities.rec(d.entity);
  if (entity.kind != sema::EntityKind::function || entity.templ != EntityId::none || !program.is_namespace(entity.scope) ||
      (entity.linkage != ast::Linkage::external && entity.linkage != ast::Linkage::internal) ||
      sema::is_allocation_name(world.ins.names.spelling(entity.name))) return none;
  if (!std::ranges::all_of(world.ins.seqs.elements(body.locals), [&](const ast::LocalRec& local) {
        return local.entity == EntityId::none &&
               (unwind_scalar(world.types, local.type) || unwind_scalar_aggregate(program, local.type)) &&
               (local.decl == ast::NodeId::none || world.ins.ast.is<ast::LocalVar>(local.decl));
      })) return none;
  bool has_throw = false;
  if (!unwind_body_node(program, body.tree, has_throw)) return none;
  return has_throw ? cleanup_free_with_throw : cleanup_free;
}

bool hosted_void_definition(parse::Program& program, const ast::DeclSema& d, const ast::BodySema& body) {
  auto& world = program.world();
  const auto& tree = world.ins.ast;
  const auto& definition = world.entities.rec(d.entity);
  const auto fn = world.types.rec(d.type);
  return definition.kind == sema::EntityKind::function && definition.templ == EntityId::none &&
         program.is_namespace(definition.scope) && definition.linkage == ast::Linkage::external &&
         unwind_scalar_prototype(world.types, d.type) && !fn.fn_noexcept &&
         world.types.is(fn.inner, sema::Builtin::void_) && d.contracts == ast::NodeId::none &&
         !(d.flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) &&
         world.ins.seqs.size(body.closures) == 0 && body.tree != ast::NodeId::none && tree.is<ast::Compound>(body.tree);
}

EntityId hosted_external_call(parse::Program& program, ast::NodeId at, sema::Builtin result) {
  const auto& world = program.world();
  const auto& tree = world.ins.ast;
  if (at == ast::NodeId::none || !tree.is<ast::Call>(at)) return EntityId::none;
  const auto call = tree.get<ast::Call>(at);
  if (call.function == EntityId::none || call.callee.id == ast::NodeId::none ||
      !tree.is<ast::DeclRef>(call.callee.id) || !tree.children(call.args).empty()) return EntityId::none;
  const auto& entity = world.entities.rec(call.function);
  const auto callee = tree.get<ast::DeclRef>(call.callee.id);
  const auto prototype = world.types.rec(callee.info.type);
  if (callee.reference || callee.entity != call.function || entity.kind != sema::EntityKind::function ||
      entity.templ != EntityId::none || !program.is_namespace(entity.scope) || entity.linkage != ast::Linkage::external ||
      !unwind_scalar_prototype(world.types, callee.info.type) || prototype.fn_noexcept ||
      !world.types.is(prototype.inner, result) || !prototype.params.empty()) return EntityId::none;
  return call.function;
}

std::optional<ast::LocalVar> single_local(const ast::Ast& tree, ast::NodeId statement) {
  if (!tree.is<ast::DeclStmt>(statement)) return std::nullopt;
  const auto declarations = tree.children(tree.get<ast::DeclStmt>(statement).decls);
  if (declarations.size() != 1 || !tree.is<ast::LocalVar>(declarations.front().id)) return std::nullopt;
  return tree.get<ast::LocalVar>(declarations.front().id);
}

// One aggregate local followed by an external void call. The initializer has no calls,
// throwing operations, class temporaries, or partially constructed class subobjects.
ast::NodeId hosted_cleanup_call(parse::Program& program, const ast::DeclSema& d, const ast::BodySema& body) {
  if (!hosted_void_definition(program, d, body)) return ast::NodeId::none;
  const auto& world = program.world();
  const auto& tree = world.ins.ast;
  const auto statements = tree.children(tree.get<ast::Compound>(body.tree).stmts);
  if (statements.size() != 2 || !tree.is<ast::ExprStmt>(statements[1].id)) return ast::NodeId::none;
  const auto local = single_local(tree, statements.front().id);
  if (!local || local->destructor == EntityId::none || local->init.id == ast::NodeId::none ||
      !tree.is<ast::InitList>(local->init.id)) return ast::NodeId::none;
  const auto type = world.ins.seqs.at(body.locals, local->local).type;
  if (!world.types.is_class(type)) return ast::NodeId::none;
  const auto& record = program.classes().rec(world.types.class_of(type));
  if (!record.destructor_noexcept.value_or(false) || record.virtual_destructor) return ast::NodeId::none;
  bool has_throw = false;
  for (auto element : tree.children(tree.get<ast::InitList>(local->init.id).elems))
    if (!unwind_body_node(program, element.id, has_throw, UnwindContext::cleanup_initializer)) return ast::NodeId::none;
  const auto call = tree.get<ast::ExprStmt>(statements[1].id).expr.id;
  return hosted_external_call(program, call, sema::Builtin::void_) != EntityId::none ? call : ast::NodeId::none;
}

// Prove the whole handler occurrence while it still has C++ types and lifetime information.
// Neither a call-name spelling nor an untyped shape certifies the callee.
std::optional<HostedCatch> hosted_catch(parse::Program& program, const ast::DeclSema& d, const ast::BodySema& body) {
  const auto& world = program.world();
  const auto& tree = world.ins.ast;
  auto sole_statement = [&](ast::NodeId id) {
    if (id == ast::NodeId::none || !tree.is<ast::Compound>(id)) return ast::NodeId::none;
    const auto stmts = tree.children(tree.get<ast::Compound>(id).stmts);
    return stmts.size() == 1 ? stmts.front().id : ast::NodeId::none;
  };
  const auto trial = sole_statement(body.tree);
  if (trial == ast::NodeId::none || !tree.is<ast::TryBlock>(trial)) return std::nullopt;
  auto prototype = [&](QualType q) {
    const auto f = world.types.rec(q);
    return f.kind == sema::TypeKind::function && !f.variadic && !f.fn_noexcept &&
           f.fn_cv == sema::Cv::none && f.fn_ref == ast::RefQual::none &&
           world.types.is(f.inner, sema::Builtin::int_) && f.params.size() == 1 &&
           world.types.is(f.params.front(), sema::Builtin::int_);
  };
  auto namespace_function = [&](EntityId id) {
    const auto& e = world.entities.rec(id);
    return e.kind == sema::EntityKind::function && e.templ == EntityId::none && program.is_namespace(e.scope) &&
           (e.linkage == ast::Linkage::external || e.linkage == ast::Linkage::internal);
  };
  if (!namespace_function(d.entity) || !prototype(d.type) ||
      (d.flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) ||
      d.contracts != ast::NodeId::none || world.ins.seqs.size(body.closures) != 0)
    return std::nullopt;
  const auto local_count = world.ins.seqs.size(body.locals);
  if (local_count < 1 || local_count > 2) return std::nullopt;
  const auto local = world.ins.seqs.at(body.locals, 0);
  if (local.entity != EntityId::none || local.decl != ast::NodeId::none ||
      sema::Types::is_volatile(world.types.canonical(local.type)))
    return std::nullopt;

  auto return_value = [&](ast::NodeId id) {
    const auto statement = sole_statement(id);
    return statement != ast::NodeId::none && tree.is<ast::Return>(statement)
        ? tree.get<ast::Return>(statement).value.id : ast::NodeId::none;
  };
  auto reads_local = [&](ast::NodeId value, std::uint32_t index) {
    if (value == ast::NodeId::none || !tree.is<ast::ImplicitConversion>(value)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(value);
    return read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.operand.id != ast::NodeId::none &&
           tree.is<ast::LocalRef>(read.operand.id) && tree.get<ast::LocalRef>(read.operand.id).local == index;
  };
  const auto block = tree.get<ast::TryBlock>(trial);
  const auto handlers = tree.children(block.handlers);
  if (handlers.size() != 1 || !tree.is<ast::Handler>(handlers.front().id)) return std::nullopt;
  const auto handler = tree.get<ast::Handler>(handlers.front().id);
  const auto caught_result = return_value(handler.body.id);
  std::optional<std::uint32_t> int_binding;
  if (handler.kind == ast::HandlerKind::catch_all) {
    if (local_count != 1 || caught_result == ast::NodeId::none || !tree.is<ast::Literal>(caught_result) ||
        !world.types.is(tree.get<ast::Literal>(caught_result).info.type, sema::Builtin::int_))
      return std::nullopt;
  } else if (handler.kind == ast::HandlerKind::typed) {
    const auto type = world.types.canonical(handler.type);
    if (local_count != 2 || handler.local != 1 || !world.types.is(type, sema::Builtin::int_) ||
        sema::Types::is_volatile(type) || caught_result == ast::NodeId::none)
      return std::nullopt;
    auto value = caught_result;
    if (tree.is<ast::ImplicitConversion>(value)) {
      // A sugared int alias can add an identity integral conversion to the lvalue read.
      const auto conversion = tree.get<ast::ImplicitConversion>(value);
      const auto operand = conversion.operand.id;
      if (conversion.conversion == ast::ConversionKind::integral && world.types.is(conversion.info.type, sema::Builtin::int_) &&
          operand != ast::NodeId::none && tree.is<ast::ImplicitConversion>(operand) &&
          world.types.is(tree.get<ast::ImplicitConversion>(operand).info.type, sema::Builtin::int_))
        value = operand;
    }
    if (!reads_local(value, handler.local)) return std::nullopt;
    int_binding = handler.local;
  } else {
    return std::nullopt;
  }

  const auto value = return_value(block.body.id);
  if (value == ast::NodeId::none || !tree.is<ast::Call>(value)) return std::nullopt;
  const auto call = tree.get<ast::Call>(value);
  if (call.function == EntityId::none || call.callee.id == ast::NodeId::none ||
      !tree.is<ast::DeclRef>(call.callee.id) || !namespace_function(call.function) ||
      world.entities.rec(call.function).linkage != ast::Linkage::external)
    return std::nullopt;
  const auto callee = tree.get<ast::DeclRef>(call.callee.id);
  if (callee.reference || callee.entity != call.function || !prototype(callee.info.type)) return std::nullopt;
  const auto args = tree.children(call.args);
  if (args.size() != 1 || !reads_local(args.front().id, 0)) return std::nullopt;
  return HostedCatch{call.function, int_binding};
}

bool names_tu_local(parse::Program& program, QualType type, bool include_value_types = false);
bool names_tu_local(parse::Program& program, EntityId entity, bool include_value_types = false);

bool names_tu_local(parse::Program& program, const ast::TemplateArg& arg, bool include_value_types) {
  switch (arg.kind) {
  case ast::TemplateArgKind::type: return names_tu_local(program, arg.type, include_value_types);
  case ast::TemplateArgKind::value: {
    if (include_value_types && names_tu_local(program, arg.type, true)) return true;
    const auto& world = program.world();
    const auto& in = world.ins;
    if (!ast::is_pointer(in, arg.type) || !in.values.is<ast::VLvalue>(arg.value)) return false;
    const auto address = in.values.get<ast::VLvalue>(arg.value);
    if (!in.values.is<ast::VEntity>(address.base)) return false;
    const auto& object = world.entities.rec(in.values.get<ast::VEntity>(address.base).entity);
    // An object pointer can name TU-local storage even when its pointer type is public.
    return object.kind == sema::EntityKind::variable &&
           (object.linkage == ast::Linkage::internal || names_tu_local(program, object.scope, include_value_types));
  }
  case ast::TemplateArgKind::template_: return names_tu_local(program, arg.templ, include_value_types);
  case ast::TemplateArgKind::pack:
    return std::ranges::any_of(program.world().ins.seqs.elements(arg.elems), [&](const ast::TemplateArg& element) {
      return names_tu_local(program, element, include_value_types);
    });
  }
  return false;
}

// Look through nominal owners and encoded template arguments, without inspecting class definitions.
bool names_tu_local(parse::Program& program, EntityId entity, bool include_value_types) {
  auto& entities = program.world().entities;
  while (entity != EntityId::none) {
    if (program.is_namespace(entity)) return parse::Program::unnamed(program.namespace_path(entity));
    const auto& r = entities.rec(entity);
    // A variable is the scope of its initializer's closures (#338).
    const bool variable = r.kind == sema::EntityKind::variable;
    if (variable && r.linkage == ast::Linkage::internal) return true;
    // A TU-local closure type (docs/design/closures.md, decision 4), as of a lambda in an
    // unevaluated operand of a declaration (#1549).
    if (r.kind == sema::EntityKind::class_ && r.lambda_signature != sema::Fp128{} && r.linkage == ast::Linkage::internal)
      return true;
    if (!variable && r.kind != sema::EntityKind::class_ && r.kind != sema::EntityKind::enum_ &&
        r.kind != sema::EntityKind::class_template && r.kind != sema::EntityKind::alias_template)
      return false;
    if (std::ranges::any_of(r.args, [&](const ast::TemplateArg& arg) {
          return names_tu_local(program, arg, include_value_types);
        }))
      return true;
    entity = r.scope;
  }
  return false;
}

bool names_tu_local(parse::Program& program, QualType type, bool include_value_types) {
  const auto r = program.world().types.rec(type);
  switch (r.kind) {
  case sema::TypeKind::class_:
  case sema::TypeKind::enum_: return names_tu_local(program, r.entity, include_value_types);
  case sema::TypeKind::pointer:
  case sema::TypeKind::reference:
  case sema::TypeKind::array: return names_tu_local(program, r.inner, include_value_types);
  case sema::TypeKind::member_pointer:
    return names_tu_local(program, r.member_owner, include_value_types) ||
           names_tu_local(program, r.inner, include_value_types);
  case sema::TypeKind::function:
    return names_tu_local(program, r.inner, include_value_types) ||
           std::ranges::any_of(r.params, [&](QualType param) {
             return names_tu_local(program, param, include_value_types);
           });
  default: return false;
  }
}

// Whether an entity is a closure of a constraint-expression or in one, or it or a class it is a
// member of has an argument that names one. Nothing names it outside that constraint, where it is called in
// constant expressions only (docs/design/closures.md).
bool names_constraint_closure(parse::Program& program, EntityId entity) {
  auto& world = program.world();
  const auto in_type = [&](this auto&& self, QualType type) -> bool {
    const auto t = world.types.rec(type);
    switch (t.kind) {
      using enum sema::TypeKind;
    case pointer: case reference: case array: return self(t.inner);
    case member_pointer: return self(t.member_owner) || self(t.inner);
    case function: return self(t.inner) || std::ranges::any_of(t.params, self);
    case class_: return names_constraint_closure(program, t.entity);
    default: return false;
    }
  };
  const auto in_arg = [&](this auto&& self, const ast::TemplateArg& a) -> bool {
    if (a.kind == ast::TemplateArgKind::pack) return std::ranges::any_of(world.ins.seqs.elements(a.elems), self);
    return a.kind == ast::TemplateArgKind::type && in_type(a.type);
  };
  while (entity != EntityId::none) {
    const auto& r = world.entities.rec(entity);
    if (std::ranges::any_of(r.args, in_arg)) return true;
    const bool closure = r.kind == sema::EntityKind::class_ && !r.unnamed_type_ordinal && world.ins.names.spelling(r.name).empty();
    if (closure && (program.is_namespace(r.scope) || world.entities.rec(r.scope).kind == sema::EntityKind::class_)) return true;
    entity = r.scope;
  }
  return false;
}

// Each group resolves the declarations its peer ABI checks read. Ownership and
// exemptions granted by another class are applied after all groups have contributed.
std::vector<PeerVirtualClass> peer_virtual_classes(parse::Program& program, sema::World& world) {
  const auto& classes = program.classes();
  if (!classes.has_virtual_layouts()) return {};
  std::vector<PeerVirtualClass> result;
  for (EntityId c : std::vector<EntityId>(classes.classes().begin(), classes.classes().end())) {
    const auto& record = classes.rec(c);
    if (!record.virtual_layout_unsupported && record.peer_automatic_primary_base == EntityId::none) continue;
    program.ensure_virtual_abi_declarations(c);
    PeerVirtualClass& fact = result.emplace_back();
    fact.cls = c;
    fact.definition = program.class_definition_item(c);
    fact.declaration = virtual_declaration(program, record);
    fact.automatic_base = record.peer_automatic_primary_base;
    fact.unsupported = record.virtual_layout_unsupported;
    for (const auto& member : record.members)
      if (member.is_virtual) fact.slots.push_back(member.entity);
    if (fact.automatic_base != EntityId::none) {
      fact.automatic_key = program.automatic_derived_vtable_key(c);
      if (fact.automatic_key && *fact.automatic_key != EntityId::none)
        if (const auto key = program.member_decl(*fact.automatic_key)) fact.table_location = ast::Loc{key->item, 0};
    }
    fact.destructor = program.derived_virtual_destructor_ownership(c);
    if (fact.destructor && fact.destructor->owns_derived_key)
      if (const auto key = program.member_decl(fact.destructor->destructor)) fact.table_location = ast::Loc{key->item, 0};
    if (!fact.unsupported || fact.automatic_base != EntityId::none || fact.destructor) continue;

    fact.producer_or_pure = program.peer_root_destructor_producer(c) || program.peer_pure_dispatch(c);
    if (const auto slots = sema::native_virtual_table_slots(record);
        slots && program.function_defined_before(slots->front(), program.end())) {
      if (!program.function_defined_before(slots->back(), program.end()) &&
          !program.has_unapplied_declaration_attributes(c) &&
          std::ranges::none_of(*slots, [&](EntityId f) { return program.has_unapplied_declaration_attributes(f); })) {
        fact.root_table = OwnedVirtualTable{sema::virtual_table_entity(world, c), {slots->begin(), slots->end()}};
        if (const auto key = program.member_decl(slots->front())) fact.table_location = ast::Loc{key->item, 0};
      }
      continue;
    }
    auto peer_member_declaration = [&](EntityId f) -> std::optional<ast::DeclSema> {
      if (program.function_defined_before(f, program.end())) {
        const auto def = program.declaration(f, program.end());
        const auto* owner = classes.find(world.entities.rec(f).scope);
        if (!def || !def->is_virtual || !(def->flags & sema::decl_flag::definition) ||
            (def->flags & (sema::decl_flag::inline_ | sema::decl_flag::deleted)) ||
            !owner || !sema::native_virtual_nonkey_member(*owner, f) ||
            (fact.defined_nonkey != EntityId::none && fact.defined_nonkey != f)) return std::nullopt;
        fact.defined_nonkey = f;
      }
      const auto d = program.member_decl(f);
      return d ? program.decl_sema(*d) : std::nullopt;
    };
    fact.consumer = sema::native_virtual_consumer(record, classes, world.types, peer_member_declaration);
  }
  return result;
}

std::optional<ast::Loc> merge_peer_virtual_classes(TranslationUnit& tu, sema::World& world,
                                                   std::span<const PeerVirtualClass> classes,
                                                   const std::set<EntityId>& uncertain_layouts,
                                                   auto&& attributed) {
  std::optional<ast::Loc> table_location;
  std::set<EntityId> primary_bases, destructor_classes;
  auto block = [&](const PeerVirtualClass& fact) {
    tu.virtual_emission_blocked = true;
    tu.virtual_declaration = fact.declaration;
  };
  for (const auto& fact : classes) {
    if (fact.automatic_base != EntityId::none) {
      if (uncertain_layouts.contains(fact.cls) || uncertain_layouts.contains(fact.automatic_base) || attributed(fact.cls) ||
          attributed(fact.automatic_base) || !fact.automatic_key) {
        block(fact);
        return {};
      }
      if (*fact.automatic_key != EntityId::none) {
        if (!claim_virtual_table(tu, {sema::virtual_table_entity(world, fact.cls), {*fact.automatic_key}, fact.automatic_base},
                                 fact.declaration)) return {};
        table_location = fact.table_location;
      }
      primary_bases.insert(fact.automatic_base);
    }
    if (const auto& destructor = fact.destructor) {
      if (uncertain_layouts.contains(fact.cls) || uncertain_layouts.contains(destructor->base) ||
          uncertain_layouts.contains(destructor->destructor) || uncertain_layouts.contains(destructor->base_destructor) ||
          attributed(fact.cls) || attributed(destructor->base)) {
        block(fact);
        return {};
      }
      destructor_classes.insert(fact.cls);
      destructor_classes.insert(destructor->base);
      if (destructor->owns_derived_key) {
        const auto deleting = destructor_variant(world, destructor->destructor, sema::EntityKind::deleting_destructor);
        if (!claim_virtual_table(tu, {sema::virtual_table_entity(world, fact.cls), {destructor->destructor, deleting},
                                      destructor->base, true}, fact.declaration)) return {};
        table_location = fact.table_location;
      }
    }
  }
  EntityId defined_nonkey = EntityId::none;
  for (const auto& fact : classes) {
    if (!fact.unsupported || fact.automatic_base != EntityId::none || primary_bases.contains(fact.cls) ||
        destructor_classes.contains(fact.cls)) continue;
    if (!uncertain_layouts.contains(fact.cls) && !attributed(fact.cls) && fact.producer_or_pure) continue;
    if (fact.root_table && !attributed(fact.cls)) {
      if (!claim_virtual_table(tu, *fact.root_table, fact.declaration)) return {};
      table_location = fact.table_location;
      continue;
    }
    if (fact.consumer && (fact.defined_nonkey == EntityId::none || defined_nonkey == EntityId::none ||
                          fact.defined_nonkey == defined_nonkey)) {
      if (fact.defined_nonkey != EntityId::none) defined_nonkey = fact.defined_nonkey;
      continue;
    }
    block(fact);
    return {};
  }
  return table_location;
}

// The runtime a definition's throw-expressions call, and the type information of each class
// they throw that the unit can describe (Itanium EH ABI §2.4). False when it throws nothing.
// Lowering refuses the throw of any other class.
template <class R>
bool certify_throws(ast::Interners& ins, TranslationUnit& tu, const FunctionDef& f, R& runtime,
                    const std::set<EntityId>& uncertain_layouts,
                    const std::set<EntityId>& classes_with_unapplied_rtti_abi,
                    const std::set<EntityId>& described_exception_classes) {
  bool throws = false;
  auto collect = [&](this auto&& visit, const ast::Red& node) -> void {
    if (node.is<ast::Throw>() && node.get<ast::Throw>().operand.id != ast::NodeId::none) {
      if (!tu.throw_runtime) tu.throw_runtime = runtime.throw_runtime();
      throws = true;
      const auto thrown = node.get<ast::Throw>();
      const EntityId cls = thrown.exception_class;
      // A described class's descriptor is the one its table names, emitted or referred to under
      // the table's rules, so the RTTI attributes that keep a staged class's own root descriptor
      // out do not apply to it (#2050).
      const bool described = described_exception_classes.contains(cls);
      if (cls != EntityId::none && !uncertain_layouts.contains(cls) &&
          (described || (thrown.staged && !classes_with_unapplied_rtti_abi.contains(cls))))
        runtime.class_throw(tu, cls, thrown.destructor, !described, ast::Loc{f.item, node.offset()});
    }
    node.for_each_child(visit);
  };
  collect(ast::Red(ins.ast, f.body.tree, f.body_offset));
  return throws;
}

// The class a handler names directly or by reference, or none ([except.handle]/3).
EntityId handler_class(const sema::Types& types, const ast::Handler& handler) {
  if (handler.kind != ast::HandlerKind::typed) return EntityId::none;
  const QualType object = types.referee(handler.type);
  return types.is_class(object) ? types.class_of(object) : EntityId::none;
}

// Certify the type information named by a function's typed handlers. A described class's
// descriptor is the one its table or `plain_rtti` names. The runtime already supplies the
// supported nonclass descriptors for value handlers.
template <class R>
void certify_handlers(sema::World& world, TranslationUnit& tu, FunctionDef& f, R& runtime,
                      const std::set<EntityId>& uncertain_layouts,
                      const std::set<EntityId>& described_exception_classes) {
  auto collect = [&](this auto&& visit, const ast::Red& node) -> void {
    if (node.is<ast::Handler>()) {
      const auto handler = node.get<ast::Handler>();
      const EntityId cls = handler_class(world.types, handler);
      if (cls != EntityId::none && described_exception_classes.contains(cls) && !uncertain_layouts.contains(cls)) {
        runtime.class_handler(tu, cls, ast::Loc{f.item, node.offset()});
        f.handler_types.push_back(world.types.class_type(cls));
        if (handler.parameter.id != ast::NodeId::none && tu.catch_runtime->object == EntityId::none)
          tu.catch_runtime->object = runtime.caught_object();
      } else if (handler.kind == ast::HandlerKind::typed && !world.types.is_reference(handler.type)) {
        const auto type = sema::Types::unqualified(world.types.canonical(handler.type));
        if (tu.catch_runtime->type_info.contains(type)) f.handler_types.push_back(type);
      }
    }
    node.for_each_child(visit);
  };
  collect(ast::Red(world.ins.ast, f.body.tree, f.body_offset));
  std::ranges::sort(f.handler_types);
  const auto [first, last] = std::ranges::unique(f.handler_types);
  f.handler_types.erase(first, last);
}

// Whether a body has a try block or a rethrow ([except.pre], [expr.throw]/4).
bool handles_exceptions(const ast::Interners& ins, const FunctionDef& f) {
  bool found = false;
  auto visit = [&](this auto&& self, const ast::Red& node) -> void {
    if (found) return;
    if (node.is<ast::TryBlock>() || (node.is<ast::Throw>() && node.get<ast::Throw>().operand.id == ast::NodeId::none)) {
      found = true;
      return;
    }
    node.for_each_child(self);
  };
  visit(ast::Red(ins.ast, f.body.tree, f.body_offset));
  return found;
}

// The definitions and declarations of the global namespace, in item order.
// What a definition's unwind eligibility keeps once the whole unit is known: its declarations'
// noexcept, inline and asm labels, and the external providers it relies on.
template <class R, class Provider, class Definition>
void validate_unwind(ast::Interners& ins, TranslationUnit& tu, FunctionDef& f, R& runtime, Provider& unwind_provider,
                     Definition& unwind_definition, const std::set<EntityId>& uncertain_layouts,
                     const std::set<EntityId>& classes_with_unapplied_rtti_abi,
                     const std::set<EntityId>& described_exception_classes) {
  if (f.unwind == UnwindEligibility::none) return;
  if (!unwind_definition(f)) {
    f.unwind = UnwindEligibility::none;
  } else if (f.unwind == UnwindEligibility::cleanup_free_with_throw) {
    certify_throws(ins, tu, f, runtime, uncertain_layouts, classes_with_unapplied_rtti_abi, described_exception_classes);
  } else if (f.unwind == UnwindEligibility::hosted_catch) {
    // An external provider supplies its own unwind coverage. A definition in this unit can
    // introduce intervening frames without it. The ordinary function type erases written noexcept.
    if (!unwind_provider(f.hosted_catch->callee))
      f.unwind = UnwindEligibility::none;
    else if (!tu.catch_runtime) tu.catch_runtime = runtime.catch_runtime();
  } else if (f.unwind == UnwindEligibility::hosted_cleanup) {
    const EntityId callee = ins.ast.get<ast::Call>(f.cleanup_call).function;
    if (!unwind_provider(callee))
      f.unwind = UnwindEligibility::none;
    else if (tu.cleanup_resume == EntityId::none) tu.cleanup_resume = runtime.resume();
  }
}

Special symbol_special(sema::EntityKind kind) {
  switch (kind) {
    case sema::EntityKind::virtual_table: return Special::virtual_table;
    case sema::EntityKind::type_info: return Special::type_info;
    case sema::EntityKind::constructor: return Special::constructor;
    case sema::EntityKind::destructor: return Special::destructor;
    case sema::EntityKind::deleting_destructor: return Special::deleting_destructor;
    case sema::EntityKind::base_object_destructor: return Special::base_object_destructor;
    case sema::EntityKind::base_object_constructor: return Special::base_object_constructor;
    case sema::EntityKind::this_adjusting_entry: return Special::this_adjusting_entry;
    case sema::EntityKind::vtt: return Special::vtt;
    default: return Special::none;
  }
}

// The this-adjusting entry that calls `target` with `this` moved by `adjustment` bytes (#1154),
// and then by the vcall offset `vcall` bytes before its vptr's address point (#1780).
EntityId adjusting_entry_entity(sema::World& world, EntityId target, std::int64_t adjustment, std::uint32_t vcall = 0) {
  const auto& t = world.entities.rec(target);
  sema::EntityRec r{.kind = sema::EntityKind::this_adjusting_entry, .name = t.name, .type = t.type, .scope = target};
  r.ordinal = std::uint32_t(-adjustment);
  r.vcall_offset = vcall;
  return world.entities.entity(std::move(r));
}

// Itanium C++ ABI §2.5.2: each virtual function or destructor entry defined here that a secondary
// table of its class reaches with `this` adjusted has a this-adjusting entry beside it, with its
// linkage, wherever the tables are (#1154).
template <class Declare>
void emit_adjusting_entries(TranslationUnit& tu, sema::World& world, const std::vector<DynamicClassEmission>& classes,
                            Declare& declare) {
  std::map<EntityId, const DynamicClassEmission*> by_class;
  for (const auto& record : classes)
    if (!record.primary.vcalls.empty() || !record.secondaries.empty()) by_class.emplace(record.cls, &record);
  if (by_class.empty()) return;
  for (std::size_t i = 0, n = tu.functions.size(); i < n; ++i) {
    const FunctionDef& f = tu.functions[i];
    if (f.adjusted_target != EntityId::none || f.body.tree == ast::NodeId::none) continue;
    const auto& r = world.entities.rec(f.entity);
    const auto owner = by_class.find(r.scope);
    if (owner == by_class.end()) continue;
    const auto reaches = [&](const sema::VirtualSlot& slot) {
      if (slot.pure) return false;
      switch (slot.kind) {
        case sema::VirtualSlotKind::function: return r.kind == sema::EntityKind::function && slot.function == f.entity;
        case sema::VirtualSlotKind::complete_destructor:
          return r.kind == sema::EntityKind::destructor && slot.function == f.entity;
        case sema::VirtualSlotKind::deleting_destructor:
          return r.kind == sema::EntityKind::deleting_destructor &&
                 destructor_variant(world, slot.function, sema::EntityKind::deleting_destructor) == f.entity;
      }
      return false;
    };
    // Its class's own group names every thunk any table names for it (Itanium C++ ABI §3.2.3).
    std::set<std::pair<std::int64_t, std::uint32_t>> adjustments;
    const auto collect = [&](const VirtualTableEntries& table) {
      for (std::size_t k = 0; k < table.slots.size(); ++k)
        if ((table.adjustment(k) != 0 || table.vcall(k) != 0) && reaches(table.slots[k]))
          adjustments.emplace(table.adjustment(k), table.vcall(k));
    };
    collect(owner->second->primary);
    for (const VirtualTableEntries& table : owner->second->secondaries) collect(table);
    for (const auto& [adjustment, vcall] : adjustments) {
      FunctionDef entry = tu.functions[i];
      entry.entity = entry.decl.entity = adjusting_entry_entity(world, f.entity, adjustment, vcall);
      declare(entry.decl, ast::Loc{f.item, f.body_offset});
      ast::Builder b(world.ins);
      entry.body.tree = b.commit(ast::Child{b.add(ast::Compound{b.list({})}, 0), 0}).id;
      entry.body.locals = world.ins.intern_seq(std::span<const ast::LocalRec>{});
      entry.body.closures = world.ins.intern_seq(std::span<const ast::ClosureDef>{});
      entry.guards.clear();
      entry.hosted_catch.reset();
      entry.cleanup_call = ast::NodeId::none;
      entry.constructor_table = entry.destructor_table = EntityId::none;
      entry.secondary_vptrs.clear();
      entry.address_point = 0;
      entry.vtt_parameter = false;
      entry.skipped_bases.clear();
      entry.vtt_vptrs.clear();
      entry.base_entries.clear();
      entry.vtt_table = EntityId::none;
      entry.unwind = f.unwind == UnwindEligibility::none ? UnwindEligibility::none : UnwindEligibility::cleanup_free;
      entry.adjusted_target = f.entity;
      entry.this_adjustment = adjustment;
      entry.vcall_offset = vcall;
      tu.functions.push_back(std::move(entry));
    }
  }
}

// The table owner is decided from all key definitions, inline declarations and table
// installations, in the order in which the unit contributes its class records.
template <class Declare>
void emit_dynamic_tables(TranslationUnit& tu, sema::World& world, const std::vector<DynamicClassEmission>& classes,
                         const std::vector<RttiShape>& plain_rtti, std::set<EntityId> peer_primary_bases,
                         const std::set<EntityId>& inline_declarations, const std::set<EntityId>& exception_classes,
                         Declare& declare) {
  if (classes.empty() && exception_classes.empty()) return;
  std::map<EntityId, const DynamicClassEmission*> by_class;
  for (const auto& record : classes) {
    by_class.emplace(record.cls, &record);
    peer_primary_bases.erase(record.primary_base);
  }
  std::set<EntityId> installed;
  for (const FunctionDef& f : tu.functions) {
    installed.insert(f.constructor_table);
    installed.insert(f.destructor_table);
  }
  std::map<EntityId, bool> tables;
  for (const auto& record : classes) {
    if (!record.defined || peer_primary_bases.contains(record.cls)) continue;
    if (record.key == EntityId::none ? !installed.contains(sema::virtual_table_entity(world, record.cls)) : !record.key_defined)
      continue;
    tables.emplace(record.cls, record.key == EntityId::none || inline_declarations.contains(record.key));
  }
  // The descriptors the emitted ones name that no unit owns (§2.9.5, §5.2.3): a keyless dynamic
  // base's whose table is not used here, and every nonpolymorphic base's, all weak.
  std::map<EntityId, const RttiShape*> plain;
  for (const RttiShape& shape : plain_rtti) plain.emplace(shape.cls, &shape);
  std::set<EntityId> descriptors_only, plain_needed;
  const auto rtti_bases = [](const RttiShape& shape) {
    std::vector<EntityId> out;
    if (shape.si_base != EntityId::none) out.push_back(shape.si_base);
    for (const auto& [base, offset_flags] : shape.vmi_bases) out.push_back(base);
    return out;
  };
  const auto need = [&](this auto&& self, EntityId base) -> void {
    if (const auto dynamic = by_class.find(base); dynamic != by_class.end()) {
      const auto& record = *dynamic->second;
      if (tables.contains(base) || (record.key != EntityId::none && !inline_declarations.contains(record.key)) ||
          !descriptors_only.insert(base).second)
        return;
      for (EntityId next : rtti_bases(record.rtti)) self(next);
    } else if (const auto shape = plain.find(base); shape != plain.end() && plain_needed.insert(base).second) {
      for (EntityId next : rtti_bases(*shape->second)) self(next);
    }
  };
  for (const auto& [cls, weak] : tables) {
    for (EntityId base : rtti_bases(by_class.at(cls)->rtti)) need(base);
    // A construction table names its base's descriptor (§2.6.3).
    for (const ConstructionGroup& group : by_class.at(cls)->construction_groups) need(group.base);
  }
  // A class thrown in place names its descriptor in `__cxa_throw` (Itanium C++ ABI §2.4.3).
  for (EntityId cls : exception_classes) need(cls);
  const auto describe = [](DynamicTable& table, const RttiShape& shape) {
    table.base = shape.si_base;
    table.vmi = shape.vmi;
    table.vmi_flags = shape.vmi_flags;
    table.vmi_bases = shape.vmi_bases;
  };
  // A nonpolymorphic base precedes the classes that name it, as `plain_rtti` orders them.
  for (const RttiShape& shape : plain_rtti) {
    if (!plain_needed.contains(shape.cls)) continue;
    const EntityId entity = sema::type_info_entity(world, shape.cls);
    DynamicTable table{entity, shape.cls, {}, EntityId::none, true, true};
    describe(table, shape);
    ast::DeclSema d{};
    d.kind = ast::DeclKind::variable;
    d.entity = entity;
    d.type = world.entities.rec(entity).type;
    declare(d, std::nullopt);
    tu.dynamic_tables.push_back(std::move(table));
  }
  const auto slot_entry = [&](const sema::VirtualSlot& slot, std::int64_t adjustment, std::uint32_t vcall) {
    EntityId e = slot.function;
    if (e == EntityId::none && !slot.pure) return e;  // a null word in the table
    if (slot.pure) e = sema::pure_virtual_handler(world);
    else if (slot.kind == sema::VirtualSlotKind::deleting_destructor)
      e = destructor_variant(world, slot.function, sema::EntityKind::deleting_destructor);
    const auto declare_function = [&](EntityId f) {
      ast::DeclSema d{};
      d.kind = ast::DeclKind::function;
      d.entity = f;
      d.type = world.entities.rec(f).type;
      declare(d, std::nullopt);
    };
    declare_function(e);
    if (slot.pure || (adjustment == 0 && vcall == 0)) return e;
    e = adjusting_entry_entity(world, e, adjustment, vcall);
    declare_function(e);
    return e;
  };
  for (const auto& record : classes) {
    const auto owned = tables.find(record.cls);
    const bool table_here = owned != tables.end();
    if (!table_here && !descriptors_only.contains(record.cls)) continue;
    const EntityId entity = table_here ? sema::virtual_table_entity(world, record.cls) : sema::type_info_entity(world, record.cls);
    DynamicTable table{entity, record.cls, {}, EntityId::none, !table_here || owned->second, !table_here};
    describe(table, record.rtti);
    if (table_here) {
      table.offsets = record.offsets;
      table.secondary_offsets = record.secondary_offsets;
      table.construction_groups = record.construction_groups;
      table.vtt = record.vtt;
      const auto append_slots = [&](const VirtualTableEntries& entries) {
        for (std::size_t k = 0; k < entries.slots.size(); ++k)
          table.slots.push_back(slot_entry(entries.slots[k], entries.adjustment(k), entries.vcall(k)));
      };
      append_slots(record.primary);
      for (const VirtualTableEntries& secondary : record.secondaries) {
        append_slots(secondary);
        table.secondaries.emplace_back(-secondary.offset, std::uint32_t(secondary.slots.size()));
      }
      // The construction tables' entries follow, group by group (§2.6.3).
      for (const VirtualTableEntries& construction : record.construction_entries) append_slots(construction);
    }
    ast::DeclSema d{};
    d.kind = ast::DeclKind::variable;
    d.entity = entity;
    d.type = world.entities.rec(entity).type;
    declare(d, record.key_location);
    tu.dynamic_tables.push_back(std::move(table));
  }
}

// Collect one group's definitions and the facts that finish_unit needs from its Program.
TranslationUnit unit_of(parse::Program& program, sema::World& world, const parse::ItemsView& items, std::string name,
                        const std::set<EntityId>& uncertain_layouts, std::uint32_t first,
                        std::uint32_t end, UnitPart& part) {
  ast::Interners& ins = world.ins;
  TranslationUnit tu;
  tu.name = std::move(name);
  const auto& region = program.region();
  tu.has_raw_linkage_names = region.has_clang_attribute_pragma;
  const auto& classes = program.classes();
  const bool has_typed_cast = program.has_typed_dynamic_cast();
  part.peer_classes = peer_virtual_classes(program, world);
  part.peer_attributes = program.unapplied_declaration_attributes();
  const bool target_is_linux = world.target.triple == ast::x86_64_linux.triple;
  // The Linux targets whose back ends emit Itanium unwind tables with landing pads (#1991).
  const bool linux_unwind = target_is_linux || world.target.triple == ast::aarch64_linux.triple;
  const bool exceptions_enabled = program.exceptions_enabled();
  const bool threadsafe_statics = program.threadsafe_statics();
  std::set<std::uint32_t> seen;
  std::set<EntityId> inline_declarations;
  std::set<EntityId> noexcept_declarations;
  std::set<EntityId> hidden_declarations;
  std::set<EntityId> weak_declarations;
  std::set<EntityId> attributed_members;
  std::set<EntityId> classes_with_unapplied_rtti_abi;
  using Visibility = ast::GnuVisibility;
  std::map<EntityId, FunctionVisibility> function_visibility;
  std::vector<Dynamic> dynamic;
  // The type from the declaration, not the entity's record: a variable's type is not part of its
  // identity, so a record made before an edit may hold the old one (#115).
  // Whether a class is local to the unit ([basic.link]/4): it has internal linkage, as a closure
  // type in a function that is not inline does, or is a specialization for such a type.
  std::function<bool(QualType)> internal_type;
  std::function<bool(EntityId)> internal_class = [&](EntityId c) {
    const sema::EntityRec& r = world.entities.rec(c);
    if (r.linkage == ast::Linkage::internal) return true;
    for (const ast::TemplateArg& a : r.args)
      if (a.kind == ast::TemplateArgKind::type && internal_type(a.type)) return true;
    return false;
  };
  internal_type = [&](QualType t) {
    sema::TypeRec r = world.types.rec(t);
    if (r.kind == sema::TypeKind::class_) return internal_class(r.entity);
    if (r.kind == sema::TypeKind::pointer || r.kind == sema::TypeKind::reference || r.kind == sema::TypeKind::array)
      return internal_type(r.inner);
    return false;
  };
  // A friend function or function template specialization a class template's specialization
  // defines, whose signature names a class local to the unit, a closure type included: it is
  // local too, as the specialization's members are ([basic.link], #259).
  auto tu_local_class_friend = [&](EntityId f) {
    const sema::EntityRec& r = world.entities.rec(f);
    if (!program.class_friend(f) && (r.templ == EntityId::none || !program.class_friend(r.templ))) return false;
    const sema::TypeRec t = world.types.rec(r.type);
    return internal_type(t.inner) || std::ranges::any_of(t.params, [&](QualType p) {
             return internal_type(p) || names_tu_local(program, p, /*include_value_types=*/true);
           });
  };
  auto enclosing_class_template = [&](EntityId cls) {
    const auto& record = world.entities.rec(cls);
    if (record.kind != sema::EntityKind::class_) return EntityId::none;
    const EntityId enclosing = record.templ != EntityId::none ? cls : program.outermost_class_scope(cls);
    if (program.is_namespace(enclosing)) return EntityId::none;
    const auto& owner = world.entities.rec(enclosing);
    return owner.kind == sema::EntityKind::class_ && owner.templ != EntityId::none && program.is_namespace(owner.scope)
        ? enclosing : EntityId::none;
  };
  auto ordinary_class_template_member = [&](const sema::EntityRec& member) {
    if (member.kind != sema::EntityKind::function || member.templ != EntityId::none || member.scope == EntityId::none)
      return false;
    return enclosing_class_template(member.scope) != EntityId::none;
  };
  // An in-class static constexpr member is inline ([dcl.constexpr]). An owner or a declared
  // type in an unnamed namespace gives the member's symbol TU-local binding.
  auto constexpr_member_symbol_linkage = [&](const ast::DeclSema& d) -> std::optional<ast::Linkage> {
    if (d.kind != ast::DeclKind::variable || d.storage != ast::Storage::static_ ||
        !(d.flags & sema::decl_flag::member) || !(d.flags & sema::decl_flag::constexpr_))
      return {};
    const auto& member = world.entities.rec(d.entity);
    const auto& owner = world.entities.rec(member.scope);
    if (owner.kind != sema::EntityKind::class_) return {};
    const EntityId specialization = enclosing_class_template(member.scope);
    const bool instantiated = specialization != EntityId::none;
    if (!instantiated && !program.is_namespace(program.outermost_class_scope(member.scope))) return {};
    if (instantiated && (!world.types.is_arithmetic(d.type) || (d.flags & sema::decl_flag::specialization)))
      return {};
    if ((instantiated && internal_class(specialization)) ||
        names_tu_local(program, member.scope, instantiated) || names_tu_local(program, d.type))
      return ast::Linkage::internal;
    return owner.linkage;
  };
  const auto has_class_argument = [&](const sema::EntityRec& r) {
    return std::ranges::any_of(r.args, [&](const ast::TemplateArg& a) { return ins.values.is<ast::VAggregate>(a.value); });
  };
  const auto default_visible_type = [&](this auto&& check, QualType type) -> bool {
    const auto t = world.types.rec(type);
    using enum sema::TypeKind;
    switch (t.kind) {
    case builtin: return true;
    case class_: return world.entities.rec(t.entity).templ == EntityId::none && program.plain_class_template_type(t.entity);
    case pointer: case reference: case array: return check(t.inner);
    case member_pointer: return check(t.member_owner) && check(t.inner);
    case function: return check(t.inner) && std::ranges::all_of(t.params, check);
    default: return false;
    }
  };
  const auto default_visible_argument = [&](this auto&& check, const ast::TemplateArg& a) -> bool {
    switch (a.kind) {
    using enum ast::TemplateArgKind;
    case type: return default_visible_type(a.type);
    case value: return (ins.values.is<ast::VInt>(a.value) || ins.values.is<ast::VAggregate>(a.value)) &&
                       default_visible_type(a.type);
    case pack: return std::ranges::all_of(ins.seqs.elements(a.elems), check);
    case template_: return false;
    }
    return false;
  };
  // Whether a symbol's name holds a class-valued template argument whose class is not
  // default-visible: in the arguments of entity `e` or its enclosing classes and functions, or,
  // with `e` none, in `*shape`. A namespace attribute makes such a symbol hidden in GCC and
  // Clang, which native output does not model yet, so it is refused rather than exported.
  const auto names_hidden_class_value = [&](this auto&& self, EntityId e, const QualType* shape) -> bool {
    const auto in_type = [&](QualType q) { return self(EntityId::none, &q); };
    const auto in_arg = [&](this auto&& arg, const ast::TemplateArg& a) -> bool {
      switch (a.kind) {
      using enum ast::TemplateArgKind;
      case type: return in_type(a.type);
      case value: return ins.values.is<ast::VAggregate>(a.value) && !default_visible_type(a.type);
      case pack: return std::ranges::any_of(ins.seqs.elements(a.elems), arg);
      case template_: return false;
      }
      return false;
    };
    if (!shape) {
      for (; e != EntityId::none; e = world.entities.rec(e).scope) {
        const auto& r = world.entities.rec(e);
        if (r.kind == sema::EntityKind::namespace_) return false;
        if (std::ranges::any_of(r.args, in_arg)) return true;
      }
      return false;
    }
    const auto t = world.types.rec(*shape);
    using enum sema::TypeKind;
    switch (t.kind) {
    case class_: return self(t.entity, nullptr);
    case pointer: case reference: case array: return in_type(t.inner);
    case member_pointer: return in_type(t.member_owner) || in_type(t.inner);
    case function: return in_type(t.inner) || std::ranges::any_of(t.params, in_type);
    default: return false;
    }
  };
  // Whether a compound type names a class or enumeration local to the unit, whose descriptors are
  // local too (Itanium C++ ABI §2.9.5, [basic.link]/4).
  const auto internal_component = [&](this auto&& self, QualType t) -> bool {
    const sema::TypeRec r = world.types.rec(t);
    switch (r.kind) {
    case sema::TypeKind::class_: return internal_class(r.entity);
    case sema::TypeKind::enum_: return world.entities.rec(r.entity).linkage == ast::Linkage::internal;
    case sema::TypeKind::pointer: case sema::TypeKind::reference: case sema::TypeKind::array: return self(r.inner);
    case sema::TypeKind::member_pointer: return self(r.member_owner) || self(r.inner);
    case sema::TypeKind::function: return self(r.inner) || std::ranges::any_of(r.params, self);
    default: return false;
    }
  };
  // The linkage of the symbol of the entity `d` declares.
  auto symbol_linkage = [&](const ast::DeclSema& d) -> ast::Linkage {
    // A member of a class local to the unit is local too.
    const EntityId e = d.entity;
    const sema::EntityRec& r = world.entities.rec(e);
    const bool fn = r.kind != sema::EntityKind::variable && r.kind != sema::EntityKind::virtual_table &&
                    r.kind != sema::EntityKind::type_info && r.kind != sema::EntityKind::vtt;
    ast::Linkage linkage = constexpr_member_symbol_linkage(d).value_or(r.linkage);
    for (EntityId sc = r.scope; linkage == ast::Linkage::external && sc != EntityId::none; sc = world.entities.rec(sc).scope) {
      const auto& owner = world.entities.rec(sc);
      if (owner.kind == sema::EntityKind::class_ &&
          (internal_class(sc) || (owner.templ != EntityId::none && names_tu_local(program, sc))))
        linkage = ast::Linkage::internal;
      // A closure's members are local where the variable that owns the closure is (#338).
      if (owner.kind == sema::EntityKind::variable && names_tu_local(program, sc, /*include_value_types=*/true))
        linkage = ast::Linkage::internal;
    }
    if (linkage == ast::Linkage::external && std::ranges::any_of(r.args, [&](const ast::TemplateArg& arg) {
          return names_tu_local(program, arg, /*include_value_types=*/false);
        })) linkage = ast::Linkage::internal;
    if (linkage == ast::Linkage::external && fn && tu_local_class_friend(e)) linkage = ast::Linkage::internal;
    if (linkage == ast::Linkage::external && r.kind == sema::EntityKind::type_info && !r.args.empty() &&
        internal_component(r.args.front().type))
      linkage = ast::Linkage::internal;
    // The table, VTT and descriptor of a class local to the unit are local too, as its
    // constructors are below: one per unit, never shared by name ([basic.link]/4, #1155).
    if (!fn && r.kind != sema::EntityKind::variable && linkage == ast::Linkage::external &&
        names_tu_local(program, r.scope, /*include_value_types=*/true)) linkage = ast::Linkage::internal;
    // A constructor, destructor or ordinary class-template member binds locally when its
    // owner is TU-local, including a specialization for the value of a TU-local enum ([basic.link]).
    // So does an implicit or defaulted assignment operator, which any unit can emit.
    const bool synthesized_assignment = r.kind == sema::EntityKind::function && program.synthesized_assignment(e);
    if ((r.kind == sema::EntityKind::constructor || r.kind == sema::EntityKind::destructor || synthesized_assignment ||
         ordinary_class_template_member(r)) &&
        linkage == ast::Linkage::external &&
        names_tu_local(program, r.scope, /*include_value_types=*/true)) linkage = ast::Linkage::internal;
    return linkage;
  };
  auto declare = [&](const ast::DeclSema& d, std::optional<ast::Loc> at, EntityId complete_entry = EntityId::none) {
    EntityId e = d.entity;
    if (e == EntityId::none) return;
    if (d.kind == ast::DeclKind::function && (d.flags & sema::decl_flag::definition)) part.defined.insert(e);
    // Any reachable declaration can mark the entity inline ([dcl.inline]).
    if ((d.flags & sema::decl_flag::inline_) && (d.kind == ast::DeclKind::function || d.kind == ast::DeclKind::variable))
      inline_declarations.insert(e);
    if (d.kind == ast::DeclKind::function && d.has_written_noexcept) noexcept_declarations.insert(e);
    if (d.hidden_visibility) hidden_declarations.insert(e);
    if (d.explicit_weak) weak_declarations.insert(e);
    if (d.kind == ast::DeclKind::function &&
        (d.hidden_visibility || d.explicit_default_visibility || d.namespace_visibility != Visibility::none)) {
      auto& visibility = function_visibility[e];
      if (visibility.written == Visibility::none) {
        if (d.hidden_visibility) visibility.written = Visibility::hidden;
        else if (d.explicit_default_visibility) visibility.written = Visibility::default_;
      }
      visibility.namespace_hidden |= d.namespace_visibility == Visibility::hidden;
      visibility.namespace_default |= d.namespace_visibility == Visibility::default_;
    }
    if (!seen.insert(std::to_underlying(e)).second) return;
    const sema::EntityRec& r = world.entities.rec(e);
    if (r.kind == sema::EntityKind::class_template) {
      if (d.flags & sema::decl_flag::template_) tu.class_template_parameters.try_emplace(e, d.template_params);
      return;
    }
    if (r.kind == sema::EntityKind::class_ || r.kind == sema::EntityKind::data_member || r.kind == sema::EntityKind::type_alias ||
        r.kind == sema::EntityKind::enum_ || r.kind == sema::EntityKind::enumerator ||
        r.kind == sema::EntityKind::function_template || r.kind == sema::EntityKind::variable_template ||
        r.kind == sema::EntityKind::alias_template || r.kind == sema::EntityKind::concept_)
      return;  // no symbol: a template's specializations have them
    const Special special = symbol_special(r.kind);
    const bool fn = r.kind != sema::EntityKind::variable && special != Special::virtual_table && special != Special::type_info &&
                    special != Special::vtt;
    std::string id(ins.names.spelling(r.name));
    if (fn && id == "main" && r.scope == EntityId::none) tu.main = e;  // [basic.start.main]: the global one
    const ast::Linkage linkage = symbol_linkage(d);
    tu.entities.push_back({e, std::move(id), d.type, fn, r.lang, linkage, false, at, r.scope, special});
    Entity& emitted = tu.entities.back();
    // A compound type's descriptor carries its type (`sema::compound_type_info_entity`).
    if (special == Special::type_info && r.scope == EntityId::none) emitted.template_args = r.args;
    emitted.explicit_object = fn && d.explicit_object;
    emitted.non_static_member = world.target.is_wasm() && fn && (d.flags & sema::decl_flag::member) &&
                                !(d.flags & sema::decl_flag::static_) && !d.explicit_object;
    // An inheriting constructor ([class.inhctor.init]) is named with the class that declares the
    // constructor it inherits, and that constructor's template arguments and signature (Itanium
    // C++ ABI §5.1.4.3).
    const EntityId inherited_origin = special == Special::constructor || special == Special::base_object_constructor
        ? program.inherited_constructor_origin(complete_entry == EntityId::none ? e : complete_entry)
        : EntityId::none;
    if (inherited_origin != EntityId::none) emitted.inherited_base = world.entities.rec(inherited_origin).scope;
    if (fn) {
      const auto* owner = r.scope == EntityId::none ? nullptr : world.entities.find(r.scope);
      emitted.namespace_static = program.is_namespace(r.scope) &&
          (d.storage == ast::Storage::static_ ||
           (r.linkage == ast::Linkage::internal && !parse::Program::unnamed(program.namespace_path(r.scope))));
      if (has_class_argument(r) || (owner && has_class_argument(*owner)))
        emitted.unsupported_class_parameter_signature = !default_visible_type(d.type) ||
            !std::ranges::all_of(r.args, default_visible_argument) ||
            (owner && !std::ranges::all_of(owner->args, default_visible_argument));
    }
    if (linkage == ast::Linkage::external &&
        (names_hidden_class_value(e, nullptr) || (fn && names_hidden_class_value(EntityId::none, &d.type))))
      emitted.unsupported_class_parameter_signature = true;
    emitted.asm_label = program.asm_label(e);
    emitted.asm_label_at = program.asm_label_site(e);
    tu.has_raw_linkage_names |= !emitted.asm_label.empty();
    if (emitted.special == Special::destructor || emitted.special == Special::deleting_destructor ||
        emitted.special == Special::base_object_destructor) {
      if (const auto* owner = classes.find(r.scope))
        emitted.nonthrowing = owner->destructor_noexcept.value_or(false);
    } else if (fn) {
      emitted.nonthrowing = world.types.rec(d.type).fn_noexcept;
    }
    if (r.kind == sema::EntityKind::function && r.lang == ast::LangLinkage::cxx &&
        r.linkage == ast::Linkage::external && r.templ == EntityId::none && program.is_namespace(r.scope) &&
        emitted.asm_label.empty()) {
      // An ordinary function's name encodes its adjusted parameters. A nested function type
      // also encodes its result, which names_tu_local handles above.
      const auto type = world.types.rec(d.type);
      emitted.local_parameter_binding =
          std::ranges::any_of(type.params, [&](QualType param) { return names_tu_local(program, param); });
    }
    // A non-template member's trailing requires-clause is part of its name (#1417).
    if (fn && r.templ == EntityId::none && d.constraints != ConstId::none) tu.entities.back().trailing_constraint = d.trailing_constraint;
    const auto& tr = world.entities.rec(inherited_origin != EntityId::none ? inherited_origin : e);
    if (tr.templ != EntityId::none) {
      const auto& pattern = world.entities.rec(tr.templ);
      emitted.template_type = pattern.type;
      emitted.generic_invoker_head = pattern.generic_invoker_head;
      emitted.template_trailing_constraint = pattern.lambda_trailing_constraint;
      const bool invoker = ins.seqs.size(pattern.generic_invoker_head) != 0;
      // A generic lambda's operator: its closure's record has the type with the head at depth 0.
      if (!invoker && sema::Sema::closure_member(world, tr.templ))
        emitted.template_type = world.entities.rec(pattern.scope).type;
      emitted.template_args = tr.args;
      // Only a function template's own arguments carry Clang's <template-param-decl> prefixes.
      if (!invoker && pattern.kind == sema::EntityKind::function_template)
        // A friend declaration names the template when no namespace declaration does (#1765).
        if (auto td = program.declaration(tr.templ, program.end()).or_else(
                [&] { return program.befriended_template_decl(tr.templ); })) {
          std::vector<ast::TemplateParamSema> ps = ins.seqs.elements(td->template_params);
          sema::Templates t = program.templates();
          std::vector<std::uint8_t> same;
          for (std::size_t i = 0; i < tr.args.size(); ++i) {
            // A pack's first element stands for it.
            ast::TemplateArg a = tr.args[i];
            if (a.kind == ast::TemplateArgKind::pack && ins.seqs.size(a.elems) > 0) a = ins.seqs.at(a.elems, 0);
            same.push_back(i < ps.size() && ps[i].kind == ast::TemplateArgKind::template_ && a.templ != EntityId::none &&
                           t.heads_equivalent(ps[i], a.templ));
          }
          tu.entities.back().template_params = std::move(ps);
          tu.entities.back().template_same_heads = std::move(same);
          tu.entities.back().template_head_constraint = td->head_constraint;
          tu.entities.back().template_trailing_constraint = td->trailing_constraint;
        }
    }
  };
  // A member of a closure that a declaration part owns (#338) has code where something refers to
  // it, as most are called in constant expressions only; with external linkage, every unit that
  // refers to it may define it.
  auto declaration_closure_member = [&](FunctionDef& f) {
    f.emit_if_referenced = true;
    f.coalesced = symbol_linkage(f.decl) == ast::Linkage::external;
  };
  // A part's closure members (docs/design/closures.md, decision 10). Their offsets are relative
  // to the enclosing declaration or body part, which begins at `offset` in the item.
  auto closures_of = [&](ast::SeqId<ast::ClosureDef> closures, ast::ItemId item, std::uint32_t offset,
                         bool in_declaration = false) {
    for (const ast::ClosureDef& c : ins.seqs.elements(closures)) {
      // A template's or a generic lambda's definition is not code; its instances are.
      if (!sema::Sema::closure_has_code(world, c)) continue;
      // Its typed return is available to lookup, but calls and address formation require the ABI.
      if (c.flags & sema::closure_flag::polymorphic_result) continue;
      std::vector<ast::LocalRec> locals = ins.seqs.elements(c.locals);
      for (EntityId f : {c.call, c.invoker, c.conversion}) {
        if (f == EntityId::none) continue;
        sema::Sema::ClosureMember m = sema::Sema::closure_member_def(world, c, f, sema::Sema::closure_member_body(c, f), locals);
        declare(m.decl, ast::Loc{item, offset + c.begin});
        tu.functions.push_back({f, m.decl, m.body, item, offset + c.body_begin, m.this_type});
        tu.functions.back().vague = true;
        if (in_declaration || (c.flags & (sema::closure_flag::generic_invoker | sema::closure_flag::generated_conversion)))
          declaration_closure_member(tu.functions.back());
      }
    }
  };
  Runtime<decltype(declare)> runtime{world, tu, declare};
  auto outline_openmp = [&](std::size_t owner_index) {
    if (!region.openmp) return;
    auto& owner = tu.functions[owner_index];
    if (owner.body.tree == ast::NodeId::none) return;
    std::vector<FunctionDef> workers;
    const auto declare_runtime = [&](EntityId entity) {
      if (entity == EntityId::none) return;
      ast::DeclSema d{};
      d.entity = entity;
      d.type = world.entities.rec(entity).type;
      declare(d, std::nullopt);
    };
    const auto visit = [&](this auto&& self, const ast::Red& node) -> void {
      if (node.is<ast::OpenMpBarrier>()) declare_runtime(node.get<ast::OpenMpBarrier>().runtime);
      if (node.is<ast::OpenMpTaskwait>()) declare_runtime(node.get<ast::OpenMpTaskwait>().runtime);
      if (node.is<ast::OpenMpTaskyield>()) declare_runtime(node.get<ast::OpenMpTaskyield>().runtime);
      if (node.is<ast::OpenMpParallelConditionBody>()) declare_runtime(node.get<ast::OpenMpParallelConditionBody>().runtime);
      if (node.is<ast::OpenMpTaskloopControl>()) declare_runtime(node.get<ast::OpenMpTaskloopControl>().threads);
      if (node.is<ast::OpenMpTaskReductionBody>()) {
        const auto reduction = node.get<ast::OpenMpTaskReductionBody>();
        declare_runtime(reduction.find);
        declare_runtime(reduction.bind);
      }
      if (node.is<ast::OpenMpTaskgroup>()) {
        const auto taskgroup = node.get<ast::OpenMpTaskgroup>();
        declare_runtime(taskgroup.enter);
        declare_runtime(taskgroup.leave);
      }
      if (node.is<ast::OpenMpOrdered>()) {
        const auto ordered = node.get<ast::OpenMpOrdered>();
        declare_runtime(ordered.enter);
        declare_runtime(ordered.leave);
      }
      if (node.is<ast::OpenMpOrderedLoop>()) {
        const auto ordered = node.get<ast::OpenMpOrderedLoop>();
        for (const auto entity : {ordered.create, ordered.destroy, ordered.iteration, ordered.finish}) declare_runtime(entity);
      }
      if (node.is<ast::OpenMpScope>()) {
        const auto scope = node.get<ast::OpenMpScope>();
        declare_runtime(scope.completion);
        for (const auto& reduction : ins.seqs.elements(scope.reductions)) declare_runtime(reduction.combine);
      }
      if (node.is<ast::OpenMpWorkshare>()) {
        const auto workshare = node.get<ast::OpenMpWorkshare>();
        for (const auto entity : {workshare.rank, workshare.threads, workshare.completion}) declare_runtime(entity);
      }
      if (node.is<ast::OpenMpSingle>()) {
        const auto single = node.get<ast::OpenMpSingle>();
        declare_runtime(single.rank);
        declare_runtime(single.barrier);
        declare_runtime(single.publish);
      }
      if (node.is<ast::OpenMpSections>()) {
        const auto sections = node.get<ast::OpenMpSections>();
        for (const auto entity : {sections.rank, sections.threads, sections.barrier}) declare_runtime(entity);
      }
      if (node.is<ast::OpenMpMasked>()) declare_runtime(node.get<ast::OpenMpMasked>().rank);
      if (node.is<ast::OpenMpCritical>()) {
        const auto critical = node.get<ast::OpenMpCritical>();
        declare_runtime(critical.enter);
        declare_runtime(critical.leave);
      }
      node.for_each_child(self);
      const bool loop = node.is<ast::OpenMpFor>();
      const bool task = node.is<ast::OpenMpTask>();
      const bool teams = node.is<ast::OpenMpTeams>();
      if (!loop && !task && !teams && !node.is<ast::OpenMpParallel>()) return;
      ast::DeclSema d{};
      d.entity = loop ? node.get<ast::OpenMpFor>().worker
                      : task ? node.get<ast::OpenMpTask>().worker
                      : teams ? node.get<ast::OpenMpTeams>().worker : node.get<ast::OpenMpParallel>().worker;
      d.type = world.entities.rec(d.entity).type;
      d.kind = ast::DeclKind::function;
      d.linkage = ast::Linkage::internal;
      d.storage = ast::Storage::static_;
      d.flags = sema::decl_flag::implicit | sema::decl_flag::definition | sema::decl_flag::lang_c;
      d.attributes = ins.intern_seq(std::span<const ast::NodeId>{});
      d.constraint = d.contracts = ast::NodeId::none;
      d.constraints = ast::ConstId::none;
      const auto fn = world.types.rec(d.type);
      std::vector<ast::ParamSema> params;
      for (const auto type : fn.params)
        params.push_back({EntityId::none, type, ins.names.intern(""), ast::NodeId::none, 0});
      d.params = ins.intern_seq(std::span<const ast::ParamSema>(params));
      d.template_params = ins.intern_seq(std::span<const ast::TemplateParamSema>{});
      declare(d, ast::Loc{owner.item, node.offset()});

      if (task) {
        declare_runtime(node.get<ast::OpenMpTask>().submit);
      } else if (teams) {
        declare_runtime(node.get<ast::OpenMpTeams>().runtime);
      } else {
        const auto v = world.types.builtin(sema::Builtin::void_);
        const auto vp = world.types.pointer(v);
        const bool reduces = loop && ins.ast.get<ast::OpenMpLoop>(node.get<ast::OpenMpFor>().loop.id).has_reduction();
        const QualType args[] = {vp, world.types.pointer(d.type), reduces ? world.types.pointer(runtime.int_())
                                                                       : world.types.builtin(sema::Builtin::unsigned_int)};
        auto& entry = reduces ? owner.openmp_runtime : owner.openmp_parallel_runtime;
        if (entry == EntityId::none) {
          const bool clang = program.compatibility() == ast::Compatibility::clang;
          const auto symbol = reduces
              ? (clang ? "__ycxx_omp_parallel_reduce_add_int_clang_v1" : "__ycxx_omp_parallel_reduce_add_int_v1")
              : (clang ? "__ycxx_omp_parallel_clang_v1" : "__ycxx_omp_parallel_v1");
          entry = runtime.declared(symbol,
              world.types.function(v, args, false, ast::LangLinkage::c, ast::Cv::none, ast::RefQual::none, true), true);
        }
      }

      ast::Builder builder(ins);
      auto body = owner.body;
      body.tree = builder.commit(builder.add(ast::OpenMpWorker{{builder.adopt(node.id()), 0}}, node.width()));
      body.deduced = 0;
      body.deduced_type = {};
      workers.push_back({d.entity, d, body, owner.item, node.offset()});
      workers.back().openmp_parallel_runtime = owner.openmp_parallel_runtime;
    };
    visit(ast::Red(ins.ast, owner.body.tree, owner.body_offset));
    tu.functions.insert(tu.functions.end(), std::make_move_iterator(workers.begin()), std::make_move_iterator(workers.end()));
  };
  std::optional<ast::DeclSema> root_deallocator;
  auto coalesce_inline_function = [&](FunctionDef& f, bool in_class) {
    const auto& entity = world.entities.rec(f.entity);
    if (entity.linkage != ast::Linkage::external || entity.templ != EntityId::none ||
        ins.seqs.size(f.body.closures) != 0 || !program.asm_label(f.entity).empty()) return;
    if (entity.kind == sema::EntityKind::destructor) {
      // A specialization gets its inline status from its own declarations ([temp.expl.spec]).
      // All eligible destructor entries are nonvirtual with a nonthrowing specification.
      const bool specialized = (f.decl.flags & sema::decl_flag::specialization) != 0;
      const auto* owner = classes.find(entity.scope);
      if ((!in_class && !specialized) || !owner || (f.decl.is_virtual && !owner->dynamic) ||
          !owner->destructor_noexcept.value_or(false) ||
          internal_class(entity.scope) ||
          names_tu_local(program, entity.scope, /*include_value_types=*/true)) return;
    } else if (entity.kind == sema::EntityKind::constructor) {
      if (internal_class(entity.scope) ||
          names_tu_local(program, entity.scope, /*include_value_types=*/true) ||
          names_tu_local(program, f.decl.type, /*include_value_types=*/true)) return;
    } else if (entity.kind != sema::EntityKind::function) {
      return;
    }
    part.coalesce_if_inline.insert(f.entity);
    f.coalesced = inline_declarations.contains(f.entity) && tu.main != f.entity;
  };
  // Whether a variable's definition is weak once it has vague linkage (`vague_linkage`): an
  // external symbol, outside thread-local storage.
  auto weak_if_inline = [&](const ast::DeclSema& d) {
    return d.storage != ast::Storage::thread_local_ && !internal_type(d.type) && program.asm_label(d.entity).empty() &&
           symbol_linkage(d) == ast::Linkage::external;
  };
  auto weak_inline_variable = [&](const ast::DeclSema& d) {
    if (weak_if_inline(d)) part.weak_if_inline.insert(d.entity);
    return inline_declarations.contains(d.entity) && weak_if_inline(d);
  };
  // The variable just added to the unit, if it is not constant-initialized, is initialized
  // dynamically, in order ([basic.start.dynamic]), by `init` in the item at `at`; a destructor runs
  // at exit ([basic.start.term]). Whether it is.
  auto dynamic_variable = [&](const ast::DeclSema& d, ast::ConstId value, ast::Child init, ast::Loc at) {
    if (value != ast::ConstId::none) init = {};
    if (init.id != ast::NodeId::none) init.at += at.offset;
    const EntityId dtor = world.types.is_reference(d.type) ? EntityId::none : program.classes().destructor_of(d.type);
    if (init.id == ast::NodeId::none && dtor == EntityId::none) return false;
    dynamic.push_back({d.entity, d.type, init, dtor, at.item});
    tu.variables.back().dynamic = true;  // written at run time: by its initialization or its destructor
    return true;
  };
  // Native statics and closure members are collected separately from the enclosing body.
  auto can_defer_body = [&](const ast::BodySema& body) {
    return ins.seqs.size(body.closures) == 0 && std::ranges::none_of(ins.seqs.elements(body.locals), [&](const ast::LocalRec& local) {
      return local.entity != EntityId::none && local.decl != ast::NodeId::none && ins.ast.is<ast::StaticVar>(local.decl);
    });
  };
  // A retained immediate body can still refer to one of these functions in its native code.
  // Object emission follows those references before it decides which bodies to omit (#1097).
  auto immediate_if_referenced = [&](const ast::DeclSema& decl, const sema::EntityRec& entity,
                                     const ast::BodySema& body) {
    return (decl.flags & sema::decl_flag::consteval_) && !decl.is_virtual &&
           entity.kind == sema::EntityKind::function &&
           ((decl.flags & sema::decl_flag::member) ||
            (entity.templ != EntityId::none && world.entities.rec(entity.templ).kind == sema::EntityKind::function_template)) &&
           can_defer_body(body);
  };
  // A dynamic class's constructors and destructors install its table, share their code with
  // their base-object entries (no virtual bases), and a virtual destructor adds its deleting
  // entry, D1 then sized `operator delete` (Itanium C++ ABI §2.5.2, §3.2.3, §5.1.4.3; #309).
  // The offsets of a base subobject path's prefixes: `out[d]` is the subobject's `d` steps along.
  auto path_offsets = [&](EntityId c, std::span<const std::uint32_t> path) -> std::optional<std::vector<std::int64_t>> {
    std::vector<std::int64_t> out{0};
    for (std::uint32_t step : path) {
      const auto offsets = program.base_offsets(c);
      if (!offsets || step >= offsets->size()) return std::nullopt;
      out.push_back(out.back() + std::int64_t((*offsets)[step]));
      c = classes.rec(c).bases[step].cls;
    }
    return out;
  };
  // A dynamic class's secondary tables (#1154): where their subobjects are, their entries'
  // adjustments, and the vptrs its constructors and destructor install.
  struct GroupLayout {
    std::vector<VirtualTableEntries> secondaries;
    std::vector<irgen::FunctionInput::SecondaryVptr> vptrs;
  };
  std::map<EntityId, std::optional<GroupLayout>> group_layouts;
  auto group_layout = [&](EntityId c) -> const std::optional<GroupLayout>& {
    if (const auto done = group_layouts.find(c); done != group_layouts.end()) return done->second;
    auto& out = group_layouts[c];
    const auto& dynamic = *classes.rec(c).dynamic;
    const std::uint64_t word = world.target.pointer_size;
    GroupLayout g;
    std::uint64_t start = 2 * word + word * dynamic.slots.size();  // past the primary table
    for (const sema::SecondaryTable& table : dynamic.secondaries) {
      const auto offsets = path_offsets(c, table.path);
      if (!offsets) return out;
      VirtualTableEntries e{offsets->back(), table.slots, {}};
      for (std::uint32_t depth : table.depths) e.adjustments.push_back((*offsets)[depth] - offsets->back());
      g.vptrs.push_back({std::uint64_t(offsets->back()), start + 2 * word});
      start += 2 * word + word * table.slots.size();
      g.secondaries.push_back(std::move(e));
    }
    out = std::move(g);
    return out;
  };
  // A virtual destructor's deleting entry: D1, then sized `operator delete` (§5.1.4.3).
  auto deleting_entry = [&](const FunctionDef& f, const sema::ClassRec& owner) {
    const auto& entity = world.entities.rec(f.entity);
    const auto size = program.class_size(entity.scope);
    const auto alignment = program.class_size(entity.scope, /*alignment=*/true);
    // A class with new-extended alignment releases through the aligned function, which the
    // deleting entry does not call yet (#2149).
    if (!size || !alignment || *alignment > world.target.default_new_alignment) {
      block_virtual_emission(tu, program, owner);
      return false;
    }
    const auto global = world.allocation_function(sema::AllocationFunction::deallocate_sized);
    const DeletingRelease release = deleting_release(world, f.body, global);
    if (release.global) root_deallocator = global;
    const ast::Loc location{f.item, f.body_offset};
    ast::DeclSema deleting = f.decl;
    deleting.entity = destructor_variant(world, f.entity, sema::EntityKind::deleting_destructor);
    declare(deleting, location);
    FunctionDef d0{deleting.entity, deleting, deleting_destructor_body(world, f, release, *size),
                   f.item, f.body_offset, f.this_type};
    d0.body.locals = ins.intern_seq(std::span<const ast::LocalRec>{});
    d0.body.closures = ins.intern_seq(std::span<const ast::ClosureDef>{});
    d0.coalesced = f.coalesced;
    d0.vague = f.vague;
    tu.functions.push_back(std::move(d0));
    return true;
  };
  auto dynamic_member = [&](std::size_t index) {
    const FunctionDef f = tu.functions[index];
    const auto& entity = world.entities.rec(f.entity);
    if (entity.kind != sema::EntityKind::constructor && entity.kind != sema::EntityKind::destructor) return true;
    const auto* owner = classes.find(entity.scope);
    if (!owner || !owner->dynamic || f.body.tree == ast::NodeId::none) return true;
    // A class with virtual bases has its tables installed with its base-object variants, below
    // (`virtual_base_classes`); here only a virtual destructor gets its deleting entry (#1780).
    if (owner->vbase_layout)
      return entity.kind != sema::EntityKind::destructor || !f.decl.is_virtual || deleting_entry(f, *owner);
    // Native layout does not apply every alignment attribute sema erases (#309, #999).
    for (EntityId c = entity.scope; c != EntityId::none;) {
      const auto& record = classes.rec(c);
      if (uncertain_layouts.contains(c) || record.has_explicit_alignment()) {
        block_virtual_emission(tu, program, *owner);
        return false;
      }
      c = record.dynamic && record.dynamic->primary_base ? record.bases[record.dynamic->primary].cls : EntityId::none;
    }
    // A specialization for a TU-local type has a TU-local table, which binds locally
    // (`symbol_linkage`, #1155).
    const auto& group = group_layout(entity.scope);
    if (!group) {
      block_virtual_emission(tu, program, *owner);
      return false;
    }
    const EntityId table = sema::virtual_table_entity(world, entity.scope);
    tu.base_object_variants.insert(f.entity);
    tu.functions[index].secondary_vptrs = group->vptrs;
    if (entity.kind == sema::EntityKind::constructor) {
      tu.functions[index].constructor_table = table;
      return true;
    }
    tu.functions[index].destructor_table = table;
    // Itanium C++ ABI §5.1.4.3: a destructor destroys its base subobject with the base-object entry.
    const auto& tree = ins.ast;
    if (tree.is<ast::Destructor>(f.body.tree)) {
      const auto destructor = tree.get<ast::Destructor>(f.body.tree);
      ast::Builder b(world.ins);
      std::vector<ast::Child> members;
      bool changed = false;
      for (ast::Child m : tree.children(destructor.members)) {
        if (tree.is<ast::DestroyMember>(m.id)) {
          const auto destroy = tree.get<ast::DestroyMember>(m.id);
          const auto* base = destroy.field == ~0u ? classes.find(world.types.class_of(destroy.type)) : nullptr;
          // A base destructor defined in this unit shares its code with its D2 alias here.
          const bool defined_here = program.function_defined_before(destroy.destructor, program.end()) ||
                                    std::ranges::contains(program.instances(), destroy.destructor,
                                                          [](const auto* in) { return in->spec; }) ||
                                    std::ranges::contains(program.synthesized(), destroy.destructor,
                                                          [](const auto& s) { return s.decl.entity; });
          if (base && base->dynamic && !defined_here) {
            const EntityId entry = destructor_variant(world, destroy.destructor, sema::EntityKind::base_object_destructor);
            ast::DeclSema d{};
            d.kind = ast::DeclKind::function;
            d.entity = entry;
            d.type = world.entities.rec(entry).type;
            declare(d, ast::Loc{f.item, f.body_offset});
            members.push_back({b.add(ast::DestroyMember{destroy.field, destroy.type, entry, destroy.virtual_}, 0), m.at});
            changed = true;
            continue;
          }
        }
        members.push_back({b.adopt(m.id), m.at});
      }
      if (changed) {
        const ast::Child body{b.adopt(destructor.body.id), destructor.body.at};
        tu.functions[index].body.tree = b.commit(ast::Child{b.add(ast::Destructor{body, b.list(members),
            destructor.deallocation, destructor.deallocation_sized}, 0), 0}).id;
      }
    }
    if (!f.decl.is_virtual) return true;
    return deleting_entry(f, *owner);
  };
  auto record_class_rtti_abi = [&](const ast::DeclSema& d, std::uint32_t k) {
    if (!target_is_linux || d.kind != ast::DeclKind::class_ || d.entity == EntityId::none) return;
    const bool friend_declaration = (d.flags & sema::decl_flag::friend_) != 0;
    if (program.class_rtti_declaration_has_unapplied_abi(d.entity, k, friend_declaration))
      classes_with_unapplied_rtti_abi.insert(d.entity);
  };
  auto record_class_template_spellings = [&](ast::SeqId<ast::TemplateTypeSpelling> spellings, std::uint32_t k) {
    for (const auto& spelling : ins.seqs.elements(spellings)) {
      const auto located = std::pair{ast::Loc{program.id(k), spelling.at}, spelling.arguments};
      auto [it, added] = tu.class_template_spellings.try_emplace(spelling.specialization, located);
      if (!added && it->second.first.item == located.first.item && located.first.offset < it->second.first.offset)
        it->second = located;
    }
  };
  for (std::uint32_t k = first; k < items.items.size() && k < end; ++k) {
    const items::Item& it = items.items[k];
    // Items of the global namespace, and the members of its classes and their nested classes.
    bool member = it.parent != items::none && items.items[it.parent].kind == items::ItemKind::class_def &&
                  (program.in_global_scope(it.parent) || program.nested_class_def(it.parent));
    if (!program.in_global_scope(k) && !member) continue;
    if (const auto* body = program.analysed_body(k)) record_class_template_spellings(body->template_type_spellings, k);
    // A class template member is not emitted from its pattern. A friend class declaration
    // can still introduce an ordinary class in the enclosing namespace ([dcl.type.elab]).
    if (member && !program.enclosing_heads(k).empty()) {
      if (const auto* pattern = target_is_linux || program.compatibility() == ast::Compatibility::clang ? program.analysed_item(k) : nullptr) {
        record_class_template_spellings(pattern->template_type_spellings, k);
        if (target_is_linux)
          for (const auto& declaration : ins.seqs.elements(pattern->decls))
            if (declaration.flags & sema::decl_flag::friend_) record_class_rtti_abi(declaration, k);
      }
      continue;
    }
    if (it.kind != items::ItemKind::declaration && it.kind != items::ItemKind::function &&
        it.kind != items::ItemKind::class_def && it.kind != items::ItemKind::enum_def)  // its declarators: `struct S { … } s;`
      continue;
    const ast::ItemSema& is = program.item_sema(k).value;
    record_class_template_spellings(is.template_type_spellings, k);
    if (!ast::is_none(is.asm_hidden_symbol))
      tu.asm_hidden_symbols.push_back({std::string(ins.names.spelling(is.asm_hidden_symbol)),
                                       {program.id(k), is.asm_directive_at}});
    std::vector<ast::DeclSema> decls = ins.seqs.elements(is.decls);
    for (ast::DeclSema& decl : decls) decl = program.completed_declaration(decl);
    // The declarators, by declaration ordinal: their constants and item-relative locations (the
    // group is at the item's start).
    std::vector<std::optional<ast::Declarator>> declarators(decls.size());
    std::vector<std::optional<ast::Loc>> at(decls.size());
    if (is.tree != ast::NodeId::none && ins.ast.is<ast::DeclGroup>(is.tree)) {
      for (ast::Child c : ins.ast.children(ins.ast.get<ast::DeclGroup>(is.tree).declarators)) {
        auto dr = ins.ast.get<ast::Declarator>(c.id);
        if (dr.decl >= decls.size()) continue;
        declarators[dr.decl] = dr;
        at[dr.decl] = ast::Loc{program.id(k), c.at};
      }
    }
    const auto head_end = it.has_body() ? it.body_begin :
                          it.kind == items::ItemKind::class_def ? it.brace_begin : it.end;
    const bool attributed = parse::layout_attribute(region, it.begin, head_end, parse::LayoutAttributes::any);
    if (attributed && !tu.has_raw_linkage_names)
      for (std::uint32_t t = it.begin; t + 1 < head_end; ++t) {
        if (region.tokens[t].kind != lex::Tk::identifier || region.tokens[t + 1].kind != lex::Tk::l_paren) continue;
        auto name = region.name(region.tokens[t]);
        if (name.starts_with("__") && name.ends_with("__") && name.size() > 4) name = name.substr(2, name.size() - 4);
        if (name == "alias" || name == "weakref" || name == "ifunc" || name == "symver") {
          tu.has_raw_linkage_names = true;
          break;
        }
      }
    for (std::size_t i = 0; i < decls.size(); ++i) {
      const auto& d = decls[i];
      declare(d, at[i]);
      if (d.kind == ast::DeclKind::function) {
        collect_constraint_lambdas(ins, d.head_constraint.expression, tu.written_constraint_lambdas);
        collect_constraint_lambdas(ins, d.trailing_constraint.expression, tu.written_constraint_lambdas);
      }
      record_class_rtti_abi(d, k);
      if (d.kind == ast::DeclKind::function && d.entity != EntityId::none &&
          (attributed || ins.seqs.size(d.annotations) != 0) &&
          !program.is_namespace(world.entities.rec(d.entity).scope))
        attributed_members.insert(d.entity);
    }
    // A template's definition, or a class template's member defined outside it, is not code; its
    // instances are, below.
    if (!decls.empty() && ((decls[0].flags & sema::decl_flag::template_) || ins.seqs.size(decls[0].template_params) > 0))
      continue;
    closures_of(is.closures, program.id(k), 0, true);
    if (it.kind == items::ItemKind::function && it.has_body() && !decls.empty() && decls[0].entity != EntityId::none &&
        !(decls[0].flags & sema::decl_flag::deleted) && !program.defaulted_member_definition(k, decls[0])) {
      // A placeholder return type is the one its body deduced ([dcl.spec.auto]).
      const ast::BodySema& body = program.analyze_body(k).value;
      ast::DeclSema d = decls[0];
      if (body.deduced) d.type = body.deduced_type;
      const auto& entity = world.entities.rec(d.entity);
      // The checked body has no native callers or table entry (Itanium C++ ABI §2.5.2).
      if (d.is_virtual && (d.flags & sema::decl_flag::consteval_)) continue;
      // An immediate function's calls are all folded ([expr.const]), so it has no code: a free
      // function, or a constructor defined in or outside its class. Sema has checked the body and
      // keeps it for constant evaluation.
      const bool immediate_free = !member && entity.kind == sema::EntityKind::function && program.is_namespace(entity.scope) &&
                                  !ins.names.spelling(entity.name).empty();
      const bool immediate_constructor = entity.kind == sema::EntityKind::constructor;
      if ((d.flags & sema::decl_flag::consteval_) && (immediate_free || immediate_constructor) && !it.template_depth &&
          !it.specialization && entity.templ == EntityId::none && can_defer_body(body))
        continue;
      // GCC defers repeated C-linkage definitions across namespaces until code generation.
      if (!tu.duplicate_c_definition && program.compatibility() == ast::Compatibility::gcc &&
          (d.flags & sema::decl_flag::lang_c) && program.function_defined_before(d.entity, k))
        tu.duplicate_c_definition = at.front().value_or(ast::Loc{program.id(k), 0});
      tu.functions.push_back({d.entity, d, body, program.id(k), it.body_begin - it.begin, program.this_type(d)});
      tu.functions.back().emit_if_referenced = immediate_if_referenced(d, entity, body);
      namespace flag = sema::decl_flag;
      constexpr auto static_constexpr = flag::member | flag::static_ | flag::constexpr_;
      if (member && (d.flags & static_constexpr) == static_constexpr &&
          !(d.flags & (flag::consteval_ | flag::specialization)) &&
          !d.is_virtual && entity.kind == sema::EntityKind::function && entity.templ == EntityId::none &&
          !it.specialization) {
        const auto& owner = world.entities.rec(entity.scope);
        const auto* record = classes.find(entity.scope);
        const auto& head = items.items[it.parent];
        tu.functions.back().private_constexpr = owner.kind == sema::EntityKind::class_ && owner.templ == EntityId::none &&
            !ins.names.spelling(owner.name).empty() && program.is_namespace(owner.scope) && record &&
            record->access_of(d.entity) == ast::Access::private_ && !head.specialization && !head.template_depth &&
            !parse::layout_attribute(region, head.begin, head.brace_begin, parse::LayoutAttributes::any) &&
            !parse::layout_attribute(region, head.brace_end, head.end, parse::LayoutAttributes::any) && can_defer_body(body);
      }
      const bool virtual_destructor = entity.kind == sema::EntityKind::destructor && d.is_virtual;
      const auto derived = virtual_destructor ? program.derived_virtual_destructor_ownership(entity.scope) : std::nullopt;
      const bool derived_producer = derived && derived->owns_derived_key;
      if (virtual_destructor && (derived_producer || program.peer_root_destructor_producer(entity.scope))) {
        auto& complete = tu.functions.back();
        const ast::Loc location{complete.item, complete.body_offset};
        std::uint64_t object_size = world.target.pointer_size;
        // Read before the body is lowered: the class's own deallocation function, if any.
        const DeletingRelease release =
            deleting_release(world, complete.body, world.allocation_function(sema::AllocationFunction::deallocate_sized));
        if (derived_producer) {
          const auto base_entry = destructor_variant(world, derived->base_destructor, sema::EntityKind::base_object_destructor);
          if (!lower_derived_destructor_body(world, complete, *derived, base_entry)) {
            block_virtual_emission(tu, program, classes.rec(entity.scope));
            return tu;
          }
          ast::DeclSema imported{};
          imported.kind = ast::DeclKind::function;
          imported.entity = base_entry;
          imported.type = world.entities.rec(base_entry).type;
          declare(imported, location);
          object_size = derived->size;
        } else if (!root_destructor_body_supported(program, entity.scope, body)) {
          block_virtual_emission(tu, program, classes.rec(entity.scope));
          return tu;
        }
        // The peer can replace this ordinary implicit declaration. A written declaration in
        // the producer can instead carry ABI attributes erased by sema.
        if (release.global) {
          root_deallocator = release.function;
          if (program.declaration(root_deallocator->entity, program.end()) ||
              !program.asm_label(root_deallocator->entity).empty() ||
              program.has_unapplied_declaration_attributes(root_deallocator->entity)) {
            block_virtual_emission(tu, program, classes.rec(entity.scope));
            return tu;
          }
        }
        complete.destructor_table = sema::virtual_table_entity(world, entity.scope);
        tu.base_object_variants.insert(complete.entity);
        ast::DeclSema deleting = d;
        deleting.entity = destructor_variant(world, complete.entity, sema::EntityKind::deleting_destructor);
        declare(deleting, location);
        tu.functions.push_back({deleting.entity, deleting, deleting_destructor_body(world, complete, release, object_size),
                                location.item, location.offset, complete.this_type});
        continue;
      }
      if (!member) {
        std::vector<EntityId> layout_inputs;
        if (program.supports_base_object_variant(d.entity, uncertain_layouts, &layout_inputs))
          part.base_object_variant_layouts.emplace_back(d.entity, std::move(layout_inputs));
      }
      // A written ordinary body starts at '{'. Other starts include a function-try-block and a
      // constructor initializer. Synthetic bodies and instantiations never enter this path, and a
      // Linux constructor gets its landing pads from irgen (`unwind_cleanups`).
      if (!(linux_unwind && entity.kind == sema::EntityKind::constructor) && !member && tu.main != d.entity &&
          !it.specialization && program.region().tokens[it.body_begin].kind == lex::Tk::l_brace) {
        auto& f = tu.functions.back();
        if (linux_unwind && exceptions_enabled) {
          f.hosted_catch = hosted_catch(program, d, body);
          f.unwind = f.hosted_catch ? UnwindEligibility::hosted_catch : cleanup_free_definition(program, d, body);
        } else if (cleanup_free_definition(program, d, body) == UnwindEligibility::cleanup_free) {
          f.unwind = UnwindEligibility::cleanup_free;
        }
        if (exceptions_enabled && f.unwind == UnwindEligibility::none) {
          f.cleanup_call = hosted_cleanup_call(program, d, body);
          if (f.cleanup_call != ast::NodeId::none) f.unwind = UnwindEligibility::hosted_cleanup;
        }
      }
      coalesce_inline_function(tu.functions.back(), member);
      if (!dynamic_member(tu.functions.size() - 1)) return tu;
      outline_openmp(tu.functions.size() - 1);
      closures_of(body.closures, program.id(k), it.body_begin - it.begin);
      continue;
    }
    // Variable definitions, with the constants their declarators were initialized with.
    for (std::size_t i = 0; i < decls.size(); ++i) {
      const ast::DeclSema& d = decls[i];
      if (!declarators[i] || d.kind != ast::DeclKind::variable || d.entity == EntityId::none ||
          !(d.flags & sema::decl_flag::definition) || (d.flags & sema::decl_flag::template_))
        continue;
      const ast::Declarator& declarator = *declarators[i];
      tu.variables.push_back({d.entity, d.type, declarator.value, at[i]});
      tu.variables.back().coalesced = weak_inline_variable(d);
      dynamic_variable(d, declarator.value, declarator.init, *at[i]);
    }
  }

  // The function template specializations instantiated at the end of the unit ([temp.inst]), in
  // order of instantiation. A specialization that is only declared here is an external reference.
  for (const parse::Program::Instance* in : program.instances()) {
    if (in->failed || in->body.value.tree == ast::NodeId::none) continue;
    const items::Item& it = items.items[in->item];
    declare(in->decl, ast::Loc{program.id(in->item), 0});  // errors in its name point at the template
    if (!program.emits_instance(in->spec)) continue;
    // An immediate constructor's calls are all folded ([expr.const]): a constructor template's
    // specialization, or a constructor of a class template's specialization.
    const auto& entity = world.entities.rec(in->spec);
    if ((in->decl.flags & sema::decl_flag::consteval_) && entity.kind == sema::EntityKind::constructor &&
        can_defer_body(in->body.value))
      continue;
    tu.functions.push_back({in->spec, in->decl, in->body.value, program.id(in->item), in->body_offset(it),
                            program.this_type(in->decl)});
    tu.functions.back().vague = true;
    if (in->part) {
      declaration_closure_member(tu.functions.back());
      closures_of(in->body.value.closures, program.id(in->item), *in->part, true);
      continue;
    }
    auto& definition = tu.functions.back();
    if (names_constraint_closure(program, in->spec)) {
      definition.emit_if_referenced = true;
      continue;
    }
    definition.emit_if_referenced = immediate_if_referenced(in->decl, entity, in->body.value);
    definition.plain_immediate_template = definition.emit_if_referenced && program.is_namespace(entity.scope) &&
                                          !ins.names.spelling(entity.name).empty();
    const bool direct_class_arguments = has_class_argument(entity);
    const bool class_value_member = entity.scope != EntityId::none && has_class_argument(world.entities.rec(entity.scope));
    if (direct_class_arguments || class_value_member)
      definition.unsupported_class_parameter_abi = !can_defer_body(in->body.value) ||
          !program.plain_class_template_function(entity.templ, in->item) ||
          (direct_class_arguments && !program.is_namespace(entity.scope));
    // These implicit namespace specializations can occur in every unit using the same
    // canonical class argument, including units compiled by an Itanium ABI peer.
    if (direct_class_arguments && !definition.unsupported_class_parameter_abi &&
        entity.kind == sema::EntityKind::function && entity.templ != EntityId::none &&
        entity.linkage == ast::Linkage::external && program.is_namespace(entity.scope) &&
        !names_tu_local(program, entity.scope, true) && !names_tu_local(program, in->decl.type, true) &&
        program.asm_label(in->spec).empty() &&
        !std::ranges::any_of(entity.args, [&](const ast::TemplateArg& a) { return names_tu_local(program, a, true); }))
      definition.coalesced = true;
    // An implicit instantiation is defined in every unit that uses it ([temp.inst]). A dynamic
    // class's are also named by its weak table, wherever the members are written.
    const auto* dynamic_owner = entity.kind == sema::EntityKind::function_template ? nullptr : classes.find(entity.scope);
    // A constructor template's specializations install the table too.
    const bool dynamic_specialization = dynamic_owner && dynamic_owner->dynamic &&
                                        (in->decl.is_virtual || entity.kind != sema::EntityKind::function);
    if (dynamic_specialization) {
      definition.coalesced = std::ranges::none_of(entity.args, [&](const ast::TemplateArg& a) {
        return names_tu_local(program, a, true);
      }) && std::ranges::none_of(entity.args, [&](const ast::TemplateArg& a) {
        return a.kind == ast::TemplateArgKind::type && internal_type(a.type);
      });
      if (!dynamic_member(tu.functions.size() - 1)) return tu;
    } else if (it.parent != items::none && items.items[it.parent].kind == items::ItemKind::class_def) {
      const bool ordinary_member = ordinary_class_template_member(entity) && !in->decl.is_virtual &&
                                   symbol_linkage(in->decl) == ast::Linkage::external;
      // A friend function a class template's specialization defines is inline as its members
      // are ([class.friend]/7, #259).
      const bool class_friend = (in->decl.flags & sema::decl_flag::friend_) && entity.kind == sema::EntityKind::function &&
                                entity.templ == EntityId::none && !tu_local_class_friend(in->spec);
      if (entity.kind == sema::EntityKind::destructor || ordinary_member || class_friend)
        coalesce_inline_function(tu.functions.back(), true);
    }
    closures_of(in->body.value.closures, program.id(in->item), it.body_begin - it.begin);
  }
  // The variable template specializations instantiated ([temp.inst]/7), with their constants.
  for (const parse::Program::VarInstance& v : program.variable_instances()) {
    if (!sema::no_errors(v.cell.diags) || !program.emits_instance(v.spec)) continue;
    const ast::ItemSema& is = v.cell.value;
    closures_of(is.closures, program.id(v.item), 0, true);
    for (std::size_t i = 0; i < ins.seqs.size(is.decls); ++i) {
      ast::DeclSema d = ins.seqs.at(is.decls, i);
      if (d.entity != v.spec) continue;
      ast::Loc at{program.id(v.item), 0};
      declare(d, at);
      ast::ConstId value = ast::ConstId::none;
      ast::Child init{};
      if (is.tree != ast::NodeId::none && ins.ast.is<ast::DeclGroup>(is.tree))
        for (ast::Child c : ins.ast.children(ins.ast.get<ast::DeclGroup>(is.tree).declarators))
          if (auto dr = ins.ast.get<ast::Declarator>(c.id); dr.decl == i) {
            value = dr.value;
            init = dr.init;
          }
      if (!(d.flags & sema::decl_flag::definition)) continue;
      tu.variables.push_back({d.entity, d.type, value, at});
      // A variable template's specialization, a class template specialization's static data
      // member, or its static data member template's specialization, has vague linkage: each
      // unit that uses it defines it, weak (Itanium C++ ABI §5.2.4, [temp.inst], [temp.static]).
      // An explicit specialization is inline only if declared so ([temp.expl.spec]).
      tu.variables.back().coalesced = (d.flags & sema::decl_flag::specialization) ? weak_inline_variable(d) : weak_if_inline(d);
      dynamic_variable(d, value, init, at);
    }
  }
  // The static data members of class template specializations that are defined in the class
  // (constexpr or inline, [class.static.data]/4) and used, with their constants.
  for (const auto& initializer : program.member_initializers())
    if (initializer.emits_closures())
      closures_of(initializer.closures, program.id(initializer.item), 0, true);
  for (const auto& part : program.replayed_closures()) closures_of(part.closures, program.id(part.item), 0, true);
  for (const parse::Program::MemberInstance& m : program.member_instances()) {
    if (!sema::no_errors(m.cell->diags) || world.types.is_dependent(world.types.class_type(m.spec))) continue;
    const ast::ItemSema& is = m.cell->value;
    closures_of(is.closures, program.id(m.item), 0, true);
    if (is.tree == ast::NodeId::none || !ins.ast.is<ast::DeclGroup>(is.tree)) continue;
    for (ast::Child c : ins.ast.children(ins.ast.get<ast::DeclGroup>(is.tree).declarators)) {
      auto dr = ins.ast.get<ast::Declarator>(c.id);
      if (dr.decl >= ins.seqs.size(is.decls)) continue;
      ast::DeclSema d = ins.seqs.at(is.decls, dr.decl);
      if (d.kind != ast::DeclKind::variable || d.entity == EntityId::none || !(d.flags & sema::decl_flag::definition) ||
          (d.flags & sema::decl_flag::template_))  // a static data member template's specializations are instantiated
        continue;
      // The checked declaration can survive even when its replayed initializer has no native use.
      const bool lazy = program.is_lazy_member(d.entity);
      if (lazy && !program.used_member(d.entity)) continue;
      ast::Loc at{program.id(m.item), c.at};
      declare(d, at);
      if (lazy && !program.emits_lazy_member(d.entity)) continue;
      const ast::ConstId value = lazy ? program.member_init(d.entity) : dr.value;
      tu.variables.push_back({d.entity, d.type, value, at});
      if (value != ast::ConstId::none) tu.variables.back().coalesced = weak_inline_variable(d);
      else if (!lazy && dynamic_variable(d, value, dr.init, at)) tu.variables.back().coalesced = weak_if_inline(d);
    }
  }
  for (EntityId spec : program.required()) {
    ast::DeclSema d{};
    d.entity = spec;
    d.type = world.entities.rec(spec).type;
    declare(d, std::nullopt);
  }
  // The implicitly defined special members needed by this unit ([special]). The implicit
  // constructors of dynamic classes and of classes containing one are emitted where something
  // calls them, as a keyless table is emitted where something installs it (#309).
  std::vector<std::size_t> on_use;
  const auto emit_synthesized = [&](std::size_t i) {
    const parse::Program::Synthesized& s = program.synthesized()[i];
    const EntityId cls = program.synthesized_class(s);
    declare(s.decl, std::nullopt);
    tu.functions.push_back({s.decl.entity, s.decl, program.synthesized_body(i), program.id(s.item), 0, program.this_type(s.decl)});
    tu.functions.back().vague = true;
    using enum parse::Program::SpecialMember;
    if ((s.kind == default_constructor || s.kind == copy_constructor) && classes.rec(cls).dynamic)
      part.implicit_dynamic_constructors.insert(s.decl.entity);
    if (s.kind == destructor) coalesce_inline_function(tu.functions.back(), true);
    // Implicit and defaulted special members are inline ([class.copy.ctor], [dcl.fct.def.default]).
    else tu.functions.back().coalesced = !internal_class(cls) && !names_tu_local(program, cls, /*include_value_types=*/true);
    const std::size_t function = tu.functions.size() - 1;
    // The lambdas of default member initializers that a constructor runs.
    closures_of(tu.functions.back().body.closures, program.id(s.item), 0);
    return dynamic_member(function);
  };
  for (std::size_t i = 0; i < program.synthesized().size(); ++i) {
    const parse::Program::Synthesized& s = program.synthesized()[i];
    const EntityId cls = program.synthesized_class(s);
    // A class template's current instantiation is not code ([temp.dep.type]).
    if (world.types.is_dependent(world.types.class_type(cls))) continue;
    // A deleted implicit constructor of a dynamic class has no body (`validate_dynamic_constructors`).
    if (program.synthesized_body(i).tree == ast::NodeId::none) continue;
    if (program.emitted_on_use(s.decl.entity)) {
      on_use.push_back(i);
      continue;
    }
    if (!emit_synthesized(i)) return tu;
  }
  // The special members the emitted code uses, to a fixed point over the bodies emitted for them
  // and the tables they install.
  std::set<EntityId> used;
  {
    // The startup function is built at the merge, but its special members must be
    // selected by the Program that holds their instantiated definitions.
    std::vector<EntityId> refs;
    for (const auto& initializer : dynamic) {
      if (initializer.init.id != ast::NodeId::none) program.references(initializer.init.id, refs);
      if (initializer.destructor != EntityId::none) refs.push_back(initializer.destructor);
    }
    used.insert(refs.begin(), refs.end());
  }
  part.dynamic = std::move(dynamic);
  const auto use_table = [&](this auto&& self, EntityId cls) -> void {
    const auto* record = classes.find(cls);
    if (!record || !record->dynamic) return;
    for (const sema::VirtualSlot& slot : record->dynamic->slots) used.insert(slot.function);
    for (const sema::SecondaryTable& table : record->dynamic->secondaries)
      for (const sema::VirtualSlot& slot : table.slots) used.insert(slot.function);
    for (const sema::GroupTable& table : record->dynamic->group)
      for (const sema::VirtualSlot& slot : table.slots) used.insert(slot.function);
    // Its construction tables hold its bases' entries (Itanium C++ ABI §2.6.4, #1780).
    for (const sema::BaseRec& base : record->bases)
      if (const auto* b = classes.find(base.cls); b && b->vbase_layout) self(base.cls);
  };
  // On-demand analysis can publish classes while these loops run (`classes()` is a span).
  for (EntityId c : std::vector<EntityId>(classes.classes().begin(), classes.classes().end()))
    if (const auto& record = classes.rec(c);
        record.dynamic && record.dynamic->key_function != EntityId::none &&
        program.function_defined_before(record.dynamic->key_function, program.end()))
      use_table(c);
  std::size_t scanned = 0;
  const auto scan = [&] {
    std::vector<EntityId> refs;
    for (; scanned < tu.functions.size(); ++scanned) {
      const FunctionDef& f = tu.functions[scanned];
      if (f.body.tree != ast::NodeId::none) program.references(f.body.tree, refs);
      for (EntityId table : {f.constructor_table, f.destructor_table})
        if (table != EntityId::none) use_table(world.entities.rec(table).scope);
    }
    used.insert(refs.begin(), refs.end());
  };
  for (bool more = true; more;) {
    scan();
    more = false;
    for (std::size_t& i : on_use) {
      if (i == std::numeric_limits<std::size_t>::max() || !used.contains(program.synthesized()[i].decl.entity)) continue;
      if (!emit_synthesized(i)) return tu;
      i = std::numeric_limits<std::size_t>::max();
      more = true;
    }
  }
  for (const auto& source_import : program.source_imports())
    if (first <= source_import.item && source_import.item < end)
      for (const auto& entry : source_import.exports)
        if (entry.declaration.kind == ast::DeclKind::function) {
          auto declaration = entry.declaration;
          declaration.flags &= ~sema::decl_flag::definition;
          declare(declaration, ast::Loc{program.id(source_import.item), 0});
        }
  // The tables of the dynamic classes this unit defines: strong where the key function is
  // defined here and not inline; weak where it has none (or an inline one) and a constructor or
  // destructor emitted here installs it (Itanium C++ ABI §5.2.3). A derived descriptor names
  // its base's; a keyless base whose table is not used here gets its descriptor alone.
  std::vector<DynamicClassEmission> dynamic_classes;
  std::set<EntityId> peer_primary_bases;
  // The classes with virtual bases whose tables, VTTs, constructors and destructors this unit
  // emits (#1780): every polymorphic class in their hierarchies is a dynamic one, and no dynamic
  // virtual base of a class there is also its direct nonvirtual base (#2511). Others are refused
  // below.
  std::set<EntityId> virtual_base_classes;
  std::map<EntityId, VirtualBaseModel> virtual_base_models;
  const auto virtual_base_tables = [&](EntityId c) {
    if (!classes.rec(c).vbase_layout) return false;
    std::set<EntityId> seen;
    return [&](this auto&& self, EntityId k) -> bool {
      if (!seen.insert(k).second) return true;
      const auto* r = classes.find(k);
      if (!r || !r->defined || (r->polymorphic && !r->dynamic) || r->virtual_layout_unsupported || r->unapplied_layout ||
          uncertain_layouts.contains(k) || (!r->vbase_layout && !r->dynamic && r->layout_requires_virtual_support))
        return false;
      if ((r->vbase_layout || r->dynamic) && (r->has_explicit_alignment() || internal_class(k) ||
                              names_tu_local(program, k, /*include_value_types=*/true) ||
                              (r->vbase_layout && std::ranges::any_of(r->bases, [&](const sema::BaseRec& base) {
                                // A dynamic class that is both a direct nonvirtual base and a
                                // virtual base needs a table per occurrence (#2511).
                                const auto* repeated = classes.find(base.cls);
                                return !base.virtual_ && std::ranges::contains(r->vbase_layout->virtual_bases, base.cls) &&
                                       (!repeated || repeated->dynamic || repeated->polymorphic || repeated->vbase_layout);
                              }))))
        return false;
      return std::ranges::all_of(r->bases, [&](const sema::BaseRec& base) { return self(base.cls); });
    }(c);
  };
  // Itanium §2.9.5: a class's descriptor shape, from its direct bases and where they are.
  auto rtti_shape = [&](EntityId c) -> std::optional<RttiShape> {
    const auto& record = classes.rec(c);
    RttiShape out{.cls = c};
    if (record.bases.empty()) return out;
    const sema::BaseRec& first = record.bases.front();
    // A single public primary base is at offset zero.
    if (record.bases.size() == 1 && !first.virtual_ && first.access == ast::Access::public_ && record.dynamic &&
        record.dynamic->primary_base) {
      out.si_base = first.cls;
      return out;
    }
    const auto offsets = program.base_offsets(c);
    if (!offsets || offsets->size() != record.bases.size()) return std::nullopt;
    if (record.bases.size() == 1 && !first.virtual_ && first.access == ast::Access::public_ && offsets->front() == 0) {
      out.si_base = first.cls;
      return out;
    }
    out.vmi = true;
    // `__non_diamond_repeat_mask`: a class is a base subobject more than once;
    // `__diamond_shaped_mask`: a virtual base is reached along more than one path.
    std::map<EntityId, std::uint32_t> count, reached;
    const auto walk = [&](this auto&& self, EntityId cls) -> void {
      for (const sema::BaseRec& base : classes.rec(cls).bases) {
        if (base.virtual_ && reached[base.cls]++ != 0) continue;
        ++count[base.cls];
        self(base.cls);
      }
    };
    walk(c);
    if (std::ranges::any_of(count, [](const auto& entry) { return entry.second > 1; })) out.vmi_flags |= 1;
    if (std::ranges::any_of(reached, [](const auto& entry) { return entry.second > 1; })) out.vmi_flags |= 2;
    for (std::size_t i = 0; i < record.bases.size(); ++i) {
      const sema::BaseRec& base = record.bases[i];
      const std::int64_t access = base.access == ast::Access::public_ ? 2 : 0;
      if (!base.virtual_) {
        out.vmi_bases.emplace_back(base.cls, std::int64_t((*offsets)[i] << 8) | access);
        continue;
      }
      // A virtual base's offset is where its vbase offset entry is, before the address point,
      // with `__virtual_mask`.
      const auto index = virtual_base_tables(c) ? record.vbase_layout->vbase_index(base.cls) : std::nullopt;
      if (!index) return std::nullopt;  // #1780
      const std::int64_t entry = -std::int64_t(3 + *index) * std::int64_t(world.target.pointer_size);
      out.vmi_bases.emplace_back(base.cls, entry * 256 | access | 1);
    }
    return out;
  };
  std::set<EntityId> plain_seen;
  std::vector<RttiShape> plain_rtti;
  // The nonpolymorphic bases' descriptors, each after its own bases'.
  const auto plain_bases = [&](this auto&& self, const RttiShape& shape) -> bool {
    std::vector<EntityId> bases;
    if (shape.si_base != EntityId::none) bases.push_back(shape.si_base);
    for (const auto& [base, offset_flags] : shape.vmi_bases) bases.push_back(base);
    for (EntityId base : bases) {
      const auto& record = classes.rec(base);
      if (record.polymorphic || !plain_seen.insert(base).second) continue;
      auto own = rtti_shape(base);
      if (!own || !self(*own)) return false;
      plain_rtti.push_back(std::move(*own));
    }
    return true;
  };
  // The tables and type information name the class and its bases.
  const auto hidden_value = [&](this auto&& self, EntityId cls) -> bool {
    return names_hidden_class_value(cls, nullptr) ||
           std::ranges::any_of(classes.rec(cls).bases, [&](const sema::BaseRec& base) { return self(base.cls); });
  };
  for (EntityId c : std::vector<EntityId>(classes.classes().begin(), classes.classes().end())) {
    const auto& record = classes.rec(c);
    if (record.peer_automatic_primary_base != EntityId::none)
      peer_primary_bases.insert(record.peer_automatic_primary_base);
    if (record.vbase_layout) {
      // A table group with vbase offsets, and with vcall offsets and entries where it is
      // polymorphic: strong where its key function is defined, else weak where a constructor or
      // destructor installs it. Without one, its constructors and destructors are refused below.
      if (!virtual_base_tables(c)) continue;
      auto rtti = rtti_shape(c);
      auto model = virtual_base_model(program, classes, c, world.target.pointer_size,
                                      construction_shape(program.compatibility()));
      if (!rtti || !model || !plain_bases(*rtti) || hidden_value(c)) continue;
      const sema::DynamicClass* dynamic = record.dynamic ? &*record.dynamic : nullptr;
      const EntityId key_function = dynamic ? dynamic->key_function : EntityId::none;
      const auto key = program.member_decl(key_function);
      DynamicClassEmission emission{c, dynamic && dynamic->primary_base ? record.bases[dynamic->primary].cls : EntityId::none,
                                    key_function, record.defined,
                                    key_function != EntityId::none && program.function_defined_before(key_function, program.end()),
                                    key ? std::optional(ast::Loc{key->item, 0}) : std::nullopt,
                                    {}, {}, std::move(*rtti)};
      const auto entries = [](const VirtualBaseModel::Table& t) {
        VirtualTableEntries e{std::int64_t(t.position)};
        for (const auto& entry : t.entries) {
          e.slots.push_back(entry.slot);
          e.adjustments.push_back(entry.adjustment);
          e.vcalls.push_back(entry.vcall);
        }
        return e;
      };
      const auto& main = model->groups.front();
      if (dynamic) {
        if (dynamic->primary_group) emission.primary = entries(main.tables.front());
        else emission.primary.slots = dynamic->slots;
      }
      emission.offsets = main.tables.front().offsets;
      for (std::size_t t = 1; t < main.tables.size(); ++t) {
        emission.secondaries.push_back(entries(main.tables[t]));
        emission.secondary_offsets.push_back(main.tables[t].offsets);
      }
      // The construction groups and the VTT (§2.6). A class with nothing polymorphic emits them
      // only where a constructor or destructor passes a sub-VTT; another emits them with its table.
      if (dynamic || !model->nonvirtual_sub_vtts.empty() || !model->virtual_sub_vtts.empty()) {
        for (std::size_t g = 1; g < model->groups.size(); ++g) {
          ConstructionGroup group{model->groups[g].base, model->groups[g].offset};
          for (const auto& t : model->groups[g].tables) {
            group.tables.push_back({t.offset_to_top, t.offsets, std::uint32_t(t.entries.size())});
            emission.construction_entries.push_back(entries(t));
          }
          emission.construction_groups.push_back(std::move(group));
        }
        emission.vtt = model->vtt;
      }
      dynamic_classes.push_back(std::move(emission));
      virtual_base_classes.insert(c);
      virtual_base_models.emplace(c, std::move(*model));
      continue;
    }
    if (!record.dynamic) continue;
    const auto& dynamic = *record.dynamic;
    const auto key = program.member_decl(dynamic.key_function);
    const auto& group = dynamic.secondaries.empty() ? std::optional<GroupLayout>(GroupLayout{}) : group_layout(c);
    auto rtti = rtti_shape(c);
    if (!group || !rtti || !plain_bases(*rtti) || hidden_value(c)) {
      block_virtual_emission(tu, program, record);
      return tu;
    }
    dynamic_classes.push_back({c, dynamic.primary_base ? record.bases[dynamic.primary].cls : EntityId::none,
                               dynamic.key_function, record.defined,
                               dynamic.key_function != EntityId::none &&
                                 program.function_defined_before(dynamic.key_function, program.end()),
                               key ? std::optional(ast::Loc{key->item, 0}) : std::nullopt, {0, dynamic.slots},
                               group->secondaries, std::move(*rtti)});
  }
  // The class records are gone by `finish_unit`, which certifies throws and handlers: note here
  // which classes thrown in place, or named by a handler, have type information the unit can name,
  // and their descriptors' shapes. A dynamic class's comes with its table; a polymorphic class
  // outside those, or one with a virtual base, has none yet (#1780). arm64 Darwin throws and
  // catches them as well (#1930).
  const bool describes_classes = world.target.triple == ast::x86_64_linux.triple ||
                                 world.target.triple == ast::aarch64_linux.triple ||
                                 world.target.triple == ast::aarch64_darwin.triple;
  auto describe = [&](EntityId cls) {
    if (part.described_exception_classes.contains(cls)) return;
    const auto& record = classes.rec(cls);
    if (record.dynamic || virtual_base_classes.contains(cls)) {
      part.described_exception_classes.insert(cls);
    } else if (!record.polymorphic && !record.vbase_layout) {
      if (auto shape = rtti_shape(cls); shape && plain_bases(*shape)) {
        if (plain_seen.insert(cls).second) plain_rtti.push_back(std::move(*shape));
        part.described_exception_classes.insert(cls);
      }
    }
  };
  // A class `typeid` names has its descriptor where its table is, or a weak one here
  // ([expr.typeid], Itanium C++ ABI §2.9.5), on every target.
  for (EntityId e : program.type_info_uses())
    if (const auto& r = world.entities.rec(e); r.kind == sema::EntityKind::type_info && r.scope != EntityId::none)
      describe(r.scope);
  if (describes_classes)
    for (const FunctionDef& f : tu.functions) {
      if (f.body.tree == ast::NodeId::none) continue;
      auto collect = [&](this auto&& visit, const ast::Red& node) -> void {
        if (node.is<ast::Throw>()) {
          const auto thrown = node.get<ast::Throw>();
          if (thrown.exception_class != EntityId::none && !thrown.staged) describe(thrown.exception_class);
        } else if (node.is<ast::Handler>()) {
          if (const EntityId cls = handler_class(world.types, node.get<ast::Handler>()); cls != EntityId::none)
            describe(cls);
        }
        node.for_each_child(visit);
      };
      collect(ast::Red(ins.ast, f.body.tree, f.body_offset));
    }
  part.dynamic_classes = std::move(dynamic_classes);
  part.plain_rtti = std::move(plain_rtti);
  part.peer_primary_bases = std::move(peer_primary_bases);
  auto declare_virtual_table = [&](EntityId entity, std::optional<ast::Loc> at) {
    ast::DeclSema table{};
    table.kind = ast::DeclKind::variable;
    table.entity = entity;
    table.type = world.entities.rec(entity).type;
    declare(table, at);
  };
  const std::size_t function_count = tu.functions.size();
  for (std::size_t fi = 0; fi < function_count; ++fi) {
    FunctionDef& f = tu.functions[fi];
    f.explicit_weak = weak_declarations.contains(f.entity) && !inline_declarations.contains(f.entity);
    if (f.destructor_table != EntityId::none)
      declare_virtual_table(f.destructor_table, ast::Loc{f.item, f.body_offset});
    if (f.constructor_table != EntityId::none)
      declare_virtual_table(f.constructor_table, ast::Loc{f.item, f.body_offset});
    const auto locals = ins.seqs.elements(f.body.locals);
    if (classes.has_virtual_layouts()) {
      for (const auto& local : locals) {
        if (local.decl == ast::NodeId::none || !ins.ast.is<ast::LocalVar>(local.decl)) continue;
        const auto init = ins.ast.get<ast::LocalVar>(local.decl).init.id;
        if (init == ast::NodeId::none || !ins.ast.is<ast::PeerRootInit>(init)) continue;
        const EntityId table = ins.ast.get<ast::PeerRootInit>(init).vtable;
        const EntityId cls = world.entities.rec(table).scope;
        part.peer_table_uses.emplace_back(cls, virtual_declaration(program, classes.rec(cls)));
        if (seen.contains(std::to_underlying(table))) continue;
        program.ensure_virtual_abi_declarations(cls);
        if (!program.peer_root_vtable_visible(cls)) {
          block_virtual_emission(tu, program, classes.rec(cls));
          return tu;
        }
        declare_virtual_table(table, ast::Loc{f.item, f.body_offset});
      }
    }
    static_locals(world, tu, fi, locals, runtime, threadsafe_statics);
  }
  if (has_typed_cast) {
    // Any definition that can reach native emission needs its RTTI checked here. The object
    // stage can omit an unreferenced immediate definition after these checks.
    std::map<std::pair<EntityId, EntityId>, parse::Program::TypedCastRtti> checked;
    bool bad_cast_declared = false;
    auto scan_casts = [&](ast::ItemId item, ast::NodeId tree, std::uint32_t offset) {
      if (tree == ast::NodeId::none) return;
      auto collect = [&](this auto&& visit, const ast::Red& node) -> void {
        if (node.is<ast::DynamicCastPointer>()) {
          const auto cast = node.get<ast::DynamicCastPointer>();
          const EntityId source = world.entities.rec(cast.source_rtti).scope;
          const EntityId target = world.entities.rec(cast.target_rtti).scope;
          const ast::Loc at{item, node.offset()};
          auto [check, first_use] = checked.try_emplace({source, target}, parse::Program::TypedCastRtti::unsupported);
          if (first_use) {
            program.ensure_virtual_abi_declarations(source);
            program.ensure_virtual_abi_declarations(target);
            check->second = program.peer_typed_dynamic_cast(source, target);
            if (check->second == parse::Program::TypedCastRtti::keyless_base)
              tu.keyless_type_info.insert(cast.source_rtti);
            // Outside the peer profiles, a polymorphic source of the general dynamic layout
            // has its descriptor with its table, as `typeid` does; so has a dynamic target, and a
            // nonpolymorphic one has a weak descriptor here (Itanium C++ ABI §2.9.5). A written
            // attribute (visibility, say) can change a descriptor's ABI, as for a thrown class.
            if (check->second == parse::Program::TypedCastRtti::unsupported &&
                (classes.rec(source).dynamic || virtual_base_classes.contains(source)) &&
                !classes_with_unapplied_rtti_abi.contains(source) && !classes_with_unapplied_rtti_abi.contains(target) &&
                program.class_rtti_default_visible(source) && program.class_rtti_default_visible(target)) {
              describe(source);
              describe(target);
              if (part.described_exception_classes.contains(source) && part.described_exception_classes.contains(target))
                check->second = parse::Program::TypedCastRtti::described;
            }
            for (EntityId id : {cast.source_rtti, cast.target_rtti, cast.runtime}) {
              ast::DeclSema d{};
              d.kind = id == cast.runtime ? ast::DeclKind::function : ast::DeclKind::variable;
              d.entity = id;
              d.type = world.entities.rec(id).type;
              declare(d, at);
            }
          }
          part.typed_casts.push_back({at, source, target, check->second});
        }
        if (node.is<ast::DynamicCastReference>() && !bad_cast_declared) {
          const EntityId bad_cast = node.get<ast::DynamicCastReference>().bad_cast;
          ast::DeclSema d{};
          d.kind = ast::DeclKind::function;
          d.entity = bad_cast;
          d.type = world.entities.rec(bad_cast).type;
          declare(d, ast::Loc{item, node.offset()});
          bad_cast_declared = true;
        }
        node.for_each_child(visit);
      };
      collect(ast::Red(ins.ast, tree, offset));
    };
    for (const auto& initializer : part.dynamic)
      scan_casts(initializer.item, initializer.init.id, initializer.init.at);
    for (const FunctionDef& f : tu.functions) scan_casts(f.item, f.body.tree, f.body_offset);
  }
  // Written declarations have already supplied their locations and definitions. For the
  // remaining implicit declarations, a code reference alone emits an undefined symbol.
  for (EntityId e : program.implicit_allocation_functions()) {
    ast::DeclSema d{};
    d.entity = e;
    d.type = world.entities.rec(e).type;
    declare(d, std::nullopt);
  }
  if (root_deallocator) declare(*root_deallocator, std::nullopt);
  // The C library functions builtins call, declared as the target's C library declares them
  // (`World::library_function`).
  for (EntityId e : program.library_functions()) {
    ast::DeclSema d{};
    d.entity = e;
    d.type = world.entities.rec(e).type;
    d.kind = ast::DeclKind::function;
    d.has_written_noexcept = world.types.rec(d.type).fn_noexcept;
    declare(d, std::nullopt);
  }
  // The type_info objects and the runtime function `typeid` expressions name ([expr.typeid]):
  // a class's descriptor is emitted with the dynamic tables; the runtime defines the others.
  for (EntityId e : program.type_info_uses()) {
    const auto& r = world.entities.rec(e);
    ast::DeclSema d{};
    d.entity = e;
    d.type = r.type;
    d.kind = r.kind == sema::EntityKind::function ? ast::DeclKind::function : ast::DeclKind::variable;
    declare(d, std::nullopt);
  }
  for (EntityId e : program.template_parameter_objects()) {
    const auto& object = world.entities.rec(e);
    tu.entities.push_back({.id = e, .name = {}, .type = object.type, .at = {},
                           .special = Special::template_parameter_object, .template_args = object.args});
    tu.entities.back().unsupported_class_parameter_signature = names_hidden_class_value(e, nullptr);
    tu.variables.push_back({.entity = e, .type = object.type, .init = object.args.front().value, .at = {}, .coalesced = true});
  }
  // A class with virtual bases whose table this unit emits (`virtual_base_classes`): each
  // constructor and destructor installs it, and has a base-object variant (C2, D2) that takes a
  // VTT, installs the vptr from it and leaves the virtual bases to the most derived class
  // (Itanium C++ ABI §2.6.1, §5.1.4.3; [class.base.init]/7, [class.dtor]/13).
  std::set<EntityId> virtual_base_variants;
  for (std::size_t i = 0, n = tu.functions.size(); i < n; ++i) {
    const auto& entity = world.entities.rec(tu.functions[i].entity);
    const bool constructor = entity.kind == sema::EntityKind::constructor;
    if ((!constructor && entity.kind != sema::EntityKind::destructor) || tu.functions[i].body.tree == ast::NodeId::none ||
        !virtual_base_classes.contains(entity.scope))
      continue;
    // A static local is named after the complete-object entry; the variants would each define it.
    if (std::ranges::any_of(ins.seqs.elements(tu.functions[i].body.locals), [&](const ast::LocalRec& local) {
          return local.decl != ast::NodeId::none && ins.ast.is<ast::StaticVar>(local.decl);
        }))
      continue;
    const auto& layout = *classes.rec(entity.scope).vbase_layout;
    const auto& model = virtual_base_models.at(entity.scope);
    const EntityId table = sema::virtual_table_entity(world, entity.scope);
    const ast::Loc location{tu.functions[i].item, tu.functions[i].body_offset};
    // The constructors and destructors of bases with virtual bases it calls: their base-object
    // entries, given their sub-VTTs (§2.6.1). A delegating constructor's base-object variant
    // calls its target's, given its own VTT.
    std::vector<EntityId> refs;
    program.references(tu.functions[i].body.tree, refs);
    std::ranges::sort(refs);
    refs.erase(std::ranges::unique(refs).begin(), refs.end());
    bool delegating = false;
    const auto find_delegation = [&](this auto&& visit, const ast::Red& node) -> void {
      if (node.is<ast::DelegatingInit>()) delegating = true;
      else node.for_each_child(visit);
    };
    find_delegation(ast::Red(ins.ast, tu.functions[i].body.tree, tu.functions[i].body_offset));
    std::vector<irgen::FunctionInput::BaseEntry> complete_entries, base_entries;
    const auto declare_entry = [&](EntityId f, EntityId variant) {
      ast::DeclSema d{};
      d.kind = ast::DeclKind::function;
      d.entity = variant;
      d.type = world.entities.rec(f).type;
      declare(d, location, f);
    };
    for (EntityId f : refs) {
      const auto& callee = world.entities.rec(f);
      if (callee.kind != sema::EntityKind::constructor && callee.kind != sema::EntityKind::destructor) continue;
      const EntityId variant = destructor_variant(world, f, callee.kind == sema::EntityKind::constructor
                                                                 ? sema::EntityKind::base_object_constructor
                                                                 : sema::EntityKind::base_object_destructor);
      const bool omit_parameters = program.inheriting_constructor_omits_parameters(f);
      if (const auto at = model.nonvirtual_sub_vtts.find(callee.scope); at != model.nonvirtual_sub_vtts.end()) {
        complete_entries.push_back({f, variant, at->second, omit_parameters});
        base_entries.push_back({f, variant, at->second, omit_parameters});
      } else if (const auto at = model.virtual_sub_vtts.find(callee.scope); at != model.virtual_sub_vtts.end()) {
        complete_entries.push_back({f, variant, at->second, omit_parameters});
      } else if (delegating && callee.scope == entity.scope && f != tu.functions[i].entity) {
        base_entries.push_back({f, variant, 0, omit_parameters});
      } else {
        continue;
      }
      declare_entry(f, variant);
    }
    // A constructor destroys the bases it has constructed if a later initializer throws
    // ([except.ctor]/3), through their base-object destructors too.
    if (constructor)
      for (const auto* subs : {&model.nonvirtual_sub_vtts, &model.virtual_sub_vtts})
        for (const auto& [cls, index] : *subs)
          if (const EntityId d = classes.rec(cls).destructor; d != EntityId::none && !std::ranges::contains(refs, d)) {
            const EntityId variant = destructor_variant(world, d, sema::EntityKind::base_object_destructor);
            complete_entries.push_back({d, variant, index});
            if (subs == &model.nonvirtual_sub_vtts) base_entries.push_back({d, variant, index});
            declare_entry(d, variant);
          }
    // If the delegating variant's body throws, the object's base-object destructor runs.
    if (const EntityId d = classes.rec(entity.scope).destructor;
        delegating && constructor && d != EntityId::none && !std::ranges::contains(refs, d)) {
      const EntityId variant = destructor_variant(world, d, sema::EntityKind::base_object_destructor);
      base_entries.push_back({d, variant, 0});
      declare_entry(d, variant);
    }
    FunctionDef& complete = tu.functions[i];
    (constructor ? complete.constructor_table : complete.destructor_table) = table;
    complete.address_point = model.groups.front().tables.front().address_point;
    for (std::size_t t = 1; t < model.groups.front().tables.size(); ++t)
      complete.secondary_vptrs.push_back({model.groups.front().tables[t].position, model.groups.front().tables[t].address_point});
    declare_virtual_table(table, location);
    if (!complete_entries.empty()) {
      complete.vtt_table = vtt_entity(world, entity.scope);
      declare_virtual_table(complete.vtt_table, location);
    }
    complete.base_entries = std::move(complete_entries);
    FunctionDef base = complete;
    base.entity = base.decl.entity = destructor_variant(
        world, complete.entity, constructor ? sema::EntityKind::base_object_constructor : sema::EntityKind::base_object_destructor);
    if (program.inheriting_constructor_omits_parameters(complete.entity))
      base.decl.params = ins.intern_seq(std::span<const ast::ParamSema>{});
    base.vtt_parameter = true;
    base.skipped_bases = layout.virtual_bases;
    base.secondary_vptrs = model.static_vptrs;
    base.vtt_vptrs = model.vtt_vptrs;
    base.base_entries = std::move(base_entries);
    base.vtt_table = EntityId::none;
    virtual_base_variants.insert(complete.entity);
    virtual_base_variants.insert(base.entity);
    declare(base.decl, location, complete.entity);
    tu.functions.push_back(std::move(base));
  }
  // The other classes with virtual bases have their layout (#310) but no table group here: a
  // dynamic class this unit cannot describe (#2491-#2493, or a base that is also a direct
  // nonvirtual base). Their constructors and destructors need it, and so do their virtual
  // functions' thunks. An inline one is left to the units that can emit it: a use refers to their
  // definition. Another definition here is refused.
  std::erase_if(tu.functions, [&](const FunctionDef& f) {
    const auto& entity = world.entities.rec(f.entity);
    const auto* owner = entity.scope == EntityId::none ? nullptr : classes.find(entity.scope);
    if (!owner || !owner->vbase_layout || f.body.tree == ast::NodeId::none || virtual_base_variants.contains(f.entity))
      return false;
    if (entity.kind != sema::EntityKind::constructor && entity.kind != sema::EntityKind::destructor &&
        (!f.decl.is_virtual || virtual_base_classes.contains(entity.scope)))
      return false;
    // Inline, implicit, or of a class template specialization: every unit that uses it may emit it.
    using namespace sema::decl_flag;
    if (f.coalesced || (f.decl.flags & (inline_ | implicit)) || entity.templ != EntityId::none ||
        world.entities.rec(entity.scope).templ != EntityId::none)
      return true;
    if (!tu.virtual_base_emission) tu.virtual_base_emission = ast::Loc{f.item, f.body_offset};
    return false;
  });
  for (Entity& e : tu.entities) {
    const auto* sa = program.symbol_attrs(e.id);
    std::string_view export_name =
        (sa && !sa->export_name.empty()) ? std::string_view{sa->export_name} : std::string_view{};
    std::string_view import_module =
        (sa && !sa->import_module.empty()) ? std::string_view{sa->import_module} : std::string_view{};
    std::string_view import_name =
        (sa && !sa->import_name.empty()) ? std::string_view{sa->import_name} : std::string_view{};
    if (e.is_function && (export_name.empty() || import_module.empty() || import_name.empty())) {
      auto next_pattern = [&](EntityId cur) -> EntityId {
        if (const EntityId t = world.entities.rec(cur).templ; t != EntityId::none) return t;
        return program.member_pattern_entity(cur);
      };
      int depth = 0;
      for (EntityId tmpl = next_pattern(e.id); tmpl != EntityId::none && depth < 16;
           ++depth, tmpl = next_pattern(tmpl)) {
        if (const auto* tsa = program.symbol_attrs(tmpl)) {
          if (export_name.empty() && !tsa->export_name.empty()) export_name = tsa->export_name;
          if (import_module.empty() && !tsa->import_module.empty()) import_module = tsa->import_module;
          if (import_name.empty() && !tsa->import_name.empty()) import_name = tsa->import_name;
        }
      }
    }
    if (!sa && export_name.empty() && import_module.empty() && import_name.empty()) continue;
    if (sa) e.used |= sa->used;
    if (e.is_function) {
      // Match Clang 23: ignore export_name on internal-linkage (static / anon-ns) functions.
      if (e.linkage == ast::Linkage::external && !e.has_local_binding() && !export_name.empty())
        e.export_name = std::string(export_name);
      if (!import_module.empty()) e.import_module = std::string(import_module);
      if (!import_name.empty()) e.import_name = std::string(import_name);
      if (sa && sa->constructor_priority) part.constructor_priorities[e.id] = *sa->constructor_priority;
    } else if (sa && sa->init_priority) {
      part.var_init_priorities[e.id] = *sa->init_priority;
    }
  }
  for (Variable& v : tu.variables) {
    if (const auto* sa = program.symbol_attrs(v.entity); sa && sa->var_align > v.align)
      v.align = sa->var_align;
  }
  apply_symbol_attributes(tu, hidden_declarations, inline_declarations, weak_declarations, function_visibility,
                          world.target.object_format);
  part.attributed_members = std::move(attributed_members);
  part.classes_with_unapplied_rtti_abi = std::move(classes_with_unapplied_rtti_abi);
  part.inline_declarations = std::move(inline_declarations);
  part.noexcept_declarations = std::move(noexcept_declarations);
  part.hidden_declarations = std::move(hidden_declarations);
  part.weak_declarations = std::move(weak_declarations);
  part.function_visibility = std::move(function_visibility);
  part.peer_attributes = program.unapplied_declaration_attributes();
  return tu;
}

// The unit's definitions from its groups' parts, in order (#947): each entity, function and
// variable as the first part has it, and the decisions `unit_of` leaves to the whole unit.
TranslationUnit finish_unit(std::vector<UnitPart>& parts, sema::World& world, std::string name, std::string_view source,
                            const std::set<EntityId>& uncertain_layouts, const parse::Program::Index& index,
                            std::span<const SourceModuleInitializer> imports) {
  ast::Interners& ins = world.ins;
  TranslationUnit tu;
  tu.name = std::move(name);
  std::set<EntityId> entities, functions, variables;
  std::set<EntityId> inline_declarations, noexcept_declarations, hidden_declarations, defined, coalesce_if_inline, weak_if_inline;
  std::set<EntityId> weak_declarations, attributed_members;
  std::set<EntityId> classes_with_unapplied_rtti_abi, described_exception_classes;
  std::map<EntityId, FunctionVisibility> function_visibility;
  std::map<EntityId, std::uint32_t> constructor_priorities;
  std::map<EntityId, std::uint32_t> var_init_priorities;
  std::vector<Dynamic> dynamic;
  std::set<EntityId> dynamic_variables;
  std::vector<DynamicClassEmission> dynamic_classes;
  std::map<EntityId, std::size_t> dynamic_class_index;
  std::vector<RttiShape> plain_rtti;
  std::set<EntityId> plain_rtti_classes;
  std::set<EntityId> peer_primary_bases, implicit_dynamic_constructors;
  std::vector<PeerVirtualClass> peer_classes;
  std::map<EntityId, std::size_t> peer_class_index;
  std::vector<TypedVirtualCast> typed_casts;
  std::vector<std::pair<EntityId, std::optional<ast::Loc>>> peer_table_uses;
  std::set<EntityId> peer_attributes;
  auto label_order = [&](ast::Loc at) {
    return std::pair{index.index.at(std::to_underlying(at.item)), at.offset};
  };
  for (UnitPart& p : parts) {
    tu.class_template_parameters.insert(p.tu.class_template_parameters.begin(), p.tu.class_template_parameters.end());
    tu.written_constraint_lambdas.append_range(p.tu.written_constraint_lambdas);
    for (const auto& [specialization, spelling] : p.tu.class_template_spellings) {
      auto [it, added] = tu.class_template_spellings.try_emplace(specialization, spelling);
      if (!added && label_order(spelling.first) < label_order(it->second.first)) it->second = spelling;
    }
    for (Entity& e : p.tu.entities) {
      if (entities.insert(e.id).second) {
        tu.entities.push_back(std::move(e));
      } else if (e.namespace_static || !e.asm_label.empty() || e.non_static_member || e.used ||
                 !e.export_name.empty() || !e.import_module.empty() || !e.import_name.empty()) {
        // A group may read another declaration out of order. Compare written positions.
        auto& kept = *std::ranges::find(tu.entities, e.id, &Entity::id);
        kept.namespace_static |= e.namespace_static;
        kept.non_static_member |= e.non_static_member;
        kept.used |= e.used;
        if (!e.export_name.empty() && kept.linkage == ast::Linkage::external && !kept.has_local_binding())
          kept.export_name = std::move(e.export_name);
        if (!e.import_module.empty()) kept.import_module = std::move(e.import_module);
        if (!e.import_name.empty()) kept.import_name = std::move(e.import_name);
        if (!e.asm_label.empty() && (kept.asm_label.empty() ||
            (kept.asm_label_at && e.asm_label_at && label_order(*e.asm_label_at) > label_order(*kept.asm_label_at)))) {
          kept.asm_label = std::move(e.asm_label);
          kept.asm_label_at = e.asm_label_at;
        }
      }
    }
    for (const auto& [fn_id, prio] : p.constructor_priorities) {
      auto [it, added] = constructor_priorities.try_emplace(fn_id, prio);
      if (!added && prio != 65535u) it->second = prio;
    }
    for (const auto& [var_id, prio] : p.var_init_priorities) {
      auto [it, added] = var_init_priorities.try_emplace(var_id, prio);
      if (!added && prio != 65535u) it->second = prio;
    }
    for (FunctionDef& f : p.tu.functions)
      if (functions.insert(f.entity).second) tu.functions.push_back(std::move(f));
    for (Variable& v : p.tu.variables)
      if (variables.insert(v.entity).second) tu.variables.push_back(std::move(v));
    if (tu.main == EntityId::none) tu.main = p.tu.main;
    if (!tu.duplicate_c_definition) tu.duplicate_c_definition = p.tu.duplicate_c_definition;
    if (!tu.virtual_emission_blocked && p.tu.virtual_emission_blocked) {
      tu.virtual_emission_blocked = true;
      tu.virtual_declaration = p.tu.virtual_declaration;
    }
    if (!tu.virtual_base_emission) tu.virtual_base_emission = p.tu.virtual_base_emission;
    tu.base_object_variants.insert(p.tu.base_object_variants.begin(), p.tu.base_object_variants.end());
    for (const auto& [function, layouts] : p.base_object_variant_layouts)
      if (uncertain_layouts.empty() || std::ranges::none_of(layouts, [&](EntityId e) { return uncertain_layouts.contains(e); }))
        tu.base_object_variants.insert(function);
    tu.init_functions.insert(tu.init_functions.end(), p.tu.init_functions.begin(), p.tu.init_functions.end());
    for (AsmHiddenSymbol& directive : p.tu.asm_hidden_symbols) tu.asm_hidden_symbols.push_back(std::move(directive));
    tu.has_raw_linkage_names |= p.tu.has_raw_linkage_names;
    classes_with_unapplied_rtti_abi.merge(p.classes_with_unapplied_rtti_abi);
    described_exception_classes.merge(p.described_exception_classes);
    for (auto& record : p.dynamic_classes) {
      auto [it, added] = dynamic_class_index.emplace(record.cls, dynamic_classes.size());
      if (added) dynamic_classes.push_back(std::move(record));
      else {
        auto& existing = dynamic_classes[it->second];
        const bool key_defined = existing.key_defined || record.key_defined;
        if (!existing.defined && record.defined) existing = std::move(record);
        existing.key_defined = key_defined;
      }
    }
    for (auto& shape : p.plain_rtti)
      if (plain_rtti_classes.insert(shape.cls).second) plain_rtti.push_back(std::move(shape));
    for (auto& cls : p.peer_classes)
      if (peer_class_index.emplace(cls.cls, peer_classes.size()).second) peer_classes.push_back(std::move(cls));
    typed_casts.append_range(p.typed_casts);
    peer_table_uses.append_range(p.peer_table_uses);
    peer_attributes.merge(p.peer_attributes);
    tu.keyless_type_info.merge(p.tu.keyless_type_info);
    peer_primary_bases.merge(p.peer_primary_bases);
    implicit_dynamic_constructors.merge(p.implicit_dynamic_constructors);
    // A specialization that several groups instantiate is initialized once, where it was first.
    for (const Dynamic& x : p.dynamic)
      if (dynamic_variables.insert(x.variable).second) dynamic.push_back(x);
    for (auto [into, from] : {std::pair{&inline_declarations, &p.inline_declarations}, {&noexcept_declarations, &p.noexcept_declarations},
                             {&hidden_declarations, &p.hidden_declarations}, {&defined, &p.defined},
                             {&coalesce_if_inline, &p.coalesce_if_inline}, {&weak_if_inline, &p.weak_if_inline},
                             {&weak_declarations, &p.weak_declarations}, {&attributed_members, &p.attributed_members}})
      into->insert(from->begin(), from->end());
    // The first written visibility in declaration order, and every namespace's.
    for (const auto& [e, v] : p.function_visibility) {
      FunctionVisibility& into = function_visibility[e];
      if (into.written == ast::GnuVisibility::none) into.written = v.written;
      into.namespace_hidden |= v.namespace_hidden;
      into.namespace_default |= v.namespace_default;
    }
  }
  // Only the ordinary dynamic hierarchy needs its implicit base constructors.
  // A peer profile installs its own table without them.
  if (!peer_primary_bases.empty()) {
    for (const auto& cls : dynamic_classes) peer_primary_bases.erase(cls.primary_base);
    std::erase_if(tu.functions, [&](const FunctionDef& f) {
      return implicit_dynamic_constructors.contains(f.entity) && peer_primary_bases.contains(world.entities.rec(f.entity).scope);
    });
  }
  for (FunctionDef& f : tu.functions) {
    f.explicit_weak = weak_declarations.contains(f.entity) && !inline_declarations.contains(f.entity);
    if (attributed_members.contains(f.entity)) f.private_constexpr = false;
  }
  auto asm_label = [&](EntityId e) {
    auto found = std::ranges::find(tu.entities, e, &Entity::id);
    return found == tu.entities.end() ? std::string_view() : std::string_view(found->asm_label);
  };
  // An `inline` declaration in any group reaches the definition (`unit_of`'s `coalesced`), and an
  // asm label in any group keeps it from coalescing.
  for (FunctionDef& f : tu.functions)
    if (coalesce_if_inline.contains(f.entity))
      f.coalesced = inline_declarations.contains(f.entity) && tu.main != f.entity && asm_label(f.entity).empty();
  for (Variable& v : tu.variables)
    if (weak_if_inline.contains(v.entity)) v.coalesced = inline_declarations.contains(v.entity) && asm_label(v.entity).empty();
  // Declare symbols introduced by the merge itself, including tables with no constructor
  // or destructor that installs them in this translation unit.
  auto declare = [&](const ast::DeclSema& d, std::optional<ast::Loc> at) {
    if (d.entity == EntityId::none || !entities.insert(d.entity).second) return;
    const sema::EntityRec& r = world.entities.rec(d.entity);
    const Special special = symbol_special(r.kind);
    const bool fn = r.kind != sema::EntityKind::variable && special != Special::virtual_table && special != Special::type_info &&
                    special != Special::vtt;
    tu.entities.push_back({d.entity, std::string(ins.names.spelling(r.name)), d.type, fn, r.lang, r.linkage, false, at, r.scope,
                           special});
    if (special == Special::this_adjusting_entry) {
      tu.entities.back().this_adjustment = -std::int64_t(r.ordinal);
      tu.entities.back().vcall_offset = r.vcall_offset;
    }
    if (fn) tu.entities.back().nonthrowing = world.types.rec(d.type).fn_noexcept;
    tu.entities.back().explicit_object = fn && d.explicit_object;
  };
  std::ranges::stable_sort(peer_classes, {}, [&](const PeerVirtualClass& cls) {
    return cls.definition ? index.index.at(std::to_underlying(*cls.definition)) : std::numeric_limits<std::uint32_t>::max();
  });
  if (!peer_attributes.empty())
    for (std::size_t i = 0; i < peer_classes.size(); ++i) peer_class_index.at(peer_classes[i].cls) = i;
  auto attributed = [&](EntityId cls) {
    if (peer_attributes.empty()) return false;
    if (peer_attributes.contains(cls)) return true;
    if (const auto peer = peer_class_index.find(cls); peer != peer_class_index.end())
      return std::ranges::any_of(peer_classes[peer->second].slots, [&](EntityId slot) { return peer_attributes.contains(slot); });
    const auto dynamic = dynamic_class_index.find(cls);
    return dynamic != dynamic_class_index.end() &&
           std::ranges::any_of(dynamic_classes[dynamic->second].primary.slots, [&](const sema::VirtualSlot& slot) {
             return peer_attributes.contains(slot.function);
           });
  };
  std::ranges::stable_sort(typed_casts, {}, [&](const TypedVirtualCast& cast) { return label_order(cast.at); });
  for (const auto& cast : typed_casts)
    if (cast.rtti == parse::Program::TypedCastRtti::unsupported ||
        uncertain_layouts.contains(cast.source) || uncertain_layouts.contains(cast.target) ||
        attributed(cast.source) || attributed(cast.target)) {
      tu.unsupported_typed_dynamic_cast = cast.at;
      return tu;
    }
  if (!tu.virtual_emission_blocked) {
    const auto location = merge_peer_virtual_classes(tu, world, peer_classes, uncertain_layouts, attributed);
    if (tu.virtual_emission_blocked) return tu;
    for (const auto& [owner, declaration] : peer_table_uses)
      if (attributed(owner)) {
        tu.virtual_emission_blocked = true;
        tu.virtual_declaration = declaration;
        return tu;
      }
    if (const auto& table = tu.owned_virtual_table) {
      ast::DeclSema d{};
      d.kind = ast::DeclKind::variable;
      d.entity = table->entity;
      d.type = world.entities.rec(d.entity).type;
      declare(d, location);
    }
  }
  Runtime<decltype(declare)> runtime{world, tu, declare};
  emit_adjusting_entries(tu, world, dynamic_classes, declare);
  emit_dynamic_tables(tu, world, dynamic_classes, plain_rtti, std::move(peer_primary_bases), inline_declarations,
                      described_exception_classes, declare);
  // Emit __attribute__((constructor)) entries before C++ dynamic global initializers so
  // same-priority (65535) constructors run before dynamic global init (matching Clang 23).
  if (!constructor_priorities.empty()) {
    const QualType vp = world.types.pointer(world.types.builtin(ast::Builtin::void_));
    std::size_t ctor_n = 0;
    for (const FunctionDef& f : tu.functions) {
      const auto found = constructor_priorities.find(f.entity);
      if (found == constructor_priorities.end()) continue;
      const std::string slot_name = std::format("__ycxx_ctor_attr.{}.ptr", ctor_n++);
      sema::EntityRec r{sema::EntityKind::variable, ins.names.intern(slot_name), vp,
                        ast::LangLinkage::cxx, ast::Linkage::internal, {}, EntityId::none};
      r.head = ast::seed("ycxx.pipeline.ctor_attr_slot");
      const EntityId slot = world.entities.entity(std::move(r));
      tu.init_functions.push_back({f.entity, slot, found->second});
    }
  }
  if (index.module_declaration == items::none) {
    imported_module_initializers(world, tu, imports, declare);
    init_function(world, tu, dynamic, var_init_priorities, declare, runtime, source);
  } else if (dynamic.empty()) {
    if (index.interface_unit || !index.module_partition.empty())
      module_import_initializer(world, tu, index, imports, declare);
    else
      imported_module_initializers(world, tu, imports, declare);
  } else {
    tu.module_dynamic_initialization = ast::Loc{dynamic.front().item, 0};
  }
  std::ranges::stable_sort(tu.init_functions, {}, &InitFunction::priority);
  auto unwind_provider = [&](EntityId callee) {
    return !defined.contains(callee) && !noexcept_declarations.contains(callee) && asm_label(callee).empty();
  };
  auto unwind_definition = [&](const FunctionDef& f) {
    return !noexcept_declarations.contains(f.entity) && !f.coalesced && f.guards.empty() && asm_label(f.entity).empty() &&
           !inline_declarations.contains(f.entity);
  };
  for (FunctionDef& f : tu.functions)
    validate_unwind(ins, tu, f, runtime, unwind_provider, unwind_definition, uncertain_layouts,
                    classes_with_unapplied_rtti_abi, described_exception_classes);
  // Other Linux definitions destroy their pending locals and temporaries, and discharge their
  // exceptional obligations, when a call unwinds (#1929, #1932). irgen decides whether a function
  // needs landing pads, and whether its unwind information can cover every obligation; a
  // noexcept function's exception terminates in its frame instead ([except.spec]), while one
  // written `noexcept(false)` unwinds as any other. arm64 Darwin has the same landing pads,
  // throw-expressions and handlers (#1930).
  if (world.target.triple == ast::x86_64_linux.triple || world.target.triple == ast::aarch64_linux.triple ||
      world.target.triple == ast::aarch64_darwin.triple)
    for (FunctionDef& f : tu.functions) {
      f.unwind_cleanups = f.unwind == UnwindEligibility::none && f.cleanup_call == ast::NodeId::none &&
                          !f.hosted_catch;
      if (f.unwind_cleanups && tu.cleanup_resume == EntityId::none) tu.cleanup_resume = runtime.resume();
      if (f.unwind_cleanups && !f.guards.empty() && f.guard_acquire != EntityId::none)
        f.guard_abort = runtime.abort();
      // Its throw-expressions unwind to its landing pads (#2162).
      if (f.unwind_cleanups) {
        f.unwind_throws = certify_throws(ins, tu, f, runtime, uncertain_layouts, classes_with_unapplied_rtti_abi,
                                         described_exception_classes);
        // A second exception from a cleanup terminates even without a written handler.
        if (!tu.catch_runtime) tu.catch_runtime = runtime.catch_runtime();
        if (tu.catch_runtime->terminate == EntityId::none) tu.catch_runtime->terminate = runtime.terminate();
        f.terminate = tu.catch_runtime->terminate;
      }
      // Its try blocks' handlers and its `throw;` use the handler runtime (#2184).
      if (f.unwind_cleanups && handles_exceptions(ins, f)) {
        f.catches = true;
        if (tu.catch_runtime->rethrow == EntityId::none) tu.catch_runtime->rethrow = runtime.rethrow();
        certify_handlers(world, tu, f, runtime, uncertain_layouts, described_exception_classes);
      }
    }
  apply_symbol_attributes(tu, hidden_declarations, inline_declarations, weak_declarations, function_visibility,
                          world.target.object_format);
  vague_linkage(tu, inline_declarations);
  return tu;
}

engine::query_task<pp::Region> PpTokens::run(engine::Ctx& cx, pp::FileId file) {
  const pp::Region& full = co_await cx.fetch<pp::Pp>(file);
  pp::Region out;
  out.tokens = full.tokens;
  for (lex::Tok& tok : out.tokens) tok.flags &= static_cast<std::uint8_t>(~lex::tok_flag::space_before);
  // Each token's file alone (where it, or the macro use that made it, was written): which items a
  // header holds, for grouping (#947).
  out.locs.resize(full.locs.size());
  for (std::size_t i = 0; i < full.locs.size(); ++i) out.locs[i].file = full.site(i).file;
  out.presumed_lines = full.presumed_lines;
  out.presumed_sites = full.presumed_sites;
  out.presumed_files = full.presumed_files;
  out.names = full.names;
  out.literals = full.literals;
  out.openmp = full.openmp;
  out.openmp_directives = full.openmp_directives;
  out.files = full.files;
  out.file_names = full.file_names;
  out.possibly_packed = full.possibly_packed;
  out.first_visibility_pragma = full.first_visibility_pragma;
  out.has_clang_attribute_pragma = full.has_clang_attribute_pragma;
  co_return out;
}

engine::query_task<bool> LexErrors::run(engine::Ctx& cx, pp::FileId file) {
  const std::vector<engine::Diagnostic>& lexed = co_await cx.fetch<engine::DiagsOf>(cx.cell_of<items::RegionItems>(file));
  co_return std::ranges::any_of(lexed, [](const engine::Diagnostic& d) {
    auto kind = lex::lex_diag_of(d.id);
    return kind && lex::message_of(*kind).severity == lex::Severity::error;
  });
}

engine::query_task<FrontResult> TuFront::run(engine::Ctx& cx, TuId tu) {
  const TuSource& src = cx.fetch<TuSourceIn>(tu);
  contract_assert(src.file.has_value());  // a unit given as definitions has no front end
  const pp::FileId file{*src.file};
  const pp::Source& unit_source = cx.fetch<pp::SourceOf>(file);
  const pp::Region& region = co_await cx.fetch<pp::Pp>(file);
  const items::Items& items = co_await cx.fetch<items::RegionItems>(file);
  const std::vector<engine::Diagnostic>& lexed = co_await cx.fetch<engine::DiagsOf>(cx.cell_of<items::RegionItems>(file));
  FrontResult out;
  SourceLocations locations(cx, unit_source, file, region, items);
  // `pp` reports at byte offsets in the file (`lex::file_level`).
  for (const engine::Diagnostic& d : lexed) {
    auto kind = lex::lex_diag_of(d.id);
    if (!kind) continue;
    std::vector<std::uint64_t> args;
    for (const engine::DiagArg& a : d.args) args.push_back(a.raw);
    const auto f = static_cast<std::uint16_t>(lex::file_level - d.at.item);
    const auto spec = lex::message_of(*kind);
    const pp::TokLoc at{f, 0, d.at.offset};
    Message m{d.at.offset, spec.severity == lex::Severity::error, pp::render_diagnostic(region, *kind, args),
              locations.at(at), 0, spec.warning};
    pp::TokLoc last = at;
    if (args.size() == 3) last.offset = static_cast<std::uint32_t>(args[2]);
    m.source = locations.range(at, last, false);
    describe_lexical_diagnostic(m, *kind);
    for (const auto& note : d.notes) {
      const auto note_kind = lex::lex_diag_of(note.id);
      if (!note_kind || !note.range) continue;
      const auto definition = note.range->first;
      const pp::TokLoc token{static_cast<std::uint16_t>(lex::file_level - definition.item), 0, definition.offset};
      m.notes.push_back({lex::render(*note_kind, {}), locations.range(token, token, false)});
    }
    if (*kind == lex::LexDiag::include_not_found && unit_source.config.target != pp::native_target) {
      m.notes.push_back(
          {"for cross-target vendor headers, supply --sysroot=<path> or --sdk=<bundle>", std::nullopt});
    }
    // The first token at or after the position in its file, else (a header of only directives)
    // the first token of a file included after it (files are numbered as they are first met).
    m.token = static_cast<std::uint32_t>(region.locs.size() - 1);
    std::uint32_t later = m.token;
    for (std::uint32_t t = 0; t + 1 < region.locs.size(); ++t) {
      pp::TokLoc l = region.site(t);
      if (l.file == f && l.offset >= d.at.offset) {
        m.token = t;
        break;
      }
      if (l.file > f && later == region.locs.size() - 1) later = t;
    }
    m.token = std::min(m.token, later);
    out.messages.push_back(std::move(m));
  }
  // Sema's messages, placed: a macro's token is where it was expanded (ast.md §8.3).
  const SemaResult& sema = co_await cx.fetch<TuSema>(tu);
  for (const SemaMessage& m : sema.messages) {
    const auto token = std::min<std::size_t>(m.token, region.locs.size() - 1);
    pp::TokLoc at = region.site(token);
    // Only the token left behind by the rejected call is already explained by its arity error.
    // Several different tokens can share one outer macro expansion's location.
    if (m.details.code == "sema.undeclared" &&
        std::ranges::binary_search(region.unexpanded_macro_calls, token)) continue;
    auto& in = *universe().in;
    auto source = m.details.range ? locations.tokens(in, *m.details.range, &at) : locations.tokens(token, token);
    Message placed{at.offset, m.error, m.text, locations.at(at), m.token, m.warning};
    placed.source = std::move(source);
    placed.code = m.details.code;
    placed.clause = m.details.clause;
    placed.help = m.details.help;
    if (placed.code.starts_with("openmp.aligned."))
      placed.documentation_url = "https://www.openmp.org/spec-html/6.1/openmpse80.html#aligned-clause";
    for (const UnplacedNote& note : m.details.notes)
      placed.notes.push_back({note.text, note.range ? locations.tokens(in, *note.range) : std::nullopt});
    if (const auto& insert = m.details.insertion) {
      const auto source = locations.tokens(in, {insert->after, 1});
      if (source && source->editable)
        placed.insertion = DiagnosticInsertion{source->file, source->end, source->end_utf16, insert->text};
    }
    out.messages.push_back(std::move(placed));
  }
  std::ranges::stable_sort(out.messages, {}, &Message::token);
  out.shapes = sema.shapes;
  out.declared = sema.declared;
  out.bodies = sema.bodies;
  const auto token_site = [&](std::uint32_t index) {
    const auto loc = region.locs[index];
    auto where = locations.at(region.site(index));
    if (loc.expansion != 0) {
      const auto spelling = locations.at(loc);
      if (!spelling.empty() && spelling != where) where += std::format(" (spelled at {})", spelling);
    }
    // Both expansion and spelling paths can contain control characters.
    return diagnostics::display_diagnostic_text(where);
  };
  // A long name or macro spelling can recur in thousands of references.
  // Limit only the presentation, keeping every source binding for the editor.
  constexpr std::size_t declaration_limit = 64 * 1024;
  constexpr std::string_view truncated = "C prototype trace truncated\n";
  constexpr std::string_view assertion_truncated = "C assertion trace truncated\n";
  constexpr auto marker_size = std::max(truncated.size(), assertion_truncated.size());
  auto& detail = out.source_declaration_trace;
  const auto append = [&](std::string_view piece) {
    if (piece.size() > declaration_limit - marker_size - detail.size()) return false;
    detail += piece;
    return true;
  };
  const auto render_array = [&](const PrototypeArraySite& array) {
    const auto name = universe().in->names.spelling(array.function);
    if (!append("C prototype ") || !append(diagnostics::display_diagnostic_text(name)) || !append(" ")) return false;
    for (auto i = array.open; i <= array.close; ++i) {
      const auto token = region.tokens[i];
      if (i > array.open + 1 && i < array.close &&
          (i <= array.bound_token || token.has(lex::tok_flag::whitespace)) && !append(" ")) return false;
      if (!append(diagnostics::display_diagnostic_text(region.spelling(token)))) return false;
    }
    if (!append(std::format(" at {} through {}\n", token_site(array.open), token_site(array.close)))) return false;
    if (array.bound_token == array.close) return true;
    if (!append(std::format("  bound at {}", token_site(array.bound_token)))) return false;
    if (array.earlier_parameter &&
        !append(std::format(" refers to parameter at {}", token_site(*array.earlier_parameter)))) return false;
    return append("\n");
  };
  // Navigation uses the complete lists, independent of the display limit.
  bool full = false;
  for (const auto& array : sema.prototype_arrays) {
    if (array.earlier_parameter)
      out.declaration_references.push_back({array.bound_token, *array.earlier_parameter});
    if (full) continue;
    const auto start = detail.size();
    if (!render_array(array)) {
      detail.resize(start);
      full = true;
    }
  }
  for (const auto& attribute : sema.prototype_attributes) {
    if (full) break;
    const auto name = universe().in->names.spelling(attribute.function);
    if (const auto& format = attribute.format) {
      const auto spelled = [&](std::uint32_t token) {
        return diagnostics::display_diagnostic_text(region.spelling(region.tokens[token]));
      };
      full = !append(std::format("C prototype {} GNU format {} ({}, {}) at {}\n"
                                 "  selector at {}\n  format argument {} at {}\n  first argument to check {} at {}\n",
          diagnostics::display_diagnostic_text(name), spelled(format->selector), format->string_index,
          format->first_to_check, token_site(attribute.token), token_site(format->selector),
          spelled(format->string_index_token), token_site(format->string_index_token),
          spelled(format->first_to_check_token), token_site(format->first_to_check_token)));
      continue;
    }
    const auto spelling = region.spelling(region.tokens[attribute.token]);
    full = !append(std::format("C prototype {} GNU attribute {} at {}\n",
                              diagnostics::display_diagnostic_text(name), diagnostics::display_diagnostic_text(spelling),
                              token_site(attribute.token)));
  }
  const auto place_typedef = [&](const SourceDeclarationReference& reference, std::string_view role) {
    out.declaration_references.push_back(reference);
    if (full) return;
    const auto name = region.name(region.tokens[reference.use]);
    full = !append(std::format("C {} typedef {} at {} declared at {}\n",
                              role, diagnostics::display_diagnostic_text(name), token_site(reference.use),
                              token_site(reference.declaration)));
  };
  for (const auto& reference : sema.function_member_typedefs) place_typedef(reference, "function member");
  for (const auto& reference : sema.record_parameter_typedefs) place_typedef(reference, "prototype record");
  for (const auto& reference : sema.callback_parameter_typedefs) place_typedef(reference, "prototype callback");
  for (const auto& reference : sema.local_record_typedefs) place_typedef(reference, "local record");
  for (const auto& reference : sema.enum_result_typedefs) place_typedef(reference, "prototype result enum");
  for (const auto& reference : sema.record_result_typedefs) place_typedef(reference, "prototype result record");
  for (const auto& reference : sema.enum_parameter_typedefs) place_typedef(reference, "prototype enum");
  if (!full && !sema.enum_prototype_types.empty()) {
    const auto& world = *universe().world_for(*unit_source.config.target);
    std::unordered_map<EntityId, std::size_t> indices;
    for (std::size_t i = 0; i < sema.enum_definition_tokens.size(); ++i)
      indices.emplace(sema.shapes.enums[i].entity, i);
    const auto type_name = [&](EntityId entity) -> std::string {
      const auto it = indices.find(entity);
      if (it == indices.end()) return diagnostics::display_diagnostic_text(world.types.class_name(entity));
      return std::format("enum defined at {} (compatible with {})", token_site(sema.enum_definition_tokens[it->second]),
                         world.types.spell(sema.shapes.enums[it->second].underlying));
    };
    // A short typedef can expand to a large callback at every occurrence.
    // Bound the expanded spelling before Types::spell copies parameter
    // lists or constructs nested declarators. Visit interned parameters
    // individually, charging repeated subtrees and stopping at the limit.
    const auto& in = world.ins;
    const auto fits = [&](this auto&& self, ast::QualType type, std::size_t& budget, unsigned depth) -> bool {
      if (depth >= 64) return false;
      const auto charge = [&](std::size_t bytes) {
        if (bytes > budget) return false;
        budget -= bytes;
        return true;
      };
      const auto q = in.canonical(type);
      if (ast::cv_of(q) != ast::Cv::none && !charge(sizeof("const volatile ") - 1)) return false;
      if (in.types.is<ast::TFunction>(q)) {
        const auto fn = in.types.get<ast::TFunction>(q);
        // Only C prototypes enter this trace. Reserve "(, ...)" for
        // a variadic list and account for each separator below.
        if (fn.cv != ast::Cv::none || fn.ref != ast::RefQual::none || fn.linkage != ast::LangLinkage::c)
          return false;
        if (!charge(fn.variadic ? 7 : 2) || !self(fn.ret, budget, depth + 1)) return false;
        const auto count = in.seqs.size(fn.params);
        for (std::uint32_t i = 0; i < count; ++i)
          if ((i && !charge(2)) || !self(in.seqs.at(fn.params, i), budget, depth + 1)) return false;
        return true;
      }
      // Include grouping around a pointer and up to 20 decimal
      // digits between brackets for a 64-bit array bound.
      if (in.types.is<ast::TPointer>(q))
        return charge(3) && self(in.types.get<ast::TPointer>(q).pointee, budget, depth + 1);
      if (in.types.is<ast::TArray>(q))
        return charge(22) && self(in.types.get<ast::TArray>(q).elem, budget, depth + 1);
      if (in.types.is<ast::TBuiltin>(q))
        return charge(sema::spelling(in.types.get<ast::TBuiltin>(q).b).size() + 1);
      if (in.types.is<ast::TEnum>(q)) return charge(type_name(in.types.get<ast::TEnum>(q).entity).size() + 1);
      if (in.types.is<ast::TClass>(q)) return charge(type_name(in.types.get<ast::TClass>(q).entity).size() + 1);
      return false;
    };
    for (const auto& prototype : sema.enum_prototype_types) {
      const auto start = detail.size();
      const auto name = in.names.spelling(prototype.function);
      const auto render = [&] {
        if (name.size() > declaration_limit - marker_size - start ||
            !append("C enum prototype ") || !append(diagnostics::display_diagnostic_text(name)) ||
            !append(" at ") || !append(token_site(prototype.token))) return false;
        auto remaining = declaration_limit - marker_size - detail.size();
        if (!fits(prototype.adjusted, remaining, 0) || !fits(prototype.visible, remaining, 0)) return false;
        return append("\n  adjusted signature ") &&
               append(world.types.spell_with_names(prototype.adjusted, type_name)) &&
               append("\n  visible composite ") &&
               append(world.types.spell_with_names(prototype.visible, type_name)) && append("\n");
      };
      if (!render()) {
        detail.resize(start);
        full = true;
        break;
      }
    }
  }
  const auto place_reference = [&](const auto& site, std::string_view label) {
    const auto [use, declaration] = site;
    out.declaration_references.push_back({use, declaration});
    if (full) return;
    const auto name = region.name(region.tokens[use]);
    full = !append(std::format("{} {} at {} declared at {}\n", label, diagnostics::display_diagnostic_text(name),
                               token_site(use), token_site(declaration)));
  };
  for (const auto& site : sema.parameter_struct_tags)
    place_reference(site, "C parameter struct tag");
  for (const auto& site : sema.result_struct_tags)
    place_reference(site, "C result struct tag");
  const bool prototypes_full = full;
  for (const auto& site : sema.member_bound_enumerators)
    place_reference(site, "C member bound enumerator");
  const bool bounds_full = full;
  for (const auto& site : sema.callback_parameters)
    place_reference(site, "C callback parameter");
  // Body uses normalize to integer literals. Their distinct source
  // declarations still matter for navigation after value-only edits.
  for (const auto& site : sema.body_enumerators)
    place_reference(site, "C body enumerator");
  for (const auto& site : sema.member_record_types)
    place_reference(site, "C member record type");
  for (const auto& site : sema.offset_designators)
    place_reference(site, "C offsetof designator");
  for (const auto& site : sema.enum_tag_uses)
    place_reference(site, "C enum tag");
  for (const auto& site : sema.local_struct_tags)
    place_reference(site, "C local struct tag");
  const bool bodies_full = full;
  const auto& nodes = universe().in->ast;
  auto reference = sema.assertion_enumerators.begin();
  for (const auto& [token, node] : sema.static_assertions) {
    const auto last = token + nodes.width(node) - 1;
    if (!full) {
      const auto assertion = nodes.get<ast::StaticAssert>(node);
      full = !append(std::format("C StaticAssert at {} through {}\n  condition at {} evaluated to true\n",
                                 token_site(token), token_site(last), token_site(token + assertion.condition.at)));
    }
    // Both lists are in token order. Keep distinct declarations even
    // when literal interning makes their normalized operands identical.
    while (reference != sema.assertion_enumerators.end() && reference->first <= last) {
      place_reference(*reference++, "  C enumerator");
    }
  }
  const bool assertions_full = full;
  std::optional<std::uint32_t> previous_definition;
  for (const auto& member : sema.fixed_enumerators) {
    if (member.definition != member.tag && previous_definition != member.definition)
      out.declaration_references.push_back({member.definition, member.tag});
    previous_definition = member.definition;
    if (full) continue;
    const auto name = region.name(region.tokens[member.token]);
    const auto bits = universe().in->values.get<ast::VInt>(member.value).bits;
    const auto value = ast::is_negative(bits) ? "-" + ast::wide::decimal(ast::wide::neg(bits))
                                              : ast::wide::decimal(bits);
    full = !append(std::format("C fixed enumerator {} = {} at {} declared by {}\n",
                               diagnostics::display_diagnostic_text(name), value,
                               token_site(member.token), token_site(member.definition)));
  }
  if (full) {
    if (prototypes_full) detail += truncated;
    else if (bounds_full) detail += "C bound trace truncated\n";
    else if (bodies_full) detail += "C body trace truncated\n";
    else if (assertions_full) detail += assertion_truncated;
    else detail += "C enum trace truncated\n";
  }
  co_return out;
}

// A unit given as definitions has no classes of its own.
engine::query_task<Shapes> UnitShapes::run(engine::Ctx& cx, TuId tu) {
  if (!cx.fetch<TuSourceIn>(tu).file) co_return Shapes{};
  const SemaResult& u = co_await cx.fetch<TuSema>(tu);
  co_return u.shapes;
}

engine::query_task<TranslationUnit> TuUnit::run(engine::Ctx& cx, TuId tu) {
  const TuSource& src = cx.fetch<TuSourceIn>(tu);
  if (!src.file) co_return src.given;
  // The analysis, not its placed messages: an edit that only moves tokens stops before this.
  const SemaResult& sema = co_await cx.fetch<TuSema>(tu);
  if (sema.has_errors()) {
    TranslationUnit failed;
    failed.name = src.name;
    failed.front_failed = true;
    co_return failed;
  }
  co_return sema.unit;
}

engine::query_task<std::optional<FileOffset>> DefinitionAt::run(engine::Ctx& cx, DefinitionKey k) {
  const auto& input = cx.fetch<TuSourceIn>(k.tu);
  if (!input.file) co_return std::nullopt;
  const pp::FileId file{*input.file};
  const pp::Source& source = cx.fetch<pp::SourceOf>(file);
  const pp::Region& region = co_await cx.fetch<pp::Pp>(file);
  const items::Items& items = co_await cx.fetch<items::RegionItems>(file);
  const FrontResult& front = co_await cx.fetch<TuFront>(k.tu);
  ast::Interners& in = *universe().in;
  auto absolute = [&](const std::string& name) {
    std::filesystem::path p(name);
    if (p.is_relative() && !source.cwd.empty()) p = std::filesystem::path(source.cwd) / p;
    return p.lexically_normal().generic_string<char>();
  };
  // The region's number for the file, and the token at the offset: the last whose site in that
  // file starts at or before it (a macro's tokens all sit at its name).
  const std::string& want = pp::path_of(k.file);
  std::optional<std::uint16_t> f;
  for (std::size_t i = 0; i < region.files.size() && !f; ++i)
    if (!region.files[i].starts_with('<') && absolute(region.files[i]) == want) f = static_cast<std::uint16_t>(i);
  if (!f) co_return std::nullopt;
  std::optional<std::uint32_t> tok;
  for (std::uint32_t t = 0; t + 1 < region.locs.size(); ++t) {
    const pp::TokLoc l = region.site(t);
    if (l.file != *f || l.offset > k.offset) continue;
    if (!tok || region.site(*tok).offset < l.offset) tok = t;
  }
  // N3096 §§6.2.1/4,7, 6.7.8/3. A macro can supply both a typedef
  // and a bound at the same physical position. Only follow the invocation
  // when all matching references resolve to the same declaration.
  std::optional<std::uint32_t> declaration;
  for (const auto& reference : front.declaration_references) {
    const auto use = reference.use;
    const auto loc = region.site(use);
    if (loc.file != *f) continue;
    if (region.locs[use].expansion != 0) {
      if (loc.offset != k.offset) continue;
    } else if (tok != use || !SourceLocations(cx, source, file, region, items).contains(loc, k.offset)) {
      continue;
    }
    if (declaration && *declaration != reference.declaration) co_return std::nullopt;
    declaration = reference.declaration;
  }
  if (declaration) {
    const auto loc = region.site(*declaration);
    if (region.files[loc.file].starts_with('<')) co_return std::nullopt;
    co_return FileOffset{absolute(region.files[loc.file]), loc.offset};
  }
  // A name: an identifier the cursor is on (a macro's tokens sit at its name, of another length).
  if (!tok || region.tokens[*tok].kind != lex::Tk::identifier) co_return std::nullopt;
  if (region.locs[*tok].expansion == 0 && k.offset >= region.locs[*tok].offset + region.name(region.tokens[*tok]).size())
    co_return std::nullopt;
  // The innermost item holding it (items are in preorder), and the body that is that item's.
  std::optional<std::uint32_t> item;
  for (std::uint32_t i = 0; i < items.items.size(); ++i)
    if (items.items[i].begin <= *tok && *tok < items.items[i].end) item = i;
  if (!item) co_return std::nullopt;
  const ast::ItemId id = in.items.add<ast::ItemId>(items.items[*item].id);
  const std::uint32_t at = *tok - items.items[*item].begin;
  EntityId named = EntityId::none;
  for (const BodyAt& b : front.bodies) {
    if (b.item != id) continue;
    // The innermost node, through the nodes that wrap a name without being one (an implicit
    // conversion, parentheses); a call names its function only from its callee.
    ast::Red(in.ast, b.tree, b.offset).find(at, [&](const ast::Red& r) {
      const ast::Red* from = nullptr;
      for (const ast::Red* n = &r; n; from = n, n = n->parent()) {
        if (n->is<ast::DeclRef>()) named = n->get<ast::DeclRef>().entity;
        else if (n->is<ast::Member>()) named = n->get<ast::Member>().member;
        else if (n->is<ast::Call>() && from && from->id() == n->get<ast::Call>().callee.id) named = n->get<ast::Call>().function;
        else if (n->is<ast::ImplicitConversion>() || n->is<ast::Paren>()) continue;
        break;
      }
    });
  }
  if (named == EntityId::none) co_return std::nullopt;
  auto d = std::ranges::find(front.declared, named, &std::pair<EntityId, ast::Loc>::first);
  // C declaration groups already supply the first identifier's exact
  // token, including for a nominal prototype without a World record.
  // Only C++ needs the specialization fallback and declarator scan.
  const bool c = lex::source_language(source.config.standard) == lex::SourceLanguage::c;
  auto name = region.name(region.tokens[*tok]);
  if (!c) {
    const auto& entities = universe().world_for(*source.config.target)->entities;
    const auto* record = entities.find(named);
    if (d == front.declared.end() && record && record->templ != EntityId::none) {
      named = record->templ;
      record = entities.find(named);
      d = std::ranges::find(front.declared, named, &std::pair<EntityId, ast::Loc>::first);
    }
    if (!record) co_return std::nullopt;
    name = in.names.spelling(record->name);
  }
  if (d == front.declared.end()) co_return std::nullopt;
  for (const items::Item& it : items.items) {
    if (in.items.add<ast::ItemId>(it.id) != d->second.item) continue;
    std::size_t t = std::min<std::size_t>(it.begin + d->second.offset, region.locs.size() - 1);
    const auto matches = [&](std::size_t u) {
      return u < it.end && u + 1 < region.tokens.size() && region.tokens[u].kind == lex::Tk::identifier &&
             region.name(region.tokens[u]) == name;
    };
    if (c && !matches(t)) co_return std::nullopt;
    // A C++ declarator may start before its name, as in *p and (*f)().
    if (!c)
      for (std::size_t u = t; u < it.end && u + 1 < region.tokens.size(); ++u)
        if (matches(u)) {
          t = u;
          break;
        }
    const pp::TokLoc l = region.site(t);
    if (region.files[l.file].starts_with('<')) co_return std::nullopt;
    co_return FileOffset{absolute(region.files[l.file]), l.offset};
  }
  co_return std::nullopt;
}

}  // namespace ycxx::pipeline
