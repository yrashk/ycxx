// The process-independent representation of a primary module interface (#2878, #3874).
module ycxx.pipeline:module_interface;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.hash;
import ycxx.lex;
import ycxx.obj;
import ycxx.pp;
import ycxx.sema;
import :back;
import :front;
import :module_discovery;

namespace ycxx::pipeline {

// Version 1 stores declarations. Version 2 also records which functions the primary defines.
// Version 3 carries the declaration projection and the signatures of ordinary direct dependencies.
// Version 5 also preserves inline namespace lookup. Version 4 is reserved for re-exports (#3962).
// The integer fields use the engine serializer's fixed widths and little-endian encoding.
constexpr std::array<std::uint8_t, 7> module_interface_signature{'y', 'c', 'x', 'x', 'B', 'M', 'I'};
constexpr std::uint8_t declaration_interface_version = 1;
constexpr std::uint8_t definition_interface_version = 2;
constexpr std::uint8_t dependency_interface_version = 3;
constexpr std::uint8_t inline_namespace_interface_version = 5;

constexpr auto interface_builtin_names = [] consteval {
  std::array<std::string_view, ast::builtin_count> names{};
  template for (constexpr auto entry : std::define_static_array(std::meta::enumerators_of(^^ast::Builtin)))
    names[std::to_underlying([:entry:])] = std::define_static_string(std::meta::identifier_of(entry));
  return names;
}();

constexpr std::string_view interface_compatibility(ast::Compatibility mode) {
  switch (mode) {
  case ast::Compatibility::spec: return "spec";
  case ast::Compatibility::gcc: return "gcc";
  case ast::Compatibility::clang: return "clang";
  }
  std::unreachable();
}

struct InterfaceType {
  std::string fundamental;
  ast::Cv cv;
  auto operator<=>(const InterfaceType&) const = default;
};

struct InterfaceFunction {
  std::string scope;
  std::string name;
  InterfaceType result;
  std::vector<InterfaceType> parameters;
  bool variadic;
  bool nonthrowing;
  bool written_exception_specifier;
};

struct ModuleInterface {
  std::string name;
  std::string target;
  std::string compatibility;
  bool exceptions;
  bool rtti;
  std::vector<std::string> namespaces;
  std::vector<InterfaceFunction> functions;
};

struct StoredModuleInterface {
  ModuleInterface declarations;
  std::optional<std::vector<std::uint32_t>> defined_functions;
  std::vector<ModuleArtifactDependency> dependencies{};
  std::vector<std::string> inline_namespaces{};
};

std::vector<std::uint8_t> encode_module_interface(const StoredModuleInterface& stored) {
  engine::Sink sink;
  sink.raw(std::as_bytes(std::span(module_interface_signature)));
  if (!stored.inline_namespaces.empty()) sink.uint(inline_namespace_interface_version);
  else if (!stored.dependencies.empty()) sink.uint(dependency_interface_version);
  else sink.uint(stored.defined_functions ? definition_interface_version : declaration_interface_version);
  engine::serialize(sink, stored.declarations);
  if (!stored.inline_namespaces.empty()) {
    engine::serialize(sink, stored.defined_functions);
    engine::serialize(sink, stored.dependencies);
    engine::serialize(sink, stored.inline_namespaces);
  } else if (!stored.dependencies.empty()) engine::serialize(sink, stored.dependencies);
  else if (stored.defined_functions) engine::serialize(sink, *stored.defined_functions);
  return sink.bytes() | std::views::transform([](std::byte byte) { return std::to_integer<std::uint8_t>(byte); }) |
         std::ranges::to<std::vector>();
}

Fp128 module_declaration_fingerprint(const StoredModuleInterface& stored) {
  const auto& interface = stored.declarations;
  auto namespaces = interface.namespaces;
  auto functions = interface.functions;
  std::ranges::sort(namespaces);
  std::ranges::sort(functions, [](const InterfaceFunction& lhs, const InterfaceFunction& rhs) {
    return std::tie(lhs.scope, lhs.name, lhs.parameters, lhs.variadic) <
           std::tie(rhs.scope, rhs.name, rhs.parameters, rhs.variadic);
  });
  engine::Sink sink;
  sink.raw(std::as_bytes(std::span(module_interface_signature)));
  // Keep the declaration-only fingerprint for projections without inline lookup metadata.
  sink.uint(stored.inline_namespaces.empty() ? declaration_interface_version : inline_namespace_interface_version);
  engine::serialize(sink, namespaces);
  engine::serialize(sink, functions);
  if (!stored.inline_namespaces.empty()) {
    auto inline_namespaces = stored.inline_namespaces;
    std::ranges::sort(inline_namespaces);
    engine::serialize(sink, inline_namespaces);
  }
  return fingerprint128(sink.bytes());
}

bool valid_interface_type(const InterfaceType& type, bool parameter) {
  const auto builtin = std::ranges::find(interface_builtin_names, type.fundamental);
  return builtin < interface_builtin_names.begin() + std::to_underlying(ast::Builtin::dependent) &&
         type.cv <= ast::Cv::const_volatile &&
         (!parameter || (builtin != interface_builtin_names.begin() && type.cv == ast::Cv::none));
}

bool interface_function_name(std::string_view name) {
  if (name.starts_with(lex::literal_operator_prefix)) name.remove_prefix(lex::literal_operator_prefix.size());
  return lex::identifier_spelling(name);
}

std::optional<StoredModuleInterface> decode_module_interface(std::string_view bytes) {
  engine::Source source(std::as_bytes(std::span(bytes)));
  if (!std::ranges::equal(source.raw(module_interface_signature.size()),
                          std::as_bytes(std::span(module_interface_signature))))
    return std::nullopt;
  const auto version = source.uint<std::uint8_t>();
  if (version != declaration_interface_version && version != definition_interface_version &&
      version != dependency_interface_version && version != inline_namespace_interface_version)
    return std::nullopt;
  StoredModuleInterface stored{engine::deserialize<ModuleInterface>(source), std::nullopt};
  if (version == definition_interface_version)
    stored.defined_functions = engine::deserialize<std::vector<std::uint32_t>>(source);
  if (version == dependency_interface_version)
    stored.dependencies = engine::deserialize<std::vector<ModuleArtifactDependency>>(source);
  if (version == inline_namespace_interface_version) {
    stored.defined_functions = engine::deserialize<std::optional<std::vector<std::uint32_t>>>(source);
    stored.dependencies = engine::deserialize<std::vector<ModuleArtifactDependency>>(source);
    stored.inline_namespaces = engine::deserialize<std::vector<std::string>>(source);
  }
  const auto& interface = stored.declarations;
  if (source.failed() || !source.done() || !lex::primary_module_spelling(interface.name) || interface.target.empty() ||
      (version == dependency_interface_version && stored.dependencies.empty()) ||
      (version == inline_namespace_interface_version && stored.inline_namespaces.empty()) ||
      (stored.defined_functions && !stored.dependencies.empty()))
    return std::nullopt;
  if (stored.defined_functions && !stored.defined_functions->empty()) {
    const auto& definitions = *stored.defined_functions;
    if (definitions.back() >= interface.functions.size() || !std::ranges::is_sorted(definitions) ||
        std::ranges::adjacent_find(definitions) != definitions.end())
      return std::nullopt;
  }

  std::set<std::string_view> dependency_names;
  for (const auto& dependency : stored.dependencies)
    if (!lex::primary_module_spelling(dependency.module) || dependency.module == interface.name ||
        !dependency_names.insert(dependency.module).second)
      return std::nullopt;

  std::set<std::string_view> namespaces;
  for (const auto& name : interface.namespaces)
    if (!namespaces.insert(name).second) return std::nullopt;
  for (const auto path : namespaces) {
    const auto split = path.rfind("::");
    if (split == std::string_view::npos) {
      if (!lex::identifier_spelling(path)) return std::nullopt;
    } else if (!namespaces.contains(path.substr(0, split)) || !lex::identifier_spelling(path.substr(split + 2))) {
      return std::nullopt;
    }
  }
  std::set<std::string_view> inline_namespaces;
  for (const auto& path : stored.inline_namespaces)
    if (!namespaces.contains(path) || !inline_namespaces.insert(path).second) return std::nullopt;
  std::set<std::tuple<std::string_view, std::string_view, std::vector<std::string_view>, bool>> signatures;
  for (const auto& function : interface.functions) {
    if (!interface_function_name(function.name) ||
        (!function.scope.empty() && !namespaces.contains(function.scope)) || !valid_interface_type(function.result, false) ||
        !std::ranges::all_of(function.parameters, [](const InterfaceType& type) { return valid_interface_type(type, true); }))
      return std::nullopt;
    auto parameters = function.parameters | std::views::transform([](const InterfaceType& type) {
      return std::string_view(type.fundamental);
    }) | std::ranges::to<std::vector>();
    if (!signatures.emplace(function.scope, function.name, std::move(parameters), function.variadic).second)
      return std::nullopt;
  }
  return stored;
}

struct ReadModuleInterface {
  struct Key {
    pp::PathId path;
    bool generated;
    bool operator==(const Key&) const = default;
  };
  struct Value {
    std::optional<StoredModuleInterface> interface;
    std::string error;
  };

  static engine::query_task<Value> run(engine::Ctx& cx, Key key) {
    const auto& bytes = key.generated ? cx.fetch<pp::GeneratedFile>(key.path)
                                      : cx.fetch<pp::FileContent>(key.path);
    if (!bytes) co_return Value{std::nullopt, "cannot read compiled module interface"};
    if (auto interface = decode_module_interface(*bytes)) co_return Value{std::move(interface), {}};
    co_return Value{std::nullopt, "invalid compiled module interface"};
  }
};

struct ArtifactExportKey {
  ast::NameId module;
  pp::PathId path;
  ast::NameId target;
  ast::Compatibility compatibility;
  WorldId world;
  bool exceptions;
  bool rtti;
  bool generated;
  bool implicit = false;
  bool operator==(const ArtifactExportKey&) const = default;
};

ast::DeclSema module_binding_declaration(sema::World& world, EntityId entity, ast::QualType type, ast::DeclKind kind) {
  auto& in = world.ins;
  ast::DeclSema result{};
  result.entity = entity;
  result.type = type;
  result.kind = kind;
  result.linkage = ast::Linkage::external;
  result.access = ast::Access::public_;
  result.attributes = in.intern_seq(std::span<const ast::NodeId>{});
  result.constraint = ast::NodeId::none;
  result.constraints = ast::ConstId::none;
  result.contracts = ast::NodeId::none;
  result.params = in.intern_seq(std::span<const ast::ParamSema>{});
  result.template_params = in.intern_seq(std::span<const ast::TemplateParamSema>{});
  result.annotations = in.intern_seq(std::span<const ast::AnnotationSema>{});
  return result;
}

std::vector<parse::Program::ModuleExport> restore_module_exports(const StoredModuleInterface& stored, sema::World& world,
                                                                std::span<const std::uint32_t> defined_functions) {
  const auto& interface = stored.declarations;
  auto& in = world.ins;
  const auto module = in.names.intern(interface.name);
  const auto no_name = in.names.intern("");
  std::map<std::string_view, EntityId> scopes{{"", EntityId::none}};
  const auto type = [&](const InterfaceType& record) {
    const auto builtin = std::ranges::find(interface_builtin_names, record.fundamental);
    return ast::with_cv(world.types.builtin(static_cast<ast::Builtin>(builtin - interface_builtin_names.begin())),
                        record.cv);
  };
  std::vector<parse::Program::ModuleExport> exports;
  const auto namespaces = interface.namespaces | std::views::transform([](const std::string& path) {
    return std::string_view(path);
  }) | std::ranges::to<std::set>();
  const std::set<std::string_view> inline_namespaces(stored.inline_namespaces.begin(), stored.inline_namespaces.end());
  // Every recorded parent sorts before its children. Restore without recursing on file input.
  for (const auto path : namespaces) {
    const auto split = path.rfind("::");
    const auto parent = split == std::string_view::npos ? std::string_view{} : path.substr(0, split);
    const auto name = in.names.intern(split == std::string_view::npos ? path : path.substr(split + 2));
    const auto entity = world.entities.entity({sema::EntityKind::namespace_, name, {}, ast::LangLinkage::cxx,
                                                ast::Linkage::external, {}, scopes.at(parent)});
    scopes.emplace(path, entity);
    const auto declaration =
        module_binding_declaration(world, entity, world.types.builtin(ast::Builtin::void_), ast::DeclKind::namespace_);
    exports.push_back({std::string(parent), name, declaration, inline_namespaces.contains(path)});
  }
  for (std::uint32_t i = 0; i < interface.functions.size(); ++i) {
    const auto& function = interface.functions[i];
    const auto params = function.parameters | std::views::transform(type) | std::ranges::to<std::vector>();
    const auto function_type = world.types.function(type(function.result), params, function.variadic,
        ast::LangLinkage::cxx, ast::Cv::none, ast::RefQual::none, function.nonthrowing);
    const auto name = in.names.intern(function.name);
    const auto entity = world.entities.entity({.kind = sema::EntityKind::function, .name = name,
        .type = function_type, .linkage = ast::Linkage::external, .scope = scopes.at(function.scope),
        .named_module = module});
    auto imported = module_binding_declaration(world, entity, function_type, ast::DeclKind::function);
    if (function.variadic) imported.flags |= sema::decl_flag::variadic;
    if (std::ranges::binary_search(defined_functions, i)) imported.flags |= sema::decl_flag::definition;
    imported.has_written_noexcept = function.written_exception_specifier;
    const auto parameters = params | std::views::transform([&](ast::QualType parameter) {
      return ast::ParamSema{EntityId::none, parameter, no_name, ast::NodeId::none, 0};
    }) | std::ranges::to<std::vector>();
    imported.params = in.intern_seq<ast::ParamSema>(parameters);
    exports.push_back({function.scope, name, imported});
  }
  return exports;
}

struct ModuleArtifactExports {
  using Key = ArtifactExportKey;
  struct Value {
    std::optional<std::vector<parse::Program::ModuleExport>> exports;
    std::string error;
    std::optional<Fp128> fingerprint{};
    std::vector<ModuleArtifactDependency> dependencies{};
  };

  static engine::query_task<Value> run(engine::Ctx& cx, Key key) {
    const auto& loaded = co_await cx.fetch<ReadModuleInterface>({key.path, key.generated});
    if (!loaded.interface) co_return Value{std::nullopt, loaded.error};
    const auto& stored = *loaded.interface;
    const auto& interface = stored.declarations;
    auto& names = universe().in->names;
    const auto target = names.spelling(key.target);
    if (interface.name != names.spelling(key.module))
      co_return Value{std::nullopt, std::format("compiled module interface declares '{}'", interface.name)};
    if (interface.target != target)
      co_return Value{std::nullopt, std::format("compiled module interface target is '{}', expected '{}'", interface.target, target)};
    if (interface.compatibility != interface_compatibility(key.compatibility))
      co_return Value{std::nullopt, "compiled module interface has a different compatibility mode"};
    if (interface.exceptions != key.exceptions)
      co_return Value{std::nullopt, "compiled module interface has a different exceptions setting"};
    if (interface.rtti != key.rtti)
      co_return Value{std::nullopt, "compiled module interface has a different RTTI setting"};
    if (key.implicit && !stored.defined_functions)
      co_return Value{std::nullopt, "compiled interface lacks implicit primary binding information"};
    std::span<const std::uint32_t> definitions;
    if (key.implicit && stored.defined_functions) definitions = *stored.defined_functions;
    co_return Value{restore_module_exports(stored, *universe().world_for(key.world), definitions), {},
                    module_declaration_fingerprint(stored), stored.dependencies};
  }
};

struct CompiledModuleInterface {
  using Key = TuId;
  using Value = std::optional<StoredModuleInterface>;

  static engine::query_task<Value> run(engine::Ctx& cx, Key tu) {
    const auto file = tu_file(cx, tu);
    const auto& scan = co_await cx.fetch<ModuleDirectives>(file);
    if (!scan.complete || scan.directives.empty() ||
        scan.directives.front().kind != ModuleDirectiveKind::interface_unit || scan.directives.front().name.contains(':'))
      co_return std::nullopt;
    const auto& sema = co_await cx.fetch<TuSema>(tu);
    const auto& dependencies = sema.primary_module_artifact_imports;
    std::set<std::string_view> written;
    for (const auto& directive : scan.directives | std::views::drop(1)) {
      if (directive.kind != ModuleDirectiveKind::import || !lex::primary_module_spelling(directive.name))
        co_return std::nullopt;
      written.insert(directive.name);
    }
    if (written.size() != dependencies.size() ||
        !std::ranges::all_of(dependencies, [&](const auto& dependency) { return written.contains(dependency.module); }))
      co_return std::nullopt;
    const auto& exports = sema.primary_module_exports;
    if (!exports) co_return std::nullopt;

    const auto& config = cx.fetch<pp::SourceOf>(file).config;
    auto& world = *universe().world_for(*config.target);
    StoredModuleInterface stored{{scan.directives.front().name, ast::format_target_spec(config.target_spec()),
                                  std::string(interface_compatibility(config.compatibility)),
                                  config.exceptions_enabled, config.rtti_enabled, {}, {}}, std::nullopt, dependencies};
    auto& interface = stored.declarations;
    std::set<EntityId> definitions;
    if (dependencies.empty() && sema.primary_module_exports_cover_bindings) {
      stored.defined_functions.emplace();
      for (const auto& entry : *sema.primary_module_bindings)
        if (entry.declaration.flags & sema::decl_flag::definition) definitions.insert(entry.declaration.entity);
    }
    const auto type_record = [&](ast::QualType type) {
      const auto fundamental = world.types.builtin_of(type);
      contract_assert(fundamental.has_value());  // only builtin types are in the function projection
      return InterfaceType{std::string(interface_builtin_names[std::to_underlying(*fundamental)]),
                           ast::cv_of(world.types.canonical(type))};
    };
    for (const auto& entry : *exports) {
      const std::string name(world.ins.names.spelling(entry.name));
      if (entry.declaration.kind == ast::DeclKind::namespace_) {
        interface.namespaces.push_back(entry.scope.empty() ? name : entry.scope + "::" + name);
        if (entry.inline_namespace) stored.inline_namespaces.push_back(interface.namespaces.back());
      } else {
        if (stored.defined_functions && definitions.contains(entry.declaration.entity))
          stored.defined_functions->push_back(static_cast<std::uint32_t>(interface.functions.size()));
        const auto function = world.types.rec(entry.declaration.type);
        interface.functions.push_back({entry.scope, name, type_record(function.inner),
            function.params | std::views::transform(type_record) | std::ranges::to<std::vector>(),
            function.variadic, function.fn_noexcept, entry.declaration.has_written_noexcept});
      }
    }
    co_return stored;
  }
};

struct ModuleObjectDeclarations {
  using Key = TuId;
  using Value = std::vector<obj::module_declaration>;

  static engine::query_task<Value> run(engine::Ctx& cx, Key tu) {
    const auto& source = cx.fetch<TuSourceIn>(tu);
    if (!source.file) co_return Value{};
    const auto& sema = co_await cx.fetch<TuSema>(tu);
    auto records = sema.module_requirements;
    if (sema.primary_module_exports) {
      const auto& interface = co_await cx.fetch<CompiledModuleInterface>(tu);
      if (interface)
        records.push_back({interface->declarations.name, module_declaration_fingerprint(*interface), true});
    }
    co_return records;
  }
};

}  // namespace ycxx::pipeline
