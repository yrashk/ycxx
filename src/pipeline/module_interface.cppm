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
