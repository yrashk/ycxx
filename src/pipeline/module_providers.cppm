// Resolve named imports against the declarations in a configured set of units (#1353, #2852).
export module ycxx.pipeline:module_providers;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;
import ycxx.pp;
import :back;
import :front;
import :module_discovery;

export namespace ycxx::pipeline {

struct ModuleUnitDependencies {
  std::string source;
  bool complete;
  std::vector<std::pair<ModuleDirectiveKind, std::string>> directives;
  std::optional<std::size_t> same_unit_as = std::nullopt;  // earlier occurrence of the same registered TU
};

struct ModuleProviderSite {
  std::size_t unit;
  std::size_t directive;
  bool operator==(const ModuleProviderSite&) const = default;
};

struct ModuleImportResolution {
  ModuleProviderSite importer;
  std::vector<ModuleProviderSite> providers;
  bool implicit = false;  // an ordinary implementation unit's declaration names its primary
};

struct ModuleProviderConflict {
  std::string name;
  std::vector<ModuleProviderSite> providers;
};

struct ModuleResolution {
  bool complete;  // all reachable units were scanned completely
  std::vector<ModuleImportResolution> imports;
  std::vector<std::vector<std::size_t>> cycles;  // cyclic components, in graph unit order
  std::vector<ModuleProviderConflict> conflicts;  // names provided by multiple distinct units
  std::map<std::string, std::vector<ModuleProviderSite>, std::less<>> declarations;
};

ModuleResolution resolve_module_providers(std::span<const ModuleUnitDependencies> graph);

// Provider resolution depends on the ordered inputs, independent of the build output and stage.
ModuleInputs module_inputs(std::span<const TuId> units, std::span<const ModuleArtifactInput> artifacts = {}) {
  auto& in = *universe().in;
  const auto ids = units | std::views::transform(&TuId::n) | std::ranges::to<std::vector>();
  std::set<std::pair<std::string_view, std::string_view>> seen;
  std::vector<ast::NameId> names;
  for (const auto& artifact : artifacts) {
    if (!seen.emplace(artifact.module, artifact.path).second) continue;
    names.push_back(in.names.intern(artifact.module));
    names.push_back(in.names.intern(artifact.path));
  }
  return {in.intern_seq<ast::u32>(ids), in.intern_seq<ast::NameId>(names)};
}

void append_module_unit(std::vector<ModuleUnitDependencies>& graph, std::map<pp::FileId, std::size_t>& units,
                        pp::FileId file, const std::string& path, const ModuleScan& scan) {
  const auto [first, inserted] = units.try_emplace(file, graph.size());
  auto& unit = graph.emplace_back(ModuleUnitDependencies{path, scan.complete, {}});
  if (!inserted) unit.same_unit_as = first->second;
  for (const auto& directive : scan.directives)
    unit.directives.emplace_back(directive.kind, directive.name);
}

void append_artifact_module_unit(std::vector<ModuleUnitDependencies>& graph, std::string name, std::string path) {
  graph.push_back({std::move(path), true, {{ModuleDirectiveKind::interface_unit, std::move(name)}}});
}

struct ModuleGraph {
  using Key = ModuleInputs;
  using Value = std::vector<ModuleUnitDependencies>;

  static engine::query_task<Value> run(engine::Ctx& cx, Key configured) {
    const auto units = universe().in->seqs.elements(configured.sources);
    const auto inputs = units | std::views::transform([&](ast::u32 unit) {
      return std::cref(cx.fetch<TuSourceIn>(TuId{unit}));
    }) | std::ranges::to<std::vector>();
    const auto files = inputs | std::views::filter([](const TuSource& source) { return source.file.has_value(); })
                              | std::views::transform([](const TuSource& source) { return pp::FileId{*source.file}; })
                              | std::ranges::to<std::vector>();
    const auto scans = co_await cx.par_map<ModuleDirectives>(files);
    Value result;
    std::map<pp::FileId, std::size_t> seen;
    std::size_t scanned = 0;
    for (const TuSource& input : inputs) {
      if (!input.file) {
        result.emplace_back(ModuleUnitDependencies{input.name, true, {}});
        continue;
      }
      const pp::FileId file{*input.file};
      const auto& source = cx.fetch<pp::SourceOf>(file);
      append_module_unit(result, seen, file, source.path, scans[scanned++].get());
    }
    auto& in = *universe().in;
    const auto artifacts = in.seqs.elements(configured.artifacts);
    for (std::size_t i = 0; i < artifacts.size(); i += 2) {
      append_artifact_module_unit(result, std::string(in.names.spelling(artifacts[i])),
                                  std::string(in.names.spelling(artifacts[i + 1])));
    }
    co_return result;
  }

  static std::string show(const Value& graph) {
    std::string text;
    for (const auto& unit : graph) {
      for (const auto& [kind, name] : unit.directives)
        std::format_to(std::back_inserter(text), "{}: {} {}\n", unit.source, module_directive_name(kind), name);
      if (!unit.complete) std::format_to(std::back_inserter(text), "{}: preprocessing incomplete\n", unit.source);
    }
    if (text.empty()) return "no named module dependencies";
    text.pop_back();
    return text;
  }
};

struct ModuleProviders {
  using Key = ModuleGraph::Key;
  using Value = ModuleResolution;

  static engine::query_task<Value> run(engine::Ctx& cx, Key sources) {
    co_return resolve_module_providers(co_await cx.fetch<ModuleGraph>(sources));
  }

  static std::string show(const Value& resolution) {
    return std::format("{} imports, {} conflicts, {} cyclic components ({})", resolution.imports.size(),
                       resolution.conflicts.size(), resolution.cycles.size(), resolution.complete ? "complete" : "partial");
  }
};

// Registered source IDs occupy a separate range. Configured IDs are semantic
// identities and their sources still point at the original preprocessing files.
class ModuleUnitRegistry {
 public:
  static constexpr ast::u32 first = ast::u32{1} << 31;

  TuId add(TuId unit, const ModuleInputs& inputs, const TuSource& input, std::string_view path);
  std::optional<TuSource> find(TuId unit);
  std::vector<std::pair<TuId, TuSource>> replace_source(TuId unit, const TuSource& input, const std::string& filename);

 private:
  std::mutex mutex_;
  std::vector<TuSource> sources_;
  std::map<std::tuple<ast::u32, ast::u32, ast::u32>, TuId> ids_;
};

struct ConfiguredModuleUnits {
  using Key = ModuleInputs;
  using Value = std::vector<TuId>;
  static engine::query_task<Value> run(engine::Ctx& cx, Key sources);
};

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {
namespace {

using UnitEdges = std::vector<std::vector<std::size_t>>;

// Kosaraju's first pass visits providers before it finishes the unit importing them,
// except when they are already on the search path. The stack keeps long import chains off
// the call stack.
std::vector<std::size_t> finish_order(const UnitEdges& providers) {
  struct Frame {
    std::size_t unit;
    std::size_t next;
  };
  std::vector<Frame> stack;
  std::vector<bool> seen(providers.size());
  std::vector<std::size_t> order;
  for (std::size_t unit = 0; unit < providers.size(); ++unit) {
    if (seen[unit]) continue;
    seen[unit] = true;
    stack.push_back({unit, 0});
    while (!stack.empty()) {
      auto& frame = stack.back();
      const auto& edges = providers[frame.unit];
      if (frame.next == edges.size()) {
        order.push_back(frame.unit);
        stack.pop_back();
      } else {
        const auto next = edges[frame.next++];
        if (seen[next]) continue;
        seen[next] = true;
        stack.push_back({next, 0});
      }
    }
  }
  return order;
}

std::vector<std::vector<std::size_t>> cyclic_components(const UnitEdges& providers, const UnitEdges& importers) {
  const auto order = finish_order(providers);
  std::vector<bool> seen(providers.size());
  std::vector<std::vector<std::size_t>> cycles;
  // In reverse finish order, the unvisited importers reachable from a root are its component.
  for (auto root : std::views::reverse(order)) {
    if (seen[root]) continue;
    seen[root] = true;
    std::vector<std::size_t> members{root};
    for (std::size_t i = 0; i < members.size(); ++i) {
      for (const auto unit : importers[members[i]]) {
        if (seen[unit]) continue;
        seen[unit] = true;
        members.push_back(unit);
      }
    }
    if (members.size() == 1 && !std::ranges::contains(providers[root], root)) continue;
    std::ranges::sort(members);
    cycles.push_back(std::move(members));
  }
  std::ranges::sort(cycles, {}, [](const auto& members) { return members.front(); });
  return cycles;
}

}  // namespace

ModuleResolution resolve_module_providers(std::span<const ModuleUnitDependencies> graph) {
  using Kind = ModuleDirectiveKind;
  ModuleResolution result{true, {}, {}, {}, {}};
  for (std::size_t unit = 0; unit < graph.size(); ++unit) {
    const auto& scan = graph[unit];
    result.complete = result.complete && scan.complete;
    for (std::size_t i = 0; i < scan.directives.size(); ++i) {
      const auto& [kind, name] = scan.directives[i];
      const ModuleProviderSite site{unit, i};
      if (kind == Kind::import || kind == Kind::exported_import)
        result.imports.push_back({site, {}});
      else if (kind == Kind::implementation_unit && !name.contains(':'))
        result.imports.push_back({site, {}, true});
      else if (!scan.same_unit_as && (kind == Kind::interface_unit ||
                                     (kind == Kind::implementation_unit && name.contains(':')))) {
        auto& sites = result.declarations[name];
        if (sites.empty() || sites.back().unit != unit) sites.push_back(site);
      }
    }
  }
  for (const auto& [name, sites] : result.declarations)
    if (sites.size() > 1) result.conflicts.push_back({name, sites});
  if (result.imports.empty()) return result;

  UnitEdges providers(graph.size()), importers(graph.size());
  for (auto& entry : result.imports) {
    const auto [unit, directive] = entry.importer;
    const auto found = result.declarations.find(graph[unit].directives[directive].second);
    if (found == result.declarations.end()) continue;
    entry.providers = found->second;
    if (entry.providers.size() == 1) {
      const auto provider = entry.providers.front().unit;
      const auto importer = graph[unit].same_unit_as.value_or(unit);
      providers[importer].push_back(provider);
      importers[provider].push_back(importer);
    }
  }
  result.cycles = cyclic_components(providers, importers);
  return result;
}

TuId ModuleUnitRegistry::add(TuId unit, const ModuleInputs& inputs, const TuSource& input, std::string_view path) {
  const std::tuple key{unit.n, inputs.sources.index, inputs.artifacts.index};
  std::lock_guard lock(mutex_);
  if (const auto found = ids_.find(key); found != ids_.end()) return found->second;
  contract_assert(sources_.size() < first);
  const TuId id{first + static_cast<ast::u32>(sources_.size())};
  auto& configured = sources_.emplace_back(input);
  configured.module_inputs = inputs;
  pp::name_file(pp::FileId{id.n}, std::filesystem::path(path).filename().generic_string<char>());
  ids_.emplace(key, id);
  return id;
}

std::optional<TuSource> ModuleUnitRegistry::find(TuId unit) {
  if (unit.n < first) return std::nullopt;
  std::lock_guard lock(mutex_);
  return sources_.at(unit.n - first);
}

std::vector<std::pair<TuId, TuSource>> ModuleUnitRegistry::replace_source(
    TuId unit, const TuSource& input, const std::string& filename) {
  std::lock_guard lock(mutex_);
  std::vector<std::pair<TuId, TuSource>> updates;
  for (auto it = ids_.lower_bound({unit.n, 0, 0}); it != ids_.end() && std::get<0>(it->first) == unit.n; ++it) {
    const auto id = it->second;
    auto& source = sources_.at(id.n - first);
    auto configured = input;
    configured.module_inputs = source.module_inputs;
    source = std::move(configured);
    pp::name_file(pp::FileId{id.n}, filename);
    updates.emplace_back(id, source);
  }
  return updates;
}

engine::query_task<ConfiguredModuleUnits::Value> ConfiguredModuleUnits::run(engine::Ctx& cx, Key sources) {
  const auto units = universe().in->seqs.elements(sources.sources);
  auto result = units | std::views::transform([](ast::u32 unit) { return TuId{unit}; }) | std::ranges::to<Value>();
  auto* registry = universe().module_units;
  if (!registry || result.empty()) co_return result;
  // Ordinary compilation needs no provider graph or source-location diagnostics
  // from the project scanner. Read the same position-independent tokens as sema.
  std::vector<pp::FileId> files;
  for (const TuId unit : result)
    if (const auto& input = cx.fetch<TuSourceIn>(unit); input.file) files.push_back(pp::FileId{*input.file});
  const auto regions = co_await cx.par_map<PpTokens>(files);
  const auto is_module_keyword = [](std::string_view name) { return name == "import" || name == "module"; };
  const bool has_directive = std::ranges::any_of(regions, [&](const pp::Region& region) {
    if (!std::ranges::any_of(region.names, is_module_keyword)) return false;
    return std::ranges::any_of(region.tokens, [&](const lex::Tok& token) {
      return token.kind == lex::Tk::identifier && token.has(lex::tok_flag::directive) &&
             is_module_keyword(region.name(token));
    });
  });
  if (!has_directive) co_return result;
  const auto& providers = co_await cx.fetch<ModuleProviders>(sources);
  for (const auto& entry : providers.imports) {
    const auto index = entry.importer.unit;
    const TuId base{units[index]};
    if (result[index] != base) continue;
    const auto& input = cx.fetch<TuSourceIn>(base);
    const auto& source = cx.fetch<pp::SourceOf>(pp::FileId{*input.file});
    result[index] = registry->add(base, sources, input, source.path);
  }
  co_return result;
}

}  // namespace ycxx::pipeline
