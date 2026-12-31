// A unit's analysis a group at a time, and the groups' analyses kept between its revisions
// (#947): `TuSema`. A module implementation unit, so that what it keeps stays out of the module's
// interface (GCC 16.2 writes some interfaces it cannot read back: docs/LESSONS.md).
module ycxx.pipeline;

import std;
import ycxx.ast;
import ycxx.c23.function_declarations;
import ycxx.c23.int_return_body;
import ycxx.c23.translation_unit;
import ycxx.engine;
import ycxx.hash;
import ycxx.items;
import ycxx.lex;
import ycxx.parse;
import ycxx.pp;
import ycxx.sema;
import :back;
import :front;
import :module_interface;
import :module_providers;
import :policy_registry;

namespace ycxx::pipeline {

// One group's analysis (#947), in values that hold no Program and no item index: its own
// items' messages, located by item, and its instances'; what an editor reads; the class and
// enumeration shapes its Program made; and, when its messages hold no error, its part of the
// unit's definitions.
enum class DemandSites : std::uint8_t { none, ancestor, direct };

struct GroupMessage {
  bool error = true;
  std::string text;
  engine::Loc at;
  bool depth_limit = false;  // [temp.inst]/16's limit, which a unit reports once
  lex::Warning warning = lex::Warning::uncontrolled;
  SemaDiagnosticDetails details{};
  Fp128 identity{};
  DemandSites demand_sites = DemandSites::none;
};
struct DynamicLayout {
  EntityId primary_base = EntityId::none;
  std::optional<ast::Loc> virtual_declaration;
};
struct PeerLayout {
  EntityId cls = EntityId::none;
  DynamicLayout layout;
};
struct GroupResult {
  std::vector<GroupMessage> messages;
  std::vector<std::pair<EntityId, ast::Loc>> declared;
  std::vector<BodyAt> bodies;
  std::vector<PolicySite> policy_aliases;
  std::vector<PolicyAnnotationSite> policy_annotations;
  std::vector<ClassShape> classes;
  std::vector<EnumShape> enums;
  std::set<EntityId> uncertain_layouts;  // includes entities with no shape in this group
  std::map<EntityId, DynamicLayout> dynamic_layouts;
  std::vector<PeerLayout> peer_layouts;
  std::vector<parse::Program::ModuleExport> module_exports;
  std::vector<parse::Program::ModuleExport> module_bindings;
  std::set<EntityId> unprojectable_module_functions;
  std::set<EntityId> primary_function_definitions;
  std::set<EntityId> primary_interface_bindings;
  bool unsupported_export = false;
  bool unsupported_module_binding = false;
  bool unsupported_implicit_artifact_binding = false;
  bool depth_at_end = false;  // its depth-limit message, if any, came from its END worklist
  std::optional<UnitPart> part;
};

bool projectable_module_function(sema::World& world, const ast::DeclSema& declaration) {
  const auto type = world.types.rec(declaration.type);
  auto builtin = [&](ast::QualType t) { return world.types.builtin_of(t).has_value(); };
  constexpr auto unavailable = sema::decl_flag::inline_ | sema::decl_flag::constexpr_ | sema::decl_flag::consteval_ |
                               sema::decl_flag::template_ | sema::decl_flag::specialization | sema::decl_flag::member |
                               sema::decl_flag::deleted | sema::decl_flag::lang_c;
  return !(declaration.flags & unavailable) && type.kind == sema::TypeKind::function && builtin(type.inner) &&
         std::ranges::all_of(type.params, builtin) && !world.ins.seqs.size(declaration.attributes) &&
         std::ranges::none_of(world.ins.seqs.elements(declaration.params), [](const ast::ParamSema& parameter) {
           return parameter.default_arg != ast::NodeId::none;
         });
}

bool collect_module_binding(parse::Program& program, std::uint32_t item, ast::DeclSema declaration,
                            std::vector<parse::Program::ModuleExport>& bindings) {
  auto& world = program.world();
  const auto& entity = world.entities.rec(declaration.entity);
  declaration.flags &= ~sema::decl_flag::definition;
  auto scope = entity.scope;
  const bool inline_namespace = declaration.kind == ast::DeclKind::namespace_ &&
      program.is_inline_namespace(program.namespace_path(declaration.entity), item + 1);
  bindings.push_back({program.namespace_path(scope), entity.name, declaration, inline_namespace});
  while (scope != EntityId::none) {
    const auto& enclosing = world.entities.rec(scope);
    if (enclosing.kind != sema::EntityKind::namespace_) return false;
    const auto ns =
        module_binding_declaration(world, scope, world.types.builtin(ast::Builtin::void_), ast::DeclKind::namespace_);
    bindings.push_back({program.namespace_path(enclosing.scope), enclosing.name, ns,
                        program.is_inline_namespace(program.namespace_path(scope), item + 1)});
    scope = enclosing.scope;
  }
  return true;
}

void collect_module_export(parse::Program& program, std::uint32_t item, ast::DeclSema declaration, GroupResult& out) {
  const auto kind = declaration.kind;
  const auto& entity = program.world().entities.rec(declaration.entity);
  const bool supported = kind == ast::DeclKind::function
      ? declaration.linkage == ast::Linkage::external && entity.named_module
      : kind == ast::DeclKind::namespace_ && program.items().items[item].kind == items::ItemKind::namespace_def;
  if (!supported || !collect_module_binding(program, item, declaration, out.module_exports))
    out.unsupported_export = true;
}
// What a group's analysis read of its unit, checked before the analysis is reused (#947): its
// own items; each item it read and that item's content; each by-name question and its answer;
// the order of every item it read or was answered; and the facts every group reads (namespaces,
// using-directives, specializations). Items are named by their ids, never their positions.
struct GroupTrace {
  std::vector<Fp128> group;
  std::vector<std::pair<Fp128, Fp128>> items;  // (id, content), in item order
  std::vector<std::pair<parse::Program::NameProbe, std::vector<std::pair<Fp128, std::uint32_t>>>> probes;
  std::vector<Fp128> order;
  Fp128 unit;
};
// A universe's groups, by unit and the group's first item.
struct GroupCache {
  struct Entry {
    GroupTrace trace;
    GroupResult result;
  };
  std::mutex mutex;
  // Shared: a group's entry is verified and copied outside the lock.
  std::map<std::pair<Fp128, Fp128>, std::shared_ptr<const Entry>> entries;
  std::uint64_t analysed = 0, reused = 0;
};
struct GroupCaches {
  std::mutex mutex;
  std::map<const Universe*, std::unique_ptr<GroupCache>> by_universe;
};
GroupCaches& group_caches() {
  static GroupCaches caches;
  return caches;
}
GroupCache& group_cache(const Universe* u) {
  GroupCaches& all = group_caches();
  std::lock_guard lock(all.mutex);
  auto& cache = all.by_universe[u];
  if (!cache) cache = std::make_unique<GroupCache>();
  return *cache;
}
void forget_group_cache(const Universe* u) {
  GroupCaches& all = group_caches();
  std::lock_guard lock(all.mutex);
  all.by_universe.erase(u);
}
std::pair<std::uint64_t, std::uint64_t> group_cache_counts(const Universe* u) {
  GroupCache& cache = group_cache(u);
  std::lock_guard lock(cache.mutex);
  return {cache.analysed, cache.reused};
}

// The facts of one revision a group's trace is made of and checked against (#947).
class GroupFacts {
 public:
  GroupFacts(const parse::Program::Index& x, const items::Items& items, const pp::Region& r) : x_(&x), items_(&items), r_(&r) {
    unit_ = unit_facts();
  }
  GroupTrace trace(std::uint32_t first, std::uint32_t end, const std::vector<std::uint8_t>& reads,
                   const std::set<parse::Program::NameProbe>& probes) {
    GroupTrace t;
    t.unit = unit_;
    for (std::uint32_t k = first; k < end; ++k) t.group.push_back(id(k));
    std::set<std::uint32_t> order;
    for (std::uint32_t k = 0; k < reads.size(); ++k)
      if (reads[k]) {
        order.insert(k);
        t.items.push_back({id(k), content(k)});
      }
    for (const parse::Program::NameProbe& q : probes) {
      std::vector<std::pair<Fp128, std::uint32_t>> answer;
      for (auto [j, n] : parse::Program::answer(*x_, q)) {
        answer.push_back({id(j), n});
        order.insert(j);
      }
      t.probes.push_back({q, std::move(answer)});
    }
    // A lookup sees the using-directives and aliases, the inline namespaces and the explicit
    // specializations before its point, which no question names: where they are relative to what
    // the group read is part of what it read.
    for (const auto& d : x_->directives) order.insert(d.item);
    for (const auto& [path, children] : x_->inline_namespaces)
      for (const auto& child : children) order.insert(child.item);
    for (std::uint32_t k : x_->specializations) order.insert(k);
    for (std::uint32_t k : order) t.order.push_back(id(k));
    return t;
  }
  // Whether every question the trace holds has the same answer in this revision.
  bool verify(const GroupTrace& t, std::uint32_t first, std::uint32_t end) {
    if (t.unit != unit_ || t.group.size() != end - first || !unique()) return false;
    for (std::uint32_t k = first; k < end; ++k)
      if (id(k) != t.group[k - first]) return false;
    for (const auto& [item, fp] : t.items) {
      auto k = at(item);
      if (!k || content(*k) != fp) return false;
    }
    for (const auto& [q, answer] : t.probes) {
      const auto now = parse::Program::answer(*x_, q);
      if (now.size() != answer.size()) return false;
      for (std::size_t i = 0; i < now.size(); ++i)
        if (id(now[i].first) != answer[i].first || now[i].second != answer[i].second) return false;
    }
    std::optional<std::uint32_t> previous;
    for (Fp128 item : t.order) {
      auto k = at(item);
      if (!k || (previous && *k <= *previous)) return false;
      previous = k;
    }
    return true;
  }

 private:
  Fp128 id(std::uint32_t k) const { return items_->items[k].id; }
  // The item with an id; none when no item or several have it.
  std::optional<std::uint32_t> at(Fp128 item) {
    unique();
    auto it = by_id_.find(item);
    return it == by_id_.end() ? std::nullopt : std::optional(it->second);
  }
  bool unique() {
    if (!indexed_) {
      indexed_ = true;
      for (std::uint32_t k = 0; k < items_->items.size(); ++k)
        if (!by_id_.emplace(id(k), k).second) unique_ = false;
    }
    return unique_;
  }
  // An item's content, which holds no position: its record with ranges relative to its start,
  // its parent and a class's members by id, what the index says of it, and its tokens' kinds, flags and
  // spellings.
  Fp128 content(std::uint32_t k) {
    {
      std::lock_guard lock(contents_mutex_);
      if (auto known = contents_.find(k); known != contents_.end()) return known->second;
    }
    const items::Item& it = items_->items[k];
    Hasher h;
    auto str = [&](std::string_view s) { h.uint(s.size()).bytes(s); };
    auto range = [&](std::uint32_t b, std::uint32_t e) {
      if (e > b) h.uint(b - it.begin).uint(e - it.begin);
      else h.uint(~0u);
    };
    // A namespace, linkage or export block is its head, `namespace N {`, and how it ends: its
    // members are items of their own, and one added or removed changes no other's reading of it.
    const bool block = it.kind == items::ItemKind::namespace_def || it.kind == items::ItemKind::linkage_block ||
                       it.kind == items::ItemKind::export_block;
    h.uint(std::to_underlying(it.kind)).uint(block ? it.brace_begin - it.begin : it.end - it.begin);
    if (!block) {
      range(it.body_begin, it.body_end);
      range(it.brace_begin, it.brace_end);
    }
    range(it.qualifier_begin, it.qualifier_end);
    h.uint(it.template_depth).uint(std::uint8_t(it.specialization)).uint(std::uint8_t(it.explicit_instantiation));
    h.uint(it.unnamed_type_ordinal).uint(it.ordinal);
    str(it.deduction_guide);
    h.fp(it.id).fp(it.body);
    str(it.scope);
    h.fp(it.parent == items::none ? Fp128{} : id(it.parent));
    // A class's or enumeration's members are read with it; a namespace's are known by their own
    // namespaces (`ns_of`, below), and a new member there does not change what reads the namespace.
    if (it.kind == items::ItemKind::class_def || it.kind == items::ItemKind::enum_def) {
      h.uint(it.members.size());
      for (std::uint32_t m : it.members) h.fp(id(m));
    }
    h.uint(it.names.size());
    for (const items::DeclName& n : it.names) {
      str(n.name);
      h.uint(n.offset).uint(n.ordinal).uint(n.flags).uint(std::uint8_t(n.member_elaborated_candidate));
    }
    str(x_->ns_of[k]);
    str(x_->eff_ns[k]);
    h.uint(std::uint8_t(x_->in_class[k])).uint(std::uint8_t(x_->qualified[k])).uint(std::to_underlying(x_->namespace_visibility[k]));
    if (auto scopes = x_->name_scopes.find(k); scopes != x_->name_scopes.end())
      for (const auto& [ns, eff] : scopes->second) {
        str(ns);
        str(eff);
      }
    // Its own tokens: a nested item's are its own content, read when that item is (`ItemsView`).
    std::uint32_t i = it.begin;
    if (block) {
      for (; i < it.brace_begin; ++i) token(h, i);
      // Whether it is closed, which its analysis reports.
      if (it.brace_end > it.brace_begin) h.uint(std::to_underlying(r_->tokens[it.brace_end - 1].kind));
      if (it.end > it.begin) h.uint(std::to_underlying(r_->tokens[it.end - 1].kind));
    } else {
      for (std::uint32_t m : it.members) {
        for (; i < items_->items[m].begin; ++i) token(h, i);
        i = std::max(i, items_->items[m].end);
      }
      for (; i < it.end; ++i) token(h, i);
    }
    const Fp128 fingerprint = h.finish();
    std::lock_guard lock(contents_mutex_);
    return contents_.try_emplace(k, fingerprint).first->second;
  }
  void token(Hasher& h, std::uint32_t i) const {
    const lex::Tok tok = r_->tokens[i];
    const std::string_view spelling = r_->spelling(tok);
    h.uint(std::to_underlying(tok.kind)).uint(tok.flags).uint(spelling.size()).bytes(spelling);
    if (tok.kind == lex::Tk::omp_directive) items::hash_token(h, *r_, tok);
  }
  // What every group reads: the namespaces, the using-directives and aliases at namespace scope,
  // the inline namespaces, the specialization items and whether virtual layout checks can run.
  // Defaults can read presumed positions in other groups, so the source tables are also unit
  // facts when present (#327).
  Fp128 unit_facts() {
    Hasher h;
    h.uint(std::uint8_t(x_->says_virtual));
    auto str = [&](std::string_view s) { h.uint(s.size()).bytes(s); };
    for (std::uint32_t k = 0; k < items_->items.size(); ++k)
      if (items_->items[k].kind == items::ItemKind::namespace_def) {
        h.fp(id(k));
        str(x_->inner_of[k]);
      }
    for (const auto& d : x_->directives) {
      h.fp(id(d.item));
      str(d.at);
      h.uint(std::uint8_t(d.alias.has_value()));
    }
    for (const auto& [path, children] : x_->inline_namespaces) {
      str(path);
      for (const auto& child : children) {
        str(child.path);
        h.fp(id(child.item));
      }
    }
    for (std::uint32_t k : x_->specializations) h.fp(id(k));
    if (!r_->presumed_lines.empty()) {
      h.uint(r_->presumed_lines.size());
      for (auto line : r_->presumed_lines) h.uint(line);
    }
    if (!r_->presumed_sites.empty()) {
      h.uint(r_->presumed_files.size());
      for (const auto& name : r_->presumed_files) str(name);
      h.uint(r_->presumed_sites.size());
      for (auto site : r_->presumed_sites) h.uint(site.file).uint(site.column);
    }
    return h.finish();
  }

  const parse::Program::Index* x_;
  const items::Items* items_;
  const pp::Region* r_;
  Fp128 unit_;
  bool indexed_ = false, unique_ = true;
  std::map<Fp128, std::uint32_t> by_id_;
  std::mutex contents_mutex_;
  std::map<std::uint32_t, Fp128> contents_;
};

struct ResolvedSourceImport {
  std::string name;
  const std::vector<parse::Program::ModuleExport>* exports;
  std::string artifact_path{};
  std::string error{};
  std::optional<Fp128> fingerprint{};
  std::vector<std::string> dependency_paths{};
};

engine::query_task<ResolvedSourceImport> artifact_import(
    engine::Ctx& cx, ast::SeqId<ast::NameId> mappings, const ModuleResolution& providers, std::size_t source_count,
    std::size_t provider, pp::FileId importer, const pp::Config& config, bool implicit) {
  auto& in = *universe().in;
  const auto artifacts = in.seqs.elements(mappings);
  const auto& source = cx.fetch<pp::SourceOf>(importer);
  const auto target = in.names.intern(ast::format_target_spec(config.target_spec()));
  const auto key_for = [&](std::size_t unit, bool implicit_edge) {
    const auto index = (unit - source_count) * 2;
    const auto path = in.names.spelling(artifacts[index + 1]);
    return std::pair{path, ArtifactExportKey{artifacts[index], pp::path_id(path), target, config.compatibility,
        world_id(*config.target), config.exceptions_enabled, config.rtti_enabled, pp::is_generated_path(source, path),
        implicit_edge}};
  };
  const auto [path, key] = key_for(provider, implicit);
  const auto& root = co_await cx.fetch<ModuleArtifactExports>(key);
  ResolvedSourceImport result{std::string(in.names.spelling(key.module)), nullptr, std::string(path), root.error};
  if (!root.exports) co_return result;
  result.exports = &*root.exports;
  result.fingerprint = root.fingerprint;
  if (root.dependencies.empty()) co_return result;

  struct Frame {
    std::string_view name;
    const ModuleArtifactExports::Value* artifact;
    std::size_t next = 0;
  };
  std::vector<Frame> stack{{result.name, &root}};
  std::set<std::string_view> active{result.name};
  std::map<std::string_view, Fp128> complete;
  const auto fail = [&](std::string error) {
    result.exports = nullptr;
    result.error = std::move(error);
    return std::move(result);
  };
  const auto fingerprint_matches = [&](const ModuleArtifactDependency& expected, Fp128 actual) {
    return config.compatibility == ast::Compatibility::clang || expected.declaration_fingerprint == actual;
  };

  while (!stack.empty()) {
    auto& frame = stack.back();
    if (frame.next == frame.artifact->dependencies.size()) {
      complete.emplace(frame.name, *frame.artifact->fingerprint);
      active.erase(frame.name);
      stack.pop_back();
      continue;
    }
    const auto& dependency = frame.artifact->dependencies[frame.next++];
    if (active.contains(dependency.module))
      co_return fail(std::format("compiled module dependency '{}' forms a cyclic interface dependency", dependency.module));
    if (const auto done = complete.find(dependency.module); done != complete.end()) {
      if (!fingerprint_matches(dependency, done->second))
        co_return fail(std::format("compiled module dependency '{}' has a different declaration fingerprint", dependency.module));
      continue;
    }
    const auto choice = providers.declarations.find(dependency.module);
    if (choice == providers.declarations.end())
      co_return fail(std::format("no configured compiled module dependency '{}'", dependency.module));
    if (choice->second.size() != 1)
      co_return fail(std::format("ambiguous configured providers for module '{}'", dependency.module));
    const auto unit = choice->second.front().unit;
    if (unit < source_count)
      co_return fail(std::format("module dependency '{}' requires a compiled interface", dependency.module));
    const auto [dependency_path, dependency_key] = key_for(unit, false);
    const auto& loaded = co_await cx.fetch<ModuleArtifactExports>(dependency_key);
    if (!loaded.exports)
      co_return fail(std::format("compiled module dependency '{}': {}: {}", dependency.module, dependency_path, loaded.error));
    if (!fingerprint_matches(dependency, *loaded.fingerprint))
      co_return fail(std::format("compiled module dependency '{}' has a different declaration fingerprint", dependency.module));
    result.dependency_paths.emplace_back(dependency_path);
    active.insert(dependency.module);
    stack.push_back({dependency.module, &loaded});
  }
  co_return result;
}

std::optional<ast::NameId> accept_imported_namespaces(
    const std::vector<parse::Program::ModuleExport>& exports, const parse::Program::Index& index,
    std::uint32_t item, sema::World& world, std::map<std::string, bool>& known) {
  std::map<std::string, bool> incoming;
  for (const auto& entry : exports) {
    if (entry.declaration.kind != ast::DeclKind::namespace_) continue;
    const std::string name(world.ins.names.spelling(entry.name));
    const std::string path = entry.scope.empty() ? name : entry.scope + "::" + name;
    const auto [same_import, inserted] = incoming.try_emplace(path, entry.inline_namespace);
    const auto prior_import = known.find(path);
    if (!inserted && same_import->second != entry.inline_namespace)
      return world.ins.names.intern(path);
    if (prior_import != known.end()) {
      if (prior_import->second != entry.inline_namespace) return world.ins.names.intern(path);
      continue;
    }
    if (const auto first = index.first_definitions.find(path);
        first != index.first_definitions.end() && first->second < item) {
      const auto children = index.inline_namespaces.find(entry.scope);
      const bool was_inline = children != index.inline_namespaces.end() &&
          std::ranges::any_of(children->second, [&](const auto& child) {
            return child.item < item && child.path == path;
          });
      if (was_inline != entry.inline_namespace) return world.ins.names.intern(path);
    }
  }
  known.merge(incoming);
  return std::nullopt;
}

using NamedImportEdges = std::set<std::pair<ModuleDirectiveKind, std::string>>;

engine::query_task<NamedImportEdges> cyclic_named_imports(engine::Ctx& cx, const ModuleInputs& sources,
                                                         pp::FileId importer) {
  const auto& providers = co_await cx.fetch<ModuleProviders>(sources);
  if (providers.cycles.empty()) co_return NamedImportEdges{};
  const auto& graph = co_await cx.fetch<ModuleGraph>(sources);
  const auto units = universe().in->seqs.elements(sources.sources);
  NamedImportEdges result;
  for (const auto& edge : providers.imports) {
    const auto [unit, directive] = edge.importer;
    if (edge.implicit || edge.providers.size() != 1 ||
        cx.fetch<TuSourceIn>(TuId{units[unit]}).file != std::to_underlying(importer))
      continue;
    const auto& dependency = graph[unit].directives[directive];
    if (dependency.second.contains(':')) continue;
    const auto canonical_unit = graph[unit].same_unit_as.value_or(unit);
    const auto provider = edge.providers.front().unit;
    if (std::ranges::any_of(providers.cycles, [&](const auto& component) {
          return std::ranges::binary_search(component, canonical_unit) &&
                 std::ranges::binary_search(component, provider);
        }))
      result.insert(dependency);
  }
  co_return result;
}

engine::query_task<std::vector<ResolvedSourceImport>> source_imports(engine::Ctx& cx, const ModuleInputs& sources,
                                                                   pp::FileId importer, const pp::Config& config,
                                                                   bool implicit, bool primary) {
  const auto units = universe().in->seqs.elements(sources.sources);
  const auto& graph = co_await cx.fetch<ModuleGraph>(sources);
  const auto& providers = co_await cx.fetch<ModuleProviders>(sources);
  const auto& configured = co_await cx.fetch<ConfiguredModuleUnits>(sources);
  std::set<std::size_t> cyclic;
  for (const auto& component : providers.cycles) cyclic.insert(component.begin(), component.end());
  std::vector<ResolvedSourceImport> resolved;
  std::set<std::string_view> seen;
  for (const auto& edge : providers.imports) {
    const auto [unit, directive] = edge.importer;
    if (cx.fetch<TuSourceIn>(TuId{units[unit]}).file != std::to_underlying(importer)) continue;
    const auto& [kind, name] = graph[unit].directives[directive];
    const bool written = kind == ModuleDirectiveKind::import || (primary && kind == ModuleDirectiveKind::exported_import);
    if (edge.implicit != implicit || (!implicit && !written) ||
        name.contains(':') || !seen.insert(name).second) continue;
    if (edge.providers.size() != 1) {
      if (std::ranges::any_of(edge.providers, [&](const ModuleProviderSite& site) { return site.unit >= units.size(); }))
        resolved.push_back({name, nullptr, {}, std::format("ambiguous configured providers for module '{}'", name)});
      continue;
    }
    const auto provider = edge.providers.front().unit;
    if (provider >= units.size()) {
      if (kind == ModuleDirectiveKind::exported_import) continue;
      resolved.push_back(co_await artifact_import(cx, sources.artifacts, providers, units.size(), provider, importer,
                                                  config, implicit));
      continue;
    }
    const auto& provider_graph = graph[provider];
    // Only configured primary interfaces and primary-to-primary edges are supported here.
    // Never ask a provider in a cyclic component for its semantic interface.
    if (!provider_graph.complete || provider_graph.directives.empty() || cyclic.contains(provider) ||
        provider_graph.directives.front().first != ModuleDirectiveKind::interface_unit ||
        !std::ranges::all_of(provider_graph.directives | std::views::drop(1), [](const auto& directive) {
          const auto& [kind, name] = directive;
          return !name.contains(':') &&
                 (kind == ModuleDirectiveKind::import || kind == ModuleDirectiveKind::exported_import);
        }))
      continue;
    const TuId id = configured[provider];
    const auto& provider_config = cx.fetch<pp::SourceOf>(tu_file(cx, id)).config;
    if (provider_config.target->triple != config.target->triple || provider_config.compatibility != config.compatibility)
      continue;
    if (implicit) {
      const auto& bindings = co_await cx.fetch<PrimaryModuleBindings>(id);
      if (bindings) resolved.push_back({name, &*bindings});
    } else {
      const auto& exports = co_await cx.fetch<PrimaryModuleExports>(id);
      if (exports) {
        // The written import consumes the same declaration projection as an artifact.
        const auto& interface = co_await cx.fetch<CompiledModuleInterface>(id);
        std::optional<Fp128> fingerprint;
        if (interface) fingerprint = module_declaration_fingerprint(interface->declarations);
        resolved.push_back({name, &*exports, {}, {}, fingerprint});
      }
    }
  }
  co_return resolved;
}

namespace {

// Keep each optional layout vector dense in field order when used.
void publish_field_layout(ClassShape& shape, const auto& fields) {
  if (std::ranges::any_of(fields, [](const sema::FieldRec& field) { return field.bit_width != 0; }))
    for (const sema::FieldRec& field : fields) shape.bit_widths.push_back(field.bit_width);
  if (std::ranges::any_of(fields, [](const sema::FieldRec& f) { return f.explicit_alignment != 0; }))
    for (const sema::FieldRec& f : fields) shape.field_alignments.push_back(f.explicit_alignment);
}

SemaResult analyze_c23_unit(sema::World& world, const pp::Source& source, const pp::Region& region,
                            const items::Items& items, pp::FileId file, std::string_view name) {
  SemaResult out;
  out.unit.name = name;
  ast::Interners& in = world.ins;
  const Fp128 owner = fingerprint(file);
  const auto unit_item = in.items.add<ast::ItemId>(owner);
  const auto item_at = [&](std::uint32_t tok) -> const items::Item* {
    const auto end = std::ranges::upper_bound(items.top, tok, {}, [&](std::uint32_t i) { return items.items[i].begin; });
    if (end == items.top.begin()) return nullptr;
    const auto& item = items.items[*std::prev(end)];
    return tok < item.end ? &item : nullptr;
  };
  const auto item_id = [&](const items::Item& item) { return in.items.add<ast::ItemId>(item.id); };
  // N3096 §6.2.2/3. Internal linkage belongs to the TU, even for
  // declarations from a shared header. Attribute edits can change
  // the source item without changing the entity (#3645). Publication
  // below records the actual location for this revision.
  const auto bind_file = [&](sema::EntityKind kind, ast::NameId spelling, ast::QualType type, ast::Linkage linkage) {
    return world.entities.entity({.kind = kind, .name = spelling, .type = type,
                                  .lang = ast::LangLinkage::c, .linkage = linkage,
                                  .first = {unit_item, ast::DeclOrd{}}});
  };
  const auto bind = [&](ast::NameId spelling, const c23::FunctionDeclarationGroup& group) {
    return bind_file(sema::EntityKind::function, spelling, world.types.canonical(group.first.type), group.linkage);
  };
  const auto bind_object = [&](ast::NameId spelling, ast::QualType type, ast::Linkage linkage) {
    return bind_file(sema::EntityKind::variable, spelling, type, linkage);
  };
  const auto error = [&](std::uint32_t token, std::string_view text,
                         std::optional<ast::Loc> previous = std::nullopt,
                         std::string_view note = "previous declaration is here") {
    SemaMessage message{true, std::string(text), token};
    message.details.code = "c23.semantic";
    if (previous) {
      if (const auto* item = item_at(previous->offset)) {
        const engine::Loc at{std::to_underlying(item_id(*item)), previous->offset - item->begin};
        message.details.notes.push_back({std::string(note), engine::DiagnosticRange{at, 1}});
      }
    }
    out.messages.push_back(std::move(message));
  };
  if (region.first_visibility_pragma || region.has_clang_attribute_pragma || !region.possibly_packed.empty()) {
    error(region.first_visibility_pragma.value_or(0), "unsupported pragma in C translation unit");
    return out;
  }
  std::pmr::monotonic_buffer_resource arena;
  const bool hosted = !source.config.freestanding;
  const auto bind_entity = [&](sema::EntityRec record) {
    return world.entities.entity(std::move(record));
  };
  const auto warn = [&](std::uint32_t token, lex::Warning warning, std::string_view text) {
    SemaMessage message{false, std::string(text), token, warning};
    message.details.code = "c23.semantic";
    out.messages.push_back(std::move(message));
  };
  auto analyzed = c23::analyze_translation_unit(in, world.target, source.config.compatibility, owner,
      unit_item, region, &arena, c23::BindFileFunction(bind), hosted, c23::BindFileIntObject(bind_object),
      c23::BindEntity(bind_entity), warn, world.builtin_va_list());
  if (!analyzed) {
    const auto& problem = analyzed.error();
    const auto* declaration = std::get_if<c23::FunctionDeclarationError>(&problem.failure);
    const auto* body = std::get_if<c23::IntReturnBodyError>(&problem.failure);
    const auto* reason = body ? std::get_if<c23::IntReturnBodyProblem>(&body->problem) : nullptr;
    if (reason && *reason == c23::IntReturnBodyProblem::duplicate_label)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "previous label is here");
    else if (reason && *reason == c23::IntReturnBodyProblem::duplicate_case)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "previous case label is here");
    else if (declaration && declaration->problem == c23::FunctionDeclarationProblem::conflicting_gnu_purity)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "earlier GNU function attribute is here");
    else if (declaration && declaration->problem == c23::FunctionDeclarationProblem::conflicting_asm_label)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "earlier C function asm label is here");
    else if (declaration && declaration->problem == c23::FunctionDeclarationProblem::asm_label_after_use)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "earlier C function use or definition is here");
    else if (declaration && declaration->problem == c23::FunctionDeclarationProblem::unsupported_enum_prototype_after_use)
      error(problem.at.offset, c23::describe(problem.failure), problem.previous, "earlier C function use is here");
    else
      error(problem.at.offset, c23::describe(problem.failure), problem.previous);
    return out;
  }
  out.static_assertions = std::move(analyzed->static_assertions);
  out.assertion_enumerators = std::move(analyzed->assertion_enumerators);
  out.member_bound_enumerators = std::move(analyzed->member_bound_enumerators);
  out.body_enumerators = std::move(analyzed->body_enumerators);
  out.record_type_uses = std::move(analyzed->record_type_uses);
  out.enum_tag_uses = std::move(analyzed->enum_tag_uses);
  out.layout_references = std::move(analyzed->layout_references);
  out.local_struct_tags = std::move(analyzed->local_struct_tags);
  for (const auto& [owner_name, array] : analyzed->prototype_arrays)
    out.prototype_arrays.push_back({owner_name, array.open, array.close, array.bound_token, array.bound_parameter});
  for (const auto& reference : analyzed->function_member_typedefs)
    out.function_member_typedefs.push_back({reference.use_token, reference.declaration_token});
  // N3096 §§6.2.3, 6.7.6.3. Canonical signatures cannot recover
  // which redeclaration used the tag instead of a typedef.
  for (const auto& tag : analyzed->result_struct_tags)
    out.result_struct_tags.push_back({tag.use_token, tag.declaration_token});
  for (const auto& tag : analyzed->parameter_struct_tags)
    out.parameter_struct_tags.push_back({tag.use_token, tag.declaration_token});
  for (const auto& reference : analyzed->record_parameter_typedefs)
    out.record_parameter_typedefs.push_back({reference.use_token, reference.declaration_token});
  for (const auto& reference : analyzed->callback_parameter_typedefs)
    out.callback_parameter_typedefs.push_back({reference.use_token, reference.declaration_token});
  for (const auto& reference : analyzed->local_record_typedefs)
    out.local_record_typedefs.push_back({reference.use_token, reference.declaration_token});
  const auto anchor = [&](std::uint32_t token) -> std::optional<ast::Loc> {
    if (const auto* item = item_at(token)) return ast::Loc{item_id(*item), token - item->begin};
    error(token, "C declaration could not be mapped to its source item");
    return std::nullopt;
  };
  const auto declare_at = [&](EntityId entity, std::uint32_t token) {
    const auto at = anchor(token);
    if (at) out.declared.emplace_back(entity, *at);
    return at.has_value();
  };
  // Publish types at their source positions among objects and functions.
  // Fields and layout belong to this revision, not the nominal entity.
  auto alias = analyzed->standalone_aliases.begin();
  auto record = analyzed->records.begin();
  // The first declaration owns the shape, even if a fixed enum body
  // follows intervening declarations. Merge those bodies in token order
  // so a later definition cannot move enumerators ahead of other items.
  std::vector<std::pair<std::uint32_t, const c23::FileScopeEnum*>> definitions;
  for (const auto& entry : analyzed->enums)
    if (entry.definition_token) definitions.emplace_back(*entry.definition_token, &entry);
  std::ranges::sort(definitions, {}, [](const auto& body) { return body.first; });
  auto next_body = definitions.begin();
  const auto publish_members = [&](const c23::FileScopeEnum& entry) {
    for (std::size_t index = 0; index < entry.sources.size(); ++index) {
      const auto& site = entry.sources[index];
      if (!declare_at(entry.record.enumerators[index].entity, site.token)) return false;
      if (entry.record.fixed)
        out.fixed_enumerators.push_back({*entry.tag_token, *entry.definition_token, site.token, site.type,
                                         site.value, site.initializer});
    }
    return true;
  };
  const auto publish_bodies_before = [&](std::uint32_t end) {
    while (next_body != definitions.end() && next_body->first < end) {
      if (!publish_members(*next_body->second)) return false;
      ++next_body;
    }
    return true;
  };
  auto enumeration = analyzed->enums.begin();
  const auto publish_enums_before = [&](std::uint32_t end) {
    while (enumeration != analyzed->enums.end() && enumeration->enum_token < end) {
      if (!publish_bodies_before(enumeration->enum_token)) return false;
      const auto entity = in.types.get<ast::TEnum>(enumeration->type).entity;
      if (!declare_at(entity, enumeration->tag_token.value_or(enumeration->enum_token))) return false;
      if (!enumeration->definition_token && !publish_members(*enumeration)) return false;
      out.shapes.enums.push_back({entity, *enumeration->record.underlying});
      out.enum_definition_tokens.push_back(enumeration->enum_token);
      ++enumeration;
    }
    return publish_bodies_before(end);
  };
  const auto publish_aliases_before = [&](std::uint32_t end) {
    while (alias != analyzed->standalone_aliases.end() && alias->first_token < end) {
      if (!publish_enums_before(alias->first_token)) return false;
      if (!declare_at(alias->entity, alias->first_token)) return false;
      ++alias;
    }
    return publish_enums_before(end);
  };
  // Anchor each inline definition before its declarator, and publish
  // its complete shape before the enclosing by-value field needs it.
  const auto publish_record = [&](this auto&& publish, const c23::FileScopeRecord& definition) -> bool {
    ClassShape shape;
    shape.entity = in.types.get<ast::TClass>(definition.type).entity;
    shape.union_ = definition.union_;
    shape.unnamed_bit_fields = definition.unnamed_bit_fields;
    publish_field_layout(shape, definition.members);
    if (definition.declaration_token && !declare_at(shape.entity, *definition.declaration_token)) return false;
    for (const auto& member : definition.members) {
      if (const auto& tag = member.introduced_tag; tag && !declare_at(tag->entity, tag->token)) return false;
      if (member.inline_record && !publish(definition.inline_records[*member.inline_record])) return false;
      if (!declare_at(member.entity, member.name_token)) return false;
      shape.fields.push_back(member.type);
      shape.field_names.push_back(member.name);
    }
    if (definition.alias != ast::EntityId::none && !declare_at(definition.alias, definition.alias_token)) return false;
    if (!definition.members.empty()) out.shapes.classes.push_back(std::move(shape));
    return true;
  };
  const auto publish_types_before = [&](std::uint32_t end) {
    while (record != analyzed->records.end() && record->struct_token < end) {
      if (!publish_aliases_before(record->struct_token)) return false;
      if (!publish_record(*record)) return false;
      ++record;
    }
    return publish_aliases_before(end);
  };
  std::vector<std::pair<std::uint32_t, Variable>> object_definitions;
  // A raw external asm label may use punctuation unavailable to a
  // C identifier. Keep generated private names distinct on both ABIs.
  std::set<std::string> reserved_labels;
  for (const auto& fn : analyzed->functions)
    if (fn.written_asm_label) reserved_labels.emplace(in.names.spelling(fn.written_asm_label->spelling));
  const auto publish_int_object = [&](const c23::FileScopeIntObject& object) {
    if (!publish_types_before(object.first_token)) return false;
    // An explicit initializer overrides end-of-TU zero initialization.
    const auto definition_token = object.initializer ? std::optional{object.initializer->definition_token}
                                                     : object.first_tentative;
    // Hosted startup calls a function named main (N3096 §5.1.2.2.1/1).
    const auto spelling = in.names.spelling(object.name);
    if (definition_token && spelling == "main" && hosted) {
      error(*definition_token, "unsupported hosted C object definition of 'main'; startup requires a function");
      return false;
    }
    const auto first = anchor(object.first_token);
    if (!first) return false;
    const auto entity = object.entity;
    // Variable identity excludes type. Use this TU's current type for
    // both its declaration and the defining storage.
    const auto type = in.canonical(object.type);
    out.declared.emplace_back(entity, *first);
    // An unnamed file-scope literal has no language linkage. Only its
    // backing storage needs a private native symbol.
    const bool unnamed = object.linkage == ast::Linkage::none;
    std::string symbol(spelling);
    if (unnamed) {
      while (reserved_labels.contains(symbol) || reserved_labels.contains("_" + symbol))
        symbol += '.';
    }
    out.unit.entities.push_back({.id = entity, .name = std::move(symbol), .type = type,
                                 .lang = ast::LangLinkage::c,
                                 .linkage = unnamed ? ast::Linkage::internal : object.linkage, .at = *first});
    if (definition_token) {
      const auto definition = anchor(*definition_token);
      if (!definition) return false;
      const auto init = object.initializer ? object.initializer->value : ast::ConstId::none;
      object_definitions.emplace_back(*definition_token,
                                      Variable{.entity = entity, .type = type, .init = init, .at = *definition,
                                               .align = object.alignment ? object.alignment->bytes : 0});
    }
    return true;
  };
  std::map<EntityId, std::size_t> declared;
  auto object = analyzed->objects.begin();
  for (const auto& function : analyzed->functions) {
    while (object != analyzed->objects.end() && object->first_token < function.begin)
      if (!publish_int_object(*object++)) return out;
    if (!publish_types_before(function.begin)) return out;
    const auto& declaration = function.declaration;
    const auto* item = item_at(function.begin);
    // N3096 §6.7. A prototype can share its item with other
    // declarators. A definition still occupies the entire item.
    if (!item || item->end < function.end ||
        (function.definition && (item->begin != function.begin || item->end != function.end))) {
      error(function.begin, "C declaration could not be mapped to its source item");
      return out;
    }
    const auto id = item_id(*item);
    const auto spelling = in.names.spelling(function.name);
    if (!function.gnu_const_tokens.empty() || !function.gnu_pure_tokens.empty() ||
        !function.gnu_warn_unused_result_tokens.empty() || !function.gnu_noreturn_tokens.empty() ||
        !function.gnu_malloc_tokens.empty() || !function.gnu_formats.empty()) {
      // Include neighboring suffix attributes in their written order.
      auto& sites = out.prototype_attributes;
      const auto first = sites.size();
      for (const auto* tokens : {&function.gnu_const_tokens, &function.gnu_pure_tokens,
                                 &function.gnu_warn_unused_result_tokens, &function.gnu_nothrow_tokens,
                                 &function.gnu_noreturn_tokens, &function.gnu_nonnull_tokens, &function.gnu_malloc_tokens})
        for (const auto token : *tokens) sites.push_back({function.name, token});
      for (const auto& format : function.gnu_formats)
        sites.push_back({function.name, format.attribute_token,
            PrototypeAttributeSite::Format{format.selector_token, format.string_index_token,
                format.first_to_check_token, format.string_index, format.first_to_check}});
      std::ranges::sort(std::span(sites).subspan(first), {}, &PrototypeAttributeSite::token);
    }
    if (const auto& alias = function.return_enum_typedef;
        alias && (out.enum_result_typedefs.empty() || out.enum_result_typedefs.back().use != alias->use_token))
      out.enum_result_typedefs.push_back({alias->use_token, alias->declaration_token});
    if (const auto& alias = function.return_record_typedef;
        alias &&
        (out.record_result_typedefs.empty() || out.record_result_typedefs.back().use != alias->use_token))
      out.record_result_typedefs.push_back({alias->use_token, alias->declaration_token});
    const auto [position, fresh] = declared.emplace(declaration.entity, out.unit.entities.size());
    if (fresh) {
      const ast::Loc at{id, function.group.first.at.offset - item->begin};
      out.declared.emplace_back(declaration.entity, at);
      out.unit.entities.push_back({.id = declaration.entity, .name = std::string(spelling), .type = declaration.type,
                                   .is_function = true, .lang = ast::LangLinkage::c, .linkage = declaration.linkage, .at = at});
    }
    if (function.written_asm_label && function.written_asm_label == function.group.asm_label) {
      // A compatible redeclaration can supply the first label before use.
      const auto& label = *function.written_asm_label;
      auto& symbol = out.unit.entities[position->second];
      symbol.asm_label = in.names.spelling(label.spelling);
      symbol.asm_label_at = ast::Loc{id, label.at.offset - item->begin};
      out.unit.has_raw_linkage_names = true;
    }
    if (function.enum_prototype_group) {
      // Preserve every written type and publish the final composite
      // independently of the stable linkage identity.
      const auto& visible = function.group.visible;
      out.unit.entities[position->second].type = visible.type;
      out.enum_prototype_types.push_back({function.name, visible.at.offset, declaration.type, visible.type});
      for (const auto& parameter : function.written_parameters)
        if (const auto& alias = parameter.enum_typedef)
          out.enum_parameter_typedefs.push_back({alias->use_token, alias->declaration_token});
    }
    if (!function.definition) continue;
    const auto& definition = *function.definition;
    const auto offset = definition.begin - item->begin;
    if (spelling == "main" && declaration.linkage == ast::Linkage::external) {
      const auto type = in.types.get<ast::TFunction>(in.canonical(declaration.type));
      if (!c23::supported_main_signature(in, type, hosted)) {
        error(function.group.definition->at.offset, hosted
            ? "hosted C entry requires 'int main(void)' or 'int main(int, char **)'"
            : "unsupported C entry signature; use 'int main(void)'");
        return out;
      }
      out.unit.main = declaration.entity;
    } else if (spelling == "main" && hosted) {
      error(function.group.definition->at.offset, "hosted C 'main' must have external linkage");
      return out;
    }
    out.bodies.push_back({id, offset, definition.body.tree});
    out.unit.functions.push_back({declaration.entity, declaration, definition.body, id, offset});
    // N3096 §§6.2.1, 6.7.6.3. Parameter slots lead the local table.
    // Use the definition's spelling, even after a differently named
    // prototype. A shadowing object has a different slot.
    const auto& parameters = function.written_parameters;
    const auto callback = [&](const auto& parameter) {
      const auto type = in.canonical(parameter.object_type);
      return parameter.name && ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type));
    };
    if (std::ranges::any_of(parameters, callback)) {
      const auto visit = [&](this auto&& self, const ast::Red& node) -> void {
        if (node.is<ast::LocalRef>()) {
          const auto slot = node.get<ast::LocalRef>().local;
          if (slot < parameters.size() && callback(parameters[slot]))
            out.callback_parameters.push_back({node.offset(), *parameters[slot].name});
          return;
        }
        node.for_each_child(self);
      };
      visit(ast::Red(in.ast, definition.body.tree, definition.begin));
    }
    for (const auto& [index, token] : definition.static_locals) {
      if (!publish_types_before(token)) return out;
      const auto slot = in.seqs.at(definition.body.locals, index);
      const auto storage = in.ast.get<ast::StaticVar>(slot.decl);
      const ast::Loc at{id, token - item->begin};
      publish_static_local_storage(world, out.unit, declaration.entity, slot, storage, at);
      out.declared.emplace_back(slot.entity, at);
    }
  }
  for (; object != analyzed->objects.end(); ++object)
    if (!publish_int_object(*object)) return out;
  if (!publish_types_before(region.tokens.size())) return out;
  // A declaration-only extern does not set native definition order.
  std::ranges::sort(object_definitions, {}, &std::pair<std::uint32_t, Variable>::first);
  out.unit.variables.reserve(out.unit.variables.size() + object_definitions.size());
  for (auto& definition : object_definitions) out.unit.variables.push_back(std::move(definition.second));
  return out;
}

}  // namespace

engine::query_task<SemaResult> TuSema::run(engine::Ctx& cx, TuId tu) {
  const TuSource& src = cx.fetch<TuSourceIn>(tu);
  contract_assert(src.file.has_value());  // a unit given as definitions has no front end
  const pp::FileId file{*src.file};
  const pp::Source& unit_source = cx.fetch<pp::SourceOf>(file);
  sema::World& world = *universe().world_for(*unit_source.config.target);
  const pp::Region& region = co_await cx.fetch<PpTokens>(file);
  const items::Items& items = co_await cx.fetch<items::RegionItems>(file);
  SemaResult out;
  // Whether the lexer or preprocessor reported an error, not where: `TuFront` places them.
  out.lex_errors = co_await cx.fetch<LexErrors>(file);
  if (lex::source_language(unit_source.config.standard) == lex::SourceLanguage::c) {
    if (out.lex_errors) co_return out;
    // Nested conditional expressions can report the inner operator first.
    auto analyzed = analyze_c23_unit(world, unit_source, region, items, file, src.name);
    std::ranges::stable_sort(analyzed.messages, {}, &SemaMessage::token);
    co_return analyzed;
  }
  const bool target_is_linux = unit_source.config.target->triple == ast::x86_64_linux.triple;
  // What one Program says of the items [first, end): where each entity is first declared and the
  // bodies, for an editor's position requests (#170), whether or not the unit has errors; only what
  // the analysis reached, which analysing more would change (its diagnostics). Then its messages,
  // each once, and its classes' and enumerations' shapes, each once.
  std::set<std::uint32_t> declared_seen;
  std::set<EntityId> shaped, enumerated;
  const auto index = parse::Program::make_index(world, region, items);
  const bool implicit = index->module_declaration != items::none && !index->interface_unit &&
                        index->module_partition.empty();
  const bool ordinary = index->module_declaration == items::none && index->global_fragment == items::none;
  const bool primary = index->interface_unit && index->module_partition.empty();
  std::vector<parse::Program::SourceImport> imports;
  std::vector<std::span<const parse::Program::ModuleExport>> reexports;
  std::vector<SourceModuleInitializer> initializers;
  if (src.module_inputs) {
    const auto cyclic = co_await cyclic_named_imports(cx, *src.module_inputs, file);
    std::vector<ResolvedSourceImport> resolved;
    if (implicit || ordinary || primary)
      resolved = co_await source_imports(cx, *src.module_inputs, file, unit_source.config, implicit, primary);
    std::set<std::string> seen;
    std::map<std::string, bool> imported_namespaces;
    for (const auto k : items.top) {
      if (items.items[k].kind != items::ItemKind::module_directive) continue;
      const auto directive = items::module_directive(region, items.items[k].declaration_begin());
      if (!directive) continue;
      if (directive->kind == items::ModuleDirectiveKind::import) {
        const auto kind = directive->exported ? ModuleDirectiveKind::exported_import : ModuleDirectiveKind::import;
        if (cyclic.contains({kind, directive->name})) {
          imports.push_back({k, {}, true});
          continue;
        }
      }
      if ((!primary && directive->exported) ||
          (primary && (k <= index->module_declaration || k > index->first_non_import ||
                       directive->name == index->module_name)) ||
          (implicit ? k != index->module_declaration : directive->kind != items::ModuleDirectiveKind::import))
        continue;
      const auto found = std::ranges::find(resolved, directive->name, &ResolvedSourceImport::name);
      if (found == resolved.end()) continue;
      if (directive->exported && !found->artifact_path.empty()) continue;
      const bool first = seen.insert(directive->name).second;
      if (first && found->exports) {
        if (auto conflict = accept_imported_namespaces(*found->exports, *index, k, world, imported_namespaces)) {
          imports.push_back({k, {}, false, conflict});
          continue;
        }
        imports.push_back({k, *found->exports});
        initializers.push_back({directive->name, index->ids[k]});
        if (!found->artifact_path.empty()) {
          out.module_dependencies.push_back(found->artifact_path);
          out.module_dependencies.append_range(found->dependency_paths);
        }
        if (found->fingerprint) {
          out.module_requirements.push_back({directive->name, *found->fingerprint, false});
          if (primary && !found->artifact_path.empty())
            out.primary_module_artifact_imports.push_back({found->name, *found->fingerprint});
        }
      } else {
        imports.push_back({k, {}});
        if (first)
          out.messages.push_back({true, found->artifact_path.empty() ? found->error
                                  : std::format("{}: {}", found->artifact_path, found->error),
                                  items.items[k].declaration_begin()});
      }
      // An export can follow an ordinary import of the same interface. Its bindings
      // are already visible here, and become visible to our importers at the export.
      if (directive->exported && found->exports) reexports.emplace_back(*found->exports);
    }
  }
  if (primary) {
    out.primary_module_exports.emplace();
    out.primary_module_bindings.emplace();
  }
  // Classes whose layout keeps the unit's virtual tables from being emitted, applied to the unit
  // once it is made.
  auto collect = [&](parse::Program& program, std::uint32_t first, std::uint32_t end, const std::set<EntityId>& uncertain) {
    GroupResult r;
    std::set<EntityId> declared_here;
    for (std::uint32_t k = first; k < end; ++k) {
      const items::Item& it = items.items[k];
      const ast::ItemSema* analysed = program.analysed_item(k);
      if (!analysed) continue;
      const bool primary_purview = index->module_partition.empty() && program.is_module_interface(k);
      const bool module_export = primary_purview && program.exported(k);
      const ast::ItemSema& is = *analysed;
      const std::vector<ast::DeclSema> decls = world.ins.seqs.elements(is.decls);
      const bool interface_scope = primary_purview && !program.in_class(k) && it.local_owner == items::none &&
                                   !parse::Program::unnamed(program.ns_of(k));
      // Using-directives and using-declarations publish their bindings through
      // the program, with no directly declared entity in the item.
      if (it.kind == items::ItemKind::declaration) {
        const bool has_declaration = std::ranges::any_of(decls, [](const ast::DeclSema& d) { return d.entity != EntityId::none; });
        if (module_export && !has_declaration) r.unsupported_export = true;
        if (interface_scope &&
            ((!has_declaration && region.tokens[it.declaration_begin()].kind != lex::Tk::kw_static_assert) ||
             std::ranges::any_of(it.names, [](const auto& name) { return name.flags & items::name_flag::unknown; })))
          r.unsupported_implicit_artifact_binding = true;
      }
      std::vector<std::uint32_t> at(decls.size(), 0);
      if (is.tree != ast::NodeId::none && world.ins.ast.is<ast::DeclGroup>(is.tree))
        for (ast::Child c : world.ins.ast.children(world.ins.ast.get<ast::DeclGroup>(is.tree).declarators)) {
          auto dr = world.ins.ast.get<ast::Declarator>(c.id);
          if (dr.decl < decls.size()) at[dr.decl] = c.at;
        }
      for (std::size_t i = 0; i < decls.size(); ++i) {
        if (decls[i].entity != EntityId::none && declared_here.insert(decls[i].entity).second)
          r.declared.emplace_back(decls[i].entity, ast::Loc{program.id(k), at[i]});
        if (decls[i].kind == ast::DeclKind::type_alias && program.in_global_scope(k))
          if (const auto policy = policy_alias(world, decls[i].type))
            r.policy_aliases.push_back({*policy, {program.id(k), at[i]}});
        if (decls[i].entity == EntityId::none) continue;
        if (interface_scope && decls[i].linkage != ast::Linkage::internal) {
          if (decls[i].kind == ast::DeclKind::namespace_ && it.kind != items::ItemKind::namespace_def)
            r.unsupported_implicit_artifact_binding = true;  // a namespace alias has its own binding
          else
            r.primary_interface_bindings.insert(decls[i].entity);
        }
        if (primary_purview && decls[i].kind == ast::DeclKind::function) {
          if (!projectable_module_function(world, decls[i])) r.unprojectable_module_functions.insert(decls[i].entity);
          if (decls[i].flags & sema::decl_flag::definition) r.primary_function_definitions.insert(decls[i].entity);
          // A friend first declared in a class has no ordinary namespace binding.
          if (decls[i].linkage == ast::Linkage::module && !program.in_class(k) &&
              !collect_module_binding(program, k, decls[i], r.module_bindings))
            r.unsupported_module_binding = true;
        }
        if (module_export) collect_module_export(program, k, decls[i], r);
        for (const auto& annotation : world.ins.seqs.elements(decls[i].annotations)) {
          const ast::Loc location{program.id(k), annotation.offset};
          if (const auto policy = policy_alias(world, annotation.type); policy && policy->active)
            r.policy_aliases.push_back({*policy, location, annotation.width});
          else if (is_policy_annotation(world, annotation.type))
            r.policy_annotations.push_back({decls[i].entity, decls[i].type, annotation.type, annotation.value,
                                            location, annotation.width});
        }
      }
      if (const ast::BodySema* body = program.analysed_body(k); body && body->tree != ast::NodeId::none && it.has_body())
        r.bodies.push_back({program.id(k), it.decl_length(), body->tree});
    }
    for (const engine::Diagnostic& d : program.diagnostics(first, end)) {
      auto kind = sema::sema_diag_of(d.id);
      if (!kind) continue;
      const auto spell = [&](sema::Diag id, std::span<const engine::DiagArg> arguments) {
        std::vector<std::uint64_t> args;
        for (const engine::DiagArg& a : arguments) args.push_back(a.raw);
        return sema::render(id, args, [&](char how, std::uint64_t raw) { return program.spell(how, raw); });
      };
      const auto spec = sema::message_of(*kind);
      const auto [code, clause] = sema::diagnostic_reference(*kind, d.insertion.has_value());
      SemaDiagnosticDetails details{d.range, {}, d.insertion, std::string(code), std::string(clause)};
      for (const auto& note : d.notes) {
        const auto id = sema::sema_diag_of(note.id);
        if (!id) continue;
        if (note.help) details.help = spell(*id, note.args);
        else details.notes.push_back({spell(*id, note.args), note.range});
      }
      const auto identity = fingerprint(std::pair{d.specialization, fingerprint(details)});
      DemandSites demand_sites = DemandSites::none;
      if (!d.demand_sites.empty())
        demand_sites = d.specialization && program.has_direct_instantiation_site(*d.specialization)
            ? DemandSites::direct : DemandSites::ancestor;
      if (!d.demand_sites.empty() && details.clause.empty()) details.clause = "temp.inst";
      for (const auto& site : d.demand_sites)
        if (auto id = sema::sema_diag_of(site.id))
          details.notes.push_back({spell(*id, site.args), site.range});
      r.messages.push_back({spec.severity == lex::Severity::error, spell(*kind, d.args),
                            d.at, *kind == sema::Diag::instantiation_depth, spec.warning, std::move(details),
                            identity, demand_sites});
    }
    // The unit's own records of its classes and enumerations (#115).
    const sema::Classes& classes = program.classes();
    auto nontrivial_destructor = [&](this auto&& recurse, EntityId cls) -> bool {
      const auto* record = classes.find(cls);
      if (!record || record->destructor == EntityId::none || record->virtual_layout_unsupported) return false;
      using enum sema::CopyOperation;
      if (record->trivial_copyability.destructor != unknown)
        return record->trivial_copyability.destructor == eligible_nontrivial;
      if (auto member = std::ranges::find(record->members, record->destructor, &sema::MemberDeclRec::entity);
          member != record->members.end()) {
        // Defaulting the first declaration can still yield a trivial destructor ([dcl.fct.def.default]).
        auto first = program.member_decl(member->entity);
        return !member->is_deleted && first && !program.defaulted_body(program.index(first->item));
      }
      // A variant member does not make the union's own destructor nontrivial ([class.dtor]).
      if (record->union_) return false;
      // An implicit destructor is nontrivial when a direct base or by-value member's is nontrivial.
      return std::ranges::any_of(record->bases, [&](const auto& base) { return recurse(base.cls); }) ||
             std::ranges::any_of(record->fields, [&](const auto& field) {
               auto type = world.types.rec(field.type);
               while (type.kind == sema::TypeKind::array) type = world.types.rec(type.inner);
               return type.kind == sema::TypeKind::class_ && recurse(type.entity);
             });
    };
    std::set<EntityId> implicit_destructors;
    for (const auto& member : program.synthesized())
      if (member.kind == parse::Program::SpecialMember::destructor)
        implicit_destructors.insert(member.decl.entity);
    for (EntityId c : classes.classes()) {
      ClassShape& shape = r.classes.emplace_back(ClassShape{c, {}, {}});
      const auto& record = classes.rec(c);
      const auto& fields = record.fields;
      for (const sema::FieldRec& f : fields) {
        if (f.no_unique_address) shape.overlapping_fields.push_back(std::uint32_t(shape.fields.size()));
        shape.fields.push_back(f.type);
        shape.field_names.push_back(f.name);
        shape.has_mutable_field |= f.mutable_;
      }
      shape.unnamed_bit_fields = record.unnamed_bit_fields;
      publish_field_layout(shape, fields);
      if (std::ranges::any_of(fields, [](const sema::FieldRec& f) { return f.wide_bit_width != 0; }))
        for (const sema::FieldRec& f : fields)
          shape.wide_bit_fields.push_back({f.wide_bit_width,
              ast::over_width_bit_field_alignment(world.target, program.compatibility(), f.wide_bit_width)});
      shape.union_ = record.union_;
      const bool plain_destruction = record.destructor == EntityId::none ||
          (record.destructor_noexcept.value_or(false) && implicit_destructors.contains(record.destructor));
      shape.plain_ownership_record = plain_destruction && record.bases.empty() && !record.union_ &&
          !record.user_ctors && !record.closure && !record.polymorphic &&
          std::ranges::none_of(fields, &sema::FieldRec::no_unique_address);
      if (shape.plain_ownership_record) shape.ownership_destructor = record.destructor;
      if (record.destructor_noexcept.value_or(false)) shape.nonthrowing_destructor = record.destructor;
      shape.destructor = record.destructor;
      shape.pod = record.pod;
      shape.explicit_alignment = record.explicit_alignment;
      shape.clang_weak_alignment = record.clang_weak_alignment;
      for (const sema::BaseRec& b : record.bases) shape.bases.push_back(b.cls);
      const auto call_rule = unit_source.config.calls();
      // GCC's rule for a copy deleted by a class subobject; not its trivial template move (#2079).
      // GCC's copy of a volatile class member passes in registers, as a nonvolatile one does.
      const bool gcc_differs = classes.trivial_for_calls(c, ast::CallTriviality::gcc) &&
                               !classes.trivial_for_calls(c, ast::CallTriviality::itanium) &&
                               !record.move_template_nontrivial && !record.copy_deleted_by_volatile_subobject;
      shape.trivial_calls = classes.trivial_for_calls(c, call_rule);
      shape.gcc_stack_calls = target_is_linux && call_rule == ast::CallTriviality::gcc && gcc_differs;
      shape.layout_uncertain = uncertain.contains(c);
      shape.copy_abi_unknown = record.defaulted_copy == sema::CopyState::unsupported;
      {
        // Itanium C++ ABI §3.1.2.3 from the special members one by one ([class.prop]): a
        // non-trivial destructor or copy or move constructor, or neither constructor usable.
        using enum sema::CopyOperation;
        // One of them proved nontrivial settles it, whatever the others are.
        // GCC's facts under its call rule (#2079).
        const sema::TrivialCopyability& t =
            call_rule == ast::CallTriviality::gcc ? record.gcc_copyability : record.trivial_copyability;
        const bool nontrivial = t.destructor == eligible_nontrivial || t.copy_constructor == eligible_nontrivial ||
                                t.move_constructor == eligible_nontrivial ||
                                (t.copy_constructor == ineligible && t.move_constructor == ineligible);
        // A class with virtual functions has no trivial copy or move constructor ([class.copy.ctor]/11).
        // Clang allows callers to reserve result storage for an abstract class with a known layout.
        const bool abstract_result = unit_source.config.compatibility == ast::Compatibility::clang && record.is_abstract();
        // A proven nontrivial destructor settles the ABI even when the copy/move traits are unknown,
        // and so does a nontrivial copy or move constructor defaulted in the class (#157).
        const bool defaulted_nontrivial = std::ranges::any_of(record.members, [&](const sema::MemberDeclRec& m) {
          return m.is_ctor && m.defaulted == sema::CopyState::nontrivial && m.entity != record.defaulted_default_ctor;
        });
        // A copy constructor deleted on its first declaration with no move constructor declared,
        // so none is implicitly declared ([class.copy.ctor]/8): no copy or move constructor is
        // usable, which settles the ABI whatever the members' facts (Itanium C++ ABI §3.1.2.3).
        const bool written_unmovable = !classes.declared_move(c, record) &&
            std::ranges::any_of(record.members, [&](const sema::MemberDeclRec& m) {
              if (!m.is_ctor || m.is_template || !m.is_deleted) return false;
              const auto function = world.types.rec(m.type);
              if (function.params.empty() || !world.types.is_reference(function.params.front())) return false;
              const auto parameter = world.types.rec(function.params.front());
              if (parameter.rvalue_ref ||
                  sema::Types::unqualified(world.types.canonical(parameter.inner)) != world.types.class_type(c))
                return false;
              // [class.copy.ctor]/2: every parameter after the first has a default argument.
              for (std::size_t i = 1; i < function.params.size(); ++i)
                if (i >= m.defaults.size() || m.defaults[i] == ast::NodeId::none) return false;
              return true;
            });
        shape.calls_abi_uncertain = !shape.trivial_calls && !gcc_differs && !defaulted_nontrivial && !nontrivial &&
                                    !abstract_result && !written_unmovable && !(target_is_linux && nontrivial_destructor(c));
      }
      // Only a class outside the general dynamic layout lacks a native complete-object type.
      shape.layout_requires_virtual_support = record.virtual_layout_unsupported;
      shape.dynamic_root = record.dynamic && !record.dynamic->primary_base;
      if (record.dynamic && record.dynamic->primary_base) shape.dynamic_primary = record.dynamic->primary;
      shape.vbase_layout = record.vbase_layout;
      if (record.dynamic) {
        const EntityId base = record.dynamic->primary_base ? record.bases[record.dynamic->primary].cls : EntityId::none;
        r.dynamic_layouts.emplace(c, DynamicLayout{base, virtual_declaration(program, record)});
      }
      if (record.peer_virtual_layout != sema::PeerVirtualLayout::none ||
          record.peer_automatic_primary_base != EntityId::none) {
        const EntityId primary = record.peer_virtual_layout == sema::PeerVirtualLayout::primary_base
                                     ? record.bases.front().cls : record.peer_automatic_primary_base;
        const bool uncertain_base = primary != EntityId::none && uncertain.contains(primary);
        r.peer_layouts.push_back({c, {primary, virtual_declaration(program, record)}});
        if (!shape.layout_uncertain && !uncertain_base) {
          shape.peer_virtual_layout = record.peer_virtual_layout;
          shape.peer_automatic_primary_base = record.peer_automatic_primary_base;
        }
      }
    }
    for (EntityId e : classes.enums()) {
      // Preserve the existing scalar layout fallback, but do not use it for the record ABI.
      const bool known = classes.find_enum(e)->underlying.has_value();
      r.enums.push_back({e, classes.underlying(e), !known});
    }
    return r;
  };
  // Puts a group's result into the unit's, in group order: each entity and shape once, and each
  // message an earlier group did not say (an instance two groups made); a group's own repeated
  // messages stay, as the whole unit's Program says them. The instantiation-depth limit is said
  // only by the group `keep_depth` names (#993).
  using MessageKey = std::tuple<std::uint32_t, std::uint32_t, bool, std::string, Fp128>;
  using PriorMessage = std::pair<std::size_t, DemandSites>;  // result index and strength of its written evidence
  std::map<MessageKey, PriorMessage> said;
  std::set<EntityId> exported_entities;
  std::set<EntityId> unprojectable_module_functions;
  std::set<EntityId> primary_function_definitions;
  std::set<EntityId> primary_interface_bindings;
  bool unsupported_implicit_artifact_binding = false;
  auto merge = [&](const GroupResult& r, bool keep_depth = true) {
    std::map<MessageKey, PriorMessage> here;
    for (const GroupMessage& m : r.messages) {
      if (m.depth_limit && !keep_depth) continue;
      MessageKey key{m.at.item, m.at.offset, m.error, m.text, m.identity};
      if (const auto earlier = said.find(key); earlier != said.end()) {
        auto& [index, demand_sites] = earlier->second;
        if (m.demand_sites > demand_sites) {
          out.messages[index].details = m.details;
          demand_sites = m.demand_sites;
        }
        continue;
      }
      here.try_emplace(std::move(key), out.messages.size(), m.demand_sites);
      const items::Item& it = items.items[index->index.at(m.at.item)];
      const auto token = std::min<std::size_t>(it.begin + m.at.offset, region.tokens.size() - 1);
      out.messages.push_back({m.error, m.text, static_cast<std::uint32_t>(token), m.warning, m.details});
    }
    said.merge(here);
    for (const auto& [e, at] : r.declared)
      if (declared_seen.insert(std::to_underlying(e)).second) out.declared.emplace_back(e, at);
    out.bodies.insert(out.bodies.end(), r.bodies.begin(), r.bodies.end());
    out.policy_aliases.append_range(r.policy_aliases);
    out.policy_annotations.append_range(r.policy_annotations);
    unprojectable_module_functions.insert(r.unprojectable_module_functions.begin(), r.unprojectable_module_functions.end());
    primary_function_definitions.insert(r.primary_function_definitions.begin(), r.primary_function_definitions.end());
    primary_interface_bindings.insert(r.primary_interface_bindings.begin(), r.primary_interface_bindings.end());
    unsupported_implicit_artifact_binding |= r.unsupported_implicit_artifact_binding;
    if (r.unsupported_export) out.primary_module_exports.reset();
    if (out.primary_module_exports)
      for (const auto& entry : r.module_exports)
        if (exported_entities.insert(entry.declaration.entity).second)
          out.primary_module_exports->push_back(entry);
    if (r.unsupported_module_binding) out.primary_module_bindings.reset();
    if (out.primary_module_bindings)
      out.primary_module_bindings->append_range(r.module_bindings);
    for (const ClassShape& c : r.classes)
      if (shaped.insert(c.entity).second) out.shapes.classes.push_back(c);
    for (const EnumShape& e : r.enums)
      if (enumerated.insert(e.entity).second) out.shapes.enums.push_back(e);
  };
  // Analyse each top-level item of the main file, and each run of the headers' items,
  // with a Program that reads other items as needed.
  auto from_header = [&](std::uint32_t item) { return region.locs[items.items[item].begin].file != 0; };
  std::vector<std::pair<std::uint32_t, std::uint32_t>> groups;
  for (std::uint32_t g : items.top) {
    std::uint32_t last = g;
    while (!items.items[last].members.empty()) last = items.items[last].members.back();
    if (from_header(g) && !groups.empty() && from_header(groups.back().first))
      groups.back().second = last + 1;
    else groups.push_back({g, last + 1});
  }
  // Each Program reads the unit's specializations at END. With template-heavy headers a
  // handful of source declarations can repeat that work many times. Analyse a small source
  // run together while keeping it independent of the surrounding header runs.
  constexpr std::uint32_t small_run_items = 32;
  constexpr std::uint32_t small_run_tokens = 2048;
  if (std::ranges::count_if(index->specializations, from_header) >= small_run_items) {
    decltype(groups) batched;
    batched.reserve(groups.size());
    for (std::size_t i = 0; i < groups.size();) {
      const auto first = groups[i].first;
      if (from_header(first)) {
        batched.push_back(groups[i++]);
        continue;
      }
      std::size_t next = i + 1;
      while (next < groups.size() && !from_header(groups[next].first)) ++next;
      const auto end = groups[next - 1].second;
      const auto tokens = items.items[groups[next - 1].first].end - items.items[first].begin;
      if (end - first <= small_run_items && tokens <= small_run_tokens)
        batched.emplace_back(first, end);
      else
        for (std::size_t j = i; j < next; ++j) batched.push_back(groups[j]);
      i = next;
    }
    groups = std::move(batched);
  }
  // A group's analysis is reused when what it read gives the same answers (`GroupTrace`). Token
  // ranges held for pragmas are positions: a unit with them analyses every group again.
  GroupCache* cache = &group_cache(&universe());
  const bool traceable = cache && !src.module_inputs && region.possibly_packed.empty() && !region.first_visibility_pragma &&
                         !region.has_clang_attribute_pragma && index->module_declaration == items::none &&
                         index->global_fragment == items::none;
  const Fp128 unit_key = Hasher().uint(unit_source.path.size()).bytes(unit_source.path).uint(unit_source.cwd.size())
                             .bytes(unit_source.cwd).fp(unit_source.config.fingerprint()).finish();
  GroupFacts facts(*index, items, region);
  std::vector<GroupResult> results(groups.size());
  std::vector<std::shared_ptr<const GroupCache::Entry>> entries(groups.size());
  std::vector<std::size_t> misses;
  std::uint64_t reused = 0;
  for (std::size_t i = 0; i < groups.size(); ++i) {
    const auto [first, end] = groups[i];
    std::shared_ptr<const GroupCache::Entry> kept;
    if (traceable) {
      const std::pair key{unit_key, items.items[first].id};
      std::lock_guard lock(cache->mutex);
      if (auto e = cache->entries.find(key); e != cache->entries.end()) kept = e->second;
    }
    if (kept && facts.verify(kept->trace, first, end)) {
      results[i] = kept->result;
      ++reused;
    } else {
      misses.push_back(i);
    }
  }
  co_await cx.parallel_for(misses.size(), [&](std::size_t miss) {
    const std::size_t i = misses[miss];
    const auto [first, end] = groups[i];
    parse::Program program(world, region, items, unit_source.config, index, imports);
    std::vector<std::uint8_t> reads;
    std::set<parse::Program::NameProbe> probes;
    if (traceable) {
      program.record_reads(&reads);
      program.record_probes(&probes);
    }
    program.analyze_group(first, end);
    auto uncertain = program.uncertain_object_layouts(/*include_lifecycle_signatures=*/true);
    GroupResult r = collect(program, first, end, uncertain);
    r.depth_at_end = program.depth_reported_at_end();
    if (std::ranges::none_of(r.messages, &GroupMessage::error)) {
      r.part.emplace();
      r.part->tu = unit_of(program, world, program.items(), src.name, uncertain, first, end, *r.part);
    }
    r.uncertain_layouts = std::move(uncertain);
    if (traceable) {
      GroupTrace trace = facts.trace(first, end, reads, probes);
      entries[i] = std::make_shared<const GroupCache::Entry>(GroupCache::Entry{std::move(trace), r});
    }
    results[i] = std::move(r);
  });
  co_await cx.stop_point();
  // A group gone from the unit (its first item edited, moved or removed) is forgotten.
  if (traceable) {
    std::set<Fp128> present;
    for (auto [first, end] : groups) present.insert(items.items[first].id);
    std::lock_guard lock(cache->mutex);
    for (std::size_t i : misses)
      cache->entries.insert_or_assign({unit_key, items.items[groups[i].first].id}, std::move(entries[i]));
    cache->analysed += misses.size();
    cache->reused += reused;
    for (auto e = cache->entries.lower_bound({unit_key, Fp128{}}); e != cache->entries.end() && e->first.first == unit_key;)
      e = present.contains(e->first.second) ? std::next(e) : cache->entries.erase(e);
  }
  // The whole unit's Program reports the depth limit once: where it is first reached, analysing
  // the items of every group before any END worklist. So the first group that reached it while
  // analysing its items reports it, else the first that reached it in its END worklist (#993).
  auto reports_depth = [](const GroupResult& r) { return std::ranges::any_of(r.messages, &GroupMessage::depth_limit); };
  auto depth_group = std::ranges::find_if(results, [&](const GroupResult& r) { return reports_depth(r) && !r.depth_at_end; });
  if (depth_group == results.end()) depth_group = std::ranges::find_if(results, reports_depth);
  std::set<EntityId> uncertain_layouts;
  for (auto r = results.begin(); r != results.end(); ++r) {
    merge(*r, r == depth_group);
    uncertain_layouts.merge(r->uncertain_layouts);
  }
  std::optional<PeerLayout> blocked_peer;
  if (!uncertain_layouts.empty()) {
    for (EnumShape& shape : out.shapes.enums)
      shape.layout_uncertain |= uncertain_layouts.contains(shape.entity);
    std::set<EntityId> blocked_classes;
    for (const auto& result : results)
      for (const auto& peer : result.peer_layouts)
        if (uncertain_layouts.contains(peer.cls) || uncertain_layouts.contains(peer.layout.primary_base)) {
          blocked_classes.insert(peer.cls);
          if (!blocked_peer) blocked_peer = peer;
        }
    for (ClassShape& shape : out.shapes.classes) {
      shape.layout_uncertain |= uncertain_layouts.contains(shape.entity);
      if (blocked_classes.contains(shape.entity)) {
        shape.peer_virtual_layout = sema::PeerVirtualLayout::none;
        shape.peer_automatic_primary_base = EntityId::none;
      }
    }
  }
  std::ranges::stable_sort(out.messages, {}, &SemaMessage::token);
  if (!out.has_errors()) {
    std::vector<UnitPart> parts;
    for (GroupResult& r : results) parts.push_back(std::move(*r.part));
    out.unit = finish_unit(parts, world, src.name, region.files.at(0), uncertain_layouts, *index, initializers);
    if (out.primary_module_exports)
      for (const auto& entries : reexports)
        for (const auto& entry : entries)
          if (exported_entities.insert(entry.declaration.entity).second)
            out.primary_module_exports->push_back(entry);
    if (out.primary_module_exports &&
        (std::ranges::any_of(unprojectable_module_functions, [&](EntityId entity) { return exported_entities.contains(entity); }) ||
         std::ranges::any_of(out.unit.entities, [&](const Entity& symbol) {
           return exported_entities.contains(symbol.id) && (!symbol.asm_label.empty() || !symbol.export_name.empty() ||
                                                           !symbol.import_name.empty() || !symbol.import_module.empty());
         })))
      out.primary_module_exports.reset();
    if (out.primary_module_bindings && out.primary_module_exports) {
      auto& bindings = *out.primary_module_bindings;
      // Same-module importers also see the primary's ordinary imported units.
      for (const auto& import : imports) bindings.append_range(import.exports);
      std::set<EntityId> seen;
      std::erase_if(bindings, [&](const auto& entry) {
        return exported_entities.contains(entry.declaration.entity) || !seen.insert(entry.declaration.entity).second;
      });
      if (std::ranges::any_of(bindings, [&](const auto& entry) {
            return unprojectable_module_functions.contains(entry.declaration.entity);
          }) || std::ranges::any_of(out.unit.entities, [&](const Entity& symbol) {
            return seen.contains(symbol.id) && (!symbol.asm_label.empty() || !symbol.export_name.empty() ||
                                                !symbol.import_name.empty() || !symbol.import_module.empty());
          }))
        out.primary_module_bindings.reset();
      else {
        bindings.append_range(*out.primary_module_exports);
        // A reachable definition may follow the declaration selected for this binding.
        for (auto& entry : bindings)
          if (primary_function_definitions.contains(entry.declaration.entity))
            entry.declaration.flags |= sema::decl_flag::definition;
      }
    } else {
      out.primary_module_bindings.reset();
    }
    out.primary_module_exports_cover_bindings = out.primary_module_bindings && !unsupported_implicit_artifact_binding &&
        std::ranges::all_of(primary_interface_bindings, [&](EntityId entity) { return exported_entities.contains(entity); });
    if (!out.unit.virtual_emission_blocked && blocked_peer) {
      out.unit.virtual_emission_blocked = true;
      out.unit.virtual_declaration = blocked_peer->layout.virtual_declaration;
    }
    if (!out.unit.virtual_emission_blocked && !uncertain_layouts.empty()) {
      // A later declaration can make an earlier constructor's owner or primary base's
      // layout uncertain. Validate each emitted lifecycle function against all groups.
      decltype(GroupResult::dynamic_layouts) layouts;
      for (auto& r : results) layouts.merge(r.dynamic_layouts);
      for (const auto& function : out.unit.functions) {
        const EntityId table = function.constructor_table != EntityId::none ? function.constructor_table : function.destructor_table;
        if (table == EntityId::none) continue;
        const EntityId owner = world.entities.rec(table).scope;
        for (EntityId c = owner; c != EntityId::none;) {
          if (uncertain_layouts.contains(c)) {
            out.unit.virtual_emission_blocked = true;
            if (const auto declaration = layouts.find(owner); declaration != layouts.end())
              out.unit.virtual_declaration = declaration->second.virtual_declaration;
            break;
          }
          const auto layout = layouts.find(c);
          c = layout == layouts.end() ? EntityId::none : layout->second.primary_base;
        }
        if (out.unit.virtual_emission_blocked) break;
      }
    }
  }
  if (out.has_errors()) {
    out.primary_module_exports.reset();
    out.primary_module_bindings.reset();
  }
  co_return out;
}

}  // namespace ycxx::pipeline
