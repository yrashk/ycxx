// The process-independent representation of an import-free primary module interface (#2878).
module ycxx.pipeline:module_interface;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.pp;
import ycxx.sema;
import :back;
import :front;
import :module_discovery;

namespace ycxx::pipeline {

// Version 1 serves the ordinary-function projection. It contains no session handles,
// source locations or bodies. The integer fields use the engine serializer's fixed
// widths and little-endian encoding.
constexpr std::array<std::uint8_t, 8> module_interface_signature{'y', 'c', 'x', 'x', 'B', 'M', 'I', 1};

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

std::vector<std::uint8_t> encode_module_interface(const ModuleInterface& interface) {
  engine::Sink sink;
  sink.raw(std::as_bytes(std::span(module_interface_signature)));
  engine::serialize(sink, interface);
  return sink.bytes() | std::views::transform([](std::byte byte) { return std::to_integer<std::uint8_t>(byte); }) |
         std::ranges::to<std::vector>();
}

bool valid_interface_type(const InterfaceType& type, bool parameter) {
  const auto builtin = std::ranges::find(interface_builtin_names, type.fundamental);
  return builtin < interface_builtin_names.begin() + std::to_underlying(ast::Builtin::dependent) &&
         type.cv <= ast::Cv::const_volatile && (!parameter || builtin != interface_builtin_names.begin());
}

std::optional<ModuleInterface> decode_module_interface(std::string_view bytes) {
  engine::Source source(std::as_bytes(std::span(bytes)));
  if (!std::ranges::equal(source.raw(module_interface_signature.size()),
                          std::as_bytes(std::span(module_interface_signature))))
    return std::nullopt;
  auto interface = engine::deserialize<ModuleInterface>(source);
  if (source.failed() || !source.done() || interface.name.empty() || interface.target.empty()) return std::nullopt;

  std::set<std::string_view> namespaces;
  for (const auto& name : interface.namespaces)
    if (name.empty() || name.contains('\0') || !namespaces.insert(name).second) return std::nullopt;
  for (const auto& function : interface.functions) {
    if (function.name.empty() || function.name.contains('\0') ||
        (!function.scope.empty() && !namespaces.contains(function.scope)) || !valid_interface_type(function.result, false) ||
        !std::ranges::all_of(function.parameters, [](const InterfaceType& type) { return valid_interface_type(type, true); }))
      return std::nullopt;
  }
  return interface;
}

struct ReadModuleInterface {
  using Key = pp::PathId;
  struct Value {
    std::optional<ModuleInterface> interface;
    std::string error;
  };

  static Value run(engine::SyncCtx& cx, Key path) {
    const auto& bytes = cx.fetch<pp::FileContent>(path);
    if (!bytes) return {std::nullopt, "cannot read compiled module interface"};
    if (auto interface = decode_module_interface(*bytes)) return {std::move(interface), {}};
    return {std::nullopt, "invalid compiled module interface"};
  }
};

struct ArtifactExportKey {
  std::string module;
  std::string path;
  std::string target;
  ast::Compatibility compatibility;
  WorldId world;
  bool exceptions;
  bool rtti;
};

std::vector<parse::Program::ModuleExport> restore_module_exports(const ModuleInterface& interface,
                                                                sema::World& world) {
  auto& in = world.ins;
  const auto module = in.names.intern(interface.name);
  const auto no_name = in.names.intern("");
  std::map<std::string, EntityId, std::less<>> scopes{{"", EntityId::none}};
  const auto namespace_entity = [&](this auto&& lookup, const std::string& path) -> EntityId {
    if (const auto found = scopes.find(path); found != scopes.end()) return found->second;
    const auto split = path.rfind("::");
    const auto parent = split == std::string::npos ? EntityId::none : lookup(path.substr(0, split));
    const auto name = in.names.intern(split == std::string::npos ? path : path.substr(split + 2));
    const auto entity = world.entities.entity({sema::EntityKind::namespace_, name, {}, ast::LangLinkage::cxx,
                                                ast::Linkage::external, {}, parent});
    scopes.emplace(path, entity);
    return entity;
  };
  const auto type = [&](const InterfaceType& record) {
    const auto builtin = std::ranges::find(interface_builtin_names, record.fundamental);
    return ast::with_cv(world.types.builtin(static_cast<ast::Builtin>(builtin - interface_builtin_names.begin())),
                        record.cv);
  };
  const auto declaration = [&](EntityId entity, ast::QualType type, ast::DeclKind kind) {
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
  };

  std::vector<parse::Program::ModuleExport> exports;
  for (const auto& path : interface.namespaces) {
    const auto entity = namespace_entity(path);
    const auto name = world.entities.rec(entity).name;
    const auto split = path.rfind("::");
    exports.push_back({split == std::string::npos ? std::string{} : path.substr(0, split), name,
                       declaration(entity, world.types.builtin(ast::Builtin::void_), ast::DeclKind::namespace_)});
  }
  for (const auto& function : interface.functions) {
    const auto params = function.parameters | std::views::transform(type) | std::ranges::to<std::vector>();
    const auto function_type = world.types.function(type(function.result), params, function.variadic,
        ast::LangLinkage::cxx, ast::Cv::none, ast::RefQual::none, function.nonthrowing);
    const auto name = in.names.intern(function.name);
    const auto entity = world.entities.entity({.kind = sema::EntityKind::function, .name = name,
        .type = function_type, .linkage = ast::Linkage::external, .scope = namespace_entity(function.scope),
        .named_module = module});
    auto imported = declaration(entity, function_type, ast::DeclKind::function);
    if (function.variadic) imported.flags |= sema::decl_flag::variadic;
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
  };

  static engine::query_task<Value> run(engine::Ctx& cx, Key key) {
    const auto& loaded = co_await cx.fetch<ReadModuleInterface>(pp::path_id(key.path));
    if (!loaded.interface) co_return Value{std::nullopt, loaded.error};
    const auto& interface = *loaded.interface;
    if (interface.name != key.module)
      co_return Value{std::nullopt, std::format("compiled module interface declares '{}'", interface.name)};
    if (interface.target != key.target)
      co_return Value{std::nullopt, std::format("compiled module interface target is '{}', expected '{}'", interface.target, key.target)};
    if (interface.compatibility != interface_compatibility(key.compatibility))
      co_return Value{std::nullopt, "compiled module interface has a different compatibility mode"};
    if (interface.exceptions != key.exceptions)
      co_return Value{std::nullopt, "compiled module interface has a different exceptions setting"};
    if (interface.rtti != key.rtti)
      co_return Value{std::nullopt, "compiled module interface has a different RTTI setting"};
    co_return Value{restore_module_exports(interface, *universe().world_for(key.world)), {}};
  }
};

struct CompiledModuleInterface {
  using Key = TuId;
  using Value = std::optional<std::vector<std::uint8_t>>;

  static engine::query_task<Value> run(engine::Ctx& cx, Key tu) {
    const auto file = tu_file(cx, tu);
    const auto& scan = co_await cx.fetch<ModuleDirectives>(file);
    if (!scan.complete || scan.directives.size() != 1 ||
        scan.directives.front().kind != ModuleDirectiveKind::interface_unit || scan.directives.front().name.contains(':'))
      co_return std::nullopt;
    const auto& exports = co_await cx.fetch<PrimaryModuleExports>(tu);
    if (!exports) co_return std::nullopt;

    const auto& config = cx.fetch<pp::SourceOf>(file).config;
    auto& world = *universe().world_for(*config.target);
    ModuleInterface interface{scan.directives.front().name, ast::format_target_spec(config.target_spec()),
                              std::string(interface_compatibility(config.compatibility)),
                              config.exceptions_enabled, config.rtti_enabled, {}, {}};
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
      } else {
        const auto function = world.types.rec(entry.declaration.type);
        interface.functions.push_back({entry.scope, name, type_record(function.inner),
            function.params | std::views::transform(type_record) | std::ranges::to<std::vector>(),
            function.variadic, function.fn_noexcept, entry.declaration.has_written_noexcept});
      }
    }
    co_return encode_module_interface(interface);
  }
};

}  // namespace ycxx::pipeline
